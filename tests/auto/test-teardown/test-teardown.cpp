#include "test-teardown.h"
#include "../misuse-recorder.h"

#include <QtTest/QtTest>

#include <functional>
#include <memory>
#include <vector>

/*
  The table: one row per concrete type the user can make. Each row builds one of them in a plot,
  names every public path that removes it, and says which signal reaches a slot while the object is
  being destroyed. The test connects a slot to every signal the object itself has (destroyed()
  included) and to that signal, then ends the object with a plain delete and, in a second run,
  through the library's own removal.

  A slot that asks for the removal again finds the object on its way out: every removal path must
  answer quietly, and the owner must end up consistent. Nothing is patched per class here: a row
  that fails names the type and the path, and the one fix is the shared answer.
*/

namespace
{
using Ask = std::function<void()>;

// One public way to ask the library to remove the object under test.
struct Path
{
    QString name;
    Ask ask;
};

// Connects \a ask to the signals a dying object reports through. The slot is direct: it runs inside
// the destructor.
struct Hook
{
    TeardownRelay* relay = nullptr;
    QList<QMetaObject::Connection>* connections = nullptr;

    template <typename Sender, typename Signal>
    void on(Sender* sender, Signal signal)
    {
        const QMetaObject* const metaObject = relay->metaObject();
        connections->append(QObject::connect(
            sender, QMetaMethod::fromSignal(signal), relay,
            metaObject->method(metaObject->indexOfSlot("askAgain()")), Qt::DirectConnection));
    }
};

// What a row builds.
struct Scene
{
    QObject* object = nullptr;
    QList<Path> paths;
    //! Connects \a ask to the signal that reaches a slot while \a object is being destroyed. Empty
    //! for a type whose destruction reports nothing: then no slot can run mid-deletion, and there
    //! is nothing for the library to refuse.
    std::function<void(Hook&)> onDeath;
    //! Removes the object the way the library would, for the second run.
    std::function<void()> removeThroughTheLibrary;
    //! What must hold once it is gone; an empty string means "nothing to complain about".
    std::function<QString()> complaint;
};

struct Row
{
    QString name;
    QStringList pathNames;
    //! Whether this type's destruction reaches a slot at all (see Scene::onDeath).
    bool reportsWhileDying = true;
    std::function<void(QCustomPlot&, Scene&)> build;
};

// Every signal the object itself has, destroyed() included. A destroyed() slot runs from ~QObject,
// when the layerable's own parts are already gone: there is nothing left to name, so it only
// records that the signal reached it. Every other signal is a window where the object still exists
// and the library must refuse a second removal.
void connectEverySignal(QObject* object, TeardownRelay* relay, QList<QMetaObject::Connection>* into)
{
    const QMetaObject* const relayMetaObject = relay->metaObject();
    const QMetaMethod askAgain
        = relayMetaObject->method(relayMetaObject->indexOfSlot("askAgain()"));
    const QMetaMethod noteOnly
        = relayMetaObject->method(relayMetaObject->indexOfSlot("noteOnly()"));

    const QMetaObject* const metaObject = object->metaObject();
    for (int i = 0; i < metaObject->methodCount(); ++i)
    {
        const QMetaMethod signal = metaObject->method(i);
        if (signal.methodType() != QMetaMethod::Signal)
            continue;
        const bool destroyed = signal.methodSignature() == QByteArrayLiteral("destroyed()");
        into->append(QObject::connect(object, signal, relay, destroyed ? noteOnly : askAgain,
                                      Qt::DirectConnection));
    }
}

QString stillListed(const QString& what, int count)
{
    return QStringLiteral("%1 still lists %2 of them").arg(what).arg(count);
}

// A plottable that is a member of a plottable group: the group emits membersChanged from inside the
// member's destructor, while the plot still lists it (the I1 window).
template <typename T>
void buildPlottable(QCustomPlot& plot, Scene& scene)
{
    T* const plottable = plot.add<T>().get();
    const auto group = plot.addPlottableGroup(QStringLiteral("g"));
    group->addMember(QCPHandle<QCPPlottable>(plottable));

    scene.object = plottable;
    scene.paths = {
        { QStringLiteral("QCustomPlot::removePlottable"),
          [&plot, plottable] { plot.removePlottable(QCPHandle<QCPPlottable>(plottable)); } },
        { QStringLiteral("QCPHandle::remove"),
          [plottable] { QCPHandle<QCPPlottable>(plottable).remove(); } },
        { QStringLiteral("QCPPlottableGroup::removeMember"),
          [group, plottable] { group->removeMember(QCPHandle<QCPPlottable>(plottable)); } },
    };
    scene.onDeath
        = [group](Hook& hook) { hook.on(group.get(), &QCPPlottableGroup::membersChanged); };
    scene.removeThroughTheLibrary
        = [&plot, plottable] { plot.removePlottable(QCPHandle<QCPPlottable>(plottable)); };
    scene.complaint = [&plot, group]
    {
        if (plot.plottableCount() != 0)
            return stillListed(QStringLiteral("the plot"), plot.plottableCount());
        if (!group->members().isEmpty())
            return stillListed(QStringLiteral("the group"), int(group->members().size()));
        return QString();
    };
}

// Bars report from their own destructor: ~QCPBars lets its bars group go, and barsGroupChanged
// reaches a slot while the bars are still in the plot (the I2 window).
void buildBars(QCustomPlot& plot, Scene& scene)
{
    QCPBars* const bars = plot.add<QCPBars>().get();
    const auto barsGroup = plot.add<QCPBarsGroup>();
    bars->setBarsGroup(QCPHandle<QCPBarsGroup>(barsGroup.get()));

    scene.object = bars;
    scene.paths = {
        { QStringLiteral("QCustomPlot::removePlottable"),
          [&plot, bars] { plot.removePlottable(QCPHandle<QCPPlottable>(bars)); } },
        { QStringLiteral("QCPHandle::remove"), [bars] { QCPHandle<QCPPlottable>(bars).remove(); } },
        { QStringLiteral("QCPBarsGroup::remove"),
          [barsGroup, bars] { barsGroup->remove(QCPHandle<QCPBars>(bars)); } },
    };
    scene.onDeath = [bars](Hook& hook) { hook.on(bars, &QCPBars::barsGroupChanged); };
    scene.removeThroughTheLibrary
        = [&plot, bars] { plot.removePlottable(QCPHandle<QCPPlottable>(bars)); };
    scene.complaint = [&plot]
    {
        if (plot.plottableCount() != 0)
            return stillListed(QStringLiteral("the plot"), plot.plottableCount());
        return QString();
    };
}

// An item a follower hangs from: the follower's changed() is delivered from inside the item's
// destructor, when the item has already left the plot.
template <typename T, typename Anchor>
void buildItem(QCustomPlot& plot, Scene& scene, T* item, Anchor anchor)
{
    QCPItemStraightLine* const follower = plot.add<QCPItemStraightLine>().get();
    follower->point1->setParentAnchor(item->*anchor);

    scene.object = item;
    scene.paths = {
        { QStringLiteral("QCustomPlot::removeItem"),
          [&plot, item] { plot.removeItem(QCPHandle<QCPItem>(item)); } },
        { QStringLiteral("QCPHandle::remove"), [item] { QCPHandle<QCPItem>(item).remove(); } },
    };
    scene.onDeath = [follower](Hook& hook) { hook.on(follower, &QCPItem::changed); };
    scene.removeThroughTheLibrary = [&plot, item] { plot.removeItem(QCPHandle<QCPItem>(item)); };
    scene.complaint = [&plot]
    {
        if (plot.itemCount() != 1)
            return QStringLiteral("the plot lists %1 items, not the follower alone")
                .arg(plot.itemCount());
        return QString();
    };
}

// An axis: its grid goes first in its destructor, and a slot on the grid's destroyed() finds the
// axis still listed and going away.
void buildAxis(QCustomPlot& plot, Scene& scene)
{
    QCPAxisRect* const rect = plot.axisRect().get();
    const int before = rect->axisCount(QCPAxis::atTop);
    QCPAxis* const axis = rect->addAxis(QCPAxis::atTop).get();

    scene.object = axis;
    scene.paths = {
        { QStringLiteral("QCPAxisRect::removeAxis"),
          [rect, axis] { rect->removeAxis(QCPHandle<QCPAxis>(axis)); } },
        { QStringLiteral("QCPHandle::remove"), [axis] { QCPHandle<QCPAxis>(axis).remove(); } },
    };
    scene.onDeath = [axis](Hook& hook) { hook.on(axis->grid().get(), &QObject::destroyed); };
    scene.removeThroughTheLibrary = [rect, axis] { rect->removeAxis(QCPHandle<QCPAxis>(axis)); };
    scene.complaint = [rect, before]
    {
        if (rect->axisCount(QCPAxis::atTop) != before)
            return QStringLiteral("the rect lists %1 top axes, not the %2 it had")
                .arg(rect->axisCount(QCPAxis::atTop))
                .arg(before);
        return QString();
    };
}

// A layout part: the plot layout removes it by handle, or the handle does.
void buildLayoutPart(QCustomPlot& plot, Scene& scene, QCPLayoutElement* element)
{
    scene.object = element;
    scene.paths = {
        { QStringLiteral("QCPLayout::remove"),
          [&plot, element] { plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(element)); } },
        { QStringLiteral("QCPHandle::remove"),
          [element] { QCPHandle<QCPLayoutElement>(element).remove(); } },
    };
    scene.removeThroughTheLibrary
        = [&plot, element] { plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(element)); };
    scene.complaint = [&plot]
    {
        if (plot.plotLayout()->hasElement(1, 0))
            return QStringLiteral("the plot layout still holds the part at (1, 0)");
        return QString();
    };
}

