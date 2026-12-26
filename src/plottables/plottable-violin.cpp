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

double QCPViolin::scottBandwidth(const QVector<double>& samples)
{
    const qsizetype count = samples.size();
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
                                          const QVector<double>& samples)
{
    Density density;
    density.minimum = minimum;
    density.maximum = maximum;
    if (samples.isEmpty())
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

bool QCPViolin::collectRows(const std::vector<double>& keys,
                            const std::vector<std::vector<double>>& samplesPerKey,
                            std::vector<QCPViolinData>& rows,
                            std::vector<RowSamples>& samples) const
{
    QCP_CHECK_OR_RETURN(keys.size() == samplesPerKey.size(),
                        "violins need one sample list per key", false);
    QCP_CHECK_OR_RETURN(std::all_of(keys.begin(), keys.end(),
                                    [](double key) { return std::isfinite(key); }),
                        "keys must be finite", false);
    for (std::size_t index = 0; index < keys.size(); ++index)
    {
        const std::vector<double> finite = qcp::stats::finiteValues(samplesPerKey[index]);
        if (finite.empty())
            continue;
        const std::optional<qcp::stats::BoxStats> stats = qcp::stats::boxStats(finite);
        if (!stats)
            continue;
        const double key = keys[index];
        rows.push_back(QCPViolinData(key, stats->minimum, stats->lowerQuartile, stats->median,
                                     stats->upperQuartile, stats->maximum));
        samples.push_back(RowSamples { key, QVector<double>(finite.begin(), finite.end()) });
    }
    return true;
}

void QCPViolin::syncSamplesToRows()
{
    const Rows rows = currentRows();
    std::vector<RowSamples> aligned;
    aligned.reserve(std::size_t(rows.size()));
    std::size_t source = 0;
    for (auto it = rows.begin(); it != rows.end(); ++it)
    {
        const double key = it->key;
        while (source < mRowSamples.size() && mRowSamples[source].key < key)
            ++source;
        if (source < mRowSamples.size() && mRowSamples[source].key == key)
        {
            aligned.push_back(std::move(mRowSamples[source]));
            ++source;
        }
        else
            aligned.push_back(RowSamples { key, { } });
    }
    mRowSamples = std::move(aligned);
}

void QCPViolin::rebuildDensities()
{
    syncSamplesToRows();
    mDensities.clear();
    const Rows rows = currentRows();
    mDensities.reserve(std::size_t(rows.size()));
    std::size_t index = 0;
    for (auto it = rows.begin(); it != rows.end(); ++it, ++index)
    {
        const QCPViolinData& row = *it;
        const QVector<double>& samples = mRowSamples[index].values;
        Density density;
        if (!samples.isEmpty() && std::isfinite(row.minimum) && std::isfinite(row.maximum))
        {
            const double bandwidth = mBandwidth ? *mBandwidth : scottBandwidth(samples);
            density = makeDensity(row.minimum, row.maximum, bandwidth, samples);
        }
        mDensities.push_back(std::move(density));
    }
}

void QCPViolin::rowsChanged()
{
    rebuildDensities();
}

void QCPViolin::setData(std::vector<double> keys, std::vector<std::vector<double>> samplesPerKey)
{
    std::vector<QCPViolinData> rows;
    std::vector<RowSamples> samples;
    if (!collectRows(keys, samplesPerKey, rows, samples))
        return;
    std::vector<std::size_t> order(rows.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) { return rows[a].key < rows[b].key; });
    std::vector<QCPViolinData> sortedRows;
    std::vector<RowSamples> sortedSamples;
    sortedRows.reserve(rows.size());
    sortedSamples.reserve(samples.size());
    for (std::size_t i : order)
    {
        sortedRows.push_back(rows[i]);
        sortedSamples.push_back(samples[i]);
    }
    mRowSamples = std::move(sortedSamples);
    QCPPlottable1D<QCPViolinData>::setData(sortedRows, true);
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
    std::vector<QCPViolinData> addedRows;
    std::vector<RowSamples> addedSamples;
    if (!collectRows(keys, samplesPerKey, addedRows, addedSamples))
        return;
    std::vector<std::size_t> order(addedRows.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) { return addedRows[a].key < addedRows[b].key; });
    std::vector<QCPViolinData> sortedAddedRows;
    std::vector<RowSamples> sortedAddedSamples;
    for (std::size_t i : order)
    {
        sortedAddedRows.push_back(addedRows[i]);
        sortedAddedSamples.push_back(addedSamples[i]);
    }
    std::vector<QCPViolinData> oldRows;
    const Rows rows = currentRows();
    oldRows.reserve(std::size_t(rows.size()));
    for (const QCPViolinData& row : rows)
        oldRows.push_back(row);
    std::vector<QCPViolinData> allRows;
    std::vector<RowSamples> allSamples;
    allRows.reserve(oldRows.size() + sortedAddedRows.size());
    allSamples.reserve(mRowSamples.size() + sortedAddedSamples.size());
    std::size_t old = 0, added = 0;
    while (old < oldRows.size() || added < sortedAddedRows.size())
    {
        if (added >= sortedAddedRows.size()
            || (old < oldRows.size() && oldRows[old].key <= sortedAddedRows[added].key))
        {
            allRows.push_back(oldRows[old]);
            if (old < mRowSamples.size())
                allSamples.push_back(mRowSamples[old]);
            ++old;
        }
        else
        {
            allRows.push_back(sortedAddedRows[added]);
            allSamples.push_back(sortedAddedSamples[added]);
            ++added;
        }
    }
    mRowSamples = std::move(allSamples);
    QCPPlottable1D<QCPViolinData>::setData(allRows, true);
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
    if (index < 0 || index >= dataCount() || std::size_t(index) >= mDensities.size())
        return { };
    return mDensities[std::size_t(index)].offsets;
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
    rebuildDensities();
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
        if (rowIndex >= mDensities.size() || mDensities[rowIndex].offsets.empty())
            continue;
        const Density& density = mDensities[rowIndex];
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
