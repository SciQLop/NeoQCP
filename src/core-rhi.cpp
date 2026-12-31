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

/*! \file */

#include "core.h"
#include "Profiling.hpp"
#include "embedded_shaders.h"
#include "layer.h"
#include "painting/grid-rhi-layer.h"
#include "painting/paintbuffer-pixmap.h"
#include "painting/paintbuffer-rhi.h"
#include "painting/plottable-rhi-layer.h"
#include "painting/rhi-utils.h"
#include "painting/scatter-rhi-layer.h"
#include "plottables/plottable.h"
#include <QSet>
#include <rhi/qrhi.h>

/*! \internal

  Called by QRhiWidget when the RHI instance is ready. Creates GPU resources needed for
  compositing paint buffer textures onto the widget surface.
*/
void QCustomPlot::initialize(QRhiCommandBuffer* cb)
{
    // Delivers at its own return, also under a method scope (grabFramebuffer() from an export):
    // the paint event's scope does not cover that path.
    const QCPEmissionScope scope(QCPEmissionScope::Kind::WidgetEvent, this);
    PROFILE_HERE_N("QCustomPlot::initialize");

    // QRhiWidget calls initialize() on resize (when the backing texture is recreated).
    // Most RHI resources (sampler, buffers) are still valid, but the pipeline depends on the
    // render pass descriptor which may change. Invalidate it for lazy recreation in render().
    if (mRhiInitialized)
    {
        delete mCompositePipeline;
        mCompositePipeline = nullptr;
        delete mLayoutSrb;
        mLayoutSrb = nullptr;
        delete mCompositeUbo;
        mCompositeUbo = nullptr;
        for (const auto& buffer : mPaintBuffers)
        {
            if (auto* rhiBuffer = dynamic_cast<QCPPaintBufferRhi*>(buffer.data()))
                rhiBuffer->setSrb(nullptr, nullptr);
        }
        for (auto* prl : mPlottableRhiLayers)
            prl->invalidatePipeline();
        for (auto* srl : mScatterRhiLayers)
            srl->invalidatePipeline();
        if (mGridRhiLayer)
            mGridRhiLayer->invalidatePipeline();
        // QRhiWidget calls initialize() on resize BEFORE resizeEvent() fires.
        // Regenerate geometry now so render() has fresh data for the new size.
        adoptWidgetViewport();
        replot();
        return;
    }

    mRhi = QRhiWidget::rhi();
    if (!mRhi)
    {
        qDebug() << Q_FUNC_INFO << "No QRhi instance available";
        return;
    }

    // Create sampler for texture compositing
    mSampler = mRhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear,
                                 QRhiSampler::None,
                                 QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge);
    mSampler->create();

    // Fullscreen quad: position (x,y) + texcoord (u,v)
    // QImage origin is top-left. In Y-up NDC (OpenGL), (-1,-1) is bottom-left so V must be
    // flipped. In Y-down NDC (Metal/D3D), (-1,-1) is top-left so V maps directly.
    const float v0 = mRhi->isYUpInNDC() ? 1.0f : 0.0f; // V at NDC bottom
    const float v1 = mRhi->isYUpInNDC() ? 0.0f : 1.0f; // V at NDC top
    const float quadVertices[] = {
        -1.0f, -1.0f,  0.0f, v0,
         1.0f, -1.0f,  1.0f, v0,
         1.0f,  1.0f,  1.0f, v1,
        -1.0f,  1.0f,  0.0f, v1,
    };
    mQuadVertexBuffer = mRhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer,
                                         sizeof(quadVertices));
    mQuadVertexBuffer->create();

    static const quint16 quadIndices[] = { 0, 1, 2, 0, 2, 3 };
    mQuadIndexBuffer = mRhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::IndexBuffer,
                                        sizeof(quadIndices));
    mQuadIndexBuffer->create();

    // Upload vertex/index data
    QRhiResourceUpdateBatch* updates = mRhi->nextResourceUpdateBatch();
    updates->uploadStaticBuffer(mQuadVertexBuffer, quadVertices);
    updates->uploadStaticBuffer(mQuadIndexBuffer, quadIndices);
    cb->resourceUpdate(updates);

    // Uniform buffer for per-layer composite translation (5 floats, padded to 32 for std140)
    mCompositeUbo = mRhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 32);
    mCompositeUbo->create();

    // Recreate paint buffers now that we have an RHI instance
    mPaintBuffers.clear();
    setupPaintBuffers();

    mRhiInitialized = true;

    // Draw content into the fresh buffers so the first frame is not blank.
    // This handles widgets that are initially hidden (e.g. in a QTabWidget).
    adoptWidgetViewport();
    replot();
}