const std::vector<Row>& teardownRows()
{
    static const std::vector<Row> table = {
        // plottables
        { QStringLiteral("QCPGraph"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPGraph>(plot, scene); } },
        { QStringLiteral("QCPCurve"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPCurve>(plot, scene); } },
        { QStringLiteral("QCPBars"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPBarsGroup::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildBars(plot, scene); } },
        { QStringLiteral("QCPFinancial"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPFinancial>(plot, scene); } },
        { QStringLiteral("QCPStatisticalBox"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPStatisticalBox>(plot, scene); } },
        { QStringLiteral("QCPColorMap"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPColorMap>(plot, scene); } },
        { QStringLiteral("QCPColorMap2"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPColorMap2>(plot, scene); } },
        { QStringLiteral("QCPHistogram"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPHistogram>(plot, scene); } },
        { QStringLiteral("QCPHistogram2D"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPHistogram2D>(plot, scene); } },
        { QStringLiteral("QCPWaterfallGraph"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPWaterfallGraph>(plot, scene); } },
        { QStringLiteral("QCPErrorBars"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPErrorBars>(plot, scene); } },
        { QStringLiteral("QCPFillBetween"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPFillBetween>(plot, scene); } },
        { QStringLiteral("QCPIntervals"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPIntervals>(plot, scene); } },
        { QStringLiteral("QCPPolarGraph"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove",
            "QCPPlottableGroup::removeMember" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              // A polar graph needs a polar area: the plot refuses to build one on its own.
              auto area = plot.add<QCPPolarArea>(1, 0);
              QCPPolarGraph* const graph = area.add<QCPPolarGraph>().get();
              const auto group = plot.addPlottableGroup(QStringLiteral("g"));
              group->addMember(QCPHandle<QCPPlottable>(graph));
              scene.object = graph;
              scene.paths = {
                  { QStringLiteral("QCustomPlot::removePlottable"),
                    [&plot, graph] { plot.removePlottable(QCPHandle<QCPPlottable>(graph)); } },
                  { QStringLiteral("QCPHandle::remove"),
                    [graph] { QCPHandle<QCPPlottable>(graph).remove(); } },
                  { QStringLiteral("QCPPlottableGroup::removeMember"),
                    [group, graph] { group->removeMember(QCPHandle<QCPPlottable>(graph)); } },
              };
              scene.onDeath = [group](Hook& hook)
              { hook.on(group.get(), &QCPPlottableGroup::membersChanged); };
              scene.removeThroughTheLibrary
                  = [&plot, graph] { plot.removePlottable(QCPHandle<QCPPlottable>(graph)); };
              scene.complaint = [&plot, group]
              {
                  if (plot.plottableCount() != 0)
                      return stillListed(QStringLiteral("the plot"), plot.plottableCount());
                  if (!group->members().isEmpty())
                      return stillListed(QStringLiteral("the group"), int(group->members().size()));
                  return QString();
              };
          } },

        // items
        { QStringLiteral("QCPItemText"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemText>().get(), &QCPItemText::position); } },
        { QStringLiteral("QCPItemRichText"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemRichText>().get(), &QCPItemText::position); } },
        { QStringLiteral("QCPItemLine"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemLine>().get(), &QCPItemLine::start); } },
        { QStringLiteral("QCPItemStraightLine"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              buildItem(plot, scene, plot.add<QCPItemStraightLine>().get(),
                        &QCPItemStraightLine::point1);
          } },
        { QStringLiteral("QCPItemCurve"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemCurve>().get(), &QCPItemCurve::start); } },
        { QStringLiteral("QCPItemRect"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemRect>().get(), &QCPItemRect::topLeft); } },
        { QStringLiteral("QCPItemEllipse"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemEllipse>().get(), &QCPItemEllipse::topLeft); } },
        { QStringLiteral("QCPItemPixmap"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemPixmap>().get(), &QCPItemPixmap::topLeft); } },
        { QStringLiteral("QCPItemBracket"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemBracket>().get(), &QCPItemBracket::left); } },
        { QStringLiteral("QCPItemTracer"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemTracer>().get(), &QCPItemTracer::position); } },
        { QStringLiteral("QCPItemAnnotation"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              buildItem(plot, scene, plot.add<QCPItemAnnotation>().get(),
                        &QCPItemAnnotation::position);
          } },
        { QStringLiteral("QCPItemSpan"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              buildItem(plot, scene, plot.add<QCPItemSpan>(Qt::Horizontal).get(),
                        &QCPItemSpan::lowerEdge);
          } },
        { QStringLiteral("QCPItemRSpan"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemRSpan>().get(), &QCPItemRSpan::leftEdge); } },
        // The zoom indicator keeps its positions private and its destructor reports nothing: no
        // slot
        // runs while it dies, so its run only proves the plain delete and the removal stay quiet.
        { QStringLiteral("QCPItemZoomIndicator"),
          { "QCustomPlot::removeItem", "QCPHandle::remove" },
          false,
          [](QCustomPlot& plot, Scene& scene)
          {
              QCPItem* const item = plot.add<QCPItemZoomIndicator>().get();
              scene.object = item;
              scene.paths = {
                  { QStringLiteral("QCustomPlot::removeItem"),
                    [&plot, item] { plot.removeItem(QCPHandle<QCPItem>(item)); } },
                  { QStringLiteral("QCPHandle::remove"),
                    [item] { QCPHandle<QCPItem>(item).remove(); } },
              };
              scene.removeThroughTheLibrary
                  = [&plot, item] { plot.removeItem(QCPHandle<QCPItem>(item)); };
              scene.complaint = [&plot]
              {
                  if (plot.itemCount() != 0)
                      return stillListed(QStringLiteral("the plot"), plot.itemCount());
                  return QString();
              };
          } },

        // axes
        { QStringLiteral("QCPAxis"),
          { "QCPAxisRect::removeAxis", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildAxis(plot, scene); } },
        // The P1 window: a linked partner reports through its system while the link's source lets
        // go, and that report is deferred to the end of detachLinks, before the source axis leaves
        // its rect. Removing the source there is not a mistake.
        { QStringLiteral("QCPAxis (a linked partner)"),
          { "QCPAxisRect::removeAxis", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              QCPAxisRect* const rect = plot.axisRect().get();
              const int before = rect->axisCount(QCPAxis::atBottom);
              QCPAxis* const user = rect->axis(QCPAxis::atBottom).get();
              QCPAxis* const source = rect->addAxis(QCPAxis::atBottom).get();
              user->linkTo(QCPHandle<QCPAxisBase>(source));
              QCPCoordinateSystem* const system = qcp::detail::systemOfAxes(
                  rect->axis(QCPAxis::atBottom).get(), rect->axis(QCPAxis::atLeft).get());
              scene.object = source;
              scene.paths = {
                  { QStringLiteral("QCPAxisRect::removeAxis"),
                    [rect, source] { rect->removeAxis(QCPHandle<QCPAxis>(source)); } },
                  { QStringLiteral("QCPHandle::remove"),
                    [source] { QCPHandle<QCPAxis>(source).remove(); } },
              };
              scene.onDeath = [system](Hook& hook)
              {
                  if (system)
                      hook.on(system, &QCPCoordinateSystem::changed);
              };
              scene.removeThroughTheLibrary = [rect, source]
              { rect->removeAxis(QCPHandle<QCPAxis>(source)); };
              scene.complaint = [rect, before]
              {
                  if (rect->axisCount(QCPAxis::atBottom) != before)
                      return QStringLiteral("the rect lists %1 bottom axes, not the %2 it had")
                          .arg(rect->axisCount(QCPAxis::atBottom))
                          .arg(before);
                  return QString();
              };
          } },
        { QStringLiteral("QCPPolarAxisRadial"),
          { "QCPPolarArea::removeRadialAxis" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              auto area = plot.add<QCPPolarArea>(1, 0);
              QCPPolarAxisRadial* const axis = area->radialAxis(0).get();
              // A graph draws through the axis: its system goes as the axis leaves, and the
              // system's destructor reaches a slot while the axis is still in the area's list.
              const auto graph = area.add<QCPPolarGraph>(std::vector<double> { 0, 90, 180 },
                                                         std::vector<double> { 1, 2, 1 });
              const auto system = graph->system();
              scene.object = axis;
              scene.paths
                  = { { QStringLiteral("QCPPolarArea::removeRadialAxis"), [area, axis]
                        { area->removeRadialAxis(QCPHandle<QCPPolarAxisRadial>(axis)); } } };
              scene.onDeath = [system](Hook& hook) { hook.on(system.get(), &QObject::destroyed); };
              scene.removeThroughTheLibrary = scene.paths[0].ask;
              scene.complaint = [area]
              {
                  if (area->radialAxisCount() != 0)
                      return stillListed(QStringLiteral("the area"), area->radialAxisCount());
                  return QString();
              };
          } },
        // The angular axis has no removal of its own: QCPHandle<QCPPolarAxisAngular> is not
        // Removable, and no public call takes one. It dies with its area, and the QCPPolarArea row
        // removes the area from a slot its own destruction runs. Not a row in its place: the brief
        // asks each row to remove the object the row built.

        // layout parts
        { QStringLiteral("QCPAxisRect"),
          { "QCPLayout::remove", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
              buildLayoutPart(plot, scene, rect);
              scene.onDeath = [rect](Hook& hook)
              {
                  if (QCPAxis* const axis = rect->axis(QCPAxis::atBottom).get())
                      hook.on(axis->grid().get(), &QObject::destroyed);
              };
          } },
        { QStringLiteral("QCPLegend"),
          { "QCPLayout::remove", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              auto legend = std::unique_ptr<QCPLayoutElement>(new QCPLegend);
              QCPLegend* const placed = static_cast<QCPLegend*>(
                  plot.plotLayout()->addElement(1, 0, std::move(legend)).get());
              if (!placed)
                  return;
              QCPGraph* const graph = plot.add<QCPGraph>().get();
              QCPLegendItem* const row = placed
                                             ->addItem(std::unique_ptr<QCPLegendItem>(
                                                 new QCPPlottableLegendItem(placed, graph)))
                                             .get();
              buildLayoutPart(plot, scene, placed);
              // clearItems() in the legend's destructor deletes its rows while the legend is still
              // in the layout.
              scene.onDeath = [row](Hook& hook) { hook.on(row, &QObject::destroyed); };
          } },
        { QStringLiteral("QCPColorScale"),
          { "QCPLayout::remove", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              QCPColorScale* const scale = plot.add<QCPColorScale>(1, 0).get();
              QCPColorMap* const map = plot.add<QCPColorMap>().get();
              map->setColorScale(QCPHandle<QCPColorScale>(scale));
              buildLayoutPart(plot, scene, scale);
              // The scale detaches every user in its destructor, while it is still in the layout.
              scene.onDeath
                  = [map](Hook& hook) { hook.on(map, &QCPColorMapped::colorScaleChanged); };
          } },
        { QStringLiteral("QCPTextElement"),
          { "QCPLayout::remove", "QCPHandle::remove" },
          false,
          [](QCustomPlot& plot, Scene& scene)
          {
              buildLayoutPart(plot, scene,
                              plot.add<QCPTextElement>(1, 0, QStringLiteral("t")).get());
          } },
        { QStringLiteral("QCPLayoutGrid"),
          { "QCPLayout::remove", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              auto grid = std::unique_ptr<QCPLayoutGrid>(new QCPLayoutGrid);
              QCPLayoutGrid* const raw = grid.get();
              raw->addElement(0, 0,
                              std::unique_ptr<QCPLayoutElement>(
                                  new QCPTextElement(&plot, QStringLiteral("in"))));
              plot.plotLayout()->addElement(1, 0, std::move(grid));
              buildLayoutPart(plot, scene, raw);
              scene.onDeath = [raw](Hook& hook)
              {
                  // The grid clears its cells in its destructor: the text element it holds goes
                  // first, while the grid is still in the plot layout.
                  if (QCPLayoutElement* const held = raw->elementAt(0).get())
                      hook.on(held, &QObject::destroyed);
              };
          } },
        { QStringLiteral("QCPLayoutInset"),
          { "QCPLayout::remove", "QCPHandle::remove" },
          false,
          [](QCustomPlot& plot, Scene& scene)
          {
              auto inset = std::unique_ptr<QCPLayoutInset>(new QCPLayoutInset);
              QCPLayoutInset* const raw = inset.get();
              plot.plotLayout()->addElement(1, 0, std::move(inset));
              buildLayoutPart(plot, scene, raw);
          } },
        { QStringLiteral("QCPPolarArea"),
          { "QCPLayout::remove", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              QCPPolarArea* const area = plot.add<QCPPolarArea>(1, 0).get();
              buildLayoutPart(plot, scene, area);
              scene.onDeath = [area](Hook& hook)
              {
                  // The area deletes its radial axes in its destructor, while it is still in the
                  // layout.
                  if (auto axis = area->radialAxis(0))
                      hook.on(axis.get(), &QObject::destroyed);
              };
          } },

        // owners with no layout above them
        { QStringLiteral("QCPLayer"),
          { "QCustomPlot::removeLayer", "QCPHandle::remove" },
          false,
          [](QCustomPlot& plot, Scene& scene)
          {
              const auto layer = plot.addLayer(QStringLiteral("extra"));
              scene.object = layer.get();
              scene.paths = {
                  { QStringLiteral("QCustomPlot::removeLayer"),
                    [&plot, layer] { plot.removeLayer(layer); } },
                  { QStringLiteral("QCPHandle::remove"), [layer] { layer.remove(); } },
              };
              scene.removeThroughTheLibrary = [&plot, layer] { plot.removeLayer(layer); };
              scene.complaint = [&plot]
              {
                  if (plot.layer(QStringLiteral("extra")))
                      return QStringLiteral("the plot still has the layer");
                  return QString();
              };
          } },
        { QStringLiteral("QCPPlottableGroup"),
          { "QCustomPlot::removePlottableGroup", "QCPHandle::remove" },
          false,
          [](QCustomPlot& plot, Scene& scene)
          {
              const auto group = plot.addPlottableGroup(QStringLiteral("g"));
              scene.object = group.get();
              scene.paths = {
                  { QStringLiteral("QCustomPlot::removePlottableGroup"),
                    [&plot, group] { plot.removePlottableGroup(group); } },
                  { QStringLiteral("QCPHandle::remove"), [group] { group.remove(); } },
              };
              scene.removeThroughTheLibrary = [&plot, group] { plot.removePlottableGroup(group); };
              scene.complaint = [&plot]
              {
                  if (!plot.plottableGroups().isEmpty())
                      return stillListed(QStringLiteral("the plot"),
                                         int(plot.plottableGroups().size()));
                  return QString();
              };
          } },
        { QStringLiteral("QCPBarsGroup"),
          { "QCPHandle::remove" },
          false,
          [](QCustomPlot& plot, Scene& scene)
          {
              const auto group = plot.add<QCPBarsGroup>();
              scene.object = group.get();
              scene.paths
                  = { { QStringLiteral("QCPHandle::remove"), [group] { group.remove(); } } };
              scene.removeThroughTheLibrary = [group] { group.remove(); };
              scene.complaint = [] { return QString(); };
          } },
    };
    return table;
}

