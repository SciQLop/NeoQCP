#include "plottable-colormap2.h"
#include <QImage>
#include <QPointer>
#include <algorithm>
#include <cmath>
#include <utility>
#include "plottable-colormap.h" // for QCPColorMapData
#include <core.h>
#include <painting/draw-context.h>
#include <layoutelements/layoutelement-axisrect.h>
#include <axis/axis.h>
#include <layer.h>
#include <datasource/resample.h>
#include <Profiling.hpp>
#include <cmath>

/*! \fn void QCPColorMap2::gapThresholdChanged(double gapThreshold)

  This signal is emitted when \ref gapThreshold changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorMap2::tightBoundaryChanged(bool tightBoundary)

  This signal is emitted when \ref tightBoundary changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorMap2::interpolateChanged(bool interpolate)

  This signal is emitted when \ref interpolate changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorMap2::contourLevelsChanged(const QVector<double>& contourLevels)

  This signal is emitted when \ref contourLevels changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorMap2::contourPenChanged(const QPen& contourPen)

  This signal is emitted when \ref contourPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorMap2::contourLabelEnabledChanged(bool contourLabelEnabled)

  This signal is emitted when \ref contourLabelEnabled changes, after the plot delivers its deferred
  signals.
*/

QCPColorMap2::~QCPColorMap2()
{
    beginTeardown(this);
    // The data source is the part this level hands out, freed inside this body - before its own
    // members (the pipeline and the renderer) and before the base class's report: declare it gone
    // first.
    beginPartsFreed<QCPColorMap2>();
    mDataSource.reset();
}

QCPColorMap2::QCPColorMap2()
    : QCPColorMapped(true), mPipeline(nullptr, this), mRenderer(this)
{
    installResampleTransform();

    connect(&mPipeline, &QCPColormapPipeline::finished,
            this, [this](uint64_t generation) {
                mContours.dataChanged();
                mRenderer.invalidateMapImage();
                update(); // marking schedules the repaint
                if (generation >= mDataGeneration && !mDataAnnounced)
                {
                    mDataAnnounced = true;
                    const QCPEmissionScope scope;
                    emitDataCommitted();
                }
            });
    connect(&mPipeline, &QCPColormapPipeline::busyChanged,
            this, [this](bool) { updateEffectiveBusy(); });

}

void QCPColorMap2::retireParts()
{
    mPipeline.retire();
    QCPPlottable::retireParts();
}

void QCPColorMap2::systemDidChange()
{
    followAxes();
    // A resize changes the axis rect's pixel size with no axis signal: the sharper image would
    // never be asked for (the recording is reused, so draw() is not called again on its own). It
    // listens to the plot it is in now: a move to another plot must drop the old plot's layout.
    disconnect(mListensToLayout);
    if (mParentPlot)
    {
        mListensToLayout = connect(mParentPlot, &QCustomPlot::afterLayout, this, [this]
        {
            if (needsAnotherImage())
                queueViewportChange();
        });
    }
}

// The plot's layout and its axes are no longer what the map is drawn in.
void QCPColorMap2::didLeavePlot()
{
    disconnect(mListensToLayout);
    for (const auto& link : std::exchange(mAxisLinks, {}))
        disconnect(link);
}

void QCPColorMap2::followAxes()
{
    for (const auto& link : std::exchange(mAxisLinks, {}))
        disconnect(link);
    const bool oneAxis = keyAxisRaw() == valueAxisRaw();
    for (QCPAxis* axis : {keyAxisRaw(), oneAxis ? nullptr : valueAxisRaw()})
    {
        if (!axis)
            continue;
        mAxisLinks << connect(axis, &QCPAxis::rangeChanged,
                              this, &QCPColorMap2::onViewportChanged);
        mAxisLinks << connect(axis, &QCPAxis::scaleChanged, this,
                              &QCPColorMap2::onViewportChanged);
    }
    onViewportChanged(); // the resample was made for the old axes
}