/*! \internal

  Called by QRhiWidget each frame. Uploads paint buffer staging images to GPU textures
  and composites them onto the widget render target.
*/
void QCustomPlot::ensureCompositePipeline()
{
    if (mCompositePipeline)
        return;

    auto vertShader = qcp::rhi::loadEmbeddedShader(composite_vert_qsb_data, composite_vert_qsb_data_len);
    auto fragShader = qcp::rhi::loadEmbeddedShader(composite_frag_qsb_data, composite_frag_qsb_data_len);

    if (!vertShader.isValid() || !fragShader.isValid())
    {
        qDebug() << Q_FUNC_INFO << "Failed to deserialize compositing shaders";
        return;
    }

    mCompositePipeline = mRhi->newGraphicsPipeline();
    mCompositePipeline->setShaderStages({
        { QRhiShaderStage::Vertex, vertShader },
        { QRhiShaderStage::Fragment, fragShader }
    });

    QRhiVertexInputLayout inputLayout;
    inputLayout.setBindings({ { 4 * sizeof(float) } });
    inputLayout.setAttributes({
        { 0, 0, QRhiVertexInputAttribute::Float2, 0 },
        { 0, 1, QRhiVertexInputAttribute::Float2, 2 * sizeof(float) }
    });
    mCompositePipeline->setVertexInputLayout(inputLayout);

    mCompositePipeline->setTargetBlends({qcp::rhi::premultipliedAlphaBlend()});

    mCompositePipeline->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
    delete mLayoutSrb;
    mLayoutSrb = mRhi->newShaderResourceBindings();
    mLayoutSrb->setBindings({
        QRhiShaderResourceBinding::sampledTexture(
            0, QRhiShaderResourceBinding::FragmentStage,
            nullptr, mSampler),
        QRhiShaderResourceBinding::uniformBuffer(
            1, QRhiShaderResourceBinding::VertexStage,
            mCompositeUbo)
    });
    mLayoutSrb->create();
    mCompositePipeline->setShaderResourceBindings(mLayoutSrb);
    mCompositePipeline->setSampleCount(sampleCount());
    mCompositePipeline->setFlags(mCompositePipeline->flags()
                                 | QRhiGraphicsPipeline::UsesScissor);
    mCompositePipeline->create();
}

/*! \internal

  Refreshes the GPU translation offsets of layers that are skipping their repaint
  via translation, using the freshest axis ranges. replot() sets these offsets too,
  but replots are coalesced (requestReplot()): a range change landing between the
  last replot and this frame would otherwise leave plottable/scatter/colormap
  geometry trailing render-time-updated layers (spans, grid) by up to a frame.

  The canSkipRepaintForTranslation() guard makes this a no-op whenever the offset
  is invalid (zoom, pan beyond one viewport, invalidated buffer) — those frames are
  owned by the replot's full-repaint path and behave exactly as before.
*/
void QCustomPlot::refreshLayerTranslationOffsets()
{
    forEachRhiLayer(
        [](QCPLayer* layer, auto* rhiLayer)
        {
            if (layer->canSkipRepaintForTranslation())
            {
                const QPointF offset = layer->pixelOffset();
                rhiLayer->setAllOffsets(static_cast<float>(offset.x()),
                                        static_cast<float>(offset.y()));
            }
        });
}

