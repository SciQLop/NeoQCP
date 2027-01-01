#include "test-violin.h"
#include "internals.h"

#include "../misuse-recorder.h"
#include "qcustomplot.h"

#include <painting/draw-commands.h>

#include <QCoreApplication>
#include <cmath>
#include <limits>
#include <variant>
#include <vector>

using qcp::detail::Internals;

namespace
{
QCPHandle<QCPViolin> violinSample(QCPAxisRect* rect)
{
    return rect->violin(std::vector<double> { 0.0, 1.0 },
                        std::vector<std::vector<double>> { { 1, 2, 3, 4, 5 },
                                                           { 10, 12, 14 } },
                        { .width = 0.8, .median = true, .quartiles = true,
                          .name = QStringLiteral("spread") });
}

std::vector<double> directDensity(const std::vector<double>& samples, double bandwidth)
{
    double minimum = samples.front(), maximum = samples.front();
    for (double sample : samples)
    {
        minimum = std::min(minimum, sample);
        maximum = std::max(maximum, sample);
    }
    std::vector<double> values(QCPViolin::kDensityPoints);
    double peak = 0.0;
    for (int i = 0; i < QCPViolin::kDensityPoints; ++i)
    {
        const double x = minimum + (maximum - minimum) * i / double(QCPViolin::kDensityPoints - 1);
        double sum = 0.0;
        for (double sample : samples)
        {
            const double z = (x - sample) / bandwidth;
            sum += std::exp(-0.5 * z * z);
        }
        values[std::size_t(i)] = sum;
        peak = std::max(peak, sum);
    }
    for (double& value : values)
        value /= peak;
    return values;
}
} // namespace

void TestViolin::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(-1, 2);
    mPlot->yAxis->setRange(0, 15);
}

void TestViolin::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    mViolin = nullptr;
}

void TestViolin::rowsHoldTheSamplesSummary()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    QCOMPARE(mViolin->dataCount(), 2);
    const QCPViolinData first = mViolin->at(0);
    QCOMPARE(first.key, 0.0);
    QCOMPARE(first.minimum, 1.0);
    QCOMPARE(first.median, 3.0);
    QCOMPARE(first.maximum, 5.0);
    QCOMPARE(mViolin->at(1).median, 12.0);
}

void TestViolin::duplicateKeysKeepTheirOwnDensities()
{
    mViolin = mPlot->axisRect()
                  ->violin(std::vector<double> { 0.0, 0.0 },
                           std::vector<std::vector<double>> { { 1.0, 2.0, 3.0 },
                                                              { 10.0, 12.0, 14.0 } })
                  .get();
    QVERIFY(mViolin);
    QCOMPARE(mViolin->dataCount(), 2);
    const std::vector<double> first = mViolin->densityAt(0);
    const std::vector<double> second = mViolin->densityAt(1);
    QVERIFY(first != second);
    mViolin->addData(std::vector<double> { 0.0 },
                     std::vector<std::vector<double>> { { 100.0, 102.0, 104.0 } });
    QCOMPARE(mViolin->dataCount(), 3);
    QVERIFY(mViolin->densityAt(0) != mViolin->densityAt(1));
    QVERIFY(mViolin->densityAt(0) != mViolin->densityAt(2));
    QVERIFY(mViolin->densityAt(1) != mViolin->densityAt(2));
    mViolin->setData(std::vector<double> { 1.0, 1.0 },
                     std::vector<std::vector<double>> { { 1.0, 2.0 }, { 9.0, 10.0 } });
    QCOMPARE(mViolin->dataCount(), 2);
    QVERIFY(mViolin->densityAt(0) != mViolin->densityAt(1));
}

void TestViolin::rowWithoutSamplesDrawsNoDistribution()
{
    mViolin = mPlot->axisRect()->add<QCPViolin>().get();
    QVERIFY(mViolin);
    const QVector<QCPViolinData> rows { QCPViolinData(0.0, 1.0, 2.0, 3.0, 4.0, 5.0) };
    mViolin->setData(rows);
    QCOMPARE(mViolin->dataCount(), 1);
    QVERIFY(mViolin->densityAt(0).empty());
    mPlot->replot();
    int shapes = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mViolin->mCore).commands)
        shapes += std::holds_alternative<qcp::PolygonCmd>(command)
            || std::holds_alternative<qcp::LineCmd>(command);
    QCOMPARE(shapes, 0);
}

