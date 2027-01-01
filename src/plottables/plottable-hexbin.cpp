/***************************************************************************
**                                                                        **
**  NeoQCP                                                                **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
****************************************************************************/

#include "plottable-hexbin.h"

#include "../axis/axis.h"
#include "../coords.h"
#include "../core.h"
#include "../datasource/datasource-ops.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include "../misuse.h"
#include "../painting/draw-context.h"
#include "box-stats.h"

#include <QPointer>
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <vector>

namespace
{
struct HexKey
{
    int lattice = 0;
    long long column = 0;
    long long row = 0;
    bool operator==(const HexKey&) const = default;
};

struct HexKeyHash
{
    std::size_t operator()(const HexKey& key) const noexcept
    {
        std::size_t seed = std::hash<int> { }(key.lattice);
        seed ^= std::hash<long long> { }(key.column) + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
        seed ^= std::hash<long long> { }(key.row) + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
        return seed;
    }
};

struct Accum
{
    qsizetype count = 0;
    qsizetype finiteValues = 0;
    double sum = 0;
    double least = std::numeric_limits<double>::infinity();
    double most = -std::numeric_limits<double>::infinity();
    std::vector<double> values; // for the median only

    void add(double value, QCP::Reduce reduce)
    {
        ++finiteValues;
        sum += value;
        least = std::min(least, value);
        most = std::max(most, value);
        if (reduce == QCP::Reduce::Median)
            values.push_back(value);
    }

    [[nodiscard]] double reduced(QCP::Reduce reduce)
    {
        if (reduce == QCP::Reduce::Count)
            return double(count);
        if (finiteValues == 0)
            return std::numeric_limits<double>::quiet_NaN();
        switch (reduce)
        {
            case QCP::Reduce::Sum: return sum;
            case QCP::Reduce::Minimum: return least;
            case QCP::Reduce::Maximum: return most;
            case QCP::Reduce::Median:
                std::ranges::sort(values);
                return qcp::stats::quantileOfSorted(values, 0.5);
            default: return sum / double(finiteValues);
        }
    }
};

double scaleExtent(const QCPScale& scale, const QCPRange& range)
{
    const double span = std::abs(scale.toScale(range.upper) - scale.toScale(range.lower));
    return std::isfinite(span) && span > 0.0 ? span : 0.0;
}
} // namespace

QCPHexbin::QCPHexbin() : QCPColorMapped(true), mPipeline(nullptr, this), mRenderer(this)
{
    colorMappingChanged();
    connect(&mPipeline, &QCPHexbinPipeline::finished, this,
            [this](uint64_t generation)
            {
                const QCPEmissionScope scope; // a slot may delete the hexbin
                fitRequestedRange();
                mRenderer.invalidateMapImage();
                update();
                qcpEmit(this, mParentPlot, &QCPHexbin::histogramReady);
                if (generation >= mDataGeneration && !mDataAnnounced)
                {
                    mDataAnnounced = true;
                    emitDataCommitted();
                }
            });
    connect(&mPipeline, &QCPHexbinPipeline::busyChanged, this,
            [this](bool) { updateEffectiveBusy(); });
}

QCPHexbin::~QCPHexbin()
{
    beginTeardown(this);
    closeFeed();
    beginPartsFreed<QCPHexbin>();
    mPipeline.retire();
    mDataSource.reset();
}

void QCPHexbin::retireParts()
{
    mPipeline.retire();
    QCPPlottable::retireParts();
}

QCPHexbinFeed QCPHexbin::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, QCPHexbinFeed());
    return QCPHexbinFeed(feedChannel(), this);
}

QCPHexbinFeed::QCPHexbinFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, QCPHexbin* hexbin)
        : QCPDataFeed(std::move(channel), hexbin)
{
}

void QCPHexbinFeed::setDataSource(std::shared_ptr<QCPDataSource> source) const
{
    qcp::detail::post<QCPHexbin>(
        *this,
        [source = std::move(source)](QCPHexbin& hexbin) mutable
        { hexbin.setDataSource(std::move(source)); },
        std::source_location::current());
}

void QCPHexbin::setData(std::vector<double> keys, std::vector<double> values)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values), "keys and values have different sizes");
    setDataSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), std::move(values)));
}

