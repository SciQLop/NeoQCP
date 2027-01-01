#include "test-teardown.h"
#include "../misuse-recorder.h"
#include "../retire-helper.h"

#include <QtTest/QtTest>

#include <concepts>
#include <functional>
#include <memory>
#include <type_traits>
#include <vector>

/*
  The table: one row per concrete type the user can make. Each row builds one of them in a plot,
  names every public path that removes or hands it out (take), and says which signal reaches a slot
  while the object is being destroyed. The test connects a slot to every signal the object itself
  emits - destroyed() excepted, because it runs from ~QObject once nothing of the object is left -
  and to the signal the row names, then ends the object three ways: a plain delete, the library's
  own removal, and a slot that deletes the plot while the object is dying.

  A slot that asks for the removal again finds the object on its way out: every path must answer
  quietly, and the owner must end up consistent. Nothing is patched per class here: a row that
  fails names the type and the path, and the one fix is the shared answer.
*/

namespace
{
using Ask = std::function<void()>;

// The removals that run a row's slot while the object is still alive (see Row::deletionWindows).
constexpr unsigned DuringLibraryRemoval = 1u;
constexpr unsigned DuringPlotDeletion = 2u;

// How the object under test is ended. The third ending deletes the plot while the object is still
// in it: the plot's own teardown is what kills the object, and every path the slot asks must find
// it dying and answer quietly instead of freeing it a second time. The fourth has the slot delete
// the plot: the object's destructor keeps running after the plot is freed, so every step of it that
// still needs the plot must find it gone rather than read it.
enum class Ending
{
    PlainDelete,
    LibraryRemoval,
    PlotDeletion,
    SlotDeletesThePlot,
    // The same, but the slot listens only to the signal the row names: the row's destructor gets
    // past the steps before that one with no plot left, which the first-signal ending never tests.
    SlotDeletesThePlotAtItsSignal,
    // A library removal runs the row's own death signal mid-call, and the slot there deletes the
    // plot: the removal path must not touch the plot again, and must still free the object.
    LibraryRemovalSlotDeletesThePlot,
};

// One public way to ask the library to remove or take the object under test.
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
        if (!QMetaMethod::fromSignal(signal).isValid())
            qFatal("a row hooked something that is not a signal");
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
    //! Takes the object out of the plot alive, for the taken-out ending. An object the plot only
    //! deletes is handed out by taking out the owner that holds it (the rect of an axis, the area
    //! of a radial axis), which afterTheObjectDied then deletes. Empty when no public call takes
    //! the type out (a layer, a group).
    std::function<QObject*()> takeOut;
    //! What must hold once it is gone, named after the path that ran; an empty string means
    //! "nothing to complain about".
    std::function<QString(const QString& path, bool asked)> complaint;
    //! Runs once the object is deleted and its complaint has been asked, still with the owner
    //! alive: the owner the taken-out ending took out of the plot (an axis rect, a polar area) goes
    //! here, since the row built it and the test does not hold it.
    std::function<void()> afterTheObjectDied;
};

// A scene with no plot in it: the object under test and the owner that held it. The plot-less
// ending deletes the object first, asks \a ownerIsClean (the owner must have let it go), then runs
// \a deleteTheOwner - the step that reads the freed pointer when the object stayed listed.
struct OwnerScene
{
    QObject* object = nullptr;
    std::function<QString()> ownerIsClean;
    std::function<void()> deleteTheOwner;
};

struct Row
{
    QString name;
    QStringList pathNames;
    //! Whether this type's destruction reaches a slot at all (see Scene::onDeath).
    bool reportsWhileDying = true;
    std::function<void(QCustomPlot&, Scene&)> build;
    //! Which removals run the slot while the object is still alive: DuringLibraryRemoval and
    //! DuringPlotDeletion, or neither. Some removals hold the report past the delete (a group's
    //! membersChanged after the plottable is gone), and then the slot finds the object dead and
    //! asks nothing.
    unsigned deletionWindows = 0;
    //! Builds the row's object with no plot at all, next to the owner that holds it. Empty for a
    //! type whose constructor takes a plot (a layer, a group).
    std::function<void(OwnerScene&)> buildWithoutAPlot = { };
    //! Whether that scene sets ownerIsClean: the object has an owner to answer for it with no plot
    //! anywhere, and the row runs under aDeletionWithoutAPlotLeavesItsOwnerClean. A row without one
    //! can only be asked for silence, and runs under aDeletionWithoutAPlotReportsNothing, which
    //! says so in its name.
    bool ownerWithoutAPlot = false;
    //! Whether the row's own death signal fires inside a library removal, so the slot on it can
    //! delete the plot mid-call (the intervals' label layer does).
    bool deathSignalRunsDuringRemoval = false;
};

// Every signal the object itself has, except destroyed(): that one runs from ~QObject, when the
// object's own parts are already gone, so nothing can be asked there. The others are windows
// before the destructor starts, or a library removal that runs ahead of it: the object still
// exists and the library must refuse a second removal. Inside the destructor the object's own
// signals are blocked (see QCPTeardown), so none of them reaches a slot from there. Each one
// reaches \a receiver's slot \a slot.
void connectEverySignal(QObject* object, QObject* receiver, const char* slot,
                        QList<QMetaObject::Connection>* into)
{
    const QMetaObject* const receiverMetaObject = receiver->metaObject();
    const QMetaMethod connection
        = receiverMetaObject->method(receiverMetaObject->indexOfSlot(slot));

    const QMetaObject* const metaObject = object->metaObject();
    for (int i = 0; i < metaObject->methodCount(); ++i)
    {
        const QMetaMethod signal = metaObject->method(i);
        if (signal.methodType() != QMetaMethod::Signal)
            continue;
        // destroyed() carries a QObject* parameter: match the name, not a parameterless signature.
        if (signal.methodSignature().startsWith(QByteArrayLiteral("destroyed(")))
            continue;
        into->append(QObject::connect(object, signal, receiver, connection, Qt::DirectConnection));
    }
}

// The plot's take() hands the object back whole: the taken-out ending's own path.
template <typename Handle>
std::function<QObject*()> plotTake(QCustomPlot& plot, Handle handle)
{
    return [&plot, handle]() -> QObject* { return plot.take(handle).release(); };
}

// The same for a layout part, which its layout gives away.
template <typename Handle>
std::function<QObject*()> layoutTake(QCPLayout* layout, Handle handle)
{
    return [layout, handle]() -> QObject* { return layout->take(handle).release(); };
}

QString stillListed(const QString& what, int count)
{
    return QStringLiteral("%1 still lists %2 of them").arg(what).arg(count);
}

// The public way to the index a layout holds \a element at: -1 once it left.
int layoutIndexOf(QCPLayout* layout, const QCPLayoutElement* element)
{
    // A plot whose teardown already deleted its layout offers none: nothing lists \a element there.
    if (!layout)
        return -1;
    for (int i = 0; i < layout->elementCount(); ++i)
        if (layout->elementAt(i).get() == element)
            return i;
    return -1;
}

// Every path a plottable has, and the complaint that the plot and its group let it go.
void plottablePaths(QCustomPlot& plot, Scene& scene, QCPPlottable* plottable,
                    QCPHandle<QCPPlottableGroup> group)
{
    scene.paths = {
        { QStringLiteral("QCustomPlot::removePlottable"),
          [&plot, plottable] { plot.removePlottable(QCPHandle<QCPPlottable>(plottable)); } },
        { QStringLiteral("QCPHandle::remove"),
          [plottable] { QCPHandle<QCPPlottable>(plottable).remove(); } },
        { QStringLiteral("QCPPlottableGroup::removeMember"),
          [group, plottable] { group->removeMember(QCPHandle<QCPPlottable>(plottable)); } },
        { QStringLiteral("QCustomPlot::take"),
          [&plot, plottable] { (void)plot.take(QCPHandle<QCPPlottable>(plottable)); } },
        { QStringLiteral("QCustomPlot::clearPlottables"), [&plot] { plot.clearPlottables(); } },
    };
    scene.removeThroughTheLibrary
        = [&plot, plottable] { plot.removePlottable(QCPHandle<QCPPlottable>(plottable)); };
    scene.takeOut = plotTake(plot, QCPHandle<QCPPlottable>(plottable));
    scene.complaint = [&plot, group](const QString&, bool)
    {
        if (plot.plottableCount() != 0)
            return stillListed(QStringLiteral("the plot"), plot.plottableCount());
        if (!group->members().isEmpty())
            return stillListed(QStringLiteral("the group"), int(group->members().size()));
        return QString();
    };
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
    plottablePaths(plot, scene, plottable, group);
    // A graph has one path of its own.
    if constexpr (std::derived_from<T, QCPGraph>)
    {
        scene.paths.append(
            { QStringLiteral("QCustomPlot::clearGraphs"), [&plot] { plot.clearGraphs(); } });
    }
    scene.onDeath
        = [group](Hook& hook) { hook.on(group.get(), &QCPPlottableGroup::membersChanged); };
}

// A colour-mapped plottable still counted by a colour scale. ~QCPColorMapped takes the plottable
// out of the scale's user list and tells the owning rect to re-measure its margin, and
// QCPColorScale::usersChanged() is a private function, not a signal: nothing in that body reaches a
// slot, so the row says so and proves every removal path stays quiet while the base destructor
// runs.
template <typename T>
void buildColourMapped(QCustomPlot& plot, Scene& scene)
{
    T* const plottable = plot.add<T>().get();
    QCPColorScale* const scale = plot.add<QCPColorScale>(1, 0).get();
    plottable->setColorScale(QCPHandle<QCPColorScale>(scale));

    scene.object = plottable;
    scene.paths = {
        { QStringLiteral("QCustomPlot::removePlottable"),
          [&plot, plottable] { plot.removePlottable(QCPHandle<QCPPlottable>(plottable)); } },
        { QStringLiteral("QCPHandle::remove"),
          [plottable] { QCPHandle<QCPPlottable>(plottable).remove(); } },
        { QStringLiteral("QCustomPlot::take"),
          [&plot, plottable] { (void)plot.take(QCPHandle<QCPPlottable>(plottable)); } },
        { QStringLiteral("QCustomPlot::clearPlottables"), [&plot] { plot.clearPlottables(); } },
    };
    scene.removeThroughTheLibrary
        = [&plot, plottable] { plot.removePlottable(QCPHandle<QCPPlottable>(plottable)); };
    scene.takeOut = plotTake(plot, QCPHandle<QCPPlottable>(plottable));
    scene.complaint = [&plot](const QString&, bool)
    {
        if (plot.plottableCount() != 0)
            return stillListed(QStringLiteral("the plot"), plot.plottableCount());
        return QString();
    };
}

// Bars have no dying window of their own: ~QCPBars lets its bars group go, and that
// barsGroupChanged is blocked at the source (teardown.h), so no slot hears it.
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
        { QStringLiteral("QCustomPlot::take"),
          [&plot, bars] { (void)plot.take(QCPHandle<QCPPlottable>(bars)); } },
        { QStringLiteral("QCustomPlot::clearPlottables"), [&plot] { plot.clearPlottables(); } },
    };
    scene.removeThroughTheLibrary
        = [&plot, bars] { plot.removePlottable(QCPHandle<QCPPlottable>(bars)); };
    scene.takeOut = plotTake(plot, QCPHandle<QCPPlottable>(bars));
    scene.complaint = [&plot](const QString&, bool)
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
        { QStringLiteral("QCustomPlot::take"),
          [&plot, item] { (void)plot.take(QCPHandle<QCPItem>(item)); } },
        { QStringLiteral("QCustomPlot::clearItems"), [&plot] { plot.clearItems(); } },
    };
    scene.onDeath = [follower](Hook& hook) { hook.on(follower, &QCPItem::changed); };
    scene.removeThroughTheLibrary = [&plot, item] { plot.removeItem(QCPHandle<QCPItem>(item)); };
    scene.takeOut = plotTake(plot, QCPHandle<QCPItem>(item));
    scene.complaint = [&plot](const QString& path, bool asked)
    {
        // clearItems() takes the follower with the item, when the slot ran it; every other path,
        // and a library removal that holds the report past the delete, leaves the follower.
        const int expected = asked && path == QStringLiteral("QCustomPlot::clearItems") ? 0 : 1;
        if (plot.itemCount() != expected)
            return QStringLiteral("the plot lists %1 items, not the %2 it should")
                .arg(plot.itemCount())
                .arg(expected);
        return QString();
    };
}

// An axis: its grid goes first in its destructor, and a slot on the grid's destroyed() finds the
// axis still listed and going away. Its own rect, so that the taken-out ending can hand out the
// owner - the plot never lists an axis itself - and delete it once the axis is gone.
void buildAxis(QCustomPlot& plot, Scene& scene)
{
    auto takenRect = std::make_shared<std::unique_ptr<QCPLayoutElement>>();
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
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
    scene.takeOut = [&plot, rect, axis, takenRect]() -> QObject*
    {
        *takenRect = plot.plotLayout()->take(QCPHandle<QCPLayoutElement>(rect));
        return axis;
    };
    scene.complaint = [rect, before](const QString&, bool)
    {
        if (rect->axisCount(QCPAxis::atTop) != before)
            return QStringLiteral("the rect lists %1 top axes, not the %2 it had")
                .arg(rect->axisCount(QCPAxis::atTop))
                .arg(before);
        return QString();
    };
    scene.afterTheObjectDied = [takenRect] { takenRect->reset(); };
}

// A layout part: every way the plot layout can remove or hand it out.
void buildLayoutPart(QCustomPlot& plot, Scene& scene, QCPLayoutElement* element)
{
    scene.object = element;
    scene.paths = {
        { QStringLiteral("QCPLayout::remove"),
          [&plot, element] { plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(element)); } },
        { QStringLiteral("QCPHandle::remove"),
          [element] { QCPHandle<QCPLayoutElement>(element).remove(); } },
        { QStringLiteral("QCPLayout::take"), [&plot, element]
          { (void)plot.plotLayout()->take(QCPHandle<QCPLayoutElement>(element)); } },
        { QStringLiteral("QCPLayout::takeAt"),
          [&plot, element]
          {
              // A part that left the layout before the slot runs (QCPAxisRect unparents itself
              // first) has no index to give: there is nothing to take, and nothing to report.
              QCPLayout* const layout = plot.plotLayout().get();
              if (const int index = layoutIndexOf(layout, element); index >= 0)
                  (void)layout->takeAt(index);
          } },
        { QStringLiteral("QCPLayout::removeAt"),
          [&plot, element]
          {
              QCPLayout* const layout = plot.plotLayout().get();
              if (const int index = layoutIndexOf(layout, element); index >= 0)
                  layout->removeAt(index);
          } },
        { QStringLiteral("QCPLayout::clear"), [&plot] { plot.plotLayout()->clear(); } },
    };
    scene.removeThroughTheLibrary
        = [&plot, element] { plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(element)); };
    scene.takeOut = layoutTake(plot.plotLayout().get(), QCPHandle<QCPLayoutElement>(element));
    scene.complaint = [&plot](const QString&, bool)
    {
        if (plot.plotLayout()->hasElement(1, 0))
            return QStringLiteral("the plot layout still holds the part at (1, 0)");
        return QString();
    };
}

// A plottable the caller makes with no plot and no axes: every step of its destructor that needs a
// plot must find none, and nothing may be reported.
template <typename T>
void plotlessPlottable(OwnerScene& scene)
{
    scene.object = new T;
}

// Bars in a bars group that never had a plot: the group is the owner that must have let them go
// (C1's site 4), and it is deleted after them.
void plotlessBars(OwnerScene& scene)
{
    auto* const group = new QCPBarsGroup(nullptr);
    auto* const bars = new QCPBars;
    bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group));
    scene.object = bars;
    scene.ownerIsClean = [group]
    {
        if (!group->bars().isEmpty())
            return stillListed(QStringLiteral("the bars group"), int(group->bars().size()));
        return QString();
    };
    scene.deleteTheOwner = [group] { delete group; };
}

// A colour-mapped plottable on a colour scale that never had a plot: ~QCPColorMapped leaves the
// scale's user list (C1's site 5), next to the scale the caller made.
template <typename T>
void plotlessColourMapped(OwnerScene& scene)
{
    auto* const scale = new QCPColorScale(nullptr);
    auto* const plottable = new T;
    plottable->setColorScale(QCPHandle<QCPColorScale>(scale));
    scene.object = plottable;
    scene.ownerIsClean = [scale]
    {
        if (!scale->users().isEmpty())
            return stillListed(QStringLiteral("the colour scale"), int(scale->users().size()));
        return QString();
    };
    scene.deleteTheOwner = [scale] { delete scale; };
}

// The same for an item: its positions and anchors are its own, no plot made them.
template <typename T>
void plotlessItem(OwnerScene& scene)
{
    scene.object = new T;
}

// A layout part in a layout that never joined a plot: deleting the part directly must leave the
// layout clean, and deleting the layout must not walk it.
void plotlessLayoutPart(OwnerScene& scene, QCPLayoutElement* element)
{
    auto* const layout = new QCPLayoutGrid;
    layout->addElement(0, 0, std::unique_ptr<QCPLayoutElement>(element));
    scene.object = element;
    scene.ownerIsClean = [layout]
    {
        if (layout->hasElement(0, 0))
            return QStringLiteral("the layout still holds the part at (0, 0)");
        return QString();
    };
    scene.deleteTheOwner = [layout] { delete layout; };
}

// An axis of a rect that never had a plot: the rect is the owner that must have let it go, and it
// is deleted after the axis - the step that frees it a second time when it stayed listed.
void plotlessAxis(OwnerScene& scene)
{
    auto* const rect = new QCPAxisRect(nullptr);
    const int before = rect->axisCount(QCPAxis::atTop);
    scene.object = rect->addAxis(QCPAxis::atTop).get();
    scene.ownerIsClean = [rect, before]
    {
        const int count = rect->axisCount(QCPAxis::atTop);
        if (count != before)
            return QStringLiteral("the rect lists %1 top axes, not the %2 it had")
                .arg(count)
                .arg(before);
        return QString();
    };
    scene.deleteTheOwner = [rect] { delete rect; };
}

