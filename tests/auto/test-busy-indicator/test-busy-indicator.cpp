#include "test-busy-indicator.h"
#include <chrono>
#include <qcustomplot.h>
#include <painting/plottable-rhi-layer.h>
#include <painting/scatter-rhi-layer.h>
#include <QtWidgets/qtestsupport_widgets.h> // QTest::qWaitForWindowExposed

#include <cmath>

namespace {
bool showAndHasRhiBusy(QCustomPlot* plot)
{
    plot->show();
    if (!QTest::qWaitForWindowExposed(plot))
        return false;
    QCoreApplication::processEvents();
    return plot->rhi() != nullptr;
}
} // namespace

void TestBusyIndicator::init()
{
    mPlot = new QCustomPlot(nullptr);
    // A real size before show: on macOS and Windows the window only gets one later, and a plot
    // drawn at zero size caches nothing to translate.
    mPlot->resize(400, 300);
    mPlot->show();
    QVERIFY(QTest::qWaitForWindowExposed(mPlot));
}

void TestBusyIndicator::cleanup()
{
    delete mPlot;
}

void TestBusyIndicator::externalBusyDefault()
{
    auto* g = mPlot->add<QCPGraph>().get();
    QCOMPARE(g->busy(), false);
    QCOMPARE(g->visuallyBusy(), false);
}

void TestBusyIndicator::setBusyEmitsBusyChanged()
{
    auto* g = mPlot->add<QCPGraph>().get();
    QSignalSpy spy(g, &QCPPlottable::busyChanged);
    g->setBusy(true);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    g->setBusy(false);
    QCOMPARE(spy.count(), 2);
    QCOMPARE(spy.at(1).at(0).toBool(), false);
}

void TestBusyIndicator::debounceShowDelay()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setBusyShowDelay(std::chrono::milliseconds { 100 });
    QSignalSpy spy(g, &QCPPlottable::visuallyBusyChanged);

    g->setBusy(true);
    QCOMPARE(g->visuallyBusy(), false);

    QTRY_VERIFY_WITH_TIMEOUT(g->visuallyBusy(), 2000);
    QCOMPARE(spy.count(), 1);
}

void TestBusyIndicator::debounceHideDelay()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setBusyShowDelay(std::chrono::milliseconds { 10 });
    g->setBusyHideDelay(std::chrono::milliseconds { 100 });

    g->setBusy(true);
    QTRY_VERIFY_WITH_TIMEOUT(g->visuallyBusy(), 2000);

    QSignalSpy spy(g, &QCPPlottable::visuallyBusyChanged);
    g->setBusy(false);
    QCOMPARE(g->visuallyBusy(), true); // still shown (hide delay)

    QTRY_VERIFY_WITH_TIMEOUT(!g->visuallyBusy(), 2000);
    QCOMPARE(spy.count(), 1);
}

void TestBusyIndicator::fastToggleNoVisualChange()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setBusyShowDelay(std::chrono::milliseconds { 100 });
    QSignalSpy spy(g, &QCPPlottable::visuallyBusyChanged);

    g->setBusy(true);
    QTest::qWait(30);
    g->setBusy(false);

    QTest::qWait(150);
    QCOMPARE(g->visuallyBusy(), false);
    QCOMPARE(spy.count(), 0);
}

void TestBusyIndicator::perPlottableOverridesTheme()
{
    auto* g = mPlot->add<QCPGraph>().get();
    QCOMPARE(g->effectiveBusyFadeAlpha(), 0.3);
    g->setBusyFadeAlpha(0.5);
    QCOMPARE(g->effectiveBusyFadeAlpha(), 0.5);
}

void TestBusyIndicator::resetFallsBackToTheme()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setBusyFadeAlpha(0.5);
    QCOMPARE(g->effectiveBusyFadeAlpha(), 0.5);
    g->resetBusyFadeAlpha();
    QCOMPARE(g->effectiveBusyFadeAlpha(), 0.3);
}

void TestBusyIndicator::pipelineBusyContributesToEffective()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setBusyShowDelay(std::chrono::milliseconds { 10 });

    const int N = 10'000'000;
    std::vector<double> keys(N), values(N);
    for (int i = 0; i < N; ++i) {
        keys[i] = i;
        values[i] = i * 0.01;
    }
    g->setData(std::move(keys), std::move(values));

    QCOMPARE(g->busy(), true);
    QTRY_COMPARE_WITH_TIMEOUT(g->busy(), false, 10000);
}

