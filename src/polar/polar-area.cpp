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

#include "polar-area.h"
#include "angularaxis.h"
#include "polargraph.h"
#include "polargrid.h"
#include "radialaxis.h"
#include <QPainterPath>
#include <QScopedValueRollback>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

#include "../coordinate-system-polar.h"
#include "../core.h"
#include "../items/item.h"
#include "../layoutelements/layoutelement-colorscale.h"
#include "../items/item-text.h"
#include "../items/item-tracer.h"
#include "../layoutelements/axisrect-shortcuts.h"
#include "../misuse.h"
#include "../painting/painter.h"
#include "../plottables/plottable.h"

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPPolarArea
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPPolarArea
  \brief The container of a polar plot: one angular axis, the radial axes, the grid and the graphs

  The area is a layout element, so it is placed in the plot layout like an axis rect. It computes
  the centre and radius the circular axes are drawn with, and it drags and zooms them.

  \warning In this QCustomPlot version, polar plots are a tech preview. Expect documentation and
  functionality to be incomplete, as well as changing public interfaces in the future.
*/

/*! \fn void QCPPolarArea::rangeZoomFactorChanged(double rangeZoomFactor)

  This signal is emitted when \ref rangeZoomFactor changes, after the plot delivers its deferred
  signals.
*/

/*!
  Creates a polar area with one angular axis, one radial axis and a grid, on the plot's current
  layer.
*/
QCPPolarArea::QCPPolarArea(QCustomPlot* parentPlot)
        : QCPArea(parentPlot), mGrid(new QCPPolarGrid(this))
{
    mAngularAxis = new QCPPolarAxisAngular(this);

    setMinimumSize(QSize(50, 50));
    // The ring's tick labels sit in these: a minimum, as the angular axis asked for, so a larger
    // plot gives the disc more room instead of the labels more margin.
    setMinimumMargins(QMargins(30, 30, 30, 30));

    addRadialAxis();
    mGrid->setRadialAxis(radialAxis());
    colorScaleHost()->setLayerProvider(
        [this]
        {
            QCPLayer* layer = mParentPlot ? mParentPlot->layer(QLatin1String("axes")).get()
                                          : nullptr;
            return layer ? layer : layerRaw();
        });
    if (parentPlot)
        for (QCPLayerable* part : ownedLayerables())
            putOnItsLayer(part);
}

//! The grid goes below the data and the axes above it, as on an axis rect.
void QCPPolarArea::putOnItsLayer(QCPLayerable* part)
{
    part->setLayer(standardLayer(part->parentPlot(), part == mGrid ? QLatin1String("grid")
                                                                   : QLatin1String("axes")));
}

QCPPolarArea::~QCPPolarArea()
{
    beginTeardown(this);
    // An area deleted mid-drag, by delete or deleteLater(), gives the plot its antialiasing back
    // here: it left no plot behind it to do that.
    const QCPEmissionScope scope;
    restoreGestureAntialiasing();
    // Elements leave the inset layout by emitting, so it goes while the plot still delivers.
    destroyInsetLayout();

    colorScaleHost()->destroy();

    delete mGrid; // delete grid here instead of via parent ~QObject for better defined deletion
                  // order
    mGrid = nullptr;

    const QList<QCPPolarAxisRadial*> axes = mRadialAxes;
    for (QCPPolarAxisRadial* axis : axes)
        removeRadialAxisRaw(axis);

    // The angular axis is the plot's child, not the area's: it goes with the area whose geometry
    // it draws, or it would reach back into it once it is gone.
    delete mAngularAxis;
    mAngularAxis = nullptr;
}

/*! \internal

  Draws the background inside the disc the axes are drawn in, where the angular axis used to fill
  and clip it: the rect corners stay clear.
*/
void QCPPolarArea::drawBackgroundBrush(QCPPainter* painter)
{
    // The region clip is a 1-bit mask: filling the disc through it would leave a jagged rim, where
    // the ring used to have an antialiased one.
    QPainterPath disc;
    disc.addEllipse(mCenter, mRadius, mRadius);
    painter->save();
    painter->setAntialiasing(true);
    painter->fillPath(disc, mBackgroundBrush);
    painter->restore();
}

void QCPPolarArea::drawBackgroundPixmap(QCPPainter* painter)
{
    painter->save();
    painter->setClipRegion(exactClipRegion());
    QCPArea::drawBackgroundPixmap(painter);
    painter->restore();
}

