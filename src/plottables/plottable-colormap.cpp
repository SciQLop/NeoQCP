/***************************************************************************
**                                                                        **
**  QCustomPlot, an easy to use, modern plotting widget for Qt            **
**  Copyright (C) 2011-2022 Emanuel Eichhammer                            **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
**  This program is distributed in the hope that it will be useful,       **
**  but WITHOUT ANY WARRANTY; without even the implied warranty of        **
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         **
**  GNU General Public License for more details.                          **
**                                                                        **
**  You should have received a copy of the GNU General Public License     **
**  along with this program.  If not, see http://www.gnu.org/licenses/.   **
**                                                                        **
****************************************************************************
**           Author: Emanuel Eichhammer                                   **
**  Website/Contact: https://www.qcustomplot.com/                         **
**             Date: 06.11.22                                             **
**          Version: 2.1.1                                                **
****************************************************************************/

#include "plottable-colormap.h"
#include <QImage>
#include <QPointer>
#include <algorithm>
#include <cmath>
#include <utility>
#include <core.h>
#include <painting/draw-context.h>
#include <layoutelements/layoutelement-axisrect.h>
#include <axis/axis.h>
#include <layer.h>
#include <datasource/data-feed.h>
#include <datasource/grid-source-2d.h>
#include <datasource/resample.h>
#include <Profiling.hpp>

/*! \class QCPColorMap
  \brief A two-dimensional map of values, drawn as colours.

  \image html QCPColorMap.png

  A point of a colour map has a \a key and a \a value, its place on the two axes, and a third number
  that is shown as a colour. The numbers come in one of two ways:

  \li From arrays: \ref setData(XC&&, YC&&, ZC&&) takes the keys of the columns, the values of the rows
  and one number per pair of them. \ref viewData reads arrays in place, and \ref setDataSource any
  \ref QCPDataSource2D. Columns and rows need not be evenly spaced.
  \li Cell by cell: \ref data gives a \ref QCPColorMapData, a regular grid. Set its number of cells with
  QCPColorMapData::setSize, the coordinates of the centres of its outer cells with
  QCPColorMapData::setRange, and the cells with QCPColorMapData::setCell. The cell (0, 0) has the lowest
  key and value. Edits show at the next replot, all at once.

  The last way used is the one shown. A new map has no data and draws nothing.

  To show which colour stands for which number, see \ref QCPColorScale.

  \section qcpcolormap-appearance Changing the appearance

  \ref setGradient picks the colours and \ref setDataRange the numbers they span: \ref rescaleDataRange
  makes them span the data. \ref setDataScale spreads the colours linearly, or on a log or symlog scale.

  Each cell is drawn in one colour, up to halfway to its neighbours. \ref setInterpolate blends the
  colours between the centres. \ref setTightBoundary ends the picture at the centres of the outer cells.

  \section qcpcolormap-transparency Transparency

  A colour stop of the \ref QCPColorGradient may be transparent, and each cell of a \ref QCPColorMapData
  may have its own alpha (QCPColorMapData::setAlpha). The two are multiplied: 50% of 50% is 25%. A cell
  that is NaN is transparent, unless QCPColorGradient::setNanHandling says otherwise.

  \section qcpcolormap-usage Usage

  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpcolormap-creation-1
  The plot owns the map: remove it with QCustomPlot::removePlottable. The map can be modified, e.g.:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpcolormap-creation-2
*/

/*! \fn void QCPColorMap::gapThresholdChanged(double gapThreshold)

  This signal is emitted when \ref gapThreshold changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorMap::tightBoundaryChanged(bool tightBoundary)

  This signal is emitted when \ref tightBoundary changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorMap::interpolateChanged(bool interpolate)

  This signal is emitted when \ref interpolate changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorMap::contourLevelsChanged(const QVector<double>& contourLevels)

  This signal is emitted when \ref contourLevels changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorMap::contourPenChanged(const QPen& contourPen)

  This signal is emitted when \ref contourPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorMap::contourLabelEnabledChanged(bool contourLabelEnabled)

  This signal is emitted when \ref contourLabelEnabled changes, after the plot delivers its deferred
  signals.
*/

