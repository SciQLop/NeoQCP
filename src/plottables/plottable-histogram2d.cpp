#include "plottable-histogram2d.h"
#include "plottable-colormap.h" // for QCPColorMapData
#include <core.h>
#include <datasource/data-feed.h>
#include <QPointer>
#include <misuse.h>
#include <limits>
#include <painting/draw-context.h>
#include <layoutelements/layoutelement-axisrect.h>
#include <axis/axis.h>
#include <datasource/histogram-binner.h>
#include <Profiling.hpp>

/*! \fn void QCPHistogram2D::normalizationChanged(QCP::HistogramNormalization normalization)

  This signal is emitted when \ref normalization changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPHistogram2D::columnNormalizedChanged(bool columnNormalized)

  This signal is emitted when \ref columnNormalized changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPHistogram2D::contourLevelsChanged(const QVector<double>& contourLevels)

  This signal is emitted when \ref contourLevels changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPHistogram2D::contourPenChanged(const QPen& contourPen)

  This signal is emitted when \ref contourPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPHistogram2D::contourLabelEnabledChanged(bool contourLabelEnabled)

  This signal is emitted when \ref contourLabelEnabled changes, after the plot delivers its deferred
  signals.
*/

QCPHistogram2D::~QCPHistogram2D()
{
    beginTeardown(this);
    // Before this level's members go: the pipeline is the last to hold the data source, and freeing
    // that source may run code that asks a feed.
    closeFeed();
    // The data source is the part this level hands out, freed inside this body - before its own
    // members (the pipeline and the renderer) and before the base class's report: declare it gone
    // first.
    beginPartsFreed<QCPHistogram2D>();
    mDataSource.reset();
}

QCPHistogram2D::QCPHistogram2D()
    : QCPColorMapped(true), mPipeline(nullptr, this), mRenderer(this)
{
    installTransform();

    connect(&mPipeline, &QCPHistogramPipeline::finished,
            this, [this](uint64_t generation) {
                invalidateShown();
                update(); // marking schedules the repaint
                const QCPEmissionScope scope;
                qcpEmit(this, mParentPlot, &QCPHistogram2D::histogramReady);
                if (generation >= mDataGeneration && !mDataAnnounced)
                {
                    mDataAnnounced = true;
                    emitDataCommitted();
                }
            });
    connect(&mPipeline, &QCPHistogramPipeline::busyChanged,
            this, [this](bool) { updateEffectiveBusy(); });
}

void QCPHistogram2D::retireParts()
{
    mPipeline.retire();
    QCPPlottable::retireParts();
}

// The renderer can't reposition cells itself: a log/linear toggle needs a re-bin.
void QCPHistogram2D::followAxisScales()
{
    disconnect(mKeyScaleLink);
    disconnect(mValueScaleLink);
    if (keyAxisRaw())
        mKeyScaleLink = connect(keyAxisRaw(), &QCPAxis::scaleChanged, this, &QCPHistogram2D::refreshBinning);
    if (valueAxisRaw())
        mValueScaleLink = connect(valueAxisRaw(), &QCPAxis::scaleChanged, this, &QCPHistogram2D::refreshBinning);
}

void QCPHistogram2D::refreshBinning()
{
    installTransform();
    mPipeline.onDataChanged();
}

void QCPHistogram2D::installTransform()
{
    int capturedKeyBins = mKeyBins;
    int capturedValueBins = mValueBins;
    const QCPScale keyScale = keyAxisRaw() ? keyAxisRaw()->scale() : QCPScale();
    const QCPScale valueScale = valueAxisRaw() ? valueAxisRaw()->scale() : QCPScale();
    mBinnedKeyScale = keyScale;
    mBinnedValueScale = valueScale;

    mPipeline.setTransform(TransformKind::ViewportIndependent,
        [capturedKeyBins, capturedValueBins, keyScale, valueScale](
            const QCPDataSource& src,
            const ViewportParams& /*vp*/,
            std::any& /*cache*/) -> std::shared_ptr<QCPColorMapData> {
            auto* raw = qcp::algo::bin2d(src, capturedKeyBins, capturedValueBins,
                                         keyScale, valueScale);
            // Empty, not nullptr: to runSynchronously() that is a run without a result, and an
            // export would go on with the cells of the old settings.
            if (!raw)
                return std::make_shared<QCPColorMapData>(QCP::GridSize { 0, 0 }, QCP::Extent { QCPRange(), QCPRange() });
            return std::shared_ptr<QCPColorMapData>(raw);
        });
}