void QCustomPlot::uploadLayerTextures(QRhiResourceUpdateBatch* updates, const QSize& outputSize)
{
    // Freshen translation offsets first — the PRL/SRL/colormap uploadResources()
    // calls below upload per-draw uniforms every frame.
    refreshLayerTranslationOffsets();

    for (const auto& buffer : mPaintBuffers)
    {
        auto* rhiBuffer = static_cast<QCPPaintBufferRhi*>(buffer.data());
        if (rhiBuffer->texture() && rhiBuffer->needsUpload())
        {
            QRhiTextureSubresourceUploadDescription subDesc(rhiBuffer->stagingImage());
            QRhiTextureUploadDescription uploadDesc(
                QRhiTextureUploadEntry(0, 0, subDesc));
            updates->uploadTexture(rhiBuffer->texture(), uploadDesc);
            rhiBuffer->setUploaded();
        }
    }

    forEachRhiLayer(
        [this, updates, outputSize](QCPLayer*, auto* rhiLayer)
        {
            if (!rhiLayer->ensurePipeline(renderTarget()->renderPassDescriptor(), sampleCount()))
                return;
            rhiLayer->uploadResources(updates, outputSize, mBufferDevicePixelRatio,
                                      mRhi->isYUpInNDC());
        });

    if (!mCompositeUbo)
    {
        mCompositeUbo = mRhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 32);
        mCompositeUbo->create();
    }

    // Register all axes with the grid RHI layer
    if (mGridRhiLayer || mRhi)
    {
        auto* grl = gridRhiLayer();
        if (grl)
        {
            for (auto* ar : axisRectsRaw())
            {
                if (ar->isInset())
                    continue; // an inset paints its grid itself, on its background layer
                for (auto* axis : ar->axesRaw())
                    grl->registerAxis(axis);
            }
        }
    }

    // Upload grid RHI resources (must run before hasContent() check in render loop,
    // since uploadResources() triggers the first geometry build after axis registration)
    if (mGridRhiLayer)
    {
        if (!mGridRhiLayer->ensurePipeline(renderTarget()->renderPassDescriptor(), sampleCount()))
            return;
        mGridRhiLayer->uploadResources(updates, outputSize, mBufferDevicePixelRatio,
                                        mRhi->isYUpInNDC());
    }
}

// Draws one paint buffer's texture over the output. The texture is shifted by the layer's
// translation offset, and clipped to the layer's plottables when shifted.
void QCustomPlot::compositeBuffer(QRhiCommandBuffer* cb, QCPPaintBufferRhi* rhiBuffer,
                                  QCPLayer* layer, const QSize& outputSize)
{
    if (!rhiBuffer->texture())
        return;
    const QRhiCommandBuffer::VertexInput vbufBinding(mQuadVertexBuffer, 0);
    if (!rhiBuffer->srb() || !rhiBuffer->srbMatchesTexture())
    {
        auto* srb = mRhi->newShaderResourceBindings();
        srb->setBindings({
            QRhiShaderResourceBinding::sampledTexture(
                0, QRhiShaderResourceBinding::FragmentStage,
                rhiBuffer->texture(), mSampler),
            QRhiShaderResourceBinding::uniformBuffer(
                1, QRhiShaderResourceBinding::VertexStage,
                mCompositeUbo)
        });
        srb->create();
        rhiBuffer->setSrb(srb, rhiBuffer->texture());
    }
    QPointF layerOffset = layer->canTranslateInsteadOfRepaint()
        ? layer->pixelOffset() : QPointF();
    struct {
        float translateX, translateY, viewportW, viewportH, yFlip;
    } compositeParams = {
        float(layerOffset.x()),
        float(layerOffset.y()),
        float(outputSize.width()),
        float(outputSize.height()),
        mRhi->isYUpInNDC() ? -1.0f : 1.0f
    };
    QRhiResourceUpdateBatch* uboUpdates = mRhi->nextResourceUpdateBatch();
    uboUpdates->updateDynamicBuffer(mCompositeUbo, 0, sizeof(compositeParams), &compositeParams);
    cb->resourceUpdate(uboUpdates);

    bool needsScissor = !layerOffset.isNull();
    if (needsScissor)
    {
        QRect clipRect;
        for (QCPPlottable* plottable : layer->plottableChildren())
            clipRect = clipRect.isNull() ? plottable->clipRect()
                                         : clipRect.united(plottable->clipRect());
        if (!clipRect.isNull())
        {
            double dpr = bufferDevicePixelRatio();
            int sx = static_cast<int>(clipRect.x() * dpr);
            int sy = static_cast<int>(clipRect.y() * dpr);
            int sw = static_cast<int>(clipRect.width() * dpr);
            int sh = static_cast<int>(clipRect.height() * dpr);
            if (mRhi->isYUpInFramebuffer())
                sy = outputSize.height() - sy - sh;
            cb->setScissor({sx, sy, sw, sh});
        }
        else
        {
            needsScissor = false;
        }
    }

    cb->setGraphicsPipeline(mCompositePipeline);
    cb->setViewport({0, 0, float(outputSize.width()), float(outputSize.height())});
    if (!needsScissor)
        cb->setScissor({0, 0, outputSize.width(), outputSize.height()});
    cb->setShaderResources(rhiBuffer->srb());
    cb->setVertexInput(0, 1, &vbufBinding, mQuadIndexBuffer, 0,
                       QRhiCommandBuffer::IndexUInt16);
    cb->drawIndexed(6);
}

