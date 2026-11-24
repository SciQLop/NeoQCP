#include "test-color-cycle.h"

#include "qcustomplot.h"
#include "datasource/soa-multi-datasource.h"
#include "misuse-recorder.h"
#include "polar/polar-area.h"
#include "polar/polargraph.h"
#include <cmath>
#include <memory>

using namespace QCP::Literals;

namespace
{
const std::vector<double>& keys()
{
    static const std::vector<double> list { 0.0, 1.0 };
    return list;
}

const std::vector<double>& values()
{
    static const std::vector<double> list { 0.0, 1.0 };
    return list;
}

QColor cycleAt(const QCustomPlot& plot, int index)
{
    const QList<QColor> cycle = plot.theme()->colorCycle();
    return cycle[index % cycle.size()];
}

qcp::HandleFor<QCPGraph> lineOn(QCPAxisRect* rect, const QCPLineOptions& options = { })
{
    return rect->line(keys(), values(), options);
}
} // namespace

void TestColorCycle::theCycleIsTab10ByDefault()
{
    QCustomPlot plot;
    const QList<QColor> cycle = plot.theme()->colorCycle();
    QCOMPARE(cycle.size(), 10);
    QCOMPARE(cycle[0], QColor(31, 119, 180));
    QCOMPARE(cycle[9], QColor(23, 190, 207));
}

void TestColorCycle::linesTakeTheRectsCycleInOrder()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    const auto first = lineOn(rect);
    const auto second = lineOn(rect);
    const auto third = lineOn(rect);
    QVERIFY(first && second && third);

    QCOMPARE(first->cycleIndex(), 0);
    QCOMPARE(second->cycleIndex(), 1);
    QCOMPARE(third->cycleIndex(), 2);
    QCOMPARE(first->pen().color(), cycleAt(plot, 0));
    QCOMPARE(second->pen().color(), cycleAt(plot, 1));
    QCOMPARE(third->pen().color(), cycleAt(plot, 2));
}

void TestColorCycle::aSecondRectStartsTheCycleAgain()
{
    QCustomPlot plot;
    const auto inFirst = lineOn(plot.axisRect().get());
    const auto inSecond = lineOn(plot.add<QCPAxisRect>(1, 0).get());
    QVERIFY(inFirst && inSecond);

    QCOMPARE(inFirst->cycleIndex(), 0);
    QCOMPARE(inSecond->cycleIndex(), 0);
    QCOMPARE(inSecond->pen().color(), cycleAt(plot, 0));
}

void TestColorCycle::anExplicitPenKeepsItsColour()
{
    QCPTheme other;
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    const auto plain = lineOn(rect);
    const auto red = lineOn(rect, { .pen = QPen(Qt::red, 2) });
    QVERIFY(plain && red);
    QCOMPARE(red->pen().color(), QColor(Qt::red));
    QCOMPARE(red->cycleIndex(), 1); // it still takes its slot in the cycle

    other.setColorCycle({ QColor(Qt::magenta), QColor(Qt::cyan) });
    plot.setTheme(QCPHandle<QCPTheme>(&other));

    QCOMPARE(plain->pen().color(), QColor(Qt::magenta));
    QCOMPARE(red->pen().color(), QColor(Qt::red));
}

void TestColorCycle::removingALineLeavesTheOthersOnTheirColour()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    const auto first = lineOn(rect);
    const auto second = lineOn(rect);
    const auto third = lineOn(rect);
    QVERIFY(first && second && third);

    QVERIFY(plot.removePlottable( second ));

    QCOMPARE(third->pen().color(), cycleAt(plot, 2));
    const auto fourth = lineOn(rect);
    QCOMPARE(fourth->cycleIndex(), 3);
    QCOMPARE(fourth->pen().color(), cycleAt(plot, 3));
}

