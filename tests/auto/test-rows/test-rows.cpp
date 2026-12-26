#include "test-rows.h"
#include "../misuse-recorder.h"
#include <qcustomplot.h>

#include <algorithm>
#include <functional>
#include <limits>
#include <optional>
#include <random>
#include <vector>

namespace
{
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

//! A row type of a user: a span of values, sorted by time and drawn at its middle.
struct Pulse
{
    double time = 0, middle = 0, low = 0, high = 0;

    [[nodiscard]] double sortKey() const { return time; }
    [[nodiscard]] static Pulse fromSortKey(double key) { return { key, 0, 0, 0 }; }
    [[nodiscard]] static bool sortKeyIsMainKey() { return false; }
    [[nodiscard]] double mainKey() const { return middle; }
    [[nodiscard]] double mainValue() const { return low; }
    [[nodiscard]] QCPRange valueRange() const { return { low, high }; }
    bool operator==(const Pulse&) const = default;
};

class Pulses : public QCPPlottable1D<Pulse>
{
public:
    int drawn = 0;

    [[nodiscard]] QCPRange getKeyRange(bool& found, QCP::SignDomain domain) const override
    {
        return currentRows().keyRange(found, domain);
    }
    [[nodiscard]] QCPRange getValueRange(bool& found, QCP::SignDomain domain,
                                         const QCPRange& keys) const override
    {
        return currentRows().valueRange(found, domain, keys);
    }

protected:
    void draw(QCPDrawContext& context) const override
    {
        ++const_cast<Pulses*>(this)->drawn;
        const Rows rows = currentRows();
        for (const Pulse pulse : rows)
            context.rect(QCP::Data { pulse.middle, pulse.low },
                         QCP::Data { pulse.middle + 1, pulse.high }, mPen, mBrush);
    }
};
// A key and one array of values cannot fill the four numbers of a pulse.
static_assert(!std::is_constructible_v<QCPPlottable1D<Pulse>, std::vector<double>, std::vector<double>>);

//! The ranges as anybody would write them, over rows held in a vector.
template <class D>
std::optional<QCPRange> plainKeyRange(const std::vector<D>& rows, QCP::SignDomain domain)
{
    std::optional<QCPRange> range;
    for (const D& row : rows)
    {
        const double key = row.mainKey();
        if (std::isnan(row.mainValue()) || !std::isfinite(key) || (domain == QCP::sdPositive && key <= 0)
            || (domain == QCP::sdNegative && key >= 0))
            continue;
        range = range ? QCPRange(std::min(range->lower, key), std::max(range->upper, key))
                      : QCPRange(key, key);
    }
    return range;
}

template <class D>
std::vector<D> collected(const qcp::Rows<D>& rows)
{
    return { rows.begin(), rows.end() };
}

template <class D>
void compareSearches(const std::vector<D>& expected)
{
    const auto columnsOf = [&](std::size_t c)
    {
        std::vector<double> column;
        for (const D& row : expected)
            column.push_back(std::bit_cast<qcp::RowNumbers<D>>(row)[c]);
        return column;
    };
    std::vector<std::vector<double>> columns;
    for (int c = 0; c < qcp::valueColumnsOf<D>; ++c)
        columns.push_back(columnsOf(std::size_t(c) + 1));
    const qcp::Rows<D> rows(
        std::make_shared<QCPGrowableDataSource>(columnsOf(0), std::move(columns), true));
    QCOMPARE(rows.size(), qsizetype(expected.size()));

    for (double key = -12; key <= 12; key += 0.5)
    {
        const auto lower = std::ranges::lower_bound(expected, key, {}, &D::sortKey) - expected.begin();
        const auto upper = std::ranges::upper_bound(expected, key, {}, &D::sortKey) - expected.begin();
        const auto count = std::ssize(expected);
        QCOMPARE(rows.findBegin(key, false).index(), qsizetype(lower));
        QCOMPARE(rows.findEnd(key, false).index(), qsizetype(upper));
        QCOMPARE(rows.findBegin(key).index(), qsizetype(std::max<std::ptrdiff_t>(lower - 1, 0)));
        QCOMPARE(rows.findEnd(key).index(), qsizetype(std::min<std::ptrdiff_t>(upper + 1, count)));
    }
    for (const QCP::SignDomain domain : { QCP::sdBoth, QCP::sdNegative, QCP::sdPositive })
    {
        bool found = false;
        const QCPRange range = rows.keyRange(found, domain);
        const std::optional<QCPRange> plain = plainKeyRange(expected, domain);
        QCOMPARE(found, plain.has_value());
        if (plain)
            QCOMPARE(range, *plain);
    }
    for (const QCPRange& keys : { QCPRange(), QCPRange(-3, 4), QCPRange(100, 200) })
    {
        std::vector<double> lowers, uppers;
        for (const D& row : expected)
            if (keys == QCPRange() || keys.contains(row.mainKey()))
            {
                const QCPRange values = row.valueRange();
                if (std::isfinite(values.lower))
                    lowers.push_back(values.lower);
                if (std::isfinite(values.upper))
                    uppers.push_back(values.upper);
            }
        bool found = false;
        const QCPRange range = rows.valueRange(found, QCP::sdBoth, keys);
        QCOMPARE(found, !lowers.empty() && !uppers.empty());
        if (found)
        {
            QCOMPARE(range.lower, std::ranges::min(lowers));
            QCOMPARE(range.upper, std::ranges::max(uppers));
        }
    }
}
} // namespace