QCPCoordinateSystem* QCPPolarArea::createSystem(QCPAxisBase* key, QCPAxisBase* value)
{
    if (key != mAngularAxis || !mRadialAxes.contains(static_cast<QCPPolarAxisRadial*>(value)))
    {
        qcp::reportMisuse(Q_FUNC_INFO,
                          "a polar system is the angular axis and one of its radial axes");
        return nullptr;
    }
    return new QCPPolarSystem(this, static_cast<QCPPolarAxisAngular*>(key),
                              static_cast<QCPPolarAxisRadial*>(value));
}

/*!
  Returns the radial axis with the given \a index.
*/
QCPPolarAxisAngularOps<QCPPolarAxisAngular> QCPPolarArea::angularAxis() const
{
    return QCPPolarAxisAngularOps<QCPPolarAxisAngular>(mAngularAxis);
}

QCPPolarAxisRadialOps<QCPPolarAxisRadial> QCPPolarArea::radialAxis(int index) const
{
    if (index >= 0 && index < mRadialAxes.size())
        return QCPPolarAxisRadialOps<QCPPolarAxisRadial>(mRadialAxes.at(index));
    qDebug() << Q_FUNC_INFO << "invalid index" << index;
    return { };
}

QList<QCPPolarAxisRadialOps<QCPPolarAxisRadial>> QCPPolarArea::radialAxes() const
{
    QList<QCPPolarAxisRadialOps<QCPPolarAxisRadial>> result;
    result.reserve(mRadialAxes.size());
    for (QCPPolarAxisRadial* axis : mRadialAxes)
        result.append(QCPPolarAxisRadialOps<QCPPolarAxisRadial>(axis));
    return result;
}

QCPPolarGridOps<QCPPolarGrid> QCPPolarArea::grid() const
{
    return QCPPolarGridOps<QCPPolarGrid>(mGrid);
}

QCPColorScaleOps<QCPColorScale> QCPPolarArea::colorScale()
{
    return ownedColorScale();
}

QCP::PixelLength QCPPolarArea::colorScaleGap() const
{
    return colorScaleHost()->gap();
}

void QCPPolarArea::setColorScaleGap(QCP::PixelLength gap)
{
    QCP_CHECK_OR_RETURN(std::isfinite(gap.px) && gap.px >= 0.0,
                        "a colour scale gap is zero or more");
    if (gap.px == colorScaleHost()->gap().px)
        return;
    colorScaleHost()->setGap(gap);
    markLayoutAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPPolarArea::colorScaleGapChanged, this->colorScaleGap());
}

int QCPPolarArea::calculateAutoMargin(QCP::MarginSide side)
{
    // The base function returns the margin in place too: the bar's room would add up on each layout.
    return colorScaleHost()->margin(side, QCP::getMarginValue(minimumMargins(), side));
}

/*!
  Adds a radial axis to this area. A null handle creates one.

  Returns an empty handle if this area, the plot, or \a axisHandle itself is being destroyed, and
  for an axis this area already holds. An axis of another area is reported as misuse: the handle is
  alive, so nothing quiet is asked of it.
*/
QCPPolarAxisRadialOps<QCPPolarAxisRadial> QCPPolarArea::addRadialAxis(
    const QCPHandle<QCPPolarAxisRadial>& axisHandle)
{
    // An area on its way out adds nothing, and neither does a live area of a dying plot: a slot one
    // of its axes runs may ask, and a new radial axis would die in a teardown that can no longer
    // hand it out. An area without a plot takes axes all the same: it joins a plot later.
    if (isBeingDestroyed() || qcp::detail::goingAway(mParentPlot))
        return { };
    const qcp::HandleRead<QCPPolarAxisRadial> read =
        axisHandle.read(nullptr, "the radial axis handle is dead");
    if (read.refused())
        return { };
    QCPPolarAxisRadial* const axis = read.live();
    // An axis that left this area and started its destructor is not listed again: its own teardown
    // unlisted it once already, and the row would outlive it.
    if (qcp::detail::goingAwayWithArea(axis))
        return { };
    if (!axis)
    {
        const auto newAxis = new QCPPolarAxisRadial(this);
        mRadialAxes.append(newAxis);
        if (mParentPlot)
            putOnItsLayer(newAxis);
        return QCPPolarAxisRadialOps<QCPPolarAxisRadial>(newAxis);
    }
    // Another area's radial axis stays that area's: this one cannot take it, and silence would hide
    // a caller that meant an axis of its own. Reported, then answered empty. An axis this area
    // already holds is no misuse: the empty handle the documentation promises.
    QCP_CHECK_OR_RETURN(mRadialAxes.contains(axis), "the radial axis belongs to another area", { });
    return { };
}