namespace
{
//! The range is for a grid that is only given a size: its cells show somewhere.
QCPColorMapData noCells()
{
    return QCPColorMapData(QCP::GridSize { 0, 0 }, QCP::Extent { QCPRange(0, 5), QCPRange(0, 5) });
}

std::shared_ptr<QCPDataSource2D> sourceOf(const QCPColorMapData& cells)
{
    return cells.isEmpty() ? nullptr : std::make_shared<QCPGridSource2D>(cells);
}
}

std::shared_ptr<const QCPDataSource2D> QCPColorMap::latestSource() const
{
    return hasEditsToShow() ? sourceOf(mCells) : mDataSource;
}

QCPColorMap::~QCPColorMap()
{
    beginTeardown(this);
    closeFeed(); // freeing the data source may run code that asks a feed
    // The data source is the part this level hands out, freed inside this body - before its own
    // members (the pipeline and the renderer) and before the base class's report: declare it gone
    // first.
    beginPartsFreed<QCPColorMap>();
    mCells.mOwner = nullptr;
    mDataSource.reset();
}

QCPColorMap::QCPColorMap()
    : QCPColorMapped(true), mCells(noCells()), mPipeline(nullptr, this), mRenderer(this)
{
    mCells.mOwner = this;
    mCells.mDataModified = false;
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

QCPColorMap::QCPColorMap(const QCPColorMapData& cells) : QCPColorMap()
{
    setData(cells);
}

void QCPColorMap::retireParts()
{
    mPipeline.retire();
    QCPPlottable::retireParts();
}

void QCPColorMap::systemDidChange()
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
void QCPColorMap::didLeavePlot()
{
    disconnect(mListensToLayout);
    for (const auto& link : std::exchange(mAxisLinks, {}))
        disconnect(link);
}

void QCPColorMap::followAxes()
{
    for (const auto& link : std::exchange(mAxisLinks, {}))
        disconnect(link);
    const bool oneAxis = keyAxisRaw() == valueAxisRaw();
    for (QCPAxis* axis : {keyAxisRaw(), oneAxis ? nullptr : valueAxisRaw()})
    {
        if (!axis)
            continue;
        mAxisLinks << connect(axis, &QCPAxis::rangeChanged,
                              this, &QCPColorMap::onViewportChanged);
        mAxisLinks << connect(axis, &QCPAxis::scaleChanged, this,
                              &QCPColorMap::onViewportChanged);
    }
    onViewportChanged(); // the resample was made for the old axes
}

// The transform runs on the scheduler's pool, possibly after this plottable is
// deleted (queued jobs are not joined with destruction) — it must be
// self-contained: settings are captured BY VALUE and re-baked when they change.
void QCPColorMap::installResampleTransform()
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
                const bool bothNegative = data.upper < 0 && vp.upper < 0;
                const bool bothPositive = data.lower > 0 && vp.lower > 0;
                if (!bothNegative && !bothPositive)
                {
                    double vpSz = vp.size();
                    return vpSz > 0 ? data.size() / vpSz : 1.0;
                }
                const auto logSpan = [](const QCPRange& range)
                {
                    return std::abs(std::log10(std::abs(range.upper))
                                    - std::log10(std::abs(range.lower)));
                };
                const double denom = logSpan(vp);
                return denom > 0 ? logSpan(data) / denom : 1.0;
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
void QCPColorMap::changeResampling(Value& setting, Value value, void (QCPColorMap::*changed)(Value))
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

void QCPColorMap::setGapThreshold(double threshold)
{
    changeResampling(mGapThreshold, threshold, &QCPColorMap::gapThresholdChanged);
}

void QCPColorMap::setTightBoundary(bool enabled)
{
    changeResampling(mTightBoundary, enabled, &QCPColorMap::tightBoundaryChanged);
}

void QCPColorMap::setInterpolate(bool enabled)
{
    changeResampling(mInterpolate, enabled, &QCPColorMap::interpolateChanged);
}

void QCPColorMap::setImageVisible(bool visible)
{
    if (mImageVisible == visible)
        return;
    const QCPEmissionScope scope;
    update();
    mImageVisible = visible;
    qcpEmit(this, mParentPlot, &QCPColorMap::imageVisibleChanged, mImageVisible);
}

//! A new setting shows now, not on the next pan. Without a source there is no job to run, and
//! onDataChanged() would bump the pipeline's generation for nothing, leaving isBusy() stuck true.
void QCPColorMap::resampleAgain()
{
    installResampleTransform();
    if (mDataSource)
        mPipeline.onDataChanged();
}

QCPDataSource2DOps QCPColorMap::dataSource() const
{
    return QCPDataSource2DOps(const_cast<QCPColorMap*>(this),
                              [](const QCPColorMap& map) { return map.mDataSource.get(); });
}

QCPColorMapDataOps QCPColorMap::data() const
{
    return QCPColorMapDataOps(const_cast<QCPColorMap*>(this),
                              [](const QCPColorMap& map) { return const_cast<QCPColorMapData*>(&map.mCells); });
}

QCPColorMapFeed QCPColorMap::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, QCPColorMapFeed());
    return QCPColorMapFeed(feedChannel(), this);
}

