#include "test-row-summary.h"
#include "../plain-row-summary.h"
#include "datasource/growable-datasource.h"
#include "datasource/resampled-datasource.h"
#include "datasource/row-major-datasource.h"
#include "datasource/row-summary.h"
#include "datasource/slot-array.h"
#include "datasource/soa-datasource.h"
#include "plottables/plottable-l1-cache.h"
#include <algorithm>
#include <any>
#include <atomic>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <numeric>
#include <random>
#include <set>
#include <span>
#include <vector>

using namespace plain_summary;
using qcp::algo::SlotArray;

namespace
{
using SoA = QCPSoADataSource<Doubles, Doubles>;

// Noise around a slow wave: no two rows share an extreme, so a lost or misplaced one shows.
std::vector<Doubles> noisyColumns(qsizetype rows, int columns)
{
    std::mt19937_64 random(7);
    std::uniform_real_distribution<double> noise(-1.0, 1.0);
    std::vector<Doubles> values(static_cast<std::size_t>(columns),
                                Doubles(static_cast<std::size_t>(rows)));
    for (int c = 0; c < columns; ++c)
        for (qsizetype i = 0; i < rows; ++i)
            values[std::size_t(c)][std::size_t(i)]
                = 5.0 * (c + 1) * std::sin(double(i) * 1e-5) + noise(random);
    return values;
}

Rows evenRows(qsizetype rows, int columns, double first = 0.0, double step = 1.0)
{
    Rows data { Doubles(std::size_t(rows)), noisyColumns(rows, columns) };
    for (qsizetype i = 0; i < rows; ++i)
        data.keys[std::size_t(i)] = first + step * double(i);
    return data;
}

// Counts the reads, and offers no raw array.
class CountingSource final : public QCPDataSource
{
public:
    explicit CountingSource(Rows rows) : mRows(std::move(rows)) { }

    [[nodiscard]] int columnCount() const override { return int(mRows.columns.size()); }
    [[nodiscard]] qsizetype size() const override { return mRows.size(); }
    [[nodiscard]] double keyAt(qsizetype i) const override
    {
        ++reads;
        return at(mRows.keys, i);
    }
    [[nodiscard]] double valueAt(int column, qsizetype i) const override
    {
        ++reads;
        ++valueReads;
        return at(mRows.columns[std::size_t(column)], i);
    }
    [[nodiscard]] QCPRange keyRange(bool& found, QCP::SignDomain) const override
    {
        found = size() > 0;
        return { mRows.keys.front(), mRows.keys.back() };
    }
    [[nodiscard]] QCPRange valueRange(int, bool& found, QCP::SignDomain,
                                      const QCPRange&) const override
    {
        found = false;
        return { };
    }
    [[nodiscard]] qsizetype findBegin(double key, bool) const override
    {
        return firstRow([&](double k) { return k >= key; });
    }
    [[nodiscard]] qsizetype findEnd(double key, bool) const override
    {
        return firstRow([&](double k) { return k > key; });
    }

    mutable std::atomic<qsizetype> reads = 0;
    mutable std::atomic<qsizetype> valueReads = 0;
    mutable std::atomic<qsizetype> readsPastTheEnd = 0;

private:
    [[nodiscard]] double at(const Doubles& numbers, qsizetype i) const
    {
        if (i < qsizetype(numbers.size()))
            return numbers[std::size_t(i)];
        ++readsPastTheEnd;
        return kNaN;
    }
    template <typename Matches>
    [[nodiscard]] qsizetype firstRow(const Matches& matches) const
    {
        qsizetype low = 0, high = size();
        while (low < high)
        {
            const qsizetype middle = low + (high - low) / 2;
            if (matches(keyAt(middle)))
                high = middle;
            else
                low = middle + 1;
        }
        return low;
    }

    Rows mRows;
};

RowSummary summaryOf(const QCPDataSource& source, const QCPScale& keyScale = QCPScale(),
                     bool withRowNumbers = false)
{
    ViewportParams vp;
    vp.keyScale = keyScale;
    std::any cache;
    qcp::algo::buildL1Cache(source, vp, cache, withRowNumbers);
    const auto* summary = std::any_cast<RowSummary>(&cache);
    return summary ? *summary : RowSummary();
}

using Change = std::function<void(Rows&)>;

void setColumns(Rows& rows, qsizetype first, qsizetype count, double value)
{
    for (Doubles& column : rows.columns)
        std::fill_n(column.begin() + first, count, value);
}

// What real data has: NaN values in one column, runs of NaN rows, equal values, equal keys, holes.
void roughen(Rows& rows)
{
    const qsizetype n = rows.size();
    for (qsizetype i = 0; i < n; i += 37)
        rows.columns[0][std::size_t(i)] = kNaN;
    setColumns(rows, n / 3, 1000, kNaN);
    setColumns(rows, n / 7, 100, 3.0);
    for (qsizetype i = n / 2; i < n / 2 + 100; ++i)
        rows.keys[std::size_t(i)] = rows.keys[std::size_t(n / 2)];
    // At the first row of a slot, at the last one, and inside one.
    for (const qsizetype at : { n / 4 / 8 * 8, n / 5 / 8 * 8 + 7, n / 6 / 8 * 8 + 3 })
        for (qsizetype i = at; i < n; ++i)
            rows.keys[std::size_t(i)] += 500.0;
}

void breakKeys(Rows& rows)
{
    const auto n = rows.size();
    const auto nan = [&](qsizetype first, qsizetype count)
    { std::fill_n(rows.keys.begin() + first, count, kNaN); };
    nan(0, 3);
    nan(n / 2 / 128 * 128, 1); // the first row of a slot
    nan(n / 3 / 128 * 128 - 1, 1); // the last row of one
    nan(n / 4 / 128 * 128, 256); // slots of NaN keys only
    nan(n / 7 / 128 * 128 + 8, 8); // one such slot, the second of a pair that merges
    nan(n / 7 / 128 * 128 + 32, 8); // and one, the first of its pair
    rows.keys[std::size_t(n / 5)] = -kInf;
    rows.keys[std::size_t(n / 6)] = kInf;
    nan(n - 2, 2);
}

Rows window(const Rows& pool, qsizetype begin, qsizetype end)
{
    const auto part = [&](const Doubles& numbers)
    { return Doubles(numbers.begin() + begin, numbers.begin() + end); };
    Rows rows { part(pool.keys), { } };
    for (const Doubles& column : pool.columns)
        rows.columns.push_back(part(column));
    return rows;
}

// Steps of every width, so that the gap ratios differ from row to row.
void jitter(Rows& rows)
{
    std::mt19937_64 random(11);
    std::uniform_real_distribution<double> step(0.01, 1.0);
    double key = rows.keys.front();
    for (double& k : rows.keys)
        k = key += step(random);
}

// The rows of a stream that a summary covers: a window on a pool of rows made in advance.
struct Window
{
    const Rows& pool;
    qsizetype begin = 0, end = 0;

    [[nodiscard]] Rows rows() const { return window(pool, begin, end); }
};

// Moves the window, brings the summary up to date and says how it differs from a plain loop.
QString edit(Window& shown, RowSummary& summary, qsizetype removedFront, qsizetype added)
{
    shown.end += added;
    shown.begin += removedFront;
    const Rows now = shown.rows();
    qcp::algo::updateSummary(summary, SoA(now.keys, now.columns), removedFront, added);
    return staleness(summary, now, shown.begin, summary.gapSpace);
}

// The summary as the graph gets it from a job: moved out of the pipeline's cache, never copied.
std::shared_ptr<RowSummary> summaryOfAJob(const QCPDataSource& source, bool withRowNumbers)
{
    std::any cache;
    qcp::algo::buildL1Cache(source, ViewportParams(), cache, withRowNumbers);
    return qcp::takeSummary(cache);
}

// Where the entry of \a slot is in every array of \a summary; null for an array without entries.
std::vector<const void*> addressesOf(const RowSummary& summary, qsizetype slot = 0)
{
    std::vector<const void*> addresses;
    const auto add = [&](const auto& entries)
    { addresses.push_back(entries.empty() ? nullptr : entries.data() + slot); };
    add(summary.firstKeys);
    add(summary.lastKeys);
    add(summary.gapRatios);
    for (const RowSummary::Column& column : summary.columns)
    {
        add(column.minima);
        add(column.maxima);
        add(column.minRows);
        add(column.maxRows);
    }
    return addresses;
}

struct Edit
{
    qsizetype removedFront, added;
    qsizetype slotsAfter;
};
using Edits = std::vector<Edit>;

RowSummary emptySummary(bool withRowNumbers, const QCPScale& gapSpace = QCPScale())
{
    RowSummary summary;
    summary.hasRowNumbers = withRowNumbers;
    summary.gapSpace = gapSpace;
    return summary;
}
} // namespace