void TestRows::init()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    mPlot = new QCustomPlot;
    mPlot->resize(300, 200);
}

void TestRows::cleanup()
{
    delete mPlot;
    qcp::setMisuseHandler(nullptr);
}

void TestRows::rowsReadBackSortedAndWhole()
{
    Pulses pulses;
    const std::vector<Pulse> given { { 3, 1, 2, 4 }, { 1, 5, 6, 8 }, { 2, 9, 10, 12 } };
    pulses.setData(given);
    const std::vector<Pulse> sorted { given[1], given[2], given[0] };
    QCOMPARE(pulses.dataCount(), 3);
    QVERIFY(collected(pulses.rows()) == sorted);
    QVERIFY(pulses.at(1) == sorted[1]);
    QVERIFY(pulses.at(-4) == sorted.front()); // outside: the nearest one
    QVERIFY(pulses.at(40) == sorted.back());

    pulses.addData({ 1.5, 0, 0, 1 });
    pulses.addData(QVector<Pulse> { { 9, 0, 0, 1 }, { 0, 0, 0, 1 } });
    std::vector<double> times;
    for (const Pulse pulse : pulses.rows() | std::views::common)
        times.push_back(pulse.time);
    QCOMPARE(times, (std::vector<double> { 0, 1, 1.5, 2, 3, 9 }));
}

void TestRows::equalSortKeysStayInTheirOrder()
{
    // Enough rows that a sort that is not stable would mix them.
    std::vector<double> keys, values;
    for (int i = 0; i < 3000; ++i)
    {
        keys.push_back((i * 7) % 5);
        values.push_back(i);
    }
    QCPBars bars;
    bars.setData(keys, values);
    for (int i = 1; i < 3000; ++i)
    {
        const QCPBarsData before = bars.at(i - 1), after = bars.at(i);
        QVERIFY(before.key < after.key || (before.key == after.key && before.value < after.value));
    }
}

void TestRows::searchesAndRangesMatchAPlainScan_data()
{
    QTest::addColumn<int>("count");
    for (const int count : { 0, 1, 2, 7, 60 })
        QTest::addRow("%d rows", count) << count;
}

