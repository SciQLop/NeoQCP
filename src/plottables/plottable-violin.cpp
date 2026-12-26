#include "plottable-violin.h"

#include "../axis/axis.h"
#include "../core.h"
#include "../misuse.h"
#include "../painting/draw-context.h"
#include "../selection.h"
#include "../signal-delivery.h"
#include "box-stats.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <ranges>
#include <span>
#include <tuple>
#include <utility>

namespace
{
double gaussian(double x, double mean, double bandwidth)
{
    const double z = (x - mean) / bandwidth;
    return std::exp(-0.5 * z * z);
}
} // namespace

QCPViolinData::QCPViolinData() : key(0), minimum(0), lowerQuartile(0), median(0), upperQuartile(0), maximum(0)
{
}

QCPViolinData::QCPViolinData(double key, double minimum, double lowerQuartile, double median,
                             double upperQuartile, double maximum)
        : key(key)
        , minimum(minimum)
        , lowerQuartile(lowerQuartile)
        , median(median)
        , upperQuartile(upperQuartile)
        , maximum(maximum)
{
}

QCPViolin::QCPViolin() : QCPPlottable1D<QCPViolinData>()
{
    mBrush.setColor(QColor(0, 0, 0, 80));
    mBrush.setStyle(Qt::SolidPattern);
}

QCPViolin::~QCPViolin()
{
    beginTeardown(this);
    closeFeed();
}

QCPRowsFeed<QCPViolin> QCPViolin::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return { feedChannel(), this };
}

double QCPViolin::scottBandwidth(const std::vector<double>& samples)
{
    const std::size_t count = samples.size();
    if (count < 2)
        return 0.0;
    double mean = 0.0;
    for (double value : samples)
        mean += value;
    mean /= double(count);
    double squared = 0.0;
    for (double value : samples)
        squared += (value - mean) * (value - mean);
    const double variance = squared / double(count - 1);
    if (!(variance > 0.0))
        return 0.0;
    return std::sqrt(variance) * std::pow(double(count), -0.2);
}

QCPViolin::Density QCPViolin::makeDensity(double minimum, double maximum, double bandwidth,
                                          const std::vector<double>& samples)
{
    Density density;
    density.minimum = minimum;
    density.maximum = maximum;
    if (samples.empty())
        return density;
    if (!(bandwidth > 0.0) || !std::isfinite(bandwidth))
        bandwidth = 1.0;
    density.offsets.resize(kDensityPoints);
    const double span = maximum - minimum;
    if (!(span > 0.0))
    {
        density.offsets.assign(kDensityPoints, 1.0);
        return density;
    }
    const qint64 bins = std::min<qint64>(
        65536, std::max<qint64>(1024, qint64(std::ceil(8.0 * span / bandwidth))));
    const double binWidth = span / double(bins);
    std::vector<double> counts(std::size_t(bins), 0.0);
    for (double sample : samples)
    {
        const double position = (sample - minimum) / span * double(bins);
        const qint64 index = std::clamp<qint64>(qint64(std::floor(position)), 0, bins - 1);
        counts[std::size_t(index)] += 1.0;
    }
    double peak = 0.0;
    for (int i = 0; i < kDensityPoints; ++i)
    {
        const double value = minimum + span * i / double(kDensityPoints - 1);
        double sum = 0.0;
        for (std::size_t bin = 0; bin < counts.size(); ++bin)
            if (counts[bin] > 0.0)
                sum += counts[bin] * gaussian(value, minimum + (double(bin) + 0.5) * binWidth,
                                              bandwidth);
        density.offsets[std::size_t(i)] = sum;
        peak = std::max(peak, sum);
    }
    if (peak > 0.0)
        for (double& offset : density.offsets)
            offset /= peak;
    return density;
}