// The transform runs on the scheduler's pool, possibly after this plottable is
// deleted (queued jobs are not joined with destruction) — it must be
// self-contained: settings are captured BY VALUE and re-baked when they change.
void QCPColorMap2::installResampleTransform()
{
    mPipeline.setTransform(TransformKind::ViewportDependent,
        [gapThreshold = mGapThreshold, tightBoundary = mTightBoundary,
         interpolate = mInterpolate,
         zScale = mRenderer.dataScale()](
            const QCPDataSource2D& src,
            const ViewportParams& vp,
            std::any& cache) -> std::shared_ptr<QCPColorMapData> {
            const qcp::algo2d::CellLayout layout { { vp.keyScale, vp.keyRange },
                                                   { vp.valueScale, vp.valueRange },
                                                   gapThreshold, tightBoundary };
            const auto columns = qcp::algo2d::columnsExtent(src, layout);
            if (!columns) return nullptr;
            const auto rows = qcp::algo2d::rowsExtent(src, layout);
            if (!rows) return nullptr;

            qsizetype xBegin = src.findXBegin(vp.keyRange.lower);
            qsizetype xEnd = src.findXEnd(vp.keyRange.upper);
            if (xEnd <= xBegin) return nullptr;

            // Clamp output grid to intersection of viewport and cells.
            // Without this, zooming out creates a grid spanning the full viewport
            // with bins wider than source spacing, leaving most bins empty (black).
            QCPRange xOut(std::max(vp.keyRange.lower, columns->lower),
                          std::min(vp.keyRange.upper, columns->upper));
            QCPRange yOut(std::max(vp.valueRange.lower, rows->lower),
                          std::min(vp.valueRange.upper, rows->upper));
            if (xOut.lower >= xOut.upper || yOut.lower >= yOut.upper)
                return nullptr;

            auto logFrac = [](const QCPRange& data, const QCPRange& vp) {
                if (data.lower <= 0 || vp.lower <= 0)
                {
                    double vpSz = vp.size();
                    return vpSz > 0 ? data.size() / vpSz : 1.0;
                }
                double denom = std::log10(vp.upper) - std::log10(vp.lower);
                return denom > 0 ? (std::log10(data.upper) - std::log10(data.lower)) / denom : 1.0;
            };
            auto scaleFrac = [](const QCPRange& data, const QCPRange& vp, const QCPScale& scale) {
                double denom = scale.toScale(vp.upper) - scale.toScale(vp.lower);
                return denom > 0 ? (scale.toScale(data.upper) - scale.toScale(data.lower)) / denom
                                 : 1.0;
            };
            double vpKeySz = vp.keyRange.size();
            double xFrac = vp.keyScale.isLog() ? logFrac(xOut, vp.keyRange)
                : (vp.keyScale.isSymlog() ? scaleFrac(xOut, vp.keyRange, vp.keyScale)
                                          : (vpKeySz > 0 ? xOut.size() / vpKeySz : 1.0));
            double vpValSz = vp.valueRange.size();
            double yFrac = vp.valueScale.isLog() ? logFrac(yOut, vp.valueRange)
                : (vp.valueScale.isSymlog() ? scaleFrac(yOut, vp.valueRange, vp.valueScale)
                                            : (vpValSz > 0 ? yOut.size() / vpValSz : 1.0));
            int pixW = std::clamp(static_cast<int>(vp.plotWidthPx * xFrac), 1, 32768);
            int pixH = std::clamp(static_cast<int>(vp.plotHeightPx * yFrac), 1, 32768);

            // The output spans from its first centre to its last: a single one would cover nothing.
            const int w = std::max(2, qcp::algo2d::resampleExtent(xEnd - xBegin, pixW));
            const int h = std::max(2, qcp::algo2d::resampleExtent(src.ySize(), pixH));

            if (!cache.has_value())
                cache = qcp::algo2d::ResampleCache{};
            auto& rc = std::any_cast<qcp::algo2d::ResampleCache&>(cache);
            const qcp::algo2d::ResampleOptions options { .xScale = vp.keyScale,
                                                         .yScale = vp.valueScale,
                                                         .zScale = zScale,
                                                         .gapThreshold = gapThreshold,
                                                         .interpolate = interpolate };
            return std::shared_ptr<QCPColorMapData>(
                qcp::algo2d::resample(src, xBegin, xEnd, xOut, yOut, w, h, options, &rc));
        });
}

template <typename Value>
void QCPColorMap2::changeResampling(Value& setting, Value value, void (QCPColorMap2::*changed)(Value))
{
    if (setting == value)
        return;
    // The pipeline restart below may signal: a slot may delete this colour map.
    const QCPEmissionScope scope;
    update();
    setting = value;
    resampleAgain();
    qcpEmit(this, mParentPlot, changed, value);
}

