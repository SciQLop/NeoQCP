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
#include <limits>
#include <span>

namespace
{
constexpr double kLimits = 1e300;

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

QCPViolin::Density QCPViolin::makeDensity(double minimum, double maximum, double bandwidth,
                                          const std::vector<double>& samples)
{
    Density density;
    density.minimum = minimum;
    density.maximum = maximum;
    density.offsets.resize(kDensityPoints);
    if (samples.empty())
        return density;
    if (!(bandwidth > 0.0) || !std::isfinite(bandwidth))
        bandwidth = 1.0;
    double peak = 0.0;
    const double span = maximum - minimum;
    for (int i = 0; i < kDensityPoints; ++i)
    {
        const double value = minimum + span * i / double(kDensityPoints - 1);
        double sum = 0.0;
        for (double sample : samples)
            sum += gaussian(value, sample, bandwidth);
        density.offsets[std::size_t(i)] = sum;
        peak = std::max(peak, sum);
    }
    if (peak > 0.0)
        for (double& offset : density.offsets)
            offset /= peak;
    return density;
}

bool QCPViolin::prepareRows(const std::vector<double>& keys,
                            const std::vector<std::vector<double>>& samplesPerKey,
                            std::vector<QCPViolinData>& rows, std::map<double, Density>& densities,
                            std::map<double, std::vector<double>>& samples) const
{
    QCP_CHECK_OR_RETURN(keys.size() == samplesPerKey.size(),
                        "violins need one sample list per key", false);
    QCP_CHECK_OR_RETURN(std::all_of(keys.begin(), keys.end(),
                                    [](double key) { return std::isfinite(key); }),
                        "keys must be finite", false);
    for (std::size_t index = 0; index < keys.size(); ++index)
    {
        std::vector<double> finite = qcp::stats::finiteValues(samplesPerKey[index]);
        if (finite.empty())
            continue;
        const std::optional<qcp::stats::BoxStats> stats = qcp::stats::boxStats(finite);
        if (!stats)
            continue;
        const double key = keys[index];
        rows.push_back(QCPViolinData(key, stats->minimum, stats->lowerQuartile, stats->median,
                                     stats->upperQuartile, stats->maximum));
        double bandwidth = 0.0;
        if (mBandwidth)
            bandwidth = *mBandwidth;
        else
        {
            double mean = 0.0;
            for (double value : finite)
                mean += value;
            mean /= double(finite.size());
            double variance = 0.0;
            for (double value : finite)
                variance += (value - mean) * (value - mean);
            variance /= double(finite.size());
            bandwidth = 1.06 * std::sqrt(variance) * std::pow(double(finite.size()), -0.2);
        }
        densities[key] = makeDensity(stats->minimum, stats->maximum, bandwidth, finite);
        samples[key] = std::move(finite);
    }
    return true;
}

QCPViolin::Density QCPViolin::densityOf(const QCPViolinData& row) const
{
    if (const auto it = mDensities.find(row.key); it != mDensities.end())
        return it->second;
    Density density;
    density.minimum = row.minimum;
    density.maximum = row.maximum;
    density.offsets.resize(kDensityPoints);
    double sigma = (row.upperQuartile - row.lowerQuartile) / 1.349;
    if (!(sigma > 0.0))
        sigma = (row.maximum - row.minimum) / 4.0;
    if (!(sigma > 0.0))
        sigma = 1.0;
    const double span = row.maximum - row.minimum;
    double peak = 0.0;
    for (int i = 0; i < kDensityPoints; ++i)
    {
        const double value = row.minimum + span * i / double(kDensityPoints - 1);
        const double sum = gaussian(value, row.median, sigma);
        density.offsets[std::size_t(i)] = sum;
        peak = std::max(peak, sum);
    }
    if (peak > 0.0)
        for (double& offset : density.offsets)
            offset /= peak;
    return density;
}

void QCPViolin::recomputeDensities()
{
    mDensities.clear();
    const Rows rows = currentRows();
    for (const QCPViolinData& row : rows)
    {
        const auto it = mSamples.find(row.key);
        if (it == mSamples.end())
            continue;
        double bandwidth = 0.0;
        if (mBandwidth)
            bandwidth = *mBandwidth;
        else
        {
            double mean = 0.0;
            for (double value : it->second)
                mean += value;
            mean /= double(it->second.size());
            double variance = 0.0;
            for (double value : it->second)
                variance += (value - mean) * (value - mean);
            variance /= double(it->second.size());
            bandwidth = 1.06 * std::sqrt(variance) * std::pow(double(it->second.size()), -0.2);
        }
        mDensities[row.key] = makeDensity(row.minimum, row.maximum, bandwidth, it->second);
    }
}

void QCPViolin::setData(std::vector<double> keys, std::vector<std::vector<double>> samplesPerKey)
{
    std::vector<QCPViolinData> rows;
    std::map<double, Density> densities;
    std::map<double, std::vector<double>> samples;
    QCP_CHECK_OR_RETURN(prepareRows(keys, samplesPerKey, rows, densities, samples),
                        "the data was refused", );
    QCPPlottable1D<QCPViolinData>::setData(rows);
    mDensities = std::move(densities);
    mSamples = std::move(samples);
    update();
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
    std::vector<QCPViolinData> rows;
    std::map<double, Density> densities;
    std::map<double, std::vector<double>> samples;
    QCP_CHECK_OR_RETURN(prepareRows(keys, samplesPerKey, rows, densities, samples),
                        "the data was refused", );
    QCPPlottable1D<QCPViolinData>::addData(rows);
    for (auto& [key, density] : densities)
        mDensities[key] = std::move(density);
    for (auto& [key, values] : samples)
        mSamples[key] = std::move(values);
    update();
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
    if (index < 0 || index >= dataCount())
        return { };
    return densityOf(at(index)).offsets;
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
    recomputeDensities();
    update();
}

void QCPViolin::rowsRemoved(double from, double to)
{
    if (from <= -kLimits && to >= kLimits)
    {
        mDensities.clear();
        mSamples.clear();
        return;
    }
    for (auto it = mDensities.lower_bound(from); it != mDensities.end() && it->first <= to;)
        it = mDensities.erase(it);
    for (auto it = mSamples.lower_bound(from); it != mSamples.end() && it->first <= to;)
        it = mSamples.erase(it);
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
        const Density density = densityOf(row);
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