void TestRowSummary::slotSizeFollowsTheRowCount_data()
{
    QTest::addColumn<qsizetype>("firstRow");
    QTest::addColumn<qsizetype>("rows");
    QTest::addColumn<qsizetype>("slotSize");
    QTest::newRow("a few") << qsizetype(0) << qsizetype(10) << qsizetype(8);
    QTest::newRow("100 000") << qsizetype(0) << qsizetype(100'000) << qsizetype(8);
    QTest::newRow("1 000 000") << qsizetype(0) << qsizetype(1'000'000) << qsizetype(8);
    QTest::newRow("1 600 000") << qsizetype(0) << qsizetype(1'600'000) << qsizetype(8);
    QTest::newRow("1 600 000, across 200 001 slots")
        << qsizetype(1) << qsizetype(1'600'000) << qsizetype(16);
    QTest::newRow("1 600 001") << qsizetype(0) << qsizetype(1'600'001) << qsizetype(16);
    QTest::newRow("10 000 000") << qsizetype(0) << qsizetype(10'000'000) << qsizetype(64);
}

void TestRowSummary::slotSizeFollowsTheRowCount()
{
    QFETCH(qsizetype, firstRow);
    QFETCH(qsizetype, rows);
    QFETCH(qsizetype, slotSize);
    QCOMPARE(qcp::algo::slotSizeFor(firstRow, rows), slotSize);
}

void TestRowSummary::summaryMatchesAPlainLoop_data()
{
    QTest::addColumn<qsizetype>("rows");
    QTest::addColumn<int>("columns");
    QTest::addColumn<bool>("withRowNumbers");
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<Change>("change");
    QTest::addColumn<int>("removedFront");
    const std::pair<const char*, Change> kinds[]
        = { { "plain", [](Rows&) { } }, { "rough", roughen }, { "non-finite keys", breakKeys } };
    for (const qsizetype rows : { 100'000, 100'001, 1'200'000 })
        for (const int columns : { 1, 3 })
            for (const bool symlog : { false, true })
                for (const auto& [name, change] : kinds)
                {
                    const QCPScale scale = symlog ? QCPScale::symlog(50.0) : QCPScale();
                    QTest::addRow("%lld rows, %d columns, %s, %s", static_cast<long long>(rows),
                                  columns, symlog ? "symlog" : "key units", name)
                        << rows << columns << (columns == 3) << scale << change << 0;
                }
    QTest::newRow("one column, row numbers")
        << qsizetype(100'000) << 1 << true << QCPScale() << Change(roughen) << 0;
    QTest::newRow("three columns, no row numbers")
        << qsizetype(1'200'000) << 3 << false << QCPScale() << Change(roughen) << 0;
    QTest::newRow("slots of 16 rows")
        << qsizetype(1'600'001) << 1 << true << QCPScale() << Change(roughen) << 0;
    QTest::newRow("rows removed at the front")
        << qsizetype(100'000) << 3 << true << QCPScale() << Change([](Rows&) { }) << 1'005;
    QTest::newRow("many rows removed at the front")
        << qsizetype(1'200'000) << 1 << true << QCPScale() << Change([](Rows&) { }) << 1'005;
}

void TestRowSummary::summaryMatchesAPlainLoop()
{
    QFETCH(qsizetype, rows);
    QFETCH(int, columns);
    QFETCH(bool, withRowNumbers);
    QFETCH(QCPScale, scale);
    QFETCH(Change, change);
    QFETCH(int, removedFront);
    Rows data = evenRows(rows + removedFront, columns, -1000.0, 0.01);
    change(data);

    std::vector<std::unique_ptr<QCPDataSource>> sources;
    if (removedFront > 0)
    {
        auto growable = std::make_unique<QCPGrowableDataSource>(
            Doubles(data.keys), std::vector<Doubles>(data.columns), true);
        QVERIFY(growable->removeBefore(data.keys[std::size_t(removedFront)]));
        sources.push_back(std::move(growable));
        data.keys.erase(data.keys.begin(), data.keys.begin() + removedFront);
        for (Doubles& column : data.columns)
            column.erase(column.begin(), column.begin() + removedFront);
    }
    else
    {
        sources.push_back(std::make_unique<SoA>(data.keys, data.columns));
        sources.push_back(std::make_unique<CountingSource>(data));
    }

    for (const auto& source : sources)
    {
        const RowSummary summary = summaryOf(*source, scale, withRowNumbers);
        QCOMPARE(summary.rowCount, rows);
        QCOMPARE(summary.firstRow, qsizetype(removedFront));
        QCOMPARE(summary.slotSize, rows > 1'600'000 ? 16 : 8);
        QCOMPARE(summary.hasRowNumbers, withRowNumbers);
        QCOMPARE(summary.columns.size(), std::size_t(columns));
        QCOMPARE(summary.columns[0].minRows.empty(), !withRowNumbers);
        QVERIFY(summary.gapSpace == scale);
        const auto want = plainSlots(data, removedFront, summary.slotSize, scale);
        const QString found = difference(summary, want);
        QVERIFY2(found.isEmpty(), qPrintable(found));
    }
}

void TestRowSummary::floatRowsGiveTheSummaryOfDoubleOnes()
{
    // Speasy hands over row-major float32 arrays. Enough rows for several threads.
    constexpr int rows = 1'200'000, columns = 3;
    Rows data = evenRows(rows, columns);
    roughen(data);
    std::vector<float> rowMajor(std::size_t(rows) * columns);
    for (int i = 0; i < rows; ++i)
        for (int c = 0; c < columns; ++c)
        {
            const float value = float(data.columns[std::size_t(c)][std::size_t(i)]);
            rowMajor[std::size_t(i) * columns + std::size_t(c)] = value;
            data.columns[std::size_t(c)][std::size_t(i)] = value;
        }
    const QCPRowMajorDataSource<double, float> source(
        std::span<const double>(data.keys), rowMajor.data(), rows, columns, columns, qcp::unowned);
    const RowSummary summary = summaryOf(source, QCPScale(), true);
    const QString found = difference(summary, plainSlots(data, 0, summary.slotSize, QCPScale()));
    QVERIFY2(found.isEmpty(), qPrintable(found));
}

namespace
{
constexpr qsizetype kViewRows = 1'000'000;
constexpr int kPixels = 500;

struct AxisCase
{
    QCPScale scale;
    double sign = 1.0; // of the keys a log axis shows

    // Rising with the key; NaN for a key the axis cannot show.
    [[nodiscard]] double position(double key) const
    {
        if (!scale.isLog())
            return scale.toScale(key);
        return sign * key > 0 ? sign * std::log10(sign * key) : kNaN;
    }
    [[nodiscard]] double keyAt(double position) const
    {
        return scale.isLog() ? sign * std::pow(10.0, sign * position) : scale.fromScale(position);
    }
};

struct ViewCase
{
    AxisCase axis;
    std::function<const Rows&()> rows; // made once: a million rows take a while
    enum class Part { Full, Tenth, LastRows } part = Part::Full;
};

Rows withNoise(Doubles keys)
{
    Rows rows { std::move(keys), noisyColumns(kViewRows, 2) };
    // A hole in one column: its rows still count for the other one.
    std::fill_n(rows.columns[1].begin() + kViewRows / 3, 20'000, kNaN);
    return rows;
}

Rows makeLogSpacedRows()
{
    Doubles keys(static_cast<std::size_t>(kViewRows));
    for (qsizetype i = 0; i < kViewRows; ++i)
        keys[std::size_t(i)] = std::pow(10.0, 6.0 * double(i) / double(kViewRows - 1));
    return withNoise(std::move(keys));
}

Rows makeNegativeLogSpacedRows()
{
    Rows rows = makeLogSpacedRows();
    std::ranges::reverse(rows.keys);
    for (double& key : rows.keys)
        key = -key;
    return rows;
}

// A thousand rows in one key unit, then nothing for 99.
Rows makeBurstRows()
{
    Doubles keys(static_cast<std::size_t>(kViewRows));
    for (qsizetype i = 0; i < kViewRows; ++i)
        keys[std::size_t(i)] = 1.0 + 100.0 * double(i / 1000) + 0.001 * double(i % 1000);
    return withNoise(std::move(keys));
}

Rows makeEvenRows()
{
    Doubles keys(static_cast<std::size_t>(kViewRows));
    std::iota(keys.begin(), keys.end(), 0.0);
    return withNoise(std::move(keys));
}

template <Rows (*make)()>
const Rows& once()
{
    static const Rows rows = make();
    return rows;
}

QCPRange viewOf(const ViewCase& view, const Doubles& keys)
{
    if (view.part == ViewCase::Part::LastRows)
        return { keys[std::size_t(kViewRows - 5'000)], keys.back() };
    const auto first = std::ranges::find_if(
        keys, [&](double key) { return std::isfinite(view.axis.position(key)); });
    if (view.part == ViewCase::Part::Full)
        return { *first, keys.back() };
    const double from = view.axis.position(*first);
    const double span = view.axis.position(keys.back()) - from;
    return { view.axis.keyAt(from + 0.6 * span), view.axis.keyAt(from + 0.7 * span) };
}

void addViewCases()
{
    QTest::addColumn<ViewCase>("view");
    const AxisCase linear { QCPScale() };
    const AxisCase log { QCPScale::log() };
    const AxisCase negativeLog { QCPScale::log(), -1.0 };
    const AxisCase symlog { QCPScale::symlog(10.0) };
    const auto add = [](const char* spacing, const std::function<const Rows&()>& rows,
                        std::initializer_list<std::pair<const char*, AxisCase>> axes)
    {
        for (const auto& [axisName, axis] : axes)
            for (const auto& [partName, part] : { std::pair("full view", ViewCase::Part::Full),
                                                  std::pair("a tenth", ViewCase::Part::Tenth),
                                                  std::pair("last rows", ViewCase::Part::LastRows) })
                QTest::addRow("%s, %s, %s", spacing, axisName, partName)
                    << ViewCase { axis, rows, part };
    };
    add("even", once<makeEvenRows>, { { "linear", linear }, { "log", log }, { "symlog", symlog } });
    add("log-spaced", once<makeLogSpacedRows>, { { "linear", linear }, { "log", log }, { "symlog", symlog } });
    add("bursts", once<makeBurstRows>, { { "linear", linear }, { "log", log }, { "symlog", symlog } });
    add("negative log-spaced", once<makeNegativeLogSpacedRows>,
        { { "linear", linear }, { "negative log", negativeLog }, { "symlog", symlog } });
}

ViewportParams viewport(const ViewCase& view, const Doubles& keys)
{
    ViewportParams vp;
    vp.keyRange = viewOf(view, keys);
    vp.plotWidthPx = kPixels;
    vp.keyScale = view.axis.scale;
    return vp;
}

struct ShownPoint
{
    double pixel;
    double value;
    qsizetype row;
};
} // namespace

void TestRowSummary::viewMatchesAPlainLoop_data()
{
    addViewCases();
}

void TestRowSummary::viewMatchesAPlainLoop()
{
    QFETCH(ViewCase, view);
    const Rows& rows = view.rows();
    const ViewportParams vp = viewport(view, rows.keys);
    const SoA source(rows.keys, rows.columns);
    const auto shown = qcp::algo::resampleL2Multi(summaryOf(source, view.axis.scale, true), vp, source);
    QVERIFY2(shown, "drawn raw");
    QVERIFY(shown->size() > 0);
    QVERIFY(shown->size() <= 2 * (4 * kPixels + 2));

    const double from = view.axis.position(vp.keyRange.lower);
    const double pixelWidth = (view.axis.position(vp.keyRange.upper) - from) / kPixels;
    const auto pixelOf = [&](double key) { return (view.axis.position(key) - from) / pixelWidth; };

    for (int c = 0; c < 2; ++c)
    {
        const Doubles& values = rows.columns[std::size_t(c)];
        std::vector<qsizetype> rowsShown;
        const auto line = shown->linesInData(c, 0, shown->size(), 0, &rowsShown);
        QCOMPARE(line.size(), rowsShown.size());

        // Every value shown is the one of a row less than a pixel away.
        std::vector<ShownPoint> points;
        for (std::size_t p = 0; p < line.size(); ++p)
        {
            if (rowsShown[p] < 0)
                continue;
            const auto row = std::size_t(rowsShown[p]);
            QVERIFY(line[p].y() == values[row]);
            const double pixel = pixelOf(line[p].x());
            QVERIFY2(std::abs(pixel - pixelOf(rows.keys[row])) <= 1.0,
                     qPrintable(QString("row %1 is drawn at pixel %2").arg(row).arg(pixel)));
            if (pixel >= -1e-6 && pixel <= kPixels + 1e-6)
                points.push_back({ pixel, line[p].y(), rowsShown[p] });
        }

        // The extremes of each of the four bins per pixel are in the picture, within a pixel.
        constexpr int bins = 4 * kPixels;
        Doubles lowest(bins, kInf), highest(bins, -kInf), shownLow(bins, kInf), shownHigh(bins, -kInf);
        const auto fold = [&](double pixel, double value, Doubles& low, Doubles& high)
        {
            const auto bin = std::size_t(std::clamp(int(pixel * 4), 0, bins - 1));
            low[bin] = std::min(low[bin], value);
            high[bin] = std::max(high[bin], value);
        };
        for (qsizetype i = 0; i < kViewRows; ++i)
            if (vp.keyRange.contains(rows.keys[std::size_t(i)]) && !std::isnan(values[std::size_t(i)]))
                fold(pixelOf(rows.keys[std::size_t(i)]), values[std::size_t(i)], lowest, highest);
        for (const ShownPoint& point : points)
            fold(point.pixel, point.value, shownLow, shownHigh);
        for (int b = 0; b < bins; ++b)
        {
            const auto first = std::max(b - 4, 0), last = std::min(b + 5, bins);
            const auto low = *std::min_element(shownLow.begin() + first, shownLow.begin() + last);
            const auto high = *std::max_element(shownHigh.begin() + first, shownHigh.begin() + last);
            QVERIFY2(low <= lowest[std::size_t(b)] && high >= highest[std::size_t(b)],
                     qPrintable(QString("column %1, bin %2: %3..%4 in the data, %5..%6 near it")
                                    .arg(c).arg(b).arg(lowest[std::size_t(b)])
                                    .arg(highest[std::size_t(b)]).arg(low).arg(high)));
        }
    }

    // A bin that no whole slot can reach has exactly the extremes of its own rows.
    const auto positionInBins = [&](qsizetype row) { return 4 * pixelOf(rows.keys[std::size_t(row)]); };
    constexpr int bins = 4 * kPixels;
    std::vector<char> exact(bins, 1);
    const RowSummary summary = summaryOf(source, view.axis.scale, true);
    for (qsizetype slot = 0; slot < summary.slotCount(); ++slot)
    {
        const auto [begin, end] = summary.rowsOf(slot);
        const double first = positionInBins(begin), last = positionInBins(end - 1);
        if (last - first <= 4 * (1 + 1e-6) && last >= 0 && first <= bins)
            for (int b = std::max(int(first) - 1, 0); b <= std::min(int(last) + 1, bins - 1); ++b)
                exact[std::size_t(b)] = 0;
    }
    for (int c = 0; c < 2; ++c)
    {
        Doubles lowest(bins, kInf), highest(bins, -kInf), shownLow(bins, kInf), shownHigh(bins, -kInf);
        const auto fold = [&](double position, double value, Doubles& low, Doubles& high)
        {
            const auto bin = std::size_t(std::clamp(int(position), 0, bins - 1));
            if (std::abs(position - std::round(position)) < 1e-6)
                exact[bin] = exact[std::size_t(std::max(int(bin) - 1, 0))] = 0; // on an edge: either one
            low[bin] = std::fmin(low[bin], value);
            high[bin] = std::fmax(high[bin], value);
        };
        for (qsizetype i = 0; i < kViewRows; ++i)
            if (vp.keyRange.contains(rows.keys[std::size_t(i)]))
                fold(positionInBins(i), rows.columns[std::size_t(c)][std::size_t(i)], lowest, highest);
        for (qsizetype i = 0; i < shown->size(); i += 2) // the first key of a pair is the centre of its bin
            if (vp.keyRange.contains(shown->keyAt(i)))
                for (const qsizetype at : { i, i + 1 })
                    fold(4 * pixelOf(shown->keyAt(i)), shown->valueAt(c, at), shownLow, shownHigh);
        for (int b = 0; b < bins; ++b)
            if (exact[std::size_t(b)])
                QVERIFY2(shownLow[std::size_t(b)] == lowest[std::size_t(b)]
                             && shownHigh[std::size_t(b)] == highest[std::size_t(b)],
                         qPrintable(QString("column %1, bin %2: %3..%4, not %5..%6").arg(c).arg(b)
                                        .arg(shownLow[std::size_t(b)]).arg(shownHigh[std::size_t(b)])
                                        .arg(lowest[std::size_t(b)]).arg(highest[std::size_t(b)])));
    }
    if (view.axis.scale.isLog() && view.part == ViewCase::Part::Full && rows.keys[1] - rows.keys[0] == 1.0)
        QVERIFY2(std::ranges::count(exact, 1) > bins / 4, "few bins are read row by row");

    // A hole wider than a pixel breaks the line, and nothing else does.
    const auto gaps = shown->gapsBefore(0, shown->size());
    Doubles breaks;
    for (qsizetype i = 0; i < shown->size(); ++i)
        if (gaps[i])
            breaks.push_back(pixelOf(shown->keyAt(i)));
    Doubles holes;
    for (qsizetype i = 1; i < kViewRows; ++i)
        if (plainRatio(rows.keys, i, view.axis.scale) > qcp::algo::kDefaultGapThreshold)
        {
            const double pixel = pixelOf(rows.keys[std::size_t(i)]);
            holes.push_back(pixel);
            if (vp.keyRange.contains(rows.keys[std::size_t(i)])
                && !(pixel - pixelOf(rows.keys[std::size_t(i - 1)]) <= 1.0))
                QVERIFY2(std::ranges::any_of(breaks, [&](double at) { return std::abs(at - pixel) <= 1.0; }),
                         qPrintable(QString("no break at pixel %1, row %2").arg(pixel).arg(i)));
        }
    for (const double at : breaks)
        QVERIFY2(std::ranges::any_of(holes, [&](double hole) { return std::abs(at - hole) <= 1.0; }),
                 qPrintable(QString("a break at pixel %1").arg(at)));

    // The row numbers cost a rebuild of the summary, and change nothing else.
    const auto plain = qcp::algo::resampleL2Multi(summaryOf(source, view.axis.scale), vp, source);
    QVERIFY(plain);
    QCOMPARE(plain->size(), shown->size());
    for (qsizetype i = 0; i < shown->size(); ++i)
    {
        QVERIFY(plain->keyAt(i) == shown->keyAt(i));
        for (int c = 0; c < 2; ++c)
            QVERIFY(same(plain->valueAt(c, i), shown->valueAt(c, i)));
    }
}

void TestRowSummary::aViewReadsFewRawRows_data()
{
    addViewCases();
}

void TestRowSummary::aViewReadsFewRawRows()
{
    QFETCH(ViewCase, view);
    Rows rows = view.rows();
    const ViewportParams vp = viewport(view, rows.keys);
    const CountingSource source(std::move(rows));
    const RowSummary summary = summaryOf(source, view.axis.scale);
    source.reads = 0;
    QVERIFY(qcp::algo::resampleL2Multi(summary, vp, source));
    const qsizetype most = 2 * (kPixels + 2) * summary.slotSize * (source.columnCount() + 1) + 200;
    QVERIFY2(source.reads <= most,
             qPrintable(QString("%1 reads, at most %2").arg(source.reads.load()).arg(most)));
}

void TestRowSummary::aColumnWithoutValuesBreaksItsOwnLine_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<bool>("otherColumnToo");
    for (const bool both : { false, true })
        for (const auto& [name, scale] : { std::pair("linear", QCPScale()),
                                           std::pair("log", QCPScale::log()),
                                           std::pair("symlog", QCPScale::symlog(10.0)) })
            QTest::addRow("%s, %s", name, both ? "both columns" : "one column") << scale << both;
}

void TestRowSummary::aColumnWithoutValuesBreaksItsOwnLine()
{
    QFETCH(QCPScale, scale);
    QFETCH(bool, otherColumnToo);
    Rows rows = evenRows(kViewRows, 2, 1.0);
    constexpr qsizetype holeStart = 400'000, holeRows = 200'000;
    std::fill_n(rows.columns[0].begin() + holeStart, holeRows, kNaN);
    if (otherColumnToo)
        std::fill_n(rows.columns[1].begin() + holeStart, holeRows, kNaN);
    setColumns(rows, 700'000, 100, kNaN); // narrower than a pixel: breaks nothing
    const SoA source(rows.keys, rows.columns);
    ViewportParams vp;
    vp.keyRange = { 100.0, 1e6 };
    vp.plotWidthPx = kPixels;
    vp.keyScale = scale;
    const auto shown = qcp::algo::resampleL2Multi(summaryOf(source, scale), vp, source);
    QVERIFY(shown);

    int halfEmpty = 0;
    for (qsizetype i = 0; i < shown->size(); ++i)
        halfEmpty += std::isnan(shown->valueAt(0, i)) && !std::isnan(shown->valueAt(1, i));
    QVERIFY2(halfEmpty >= 8 || otherColumnToo, "the bins without a value of column 0 are gone");

    const double span = scale.toScale(vp.keyRange.upper) - scale.toScale(vp.keyRange.lower);
    const auto breaks = [&](int column)
    {
        const auto line = shown->linesInData(column, 0, shown->size(), kPixels / span, nullptr, scale);
        return std::ranges::count_if(line, [](const QPointF& p) { return std::isnan(p.x()); });
    };
    QCOMPARE(breaks(0), 1);
    QCOMPARE(breaks(1), otherColumnToo ? 1 : 0);
}

void TestRowSummary::aLineReachesTheEdgesOfTheView_data()
{
    QTest::addColumn<Doubles>("keys");
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<QCPRange>("range");
    QTest::addColumn<qsizetype>("rowBefore"); // -1: none
    QTest::addColumn<qsizetype>("rowAfter");
    Doubles even(200'000);
    std::iota(even.begin(), even.end(), 0.0);
    // On a log axis the first rows are many pixels apart.
    QTest::newRow("log, before") << even << QCPScale::log() << QCPRange(1.5, 1e5)
                                 << qsizetype(1) << qsizetype(-1);
    QTest::newRow("log, the row before cannot be shown")
        << even << QCPScale::log() << QCPRange(0.5, 1e5) << qsizetype(-1) << qsizetype(-1);
    QTest::newRow("the rows reach the edges") << even << QCPScale() << QCPRange(5e4, 1e5)
                                              << qsizetype(-1) << qsizetype(-1);
    Doubles burst(200'000);
    for (std::size_t i = 0; i < burst.size(); ++i)
        burst[i] = i < 50'000 ? double(i) : i < 150'000 ? 1e5 + double(i) * 1e-3 : 1e5 + double(i);
    QTest::newRow("linear, both") << burst << QCPScale() << QCPRange(99'000.0, 102'000.0)
                                  << qsizetype(49'999) << qsizetype(150'000);
    Doubles nanAround = burst;
    nanAround[49'999] = nanAround[150'000] = kNaN;
    QTest::newRow("linear, NaN keys beside the view")
        << nanAround << QCPScale() << QCPRange(99'000.0, 102'000.0)
        << qsizetype(49'998) << qsizetype(150'001);
}

void TestRowSummary::aLineReachesTheEdgesOfTheView()
{
    QFETCH(Doubles, keys);
    QFETCH(QCPScale, scale);
    QFETCH(QCPRange, range);
    QFETCH(qsizetype, rowBefore);
    QFETCH(qsizetype, rowAfter);
    const auto columns = noisyColumns(qsizetype(keys.size()), 1);
    const SoA source(keys, columns);
    ViewportParams vp;
    vp.keyRange = range;
    vp.plotWidthPx = kPixels;
    vp.keyScale = scale;
    const auto shown = qcp::algo::resampleL2Multi(summaryOf(source, scale), vp, source);
    QVERIFY(shown && shown->size() > 4);

    const auto check = [&](qsizetype at, qsizetype row, bool outside)
    {
        QCOMPARE(outside, row >= 0);
        if (row < 0)
            return;
        QCOMPARE(shown->keyAt(at), keys[std::size_t(row)]);
        QCOMPARE(shown->valueAt(0, at), columns[0][std::size_t(row)]);
    };
    check(0, rowBefore, shown->keyAt(0) < range.lower);
    check(shown->size() - 1, rowAfter, shown->keyAt(shown->size() - 1) > range.upper * (1 + 1e-9));
}

namespace
{
// A key every 0.4 units, and a hole after 40 000 or before it. Two time grids are merged: column 0
// has a value on every other row.
Rows mergedGridsWithAHole(double hole, bool holeEndsAt40000)
{
    Rows rows { Doubles(200'000), noisyColumns(200'000, 2) };
    for (std::size_t i = 0; i < rows.keys.size(); ++i)
    {
        const double key = 0.4 * (double(i) + 1.0);
        const bool moved = holeEndsAt40000 ? key < 40'000.0 - 1e-6 : key > 40'000.0 + 1e-6;
        rows.keys[i] = moved ? key + (holeEndsAt40000 ? -hole : hole) : key;
        if (i % 2 == 0)
            rows.columns[0][i] = kNaN;
    }
    return rows;
}

// The line of column 0, and how often it breaks.
struct ThinnedLine
{
    std::vector<QPointF> pointsInView;
    qsizetype breaks = 0;
};

ThinnedLine thinnedLine(const Rows& rows, const ViewportParams& vp)
{
    const SoA source(rows.keys, rows.columns);
    const auto shown = qcp::algo::resampleL2Multi(summaryOf(source, vp.keyScale), vp, source);
    if (!shown)
        return { };
    shown->setGapThreshold(0);
    const double span = vp.keyScale.toScale(vp.keyRange.upper) - vp.keyScale.toScale(vp.keyRange.lower);
    ThinnedLine line;
    for (const QPointF& point :
         shown->linesInData(0, 0, shown->size(), vp.plotWidthPx / span, nullptr, vp.keyScale))
    {
        line.breaks += std::isnan(point.x());
        if (vp.keyRange.contains(point.x()))
            line.pointsInView.push_back(point);
    }
    return line;
}
} // namespace

void TestRowSummary::aRowOutsideTheViewLeavesTheThinningAlone_data()
{
    QTest::addColumn<bool>("holeAtTheLeft");
    QTest::addColumn<QCPScale>("scale");
    for (const bool left : { true, false })
        for (const auto& [name, scale] : { std::pair("linear", QCPScale()), std::pair("log", QCPScale::log()) })
            QTest::addRow("%s, hole at the %s", name, left ? "left" : "right") << left << scale;
}

void TestRowSummary::aRowOutsideTheViewLeavesTheThinningAlone()
{
    QFETCH(bool, holeAtTheLeft);
    QFETCH(QCPScale, scale);
    ViewportParams vp;
    vp.keyScale = scale;
    vp.plotWidthPx = 1000;
    vp.keyRange = holeAtTheLeft ? QCPRange(39'700, 40'700) : QCPRange(39'300, 40'300);

    for (const double hole : { 1000.0, 1500.0, 20'000.0 })
    {
        Rows rows = mergedGridsWithAHole(hole, holeAtTheLeft);
        const ThinnedLine line = thinnedLine(rows, vp);
        // The rows across the hole get keys no axis shows: then there is no row to add.
        const auto hidden = [&](double key) { return holeAtTheLeft ? key < 39'999.0 : key > 40'001.0; };
        std::ranges::replace_if(rows.keys, hidden, kNaN);
        const ThinnedLine alone = thinnedLine(rows, vp);

        QVERIFY(alone.pointsInView.size() > 1000);
        QCOMPARE(alone.breaks, 0);
        QCOMPARE(line.breaks, 0);
        // A bucket next to a far point may show one more point of its own.
        QVERIFY2(std::abs(qsizetype(line.pointsInView.size()) - qsizetype(alone.pointsInView.size())) <= 1,
                 qPrintable(QString("%1 points, %2 without the row outside")
                                .arg(line.pointsInView.size()).arg(alone.pointsInView.size())));
    }
}

void TestRowSummary::aViewWithoutRowsShowsTheRowsAroundIt_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<QCPRange>("range");
    QTest::addColumn<bool>("negative");
    QTest::addColumn<qsizetype>("rowBefore"); // -1: none
    QTest::addColumn<qsizetype>("rowAfter");
    const qsizetype last = 99'999, next = 100'000;
    const QCPRange inTheHole(110, 190), pastTheEnd(301, 400), beforeTheStart(-50, -10);
    QTest::newRow("linear") << QCPScale() << inTheHole << false << last << next;
    QTest::newRow("log") << QCPScale::log() << inTheHole << false << last << next;
    QTest::newRow("symlog") << QCPScale::symlog(2) << inTheHole << false << last << next;
    QTest::newRow("negative log") << QCPScale::log() << QCPRange(-190, -110) << true << last << next;
    QTest::newRow("past the last row") << QCPScale() << pastTheEnd << false << qsizetype(199'999) << qsizetype(-1);
    QTest::newRow("before the first row") << QCPScale() << beforeTheStart << false << qsizetype(-1) << qsizetype(0);
}

void TestRowSummary::aViewWithoutRowsShowsTheRowsAroundIt()
{
    QFETCH(QCPScale, scale);
    QFETCH(QCPRange, range);
    QFETCH(bool, negative);
    QFETCH(qsizetype, rowBefore);
    QFETCH(qsizetype, rowAfter);
    // 100 000 rows on 0.001..100, as many on 200..300.
    Rows rows { Doubles(200'000), noisyColumns(200'000, 1) };
    for (std::size_t i = 0; i < rows.keys.size(); ++i)
        rows.keys[i] = (i < 100'000 ? 0.001 : 100.001) + 0.001 * double(i);
    if (negative)
    {
        std::ranges::reverse(rows.keys);
        std::ranges::transform(rows.keys, rows.keys.begin(), std::negate());
    }
    const SoA source(rows.keys, rows.columns);
    ViewportParams vp;
    vp.keyRange = range;
    vp.plotWidthPx = kPixels;
    vp.keyScale = scale;
    const auto shown = qcp::algo::resampleL2Multi(summaryOf(source, scale), vp, source);
    QVERIFY(shown);

    std::vector<QPointF> around;
    for (const qsizetype row : { rowBefore, rowAfter })
        if (row >= 0)
            around.emplace_back(rows.keys[std::size_t(row)], rows.columns[0][std::size_t(row)]);
    const auto drawn = [&]
    {
        const double pixelsPerUnit = kPixels / std::abs(scale.toScale(range.upper) - scale.toScale(range.lower));
        auto line = shown->linesInData(0, 0, shown->size(), pixelsPerUnit, nullptr, scale);
        line.erase(std::unique(line.begin(), line.end()), line.end());
        return line;
    };
    shown->setGapThreshold(0);
    QCOMPARE(drawn(), around);

    // With gap detection the hole is a hole.
    shown->setGapThreshold(qcp::algo::kDefaultGapThreshold);
    const auto line = drawn();
    QCOMPARE(std::ranges::count_if(line, [](const QPointF& p) { return std::isnan(p.x()); }),
             qsizetype(around.size()) - 1);
}

void TestRowSummary::aSourceThatShrankIsNotReadPastItsEnd()
{
    // A user source may lose rows and be painted before anyone calls dataChanged().
    Rows rows = evenRows(200'000, 1);
    std::iota(rows.keys.begin(), rows.keys.end(), 0.0);
    const RowSummary summary = summaryOf(CountingSource(rows));
    rows.keys.resize(150'000);
    rows.columns[0].resize(150'000);
    const CountingSource shrunk(rows);
    ViewportParams vp;
    vp.keyRange = { 148'000, 151'000 }; // 6 rows per pixel: read one by one
    vp.plotWidthPx = kPixels;
    const auto shown = qcp::algo::resampleL2Multi(summary, vp, shrunk);
    QCOMPARE(shrunk.readsPastTheEnd.load(), 0);
    QVERIFY2(!shown, "the rows left are drawn as they are");
}

void TestRowSummary::viewRowsAreCountedFromTheFirstPresentRow()
{
    // Colours and selections name present rows; the summary counts from the first row ever.
    constexpr qsizetype removed = 10'005;
    Rows rows = evenRows(200'000, 2);
    std::fill_n(rows.columns[1].begin() + 21'000, 50'000, kNaN);
    QCPGrowableDataSource source(Doubles(rows.keys), std::vector<Doubles>(rows.columns), true);
    QVERIFY(source.removeBefore(double(removed)));
    const RowSummary summary = summaryOf(source, QCPScale(), true);
    // One pixel is 180 rows, slots go whole; then 4 rows, slots are read row by row.
    for (const QCPRange& range : { QCPRange(15'000, 105'000), QCPRange(20'000, 22'500) })
    {
        ViewportParams vp;
        vp.keyRange = range;
        vp.plotWidthPx = kPixels;
        const auto shown = qcp::algo::resampleL2Multi(summary, vp, source);
        QVERIFY(shown);
        for (int c = 0; c < 2; ++c)
        {
            std::vector<qsizetype> rowsShown;
            const auto line = shown->linesInData(c, 0, shown->size(), 0, &rowsShown);
            QVERIFY(!line.empty());
            for (std::size_t p = 0; p < line.size(); ++p)
                if (std::isnan(line[p].y()))
                    QCOMPARE(rowsShown[p], qsizetype(-1));
                else
                    QCOMPARE(source.valueAt(c, rowsShown[p]), line[p].y());
        }
    }
}

void TestRowSummary::aBinCountsEverySlotInIt()
{
    // A bin is 100 rows, 12 or 13 slots. A hole of 30 rows is seen before any of them.
    constexpr qsizetype firstRow = 100'000;
    for (qsizetype slot = 0; slot < 26; ++slot)
    {
        Rows rows = evenRows(200'000, 1);
        std::iota(rows.keys.begin(), rows.keys.end(), 0.0);
        for (auto key = rows.keys.begin() + firstRow + 8 * slot; key != rows.keys.end(); ++key)
            *key += 30.0;
        const SoA source(rows.keys, rows.columns);
        ViewportParams vp;
        vp.keyRange = QCPRange(0, 200'000);
        vp.plotWidthPx = kPixels;
        const auto shown = qcp::algo::resampleL2Multi(summaryOf(source), vp, source);
        QVERIFY(shown);
        const auto gaps = shown->gapsBefore(0, shown->size());
        qsizetype breaks = 0;
        for (qsizetype i = 0; i < shown->size(); ++i)
            breaks += gaps[i] ? 1 : 0;
        QVERIFY2(breaks == 1, qPrintable(QString("%1 breaks, hole before slot %2").arg(breaks).arg(slot)));
    }
}

void TestRowSummary::theFirstOfEqualRowsIsShown()
{
    // A bin is 100 rows: its lowest and its highest value are both the one of its first row.
    Rows rows = evenRows(200'000, 1);
    std::iota(rows.keys.begin(), rows.keys.end(), 0.0);
    setColumns(rows, 0, rows.size(), 3.0);
    const SoA source(rows.keys, rows.columns);
    ViewportParams vp;
    vp.keyRange = QCPRange(0, 200'000);
    vp.plotWidthPx = kPixels;
    const auto shown = qcp::algo::resampleL2Multi(summaryOf(source, QCPScale(), true), vp, source);
    QVERIFY(shown);
    std::vector<qsizetype> rowsShown;
    QVERIFY(!shown->linesInData(0, 0, shown->size(), 0, &rowsShown).empty());
    const std::set<qsizetype> distinct(rowsShown.begin(), rowsShown.end());
    QCOMPARE(qsizetype(distinct.size()), shown->size() / 2);
}

#define VERIFY_NOTHING_DIFFERS(comparison)        \
    do                                            \
    {                                             \
        const QString found = (comparison);       \
        QVERIFY2(found.isEmpty(), qPrintable(found)); \
    } while (false)

void TestRowSummary::updatesMatchAPlainLoop_data()
{
    QTest::addColumn<int>("columns");
    QTest::addColumn<bool>("withRowNumbers");
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<Change>("change");
    const std::pair<const char*, Change> kinds[] = { { "plain", [](Rows&) { } },
                                                     { "rough", roughen },
                                                     { "non-finite keys", breakKeys },
                                                     { "uneven steps", jitter } };
    for (const auto& [name, change] : kinds)
    {
        QTest::addRow("%s", name) << 1 << false << QCPScale() << change;
        QTest::addRow("%s, row numbers, symlog", name)
            << 3 << true << QCPScale::symlog(50.0) << change;
    }
}

void TestRowSummary::updatesMatchAPlainLoop()
{
    QFETCH(int, columns);
    QFETCH(bool, withRowNumbers);
    QFETCH(QCPScale, scale);
    QFETCH(Change, change);
    constexpr int streams = 200, edits = 6, mostRows = 5'000;
    Rows pool = evenRows(edits * mostRows, columns, -100.0, 0.01);
    change(pool);
    for (int seed = 0; seed < streams; ++seed)
    {
        std::mt19937 random(seed);
        const auto upTo = [&](qsizetype least, qsizetype most)
        { return std::uniform_int_distribution<qsizetype>(least, most)(random); };
        // Small counts too: they move an edge of the window inside a slot.
        const auto count = [&](qsizetype least)
        { return upTo(least, upTo(0, 1) ? mostRows : 20); };
        Window shown { pool };
        RowSummary summary = emptySummary(withRowNumbers, scale);
        for (int i = 0; i < edits; ++i)
        {
            const qsizetype added = count(1);
            // The first edit is the full build.
            const qsizetype removed
                = i == 0 ? 0 : std::min(count(0), shown.end + added - shown.begin);
            const QString found = edit(shown, summary, removed, added);
            QVERIFY2(found.isEmpty(),
                     qPrintable(QString("stream %1, edit %2, -%3 +%4: %5")
                                    .arg(seed).arg(i).arg(removed).arg(added).arg(found)));
        }
    }
}

void TestRowSummary::mergesWhenThereAreTooManySlots_data()
{
    QTest::addColumn<qsizetype>("removed");
    QTest::addColumn<qsizetype>("added");
    QTest::addColumn<qsizetype>("slotSize");
    QTest::addColumn<qsizetype>("slotsAfter");
    QTest::addColumn<Change>("change");
    const auto row = [](const char* name, qsizetype removed, qsizetype added, qsizetype slotSize,
                        qsizetype slotsAfter, const Change& change = roughen)
    { QTest::newRow(name) << removed << added << slotSize << slotsAfter << change; };
    row("one more row", 0, 1, 16, 100'001);
    row("rows removed too", 3, 20, 16, 100'002);
    row("four in one", 0, 1'600'001, 32, 100'001);
    row("non-finite keys", 0, 1, 16, 100'001, breakKeys);
}

void TestRowSummary::mergesWhenThereAreTooManySlots()
{
    QFETCH(qsizetype, removed);
    QFETCH(qsizetype, added);
    QFETCH(qsizetype, slotSize);
    QFETCH(qsizetype, slotsAfter);
    QFETCH(Change, change);
    constexpr qsizetype full = 1'600'000;
    Rows pool = evenRows(full + added, 2);
    change(pool);
    Window shown { pool };
    RowSummary summary = emptySummary(true);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, full));
    QCOMPARE(summary.slotCount(), qcp::algo::kMostSlots);
    QCOMPARE(summary.slotSize, 8);

    VERIFY_NOTHING_DIFFERS(edit(shown, summary, removed, added));
    QCOMPARE(summary.slotCount(), slotsAfter);
    QCOMPARE(summary.slotSize, slotSize);
}

void TestRowSummary::aMergeAfterAnOddNumberOfSlotsLeft_data()
{
    QTest::addColumn<qsizetype>("slotsBefore");
    QTest::newRow("odd") << qsizetype(199'999);
    QTest::newRow("even") << qsizetype(200'000);
}

void TestRowSummary::aMergeAfterAnOddNumberOfSlotsLeft()
{
    QFETCH(qsizetype, slotsBefore);
    Rows pool = evenRows(8 + 8 * slotsBefore + 16, 2);
    roughen(pool);
    Window shown { pool };
    RowSummary summary = emptySummary(true);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 8 + 8 * slotsBefore - 8));
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 8, 8));
    QCOMPARE(summary.firstRow, 8);
    QCOMPARE(summary.slotCount(), slotsBefore);
    QCOMPARE(summary.slotSize, 8);

    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 16));
    QCOMPARE(summary.slotSize, 16);
    // The first slot, numbers 8 to 15, has no partner and stays alone.
    QCOMPARE(summary.rowsOf(0).end, 8);
}

void TestRowSummary::aRemovalInsideTheFirstSlot_data()
{
    QTest::addColumn<qsizetype>("removed");
    QTest::newRow("one row") << qsizetype(1);
    QTest::newRow("a few") << qsizetype(3);
    QTest::newRow("all but two") << qsizetype(6);
    // The first row left is in the first slot, the second one in the next.
    QTest::newRow("all but one") << qsizetype(7);
    QTest::newRow("the whole slot") << qsizetype(8);
}

void TestRowSummary::aRemovalInsideTheFirstSlot()
{
    QFETCH(qsizetype, removed);
    Rows pool = evenRows(64, 2);
    // A narrow step into the first row left, so that the ratio of the second one goes down.
    pool.keys[std::size_t(removed)] -= 0.75;
    Window shown { pool };
    RowSummary summary = emptySummary(true);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 64));
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, removed, 0));
}

void TestRowSummary::anAppendRaisesTheRatioOfTheOldLastRow()
{
    Rows pool = evenRows(20, 1);
    pool.keys = { 0, 1, 2,  3,  4,  5,    6,    7,    8,    9,
                  10, 11, 12, 13, 14, 24, 24.1, 24.2, 24.3, 24.4 };
    Window shown { pool };
    RowSummary summary = emptySummary(false);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 16));
    QCOMPARE(summary.gapRatios[1], 10.f);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 4));
    QVERIFY(summary.gapRatios[1] > 99.f);
}

void TestRowSummary::aGapRatioThatGoesDownAfterARemoval()
{
    Rows pool { { 0, 1, 2, 10 }, { { 1, 2, 3, 4 } } };
    Window shown { pool };
    RowSummary summary = emptySummary(false);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 4));
    QCOMPARE(summary.gapRatios[0], 8.f);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 2, 0));
    QCOMPARE(summary.gapRatios[0], 0.f);
}

void TestRowSummary::aWindowThatEmptiesAndFillsAgain()
{
    const Rows pool = evenRows(300, 2);
    Window shown { pool };
    RowSummary summary = emptySummary(true);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 100));
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 100, 0));
    QCOMPARE(summary.slotCount(), 0);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 0));
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 100));
    QCOMPARE(summary.firstRow, 100);
}

