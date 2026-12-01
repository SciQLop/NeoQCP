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

#include "coordinate-system.h"
#include "painting/draw-context.h"

#include "axis/axis.h"
#include "core.h"
#include "datasource/graph-resampler.h"
#include "layer.h"
#include "layoutelements/area.h"
#include "layoutelements/layoutelement-axisrect.h"
#include "misuse.h"
#include "plottables/plottable.h"

#include <atomic>

quint64 qcp::nextSystemRevision()
{
    static std::atomic<quint64> counter { 0 };
    return ++counter;
}

/*! \class QCPCoordinateSystem
  \brief The mapping of one axis pair of an area.

  See the class documentation in coordinate-system.h.
*/

QCPCoordinateSystem::QCPCoordinateSystem(QCPArea* area, QCPAxisBase* keyAxis,
                                         QCPAxisBase* valueAxis)
        : QObject(area), mArea(area), mKeyAxis(keyAxis), mValueAxis(valueAxis)
{
}

QCPCoordinateSystem::~QCPCoordinateSystem()
{
    // Out of the area's children: a slot on destroyed() (just below) may delete the plot, whose
    // own teardown would otherwise free this object a second time while its destructor runs.
    beginTeardown(this);
}

bool QCPCoordinateSystem::usesAxis(const QCPAxisBase* axis) const
{
    return axis && (axis == mKeyAxis || axis == mValueAxis);
}

QCustomPlot* QCPCoordinateSystem::teardownPlot() const
{
    return mArea ? mArea->teardownPlot() : nullptr;
}

/*! \internal

  The default clip is the system's rect: a system whose drawing is shaped says so by overriding
  this.
*/
bool QCPCoordinateSystem::clipsToPath() const
{
    return false;
}

QPainterPath QCPCoordinateSystem::clipPath() const
{
    QPainterPath path;
    path.addRect(clipRect());
    return path;
}

/*! \internal

  The default hit area accepts every pixel: a system says what it draws, not what it does not.
*/
bool QCPCoordinateSystem::contains([[maybe_unused]] QPointF pixel) const
{
    return true;
}

/*! \internal

  A legend icon draws a recording fitted into its own rect, whatever frame it was recorded in.
*/
QCPTransform QCPCoordinateSystem::iconTransform(const QCPDataBox& box, const QRectF& rect) const
{
    return QCPTransform::fitted(box, rect);
}

/*! \internal

  The default keeps no window: every transform change remakes the recording.
*/
QCPKeyWindow QCPCoordinateSystem::keyWindow() const
{
    return { };
}

QCPHandle<QCPArea> QCPCoordinateSystem::area() const
{
    return QCPHandle<QCPArea>(mArea);
}

QCPHandle<QCPAxisBase> QCPCoordinateSystem::keyAxis() const
{
    return QCPHandle<QCPAxisBase>(mKeyAxis);
}

QCPHandle<QCPAxisBase> QCPCoordinateSystem::valueAxis() const
{
    return QCPHandle<QCPAxisBase>(mValueAxis);
}

/*! \internal

  A system answers with the plottables that joined it: the cartesian projection of its axes is the
  frame they draw through, so no other rule can disagree.
*/
QList<QCPPlottableOps<QCPPlottable>> QCPCoordinateSystem::plottables() const
{    QList<QCPPlottableOps<QCPPlottable>> result;
    for (QCPPlottable* plottable : plottablesRaw())
        result << QCPPlottableOps<QCPPlottable>(plottable);
    return result;
}

/*! \internal

  The plottables raw: QCPAxisBase::plottables collects them per axis (K8).
*/
QList<QCPPlottable*> QCPCoordinateSystem::plottablesRaw() const
{
    QList<QCPPlottable*> result;
    QCustomPlot* plot = mArea ? mArea->parentPlot() : nullptr;
    if (!plot)
        return result;
    // simplify: one scan of the plot's plottables per call, as keyAxis()/valueAxis() would need:
    // an index on the system when a plot holds enough of them.
    for (QCPPlottable* plottable : plot->plottablesRaw())
        if (plottable->systemRaw() == this)
            result << plottable;
    return result;
}

/*! \internal

  One mapping change, one signal: the revision is what a recording compares, the signal what the
  area listens to in order to dirty its layers.
*/
void QCPCoordinateSystem::bumpRevision()
{
    // The revision always moves, so no frame is ever reused; the signal costs nothing when nobody
    // listens, and every axis setter of a drag or a pan goes through here.
    mRevision = qcp::nextSystemRevision();
    if (!listens())
        return;
    qcpEmitHeard(this, mArea ? mArea->parentPlot() : nullptr, &QCPCoordinateSystem::changed);
}

