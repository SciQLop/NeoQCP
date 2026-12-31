#include "test-alignment-group.h"

#include <functional>

#include <QHBoxLayout>
#include <QSignalSpy>
#include <QVBoxLayout>
#include <QWidget>

#include "qcustomplot.h"
#include "misuse.h"

namespace
{
int gMisuses = 0;

void recordMisuse(const char*, const char*) { ++gMisuses; }

QPoint plotOrigin(const QCustomPlot* plot)
{
    return plot->mapTo(plot->window(), QPoint(0, 0));
}

//! The pixel of one inner edge of a layout element, in the coordinates of the window it sits in.
int innerEdge(const QCPLayoutElement* element, const QCustomPlot* plot, QCP::MarginSide side)
{
    const QPoint origin = plotOrigin(plot);
    const QRect outer = element->outerRect();
    const QMargins margins = element->margins();
    switch (side)
    {
    case QCP::msLeft:
        return origin.x() + outer.left() + margins.left();
    case QCP::msRight:
        return origin.x() + outer.right() - margins.right();
    case QCP::msTop:
        return origin.y() + outer.top() + margins.top();
    case QCP::msBottom:
        return origin.y() + outer.bottom() - margins.bottom();
    default:
        return 0;
    }
}

int innerLeft(QCustomPlot* plot)
{
    return innerEdge(plot->axisRect(), plot, QCP::msLeft);
}

int innerRight(QCustomPlot* plot)
{
    return innerEdge(plot->axisRect(), plot, QCP::msRight);
}

//! A plot with one graph and, unless told otherwise, y labels wide enough to widen its left margin.
QCustomPlot* makePlot(bool wideLeftLabels = true)
{
    auto* plot = new QCustomPlot;
    plot->setMinimumSize(QSize(200, 80));
    QCP_CHECK(plot->addGraph(), "the plot cannot make a graph");
    plot->graph(0)->setData({ 0, 1 }, { 0, 1 });
    plot->yAxis->setRange(0, wideLeftLabels ? 1e9 : 10);
    plot->replot();
    return plot;
}

//! A window stacking the plots vertically, each shifted right by spacer pixels.
QWidget* makeStack(const QList<QCustomPlot*>& plots, int spacer = 0)
{
    auto* window = new QWidget;
    auto* column = new QVBoxLayout(window);
    for (auto* plot : plots)
    {
        auto* row = new QHBoxLayout;
        if (spacer > 0)
            row->addSpacing(spacer);
        row->addWidget(plot);
        column->addLayout(row);
    }
    return window;
}

//! A window that places the plots by geometry only: one plot's move or resize leaves the others.
QWidget* makeFreeStack(const QList<QCustomPlot*>& plots, int left = 0)
{
    auto* window = new QWidget;
    int top = 0;
    for (auto* plot : plots)
    {
        plot->setParent(window);
        plot->setGeometry(left, top, 300, 100);
        plot->show();
        top += 120;
    }
    window->resize(400, top);
    return window;
}

//! A window holding each plot in a container widget of its own, placed by geometry only.
QWidget* makeContainedStack(const QList<QCustomPlot*>& plots, int left = 0)
{
    auto* window = new QWidget;
    int top = 0;
    for (auto* plot : plots)
    {
        auto* container = new QWidget(window);
        container->setGeometry(left, top, 300, 100);
        plot->setParent(container);
        plot->setGeometry(0, 0, 300, 100);
        plot->show();
        container->show();
        top += 120;
    }
    window->resize(400, top);
    return window;
}

//! Calls \a action for each event of \a type the watched object receives.
class EventSpy : public QObject
{
public:
    EventSpy(QEvent::Type type, std::function<void()> action)
        : mType(type), mAction(std::move(action)) { }
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == mType && mAction)
            std::exchange(mAction, nullptr)();
        return false;
    }

private:
    QEvent::Type mType;
    std::function<void()> mAction;
};

/*! Replots the plots until a round causes no extra repaint, so a group that marks its peers has
  settled. Returns false when that did not happen within maxRounds; roundsUsed gets the rounds. */
bool settle(const QList<QCustomPlot*>& plots, int maxRounds = 4, int* roundsUsed = nullptr)
{
    QList<int> counts(plots.size(), 0);
    QList<QMetaObject::Connection> connections;
    for (int i = 0; i < plots.size(); ++i)
        connections << QObject::connect(plots[i], &QCustomPlot::afterReplot, plots[i],
                                        [&counts, i] { ++counts[i]; });
    bool settled = false;
    int rounds = 0;
    while (rounds < maxRounds && !settled)
    {
        ++rounds;
        for (int& count : counts)
            count = 0;
        for (auto* plot : plots)
            plot->replot();
        QTest::qWait(20); // lets a peer's singleShot repaint run
        settled = true;
        for (int count : counts)
            if (count > 1)
                settled = false;
    }
    for (const QMetaObject::Connection& connection : connections)
        QObject::disconnect(connection);
    if (roundsUsed)
        *roundsUsed = rounds;
    return settled;
}

bool holds(const QPointer<QCPAlignmentGroup>& group, const QCPLayoutElement* element)
{
    return group && qcp::pointers(group->elements()).contains(element);
}

enum class Grouping
{
    none,
    alignment
};

//! One layout pass at \a size on a plot that was never shown, as the doc pictures render.
void renderOnce(QCustomPlot& plot, QSize size)
{
    plot.resize(size);
    plot.setViewport(plot.rect());
    plot.replot();
}

// docs/snippets/gallery.cpp, gallery_joint_density: a main rect with marginals above and right,
// the density's colour scale right of main. Returns main, top, right.
QList<QCPLayoutElement*> jointDensity(QCustomPlot& plot, Grouping grouping)
{
    QCPAxisRect* main = plot.axisRect();
    auto* density = plot.add<QCPColorMap>().get(); // its scale widens main's right
    density->data()->setSize(QCP::GridSize { 2, 2 });
    main->colorScale()->setDataRange(QCPRange(0, 250));
    plot.xAxis->setRange(-4, 4);
    plot.yAxis->setRange(-3, 5);
    QCPLayoutGrid* layout = plot.plotLayout();
    layout->insertRow(0);
    auto* top = new QCPAxisRect(&plot);
    auto* right = new QCPAxisRect(&plot);
    QCP_CHECK(layout->addElement(0, 0, std::unique_ptr<QCPAxisRect>(top)),
              "the layout cannot take the element");
    QCP_CHECK(layout->addElement(1, 1, std::unique_ptr<QCPAxisRect>(right)),
              "the layout cannot take the element");
    layout->setRowStretchFactors({ 1, 4 });
    layout->setColumnStretchFactors({ 4, 1 });
    for (QCPAxis* axis : top->axes() + right->axes())
        axis->setTickLabels(false);
    top->setAutoMargins(QCP::msLeft | QCP::msRight | QCP::msTop);
    top->setMargins(QMargins(0, 0, 0, 6));
    right->setAutoMargins(QCP::msTop | QCP::msBottom | QCP::msRight);
    right->setMargins(QMargins(6, 0, 0, 0));
    plot.xAxis->setLabel("x");
    plot.yAxis->setLabel("y");
    if (grouping == Grouping::alignment)
    {
        QCP_CHECK(QCPAlignmentGroup::create(
            { QCPHandle<QCPLayoutElement>(main), QCPHandle<QCPLayoutElement>(top) },
            QCP::msLeft | QCP::msRight),
              "the group cannot be made");
        QCP_CHECK(QCPAlignmentGroup::create(
            { QCPHandle<QCPLayoutElement>(main), QCPHandle<QCPLayoutElement>(right) },
            QCP::msTop | QCP::msBottom),
              "the group cannot be made");
    }
    return { main, top, right };
}