QCPDataSourceOps<QCPHistogram2D, const QCPDataSource> QCPHistogram2D::dataSource() const
{
    return QCPDataSourceOps<QCPHistogram2D, const QCPDataSource>(const_cast<QCPHistogram2D*>(this),
                            [](const QCPHistogram2D& histogram) -> const QCPDataSource* {
                                return histogram.mDataSource.get();
                            });
}

QCPHistogram2DFeed QCPHistogram2D::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, QCPHistogram2DFeed());
    return QCPHistogram2DFeed(feedChannel(), this);
}

void QCPHistogram2D::setDataSource(std::shared_ptr<QCPDataSource> source)
{
    QCP_CHECK_OR_RETURN(!source || source->columnCount() == 1,
                        "a 2-D histogram reads one value column", );
    update();
    mDataSource = std::move(source);
    invalidateBoundsCache();
    const QPointer<QCPHistogram2D> alive(this);
    mPipeline.setSource(mDataSource);
    if (!alive)
        return;
    mDataGeneration = mPipeline.currentGeneration();
    mDataAnnounced = false;
}

void QCPHistogram2D::setDataSource(std::unique_ptr<QCPDataSource> source)
{
    setDataSource(std::shared_ptr<QCPDataSource>(std::move(source)));
}

void QCPHistogram2D::invalidateBoundsCache() const
{
    for (auto& row : mBoundsCache)
        for (auto& entry : row)
            entry.valid = false;
}

bool QCPHistogram2D::cachedFiniteBounds(QCPRange& keyOut, QCPRange& valueOut,
                                        bool keyPositiveOnly, bool valuePositiveOnly) const
{
    auto& entry = mBoundsCache[keyPositiveOnly ? 1 : 0][valuePositiveOnly ? 1 : 0];
    if (!entry.valid)
    {
        entry.found = mDataSource
            && qcp::algo::finitePointBounds(*mDataSource, entry.key, entry.value,
                                            keyPositiveOnly, valuePositiveOnly);
        entry.valid = true;
    }
    keyOut = entry.key;
    valueOut = entry.value;
    return entry.found;
}

void QCPHistogram2D::setBins(QCP::GridSize bins)
{
    QCP_CHECK_OR_RETURN(bins.key > 0 && bins.value > 0, "a histogram needs at least one bin", );
    if (bins.key == mKeyBins && bins.value == mValueBins)
        return;
    update();
    mKeyBins = bins.key;
    mValueBins = bins.value;
    installTransform();
    mPipeline.onDataChanged();
}

void QCPHistogram2D::setNormalization(QCP::HistogramNormalization norm)
{
    const QCPEmissionScope scope;
    if (norm == mNormalization)
        return;
    update();
    mNormalization = norm;
    invalidateShown();
    qcpEmit(this, mParentPlot, &QCPHistogram2D::normalizationChanged, mNormalization);
}

void QCPHistogram2D::setColumnNormalized(bool normalized)
{
    const QCPEmissionScope scope;
    if (mColumnNormalized == normalized)
        return;
    update();
    mColumnNormalized = normalized;
    invalidateShown();
    qcpEmit(this, mParentPlot, &QCPHistogram2D::columnNormalizedChanged, mColumnNormalized);
}

void QCPHistogram2D::colorMappingChanged()
{
    mRenderer.setDataScale(dataScale());
    mRenderer.setDataRange(dataRange());
    mRenderer.setGradient(gradient());
    update();
}

void QCPHistogram2D::redrawLater()
{
    update(); // marking schedules the repaint
}

const QCPColorMapData* QCPHistogram2D::binned() const
{
    const auto* data = mPipeline.result();
    return data && !data->isEmpty() ? data : nullptr;
}

namespace
{
QCPRange rangeOrNothing(double lo, double hi, bool& found)
{
    found = lo <= hi;
    return found ? QCPRange(lo, hi) : QCPRange();
}
}

void QCPHistogram2D::invalidateShown()
{
    mShown.stale = true;
    mRenderer.invalidateMapImage();
    mContours.dataChanged();
}

