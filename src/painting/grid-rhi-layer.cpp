#include "grid-rhi-layer.h"
#include "rhi-utils.h"
#include "span-grid-vertex.h"
#include "Profiling.hpp"
#include "embedded_shaders.h"
#include "../axis/axis.h"
#include "../layoutelements/layoutelement-axisrect.h"

#include <algorithm>
#include <array>
#include <cmath>

using namespace qcp::rhi::span_grid;

namespace
{
// The coordinate the grid shader works in: a linear axis uploads its values; a log axis uploads
// them with the shader's log flag; a symlog axis uploads its own scale space, where it is linear.
double gridCoordinate(const QCPScale& scale, double value)
{
    return scale.isSymlog() ? scale.toScale(value) : value;
}
} // namespace

QCPGridRhiLayer::QCPGridRhiLayer(QRhi* rhi)
    : mRhi(rhi)
{
}

QCPGridRhiLayer::~QCPGridRhiLayer()
{
    delete mPipeline;
    delete mLayoutSrb;
    delete mLayoutUbo;
    delete mVertexBuffer;
    cleanupDrawGroups();
}

void QCPGridRhiLayer::markGeometryDirty() { mGeometryDirty = true; }

double QCPGridRhiLayer::axisOrigin(QCPAxis* axis) const
{
    // The shader adds the origin back to a coordinate it interpolates linearly: a linear axis's
    // value, or a symlog axis's scale-space one. A log axis is the exception, because the shader
    // takes its raw values and applies the log itself.
    return axis->scale().isLog() ? 0.0 : axis->range().lower;
}

void QCPGridRhiLayer::registerAxis(QCPAxis* axis)
{
    if (!mAxes.contains(axis))
    {
        mAxes.append(axis);
        mGeometryDirty = true;
    }
}

void QCPGridRhiLayer::unregisterAxis(QCPAxis* axis)
{
    if (mAxes.removeOne(axis))
    {
        mCachedTicks.remove(axis);
        mGeometryDirty = true;
    }
}

void QCPGridRhiLayer::cleanupDrawGroups()
{
    for (auto& group : mDrawGroups)
    {
        delete group.uniformBuffer;
        delete group.srb;
    }
    mDrawGroups.clear();
}

void QCPGridRhiLayer::invalidatePipeline()
{
    delete mPipeline;
    mPipeline = nullptr;
    delete mLayoutSrb;
    mLayoutSrb = nullptr;
    delete mLayoutUbo;
    mLayoutUbo = nullptr;
    cleanupDrawGroups();
    // Draw groups were just released; force a rebuild on the next uploadResources()
    // even when no signature/bounds change is detectable (e.g. render-target
    // recreation or sample-count change at unchanged size).
    mGeometryDirty = true;
}

bool QCPGridRhiLayer::ensurePipeline(QRhiRenderPassDescriptor* rpDesc, int sampleCount)
{
    PROFILE_HERE_N("QCPGridRhiLayer::ensurePipeline");

    if (mPipeline && mLastSampleCount == sampleCount)
        return true;

    invalidatePipeline();

    QShader vertShader = QShader::fromSerialized(QByteArray::fromRawData(
        reinterpret_cast<const char*>(span_vert_qsb_data), span_vert_qsb_data_len));
    QShader fragShader = QShader::fromSerialized(QByteArray::fromRawData(
        reinterpret_cast<const char*>(plottable_frag_qsb_data), plottable_frag_qsb_data_len));

    if (!vertShader.isValid() || !fragShader.isValid())
        return false;

    mLayoutUbo = mRhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, kUniformBufferSize);
    mLayoutUbo->create();

    mLayoutSrb = qcp::rhi::createSrb(mRhi, mLayoutUbo, 0,
                                     QRhiShaderResourceBinding::VertexStage,
                                     "Failed to create grid layout SRB");

    mPipeline = qcp::rhi::createPipeline(mRhi, rpDesc, sampleCount, vertShader, fragShader,
                                         qcp::rhi::strokeVertexLayout(), mLayoutSrb);
    if (!mPipeline)
        return false;

    mLastSampleCount = sampleCount;
    return true;
}

