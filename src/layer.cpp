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

#include <QScopeGuard>
#include <array>
#include <optional>
#include "Profiling.hpp"

#include "layer.h"

#include "core.h"
#include "coordinate-system.h"
#include "drawable.h"
#include "layout.h"
#include "misuse.h"
#include "layoutelements/area.h"
#include "layoutelements/layoutelement-textelement.h"
#include "layoutelements/layoutelement-axisrect.h"
#include "layoutelements/layoutelement-legend.h"
#include "painting/draw-commands.h"
#include "painting/painter.h"
#include "painting/plottable-rhi-layer.h"
#include "painting/rhi-utils.h"
#include "painting/scatter-rhi-layer.h"
#include "items/item.h"
#include "plottables/plottable.h"
#include "theme.h"

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPLayer
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPLayer
  \brief A layer that may contain objects, to control the rendering order

  The Layering system of QCustomPlot is the mechanism to control the rendering order of the
  elements inside the plot.

  It is based on the two classes QCPLayer and QCPLayerable. QCustomPlot holds an ordered list of
  one or more instances of QCPLayer (see QCustomPlot::addLayer, QCustomPlot::layer,
  QCustomPlot::moveLayer, etc.). When replotting, QCustomPlot goes through the list of layers
  bottom to top and successively draws the layerables of the layers into the paint buffer(s).

  A QCPLayer contains an ordered list of QCPLayerable instances. QCPLayerable is an abstract base
  class from which almost all visible objects derive, like axes, grids, graphs, items, etc.

  \section qcplayer-defaultlayers Default layers

  Initially, QCustomPlot has eight layers: "background", "grid", "maps", "main", "annotations",
  "axes", "legend" and "overlay" (in that order). On top is the "overlay" layer, which only contains the
  QCustomPlot's selection rect (\ref QCustomPlot::selectionRect). The next two layers "axes" and
  "legend" contain the default axes and legend, so they will be drawn above plottables. Below them,
  the "annotations" layer holds the items (text, lines, spans, tracers, shapes), so they are drawn
  above the data. Then comes the "main" layer. It is initially empty and set as the current layer
  (see QCustomPlot::setCurrentLayer). This means, all new plottables are created on this layer by
  default, while new items go to "annotations" whatever the current layer is. The colour maps
  (QCPColorMap, QCPHistogram2D, QCPHexbin, QCPTriangleMap, QCPPolarColorMap) go to the "maps" layer below it while
  the current layer is "main", so a graph stays over a map whatever the order they were added in
  (\ref QCPPlottable::defaultLayerName). The "grid" layer
  contains the QCPGrid instances (which belong tightly to QCPAxis, see \ref QCPAxis::grid). The
  Axis rect background shall be drawn behind everything else, thus the default QCPAxisRect instance
  is placed on the "background" layer. Of course, the layer affiliation of the individual objects
  can be changed as required (\ref QCPLayerable::setLayer).

  \section qcplayer-ordering Controlling the rendering order via layers

  Controlling the ordering of layerables in the plot is easy: Create a new layer in the position
  you want the layerable to be in, e.g. above "main", with \ref QCustomPlot::addLayer. Then set the
  current layer with \ref QCustomPlot::setCurrentLayer to that new layer and finally create the
  objects normally. Plottables and other layerables will be placed on the new layer automatically,
  due to the current layer setting; items ignore it and go to "annotations" unless moved with \ref
  QCPLayerable::setLayer. Alternatively you could also have ignored the current layer setting and
  just moved the objects to the desired layer after creating them.

  It is also possible to move whole layers. For example, If you want the grid to be shown in front
  of all plottables/items on the "main" layer, just move it above "main" with
  QCustomPlot::moveLayer.

  The rendering order within one layer is simply by order of creation or insertion. The item
  created last (or added last to the layer), is drawn on top of all other objects on that layer.

  When a layer is deleted, the objects on it are not deleted with it, but fall on the layer below
  the deleted layer, see QCustomPlot::removeLayer.

  \section qcplayer-buffering Replotting only a specific layer

  If the layer mode (\ref setMode) is set to \ref lmBuffered, you can replot only this specific
  layer by calling \ref replot. In certain situations this can provide better replot performance,
  compared with a full replot of all layers. Upon creation of a new layer, the layer mode is
  initialized to \ref lmLogical. In a new \ref QCustomPlot instance, the "maps", "main",
  "annotations" and "overlay" layers, the last containing the selection rect, are set to \ref
  lmBuffered. A buffered layer with nothing on it draws into a shared buffer, so it costs no
  memory until something joins it; replotting it alone then falls back to a full replot.
*/

/*! \fn void QCPLayer::visibleChanged(bool visible)

  This signal is emitted when \ref visible changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLayer::modeChanged(QCPLayer::LayerMode mode)

  This signal is emitted when \ref mode changes, after the plot delivers its deferred
  signals.
*/

/* start documentation of inline functions */

/*! \fn QList<QCPLayerableOps<QCPLayerable>> QCPLayer::children() const

  Returns a list of handles to all layerables on this layer. The order corresponds to the rendering
  order: layerables with higher indices are drawn above layerables with lower indices.
*/

/*! \fn int QCPLayer::index() const

  Returns the index this layer has in the QCustomPlot. The index is the integer number by which this
  layer can be accessed via \ref QCustomPlot::layer.

  Layers with higher indices will be drawn above layers with lower indices.
*/

/* end documentation of inline functions */

/*!
  Creates a new QCPLayer instance.

  Normally you shouldn't directly instantiate layers, use \ref QCustomPlot::addLayer instead.

  \warning It is not checked that \a layerName is actually a unique layer name in \a parentPlot.
  This check is only performed by \ref QCustomPlot::addLayer.
*/
QCPLayer::QCPLayer(QCustomPlot* parentPlot, const QString& layerName)
        : QObject(parentPlot)
        , mParentPlot(parentPlot)
        , mName(layerName)
        , mIndex(-1)
        , // will be set to a proper value by the QCustomPlot layer creation function
        mVisible(true)
        , mMode(lmLogical)
{
    // Note: no need to make sure layerName is unique, because layer
    // management is done with QCustomPlot functions.
    // A slice's painter holds the address of its QImage: reserve the cap so a slice never moves.
    mSliceImages.reserve(std::size_t(QCPPlottableRhiLayer::kMaxSlices));
}

QCPLayer::~QCPLayer()
{
    beginTeardown(this);
    const QCPEmissionScope scope;
    // A plain delete leaves the plot as removeLayer does. qobject_cast is null when the plot is in
    // ~QObject already, i.e. when it deletes this layer as a QObject child.
    if (auto* plot = qobject_cast<QCustomPlot*>(mParentPlot); plot && plot->mLayers.contains(this))
        plot->unlistLayer(this);

    // Children still here (the last layer, or the plot destructor) are detached and forget this
    // layer in one pass, so they don't try to reach back to it once it is gone. The weak snapshot
    // is taken before the pass, because the pass is what changes mChildren.
    QSet<QCPLayerable*> dying;
    QList<QPointer<QCPLayerable>> detached;
    detached.reserve(mChildren.size());
    for (QCPLayerable* const child : std::as_const(mChildren))
    {
        dying.insert(child);
        detached.append(child);
    }
    removeChildren(dying);
    // Only now, the pass over the children is done: each one hears it left the layer, with no
    // layer. A dying plot delivers nothing, and the delivery queue holds each sender weakly, so a
    // child a slot deletes meanwhile is skipped there.
    for (const QPointer<QCPLayerable>& child : detached)
        if (child)
            child->emitLayerChanged();
}

/*!
  Sets whether this layer is visible or not. If \a visible is set to false, all layerables on this
  layer will be invisible.

  This function doesn't change the visibility property of the layerables (\ref
  QCPLayerable::setVisible), but the \ref QCPLayerable::realVisibility of each layerable takes the
  visibility of the parent layer into account.
*/
void QCPLayer::setVisible(bool visible)
{
    if (visible == mVisible)
        return;
    invalidatePaintBuffer(); // a hidden layer's translation is not a valid stand-in
    mVisible = visible;
    qcpEmit(this, mParentPlot, &QCPLayer::visibleChanged, this->visible());
}

/*!
  Sets the rendering mode of this layer.

  If \a mode is set to \ref lmBuffered for a layer, it will be given a dedicated paint buffer by
  the parent QCustomPlot instance once something is on it (until then it shares a buffer like a
  logical layer, at no memory cost). This means it may be replotted individually by calling \ref
  QCPLayer::replot, without needing to replot all other layers.

  Layers which are set to \ref lmLogical (the default) are used only to define the rendering order
  and can't be replotted individually.

  Note that each layer which is set to \ref lmBuffered requires additional paint buffers for the
  layers below, above and for the layer itself. This increases the memory consumption and
  (slightly) decreases the repainting speed because multiple paint buffers need to be joined. So
  you should carefully choose which layers benefit from having their own paint buffer. A typical
  example would be a layer which contains certain layerables (e.g. items) that need to be changed
  and thus replotted regularly, while all other layerables on other layers stay static. By default,
  the "maps", "main", "annotations" and topmost "overlay" (containing the selection rect) layers
  are in mode \ref lmBuffered.

  \see replot
*/
void QCPLayer::setMode(QCPLayer::LayerMode mode)
{
    if (mMode != mode)
    {
        mMode = mode;
        if (QSharedPointer<QCPAbstractPaintBuffer> pb = mPaintBuffer.toStrongRef())
            pb->setInvalidated();
        qcpEmit(this, mParentPlot, &QCPLayer::modeChanged, this->mode());
    }
}