void TestColorCycle::aThemeChangeRecoloursTheCycle()
{
    QCPTheme other;
    other.setColorCycle({ QColor(Qt::magenta), QColor(Qt::cyan), QColor(Qt::yellow) });
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    const auto first = lineOn(rect);
    const auto second = lineOn(rect);
    const auto third = lineOn(rect);
    const auto red = lineOn(rect, { .pen = QPen(Qt::red) });
    QVERIFY(first && second && third && red);

    plot.setTheme(QCPHandle<QCPTheme>(&other));

    QCOMPARE(first->pen().color(), QColor(Qt::magenta));
    QCOMPARE(second->pen().color(), QColor(Qt::cyan));
    QCOMPARE(third->pen().color(), QColor(Qt::yellow));
    QCOMPARE(red->pen().color(), QColor(Qt::red));
    QCOMPARE(first->component(0).pen.color(), QColor(Qt::magenta));
}

void TestColorCycle::aWidthOptionKeepsTheCycleColour()
{
    QCustomPlot plot;
    const auto wide = lineOn(plot.axisRect().get(), { .width = 1.5_px });
    QVERIFY(wide);
    QCOMPARE(wide->pen().widthF(), 1.5);
    QCOMPARE(wide->pen().color(), cycleAt(plot, 0));
}

void TestColorCycle::aWidthWinsOnAGivenPen()
{
    QCustomPlot plot;
    const auto red = lineOn(plot.axisRect().get(),
                            { .pen = QPen(Qt::red, 1), .width = 3_px });
    QVERIFY(red);
    QCOMPARE(red->pen().color(), QColor(Qt::red));
    QCOMPARE(red->pen().widthF(), 3.0);
    QCOMPARE(red->component(0).pen.widthF(), 3.0);

    // The width is a setter like any other: the handle chains it.
    const auto chained = lineOn(plot.axisRect().get()).setPenWidth(4_px);
    QVERIFY(chained);
    QCOMPARE(chained->pen().widthF(), 4.0);
    QCOMPARE(chained->pen().color(), cycleAt(plot, 1));
}

void TestColorCycle::aMultiColumnGraphTakesOneSlotPerColumn()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    QCPGraph* graph = rect->add<QCPGraph>().get();
    graph->setDataSource(
        std::make_shared<QCPSoAMultiDataSource<std::vector<double>, std::vector<double>>>(
            std::vector<double> { 0.0, 1.0 },
            std::vector<std::vector<double>> { { 0.0, 1.0 }, { 1.0, 2.0 }, { 2.0, 3.0 } }));
    QCOMPARE(graph->componentCount(), 3);

    const auto next = lineOn(rect);
    QVERIFY(next);
    QCOMPARE(graph->cycleIndex(), 0);
    QCOMPARE(next->cycleIndex(), 3);
    QCOMPARE(graph->component(1).pen.color(), cycleAt(plot, 1));
    QCOMPARE(next->pen().color(), cycleAt(plot, 3));
}

void TestColorCycle::anEqualPenStillBecomesExplicit()
{
    QCPTheme other;
    other.setColorCycle({ QColor(Qt::magenta), QColor(Qt::cyan) });
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    QCPBars* bars = rect->add<QCPBars>(rect->xAxis().get(), rect->yAxis().get()).get();
    QVERIFY(bars);
    QCOMPARE(bars->pen().color(), cycleAt(plot, 0));
    bars->setPen(bars->pen()); // the colour it already shows, said out loud
    plot.setTheme(QCPHandle<QCPTheme>(&other));
    QCOMPARE(bars->pen().color(), QColor(31, 119, 180));
}

void TestColorCycle::curvesTakeTheCycle()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    QCPCurve* curve = rect->add<QCPCurve>().get();
    curve->addData(0.0, 0.0);
    curve->addData(1.0, 1.0);

    QCOMPARE(curve->cycleIndex(), 0);
    QCOMPARE(curve->pen().color(), cycleAt(plot, 0));
    QCOMPARE(curve->pen().widthF(), 0.0);
    QCOMPARE(curve->component(0).pen.color(), cycleAt(plot, 0));

    const auto next = lineOn(rect);
    QVERIFY(next);
    QCOMPARE(next->cycleIndex(), 1);
}

