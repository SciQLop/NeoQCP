#include "test-misuse.h"
#include "../misuse-recorder.h"
#include "../retire-helper.h"

#include <QThread>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <span>

namespace
{
void other(const char*, const char*) { }

int guarded(bool ok)
{
    QCP_CHECK_OR_RETURN(ok, "no", -1);
    return 1;
}

// Runs \a call on a thread of its own, so what it touches is used from another thread than its own.
void fromAnotherThread(const std::function<void()>& call)
{
    std::unique_ptr<QThread> thread(QThread::create(call));
    thread->start();
    thread->wait();
}
} // namespace

void TestMisuse::init()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
}

void TestMisuse::cleanup()
{
    qcp::setMisuseHandler(nullptr);
}

void TestMisuse::checkPassesSilently()
{
    QCP_CHECK(true, "x");
    QVERIFY(test_misuse::calls.empty());
}

void TestMisuse::checkReportsWhereAndWhat()
{
    QCP_CHECK(false, "bad axis");
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what, std::string("bad axis"));
    QVERIFY(test_misuse::calls[0].where.find("checkReportsWhereAndWhat") != std::string::npos);
}

void TestMisuse::checkOrReturnRefuses()
{
    QCOMPARE(guarded(false), -1);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(guarded(true), 1);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
}

void TestMisuse::checkedIntRefusesTooLarge()
{
    const std::optional<int> largest = qcp::checkedInt(INT_MAX, "t");
    QVERIFY(largest.has_value());
    QCOMPARE(*largest, INT_MAX);
    QVERIFY(test_misuse::calls.empty());

    const std::optional<int> tooLarge = qcp::checkedInt(qsizetype{ INT_MAX } + 1, "t");
    QVERIFY(!tooLarge.has_value());
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].where, std::string("t"));
    QCOMPARE(test_misuse::calls[0].what,
             std::string("size 2147483648 is larger than this part can draw (INT_MAX)"));
}

void TestMisuse::setMisuseHandlerReturnsPrevious()
{
    QVERIFY(qcp::setMisuseHandler(other) == test_misuse::record);
}

void TestMisuse::textTickerRefusesUnequalLengths()
{
    QCPAxisTickerText ticker;
    ticker.addTicks(QVector<double> { 1, 2, 3 }, QVector<QString> { "a", "b" });
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY(ticker.ticks().isEmpty());

    ticker.addTick(1, "kept");
    ticker.setTicks(QVector<double> { 1, 2, 3 }, QVector<QString> { "a", "b" });
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QCOMPARE(ticker.ticks().value(1), QString("kept"));
}

void TestMisuse::setLayerRefusesAnUnknownName()
{
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph();
    const QCPLayer* before = graph->layer().get();

    graph->setLayer(QStringLiteral("no-such-layer"));

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(graph->layer().get(), before);
}

void TestMisuse::setLayerRefusesALayerOfAnotherPlot()
{
    QCustomPlot plot;
    QCustomPlot other;
    QCPGraph* graph = plot.addGraph();
    const QCPLayer* before = graph->layer().get();

    graph->setLayer(other.layer(QStringLiteral("main")));

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(graph->layer().get(), before);
}

void TestMisuse::setCurrentLayerRefusesAnUnknownName()
{
    QCustomPlot plot;
    const QCPLayer* before = plot.currentLayer().get();

    plot.setCurrentLayer(QStringLiteral("no-such-layer"));

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(plot.currentLayer().get(), before);
}

void TestMisuse::setCurrentLayerRefusesALayerOfAnotherPlot()
{
    QCustomPlot plot;
    QCustomPlot other;
    const QCPLayer* before = plot.currentLayer().get();

    plot.setCurrentLayer(other.layer(QStringLiteral("main")));

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(plot.currentLayer().get(), before);
}

void TestMisuse::removePlottableRefusesAForeignPlottable()
{
    QCustomPlot plot;
    QCustomPlot other;
    QCPGraph* foreign = other.addGraph();

    plot.removePlottable(QCPHandle<QCPPlottable>(foreign));

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(other.graphCount(), 1);
    QCOMPARE(plot.plottableCount(), 0);
}

void TestMisuse::setKeyAxisRefusesAForeignAxis()
{
    QCustomPlot plot;
    QCustomPlot other;
    QCPGraph* graph = plot.addGraph();
    QCPAxis* before = graph->keyAxis().get();
    QCPAxis* foreign = other.axisRect()->axis(QCPAxis::atBottom);

    graph->setKeyAxis(QCPHandle<QCPAxis>(foreign));

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(graph->keyAxis().get(), before);
}