/*! \internal

  Draws the contents of this layer with the provided \a painter.

  \see replot, drawToPaintBuffer
*/
void QCPLayer::draw(QCPPainter* painter)
{
    PROFILE_HERE_N("QCPLayer::draw");
    const qcp::detail::PassScope pass(mParentPlot);
    // Markers a child defers are painted at the end of this pass, and never carried into the next.
    const auto clearDeferredMarkers = qScopeGuard([this] { mDeferredMarkers.clear(); });
    // A snapshot of the children, with the candidate bits that go with it: a draw override may
    // remove another child, and the walk must neither skip the next one nor read a freed entry (a
    // removal is retired, not freed).
    const QList<QCPLayerable*> children = mChildren;
    // One tree lookup per axis pair for the whole frame; the answer says which indexed children
    // can be on screen at all. Items outside it are skipped before the painter is touched.
    const bool useIndex = mParentPlot && mParentPlot->itemIndexing() && !children.isEmpty();
    const std::vector<std::uint8_t> candidates
        = useIndex ? itemCandidates(QRectF(mParentPlot->viewport())) : std::vector<std::uint8_t>();
    // What is already on the GPU where this layer's painter-only content lands, asked once for the
    // whole pass: the children of the pass itself keep it up to date (noteGpuContent).
    mGpuContentSeen = mScreenPass && mParentPlot && mParentPlot->gpuContentBefore(this);
    for (int childIndex = 0; childIndex < children.size(); ++childIndex)
    {
        QCPLayerable* child = children.at(childIndex);
        // The candidate bit is one array read; visibility and the cast are a walk up the parents.
        if (!candidates.empty() && !candidates[static_cast<std::size_t>(childIndex)])
            continue;
        // A plain delete frees at once, where a removal only retires: ask the live list before
        // reading the child, then whether it is still the one this layer paints.
        if (!stillHolds(child, children))
            continue;
        // Removed, or moved to another layer, by a draw above it: it is not this layer's to paint.
        if (child->mLayer != this || qcp::detail::goingAway(child))
            continue;
        if (child->realVisibility())
        {
            auto* plottable = qobject_cast<QCPPlottable*>(child);
            if (plottable && !plottable->drawableAxes())
                continue;
            painter->save();
            painter->setClipRect(child->clipRect().translated(0, -1));
            // A drawable replays its own recording in call order, and opens a slice itself when its
            // painter-only content lands over GPU content. Every other layerable paints straight
            // into the buffer, under that content: once GPU content is on the layer, it gets the
            // slice instead, carrying the clip, the fade and the antialiasing above. The slice is
            // opened after the clip, so the reuse of an open one still takes this child's own.
            QCPPainter* target = painter;
            // A pure layout container paints nothing itself, so it opens no slice: the legend is a
            // grid too, and one that paints.
            // simplify: the slice is opened for a child that may paint nothing at all; opening it
            // on the first painter call would need the painter to report one.
            const bool paintsLayerable
                = !dynamic_cast<QCPDrawable*>(child)
                  && !(qobject_cast<QCPLayout*>(child) && !qobject_cast<QCPLegend*>(child));
            if (mGpuContentSeen && paintsLayerable)
                if (QCPPainter* slice = painterSlice(*painter))
                    target = slice;
            // Apply busy fade for plottables (suppress during vector export)
            if (plottable && plottable->visuallyBusy()
                && !target->modes().testFlag(QCPPainter::pmVectorized))
                target->setOpacity(plottable->effectiveBusyFadeAlpha());
            child->applyDefaultAntialiasingHint(target);
            // A cosmetic pen is one device pixel: half a logical one on a 2x screen, where the GPU
            // layers and the exports draw it one logical pixel wide. Plottables and grids are the
            // GPU's on screen; painted (the fallback) they keep the cosmetic pen, which a dense
            // polyline needs: stroked one logical pixel wide it was five times slower.
            if (mHiDpiScreenPass)
                target->setMode(QCPPainter::pmNonCosmetic,
                                !plottable && !qobject_cast<QCPGrid*>(child));
            child->draw(target);
            painter->restore();
            if (target != painter)
                restoreSlicePainter();
        }
    }
    // The screen draws the markers of a layer in a scatter pass above the rest of it, so an export
    // paints what its children deferred here, after the last child and in recorded order.
    for (const auto& markers : mDeferredMarkers)
        markers(*painter);
    // Consecutive painter-only layerables shared the slice that is open; the next GPU content, or
    // the end of the layer, is what closes it.
    closePainterSlice(*painter);
}

/*! \internal

  Draws the contents of this layer into the paint buffer which is associated with this layer. The
  association is established by the parent QCustomPlot, which manages all paint buffers (see \ref
  QCustomPlot::setupPaintBuffers).

  \see draw
*/
void QCPLayer::drawToPaintBuffer()
{
    PROFILE_HERE_N("QCPLayer::drawToPaintBuffer");
    mDrawnGeneration = mParentPlot->mPaintGeneration;
    if (QSharedPointer<QCPAbstractPaintBuffer> pb = mPaintBuffer.toStrongRef())
    {
        if (QCPPainter* painter = pb->startPainting())
        {
            if (painter->isActive())
            {
                mHiDpiScreenPass = pb->devicePixelRatio() > 1;
                // Slices belong to one pass: the first painter-only content of this one opens
                // slice 0 again, and its image is reused.
                mSliceCount = 0;
                mScreenPass = true;
                // A child that throws out of draw() ends the pass half way: the next export must not
                // inherit the flags of this one, and the open slice must not keep its saves.
                const auto endPass = qScopeGuard(
                    [this]
                    {
                        mScreenPass = false;
                        mGpuContentSeen = false;
                        mHiDpiScreenPass = false;
                        mOpenSlice = -1;
                        mSlicePainter.reset();
                        // The images of the slices this pass did not use would hold the pixels of a
                        // frame long gone: the next pass opens as many as it needs again.
                        if (mSliceImages.size() > std::size_t(mSliceCount))
                            mSliceImages.resize(std::size_t(mSliceCount));
                    });
                draw(painter);
            }
            else
                qDebug() << Q_FUNC_INFO << "paint buffer returned inactive painter";
            delete painter;
            pb->donePainting();
        }
        else
            qDebug() << Q_FUNC_INFO << "paint buffer returned nullptr painter";
    }
    else
        qDebug() << Q_FUNC_INFO << "no valid paint buffer associated with this layer";
}

/*! \internal

  Opens the slice the painter-only content of this layer draws into, once GPU content is on the
  layer, or takes the slice already open, and copies \a from's state onto it for the one use the
  caller paints.

  A slice is an image of the whole output, painted after the layer's GPU content, so that a text or
  a painter callback drawn later in call order lands over a rect drawn earlier. Consecutive
  painter-only children share one slice: one image upload, one ordered draw, and one save/restore
  per child, so that a neighbour's clip, fade or antialiasing never leaks into it.

  Returns null when the layer cannot take one (no RHI, no plottable layer, the slice cap spent, or
  a painter that is not this layer's own pass): the caller then keeps painting into the buffer,
  under the GPU content.
*/
namespace
{
//! The state a painter paints with, kept whole so a pass that paints later can reproduce it: the
//! clip (or no clip at all), the fade, the antialiasing and the transform.
struct PainterState
{
    static PainterState of(const QCPPainter& painter)
    {
        return { painter.opacity(),
                 painter.antialiasing(),
                 painter.modes().testFlag(QCPPainter::pmNonCosmetic),
                 painter.hasClipping(),
                 painter.worldTransform(),
                 painter.clipRegion(),
                 painter.clipPath() };
    }

    void applyTo(QCPPainter& painter) const
    {
        painter.setOpacity(opacity);
        // Antialiasing before the transform: QCPPainter's antialiasing is a half pixel translation
        // of its own, and the caller's transform, copied whole afterwards, already carries it.
        painter.setAntialiasing(antialiasing);
        painter.setMode(QCPPainter::pmNonCosmetic, nonCosmetic);
        painter.setWorldTransform(transform);
        // The clip last: QPainter reads one in the coordinates of the transform in force, and
        // clipRegion() / clipPath() answer in the caller's. Copied before the transform, the clip
        // of an antialiased drawable landed a pixel up and left of the buffer's.
        if (!clipped)
        {
            painter.setClipping(false);
            return;
        }
        if (!clipPath.isEmpty())
        {
            painter.setClipRegion(clipRegion);
            painter.setClipPath(clipPath, Qt::IntersectClip);
            return;
        }
        painter.setClipRegion(clipRegion);
    }

    double opacity;
    bool antialiasing;
    bool nonCosmetic;
    bool clipped;
    QTransform transform;
    QRegion clipRegion;
    QPainterPath clipPath;
};
} // namespace

QCPPainter* QCPLayer::painterSlice(const QCPPainter& from)
{
    if (!mScreenPass)
        return nullptr;
    if (mOpenSlice < 0 && !openSlice())
        return nullptr;
    QCPPainter* painter = mSlicePainter.get();
    // The state of the child painting now, not of the one that opened the slice: its clip (or no
    // clip at all), its fade, its antialiasing and its transform. The save keeps them from leaking
    // into the child that shares the slice after it.
    painter->save();
    PainterState::of(from).applyTo(*painter);
    return painter;
}