// documentation/doc-image-generator, genQCPColorScale: a vertical scale right of the rect, a
// horizontal one below it. Returns the rect, the vertical scale, the horizontal scale.
QList<QCPLayoutElement*> colourScaleLayout(QCustomPlot& plot, Grouping grouping)
{
    QCPAxisRect* rect = plot.axisRect();
    rect->setFrame();
    plot.xAxis->setTickLabels(false);
    plot.yAxis->setTickLabels(false);
    auto* vertical = new QCPColorScale(&plot);
    QCP_CHECK(plot.plotLayout()->addElement(0, 1, std::unique_ptr<QCPColorScale>(vertical)),
              "the layout cannot take the element");
    vertical->setDataScale(QCPScale::log());
    vertical->setDataRange(QCPRange(1, 1000));
    vertical->axis()->setTicker(QSharedPointer<QCPAxisTickerLog>(new QCPAxisTickerLog));
    vertical->axis()->setNumberFormat(QCP::NumberFormat { 'e', true, false });
    vertical->axis()->setNumberPrecision(0);
    auto* horizontal = new QCPColorScale(&plot);
    QCP_CHECK(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPColorScale>(horizontal)),
              "the layout cannot take the element");
    horizontal->setType(QCPAxis::atBottom);
    horizontal->setMinimumMargins(QMargins());
    horizontal->setDataRange(QCPRange(-5, 5));
    if (grouping == Grouping::alignment)
    {
        QCP_CHECK(QCPAlignmentGroup::create(
            { QCPHandle<QCPLayoutElement>(rect), QCPHandle<QCPLayoutElement>(vertical) },
            QCP::msTop | QCP::msBottom),
              "the group cannot be made");
        QCP_CHECK(QCPAlignmentGroup::create(
            { QCPHandle<QCPLayoutElement>(rect), QCPHandle<QCPLayoutElement>(horizontal) },
            QCP::msLeft | QCP::msRight),
              "the group cannot be made");
    }
    return { rect, vertical, horizontal };
}

// examples/plots, setupAdvancedAxesDemo: a wide rect above two rects in a sub layout, the right
// one fixed at 100x100. Returns the wide rect, the left and the right sub rect.
QList<QCPLayoutElement*> advancedAxes(QCustomPlot& plot, Grouping grouping)
{
    plot.plotLayout()->clear();
    auto* wide = new QCPAxisRect(&plot);
    wide->setFrame();
    wide->axis(QCPAxis::atRight, 0)->setTickLabels(true);
    QCP_CHECK(wide->addAxis(QCPAxis::atLeft),
              "the rect cannot take an axis");
    auto* subLayout = new QCPLayoutGrid;
    QCP_CHECK(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPAxisRect>(wide)),
              "the layout cannot take the element");
    QCP_CHECK(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPLayoutGrid>(subLayout)),
              "the layout cannot take the element");
    auto* subLeft = new QCPAxisRect(&plot, false);
    auto* subRight = new QCPAxisRect(&plot, false);
    QCP_CHECK(subLayout->addElement(0, 0, std::unique_ptr<QCPAxisRect>(subLeft)),
              "the layout cannot take the element");
    QCP_CHECK(subLayout->addElement(0, 1, std::unique_ptr<QCPAxisRect>(subRight)),
              "the layout cannot take the element");
    subRight->setMaximumSize(QSize(100, 100));
    subRight->setMinimumSize(QSize(100, 100));
    QCP_CHECK(subLeft->addAxes(QCPAxis::atBottom | QCPAxis::atLeft).size() == 2,
              "the rect cannot take its two axes");
    QCP_CHECK(subRight->addAxes(QCPAxis::atBottom | QCPAxis::atRight).size() == 2,
              "the rect cannot take its two axes");
    subLeft->axis(QCPAxis::atLeft)->ticker()->setTickCount(2);
    subRight->axis(QCPAxis::atRight)->ticker()->setTickCount(2);
    subRight->axis(QCPAxis::atBottom)->ticker()->setTickCount(2);
    wide->axis(QCPAxis::atLeft, 1)->setRange(0, 1e6); // the extra left axis: a wide left margin
    if (grouping == Grouping::alignment)
    {
        QCP_CHECK(QCPAlignmentGroup::create(
            { QCPHandle<QCPLayoutElement>(subLeft), QCPHandle<QCPLayoutElement>(wide) },
            QCP::msLeft),
              "the group cannot be made");
        QCP_CHECK(QCPAlignmentGroup::create(
            { QCPHandle<QCPLayoutElement>(subRight), QCPHandle<QCPLayoutElement>(wide) },
            QCP::msRight),
              "the group cannot be made");
    }
    return { wide, subLeft, subRight };
}

// tests/manual, setupAlignmentGroupTest: the default rect above one with two axes on every side.
// Returns the two rects.
QList<QCPLayoutElement*> stackedPair(QCustomPlot& plot, Grouping grouping)
{
    QCPLayoutGrid* layout = plot.plotLayout();
    auto* lower = new QCPAxisRect(&plot);
    QCP_CHECK(layout->addElement(1, 0, std::unique_ptr<QCPAxisRect>(lower)),
              "the layout cannot take the element");
    const auto everySide = QCPAxis::atLeft | QCPAxis::atRight | QCPAxis::atBottom | QCPAxis::atTop;
    QCP_CHECK(lower->addAxes(everySide).size() == 4,
              "the rect cannot take its four axes");
    QCP_CHECK(lower->addAxes(everySide).size() == 4,
              "the rect cannot take its four axes");
    QCPLayoutElement* upper = layout->element(0, 0);
    if (grouping == Grouping::alignment)
        QCP_CHECK(QCPAlignmentGroup::create(
            { QCPHandle<QCPLayoutElement>(upper), QCPHandle<QCPLayoutElement>(lower) },
            QCP::msLeft | QCP::msRight),
              "the group cannot be made");
    return { upper, lower };
}

//! An axis rect that counts its layout passes.
class PassCountingRect : public QCPAxisRect
{
public:
    using QCPAxisRect::QCPAxisRect;
    int passes = 0;

    void updateLayout(UpdatePhase phase) override
    {
        QCPAxisRect::updateLayout(phase);
        if (phase == upLayout)
            ++passes;
    }
};