/*!
  Removes the given radial axis from this area and deletes it. An axis of another area, and one
  this area does not hold, is reported as misuse; nothing is deleted.

  The axis leaves at once and is freed later, like every other removal: a slot it runs finds it
  gone from the area, its handle reads GoingAway, and \ref QObject::destroyed fires when the event
  loop frees it.
*/
void QCPPolarArea::removeRadialAxis(const QCPHandle<QCPPolarAxisRadial>& axisHandle)
{
    QCPPolarAxisRadial* const target
        = axisHandle.read("no radial axis given", "the radial axis handle is dead").live();
    if (!target)
        return;
    // The area's own teardown drops the systems with the axis still listed: a slot reached then
    // asks for the removal that is already running.
    if (qcp::detail::goingAway(this))
        return;
    QCP_CHECK_OR_RETURN(mRadialAxes.contains(target),
                        "the radial axis is not one of this area's");
    removeRadialAxisRaw(target);
}

/*! \internal

  Takes \a axis out of the area without freeing it: it is marked retired first (a slot the removal
  runs must find it gone), the systems that map through it go, and it leaves the area and the plot
  it named. Null if \a axis is not this area's.
*/
std::unique_ptr<QCPPolarAxisRadial> QCPPolarArea::takeRadialAxis(QCPPolarAxisRadial* axis)
{
    if (!axis || !mRadialAxes.contains(axis))
        return {};
    // The systems go while the axis still exists, and a slot a destructor runs may delete the axis
    // or this area: the guarded pointer is what answers afterwards.
    const QPointer<QCPPolarAxisRadial> alive(axis);
    qcp::detail::markRetired(*axis);
    mRadialAxes.removeOne(axis);
    dropSystemsUsing(axis);
    if (!alive || qcp::detail::destructorStarted(axis))
        return {};
    // What ~QCPAxisBase does for a deferred free, done now, as QCPAxisRect::takeAxis does it: no
    // link outlives the removal, and a slot the removal runs never reads a link to a retired axis.
    axis->detachLinks();
    axis->setParent(nullptr);
    // The shared leave path, as QCPAxisRect::takeAxis uses it: the axis leaves its layer and drops
    // the mouse grab before anything frees it, and the plot it named is still readable here.
    axis->leaveThePlot();
    axis->mArea = nullptr;
    if (!isBeingDestroyed())
        qcpEmit(this, mParentPlot, &QCPPolarArea::radialAxisRemoved, axis);
    return std::unique_ptr<QCPPolarAxisRadial>(axis);
}

bool QCPPolarArea::removeRadialAxisRaw(QCPPolarAxisRadial* axis)
{
    if (!mRadialAxes.contains(axis))
    {
        qDebug() << Q_FUNC_INFO << "Radial axis not in list:" << reinterpret_cast<quintptr>(axis);
        return false;
    }
    if (isBeingDestroyed())
    {
        freeRadialAxisOnTeardown(axis);
        return true;
    }
    // The take tells the systems, and a slot there may delete the plot: takeAndRetire() guards it.
    qcp::detail::takeAndRetire(axis, [this, axis] { return takeRadialAxis(axis); }, mParentPlot);
    return true;
}

/*! \internal

  The area's own teardown, and the plot's through it: a destructor frees what it owns, so nothing is
  queued here. Only the branch of removeRadialAxisRaw that runs while this area is being destroyed
  reaches this call.
*/
void QCPPolarArea::freeRadialAxisOnTeardown(QCPPolarAxisRadial* axis)
{
    mRadialAxes.removeOne(axis);
    // A slot a destructor ran may have asked for this removal again: the axis is leaving anyway,
    // and deleting it here would free it twice (see QCPTeardown).
    if (!qcp::detail::goingAway(axis))
        delete axis;
}