void TestBusyIndicator::busyPlottableDrawsFaded()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setData(std::vector<double>{1.0, 2.0, 3.0}, std::vector<double>{1.0, 2.0, 3.0});
    g->setBusyShowDelay(std::chrono::milliseconds { 0 });
    g->setBusyHideDelay(std::chrono::milliseconds { 0 });
    g->setBusy(true);
    QTRY_VERIFY_WITH_TIMEOUT(g->visuallyBusy(), 2000);

    QPixmap busyPixmap = mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 200) });

    g->setBusy(false);
    QTRY_VERIFY_WITH_TIMEOUT(!g->visuallyBusy(), 2000);

    QPixmap normalPixmap = mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 200) });

    QVERIFY(busyPixmap.toImage() != normalPixmap.toImage());
}

void TestBusyIndicator::notBusyPlottableDrawsFullOpacity()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setData(std::vector<double>{1.0, 2.0, 3.0}, std::vector<double>{1.0, 2.0, 3.0});
    QCOMPARE(g->visuallyBusy(), false);

    QPixmap pix = mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 200) });
    QVERIFY(!pix.isNull());
}

void TestBusyIndicator::legendShowsPrefixWhenBusy()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setName("TestGraph");
    g->setData(std::vector<double>{1.0, 2.0}, std::vector<double>{1.0, 2.0});
    g->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(g)));
    mPlot->replot();

    QPixmap normalPix = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) });

    g->setBusyShowDelay(std::chrono::milliseconds { 0 });
    g->setBusy(true);
    QTRY_VERIFY_WITH_TIMEOUT(g->visuallyBusy(), 2000);
    mPlot->replot();

    QPixmap busyPix = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) });

    QVERIFY(normalPix.toImage() != busyPix.toImage());
}

void TestBusyIndicator::legendSizeHintAccountsForPrefix()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setName("TestGraph");
    g->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(g)));

    QCPLayoutElement* legendItem = mPlot->legend->item(0);
    QVERIFY(legendItem);

    QSize normalSize = legendItem->minimumOuterSizeHint();

    g->setBusyShowDelay(std::chrono::milliseconds { 0 });
    g->setBusy(true);
    QTRY_VERIFY_WITH_TIMEOUT(g->visuallyBusy(), 2000);

    QSize busySize = legendItem->minimumOuterSizeHint();

    QVERIFY(busySize.width() > normalSize.width());
}

void TestBusyIndicator::groupLegendShowsBusyPrefix()
{
    mPlot->legend->setVisible(true);
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {-1.0, -2.0, -3.0}});
    mg->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    mPlot->replot();

    QPixmap normalPix = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) });

    mg->setBusyShowDelay(std::chrono::milliseconds { 0 });
    mg->setBusy(true);
    QTRY_VERIFY_WITH_TIMEOUT(mg->visuallyBusy(), 2000);
    mPlot->replot();

    QPixmap busyPix = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) });
    QVERIFY(normalPix.toImage() != busyPix.toImage());
}

void TestBusyIndicator::fullLifecycleExternalBusy()
{
    // Simulate SciQLopPlots usage: download starts, data arrives, resampling finishes
    auto* g = mPlot->add<QCPGraph>().get();
    g->setName("Magnetic Field Bx");
    g->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(g)));
    g->setBusyShowDelay(std::chrono::milliseconds { 50 });
    g->setBusyHideDelay(std::chrono::milliseconds { 50 });

    QSignalSpy busySpy(g, &QCPPlottable::busyChanged);
    QSignalSpy visualSpy(g, &QCPPlottable::visuallyBusyChanged);

    // 1. Download starts
    g->setBusy(true);
    QCOMPARE(busySpy.count(), 1);
    QCOMPARE(g->busy(), true);
    QCOMPARE(g->visuallyBusy(), false); // debounce not yet fired

    // 2. Wait for visual busy to show
    QTRY_VERIFY_WITH_TIMEOUT(g->visuallyBusy(), 2000);
    QCOMPARE(visualSpy.count(), 1);

    // 3. Data arrives — set data and clear external busy
    g->setData(std::vector<double>{1.0, 2.0, 3.0, 4.0, 5.0}, std::vector<double>{10.0, 20.0, 15.0, 25.0, 30.0});
    g->setBusy(false);

    // 4. Visual stays busy until the data is shown. On a plot that has already
    // drawn, the new data waits for the plot's swap window
    // (QCustomPlot::requestDataSwap), and pending data counts as busy.
    QCOMPARE(g->visuallyBusy(), true);
    QTRY_VERIFY_WITH_TIMEOUT(!g->visuallyBusy(), 2000);
    QVERIFY(!g->hasPendingData());
    QCOMPARE(visualSpy.count(), 2);
}