//! A fixed-width rect whose left margin grows on every call: its left edge never settles.
class RestlessRect : public PassCountingRect
{
public:
    using PassCountingRect::PassCountingRect;
    int calls = 0;

protected:
    int calculateAutoMargin(QCP::MarginSide side) override
    {
        return side == QCP::msLeft ? 15 + 5 * ++calls : QCPAxisRect::calculateAutoMargin(side);
    }
};

int innerSide(const QCPLayoutElement* element, QCP::MarginSide side)
{
    const QRect rect = element->rect();
    switch (side)
    {
    case QCP::msLeft:
        return rect.left();
    case QCP::msRight:
        return rect.right();
    case QCP::msTop:
        return rect.top();
    default:
        return rect.bottom();
    }
}

/* Where a group puts its shared edge: the innermost edge the members ask for on their own. Laid
   out without the group, each member's inner edge is exactly its own requirement (its outer edge
   moved in by its automatic margin), as long as its outer rect does not move; so the aligned edge
   is the largest of those left/top edges, or the smallest right/bottom one. */
int innermostAlone(const QList<QCPLayoutElement*>& ungrouped, QCP::MarginSide side)
{
    const bool growsInward = side == QCP::msLeft || side == QCP::msTop;
    int edge = innerSide(ungrouped.first(), side);
    for (const QCPLayoutElement* element : ungrouped)
        edge = growsInward ? qMax(edge, innerSide(element, side))
                           : qMin(edge, innerSide(element, side));
    return edge;
}

QList<QRect> outerRects(const QList<QCPLayoutElement*>& elements)
{
    QList<QRect> rects;
    for (const QCPLayoutElement* element : elements)
        rects << element->outerRect();
    return rects;
}
} // namespace

void TestAlignmentGroup::init()
{
    gMisuses = 0;
    qcp::setMisuseHandler(recordMisuse);
}

void TestAlignmentGroup::cleanup() { qcp::setMisuseHandler(nullptr); }

void TestAlignmentGroup::leftEdgesAlignAcrossPlots()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeStack({ a, b }, 24));
    window->resize(420, 260);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    QVERIFY(settle({ a, b }));
    const int beforeA = innerLeft(a);
    const int beforeB = innerLeft(b);
    QVERIFY2(beforeA != beforeB, "the two plots already start at the same inner left");

    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QCOMPARE(group->elements().size(), 2);
    QVERIFY(settle({ a, b }));
    QCOMPARE(innerLeft(a), innerLeft(b));
    QCOMPARE(innerLeft(a), beforeA); // the widest requirement keeps its edge
    QVERIFY2(innerLeft(b) > beforeB, "the narrower plot took the wider plot's margin");
}

void TestAlignmentGroup::rightEdgesAlignWithAColourScale()
{
    auto* a = makePlot(false);
    auto* b = makePlot(false);
    auto* map = b->add<QCPColorMap>().get();
    map->data()->setSize(QCP::GridSize { 2, 2 });
    b->axisRect()->colorScale()->setDataRange(QCPRange(0, 1));
    QScopedPointer<QWidget> window(makeStack({ a, b }));
    window->resize(420, 260);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    QVERIFY(settle({ a, b }));
    QVERIFY(innerRight(a) != innerRight(b));

    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QVERIFY(settle({ a, b }));
    QCOMPARE(innerRight(a), innerRight(b));
}

void TestAlignmentGroup::userColourScaleCellAligns()
{
    auto* plot = new QCustomPlot;
    plot->setMinimumSize(QSize(320, 200));
    QVERIFY(plot->addGraph());
    plot->graph(0)->setData({ 0, 1 }, { 0, 1 });
    plot->yAxis->setRange(0, 1e9);
    auto* scale = new QCPColorScale(plot);
    QVERIFY(plot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPColorScale>(scale)));
    scale->setDataRange(QCPRange(0, 1));
    plot->replot();
    QScopedPointer<QWidget> window(makeStack({ plot }));
    window->resize(360, 240);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    QVERIFY(settle({ plot }));
    QVERIFY(innerEdge(scale, plot, QCP::msTop) != innerEdge(plot->axisRect(), plot, QCP::msTop));

    const auto group = QCPAlignmentGroup::create(
        { plot->axisRect(), QCPHandle<QCPLayoutElement>(scale) }, QCP::msTop | QCP::msBottom);
    QVERIFY(group);
    QVERIFY(settle({ plot }));
    QCOMPARE(innerEdge(scale, plot, QCP::msTop), innerEdge(plot->axisRect(), plot, QCP::msTop));
    QCOMPARE(innerEdge(scale, plot, QCP::msBottom),
             innerEdge(plot->axisRect(), plot, QCP::msBottom));
}

void TestAlignmentGroup::stackedRectsInOnePlotAlign()
{
    auto* plot = new QCustomPlot;
    plot->setMinimumSize(QSize(300, 240));
    QVERIFY(plot->addGraph());
    plot->yAxis->setRange(0, 1e9);
    auto* second = new QCPAxisRect(plot);
    QVERIFY(plot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(second)));
    second->axis(QCPAxis::atLeft)->setRange(0, 10);
    plot->replot();
    QScopedPointer<QWidget> window(makeStack({ plot }));
    window->resize(340, 300);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    QVERIFY(settle({ plot }));
    QVERIFY(innerEdge(second, plot, QCP::msLeft) != innerEdge(plot->axisRect(), plot, QCP::msLeft));

    const auto group = QCPAlignmentGroup::create(
        { plot->axisRect(), QCPHandle<QCPLayoutElement>(second) });
    QVERIFY(group);
    QVERIFY(settle({ plot }));
    QCOMPARE(innerEdge(second, plot, QCP::msLeft), innerEdge(plot->axisRect(), plot, QCP::msLeft));
}

void TestAlignmentGroup::firstShowSettlesInTwoRepaints()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QScopedPointer<QWidget> window(makeStack({ a, b }, 24));
    window->resize(420, 260);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    int rounds = 0;
    QVERIFY(settle({ a, b }, 4, &rounds));
    QVERIFY2(rounds <= 2, qPrintable(QStringLiteral("%1 rounds").arg(rounds)));
    QCOMPARE(innerLeft(a), innerLeft(b));
}

void TestAlignmentGroup::aMemberResizedRealigns()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeFreeStack({ a, b }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() }, QCP::msRight);
    QVERIFY(group);
    QVERIFY(settle({ a, b }));
    QCOMPARE(innerRight(a), innerRight(b));

    b->resize(b->width() - 60, b->height());
    QTest::qWait(200); // only the group's own follow-up pass may relay the peer out
    QCOMPARE(innerRight(a), innerRight(b));
}