void TestViolin::binnedDensityMatchesTheDirectSum()
{
    std::vector<double> samples;
    samples.reserve(400);
    for (int i = 0; i < 400; ++i)
        samples.push_back(std::sin(double(i) * 0.37) + 0.2 * std::cos(double(i) * 1.13));
    mViolin = mPlot->axisRect()
                  ->violin(std::vector<double> { 0.0 },
                           std::vector<std::vector<double>> { samples })
                  .get();
    QVERIFY(mViolin);
    double mean = 0.0;
    for (double sample : samples)
        mean += sample;
    mean /= double(samples.size());
    double squared = 0.0;
    for (double sample : samples)
        squared += (sample - mean) * (sample - mean);
    const double bandwidth = std::sqrt(squared / double(samples.size() - 1))
        * std::pow(double(samples.size()), -0.2);
    const std::vector<double> expected = directDensity(samples, bandwidth);
    const std::vector<double> actual = mViolin->densityAt(0);
    QCOMPARE(actual.size(), expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i)
        QVERIFY(std::abs(actual[i] - expected[i]) < 0.01);
}

void TestViolin::scottBandwidthUsesNMinusOneVariance()
{
    const std::vector<double> samples { 1.0, 2.0, 3.0, 4.0, 5.0 };
    mViolin = mPlot->axisRect()
                  ->violin(std::vector<double> { 0.0 },
                           std::vector<std::vector<double>> { samples })
                  .get();
    QVERIFY(mViolin);
    const double bandwidth = std::sqrt(2.5) * std::pow(5.0, -0.2);
    const std::vector<double> expected = directDensity(samples, bandwidth);
    const std::vector<double> actual = mViolin->densityAt(0);
    for (std::size_t i = 0; i < actual.size(); ++i)
        QVERIFY(std::abs(actual[i] - expected[i]) < 0.01);
}

void TestViolin::recordedBodyHasDensityPoints()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    mPlot->replot();
    std::vector<int> sizes;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mViolin->mCore).commands)
        if (const auto* polygon = std::get_if<qcp::PolygonCmd>(&command))
        {
            sizes.push_back(int(polygon->points.size()));
            QVERIFY(polygon->brush.color().alpha() > 0);
            for (const QCP::Position& position : polygon->points)
            {
                const auto* data = std::get_if<QCP::Data>(&position);
                QVERIFY(data);
                QVERIFY(std::abs(data->x) <= 0.4001 || std::abs(data->x - 1.0) <= 0.4001);
            }
        }
    QCOMPARE(sizes.size(), std::size_t(2));
    QCOMPARE(sizes[0], 2 * QCPViolin::kDensityPoints);
    QCOMPARE(sizes[1], 2 * QCPViolin::kDensityPoints);
    const std::vector<double> density = mViolin->densityAt(0);
    QCOMPARE(int(density.size()), QCPViolin::kDensityPoints);
    const double peak = *std::max_element(density.begin(), density.end());
    QVERIFY(std::abs(peak - 1.0) < 1e-12);
}

void TestViolin::marksFollowTheOptions()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    auto lineCount = [this]
    {
        mPlot->replot();
        int lines = 0;
        for (const qcp::QCPDrawCommand& command : Internals::recordedList(mViolin->mCore).commands)
            if (std::holds_alternative<qcp::LineCmd>(command))
                ++lines;
        return lines;
    };
    QCOMPARE(lineCount(), 6);
    mViolin->setMedian(false);
    QCOMPARE(lineCount(), 4);
    mViolin->setQuartiles(false);
    QCOMPARE(lineCount(), 0);
}