void QCPColorMap::setData(const QCPColorMapData& cells)
{
    if (&cells == &mCells)
        return;
    mCells = cells;
    mShowsCells = true;
}

bool QCPColorMap::hasEditsToShow() const
{
    // A range given to a grid without cells is no reason to drop the arrays on show.
    return mCells.mDataModified && (mShowsCells || !mCells.isEmpty());
}

void QCPColorMap::takeEdits()
{
    const bool isToShow = hasEditsToShow();
    mCells.mDataModified = false;
    if (!isToShow)
        return;
    mShowsCells = true;
    showSource(sourceOf(mCells));
}

void QCPColorMap::setDataSource(std::unique_ptr<QCPDataSource2D> source)
{
    setDataSource(std::shared_ptr<QCPDataSource2D>(std::move(source)));
}

void QCPColorMap::setDataSource(std::shared_ptr<QCPDataSource2D> source)
{
    update();
    mCells = noCells();
    mCells.mDataModified = false; // edits not shown yet go too
    mShowsCells = false;
    showSource(std::move(source));
}

void QCPColorMap::showSource(std::shared_ptr<QCPDataSource2D> source)
{
    if (!source)
        update(); // no job will land and repaint
    mDataSource = std::move(source);
    // The view may have changed while there was nothing to show, unheard of: the first job of this
    // data must be for the view of now. A view that is known needs no job of its own.
    const bool viewIsNew = keyAxisRaw() && valueAxisRaw()
        && mPipeline.lastViewport() != ViewportParams::fromAxes(keyAxisRaw(), valueAxisRaw());
    // The pipeline's busyChanged slot may delete this colour map.
    const QPointer<QCPColorMap> alive(this);
    if (viewIsNew)
        onViewportChanged();
    if (!alive)
        return;
    mPipeline.setSource(mDataSource);
    if (!alive)
        return;
    mDataGeneration = mPipeline.currentGeneration();
    mDataAnnounced = false;
}

QCPRange QCPColorMap::colorDataBounds(bool& found) const
{
    return colorDataBounds(found, true);
}

QCPRange QCPColorMap::colorDataBounds(bool& found, bool recalc) const
{
    found = false;
    const auto source = latestSource();
    if (!source)
        return {};
    const bool isOnScreen = !hasEditsToShow() && !mPipeline.resultIsOfOlderData();
    if (const auto* shown = mPipeline.result(); shown && isOnScreen && !recalc)
    {
        found = true;
        return shown->dataBounds();
    }
    return source->zRange(found);
}