void TestAlignmentGroup::hiddenMemberIsLeftOut()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    auto* reference = makePlot(false); // the same plot, never grouped
    QScopedPointer<QWidget> window(makeFreeStack({ a, b, reference }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QVERIFY(settle({ a, b, reference }));
    QCOMPARE(innerLeft(a), innerLeft(b));
    QVERIFY(innerLeft(b) > innerLeft(reference)); // the wide labels moved B inwards
    const int own = innerLeft(reference);        // B's edge without the group

    a->hide();
    QTest::qWait(150); // no replot of B: hiding A must schedule it
    QCOMPARE(innerLeft(b), own);

    a->show();
    QTest::qWait(150);
    QCOMPARE(innerLeft(a), innerLeft(b));
    QVERIFY(innerLeft(b) > own);
}

void TestAlignmentGroup::destroyedPlotLeavesItsGroup()
{
    QScopedPointer<QCustomPlot> a(makePlot());
    QScopedPointer<QCustomPlot> b(makePlot());
    QScopedPointer<QCustomPlot> c(makePlot());
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect(), c->axisRect() });
    QVERIFY(group);
    QCOMPARE(group->elements().size(), 3);
    a.reset();
    QCOMPARE(group->elements().size(), 2);
    QCOMPARE(gMisuses, 0);

    QScopedPointer<QCustomPlot> holder(makePlot());
    auto* second = new QCPAxisRect(holder.data());
    QVERIFY(holder->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(second)));
    group->add(holder->axisRect());
    group->add(QCPHandle<QCPLayoutElement>(second));
    QCOMPARE(group->elements().size(), 4);
    holder.reset();
    QCOMPARE(group->elements().size(), 2);
    QCOMPARE(gMisuses, 0);
}

void TestAlignmentGroup::lastMemberLeavingDeletesTheGroup()
{
    QScopedPointer<QCustomPlot> a(makePlot());
    QScopedPointer<QCustomPlot> b(makePlot());
    QPointer<QCPAlignmentGroup> group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    group->remove(a->axisRect());
    QVERIFY(group);
    group->remove(b->axisRect());
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!group);
    a.reset();
    b.reset();
}

void TestAlignmentGroup::joiningAnotherGroupLeavesTheFirst()
{
    QScopedPointer<QCustomPlot> a(makePlot());
    QScopedPointer<QCustomPlot> b(makePlot());
    QScopedPointer<QCustomPlot> c(makePlot());
    const auto first = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    const auto second = QCPAlignmentGroup::create({ c->axisRect() });
    QVERIFY(first);
    QVERIFY(second);
    second->add(a->axisRect());
    QCOMPARE(first->elements().size(), 1);
    QCOMPARE(second->elements().size(), 2);
    QVERIFY(!qcp::pointers(first->elements()).contains(a->axisRect()));
    a.reset();
    b.reset();
    c.reset();
}

void TestAlignmentGroup::refusedCreate()
{
    QVERIFY(!QCPAlignmentGroup::create({}));
    QCOMPARE(gMisuses, 1);
    QVERIFY(!QCPAlignmentGroup::create(
        { QCPHandle<QCPLayoutElement>(static_cast<QCPLayoutElement*>(nullptr)) }));
    QCOMPARE(gMisuses, 2);
    QCPLayoutElement orphan;
    QVERIFY(!QCPAlignmentGroup::create({ QCPHandle<QCPLayoutElement>(&orphan) }));
    QCOMPARE(gMisuses, 3);
}

void TestAlignmentGroup::settledStackRepaintsNoPeer()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QScopedPointer<QWidget> window(makeStack({ a, b }, 24));
    window->resize(420, 260);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    QVERIFY(settle({ a, b }));

    int peerRepaints = 0;
    const auto connection = connect(a, &QCustomPlot::afterReplot, a,
                                    [&peerRepaints] { ++peerRepaints; });
    b->graph(0)->setData({ 0, 1 }, { 1, 0 });
    b->replot();
    QTest::qWait(200);
    QCOMPARE(peerRepaints, 0);

    b->yAxis->setRange(0, 1e12); // wider labels: the shared edge moves
    b->replot();
    QTest::qWait(200);
    QVERIFY2(peerRepaints >= 1, "the peer did not repaint after the shared edge moved");
    QObject::disconnect(connection);
    QVERIFY(settle({ a, b }));
    QCOMPARE(innerLeft(a), innerLeft(b));
}

void TestAlignmentGroup::aPeerMoveRepaintsNoOtherPlot()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeFreeStack({ a, b }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QVERIFY(settle({ a, b }));

    int repaints = 0;
    const auto counted
        = connect(a, &QCustomPlot::afterReplot, a, [&repaints] { ++repaints; });
    b->move(b->x(), b->y() + 10);
    QTest::qWait(200);
    disconnect(counted);
    QCOMPARE(repaints, 0);
}

void TestAlignmentGroup::aPeerHeightChangeRepaintsNoOtherPlot()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeFreeStack({ a, b }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QVERIFY(settle({ a, b }));

    int repaints = 0;
    const auto counted
        = connect(a, &QCustomPlot::afterReplot, a, [&repaints] { ++repaints; });
    b->resize(b->width(), b->height() + 20);
    QTest::qWait(200);
    disconnect(counted);
    QCOMPARE(repaints, 0);
}

void TestAlignmentGroup::aPeerSidewaysMoveRealigns()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeFreeStack({ a, b }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QVERIFY(settle({ a, b }));
    QCOMPARE(innerLeft(a), innerLeft(b));

    b->move(b->x() + 30, b->y());
    QVERIFY(settle({ a, b }));
    QCOMPARE(innerLeft(a), innerLeft(b));
}

void TestAlignmentGroup::aContainerSidewaysMoveRealigns()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeContainedStack({ a, b }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QVERIFY(settle({ a, b }));
    QCOMPARE(innerLeft(a), innerLeft(b));

    QWidget* container = b->parentWidget();
    container->move(container->x() + 30, container->y());
    QTest::qWait(200); // no replot by hand: the group must hear the move itself
    QCOMPARE(innerLeft(a), innerLeft(b));
}

void TestAlignmentGroup::aWindowMoveRepaintsNoPlot()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeContainedStack({ a, b }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QVERIFY(settle({ a, b }));

    int repaints = 0;
    const auto counted = connect(a, &QCustomPlot::afterReplot, a, [&repaints] { ++repaints; });
    const auto countedB = connect(b, &QCustomPlot::afterReplot, b, [&repaints] { ++repaints; });
    window->move(window->x() + 40, window->y() + 10);
    QTest::qWait(200);
    disconnect(counted);
    disconnect(countedB);
    QCOMPARE(repaints, 0);
}

void TestAlignmentGroup::aReparentedContainerIsHeard()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeContainedStack({ a, b }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);

    // The chain changes above the plot: b's container goes into a new middle widget.
    auto* middle = new QWidget(window.data());
    middle->setGeometry(0, 120, 400, 100);
    middle->show();
    QWidget* container = b->parentWidget();
    container->setParent(middle);
    container->move(24, 0);
    container->show();
    QVERIFY(settle({ a, b }));
    QCOMPARE(innerLeft(a), innerLeft(b));

    middle->move(middle->x() + 30, middle->y());
    QTest::qWait(200);
    QCOMPARE(innerLeft(a), innerLeft(b));

    // And the plot itself changes parent.
    auto* other = new QWidget(window.data());
    other->setGeometry(0, 120, 400, 100);
    other->show();
    b->setParent(other);
    b->setGeometry(24, 0, 300, 100);
    b->show();
    QVERIFY(settle({ a, b }));
    QCOMPARE(innerLeft(a), innerLeft(b));
    other->move(other->x() + 30, other->y());
    QTest::qWait(200);
    QCOMPARE(innerLeft(a), innerLeft(b));
}

