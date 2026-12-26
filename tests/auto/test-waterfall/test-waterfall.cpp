#include "test-waterfall.h"
#include "../../../src/qcp.h"
#include <QCoreApplication>
#include <cmath>

void TestWaterfall::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
}

void TestWaterfall::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestWaterfall::uniformOffset()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Uniform);
    wf->setUniformSpacing(10.0);

    std::vector<double> keys = {0.0, 1.0, 2.0};
    std::vector<std::vector<double>> vals = {{1.0, 2.0, 3.0}, {4.0, 5.0, 6.0}, {7.0, 8.0, 9.0}};
    wf->setData(std::move(keys), std::move(vals));

    bool found = false;
    QCPRange range = wf->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, -1.0);
    QCOMPARE(range.upper, 21.0);
}

void TestWaterfall::customOffset()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({50.0, 100.0, 150.0});

    std::vector<double> keys = {0.0, 1.0};
    std::vector<std::vector<double>> vals = {{1.0, -1.0}, {2.0, -2.0}, {0.5, -0.5}};
    wf->setData(std::move(keys), std::move(vals));

    bool found = false;
    QCPRange range = wf->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, 49.0);
    QCOMPARE(range.upper, 151.0);
}

void TestWaterfall::customOffsetFallback()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({50.0});
    wf->setUniformSpacing(10.0);

    std::vector<double> keys = {0.0, 1.0};
    std::vector<std::vector<double>> vals = {{1.0, -1.0}, {2.0, -2.0}, {0.5, -0.5}};
    wf->setData(std::move(keys), std::move(vals));

    bool found = false;
    QCPRange range = wf->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, 9.0);
    QCOMPARE(range.upper, 51.0);
}

void TestWaterfall::normalizationFactors()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Uniform);
    wf->setUniformSpacing(100.0);
    wf->setNormalize(true);
    wf->setGain(10.0);

    std::vector<double> keys = {0.0, 1.0, 2.0};
    std::vector<std::vector<double>> vals = {{5.0, -3.0, 1.0}, {1.0, 2.0, -1.0}};
    wf->setData(std::move(keys), std::move(vals));

    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    bool found = false;
    QCPRange range = wf->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, -10.0);
    QCOMPARE(range.upper, 110.0);
}

void TestWaterfall::normalizationDisabled()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Uniform);
    wf->setUniformSpacing(100.0);
    wf->setNormalize(false);
    wf->setGain(1.0);

    std::vector<double> keys = {0.0, 1.0};
    std::vector<std::vector<double>> vals = {{5.0, -3.0}, {1.0, -1.0}};
    wf->setData(std::move(keys), std::move(vals));

    bool found = false;
    QCPRange range = wf->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, -5.0);
    QCOMPARE(range.upper, 105.0);
}

void TestWaterfall::invalidateNormalization()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({0.0});
    wf->setNormalize(true);
    wf->setGain(1.0);
    wf->setDeferredDataSwap(true);

    auto keys = std::make_shared<std::vector<double>>(std::vector<double>{0.0, 1.0});
    auto vals0 = std::make_shared<std::vector<double>>(std::vector<double>{2.0, -2.0});

    wf->viewData(std::span<const double>(*keys),
                 std::vector<std::span<const double>>{std::span<const double>(*vals0)},
                 qcp::keep(keys, vals0));

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(wf->dataMainValue(0), 1.0);

    (*vals0)[0] = 10.0;
    (*vals0)[1] = -10.0;

    // With the deferred swap on, rebuildAdapter() stages the recomputed adapter
    // as pending data (the graph has already rendered once): wait for the plot's
    // swap window to commit it instead of expecting an immediate replace.
    wf->invalidateNormalization();
    QTRY_VERIFY_WITH_TIMEOUT(!wf->hasPendingData(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCOMPARE(wf->dataMainValue(0), 1.0);

    bool found = false;
    QCPRange range = wf->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, -1.0);
    QCOMPARE(range.upper, 1.0);
}