void TestBusyIndicator::visualBusyToggleForcesLayerRepaint()
{
    // A fade toggle must not be swallowed by the translate-instead-of-repaint
    // path: the layer buffer is invalidated so the next replot rebuilds the
    // GPU entries with the new alpha.
    auto* graph = mPlot->add<QCPGraph>().get();
    QVector<double> keys(1000), values(1000);
    for (int i = 0; i < 1000; ++i)
    {
        keys[i] = i;
        values[i] = std::sin(i * 0.01);
    }
    graph->setData(std::move(keys), std::move(values));
    mPlot->xAxis->setRange(0, 1000);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!graph->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCPLayer* mainLayer = mPlot->layer("main");
    QVERIFY(mainLayer);

    mPlot->xAxis->setRange(50, 1050);
    QVERIFY2(mainLayer->canSkipRepaintForTranslation(),
             qPrintable(QString("pixelOffset=(%1,%2) canTranslate=%3 (false with an offset: a child "
                                "blocks; true: the paint buffer is missing or invalidated)")
                            .arg(mainLayer->pixelOffset().x()).arg(mainLayer->pixelOffset().y())
                            .arg(mainLayer->canTranslateInsteadOfRepaint())
                            + QString(" axisRect=%1x%2").arg(mPlot->axisRect()->width()).arg(mPlot->axisRect()->height())));

    // Sampled inside the toggle signal, before the queued replot can run:
    // the offset is still valid (it is a pan) yet the layer refuses to translate.
    bool invalidatedAtToggle = false;
    connect(graph, &QCPPlottable::visuallyBusyChanged, this, [&](bool) {
        invalidatedAtToggle = !mainLayer->pixelOffset().isNull()
            && !mainLayer->canSkipRepaintForTranslation();
    });

    graph->setBusyShowDelay(std::chrono::milliseconds { 0 });
    graph->setBusyHideDelay(std::chrono::milliseconds { 0 });
    graph->setBusy(true);
    QTRY_VERIFY_WITH_TIMEOUT(graph->visuallyBusy(), 2000);
    QVERIFY(invalidatedAtToggle);

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    mPlot->xAxis->setRange(100, 1100);
    QVERIFY(mainLayer->canSkipRepaintForTranslation());

    invalidatedAtToggle = false;
    graph->setBusy(false);
    QTRY_VERIFY_WITH_TIMEOUT(!graph->visuallyBusy(), 2000);
    QVERIFY(invalidatedAtToggle);
}

void TestBusyIndicator::visualBusyToggleRepaintsTheLegend()
{
    // The busy symbol is drawn by the legend, which lives on another layer than the
    // plottable. Only the plottable's own layer used to be repainted, so the symbol
    // stayed on screen after the data arrived until something else dirtied the legend.
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setName("legend busy");
    graph->setData(std::vector<double>{1.0, 2.0}, std::vector<double>{1.0, 2.0});
    graph->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(graph)));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCPLayer* legendLayer = mPlot->layer("legend");
    QVERIFY(legendLayer);
    const auto legendBuffer = legendLayer->mPaintBuffer.toStrongRef();
    QVERIFY(legendBuffer);
    QVERIFY(!legendBuffer->contentDirty());

    // Sampled inside the toggle signal, before the queued replot can run.
    bool legendDirtyAtToggle = false;
    connect(graph, &QCPPlottable::visuallyBusyChanged, this,
            [&](bool) { legendDirtyAtToggle = legendBuffer->contentDirty(); });

    graph->setBusyShowDelay(std::chrono::milliseconds { 0 });
    graph->setBusyHideDelay(std::chrono::milliseconds { 0 });
    graph->setBusy(true);
    QTRY_VERIFY_WITH_TIMEOUT(graph->visuallyBusy(), 2000);
    QVERIFY2(legendDirtyAtToggle, "the busy symbol appears only on the next legend repaint");

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!legendBuffer->contentDirty());

    legendDirtyAtToggle = false;
    graph->setBusy(false);
    QTRY_VERIFY_WITH_TIMEOUT(!graph->visuallyBusy(), 2000);
    QVERIFY2(legendDirtyAtToggle, "the busy symbol stays until the next legend repaint");
}