void TestViolin::bandwidthChangesTheDensity()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    QVERIFY(!mViolin->bandwidth());
    const std::vector<double> scott = mViolin->densityAt(0);
    mViolin->setBandwidth(0.2);
    QVERIFY(mViolin->bandwidth().has_value());
    QCOMPARE(*mViolin->bandwidth(), 0.2);
    const std::vector<double> narrow = mViolin->densityAt(0);
    QVERIFY(scott != narrow);
    mViolin->setBandwidth(std::nullopt);
    QVERIFY(!mViolin->bandwidth());
    QCOMPARE(mViolin->densityAt(0), scott);
}

void TestViolin::clickSelectsTheViolinRow()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    mPlot->setInteractions(QCP::iSelectPlottables);
    mPlot->replot();
    const QPointF pixel = mViolin->coordsToPixels(0.0, 3.0);
    QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, pixel.toPoint());
    QVERIFY(mViolin->selected());
    QVERIFY(mViolin->selection().contains(0));
}

void TestViolin::rectangleSelectsRowsInTheRect()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    mPlot->replot();
    const QPointF topLeft = mViolin->coordsToPixels(0.8, 14.5);
    const QPointF bottomRight = mViolin->coordsToPixels(1.2, 9.5);
    const QCPDataSelection selection
        = mViolin->interface1D()->selectTestRect(QRectF(topLeft, bottomRight), false);
    QVERIFY(selection.contains(1));
    QVERIFY(!selection.contains(0));
}

void TestViolin::rangesCoverTheViolins()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    bool found = false;
    QCOMPARE(mViolin->getKeyRange(found), QCPRange(-0.4, 1.4));
    QVERIFY(found);
    QCOMPARE(mViolin->getValueRange(found), QCPRange(1, 14));
    QVERIFY(found);
}

void TestViolin::nanAndEmptySamplesAreSkipped()
{
    mViolin = mPlot->axisRect()
                  ->violin(std::vector<double> { 0.0, 1.0, 2.0 },
                           std::vector<std::vector<double>> { { std::nan("") },
                                                              { 1.0, 2.0, 3.0 },
                                                              { } })
                  .get();
    QVERIFY(mViolin);
    QCOMPARE(mViolin->dataCount(), 1);
    QCOMPARE(mViolin->at(0).key, 1.0);
}

void TestViolin::emptyDataHasNoRange()
{
    mViolin = mPlot->axisRect()
                  ->violin(std::vector<double> { }, std::vector<std::vector<double>> { })
                  .get();
    QVERIFY(mViolin);
    bool found = true;
    (void)mViolin->getKeyRange(found);
    QVERIFY(!found);
    found = true;
    (void)mViolin->getValueRange(found);
    QVERIFY(!found);
}

void TestViolin::oneSampleHasItsPointRange()
{
    mViolin = mPlot->axisRect()
                  ->violin(std::vector<double> { 1.0 },
                           std::vector<std::vector<double>> { { 5.0 } },
                           { .width = 0.4 })
                  .get();
    QVERIFY(mViolin);
    QCOMPARE(mViolin->dataCount(), 1);
    bool found = false;
    QCOMPARE(mViolin->getKeyRange(found), QCPRange(0.8, 1.2));
    QVERIFY(found);
    QCOMPARE(mViolin->getValueRange(found), QCPRange(5, 5));
    QVERIFY(found);
    mPlot->replot();
}

void TestViolin::logAxisRangeStaysPositive()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(0.1, 100);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(0.1, 100);
    mViolin = mPlot->axisRect()
                  ->violin(std::vector<double> { 1.0 },
                           std::vector<std::vector<double>> { { 1.0, 2.0, 10.0 } })
                  .get();
    QVERIFY(mViolin);
    bool found = false;
    const QCPRange keys = mViolin->getKeyRange(found, QCP::sdPositive);
    QVERIFY(found);
    QVERIFY(keys.lower > 0.0);
    const QCPRange values = mViolin->getValueRange(found, QCP::sdPositive);
    QVERIFY(found);
    QVERIFY(values.lower > 0.0);
    mPlot->replot();
}