void QCPColorMap2::setGapThreshold(double threshold)
{
    changeResampling(mGapThreshold, threshold, &QCPColorMap2::gapThresholdChanged);
}

void QCPColorMap2::setTightBoundary(bool enabled)
{
    changeResampling(mTightBoundary, enabled, &QCPColorMap2::tightBoundaryChanged);
}

void QCPColorMap2::setInterpolate(bool enabled)
{
    changeResampling(mInterpolate, enabled, &QCPColorMap2::interpolateChanged);
}

//! A new setting shows now, not on the next pan. Without a source there is no job to run, and
//! onDataChanged() would bump the pipeline's generation for nothing, leaving isBusy() stuck true.
void QCPColorMap2::resampleAgain()
{
    installResampleTransform();
    if (mDataSource)
        mPipeline.onDataChanged();
}

QCPDataSource2DOps QCPColorMap2::dataSource() const
{
    return QCPDataSource2DOps(const_cast<QCPColorMap2*>(this),
                              [](const QCPColorMap2& map) { return map.mDataSource.get(); });
}

void QCPColorMap2::setDataSource(std::unique_ptr<QCPDataSource2D> source)
{
    update();
    setDataSource(std::shared_ptr<QCPDataSource2D>(std::move(source)));
}

void QCPColorMap2::setDataSource(std::shared_ptr<QCPDataSource2D> source)
{
    if (!source)
        update(); // no job will land and repaint
    mDataSource = std::move(source);
    // onViewportChanged() early-returns while mDataSource is null, so it never
    // updates the pipeline's cached viewport (mLastViewport) for any axis
    // change that happens before the first data arrives -- normal for a slow
    // producer (e.g. a remote channel with multi-second round trips), where
    // several pans can elapse with no data source yet. mPipeline.setSource()
    // below resamples against THAT stale (possibly still zero-initialized:
    // plotWidthPx=plotHeightPx=0) viewport, not the axes' actual current
    // state -- producing a degenerate ~1px resample (or nullptr, when the
    // zero-width default key/value range no longer intersects the data) that
    // nothing ever corrects once the user stops panning. Establish a real,
    // current viewport here, before the pipeline ever resamples this source.
    // The pipeline's busyChanged slot may delete this colour map.
    const QPointer<QCPColorMap2> alive(this);
    onViewportChanged();
    if (!alive)
        return;
    mPipeline.setSource(mDataSource);
    if (!alive)
        return;
    mDataGeneration = mPipeline.currentGeneration();
    mDataAnnounced = false;
}

QCPRange QCPColorMap2::colorDataBounds(bool& found) const
{
    found = false;
    return mDataSource ? mDataSource->zRange(found) : QCPRange();
}

QCPRange QCPColorMap2::colorDataBounds(bool& found, bool recalc) const
{
    found = false;
    if (!mDataSource)
        return {};
    if (auto* data = mPipeline.result(); data && !recalc)
    {
        found = true;
        return data->dataBounds();
    }
    return mDataSource->zRange(found);
}

void QCPColorMap2::colorMappingChanged()
{
    const bool scaleChanged = mRenderer.dataScale() != dataScale();
    mRenderer.setDataScale(dataScale());
    mRenderer.setDataRange(dataRange());
    mRenderer.setGradient(gradient());
    if (scaleChanged)
    {
        // The resample transform captured the old colour scale type; a job may delete this map.
        const QPointer<QCPColorMap2> alive(this);
        resampleAgain();
        if (!alive)
            return;
    }
    update();
}

// A job already running lands with finished(), which repaints and asks again if it was made for
// another size; asking while it runs would only supersede it. With no image, the last job gave none
// for its viewport, and would give none again.
bool QCPColorMap2::needsAnotherImage() const
{
    if (!mDataSource || !keyAxisRaw() || !valueAxisRaw() || mPipeline.isBusy())
        return false;
    const auto now = ViewportParams::fromAxes(keyAxisRaw(), valueAxisRaw());
    const auto made = mPipeline.resultViewport();
    if (!mPipeline.result())
        return now != made;
    return now.plotWidthPx != made.plotWidthPx || now.plotHeightPx != made.plotHeightPx;
}