const QCPColorMapData* QCPHistogram2D::shown() const
{
    const auto* bins = binned();
    if (!bins || (!mColumnNormalized && mNormalization == QCP::HistogramNormalization::Count))
        return bins;
    if (mShown.stale)
    {
        // qMax: GCC cannot see that keySize() is non-negative and reports a
        // bogus -Wstringop-overflow on QVector's fill otherwise.
        const int keySz = qMax(0, bins->keySize());
        const int valSz = bins->valueSize();
        auto cells = std::make_shared<QCPColorMapData>(QCP::GridSize { keySz, valSz }, QCP::Extent { bins->keyRange(), bins->valueRange() });
        // Density needs the cell area, also for log-spaced bins: the 1-D and 2-D
        // histograms read the same rule.
        const auto keyWidths = qcp::algo::binWidths(bins->keyRange(), keySz, mBinnedKeyScale);
        const auto valueWidths = qcp::algo::binWidths(bins->valueRange(), valSz, mBinnedValueScale);
        double total = 0;
        for (int ki = 0; ki < keySz; ++ki)
            for (int vi = 0; vi < valSz; ++vi)
                total += bins->cell(QCP::CellIndex { ki, vi });
        double lo = std::numeric_limits<double>::max();
        double hi = std::numeric_limits<double>::lowest();
        for (int ki = 0; ki < keySz; ++ki)
        {
            double sum = 0;
            for (int vi = 0; vi < valSz; ++vi)
                sum += bins->cell(QCP::CellIndex { ki, vi });
            const bool columnShown = mColumnNormalized ? sum > 0 : true;
            for (int vi = 0; vi < valSz; ++vi)
            {
                const double count = bins->cell(QCP::CellIndex { ki, vi });
                const double area = keyWidths[std::size_t(ki)] * valueWidths[std::size_t(vi)];
                const double shownCell = mColumnNormalized
                    ? (sum > 0 ? count / sum : 0.0)
                    : qcp::algo::normalized(count, total, area, mNormalization);
                cells->setCell(QCP::CellIndex { ki, vi }, shownCell);
                // An empty column shows as 0 but does not stretch the colour range.
                if (columnShown)
                {
                    lo = std::min(lo, shownCell);
                    hi = std::max(hi, shownCell);
                }
            }
        }
        cells->recalculateDataBounds();
        mShown.normalized = std::move(cells);
        mShown.bounds = rangeOrNothing(lo, hi, mShown.found);
        mShown.stale = false;
    }
    return mShown.normalized.get();
}

QCPRange QCPHistogram2D::colorDataBounds(bool& found) const
{
    found = false;
    const auto* cells = shown();
    if (!mDataSource || !cells)
        return {};
    if (!mColumnNormalized && mNormalization == QCP::HistogramNormalization::Count)
    {
        found = true;
        return cells->dataBounds();
    }
    found = mShown.found;
    return mShown.bounds;
}

bool QCPHistogram2D::canProduceContent() const
{
    if (!keyAxisRaw() || !valueAxisRaw() || !mDataSource)
        return false;
    return mPipeline.result() != nullptr || mPipeline.isBusy();
}

bool QCPHistogram2D::binnedForTheAxisScales() const
{
    const QCPScale keyScale = keyAxisRaw() ? keyAxisRaw()->scale() : QCPScale();
    const QCPScale valueScale = valueAxisRaw() ? valueAxisRaw()->scale() : QCPScale();
    return keyScale == mBinnedKeyScale && valueScale == mBinnedValueScale;
}

// refreshBinning() emits busyChanged at once, and nothing may emit during a paint. The scales
// may be fresh again when this runs (set back, or re-binned by an export): skip the re-bin then.
void QCPHistogram2D::queueRefreshBinning()
{
    if (mRebinQueued)
        return;
    mRebinQueued = true;
    QMetaObject::invokeMethod(this, [this] {
        mRebinQueued = false;
        if (!binnedForTheAxisScales())
            refreshBinning();
    }, Qt::QueuedConnection);
}