void TestRows::searchesAndRangesMatchAPlainScan()
{
    QFETCH(int, count);
    std::mt19937 random(count);
    const auto number = [&](bool mayBeMissing)
    {
        const auto drawn = random() % 24;
        if (mayBeMissing && drawn == 0)
            return kNaN;
        if (mayBeMissing && drawn == 1)
            return kInf;
        return double(random() % 21) - 10.0;
    };
    for (int round = 0; round < 40; ++round)
    {
        std::vector<QCPGraphData> points;
        std::vector<Pulse> pulses;
        for (int i = 0; i < count; ++i)
        {
            points.emplace_back(number(false), number(true));
            pulses.push_back({ number(false), number(true), number(true), number(true) });
        }
        std::ranges::stable_sort(points, {}, &QCPGraphData::key);
        std::ranges::stable_sort(pulses, {}, &Pulse::time);
        compareSearches(points);
        compareSearches(pulses);
        if (QTest::currentTestFailed())
            return;
    }
}

void TestRows::rowsStayAsTheyWereRead()
{
    QCPBars bars;
    bars.setData(QVector<double> { 1, 2, 3 }, QVector<double> { 4, 5, 6 });
    const auto rows = bars.rows();
    for (int i = 0; i < 1000; ++i)
        bars.addData(4 + i, 7);
    bars.removeDataBefore(3);
    QCOMPARE(rows.size(), 3);
    QCOMPARE(rows[0].key, 1.0);
    QCOMPARE(rows[2].value, 6.0);
    bars.setDataSource(nullptr);
    QCOMPARE(rows[1].value, 5.0);
}

void TestRows::anEmptyPlottableAnswersDefaults()
{
    QCPBars bars;
    QCOMPARE(bars.dataCount(), 0);
    QCOMPARE(bars.at(0).key, 0.0);
    QVERIFY(bars.rows().isEmpty());
    QCOMPARE(bars.findBegin(1), 0);
    QCOMPARE(bars.findEnd(1), 0);
    bars.removeDataBefore(3);
    bars.removeData(1, 2);
    QVERIFY(test_misuse::calls.empty());
}

void TestRows::removalsTakeTheirBounds()
{
    QCPCurve curve;
    const auto refill = [&]
    { curve.setData(QVector<double> { 0, 1, 2, 3 }, QVector<double> { 9, 8, 7, 6 }); };
    const auto times = [&]
    {
        std::vector<double> t;
        for (int i = 0; i < curve.dataCount(); ++i)
            t.push_back(curve.at(i).t);
        return t;
    };
    refill();
    curve.removeDataBefore(2);
    QCOMPARE(times(), (std::vector<double> { 2, 3 }));
    refill();
    curve.removeDataAfter(2);
    QCOMPARE(times(), (std::vector<double> { 0, 1, 2 }));
    refill();
    curve.removeData(1, 2);
    QCOMPARE(times(), (std::vector<double> { 0, 3 }));
    QVERIFY(test_misuse::calls.empty());
    curve.removeDataBefore(kNaN);
    curve.removeDataAfter(kNaN);
    curve.removeData(0, kNaN);
    QCOMPARE(test_misuse::calls.size(), size_t(3));
    QCOMPARE(times(), (std::vector<double> { 0, 3 }));
}

using Change = std::function<void(Pulses&)>;
Q_DECLARE_METATYPE(Change)

void TestRows::everyDataCallIsAnnouncedAndDrawn_data()
{
    QTest::addColumn<Change>("change");
    QTest::newRow("setData") << Change([](Pulses& p) { p.setData(QVector<Pulse> { { 1, 1, 1, 2 } }); });
    QTest::newRow("addData") << Change([](Pulses& p) { p.addData({ 1, 1, 1, 2 }); });
    QTest::newRow("addData, rows") << Change([](Pulses& p) { p.addData(QVector<Pulse> { { 1, 1, 1, 2 } }); });
    QTest::newRow("removeDataBefore") << Change([](Pulses& p) { p.removeDataBefore(2); });
    QTest::newRow("removeDataAfter") << Change([](Pulses& p) { p.removeDataAfter(2); });
    QTest::newRow("removeData") << Change([](Pulses& p) { p.removeData(1.5, 2.5); });
    QTest::newRow("setDataSource") << Change([](Pulses& p) { p.setDataSource(nullptr); });
}