// An export cannot wait for a job that is on its way, for a new viewport or for new data.
void QCPColorMap2::recordExport(QCPDrawContext& context)
{
    const auto now = ViewportParams::fromAxes(keyAxisRaw(), valueAxisRaw());
    const bool isOnScreen = mPipeline.result() && !mPipeline.isBusy() && mPipeline.resultViewport() == now;
    if (const auto grid = isOnScreen ? nullptr : mPipeline.makeFor(now))
    {
        QCPColormapRenderer renderer = mRenderer;
        renderer.updateMapImage(grid.get(), keyAxisRaw()->orientation() == Qt::Vertical);
        QCPContourOverlay contours = mContours;
        contours.dataChanged();
        recordImage(context, *grid, renderer, contours);
    }
    else if (mPipeline.result() && !mPipeline.resultIsOfOlderData())
        recordImage(context, *mPipeline.result(), mRenderer, mContours);
}

void QCPColorMap2::onViewportChanged()
{
    if (!keyAxisRaw() || !valueAxisRaw() || !mDataSource) return;
    auto* axisRect = axisRectOf(keyAxisRaw());
    if (!axisRect) return;

    mPipeline.onViewportChanged(ViewportParams::fromAxes(keyAxisRaw(), valueAxisRaw()));
}

// A viewport change turns the pipeline busy at once, and nothing may emit during a paint: a
// busyChanged slot may delete this colour map.
void QCPColorMap2::queueViewportChange()
{
    if (std::exchange(mViewportChangeQueued, true))
        return;
    QMetaObject::invokeMethod(this, [this] {
        mViewportChangeQueued = false;
        onViewportChanged();
    }, Qt::QueuedConnection);
}

bool QCPColorMap2::canProduceContent() const
{
    if (!keyAxisRaw() || !valueAxisRaw() || !mDataSource)
        return false;
    return mPipeline.result() != nullptr;
}

void QCPColorMap2::draw(QCPDrawContext& context) const
{
    PROFILE_HERE_N("QCPColorMap2::draw");
    if (!keyAxisRaw() || !valueAxisRaw())
        return;

    auto* self = const_cast<QCPColorMap2*>(this);
    // A colormap made before its plot was laid out was resampled for a tiny axis rect, and a
    // resize changes no axis range: nothing else would ask for a sharper image.
    if (!context.exporting() && needsAnotherImage())
        self->queueViewportChange();
    if (context.exporting())
        self->recordExport(context);
    else if (const QCPColorMapData* grid = mPipeline.result())
        recordImage(context, *grid, self->mRenderer, self->mContours);
}

void QCPColorMap2::recordImage(QCPDrawContext& context, const QCPColorMapData& grid,
                               QCPColormapRenderer& renderer, QCPContourOverlay& contours) const
{
    const bool keyIsVertical = keyAxisRaw()->orientation() == Qt::Vertical;
    if (renderer.mapImageInvalidated() || renderer.keyIsVertical() != keyIsVertical)
        renderer.updateMapImage(&grid, keyIsVertical);
    const QImage& image = renderer.mapImage();
    if (image.isNull())
        return;

    const QCPRange keyRange = grid.keyRange();
    const QCPRange valRange = grid.valueRange();

    // The grid carries its own data corners, so a pan moves the texture and a zoom stretches it:
    // the picture on a linear and on a log value axis alike. A vertical key axis puts the key
    // down the screen, so the transposed picture takes its corners with the key on y.
    const QCP::Data leftTop = keyIsVertical ? QCP::Data { keyRange.upper, valRange.lower }
                                            : QCP::Data { keyRange.lower, valRange.upper };
    const QCP::Data rightBottom = keyIsVertical ? QCP::Data { keyRange.lower, valRange.upper }
                                                : QCP::Data { keyRange.upper, valRange.lower };
    context.image(leftTop, rightBottom, image, {}, false);
    contours.update(&grid, context, dataScale(), keyAxisRaw(), valueAxisRaw());
}

void QCPColorMap2::drawLegendIcon(QCPDrawContext& icon) const
{
    // A gradient brush would be replayed in logical pixels, not fitted to the icon frame:
    // colourise a swatch and let the fitted frame place it.
    icon.image(QCP::Data { 0, 0 }, QCP::Data { 1, 1 }, const_cast<QCPColormapRenderer&>(mRenderer).gradientImage(32, 18));
}

