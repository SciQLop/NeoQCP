#include "test-color-cycle.h"

#include "qcustomplot.h"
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
    plot.setTheme(&other);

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

    QVERIFY(plot.removePlottable(second.get()));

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

    plot.setTheme(&other);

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