void QCustomPlot::executeRenderPass(QRhiCommandBuffer* cb, QRhiResourceUpdateBatch* updates,
                                     const QSize& outputSize)
{
    QColor clearColor = (mBackgroundBrush.style() == Qt::SolidPattern)
        ? mBackgroundBrush.color() : Qt::white;

    cb->beginPass(renderTarget(), clearColor, { 1.0f, 0 }, updates);

    // Iterate over layers (not paint buffers) — mPaintBuffers and mLayers are NOT 1:1.
    // Multiple logical layers share a single paint buffer. Track which buffers we've
    // already composited to avoid double-drawing.
    QSet<QCPAbstractPaintBuffer*> compositedBuffers;

    for (QCPLayer* layer : mLayers)
    {
        // Composite the layer's paint buffer texture (if not already done)
        if (auto pb = layer->mPaintBuffer.toStrongRef();
            pb && !compositedBuffers.contains(pb.data()))
        {
            compositedBuffers.insert(pb.data());
            compositeBuffer(cb, static_cast<QCPPaintBufferRhi*>(pb.data()), layer, outputSize);
        }

        // Draw GPU plottable geometry for this layer (after its paint buffer)
        if (auto* prl = mPlottableRhiLayers.value(layer, nullptr))
        {
            if (prl->hasGeometry())
                prl->render(cb, outputSize);
        }

        // Draw GPU scatter geometry for this layer (after lines)
        if (auto* srl = mScatterRhiLayers.value(layer, nullptr))
        {
            if (srl->hasGeometry())
                srl->render(cb, outputSize);
        }

        // Draw GPU grid lines on the "grid" layer
        if (layer->name() == QLatin1String("grid")
            && mGridRhiLayer && mGridRhiLayer->hasContent())
            mGridRhiLayer->renderGridLines(cb, outputSize);

        // Draw GPU tick marks on the "axes" layer
        if (layer->name() == QLatin1String("axes")
            && mGridRhiLayer && mGridRhiLayer->hasContent())
            mGridRhiLayer->renderTickMarks(cb, outputSize);
    }

    cb->endPass();
}

void QCustomPlot::render(QRhiCommandBuffer* cb)
{
    // Delivers at its own return, also under a method scope (grabFramebuffer() from an export):
    // the paint event's scope does not cover that path.
    const QCPEmissionScope scope(QCPEmissionScope::Kind::WidgetEvent, this);
    PROFILE_FRAME_MARK;
    PROFILE_HERE_N("QCustomPlot::render");

    if (!mRhiInitialized || !mRhi)
        return;

    // Detect DPR changes (e.g. window moved between Retina and non-Retina displays)
    if (const auto newDpr = devicePixelRatioF(); !qFuzzyCompare(mBufferDevicePixelRatio, newDpr))
    {
        const int autoSample = mBufferDevicePixelRatio >= 2.0 ? 1 : 4;
        const bool userOverrode = sampleCount() != autoSample;
        setBufferDevicePixelRatio(newDpr);
        if (!userOverrode)
            setSampleCount(newDpr >= 2.0 ? 1 : 4);
        replot();
        return;
    }

    const QSize outputSize = renderTarget()->pixelSize();
    QRhiResourceUpdateBatch* updates = mRhi->nextResourceUpdateBatch();

    uploadLayerTextures(updates, outputSize);
    ensureCompositePipeline();
    if (!mCompositePipeline)
        return;
    executeRenderPass(cb, updates, outputSize);
}