QCPRange QCPColorMap2::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    if (!mDataSource)
    {
        foundRange = false;
        return {};
    }
    return mDataSource->xRange(foundRange, inSignDomain);
}

QCPRange QCPColorMap2::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                     const QCPRange&) const
{
    if (!mDataSource)
    {
        foundRange = false;
        return {};
    }
    return mDataSource->yRange(foundRange, inSignDomain);
}

qcp::algo2d::CellLayout QCPColorMap2::cellLayout() const
{
    return { { keyAxisRaw()->scale(), keyAxisRaw()->range() },
             { valueAxisRaw()->scale(), valueAxisRaw()->range() },
             mGapThreshold,
             mTightBoundary };
}

std::optional<double> QCPColorMap2::hitTest(QCP::Pixels at, QVariant* details) const
{
    if (!keyAxisRaw() || !valueAxisRaw() || !mDataSource)
        return std::nullopt;
    double key = 0, value = 0;
    pixelsToCoords(QPointF(at.x, at.y), key, value);
    const auto columns = qcp::algo2d::columnsExtent(*mDataSource, cellLayout());
    if (!columns || !columns->contains(key))
        return std::nullopt;
    const auto rows = qcp::algo2d::rowsExtent(*mDataSource, cellLayout());
    if (!rows || !rows->contains(value))
        return std::nullopt;
    if (details)
        details->setValue(QCPDataSelection(QCPDataRange(0, 1)));
    return (mParentPlot ? mParentPlot->selectionTolerance() : 5.0) * 0.99;
}

std::optional<qcp::algo2d::CellIndex> QCPColorMap2::cellAt(const QPointF& pos) const
{
    if (!keyAxisRaw() || !valueAxisRaw() || !mDataSource)
        return std::nullopt;
    double key = 0, value = 0, keyBefore = 0, valueBefore = 0, keyAfter = 0, valueAfter = 0;
    pixelsToCoords(pos, key, value);
    pixelsToCoords(pos - QPointF(1, 1), keyBefore, valueBefore);
    pixelsToCoords(pos + QPointF(1, 1), keyAfter, valueAfter);
    return qcp::algo2d::cellAt(*mDataSource, cellLayout(), key, value, QCPRange(keyBefore, keyAfter),
                               QCPRange(valueBefore, valueAfter));
}

void QCPColorMap2::contoursChanged()
{
    update();
}

void QCPColorMap2::setContourLevels(const QVector<double>& levels)
{
    const QCPEmissionScope scope;
    // Always applied: it also turns automatic levels off, which the levels alone do not show.
    const QVector<double> before = contourLevels();
    update();
    mContours.setLevels(levels);
    contoursChanged();
    if (contourLevels() == before)
        return;
    qcpEmit(this, mParentPlot, &QCPColorMap2::contourLevelsChanged, contourLevels());
}

void QCPColorMap2::setContourPen(const QPen& pen)
{
    const QCPEmissionScope scope;
    if (pen == contourPen())
        return;
    update();
    mContours.setPen(pen);
    contoursChanged();
    qcpEmit(this, mParentPlot, &QCPColorMap2::contourPenChanged, contourPen());
}

void QCPColorMap2::setContourLabelEnabled(bool enabled)
{
    const QCPEmissionScope scope;
    if (enabled == mContours.labelsEnabled())
        return;
    update();
    mContours.setLabelsEnabled(enabled);
    contoursChanged();
    qcpEmit(this, mParentPlot, &QCPColorMap2::contourLabelEnabledChanged, contourLabelEnabled());
}

void QCPColorMap2::setAutoContourLevels(int count)
{
    const QCPEmissionScope scope;
    // Automatic levels drop the explicit ones.
    const QVector<double> before = contourLevels();
    update();
    mContours.setAutoLevels(count);
    contoursChanged();
    if (contourLevels() != before)
        qcpEmit(this, mParentPlot, &QCPColorMap2::contourLevelsChanged, contourLevels());
}

void QCPColorMap2::rescaleDataRange(bool recalc)
{
    bool found = false;
    const QCPRange range = colorDataBounds(found, recalc);
    if (found && QCPRange::validRange(range))
        setDataRange(range);
}