void TestViolin::legendHasARow()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    QCPLegend* legend = mPlot->legend.get();
    bool found = false;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPPlottableLegendItem*>(legend->item(i));
            item && item->plottable().get() == mViolin)
            found = true;
    QVERIFY(found);
}

void TestViolin::feedReplacesRows()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    const QCPViolinFeed feed = mViolin->feed();
    feed.setData(std::vector<double> { 0.0 }, std::vector<std::vector<double>> { { 1, 2, 3 } });
    QCOMPARE(mViolin->dataCount(), 2);
    QCoreApplication::processEvents();
    QCOMPARE(mViolin->dataCount(), 1);
    QCOMPARE(mViolin->at(0).median, 2.0);
}

void TestViolin::setDataAndAddDataReplaceAndAddRows()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    mViolin->addData(std::vector<double> { 2.0 }, std::vector<std::vector<double>> { { 20, 22 } });
    QCOMPARE(mViolin->dataCount(), 3);
    QCOMPARE(mViolin->at(2).key, 2.0);
    mViolin->setData(std::vector<double> { 0.5 }, std::vector<std::vector<double>> { { 4, 6 } });
    QCOMPARE(mViolin->dataCount(), 1);
    QCOMPARE(mViolin->at(0).key, 0.5);
    QCOMPARE(int(mViolin->densityAt(0).size()), QCPViolin::kDensityPoints);
    mViolin->removeDataBefore(1.0);
    QCOMPARE(mViolin->dataCount(), 0);
}

void TestViolin::aPanKeepsTheRecording()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    mPlot->replot();
    mPlot->replot();
    const int recorded = mViolin->mCore.recordingCount();
    mPlot->xAxis->setRange(-0.9, 2.1);
    mPlot->replot();
    QCOMPARE(mViolin->mCore.recordingCount(), recorded);
}

void TestViolin::mismatchedSamplesAreRefusedAndChangeNothing()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    const test_misuse::Scoped misuse;
    mViolin->setData(std::vector<double> { 0.0, 1.0 },
                     std::vector<std::vector<double>> { { 1, 2 } });
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mViolin->dataCount(), 2);
    QCOMPARE(mViolin->at(0).median, 3.0);
}

void TestViolin::mismatchedShortcutKeysAreRefused()
{
    const test_misuse::Scoped misuse;
    const int before = mPlot->plottableCount();
    const auto violin = mPlot->axisRect()->violin(
        std::vector<double> { 0.0, 1.0 }, std::vector<std::vector<double>> { { 1, 2 } });
    QVERIFY(!violin);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mPlot->plottableCount(), before);
}

void TestViolin::namesUseTheCategoryAxis()
{
    const auto violin = mPlot->axisRect()->violin(
        QStringList { QStringLiteral("alpha"), QStringLiteral("beta") },
        std::vector<std::vector<double>> { { 1.0, 2.0 }, { 3.0, 4.0 } });
    QVERIFY(violin);
    mViolin = violin.get();
    QCOMPARE(mPlot->xAxis->categories(),
             QStringList({ QStringLiteral("alpha"), QStringLiteral("beta") }));
    QCOMPARE(mViolin->at(1).key, 1.0);
}

void TestViolin::invalidOptionsAreRefused()
{
    const auto violin = violinSample(mPlot->axisRect());
    QVERIFY(violin);
    mViolin = violin.get();
    const test_misuse::Scoped misuse;
    mViolin->setWidth(-1.0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mViolin->width(), 0.8);
    mViolin->setBandwidth(0.0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(2));
    QVERIFY(!mViolin->bandwidth());
}

void TestViolin::anOutlierIsInsideTheViolin()
{
    const std::vector<double> samples { 1.0, 2.0, 3.0, 4.0, 5.0, 100.0 };
    mViolin = mPlot->axisRect()
                  ->violin(std::vector<double> { 0.0 }, std::vector<std::vector<double>> { samples })
                  .get();
    QVERIFY(mViolin);
    QCOMPARE(mViolin->at(0).minimum, 1.0);
    QCOMPARE(mViolin->at(0).maximum, 100.0);
    mViolin->setBandwidth(5.0);
    const std::vector<double> expected = directDensity(samples, 5.0);
    const std::vector<double> actual = mViolin->densityAt(0);
    QCOMPARE(actual.size(), expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i)
        QVERIFY(std::abs(actual[i] - expected[i]) < 0.02);
}