/*!
  Returns the region the area's background pixmap is clipped to: the disc the angular axis draws.
*/
QRegion QCPPolarArea::exactClipRegion() const
{
    return QRegion(mCenter.x() - mRadius, mCenter.y() - mRadius, qRound(2 * mRadius),
                   qRound(2 * mRadius), QRegion::Ellipse);
}

QCPRatioTransform QCPPolarArea::ratioTransform() const
{
    return QCPRatioTransform::fitted(rect());
}

QPainterPath QCPPolarArea::clipPath() const
{
    QPainterPath disc;
    disc.addEllipse(mCenter, mRadius, mRadius);
    return disc;
}

/*!
  Returns the polar graphs drawn on this area, as handles: the plottables whose coordinate system
  belongs to it. The plot owns them: \ref QCustomPlot::remove and \ref QCustomPlot::take move and
  delete them.
*/
QList<QCPPolarGraphOps<QCPPolarGraph>> QCPPolarArea::graphs() const
{
    QList<QCPPolarGraphOps<QCPPolarGraph>> result;
    for (QCPPolarGraph* graph : graphsRaw())
        result.append(QCPPolarGraphOps<QCPPolarGraph>(graph));
    return result;
}

QList<QCPPolarGraph*> QCPPolarArea::graphsRaw() const
{
    QList<QCPPolarGraph*> result;
    if (!mParentPlot)
        return result;
    for (QCPPlottable* plottable : mParentPlot->plottablesRaw())
        if (auto* graph = qobject_cast<QCPPolarGraph*>(plottable))
            if (graph->system() && graph->system()->area() == this)
                result.append(graph);
    return result;
}

/*!
  Sets the factor a wheel step zooms every radial range by, around the radius under the cursor.
*/
void QCPPolarArea::setRangeZoomFactor(double factor)
{
    if (factor == mRangeZoomFactor)
        return;
    mRangeZoomFactor = factor;
    qcpEmit(this, mParentPlot, &QCPPolarArea::rangeZoomFactorChanged, rangeZoomFactor());
}

/*!
  Rescales every radial axis of this area to the plottables on it, as QCPAxisBase::rescale() does for
  one axis. The angular axis keeps its full turn: it has no data range of its own (one rule for it,
  whether the fit comes from here or from \ref QCustomPlot::rescaleAxes).
*/
void QCPPolarArea::rescale(const QCPRescaleOptions& options)
{
    QCP_CHECK_OR_RETURN(!options.margin || qcp::validRescaleMargin(*options.margin),
                        "a rescale margin is a fraction: finite and not negative", );
    for (const QCPHandle<QCPPolarAxisRadial>& axis : radialAxes())
        if (axis) // a rangeChanged slot may delete the others
            axis->rescale(options);
}

/* inherits documentation from base class */
bool QCPPolarArea::plotTakesNewParts() const
{
    return mParentPlot && !qcp::detail::goingAway(mParentPlot);
}

QCPCoordinateSystem* QCPPolarArea::systemToAddTo()
{
    if (!plotTakesNewParts())
        return nullptr;
    QCP_CHECK_OR_RETURN(angularAxis() && radialAxis(0), "the polar area has no axes", nullptr);
    QCPCoordinateSystem* system = this->system(angularAxis(), radialAxis(0));
    QCP_CHECK_OR_RETURN(system, "the polar axes are not a system of this area", nullptr);
    return system;
}

/*! \internal

  The axes and the grid are the plot's QObject children: an area that leaves its plot takes them out
  with it, or they would keep drawing in a plot the area no longer belongs to.
*/
QList<QCPLayerable*> QCPPolarArea::ownedLayerables() const
{
    QList<QCPLayerable*> parts { mAngularAxis, mGrid };
    for (QCPPolarAxisRadial* axis : mRadialAxes)
        parts.append(axis);
    return parts;
}

/* inherits documentation from base class */
/*! \internal

  Gives the plot the antialiasing a drag forced off. Called when the area leaves the plot and from
  its destructor, so an area deleted mid-drag gives it back too.
*/
void QCPPolarArea::restoreGestureAntialiasing()
{
    QCustomPlot* const plot = mParentPlot;
    if (!plot || qcp::detail::goingAway(plot))
        return;
    if (mDragging && plot->noAntialiasingOnDrag())
    {
        plot->setAntialiasedElements(mAADragBackup);
        plot->setNotAntialiasedElements(mNotAADragBackup);
    }
    mDragging = false;
}