void QCPGridRhiLayer::appendTickVertices(QCPAxis* axis, QCPAxisRect* ar, QVector<float>& out) const
{
    if (!axis->visible() || !axis->ticks())
        return;

    const bool isHorizontal = (axis->orientation() == Qt::Horizontal);
    const auto axisType = axis->axisType();

    int tickDir = (axisType == QCPAxis::atBottom || axisType == QCPAxis::atRight) ? -1 : 1;

    float baseline = 0.0f;
    switch (axisType)
    {
        case QCPAxis::atBottom: baseline = float(ar->bottom()); break;
        case QCPAxis::atTop:    baseline = float(ar->top());    break;
        case QCPAxis::atLeft:   baseline = float(ar->left());   break;
        case QCPAxis::atRight:  baseline = float(ar->right());  break;
    }

    auto emitTickLine = [&](double tickValue, float lengthOut, float lengthIn, const QPen& pen) {
        auto color = qcp::rhi::premultipliedColor(pen.color());
        float penW = pen.widthF();
        float halfW = (penW == 0.0 || pen.isCosmetic()) ? 0.5f : float(penW) / 2.0f;
        if (pen.style() == Qt::NoPen || halfW <= 0.0f || color[3] <= 0.0f)
            return;
        // Convert tick position to pixel space so each axis uses its own transform
        float tv = float(axis->coordToPixel(tickValue));
        float pxStart = baseline - lengthOut * tickDir;
        float pxEnd   = baseline + lengthIn  * tickDir;
        if (isHorizontal)
        {
            appendBorder(out,
                         tv, pxStart, tv, pxEnd,
                         color, 1, 0, halfW, 1, 1);
        }
        else
        {
            appendBorder(out,
                         pxStart, tv, pxEnd, tv,
                         color, 0, 1, halfW, 1, 1);
        }
    };

    float tickLenOut = float(axis->tickLengthOut());
    float tickLenIn  = float(axis->tickLengthIn());
    for (double tickVal : axis->tickVector())
        emitTickLine(tickVal, tickLenOut, tickLenIn, axis->tickPen());

    if (axis->subTicks())
    {
        float subTickLenOut = float(axis->subTickLengthOut());
        float subTickLenIn  = float(axis->subTickLengthIn());
        for (double subTickVal : axis->subTickVector())
            emitTickLine(subTickVal, subTickLenOut, subTickLenIn, axis->subTickPen());
    }
}

QVector<QCPAxis*> QCPGridRhiLayer::orderedAxesForRect(QCPAxisRect* ar) const
{
    QVector<QCPAxis*> axes;
    for (auto* axis : mAxes)
    {
        // A linked axis is not a linear function of its own range, which is all the grid shader
        // knows: it is painted by the CPU path instead.
        if (axis->axisRectRaw() == ar && !axis->doLinkSource())
            axes.append(axis);
    }
    return axes;
}