void QCPColorMap::colorMappingChanged()
{
    const bool scaleChanged = mRenderer.dataScale() != dataScale();
    mRenderer.setDataScale(dataScale());
    mRenderer.setDataRange(dataRange());
    mRenderer.setGradient(gradient());
    if (scaleChanged)
    {
        // The resample transform captured the old colour scale type; a job may delete this map.
        const QPointer<QCPColorMap> alive(this);
        resampleAgain();
        if (!alive)
            return;
    }
    update();
}

// A job already running lands with finished(), which repaints and asks again if it was made for
// another size; asking while it runs would only supersede it. With no image, the last job gave none
// for its viewport, and would give none again.
bool QCPColorMap::needsAnotherImage() const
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
void QCPColorMap::recordExport(QCPDrawContext& context)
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

void QCPColorMap::onViewportChanged()
{
    if (!keyAxisRaw() || !valueAxisRaw() || !mDataSource) return;
    auto* axisRect = axisRectOf(keyAxisRaw());
    if (!axisRect) return;

    mPipeline.onViewportChanged(ViewportParams::fromAxes(keyAxisRaw(), valueAxisRaw()));
}

// A viewport change turns the pipeline busy at once, and nothing may emit during a paint: a
// busyChanged slot may delete this colour map.
void QCPColorMap::queueViewportChange()
{
    if (std::exchange(mViewportChangeQueued, true))
        return;
    QMetaObject::invokeMethod(this, [this] {
        mViewportChangeQueued = false;
        onViewportChanged();
    }, Qt::QueuedConnection);
}

bool QCPColorMap::canProduceContent() const
{
    if (!keyAxisRaw() || !valueAxisRaw() || !mDataSource)
        return false;
    return mPipeline.result() != nullptr;
}

void QCPColorMap::draw(QCPDrawContext& context) const
{
    PROFILE_HERE_N("QCPColorMap::draw");
    if (!keyAxisRaw() || !valueAxisRaw())
        return;

    auto* self = const_cast<QCPColorMap*>(this);
    // A colormap made before its plot was laid out was resampled for a tiny axis rect, and a
    // resize changes no axis range: nothing else would ask for a sharper image.
    if (!context.exporting() && needsAnotherImage())
        self->queueViewportChange();
    if (context.exporting())
        self->recordExport(context);
    else if (const QCPColorMapData* grid = mPipeline.result())
        recordImage(context, *grid, self->mRenderer, self->mContours);
}

void QCPColorMap::recordImage(QCPDrawContext& context, const QCPColorMapData& grid,
                               QCPColormapRenderer& renderer, QCPContourOverlay& contours) const
{
    if (mImageVisible)
    {
        const bool keyIsVertical = keyAxisRaw()->orientation() == Qt::Vertical;
        if (renderer.mapImageInvalidated() || renderer.keyIsVertical() != keyIsVertical)
            renderer.updateMapImage(&grid, keyIsVertical);
        const QImage& image = renderer.mapImage();
        if (!image.isNull())
        {
            const QCPRange keyRange = grid.keyRange();
            const QCPRange valRange = grid.valueRange();

            // The grid carries its own data corners, so a pan moves the texture and a zoom stretches
            // it: the picture on a linear and on a log value axis alike. A vertical key axis puts
            // the key down the screen, so the transposed picture takes its corners with the key on
            // y.
            const QCP::Data leftTop = keyIsVertical
                ? QCP::Data { keyRange.upper, valRange.lower }
                : QCP::Data { keyRange.lower, valRange.upper };
            const QCP::Data rightBottom = keyIsVertical
                ? QCP::Data { keyRange.lower, valRange.upper }
                : QCP::Data { keyRange.upper, valRange.lower };
            context.image(leftTop, rightBottom, image, {}, false);
        }
    }
    contours.update(&grid, context, dataScale(), keyAxisRaw(), valueAxisRaw());
}

