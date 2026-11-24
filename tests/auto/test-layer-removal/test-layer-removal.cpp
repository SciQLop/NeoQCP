#include "test-layer-removal.h"
#include "../../../src/qcp.h"

void TestLayerRemoval::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot();
}

void TestLayerRemoval::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestLayerRemoval::removeLayerThenReplotDoesNotCrash()
{
    QVERIFY(mPlot->addLayer(QLatin1String("extra")));
    QCPGraph* graph = mPlot->addGraph();
    QVERIFY(graph->setLayer(QLatin1String("extra")));
    graph->setData({0, 1, 2}, {0, 1, 0});
    mPlot->replot();
    QVERIFY(mPlot->removeLayer(QCPHandle<QCPLayer>(mPlot->layer(QLatin1String("extra")))));
    mPlot->replot();
    mPlot->replot();
    QVERIFY(true);
}

void TestLayerRemoval::removeAxisThenReplotDoesNotCrash()
{
    const QCPHandle<QCPAxis> axis = mPlot->axisRect()->addAxis(QCPAxis::atLeft);
    mPlot->replot();
    QVERIFY(mPlot->axisRect()->removeAxis(axis));
    mPlot->replot();
    mPlot->replot();
    QVERIFY(true);
}