void TestMisuse::setValueAxisRefusesAForeignAxis()
{
    QCustomPlot plot;
    QCustomPlot other;
    QCPGraph* graph = plot.addGraph();
    QCPAxis* before = graph->valueAxis().get();
    QCPAxis* foreign = other.axisRect()->axis(QCPAxis::atLeft);

    graph->setValueAxis(QCPHandle<QCPAxis>(foreign));

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(graph->valueAxis().get(), before);
}

void TestMisuse::removePlottableByIndexRefusesOutOfRange()
{
    QCustomPlot plot;
    plot.addGraph();

    plot.removePlottable(42);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(plot.plottableCount(), 1);
}

void TestMisuse::removeGraphByIndexRefusesOutOfRange()
{
    QCustomPlot plot;
    plot.addGraph();

    plot.removeGraph(42);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(plot.graphCount(), 1);
}

void TestMisuse::anIndexOutOfRangeIsRefused()
{
    QCustomPlot plot;
    QVERIFY(!plot.plottable(3));
    QVERIFY(!plot.graph(-1));
    QVERIFY(!plot.item(0));
    QVERIFY(!plot.layer(99));
    QVERIFY(!plot.axisRect(5));
    QCOMPARE(test_misuse::calls.size(), size_t(5));
}

void TestMisuse::aPlotWithoutARectHasNoneAndSaysNothing()
{
    QCustomPlot plot;
    plot.plotLayout()->clear();
    QVERIFY(!plot.axisRect());
    QVERIFY(test_misuse::calls.empty());
}

void TestMisuse::addGraphRefusesTheAxesOfAnotherPlot()
{
    QCustomPlot plot, other;
    QVERIFY(!plot.addGraph(other.xAxis, other.yAxis));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(plot.graphCount(), 0);
    QCOMPARE(other.graphCount(), 0);
}

void TestMisuse::addGraphRefusesAPlotWithoutAxes()
{
    QCustomPlot plot;
    plot.plotLayout()->clear();
    QVERIFY(!plot.addGraph());
    QCOMPARE(test_misuse::calls.size(), size_t(1));
}

void TestMisuse::anInactivePainterIsRefused()
{
    QCustomPlot plot;
    QCPPainter painter;
    plot.toPainter(&painter, 200, 100);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
}

void TestMisuse::removeItemByIndexRefusesOutOfRange()
{
    QCustomPlot plot;
    plot.add<QCPItemText>();

    plot.removeItem(42);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(plot.itemCount(), 1);
}

void TestMisuse::removePlottableGroupRefusesAForeignGroup()
{
    QCustomPlot plot;
    QCustomPlot other;
    const auto group = other.addPlottableGroup(QStringLiteral("g"));

    plot.removePlottableGroup(group);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(other.plottableGroups().size(), 1);
    QCOMPARE(plot.plottableGroups().size(), 0);
}

void TestMisuse::removeItemRefusesAForeignItem()
{
    QCustomPlot plot;
    QCustomPlot other;
    const auto foreign = other.add<QCPItemText>();

    plot.removeItem(foreign);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(other.itemCount(), 1);
    QCOMPARE(plot.itemCount(), 0);
}

void TestMisuse::removeAxisRefusesAForeignAxis()
{
    QCustomPlot plot;
    QCustomPlot other;
    const auto foreign = other.axisRect()->axis(QCPAxis::atBottom);

    plot.axisRect()->removeAxis(foreign);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(other.axisRect()->axisCount(QCPAxis::atBottom), 1);
}

void TestMisuse::legendRemoveItemRefusesAForeignItem()
{
    QCustomPlot plot;
    QCustomPlot other;
    other.addGraph();
    const auto foreign = other.legend->item(0);

    plot.legend->removeItem(foreign);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(other.legend->itemCount(), 1);
}

void TestMisuse::setRangeRefusesTheRangeItCannotShow()
{
    test_misuse::Scoped scoped;
    QCustomPlot plot;
    QCPAxis* axis = plot.axisRect()->axis(QCPAxis::atBottom);

    axis->setRange(1e300, 1e301);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(axis->range(), QCPRange(0, 5));
    QCOMPARE(test_misuse::calls[0].what,
             std::string("the range (1e+300, 1e+301) is outside the bounds the axis can show"));
}