// An axis linked to another of a rect that has no plot. linkTo() needs both axes to belong to a
// plot, so the pair is linked in one, the rect is then taken out alive, and the plot dies: the rect
// is the owner that must have let the source go, and the partner must not reach the freed axis.
void plotlessLinkedAxis(OwnerScene& scene)
{
    auto taken = std::make_shared<std::unique_ptr<QCPLayoutElement>>();
    QPointer<QCPAxis> source;
    int before = 0;
    {
        QCustomPlot plot;
        QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
        before = rect->axisCount(QCPAxis::atBottom);
        QCPAxis* const user = rect->axis(QCPAxis::atBottom).get();
        source = rect->addAxis(QCPAxis::atBottom).get();
        user->linkTo(QCPHandle<QCPAxisBase>(source));
        QVERIFY2(user->linkSource(), "the partner did not take the link");
        *taken = plot.plotLayout()->take(QCPHandle<QCPLayoutElement>(rect));
    }
    auto* const rect = static_cast<QCPAxisRect*>(taken->get());
    QVERIFY2(rect->axis(QCPAxis::atBottom).get()->linkSource(),
             "the link did not survive its plot");
    scene.object = source;
    scene.ownerIsClean = [rect, before]
    {
        const int count = rect->axisCount(QCPAxis::atBottom);
        if (count != before)
            return QStringLiteral("the rect lists %1 bottom axes, not the %2 it had")
                .arg(count)
                .arg(before);
        return QString();
    };
    scene.deleteTheOwner = [taken] { taken->reset(); };
}

// A radial axis of a polar area that never had a plot: the area deletes it again with itself
// unless it left the area's list.
void plotlessRadialAxis(OwnerScene& scene)
{
    auto* const area = new QCPPolarArea(nullptr);
    scene.object = area->radialAxis(0).get();
    scene.ownerIsClean = [area]
    {
        if (area->radialAxisCount() != 0)
            return stillListed(QStringLiteral("the area"), area->radialAxisCount());
        return QString();
    };
    scene.deleteTheOwner = [area] { delete area; };
}

// An intervals on a lane layout it does not own, with two bars stacked in one lane: the layout
// must stop asking for the extra row when the plottable goes, whether or not it ever had a plot.
qcp::intervals::Columns twoBarsInOneLane(QCPLaneLayout& layout)
{
    qcp::intervals::Columns columns;
    const int lane = layout.laneIndex(QStringLiteral("A"));
    columns.start = { 0.0, 0.5 };
    columns.stop = { 1.0, 1.5 };
    columns.lane = { lane, lane };
    columns.category.assign(columns.start.size(), 0);
    columns.ids = { 1, 2 };
    return columns;
}

void plotlessIntervals(OwnerScene& scene)
{
    auto* const layout = new QCPLaneLayout;
    auto* const intervals = new QCPIntervals(QCPHandle<QCPLaneLayout>(layout));
    intervals->setStackMode(QCPIntervals::StackMode::Time);
    intervals->setData(twoBarsInOneLane(*layout));
    scene.object = intervals;
    scene.ownerIsClean = [layout]
    {
        const qsizetype rows = layout->totalRows();
        if (rows != 1)
            return QStringLiteral("the lane layout asks %1 rows, not 1").arg(rows);
        return QString();
    };
    scene.deleteTheOwner = [layout] { delete layout; };
}

// A rect of a layout that never had a plot: the rect's own parts must go with it, and the layout
// must let it go.
void plotlessAxisRect(OwnerScene& scene)
{
    auto* const rect = new QCPAxisRect(nullptr);
    const QPointer<QCPAxis> bottom(rect->axis(QCPAxis::atBottom).get());
    auto* const layout = new QCPLayoutGrid;
    layout->addElement(0, 0, std::unique_ptr<QCPLayoutElement>(rect));
    scene.object = rect;
    scene.ownerIsClean = [layout, bottom]
    {
        if (layout->hasElement(0, 0))
            return QStringLiteral("the layout still holds the rect at (0, 0)");
        if (!bottom.isNull())
            return QStringLiteral("the rect's bottom axis outlived the rect");
        return QString();
    };
    scene.deleteTheOwner = [layout] { delete layout; };
}

// A colour scale that never had a plot: its bar and colour axis are its own QObject children, so
// they die with it whatever its destructor does. Nothing here can tell two versions apart: the row
// asks only for silence.
void plotlessColorScale(OwnerScene& scene)
{
    scene.object = new QCPColorScale(nullptr);
}

const std::vector<Row>& teardownRows()
{
    static const std::vector<Row> table = {
        // plottables
        { QStringLiteral("QCPGraph"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables", "QCustomPlot::clearGraphs" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPGraph>(plot, scene); },
          0u,
          plotlessPlottable<QCPGraph> },
        { QStringLiteral("QCPCurve"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPCurve>(plot, scene); },
          0u,
          plotlessPlottable<QCPCurve> },
        { QStringLiteral("QCPBars"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPBarsGroup::remove",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          false,
          [](QCustomPlot& plot, Scene& scene) { buildBars(plot, scene); },
          0u,
          plotlessBars,
          true },
        { QStringLiteral("QCPFinancial"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPFinancial>(plot, scene); },
          0u,
          plotlessPlottable<QCPFinancial> },
        { QStringLiteral("QCPStatisticalBox"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPStatisticalBox>(plot, scene); },
          0u,
          plotlessPlottable<QCPStatisticalBox> },
        { QStringLiteral("QCPStackedAreas"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPStackedAreas>(plot, scene); },
          0u,
          plotlessPlottable<QCPStackedAreas> },
        { QStringLiteral("QCPEvents"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPEvents>(plot, scene); },
          0u,
          plotlessPlottable<QCPEvents> },
        { QStringLiteral("QCPBubbles"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPBubbles>(plot, scene); },
          0u,
          plotlessPlottable<QCPBubbles> },
        { QStringLiteral("QCPViolin"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPViolin>(plot, scene); },
          0u,
          plotlessPlottable<QCPViolin> },
        { QStringLiteral("QCPVectorField"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPVectorField>(plot, scene); },
          0u,
          plotlessPlottable<QCPVectorField> },
        { QStringLiteral("QCPStreamlines"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPStreamlines>(plot, scene); },
          0u,
          plotlessPlottable<QCPStreamlines> },
        { QStringLiteral("QCPHexbin"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPHexbin>(plot, scene); },
          0u,
          plotlessPlottable<QCPHexbin> },
        { QStringLiteral("QCPTriangleMap"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPTriangleMap>(plot, scene); },
          0u,
          plotlessPlottable<QCPTriangleMap> },
        { QStringLiteral("QCPPolarColorMap"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPPolarColorMap>(plot, scene); },
          0u,
          plotlessPlottable<QCPPolarColorMap> },
        { QStringLiteral("QCPPolarBars"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPPolarBars>(plot, scene); },
          0u,
          plotlessPlottable<QCPPolarBars> },
        { QStringLiteral("QCPColorMap"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPColorMap>(plot, scene); },
          0u,
          plotlessPlottable<QCPColorMap> },
        { QStringLiteral("QCPHistogram"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPHistogram>(plot, scene); },
          0u,
          plotlessPlottable<QCPHistogram> },
        { QStringLiteral("QCPHistogram2D"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPHistogram2D>(plot, scene); },
          0u,
          plotlessPlottable<QCPHistogram2D> },
        { QStringLiteral("QCPWaterfallGraph"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables", "QCustomPlot::clearGraphs" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPWaterfallGraph>(plot, scene); },
          0u,
          plotlessPlottable<QCPWaterfallGraph> },
        { QStringLiteral("QCPErrorBars"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPErrorBars>(plot, scene); },
          0u,
          plotlessPlottable<QCPErrorBars> },
        { QStringLiteral("QCPFillBetween"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPFillBetween>(plot, scene); },
          0u,
          plotlessPlottable<QCPFillBetween> },
        { QStringLiteral("QCPIntervals"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildPlottable<QCPIntervals>(plot, scene); },
          0u,
          plotlessPlottable<QCPIntervals> },
        // The layout is the caller's, not the plottable's private one: take() unparents the
        // plottable, and only its destructor can drop the rows it asked the layout for.
        { QStringLiteral("QCPIntervals (a caller's lane layout)"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          false,
          [](QCustomPlot& plot, Scene& scene)
          {
              auto layout = plot.add<QCPLaneLayout>();
              QCPIntervals* const intervals = plot.add<QCPIntervals>(layout).get();
              intervals->setStackMode(QCPIntervals::StackMode::Time);
              intervals->setData(twoBarsInOneLane(*layout.get()));
              const auto group = plot.addPlottableGroup(QStringLiteral("g"));
              group->addMember(QCPHandle<QCPPlottable>(intervals));
              scene.object = intervals;
              plottablePaths(plot, scene, intervals, group);
              scene.complaint = [&plot, layout, group](const QString&, bool)
              {
                  if (plot.plottableCount() != 0)
                      return stillListed(QStringLiteral("the plot"), plot.plottableCount());
                  if (!group->members().isEmpty())
                      return stillListed(QStringLiteral("the group"), int(group->members().size()));
                  const qsizetype rows = layout->totalRows();
                  if (rows != 1)
                      return QStringLiteral("the lane layout asks %1 rows, not 1").arg(rows);
                  return QString();
              };
          },
          0u,
          plotlessIntervals,
          true },
        { QStringLiteral("QCPPolarGraph"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCPPlottableGroup::removeMember",
            "QCustomPlot::take", "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              // A polar graph needs a polar area: the plot refuses to build one on its own.
              auto area = plot.add<QCPPolarArea>(1, 0);
              QCPPolarGraph* const graph = area.add<QCPPolarGraph>().get();
              const auto group = plot.addPlottableGroup(QStringLiteral("g"));
              group->addMember(QCPHandle<QCPPlottable>(graph));
              scene.object = graph;
              plottablePaths(plot, scene, graph, group);
              scene.onDeath = [group](Hook& hook)
              { hook.on(group.get(), &QCPPlottableGroup::membersChanged); };
          },
          0u,
          plotlessPlottable<QCPPolarGraph> },

        // plottables whose base destructor still talks to a colour scale
        { QStringLiteral("QCPGraph (a colour scale user)"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearPlottables" },
          false,
          [](QCustomPlot& plot, Scene& scene) { buildColourMapped<QCPGraph>(plot, scene); },
          0u,
          plotlessColourMapped<QCPGraph>,
          true },
        { QStringLiteral("QCPCurve (a colour scale user)"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearPlottables" },
          false,
          [](QCustomPlot& plot, Scene& scene) { buildColourMapped<QCPCurve>(plot, scene); },
          0u,
          plotlessColourMapped<QCPCurve>,
          true },
        { QStringLiteral("QCPColorMap (a colour scale user)"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearPlottables" },
          false,
          [](QCustomPlot& plot, Scene& scene) { buildColourMapped<QCPColorMap>(plot, scene); },
          0u,
          plotlessColourMapped<QCPColorMap>,
          true },
        { QStringLiteral("QCPHistogram2D (a colour scale user)"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearPlottables" },
          false,
          [](QCustomPlot& plot, Scene& scene) { buildColourMapped<QCPHistogram2D>(plot, scene); },
          0u,
          plotlessColourMapped<QCPHistogram2D>,
          true },
        { QStringLiteral("QCPWaterfallGraph (a colour scale user)"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearPlottables" },
          false,
          [](QCustomPlot& plot, Scene& scene)
          { buildColourMapped<QCPWaterfallGraph>(plot, scene); },
          0u,
          plotlessColourMapped<QCPWaterfallGraph>,
          true },
        // ~QCPFillBetween detaches its lines: removeDependent() and QObject::disconnect() reach no
        // slot, so this row cannot show a window and says so. The guard in that destructor is kept
        // for the one rule (see check-old-idioms), not because a slot can run there.
        { QStringLiteral("QCPFillBetween (its lines)"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearPlottables" },
          false,
          [](QCustomPlot& plot, Scene& scene)
          {
              QCPFillBetween* const fill = plot.add<QCPFillBetween>().get();
              QCPGraph* const first = plot.add<QCPGraph>().get();
              QCPGraph* const second = plot.add<QCPGraph>().get();
              fill->setLines(QCPHandle<QCPGraph>(first), 0, QCPHandle<QCPGraph>(second), 0);
              scene.object = fill;
              scene.paths = {
                  { QStringLiteral("QCustomPlot::removePlottable"),
                    [&plot, fill] { plot.removePlottable(QCPHandle<QCPPlottable>(fill)); } },
                  { QStringLiteral("QCPHandle::remove"),
                    [fill] { QCPHandle<QCPPlottable>(fill).remove(); } },
                  { QStringLiteral("QCustomPlot::take"),
                    [&plot, fill] { (void)plot.take(QCPHandle<QCPPlottable>(fill)); } },
                  { QStringLiteral("QCustomPlot::clearPlottables"),
                    [&plot] { plot.clearPlottables(); } },
              };
              scene.removeThroughTheLibrary
                  = [&plot, fill] { plot.removePlottable(QCPHandle<QCPPlottable>(fill)); };
              scene.takeOut = plotTake(plot, QCPHandle<QCPPlottable>(fill));
              scene.complaint = [&plot](const QString&, bool)
              {
                  // No slot runs for this row: the fill goes alone, its two lines stay.
                  const int expected = 2;
                  if (plot.plottableCount() != expected)
                      return QStringLiteral("the plot lists %1 plottables, not %2")
                          .arg(plot.plottableCount())
                          .arg(expected);
                  return QString();
              };
          },
          0u,
          plotlessPlottable<QCPFillBetween> },
        // ~QCPIntervals deletes its label layer and drops its lane rows: both reach a slot from its
        // own destructor body.
        { QStringLiteral("QCPIntervals (its labels)"),
          { "QCustomPlot::removePlottable", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearPlottables" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              QCPIntervals* const intervals = plot.add<QCPIntervals>().get();
              QCPLayer* const labelLayer = intervals->labelLayer().get();
              scene.object = intervals;
              scene.paths = {
                  { QStringLiteral("QCustomPlot::removePlottable"), [&plot, intervals]
                    { plot.removePlottable(QCPHandle<QCPPlottable>(intervals)); } },
                  { QStringLiteral("QCPHandle::remove"),
                    [intervals] { QCPHandle<QCPPlottable>(intervals).remove(); } },
                  { QStringLiteral("QCustomPlot::take"),
                    [&plot, intervals] { (void)plot.take(QCPHandle<QCPPlottable>(intervals)); } },
                  { QStringLiteral("QCustomPlot::clearPlottables"),
                    [&plot] { plot.clearPlottables(); } },
              };
              // ~QCPIntervals deletes the layerable that draws its labels; its destroyed() reaches
              // a slot while the plottable is still listed. The layerable is a QObject child of the
              // plot, found by the layer it draws on.
              scene.onDeath = [&plot, labelLayer](Hook& hook)
              {
                  if (!labelLayer)
                      return;
                  const auto layerables = plot.findChildren<QCPLayerable*>();
                  for (QCPLayerable* layerable : layerables)
                      if (layerable->layer() == labelLayer)
                          hook.on(layerable, &QObject::destroyed);
              };
              scene.removeThroughTheLibrary = [&plot, intervals]
              { plot.removePlottable(QCPHandle<QCPPlottable>(intervals)); };
              scene.takeOut = plotTake(plot, QCPHandle<QCPPlottable>(intervals));
              scene.complaint = [&plot](const QString&, bool)
              {
                  if (plot.plottableCount() != 0)
                      return stillListed(QStringLiteral("the plot"), plot.plottableCount());
                  return QString();
              };
          },
          DuringLibraryRemoval | DuringPlotDeletion,
          plotlessPlottable<QCPIntervals>,
          false,
          true },

        // items
        { QStringLiteral("QCPItemText"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemText>().get(), &QCPItemText::position); },
          0u,
          plotlessItem<QCPItemText> },
        { QStringLiteral("QCPItemRichText"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemRichText>().get(), &QCPItemText::position); },
          0u,
          plotlessItem<QCPItemRichText> },
        { QStringLiteral("QCPItemLine"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemLine>().get(), &QCPItemLine::start); },
          0u,
          plotlessItem<QCPItemLine> },
        { QStringLiteral("QCPItemStraightLine"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              buildItem(plot, scene, plot.add<QCPItemStraightLine>().get(),
                        &QCPItemStraightLine::point1);
          },
          0u,
          plotlessItem<QCPItemStraightLine> },
        { QStringLiteral("QCPItemCurve"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemCurve>().get(), &QCPItemCurve::start); },
          0u,
          plotlessItem<QCPItemCurve> },
        { QStringLiteral("QCPItemRect"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemRect>().get(), &QCPItemRect::topLeft); },
          0u,
          plotlessItem<QCPItemRect> },
        { QStringLiteral("QCPItemEllipse"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemEllipse>().get(), &QCPItemEllipse::topLeft); },
          0u,
          plotlessItem<QCPItemEllipse> },
        { QStringLiteral("QCPItemPixmap"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemPixmap>().get(), &QCPItemPixmap::topLeft); },
          0u,
          plotlessItem<QCPItemPixmap> },
        { QStringLiteral("QCPItemBracket"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemBracket>().get(), &QCPItemBracket::left); },
          0u,
          plotlessItem<QCPItemBracket> },
        { QStringLiteral("QCPItemTracer"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemTracer>().get(), &QCPItemTracer::position); },
          0u,
          plotlessItem<QCPItemTracer> },
        { QStringLiteral("QCPItemAnnotation"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              buildItem(plot, scene, plot.add<QCPItemAnnotation>().get(),
                        &QCPItemAnnotation::position);
          },
          0u,
          plotlessItem<QCPItemAnnotation> },
        { QStringLiteral("QCPItemSpan"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              buildItem(plot, scene, plot.add<QCPItemSpan>(Qt::Horizontal).get(),
                        &QCPItemSpan::lowerEdge);
          },
          0u,
          [](OwnerScene& scene) { scene.object = new QCPItemSpan(Qt::Horizontal); } },
        { QStringLiteral("QCPItemRSpan"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemRSpan>().get(), &QCPItemRSpan::leftEdge); },
          0u,
          plotlessItem<QCPItemRSpan> },
        // The zoom indicator keeps its positions private and its destructor reports nothing: no
        // slot runs while it dies, so its run only proves the plain delete and the removal stay
        // quiet.
        { QStringLiteral("QCPItemZoomIndicator"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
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
                  { QStringLiteral("QCustomPlot::take"),
                    [&plot, item] { (void)plot.take(QCPHandle<QCPItem>(item)); } },
                  { QStringLiteral("QCustomPlot::clearItems"), [&plot] { plot.clearItems(); } },
              };
              scene.removeThroughTheLibrary
                  = [&plot, item] { plot.removeItem(QCPHandle<QCPItem>(item)); };
              scene.takeOut = plotTake(plot, QCPHandle<QCPItem>(item));
              scene.complaint = [&plot](const QString&, bool)
              {
                  if (plot.itemCount() != 0)
                      return stillListed(QStringLiteral("the plot"), plot.itemCount());
                  return QString();
              };
          },
          0u,
          plotlessItem<QCPItemZoomIndicator> },
        // The crosshair has no positions: as the zoom indicator.
        { QStringLiteral("QCPItemCrosshair"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          false,
          [](QCustomPlot& plot, Scene& scene)
          {
              QCPItem* const item = plot.add<QCPItemCrosshair>().get();
              scene.object = item;
              scene.paths = {
                  { QStringLiteral("QCustomPlot::removeItem"),
                    [&plot, item] { plot.removeItem(QCPHandle<QCPItem>(item)); } },
                  { QStringLiteral("QCPHandle::remove"),
                    [item] { QCPHandle<QCPItem>(item).remove(); } },
                  { QStringLiteral("QCustomPlot::take"),
                    [&plot, item] { (void)plot.take(QCPHandle<QCPItem>(item)); } },
                  { QStringLiteral("QCustomPlot::clearItems"), [&plot] { plot.clearItems(); } },
              };
              scene.removeThroughTheLibrary
                  = [&plot, item] { plot.removeItem(QCPHandle<QCPItem>(item)); };
              scene.takeOut = plotTake(plot, QCPHandle<QCPItem>(item));
              scene.complaint = [&plot](const QString&, bool)
              {
                  if (plot.itemCount() != 0)
                      return stillListed(QStringLiteral("the plot"), plot.itemCount());
                  return QString();
              };
          },
          0u,
          plotlessItem<QCPItemCrosshair> },
        { QStringLiteral("QCPItemAxisTag"),
          { "QCustomPlot::removeItem", "QCPHandle::remove", "QCustomPlot::take",
            "QCustomPlot::clearItems" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          { buildItem(plot, scene, plot.add<QCPItemAxisTag>().get(), &QCPItemAxisTag::position); },
          0u,
          plotlessItem<QCPItemAxisTag> },

        // axes
        { QStringLiteral("QCPAxis"),
          { "QCPAxisRect::removeAxis", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene) { buildAxis(plot, scene); },
          DuringLibraryRemoval | DuringPlotDeletion,
          plotlessAxis,
          true },
        // The P1 window: a linked partner reports through its system while the link's source lets
        // go, and that report is deferred to the end of detachLinks, before the source axis leaves
        // its rect. Removing the source there is not a mistake.
        { QStringLiteral("QCPAxis (a linked partner)"),
          { "QCPAxisRect::removeAxis", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              auto takenRect = std::make_shared<std::unique_ptr<QCPLayoutElement>>();
              QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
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
              scene.removeThroughTheLibrary
                  = [rect, source] { rect->removeAxis(QCPHandle<QCPAxis>(source)); };
              scene.complaint = [rect, before](const QString&, bool)
              {
                  if (rect->axisCount(QCPAxis::atBottom) != before)
                      return QStringLiteral("the rect lists %1 bottom axes, not the %2 it had")
                          .arg(rect->axisCount(QCPAxis::atBottom))
                          .arg(before);
                  return QString();
              };
              scene.takeOut = [&plot, rect, source, takenRect]() -> QObject*
              {
                  *takenRect = plot.plotLayout()->take(QCPHandle<QCPLayoutElement>(rect));
                  return source;
              };
              scene.afterTheObjectDied = [takenRect] { takenRect->reset(); };
          },
          0u,
          plotlessLinkedAxis,
          true },
        { QStringLiteral("QCPPolarAxisRadial"),
          { "QCPPolarArea::removeRadialAxis" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              auto takenArea = std::make_shared<std::unique_ptr<QCPLayoutElement>>();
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
              scene.complaint = [area](const QString&, bool)
              {
                  if (area->radialAxisCount() != 0)
                      return stillListed(QStringLiteral("the area"), area->radialAxisCount());
                  return QString();
              };
              // The brief's scenario: the area - what the plot holds - is taken out, the axis is
              // deleted, and the area goes after it, with the plot still alive.
              scene.takeOut = [&plot, area, axis, takenArea]() -> QObject*
              {
                  *takenArea = plot.plotLayout()->take(QCPHandle<QCPLayoutElement>(area.get()));
                  return axis;
              };
              scene.afterTheObjectDied = [takenArea] { takenArea->reset(); };
          },
          0u,
          plotlessRadialAxis,
          true },
        // The angular axis has no removal of its own: QCPHandle<QCPPolarAxisAngular> is not
        // Removable, and no public call takes one. It dies with its area, and the QCPPolarArea row
        // removes the area from a slot its own destruction runs. Not a row in its place: the brief
        // asks each row to remove the object the row built.

        // layout parts
        { QStringLiteral("QCPAxisRect"),
          { "QCPLayout::remove", "QCPHandle::remove", "QCPLayout::take", "QCPLayout::takeAt",
            "QCPLayout::removeAt", "QCPLayout::clear" },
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
          },
          DuringLibraryRemoval | DuringPlotDeletion,
          plotlessAxisRect,
          true },
        { QStringLiteral("QCPLegend"),
          { "QCPLayout::remove", "QCPHandle::remove", "QCPLayout::take", "QCPLayout::takeAt",
            "QCPLayout::removeAt", "QCPLayout::clear" },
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
          },
          DuringLibraryRemoval | DuringPlotDeletion,
          [](OwnerScene& scene)
          {
              // A row in the legend: its destructor drops the row before it lets the legend go.
              auto* const legend = new QCPLegend;
              auto* const graph = new QCPGraph;
              legend->addItem(
                  std::unique_ptr<QCPLegendItem>(new QCPPlottableLegendItem(legend, graph)));
              plotlessLayoutPart(scene, legend);
          },
          true },
        { QStringLiteral("QCPColorScale"),
          { "QCPLayout::remove", "QCPHandle::remove", "QCPLayout::take", "QCPLayout::takeAt",
            "QCPLayout::removeAt", "QCPLayout::clear" },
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
          },
          DuringLibraryRemoval,
          plotlessColorScale },
        { QStringLiteral("QCPTextElement"),
          { "QCPLayout::remove", "QCPHandle::remove", "QCPLayout::take", "QCPLayout::takeAt",
            "QCPLayout::removeAt", "QCPLayout::clear" },
          false,
          [](QCustomPlot& plot, Scene& scene)
          {
              buildLayoutPart(plot, scene,
                              plot.add<QCPTextElement>(1, 0, QStringLiteral("t")).get());
          },
          0u,
          [](OwnerScene& scene)
          { plotlessLayoutPart(scene, new QCPTextElement(nullptr, QStringLiteral("t"))); },
          true },
        { QStringLiteral("QCPLayoutGrid"),
          { "QCPLayout::remove", "QCPHandle::remove", "QCPLayout::take", "QCPLayout::takeAt",
            "QCPLayout::removeAt", "QCPLayout::clear" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              auto grid = std::unique_ptr<QCPLayoutGrid>(new QCPLayoutGrid);
              QCPLayoutGrid* const raw = grid.get();
              // Attached to the plot first: a grid with no plot refuses an element that names one.
              QVERIFY(plot.plotLayout()->addElement(1, 0, std::move(grid)));
              raw->addElement(0, 0,
                              std::unique_ptr<QCPLayoutElement>(
                                  new QCPTextElement(&plot, QStringLiteral("in"))));
              // A second cell: clear() drops the last one first, so the slot runs while one cell
              // is still to be released.
              QCPLayoutElement* const second = new QCPTextElement(&plot, QStringLiteral("in2"));
              raw->addElement(0, 1, std::unique_ptr<QCPLayoutElement>(second));
              buildLayoutPart(plot, scene, raw);
              scene.onDeath = [second](Hook& hook) { hook.on(second, &QObject::destroyed); };
          },
          DuringLibraryRemoval | DuringPlotDeletion,
          [](OwnerScene& scene)
          {
              auto* const grid = new QCPLayoutGrid;
              grid->addElement(0, 0,
                               std::unique_ptr<QCPLayoutElement>(
                                   new QCPTextElement(nullptr, QStringLiteral("in"))));
              plotlessLayoutPart(scene, grid);
          },
          true },
        { QStringLiteral("QCPLayoutInset"),
          { "QCPLayout::remove", "QCPHandle::remove", "QCPLayout::take", "QCPLayout::takeAt",
            "QCPLayout::removeAt", "QCPLayout::clear" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              auto inset = std::unique_ptr<QCPLayoutInset>(new QCPLayoutInset);
              QCPLayoutInset* const raw = inset.get();
              // Attached to the plot first: an inset with no plot refuses an element that names one.
              QVERIFY(plot.plotLayout()->addElement(1, 0, std::move(inset)));
              raw->addElement(std::unique_ptr<QCPLayoutElement>(
                                  new QCPTextElement(&plot, QStringLiteral("in"))),
                              Qt::AlignCenter);
              // A second element: clear() drops the last one first, so the slot runs while one is
              // still to be released.
              QCPLayoutElement* const second = new QCPTextElement(&plot, QStringLiteral("in2"));
              raw->addElement(std::unique_ptr<QCPLayoutElement>(second), Qt::AlignTop);
              buildLayoutPart(plot, scene, raw);
              // The inset clears its elements in its destructor, one at a time.
              scene.onDeath = [second](Hook& hook) { hook.on(second, &QObject::destroyed); };
          },
          DuringLibraryRemoval | DuringPlotDeletion,
          [](OwnerScene& scene)
          {
              auto* const inset = new QCPLayoutInset;
              inset->addElement(std::unique_ptr<QCPLayoutElement>(
                                    new QCPTextElement(nullptr, QStringLiteral("in"))),
                                Qt::AlignCenter);
              plotlessLayoutPart(scene, inset);
          },
          true },
        { QStringLiteral("QCPPolarArea"),
          { "QCPLayout::remove", "QCPHandle::remove", "QCPLayout::take", "QCPLayout::takeAt",
            "QCPLayout::removeAt", "QCPLayout::clear" },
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
          },
          DuringLibraryRemoval | DuringPlotDeletion,
          [](OwnerScene& scene) { plotlessLayoutPart(scene, new QCPPolarArea(nullptr)); },
          true },

        // owners with no layout above them
        { QStringLiteral("QCPLayer"),
          { "QCustomPlot::removeLayer", "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              const auto layer = plot.addLayer(QStringLiteral("extra"));
              // A layerable on it: ~QCPLayer moves its children off one at a time, and the
              // child's layerChanged reaches a slot while the layer is still listed.
              QCPGraph* const child = plot.add<QCPGraph>().get();
              child->setLayer(layer);
              scene.object = layer.get();
              scene.paths = {
                  { QStringLiteral("QCustomPlot::removeLayer"),
                    [&plot, layer] { plot.removeLayer(layer); } },
                  { QStringLiteral("QCPHandle::remove"), [layer] { layer.remove(); } },
              };
              // Moving the child off the dying layer emits its layerChanged, which is delivered
              // when the destructor's emission scope closes.
              scene.onDeath = [child](Hook& hook) { hook.on(child, &QCPLayerable::layerChanged); };
              scene.removeThroughTheLibrary = [&plot, layer] { plot.removeLayer(layer); };
              scene.complaint = [&plot](const QString&, bool)
              {
                  if (plot.layer(QStringLiteral("extra")))
                      return QStringLiteral("the plot still has the layer");
                  return QString();
              };
          },
          0 },
        { QStringLiteral("QCPPlottableGroup"),
          { "QCustomPlot::removePlottableGroup", "QCPHandle::remove" },
          // A plain delete of the group runs no user slot: its legend row leaves at once and is
          // freed by the event loop, so the row's destroyed() reaches the slot after the group is
          // gone. The plot's own teardown is the exception: it frees the row inside its death path,
          // while the group still lives, so the slot runs then (deletionWindows below).
          false,
          [](QCustomPlot& plot, Scene& scene)
          {
              const auto group = plot.addPlottableGroup(QStringLiteral("g"));
              // A member, so the group has a legend row: leaveThePlot() removes that row before it
              // detaches the member. The detach is silent.
              group->addMember(QCPHandle<QCPPlottable>(plot.add<QCPGraph>().get()));
              scene.object = group.get();
              scene.paths = {
                  { QStringLiteral("QCustomPlot::removePlottableGroup"),
                    [&plot, group] { plot.removePlottableGroup(group); } },
                  { QStringLiteral("QCPHandle::remove"), [group] { group.remove(); } },
              };
              QCPPlottableGroupLegendItem* row = nullptr;
              if (QCPLegend* const legend = plot.legend)
                  for (int i = 0; i < legend->itemCount() && !row; ++i)
                      row = qobject_cast<QCPPlottableGroupLegendItem*>(legend->item(i).get());
              scene.onDeath = [row](Hook& hook)
              {
                  if (row)
                      hook.on(row, &QObject::destroyed);
              };
              scene.removeThroughTheLibrary = [&plot, group] { plot.removePlottableGroup(group); };
              scene.complaint = [&plot](const QString&, bool)
              {
                  if (!plot.plottableGroups().isEmpty())
                      return stillListed(QStringLiteral("the plot"),
                                         int(plot.plottableGroups().size()));
                  return QString();
              };
          },
          DuringPlotDeletion },
        { QStringLiteral("QCPBarsGroup"),
          { "QCPHandle::remove" },
          true,
          [](QCustomPlot& plot, Scene& scene)
          {
              const auto group = plot.add<QCPBarsGroup>();
              // A member: ~QCPBarsGroup clears them, and barsGroupChanged reaches a slot while the
              // group is still listed.
              QCPBars* const bars = plot.add<QCPBars>().get();
              bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group.get()));
              scene.object = group.get();
              scene.paths
                  = { { QStringLiteral("QCPHandle::remove"), [group] { group.remove(); } } };
              scene.onDeath = [bars](Hook& hook) { hook.on(bars, &QCPBars::barsGroupChanged); };
              scene.removeThroughTheLibrary = [group] { group.remove(); };
              scene.complaint = [](const QString&, bool) { return QString(); };
          },
          DuringLibraryRemoval },
    };
    return table;
}