// Disconnects what the row connected before the plot goes away: those connections would otherwise
// reach the slot once the test body is gone.
struct DisconnectOnExit
{
    QList<QMetaObject::Connection>* connections;

    ~DisconnectOnExit()
    {
        for (const QMetaObject::Connection& connection : *connections)
            QObject::disconnect(connection);
    }
};
} // namespace

void TestTeardown::init()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
}

void TestTeardown::cleanup()
{
    qcp::setMisuseHandler(nullptr);
}

void TestTeardown::aRemovalAskedForWhileTheObjectDiesIsQuiet_data()
{
    QTest::addColumn<int>("row");
    QTest::addColumn<int>("path");
    QTest::addColumn<bool>("throughTheLibrary");

    const std::vector<Row>& table = teardownRows();
    for (int row = 0; row < int(table.size()); ++row)
    {
        const Row& spec = table[size_t(row)];
        for (int path = 0; path < int(spec.pathNames.size()); ++path)
        {
            const QString name = QStringLiteral("%1/%2").arg(spec.name, spec.pathNames[path]);
            QTest::newRow(qPrintable(name + QStringLiteral("/plain delete")))
                << row << path << false;
            QTest::newRow(qPrintable(name + QStringLiteral("/library removal")))
                << row << path << true;
        }
    }
}