void TestRows::everyDataCallIsAnnouncedAndDrawn()
{
    QFETCH(Change, change);
    auto* pulses = mPlot->add<Pulses>().get();
    pulses->setData(QVector<Pulse> { { 1, 0, 0, 1 }, { 2, 2, 0, 1 }, { 3, 4, 0, 1 } });
    mPlot->replot();
    mPlot->replot();
    const int drawn = pulses->drawn;
    QSignalSpy committed(pulses, &QCPPlottable::dataCommitted);
    change(*pulses);
    QCOMPARE(committed.count(), 1);
    mPlot->replot();
    QCOMPARE(pulses->drawn, drawn + 1);
}

void TestRows::aSortKeyThatIsNotFiniteChangesNothing()
{
    QCPBars bars;
    bars.setData(QVector<double> { 1, 2 }, QVector<double> { 3, 4 });
    QSignalSpy committed(&bars, &QCPPlottable::dataCommitted);
    std::size_t reports = 0;
    const auto refuses = [&](const std::function<void()>& call)
    {
        call();
        return test_misuse::calls.size() == ++reports && bars.dataCount() == 2 && bars.at(0).key == 1.0;
    };
    QVERIFY(refuses([&] { bars.setData(QVector<double> { kNaN, 2 }, QVector<double> { 3, 4 }); }));
    QVERIFY(refuses([&] { bars.addData(kInf, 1); }));
    QVERIFY(refuses([&] { bars.addData(QVector<double> { 3, kNaN }, QVector<double> { 3, 4 }); }));
    QVERIFY(refuses([&] { bars.setData(QVector<double> { 1 }, QVector<double> { 3, 4 }); }));
    QCOMPARE(committed.count(), 0);
    bars.addData(3, kNaN); // a value may be missing
    QCOMPARE(bars.dataCount(), 3);
    QCOMPARE(test_misuse::calls.size(), reports);
}

void TestRows::rowsOfSomebodyElseCannotBeEdited()
{
    auto source = std::make_shared<QCPGrowableDataSource>(
        std::vector<double> { 1, 2 }, std::vector<std::vector<double>> { { 3, 4 } });
    QCPBars bars;
    bars.setDataSource(source);
    bars.addData(5, 6);
    bars.addData(QVector<double> { 5 }, QVector<double> { 6 });
    bars.removeDataBefore(2);
    bars.removeDataAfter(1);
    bars.removeData(0, 3);
    QCOMPARE(test_misuse::calls.size(), size_t(5));
    QCOMPARE(source->size(), 2);

    QVERIFY(source->append(3, std::vector<double> { 5 })); // its owner may
    QCOMPARE(bars.dataCount(), 3);
    bars.setDataSource(nullptr); // and the bars get rows of their own again
    bars.addData(5, 6);
    QCOMPARE(bars.dataCount(), 1);
    QCOMPARE(source->size(), 3);
    QCOMPARE(test_misuse::calls.size(), size_t(5));
}

void TestRows::aSourceOfAnotherShapeIsRefused()
{
    QCPFinancial candles;
    candles.addData(QCPFinancialData { .key = 1, .open = 2, .high = 4, .low = 1, .close = 3 });
    candles.setDataSource(std::make_shared<QCPGrowableDataSource>(
        std::vector<double> { 1, 2 }, std::vector<std::vector<double>> { { 3, 4 } }));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(candles.dataCount(), 1);
    QCOMPARE(candles.at(0).close, 3.0);
}