/*! \internal

  A subclass calls this when a parameter of its own moved: every layer that draws what this system
  maps is dirtied, and the revision moves so no frame reuses the old mapping. The signal alone marks
  nothing, and an area only listens to its axes' ranges: a mapping of the user's own changes with no
  axis in sight.

  The layers are marked first and the revision moves last, because \ref bumpRevision emits
  \ref changed and a slot may answer by deleting this system (an axis deleted mid-drag): after that
  emission nothing here may read the object again.
*/
void QCPCoordinateSystem::parametersChanged()
{
    QCPArea* area = mArea;
    if (area)
    {
        area->markAffectedLayersDirty(true);
        QCustomPlot* plot = area->parentPlot();
        // Items measure their frames in the systems of their positions: each layer knows which
        // areas those are, so ask it instead of walking every item.
        for (int i = 0; plot && i < plot->layerCount(); ++i)
            if (QCPLayer* layer = plot->layer(i); layer && layer->itemsUseArea(area))
                layer->invalidatePaintBuffer();
    }
    bumpRevision();
}

/*! \internal

  Keeps the count \ref listens() answers with: the connections cannot be counted on every range set.
*/
void QCPCoordinateSystem::connectNotify(const QMetaMethod& signal)
{
    if (signal == QMetaMethod::fromSignal(&QCPCoordinateSystem::changed))
        ++mChangedListeners;
    QObject::connectNotify(signal);
}

/*! \internal */
void QCPCoordinateSystem::disconnectNotify(const QMetaMethod& signal)
{
    if (signal == QMetaMethod::fromSignal(&QCPCoordinateSystem::changed))
        --mChangedListeners;
    QObject::disconnectNotify(signal);
}

/*! \class QCPCartesianSystem
  \brief The two-axis frame of an axis rect.

  The transform is the one QCPAxis draws with, and the hit area is the rect's, as the plottable hit
  test has always read it.
*/

QCPCartesianSystem::QCPCartesianSystem(QCPAxisRect* rect, QCPAxis* key, QCPAxis* value)
        : QCPCoordinateSystem(rect, key, value)
{
}

QCPTransform QCPCartesianSystem::transform() const
{
    return QCPTransform(static_cast<QCPAxis*>(mKeyAxis), static_cast<QCPAxis*>(mValueAxis));
}

QRect QCPCartesianSystem::clipRect() const
{
    const QCPAxis* key = static_cast<QCPAxis*>(mKeyAxis);
    const QCPAxis* value = static_cast<QCPAxis*>(mValueAxis);
    const QCPAxisRect* keyRect = key ? key->axisRectRaw() : nullptr;
    const QCPAxisRect* valueRect = value ? value->axisRectRaw() : nullptr;
    if (!keyRect || !valueRect)
        return { };
    return keyRect->rect() & valueRect->rect();
}

/*! \internal

  The rule the plottable hit test has always used: the rect, or every pixel while the plot lets
  clicks outside the rect select plottables. An unusable frame accepts, so a stale recording never
  swallows a click.
*/
bool QCPCartesianSystem::contains(QPointF pixel) const
{
    const QCPAxis* key = static_cast<QCPAxis*>(mKeyAxis);
    const QCPAxisRect* rect = key ? key->axisRectRaw() : nullptr;
    if (!rect || !mArea)
        return true;
    QCustomPlot* plot = mArea->parentPlot().get();
    if (!plot)
        return true;
    if (!transform().valid())
        return true;
    return rect->rect().contains(pixel.toPoint())
        || plot->interactions().testFlag(QCP::iSelectPlottablesBeyondAxisRect);
}

QCPKeyWindow QCPCartesianSystem::keyWindow() const
{
    const QCPAxis* key = static_cast<QCPAxis*>(mKeyAxis);
    if (!key)
        return { };
    return { qcp::algo::lineCacheKeyRange(key->range(), key->scale()), qcpKeyPixelsPerUnit(key),
             key->scale(), qcpKeyPixelsPerScaleUnit(key) };
}

QCP::Capabilities QCPCartesianSystem::capabilities() const
{
    return QCP::capRectangular | QCP::capStraightKey | QCP::capColourScale | QCP::capLanes
        | QCP::capStraightSegments;
}