void TestViolin::addedRowsKeepTheOtherDensities()
{
    mViolin = violinSample(mPlot->axisRect()).get();
    QVERIFY(mViolin);
    const std::vector<double> first = mViolin->densityAt(0), second = mViolin->densityAt(1);
    mViolin->addData(std::vector<double> { 0.5 }, std::vector<std::vector<double>> { { 7, 8, 30 } });
    QCOMPARE(mViolin->dataCount(), 3);
    QCOMPARE(mViolin->densityAt(0), first);
    QCOMPARE(mViolin->densityAt(2), second);
    QVERIFY(!mViolin->densityAt(1).empty() && mViolin->densityAt(1) != first);
    // The samples are still there: another bandwidth changes all three.
    mViolin->setBandwidth(0.1);
    QVERIFY(mViolin->densityAt(0) != first);
    QVERIFY(mViolin->densityAt(2) != second);
}

void TestViolin::removedKeysTakeTheirSamplesAlong()
{
    mViolin = violinSample(mPlot->axisRect()).get();
    QVERIFY(mViolin);
    const std::vector<double> second = mViolin->densityAt(1);
    mViolin->removeData(0.0, 0.0);
    QCOMPARE(mViolin->dataCount(), 1);
    QCOMPARE(mViolin->densityAt(0), second);
    // The same five numbers as the violin that went, without its samples.
    mViolin->addData(QCPViolinData(0.0, 1.0, 2.0, 3.0, 4.0, 5.0));
    QCOMPARE(mViolin->dataCount(), 2);
    QVERIFY(mViolin->densityAt(0).empty());
    QCOMPARE(mViolin->densityAt(1), second);
}

void TestViolin::rowsWithAndWithoutSamplesShareAKey()
{
    mViolin = violinSample(mPlot->axisRect()).get();
    QVERIFY(mViolin);
    const std::vector<double> first = mViolin->densityAt(0);
    mViolin->addData(QCPViolinData(0.0, 6.0, 7.0, 8.0, 9.0, 10.0));
    QCOMPARE(mViolin->dataCount(), 3);
    for (qsizetype i = 0; i < 2; ++i)
        QCOMPARE(mViolin->densityAt(i), mViolin->at(i).minimum == 1.0 ? first : std::vector<double> { });
}

void TestViolin::aSlotMayDeleteTheViolinThatTakesData()
{
    const QPointer<QCPViolin> violin = violinSample(mPlot->axisRect()).get();
    connect(violin, &QCPPlottable::dataCommitted, this, [&] { delete violin.data(); });
    violin->setData(std::vector<double> { 0.0 }, std::vector<std::vector<double>> { { 1, 2, 3 } });
    QVERIFY(!violin);
}

void TestViolin::meanAndExtremaAreMarked()
{
    mViolin = mPlot->axisRect()
                  ->violin(std::vector<double> { 0.0 }, std::vector<std::vector<double>> { { 1, 2, 6 } },
                           { .median = false, .quartiles = false, .mean = true })
                  .get();
    QVERIFY(mViolin);
    const auto lines = [this]
    {
        mPlot->replot();
        int count = 0;
        for (const qcp::QCPDrawCommand& command : Internals::recordedList(mViolin->mCore).commands)
            count += std::holds_alternative<qcp::LineCmd>(command);
        return count;
    };
    QCOMPARE(lines(), 1);
    QSignalSpy changed(mViolin, &QCPViolin::extremaChanged);
    mViolin->setExtrema(true);
    QCOMPARE(lines(), 4);
    QCOMPARE(changed.count(), 1);
    mViolin->setMean(false);
    QCOMPARE(lines(), 3);
}