void QCPHexbin::setData(std::vector<double> keys, std::vector<double> values,
                        std::vector<double> third)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values, third),
                        "keys, values and the third column have different sizes");
    setDataSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::move(keys), qcp::detail::listOf(std::move(values), std::move(third))));
}

void QCPHexbin::setDataSource(std::unique_ptr<QCPDataSource> source)
{
    setDataSource(std::shared_ptr<QCPDataSource>(std::move(source)));
}

void QCPHexbin::setDataSource(std::shared_ptr<QCPDataSource> source)
{
    QCP_CHECK_OR_RETURN(!source || source->columnCount() == 1 || source->columnCount() == 2,
                        "a hexbin reads x, y and an optional third column", );
    update();
    mDataSource = std::move(source);
    invalidateBoundsCache();
    installTransform();
    const QPointer<QCPHexbin> alive(this);
    mPipeline.setSource(mDataSource);
    if (!alive)
        return;
    mDataGeneration = mPipeline.currentGeneration();
    mDataAnnounced = false;
    mShapeSettled = false;
}

QCPDataSourceOps<QCPHexbin, const QCPDataSource> QCPHexbin::dataSource() const
{
    return QCPDataSourceOps<QCPHexbin, const QCPDataSource>(
        const_cast<QCPHexbin*>(this),
        [](const QCPHexbin& hexbin) -> const QCPDataSource* { return hexbin.mDataSource.get(); });
}

void QCPHexbin::setColumns(int columns)
{
    QCP_CHECK_OR_RETURN(columns > 0, "a hexbin needs at least one column");
    if (columns == mColumns)
        return;
    const QCPEmissionScope scope;
    update();
    mColumns = columns;
    refreshBinning();
    qcpEmit(this, mParentPlot, &QCPHexbin::columnsChanged, mColumns);
}

void QCPHexbin::setReduce(QCP::Reduce reduce)
{
    if (reduce == mReduce)
        return;
    const QCPEmissionScope scope;
    update();
    mReduce = reduce;
    if (mFittedRange && !rangeWasSetSince(*mFittedRange))
        mRangeToReplace = dataRange(); // other numbers: the colours fit them when the bins are there
    refreshBinning();
    qcpEmit(this, mParentPlot, &QCPHexbin::reduceChanged, mReduce);
}

void QCPHexbin::setMinimumCount(int minimumCount)
{
    QCP_CHECK_OR_RETURN(minimumCount >= 0, "a hexbin minimum count cannot be negative");
    if (minimumCount == mMinimumCount)
        return;
    const QCPEmissionScope scope;
    update();
    mMinimumCount = minimumCount;
    if (mFittedRange && !rangeWasSetSince(*mFittedRange))
        rescaleDataRange();
    qcpEmit(this, mParentPlot, &QCPHexbin::minimumCountChanged, mMinimumCount);
}

QCPHexbin::Layout QCPHexbin::captureLayout() const
{
    Layout layout;
    QCPAxis* key = keyAxisRaw();
    QCPAxis* value = valueAxisRaw();
    if (!key || !value)
        return layout;
    const QCPAxisRect* rect = key->axisRect().get();
    if (!rect || rect != value->axisRect().get())
        return layout;
    const double width = rect->width();
    const double height = rect->height();
    if (!(width > 0.0) || !(height > 0.0) || !std::isfinite(width) || !std::isfinite(height))
        return layout;
    layout.keyScale = key->scale();
    layout.valueScale = value->scale();
    const double keyLength = key->orientation() == Qt::Vertical ? height : width;
    const double valueLength = value->orientation() == Qt::Vertical ? height : width;
    const double keyMargin = qMax(0.0, key->rescaleMargin());
    const double valueMargin = qMax(0.0, value->rescaleMargin());
    layout.keyPixels = keyLength / (1.0 + 2.0 * keyMargin);
    layout.valuePixels = valueLength / (1.0 + 2.0 * valueMargin);
    if (!(layout.keyPixels > 0.0) || !(layout.valuePixels > 0.0)
        || !std::isfinite(layout.keyPixels) || !std::isfinite(layout.valuePixels))
        return layout;
    layout.keyFallbackSpan = scaleExtent(layout.keyScale, key->range());
    if (!(layout.keyFallbackSpan > 0.0))
        layout.keyFallbackSpan = 1.0;
    layout.valueFallbackSpan = scaleExtent(layout.valueScale, value->range());
    if (!(layout.valueFallbackSpan > 0.0))
        layout.valueFallbackSpan = 1.0;
    layout.columns = mColumns;
    layout.reduce = mReduce;
    layout.valid = true;
    return layout;
}