/* inherits documentation from base class */
void QCPPolarArea::leaveThePlot()
{
    // A drag that ends because the area leaves gives the plot its antialiasing back.
    restoreGestureAntialiasing();
    colorScaleHost()->leavePlot();
    for (QCPLayerable* part : ownedLayerables())
        if (part)
        {
            part->leaveThePlot();
            // The plot was their QObject parent: with it gone they belong to the area that draws them,
            // or deleting the plot they left would delete them under a moved area.
            part->setParent(this);
        }
    QCPArea::leaveThePlot();
}

/* inherits documentation from base class */
void QCPPolarArea::parentPlotInitialized(QCustomPlot* parentPlot)
{
    QCPArea::parentPlotInitialized(parentPlot);
    // A taken area brings its axes and grid back: they are made once with it and join the plot it
    // joins, on the layer a fresh one would land on.
    for (QCPLayerable* part : ownedLayerables())
    {
        if (!part)
            continue;
        if (!part->parent()) // an axis made without a plot: the plot finds its parts by their parents
            part->setParent(this);
        if (!part->parentPlot())
            part->initializeParentPlot(parentPlot);
        if (!part->layer())
            putOnItsLayer(part);
    }
    colorScaleHost()->joinPlot(parentPlot);
}

/* inherits documentation from base class */
void QCPPolarArea::updateLayout(UpdatePhase phase)
{
    colorScaleHost()->beginLayout(phase);

    QCPArea::updateLayout(phase);

    switch (phase)
    {
        case upPreparation:
        {
            if (mAngularAxis)
                mAngularAxis->setupTickVectors();
            for (QCPPolarAxisRadial* axis : mRadialAxes)
                axis->setupTickVectors();
            break;
        }
        case upLayout:
        {
            mCenter = mRect.center();
            mRadius = 0.5 * qMin(qAbs(mRect.width()), qAbs(mRect.height()));
            if (mRadius < 1) // might be if fully zoomed out
                mRadius = 1;
            for (QCPPolarAxisRadial* axis : mRadialAxes)
                axis->updateGeometry(mCenter, mRadius);
            break;
        }
        default:
            break;
    }

    colorScaleHost()->endLayout(phase);
}

/* inherits documentation from base class */
QList<QCPHandle<QCPAxisBase>> QCPPolarArea::allAxes() const
{
    QList<QCPHandle<QCPAxisBase>> result;
    const QList<QCPAxisBase*> rawAxes = allAxesRaw();
    result.reserve(rawAxes.size());
    for (QCPAxisBase* axis : rawAxes)
        result << QCPHandle<QCPAxisBase>(axis);
    return result;
}

QList<QCPAxisBase*> QCPPolarArea::allAxesRaw() const
{
    QList<QCPAxisBase*> result;
    if (mAngularAxis)
        result << mAngularAxis;
    result.reserve(result.size() + mRadialAxes.size());
    for (QCPPolarAxisRadial* axis : mRadialAxes)
        result << axis;
    return result;
}

/*! \internal

  Dirties every layer a change of an axis' range moves: the angular and radial axes and the grid,
  then what each graph and its items draw. Mirrors QCPAxisRect::markAffectedLayersDirty.
*/
void QCPPolarArea::markAffectedLayersDirty(bool invalidate)
{
    QVarLengthArray<QCPLayer*, 8> seen;
    auto markOnce = [&](QCPLayer* l)
    {
        if (l && !seen.contains(l))
        {
            seen.append(l);
            if (invalidate)
                l->invalidatePaintBuffer();
            else
                l->markDirty();
        }
    };
    if (mAngularAxis)
        markOnce(mAngularAxis->layerRaw());
    for (QCPPolarAxisRadial* axis : mRadialAxes)
        markOnce(axis->layerRaw());
    if (mGrid)
        markOnce(mGrid->layerRaw());
    if (!mParentPlot)
        return;
    // The plottables of this area's systems draw in the disc too, wherever their layer sits: the
    // same one-pass selection by system the axis rect uses.
    for (QCPPlottable* plottable : mParentPlot->plottablesRaw())
    {
        if (QCPCoordinateSystem* system = plottable->systemRaw();
            system && system->areaRaw() == this)
        {
            markOnce(plottable->layerRaw());
            for (QCPLayer* dependent : plottable->dependentLayersRaw())
                markOnce(dependent);
        }
    }
    // The items drawn in this disc mark their own layers too, wherever those sit: a rotation is not
    // an axis range change, and nothing else tells an item's layer that its pixels moved. Each layer
    // knows which areas its item positions measure in, so ask it instead of walking every item.
    for (int i = 0; i < mParentPlot->layerCount(); ++i)
        if (QCPLayer* layer = mParentPlot->layer(i); layer && layer->itemsUseArea(this))
            markOnce(layer);
}