void TestMisuse::everyRangeSetterRefusesTheRangeItCannotShow()
{
    test_misuse::Scoped scoped;
    QCustomPlot plot;
    QCPAxis* axis = plot.axisRect()->axis(QCPAxis::atBottom);
    const auto refuse = [axis](const std::function<void(QCPAxis*)>& ask)
    {
        ask(axis);
        QCOMPARE(test_misuse::calls.size(), size_t(1));
        QCOMPARE(axis->range(), QCPRange(0, 5));
        test_misuse::calls.clear();
    };
    refuse([](QCPAxis* a) { a->setRange(QCPRange(1e300, 1e301)); });
    refuse([](QCPAxis* a) { a->setRange(1e300, 1e301); });
    refuse([](QCPAxis* a) { a->setRange(1e300, 10.0, Qt::AlignLeft); });
    refuse([](QCPAxis* a) { a->setRangeLower(1e300); });
    refuse([](QCPAxis* a) { a->setRangeUpper(1e301); });
    refuse([](QCPAxis* a) { a->moveRange(1e300); });
    refuse([](QCPAxis* a) { a->scaleRange(1e250); });
    // The tiny side: a span below QCPRange::minRange.
    refuse([](QCPAxis* a) { a->setRange(1e-300, 2e-300); });
}

void TestMisuse::anAxisRefusesAnEmptySpan()
{
    test_misuse::Scoped scoped;
    QCustomPlot plot;
    QCPAxis* axis = plot.axisRect()->axis(QCPAxis::atBottom);

    axis->setRange(0, 0);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(axis->range(), QCPRange(0, 5));
    QCOMPARE(test_misuse::calls[0].what, std::string("the range (0, 0) is empty (lower == upper)"));

    test_misuse::calls.clear();
    axis->setRange(1e300, 1e301);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what,
             std::string("the range (1e+300, 1e+301) is outside the bounds the axis can show"));
}

void TestMisuse::anAxisRefusesANarrowSpan()
{
    test_misuse::Scoped scoped;
    QCustomPlot plot;
    QCPAxis* axis = plot.axisRect()->axis(QCPAxis::atBottom);

    axis->setRange(1e-300, 2e-300);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(axis->range(), QCPRange(0, 5));
    QCOMPARE(test_misuse::calls[0].what, std::string(
        "the range (1e-300, 2e-300) is narrower than the smallest span the axis can show (1e-280)"));
}

void TestMisuse::aColourScaleRefusesAnEmptySpan()
{
    test_misuse::Scoped scoped;
    QCustomPlot plot;
    auto scale = plot.axisRect()->colorScale();

    scale->setDataRange(QCPRange(0, 0));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what, std::string("the range (0, 0) is empty (lower == upper)"));

    test_misuse::calls.clear();
    scale->setDataRange(QCPRange(1e300, 1e301));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what,
             std::string("the range (1e+300, 1e+301) is outside the bounds the colour scale can show"));
}

void TestMisuse::aColourMapRefusesAnEmptySpan()
{
    test_misuse::Scoped scoped;
    QCustomPlot plot;
    QCPColorMap* map = plot.add<QCPColorMap>().get();

    map->setDataRange(QCPRange(0, 0));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what, std::string("the range (0, 0) is empty (lower == upper)"));

    test_misuse::calls.clear();
    map->setDataRange(QCPRange(1e300, 1e301));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what,
             std::string("the range (1e+300, 1e+301) is outside the bounds the colour map can show"));
}

void TestMisuse::wheelZoomPastTheBoundIsSilent()
{
    test_misuse::Scoped scoped;
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.setInteractions(QCP::iRangeZoom);
    QCPGraph* graph = plot.addGraph();
    graph->setData(QVector<double> { 0.25, 0.75 }, QVector<double> { 1.0, 2.0 });
    plot.replot();
    plot.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plot));
    plot.replot();   // the layout of the shown plot

    QCPAxis* axis = plot.axisRect()->axis(QCPAxis::atBottom);
    // A range the program asked for, symmetric on 0: the axis stops following, and every
    // wheel step at the centre scales the span about 0, so the span can cross the bound.
    // (About any other centre the span stalls at the double precision floor, ~1e-16,
    // still far above QCPRange::minRange.)
    axis->setRange(-1, 1);

    // Every wheel step at the centre scales the span by the rect's zoom factor.
    // Far enough in, the span the mouse derives is one the axis cannot show.
    const double factor = plot.axisRect()->rangeZoomFactor(Qt::Horizontal);
    const int steps = int(std::ceil(std::log(QCPRange::minRange) / std::log(factor))) + 10;
    const QPointF centre = QRectF(plot.axisRect()->rect()).center();
    for (int i = 0; i < steps; ++i)
    {
        QWheelEvent event(centre, plot.mapToGlobal(centre), QPoint(), QPoint(0, 120),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&plot, &event);
    }

    QCOMPARE(test_misuse::calls.size(), size_t(0));
    QVERIFY(QCPRange::validRange(axis->range()));
}