bool QCPHexbin::latticeIndex(double value, long long& index)
{
    // A pixel offset this far out is no lattice site: keep llround inside its domain.
    constexpr double limit = 9.0e18;
    if (!std::isfinite(value) || value < -limit || value > limit)
        return false;
    index = std::llround(value);
    return true;
}

std::shared_ptr<QCPHexbinGrid> QCPHexbin::binHexagons(const QCPDataSource& source,
                                                      const Layout& layout)
{
    auto grid = std::make_shared<QCPHexbinGrid>();
    if (!layout.valid || source.empty())
        return grid;
    const bool keyLog = layout.keyScale.isLog();
    const bool valueLog = layout.valueScale.isLog();
    const qsizetype rows = source.size();
    struct Bounds
    {
        double low = std::numeric_limits<double>::infinity();
        double high = -std::numeric_limits<double>::infinity();
        double posLow = std::numeric_limits<double>::infinity();
        double posHigh = -std::numeric_limits<double>::infinity();
        double negLow = std::numeric_limits<double>::infinity();
        double negHigh = -std::numeric_limits<double>::infinity();
        bool has = false;
        bool hasPos = false;
        bool hasNeg = false;
    };
    Bounds keyBounds, valueBounds;
    const auto addBounds = [](Bounds& bounds, double value, const QCPScale& scale, bool log)
    {
        if (log)
        {
            if (value > 0.0)
            {
                const double s = scale.toScale(value);
                if (!std::isfinite(s))
                    return;
                bounds.posLow = std::min(bounds.posLow, s);
                bounds.posHigh = std::max(bounds.posHigh, s);
                bounds.hasPos = true;
            }
            else if (value < 0.0)
            {
                const double s = scale.toScale(value);
                if (!std::isfinite(s))
                    return;
                bounds.negLow = std::min(bounds.negLow, s);
                bounds.negHigh = std::max(bounds.negHigh, s);
                bounds.hasNeg = true;
            }
            return;
        }
        const double s = scale.toScale(value);
        if (!std::isfinite(s))
            return;
        bounds.low = std::min(bounds.low, s);
        bounds.high = std::max(bounds.high, s);
        bounds.has = true;
    };
    for (qsizetype i = 0; i < rows; ++i)
    {
        const double key = source.keyAt(i);
        const double value = source.valueAt(0, i);
        if (!std::isfinite(key) || !std::isfinite(value))
            continue;
        addBounds(keyBounds, key, layout.keyScale, keyLog);
        addBounds(valueBounds, value, layout.valueScale, valueLog);
    }
    const auto chooseBounds = [](const Bounds& bounds, bool log, double& sign, double& low,
                                 double& high) -> bool
    {
        if (!log)
        {
            if (!bounds.has)
                return false;
            low = bounds.low;
            high = bounds.high;
            return true;
        }
        if (bounds.hasPos)
        {
            sign = 1.0;
            low = bounds.posLow;
            high = bounds.posHigh;
            return true;
        }
        if (bounds.hasNeg)
        {
            sign = -1.0;
            low = bounds.negLow;
            high = bounds.negHigh;
            return true;
        }
        return false;
    };
    double keySign = 1.0, valueSign = 1.0;
    double keyMin = 0.0, keyMax = 0.0, valueMin = 0.0, valueMax = 0.0;
    if (!chooseBounds(keyBounds, keyLog, keySign, keyMin, keyMax)
        || !chooseBounds(valueBounds, valueLog, valueSign, valueMin, valueMax))
        return grid;
    double keySpan = keyMax - keyMin;
    if (!(keySpan > 0.0) || !std::isfinite(keySpan))
        keySpan = layout.keyFallbackSpan;
    double valueSpan = valueMax - valueMin;
    if (!(valueSpan > 0.0) || !std::isfinite(valueSpan))
        valueSpan = layout.valueFallbackSpan;
    if (!(keySpan > 0.0) || !(valueSpan > 0.0) || !std::isfinite(keySpan)
        || !std::isfinite(valueSpan))
        return grid;
    const double width = layout.keyPixels / double(layout.columns);
    if (!(width > 0.0) || !std::isfinite(width))
        return grid;
    const double height = std::sqrt(3.0) * width;
    const double radius = width / std::sqrt(3.0);
    const double x0 = 0.0;
    const double y0 = 0.0;
    const auto toGrid = [](double value, const QCPScale& scale, bool log, double sign,
                           double low, double span, double pixels, double& out) -> bool
    {
        if (!std::isfinite(value) || (log && value * sign <= 0.0))
            return false;
        const double s = scale.toScale(value);
        if (!std::isfinite(s))
            return false;
        const double fraction = (s - low) / span;
        if (!std::isfinite(fraction))
            return false;
        out = fraction * pixels;
        return std::isfinite(out);
    };
    const auto toData = [&](double gx, double gy) -> QPointF
    {
        const double keyS = keyMin + gx / layout.keyPixels * keySpan;
        const double valueS = valueMin + gy / layout.valuePixels * valueSpan;
        if (!std::isfinite(keyS) || !std::isfinite(valueS))
            return { qQNaN(), qQNaN() };
        const double key = (keyLog ? keySign : 1.0) * layout.keyScale.fromScale(keyS);
        const double value = (valueLog ? valueSign : 1.0) * layout.valueScale.fromScale(valueS);
        return { key, value };
    };
    const bool hasThird = source.columnCount() >= 2;
    std::unordered_map<HexKey, Accum, HexKeyHash> accum;
    for (qsizetype i = 0; i < rows; ++i)
    {
        const double key = source.keyAt(i);
        const double value = source.valueAt(0, i);
        if (!std::isfinite(key) || !std::isfinite(value))
            continue;
        double gx = 0.0, gy = 0.0;
        if (!toGrid(key, layout.keyScale, keyLog, keySign, keyMin, keySpan, layout.keyPixels, gx)
            || !toGrid(value, layout.valueScale, valueLog, valueSign, valueMin, valueSpan,
                       layout.valuePixels, gy))
            continue;
        long long columnA = 0, rowA = 0, columnB = 0, rowB = 0;
        if (!latticeIndex((gx - x0) / width, columnA)
            || !latticeIndex((gy - y0) / height, rowA)
            || !latticeIndex((gx - x0 - width * 0.5) / width, columnB)
            || !latticeIndex((gy - y0 - height * 0.5) / height, rowB))
            continue;
        const double centreAx = x0 + double(columnA) * width;
        const double centreAy = y0 + double(rowA) * height;
        const double centreBx = x0 + (double(columnB) + 0.5) * width;
        const double centreBy = y0 + (double(rowB) + 0.5) * height;
        const double distanceA
            = (gx - centreAx) * (gx - centreAx) + (gy - centreAy) * (gy - centreAy);
        const double distanceB
            = (gx - centreBx) * (gx - centreBx) + (gy - centreBy) * (gy - centreBy);
        HexKey hex;
        if (distanceA <= distanceB)
            hex = HexKey { 0, columnA, rowA };
        else
            hex = HexKey { 1, columnB, rowB };
        Accum& cell = accum[hex];
        ++cell.count;
        if (hasThird)
        {
            const double third = source.valueAt(1, i);
            if (std::isfinite(third))
                cell.add(third, layout.reduce);
        }
    }
    grid->cells.reserve(accum.size());
    for (auto& [hex, cell] : accum)
    {
        const double centreX = x0 + (hex.lattice == 0 ? double(hex.column) : double(hex.column) + 0.5) * width;
        const double centreY = y0 + (hex.lattice == 0 ? double(hex.row) : double(hex.row) + 0.5) * height;
        const QPointF centreData = toData(centreX, centreY);
        if (!std::isfinite(centreData.x()) || !std::isfinite(centreData.y()))
            continue;
        QCPHexbinCell bin;
        bin.centre = centreData;
        bin.count = double(cell.count);
        bin.value = cell.reduced(hasThird ? layout.reduce : QCP::Reduce::Count);
        for (int corner = 0; corner < 6; ++corner)
        {
            const double angle = (30.0 + 60.0 * corner) * M_PI / 180.0;
            const QPointF vertex = toData(centreX + radius * std::cos(angle),
                                          centreY + radius * std::sin(angle));
            if (std::isfinite(vertex.x()) && std::isfinite(vertex.y()))
                bin.polygon << vertex;
        }
        if (bin.polygon.size() != 6)
            continue;
        grid->cells.push_back(std::move(bin));
    }
    std::stable_sort(grid->cells.begin(), grid->cells.end(),
                     [](const QCPHexbinCell& a, const QCPHexbinCell& b)
                     {
                         if (a.centre.x() != b.centre.x())
                             return a.centre.x() < b.centre.x();
                         return a.centre.y() < b.centre.y();
                     });
    return grid;
}