void TestColorCycle::aColourMapTakesNoSlot()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    QCPColorMap* map = rect->add<QCPColorMap>().get();
    QCPStatisticalBox* box = rect->add<QCPStatisticalBox>().get();
    const auto line = lineOn(rect);
    QVERIFY(map && box && line);

    QCOMPARE(map->cycleIndex(), -1);
    QCOMPARE(box->cycleIndex(), -1);
    QCOMPARE(box->pen().color(), QColor(Qt::black));
    QCOMPARE(line->cycleIndex(), 0);
    QCOMPARE(line->pen().color(), cycleAt(plot, 0));
}

void TestColorCycle::barsTakeTheirFillFromTheCycle()
{
    QCPTheme other;
    other.setColorCycle({ QColor(Qt::magenta), QColor(Qt::cyan) });
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    QCPBars* first = rect->add<QCPBars>(rect->xAxis().get(), rect->yAxis().get()).get();
    QCPBars* second = rect->add<QCPBars>(rect->xAxis().get(), rect->yAxis().get()).get();
    QVERIFY(first && second);
    QCOMPARE(first->cycleIndex(), 0);
    QCOMPARE(second->cycleIndex(), 1);

    QCOMPARE(first->brush().color().rgb(), first->pen().color().rgb());
    QCOMPARE(first->brush().color().alpha(), 30);
    QVERIFY(second->brush().color() != first->brush().color());

    second->setBrush(QBrush(Qt::green));
    plot.setTheme(QCPHandle<QCPTheme>(&other));

    QCOMPARE(first->pen().color(), QColor(Qt::magenta));
    QCOMPARE(first->brush().color().rgb(), QColor(Qt::magenta).rgb());
    QCOMPARE(first->brush().color().alpha(), 30);
    QCOMPARE(second->brush().color(), QColor(Qt::green));
}

void TestColorCycle::aFillBetweenFillsInTheCycle()
{
    QCPTheme other;
    other.setColorCycle({ QColor(Qt::magenta), QColor(Qt::cyan), QColor(Qt::yellow) });
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    const auto lower = lineOn(rect);
    const auto upper = lineOn(rect);
    const auto fill = rect->fillBetween(lower, upper, { });
    QVERIFY(lower && upper && fill);

    QCOMPARE(fill->cycleIndex(), 2);
    QCOMPARE(fill->brush().color().rgb(), cycleAt(plot, 2).rgb());
    QCOMPARE(fill->brush().color().alpha(), 30);

    plot.setTheme(QCPHandle<QCPTheme>(&other));
    QCOMPARE(fill->brush().color().rgb(), QColor(Qt::yellow).rgb());
    QCOMPARE(fill->brush().color().alpha(), 30);
}

void TestColorCycle::aHistogramTakesOneSlotPerColumn()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    QCPHistogram* histogram = rect->add<QCPHistogram>().get();
    histogram->setBinned({ 0.0, 1.0, 2.0 }, { { 1.0, 2.0 }, { 2.0, 1.0 } });
    plot.replot();
    QCOMPARE(histogram->cycleIndex(), 0);

    const auto next = lineOn(rect);
    QVERIFY(next);
    QCOMPARE(next->cycleIndex(), 2);
    QCOMPARE(next->pen().color(), cycleAt(plot, 2));
}

void TestColorCycle::aMovedPlottableTakesTheNewRectsNextIndex()
{
    QCustomPlot plot;
    QCPAxisRect* first = plot.axisRect().get();
    QCPAxisRect* second = plot.add<QCPAxisRect>(1, 0).get();
    lineOn(first);
    lineOn(first);
    const auto moved = lineOn(second);
    QVERIFY(second && moved);
    QCOMPARE(moved->cycleIndex(), 0);

    std::unique_ptr<QCPGraph> taken = plot.take<QCPGraph>(moved);
    QVERIFY(taken);
    const auto back = plot.add<QCPGraph>(std::move(taken));
    QVERIFY(back);
    QCOMPARE(back->cycleIndex(), 2);
    QCOMPARE(back->pen().color(), cycleAt(plot, 2));
}

void TestColorCycle::aWidthOutOfRangeIsReported()
{
    QCustomPlot plot;
    const auto line = lineOn(plot.axisRect().get());
    QVERIFY(line);
    const qreal width = line->pen().widthF();
    const auto previous = qcp::setMisuseHandler(test_misuse::record);
    test_misuse::calls.clear();
    line->setPenWidth(-1.0_px);
    line->setPenWidth(QCP::PixelLength { std::nan("") });
    qcp::setMisuseHandler(previous);

    QCOMPARE(test_misuse::calls.size(), std::size_t(2));
    QCOMPARE(line->pen().widthF(), width);
}

