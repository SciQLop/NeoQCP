#include "test-data-locator.h"
#include "data-locator.h"
#include <plottables/plottable-graph.h>

void TestDataLocator::init()
{
    mPlot = new QCustomPlot(nullptr);
    mPlot->resize(400, 300);
}

void TestDataLocator::cleanup()
{
    delete mPlot;
}

void TestDataLocator::locateOnGraph()
{
    QCPGraph* graph = mPlot->addGraph();
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    graph->addData(5.0, 5.0);
    graph->addData(6.0, 7.0);
    mPlot->replot();

    QPointF pixelPos = graph->coordsToPixels(5.0, 5.0);

    QCPDataLocator locator;
    locator.setPlottable(QCPHandle<QCPPlottable>(graph));
    bool found = locator.locate(pixelPos);

    QVERIFY(found);
    QVERIFY(locator.isValid());
    QCOMPARE(locator.key(), 5.0);
    QCOMPARE(locator.value(), 5.0);
    QCOMPARE(locator.plottable(), graph);
    QCOMPARE(locator.hitPlottable(), graph);
    QVERIFY(locator.dataIndex() >= 0);
}

void TestDataLocator::locateOnAOneColumnMultiGraph()
{
    auto* g2 = mPlot->add<QCPGraph>().get();
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    g2->setData(std::vector<double>{3.0, 5.0, 7.0},
                std::vector<std::vector<double>>{{2.0, 8.0, 4.0}});
    mPlot->replot();

    QPointF pixelPos = g2->coordsToPixels(5.0, 8.0);

    QCPDataLocator locator;
    locator.setPlottable(QCPHandle<QCPPlottable>(g2));
    bool found = locator.locate(pixelPos);

    QVERIFY(found);
    QVERIFY(locator.isValid());
    QCOMPARE(locator.key(), 5.0);
    QCOMPARE(locator.value(), 8.0);
    QCOMPARE(locator.hitPlottable(), g2);
}

void TestDataLocator::locateOnCurve()
{
    auto* curve = mPlot->add<QCPCurve>().get();
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    curve->addData(4.0, 6.0);
    curve->addData(5.0, 7.0);
    mPlot->replot();

    QPointF pixelPos = curve->coordsToPixels(4.0, 6.0);

    QCPDataLocator locator;
    locator.setPlottable(QCPHandle<QCPPlottable>(curve));
    bool found = locator.locate(pixelPos);

    QVERIFY(found);
    QVERIFY(locator.isValid());
    QCOMPARE(locator.key(), 4.0);
    QCOMPARE(locator.value(), 6.0);
    QCOMPARE(locator.hitPlottable(), curve);
}

void TestDataLocator::locateOnColorMap()
{
    auto* colorMap = mPlot->add<QCPColorMap>().get();
    colorMap->data()->setSize(QCP::GridSize { 4, 4 });
    colorMap->data()->setRange(QCP::Extent { QCPRange(0, 10), QCPRange(0, 10) });
    colorMap->data()->setCell(QCP::CellIndex { 1, 2 }, 42.0);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot();

    double cellKey, cellValue;
    {
    const QCP::Data qcpCoord = colorMap->data()->cellToCoord(QCP::CellIndex { 1, 2 });
    cellKey = qcpCoord.x;
    cellValue = qcpCoord.y;
}
    QPointF pixelPos = colorMap->coordsToPixels(cellKey, cellValue);

    QCPDataLocator locator;
    locator.setPlottable(QCPHandle<QCPPlottable>(colorMap));
    bool found = locator.locate(pixelPos);

    QVERIFY(found);
    QVERIFY(locator.isValid());
    QCOMPARE(locator.data(), 42.0);
    QCOMPARE(locator.hitPlottable(), colorMap);
}

void TestDataLocator::locateOnEmptyPlottable()
{
    QCPGraph* graph = mPlot->addGraph();
    mPlot->replot();

    QCPDataLocator locator;
    locator.setPlottable(QCPHandle<QCPPlottable>(graph));
    bool found = locator.locate(QPointF(200, 150));

    QVERIFY(!found);
    QVERIFY(!locator.isValid());
}