void TestWaterfall::dataChangedWhileRenderedKeepsRebuiltAdapter()
{
    // Regression: rebuilding the adapter for a refreshed viewed source must
    // stage the fresh adapter as pending when the graph has rendered once and
    // the deferred swap is on (the old path re-staged the displayed adapter).
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({0.0});
    wf->setNormalize(true);
    wf->setGain(1.0);
    wf->setDeferredDataSwap(true);

    constexpr int n = 300;
    auto keys = std::make_shared<std::vector<double>>(n);
    auto vals0 = std::make_shared<std::vector<double>>(n);
    for (int i = 0; i < n; ++i) {
        (*keys)[i] = i;
        (*vals0)[i] = (i == 0) ? 2.0 : std::sin(i * 0.05);
    }

    wf->viewData(std::span<const double>(*keys),
                 std::vector<std::span<const double>>{std::span<const double>(*vals0)},
                 qcp::keep(keys, vals0));

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(wf->dataMainValue(0), 1.0); // maxAbs 2.0 -> norm factor 0.5 -> 2.0*0.5

    (*vals0)[0] = 10.0; // new max: norm factor should become 0.1

    wf->viewData(std::span<const double>(*keys),
                 std::vector<std::span<const double>>{std::span<const double>(*vals0)},
                 qcp::keep(keys, vals0));
    QTRY_VERIFY_WITH_TIMEOUT(!wf->hasPendingData(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCOMPARE(wf->dataMainValue(0), 1.0); // 10.0 * new norm factor 0.1
}

void TestWaterfall::adapterValueAt()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({50.0, 100.0});
    wf->setNormalize(false);
    wf->setGain(2.0);

    std::vector<double> keys = {0.0, 1.0};
    std::vector<std::vector<double>> vals = {{3.0, -1.0}, {5.0, 2.0}};
    wf->setData(std::move(keys), std::move(vals));

    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    double v = wf->dataMainValue(0);
    QCOMPARE(v, 56.0);
}

void TestWaterfall::singleComponentValueRange()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({0.0});
    wf->setNormalize(false);
    wf->setGain(1.0);

    std::vector<double> keys = {0.0, 1.0, 2.0};
    std::vector<std::vector<double>> vals = {{-3.0, 0.0, 5.0}};
    wf->setData(std::move(keys), std::move(vals));

    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    bool found = false;
    QCPRange range = wf->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, -5.0);
    QCOMPARE(range.upper, 5.0);
}

void TestWaterfall::getValueRangeNormalized()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({10.0, 20.0});
    wf->setNormalize(true);
    wf->setGain(3.0);

    std::vector<double> keys = {0.0, 1.0};
    std::vector<std::vector<double>> vals = {{1.0, -1.0}, {2.0, -2.0}};
    wf->setData(std::move(keys), std::move(vals));

    bool found = false;
    QCPRange range = wf->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, 7.0);
    QCOMPARE(range.upper, 23.0);
}

void TestWaterfall::getValueRangeUnnormalized()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({10.0, 20.0});
    wf->setNormalize(false);
    wf->setGain(2.0);

    std::vector<double> keys = {0.0, 1.0};
    std::vector<std::vector<double>> vals = {{3.0, -1.0}, {5.0, -5.0}};
    wf->setData(std::move(keys), std::move(vals));

    bool found = false;
    QCPRange range = wf->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, 0.0);
    QCOMPARE(range.upper, 30.0);
}

void TestWaterfall::getValueRangeSignDomain()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({10.0, 20.0});
    wf->setNormalize(true);
    wf->setGain(3.0);

    std::vector<double> keys = {0.0, 1.0};
    std::vector<std::vector<double>> vals = {{1.0, -1.0}, {2.0, -2.0}};
    wf->setData(std::move(keys), std::move(vals));

    bool found = false;

    QCPRange posRange = wf->getValueRange(found, QCP::sdPositive);
    QVERIFY(found);
    QCOMPARE(posRange.lower, 7.0);
    QCOMPARE(posRange.upper, 23.0);

    const QCPRange valueRange = wf->getValueRange(found, QCP::sdNegative);
    QVERIFY(!found);
    // The offsets spread the domain over [7, 23], above zero: the negative domain holds nothing, and
    // an empty range says so instead of the [0, 7] a reversed pair would normalize to.
    QCOMPARE(valueRange, QCPRange());
}

void TestWaterfall::drawDoesNotCrash()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({50.0, 100.0, 150.0});
    wf->setNormalize(true);
    wf->setGain(15.0);

    std::vector<double> keys = {0.0, 1.0, 2.0, 3.0, 4.0};
    std::vector<std::vector<double>> vals = {
        {1.0, 0.5, -0.3, 0.8, -0.2},
        {0.3, -0.7, 1.0, -0.5, 0.1},
        {-0.5, 0.9, 0.2, -1.0, 0.4}
    };
    wf->setData(std::move(keys), std::move(vals));

    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY(mPlot->add<QCPWaterfallGraph>().get());
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
}