/*! \internal

  Called by QRhiWidget when GPU resources should be released.
*/
void QCustomPlot::releaseResources()
{
    PROFILE_HERE_N("QCustomPlot::releaseResources");
    // Release paint buffer GPU resources while the RHI is still valid
    qDeleteAll(mPlottableRhiLayers);
    mPlottableRhiLayers.clear();
    qDeleteAll(mScatterRhiLayers);
    mScatterRhiLayers.clear();
    mPaintBuffers.clear();
    releaseCompositeResources();
    mRhi = nullptr;
    mRhiInitialized = false;
}

/*! \internal

  Goes through the layers and makes sure this QCustomPlot instance holds the correct number of
  paint buffers and that they have the correct configuration (size, pixel ratio, etc.).
  Allocations, reallocations and deletions of paint buffers are performed as necessary. It also
  associates the paint buffers with the layers, so they draw themselves into the right buffer when
  \ref QCPLayer::drawToPaintBuffer is called. This means it associates adjacent \ref
  QCPLayer::lmLogical layers to a mutual paint buffer and creates dedicated paint buffers for
  layers in \ref QCPLayer::lmBuffered mode.

  This method uses \ref createPaintBuffer to create new paint buffers.

  After this method, the paint buffers are empty (filled with \c Qt::transparent) and invalidated
  (so an attempt to replot only a single buffered layer causes a full replot).

  This method is called in every \ref replot call, prior to actually drawing the layers (into their
  associated paint buffer). If the paint buffers don't need changing/reallocating, this method
  basically leaves them alone and thus finishes very fast.
*/
void QCustomPlot::setupPaintBuffers()
{
    PROFILE_HERE;
    const QSet<QCPAbstractPaintBuffer*> reassigned = assignLayerBuffers();
    // resize buffers to viewport size and clear dirty ones:
    for (auto& buffer : mPaintBuffers)
    {
        buffer->setSize(viewport().size()); // may set contentDirty if size changed
        if (reassigned.contains(buffer.get()))
        {
            // Its pixels belong to the layers it had before: neither shifted nor kept for a
            // plottable still waiting for its data, they would show those layers twice.
            buffer->clear(Qt::transparent);
            buffer->setContentDirty();
            buffer->setInvalidated();
        }
        else if (buffer->contentDirty())
        {
            // Check if all layers on this buffer can skip repaint via translation.
            // If so, the old content is still valid — the compositor shifts it.
            bool allCanTranslate = true;
            for (auto* layer : std::as_const(mLayers))
            {
                if (layer->mPaintBuffer.toStrongRef() == buffer)
                {
                    if (!layer->canSkipRepaintForTranslation())
                    {
                        allCanTranslate = false;
                        break;
                    }
                }
            }
            if (!allCanTranslate)
            {
                if (bufferNeedsClear(buffer))
                {
                    buffer->clear(Qt::transparent);
                    buffer->setInvalidated();
                }
                else
                {
                    buffer->setContentDirty(false);
                }
            }
        }
    }
}