template <class Plottable, class... Arguments>
concept Views = requires(Plottable& plottable, Arguments&&... arguments) {
    plottable.viewData(std::forward<Arguments>(arguments)...);
};
using Doubles = std::vector<double>;
static_assert(Views<QCPCurve, Doubles&, QVector<float>&, const QVector<float>&, qcp::Keeper>);
static_assert(Views<QCPBars, std::span<const int>, std::span<double>, decltype(qcp::unowned)>);
static_assert(!Views<QCPCurve, Doubles&, Doubles&, qcp::Keeper>, "a column is missing");
static_assert(!Views<QCPBars, Doubles&, Doubles&>, "nobody keeps the arrays");
static_assert(!Views<QCPBars, Doubles, Doubles&, qcp::Keeper>, "a temporary array dies with the call");

struct WithAFloat
{
    double key = 0;
    float value = 0, weight = 0;
    [[nodiscard]] double sortKey() const { return key; }
    [[nodiscard]] static WithAFloat fromSortKey(double key) { return { key, 0, 0 }; }
    [[nodiscard]] static bool sortKeyIsMainKey() { return true; }
    [[nodiscard]] double mainKey() const { return key; }
    [[nodiscard]] double mainValue() const { return value; }
    [[nodiscard]] QCPRange valueRange() const { return { value, value }; }
};
static_assert(qcp::RowOfNumbers<Pulse> && !qcp::RowOfNumbers<WithAFloat>);

void TestRows::viewedArraysAreReadInPlace()
{
    auto t = std::make_shared<std::vector<double>>(std::vector<double> { 0, 1, 2 });
    auto xy = std::make_shared<std::vector<float>>(std::vector<float> { 1, 2, 3, 10, 20, 30 });
    const std::weak_ptr<std::vector<float>> watched = xy;
    QCPCurve curve;
    const std::span<const float> numbers(*xy);
    curve.viewData(*t, numbers.first(3), numbers.subspan(3), qcp::keep(t, xy));
    QCOMPARE(curve.dataCount(), 3);
    QCOMPARE(curve.at(2).key, 3.0);
    QCOMPARE(curve.rows()[1].value, 20.0);
    (*xy)[4] = 25;
    QCOMPARE(curve.at(1).value, 25.0);
    xy.reset();
    t.reset();
    QVERIFY(!watched.expired());
    curve.setDataSource(nullptr);
    QVERIFY(watched.expired());

    const std::vector<double> two { 1, 2 }, three { 1, 2, 3 };
    curve.viewData(two, two, three, qcp::unowned);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(curve.dataCount(), 0);
}

void TestRows::outliersBelongToTheirBox()
{
    auto* boxes = mPlot->add<QCPStatisticalBox>().get();
    boxes->addData(QCPStatisticalBoxData { .key = 3, .minimum = 1, .lowerQuartile = 2, .median = 3, .upperQuartile = 4, .maximum = 5 }, { 9.1, 0.2 });
    boxes->addData(QCPStatisticalBoxData { .key = 1, .minimum = 1, .lowerQuartile = 2, .median = 3, .upperQuartile = 4, .maximum = 5 });
    QCOMPARE(boxes->outliers(3), (QVector<double> { 9.1, 0.2 }));
    QVERIFY(boxes->outliers(1).isEmpty());
    bool found = false;
    QCOMPARE(boxes->getValueRange(found), QCPRange(0.2, 9.1));
    QCOMPARE(boxes->getValueRange(found, QCP::sdBoth, QCPRange(0, 2)), QCPRange(1, 5));

    QSignalSpy committed(boxes, &QCPPlottable::dataCommitted);
    boxes->setOutliers(std::vector<double> { 1, 3, 1 }, std::vector<double> { 7, 8, -1 });
    QCOMPARE(committed.count(), 1);
    QCOMPARE(boxes->outliers(1), (QVector<double> { 7, -1 }));
    QCOMPARE(boxes->outliers(3), (QVector<double> { 8 }));
    boxes->setOutliers(QVector<double> { 1 }, QVector<double> { 7, 8 });
    boxes->setOutliers(QVector<double> { kNaN }, QVector<double> { 7 });
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QCOMPARE(boxes->outliers(3), (QVector<double> { 8 }));
}