void QCPGridRhiLayer::rebuildGeometry(float dpr, int outputHeight)
{
    PROFILE_HERE_N("QCPGridRhiLayer::rebuildGeometry");

    mStagingVertices.clear();
    cleanupDrawGroups();

    QVector<QCPAxisRect*> axisRects;
    for (auto* axis : mAxes)
    {
        if (QCPAxisRect* ar = axis->axisRectRaw(); ar && !axisRects.contains(ar))
            axisRects.append(ar);
    }
    std::sort(axisRects.begin(), axisRects.end());

    for (QCPAxisRect* ar : axisRects)
    {
        // Same predicate used by uploadResources() to re-derive this order when
        // re-baking tick pixels in place, so the two paths cannot drift.
        const QVector<QCPAxis*> axes = orderedAxesForRect(ar);

        int groupVertexStart = mStagingVertices.size() / kFloatsPerVertex;

        for (auto* axis : axes)
        {
            QCPGrid* grid = axis->gridIfExists();
            if (!grid || !grid->visible())
                continue;

            const bool isHorizontal = (axis->orientation() == Qt::Horizontal);
            const float pixLeft = float(ar->left());
            const float pixRight = float(ar->left() + ar->width());
            const float pixTop = float(ar->top());
            const float pixBot = float(ar->top() + ar->height());
            const QCPScale& scale = axis->scale();
            const double origin = gridCoordinate(scale, axisOrigin(axis));

            auto emitGridLine = [&](double tickValue, const QPen& pen) {
                auto color = qcp::rhi::premultipliedColor(pen.color());
                float penW = pen.widthF();
                float halfW = (penW == 0.0 || pen.isCosmetic()) ? 0.5f : float(penW) / 2.0f;
                if (pen.style() == Qt::NoPen || halfW <= 0.0f || color[3] <= 0.0f)
                    return;
                // Subtract the origin in double before narrowing to float32, so a
                // huge absolute coordinate (e.g. a Unix timestamp) doesn't quantize
                // away the sub-range precision the shader needs (see axisOrigin()).
                float tv = float(gridCoordinate(scale, tickValue) - origin);
                if (isHorizontal)
                    appendDashedBorder(mStagingVertices, tv, pixTop, tv, pixBot, color, 1, 0,
                                       halfW, 0, 1, pen);
                else
                    appendDashedBorder(mStagingVertices, pixLeft, tv, pixRight, tv, color, 0, 1,
                                       halfW, 1, 0, pen);
            };

            const QCPRange& range = axis->range();
            // As QCPGrid::drawGridLines: the zero line replaces the grid line of the zero tick.
            const bool zeroLine = grid->zeroLinePen().style() != Qt::NoPen && range.lower < 0
                && range.upper > 0;
            const double epsilon = range.size() * 1E-6;
            bool zeroDrawn = false;
            for (double tickVal : axis->tickVector())
            {
                if (zeroLine && !zeroDrawn && qAbs(tickVal) < epsilon)
                {
                    emitGridLine(0.0, grid->zeroLinePen());
                    zeroDrawn = true;
                }
                else
                    emitGridLine(tickVal, grid->pen());
            }

            if (grid->subGridVisible())
            {
                for (double subTickVal : axis->subTickVector())
                    emitGridLine(subTickVal, grid->subGridPen());
            }
        }

        int groupVertexCount = mStagingVertices.size() / kFloatsPerVertex - groupVertexStart;
        if (groupVertexCount == 0)
            continue;

        int sx = int(ar->left() * dpr);
        int sy = int(ar->top() * dpr);
        int sw = int(ar->width() * dpr);
        int sh = int(ar->height() * dpr);
        sy = outputHeight - sy - sh;

        auto* ubo = mRhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, kUniformBufferSize);
        if (!ubo->create())
        {
            qDebug() << Q_FUNC_INFO << "Failed to create grid UBO";
            delete ubo;
            continue;
        }

        auto* srb = qcp::rhi::createSrb(mRhi, ubo, 0, QRhiShaderResourceBinding::VertexStage,
                                        "Failed to create grid SRB");
        if (!srb)
        {
            // Without its own ranges the group would be drawn with the layout's, another axis
            // rect's grid over this one's lines.
            delete ubo;
            continue;
        }

        DrawGroup group;
        group.axisRect = ar;
        group.vertexOffset = groupVertexStart;
        group.vertexCount = groupVertexCount;
        group.scissorRect = QRect(sx, sy, sw, sh);
        group.uniformBuffer = ubo;
        group.srb = srb;
        group.isGridLines = true;
        mDrawGroups.append(group);

        // --- Tick marks (second pass, per axis rect) ---
        int tickGroupVertexStart = mStagingVertices.size() / kFloatsPerVertex;

        for (auto* axis : axes)
            appendTickVertices(axis, ar, mStagingVertices);

        int tickGroupVertexCount = mStagingVertices.size() / kFloatsPerVertex - tickGroupVertexStart;
        if (tickGroupVertexCount > 0)
        {
            auto* tickUbo = mRhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, kUniformBufferSize);
            if (!tickUbo->create())
            {
                qDebug() << Q_FUNC_INFO << "Failed to create grid tick UBO";
                delete tickUbo;
                continue;
            }

            auto* tickSrb = qcp::rhi::createSrb(mRhi, tickUbo, 0,
                                                QRhiShaderResourceBinding::VertexStage,
                                                "Failed to create grid tick SRB");
            if (!tickSrb)
            {
                delete tickUbo;
                continue;
            }

            DrawGroup tickGroup;
            tickGroup.axisRect     = ar;
            tickGroup.vertexOffset = tickGroupVertexStart;
            tickGroup.vertexCount  = tickGroupVertexCount;
            tickGroup.scissorRect  = QRect();
            tickGroup.uniformBuffer = tickUbo;
            tickGroup.srb          = tickSrb;
            tickGroup.isGridLines  = false;
            mDrawGroups.append(tickGroup);
        }
    }

    mLastAxisRectBounds.clear();
    for (const auto& group : mDrawGroups)
        mLastAxisRectBounds[group.axisRect] = QRect(group.axisRect->left(), group.axisRect->top(),
                                                     group.axisRect->width(), group.axisRect->height());
}