void TestColorCycle::aHistogramSourceTakesOneSlotPerColumn()
{
    using Source = QCPSoAMultiDataSource<std::vector<double>, std::vector<double>>;
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    QCPHistogram* histogram = rect->add<QCPHistogram>().get();
    histogram->setDataSource(std::make_shared<Source>(
        std::vector<double> { 0.0, 1.0 },
        std::vector<std::vector<double>> { { 1.0, 2.0 }, { 2.0, 1.0 }, { 1.0, 1.0 } }));

    const auto next = lineOn(rect);
    QVERIFY(next);
    QCOMPARE(next->cycleIndex(), 3);
    QCOMPARE(next->pen().color(), cycleAt(plot, 3));
}

void TestColorCycle::anExplicitFillKeepsItsColour()
{
    QCustomPlot plot;
    const auto line = lineOn(plot.axisRect().get());
    QVERIFY(line);
    line->setBrush(QBrush(Qt::green));
    QCPTheme other;
    other.setColorCycle({ QColor(Qt::magenta), QColor(Qt::cyan) });
    plot.setTheme(QCPHandle<QCPTheme>(&other));

    QCOMPARE(line->brush().color(), QColor(Qt::green));
}

void TestColorCycle::anEqualBrushStillBecomesExplicit()
{
    QCustomPlot plot;
    const auto bars = plot.axisRect()->add<QCPBars>();
    QVERIFY(bars);
    const QColor shown = bars->brush().color();
    bars->setBrush(bars->brush());

    QCPTheme other;
    other.setColorCycle({ QColor(Qt::magenta), QColor(Qt::cyan) });
    plot.setTheme(QCPHandle<QCPTheme>(&other));
    QCOMPARE(bars->brush().color(), shown);
}

void TestColorCycle::aPolarGraphTakesTheCycle()
{
    QCustomPlot plot;
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area));
    QCPPolarGraph* graph = area->add<QCPPolarGraph>().get();
    QVERIFY(graph);

    QCOMPARE(graph->cycleIndex(), 0);
    QCOMPARE(graph->pen().color(), cycleAt(plot, 0));
    QCOMPARE(graph->pen().widthF(), 0.0);
}

void TestColorCycle::aGraphReservesItsColumnsWhenTheSourceArrives()
{
    using Source = QCPSoAMultiDataSource<std::vector<double>, std::vector<double>>;
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();
    QCPGraph* graph = rect->add<QCPGraph>().get();
    graph->setDataSource(std::make_shared<Source>(
        std::vector<double> { 0.0, 1.0 },
        std::vector<std::vector<double>> { { 1.0, 2.0 }, { 2.0, 1.0 }, { 1.0, 1.0 } }));

    const auto next = lineOn(rect);
    QVERIFY(next);
    QCOMPARE(next->cycleIndex(), 3);
    QCOMPARE(next->pen().color(), cycleAt(plot, 3));
    QCOMPARE(graph->componentCount(), 3);
    QCOMPARE(graph->component(1).pen.color(), cycleAt(plot, 1));
}

void TestColorCycle::aGraphKeepsItsWidthOnNewColumns()
{
    using Source = QCPSoAMultiDataSource<std::vector<double>, std::vector<double>>;
    QCustomPlot plot;
    QCPGraph* graph = plot.axisRect()->add<QCPGraph>().get();
    graph->setPenWidth(2_px);
    graph->setDataSource(std::make_shared<Source>(
        std::vector<double> { 0.0, 1.0 },
        std::vector<std::vector<double>> { { 1.0, 2.0 }, { 2.0, 1.0 } }));

    QCOMPARE(graph->componentCount(), 2);
    QCOMPARE(graph->component(0).pen.widthF(), 2.0);
    QCOMPARE(graph->component(1).pen.widthF(), 2.0);
    QCOMPARE(graph->component(1).pen.color(), cycleAt(plot, 1));
}