void TestTeardown::aRemovalAskedForWhileTheObjectDiesIsQuiet()
{
    QFETCH(int, row);
    QFETCH(int, path);
    QFETCH(bool, throughTheLibrary);

    const Row& spec = teardownRows()[size_t(row)];

    QCustomPlot plot;
    Scene scene;
    spec.build(plot, scene);
    QVERIFY2(scene.object, "the row built nothing to destroy");
    QVERIFY2(scene.removeThroughTheLibrary, "the row has no library removal");
    QCOMPARE(scene.paths.size(), spec.pathNames.size());
    for (int i = 0; i < int(scene.paths.size()); ++i)
        QCOMPARE(scene.paths[i].name, spec.pathNames[i]);

    bool delivered = false;
    bool asked = false;
    const QPointer<QObject> object(scene.object);
    TeardownRelay relay;
    relay.delivered = &delivered;
    relay.alive = &object;
    relay.ask = [&asked, &scene, path]
    {
        if (asked)
            return;
        asked = true;
        scene.paths[path].ask();
    };

    QList<QMetaObject::Connection> connections;
    const DisconnectOnExit disconnect { &connections };
    Hook hook { &relay, &connections };

    connectEverySignal(scene.object, &relay, &connections);
    if (scene.onDeath)
        scene.onDeath(hook);

    if (throughTheLibrary)
        scene.removeThroughTheLibrary();
    else
        delete scene.object;

    QVERIFY2(object.isNull(), "the object is still there after its removal");
    QVERIFY2(delivered, "no signal of the object reached the slot");
    // The plain delete runs its signals inside the destructor. A removal through the library holds
    // some of them past the delete (a group's membersChanged): the object is gone by then, so the
    // slot asks nothing, and asking with a dead handle is the design the review left alone (M4).
    if (spec.reportsWhileDying && !throughTheLibrary)
        QVERIFY2(asked, "the slot never asked for the removal while the object was dying");
    if (!test_misuse::calls.empty())
    {
        const QString reported = QStringLiteral("the library reported \"%1\" from %2")
                                     .arg(QString::fromStdString(test_misuse::calls.front().what),
                                          QString::fromStdString(test_misuse::calls.front().where));
        QVERIFY2(false, qPrintable(reported));
    }
    if (scene.complaint)
    {
        const QString complaint = scene.complaint();
        QVERIFY2(complaint.isEmpty(), qPrintable(complaint));
    }
}