void QCPLayer::restoreSlicePainter()
{
    if (mSlicePainter)
        mSlicePainter->restore();
}

void QCPLayer::deferMarkers(const QCPDrawList& list, const QCPDrawFrame& frame,
                            const QCPPainter& from)
{
    // The recording belongs to its object, and that object may delete itself, or another one, while
    // the layer draws on: the markers are copied out, so the pass owns what it paints late.
    std::vector<qcp::QCPDrawCommand> markers;
    for (const qcp::QCPDrawCommand& command : list.commands)
        if (std::holds_alternative<qcp::MarkersCmd>(command))
            markers.push_back(command);
    if (markers.empty())
        return;
    const PainterState state = PainterState::of(from);
    mDeferredMarkers.emplace_back(
        [markers = std::move(markers), frame, state](QCPPainter& painter)
        {
            // The markers paint where their child would have painted them, only later: its clip,
            // fade, antialiasing and transform, for the length of the replay.
            painter.save();
            state.applyTo(painter);
            qcpReplayMarkers(markers, painter, frame);
            painter.restore();
        });
}

int QCPLayer::painterSlicesLeft()
{
    if (!mScreenPass || !mParentPlot)
        return 0;
    const QCPPlottableRhiLayer* plottables = mParentPlot->plottableRhiLayer(this);
    if (!plottables || !plottables->canAddSlice())
        return 0;
    return QCPPlottableRhiLayer::kMaxSlices - plottables->sliceImageCount();
}

bool QCPLayer::openSlice()
{
    const QSharedPointer<QCPAbstractPaintBuffer> pb = mPaintBuffer.toStrongRef();
    QRhi* rhi = mParentPlot ? mParentPlot->rhi() : nullptr;
    if (!pb || !rhi)
        return false;
    QCPPlottableRhiLayer* plottables = mParentPlot->plottableRhiLayer(this);
    if (!plottables || !plottables->canAddSlice())
    {
        if (plottables && plottables->warnSliceCapOnce())
            qDebug() << "NeoQCP: more than" << QCPPlottableRhiLayer::kMaxSlices
                     << "painter slices in one layer, the painter-only content past the cap is "
                        "painted under this layer's GPU content";
        return false;
    }

    if (std::size_t(mSliceCount) >= mSliceImages.size())
        mSliceImages.emplace_back();
    QImage& image = mSliceImages[std::size_t(mSliceCount)];
    // The layer's buffer sets the frame: same pixels, same format, so a slice is the buffer's
    // picture of the painter-only content alone.
    const QSize pixelSize = pb->size() * pb->devicePixelRatio();
    const QImage::Format format = qcp::rhi::imageFormatFor(qcp::rhi::preferredTextureFormat(rhi));
    // A device pixel ratio change at the same pixel size would keep the old scale: the ratio is
    // part of what makes the image the right one.
    if (image.size() != pixelSize || image.format() != format
        || image.devicePixelRatio() != pb->devicePixelRatio())
    {
        image = QImage(pixelSize, format);
        image.setDevicePixelRatio(pb->devicePixelRatio());
    }
    image.fill(Qt::transparent);
    mSlicePainter = std::make_unique<QCPPainter>(&image);
    mOpenSlice = mSliceCount++;
    return true;
}

/*! \internal

  Ends the open slice and submits its picture to this layer's plottable RHI layer, over the GPU
  content drawn before it. Past the slice cap the picture goes into the layer's buffer instead,
  under that content.
*/
void QCPLayer::closePainterSlice(QCPPainter& bufferPainter)
{
    if (mOpenSlice < 0)
        return;
    const int index = mOpenSlice;
    mOpenSlice = -1;
    mSlicePainter->end();
    mSlicePainter.reset();
    const QImage& image = mSliceImages[std::size_t(index)];
    QCPPlottableRhiLayer* plottables = mParentPlot ? mParentPlot->plottableRhiLayer(this) : nullptr;
    // The painter clipped every child that shared this slice, so the quad takes the whole output: a
    // scissor of one child's rect would cut the ones painted after it.
    // A negative key never collides with a QImage cache key, and it is stable across frames: the
    // texture keeps the slice's number, not its pixels.
    if (plottables
        && plottables->addSliceImage(image, -(1 + qint64(index)),
                                     qcp::rhi::outputClip(image.size(), image.devicePixelRatio()),
                                     image.devicePixelRatio()))
        return;
    // The layer refused it: the pixels go into the buffer at their own pixels, under this layer's
    // GPU content, without the half pixel the buffer's transform would shift them by.
    bufferPainter.save();
    bufferPainter.setClipping(false);
    bufferPainter.setOpacity(1);
    bufferPainter.setWorldTransform(QTransform());
    bufferPainter.drawImage(QPointF(0, 0), image);
    bufferPainter.restore();
}

/*!
  If the layer mode (\ref setMode) is set to \ref lmBuffered, this method allows replotting only
  the layerables on this specific layer, without the need to replot all other layers (as a call to
  \ref QCustomPlot::replot would do).

  QCustomPlot also makes sure to replot all layers instead of only this one, if the layer ordering
  or any layerable-layer-association has changed since the last full replot and any other paint
  buffers were thus invalidated.

  If the layer mode is \ref lmLogical however, this method simply calls \ref QCustomPlot::replot on
  the parent QCustomPlot instance.

  \see draw
*/
void QCPLayer::replot()
{
    // A draw override may remove this layer, and takeLayer() clears its parent plot: the frame it
    // just painted still has to reach the screen, so the plot is read through a guarded pointer.
    const QPointer<QCustomPlot> plot(mParentPlot);
    if (!plot)
        return;
    if (plot->skipReplotsWhenHidden() && plot->wasShown() && !plot->isVisible())
        return; // deferred to the first visible replot; dirty flags preserved
    if (mMode == lmBuffered && mOwnsPaintBuffer && !plot->hasInvalidatedPaintBuffers())
    {
        if (QSharedPointer<QCPAbstractPaintBuffer> pb = mPaintBuffer.toStrongRef())
        {
            pb->clear(Qt::transparent);
            // As in QCustomPlot::replot(): the plottables re-add their GPU lines and markers
            // while drawing, so the old ones go first, or each layer replot stacks a copy.
            if (auto* prl = plot->mPlottableRhiLayers.value(this))
                prl->clear();
            if (auto* srl = plot->mScatterRhiLayers.value(this))
                srl->clear();
            // This is a frame of its own: an everyFrame() recording (a label that holds the pixels
            // of its anchor, for one) is rebuilt in it, as it is in QCustomPlot::replot().
            plot->mFrameEpoch = qcp::nextFrameEpoch();
            drawToPaintBuffer();
            pb->setInvalidated(false); // since layer is lmBuffered, we know only this layer is on
                                       // buffer and we can reset invalidated flag
            if (plot)
                plot->update();
        }
        else
            qDebug() << Q_FUNC_INFO << "no valid paint buffer associated with this layer";
    }
    else
        plot->replot();
}

void QCPLayer::markDirty()
{
    if (QSharedPointer<QCPAbstractPaintBuffer> pb = mPaintBuffer.toStrongRef())
        pb->setContentDirty(true);
    noteDirtied();
}

void QCPLayer::noteDirtied()
{
    if (!mParentPlot)
        return;
    mDirtyGeneration = ++mParentPlot->mPaintGeneration;
    mParentPlot->scheduleRepaint();
}

/*! \internal

  Adds the \a layerable to the list of this layer. If \a prepend is set to true, the layerable will
  be prepended to the list, i.e. be drawn beneath the other layerables already in the list.

  This function does not change the \a mLayer member of \a layerable to this layer. (Use
  QCPLayerable::setLayer to change the layer of an object, not this function.)

  \see removeChild
*/
void QCPLayer::addChild(QCPLayerable* layerable, bool prepend)
{
    // Only setLayer()/moveToLayer() call this, right after the layerable left its old layer, so the
    // child cannot already be here.
    if (prepend)
        mChildren.prepend(layerable);
    else
        mChildren.append(layerable);
    childrenChanged();
    invalidatePaintBuffer();
}

/*! \internal

  Removes every child in \a dying in one pass and clears its layer, so the destructor that follows
  does not call removeChild() again. One repaint request for the whole batch.

  It emits nothing: the caller says who hears it, and one that reports takes its own weak snapshot
  before the call, since the pass is what changes \a mChildren.
  A slot here would run inside a loop over the plot's layers (or this layer's children),
  which it can change, so the batch never delivers. ~QCPLayer reports after its pass;
  clearItems keeps the items it takes out silent, like removeItem.
*/
void QCPLayer::removeChildren(const QSet<QCPLayerable*>& dying)
{
    const bool any = mChildren.removeIf(
                         [&dying](QCPLayerable* child)
                         {
                             if (!dying.contains(child))
                                 return false;
                             child->mLayer = nullptr;
                             return true;
                         })
        > 0;
    if (!any)
        return;
    // The payload is a child position: the ones behind a removed child just shifted.
    childrenChanged();
    invalidatePaintBuffer();
}

/*! \internal

  Removes the \a layerable from the list of this layer.

  This function does not change the \a mLayer member of \a layerable. (Use QCPLayerable::setLayer
  to change the layer of an object, not this function.)

  \see addChild
*/
void QCPLayer::removeChild(QCPLayerable* layerable)
{
    if (mChildren.removeOne(layerable))
    {
        childrenChanged();
        invalidatePaintBuffer();
    }
    else
        qDebug() << Q_FUNC_INFO << "layerable is not child of this layer"
                 << reinterpret_cast<quintptr>(layerable);
}