// Gives every layer the paint buffer it draws into, adding buffers the layers need and removing the
// ones they no longer use. A buffered layer with nothing on it draws into a shared buffer like a
// logical one: an empty "maps" or "annotations" layer costs no viewport-sized buffer, and gets
// one at the replot after something joins it. Returns the buffers whose set of layers changed,
// the one a layer left and the one it joined: their content is stale. A layer's first buffer, at
// the first replot, does not count.
QSet<QCPAbstractPaintBuffer*> QCustomPlot::assignLayerBuffers()
{
    QSet<QCPAbstractPaintBuffer*> reassigned;
    if (mPaintBuffers.isEmpty())
        mPaintBuffers.append(QSharedPointer<QCPAbstractPaintBuffer>(createPaintBuffer("default")));

    const auto ownsBuffer = [](const QCPLayer* layer) {
        return layer->mode() == QCPLayer::lmBuffered && !layer->mChildren.isEmpty();
    };
    int bufferIndex = 0;
    for (int layerIndex = 0; layerIndex < mLayers.size(); ++layerIndex)
    {
        QCPLayer* layer = mLayers.at(layerIndex);
        const QSharedPointer<QCPAbstractPaintBuffer> before = layer->mPaintBuffer.toStrongRef();
        layer->mOwnsPaintBuffer = ownsBuffer(layer);
        if (!layer->mOwnsPaintBuffer)
        {
            layer->mPaintBuffer = mPaintBuffers.at(bufferIndex).toWeakRef();
        }
        else
        {
            ++bufferIndex;
            if (bufferIndex >= mPaintBuffers.size())
                mPaintBuffers.append(
                    QSharedPointer<QCPAbstractPaintBuffer>(createPaintBuffer(layer->name())));
            layer->mPaintBuffer = mPaintBuffers.at(bufferIndex).toWeakRef();
            if (layerIndex < mLayers.size() - 1
                && !ownsBuffer(mLayers.at(layerIndex + 1))) // not last layer, and next one shares,
                                                             // so prepare another buffer for it
            {
                ++bufferIndex;
                if (bufferIndex >= mPaintBuffers.size())
                    mPaintBuffers.append(QSharedPointer<QCPAbstractPaintBuffer>(
                        createPaintBuffer(layer->name() + "_logical")));
            }
        }
        // A layer's first buffer is no move: a new buffer is empty, and a replot that finds its
        // plottable still busy keeps the "nothing yet" it holds instead of drawing early.
        if (const QSharedPointer<QCPAbstractPaintBuffer> after = layer->mPaintBuffer.toStrongRef();
            before && after != before)
        {
            reassigned.insert(before.get());
            reassigned.insert(after.get());
        }
    }
    reassigned.remove(nullptr);
    // remove unneeded buffers, and their addresses from the answer:
    while (mPaintBuffers.size() - 1 > bufferIndex)
    {
        reassigned.remove(mPaintBuffers.last().get());
        mPaintBuffers.removeLast();
    }
    return reassigned;
}

// Whether a buffer whose layers cannot all shift must be cleared. Buffers with no plottables
// (axes, legend) always clear. If the buffer has plottables but none can produce content right now,
// and one of them awaits some (async pipeline hasn't delivered data), the stale buffer is kept
// instead of cleared to transparent, which avoids a blank-frame blink while the pipeline catches up.
bool QCustomPlot::bufferNeedsClear(const QSharedPointer<QCPAbstractPaintBuffer>& buffer) const
{
    bool hasPlottables = false;
    bool anyCanProduce = false;
    bool anyAwaits = false;
    bool hasAnyChildren = false;
    for (auto* layer : std::as_const(mLayers))
    {
        if (layer->mPaintBuffer.toStrongRef() == buffer)
        {
            hasAnyChildren |= !layer->mChildren.isEmpty();
            for (QCPPlottable* p : layer->plottableChildren())
            {
                hasPlottables = true;
                anyAwaits |= p->awaitsContent();
                if (p->canProduceContent())
                {
                    anyCanProduce = true;
                    break;
                }
            }
            if (anyCanProduce)
                break;
        }
    }
    // A buffer with no children and no invalidation has nothing to clear.
    const bool hasWork = hasAnyChildren || buffer->invalidated();
    return hasWork && (!hasPlottables || anyCanProduce || !anyAwaits);
}

/*! \internal

  This method is used by \ref setupPaintBuffers when it needs to create new paint buffers.

  Creates a new \ref QCPPaintBufferPixmap initialized with the proper size and device pixel ratio,
  and returns it.
*/
QCPAbstractPaintBuffer* QCustomPlot::createPaintBuffer(const QString& layerName)
{
    if (mRhi)
        return new QCPPaintBufferRhi(viewport().size(), mBufferDevicePixelRatio, layerName, mRhi);
    return new QCPPaintBufferPixmap(viewport().size(), mBufferDevicePixelRatio, layerName);
}