namespace
{
    //! A grid that counts the tidies it is asked for: the test reads the count, not the cells.
    struct WitnessGrid : QCPLayoutGrid
    {
        int simplifyCalls = 0;

        //! initializeParentPlot is protected: the witness lends its grid a plot the way a layout
        //! join does, without owning anything in it.
        void join(QCustomPlot* plot) { initializeParentPlot(plot); }

        void simplify() override
        {
            ++simplifyCalls;
            QCPLayoutGrid::simplify();
        }
    };
} // namespace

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
    QTest::addColumn<int>("ending");

    const std::vector<Row>& table = teardownRows();
    for (int row = 0; row < int(table.size()); ++row)
    {
        const Row& spec = table[size_t(row)];
        for (int path = 0; path < int(spec.pathNames.size()); ++path)
        {
            const QString name = QStringLiteral("%1/%2").arg(spec.name, spec.pathNames[path]);
            QTest::newRow(qPrintable(name + QStringLiteral("/plain delete")))
                << row << path << int(Ending::PlainDelete);
            QTest::newRow(qPrintable(name + QStringLiteral("/library removal")))
                << row << path << int(Ending::LibraryRemoval);
            // A row that runs no slot from its own signals can still reach one when the plot frees
            // what it holds (the group's row leaves inside the plot's teardown).
            if (spec.reportsWhileDying || (spec.deletionWindows & DuringPlotDeletion) != 0)
            {
                QTest::newRow(
                    qPrintable(name + QStringLiteral("/the plot is deleted while it dies")))
                    << row << path << int(Ending::PlotDeletion);
            }
        }
        // The slot deletes the plot itself: no path is asked, so the row is listed once.
        if (spec.reportsWhileDying)
        {
            QTest::newRow(qPrintable(spec.name + QStringLiteral("/the slot deletes the plot")))
                << row << -1 << int(Ending::SlotDeletesThePlot);
            QTest::newRow(qPrintable(
                spec.name + QStringLiteral("/the slot deletes the plot at the signal it names")))
                << row << -1 << int(Ending::SlotDeletesThePlotAtItsSignal);
        }
        // A row whose own death signal runs inside a library removal: the slot there deletes the
        // plot while the removal is still on the stack.
        if (spec.deathSignalRunsDuringRemoval)
        {
            QTest::newRow(qPrintable(
                spec.name + QStringLiteral("/library removal, the slot deletes the plot")))
                << row << -1 << int(Ending::LibraryRemovalSlotDeletesThePlot);
        }
    }
}

void TestTeardown::aRemovalAskedForWhileTheObjectDiesIsQuiet()
{
    QFETCH(int, row);
    QFETCH(int, path);
    QFETCH(int, ending);

    const Row& spec = teardownRows()[size_t(row)];
    const Ending how = Ending(ending);

    // The plot lives on the heap: one ending deletes it while the object is still in it.
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCustomPlot& plot = *ownedPlot;
    Scene scene;
    spec.build(plot, scene);
    QVERIFY2(scene.object, "the row built nothing to destroy");
    QVERIFY2(scene.removeThroughTheLibrary, "the row has no library removal");
    QCOMPARE(scene.paths.size(), spec.pathNames.size());
    for (int i = 0; i < int(scene.paths.size()); ++i)
        QCOMPARE(scene.paths[i].name, spec.pathNames[i]);

    bool asked = false;
    const QPointer<QObject> object(scene.object);
    TeardownRelay relay;
    relay.alive = &object;
    relay.ask = [&]
    {
        if (asked)
            return;
        asked = true;
        if (how == Ending::SlotDeletesThePlot || how == Ending::SlotDeletesThePlotAtItsSignal
            || how == Ending::LibraryRemovalSlotDeletesThePlot)
            ownedPlot.reset(); // the slot deletes the plot, not the test
        else
            scene.paths[path].ask();
    };

    QList<QMetaObject::Connection> connections;
    const DisconnectOnExit disconnect { &connections };
    Hook hook { &relay, &connections };

    if (how == Ending::SlotDeletesThePlotAtItsSignal
        || how == Ending::LibraryRemovalSlotDeletesThePlot)
    {
        scene.onDeath(hook); // every row that runs this ending names its death signal
    }
    else if (how == Ending::PlainDelete)
    {
        // Rule A for every row: a plain delete runs no slot from the object's own signals.
        connectEverySignal(scene.object, &relay, "sawOwnSignal()", &connections);
        if (scene.onDeath)
            scene.onDeath(hook);
    }
    else
    {
        connectEverySignal(scene.object, &relay, "askAgain()", &connections);
        if (scene.onDeath)
            scene.onDeath(hook);
    }

    if (how == Ending::LibraryRemoval)
        scene.removeThroughTheLibrary();
    else if (how == Ending::LibraryRemovalSlotDeletesThePlot)
        scene.removeThroughTheLibrary(); // its death signal's slot deletes the plot mid-call
    else if (how == Ending::PlotDeletion || how == Ending::SlotDeletesThePlot
             || how == Ending::SlotDeletesThePlotAtItsSignal)
    {
        if (how == Ending::SlotDeletesThePlot || how == Ending::SlotDeletesThePlotAtItsSignal)
            delete scene.object; // its destructor runs the slot, which deletes the plot
        else
            ownedPlot.reset();
    }
    else
        delete scene.object;

    // A removal through the library lets the object go at once and frees it after the call: its
    // death signal, and the slot that asks for the removal again, run with that free.
    runDeferredDeletes();
    QVERIFY2(object.isNull(), "the object is still there after its removal");
    if (how == Ending::PlotDeletion)
        QVERIFY2(!ownedPlot, "the plot is still there after its deletion");
    if (how == Ending::SlotDeletesThePlot || how == Ending::SlotDeletesThePlotAtItsSignal
        || how == Ending::LibraryRemovalSlotDeletesThePlot)
    {
        QVERIFY2(asked, "no signal of the object reached the slot");
        QVERIFY2(!ownedPlot, "the slot did not delete the plot");
    }
    // On a plain delete the object's own signals are blocked from the first line of its destructor
    // (see connectEverySignal), so the only window is the death signal a row names.
    if (how == Ending::PlainDelete)
    {
        QVERIFY2(relay.ownSignals == 0, "a dying object emitted one of its own signals");
        if (spec.reportsWhileDying)
            QVERIFY2(asked, "the slot never asked for the removal while the object was dying");
    }
    // A removal the library runs (its own, or the plot's teardown) may hold the report past the
    // delete (a group's membersChanged): the object is gone by then, so the slot asks nothing. The
    // row says which deletions run its slot while the object is still alive.
    const unsigned window = how == Ending::LibraryRemoval
            || how == Ending::LibraryRemovalSlotDeletesThePlot
        ? DuringLibraryRemoval
        : how == Ending::PlotDeletion ? DuringPlotDeletion
                                      : 0u;
    if (window != 0 && (spec.deletionWindows & window) != 0)
        QVERIFY2(asked, "the deletion held the report past the delete");
    for (const auto& call : test_misuse::calls)
    {
        // Every path answers quietly, the plot's own teardown included: no report is expected at
        // all.
        const QString reported
            = QStringLiteral("the library reported \"%1\" from %2")
                  .arg(QString::fromStdString(call.what), QString::fromStdString(call.where));
        QVERIFY2(false, qPrintable(reported));
    }
    if (how != Ending::PlotDeletion && how != Ending::SlotDeletesThePlot
        && how != Ending::SlotDeletesThePlotAtItsSignal
        && how != Ending::LibraryRemovalSlotDeletesThePlot && scene.complaint)
    {
        const QString complaint = scene.complaint(scene.paths[path].name, asked);
        QVERIFY2(complaint.isEmpty(), qPrintable(complaint));
    }
}