namespace
{
bool samePixelOffset(QPointF a, QPointF b)
{
    return qAbs(a.x() - b.x()) < 0.5 && qAbs(a.y() - b.y()) < 0.5;
}
} // namespace

// One texture is shifted for the whole layer, so every plottable drawing on it must agree: one
// that cannot be translated (dirty lines, a zoom, nothing cached) vetoes the shift, or its
// pending redraw never happens. Plottables with nothing to draw do not take part.
QPointF QCPLayer::pixelOffset() const
{
    std::optional<QPointF> result;
    QCPAxisRect* resultAxisRect = nullptr;
    for (QCPPlottable* plottable : plottableChildren())
    {
        if (!plottable->realVisibility() || !plottable->canProduceContent())
            continue;
        const QPointF offset = plottable->stallPixelOffset();
        auto* keyAxis = plottable->keyAxisRaw();
        auto* axisRect = keyAxis ? QCPPlottable::axisRectOf(keyAxis) : nullptr;
        if (offset.isNull()
            || (result && (axisRect != resultAxisRect || !samePixelOffset(*result, offset))))
            return {};
        result = offset;
        resultAxisRect = axisRect;
    }
    return result.value_or(QPointF());
}

bool QCPLayer::canSkipRepaintForTranslation() const
{
    auto pb = mPaintBuffer.toStrongRef();
    if (!pb || pb->invalidated())
        return false;

    return canTranslateInsteadOfRepaint();
}

/*!
  Marks this layer's paint buffer as invalidated so the next replot repaints it
  instead of translating the old content.
*/
void QCPLayer::invalidatePaintBuffer()
{
    if (auto pb = mPaintBuffer.toStrongRef())
        pb->setInvalidated();
    noteDirtied();
}

bool QCPLayer::canTranslateInsteadOfRepaint() const
{
    if (pixelOffset().isNull())
        return false;

    // A slice is a picture of the viewport, submitted over this layer's GPU content: shifting the
    // buffer and the quads would leave it where the frame it was painted in put it.
    if (mSliceCount > 0 || hasOpenPainterSlice())
        return false;

    for (auto* child : mChildren)
    {
        // Invisible children paint nothing, so they cannot be lost by the
        // translate-and-scissor path — same rule QCPLayer::draw() applies.
        // Every plot carries a hidden QCPColorScale until a colormap needs it;
        // without this, that alone vetoed the fast pan path for every graph.
        if (!child->realVisibility())
            continue;
        if (qobject_cast<QCPItem*>(child))
            return false;
        // QCPLayout subclasses (QCPLayoutGrid, QCPLayoutInset) are pure containers
        // with empty draw() — they produce no visible output and don't block
        // translation. Non-container layout elements (QCPAxisRect, QCPTextElement,
        // etc.) do paint and must block translation.
        // Note: QCPLegend inherits QCPLayoutGrid but overrides draw(). It is always
        // assigned to the "legend" layer, never sharing a buffer with plottables.
        if (auto* elem = qobject_cast<QCPLayoutElement*>(child);
            elem && !qobject_cast<QCPLayout*>(elem))
            return false;
    }
    return true;
}

QCPHandle<QCustomPlot> QCPLayer::parentPlot() const
{
    return QCPHandle<QCustomPlot>(mParentPlot);
}

QList<QCPLayerableOps<QCPLayerable>> QCPLayer::children() const
{
    QList<QCPLayerableOps<QCPLayerable>> result;
    result.reserve(mChildren.size());
    for (QCPLayerable* child : mChildren)
        result.append(QCPLayerableOps<QCPLayerable>(child));
    return result;
}

QCPHandle<QCustomPlot> QCPLayerable::parentPlot() const
{
    return QCPHandle<QCustomPlot>(mParentPlot);
}

QCPTheme* QCPLayerable::themeRaw() const
{
    return mParentPlot ? mParentPlot->mTheme.get() : nullptr;
}