void QCPColorMap::drawLegendIcon(QCPDrawContext& icon) const
{
    // A gradient brush would be replayed in logical pixels, not fitted to the icon frame:
    // colourise a swatch and let the fitted frame place it.
    icon.image(QCP::Data { 0, 0 }, QCP::Data { 1, 1 }, const_cast<QCPColormapRenderer&>(mRenderer).gradientImage(32, 18));
}

QCPRange QCPColorMap::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    foundRange = false;
    const auto source = latestSource();
    return source ? source->xRange(foundRange, inSignDomain) : QCPRange();
}

QCPRange QCPColorMap::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                    const QCPRange& inKeyRange) const
{
    foundRange = false;
    const auto source = latestSource();
    if (!source)
        return {};
    if (inKeyRange != QCPRange())
    {
        // Columns of an unknown width have no extent, and are not left out for it.
        const auto columns = qcp::algo2d::columnsExtent(*source, cellLayout());
        if (columns && (columns->upper < inKeyRange.lower || columns->lower > inKeyRange.upper))
            return {};
    }
    return source->yRange(foundRange, inSignDomain);
}

qcp::algo2d::CellLayout QCPColorMap::cellLayout() const
{
    const auto cellsOn = [](const QCPAxis* axis)
    { return axis ? qcp::algo2d::CellAxis { axis->scale(), axis->range() } : qcp::algo2d::CellAxis {}; };
    return { cellsOn(keyAxisRaw()), cellsOn(valueAxisRaw()), mGapThreshold, mTightBoundary };
}

std::optional<double> QCPColorMap::hitTest(QCP::Pixels at, QVariant* details) const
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
    return (mParentPlot ? mParentPlot->selectionTolerance().px : 5.0) * 0.99;
}

std::optional<qcp::algo2d::CellIndex> QCPColorMap::cellAt(const QPointF& pos) const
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

void QCPColorMap::contoursChanged()
{
    update();
}

void QCPColorMap::setContourLevels(const QVector<double>& levels)
{
    const QCPEmissionScope scope;
    // Always applied: it also turns automatic levels off, which the levels alone do not show.
    const QVector<double> before = contourLevels();
    update();
    mContours.setLevels(levels);
    contoursChanged();
    if (contourLevels() == before)
        return;
    qcpEmit(this, mParentPlot, &QCPColorMap::contourLevelsChanged, contourLevels());
}

void QCPColorMap::setContourPen(const QPen& pen)
{
    const QCPEmissionScope scope;
    if (pen == contourPen())
        return;
    update();
    mContours.setPen(pen);
    contoursChanged();
    qcpEmit(this, mParentPlot, &QCPColorMap::contourPenChanged, contourPen());
}

void QCPColorMap::setContourStyles(const QVector<QCPContourStyle>& styles)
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
    qcpEmit(this, mParentPlot, &QCPColorMap::contourStylesChanged);
}

void QCPColorMap::setContourLabelFormat(const QCPContourLabelFormat& format)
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
    qcpEmit(this, mParentPlot, &QCPColorMap::contourLabelFormatChanged);
}

void QCPColorMap::setContourLabelEnabled(bool enabled)
{
    const QCPEmissionScope scope;
    if (enabled == mContours.labelsEnabled())
        return;
    update();
    mContours.setLabelsEnabled(enabled);
    contoursChanged();
    qcpEmit(this, mParentPlot, &QCPColorMap::contourLabelEnabledChanged, contourLabelEnabled());
}

void QCPColorMap::setAutoContourLevels(int count)
{
    const QCPEmissionScope scope;
    // Automatic levels drop the explicit ones.
    const QVector<double> before = contourLevels();
    update();
    mContours.setAutoLevels(count);
    contoursChanged();
    if (contourLevels() != before)
        qcpEmit(this, mParentPlot, &QCPColorMap::contourLevelsChanged, contourLevels());
}

void QCPColorMap::rescaleDataRange(bool recalc)
{
    bool found = false;
    const QCPRange range = colorDataBounds(found, recalc);
    if (found && QCPRange::validRange(range))
        setDataRange(range);
}