void QCPGridRhiLayer::uploadResources(QRhiResourceUpdateBatch* updates,
                                       const QSize& outputSize, float dpr,
                                       bool isYUpInNDC)
{
    PROFILE_HERE_N("QCPGridRhiLayer::uploadResources");

    if (!mGeometryDirty)
    {
        for (auto* axis : mAxes)
        {
            auto it = mCachedTicks.constFind(axis);
            if (it == mCachedTicks.constEnd())
            {
                mGeometryDirty = true;
                break;
            }
            const auto& cached = it.value();
            QCPGrid* grid = axis->gridIfExists();
            if (cached.hasGrid != (grid != nullptr)
                || (grid
                    && (cached.subGridVisible != grid->subGridVisible()
                        || cached.gridColor != grid->pen().color().rgba()
                        || cached.subGridColor != grid->subGridPen().color().rgba()
                        || cached.zeroLineColor != grid->zeroLinePen().color().rgba()
                        || cached.gridPenWidth != float(grid->pen().widthF())
                        || cached.subGridPenWidth != float(grid->subGridPen().widthF())
                        || cached.zeroLinePenWidth != float(grid->zeroLinePen().widthF())
                        || cached.zeroLinePenStyle != grid->zeroLinePen().style()))
                || cached.majorTicks != axis->tickVector()
                || cached.subTicks != axis->subTickVector()
                || cached.tickColor != axis->tickPen().color().rgba()
                || cached.subTickColor != axis->subTickPen().color().rgba()
                || cached.tickPenWidth != float(axis->tickPen().widthF())
                || cached.subTickPenWidth != float(axis->subTickPen().widthF())
                || cached.tickLengthOut != float(axis->tickLengthOut())
                || cached.tickLengthIn != float(axis->tickLengthIn())
                || cached.subTickLengthOut != float(axis->subTickLengthOut())
                || cached.subTickLengthIn != float(axis->subTickLengthIn())
                || cached.subTicksVisible != axis->subTicks()
                || cached.axisVisible != axis->visible()
                || cached.ticksVisible != axis->ticks()
                || !(cached.scale == axis->scale())
                || cached.rangeReversed != axis->rangeReversed())
            {
                mGeometryDirty = true;
                break;
            }
        }
    }

    if (!mGeometryDirty)
    {
        for (const auto& group : mDrawGroups)
        {
            QRect current(group.axisRect->left(), group.axisRect->top(),
                          group.axisRect->width(), group.axisRect->height());
            if (mLastAxisRectBounds.value(group.axisRect) != current)
            {
                mGeometryDirty = true;
                break;
            }
        }
    }

    // Tick marks are baked to pixels, so a pan that keeps the same tick set (no
    // rebuild triggered above) would otherwise leave them at stale positions.
    // Detect it separately and re-bake their pixels in place: rebuilding geometry
    // here would recreate every group's UBO/SRB, which the pan fast path avoids.
    bool tickPixelsStale = false;
    if (!mGeometryDirty)
    {
        for (auto* axis : mAxes)
        {
            const auto& cached = mCachedTicks.value(axis);
            if (cached.lastRange != axis->range())
            {
                tickPixelsStale = true;
                break;
            }
        }
    }

    if (!mGeometryDirty && tickPixelsStale)
    {
        for (auto& group : mDrawGroups)
        {
            if (group.isGridLines)
                continue;

            QVector<float> scratch;
            for (auto* axis : orderedAxesForRect(group.axisRect))
                appendTickVertices(axis, group.axisRect, scratch);

            if (scratch.size() != group.vertexCount * kFloatsPerVertex)
            {
                // Regenerated tick vertex count no longer matches the existing
                // group: fall back to a full rebuild this frame instead of
                // writing a mismatched slice into the vertex buffer.
                mGeometryDirty = true;
                break;
            }

            const int floatOffset = group.vertexOffset * kFloatsPerVertex;
            std::memcpy(mStagingVertices.data() + floatOffset, scratch.constData(),
                        scratch.size() * sizeof(float));
            updates->updateDynamicBuffer(mVertexBuffer,
                                          floatOffset * int(sizeof(float)),
                                          scratch.size() * int(sizeof(float)),
                                          mStagingVertices.constData() + floatOffset);
        }

        if (!mGeometryDirty)
        {
            for (auto* axis : mAxes)
                mCachedTicks[axis].lastRange = axis->range();
        }
    }

    if (mGeometryDirty)
    {
        rebuildGeometry(dpr, outputSize.height());
        mGeometryDirty = false;

        mCachedTicks.clear();
        for (auto* axis : mAxes)
        {
            CachedAxisTicks cached;
            cached.majorTicks = axis->tickVector();
            cached.subTicks = axis->subTickVector();
            if (QCPGrid* grid = axis->gridIfExists())
            {
                cached.hasGrid = true;
                cached.subGridVisible = grid->subGridVisible();
                cached.gridColor = grid->pen().color().rgba();
                cached.subGridColor = grid->subGridPen().color().rgba();
                cached.zeroLineColor = grid->zeroLinePen().color().rgba();
                cached.gridPenWidth = float(grid->pen().widthF());
                cached.subGridPenWidth = float(grid->subGridPen().widthF());
                cached.zeroLinePenWidth = float(grid->zeroLinePen().widthF());
                cached.zeroLinePenStyle = grid->zeroLinePen().style();
            }
            cached.tickColor = axis->tickPen().color().rgba();
            cached.subTickColor = axis->subTickPen().color().rgba();
            cached.tickPenWidth = float(axis->tickPen().widthF());
            cached.subTickPenWidth = float(axis->subTickPen().widthF());
            cached.tickLengthOut = float(axis->tickLengthOut());
            cached.tickLengthIn = float(axis->tickLengthIn());
            cached.subTickLengthOut = float(axis->subTickLengthOut());
            cached.subTickLengthIn = float(axis->subTickLengthIn());
            cached.subTicksVisible = axis->subTicks();
            cached.axisVisible = axis->visible();
            cached.ticksVisible = axis->ticks();
            cached.scale = axis->scale();
            cached.rangeReversed = axis->rangeReversed();
            cached.lastRange = axis->range();
            cached.originValue = axisOrigin(axis);
            mCachedTicks[axis] = cached;
        }

        if (!mStagingVertices.isEmpty())
        {
            int requiredSize = mStagingVertices.size() * sizeof(float);
            if (!mVertexBuffer || mVertexBufferSize < requiredSize)
            {
                delete mVertexBuffer;
                mVertexBuffer = mRhi->newBuffer(QRhiBuffer::Dynamic,
                                                 QRhiBuffer::VertexBuffer,
                                                 requiredSize);
                mVertexBuffer->create();
                mVertexBufferSize = requiredSize;
            }
            updates->updateDynamicBuffer(mVertexBuffer, 0, requiredSize,
                                          mStagingVertices.constData());
        }
    }

    for (auto& group : mDrawGroups)
    {
        QCPAxisRect* ar = group.axisRect;

        QCPAxis* hAxis = ar->axis(QCPAxis::atBottom);
        if (!hAxis) hAxis = ar->axis(QCPAxis::atTop);
        QCPAxis* vAxis = ar->axis(QCPAxis::atLeft);
        if (!vAxis) vAxis = ar->axis(QCPAxis::atRight);
        if (!hAxis || !vAxis)
            continue;

        float keyOffset, keyLength;
        if (!hAxis->rangeReversed())
        {
            keyOffset = float(ar->left());
            keyLength = float(ar->width());
        }
        else
        {
            keyOffset = float(ar->right());
            keyLength = float(-ar->width());
        }

        float valOffset, valLength;
        if (!vAxis->rangeReversed())
        {
            valOffset = float(ar->bottom());
            valLength = float(-ar->height());
        }
        else
        {
            valOffset = float(ar->top());
            valLength = float(ar->height());
        }

        // Same origin the grid-line vertices for this axis were baked against
        // (cached at the last full rebuild) -- must match, not drift, or the
        // shader's (coord - lower) would mix values relative to two different
        // origins. See axisOrigin(). constFind() avoids copying the whole
        // (QVector-bearing) CachedAxisTicks just to read one double.
        auto cachedOrigin = [this](QCPAxis* axis) {
            auto it = mCachedTicks.constFind(axis);
            return it == mCachedTicks.constEnd() ? 0.0 : it.value().originValue;
        };
        const double hOrigin = cachedOrigin(hAxis);
        const double vOrigin = cachedOrigin(vAxis);

        // The shader maps this coordinate's range to the axis pixel span, on all three scales.
        const QCPScale& hScale = hAxis->scale();
        const QCPScale& vScale = vAxis->scale();
        UboParams params = {
            float(outputSize.width()),
            float(outputSize.height()),
            isYUpInNDC ? -1.0f : 1.0f,
            dpr,
            float(gridCoordinate(hScale, hAxis->range().lower) - gridCoordinate(hScale, hOrigin)),
            float(gridCoordinate(hScale, hAxis->range().upper) - gridCoordinate(hScale, hOrigin)),
            keyOffset,
            keyLength,
            hScale.isLog() ? 1.0f : 0.0f,
            float(gridCoordinate(vScale, vAxis->range().lower) - gridCoordinate(vScale, vOrigin)),
            float(gridCoordinate(vScale, vAxis->range().upper) - gridCoordinate(vScale, vOrigin)),
            valOffset,
            valLength,
            vScale.isLog() ? 1.0f : 0.0f,
            0.0f, 0.0f
        };
        static_assert(sizeof(params) == kUniformBufferSize);
        mLastUboParams[ar] = params;
        updates->updateDynamicBuffer(group.uniformBuffer, 0, sizeof(params), &params);
    }
}