void TestAlignmentGroup::aPlotThatLeftItsGroupIgnoresItsContainer()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeContainedStack({ a, b }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    group->remove(b->axisRect());
    QVERIFY(settle({ a, b }));

    int repaints = 0;
    const auto counted = connect(b, &QCustomPlot::afterReplot, b, [&repaints] { ++repaints; });
    QWidget* container = b->parentWidget();
    container->move(container->x() + 30, container->y());
    QTest::qWait(200);
    disconnect(counted);
    QCOMPARE(repaints, 0);
}

void TestAlignmentGroup::aPlotDeletedDuringItsContainerMoveIsSafe()
{
    for (const bool spyFirst : { true, false })
    {
        auto* a = makePlot();
        auto* b = makePlot(false);
        QScopedPointer<QWidget> window(makeContainedStack({ a, b }, 24));
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window.data()));
        QWidget* container = b->parentWidget();
        QPointer<QCustomPlot> watched(b);
        // A filter installed later sees the event first: try the plot's filter on either side.
        EventSpy spy(QEvent::Move, [&watched] { delete watched.data(); });
        if (spyFirst)
            container->installEventFilter(&spy);
        const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
        QVERIFY(group);
        if (!spyFirst)
            container->installEventFilter(&spy);
        QVERIFY(settle({ a, b }));

        container->move(container->x() + 30, container->y());
        QTest::qWait(100);
        QVERIFY(!watched);
        QVERIFY(settle({ a }));
        container->move(container->x() + 30, container->y()); // nothing left watching it
        QTest::qWait(50);
    }
}

void TestAlignmentGroup::aContainerDeletedAfterItsMoveIsSafe()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeContainedStack({ a, b }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QVERIFY(settle({ a, b }));

    // The move queues b's relayout; its container goes before that relayout runs.
    QPointer<QWidget> container(b->parentWidget());
    container->move(container->x() + 30, container->y());
    delete container.data();
    QTest::qWait(100);
    QVERIFY(settle({ a }));

    // A container deleted from the slot of the relayout its move caused.
    QPointer<QWidget> containerA(a->parentWidget());
    connect(a, &QCustomPlot::afterReplot, containerA.data(), [containerA] {
        if (containerA)
            containerA->deleteLater();
    });
    containerA->move(containerA->x() + 30, containerA->y());
    QTest::qWait(100);
    QVERIFY(!containerA);
}

void TestAlignmentGroup::anElementPutBackInItsLayoutIsWatched()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeContainedStack({ a, b }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    // The member names its plot but sits outside the plot's layout tree, where nothing of the plot is
    // aligned yet: only its return to the layout installs the watch (QCustomPlot::layoutAdopted), and
    // it follows its container from there.
    const int unaligned = innerLeft(b);
    auto kept = std::make_unique<QCPAxisRect>(b, true);
    QCPAxisRect* const rect = kept.get();
    const auto group = QCPAlignmentGroup::create(
        { a->axisRect(), QCPHandle<QCPLayoutElement>(rect) });
    QVERIFY(group);
    QVERIFY(b->plotLayout()->addElement(1, 0, std::move(kept)));
    QVERIFY(settle({ a, b }));
    QVERIFY2(innerEdge(rect, b, QCP::msLeft) != unaligned, "the member was never aligned");
    QCOMPARE(innerEdge(rect, b, QCP::msLeft), innerLeft(a));

    QWidget* container = b->parentWidget();
    container->move(container->x() + 30, container->y());
    QTest::qWait(200);
    QCOMPARE(innerEdge(rect, b, QCP::msLeft), innerLeft(a));
}

void TestAlignmentGroup::anAncestorThatBecameAWindowIsLeftAlone()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeContainedStack({ a, b }, 24));
    auto* middle = new QWidget(window.data());
    middle->setGeometry(0, 120, 400, 100);
    QWidget* container = b->parentWidget();
    container->setParent(middle);
    container->move(24, 0);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    QVERIFY(settle({ a, b }));

    // The container floats, like an undocked dock: the middle widget leaves b's chain.
    std::unique_ptr<QWidget> floating(container);
    container->setParent(nullptr);
    container->show();
    QVERIFY(QTest::qWaitForWindowExposed(container));
    QVERIFY(settle({ a, b }));
    int repaints = 0;
    const auto counted = connect(b, &QCustomPlot::afterReplot, b, [&repaints] { ++repaints; });
    middle->move(middle->x() + 30, middle->y());
    container->move(container->x() + 30, container->y()); // a window's own move
    QTest::qWait(200);
    disconnect(counted);
    QCOMPARE(repaints, 0);

    // Docked again: its moves count once more.
    container->setParent(window.data());
    (void)floating.release();
    container->move(24, 120);
    container->show();
    QVERIFY(settle({ a, b }));
    QCOMPARE(innerLeft(a), innerLeft(b));
    container->move(container->x() + 30, container->y());
    QTest::qWait(200);
    QCOMPARE(innerLeft(a), innerLeft(b));
}

void TestAlignmentGroup::aWindowPutIntoAWidgetIsWatchedThere()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeContainedStack({ a }, 24));
    window->resize(400, 240);
    // b lives in a window of its own when the group is made.
    auto* own = new QWidget;
    own->resize(400, 100);
    auto* container = new QWidget(own);
    container->setGeometry(24, 0, 300, 100);
    b->setParent(container);
    b->setGeometry(0, 0, 300, 100);
    window->show();
    own->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    QVERIFY(QTest::qWaitForWindowExposed(own));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);

    // That window goes into a holder inside the first window: the holder joins b's chain.
    auto* holder = new QWidget(window.data());
    holder->setGeometry(0, 120, 400, 100);
    own->setParent(holder);
    own->move(0, 0);
    own->show();
    holder->show();
    QVERIFY(settle({ a, b }));
    QCOMPARE(innerLeft(a), innerLeft(b));
    holder->move(holder->x() + 30, holder->y());
    QTest::qWait(200);
    QCOMPARE(innerLeft(a), innerLeft(b));
}

void TestAlignmentGroup::anAncestorsOtherFiltersHearItsReparent()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    QScopedPointer<QWidget> window(makeContainedStack({ a, b }, 24));
    auto* middle = new QWidget(window.data());
    QWidget* container = b->parentWidget();
    container->setParent(middle);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    bool heard = false;
    EventSpy later(QEvent::ParentChange, [&heard] { heard = true; });
    middle->installEventFilter(&later); // runs after the plot's filter
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() });
    QVERIFY(group);
    {
        // A filter removed before the event leaves a hole in front of the plot's filter.
        EventSpy gone(QEvent::None, nullptr);
        middle->installEventFilter(&gone);
        middle->removeEventFilter(&gone);
    }
    auto* other = new QWidget(window.data());
    middle->setParent(other);
    QVERIFY2(heard, "the plot's filter reshuffled the list Qt was walking");
}