std::optional<std::vector<QCPViolin::Body>> QCPViolin::bodiesOf(
    const std::vector<double>& keys, const std::vector<std::vector<double>>& samplesPerKey) const
{
    QCP_CHECK_OR_RETURN(keys.size() == samplesPerKey.size(), "violins need one sample list per key",
                        std::nullopt);
    QCP_CHECK_OR_RETURN(std::ranges::all_of(keys, [](double key) { return std::isfinite(key); }),
                        "keys must be finite", std::nullopt);
    std::vector<Body> bodies;
    for (std::size_t index = 0; index < keys.size(); ++index)
    {
        std::vector<double> samples = qcp::stats::finiteValues(samplesPerKey[index]);
        const std::optional<qcp::stats::BoxStats> stats = qcp::stats::boxStats(samples);
        if (!stats) // no finite sample, no violin
            continue;
        // The box statistics end at the whiskers; a violin reaches its outliers too.
        const auto [minimum, maximum] = std::ranges::minmax(samples);
        Body body { QCPViolinData(keys[index], minimum, stats->lowerQuartile, stats->median,
                                  stats->upperQuartile, maximum),
                    std::move(samples), { } };
        body.density = densityOf(body);
        bodies.push_back(std::move(body));
    }
    return bodies;
}

QCPViolin::Density QCPViolin::densityOf(const Body& body) const
{
    return makeDensity(body.row.minimum, body.row.maximum,
                       mBandwidth ? *mBandwidth : scottBandwidth(body.samples), body.samples);
}

void QCPViolin::rowsRemoved(double from, double to)
{
    std::erase_if(mBodies, [&](const Body& body) { return body.row.key >= from && body.row.key <= to; });
}

// Gives every row its body. The rows are the truth: one that came without samples gets an empty body.
void QCPViolin::rowsChanged()
{
    const auto byKey = [](const Body& a, const Body& b) { return a.row.key < b.row.key; };
    const auto sameRow = [](const QCPViolinData& a, const QCPViolinData& b)
    {
        return std::tie(a.key, a.minimum, a.lowerQuartile, a.median, a.upperQuartile, a.maximum)
            == std::tie(b.key, b.minimum, b.lowerQuartile, b.median, b.upperQuartile, b.maximum);
    };
    std::vector<Body> known = std::exchange(mBodies, { });
    std::ranges::move(std::exchange(mAdded, { }), std::back_inserter(known));
    std::ranges::stable_sort(known, byKey);
    auto next = known.begin();
    for (const QCPViolinData& row : currentRows())
    {
        while (next != known.end() && next->row.key < row.key)
            ++next;
        auto body = next;
        while (body != known.end() && body->row.key == row.key && !sameRow(body->row, row))
            ++body;
        if (body == known.end() || body->row.key != row.key)
        {
            mBodies.push_back({ row, { }, { } });
            continue;
        }
        std::rotate(next, body, std::next(body)); // the taken one leaves the violins of its key in order
        mBodies.push_back(std::move(*next));
        ++next;
    }
}

void QCPViolin::setData(std::vector<double> keys, std::vector<std::vector<double>> samplesPerKey)
{
    const QCPEmissionScope scope; // a slot may delete the violin
    std::optional<std::vector<Body>> bodies = bodiesOf(keys, samplesPerKey);
    if (!bodies)
        return;
    mAdded = std::move(*bodies);
    QCPPlottable1D<QCPViolinData>::setData(mAdded | std::views::transform(&Body::row));
    mAdded.clear();
}

void QCPViolin::setData(const QVector<double>& keys,
                        const std::vector<QVector<double>>& samplesPerKey)
{
    std::vector<std::vector<double>> samples;
    samples.reserve(samplesPerKey.size());
    for (const QVector<double>& row : samplesPerKey)
        samples.emplace_back(row.begin(), row.end());
    setData(std::vector<double>(keys.begin(), keys.end()), std::move(samples));
}