void TestRowSummary::rowsAddedAndRemovedSinceTheSummary()
{
    const Rows pool = evenRows(300, 2);
    Window shown { pool };
    RowSummary summary = emptySummary(true);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 50));
    // All 50 rows the summary knew, and 71 of those added since.
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 121, 200));
    QCOMPARE(summary.firstRow, 121);
}

void TestRowSummary::oneRowAtATime()
{
    Rows pool = evenRows(3'000, 1);
    jitter(pool);
    Window shown { pool };
    RowSummary summary = emptySummary(true);
    for (int i = 0; i < 3'000; ++i)
        VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 1));
    QCOMPARE(summary.slotCount(), 375);
}

void TestRowSummary::aNaNSlotThatGetsAValue()
{
    Rows pool = evenRows(32, 2);
    setColumns(pool, 16, 4, kNaN);
    Window shown { pool };
    RowSummary summary = emptySummary(true);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 20));
    QVERIFY(!summary.hasValue(2));
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, 1));
    QVERIFY(summary.hasValue(2));
}

void TestRowSummary::rowNumbersStayWhenRowsLeave()
{
    Rows data = evenRows(1'000, 1);
    QCPGrowableDataSource source(Doubles(data.keys), std::vector<Doubles>(data.columns), true);
    RowSummary summary = summaryOf(source, QCPScale(), true);
    const auto rowsOfMaxima = summary.columns[0].maxRows;

    QVERIFY(source.removeBefore(data.keys[100]));
    qcp::algo::updateSummary(summary, source, source.lastEdit().removedFront,
                             source.lastEdit().added);
    VERIFY_NOTHING_DIFFERS(staleness(summary, window(data, 100, 1'000), 100));
    // Slot 0 holds the numbers 96 to 103. The others keep the row numbers they had.
    QVERIFY(std::ranges::equal(std::span(summary.columns[0].maxRows).subspan(1),
                               std::span(rowsOfMaxima).subspan(13)));
}

void TestRowSummary::aFrontRemovalMovesNoSlot()
{
    const Rows data = evenRows(800'000, 16);
    QCPGrowableDataSource source(Doubles(data.keys), std::vector<Doubles>(data.columns), true);
    RowSummary summary = summaryOf(source, QCPScale(), true);
    QCOMPARE(summary.slotCount(), 100'000);
    const std::vector<const void*> before = addressesOf(summary, 5'000);

    QVERIFY(source.removeBefore(data.keys[8'000]));
    qcp::algo::updateSummary(summary, source, source.lastEdit().removedFront,
                             source.lastEdit().added);
    QCOMPARE(summary.slotCount(), 99'000);
    QVERIFY(addressesOf(summary, 4'000) == before);
}

void TestRowSummary::aWindowAllocatesNothing()
{
    constexpr qsizetype rows = 8 * qcp::algo::kMostSlots;
    constexpr qsizetype batch = 8 * 6'000;
    constexpr int batches = 10; // 60 000 slots: more than are ever free in a new summary
    const Rows pool = evenRows(rows + batches * batch, 1);
    Window shown { pool, 0, rows };
    const Rows first = shown.rows();
    const SoA source(first.keys, first.columns);
    RowSummary summary = qcp::algo::unfilledSummary(source, QCPScale(), true);
    qcp::algo::summarizeSlots(summary, source, { 0, summary.slotCount() });
    QCOMPARE(summary.slotCount(), qcp::algo::kMostSlots);
    const std::vector<const void*> blocks = addressesOf(summary);
    // Where the room of a new summary ends: past its entries, so only to compare with.
    const std::vector<const void*> ends = addressesOf(summary, qcp::algo::kMostSlots * 5 / 4);
    for (int i = 0; i < batches; ++i)
    {
        VERIFY_NOTHING_DIFFERS(edit(shown, summary, batch, batch));
        const std::vector<const void*> starts = addressesOf(summary);
        const std::vector<const void*> lasts = addressesOf(summary, summary.slotCount());
        for (std::size_t a = 0; a < starts.size(); ++a)
            QVERIFY2(starts[a] >= blocks[a] && lasts[a] <= ends[a],
                     qPrintable(QString("array %1 left its block at batch %2").arg(a).arg(i)));
    }
}

void TestRowSummary::anAddedEntryIsZero_data()
{
    QTest::addColumn<int>("reserved");
    QTest::addColumn<int>("erased");
    QTest::addColumn<int>("resized");
    QTest::addColumn<int>("startAfter"); // in the old block; -1 for another block
    QTest::newRow("moved to the front") << 16 << 4 << 16 << 0;
    QTest::newRow("larger block, too few free in front") << 16 << 2 << 16 << -1;
    QTest::newRow("larger block, more than the old one holds") << 16 << 4 << 32 << -1;
    QTest::newRow("in place") << 32 << 4 << 16 << 4;
}

void TestRowSummary::anAddedEntryIsZero()
{
    QFETCH(int, reserved);
    QFETCH(int, erased);
    QFETCH(int, resized);
    QFETCH(int, startAfter);
    SlotArray<int> entries;
    entries.reserve(std::size_t(reserved));
    entries.resize(16);
    std::iota(entries.begin(), entries.end(), 1);
    const int* const block = entries.data();

    entries.eraseFront(std::size_t(erased));
    entries.resize(std::size_t(resized));
    std::vector<int> want(std::size_t(resized), 0);
    std::iota(want.begin(), want.begin() + (16 - erased), erased + 1);
    QVERIFY(std::ranges::equal(entries, want));
    QCOMPARE(entries.data() == block + std::max(startAfter, 0), startAfter >= 0);
}

void TestRowSummary::aSlotArrayBehavesLikeAVector()
{
    std::mt19937 random(11);
    const auto upTo = [&](std::size_t most)
    { return std::uniform_int_distribution<std::size_t>(0, most)(random); };
    SlotArray<int> entries;
    std::vector<int> want;
    for (int step = 1; step <= 10'000; ++step)
    {
        switch (upTo(3))
        {
        case 0:
        {
            const std::size_t erased = upTo(want.size());
            entries.eraseFront(erased);
            want.erase(want.begin(), want.begin() + std::ptrdiff_t(erased));
            break;
        }
        case 1:
        {
            const std::size_t size = upTo(200);
            entries.resize(size);
            want.resize(size);
            break;
        }
        case 2:
            entries.reserve(upTo(300));
            break;
        default:
            if (!want.empty())
            {
                const std::size_t at = upTo(want.size() - 1);
                entries[at] = want[at] = step;
            }
        }
        QVERIFY2(std::ranges::equal(entries, want), qPrintable(QString("step %1").arg(step)));
        QCOMPARE(entries.size(), want.size());
    }

    const SlotArray<int> copy = entries;
    QVERIFY(copy == entries);
    entries.resize(10);
    entries.eraseFront(5);
    const SlotArray<int> moved = std::move(entries);
    QCOMPARE(moved.size(), 5u);
    QCOMPARE(entries.size(), 0u);
}

void TestRowSummary::anUpdateMovesNoArray_data()
{
    QTest::addColumn<qsizetype>("rows");
    QTest::addColumn<int>("columns");
    QTest::addColumn<bool>("withRowNumbers");
    QTest::addColumn<Edits>("edits");
    const Edits stream { { 0, 8'000, 13'500 }, { 4'000, 0, 13'000 }, { 4'000, 8'000, 13'500 } };
    QTest::newRow("one column") << qsizetype(100'000) << 1 << false << stream;
    QTest::newRow("three columns, row numbers") << qsizetype(100'000) << 3 << true << stream;
    // 199 990 slots: ten more fill the summary, one more merges them.
    QTest::newRow("close to the most slots")
        << qsizetype(8 * 199'990) << 3 << true
        << Edits { { 0, 80, 200'000 }, { 0, 8, 100'001 }, { 8'000, 8'000, 100'001 },
                   { 0, 800'000, 150'001 } };
}

void TestRowSummary::anUpdateMovesNoArray()
{
    QFETCH(qsizetype, rows);
    QFETCH(int, columns);
    QFETCH(bool, withRowNumbers);
    QFETCH(Edits, edits);
    qsizetype total = rows;
    for (const Edit& step : edits)
        total += step.added;
    const Rows pool = evenRows(total, columns);
    Window shown { pool, 0, rows };
    const Rows first = shown.rows();
    const auto summary = summaryOfAJob(SoA(first.keys, first.columns), withRowNumbers);
    QVERIFY(summary);
    for (const Edit& step : edits)
    {
        // An array starts later by the slots that leave it, and moves nowhere else.
        const qsizetype leaving = (shown.begin + step.removedFront) / summary->slotSize
            - shown.begin / summary->slotSize;
        const std::vector<const void*> kept = addressesOf(*summary, leaving);
        VERIFY_NOTHING_DIFFERS(edit(shown, *summary, step.removedFront, step.added));
        QCOMPARE(summary->slotCount(), step.slotsAfter);
        QVERIFY2(addressesOf(*summary) == kept,
                 qPrintable(QString("moved by -%1 +%2").arg(step.removedFront).arg(step.added)));
    }
}

void TestRowSummary::valuesToReadIsWhatAnUpdateReads_data()
{
    QTest::addColumn<qsizetype>("rows");
    QTest::addColumn<qsizetype>("removed");
    QTest::addColumn<qsizetype>("added");
    QTest::addColumn<qsizetype>("rowsRead");
    const auto row = [](const char* name, qsizetype rows, qsizetype removed, qsizetype added,
                        qsizetype rowsRead)
    { QTest::newRow(name) << rows << removed << added << rowsRead; };
    row("nothing", 1'000, 0, 0, 0);
    row("a full build", 0, 0, 1'000, 1'000);
    // The slot of the old last row is read again, with the new ones.
    row("rows added", 1'001, 0, 100, 101);
    row("rows removed", 1'000, 100, 0, 4);
    row("rows removed up to a slot's last", 1'000, 103, 0, 9);
    row("both", 1'001, 100, 100, 4 + 101);
    row("both in the same slot", 12, 1, 1, 12);
    row("all the old rows", 100, 150, 200, 150);
    row("a merge", 1'600'000, 0, 1, 16 + 1);
}

void TestRowSummary::valuesToReadIsWhatAnUpdateReads()
{
    QFETCH(qsizetype, rows);
    QFETCH(qsizetype, removed);
    QFETCH(qsizetype, added);
    QFETCH(qsizetype, rowsRead);
    constexpr int columns = 3;
    const Rows pool = evenRows(rows + added, columns);
    Window shown { pool };
    RowSummary summary = emptySummary(false);
    VERIFY_NOTHING_DIFFERS(edit(shown, summary, 0, rows));
    const CountingSource after(window(pool, removed, rows + added));
    QCOMPARE(qcp::algo::valuesToRead(summary, after, removed, added), rowsRead * columns);
    qcp::algo::updateSummary(summary, after, removed, added);
    QCOMPARE(after.valueReads.load(), rowsRead * columns);
    QCOMPARE(after.readsPastTheEnd.load(), 0);
}

void TestRowSummary::theValueRangeIsThatOfAllRows_data()
{
    constexpr double infinity = std::numeric_limits<double>::infinity();
    QTest::addColumn<Change>("change");
    QTest::newRow("noise around zero") << Change([](Rows&) { });
    QTest::newRow("NaN in one column") << Change([](Rows& rows)
        { std::fill_n(rows.columns[0].begin(), rows.columns[0].size(), kNaN); });
    QTest::newRow("infinite values") << Change([=](Rows& rows)
        {
            rows.columns[0][5'000] = infinity;
            rows.columns[1][70'000] = -infinity;
        });
    QTest::newRow("only positive") << Change([](Rows& rows)
        { for (double& value : rows.columns[0]) value = std::abs(value) + 0.5; });
    QTest::newRow("only negative") << Change([](Rows& rows)
        { for (double& value : rows.columns[1]) value = -std::abs(value) - 0.5; });
    QTest::newRow("zeros") << Change([](Rows& rows) { setColumns(rows, 0, rows.size(), 0.0); });
}

void TestRowSummary::theValueRangeIsThatOfAllRows()
{
    QFETCH(Change, change);
    Rows rows = evenRows(150'000, 2);
    change(rows);
    const SoA source(rows.keys, rows.columns);
    const RowSummary summary = summaryOf(source);
    QVERIFY(summary.rowCount > 0);
    for (const auto domain : { QCP::sdBoth, QCP::sdPositive, QCP::sdNegative })
        for (int column = 0; column < 2; ++column)
        {
            bool found = false, expectedFound = false;
            const QCPRange range = qcp::algo::valueRangeOf(summary, source, column, found, domain);
            QCOMPARE(range, source.valueRange(column, expectedFound, domain));
            QCOMPARE(found, expectedFound);
        }
}

void TestRowSummary::theValueRangeReadsFewRows()
{
    const CountingSource source(evenRows(1'000'000, 1));
    const RowSummary summary = summaryOf(source);
    source.reads = 0;
    bool found = false;
    (void)qcp::algo::valueRangeOf(summary, source, 0, found);
    QVERIFY(found);
    QCOMPARE(source.reads.load(), qsizetype(0));
    (void)qcp::algo::valueRangeOf(summary, source, 0, found, QCP::sdPositive);
    // The slots where the wave crosses zero have values of both signs, and are read.
    QVERIFY2(source.reads < 200'000, qPrintable(QString::number(source.reads)));
}