QCPLayerableOps<QCPLayerable> QCPLayerable::parentLayerable() const
{
    return QCPLayerableOps<QCPLayerable>(mParentLayerable.data());
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPLayerable
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPLayerable
  \brief Base class for all drawable objects

  This is the abstract base class most visible objects derive from, e.g. plottables, axes, grid
  etc.

  Every layerable is on a layer (QCPLayer) which allows controlling the rendering order by stacking
  the layers accordingly.

  For details about the layering mechanism, see the QCPLayer documentation.
*/

/*! \fn void QCPLayerable::antialiasedChanged(bool antialiased)

  This signal is emitted when \ref antialiased changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLayerable::mouseTransparentChanged(bool mouseTransparent)

  This signal is emitted when \ref mouseTransparent changes, after the plot delivers its deferred
  signals.
*/

/* start documentation of inline functions */

/*! \fn QCPHandle<QCPLayerable> QCPLayerable::parentLayerable() const

  Returns the parent layerable of this layerable. The parent layerable is used to provide
  visibility hierarchies in conjunction with the method \ref realVisibility. This way, layerables
  only get drawn if their parent layerables are visible, too.

  Note that a parent layerable is not necessarily also the QObject parent for memory management.
  Further, a layerable doesn't always have a parent layerable, so this function may return an
  empty handle.

  A parent layerable is set implicitly when placed inside layout elements and doesn't need to be
  set manually by the user.
*/

/* end documentation of inline functions */
/* start documentation of pure virtual functions */

/*! \fn virtual void QCPLayerable::applyDefaultAntialiasingHint(QCPPainter *painter) const = 0
  \internal

  This function applies the default antialiasing setting to the specified \a painter, using the
  function \ref applyAntialiasingHint. It is the antialiasing state the painter is put in, when
  \ref draw is called on the layerable. If the layerable has multiple entities whose antialiasing
  setting may be specified individually, this function should set the antialiasing state of the
  most prominent entity. In this case however, the \ref draw function usually calls the specialized
  versions of this function before drawing each entity, effectively overriding the setting of the
  default antialiasing hint.

  <b>Example:</b> QCPItemLine consists only of a line so there is only one antialiasing
  setting which can be controlled with QCPItemLine::setAntialiased. (This function is inherited by
  all layerables.) Consequently it only has the normal QCPItemLine::applyDefaultAntialiasingHint. The \ref QCPItemLine::draw function doesn't need to
  care about setting any antialiasing states, because the default antialiasing hint is already set
  on the painter when the \ref draw function is called, and that's the state it wants to draw the
  line with.
*/

/*! \fn virtual void QCPLayerable::draw(QCPPainter *painter) const = 0
  \internal

  This function draws the layerable with the specified \a painter. It is only called by
  QCustomPlot, if the layerable is visible (\ref setVisible).

  Before this function is called, the painter's antialiasing state is set via \ref
  applyDefaultAntialiasingHint, see the documentation there. Further, the clipping rectangle was
  set to \ref clipRect.
*/

/* end documentation of pure virtual functions */
/* start documentation of signals */

/*! \fn void QCPLayerable::layerChanged(QCPLayer *newLayer);

  This signal is emitted when the layer of this layerable changes, i.e. this layerable is moved to
  a different layer.

  \see setLayer
*/

/* end documentation of signals */

/*!
  Creates a new QCPLayerable instance.

  Since QCPLayerable is an abstract base class, it can't be instantiated directly. Use one of the
  derived classes.

  If \a plot is provided, it automatically places itself on the layer named \a targetLayer. If \a
  targetLayer is an empty string, it places itself on the current layer of the plot (see \ref
  QCustomPlot::setCurrentLayer).

  It is possible to provide \c nullptr as \a plot. In that case, you should assign a parent plot at
  a later time with \ref initializeParentPlot.

  The layerable's parent layerable is set to \a parentLayerable, if provided. Direct layerable
  parents are mainly used to control visibility in a hierarchy of layerables. This means a
  layerable is only drawn, if all its ancestor layerables are also visible. Note that \a
  parentLayerable does not become the QObject-parent (for memory management) of this layerable, \a
  plot does. It is not uncommon to set the QObject-parent to something else in the constructors of
  QCPLayerable subclasses, to guarantee a working destruction hierarchy.
*/
QCPLayerable::QCPLayerable(QCustomPlot* plot, QString targetLayer, QCPLayerable* parentLayerable)
        : QObject(plot)
        , mVisible(true)
        , mParentPlot(plot)
        , mParentLayerable(parentLayerable)
        , mLayer(nullptr)
        , mAntialiased(true)
        , mPlotWatch(plot)
{
    if (mParentPlot)
    {
        if (targetLayer.isEmpty())
            setLayerRaw(mParentPlot->mCurrentLayer.get());
        else if (const QCPHandle<QCPLayer> wanted = mParentPlot->layer(targetLayer))
            setLayer(wanted);
        else
            qDebug() << Q_FUNC_INFO << "setting QCPlayerable initial layer to" << targetLayer
                     << "failed.";
    }
}

QCPLayerable::~QCPLayerable()
{
    beginTeardown(this);
    // The plot may be gone already: its layer went with it, and forgetGonePlot() has dropped the
    // pointer (see there). A layerable that never had a plot has no layer either. The layer is the
    // owner, so ask it, not the plot: leaveLayerSilently() does nothing without one.
    forgetGonePlot();
    leaveLayerSilently();
}

/*! \internal

  Drops the plot and the layer this object names when the plot has been deleted. A destructor runs
  slots, and one of them may delete the plot: every step after it that needs the plot calls this
  first, which gives this object no plot and no layer, so nothing reads the freed plot or the layer
  it owned (see QCPTeardown).
*/
void QCPLayerable::forgetGonePlot()
{
    if (!mParentPlot || mPlotWatch)
        return;
    mParentPlot = nullptr;
    mLayer = nullptr;
}

void QCPLayerable::leaveLayerSilently()
{
    if (mLayer)
    {
        mLayer->removeChild(this);
        mLayer = nullptr;
    }
}

/*! \internal

  Takes this layerable, and every layerable it owns, out of its plot: the QObject children first
  (an axis rect's axes, a legend's rows), then the layer, the mouse grab and the plot link.
  Nothing signals, so a caller may give the object away or delete it right after.
*/
void QCPLayerable::leaveThePlot()
{
    // The plot may already be gone: this object was taken out of it and unparented, so the plot's
    // death did not take this object with it, and mParentPlot still names freed memory.
    forgetGonePlot();
    const QObjectList owned = children();
    for (QObject* child : owned)
        if (QCPLayerable* layerable = qobject_cast<QCPLayerable*>(child))
            layerable->leaveThePlot();
    leaveLayerSilently();
    QCustomPlot* plot = mParentPlot;
    mParentPlot = nullptr;
    mPlotWatch = nullptr;
    if (plot)
        plot->clearGrabOf(this);
}

/*!
  Asks for this object to be recorded and drawn again. Call it after changing what draw() reads.
*/

// Invalidates rather than dirties: an appearance change must be drawn, never hidden by a pan
// shifting the layer's old frame (QCPLayer::markDirty, for range changes, allows that).
//
// Call it first in a setter: after the equality early return and before storing the value, calling
// helpers or emitting. Marking only schedules a repaint, so nothing may touch `this` afterwards.
void QCPLayerable::update()
{
    if (!mParentPlot || !mLayer)
        return;
    mLayer->invalidatePaintBuffer();
}

/*!
  Sets the visibility of this layerable object. If an object is not visible, it will not be drawn
  on the QCustomPlot surface, and user interaction with it (e.g. click and selection) is not
  possible.
*/
void QCPLayerable::setVisible(bool on)
{
    if (mVisible == on)
        return;
    mVisible = on;
    // Invalidate (not just dirty) the owning layer's paint buffer so the next replot
    // really redraws it. Without this, items toggled invisible→visible after their
    // initial replot never reach drawToPaintBuffer() — breaking lazy GPU registration
    // paths (a layer that registers its geometry only while it is drawn).
    // Dirty alone is not enough after a pan: the layer may then repaint by translating
    // its old GPU entries, which lack (or still hold) the toggled item.
    if (mLayer)
        mLayer->invalidatePaintBuffer();
    qcpEmit(this, mParentPlot, &QCPLayerable::visibleChanged, on);
}

/*!
  Sets the \a layer of this layerable object. The object will be placed on top of the other objects
  already on \a layer.

  A dead handle or no handle at all is misuse and moves nothing.
*/
void QCPLayerable::setLayer(const QCPHandle<QCPLayer>& layer)
{
    QCPLayer* const target = layer.read("no layer given", "the layer handle is dead").live();
    if (!target)
        return;
    moveToLayer(target, false);
}

void QCPLayerable::setLayerRaw(QCPLayer* layer)
{
    moveToLayer(layer, false);
}

/*! \overload
  Sets the layer of this layerable object by name. A name this plot does not know is reported as
  misuse and moves nothing.
*/
void QCPLayerable::setLayer(const QString& layerName)
{
    QCP_CHECK_OR_RETURN(mParentPlot, "this layerable has no plot to take a layer from");
    if (QCPLayer* layer = mParentPlot->layer(layerName))
        setLayerRaw(layer);
    else
        qcp::reportMisuse(Q_FUNC_INFO, "no layer of that name in the plot");
}

/*!
  Sets whether this object will be drawn antialiased or not.

  Note that antialiasing settings may be overridden by QCustomPlot::setAntialiasedElements and
  QCustomPlot::setNotAntialiasedElements.
*/
void QCPLayerable::setAntialiased(bool enabled)
{
    change(mAntialiased, enabled, &QCPLayerable::antialiasedChanged);
}

/*!
  Sets whether hit-testing skips this layerable, so it never captures clicks or hover.
*/
void QCPLayerable::setMouseTransparent(bool transparent)
{
    if (mMouseTransparent == transparent)
        return;
    mMouseTransparent = transparent;
    qcpEmit(this, mParentPlot, &QCPLayerable::mouseTransparentChanged, mMouseTransparent);
}

/*!
  Returns whether this layerable is visible, taking the visibility of the layerable parent and the
  visibility of this layerable's layer into account. This is the method that is consulted to decide
  whether a layerable shall be drawn or not.

  If this layerable has a direct layerable parent (usually set via hierarchies implemented in
  subclasses, like in the case of \ref QCPLayoutElement), this function returns true only if this
  layerable has its visibility set to true and the parent layerable's \ref realVisibility returns
  true.
*/
bool QCPLayerable::realVisibility() const
{
    return mVisible && (!mLayer || mLayer->visible())
        && (!mParentLayerable || mParentLayerable.data()->realVisibility());
}

/*!
  This function is used to decide whether a click hits a layerable object or not.

  \a pos is a point in pixel coordinates on the QCustomPlot surface. This function returns the
  shortest pixel distance of this point to the object. If the object is either invisible or the
  distance couldn't be determined, -1.0 is returned. Further, if \a onlySelectable is true and the
  object is not selectable, -1.0 is returned, too.

  If the object is represented not by single lines but by an area like a \ref QCPItemText or the
  bars of a \ref QCPBars plottable, a click inside the area should also be considered a hit. In
  these cases this function thus returns a constant value greater zero but still below the parent
  plot's selection tolerance. (typically the selectionTolerance multiplied by 0.99).

  Providing a constant value for area objects allows selecting line objects even when they are
  obscured by such area objects, by clicking close to the lines (i.e. closer than
  0.99*selectionTolerance).

  The actual setting of the selection state is not done by this function. This is handled by the
  parent QCustomPlot when the mouseReleaseEvent occurs, and the finally selected object is notified
  via the \ref selectEvent/\ref deselectEvent methods.

  \a details is an optional output parameter. Every layerable subclass may place any information
  in \a details. This information will be passed to \ref selectEvent when the parent QCustomPlot
  decides on the basis of this selectTest call, that the object was successfully selected. The
  subsequent call to \ref selectEvent will carry the \a details. This is useful for multi-part
  objects (like QCPAxis). This way, a possibly complex calculation to decide which part was clicked
  is only done once in \ref selectTest. The result (i.e. the actually clicked part) can then be
  placed in \a details. So in the subsequent \ref selectEvent, the decision which part was
  selected doesn't have to be done a second time for a single selection operation.

  In the case of 1D Plottables (\ref QCPPlottableInterface1D, like \ref QCPBars) \a details will
  be set to a \ref QCPDataSelection, describing the closest data point to \a pos. A \ref QCPGraph
  sets a QVariantMap instead: \c componentIndex (the column) and \c dataIndex (the row).
  \ref qcp::hitDataIndex reads the row from either form.

  You may pass \c nullptr as \a details to indicate that you are not interested in those selection
  details.

  \see selectEvent, deselectEvent, mousePressEvent, wheelEvent, QCustomPlot::setInteractions,
  QCPPlottable1D::selectTestRect
*/
double QCPLayerable::selectTest([[maybe_unused]] const QPointF& pos,
                                [[maybe_unused]] bool onlySelectable,
                                [[maybe_unused]] QVariant* details) const
{
    return -1.0;
}

/*! \internal

  Sets the parent plot of this layerable. Use this function once to set the parent plot if you have
  passed \c nullptr in the constructor. It can not be used to move a layerable from one QCustomPlot
  to another one.

  Note that, unlike when passing a non \c nullptr parent plot in the constructor, this function
  does not make \a parentPlot the QObject-parent of this layerable. If you want this, call
  QObject::setParent(\a parentPlot) in addition to this function.

  Further, you will probably want to set a layer (\ref setLayer) after calling this function, to
  make the layerable appear on the QCustomPlot.

  The parent plot change will be propagated to subclasses via a call to \ref parentPlotInitialized
  so they can react accordingly (e.g. also initialize the parent plot of child layerables, like
  QCPLayout does).
*/
QCPHandle<QCPLayer> QCPLayerable::standardLayer(const QCustomPlot* plot, const QString& name)
{
    if (!plot)
        return {};
    if (const QCPHandle<QCPLayer> named = plot->layer(name))
        return named;
    return plot->currentLayer();
}

void QCPLayerable::initializeParentPlot(QCustomPlot* parentPlot)
{
    if (mParentPlot)
    {
        qDebug() << Q_FUNC_INFO << "called with mParentPlot already initialized";
        return;
    }

    // A layout with no plot adopts its elements: nothing to initialise yet, and the whole
    // parentPlotInitialized chain would run with a null plot. The join happens when the layout
    // itself joins a plot, which walks the elements already in it.
    if (!parentPlot)
        return;

    mParentPlot = parentPlot;
    mPlotWatch = parentPlot;
    reportConnectionsToThePlot();
    parentPlotInitialized(mParentPlot);
    takeTheme();
}

void QCPLayerable::takeTheme()
{
    // The setters signal, and a slot may delete this part or the plot: the signals wait.
    const QCPEmissionScope scope;
    if (const QCPTheme* const theme = themeRaw())
        followTheme(*theme);
}

void QCPLayerable::followTheme(const QCPTheme&) { }

/*! \internal

  Tells the plot of the slots connected before this object joined to a signal that hands out an input
  event: connectNotify had no plot to tell then (see QCustomPlot::watchInputConnection). The table
  lists the library's layerables that have such signals and can join a plot after they were made; a
  selection rect cannot (the plot refuses a rect made for another plot or for none).
*/
void QCPLayerable::reportConnectionsToThePlot()
{
    static const std::array joiningInputSignals {
        std::pair { &QCPTextElement::staticMetaObject, QMetaMethod::fromSignal(&QCPTextElement::clicked) },
        std::pair { &QCPTextElement::staticMetaObject, QMetaMethod::fromSignal(&QCPTextElement::doubleClicked) },
    };
    for (const auto& [emitter, signal] : joiningInputSignals)
        if (metaObject()->inherits(emitter) && isSignalConnected(signal))
            mParentPlot->watchInputConnection(signal);
}

/*! \internal

  Sets the parent layerable of this layerable to \a parentLayerable. Note that \a parentLayerable
  does not become the QObject-parent (for memory management) of this layerable.

  The parent layerable has influence on the return value of the \ref realVisibility method. Only
  layerables with a fully visible parent tree will return true for \ref realVisibility, and thus be
  drawn.

  \see realVisibility
*/
void QCPLayerable::setParentLayerable(QCPLayerable* parentLayerable)
{
    if (parentLayerable == mParentLayerable)
        return;
    QCPLayer* previous = layer();
    mParentLayerable = parentLayerable;
    if (previous)
        previous->invalidatePaintBuffer(); // the old layer still holds its drawing
    update(); // and this one takes it
}

/*! \internal

  Moves this layerable object to \a layer. If \a prepend is true, this object will be prepended to
  the new layer's list, i.e. it will be drawn below the objects already on the layer. If it is
  false, the object will be appended.

  Returns true on success, i.e. if \a layer is a valid layer. A layer of another plot, or any
  layer on a layerable that has no plot, is reported as misuse and leaves the object where it
  was.
*/
bool QCPLayerable::moveToLayer(QCPLayer* layer, bool prepend)
{
    // A layer whose destructor started takes nothing, and a dying layerable is not taken onto a
    // layer: the move answers quietly, as a removal asked for during teardown does. A move to no
    // layer is that removal, so it always goes through: a layer emptying itself in its destructor
    // counts on it.
    if (layer && qcp::detail::eitherDying(this, layer))
        return false;
    if (layer && !mParentPlot)
    {
        qcp::reportMisuse(Q_FUNC_INFO, "this layerable has no plot to take a layer from");
        return false;
    }
    if (layer && layer->mParentPlot != mParentPlot)
    {
        qcp::reportMisuse(Q_FUNC_INFO, "the layer is not a layer of this plot");
        return false;
    }

    QCPLayer* oldLayer = mLayer;
    if (mLayer)
        mLayer->removeChild(this);
    mLayer = layer;
    if (mLayer)
        mLayer->addChild(this, prepend);
    if (mLayer != oldLayer)
        emitLayerChanged();
    return true;
}

// The z order within one layer: an object placed below another draws under it, whatever order the two
// were added in. An index in the layer is a draw order, so inserting at other's index puts
// this object immediately below it. A layerable on another layer moves to other's layer first: for
// two lines on different layers, "below" means below the first line on that line's layer.
void QCPLayerable::moveBelow(const QCPLayerable* other)
{
    if (!other || !other->mLayer)
        return;
    if (mLayer != other->mLayer && !moveToLayer(other->mLayer, false))
        return;
    QList<QCPLayerable*>& children = mLayer->mChildren;
    const int otherIndex = children.indexOf(const_cast<QCPLayerable*>(other));
    const int currentIndex = children.indexOf(this);
    if (otherIndex < 0 || currentIndex < 0 || currentIndex == otherIndex - 1)
        return;
    children.removeAt(currentIndex);
    children.insert(children.indexOf(const_cast<QCPLayerable*>(other)), this);
    mLayer->childrenChanged();
    mLayer->invalidatePaintBuffer();
}

// qobject_cast: null when the plot is down to ~QObject, where nothing of it may be touched.
void QCPLayerable::emitLayerChanged()
{
    qcpEmit(this, qobject_cast<QCustomPlot*>(mParentPlot), &QCPLayerable::layerChanged,
            QPointer<QCPLayer>(mLayer));
}

/*! \internal

  Sets the QCPainter::setAntialiasing state on the provided \a painter, depending on the \a
  localAntialiased value as well as the overrides \ref QCustomPlot::setAntialiasedElements and \ref
  QCustomPlot::setNotAntialiasedElements. Which override enum this function takes into account is
  controlled via \a overrideElement.
*/
void QCPLayerable::applyAntialiasingHint(QCPPainter* painter, bool localAntialiased,
                                         QCP::AntialiasedElement overrideElement) const
{
    if (mParentPlot && mParentPlot->notAntialiasedElements().testFlag(overrideElement))
        painter->setAntialiasing(false);
    else if (mParentPlot && mParentPlot->antialiasedElements().testFlag(overrideElement))
        painter->setAntialiasing(true);
    else
        painter->setAntialiasing(localAntialiased);
}

/*! \internal

  This function is called by \ref initializeParentPlot, to allow subclasses to react on the setting
  of a parent plot. This is the case when \c nullptr was passed as parent plot in the constructor,
  and the parent plot is set at a later time.

  For example, QCPLayoutElement/QCPLayout hierarchies may be created independently of any
  QCustomPlot at first. When they are then added to a layout inside the QCustomPlot, the top level
  element of the hierarchy gets its parent plot initialized with \ref initializeParentPlot. To
  propagate the parent plot to all the children of the hierarchy, the top level element then uses
  this function to pass the parent plot on to its child elements.

  The default implementation does nothing.

  \see initializeParentPlot
*/
void QCPLayerable::parentPlotInitialized([[maybe_unused]] QCustomPlot* parentPlot)
{
}

/*! \internal

  Returns the selection category this layerable shall belong to. The selection category is used in
  conjunction with \ref QCustomPlot::setInteractions to control which objects are selectable and
  which aren't.

  Subclasses that don't fit any of the normal \ref QCP::Interaction values can use \ref
  QCP::iSelectOther. This is what the default implementation returns.

  \see QCustomPlot::setInteractions
*/
QCP::Interaction QCPLayerable::selectionCategory() const
{
    return QCP::iSelectOther;
}

/*! \internal

  Returns the clipping rectangle of this layerable object. By default, this is the viewport of the
  parent QCustomPlot. Specific subclasses may reimplement this function to provide different
  clipping rects.

  The returned clipping rect is set on the painter before the draw function of the respective
  object is called.
*/
QRect QCPLayerable::clipRect() const
{
    if (mParentPlot)
        return mParentPlot->viewport();
    else
        return {};
}

/*! \internal

  This event is called when the layerable shall be selected, as a consequence of a click by the
  user. Subclasses should react to it by setting their selection state appropriately. The default
  implementation does nothing.

  \a event is the mouse event that caused the selection. \a additive indicates, whether the user
  was holding the multi-select-modifier while performing the selection (see \ref
  QCustomPlot::setMultiSelectModifier). if \a additive is true, the selection state must be toggled
  (i.e. become selected when unselected and unselected when selected).

  Every selectEvent is preceded by a call to \ref selectTest, which has returned positively (i.e.
  returned a value greater than 0 and less than the selection tolerance of the parent QCustomPlot).
  The \a details data you output from \ref selectTest is fed back via \a details here. You may
  use it to transport any kind of information from the selectTest to the possibly subsequent
  selectEvent. Usually \a details is used to transfer which part was clicked, if it is a layerable
  that has multiple individually selectable parts (like QCPAxis). This way selectEvent doesn't need
  to do the calculation again to find out which part was actually clicked.

  \a selectionStateChanged is an output parameter. If the pointer is non-null, this function must
  set the value either to true or false, depending on whether the selection state of this layerable
  was actually changed. For layerables that only are selectable as a whole and not in parts, this
  is simple: if \a additive is true, \a selectionStateChanged must also be set to true, because the
  selection toggles. If \a additive is false, \a selectionStateChanged is only set to true, if the
  layerable was previously unselected and now is switched to the selected state.

  \see selectTest, deselectEvent
*/
void QCPLayerable::selectEvent([[maybe_unused]] QMouseEvent* event, [[maybe_unused]] bool additive,
                               [[maybe_unused]] const QVariant& details,
                               [[maybe_unused]] bool* selectionStateChanged)
{
}

/*! \internal

  This event is called when the layerable shall be deselected, either as consequence of a user
  interaction or a call to \ref QCustomPlot::deselectAll. Subclasses should react to it by
  unsetting their selection appropriately.

  just as in \ref selectEvent, the output parameter \a selectionStateChanged (if non-null), must
  return true or false when the selection state of this layerable has changed or not changed,
  respectively.

  \see selectTest, selectEvent
*/
void QCPLayerable::deselectEvent([[maybe_unused]] bool* selectionStateChanged)
{
}

/*!
  This event gets called when the user presses a mouse button while the cursor is over the
  layerable. Whether a cursor is over the layerable is decided by a preceding call to \ref
  selectTest.

  The current pixel position of the cursor on the QCustomPlot widget is accessible via \c
  event->pos(). The parameter \a details contains layerable-specific details about the hit, which
  were generated in the previous call to \ref selectTest. For example, One-dimensional plottables
  like \ref QCPBars convey the clicked data point in the \a details parameter, as
  \ref QCPDataSelection packed as QVariant (a \ref QCPGraph: a QVariantMap, see \ref selectTest). Multi-part objects convey the specific \c
  SelectablePart that was hit (e.g. \ref QCPAxis::SelectablePart in the case of axes).

  QCustomPlot uses an event propagation system that works the same as Qt's system. If your
  layerable doesn't reimplement the \ref mousePressEvent or explicitly calls \c event->ignore() in
  its reimplementation, the event will be propagated to the next layerable in the stacking order.

  Once a layerable has accepted the \ref mousePressEvent, it is considered the mouse grabber and
  will receive all following calls to \ref mouseMoveEvent or \ref mouseReleaseEvent for this mouse
  interaction (a "mouse interaction" in this context ends with the release).

  The default implementation does nothing except explicitly ignoring the event with \c
  event->ignore().

  \see mouseMoveEvent, mouseReleaseEvent, mouseDoubleClickEvent, wheelEvent
*/
void QCPLayerable::mousePressEvent(QMouseEvent* event, [[maybe_unused]] const QVariant& details)
{
    event->ignore();
}

/*!
  This event gets called when the user moves the mouse while holding a mouse button, after this
  layerable has become the mouse grabber by accepting the preceding \ref mousePressEvent.

  The current pixel position of the cursor on the QCustomPlot widget is accessible via \c
  event->pos(). The parameter \a startPos indicates the position where the initial \ref
  mousePressEvent occurred, that started the mouse interaction.

  The default implementation does nothing.

  \see mousePressEvent, mouseReleaseEvent, mouseDoubleClickEvent, wheelEvent
*/
void QCPLayerable::mouseMoveEvent(QMouseEvent* event, [[maybe_unused]] const QPointF& startPos)
{
    event->ignore();
}

/*!
  This event gets called when the user releases the mouse button, after this layerable has become
  the mouse grabber by accepting the preceding \ref mousePressEvent.

  The current pixel position of the cursor on the QCustomPlot widget is accessible via \c
  event->pos(). The parameter \a startPos indicates the position where the initial \ref
  mousePressEvent occurred, that started the mouse interaction.

  The default implementation does nothing.

  \see mousePressEvent, mouseMoveEvent, mouseDoubleClickEvent, wheelEvent
*/
void QCPLayerable::mouseReleaseEvent(QMouseEvent* event, [[maybe_unused]] const QPointF& startPos)
{
    event->ignore();
}

/*!
  This event gets called when the user presses the mouse button a second time in a double-click,
  while the cursor is over the layerable. Whether a cursor is over the layerable is decided by a
  preceding call to \ref selectTest.

  The \ref mouseDoubleClickEvent is called instead of the second \ref mousePressEvent. So in the
  case of a double-click, the event succession is
  <i>pressEvent &ndash; releaseEvent &ndash; doubleClickEvent &ndash; releaseEvent</i>.

  The current pixel position of the cursor on the QCustomPlot widget is accessible via \c
  event->pos(). The parameter \a details contains layerable-specific details about the hit, which
  were generated in the previous call to \ref selectTest. For example, One-dimensional plottables
  like \ref QCPBars convey the clicked data point in the \a details parameter, as
  \ref QCPDataSelection packed as QVariant (a \ref QCPGraph: a QVariantMap, see \ref selectTest). Multi-part objects convey the specific \c
  SelectablePart that was hit (e.g. \ref QCPAxis::SelectablePart in the case of axes).

  Similarly to \ref mousePressEvent, once a layerable has accepted the \ref mouseDoubleClickEvent,
  it is considered the mouse grabber and will receive all following calls to \ref mouseMoveEvent
  and \ref mouseReleaseEvent for this mouse interaction (a "mouse interaction" in this context ends
  with the release).

  The default implementation does nothing except explicitly ignoring the event with \c
  event->ignore().

  \see mousePressEvent, mouseMoveEvent, mouseReleaseEvent, wheelEvent
*/
void QCPLayerable::mouseDoubleClickEvent(QMouseEvent* event, [[maybe_unused]] const QVariant& details)
{
    event->ignore();
}

/*!
  This event gets called when the user turns the mouse scroll wheel while the cursor is over the
  layerable. Whether a cursor is over the layerable is decided by a preceding call to \ref
  selectTest.

  The current pixel position of the cursor on the QCustomPlot widget is accessible via \c
  event->pos().

  The \c event->angleDelta() indicates how far the mouse wheel was turned, which is usually +/- 120
  for single rotation steps. However, if the mouse wheel is turned rapidly, multiple steps may
  accumulate to one event, making the delta larger. On the other hand, if the wheel has very smooth
  steps or none at all, the delta may be smaller.

  The default implementation does nothing.

  \see mousePressEvent, mouseMoveEvent, mouseReleaseEvent, mouseDoubleClickEvent
*/
void QCPLayerable::wheelEvent(QWheelEvent* event)
{
    event->ignore();
}

namespace
{
// The data box of a pixel rectangle on one (key axis, value axis) pair. Log and reversed axes need
// no special case: pixelToCoord maps the two edges and the result is ordered afterwards.
std::optional<QCPDataBox> dataBoxOfRect(QCPAxis* keyAxis, QCPAxis* valueAxis, const QRectF& area)
{
    if (!keyAxis || !valueAxis)
        return std::nullopt;
    const bool keyHorizontal = keyAxis->orientation() == Qt::Horizontal;
    const bool valueHorizontal = valueAxis->orientation() == Qt::Horizontal;
    if (keyHorizontal == valueHorizontal)
        return std::nullopt; // both on the same edge: not an axis pair we can index
    const double key0 = keyAxis->pixelToCoord(keyHorizontal ? area.left() : area.top());
    const double key1 = keyAxis->pixelToCoord(keyHorizontal ? area.right() : area.bottom());
    const double value0 = valueAxis->pixelToCoord(valueHorizontal ? area.left() : area.top());
    const double value1 = valueAxis->pixelToCoord(valueHorizontal ? area.right() : area.bottom());
    return QCPDataBox { std::min(key0, key1), std::max(key0, key1), std::min(value0, value1),
                        std::max(value0, value1) };
}
} // namespace

void QCPLayer::childrenChanged()
{
    mItemIndexDirty = true;
    mItemIndexMembershipChanged = true;
    mItemFramesDirty = true;
    mPlottableChildrenDirty = true;
}

void QCPLayer::invalidateItemIndex()
{
    mItemIndexDirty = true;
}

const QList<QCPPlottable*>& QCPLayer::plottableChildren() const
{
    if (mPlottableChildrenDirty)
    {
        mPlottableChildren.clear();
        for (QCPLayerable* child : mChildren)
            if (auto* plottable = qobject_cast<QCPPlottable*>(child))
                mPlottableChildren.append(plottable);
        mPlottableChildrenDirty = false;
    }
    return mPlottableChildren;
}

namespace
{
template <typename T>
void addOnce(std::vector<QPointer<T>>& items, T* item)
{
    if (!item)
        return;
    const auto known = [item](const QPointer<T>& candidate) { return candidate.data() == item; };
    if (std::none_of(items.cbegin(), items.cend(), known))
        items.push_back(item);
}
} // namespace

void QCPLayer::collectItemFrames(QCPItem* item, std::vector<QPointer<QCPAxis>>& axes,
                                 std::vector<QPointer<QCPCoordinateSystem>>& systems,
                                 std::vector<QPointer<QCPArea>>& areas) const
{
    // A position can follow an anchor of another item, and that item's pixels move when its own axes
    // do, so the chain is walked. `seen` ends a cycle (two items anchoring on each other).
    std::vector<QCPItem*> pending{item};
    std::vector<QCPItem*> seen;
    while (!pending.empty())
    {
        QCPItem* current = pending.back();
        pending.pop_back();
        if (!current || std::find(seen.cbegin(), seen.cend(), current) != seen.cend())
            continue;
        seen.push_back(current);
        // An item without positions measures in the frame its recording replays in.
        if (current->positionsRaw().isEmpty())
        {
            const QCPDrawnView view = current->view();
            addOnce(axes, const_cast<QCPAxis*>(view.keyAxis));
            addOnce(axes, const_cast<QCPAxis*>(view.valueAxis));
            addOnce(systems, const_cast<QCPCoordinateSystem*>(view.system));
            addOnce(areas, const_cast<QCPArea*>(view.area));
            addOnce(areas, const_cast<QCPArea*>(view.clipArea));
        }
        for (QCPItemPosition* position : current->positionsRaw())
        {
            addOnce(axes, position->keyAxisRaw());
            addOnce(axes, position->valueAxisRaw());
            addOnce(systems, position->systemRaw());
            addOnce(areas, position->areaRaw());
            if (QCPItemAnchor* anchor = position->parentAnchorXRaw(); anchor && anchor->mParentItem)
                pending.push_back(anchor->mParentItem);
            if (QCPItemAnchor* anchor = position->parentAnchorYRaw(); anchor && anchor->mParentItem)
                pending.push_back(anchor->mParentItem);
        }
    }
}

void QCPLayer::invalidateItemFrames()
{
    mItemFramesDirty = true;
}

void QCPLayer::rebuildItemFrames() const
{
    mItemAxes.clear();
    mItemSystems.clear();
    mItemAreas.clear();
    for (QCPLayerable* child : mChildren)
        if (auto* item = qobject_cast<QCPItem*>(child))
            collectItemFrames(item, mItemAxes, mItemSystems, mItemAreas);
    mItemFramesDirty = false;
}

bool QCPLayer::itemsUseAxis(const QCPAxis* axis) const
{
    if (mItemFramesDirty)
        rebuildItemFrames();
    if (std::any_of(mItemAxes.cbegin(), mItemAxes.cend(),
                    [axis](const QPointer<QCPAxis>& candidate)
                    { return candidate.data() == axis; }))
        return true;
    // An axis of a system some item maps through also counts, even when the position keeps no
    // projection of it any more.
    return std::any_of(mItemSystems.cbegin(), mItemSystems.cend(),
                       [axis](const QPointer<QCPCoordinateSystem>& system)
                       { return system && system->usesAxis(axis); });
}

bool QCPLayer::itemsUseArea(const QCPArea* area) const
{
    if (mItemFramesDirty)
        rebuildItemFrames();
    return std::any_of(mItemAreas.cbegin(), mItemAreas.cend(),
                       [area](const QPointer<QCPArea>& candidate) { return candidate.data() == area; });
}

void QCPLayer::noteItemFrames(QCPItem* item)
{
    if (mItemFramesDirty || !item)
        return; // the next rebuild collects the new frames anyway
    collectItemFrames(item, mItemAxes, mItemSystems, mItemAreas);
}

void QCPLayer::noteItemExtentChanged(QCPItem* item)
{
    if (!item)
        return;
    noteItemFrames(item); // even while the index is being rebuilt
    if (mItemIndexDirty)
        return;
    // The cached slot is valid while the index is clean, which is the only way to get here; the
    // guard covers a child list changed behind our back without invalidating (indexOf fallback).
    int position = item->mItemSlot;
    if (position < 0 || position >= int(mChildren.size()) || mChildren.at(position) != item)
        position = mChildren.indexOf(item);
    if (position < 0 || position >= int(mItemKind.size()))
        return;
    if (mItemKind[position] != 1)
        return; // unindexed, or already on the side list
    mItemKind[position] = 2;
    mItemSide.push_back(position);
    // Bentley-Saxe: keep the small part small, rebuild when it grows past a sixteenth of the layer.
    // A layer with fewer than 64 items keeps its moved items on the side list until its child list
    // changes: they are drawn and tested one by one, which is fine at that size.
    if (int(mItemSide.size()) > std::max(64, int(mChildren.size()) / 16))
        mItemIndexDirty = true;
}

void QCPLayer::rebuildItemIndex() const
{
    mItemIndexDirty = false;
    ++mItemIndexBuilds;
    mItemKind.assign(static_cast<std::size_t>(mChildren.size()), 0);
    mItemGroup.assign(static_cast<std::size_t>(mChildren.size()), -1);
    mItemSide.clear();
    std::vector<ItemIndexGroup> groups;
    std::vector<std::pair<int, QCPItemExtent>> extents;
    // Whether anything the sort sees has moved: a box, or the axis pair a group stands for. The pad
    // only widens the query, so a pen that grows leaves the sort alone.
    bool moved = mItemIndexMembershipChanged;
    mItemIndexMembershipChanged = false;
    for (int i = 0; i < mChildren.size(); ++i)
    {
        auto* item = qobject_cast<QCPItem*>(mChildren.at(i));
        if (!item)
            continue;
        // Cached child slot: a move is O(1) instead of an indexOf over the whole layer.
        item->mItemSlot = i;
        const std::optional<QCPItemExtent> extent = item->indexExtent();
        // A NaN side describes nothing drawable: such an item stays unindexed and is tested as before.
        const bool indexable
            = extent && !std::isnan(extent->box.keyLower) && !std::isnan(extent->box.keyUpper)
              && !std::isnan(extent->box.valueLower) && !std::isnan(extent->box.valueUpper);
        if (!indexable)
        {
            moved = moved || item->mIndexExtentValid;
            item->mIndexExtentValid = false;
            continue;
        }
        int group = -1;
        for (int g = 0; g < int(groups.size()); ++g)
        {
            // A system names its own frame: two pairs of axes of one rect are two systems, and a
            // position without a system (the one-axis idiom) keeps its chart by axis pair.
            const bool same = extent->system
                ? (groups[g].systemKeyed && groups[g].system == extent->system)
                : (!groups[g].systemKeyed && groups[g].keyAxis == extent->keyAxis
                   && groups[g].valueAxis == extent->valueAxis);
            if (same)
            {
                group = g;
                break;
            }
        }
        if (group < 0)
        {
            groups.push_back(ItemIndexGroup { extent->keyAxis, extent->valueAxis, extent->system,
                                              extent->system != nullptr, {}, extent->pixelPad });
            group = int(groups.size()) - 1;
        }
        groups[group].maxPad = std::max(groups[group].maxPad, extent->pixelPad);
        mItemKind[i] = 1;
        mItemGroup[i] = group;
        extents.emplace_back(i, *extent);
        const QCPItemExtent& seen = item->mIndexExtent;
        moved = moved || !item->mIndexExtentValid || seen.keyAxis != extent->keyAxis
                || seen.valueAxis != extent->valueAxis || seen.system != extent->system
                || seen.box.keyLower != extent->box.keyLower
                || seen.box.keyUpper != extent->box.keyUpper
                || seen.box.valueLower != extent->box.valueLower
                || seen.box.valueUpper != extent->box.valueUpper;
        item->mIndexExtent = *extent;
        item->mIndexExtentValid = true;
    }
    if (groups.size() != mItemGroups.size())
        moved = true;
    else
        for (std::size_t g = 0; g < groups.size(); ++g)
            if (groups[g].keyAxis != mItemGroups[g].keyAxis
                || groups[g].valueAxis != mItemGroups[g].valueAxis
                || groups[g].systemKeyed != mItemGroups[g].systemKeyed
                || (groups[g].systemKeyed && groups[g].system != mItemGroups[g].system))
            {
                moved = true;
                break;
            }
    if (!moved)
    {
        // Nothing to sort again: the boxes and their groups stand where the index has them, and the
        // pads only widen the query.
        for (std::size_t g = 0; g < groups.size(); ++g)
            mItemGroups[g].maxPad = groups[g].maxPad;
        return;
    }
    mItemGroups = std::move(groups);
    for (int g = 0; g < int(mItemGroups.size()); ++g)
    {
        std::vector<std::pair<QCPDataBox, int>> entries;
        for (const auto& [child, extent] : extents)
            if (mItemGroup[child] == g)
                entries.emplace_back(extent.box, child);
        mItemGroups[g].index.build(std::move(entries));
    }
}

const std::vector<std::uint8_t>& QCPLayer::itemCandidates(const QRectF& pixelArea) const
{
    if (mItemIndexDirty)
        rebuildItemIndex();
    mItemCandidates.assign(static_cast<std::size_t>(mChildren.size()), 1);
    // Equal after a rebuild; the clamp keeps a child list changed behind the index's back from
    // turning a stale entry into a write past the array.
    const std::size_t indexed
        = std::min(mItemKind.size(), mItemCandidates.size());
    for (std::size_t i = 0; i < indexed; ++i)
        if (mItemKind[i] == 1)
            mItemCandidates[i] = 0;
    for (std::size_t groupIndex = 0; groupIndex < mItemGroups.size(); ++groupIndex)
    {
        const ItemIndexGroup& group = mItemGroups[groupIndex];
        const double pad = group.maxPad;
        // A group keyed by a system whose QPointer went null cannot map its box any more: every
        // item of it stays a candidate, exactly as for a dead axis. An axis that left the plot is
        // dead even before its free: it has no rect left to map through.
        // simplify: a system-side dataBoxOf(pixelRect) (a polar disc query) replaces the axis-pair
        // conversion when the index learns non-rectangular systems.
        const bool dead = group.systemKeyed
            ? group.system.isNull()
            : group.keyAxis.isNull() || group.valueAxis.isNull()
                  || qcp::detail::goingAway(group.keyAxis.data())
                  || qcp::detail::goingAway(group.valueAxis.data());
        const std::optional<QCPDataBox> query =
            dead ? std::nullopt
                 : dataBoxOfRect(group.keyAxis.data(), group.valueAxis.data(),
                                 pixelArea.adjusted(-pad, -pad, pad, pad));
        if (!query)
        {
            // No usable axis pair (an axis was removed): nothing of this group is culled.
            for (std::size_t i = 0; i < mItemGroup.size(); ++i)
                if (mItemGroup[i] == static_cast<int>(groupIndex))
                    mItemCandidates[i] = 1;
            continue;
        }
        group.index.query(*query, [this](int payload) {
            if (payload >= 0 && payload < int(mItemCandidates.size()))
                mItemCandidates[static_cast<std::size_t>(payload)] = 1;
        });
    }
    return mItemCandidates;
}