void TestDataLocator::locateWithNullPlottable()
{
    QCPDataLocator locator;
    bool found = locator.locate(QPointF(200, 150));

    QVERIFY(!found);
    QVERIFY(!locator.isValid());
}

void TestDataLocator::locateOnMultiGraphSelectsClosestComponent()
{
    // Bug: locateGraph always returned component 0's value regardless
    // of which component was closest to the cursor position.
    auto* mg = mPlot->add<QCPGraph>().get();
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(-50, 50);

    // Component 0 at y=10, component 1 at y=-30
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<std::vector<double>> values = {
        {10.0, 10.0, 10.0},   // component 0
        {-30.0, -30.0, -30.0} // component 1
    };
    mg->setData(std::move(keys), std::move(values));
    mPlot->replot();

    // Locate near component 1 (y=-30) at x=2
    QPointF pixelNearComp1 = mg->coordsToPixels(2.0, -30.0);

    QCPDataLocator locator;
    locator.setPlottable(QCPHandle<QCPPlottable>(mg));
    bool found = locator.locate(pixelNearComp1);

    QVERIFY(found);
    QVERIFY(locator.isValid());
    // Must return component 1's value (-30), not component 0's (10)
    QCOMPARE(locator.value(), -30.0);
}

void TestDataLocator::locateAtKeyOnAMultiGraphWithoutColumns()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0}, std::vector<std::vector<double>>{});
    QCOMPARE(mg->dataSource()->columnCount(), 0);

    QCPDataLocator locator;
    QVERIFY(!locator.locateAtKey(QCPHandle<QCPPlottable>(mg), 2.0));
    QVERIFY(!locator.isValid());
}

void TestDataLocator::theLocatorNamesTheCellDrawnThere()
{
    // Between two rows a log axis draws the border at their geometric mean, 100 here.
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(0, 3);
    mPlot->yAxis->setRange(1, 10000);
    auto* map = mPlot->add<QCPColorMap>().get();
    map->setData(std::vector<double> { 1, 2 }, std::vector<double> { 10, 1000 },
                 std::vector<double> { 1, 2, 3, 4 });
    mPlot->replot();
    QCPDataLocator locator;
    locator.setPlottable(QCPHandle<QCPPlottable>(map));

    QVERIFY(locator.locate(map->coordsToPixels(1, 300)));
    QCOMPARE(locator.data(), 2.0);
    QVERIFY(locator.locate(map->coordsToPixels(1, 90)));
    QCOMPARE(locator.data(), 1.0);
    QVERIFY(locator.locateAtKey(QCPHandle<QCPPlottable>(map), 2, 300));
    QCOMPARE(locator.data(), 4.0);
    QCOMPARE(locator.value(), 1000.0);
    QVERIFY(locator.locateAtKey(QCPHandle<QCPPlottable>(map), 2.4, 1.5)); // the outer halves are drawn too
    QCOMPARE(locator.data(), 3.0);
}

void TestDataLocator::theLocatorFindsNothingWhereNothingIsDrawn()
{
    mPlot->xAxis->setRange(-2, 12);
    mPlot->yAxis->setRange(-2, 4);
    auto* map = mPlot->add<QCPColorMap>().get();
    // Nothing was recorded between 2 and 8.
    map->setData(std::vector<double> { 0, 1, 2, 8, 9, 10 }, std::vector<double> { 0, 1 },
                 std::vector<double>(12, 1.0));
    mPlot->replot();
    QCPDataLocator locator;
    locator.setPlottable(QCPHandle<QCPPlottable>(map));
    QVERIFY(locator.locate(map->coordsToPixels(2.4, 0)));
    for (const QPointF nowhere : { QPointF(-0.7, 0), QPointF(5, 0), QPointF(3, 0), QPointF(10.7, 0),
                                   QPointF(1, -0.7), QPointF(1, 1.7) })
    {
        QVERIFY(!locator.locate(map->coordsToPixels(nowhere.x(), nowhere.y())));
        QVERIFY(!locator.locateAtKey(QCPHandle<QCPPlottable>(map), nowhere.x(), nowhere.y()));
    }
    map->setGapThreshold(0); // no gaps: the columns beside the hole reach towards each other
    QVERIFY(locator.locateAtKey(QCPHandle<QCPPlottable>(map), 2.4, 0));
}