// Export does not pump the event loop, so a background result would never arrive. Announce the
// data from the event loop: nothing may emit during a paint.
bool QCPHistogram2D::binForExport()
{
    if (!binnedForTheAxisScales())
        installTransform();
    if (!mPipeline.runSynchronously(ViewportParams::fromAxes(keyAxisRaw(), valueAxisRaw())))
        return !mPipeline.resultIsOfOlderData();
    // A job still running may have the old scales: it must not replace these cells.
    mPipeline.supersedeEarlierJobs();
    invalidateShown();
    if (mDataAnnounced)
        return true;
    mDataAnnounced = true;
    const uint64_t announcedGeneration = mDataGeneration;
    QMetaObject::invokeMethod(this, [this, announcedGeneration] {
        if (mDataAnnounced && mDataGeneration == announcedGeneration)
        {
            const QCPEmissionScope scope;
            emitDataCommitted();
        }
    }, Qt::QueuedConnection);
    return true;
}

void QCPHistogram2D::draw(QCPDrawContext& context) const
{
    PROFILE_HERE_N("QCPHistogram2D::draw");
    if (!keyAxisRaw() || !valueAxisRaw() || !mDataSource)
        return;
    auto* self = const_cast<QCPHistogram2D*>(this);
    const bool staleScales = !binnedForTheAxisScales();
    if (staleScales)
        self->queueRefreshBinning();

    if (context.exporting() && (staleScales || !mPipeline.result() || mPipeline.isBusy())
        && !self->binForExport())
        return;
    // Not re-binned from here when there is nothing: the last job failed, and a re-bin would loop
    // through finished() -> replot -> draw.
    const auto* cells = shown();
    if (!cells)
        return;

    const bool keyIsVertical = keyAxisRaw()->orientation() == Qt::Vertical;
    if (self->mRenderer.mapImageInvalidated() || self->mRenderer.keyIsVertical() != keyIsVertical)
        self->mRenderer.updateMapImage(cells, keyIsVertical);
    const QImage& image = mRenderer.mapImage();
    if (image.isNull())
        return;

    const QCPRange keyRange = cells->keyRange();
    const QCPRange valueRange = cells->valueRange();
    // Data corners, then the contours in data space: a pan moves both, a zoom stretches both.
    // A vertical key axis puts the key down the screen, so the picture takes its corners that
    // way round.
    const QCP::Data leftTop = keyIsVertical ? QCP::Data { keyRange.upper, valueRange.lower }
                                            : QCP::Data { keyRange.lower, valueRange.upper };
    const QCP::Data rightBottom = keyIsVertical ? QCP::Data { keyRange.lower, valueRange.upper }
                                                : QCP::Data { keyRange.upper, valueRange.lower };
    context.image(leftTop, rightBottom, image, {}, false);
    self->mContours.update(cells, context, dataScale(), keyAxisRaw(), valueAxisRaw());
}

void QCPHistogram2D::drawLegendIcon(QCPDrawContext& icon) const
{
    // A gradient brush would be replayed in logical pixels, not fitted to the icon frame:
    // colourise a swatch and let the fitted frame place it.
    icon.image(QCP::Data { 0, 0 }, QCP::Data { 1, 1 }, const_cast<QCPColormapRenderer&>(mRenderer).gradientImage(32, 18));
}

void QCPHistogram2D::contoursChanged()
{
    redrawLater();
}

void QCPHistogram2D::setContourLevels(const QVector<double>& levels)
{
    const QCPEmissionScope scope;
    // Always applied: it also turns automatic levels off, which the levels alone do not show.
    const QVector<double> before = contourLevels();
    update();
    mContours.setLevels(levels);
    contoursChanged();
    if (contourLevels() == before)
        return;
    qcpEmit(this, mParentPlot, &QCPHistogram2D::contourLevelsChanged, contourLevels());
}

void QCPHistogram2D::setAutoContourLevels(int count)
{
    const QCPEmissionScope scope;
    // Automatic levels drop the explicit ones.
    const QVector<double> before = contourLevels();
    update();
    mContours.setAutoLevels(count);
    contoursChanged();
    if (contourLevels() != before)
        qcpEmit(this, mParentPlot, &QCPHistogram2D::contourLevelsChanged, contourLevels());
}

void QCPHistogram2D::setContourPen(const QPen& pen)
{
    const QCPEmissionScope scope;
    if (pen == contourPen())
        return;
    update();
    mContours.setPen(pen);
    contoursChanged();
    qcpEmit(this, mParentPlot, &QCPHistogram2D::contourPenChanged, contourPen());
}