void TestRows::theValueRangeOfABoxHoldsItsOutliers()
{
    QCPStatisticalBox boxes;
    boxes.addData(QCPStatisticalBoxData { .key = 1, .minimum = 2, .lowerQuartile = 3, .median = 4, .upperQuartile = 5, .maximum = 6 }, { 9, -1 });
    boxes.addData(QCPStatisticalBoxData { .key = 2, .minimum = 2, .lowerQuartile = 3, .median = 4, .upperQuartile = 5, .maximum = 6 });
    QCOMPARE(boxes.dataValueRange(0), QCPRange(-1, 9));
    QCOMPARE(boxes.dataValueRange(1), QCPRange(2, 6));
    QCOMPARE(boxes.dataValueRange(2), QCPRange(0, 0));
}

void TestRows::outliersGoWithTheirBox()
{
    QCPStatisticalBox boxes;
    const auto refill = [&]
    {
        boxes.setData(QVector<QCPStatisticalBoxData> { { 1, 1, 2, 3, 4, 5 }, { 2, 1, 2, 3, 4, 5 },
                                                       { 3, 1, 2, 3, 4, 5 } });
        boxes.setOutliers(QVector<double> { 1, 2, 3 }, QVector<double> { 10, 20, 30 });
    };
    refill();
    boxes.removeDataBefore(2);
    QVERIFY(boxes.outliers(1).isEmpty());
    QCOMPARE(boxes.outliers(2), QVector<double> { 20 });
    boxes.removeDataAfter(2);
    QVERIFY(boxes.outliers(3).isEmpty());
    QCOMPARE(boxes.outliers(2), QVector<double> { 20 });
    refill();
    boxes.removeData(1.5, 2.5);
    QCOMPARE(boxes.outliers(1) + boxes.outliers(2) + boxes.outliers(3), (QVector<double> { 10, 30 }));
    boxes.setData(QVector<QCPStatisticalBoxData> { { 1, 1, 2, 3, 4, 5 } });
    QVERIFY(boxes.outliers(1).isEmpty());

    boxes.setDataSource(std::make_shared<QCPGrowableDataSource>()); // no columns: refused
    test_misuse::calls.clear();
    boxes.setDataSource(std::make_shared<QCPGrowableDataSource>(
        std::vector<double> { 1 }, std::vector<std::vector<double>> { { 1 }, { 2 }, { 3 }, { 4 }, { 5 } }));
    boxes.addData(QCPStatisticalBoxData { .key = 2, .minimum = 1, .lowerQuartile = 2, .median = 3, .upperQuartile = 4, .maximum = 5 }, { 9 }); // a view: the box is refused, and so are its outliers
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY(boxes.outliers(2).isEmpty());
}

void TestRows::anOutlierWithoutABoxIsNotShown()
{
    auto* boxes = mPlot->add<QCPStatisticalBox>().get();
    boxes->addData(QCPStatisticalBoxData { .key = 1, .minimum = 1, .lowerQuartile = 2, .median = 3, .upperQuartile = 4, .maximum = 5 });
    boxes->setOutliers(QVector<double> { 1, 2 }, QVector<double> { 6, 100 });
    bool found = false;
    QCOMPARE(boxes->getValueRange(found), QCPRange(1, 6));
    boxes->addData(QCPStatisticalBoxData { .key = 2, .minimum = 1, .lowerQuartile = 2, .median = 3, .upperQuartile = 4, .maximum = 5 }); // its box came
    QCOMPARE(boxes->getValueRange(found), QCPRange(1, 100));
}