void TestMisuse::aFitPastTheBoundIsSilent()
{
    test_misuse::Scoped scoped;
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPGraph* graph = plot.addGraph();
    graph->addData(0.0, 9e299);
    graph->addData(1e-300, 1e300);
    QCPAxis* xAxis = plot.axisRect()->axis(QCPAxis::atBottom);
    QCPAxis* yAxis = plot.axisRect()->axis(QCPAxis::atLeft);

    // The fit the library derives lies outside the bounds the axis can show:
    // the key span is below QCPRange::minRange...
    QVERIFY(!QCPRange::validRange(QCPRange(0.0, 1e-300)));
    // ...and the fitted value range does not fit in QCPRange::maxRange.
    QVERIFY(!QCPRange::validRange(qcp::fittedRange(yAxis->scale(), QCPRange(9e299, 1e300),
                                                   QCPRange(0, 5), yAxis->rescaleMargin(), false, {})));

    plot.replot(); // the replot's fit
    QCOMPARE(test_misuse::calls.size(), size_t(0));

    graph->rescaleAxes(); // an explicit fit
    QCOMPARE(test_misuse::calls.size(), size_t(0));

    plot.rescaleAxes();
    QCOMPARE(test_misuse::calls.size(), size_t(0));

    QVERIFY(QCPRange::validRange(xAxis->range()));
    QVERIFY(QCPRange::validRange(yAxis->range()));
}

void TestMisuse::setComponentFillRefusesAnUnknownColumn()
{
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph();
    graph->setData(QVector<double> { 1, 2 }, QVector<double> { 1, 2 });

    graph->setComponentFill({ .owner = 5, .target = 0.0 });

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY(!graph->componentFill(5));
}

void TestMisuse::setComponentErrorBarsRefusesBadColumns()
{
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph();
    graph->setData(QVector<double> { 1, 2 }, QVector<double> { 1, 2 });

    graph->setComponentErrorBars({ .value = 5, .lower = 0, .upper = 1 });
    graph->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 1 });

    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QVERIFY(!graph->componentErrorBars(5));
    QVERIFY(!graph->componentErrorBars(0));
}

void TestMisuse::addMemberRefusesAForeignPlottable()
{
    QCustomPlot plot;
    QCustomPlot other;
    QCPGraph* foreign = other.addGraph();
    const auto group = plot.addPlottableGroup(QStringLiteral("g"));

    group->addMember(QCPHandle<QCPPlottable>(foreign));

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY(group->members().isEmpty());
    QCOMPARE(foreign->group().get(), nullptr);
}

void TestMisuse::setParentAnchorRefusesItselfOnce()
{
    QCustomPlot plot;
    const auto item = plot.add<QCPItemText>();

    item->position->setParentAnchor(item->position);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY(!item->position->parentAnchor());
}

void TestMisuse::addLayerHandsBackTheLayerItMade()
{
    QCustomPlot plot;
    const QCPHandle<QCPLayer> made = plot.addLayer(QStringLiteral("bands"));
    QVERIFY(made);
    QCOMPARE(made.get(), plot.layer(QStringLiteral("bands")).get());
    QVERIFY(!plot.addLayer(QStringLiteral("bands")));
}

void TestMisuse::removeMemberRefusesANonMember()
{
    QCustomPlot plot;
    QCPGraph* loose = plot.addGraph();
    const auto group = plot.addPlottableGroup(QStringLiteral("g"));
    group->addMember(QCPHandle<QCPPlottable>(loose));
    QCPGraph* other = plot.addGraph();

    group->removeMember(QCPHandle<QCPPlottable>(other));

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(group->members().size(), 1);
    QCOMPARE(other->group().get(), nullptr);
}