void QCPPolarArea::markLayoutAppearanceDirty()
{
    if (!mParentPlot) // the constructor sets sizes before there is a plot to mark
        return QCPLayoutElement::markLayoutAppearanceDirty();
    // Not just the area's own layer: a pending translation would keep the axes, grid and plottables
    // of this disc at their old pixels.
    markAffectedLayersDirty(true);
    QCPLayoutElement::markLayoutAppearanceDirty();
}

void QCPPolarArea::mousePressEvent(QMouseEvent* event, [[maybe_unused]] const QVariant& details)
{
    if (event->buttons() & Qt::LeftButton)
    {
        mDragging = true;
        if (mParentPlot->noAntialiasingOnDrag())
        {
            mAADragBackup = mParentPlot->antialiasedElements();
            mNotAADragBackup = mParentPlot->notAntialiasedElements();
        }

        if (mParentPlot->interactions().testFlag(QCP::iRangeDrag))
        {
            if (mAngularAxis)
                mDragAngularStart = mAngularAxis->range();
            mDragRadialStart.clear();
            for (QCPPolarAxisRadial* axis : mRadialAxes)
                mDragRadialStart.append({ axis, axis->range() });
        }
    }
}

void QCPPolarArea::mouseMoveEvent(QMouseEvent* event, const QPointF& startPos)
{
    bool doReplot = false;
    const QPointer<QCPPolarArea> alive(this);
    if (mDragging && mParentPlot->interactions().testFlag(QCP::iRangeDrag))
    {
        // angular axis:
        if (mAngularAxis && mAngularAxis->rangeDraggable())
        {
            doReplot = true;
            double angleCoordStart, radiusCoordStart;
            double angleCoord, radiusCoord;
            mAngularAxis->pixelToCoord(startPos, angleCoordStart, radiusCoordStart);
            mAngularAxis->pixelToCoord(event->pos(), angleCoord, radiusCoord);
            double diff = angleCoordStart - angleCoord;
            qcp::detail::commitRange(*mAngularAxis,
                                     QCPRange(mDragAngularStart.lower + diff,
                                              mDragAngularStart.upper + diff),
                                     QCPAxisBase::RangeOrigin::Derived);
            if (!alive)
                return;
        }

        // radial axes:
        const auto dragStart = mDragRadialStart;
        for (const auto& [axis, start] : dragStart)
        {
            if (!alive)
                break;
            if (!axis || !axis->rangeDraggable())
                continue;
            doReplot = true;
            double angleCoordStart, radiusCoordStart;
            double angleCoord, radiusCoord;
            axis->pixelToCoord(startPos, angleCoordStart, radiusCoordStart);
            axis->pixelToCoord(event->pos(), angleCoord, radiusCoord);
            if (axis->scale().isLinear())
            {
                double diff = radiusCoordStart - radiusCoord;
                qcp::detail::commitRange(*axis, QCPRange(start.lower + diff, start.upper + diff),
                                         QCPAxisBase::RangeOrigin::Derived);
            }
            else if (axis->scale().isLog())
            {
                if (radiusCoord != 0)
                {
                    double diff = radiusCoordStart / radiusCoord;
                    qcp::detail::commitRange(*axis, QCPRange(start.lower * diff,
                                                              start.upper * diff),
                                             QCPAxisBase::RangeOrigin::Derived);
                }
            }
            else // symlog: the pointer's travel is an offset in scale space
            {
                const QCPScale& scale = axis->scale();
                const double travelled
                    = scale.toScale(radiusCoordStart) - scale.toScale(radiusCoord);
                qcp::detail::commitRange(*axis, scale.shifted(start, travelled),
                                         QCPAxisBase::RangeOrigin::Derived);
            }
        }
        if (alive && doReplot)
        {
            if (mParentPlot->noAntialiasingOnDrag())
                mParentPlot->setNotAntialiasedElements(QCP::aeAll);
            mParentPlot->requestReplot();
        }
    }
}