void TestWaterfall::parameterChangesApplyWithoutDraw()
{
    // Gain/offset/normalize changes must be visible in the data source
    // immediately — not only after the next draw() happened to refresh the
    // shared adapter (stale-draw bug: the line cache redrew old amplitudes
    // while autoscale already used the new ones).
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Uniform);
    wf->setUniformSpacing(0.0);
    wf->setNormalize(false);
    wf->setGain(1.0);

    std::vector<double> keys = {0.0, 1.0};
    std::vector<std::vector<double>> vals = {{1.0, 2.0}};
    wf->setData(std::move(keys), std::move(vals));

    QCOMPARE(wf->dataSource()->valueAt(0, 0), 1.0);

    wf->setGain(3.0);
    QCOMPARE(wf->dataSource()->valueAt(0, 0), 3.0);

    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({10.0});
    QCOMPARE(wf->dataSource()->valueAt(0, 0), 13.0);
}

void TestWaterfall::concurrentParameterAndDataChangesAreSafe()
{
    // Data and parameter changes while L1 resample jobs are in flight must
    // never mutate state those jobs read (shared adapter members, inner
    // source swap) — pre-fix this is a data race / UAF caught by ASan.
    constexpr int n = 80'000; // x2 columns > kResampleThreshold
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setNormalize(true);

    for (int iter = 0; iter < 10; ++iter)
    {
        std::vector<double> keys(n);
        std::vector<std::vector<double>> vals(2, std::vector<double>(n));
        for (int i = 0; i < n; ++i)
        {
            keys[i] = i;
            vals[0][i] = std::sin(i * 0.001) * (iter + 1);
            vals[1][i] = std::cos(i * 0.001) * (iter + 1);
        }
        wf->setData(std::move(keys), std::move(vals)); // kicks an L1 job
        wf->setGain(1.0 + iter);                        // raced the job pre-fix
        wf->setUniformSpacing(2.0 + iter);
        mPlot->replot(QCustomPlot::rpImmediateRefresh); // draw raced it too
        QCoreApplication::processEvents();
    }
    // drain in-flight jobs before the plot dies
    QTRY_VERIFY_WITH_TIMEOUT(!wf->pipeline().isBusy(), 10000);
}

void TestWaterfall::clearingSourceEmptiesTheGraph()
{
    // rebuildAdapter() used to early-return on a null source, leaving the
    // previous adapter installed in QCPGraph: the graph kept rendering
    // the old data while getKeyRange() already reported "no data".
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    std::vector<double> keys = {0.0, 1.0};
    std::vector<std::vector<double>> vals = {{1.0, 2.0}};
    wf->setData(std::move(keys), std::move(vals));
    QVERIFY(wf->dataSource() != nullptr);

    wf->setDataSource(nullptr);
    QCOMPARE(wf->dataSource(), nullptr);
    bool found = true;
    const QCPRange keyRange = wf->getKeyRange(found);
    QVERIFY(!found);
    QCOMPARE(keyRange, QCPRange());
}

void TestWaterfall::anEditOfTheSourceShowsWhenAnnounced()
{
    const auto source = std::make_shared<QCPGrowableDataSource>();
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setDataSource(source);
    QVERIFY(source->append(0.0, std::vector { 1.0, 2.0 }));
    QVERIFY(source->append(1.0, std::vector { 3.0, 4.0 }));
    bool found = true;
    QCOMPARE(wf->getValueRange(found, QCP::sdBoth, QCPRange(0, 1)), QCPRange());
    QVERIFY(!found);
    QCOMPARE(wf->dataCount(), 0);

    wf->invalidateNormalization();
    QCOMPARE(wf->dataCount(), 2);
    QVERIFY(wf->getValueRange(found, QCP::sdBoth, QCPRange(0, 1)).size() > 0);
    QVERIFY(found);
}

void TestWaterfall::anAppendToTheSourceMovesNoRows()
{
    const auto source = std::make_shared<QCPGrowableDataSource>();
    const double values[] = { 1.0 };
    for (int key = 0; key < 100; ++key)
        QVERIFY(source->append(key, values));
    QVERIFY(source->room() > 0);
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    wf->setDataSource(source);
    const double* const rows = source->rawKeyData();
    QVERIFY(source->append(100, values));
    QCOMPARE(source->rawKeyData(), rows);
}