void TestMisuse::removeRadialAxisRefusesAForeignAxis()
{
    QCustomPlot plot;
    QCustomPlot other;
    plot.plotLayout()->clear();
    other.plotLayout()->clear();
    auto* mine = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(mine)));
    auto* theirs = new QCPPolarArea(&other);
    QVERIFY(other.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(theirs)));
    const auto foreign = theirs->radialAxis(0);
    const int before = mine->radialAxisCount();

    mine->removeRadialAxis(foreign);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(mine->radialAxisCount(), before);
    QCOMPARE(theirs->radialAxisCount(), 1);
}

void TestMisuse::addLayerRefusesADuplicateName()
{
    QCustomPlot plot;
    plot.addLayer(QStringLiteral("bands"));
    const int before = plot.layerCount();

    const QCPHandle<QCPLayer> again = plot.addLayer(QStringLiteral("bands"));

    QVERIFY(!again);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(plot.layerCount(), before);
}

void TestMisuse::moveLayerRefusesAForeignLayer()
{
    QCustomPlot plot;
    QCustomPlot other;
    const int before = plot.layerCount();
    const QString first = plot.layer(0)->name();

    plot.moveLayer(other.layer(QLatin1String("main")), plot.layer(QLatin1String("main")));

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(plot.layerCount(), before);
    QCOMPARE(plot.layer(0)->name(), first);
}

void TestMisuse::moveLayerRefusesAForeignOtherLayer()
{
    QCustomPlot plot;
    QCustomPlot other;
    const QString first = plot.layer(0)->name();

    plot.moveLayer(plot.layer(QLatin1String("main")), other.layer(QLatin1String("main")));

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(plot.layer(0)->name(), first);
}

namespace
{
// The user's own layers, minus the ones the plot sets its parts up on.
void removeStandardLayers(QCustomPlot& plot)
{
    for (const char* name : { "background", "grid", "axes" })
        plot.removeLayer(plot.layer(QLatin1String(name)));
    test_misuse::calls.clear();
}
} // namespace

void TestMisuse::theLibraryKeepsQuietWhenAStandardLayerIsGone()
{
    QCustomPlot plot;
    removeStandardLayers(plot);

    plot.setAxisRectGrid(2, 1);

    QCOMPARE(test_misuse::calls.size(), size_t(0));
    QCOMPARE(plot.axisRectCount(), 2);
    // The rect the grid added: the one already there took its layers when the plot was built.
    QVERIFY(plot.axisRect(1, 0)->axis(QCPAxis::atBottom)->layer());
    QVERIFY(plot.axisRect(1, 0)->axis(QCPAxis::atBottom)->grid()->layer());
}

void TestMisuse::aJoiningRectKeepsQuietWhenAStandardLayerIsGone()
{
    auto rect = std::unique_ptr<QCPLayoutElement>(new QCPAxisRect(nullptr));
    QCustomPlot plot;
    removeStandardLayers(plot);

    QVERIFY(plot.plotLayout()->addElement(1, 0, std::move(rect)));

    QCOMPARE(test_misuse::calls.size(), size_t(0));
    QVERIFY(plot.axisRect(1, 0)->axis(QCPAxis::atBottom)->layer());
    QVERIFY(plot.axisRect(1, 0)->axis(QCPAxis::atBottom)->grid()->layer());
}