void TestTeardown::aDeletionWithoutAPlotLeavesItsOwnerClean_data()
{
    QTest::addColumn<int>("row");

    const std::vector<Row>& table = teardownRows();
    for (int row = 0; row < int(table.size()); ++row)
        if (table[size_t(row)].ownerWithoutAPlot)
            QTest::newRow(qPrintable(table[size_t(row)].name)) << row;
}

// A type that can exist with no plot at all and has an owner that holds it there - bars in a bars
// group, a plottable on a colour scale, an axis of a rect, a part of a layout - is deleted with no
// plot anywhere. Every step of its destructor must find none, the owner it belonged to must have
// let it go, and deleting that owner afterwards must not read it again.
void TestTeardown::aDeletionWithoutAPlotLeavesItsOwnerClean()
{
    QFETCH(int, row);

    const Row& spec = teardownRows()[size_t(row)];
    OwnerScene scene;
    spec.buildWithoutAPlot(scene);
    QVERIFY2(scene.object, "the row built nothing to destroy");
    QVERIFY2(scene.ownerIsClean,
             "the row says it has an owner with no plot, and builds none to answer for it");
    const QPointer<QObject> object(scene.object);

    delete scene.object;
    QVERIFY2(object.isNull(), "the object survived its deletion");

    const QString complaint = scene.ownerIsClean();
    QVERIFY2(complaint.isEmpty(), qPrintable(complaint));
    if (scene.deleteTheOwner)
        scene.deleteTheOwner();

    for (const auto& call : test_misuse::calls)
    {
        const QString reported
            = QStringLiteral("the library reported \"%1\" from %2")
                  .arg(QString::fromStdString(call.what), QString::fromStdString(call.where));
        QVERIFY2(false, qPrintable(reported));
    }
}

void TestTeardown::aDeletionWithoutAPlotReportsNothing_data()
{
    QTest::addColumn<int>("row");

    const std::vector<Row>& table = teardownRows();
    for (int row = 0; row < int(table.size()); ++row)
        if (table[size_t(row)].buildWithoutAPlot && !table[size_t(row)].ownerWithoutAPlot)
            QTest::newRow(qPrintable(table[size_t(row)].name)) << row;
}

// A type that can exist with no plot, and that nothing holds once it is made: no owner can answer
// for it, so the only check left is that its destructor reports nothing while it runs. This ending
// is named for what it checks, and it refuses a row that does have an owner, so that a row cannot
// count as passing an owner check it never made.
void TestTeardown::aDeletionWithoutAPlotReportsNothing()
{
    QFETCH(int, row);

    const Row& spec = teardownRows()[size_t(row)];
    OwnerScene scene;
    spec.buildWithoutAPlot(scene);
    QVERIFY2(scene.object, "the row built nothing to destroy");
    QVERIFY2(!scene.ownerIsClean,
             "the row has an owner with no plot: it belongs to the ending that asks it");
    const QPointer<QObject> object(scene.object);

    delete scene.object;
    QVERIFY2(object.isNull(), "the object survived its deletion");

    for (const auto& call : test_misuse::calls)
    {
        const QString reported
            = QStringLiteral("the library reported \"%1\" from %2")
                  .arg(QString::fromStdString(call.what), QString::fromStdString(call.where));
        QVERIFY2(false, qPrintable(reported));
    }
}

void TestTeardown::aDeletionAfterThePlotLetGoLeavesItsOwnerClean_data()
{
    QTest::addColumn<int>("row");

    const std::vector<Row>& table = teardownRows();
    for (int row = 0; row < int(table.size()); ++row)
        QTest::newRow(qPrintable(table[size_t(row)].name)) << row;
}

// The plot takes the object out of every list it keeps of it and hands it back whole: deleting it
// then must not read the plot, and the plot's own deletion after it must be clean. An axis and a
// radial axis have no removal of their own: the row takes out the owner the plot does hold (its
// rect, its polar area), deletes the object, and lets the owner go after it. A type the plot only
// deletes (a layer, a group) has no such removal and says so.
void TestTeardown::aDeletionAfterThePlotLetGoLeavesItsOwnerClean()
{
    QFETCH(int, row);

    const Row& spec = teardownRows()[size_t(row)];
    auto ownedPlot = std::make_unique<QCustomPlot>();
    Scene scene;
    spec.build(*ownedPlot, scene);
    QVERIFY2(scene.object, "the row built nothing to destroy");
    if (!scene.takeOut)
        QSKIP("the plot only deletes this type: no public call takes it out alive");

    QObject* const takenOut = scene.takeOut();
    QVERIFY2(takenOut, "take() handed nothing back");
    QCOMPARE(takenOut, scene.object);
    const QPointer<QObject> object(takenOut);

    delete takenOut;
    QVERIFY2(object.isNull(), "the object survived its deletion");

    // The owner the plot handed out is still alive here, so the row's own complaint is what says
    // it let the object go. Only then does the owner go, which the row asked for above.
    if (scene.complaint)
    {
        const QString said = scene.complaint(QStringLiteral("QCustomPlot::take"), false);
        QVERIFY2(said.isEmpty(), qPrintable(said));
    }
    if (scene.afterTheObjectDied)
        scene.afterTheObjectDied();
    ownedPlot.reset();

    for (const auto& call : test_misuse::calls)
    {
        const QString reported
            = QStringLiteral("the library reported \"%1\" from %2")
                  .arg(QString::fromStdString(call.what), QString::fromStdString(call.where));
        QVERIFY2(false, qPrintable(reported));
    }
}

