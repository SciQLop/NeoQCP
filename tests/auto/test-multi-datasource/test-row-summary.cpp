#include "test-row-summary.h"
#include "datasource/growable-multi-datasource.h"
#include "datasource/resampled-multi-datasource.h"
#include "datasource/row-major-multi-datasource.h"
#include "datasource/row-summary.h"
#include "datasource/soa-multi-datasource.h"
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

namespace
{
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();
using qcp::algo::RowSummary;
using Doubles = std::vector<double>;
using SoA = QCPSoAMultiDataSource<Doubles, Doubles>;

struct Rows
{
    Doubles keys;
    std::vector<Doubles> columns;

    [[nodiscard]] qsizetype size() const { return qsizetype(keys.size()); }
};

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
class CountingSource final : public QCPMultiDataSource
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

RowSummary summaryOf(const QCPMultiDataSource& source, const QCPScale& keyScale = QCPScale(),
                     bool withRowNumbers = false)
{
    ViewportParams vp;
    vp.keyScale = keyScale;
    std::any cache;
    qcp::algo::buildL1Cache(source, vp, cache, withRowNumbers);
    const auto* summary = std::any_cast<RowSummary>(&cache);
    return summary ? *summary : RowSummary();
}

bool same(double a, double b)
{
    return a == b || (std::isnan(a) && std::isnan(b));
}

// How many times wider the step into row i is than the narrower of the steps beside it.
double plainRatioIn(const Doubles& keys, qsizetype i, const std::function<double(double)>& shown)
{
    const auto step = [&](qsizetype to)
    {
        return to < 1 || to >= qsizetype(keys.size())
            ? kNaN
            : shown(keys[std::size_t(to)]) - shown(keys[std::size_t(to - 1)]);
    };
    double narrowest = kInf;
    for (const double beside : { step(i - 1), step(i + 1) })
        if (beside > 0)
            narrowest = std::min(narrowest, beside);
    return step(i) > 0 && step(i) < kInf && narrowest < kInf ? step(i) / narrowest : 0.0;
}

double plainRatio(const Doubles& keys, qsizetype i, const QCPScale& scale)
{
    const double inKeys = plainRatioIn(keys, i, [](double key) { return key; });
    if (!scale.isSymlog())
        return inKeys;
    return std::min(inKeys, plainRatioIn(keys, i, [&](double key) { return scale.toScale(key); }));
}

struct PlainSlot
{
    double firstKey = kNaN, lastKey = kNaN;
    float ratio = 0.f;
    struct Column
    {
        double min = kNaN, max = kNaN;
        qsizetype minRow = -1, maxRow = -1;
    };
    std::vector<Column> columns;
};

std::vector<PlainSlot> plainSlots(const Rows& rows, qsizetype firstRowNumber, qsizetype slotSize,
                                  const QCPScale& scale)
{
    std::vector<PlainSlot> slotsOfRows;
    qsizetype slotNumber = -1;
    for (qsizetype i = 0; i < rows.size(); ++i)
    {
        const qsizetype number = firstRowNumber + i;
        if (number / slotSize != slotNumber)
        {
            slotNumber = number / slotSize;
            slotsOfRows.push_back({ .columns = std::vector<PlainSlot::Column>(rows.columns.size()) });
        }
        PlainSlot& slot = slotsOfRows.back();
        const double key = rows.keys[std::size_t(i)];
        if (!std::isfinite(key))
            continue;
        if (std::isnan(slot.firstKey))
            slot.firstKey = key;
        slot.lastKey = key;
        slot.ratio = std::max(slot.ratio, float(plainRatio(rows.keys, i, scale)));
        for (std::size_t c = 0; c < rows.columns.size(); ++c)
        {
            const double value = rows.columns[c][std::size_t(i)];
            PlainSlot::Column& column = slot.columns[c];
            if (std::isnan(value))
                continue;
            if (column.minRow < 0 || value < column.min)
                column.min = value, column.minRow = number;
            if (column.maxRow < 0 || value > column.max)
                column.max = value, column.maxRow = number;
        }
    }
    return slotsOfRows;
}

// The first field that differs, or an empty string.
QString difference(const RowSummary& got, const std::vector<PlainSlot>& want)
{
    if (got.slotCount() != qsizetype(want.size()))
        return QString("%1 slots, not %2").arg(got.slotCount()).arg(want.size());
    for (std::size_t s = 0; s < want.size(); ++s)
    {
        const auto differs = [&](const char* field, double is, double shouldBe)
        {
            return QString("slot %1, %2: %3, not %4").arg(s).arg(field).arg(is, 0, 'g', 17)
                .arg(shouldBe, 0, 'g', 17);
        };
        const PlainSlot& slot = want[s];
        if (!same(got.firstKeys[s], slot.firstKey))
            return differs("first key", got.firstKeys[s], slot.firstKey);
        if (!same(got.lastKeys[s], slot.lastKey))
            return differs("last key", got.lastKeys[s], slot.lastKey);
        if (got.gapRatios[s] != slot.ratio)
            return differs("gap ratio", got.gapRatios[s], slot.ratio);
        const bool hasValue = std::ranges::any_of(
            slot.columns, [](const PlainSlot::Column& column) { return column.minRow >= 0; });
        if (got.hasValue(qsizetype(s)) != hasValue)
            return differs("has a value", !hasValue, hasValue);
        for (std::size_t c = 0; c < slot.columns.size(); ++c)
        {
            const RowSummary::Column& column = got.columns[c];
            if (!same(column.minima[s], slot.columns[c].min))
                return differs("minimum", column.minima[s], slot.columns[c].min);
            if (!same(column.maxima[s], slot.columns[c].max))
                return differs("maximum", column.maxima[s], slot.columns[c].max);
            if (!got.hasRowNumbers)
                continue;
            if (column.minRows[s] != slot.columns[c].minRow)
                return differs("row of the minimum", double(column.minRows[s]),
                               double(slot.columns[c].minRow));
            if (column.maxRows[s] != slot.columns[c].maxRow)
                return differs("row of the maximum", double(column.maxRows[s]),
                               double(slot.columns[c].maxRow));
        }
    }
    return { };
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
    rows.keys[std::size_t(n / 5)] = -kInf;
    rows.keys[std::size_t(n / 6)] = kInf;
    nan(n - 2, 2);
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

    std::vector<std::unique_ptr<QCPMultiDataSource>> sources;
    if (removedFront > 0)
    {
        auto growable = std::make_unique<QCPGrowableMultiDataSource>(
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
    const QCPRowMajorMultiDataSource<double, float> source(
        std::span<const double>(data.keys), rowMajor.data(), rows, columns, columns, qcp::unowned);
    const RowSummary summary = summaryOf(source, QCPScale(), true);
    const QString found = difference(summary, plainSlots(data, 0, summary.slotSize, QCPScale()));
    QVERIFY2(found.isEmpty(), qPrintable(found));
}

void TestRowSummary::anUnchangedSourceKeepsItsSummary()
{
    const Rows data = evenRows(100'000, 1);
    const SoA source(data.keys, data.columns);
    std::any cache;
    ViewportParams vp;
    const auto keysAfterABuild = [&](bool withRowNumbers)
    {
        qcp::algo::buildL1Cache(source, vp, cache, withRowNumbers);
        return std::any_cast<RowSummary>(&cache)->firstKeys.data();
    };
    const double* keys = keysAfterABuild(false);
    QCOMPARE(keysAfterABuild(false), keys);
    vp.keyScale = QCPScale::log(); // measures its gaps in key units too
    QCOMPARE(keysAfterABuild(false), keys);
    const double* withNumbers = keysAfterABuild(true);
    QVERIFY(withNumbers != keys);
    QCOMPARE(keysAfterABuild(false), withNumbers);
    vp.keyScale = QCPScale::symlog(2.0);
    QVERIFY(keysAfterABuild(false) != withNumbers);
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
    QCPGrowableMultiDataSource source(Doubles(rows.keys), std::vector<Doubles>(rows.columns), true);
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