// An inset's own data layer goes away as the inset does: what the user put there lands back on the
// plot's "main" (a plottable) or "annotations" (an item). A user who removed those layers must not
// get a report for it.
void TestMisuse::anInsetLeavingKeepsQuietWhenTheFallbackLayersAreGone()
{
    QCustomPlot plot;
    const QCPAxisRectOps<QCPAxisRect> inset
        = plot.axisRect()->addInset(QCP::AxisRatio{0.6, 0.1}, QCP::AxisRatio{0.95, 0.44999999999999996});
    QVERIFY(inset);
    // What draws in the inset goes on its own data layer. A graph the main rect keeps, and an item
    // placed in plot coordinates, may sit on it too: leaving the inset gives them back to "main"
    // and "annotations".
    QCPGraph* const inInset = inset->add<QCPGraph>().get();
    const QCPHandle<QCPLayer> insetData = inInset->layer();
    QVERIFY(insetData);
    plot.removePlottable(QCPHandle<QCPPlottable>(inInset));
    QCPGraph* const graph = plot.addGraph();
    graph->setLayer(insetData);
    QCPItemText* const note = plot.add<QCPItemText>().get();
    note->setLayer(insetData);

    for (const char* name : { "main", "annotations" })
        plot.removeLayer(plot.layer(QLatin1String(name)));
    QVERIFY(!plot.layer(QStringLiteral("main")));
    QVERIFY(!plot.layer(QStringLiteral("annotations")));
    test_misuse::calls.clear();

    auto taken = plot.axisRect()->insetLayout()->take(QCPHandle<QCPLayoutElement>(inset.get()));
    QVERIFY(taken);
    taken.reset();
    QVERIFY(graph->layer());
    QVERIFY(note->layer());

    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestMisuse::removingAnItemMidDeletionKeepsQuiet()
{
    QCustomPlot plot;
    QCPItemText* const text = plot.add<QCPItemText>().get();
    QCPItem* const parent = text;
    const auto child = plot.add<QCPItemText>();
    child->position->setParentAnchor(text->bottomRight);
    // A follower hears the parent let go from inside the parent's destructor, when the parent is
    // already unlisted: asking for its removal again is not a mistake. The slot holds the plain
    // base pointer: the text part is already gone by then.
    bool ran = false;
    connect(
        child, &QCPItem::changed, &plot,
        [&]
        {
            ran = true;
            plot.removeItem(QCPHandle<QCPItem>(parent));
        },
        Qt::SingleShotConnection);

    delete parent;

    QVERIFY2(ran, "the deletion never reached the slot, so nothing was asked for twice");
    QCOMPARE(test_misuse::calls.size(), size_t(0));
    QCOMPARE(plot.itemCount(), 1);
}

void TestMisuse::removingAnAxisMidDeletionKeepsQuiet()
{
    QCustomPlot plot;
    const auto axis = plot.axisRect()->axis(QCPAxis::atBottom);
    auto* raw = axis.get();
    // The axis deletes its grid in its own destructor: a slot on the grid's destroyed() finds the
    // axis still listed and going away.
    bool ran = false;
    connect(raw->grid().get(), &QObject::destroyed, &plot,
            [&]
            {
                ran = true;
                plot.axisRect()->removeAxis(QCPHandle<QCPAxis>(raw));
            });

    plot.axisRect()->removeAxis(axis);

    // The axis leaves at once and is freed by the event loop: its grid goes with that free.
    runDeferredDeletes();
    QVERIFY2(ran, "the deletion never reached the slot, so nothing was asked for twice");
    QCOMPARE(test_misuse::calls.size(), size_t(0));
    QCOMPARE(plot.axisRect()->axisCount(QCPAxis::atBottom), 0);
}

void TestMisuse::removingAGroupMemberMidDeletionKeepsQuiet()
{
    QCustomPlot plot;
    QCPPlottableGroup* const group = plot.addPlottableGroup(QStringLiteral("g"));
    QCPGraph* const member = plot.addGraph();
    group->addMember(QCPHandle<QCPPlottable>(member));
    // The group hears its member go from inside the member's destructor, when the plot has already
    // taken it out of the group: asking for that removal again is not a mistake.
    bool ran = false;
    connect(
        group, &QCPPlottableGroup::membersChanged, &plot,
        [&]
        {
            ran = true;
            group->removeMember(QCPHandle<QCPPlottable>(member));
        },
        Qt::SingleShotConnection);

    delete member;

    QVERIFY2(ran, "the deletion never reached the slot, so nothing was asked for twice");
    QCOMPARE(test_misuse::calls.size(), size_t(0));
    QCOMPARE(group->members().size(), 0);
}

void TestMisuse::removingARadialAxisMidDeletionKeepsQuiet()
{
    QCustomPlot plot;
    auto area = plot.add<QCPPolarArea>(1, 0);
    QVERIFY(area);
    const auto axis = area->radialAxis(0);
    QVERIFY(axis);
    // A graph draws through the radial axis: its system goes as the axis leaves, and the system's
    // destructor reaches a slot while the axis is still in the area's list and going away.
    const auto graph = area.add<QCPPolarGraph>(std::vector<double> { 0, 90, 180 },
                                              std::vector<double> { 1, 2, 1 });
    QVERIFY(graph);
    const auto system = graph->system();
    QVERIFY(system);
    bool ran = false;
    connect(system.get(), &QObject::destroyed, &plot,
            [&]
            {
                ran = true;
                // The axis the slot asks for is the one being removed: its handle reads it gone, and
                // asking again is quiet.
                area->removeRadialAxis(axis);
            });

    area->removeRadialAxis(axis);

    QVERIFY2(ran, "the deletion never reached the slot, so nothing was asked for twice");
    QCOMPARE(test_misuse::calls.size(), size_t(0));
    QCOMPARE(area->radialAxisCount(), 0);
}

namespace
{
using Entry = std::function<bool(QCustomPlot&, QCPAxisRect&, QCPGraph&)>;

struct NamedEntry
{
    const char* name;
    Entry call;
};

// Each entry makes one call that touches the plot. A call that returns a handle yields true when the
// handle came back empty; a call with no result yields true once it has returned.
const std::vector<NamedEntry>& entryPoints()
{
    using Points = std::vector<double>;
    static const std::vector<NamedEntry> entries = {
        { "replot", [](QCustomPlot& p, QCPAxisRect&, QCPGraph&) { p.replot(); return true; } },
        { "graph setData(QVector)",
          [](QCustomPlot&, QCPAxisRect&, QCPGraph& g) {
              g.setData(QVector<double> { 0, 1 }, QVector<double> { 2, 3 });
              return true;
          } },
        { "graph setData(std::vector)",
          [](QCustomPlot&, QCPAxisRect&, QCPGraph& g) {
              g.setData(Points { 0, 1 }, Points { 2, 3 });
              return true;
          } },
        { "graph addData(QVector)",
          [](QCustomPlot&, QCPAxisRect&, QCPGraph& g) {
              g.addData(QVector<double> { 0, 1 }, QVector<double> { 2, 3 });
              return true;
          } },
        { "graph addData(double)",
          [](QCustomPlot&, QCPAxisRect&, QCPGraph& g) {
              g.addData(0.0, 1.0);
              return true;
          } },
        { "graph addData(columns)",
          [](QCustomPlot&, QCPAxisRect&, QCPGraph& g) {
              g.addData(QVector<double> { 0, 1 }, std::vector<QVector<double>> { { 2, 3 } });
              return true;
          } },
        { "graph addData(double, span)",
          [](QCustomPlot&, QCPAxisRect&, QCPGraph& g) {
              const std::array<double, 1> values { 2.0 };
              g.addData(0.0, std::span<const double>(values));
              return true;
          } },
        { "graph feed()",
          [](QCustomPlot&, QCPAxisRect&, QCPGraph& g) { return !g.feed().connected(); } },
        { "line", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.line(Points { 0, 1 }, Points { 2, 3 }, {}); } },
        { "line(columns)",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) {
              return !r.line(Points { 0, 1 }, std::vector<QVector<double>> { { 2, 3 } }, {});
          } },
        { "fillBetween",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph& g) {
              return !r.fillBetween(QCPHandle<QCPGraph>(&g), QCPHandle<QCPGraph>(&g), {});
          } },
        { "colorMap", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.colorMap(Points { 0, 1 }, Points { 0, 1 }, Points { 1, 2, 3, 4 }, {}); } },
        { "colorMap(columns)",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) {
              return !r.colorMap(Points { 0, 1 }, Points { 0, 1 }, std::vector<QVector<double>> { { 1, 2 }, { 3, 4 } }, {});
          } },
        { "text", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.text(QCP::Data { 0.5, 0.5 }, "t", {}); } },
        { "annotation",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) {
              return !r.annotation(QCP::Data { 0.1, 0.1 }, QCP::Data { 0.5, 0.5 }, "t", {});
          } },
        { "ellipse", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.ellipse(QCP::Data { 0, 0 }, QCP::Data { 1, 1 }, {}); } },
        { "zoomIndicator",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.zoomIndicator(QCPHandle<QCPAxisRect>(&r), {}); } },
        { "axvline", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.axvline(0.5, {}); } },
        { "axhline", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.axhline(0.5, {}); } },
        { "axvspan", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.axvspan(0.2, 0.4, {}); } },
        { "axhspan", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.axhspan(0.2, 0.4, {}); } },
        { "rect", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.rect(QCP::Data { 1, 2 }, QCP::Data { 3, 4 }, {}); } },
        { "arrow", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.arrow(QCP::Data { 1, 1 }, QCP::Data { 2, 5 }, {}); } },
        { "tracer(key)",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph& g) { return !r.tracer(QCPHandle<QCPGraph>(&g), 1.5); } },
        { "tracer(key, options)",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph& g) { return !r.tracer(QCPHandle<QCPGraph>(&g), 1.5, {}); } },
        { "bar", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.bar(Points { 0, 1 }, Points { 1, 2 }, {}); } },
        { "scatter", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.scatter(Points { 0, 1 }, Points { 1, 2 }, {}); } },
        { "errorbar(errors)",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.errorbar(Points { 0, 1 }, Points { 1, 2 }, Points { 1, 1 }, {}); } },
        { "errorbar(lower, upper)",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) {
              return !r.errorbar(Points { 0, 1 }, Points { 1, 2 }, Points { 1, 1 }, Points { 1, 1 }, {});
          } },
        { "hist", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.hist(Points { 0, 1, 2 }, {}); } },
        { "boxplot(samples)",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) {
              return !r.boxplot(Points { 0 }, std::vector<Points> { { 1, 2, 3 } }, {});
          } },
        { "boxplot(quartiles)",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) {
              return !r.boxplot(Points { 0 }, Points { 1 }, Points { 2 }, Points { 3 }, Points { 4 }, Points { 5 }, {});
          } },
        { "curve", [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.curve(Points { 0, 1 }, Points { 0, 1 }, Points { 2, 3 }, {}); } },
        { "candlestick",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) {
              return !r.candlestick(Points { 0, 1 }, Points { 1, 1 }, Points { 2, 2 }, Points { 0, 0 }, Points { 1, 1 });
          } },
        { "candlestick(options)",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) {
              return !r.candlestick(Points { 0, 1 }, Points { 1, 1 }, Points { 2, 2 }, Points { 0, 0 }, Points { 1, 1 }, {});
          } },
        { "contourf",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.contourf(Points { 0, 1 }, Points { 0, 1 }, Points { 1, 2, 3, 4 }, {}); } },
        { "tripcolor",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.tripcolor(Points { 0, 1, 0 }, Points { 0, 0, 1 }, Points { 1, 2, 3 }, {}); } },
        { "tricontour",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.tricontour(Points { 0, 1, 0 }, Points { 0, 0, 1 }, Points { 1, 2, 3 }, {}); } },
        { "tricontourf",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.tricontourf(Points { 0, 1, 0 }, Points { 0, 0, 1 }, Points { 1, 2, 3 }, {}); } },
        { "addLegend",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.addLegend(); } },
        { "barbs",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.barbs(Points { 0, 1 }, Points { 0, 1 }, Points { 5, 5 }, Points { 5, 5 }, {}); } },
        { "crosshair",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.crosshair({}); } },
        { "setBrokenX", [](QCustomPlot& p, QCPAxisRect&, QCPGraph&) { return p.setBrokenX({ QCPRange(0, 1), QCPRange(2, 3) }).isEmpty(); } },
        { "resetView", [](QCustomPlot& p, QCPAxisRect&, QCPGraph&) { p.resetView(); return true; } },
        { "copyToClipboard", [](QCustomPlot& p, QCPAxisRect&, QCPGraph&) { p.copyToClipboard(); return true; } },
        { "stem",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.stem(Points { 0, 1 }, Points { 1, 2 }, {}); } },
        { "kde",
          [](QCustomPlot&, QCPAxisRect& r, QCPGraph&) { return !r.kde(Points { 0, 1, 2 }, Points { 0, 2, 1 }, {}); } },
    };
    return entries;
}
} // namespace

void TestMisuse::everyEntryPointRefusesAnotherThread_data()
{
    QTest::addColumn<int>("entry");
    int index = 0;
    for (const NamedEntry& named : entryPoints())
        QTest::newRow(named.name) << index++;
}

// One row per entry point of the plot and its parts: a call from another thread is refused with one
// misuse report, and changes no plottable, item or graph data. A new entry point gets a row here.
void TestMisuse::everyEntryPointRefusesAnotherThread()
{
    QFETCH(int, entry);
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect();
    QCPGraph* graph = plot.addGraph();
    graph->setData(QVector<double> { 0, 1 }, QVector<double> { 2, 3 });
    const int plottables = plot.plottableCount();
    const int items = plot.itemCount();
    const int points = graph->dataCount();

    bool refused = false;
    fromAnotherThread([&] { refused = entryPoints().at(entry).call(plot, *rect, *graph); });

    QVERIFY(refused);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(plot.plottableCount(), plottables);
    QCOMPARE(plot.itemCount(), items);
    QCOMPARE(graph->dataCount(), points);
}