void QCPViolin::addData(std::vector<double> keys, std::vector<std::vector<double>> samplesPerKey)
{
    const QCPEmissionScope scope; // a slot may delete the violin
    std::optional<std::vector<Body>> bodies = bodiesOf(keys, samplesPerKey);
    if (!bodies)
        return;
    mAdded = std::move(*bodies);
    QCPPlottable1D<QCPViolinData>::addData(mAdded | std::views::transform(&Body::row));
    mAdded.clear(); // refused rows, of a source that is not owned, leave them here
}

void QCPViolin::addData(const QVector<double>& keys,
                        const std::vector<QVector<double>>& samplesPerKey)
{
    std::vector<std::vector<double>> samples;
    samples.reserve(samplesPerKey.size());
    for (const QVector<double>& row : samplesPerKey)
        samples.emplace_back(row.begin(), row.end());
    addData(std::vector<double>(keys.begin(), keys.end()), std::move(samples));
}

std::vector<double> QCPViolin::densityAt(qsizetype index) const
{
    if (index < 0 || index >= qsizetype(mBodies.size()))
        return { };
    return mBodies[std::size_t(index)].density.offsets;
}

void QCPViolin::setWidth(double width)
{
    const QCPEmissionScope scope;
    QCP_CHECK_OR_RETURN(std::isfinite(width) && width >= 0.0,
                        "a violin width must be finite and not negative");
    if (mWidth == width)
        return;
    mWidth = width;
    update();
    qcpEmit(this, mParentPlot, &QCPViolin::widthChanged, mWidth);
}

void QCPViolin::setMedian(bool enabled)
{
    const QCPEmissionScope scope;
    if (mMedian == enabled)
        return;
    mMedian = enabled;
    update();
    qcpEmit(this, mParentPlot, &QCPViolin::medianChanged, mMedian);
}

void QCPViolin::setQuartiles(bool enabled)
{
    const QCPEmissionScope scope;
    if (mQuartiles == enabled)
        return;
    mQuartiles = enabled;
    update();
    qcpEmit(this, mParentPlot, &QCPViolin::quartilesChanged, mQuartiles);
}

void QCPViolin::setBandwidth(std::optional<double> bandwidth)
{
    QCP_CHECK_OR_RETURN(!bandwidth || (std::isfinite(*bandwidth) && *bandwidth > 0.0),
                        "a bandwidth must be finite and positive");
    if (mBandwidth == bandwidth)
        return;
    mBandwidth = bandwidth;
    for (Body& body : mBodies)
        body.density = densityOf(body);
    update();
}

QCPDataSelection QCPViolin::selectTestRect(const QRectF& rect, bool onlySelectable) const
{
    QCPDataSelection result;
    if ((onlySelectable && mSelectable == QCP::stNone) || !hasRows() || !keyAxisRaw()
        || !valueAxisRaw())
        return result;
    double key1, value1, key2, value2;
    pixelsToCoords(rect.topLeft(), key1, value1);
    pixelsToCoords(rect.bottomRight(), key2, value2);
    const QCPRange keyRange(key1, key2);
    const QCPRange valueRange(value1, value2);
    const Rows rows = currentRows();
    const double half = mWidth * 0.5;
    for (auto it = rows.findBegin(keyRange.lower - half, false);
         it != rows.findEnd(keyRange.upper + half, false); ++it)
    {
        const QCPViolinData row = *it;
        if (row.key + half < keyRange.lower || row.key - half > keyRange.upper)
            continue;
        if (row.maximum >= valueRange.lower && row.minimum <= valueRange.upper)
            result.addDataRange(QCPDataRange(it.index(), it.index() + 1), false);
    }
    result.simplify();
    return result;
}

QCPRange QCPViolin::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    QCPRange range = currentRows().keyRange(foundRange, inSignDomain);
    if (foundRange)
    {
        const double half = mWidth * 0.5;
        if (inSignDomain != QCP::sdPositive || range.lower - half > 0)
            range.lower -= half;
        if (inSignDomain != QCP::sdNegative || range.upper + half < 0)
            range.upper += half;
    }
    return range;
}

QCPRange QCPViolin::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                  const QCPRange& inKeyRange) const
{
    return currentRows().valueRange(foundRange, inSignDomain, inKeyRange);
}