void QCPPolarArea::mouseReleaseEvent([[maybe_unused]] QMouseEvent* event,
                                     [[maybe_unused]] const QPointF& startPos)
{
    mDragging = false;
    if (mParentPlot->noAntialiasingOnDrag())
    {
        mParentPlot->setAntialiasedElements(mAADragBackup);
        mParentPlot->setNotAntialiasedElements(mNotAADragBackup);
    }
}

void QCPPolarArea::wheelEvent(QWheelEvent* event)
{
    bool doReplot = false;
    const QPointer<QCPPolarArea> alive(this);
    if (mParentPlot->interactions().testFlag(QCP::iRangeZoom))
    {
        const double delta = event->angleDelta().y();
        if (delta == 0) // no step asked for: a zoom that changes no range is no answer
            return;
        const QPointF pos = event->position();
        const double wheelSteps = delta / 120.0; // a single step delta is +/- 120

        if (mAngularAxis && mAngularAxis->rangeZoomable())
        {
            double angleCoord, radiusCoord;
            mAngularAxis->pixelToCoord(pos, angleCoord, radiusCoord);
            qcp::detail::scaleRange(*mAngularAxis, qPow(mRangeZoomFactor, wheelSteps), angleCoord);
            if (!alive)
                return;
        }
        const QList<QPointer<QCPPolarAxisRadial>> axes(mRadialAxes.begin(), mRadialAxes.end());
        for (const QPointer<QCPPolarAxisRadial>& axis : axes)
        {
            if (!alive)
                break;
            if (!axis || !axis->rangeZoomable())
                continue;
            doReplot = true;
            double angleCoord, radiusCoord;
            axis->pixelToCoord(pos, angleCoord, radiusCoord);
            qcp::detail::scaleRange(*axis, qPow(mRangeZoomFactor, wheelSteps), radiusCoord);
        }
    }
    if (alive && doReplot)
        mParentPlot->requestReplot();
}

/*!
  A tracer following \a target at \a key, styled by QCPTracerOptions. The target must be a
  QCPPolarGraph on this area; a dead, foreign or unfollowable target is misuse, reported once, and
  gives an empty handle.
*/
QCPItemTracerOps<QCPItemTracer, void> QCPPolarArea::tracer(const QCPHandle<QCPPlottable>& target,
                                                          double key)
{
    return tracer(target, key, QCPTracerOptions { });
}

QCPItemTracerOps<QCPItemTracer, void> QCPPolarArea::tracer(const QCPHandle<QCPPlottable>& targetHandle,
                                                          double key,
                                                          const QCPTracerOptions& options)
{
    QCP_CHECK_OR_RETURN(parentPlot(), "the polar area is not in a plot", { });
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const qcp::MisuseSite site(std::source_location::current());
    return qcp::detail::tracerOn(*this, targetHandle, key, options,
                                 "the tracer's target must be on this polar area");
}