void TestAlignmentGroup::sideBySideRectsAlignAndSettle()
{
    QCustomPlot plot;
    plot.resize(600, 300);
    QCPAxisRect* left = plot.axisRect();
    QCPAxisRect* right = new QCPAxisRect(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 1, std::unique_ptr<QCPAxisRect>(right)));
    // Only the left rect carries a tall top axis: the two want different top margins.
    left->axis(QCPAxis::atTop)->setVisible(true);
    left->axis(QCPAxis::atTop)->setTickLabels(true);
    left->axis(QCPAxis::atTop)->setLabel("top label");
    right->axis(QCPAxis::atTop)->setVisible(false);
    plot.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plot));

    QVERIFY(QCPAlignmentGroup::create(
        { QCPHandle<QCPLayoutElement>(left), QCPHandle<QCPLayoutElement>(right) },
        QCP::msTop | QCP::msBottom));
    int repaints = 0;
    const auto connection = QObject::connect(&plot, &QCustomPlot::afterReplot,
                                            [&repaints] { ++repaints; });
    plot.replot();
    // Each round waits for the group's own follow-up pass. Once a round is quiet, aligned
    // elements have stopped asking each other to lay out again.
    int round = 0;
    for (; round < 4; ++round)
    {
        repaints = 0;
        QTest::qWait(60);
        if (repaints == 0)
            break;
    }
    QObject::disconnect(connection);
    QVERIFY2(round < 4, "the side by side rects never settled");
    QCOMPARE(innerEdge(left, &plot, QCP::msTop), innerEdge(right, &plot, QCP::msTop));
    QCOMPARE(innerEdge(left, &plot, QCP::msBottom), innerEdge(right, &plot, QCP::msBottom));
}

void TestAlignmentGroup::anElementJoinsOneGroupPerSide()
{
    QScopedPointer<QCustomPlot> a(makePlot());
    QScopedPointer<QCustomPlot> b(makePlot());
    QScopedPointer<QCustomPlot> c(makePlot());
    const auto left = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() }, QCP::msLeft);
    const auto right = QCPAlignmentGroup::create({ a->axisRect(), c->axisRect() }, QCP::msRight);
    QVERIFY(holds(left, a->axisRect()));
    QVERIFY(holds(right, a->axisRect()));
    QCOMPARE(left->elements().size(), 2);
    QCOMPARE(right->elements().size(), 2);
    QCOMPARE(gMisuses, 0);
}

void TestAlignmentGroup::joiningForSomeSidesKeepsTheOthers()
{
    QScopedPointer<QCustomPlot> a(makePlot());
    QScopedPointer<QCustomPlot> b(makePlot());
    QScopedPointer<QCustomPlot> c(makePlot());
    const auto both = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() },
                                                QCP::msLeft | QCP::msRight);
    const auto right = QCPAlignmentGroup::create({ a->axisRect(), c->axisRect() }, QCP::msRight);
    QVERIFY(holds(both, a->axisRect())); // still there for its left side
    QVERIFY(holds(right, a->axisRect()));
    QCOMPARE(a->axisRect()->alignmentGroup(QCP::msLeft), both);
    QCOMPARE(a->axisRect()->alignmentGroup(QCP::msRight), right);
    QCOMPARE(b->axisRect()->alignmentGroup(QCP::msRight), both);

    // Joining for every side it holds leaves the group altogether.
    const auto other = QCPAlignmentGroup::create({ a->axisRect() }, QCP::msLeft);
    QVERIFY(!holds(both, a->axisRect()));
    QCOMPARE(both->elements().size(), 1);
    QCOMPARE(a->axisRect()->alignmentGroup(QCP::msLeft), other);
    QCOMPARE(a->axisRect()->alignmentGroup(QCP::msRight), right);

    // Joining again takes every side back, from both groups that held them meanwhile.
    both->add(a->axisRect());
    QCOMPARE(a->axisRect()->alignmentGroup(QCP::msLeft), both);
    QCOMPARE(a->axisRect()->alignmentGroup(QCP::msRight), both);
    QCOMPARE(qcp::pointers(right->elements()), QList<QCPLayoutElement*>({ c->axisRect() }));
    QVERIFY(!holds(other, a->axisRect()));
    QSignalSpy changes(both.data(), &QCPAlignmentGroup::membersChanged);
    both->add(a->axisRect()); // already holds every side: nothing changes
    QCOMPARE(changes.count(), 0);
    QCOMPARE(gMisuses, 0);
}

void TestAlignmentGroup::leavingOneGroupKeepsTheOther()
{
    QScopedPointer<QCustomPlot> a(makePlot());
    QScopedPointer<QCustomPlot> b(makePlot());
    QScopedPointer<QCustomPlot> c(makePlot());
    const auto left = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() }, QCP::msLeft);
    const auto right = QCPAlignmentGroup::create({ a->axisRect(), c->axisRect() }, QCP::msRight);
    left->remove(a->axisRect());
    QVERIFY(!holds(left, a->axisRect()));
    QVERIFY(holds(right, a->axisRect()));
    QVERIFY(!a->axisRect()->alignmentGroup(QCP::msLeft));
    QCOMPARE(a->axisRect()->alignmentGroup(QCP::msRight), right);
}

void TestAlignmentGroup::aDeletedGroupLeavesTheOtherSides()
{
    QScopedPointer<QCustomPlot> a(makePlot());
    QScopedPointer<QCustomPlot> b(makePlot());
    QScopedPointer<QCustomPlot> c(makePlot());
    QPointer<QCPAlignmentGroup> left
        = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() }, QCP::msLeft);
    const auto right = QCPAlignmentGroup::create({ a->axisRect(), c->axisRect() }, QCP::msRight);
    delete left.data();
    QVERIFY(!a->axisRect()->alignmentGroup(QCP::msLeft));
    QCOMPARE(a->axisRect()->alignmentGroup(QCP::msRight), right);
    a->replot(); // the deleted group's side lays out on its own
    b->replot();
    QVERIFY(holds(right, a->axisRect()));
    a.reset();
    QCOMPARE(right->elements().size(), 1);
}

void TestAlignmentGroup::aDeletedElementLeavesEveryGroup()
{
    QScopedPointer<QCustomPlot> a(makePlot());
    QScopedPointer<QCustomPlot> b(makePlot());
    auto* lower = new QCPAxisRect(a.data());
    QVERIFY(a->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(lower)));
    QPointer<QCPAlignmentGroup> left
        = QCPAlignmentGroup::create(
            { QCPHandle<QCPLayoutElement>(lower), b->axisRect() },
            QCP::msLeft);
    QPointer<QCPAlignmentGroup> right = QCPAlignmentGroup::create(
        { QCPHandle<QCPLayoutElement>(lower) },
        QCP::msRight);
    delete lower;
    QCOMPARE(left->elements().size(), 1);
    QCOMPARE(right->elements().size(), 0);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(left);
    QVERIFY(!right); // its last member left
    QCOMPARE(gMisuses, 0);
}