void TestBusyIndicator::gpuEntriesCarryFadeAlpha()
{
    if (!showAndHasRhiBusy(mPlot))
        QSKIP("No QRhi available — GPU draw entries need a real backend");

    auto* graph = mPlot->add<QCPGraph>().get();
    QVector<double> keys(1000), values(1000);
    for (int i = 0; i < 1000; ++i)
    {
        keys[i] = i;
        values[i] = std::sin(i * 0.01);
    }
    graph->setData(std::move(keys), std::move(values));
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCircle,QCP::PixelLength { 4 }));
    graph->setBusyShowDelay(std::chrono::milliseconds { 0 });
    graph->setBusyHideDelay(std::chrono::milliseconds { 0 });
    mPlot->xAxis->setRange(0, 1000);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!graph->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    auto* prl = mPlot->plottableRhiLayer(mPlot->layer("main"));
    QVERIFY(prl);
    QVERIFY(!prl->drawEntries().isEmpty());
    for (const auto& e : prl->drawEntries())
        QCOMPARE(e.alpha, 1.0f);
    auto* srl = mPlot->scatterRhiLayer(mPlot->layer("main"));
    QVERIFY(srl);
    QVERIFY(!srl->drawEntries().isEmpty());
    for (const auto& e : srl->drawEntries())
        QCOMPARE(e.alpha, 1.0f);

    graph->setBusy(true);
    QTRY_VERIFY_WITH_TIMEOUT(graph->visuallyBusy(), 2000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!prl->drawEntries().isEmpty());
    const float fade = static_cast<float>(graph->effectiveBusyFadeAlpha());
    for (const auto& e : prl->drawEntries())
        QVERIFY(qFuzzyCompare(e.alpha, fade));
    QVERIFY(!srl->drawEntries().isEmpty());
    for (const auto& e : srl->drawEntries())
        QVERIFY(qFuzzyCompare(e.alpha, fade));

    graph->setBusy(false);
    QTRY_VERIFY_WITH_TIMEOUT(!graph->visuallyBusy(), 2000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    for (const auto& e : prl->drawEntries())
        QCOMPARE(e.alpha, 1.0f);
    for (const auto& e : srl->drawEntries())
        QCOMPARE(e.alpha, 1.0f);
}

namespace {
void removeOnBusy(QCustomPlot* plot, QCPPlottable* p)
{
    QObject::connect(
        p, &QCPPlottable::busyChanged, plot,
        [plot, alive = QPointer<QCPPlottable>(p)] {
            if (alive)
                plot->removePlottable(QCPHandle<QCPPlottable>(alive));
        },
        Qt::SingleShotConnection);
}
} // namespace

void TestBusyIndicator::busySlotRemovingThePlottableIsSafe()
{
    auto* g = mPlot->add<QCPGraph>().get();
    removeOnBusy(mPlot, g);
    g->setBusy(true);
    QCOMPARE(mPlot->plottableCount(), 0);
}

// Big enough to resample: the pipeline goes busy inside setData.
void TestBusyIndicator::pipelineBusySlotRemovingThePlottableIsSafe()
{
    auto* g = mPlot->add<QCPGraph>().get();
    removeOnBusy(mPlot, g);
    const int n = 200'000;
    std::vector<double> keys(n), values(n);
    for (int i = 0; i < n; ++i)
        keys[i] = values[i] = i;
    g->setData(std::move(keys), std::move(values));
    QCOMPARE(mPlot->plottableCount(), 0);
    QTest::qWait(50);
}

// The debounce timer flips the visual busy state, then queued a replot through the plottable.
void TestBusyIndicator::visuallyBusySlotRemovingThePlottableIsSafe()
{
    auto* g = mPlot->add<QCPGraph>().get();
    g->setBusyShowDelay(std::chrono::milliseconds { 0 });
    connect(g, &QCPPlottable::visuallyBusyChanged, mPlot,
            [this, g] { mPlot->removePlottable(QCPHandle<QCPPlottable>(g));; }, Qt::SingleShotConnection);
    g->setBusy(true);
    QTRY_COMPARE_WITH_TIMEOUT(mPlot->plottableCount(), 0, 2000);
}