void QCPHistogram2D::setContourStyles(const QVector<QCPContourStyle>& styles)
{
    for (const QCPContourStyle& style : styles)
        QCP_CHECK_OR_RETURN(std::isfinite(style.level),
                            "contour styles need finite levels");
    if (styles == contourStyles())
        return;
    const QCPEmissionScope scope;
    update();
    mContours.setStyles(styles);
    contoursChanged();
    qcpEmit(this, mParentPlot, &QCPHistogram2D::contourStylesChanged);
}

void QCPHistogram2D::setContourLabelFormat(const QCPContourLabelFormat& format)
{
    QCP_CHECK_OR_RETURN(format.precision >= 0 && format.precision <= 99,
                        "contour label precision must be between 0 and 99");
    QCP_CHECK_OR_RETURN(format.format == 'e' || format.format == 'E' || format.format == 'f'
                            || format.format == 'g' || format.format == 'G',
                        "contour label format must be one of e, E, f, g, G");
    if (format == contourLabelFormat())
        return;
    const QCPEmissionScope scope;
    update();
    mContours.setLabelFormat(format);
    contoursChanged();
    qcpEmit(this, mParentPlot, &QCPHistogram2D::contourLabelFormatChanged);
}

void QCPHistogram2D::setContourLabelEnabled(bool enabled)
{
    const QCPEmissionScope scope;
    if (enabled == mContours.labelsEnabled())
        return;
    update();
    mContours.setLabelsEnabled(enabled);
    contoursChanged();
    qcpEmit(this, mParentPlot, &QCPHistogram2D::contourLabelEnabledChanged, contourLabelEnabled());
}

QCPRange QCPHistogram2D::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    if (!mDataSource || mDataSource->empty())
    {
        foundRange = false;
        return {};
    }
    // Histogram keys are scattered, not sorted, so keyRange()'s first/last
    // shortcut would be wrong. Report the true finite min/max (positive-only on
    // a log axis), matching what bin2d() accumulates.
    QCPRange kr, vr;
    foundRange = cachedFiniteBounds(kr, vr, inSignDomain == QCP::sdPositive, false);
    return foundRange ? kr : QCPRange();
}

QCPRange QCPHistogram2D::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                        const QCPRange& inKeyRange) const
{
    if (!mDataSource || mDataSource->empty())
    {
        foundRange = false;
        return {};
    }
    const bool hasKeyRestriction = inKeyRange.lower != inKeyRange.upper
                                    || inKeyRange.lower != 0.0;
    if (!hasKeyRestriction)
        return mDataSource->valueRange(0, foundRange, inSignDomain, inKeyRange);

    // Histogram keys are scattered: the source's key-restricted valueRange
    // binary-searches sorted keys (graph contract) and would be wrong here —
    // scan linearly through the virtual accessors instead.
    foundRange = false;
    double lo = std::numeric_limits<double>::max();
    double hi = std::numeric_limits<double>::lowest();
    const qsizetype n = mDataSource->size();
    for (qsizetype i = 0; i < n; ++i)
    {
        const double k = mDataSource->keyAt(i);
        if (k < inKeyRange.lower || k > inKeyRange.upper)
            continue;
        const double v = mDataSource->valueAt(0, i);
        if (inSignDomain == QCP::sdPositive && v <= 0) continue;
        if (inSignDomain == QCP::sdNegative && v >= 0) continue;
        if (v < lo) lo = v;
        if (v > hi) hi = v;
        foundRange = true;
    }
    return foundRange ? QCPRange(lo, hi) : QCPRange();
}

double QCPHistogram2D::selectTest(const QPointF& pos, bool onlySelectable, QVariant*) const
{
    if (onlySelectable && !mSelectable)
        return -1;
    if (!keyAxisRaw() || !valueAxisRaw() || !mDataSource)
        return -1;

    double key = keyAxisRaw()->pixelToCoord(pos.x());
    double value = valueAxisRaw()->pixelToCoord(pos.y());

    // Use the true scattered min/max, not the sorted first/last shortcut.
    QCPRange kr, vr;
    if (cachedFiniteBounds(kr, vr, false, false) && kr.contains(key) && vr.contains(value))
        return 0;
    return -1;
}