void TestAlignmentGroup::aBadSideHasNoGroup()
{
    QScopedPointer<QCustomPlot> a(makePlot());
    const auto group = QCPAlignmentGroup::create({ a->axisRect() }, QCP::msAll);
    QCOMPARE(a->axisRect()->alignmentGroup(QCP::msBottom), group);
    QVERIFY(!a->axisRect()->alignmentGroup(QCP::msAll));
    QCOMPARE(gMisuses, 1);
    QVERIFY(!a->axisRect()->alignmentGroup(QCP::msNone));
    QCOMPARE(gMisuses, 2);
    // A group with no side would hold members no side points to: they could never leave it.
    QVERIFY(!QCPAlignmentGroup::create({ a->axisRect() }, QCP::msNone));
    QCOMPARE(gMisuses, 3);
    QCOMPARE(a->axisRect()->alignmentGroup(QCP::msLeft), group);
}

/* The four tests below build a 2.x margin-group layout twice: without a group, and with the
   alignment groups that replace the margin groups. They render the aligned build once, as the doc
   pictures do. The outer rects must not move (the grid places them), so each shared edge lands on
   the innermost edge the members took alone (innermostAlone). */
void TestAlignmentGroup::jointDensityAlignsAfterOneRender()
{
    const QSize size(640, 500);
    QCustomPlot alonePlot;
    const auto alone = jointDensity(alonePlot, Grouping::none);
    renderOnce(alonePlot, size);
    QCustomPlot aligned;
    const auto elements = jointDensity(aligned, Grouping::alignment);
    renderOnce(aligned, size);
    QCOMPARE(outerRects(elements), outerRects(alone));

    const QCPLayoutElement* main = elements[0];
    QCOMPARE(innerSide(elements[1], QCP::msLeft), innerSide(main, QCP::msLeft));
    QCOMPARE(innerSide(elements[1], QCP::msRight), innerSide(main, QCP::msRight));
    QCOMPARE(innerSide(elements[2], QCP::msTop), innerSide(main, QCP::msTop));
    QCOMPARE(innerSide(elements[2], QCP::msBottom), innerSide(main, QCP::msBottom));
    QCOMPARE(innerSide(main, QCP::msLeft), innermostAlone({ alone[0], alone[1] }, QCP::msLeft));
    // main's colour scale binds here: the top marginal is as narrow as main's data area.
    QCOMPARE(innerSide(main, QCP::msRight), innermostAlone({ alone[0], alone[1] }, QCP::msRight));
    QCOMPARE(innerSide(main, QCP::msRight), innerSide(alone[0], QCP::msRight));
    QCOMPARE(innerSide(main, QCP::msTop), innermostAlone({ alone[0], alone[2] }, QCP::msTop));
    QCOMPARE(innerSide(main, QCP::msBottom), innermostAlone({ alone[0], alone[2] }, QCP::msBottom));
}

void TestAlignmentGroup::colourScaleLayoutAlignsAfterOneRender()
{
    const QSize size(450, 200);
    QCustomPlot alonePlot;
    const auto alone = colourScaleLayout(alonePlot, Grouping::none);
    renderOnce(alonePlot, size);
    QCustomPlot aligned;
    const auto elements = colourScaleLayout(aligned, Grouping::alignment);
    renderOnce(aligned, size);
    QCOMPARE(outerRects(elements), outerRects(alone));

    const QCPLayoutElement* rect = elements[0];
    QCOMPARE(innerSide(elements[1], QCP::msTop), innerSide(rect, QCP::msTop));
    QCOMPARE(innerSide(elements[1], QCP::msBottom), innerSide(rect, QCP::msBottom));
    QCOMPARE(innerSide(elements[2], QCP::msLeft), innerSide(rect, QCP::msLeft));
    QCOMPARE(innerSide(elements[2], QCP::msRight), innerSide(rect, QCP::msRight));
    QCOMPARE(innerSide(rect, QCP::msTop), innermostAlone({ alone[0], alone[1] }, QCP::msTop));
    QCOMPARE(innerSide(rect, QCP::msBottom), innermostAlone({ alone[0], alone[1] }, QCP::msBottom));
    QCOMPARE(innerSide(rect, QCP::msLeft), innermostAlone({ alone[0], alone[2] }, QCP::msLeft));
    QCOMPARE(innerSide(rect, QCP::msRight), innermostAlone({ alone[0], alone[2] }, QCP::msRight));
}

void TestAlignmentGroup::advancedAxesAlignAfterOneRender()
{
    const QSize size(700, 500);
    QCustomPlot alonePlot;
    const auto alone = advancedAxes(alonePlot, Grouping::none);
    renderOnce(alonePlot, size);
    QCustomPlot aligned;
    const auto elements = advancedAxes(aligned, Grouping::alignment);
    renderOnce(aligned, size);
    QCOMPARE(outerRects(elements), outerRects(alone));

    const QCPLayoutElement* wide = elements[0];
    QCOMPARE(innerSide(elements[1], QCP::msLeft), innerSide(wide, QCP::msLeft));
    QCOMPARE(innerSide(elements[2], QCP::msRight), innerSide(wide, QCP::msRight));
    QCOMPARE(innerSide(wide, QCP::msLeft), innermostAlone({ alone[0], alone[1] }, QCP::msLeft));
    // the wide rect's extra left axis binds: the left sub rect moves right to meet it.
    QCOMPARE(innerSide(wide, QCP::msLeft), innerSide(alone[0], QCP::msLeft));
    QCOMPARE(innerSide(wide, QCP::msRight), innermostAlone({ alone[0], alone[2] }, QCP::msRight));
    QCOMPARE(innerSide(elements[1], QCP::msRight), innerSide(alone[1], QCP::msRight));
    QVERIFY2(innerSide(elements[1], QCP::msRight) < innerSide(elements[2], QCP::msLeft),
             "the left sub rect's right edge was pulled to the shared right edge");
}

/* A margin group on msAll also made the two rows' top and bottom margins equal. That is not an
   edge alignment (the rows' top edges are a row apart) and has no alignment-group form: the port
   aligns the left and right sides only. */
void TestAlignmentGroup::stackedPairAlignsSidewaysAfterOneRender()
{
    const QSize size(500, 400);
    QCustomPlot alonePlot;
    const auto alone = stackedPair(alonePlot, Grouping::none);
    renderOnce(alonePlot, size);
    QCustomPlot aligned;
    const auto elements = stackedPair(aligned, Grouping::alignment);
    renderOnce(aligned, size);
    QCOMPARE(outerRects(elements), outerRects(alone));

    QCOMPARE(innerSide(elements[0], QCP::msLeft), innerSide(elements[1], QCP::msLeft));
    QCOMPARE(innerSide(elements[0], QCP::msRight), innerSide(elements[1], QCP::msRight));
    QCOMPARE(innerSide(elements[0], QCP::msLeft), innermostAlone(alone, QCP::msLeft));
    QCOMPARE(innerSide(elements[0], QCP::msRight), innermostAlone(alone, QCP::msRight));
    // the lower rect's two extra axes per side bind, so it keeps its own edges.
    QCOMPARE(elements[1]->rect(), alone[1]->rect());
}