void QCPHexbin::installTransform()
{
    const Layout layout = captureLayout();
    mBinnedLayout = layout;
    if (!layout.valid)
        mShapeSettled = false; // no bins without a size: the first drawing asks again
    mPipeline.setTransform(TransformKind::ViewportIndependent,
        [layout](const QCPDataSource& source, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPHexbinGrid> { return QCPHexbin::binHexagons(source, layout); });
}

void QCPHexbin::refreshBinning()
{
    installTransform();
    if (mDataSource)
        mPipeline.onDataChanged();
}

void QCPHexbin::followAxisScales()
{
    disconnect(mKeyScaleLink);
    disconnect(mValueScaleLink);
    if (keyAxisRaw())
        mKeyScaleLink = connect(keyAxisRaw(), &QCPAxis::scaleChanged, this,
                                &QCPHexbin::refreshBinning);
    if (valueAxisRaw())
        mValueScaleLink = connect(valueAxisRaw(), &QCPAxis::scaleChanged, this,
                                  &QCPHexbin::refreshBinning);
}

void QCPHexbin::systemDidChange()
{
    followAxisScales();
    mShapeSettled = false; // regular in the new rect too
    if (mDataSource)
        refreshBinning();
    else
        installTransform();
}

void QCPHexbin::didLeavePlot()
{
    disconnect(mKeyScaleLink);
    disconnect(mValueScaleLink);
}

QCPRange QCPHexbin::colorDataBounds(bool& found) const
{
    found = false;
    const auto* grid = mPipeline.result();
    if (!grid)
        return {};
    double lower = std::numeric_limits<double>::infinity();
    double upper = -std::numeric_limits<double>::infinity();
    for (const QCPHexbinCell& cell : grid->cells)
    {
        if (cell.count < double(mMinimumCount) || !std::isfinite(cell.value))
            continue;
        lower = std::min(lower, cell.value);
        upper = std::max(upper, cell.value);
    }
    found = lower <= upper;
    return found ? QCPRange(lower, upper) : QCPRange();
}

void QCPHexbin::rescaleDataRange()
{
    mRangeToReplace = dataRange();
    if (mPipeline.result() && !mPipeline.isBusy())
        fitRequestedRange();
}

// A fit asked for before the hexbin was in a plot replaces what the scale brought, too.
void QCPHexbin::didJoinRectScale()
{
    if (mRangeToReplace && !mDataRangeChosen)
        mRangeToReplace = dataRange();
}

// A log scale moves a bound off zero by itself: nobody set that range.
bool QCPHexbin::rangeWasSetSince(const QCPRange& range) const
{
    return dataRange() != range && dataRange() != range.sanitizedForLogScale();
}

// The range asked for before the bins were there. One set meanwhile stays. The request holds until the
// hexagons have their shape and its bins are there, since that counts again.
void QCPHexbin::fitRequestedRange()
{
    if (!mRangeToReplace)
        return;
    if (rangeWasSetSince(*std::exchange(mRangeToReplace, std::nullopt)))
        return;
    QCPColorMapped::rescaleDataRange();
    mFittedRange = dataRange();
    if (!mShapeSettled || mPipeline.isBusy())
        mRangeToReplace = dataRange();
}

bool QCPHexbin::hasTheShapeOf(const Layout& layout) const
{
    return mBinnedLayout.valid && mBinnedLayout.keyPixels == layout.keyPixels
        && mBinnedLayout.valuePixels == layout.valuePixels;
}

// Hexagons are regular in the rect they are first drawn in. Data often come before the plot is shown,
// when its rect has another size or none, so the first drawing bins again where the size differs.
void QCPHexbin::settleShape()
{
    const Layout layout = captureLayout();
    if (mShapeSettled || !layout.valid)
        return;
    mShapeSettled = true;
    if (!hasTheShapeOf(layout))
        refreshBinning();
    else if (!mPipeline.isBusy())
        mRangeToReplace.reset();
}

// Binning emits busyChanged at once, and nothing may emit during a paint.
void QCPHexbin::queueSettleShape()
{
    if (std::exchange(mSettleQueued, true))
        return;
    QMetaObject::invokeMethod(this, [this] {
        mSettleQueued = false;
        settleShape();
    }, Qt::QueuedConnection);
}

void QCPHexbin::colorMappingChanged()
{
    applyColorMapping(mRenderer);
}

void QCPHexbin::invalidateBoundsCache() const
{
    for (auto& row : mBoundsCache)
        for (auto& entry : row)
            entry.valid = false;
}

bool QCPHexbin::cachedBounds(QCPRange& keys, QCPRange& values, bool keyPositiveOnly,
                             bool valuePositiveOnly) const
{
    auto& entry = mBoundsCache[keyPositiveOnly ? 1 : 0][valuePositiveOnly ? 1 : 0];
    if (!entry.valid)
    {
        entry.valid = true;
        entry.found = false;
        double keyLow = std::numeric_limits<double>::infinity();
        double keyHigh = -std::numeric_limits<double>::infinity();
        double valueLow = keyLow, valueHigh = keyHigh;
        if (mDataSource)
        {
            for (qsizetype i = 0; i < mDataSource->size(); ++i)
            {
                const double key = mDataSource->keyAt(i);
                const double value = mDataSource->valueAt(0, i);
                if (!std::isfinite(key) || !std::isfinite(value))
                    continue;
                if ((keyPositiveOnly && key <= 0.0) || (valuePositiveOnly && value <= 0.0))
                    continue;
                keyLow = std::min(keyLow, key);
                keyHigh = std::max(keyHigh, key);
                valueLow = std::min(valueLow, value);
                valueHigh = std::max(valueHigh, value);
            }
            entry.found = keyLow <= keyHigh;
        }
        entry.keys = entry.found ? QCPRange(keyLow, keyHigh) : QCPRange();
        entry.values = entry.found ? QCPRange(valueLow, valueHigh) : QCPRange();
    }
    keys = entry.keys;
    values = entry.values;
    return entry.found;
}

QCPRange QCPHexbin::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    foundRange = false;
    if (!mDataSource || mDataSource->empty())
        return {};
    if (inSignDomain != QCP::sdNegative)
    {
        QCPRange keys, values;
        foundRange = cachedBounds(keys, values, inSignDomain == QCP::sdPositive, false);
        return foundRange ? keys : QCPRange();
    }
    double lower = std::numeric_limits<double>::infinity();
    double upper = -std::numeric_limits<double>::infinity();
    for (qsizetype i = 0; i < mDataSource->size(); ++i)
    {
        const double key = mDataSource->keyAt(i);
        const double value = mDataSource->valueAt(0, i);
        if (!std::isfinite(key) || !std::isfinite(value) || key >= 0.0)
            continue;
        lower = std::min(lower, key);
        upper = std::max(upper, key);
    }
    foundRange = lower <= upper;
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

QCPRange QCPHexbin::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                  const QCPRange& inKeyRange) const
{
    foundRange = false;
    if (!mDataSource || mDataSource->empty())
        return {};
    const bool restricted = inKeyRange != QCPRange();
    if (inSignDomain != QCP::sdNegative && !restricted)
    {
        QCPRange keys, values;
        foundRange = cachedBounds(keys, values, false, inSignDomain == QCP::sdPositive);
        return foundRange ? values : QCPRange();
    }
    double lower = std::numeric_limits<double>::infinity();
    double upper = -std::numeric_limits<double>::infinity();
    for (qsizetype i = 0; i < mDataSource->size(); ++i)
    {
        const double key = mDataSource->keyAt(i);
        const double value = mDataSource->valueAt(0, i);
        if (!std::isfinite(key) || !std::isfinite(value))
            continue;
        if (restricted && (key < inKeyRange.lower || key > inKeyRange.upper))
            continue;
        if (inSignDomain == QCP::sdPositive && value <= 0.0)
            continue;
        if (inSignDomain == QCP::sdNegative && value >= 0.0)
            continue;
        lower = std::min(lower, value);
        upper = std::max(upper, value);
    }
    foundRange = lower <= upper;
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

bool QCPHexbin::canProduceContent() const
{
    return keyAxisRaw() && valueAxisRaw() && mDataSource
        && (mPipeline.result() != nullptr || mPipeline.isBusy());
}

// An export runs no event loop: a job's bins would come too late. The screen keeps its own shape.
bool QCPHexbin::prepareExport()
{
    const Layout layout = captureLayout();
    if (!mDataSource || !layout.valid)
        return false;
    const bool reshape = !mShapeSettled && !hasTheShapeOf(layout);
    if (mPipeline.result() && !mPipeline.isBusy() && !reshape)
        return false;
    if (reshape)
        installTransform();
    if (!mPipeline.runSynchronously(ViewportParams {}))
        return false;
    mPipeline.supersedeEarlierJobs();
    const QCPEmissionScope scope;
    fitRequestedRange();
    update();
    if (!mDataAnnounced)
    {
        mDataAnnounced = true;
        emitDataCommitted();
    }
    updateEffectiveBusy();
    return true;
}

void QCPHexbin::draw(QCPDrawContext& context) const
{
    if (!keyAxisRaw() || !valueAxisRaw() || !mDataSource)
        return;
    if (!mShapeSettled && !context.exporting())
    {
        context.noteTransformDependency(); // drawn again when the rect gets its size
        const Layout layout = captureLayout();
        if (!layout.valid)
            return;
        const_cast<QCPHexbin*>(this)->queueSettleShape();
        // Hexagons already on the screen stay until the new ones are there.
        if (!mPainted && !hasTheShapeOf(layout))
            return;
    }
    const QCPHexbinGrid* grid = mPipeline.result();
    if (!grid)
        return;
    struct Drawn
    {
        std::size_t cell = 0;
        QRgb colour = 0;
        QColor fill;
    };
    mPainted = mPainted || (!context.exporting() && !grid->cells.empty());
    std::vector<Drawn> drawn;
    drawn.reserve(grid->cells.size());
    QCPColorGradient gradient = this->gradient();
    const QCPRange range = dataRange();
    const QCPScale scale = dataScale();
    for (std::size_t i = 0; i < grid->cells.size(); ++i)
    {
        const QCPHexbinCell& cell = grid->cells[i];
        if (cell.count < double(mMinimumCount) || !std::isfinite(cell.value))
            continue;
        const QRgb colour = gradient.color(cell.value, range, scale);
        const QColor fill = QColor::fromRgba(qUnpremultiply(colour));
        if (fill.alpha() == 0)
            continue;
        drawn.push_back(Drawn { i, colour, fill });
    }
    std::stable_sort(drawn.begin(), drawn.end(),
                     [](const Drawn& a, const Drawn& b) { return a.colour < b.colour; });
    for (const Drawn& item : drawn)
    {
        const QCPHexbinCell& cell = grid->cells[item.cell];
        // A same-colour outline fills the antialiased seam between neighbouring cells. Of see-through
        // cells the outlines would add up instead and draw the lattice.
        const QPen outline = item.fill.alpha() == 255 ? QPen(item.fill) : QPen(Qt::NoPen);
        context.polygon(cell.polygon, outline, QBrush(item.fill));
    }
}

void QCPHexbin::drawLegendIcon(QCPDrawContext& icon) const
{
    icon.image(QCP::Data { 0, 0 }, QCP::Data { 1, 1 },
               const_cast<QCPColormapRenderer&>(mRenderer).gradientImage(32, 18));
}