void QCPGridRhiLayer::renderGroups(QRhiCommandBuffer* cb, const QSize& outputSize, bool gridLines)
{
    if (!mPipeline || !mVertexBuffer || mDrawGroups.isEmpty())
        return;

    cb->setGraphicsPipeline(mPipeline);
    cb->setViewport({0, 0, float(outputSize.width()), float(outputSize.height())});

    const QRhiCommandBuffer::VertexInput vbufBinding(mVertexBuffer, 0);
    for (const auto& group : mDrawGroups)
    {
        if (group.isGridLines != gridLines || !group.srb)
            continue;
        // setShaderResources must precede setVertexInput — on Metal, QRhi offsets
        // vertex buffer indices by the number of SRB buffer bindings.
        cb->setShaderResources(group.srb);
        cb->setVertexInput(0, 1, &vbufBinding);
        if (!group.scissorRect.isNull())
            cb->setScissor({group.scissorRect.x(), group.scissorRect.y(),
                            group.scissorRect.width(), group.scissorRect.height()});
        else
            cb->setScissor({0, 0, outputSize.width(), outputSize.height()});
        cb->draw(group.vertexCount, 1, group.vertexOffset, 0);
    }
}

void QCPGridRhiLayer::renderGridLines(QRhiCommandBuffer* cb, const QSize& outputSize)
{
    PROFILE_HERE_N("QCPGridRhiLayer::renderGridLines");
    renderGroups(cb, outputSize, true);
}

void QCPGridRhiLayer::renderTickMarks(QRhiCommandBuffer* cb, const QSize& outputSize)
{
    PROFILE_HERE_N("QCPGridRhiLayer::renderTickMarks");
    renderGroups(cb, outputSize, false);
}