void TestAlignmentGroup::aHiddenMemberRepaintsNoVisiblePeer()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    auto* c = makePlot(false);
    QScopedPointer<QWidget> window(makeFreeStack({ a, b, c }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    const auto group = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect(), c->axisRect() });
    QVERIFY(group);
    QVERIFY(settle({ a, b, c }));
    c->hide();
    QTest::qWait(150);
    QVERIFY(settle({ a, b }));

    int peerRepaints = 0;
    const auto counted
        = connect(b, &QCustomPlot::afterReplot, b, [&peerRepaints] { ++peerRepaints; });
    c->replot(); // a hidden plot still replots unless told to skip
    a->replot();
    QTest::qWait(200);
    disconnect(counted);
    QCOMPARE(peerRepaints, 0);
    QCOMPARE(innerLeft(a), innerLeft(b));
}

void TestAlignmentGroup::oneRenderTakesOneExtraPassThenNone()
{
    QCustomPlot plot;
    auto* lower = new PassCountingRect(&plot);
    QVERIFY(plot.plotLayout()->addElement(1, 0, std::unique_ptr<PassCountingRect>(lower)));
    lower->axis(QCPAxis::atLeft)->setRange(0, 1e9);
    QVERIFY(QCPAlignmentGroup::create({ plot.axisRect(), QCPHandle<QCPLayoutElement>(lower) }));
    renderOnce(plot, QSize(400, 300));
    QCOMPARE(lower->passes, 2); // the first pass has no edges to align to
    QCOMPARE(innerSide(plot.axisRect(), QCP::msLeft), innerSide(lower, QCP::msLeft));
    lower->passes = 0;
    plot.replot();
    QCOMPARE(lower->passes, 1);
}

void TestAlignmentGroup::anUnsettledLayoutStopsAndRepaintsLater()
{
    QCustomPlot plot;
    auto* restless = new RestlessRect(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 1, std::unique_ptr<RestlessRect>(restless)));
    restless->setMinimumSize(QSize(100, 50)); // a fixed inner width: its margin moves its outer left edge
    restless->setMaximumSize(QSize(100, QWIDGETSIZE_MAX));
    QVERIFY(QCPAlignmentGroup::create({ QCPHandle<QCPLayoutElement>(restless) }, QCP::msLeft));
    renderOnce(plot, QSize(400, 300));
    QCOMPARE(restless->passes, 4); // the pass, then the three extra ones
    QVERIFY(plot.isReplotQueued()); // the next replot carries on
}

/* A side whose automatic margin is switched off takes no part in its group. Its edge, as the
   group last used it, must not keep the layout unsettled once a resize moves it: every replot
   would run the extra passes and ask for another replot, forever (m5d final review I1). */
void TestAlignmentGroup::aSideSwitchedToManualStopsAligning()
{
    QCustomPlot plot;
    auto* lower = new PassCountingRect(&plot);
    QVERIFY(plot.plotLayout()->addElement(1, 0, std::unique_ptr<PassCountingRect>(lower)));
    lower->axis(QCPAxis::atLeft)->setRange(0, 1e9);
    QVERIFY(QCPAlignmentGroup::create(
        { plot.axisRect(), QCPHandle<QCPLayoutElement>(lower) },
        QCP::msLeft | QCP::msRight));
    renderOnce(plot, QSize(400, 300));
    QVERIFY(!plot.isReplotQueued());

    lower->setAutoMargins(QCP::msTop | QCP::msBottom);
    lower->setMargins(QMargins(80, 0, 20, 0));
    renderOnce(plot, QSize(400, 300));
    renderOnce(plot, QSize(320, 300)); // moves the right edge the group last used
    lower->passes = 0;
    plot.replot();
    QCOMPARE(lower->passes, 1);
    QVERIFY(!plot.isReplotQueued());
    QCOMPARE(gMisuses, 0);
}

/* A rect whose margin moves its own edge never settles. The replot that ends unsettled asks for
   one more; when that one ends unsettled too, the plot stops asking and says so once, instead of
   replotting forever (m5d final review M6). */
void TestAlignmentGroup::anOscillatingLayoutGoesQuiet()
{
    QCustomPlot plot;
    auto* restless = new RestlessRect(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 1, std::unique_ptr<RestlessRect>(restless)));
    restless->setMinimumSize(QSize(100, 50));
    restless->setMaximumSize(QSize(100, QWIDGETSIZE_MAX));
    QVERIFY(QCPAlignmentGroup::create({ QCPHandle<QCPLayoutElement>(restless) }, QCP::msLeft));
    renderOnce(plot, QSize(400, 300));
    int replots = 1;
    while (plot.isReplotQueued() && replots < 10)
    {
        plot.replot(); // what the queued repaint does
        ++replots;
    }
    QCOMPARE(replots, 2);
    QCOMPARE(gMisuses, 1);

    plot.replot(); // a later replot of the same layout neither asks again nor repeats the report
    QVERIFY(!plot.isReplotQueued());
    QCOMPARE(gMisuses, 1);
}

// Deleting a group by hand frees its members' edges: their plots lay them out on their own again
// without waiting for an unrelated replot.
void TestAlignmentGroup::aGroupDeletedByTheUserRelaysItsMembersOut()
{
    auto* a = makePlot();
    auto* b = makePlot(false);
    auto* reference = makePlot(false); // the same plot as B, never grouped
    QScopedPointer<QWidget> window(makeFreeStack({ a, b, reference }, 24));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.data()));
    QPointer<QCPAlignmentGroup> group
        = QCPAlignmentGroup::create({ a->axisRect(), b->axisRect() }, QCP::msLeft);
    QVERIFY(group);
    QVERIFY(settle({ a, b, reference }));
    QVERIFY(innerLeft(b) > innerLeft(reference));

    delete group.data();
    QTest::qWait(150); // only the plots' own queued repaints run
    QCOMPARE(innerLeft(b), innerLeft(reference));
}

void TestAlignmentGroup::aHiddenInsetAlignsNothing()
{
    QScopedPointer<QCustomPlot> plot(makePlot(false));
    plot->setGeometry(0, 0, 400, 300);
    const auto below = plot->add<QCPAxisRect>(1, 0);
    const auto inset = below->addInset({ 0.5, 0.2 }, { 0.9, 0.8 });
    QVERIFY(inset);
    plot->replot();
    const int alone = innerLeft(plot.data());
    const auto group = QCPAlignmentGroup::create({ plot->axisRect(), inset }, QCP::msLeft);
    QVERIFY(group);
    plot->replot();
    const int aligned = innerLeft(plot.data());
    QVERIFY(aligned > alone); // the inset begins further right
    inset->setVisible(false);
    plot->replot();
    QCOMPARE(innerLeft(plot.data()), alone);
    inset->setVisible(true);
    plot->replot();
    QCOMPARE(innerLeft(plot.data()), aligned);
}