namespace
{
double densityOffsetAt(const std::vector<double>& offsets, double minimum, double maximum,
                       double value)
{
    if (offsets.empty())
        return 0.0;
    const double span = maximum - minimum;
    if (!(span > 0.0))
        return offsets.front();
    const double position = std::clamp((value - minimum) / span, 0.0, 1.0)
        * double(offsets.size() - 1);
    const std::size_t lower = std::size_t(std::floor(position));
    const std::size_t upper = std::min(lower + 1, offsets.size() - 1);
    const double t = position - double(lower);
    return offsets[lower] + (offsets[upper] - offsets[lower]) * t;
}
} // namespace

void QCPViolin::draw(QCPDrawContext& context) const
{
    if (!hasRows() || !keyAxisRaw() || !valueAxisRaw())
        return;
    const Rows rows = currentRows();
    for (auto it = rows.begin(); it != rows.end(); ++it)
    {
        const QCPViolinData row = *it;
        if (!std::isfinite(row.key) || !std::isfinite(row.minimum) || !std::isfinite(row.maximum))
            continue;
        const std::size_t rowIndex = std::size_t(it.index());
        if (rowIndex >= mBodies.size() || mBodies[rowIndex].density.offsets.empty())
            continue;
        const Density& density = mBodies[rowIndex].density;
        const double half = mWidth * 0.5;
        const double span = density.maximum - density.minimum;
        std::vector<QCP::Position> points;
        points.reserve(std::size_t(2 * kDensityPoints));
        for (int i = 0; i < kDensityPoints; ++i)
        {
            const double value = density.minimum + span * i / double(kDensityPoints - 1);
            const double offset = density.offsets[std::size_t(i)] * half;
            points.push_back(QCP::Data { row.key + offset, value });
        }
        for (int i = kDensityPoints - 1; i >= 0; --i)
        {
            const double value = density.minimum + span * i / double(kDensityPoints - 1);
            const double offset = density.offsets[std::size_t(i)] * half;
            points.push_back(QCP::Data { row.key - offset, value });
        }
        const bool selectedRow = selected() && selection().contains(it.index());
        QBrush brush = mBrush;
        QPen pen = mPen;
        if (selectedRow && mSelectionDecorator)
        {
            pen = mSelectionDecorator->pen();
            if (mSelectionDecorator->brush().style() != Qt::NoBrush)
                brush = mSelectionDecorator->brush();
        }
        context.setDataIndex(it.index());
        context.polygon(std::span<const QCP::Position>(points), pen, brush);
        if (mMedian)
        {
            const double offset = densityOffsetAt(density.offsets, density.minimum, density.maximum,
                                                  row.median)
                * half;
            context.line(QCP::Data { row.key - offset, row.median },
                         QCP::Data { row.key + offset, row.median }, mPen);
        }
        if (mQuartiles)
            for (double value : { row.lowerQuartile, row.upperQuartile })
            {
                const double offset = densityOffsetAt(density.offsets, density.minimum,
                                                      density.maximum, value)
                    * half;
                context.line(QCP::Data { row.key - offset, value },
                             QCP::Data { row.key + offset, value }, mPen);
            }
    }
    context.setDataIndex(-1);
}

void QCPViolin::drawLegendIcon(QCPDrawContext& icon) const
{
    const QCP::Position points[] = {
        QCP::AxisRatio { 0.5, 0.15 }, QCP::AxisRatio { 0.8, 0.35 },
        QCP::AxisRatio { 0.7, 0.5 },  QCP::AxisRatio { 0.8, 0.65 },
        QCP::AxisRatio { 0.5, 0.85 }, QCP::AxisRatio { 0.2, 0.65 },
        QCP::AxisRatio { 0.3, 0.5 },  QCP::AxisRatio { 0.2, 0.35 },
    };
    icon.polygon(std::span<const QCP::Position>(points, 8), mPen, mBrush);
}