// A slot run while a rect's axes go may ask it for another axis. The rect is already tearing its
// parts down, and an axis added then would die in its QObject teardown with the rect no longer able
// to answer for it: the adder answers quietly and adds nothing.
void TestTeardown::anAxisAddedToARectBeingDestroyedIsRefused()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    bool asked = false;
    bool refused = false;
    QObject::connect(
        rect->axis(QCPAxis::atBottom).get()->grid().get(), &QObject::destroyed, rect,
        [rect, &asked, &refused]
        {
            asked = true;
            const int before = rect->axisCount(QCPAxis::atTop);
            const auto added = rect->addAxis(QCPAxis::atTop);
            refused = !added && rect->axisCount(QCPAxis::atTop) == before;
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the rect was being destroyed");
    QVERIFY2(refused, "the rect accepted an axis while it was being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// setFrame() adds an axis on a side that has none: on a rect being destroyed it must add nothing,
// though its four setters would otherwise run on axes that are leaving.
void TestTeardown::aFrameAskedOfARectBeingDestroyedAddsNothing()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    rect->removeAxis(QCPHandle<QCPAxis>(rect->axis(QCPAxis::atTop)));
    bool asked = false;
    bool addedNothing = false;
    QObject::connect(
        rect->axis(QCPAxis::atBottom).get()->grid().get(), &QObject::destroyed, rect,
        [rect, &asked, &addedNothing]
        {
            asked = true;
            const int before = rect->axisCount(QCPAxis::atTop);
            rect->setFrame();
            addedNothing = rect->axisCount(QCPAxis::atTop) == before;
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the rect was being destroyed");
    QVERIFY2(addedNothing, "setFrame() added an axis to a rect being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// The same for a polar area: a radial axis added from a slot its own teardown runs would die in
// its QObject teardown, with the area no longer able to answer for it.
void TestTeardown::aRadialAxisAddedToAnAreaBeingDestroyedIsRefused()
{
    QCustomPlot plot;
    QCPPolarArea* const area = plot.add<QCPPolarArea>(1, 0).get();
    bool asked = false;
    bool refused = false;
    QObject::connect(
        area->radialAxis(0).get(), &QObject::destroyed, area,
        [area, &asked, &refused]
        {
            asked = true;
            const int before = area->radialAxisCount();
            const auto added = area->addRadialAxis();
            refused = !added && area->radialAxisCount() == before;
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(area));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the area was being destroyed");
    QVERIFY2(refused, "the area accepted a radial axis while it was being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// The system a link detach wakes reports while the source is still being destroyed, and a slot
// there may delete the axis's rect: the rect is the owner the axis leaves, and it is gone then.
// Reading it back to unlist the axis is a use after free, which the sanitizer run is what catches;
// the asserts below say the slot did delete the rect, so the destructor took that path.
void TestTeardown::aSlotThatDeletesTheAxisRectLeavesNothingToUnlist()
{
    QCustomPlot plot;
    QCPAxis* const source = plot.xAxis.get();
    QCPAxisRect* const rect = plot.axisRect().get();
    plot.xAxis2->linkTo(plot.xAxis);
    const QCPHandle<QCPCoordinateSystem> system = rect->system(plot.xAxis2, plot.yAxis);
    QVERIFY2(system, "the rect refused the system of two of its axes");
    const QPointer<QCPAxisRect> owner(rect);
    const QPointer<QCustomPlot> alive(&plot);
    QObject::connect(
        system.get(), &QCPCoordinateSystem::changed, rect,
        [&plot, owner]
        {
            if (!owner.isNull())
                plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(owner.data()));
        },
        Qt::DirectConnection);

    delete source;

    // The slot took the rect out of the plot while the axis was going: it leaves at once and is
    // freed by the event loop, and the axis' destructor still held it long enough to unlist itself.
    runDeferredDeletes();
    QVERIFY2(owner.isNull(), "the slot did not delete the rect");
    QVERIFY2(!alive.isNull(), "the rect's deletion took the plot with it");
}

// "It had a plot, and the plot is gone" is the one case that skips the tidy after a clear: the
// cells belong to a plot that already took them. A layout that never had a plot still tidies.
// The grid outlives the plot it was joined to, so the count says which branch ran.
void TestTeardown::aLayoutWhosePlotDiedDoesNotTidy()
{
    WitnessGrid grid;
    {
        QCustomPlot plot;
        grid.join(&plot);
    }
    grid.clear();
    QCOMPARE(grid.simplifyCalls, 0);

    WitnessGrid fresh;
    fresh.clear();
    QCOMPARE(fresh.simplifyCalls, 1);
}

// Rule A: while an object's destructor runs it emits none of its own signals. destroyed() is the
// one left, and ~QObject unblocks it for that. The bars used to report themselves through
// barsGroupChanged from their own destructor; they cannot any more.
void TestTeardown::aDyingObjectsOwnSignalsAreBlocked()
{
    QCustomPlot plot;
    QCPBars* const bars = plot.add<QCPBars>().get();
    bars->setBarsGroup(plot.add<QCPBarsGroup>());
    bool asked = false;
    QObject::connect(
        bars, &QCPBars::barsGroupChanged, bars, [&asked] { asked = true; }, Qt::DirectConnection);

    delete bars;

    QVERIFY2(!asked, "the dying bars emitted their own barsGroupChanged");
    QVERIFY2(test_misuse::calls.empty(), "the library reported something");
}

// The area's own destructor deletes its grid before its radial axes, and a slot on the grid's
// destroyed() may delete the plot. The axes that go afterwards still ask the area for their
// systems, which reaches the plot the area no longer has: the sanitizer run is what catches it,
// and the second axis is what keeps one of them for the slot to run before.
void TestTeardown::aSlotThatDeletesThePolarAreaPlotLeavesItsOtherAxesNothingToAsk()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCPPolarArea* const area = ownedPlot->add<QCPPolarArea>(1, 0).get();
    (void)area->addRadialAxis(); // a second one: one axis is left when the slot runs
    QVERIFY2(area->radialAxisCount() == 2, "the area did not take a second radial axis");

    bool asked = false;
    const QPointer<QCPPolarArea> alive(area);
    QObject::connect(
        area->grid().get(), &QObject::destroyed, area,
        [&ownedPlot, &asked]
        {
            asked = true;
            ownedPlot.reset();
        },
        Qt::DirectConnection);

    ownedPlot->plotLayout()->remove(QCPHandle<QCPLayoutElement>(area));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the area was being destroyed");
    QVERIFY2(!ownedPlot, "the slot did not delete the plot");
    QVERIFY2(alive.isNull(), "the area survived its own destruction");
    QVERIFY2(test_misuse::calls.empty(), "the library reported something");
}

// An inset is created on the plot and listed by this rect: made while the rect dies, it would
// outlive the rect whose inset layout it was added to. The adder answers empty, and nothing has
// been created.
void TestTeardown::anInsetAddedToARectBeingDestroyedIsRefused()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    bool asked = false;
    bool refused = false;
    QObject::connect(
        rect->axis(QCPAxis::atBottom).get()->grid().get(), &QObject::destroyed, rect,
        [rect, &plot, &asked, &refused]
        {
            asked = true;
            const int rectsBefore = int(plot.axisRects().size());
            const auto inset = rect->addInset(QCP::AxisRatio{0.1, 0.1}, QCP::AxisRatio{0.6, 0.6});
            refused = !inset && int(plot.axisRects().size()) == rectsBefore;
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the rect was being destroyed");
    QVERIFY2(refused, "the rect took an inset while it was being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// The parts a rect hands out live on the plot, not on the rect: made while the rect dies, they
// would outlive it with a pointer back to it. Each answers empty instead, and addAxes() with the
// sides it was asked for.
void TestTeardown::aPartAskedOfARectBeingDestroyedAddsNothing()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    bool asked = false;
    bool scaleRefused = false;
    bool titleRefused = false;
    bool axesRefused = false;
    bool graphRefused = false;
    QObject::connect(
        rect->axis(QCPAxis::atBottom).get()->grid().get(), &QObject::destroyed, rect,
        [rect, &asked, &scaleRefused, &titleRefused, &axesRefused, &graphRefused]
        {
            asked = true;
            scaleRefused = !rect->colorScale();
            rect->setTitle(QStringLiteral("late"));
            titleRefused = !rect->titleElement();
            axesRefused = rect->addAxes(QCPAxis::atTop | QCPAxis::atBottom).isEmpty();
            graphRefused = !rect->add<QCPGraph>();
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the rect was being destroyed");
    QVERIFY2(scaleRefused, "the rect made a colour scale while it was being destroyed");
    QVERIFY2(titleRefused, "the rect made a title while it was being destroyed");
    QVERIFY2(axesRefused, "the rect made axes while it was being destroyed");
    QVERIFY2(graphRefused, "the rect made a plottable while it was being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// A layerable whose update() only counts: the graph below marks its dependents dirty, so a
// dependent it took while dying shows up as one update too many.
namespace
{
class CountingLayerable : public QCPLayerable
{
public:
    using QCPLayerable::QCPLayerable;
    int updates = 0;

    void update() override { ++updates; }

    void startDying() { beginTeardown(this); }

protected:
    void applyDefaultAntialiasingHint(QCPPainter*) const override { }

    void draw(QCPPainter*) override { }
};
} // namespace

// A bars that starts its own teardown and then asks its group to take it: the window the library's
// own destructor opens, made reachable while the object is still a QCPBars.
namespace
{
class ProbeBars : public QCPBars
{
public:
    ProbeBars(QCPBarsGroup* group, int& taken) : mGroup(group), mTaken(taken) { }

    ~ProbeBars() override
    {
        beginTeardown(this);
        const int before = int(mGroup->bars().size());
        mGroup->append(QCPHandle<QCPBars>(this));
        mTaken = int(mGroup->bars().size()) - before;
    }

private:
    QCPBarsGroup* mGroup;
    int& mTaken;
};

// Stacking a bar above another rewires both bars' neighbours: a dying bar must not be stacked.
class ProbeStack : public QCPBars
{
public:
    ProbeStack(QCPBars* neighbour, bool& taken) : mNeighbour(neighbour), mTaken(taken) { }

    ~ProbeStack() override
    {
        beginTeardown(this);
        mNeighbour->moveAbove(QCPHandle<QCPBars>(this));
        mTaken = mNeighbour->barAbove().get() == this || mNeighbour->barBelow().get() == this;
    }

private:
    QCPBars* mNeighbour;
    bool& mTaken;
};

// A plottable group keeps its members and marks them: a dying plottable must not join one.
class ProbeMember : public QCPGraph
{
public:
    ProbeMember(QCPPlottableGroup* group, bool& taken) : mGroup(group), mTaken(taken) { }

    ~ProbeMember() override
    {
        beginTeardown(this);
        const int before = int(mGroup->members().size());
        mGroup->addMember(QCPHandle<QCPPlottable>(this));
        mTaken = int(mGroup->members().size()) != before;
    }

private:
    QCPPlottableGroup* mGroup;
    bool& mTaken;
};
} // namespace

// A plottable's mDependents is a list of QObject-tracked pointers, so nothing dangles, but a dying
// layerable must not join it either: it is leaving every list it is on, and its update() would run
// during that teardown.
void TestTeardown::aDyingDependentJoinsNoList()
{
    QCustomPlot plot;
    const auto graph = plot.add<QCPGraph>();
    CountingLayerable dependent(&plot, QStringLiteral("main"));

    dependent.startDying();
    graph->addDependent(QCPHandle<QCPLayerable>(&dependent));
    graph->addData(1.0, 2.0);

    QCOMPARE(dependent.updates, 0);
    QVERIFY2(test_misuse::calls.empty(), "a dying dependent was reported");
}

// A group's member list is what a plottable leaves on its way out. A call that arrives after its
// teardown started must not put it back: the group would mark and report a plottable that is
// freeing itself.
void TestTeardown::aDyingPlottableJoinsNoGroup()
{
    QCustomPlot plot;
    const auto group = plot.addPlottableGroup(QStringLiteral("live"));
    bool taken = false;
    QCPGraph* const probe
        = plot.add(std::unique_ptr<ProbeMember>(new ProbeMember(group.get(), taken))).get();
    QVERIFY2(probe, "the plot did not take the probe");

    delete probe;

    QCOMPARE(taken, false);
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// A polar area's parts come from the area. The three constructors are private, so nothing can make
// a second angular axis, a second grid, or a radial axis beside the area's own: the call that used
// to leave a stray naming a freed area no longer compiles.
void TestTeardown::aPolarPartIsOnlyMadeByItsArea()
{
    QVERIFY2((!std::is_constructible_v<QCPPolarAxisAngular, QCPPolarArea*>),
             "an angular axis can be made beside the area's own");
    QVERIFY2((!std::is_constructible_v<QCPPolarAxisRadial, QCPPolarArea*>),
             "a radial axis can be made without the area taking it");
    QVERIFY2((!std::is_constructible_v<QCPPolarGrid, QCPPolarArea*>),
             "a grid can be made beside the area's own");

    QCustomPlot plot;
    QCPPolarArea* const area = plot.add<QCPPolarArea>(1, 0).get();
    QVERIFY2(area->angularAxis() && area->grid(), "the area did not make its own parts");
    const auto axis = area->addRadialAxis();
    QVERIFY2(axis && area->radialAxes().contains(axis), "the area did not take the radial axis");
    QVERIFY2(test_misuse::calls.empty(), "the library reported something");
}

// A bars group being destroyed clears its members, and the deferred barsGroupChanged reaches a
// slot while the group is still alive. A bar added then would stay listed in a group about to be
// freed, through a raw pointer nothing clears.
void TestTeardown::aBarsGroupBeingDestroyedTakesNoMembers()
{
    QCustomPlot plot;
    const auto group = plot.add<QCPBarsGroup>();
    QCPBars* const member = plot.add<QCPBars>().get();
    member->setBarsGroup(group);
    QCPBars* const late = plot.add<QCPBars>().get();
    bool asked = false;
    bool refused = false;
    QObject::connect(
        member, &QCPBars::barsGroupChanged, member,
        [group, &plot, late, &asked, &refused]
        {
            if (asked)
                return;
            asked = true;
            group->append(QCPHandle<QCPBars>(late));
            refused = late->barsGroup().object() != group.object();
            if (!refused)
                plot.removePlottable(QCPHandle<QCPPlottable>(late));
        },
        Qt::DirectConnection);

    group.remove();

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the group was being destroyed");
    QVERIFY2(refused, "the bars group took a member while it was being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// A layer being destroyed moves its children off and empties its list, and the deferred
// layerChanged reaches a slot while the layer is still alive (removeLayer would flush after the
// delete instead, which only proves a dead handle is refused). A layerable put back then would
// name a layer about to be freed.
void TestTeardown::aLayerBeingDestroyedTakesNoLayerable()
{
    QCustomPlot plot;
    QCPLayer* const main = plot.layer(QStringLiteral("main"));
    QVERIFY2(main, "the plot has no main layer");
    const auto dying = plot.addLayer(QStringLiteral("dying"));
    QCPGraph* const child = plot.add<QCPGraph>().get();
    child->setLayer(dying);
    QCPGraph* const late = plot.add<QCPGraph>().get();
    bool asked = false;
    bool refused = false;
    QObject::connect(
        child, &QCPLayerable::layerChanged, child,
        [main, dying, late, &asked, &refused]
        {
            if (asked)
                return;
            asked = true;
            late->setLayer(dying);
            refused = late->layer().get() != dying.get();
            if (!refused)
                late->setLayer(QCPHandle<QCPLayer>(main));
        },
        Qt::DirectConnection);

    delete dying.get();
    QVERIFY2(asked, "the slot never ran while the layer was being destroyed");
    QVERIFY2(refused, "the layer took a layerable while it was being destroyed");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A plottable group being destroyed detaches its members, and the legend row it removes goes while
// the group is still alive, so a slot on that row runs while the group is still alive. A group
// being destroyed takes no member: it holds them raw, so a member added from a slot its
// teardown runs would be listed in a group about to be freed. The hook is the group's legend row,
// whose destructor runs before the group takes its member snapshot: the refusal is what this test
// proves, and the legend must end without a stray group row.
void TestTeardown::aPlottableGroupBeingDestroyedTakesNoMembers()
{
    QCustomPlot plot;
    const auto group = plot.addPlottableGroup(QStringLiteral("dying"));
    group->addMember(QCPHandle<QCPPlottable>(plot.add<QCPGraph>().get()));
    QCPGraph* const late = plot.add<QCPGraph>().get();
    QCPPlottableGroupLegendItem* row = nullptr;
    if (QCPLegend* const legend = plot.legend)
        for (int i = 0; i < legend->itemCount() && !row; ++i)
            row = qobject_cast<QCPPlottableGroupLegendItem*>(legend->item(i).get());
    QVERIFY2(row, "the group has no legend row to hook");
    bool asked = false;
    bool refused = false;
    QObject::connect(
        row, &QObject::destroyed, group.get(),
        [group, &plot, late, &asked, &refused]
        {
            if (asked)
                return;
            asked = true;
            group->addMember(QCPHandle<QCPPlottable>(late));
            refused = late->group().object() != group.object();
            if (!refused)
                plot.removePlottable(QCPHandle<QCPPlottable>(late));
        },
        Qt::DirectConnection);

    plot.removePlottableGroup(group);

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the group was being destroyed");
    QVERIFY2(refused, "the group took a member while it was being destroyed");
    QVERIFY2(!late->group(), "a plottable stayed in the group being destroyed");
    bool strayRow = false;
    if (QCPLegend* const legend = plot.legend)
        for (int i = 0; i < legend->itemCount() && !strayRow; ++i)
            strayRow = qobject_cast<QCPPlottableGroupLegendItem*>(legend->item(i).get()) != nullptr;
    QVERIFY2(!strayRow, "the group left an empty row in the legend");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// A dying area still answers for the systems it already made: a position rebinding to the same
// pair finds it. A position asked for a pair of a rect being destroyed is refused before the rect
// is asked anything, so the slot is quiet either way. The item the rect removes runs the slot.
void TestTeardown::anItemPositionReboundToTheAxesOfARectBeingDestroyedIsQuiet()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    const QCPHandle<QCPAxis> top = rect->axis(QCPAxis::atTop);
    const QCPHandle<QCPAxis> left = rect->axis(QCPAxis::atLeft);
    const QCPHandle<QCPAxis> bottom = rect->axis(QCPAxis::atBottom);
    const QCPHandle<QCPCoordinateSystem> made = rect->system(top, left);
    QVERIFY2(made, "the rect refused the system of two of its axes");
    QCPItemStraightLine* const other = plot.add<QCPItemStraightLine>().get();
    bool asked = false;
    bool stillFound = false;
    bool keptItsAxes = false;
    // The rect's inset layout is freed inside ~QCPAxisRect, before the axes: every axis is still
    // alive there, and the rect is already dying. An axis's own destroyed() cannot carry the slot:
    // the axes go in hash order, so the pair might be freed before it.
    QObject::connect(
        rect->insetLayout().get(), &QObject::destroyed, &plot,
        [rect, top, left, bottom, made, other, &asked, &stillFound, &keptItsAxes]
        {
            asked = true;
            const QCPHandle<QCPCoordinateSystem> found = rect->system(top, left);
            stillFound = found && found.get() == made.get();
            other->point1->setAxes(bottom, left);
            keptItsAxes = other->point1->keyAxis().get() != bottom.get();
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the rect was being destroyed");
    QVERIFY2(stillFound, "the dying rect no longer found the system it made");
    QVERIFY2(keptItsAxes, "the position rebound to the axes of a rect being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// An item drawn in a rect leaves the plot with it: it is not a child of the rect any more, so it
// leaves at once, with its positions unbound, and is freed after the operation.
void TestTeardown::anItemOfARemovedRectLeavesWithItAndIsFreedAfter()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    const QCPHandle<QCPItemText> owned = rect->add<QCPItemText>();
    QVERIFY2(owned, "the rect took no item");
    const QCPItemPosition* const position = owned->position.get();

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));

    QCOMPARE(owned.state(), qcp::HandleState::GoingAway);
    QVERIFY2(!owned->parentPlot(), "the item kept the plot it left");
    QVERIFY2(!position->keyAxis() && !position->valueAxis(),
             "the item kept the axes of the rect it was drawn in");
    runDeferredDeletes();
    QVERIFY2(!owned, "the item outlived its deferred free");
    QVERIFY2(test_misuse::calls.empty(), "the removal was reported");
}

// The system of a follower reports while its source axis lets go, and a slot there may link the
// follower to that source again. The source is going, so the link is refused quietly: a second
// detach cannot turn it into "the linked axes must both be cartesian".
void TestTeardown::aLinkAskedOfADyingAxisIsQuiet()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    QCPAxis* const user = rect->axis(QCPAxis::atBottom).get();
    QCPAxis* const source = rect->addAxis(QCPAxis::atBottom).get();
    const QCPHandle<QCPAxis> sourceHandle(source);
    user->linkTo(QCPHandle<QCPAxisBase>(source));
    QCPCoordinateSystem* const system = qcp::detail::systemOfAxes(
        rect->axis(QCPAxis::atBottom).get(), rect->axis(QCPAxis::atLeft).get());
    QVERIFY2(system, "the rect made no system to listen to");
    bool asked = false;
    QObject::connect(
        system, &QCPCoordinateSystem::changed, &plot,
        [user, source, sourceHandle, &asked]
        {
            asked = true;
            // The relink is the slot's answer to every report; the link the first one makes
            // reports again, so only a lost link is remade.
            if (user->linkSource().get() != source)
                user->linkTo(QCPHandle<QCPAxisBase>(sourceHandle));
        },
        Qt::DirectConnection);

    delete source;

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the source axis was being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// A dying item's anchors are already being released; a slot that a held report runs may still hold
// one and ask a position to follow it. That is quiet, not a refusal: the owner is going away.
void TestTeardown::anAnchorAskedOfADyingItemIsQuiet()
{
    QCustomPlot plot;
    QCPItemEllipse* const target = plot.add<QCPItemEllipse>().get();
    QCPItemStraightLine* const follower = plot.add<QCPItemStraightLine>().get();
    QCPItemStraightLine* const other = plot.add<QCPItemStraightLine>().get();
    const QCPItemAnchorOps center = target->anchor(QStringLiteral("center"));
    QVERIFY2(center, "the ellipse has no center anchor");
    follower->position(QStringLiteral("point1")).setParentAnchor(center);
    bool asked = false;
    QObject::connect(
        follower, &QCPItem::changed, &plot,
        [other, center, &asked]
        {
            if (asked)
                return;
            asked = true;
            other->position(QStringLiteral("point1")).setParentAnchor(center);
        },
        Qt::DirectConnection);

    delete target;

    QVERIFY2(asked, "the follower's held report never ran while the item died");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// A member leaves its group from its own destructor, and membersChanged reaches a slot there: a
// group asked to take the member back takes nothing, so it still empties and deletes itself.
void TestTeardown::anAlignmentGroupGivenADyingMemberTakesNothing()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    QPointer<QCPAlignmentGroup> group
        = QCPAlignmentGroup::create({ QCPHandle<QCPLayoutElement>(rect) }, QCP::msLeft);
    QVERIFY2(group, "the alignment group was not made");
    const QCPHandle<QCPLayoutElement> dying(rect);
    bool asked = false;
    bool tookNothing = false;
    QObject::connect(
        group.get(), &QCPAlignmentGroup::membersChanged, rect,
        [group, dying, &asked, &tookNothing]
        {
            if (asked)
                return;
            asked = true;
            group->add(dying);
            tookNothing = group->elements().isEmpty();
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the member was being destroyed");
    QVERIFY2(tookNothing, "the group took a member that was being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// A colour scale hands its users back while it dies, and a plottable asked to take it would keep a
// choice that outlives the scale: it takes none, and the scale it had stays.
void TestTeardown::aColourScaleAskedOfADyingScaleSticksToNoPlottable()
{
    QCustomPlot plot;
    QCPColorMap* const map = plot.add<QCPColorMap>().get();
    QCPColorScale* const mine = new QCPColorScale(&plot);
    map->setColorScale(QCPHandle<QCPColorScale>(mine));
    QCPColorScale* const dying = plot.add<QCPColorScale>(1, 0).get();
    bool asked = false;
    bool keptItsOwn = false;
    QObject::connect(
        dying->axis()->grid().get(), &QObject::destroyed, dying,
        [map, dying, mine, &asked, &keptItsOwn]
        {
            asked = true;
            map->setColorScale(QCPHandle<QCPColorScale>(dying));
            keptItsOwn = map->colorScale().get() == mine;
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(dying));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the scale was being destroyed");
    QVERIFY2(keptItsOwn, "the plottable took a colour scale that was being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
    delete mine;
}

// An axis made on a rect that is being destroyed stays free-standing: it does not become a QObject
// child of a rect that is deleting its children.
void TestTeardown::anAxisMadeOnADyingRectIsNoChildOfIt()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    QPointer<QCPAxis> made;
    bool asked = false;
    bool childOfTheRect = true;
    QObject::connect(
        rect->axis(QCPAxis::atBottom).get()->grid().get(), &QObject::destroyed, rect,
        [rect, &asked, &made, &childOfTheRect]
        {
            asked = true;
            made = new QCPAxis(rect, QCPAxis::atTop);
            childOfTheRect = made->parent() == rect;
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the rect was being destroyed");
    QVERIFY2(!childOfTheRect, "the axis made on a dying rect became its QObject child");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
    delete made;
}

// An axis being destroyed keeps no grid: asking for one would make a fresh grid on an axis whose
// destructor already deleted its own.
void TestTeardown::aGridAskedOfADyingAxisIsNotMade()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    QCPAxis* const axis = rect->axis(QCPAxis::atBottom).get();
    bool asked = false;
    bool madeNothing = false;
    QObject::connect(
        axis->grid().get(), &QObject::destroyed, rect,
        [axis, &asked, &madeNothing]
        {
            asked = true;
            madeNothing = !axis->grid();
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the axis was being destroyed");
    QVERIFY2(madeNothing, "a grid was made on an axis that was being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// A bars group keeps a raw pointer to each member. Taking one whose destructor has started would
// leave that pointer dangling the moment the destructor ends; the next draw of another member reads
// it. The bars starts its own teardown first, the way a destructor that runs user code does, and
// asks its group to take it from there.
void TestTeardown::aBarsWhoseTeardownStartedIsNotTakenByItsGroup()
{
    QCustomPlot plot;
    const auto group = plot.add<QCPBarsGroup>();
    int taken = 0;
    ProbeBars* const bars
        = plot.add(std::unique_ptr<ProbeBars>(new ProbeBars(group.get(), taken))).get();
    QVERIFY2(bars, "the plot did not take the bars");

    delete bars;

    QCOMPARE(taken, 0);
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// A bar whose teardown has started is leaving the stack it stands in; another bar must not take it
// as a neighbour, or the restack leaves one live bar pointing at a freed one.
void TestTeardown::aDyingBarsIsNotStackedOnALiveOne()
{
    QCustomPlot plot;
    const auto live = plot.add<QCPBars>();
    QVERIFY2(live, "the plot did not take the first bars");

    bool taken = true;
    ProbeStack* const dying
        = plot.add(std::unique_ptr<ProbeStack>(new ProbeStack(live.get(), taken))).get();
    QVERIFY2(dying, "the plot did not take the second bars");

    delete dying;

    QCOMPARE(taken, false);
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// An axis dying on a live rect is unlisted before its destructor runs, so a system it asks for is
// no longer the rect's. A position and a plottable rebound to it must not be told the axes are not
// one area's: the axis is going, which is the quiet case.
void TestTeardown::aPositionAskedForTheAxesOfADyingAxisIsQuiet()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    QCPAxis* const top = rect->addAxis(QCPAxis::atTop).get();
    const QCPHandle<QCPAxis> topHandle(top);
    const QCPHandle<QCPAxis> left = rect->axis(QCPAxis::atLeft);
    const QCPHandle<QCPAxis> bottom = rect->axis(QCPAxis::atBottom);
    QCPGraph* const graph = rect->add<QCPGraph>().get();
    QCPItemStraightLine* const line = rect->add<QCPItemStraightLine>().get();
    line->point1->setAxes(bottom, left);
    QVERIFY2(graph->keyAxis().get() == bottom.get(), "the graph is not on the bottom axis");
    bool asked = false;
    bool positionKeptItsAxes = false;
    bool graphKeptItsAxes = false;
    QObject::connect(
        top->grid().get(), &QObject::destroyed, &plot,
        [line, graph, topHandle, left, bottom, &asked, &positionKeptItsAxes, &graphKeptItsAxes]
        {
            asked = true;
            line->point1->setAxes(topHandle, left);
            positionKeptItsAxes = line->point1->keyAxis().get() == bottom.get();
            graph->setKeyAxis(topHandle);
            graphKeptItsAxes = graph->keyAxis().get() == bottom.get();
        },
        Qt::DirectConnection);

    rect->removeAxis(QCPHandle<QCPAxis>(top));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the axis was being destroyed");
    QVERIFY2(positionKeptItsAxes, "the position rebound to a dying axis");
    QVERIFY2(graphKeptItsAxes, "the plottable rebound to a dying axis");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A rect being destroyed still has the systems it made while its inset layout goes, and a plottable
// asked to join one would hold a system that dies with the rect. It keeps the one it had. (The hook
// is the inset layout, which goes before the axes unlist their systems, as an axis grid goes after:
// that later handle is already dead, which is an argument misuse and reports.)
void TestTeardown::aPlottableAskedForTheSystemOfADyingRectKeepsTheOneItHad()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    QCPAxis* const top = rect->addAxis(QCPAxis::atTop).get();
    const QCPHandle<QCPCoordinateSystem> theirs
        = rect->system(QCPHandle<QCPAxis>(top), rect->axis(QCPAxis::atLeft));
    QVERIFY2(theirs, "the rect made no system for its extra top axis");
    QCPGraph* const graph = plot.add<QCPGraph>().get();
    const QCPHandle<QCPCoordinateSystem> mine = graph->system();
    QVERIFY2(mine && mine.get() != theirs.get(), "the graph already uses the rect's system");
    bool asked = false;
    bool keptItsOwn = false;
    QVERIFY2(rect->insetLayout(), "the rect has no inset layout to hook");
    QObject::connect(
        rect->insetLayout().get(), &QObject::destroyed, &plot,
        [graph, theirs, mine, &asked, &keptItsOwn]
        {
            asked = true;
            graph->setSystem(theirs);
            keptItsOwn = graph->system().get() == mine.get();
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));
    if (!keptItsOwn)
        graph->setSystem(mine);

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the rect was being destroyed");
    QVERIFY2(keptItsOwn, "the plottable joined a system of a rect being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// The same for an item position: setArea and setAxisRect name a rect that is going, so the position
// keeps the area it had.
void TestTeardown::aPositionAskedForTheAreaOfADyingRectKeepsTheOneItHad()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    QCPAxis* const top = rect->addAxis(QCPAxis::atTop).get();
    QCPItemStraightLine* const line = plot.add<QCPItemStraightLine>().get();
    const QCPHandle<QCPArea> mine = line->point1->area();
    QVERIFY2(mine, "the position has no area to keep");
    bool asked = false;
    bool keptItsOwn = false;
    QObject::connect(
        top->grid().get(), &QObject::destroyed, &plot,
        [line, rect, mine, &asked, &keptItsOwn]
        {
            asked = true;
            line->point1->setArea(QCPHandle<QCPArea>(rect));
            line->point1->setAxisRect(QCPHandle<QCPAxisRect>(rect));
            keptItsOwn = line->point1->area().get() == mine.get();
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));
    if (!keptItsOwn)
        line->point1->setArea(mine);

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the rect was being destroyed");
    QVERIFY2(keptItsOwn, "the position moved to the area of a rect being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// And for the item itself: a clip area on a rect being destroyed would outlive the rect.
void TestTeardown::anItemAskedForTheClipAreaOfADyingRectKeepsTheOneItHad()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    QCPAxis* const top = rect->addAxis(QCPAxis::atTop).get();
    QCPItemText* const item = plot.add<QCPItemText>().get();
    item->setClipAxisRect(QCPHandle<QCPAxisRect>(plot.axisRect()));
    const QCPHandle<QCPArea> mine = item->clipArea();
    QVERIFY2(mine, "the item has no clip area to keep");
    bool asked = false;
    bool keptItsOwn = false;
    QObject::connect(
        top->grid().get(), &QObject::destroyed, &plot,
        [item, rect, mine, &asked, &keptItsOwn]
        {
            asked = true;
            item->setClipArea(QCPHandle<QCPArea>(rect));
            keptItsOwn = item->clipArea().get() == mine.get();
            if (!keptItsOwn)
                item->setClipArea(mine);
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(rect));

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the rect was being destroyed");
    QVERIFY2(keptItsOwn, "the item clipped itself to a rect being destroyed");
    QVERIFY2(test_misuse::calls.empty(), "the refusal was reported");
}

// A layout being destroyed still holds the cells it has not freed yet. A slot that its own clear()
// runs may ask it to fill a cell that is still taken; that answer is quiet, like every answer a
// dying object gives.
void TestTeardown::anElementAddedToADyingLayoutWhereACellIsTakenIsQuiet()
{
    QCustomPlot plot;
    auto sub = std::make_unique<QCPLayoutGrid>();
    QCPLayoutGrid* const grid = sub.get();
    // Attached to the plot first: a grid with no plot refuses an element that names one.
    const QCPHandle<QCPLayoutElement> placed = plot.plotLayout()->addElement(1, 0, std::move(sub));
    QVERIFY2(placed && placed.get() == grid, "the plot layout did not take the sub-grid");
    const QCPHandle<QCPLayoutElement> first
        = grid->addElement(0, 0, std::make_unique<QCPTextElement>(&plot, QStringLiteral("first")));
    const QCPHandle<QCPLayoutElement> second
        = grid->addElement(0, 1, std::make_unique<QCPTextElement>(&plot, QStringLiteral("second")));
    QVERIFY2(first && second, "the sub-grid did not take both elements");
    bool asked = false;
    bool refused = false;
    QObject::connect(
        second.get(), &QObject::destroyed, &plot,
        [grid, &plot, &asked, &refused]
        {
            asked = true;
            const QCPHandle<QCPLayoutElement> late = grid->addElement(
                0, 0, std::make_unique<QCPTextElement>(&plot, QStringLiteral("late")));
            refused = !late;
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(placed);

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the grid was being destroyed");
    QVERIFY2(refused, "the dying grid took an element into a cell it still held");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A layout that never joined a plot has no plot to compare an element against while it dies: the
// handle form must answer quietly instead of reporting that the element is not this plot's.
void TestTeardown::anElementMovedIntoAPlotlessDyingLayoutIsQuiet()
{
    auto source = std::make_unique<QCPLayoutGrid>();
    auto dying = std::make_unique<QCPLayoutGrid>();
    QCPLayoutGrid* const target = dying.get();
    const QCPHandle<QCPLayoutElement> moved
        = source->addElement(0, 0, std::make_unique<QCPLayoutGrid>());
    QVERIFY2(moved, "the source grid took no element");
    const QCPHandle<QCPLayoutElement> victim
        = target->addElement(0, 0, std::make_unique<QCPLayoutGrid>());
    QVERIFY2(victim, "the dying grid took no element");
    bool asked = false;
    bool refused = false;
    QObject::connect(
        victim.get(), &QObject::destroyed, target,
        [target, moved, &asked, &refused]
        {
            asked = true;
            const QCPHandle<QCPLayoutElement> late = target->addElement(0, 0, moved);
            refused = !late;
        },
        Qt::DirectConnection);

    dying.reset();
    QVERIFY2(asked, "the slot never ran while the grid was being destroyed");
    QVERIFY2(refused, "the dying grid took an element it does not own");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
    source.reset();
}

// A plot being destroyed is an owner under the same rule: a slot on a child's destroyed() may ask
// it to build, add or take, and every answer is quiet.
void TestTeardown::aCallIntoAPlotBeingDestroyedIsQuiet()
{
    auto* const plot = new QCustomPlot;
    QCPAxis* const axis = plot->axisRect()->axis(QCPAxis::atBottom).get();
    bool asked = false;
    bool refusedBuild = false;
    bool refusedLayer = false;
    bool refusedGroup = false;
    bool refusedSelectionRect = false;
    QObject::connect(
        axis->grid().get(), &QObject::destroyed, plot,
        [plot, &asked, &refusedBuild, &refusedLayer, &refusedGroup, &refusedSelectionRect]
        {
            asked = true;
            refusedBuild = !plot->add<QCPGraph>() && !plot->add<QCPBarsGroup>();
            refusedLayer = !plot->addLayer(QStringLiteral("late"));
            refusedGroup = !plot->addPlottableGroup(QStringLiteral("late"));
            auto* const rect = new QCPSelectionRect(plot);
            plot->setSelectionRect(QCPHandle<QCPSelectionRect>(rect));
            refusedSelectionRect = plot->selectionRect().get() != rect;
            if (refusedSelectionRect) // a refused rect stays the caller's
                delete rect;
        },
        Qt::DirectConnection);

    delete plot;
    QVERIFY2(asked, "the slot never ran while the plot was being destroyed");
    QVERIFY2(refusedBuild, "the dying plot built something");
    QVERIFY2(refusedLayer, "the dying plot added a layer");
    QVERIFY2(refusedGroup, "the dying plot added a plottable group");
    QVERIFY2(refusedSelectionRect, "the dying plot took a selection rect");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// An alignment group deletes itself once it holds no member. Made only of members that are going,
// it holds none from the start: it is not handed out at all, rather than leaked.
void TestTeardown::anAlignmentGroupOfDyingMembersIsNotMade()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    const QCPHandle<QCPLayoutElement> dying(rect);
    bool asked = false;
    QPointer<QCPAlignmentGroup> group;
    QObject::connect(
        rect->axis(QCPAxis::atBottom).get()->grid().get(), &QObject::destroyed, rect,
        [dying, &asked, &group]
        {
            asked = true;
            group = QCPAlignmentGroup::create({ dying }, QCP::msLeft);
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(dying);

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the member was being destroyed");
    QVERIFY2(!group, "an alignment group was made with no member that could join it");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

namespace
{
//! A plottable that asks for a legend row while its own teardown runs. A grouped plottable cannot
//! reach that state (its group takes the row and turns wantsLegend off), and an ungrouped one has
//! no list that reaches a slot during its destructor, so a probe is the only way to ask.
class ProbeLegendAsker : public QCPGraph
{
public:
    explicit ProbeLegendAsker(bool& added) : mAdded(added) { }

    ~ProbeLegendAsker() override
    {
        beginTeardown(this);
        QCustomPlot* const plot = parentPlot().get();
        QCPLegend* const legend = plot ? plot->legend.get() : nullptr;
        if (!legend)
            return;
        const int before = legend->itemCount();
        addToLegend();
        mAdded = legend->itemCount() != before;
    }

private:
    bool& mAdded;
};

//! A colour-mapped plottable that asks for a scale while its own teardown runs. A slot reached from
//! the base destructor cannot make that call: by then the object is a QCPPlottable and the setter is
//! virtual, so it would dispatch through a vtable that no longer has it.
class ProbeColourMapped : public QCPColorMap
{
public:
    ProbeColourMapped(QCPColorScale* scale, bool& took) : mScale(scale), mTook(took) { }

    ~ProbeColourMapped() override
    {
        beginTeardown(this);
        setColorScale(QCPHandle<QCPColorScale>(mScale));
        mTook = colorScale().get() == mScale;
        if (mTook) // a run that took it hands it back, so the scale keeps no user of a dead map
            setColorScale(QCPHandle<QCPColorScale>(nullptr));
    }

private:
    QCPColorScale* const mScale;
    bool& mTook;
};

//! An item that asks for a parent anchor while its own teardown runs: the anchor belongs to this
//! item, which is going, and the raw setter must answer quietly.
class ProbeAnchoringItem : public QCPItemLine
{
public:
    ProbeAnchoringItem(bool& asked, bool& accepted) : mAsked(asked), mAccepted(accepted) { }

    ~ProbeAnchoringItem() override
    {
        beginTeardown(this);
        const QList<QCPItemPositionOps> handles = positions();
        if (handles.size() < 2)
            return;
        mAsked = true;
        const QCPItemPositionOps child = handles.at(0);
        const QCPItemAnchorOps parent = handles.at(1);
        child->setParentAnchor(parent, false);
        mAccepted = child->parentAnchor().get() == parent;
    }

private:
    bool& mAsked;
    bool& mAccepted;
};
} // namespace

// A layout asked to place an element whose destructor has started leaves it where it is: the cell
// would hold a pointer the owner frees under it, and the element is leaving every layout it is on.
void TestTeardown::aMovedElementThatIsDyingIsNotTaken()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    const QCPHandle<QCPLayoutElement> dying(rect);
    bool asked = false;
    bool accepted = false;
    QObject::connect(
        rect->axis(QCPAxis::atBottom).get()->grid().get(), &QObject::destroyed, rect,
        [&plot, dying, &asked, &accepted]
        {
            asked = true;
            const QCPHandle<QCPLayoutElement> late = plot.plotLayout()->addElement(2, 0, dying);
            accepted = bool(late);
            // A run that took it hands the dying rect back out of the cell, so the test reports
            // the assertion instead of leaving the plot to free the rect twice.
            if (late)
                plot.plotLayout()->remove(late);
        },
        Qt::DirectConnection);

    plot.plotLayout()->remove(dying);

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the element was being destroyed");
    QVERIFY2(!accepted, "a layout took an element that was being destroyed");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A rect whose dying axis is handed to add<T>(key, value) answers with an empty handle: the axis is
// leaving the rect's list, which is the state the pair is refused for, not a pair from elsewhere.
void TestTeardown::aPlottableAddedToARectWithADyingAxisIsQuiet()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.axisRect().get();
    const QCPHandle<QCPAxis> dying = rect->axis(QCPAxis::atBottom);
    const QCPHandle<QCPAxis> value = rect->axis(QCPAxis::atLeft);
    bool asked = false;
    bool made = false;
    QObject::connect(
        dying.get()->grid().get(), &QObject::destroyed, rect,
        [rect, dying, value, &asked, &made]
        {
            asked = true;
            made = bool(rect->add<QCPGraph>(dying, value));
        },
        Qt::DirectConnection);

    rect->removeAxis(dying);

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the axis was being destroyed");
    QVERIFY2(!made, "the rect built a plottable on an axis that was being destroyed");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A plottable whose destructor has started keeps the axes and the system it has: both ends of
// resolveAxes and setSystem are asked, not only the axes and the system.
void TestTeardown::aDyingPlottableKeepsItsAxesAndItsSystem()
{
    QCustomPlot plot;
    QCPGraph* const graph = plot.add<QCPGraph>().get();
    QCPAxisRect* const other = plot.add<QCPAxisRect>(1, 0).get();
    const QCPHandle<QCPAxis> otherKey = other->axis(QCPAxis::atBottom);
    const QCPHandle<QCPAxis> otherValue = other->axis(QCPAxis::atLeft);
    const QCPHandle<QCPCoordinateSystem> otherSystem = other->system(otherKey, otherValue);
    QVERIFY2(otherSystem, "the second rect refused the system of two of its axes");
    QCPAxis* const key = graph->keyAxis().get();
    QCPAxis* const value = graph->valueAxis().get();
    QCPCoordinateSystem* const system = graph->system().get();
    QVERIFY2(key && value && system, "the graph has no axes or no system to start with");
    bool asked = false;
    bool keptAxes = false;
    bool keptSystem = false;
    QCPPlottableGroup* const group = plot.addPlottableGroup(QStringLiteral("group")).get();
    QVERIFY(group);
    group->addMember(QCPHandle<QCPPlottable>(graph));
    QObject::connect(
        group, &QCPPlottableGroup::membersChanged, group,
        [graph, otherKey, otherValue, otherSystem, key, value, system, &asked, &keptAxes,
         &keptSystem]
        {
            if (asked)
                return;
            asked = true;
            graph->setKeyAxis(otherKey);
            graph->setValueAxis(otherValue);
            keptAxes = graph->keyAxis().get() == key && graph->valueAxis().get() == value;
            graph->setSystem(otherSystem);
            keptSystem = graph->system().get() == system;
        },
        Qt::DirectConnection);

    delete graph;
    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QVERIFY2(keptAxes, "a dying plottable took other axes");
    QVERIFY2(keptSystem, "a dying plottable joined another system");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// The colour scale of a dying plottable is not taken either: the scale would keep the plottable in
// its raw user list after the plottable is gone.
void TestTeardown::aColourScaleAskedOfADyingPlottableIsNotTaken()
{
    QCustomPlot plot;
    QCPColorScale* const scale = plot.add<QCPColorScale>(1, 0).get();
    bool took = false;
    QCPColorMap* const map
        = plot.add(std::unique_ptr<ProbeColourMapped>(new ProbeColourMapped(scale, took))).get();
    QVERIFY2(map, "the plot did not take the probe");

    delete map;

    QVERIFY2(!took, "a dying plottable took a colour scale");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A layerable whose destructor has started stays on the layer it is leaving: the move would put it
// back into a layer's raw child list, where the destructor then looks for it again.
void TestTeardown::aDyingLayerableStaysOnItsLayer()
{
    QCustomPlot plot;
    QCPGraph* const graph = plot.add<QCPGraph>().get();
    QCPLayer* const other = plot.addLayer(QStringLiteral("other")).get();
    QVERIFY(other);
    QCPLayer* const own = graph->layer().get();
    QVERIFY2(own && own != other, "the graph starts on another layer than the one asked for");
    bool asked = false;
    bool moved = false;
    QCPPlottableGroup* const group = plot.addPlottableGroup(QStringLiteral("group")).get();
    QVERIFY(group);
    group->addMember(QCPHandle<QCPPlottable>(graph));
    QObject::connect(
        group, &QCPPlottableGroup::membersChanged, group,
        [graph, other, &asked, &moved]
        {
            if (asked)
                return;
            asked = true;
            graph->setLayer(QCPHandle<QCPLayer>(other));
            moved = graph->layer().get() == other;
        },
        Qt::DirectConnection);

    delete graph;
    QVERIFY2(asked, "the slot never ran while the layerable was being destroyed");
    QVERIFY2(!moved, "a dying layerable moved to another layer");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// Adding a dying plottable to a legend makes no row: the row would take a layout cell, drawn by
// nothing, because its plottable dies before the next replot.
void TestTeardown::aDyingPlottableLeavesNoLegendRow()
{
    QCustomPlot plot;
    QCPLegend* const legend = plot.legend.get();
    QVERIFY(legend);
    bool added = false;
    QCPGraph* const graph
        = plot.add(std::unique_ptr<ProbeLegendAsker>(new ProbeLegendAsker(added))).get();
    QVERIFY2(graph, "the plot did not take the probe");
    // The row goes, the plottable still wants one: the state a dying plottable is in when a slot
    // its teardown runs asks for its row.
    legend->clearItems();
    QVERIFY2(!legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(graph)),
             "the legend kept the probe's row");

    delete graph;

    QVERIFY2(!added, "a legend kept a row for a plottable that is being destroyed");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A radial axis that has left its area and started its destructor is not listed again: the area
// would keep the row of an axis whose own teardown already unlisted it once.
void TestTeardown::aRadialAxisAskedWhileItIsDyingIsNotListed()
{
    QCustomPlot plot;
    QCPPolarArea* const area = plot.add<QCPPolarArea>(1, 0).get();
    const QCPHandle<QCPPolarAxisRadial> radial = area->addRadialAxis();
    QVERIFY(radial);
    const QCPHandle<QCPCoordinateSystem> system
        = area->system(area->angularAxis(), QCPHandle<QCPAxisBase>(radial));
    QVERIFY2(system, "the area refused the system of its angular and radial axes");
    const int before = area->radialAxisCount();
    bool asked = false;
    bool listed = false;
    QObject::connect(
        system.get(), &QObject::destroyed, area,
        [area, radial, before, &asked, &listed]
        {
            asked = true;
            listed = bool(area->addRadialAxis(radial));
            if (listed)
                area->removeRadialAxis(radial); // a run that took it leaves the area consistent
            else
                listed = area->radialAxisCount() != before - 1;
        },
        Qt::DirectConnection);

    area->removeRadialAxis(radial);

    runDeferredDeletes(); // the teardown the slot watches runs with the free
    QVERIFY2(asked, "the slot never ran while the radial axis was being destroyed");
    QVERIFY2(!listed, "the area listed a radial axis that was being destroyed");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A live polar area of a dying plot makes no radial axis: the plot is the owner that would have to
// carry it, and it is already deleting what it has.
void TestTeardown::aRadialAxisAskedOfALiveAreaOfADyingPlotIsNotMade()
{
    auto plot = std::make_unique<QCustomPlot>();
    // The area that asks is made first, so the other one is deleted first and the slot runs while
    // this one is still whole.
    QCPPolarArea* const area = plot->add<QCPPolarArea>(1, 0).get();
    QCPPolarArea* const dying = plot->add<QCPPolarArea>(1, 1).get();
    const int before = area->radialAxisCount();
    bool asked = false;
    bool made = false;
    QObject::connect(
        dying->grid().get(), &QObject::destroyed, dying,
        [area, before, &asked, &made]
        {
            asked = true;
            made = bool(area->addRadialAxis()) || area->radialAxisCount() != before;
        },
        Qt::DirectConnection);

    plot.reset();
    QVERIFY2(asked, "the slot never ran while the plot was being destroyed");
    QVERIFY2(!made, "a live area of a dying plot made a radial axis");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// The raw parent-anchor setter asks the anchor's owner as the handle form does: an item in its
// destructor takes no parent anchor, its own included.
void TestTeardown::aParentAnchorOfADyingItemIsRefusedQuietly()
{
    QCustomPlot plot;
    bool asked = false;
    bool accepted = false;
    {
        ProbeAnchoringItem item(asked, accepted);
    }

    QVERIFY2(asked, "the item never asked while its destructor ran");
    QVERIFY2(!accepted, "a dying item took a parent anchor");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A member of a group being made must have a plot, but a member that is already going is refused
// quietly before that: a plotless element in its destructor is not a mistake.
void TestTeardown::anAlignmentGroupGivenADyingPlotlessMemberIsQuiet()
{
    auto grid = std::make_unique<QCPLayoutGrid>();
    auto child = std::make_unique<QCPLayoutGrid>();
    QCPLayoutGrid* const childRaw = child.get();
    QVERIFY2(grid->addElement(0, 0, std::move(child)), "the grid took no child");
    const QCPHandle<QCPLayoutElement> dying(grid.get());
    bool asked = false;
    QPointer<QCPAlignmentGroup> group;
    // The member is a child of no plot, and its child's teardown is a slot its own destructor
    // runs: the member is dying there, and a dead handle would be a different answer.
    QObject::connect(
        childRaw, &QObject::destroyed, childRaw,
        [dying, &asked, &group]
        {
            asked = true;
            group = QCPAlignmentGroup::create({ dying }, QCP::msLeft);
        },
        Qt::DirectConnection);

    grid.reset();
    QVERIFY2(asked, "the slot never ran while the member was being destroyed");
    QVERIFY2(!group, "an alignment group was made with no member that could join it");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}


namespace
{
//! What a graph's parts answer while its own teardown runs.
struct GraphParts
{
    int rows = -1;
    double gap = -1.0;
    int points = -1;
    QColor decoration;
};

//! A graph that reads and sets every part it holds from its own destructor. All of them are still
//! alive there: the owner's flag is up, nothing has been freed yet, so the part handles must keep
//! answering instead of reporting a part that is gone.
class ProbePartReader : public QCPGraph
{
public:
    explicit ProbePartReader(GraphParts& seen) : mSeen(seen) { }

    ~ProbePartReader() override
    {
        beginTeardown(this);
        auto source = dataSource();
        mSeen.rows = source.size();
        source.setGapThreshold(2.5);
        mSeen.gap = source.gapThreshold();
        mSeen.points = interface1D().dataCount();
        auto decoration = selectionDecorator();
        decoration.setPen(QPen(Qt::magenta, 2));
        mSeen.decoration = decoration.pen().color();
    }

private:
    GraphParts& mSeen;
};

//! A colour map that reads and sets its cells from its own destructor, before it frees them.
class ProbeCellReader : public QCPColorMap
{
public:
    ProbeCellReader(int& keySize, double& cell) : mKeySize(keySize), mCell(cell) { }

    ~ProbeCellReader() override
    {
        beginTeardown(this);
        auto cells = data();
        mKeySize = cells.keySize();
        cells.setCell(QCP::CellIndex { 1, 2 }, 7.5);
        mCell = cells.cell(QCP::CellIndex { 1, 2 });
    }

private:
    int& mKeySize;
    double& mCell;
};

//! A histogram that reads its bins from its own destructor.
class ProbeBinReader : public QCPHistogram
{
public:
    explicit ProbeBinReader(int& bins) : mBins(bins) { }

    ~ProbeBinReader() override
    {
        beginTeardown(this);
        mBins = histogram().binCount();
    }

private:
    int& mBins;
};

//! A colour map that reads its grid from its own destructor.
class ProbeGridReader : public QCPColorMap
{
public:
    explicit ProbeGridReader(int& columns) : mColumns(columns) { }

    ~ProbeGridReader() override
    {
        beginTeardown(this);
        mColumns = dataSource().xSize();
    }

private:
    int& mColumns;
};

//! A 2D histogram that reads its samples from its own destructor.
class ProbeSampleReader : public QCPHistogram2D
{
public:
    explicit ProbeSampleReader(int& samples) : mSamples(samples) { }

    ~ProbeSampleReader() override
    {
        beginTeardown(this);
        mSamples = dataSource().size();
    }

private:
    int& mSamples;
};

//! A graph that asks for another system from its own destructor: the dying answer must come before
//! the graph's own colour check.
class ProbeSystemAsker : public QCPGraph
{
public:
    ProbeSystemAsker(const QCPHandle<QCPCoordinateSystem>& system, bool& accepted)
        : mSystem(system), mAccepted(accepted)
    {
    }

    ~ProbeSystemAsker() override
    {
        beginTeardown(this);
        setSystem(mSystem);
        mAccepted = system().get() == mSystem.get();
    }

private:
    QCPHandle<QCPCoordinateSystem> mSystem;
    bool& mAccepted;
};

//! A polar graph that asks for a cartesian system from its own destructor, for the same reason.
class ProbePolarSystemAsker : public QCPPolarGraph
{
public:
    ProbePolarSystemAsker(const QCPHandle<QCPCoordinateSystem>& system, bool& accepted)
        : mSystem(system), mAccepted(accepted)
    {
    }

    ~ProbePolarSystemAsker() override
    {
        beginTeardown(this);
        setSystem(mSystem);
        mAccepted = system().get() == mSystem.get();
    }

private:
    QCPHandle<QCPCoordinateSystem> mSystem;
    bool& mAccepted;
};
} // namespace

// A plottable whose own teardown has started still hands out every part it holds: they are freed
// later in the same destructor, and until then reading and setting them is no mistake.
void TestTeardown::aDyingPlottablesPartsAnswerWhileTheyAreAlive()
{
    QCustomPlot plot;

    GraphParts parts;
    auto* const reader = plot.add(std::unique_ptr<ProbePartReader>(new ProbePartReader(parts))).get();
    QVERIFY2(reader, "the plot did not take the graph probe");
    reader->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 4, 5, 6 });
    delete reader;
    QCOMPARE(parts.rows, 3);
    QCOMPARE(parts.gap, 2.5);
    QCOMPARE(parts.points, 3);
    QCOMPARE(parts.decoration, QColor(Qt::magenta));
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());

    int keySize = -1;
    double cell = 0.0;
    auto* const map
        = plot.add(std::unique_ptr<ProbeCellReader>(new ProbeCellReader(keySize, cell))).get();
    QVERIFY2(map, "the plot did not take the colour map probe");
    map->setData(QCPColorMapData(QCP::GridSize { 2, 3 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 2) }));
    delete map;
    QCOMPARE(keySize, 2);
    QCOMPARE(cell, 7.5);
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());

    int bins = -1;
    auto* const histogram
        = plot.add(std::unique_ptr<ProbeBinReader>(new ProbeBinReader(bins))).get();
    QVERIFY2(histogram, "the plot did not take the histogram probe");
    histogram->setBinned({ 0, 1, 2 }, { { 3, 5 } });
    delete histogram;
    QCOMPARE(bins, 2);
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());

    int columns = -1;
    auto* const grid
        = plot.add(std::unique_ptr<ProbeGridReader>(new ProbeGridReader(columns))).get();
    QVERIFY2(grid, "the plot did not take the colour map 2D probe");
    grid->setData(std::vector<double> { 0, 1, 2, 3 }, std::vector<double> { 0, 1 },
                  std::vector<double> { 1, 2, 3, 4, 5, 6, 7, 8 });
    delete grid;
    QCOMPARE(columns, 4);
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());

    int samples = -1;
    auto* const histogram2d
        = plot.add(std::unique_ptr<ProbeSampleReader>(new ProbeSampleReader(samples))).get();
    QVERIFY2(histogram2d, "the plot did not take the 2D histogram probe");
    histogram2d->setData(std::vector<double> { 0, 1, 2 }, std::vector<double> { 0, 10, 20 });
    delete histogram2d;
    QCOMPARE(samples, 3);
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// The window a group's membersChanged slot runs in is a plottable being destroyed, and the
// selection decorator it still holds is freed only after that slot: the handle keeps answering.
void TestTeardown::aDyingPlottableStillHandsOutItsLiveDecorator()
{
    QCustomPlot plot;
    QCPGraph* const graph = plot.add<QCPGraph>().get();
    QVERIFY(graph);
    QCPPlottableGroup* const group = plot.addPlottableGroup(QStringLiteral("group")).get();
    QVERIFY(group);
    group->addMember(QCPHandle<QCPPlottable>(graph));
    bool asked = false;
    bool wrote = false;
    QObject::connect(
        group, &QCPPlottableGroup::membersChanged, group,
        [graph, &asked, &wrote]
        {
            if (asked)
                return;
            asked = true;
            auto decoration = graph->selectionDecorator();
            decoration.setPen(QPen(Qt::magenta, 2));
            wrote = decoration.pen().color() == QColor(Qt::magenta);
        },
        Qt::DirectConnection);

    delete graph;
    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QVERIFY2(wrote, "a dying plottable's selection decorator did not take a pen");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A part freed before the plottable's own destructor reaches its slots answers as gone: the handle
// is empty and a read reports once, rather than reading a member that no longer exists.
void TestTeardown::aFreedPartOfADyingPlottableIsEmpty()
{
    QCustomPlot plot;
    QCPGraph* const graph = plot.add<QCPGraph>().get();
    QVERIFY(graph);
    graph->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 4, 5, 6 });
    QCPPlottableGroup* const group = plot.addPlottableGroup(QStringLiteral("group")).get();
    QVERIFY(group);
    group->addMember(QCPHandle<QCPPlottable>(graph));
    bool asked = false;
    bool empty = false;
    int size = -1;
    QObject::connect(
        group, &QCPPlottableGroup::membersChanged, group,
        [graph, &asked, &empty, &size]
        {
            if (asked)
                return;
            asked = true;
            const auto source = graph->dataSource();
            empty = !source;
            size = source.size();
        },
        Qt::DirectConnection);

    delete graph;
    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QVERIFY2(empty, "a data source freed with its graph still answered");
    QCOMPARE(size, 0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

// A dying plottable that asks for its legend row back is not reported: the row is refused quietly,
// and setWantsLegend must not turn that quiet refusal into a mistake.
void TestTeardown::aDyingPlottableAskedForALegendRowIsQuiet()
{
    QCustomPlot plot;
    QCPGraph* const graph = plot.add<QCPGraph>().get();
    QVERIFY(graph);
    graph->setWantsLegend(false);
    QCOMPARE(plot.legend->itemCount(), 0);
    QCPPlottableGroup* const group = plot.addPlottableGroup(QStringLiteral("group")).get();
    QVERIFY(group);
    group->addMember(QCPHandle<QCPPlottable>(graph));
    bool asked = false;
    QObject::connect(
        group, &QCPPlottableGroup::membersChanged, group,
        [graph, &asked]
        {
            if (asked)
                return;
            asked = true;
            graph->setWantsLegend(true);
        },
        Qt::DirectConnection);

    delete graph;
    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QCOMPARE(plot.legend->itemCount(), 0);
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A graph being destroyed keeps the system it has: the dying answer comes before the graph's own
// colour check, which would report the polar system it is offered.
void TestTeardown::aDyingGraphAskedForANonRectSystemIsQuiet()
{
    QCustomPlot plot;
    QCPPolarArea* const area = plot.add<QCPPolarArea>(1, 0).get();
    QVERIFY2(area, "the plot did not take a polar area");
    const QCPHandle<QCPPolarAxisRadial> radial = area->addRadialAxis();
    QVERIFY(radial);
    const QCPHandle<QCPCoordinateSystem> polarSystem
        = area->system(area->angularAxis(), QCPHandle<QCPAxisBase>(radial));
    QVERIFY2(polarSystem, "the area made no system");

    bool accepted = true;
    auto* const graph
        = plot.add(std::unique_ptr<ProbeSystemAsker>(new ProbeSystemAsker(polarSystem, accepted)))
              .get();
    QVERIFY2(graph, "the plot did not take the graph probe");
    graph->setData(QVector<double> { 1, 2 }, QVector<double> { 3, 4 });
    graph->setColorValues(std::vector<double> { 0.0, 1.0 });
    QVERIFY2(graph->hasColorValues(), "the probe has no colour values to guard");

    delete graph;

    QVERIFY2(!accepted, "a dying graph took another system");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A polar graph being destroyed keeps its polar system: the base's dying answer must come before
// the polar override's own check, which would report the cartesian system it is offered.
void TestTeardown::aDyingPolarGraphAskedForACartesianSystemIsQuiet()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.axisRect();
    QVERIFY(rect);
    const QCPHandle<QCPCoordinateSystem> cartesian
        = rect->system(rect->axis(QCPAxis::atBottom), rect->axis(QCPAxis::atLeft));
    QVERIFY(cartesian);

    QCPPolarArea* const area = plot.add<QCPPolarArea>(1, 0).get();
    QVERIFY2(area, "the plot did not take a polar area");
    QVERIFY(area->addRadialAxis());
    bool accepted = true;
    auto* const graph
        = area->add(std::unique_ptr<ProbePolarSystemAsker>(
                        new ProbePolarSystemAsker(cartesian, accepted)))
              .get();
    QVERIFY2(graph, "the area did not take the polar graph probe");
    QVERIFY2(graph->system(), "the polar probe draws in no system");

    delete graph;

    QVERIFY2(!accepted, "a dying polar graph took a cartesian system");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}


namespace
{
//! An item that claims a frame, an area and a clip area while its own teardown runs. The item is
//! going, so none of them is taken: what it already had stays, and nothing is reported.
class ProbeFrameItem : public QCPItemLine
{
public:
    ProbeFrameItem(const QCPHandle<QCPCoordinateSystem>& frame, const QCPHandle<QCPArea>& area,
                   const QCPHandle<QCPArea>& clip, bool& tookFrame, bool& tookArea, bool& tookClip)
        : mFrame(frame), mArea(area), mClip(clip), mPosition(positions().first()),
          mTookFrame(tookFrame), mTookArea(tookArea), mTookClip(tookClip)
    {
    }

    ~ProbeFrameItem() override
    {
        beginTeardown(this);
        mPosition->setSystem(mFrame);
        mTookFrame = mPosition->system().get() == mFrame.get();
        mPosition->setArea(mArea);
        mTookArea = mPosition->area().get() == mArea.get();
        setClipArea(mClip);
        mTookClip = clipArea().get() == mClip.get();
    }

private:
    QCPHandle<QCPCoordinateSystem> mFrame;
    QCPHandle<QCPArea> mArea;
    QCPHandle<QCPArea> mClip;
    const QCPItemPositionOps mPosition;
    bool& mTookFrame;
    bool& mTookArea;
    bool& mTookClip;
};
} // namespace

// A group is made for all its members or for none: a member without a plot is reported before any
// member joins, so the ones that could join stay where they are.
void TestTeardown::aGroupGivenAPlotlessMemberTakesNone()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    QVERIFY2(rect, "the plot did not take a rect");
    const QCPHandle<QCPLayoutElement> member(rect);
    const QPointer<QCPAlignmentGroup> first = QCPAlignmentGroup::create({ member }, QCP::msLeft);
    QVERIFY2(first, "the group did not take a live member");
    QVERIFY2(rect->alignmentGroup(QCP::msLeft) == first,
             "the live member did not join the first group");

    QCPLayoutGrid plotless; // on the stack: the group refuses it, so nobody owns it
    const QPointer<QCPAlignmentGroup> second
        = QCPAlignmentGroup::create({ member, QCPHandle<QCPLayoutElement>(&plotless) }, QCP::msLeft);

    QVERIFY2(!second, "a group was made for a member that has no plot");
    QVERIFY2(rect->alignmentGroup(QCP::msLeft) == first,
             "the group that was refused took the live member along");
    QVERIFY2(test_misuse::calls.size() == 1, "the plotless member was not reported exactly once");
}

// A row for a plottable that is going away would never be removed again: its own destruction has
// already been announced when the row is built, so the legend keeps it forever. It is refused, and
// the refused row is deleted.
void TestTeardown::aLegendTakesNoRowForADyingPlottable()
{
    QCustomPlot plot;
    QCPGraph* const graph = plot.add<QCPGraph>().get();
    QVERIFY2(graph, "the plot did not take a graph");
    QCPPlottableGroup* const group = plot.addPlottableGroup(QStringLiteral("group")).get();
    QVERIFY2(group, "the plot did not take a group");
    group->addMember(QCPHandle<QCPPlottable>(graph));

    bool asked = false;
    bool freed = false;
    int before = -1;
    int after = -1;
    QObject::connect(
        group, &QCPPlottableGroup::membersChanged, group,
        [&plot, graph, &asked, &freed, &before, &after]
        {
            if (asked)
                return;
            asked = true;
            auto row = std::make_unique<QCPPlottableLegendItem>(plot.legend.get(), graph);
            const QPointer<QCPPlottableLegendItem> watch(row.get());
            before = plot.legend->itemCount();
            plot.legend->addItem(std::move(row));
            after = plot.legend->itemCount();
            freed = watch.isNull();
        },
        Qt::DirectConnection);

    delete graph;
    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QCOMPARE(before, 0);
    QCOMPARE(after, 0);
    QVERIFY2(freed, "the legend kept the row it refused");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A dying item takes no frame, no area and no clip area: the setters that write them ask the item
// too, not only the object handed in.
void TestTeardown::aDyingItemTakesNoFrame()
{
    QCustomPlot plot;
    QCPAxisRect* const rect = plot.add<QCPAxisRect>(1, 0).get();
    QVERIFY2(rect, "the plot did not take a rect");
    const QCPHandle<QCPCoordinateSystem> frame
        = rect->system(rect->axis(QCPAxis::atBottom), rect->axis(QCPAxis::atLeft));
    QVERIFY2(frame, "the rect refused its own system");
    const QCPHandle<QCPArea> area(rect);

    bool tookFrame = true;
    bool tookArea = true;
    bool tookClip = true;
    auto* const item = plot.add(std::unique_ptr<ProbeFrameItem>(
                                    new ProbeFrameItem(frame, area, area, tookFrame, tookArea,
                                                       tookClip)))
                           .get();
    QVERIFY2(item, "the plot did not take the item probe");

    delete item;

    QVERIFY2(!tookFrame, "a dying item took a frame");
    QVERIFY2(!tookArea, "a dying item took an area");
    QVERIFY2(!tookClip, "a dying item took a clip area");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A rect of a plot that is being destroyed takes no plottable, whatever the pair of axes it is
// handed: the dying plot is asked before the ownership check that would report the pair.
void TestTeardown::aRectOfADyingPlotTakesNoPlottable()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCPAxisRect* const rect = ownedPlot->add<QCPAxisRect>(1, 0).get();
    QVERIFY2(rect, "the plot did not take a rect");
    // Another rect's pair: the ownership check would report it, the dying plot must answer first.
    const QCPHandle<QCPAxis> key = ownedPlot->axisRect()->axis(QCPAxis::atBottom);
    const QCPHandle<QCPAxis> value = ownedPlot->axisRect()->axis(QCPAxis::atLeft);
    QCPGraph* const graph = ownedPlot->add<QCPGraph>().get();
    QVERIFY2(graph, "the plot did not take a graph");
    bool asked = false;
    qcp::HandleFor<QCPGraph> taken;
    QObject::connect(
        graph, &QObject::destroyed, rect,
        [&asked, &taken, rect, key, value]
        {
            asked = true;
            taken = rect->add<QCPGraph>(key, value);
        },
        Qt::DirectConnection);

    // Removed first, so the graph is freed by the plot's own teardown while the rect is still
    // there: the slot the graph's free runs is the one that must find a dying plot.
    ownedPlot->removeGraph(QCPHandle<QCPGraph>(graph));
    ownedPlot.reset();
    QVERIFY2(asked, "the slot never ran while the rect was being destroyed");
    QVERIFY2(!taken, "a rect of a dying plot took a plottable");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// The same for a layout that belongs to the plot being destroyed, whatever element it is handed.
void TestTeardown::aLayoutOfADyingPlotTakesNoElement()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCPAxisRect* const rect = ownedPlot->add<QCPAxisRect>(1, 0).get();
    QVERIFY2(rect, "the plot did not take a rect");
    WitnessGrid grid;
    grid.join(ownedPlot.get());
    bool asked = false;
    QCPHandle<QCPLayoutElement> taken;
    QObject::connect(
        rect->axis(QCPAxis::atBottom).get()->grid().get(), &QObject::destroyed, rect,
        [&asked, &taken, &grid]
        {
            asked = true;
            taken = grid.addElement(std::make_unique<QCPLayoutGrid>());
        },
        Qt::DirectConnection);

    ownedPlot.reset();
    QVERIFY2(asked, "the slot never ran while the rect was being destroyed");
    QVERIFY2(!taken, "a layout of a dying plot took an element");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A graph whose plot is being destroyed is told nothing when it asks for its legend row: the plot
// takes no new row, and that refusal is the answer rather than a misuse.
void TestTeardown::aPlottableAskedForALegendRowWhileItsPlotDiesIsQuiet()
{
    auto plot = std::make_unique<QCustomPlot>();
    QCPGraph* const asked = plot->addGraph();
    QCPGraph* const last = plot->addGraph();
    QVERIFY2(asked && last, "the plot did not take two graphs");
    asked->setWantsLegend(false);
    QCOMPARE(plot->legend->itemCount(), 1);
    bool ran = false;
    QObject::connect(
        last, &QObject::destroyed, plot.get(),
        [&ran, asked]
        {
            ran = true;
            asked->setWantsLegend(true);
        },
        Qt::DirectConnection);

    // The graph that runs the slot is freed by the plot's own teardown, while the graph it asks is
    // still there: the slot must reach a dying plot, not a freed sibling.
    plot->removeGraph(QCPHandle<QCPGraph>(last));
    plot.reset();

    QVERIFY2(ran, "the slot never ran while the plot was being destroyed");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A graph's parts are gone once its own destructor has run, even though slots still run from the
// plottable part of it: every part handle must answer empty instead of reading the L2 bins the
// graph freed, and only the read that asks again reports.
void TestTeardown::aDrawnGraphsPartsAreQuietWhileItsBaseDestructorRuns()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPGraph* const graph = plot.add<QCPGraph>().get();
    QVERIFY(graph);
    const int count = 200'000;
    std::vector<double> keys(static_cast<size_t>(count));
    std::vector<double> values(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        keys[static_cast<size_t>(i)] = i;
        values[static_cast<size_t>(i)] = std::sin(i * 0.001);
    }
    QSignalSpy finished(&graph->pipeline(), &QCPGraphPipeline::finished);
    plot.xAxis->setRange(0, count - 1);
    plot.yAxis->setRange(-1, 1);
    graph->setData(std::move(keys), std::move(values));
    plot.replot();
    QVERIFY(QTest::qWaitFor([&] { return finished.count() >= 1; }, 30'000));
    plot.replot();
    QVERIFY2(graph->drawnDataSource().size() < graph->dataSource().size(),
             "the test needs the L2 bins");

    QCPPlottableGroup* const group = plot.addPlottableGroup(QStringLiteral("group")).get();
    QVERIFY(group);
    group->addMember(QCPHandle<QCPPlottable>(graph));
    bool asked = false;
    bool sourceEmpty = false;
    bool drawnEmpty = false;
    int rows = -1;
    bool decoratorAlive = false;
    QObject::connect(
        group, &QCPPlottableGroup::membersChanged, group,
        [graph, &asked, &sourceEmpty, &drawnEmpty, &rows, &decoratorAlive]
        {
            if (asked)
                return;
            asked = true;
            sourceEmpty = !graph->dataSource();
            const auto drawn = graph->drawnDataSource();
            drawnEmpty = !drawn;
            rows = drawn.size();
            decoratorAlive = graph->selectionDecorator().get() != nullptr;
        },
        Qt::DirectConnection);

    delete graph;
    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QVERIFY2(sourceEmpty, "the data source of a graph whose destructor ran still answered");
    QVERIFY2(drawnEmpty, "the drawn data source of a graph whose destructor ran still answered");
    QCOMPARE(rows, 0);
    QVERIFY2(decoratorAlive, "the decorator lives until the plottable's destructor reaches it");
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

// A plottable that asks for its legend row while the legend is being destroyed is answered
// quietly: the legend takes nothing any more, and that is not a misuse.
void TestTeardown::aPlottableAskedForItsRowWhileTheLegendDiesIsQuiet()
{
    QCustomPlot plot;
    QCPGraph* const waiting = plot.addGraph();
    QCPGraph* const asking = plot.addGraph();
    QVERIFY(waiting && asking);
    asking->setWantsLegend(false);
    QCOMPARE(plot.legend->itemCount(), 1);
    const QCPHandle<QCPLegendItem> row = plot.legend->item(0);
    QVERIFY(row);
    bool ran = false;
    bool wants = false;
    QObject::connect(
        row.get(), &QObject::destroyed, &plot,
        [&ran, &wants, asking]
        {
            ran = true;
            asking->setWantsLegend(true);
            wants = asking->wantsLegend();
        },
        Qt::DirectConnection);

    delete plot.legend.get();

    QVERIFY2(ran, "the slot never ran while the legend was being destroyed");
    QVERIFY2(wants, "a plottable asking a dying legend for its row was not marked as wanting one");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A member leaving a group while the legend dies gets no row back: the group's restore asks the
// legend, which refuses quietly, and the detach reports nothing.
void TestTeardown::aGroupedPlottableLeavesItsGroupWhileTheLegendDiesQuietly()
{
    QCustomPlot plot;
    QCPGraph* const grouped = plot.addGraph();
    QVERIFY(grouped);
    QCPPlottableGroup* const group = plot.addPlottableGroup(QStringLiteral("group")).get();
    QVERIFY(group);
    group->addMember(QCPHandle<QCPPlottable>(grouped));
    QCOMPARE(plot.legend->itemCount(), 1);
    const QCPHandle<QCPLegendItem> row = plot.legend->item(0);
    QVERIFY(row);
    bool ran = false;
    QObject::connect(
        row.get(), &QObject::destroyed, &plot,
        [&ran, group, grouped]
        {
            ran = true;
            group->removeMember(QCPHandle<QCPPlottable>(grouped));
        },
        Qt::DirectConnection);

    delete plot.legend.get();

    QVERIFY2(ran, "the slot never ran while the legend was being destroyed");
    QVERIFY2(group->members().isEmpty(), "the member stayed in its group");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A detach asked of a plottable whose destructor started is answered: leaving takes nothing, so
// the request is not refused, and the flag follows it.
void TestTeardown::aDetachAskedOfADyingPlottableIsAnswered()
{
    QCustomPlot plot;
    QCPGraph* const graph = plot.add<QCPGraph>().get();
    QVERIFY(graph);
    QCPPlottableGroup* const group = plot.addPlottableGroup(QStringLiteral("group")).get();
    QVERIFY(group);
    group->addMember(QCPHandle<QCPPlottable>(graph));
    graph->setWantsLegend(true);
    QVERIFY(graph->wantsLegend());
    bool asked = false;
    bool detached = false;
    QObject::connect(
        group, &QCPPlottableGroup::membersChanged, group,
        [graph, &asked, &detached]
        {
            if (asked)
                return;
            asked = true;
            graph->setWantsLegend(false);
            detached = !graph->wantsLegend();
        },
        Qt::DirectConnection);

    delete graph;
    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QVERIFY2(detached, "a dying plottable refused to be told it wants no legend row");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A legend row built for a plottable whose destructor started is refused, whatever kind of row it
// is: the intervals' own row is no plottable row, and it used to slip past the guard.
void TestTeardown::aLegendTakesNoRowForADyingIntervals()
{
    QCustomPlot plot;
    QCPIntervals* const intervals = plot.add<QCPIntervals>().get();
    QVERIFY(intervals);
    QCOMPARE(plot.legend->itemCount(), 1);
    QCPPlottableGroup* const group = plot.addPlottableGroup(QStringLiteral("group")).get();
    QVERIFY(group);
    group->addMember(QCPHandle<QCPPlottable>(intervals));
    QCOMPARE(plot.legend->itemCount(), 1);
    bool asked = false;
    bool accepted = true;
    bool freed = false;
    int before = -1;
    int after = -1;
    QObject::connect(
        group, &QCPPlottableGroup::membersChanged, group,
        [&asked, &accepted, &freed, &before, &after, &plot, intervals]
        {
            if (asked)
                return;
            asked = true;
            auto row = std::make_unique<QCPIntervalsLegendItem>(plot.legend.get(), intervals);
            const QPointer<QCPIntervalsLegendItem> watch(row.get());
            before = plot.legend->itemCount();
            accepted = static_cast<bool>(plot.legend->addItem(std::move(row)));
            after = plot.legend->itemCount();
            freed = watch.isNull();
        },
        Qt::DirectConnection);

    delete intervals;
    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QVERIFY2(!accepted, "the legend took a row for a plottable whose destructor ran");
    QCOMPARE(before, after);
    QVERIFY2(freed, "the refused row was not freed");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// An alignment group asked for a live element whose plot is being destroyed takes nobody: the
// element's plot is leaving, so the group is not made (it would watch a dying plot).
void TestTeardown::anAlignmentGroupOfALiveMemberOfADyingPlotIsNotMade()
{
    auto ownedPlot = std::make_unique<QCustomPlot>();
    QCPAxisRect* const rect = ownedPlot->add<QCPAxisRect>(1, 0).get();
    QVERIFY2(rect, "the plot did not take a rect");
    QCPGraph* const graph = ownedPlot->add<QCPGraph>().get();
    QVERIFY2(graph, "the plot did not take a graph");
    bool asked = false;
    bool made = false;
    QPointer<QCPAlignmentGroup> created;
    QObject::connect(
        graph, &QObject::destroyed, ownedPlot.get(),
        [&asked, &made, &created, rect]
        {
            asked = true;
            created = QCPAlignmentGroup::create({ QCPHandle<QCPLayoutElement>(rect) }, QCP::msLeft);
            made = !created.isNull();
        },
        Qt::DirectConnection);

    // Removed first, so the graph is freed by the plot's own teardown while the rect is still
    // there.
    ownedPlot->removeGraph(QCPHandle<QCPGraph>(graph));
    ownedPlot.reset();
    QVERIFY2(asked, "the slot never ran while the plot was being destroyed");
    QVERIFY2(!made, "a group was made of a live element of a dying plot");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A graph's L2 bins and L1 cache are members freed before the pipeline QObject member they serve:
// a slot on the pipeline's destroyed() runs while the meta-object still says QCPGraph, so the
// handle's own rule cannot cover that window. The graph declares its parts freed before the first
// of them goes, and every part handle answers none there instead of reading freed bins.
void TestTeardown::aGraphsPartsAreQuietWhileItsPipelineDies()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPGraph* const graph = plot.add<QCPGraph>().get();
    QVERIFY(graph);
    const int count = 200'000;
    std::vector<double> keys(static_cast<size_t>(count));
    std::vector<double> values(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        keys[static_cast<size_t>(i)] = i;
        values[static_cast<size_t>(i)] = std::sin(i * 0.001);
    }
    QSignalSpy finished(&graph->pipeline(), &QCPGraphPipeline::finished);
    plot.xAxis->setRange(0, count - 1);
    plot.yAxis->setRange(-1, 1);
    graph->setData(std::move(keys), std::move(values));
    plot.replot();
    QVERIFY(QTest::qWaitFor([&] { return finished.count() >= 1; }, 30'000));
    plot.replot();
    QVERIFY2(graph->drawnDataSource().size() < graph->dataSource().size(),
             "the test needs the L2 bins");

    bool asked = false;
    bool drawnEmpty = false;
    bool sourceEmpty = false;
    bool decoratorAlive = false;
    bool interfaceAlive = false;
    int rows = -1;
    QObject::connect(
        &graph->pipeline(), &QObject::destroyed, &plot,
        [graph, &asked, &drawnEmpty, &sourceEmpty, &decoratorAlive, &interfaceAlive, &rows]
        {
            asked = true;
            drawnEmpty = !graph->drawnDataSource();
            sourceEmpty = !graph->dataSource();
            // A read through the handle: none reports once, where the freed bins answered the size.
            rows = graph->drawnDataSource().size();
            // The graph's own parts are gone; the base class's are freed later, by its destructor,
            // and still answer here.
            auto decoration = graph->selectionDecorator();
            decoration.setPen(QPen(Qt::magenta, 2));
            decoratorAlive = decoration.pen().color() == QColor(Qt::magenta);
            interfaceAlive = graph->interface1D().get() != nullptr;
        },
        Qt::DirectConnection);

    delete graph;
    QVERIFY2(asked, "the slot never ran while the graph's pipeline was being destroyed");
    QVERIFY2(drawnEmpty, "the drawn data source of a graph whose destructor ran still answered");
    QVERIFY2(sourceEmpty, "the data source of a graph whose destructor ran still answered");
    QCOMPARE(rows, 0);
    QVERIFY2(decoratorAlive, "a decorator the base destructor still holds was already gone");
    QVERIFY2(interfaceAlive, "a data interface the object still holds was already gone");
    // One read asked a part that is gone, and said so once; nothing else reported.
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

// A plottable added while the plot's legend is being destroyed joins the plot and is told nothing
// about its row: the legend answers quietly, so the plot's registration must not re-check that
// answer as a mistake.
void TestTeardown::aPlottableAddedWhileItsLegendDiesIsQuiet()
{
    QCustomPlot plot;
    QCPGraph* const first = plot.add<QCPGraph>().get();
    QVERIFY(first);
    const QCPHandle<QCPLegendItem> row = plot.legend->item(0);
    QVERIFY(row);
    bool asked = false;
    QPointer<QCPGraph> added;
    QObject::connect(
        row.get(), &QObject::destroyed, &plot,
        [&asked, &added, &plot]
        {
            asked = true;
            added = plot.add<QCPGraph>().get();
        },
        Qt::DirectConnection);

    delete plot.legend.get();
    QVERIFY2(asked, "the slot never ran while the legend was being destroyed");
    QVERIFY2(added, "the plot refused a plottable because its legend was on its way out");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}

// A layer deleted on a live plot takes its children out of it, and they hear it: no neighbour
// layer takes them (this was the plot's last), so the detach itself must say the layer is gone.
void TestTeardown::aChildOfALivePlotsLastLayerHearsItGo()
{
    QCustomPlot plot;
    QCPGraph* const child = plot.add<QCPGraph>().get();
    QVERIFY(child);
    QCPLayer* const only = child->layer().get();
    QVERIFY2(only, "the graph is on no layer");
    while (plot.layerCount() > 1)
    {
        QCPLayer* const spare = plot.layer(plot.layerCount() - 1).get() == only
            ? plot.layer(0).get()
            : plot.layer(plot.layerCount() - 1).get();
        plot.removeLayer(QCPHandle<QCPLayer>(spare));
    }
    QCOMPARE(plot.layerCount(), 1);

    QList<QPointer<QCPLayer>> heard;
    QObject::connect(
        child, &QCPLayerable::layerChanged, &plot,
        [&heard](QCPLayer* layer) { heard.append(layer); });

    delete only;

    QVERIFY2(!heard.isEmpty(), "the child of a deleted last layer never heard it go");
    QVERIFY2(heard.last().isNull(), "the child was told a layer it no longer has");
    QVERIFY2(!child->layer(), "the child stayed on the deleted layer");
    QVERIFY2(test_misuse::calls.empty(),
             test_misuse::calls.empty() ? "" : test_misuse::calls.front().where.c_str());
}