QList<QCPPolarBarsOps<QCPPolarBars>> QCPPolarArea::pieOf(const std::vector<double>& values,
                                                         const QCPPieOptions& options)
{
    const auto optional = [&](auto size) { return size == 0 || std::size_t(size) == values.size(); };
    QCP_CHECK_OR_RETURN(std::ranges::all_of(values, [](double v) { return std::isfinite(v) && v >= 0.0; }),
                        "a share is finite and not negative", { });
    const double sum = std::accumulate(values.begin(), values.end(), 0.0);
    QCP_CHECK_OR_RETURN(std::isfinite(sum) && sum > 0.0, "a pie needs a value above 0", { });
    QCP_CHECK_OR_RETURN(optional(options.names.size()) && optional(options.explode.size())
                            && optional(options.brushes.size()),
                        "names, explode and brushes have one entry for each value, or none", { });
    QCP_CHECK_OR_RETURN(
        std::ranges::all_of(options.explode, [](double d) { return std::isfinite(d) && d >= 0.0; }),
        "a wedge moves outward by a finite distance, 0 or more", { });
    QCP_CHECK_OR_RETURN(options.hole >= 0.0 && options.hole < 1.0, "a hole is at least 0 and less than 1", { });

    const QCPEmissionScope scope;
    const double furthest = options.explode.empty() ? 0.0 : *std::ranges::max_element(options.explode);
    const auto angular = angularAxis();
    const auto radial = radialAxis();
    QCP_CHECK_OR_RETURN(angular && radial, "a pie needs both axes of its area", { });
    angular->setVisible(false);
    radial->setVisible(false);
    grid()->setVisible(false);
    radial->setRange(0, (options.names.isEmpty() ? 1.02 : 1.25) + furthest);

    const QCPRange turn = angular->range();
    QList<QCPPolarBarsOps<QCPPolarBars>> wedges;
    double before = 0.0;
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        const double share = values[i] / sum, middle = turn.lower + (before + share / 2) * turn.size();
        const double explode = options.explode.empty() ? 0.0 : options.explode[i];
        before += share;
        const auto wedge = add<QCPPolarBars>();
        QCPPlottable* const part = wedge.read(nullptr, nullptr).live();
        if (!part)
            return wedges;
        const QColor color = wedge->cycleColor();
        wedge->setBrush(options.brushes.empty() ? QBrush(color) : options.brushes[i]);
        wedge->setPen(options.pen.value_or(QPen(Qt::white)));
        wedge->setExplode(explode);
        wedge->setData(std::vector { middle }, std::vector { 1.0 }, std::vector { share * turn.size() },
                       std::vector { options.hole });
        wedge->setWantsLegend(!options.names.isEmpty());
        wedges << wedge;
        // A label goes and hides with its wedge.
        const auto keepWith = [&](const QCPHandle<QCPItem>& label)
        {
            const QScopedValueRollback internally(qcp::detail::connectingInternally(), true);
            connect(part, &QCPPlottable::visibleChanged, label.get(), &QCPItem::setVisible);
            const auto drop = [label]
            {
                const QCPItem* const live = label.read(nullptr, nullptr).live();
                if (live && !qcp::detail::goingAway(live->parentPlot().get()))
                    label.remove();
            };
            connect(part, &QObject::destroyed, label.get(), drop);
            connect(mParentPlot, &QCustomPlot::plottableRemoved, label.get(),
                    [drop, part](const QCPPlottable* removed)
                    {
                        if (removed == part)
                            drop();
                    });
        };
        if (!options.names.isEmpty())
            wedge->setName(options.names[qsizetype(i)]);
        if (share > 0.0 && !options.names.isEmpty())
        {
            // The side of the text that faces the pie: left of it on the right half, none at the top.
            const double across = std::cos(angular->coordToAngleRad(middle));
            const auto label = text(QCP::Data { middle, 1.08 + explode }, wedge->name());
            label->setPositionAlignment(Qt::AlignVCenter
                                        | (across > 0.1       ? Qt::AlignLeft
                                               : across < -0.1 ? Qt::AlignRight
                                                               : Qt::AlignHCenter));
            label->setClipToAxisRect(false);
            keepWith(label);
        }
        if (share > 0.0 && options.shares)
        {
            const auto label = text(QCP::Data { middle, std::max(0.6, (1 + options.hole) / 2) + explode },
                                    QStringLiteral("%1 %").arg(100 * share, 0, 'f', 1));
            label->setPositionAlignment(Qt::AlignCenter);
            keepWith(label);
        }
    }
    return wedges;
}

QCPItemTextOps<QCPItemText, void> QCPPolarArea::text(QCP::Position at, const QString& text,
                                                     const QCPTextStyle& style)
{
    const QCPItemTextOps<QCPItemText, void> item = add<QCPItemText>();
    if (!item)
        return item;
    item->setPosition(at);
    item->setText(text);
    qcp::detail::styleText(item.get(), style);
    return item;
}

QCPItemOps<QCPItemAnnotation, void>
QCPPolarArea::annotation(QCP::Position target, QCP::Position at, const QString& text,
                         const QCPAnnotationOptions& options)
{
    const QCPItemOps<QCPItemAnnotation, void> item = add<QCPItemAnnotation>();
    if (!item)
        return item;
    item->position->set(at);
    item->target->set(target);
    item->setText(text);
    qcp::detail::styleAnnotation(item.get(), options);
    return item;
}

QCPItemLineOps<QCPItemLine, void> QCPPolarArea::arrow(QCP::Position from, QCP::Position to,
                                                      const QCPArrowOptions& options)
{
    const QCPItemLineOps<QCPItemLine, void> item = add<QCPItemLine>();
    if (!item)
        return item;
    item->start->set(from);
    item->end->set(to);
    qcp::detail::styleArrow(item.get(), options);
    return item;
}
