#include "command-replay-rhi.h"

#include "../plottables/plottable-draw-utils.h"
#include "../misuse.h"
#include "Profiling.hpp"
#include "line-extruder.h"
#include "plottable-rhi-layer.h"
#include "raster-fallback.h"
#include "rhi-utils.h"
#include "scatter-rhi-layer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include <QDebug>

namespace
{

// Per-replay buffers: a frame allocates nothing once they have grown.
std::vector<QPointF>& pixelScratch()
{
    static thread_local std::vector<QPointF> points;
    return points;
}

std::vector<float>& strokeScratch()
{
    static thread_local std::vector<float> verts;
    return verts;
}

std::vector<float>& fillScratch()
{
    static thread_local std::vector<float> verts;
    return verts;
}

std::vector<float>& markerScratch()
{
    static thread_local std::vector<float> points;
    return points;
}

std::vector<float>& markerColourScratch()
{
    static thread_local std::vector<float> rgba;
    return rgba;
}

std::vector<float>& markerXyzScratch()
{
    static thread_local std::vector<float> xyz;
    return xyz;
}

// Every fill the replay tessellates: the two builders below are the only places that make one.
quint64& fillBuilds()
{
    static quint64 count = 0;
    return count;
}

//! Whether the kept geometry of \a list may be re-emitted on a translated frame.
//!
//! Every command the GPU keeps must move the same way: all data (one delta shifts them all), or all
//! pixels in a recording that never read the transform. A ratio, an anchor, or a rect with one data
//! and one pixel corner is neither, so the whole recording is rebuilt from its commands instead of
//! being shifted: resolved against this frame's transform it is right, shifted it is not.
bool mayReuseGeometry(const QCPDrawList& list)
{
    bool allMove = true;
    bool allStay = true;
    bool kept = false;
    for (const qcp::QCPDrawCommand& command : list.commands)
    {
        const qcp::CommandKind kind = qcp::commandKind(command);
        if (kind.painterOnly)
            continue;
        kept = true;
        allMove = allMove && kind.dataOnly;
        allStay = allStay && kind.staticOnly;
    }
    return !kept || allMove || (allStay && !list.transformDependent);
}

//! Draws a stroke's triangles on the layer, and keeps them when the replay may re-emit them.
void addStroke(QCPPlottableRhiLayer& layer, const std::vector<float>& verts, const QPen& pen, float width,
               const QRect& clip, double dpr, float alpha, bool movesWithData, QCPRecordingCache* cache)
{
    const QPointF none;
    if (!qcp::addGpuStroke(layer, verts, pen, width, clip, dpr, none, alpha))
        return; // no dashed pipeline: nothing was drawn, so nothing is kept
    if (!cache)
        return;
    if (qcp::isDashed(pen))
    {
        const qcp::DashPattern pattern = qcp::dashPatternOf(pen, width);
        cache->keepDashed(
            verts, std::span<const float>(pattern.lengths.data(), std::size_t(pattern.count)),
            pattern.offset, movesWithData);
    }
    else
        cache->keepSolid(verts, 0, movesWithData);
}

//! Strokes \a points on the layer. \a colours, when it has one entry per point, paints each segment in
//! its first vertex's colour.
void addPolyline(QCPPlottableRhiLayer& layer, std::span<const QPointF> points, const QPen& pen,
                 const QRect& clip, double dpr, float alpha, bool movesWithData,
                 QCPRecordingCache* cache, bool closed = false, std::span<const QRgb> colours = { })
{
    if (!qcp::canStrokeOnGpu(pen) || points.size() < 2)
        return;
    const float width = qcp::extrusionPenWidth(pen, dpr);
    std::vector<float>& verts = strokeScratch();
    if (colours.empty())
        qcp::extrudeStroke(points, pen, width, verts, closed);
    else
        qcp::extrudeColoredStroke(points, qcp::colorSpans(points, colours), pen, width, verts);
    addStroke(layer, verts, pen, width, clip, dpr, alpha, movesWithData, cache);
}

// One vertex of a triangle list: its pixels, then its colour.
void appendVertex(std::vector<float>& out, const QPointF& p, const std::array<float, 4>& rgba)
{
    out.push_back(static_cast<float>(p.x()));
    out.push_back(static_cast<float>(p.y()));
    out.insert(out.end(), rgba.begin(), rgba.end());
}

void addTriangles(QCPPlottableRhiLayer& layer, std::span<const QPointF> corners, std::span<const QRgb> colours,
                  const QRect& clip, double dpr, float alpha, QCPRecordingCache* cache)
{
    ++fillBuilds();
    std::vector<float>& verts = fillScratch();
    verts.clear();
    verts.reserve(corners.size() * 6);
    for (std::size_t i = 0; i < colours.size(); ++i)
    {
        if (qAlpha(colours[i]) == 0 || !std::isfinite(qcp::turnOf(corners.subspan(3 * i, 3))))
            continue;
        const std::array<float, 4> rgba = qcp::rhi::premultipliedColor(QColor::fromRgba(colours[i]));
        for (const QPointF& corner : corners.subspan(3 * i, 3))
            appendVertex(verts, corner, rgba);
    }
    if (verts.empty())
        return;
    layer.addPlottable(verts, { }, clip, dpr, 0, 0, alpha);
    if (cache)
        cache->keepSolid(verts, int(verts.size()) / 6, true);
}

// Triangle strip between two pixel-space curves of the same length.
void addRibbonFill(QCPPlottableRhiLayer& layer, std::span<const QPointF> upper,
                   std::span<const QPointF> lower, const QColor& color, const QRect& clip,
                   double dpr, float alpha, bool movesWithData, QCPRecordingCache* cache)
{
    const std::size_t count = std::min(upper.size(), lower.size());
    if (count < 2 || color.alpha() == 0)
        return;
    ++fillBuilds();
    const std::array<float, 4> rgba = qcp::rhi::premultipliedColor(color);
    std::vector<float>& verts = fillScratch();
    verts.clear();
    verts.reserve((count - 1) * 36);
    const auto triangle = [&](const QPointF& a, const QPointF& b, const QPointF& c)
    {
        appendVertex(verts, a, rgba);
        appendVertex(verts, b, rgba);
        appendVertex(verts, c, rgba);
    };
    for (std::size_t i = 0; i + 1 < count; ++i)
    {
        // Paired rows share their key, so the gaps between the edges are parallel: they cross
        // where the gap changes sign, and the quad is then two triangles meeting there.
        const QPointF gap = upper[i] - lower[i];
        const QPointF nextGap = upper[i + 1] - lower[i + 1];
        if (QPointF::dotProduct(gap, nextGap) < 0)
        {
            const double length = std::hypot(gap.x(), gap.y());
            const double t = length / (length + std::hypot(nextGap.x(), nextGap.y()));
            const QPointF crossing = upper[i] + t * (upper[i + 1] - upper[i]);
            triangle(upper[i], crossing, lower[i]);
            triangle(crossing, upper[i + 1], lower[i + 1]);
            continue;
        }
        triangle(upper[i], upper[i + 1], lower[i + 1]);
        triangle(upper[i], lower[i + 1], lower[i]);
    }
    layer.addPlottable(verts, { }, clip, dpr, 0, 0, alpha);
    if (cache)
        cache->keepSolid(verts, int(verts.size()) / 6, movesWithData);
}

// A triangle fan from \a centre over the (open) \a ring: correct for any convex outline, which is
// what a rect and an ellipse are, and cheaper than clipping a baseline tessellator to its shape.
void fanFill(QCPPlottableRhiLayer& layer, const QPointF& centre, std::span<const QPointF> ring,
             const QColor& color, const QRect& clip, double dpr, float alpha, bool movesWithData,
             QCPRecordingCache* cache)
{
    const std::vector<float> verts = qcpFanFillVertices(centre, ring, color);
    if (verts.empty())
        return;
    ++fillBuilds();
    layer.addPlottable(verts, { }, clip, dpr, 0, 0, alpha);
    if (cache)
        cache->keepSolid(verts, int(verts.size()) / 6, movesWithData);
}

// A fill or stroke the GPU cannot express (a texture, a gradient, a hatch, a free-form outline) is
// painted into an image and drawn as a quad at the command's place in the layer. The layer's image
// slots are the cap; a recording that needs more of them than are left is painted whole by the
// painter pass, so one object never splits between stacking levels (see rasterOverflows()).
void addRasterCommand(const QCPDrawList& list, QCPPlottableRhiLayer& layer,
                      const qcp::QCPDrawCommand& command, const QCPDrawFrame& frame,
                      qcp::QCPRasterFallback& fallback, const QRect& clip, double dpr,
                      const QSize& viewport, quint64 generation, QCPRecordingCache* cache,
                      bool needed, bool withStroke, float alpha)
{
    if (!needed)
        return;
    const quint64 listId = list.id;
    const quint64 index = qcpCommandIndex(list, command);
    const qcp::CommandKind kind = qcp::commandKind(command);
    const bool movesWithData = kind.dataOnly;
    // A data command moves with the data and a pixel command stays put, so a pan may draw the kept
    // image shifted (or not); anything else has to be rasterised again for its new transform.
    const qcp::PanBehaviour behaviour = movesWithData ? qcp::PanBehaviour::Moves
        : kind.staticOnly                             ? qcp::PanBehaviour::Stays
                                                      : qcp::PanBehaviour::Exact;
    if (!layer.canAddImage())
    {
        fallback.painterHandles(listId, index);
        if (layer.warnRasterCapOnce())
            qWarning() << "NeoQCP: more than" << QCPPlottableRhiLayer::kMaxImages
                       << "rasterised styles in one layer, the objects past the cap are painted"
                          " by QPainter, under this layer's GPU content";
        return;
    }
    QRectF bounds = qcp::fallbackPixelBounds(command, frame, dpr, withStroke);
    const QRectF extent = bounds;
    bounds = bounds.intersected(QRectF(QPointF(0, 0), QSizeF(viewport) / dpr));
    if (!clip.isEmpty())
        bounds = bounds.intersected(QRectF(clip));
    if (bounds.width() < 1.0 || bounds.height() < 1.0)
    {
        fallback.painterHandles(listId, index);
        return;
    }
    QPointF shift;
    const QImage& image
        = fallback.image(listId, index, command, frame, bounds, dpr, generation, behaviour,
                         withStroke, &shift);
    const QRectF device(bounds.left() * dpr, bounds.top() * dpr, image.width(), image.height());
    if (!layer.addImage(image, device, clip, dpr, static_cast<float>(shift.x()),
                        static_cast<float>(shift.y()), alpha))
    {
        fallback.painterHandles(listId, index);
        return;
    }
    if (cache)
        cache->keepRaster(int(index), bounds, movesWithData, bounds != extent);
}

//! A recorded image with two data corners is the picture itself on the GPU: a textured quad whose
//! corners the vertex shader puts where the data is, so a pan rewrites a uniform and uploads no
//! texel. It has a budget of its own (kMaxCommandImages): a colour map's picture is content, not a
//! fallback, so it must not be squeezed out by the four rasterised fills a layer tolerates.
void addCommandImage(const QCPDrawList& list, QCPPlottableRhiLayer& layer,
                     const qcp::QCPDrawCommand& variant, const QCPDrawFrame& frame,
                     qcp::QCPRasterFallback& fallback, const QRect& clip, double dpr,
                     QCPRecordingCache* cache, float alpha)
{
    const auto& command = std::get<qcp::ImageCmd>(variant);
    const quint64 listId = list.id;
    const quint64 index = qcpCommandIndex(list, variant);
    const QImage& image = command.pixels->image;
    if (!layer.canAddCommandImage(image.size()))
    {
        fallback.painterHandles(listId, index);
        if (layer.commandImageCount() >= QCPPlottableRhiLayer::kMaxCommandImages
            && layer.warnCommandImageCapOnce())
            qWarning() << "NeoQCP: more than" << QCPPlottableRhiLayer::kMaxCommandImages
                       << "images in one layer, the ones past the cap are painted by QPainter,"
                          " under this layer's GPU content";
        return;
    }
    // One submission each, whatever the view: an image that is off it now must still be in the kept
    // runs, or a pan that brings it back would not find it (the scissor clips it meanwhile).
    const QPointF a = qcpResolvePosition(frame, command.a);
    const QPointF b = qcpResolvePosition(frame, command.b);
    if (!layer.addCommandImage(image, a * dpr, b * dpr, command.pixels->source,
                               command.pixels->smooth, clip, dpr, 0, 0, alpha))
    {
        fallback.painterHandles(listId, index);
        return;
    }
    if (cache)
        cache->keepCommandImage(int(index), QRectF(a, b), true);
}

//! True when this recording needs more images than the layer has left: the whole of it then goes to
//! the painter pass, because a split at the cap would put half of one object over the layer's GPU
//! content and half under it.
bool rasterOverflows(const QCPDrawList& list, const QCPPlottableRhiLayer& layer)
{
    // The recording counted its rasterised commands once (they depend on nothing but the pen and
    // the brush); a layer without a dashed pipeline adds the dashes it cannot stroke.
    int needed = list.rasterCommands;
    if (!layer.dashedAvailable())
        needed += int(std::count_if(
            list.commands.begin(), list.commands.end(), [](const qcp::QCPDrawCommand& command)
            {
                const qcp::RasterNeeds needs = qcp::rasterNeedsOf(command);
                return needs.dashed && !needs.stroke;
            }));
    if (needed == 0)
        return false;
    if (!layer.canAddImage())
        return true;
    return needed > QCPPlottableRhiLayer::kMaxImages - layer.rasterImageCount();
}

//! True when \a kept holds more images than the layer has slots left: the recording no longer fits,
//! exactly as one that does not fit when it is built (see rasterOverflows()).
bool keptRasterOverflows(const QCPRecordingCache& kept, const QCPPlottableRhiLayer& layer)
{
    const int images = kept.rasterRunCount();
    if (images == 0)
        return false;
    return images > QCPPlottableRhiLayer::kMaxImages - layer.rasterImageCount();
}

//! The whole of \a list goes to the painter pass, under the layer's GPU content: a recording that
//! needs more images than the layer has left is never split at the cap.
void paintWholeRecording(const QCPDrawList& list, QCPPlottableRhiLayer& layer,
                         qcp::QCPRasterFallback& fallback, QCPRecordingCache* geometry)
{
    fallback.paintWholeRecordingWithPainter(list.id);
    if (geometry)
        geometry->invalidate(); // nothing of this recording goes to the GPU this frame
    if (layer.warnRasterCapOnce())
        qWarning() << "NeoQCP: more than" << QCPPlottableRhiLayer::kMaxImages
                   << "rasterised styles are needed for one recording, it is painted by"
                      " QPainter, under this layer's GPU content";
}

// One markers command on the scatter layer. Its own layer is rebuilt every frame, so the points are
// mapped again from the resolve cache even when the plottable geometry is re-emitted.
void addMarker(QCPScatterRhiLayer& scatter, const qcp::MarkersCmd& markers, QCPResolveCache& cache,
               const QCPDrawFrame& frame, quint64 generation, const QRect& clip, double dpr,
               float alpha)
{
    const std::span<const QPointF> resolved
        = cache.pixels(markers.points, generation, frame.transform);
    if (!markers.colours)
    {
        // addScatter takes xyz triples; the coloured entry point takes the pairs and pads them.
        std::vector<float>& xyz = markerXyzScratch();
        xyz.resize(resolved.size() * 3);
        for (std::size_t i = 0; i < resolved.size(); ++i)
        {
            xyz[3 * i] = static_cast<float>(resolved[i].x());
            xyz[3 * i + 1] = static_cast<float>(resolved[i].y());
            xyz[3 * i + 2] = 0.0f;
        }
        scatter.addScatter(xyz, *markers.style, clip, dpr, 0, 0, { }, alpha);
        return;
    }
    std::vector<float>& xy = markerScratch();
    xy.resize(resolved.size() * 2);
    for (std::size_t i = 0; i < resolved.size(); ++i)
    {
        xy[2 * i] = static_cast<float>(resolved[i].x());
        xy[2 * i + 1] = static_cast<float>(resolved[i].y());
    }
    // One colour per marker: the scatter pipeline takes them premultiplied, a float per channel.
    std::vector<float>& rgba = markerColourScratch();
    rgba.resize(resolved.size() * 4);
    for (std::size_t i = 0; i < resolved.size(); ++i)
    {
        const std::array<float, 4> colour
            = qcp::rhi::premultipliedColor(QColor::fromRgba((*markers.colours)[i]));
        std::copy(colour.begin(), colour.end(), rgba.begin() + std::ptrdiff_t(4 * i));
    }
    scatter.addScatterColored(xy, rgba, *markers.style, clip, dpr, 0, 0, alpha);
}

void addMarkers(const QCPDrawList& list, QCPScatterRhiLayer& scatter, QCPResolveCache& cache,
                const QCPDrawFrame& frame, quint64 generation, const QRect& clip, double dpr,
                float alpha)
{
    for (const qcp::QCPDrawCommand& command : list.commands)
        if (const auto* markers = std::get_if<qcp::MarkersCmd>(&command))
            addMarker(scatter, *markers, cache, frame, generation, clip, dpr, alpha);
}

//! Hands a kept recording back to the layer: one submission per run, in the recording's order,
//! shifted by the pan delta when the run moves with the data, and by nothing otherwise. A
//! rasterised command is re-submitted from the raster cache, its texture untouched.
void replayKept(const QCPDrawList& list, const QCPRecordingCache& kept, QCPPlottableRhiLayer& layer,
                qcp::QCPRasterFallback& fallback, const QCPDrawFrame& frame, quint64 generation,
                const QRect& clip, double dpr, const QPointF& delta, float alpha)
{
    const std::span<const float> solid = kept.solidVertices();
    const std::span<const float> dashed = kept.dashedVertices();
    for (const QCPRecordingCache::Run& run : kept.runs())
    {
        const QPointF offset = run.movesWithData ? delta : QPointF();
        const auto offsetX = static_cast<float>(offset.x());
        const auto offsetY = static_cast<float>(offset.y());
        switch (run.kind)
        {
            case QCPRecordingCache::RunKind::Solid:
            {
                const std::span<const float> vertices
                    = solid.subspan(std::size_t(run.first) * 6, std::size_t(run.vertexCount) * 6);
                const auto fill = std::size_t(run.fillVertexCount) * 6;
                layer.addPlottable(vertices.first(fill), vertices.subspan(fill), clip, dpr, offsetX,
                                   offsetY, alpha);
                break;
            }
            case QCPRecordingCache::RunKind::Dashed:
            {
                const std::span<const float> vertices
                    = dashed.subspan(std::size_t(run.first) * 7, std::size_t(run.vertexCount) * 7);
                layer.addDashedPlottable(
                    vertices, std::span<const float>(run.pattern, std::size_t(run.patternCount)),
                    run.dashOffset, clip, dpr, offsetX, offsetY, alpha);
                break;
            }
            case QCPRecordingCache::RunKind::Raster:
            {
                const qcp::QCPDrawCommand& command = list.commands[std::size_t(run.index)];
                const qcp::PanBehaviour behaviour
                    = run.movesWithData ? qcp::PanBehaviour::Moves : qcp::PanBehaviour::Stays;
                const QImage& image = fallback.image(
                    list.id, quint64(run.index), command, frame, run.bounds, dpr, generation,
                    behaviour, qcp::strokeGoesToRaster(command, layer.dashedAvailable()));
                const QRectF device(run.bounds.left() * dpr, run.bounds.top() * dpr, image.width(),
                                    image.height());
                QCP_CHECK(layer.addImage(image, device, clip, dpr, offsetX, offsetY, alpha),
                          "the recording's image cannot join the layer");
                break;
            }
            case QCPRecordingCache::RunKind::Image:
            {
                const auto& command
                    = std::get<qcp::ImageCmd>(list.commands[std::size_t(run.index)]);
                // The corners keep their sign: a reversed axis mirrors the quad.
                const QPointF a(run.bounds.left() * dpr, run.bounds.top() * dpr);
                const QPointF b(run.bounds.right() * dpr, run.bounds.bottom() * dpr);
                if (!layer.addCommandImage(command.pixels->image, a, b, command.pixels->source,
                                           command.pixels->smooth, clip, dpr, offsetX, offsetY,
                                           alpha))
                    fallback.painterHandles(list.id, quint64(run.index));
                break;
            }
        }
    }
}

} // namespace

void QCPResolveCache::beginReplay()
{
    // A recording that is gone or no longer drawn is dropped, not kept for the next replay.
    qcp::sweepUnused(mEntries, [](const Entry& entry) { return entry.recording.expired(); });
}

std::span<const QPointF>
QCPResolveCache::pixels(const std::shared_ptr<const std::vector<QPointF>>& recording,
                        quint64 generation, const QCPTransform& transform)
{
    const std::span<const QPointF> data(*recording);
    const auto remap = [&](Entry& entry)
    {
        entry.pixels.resize(data.size());
        transform.map(data, std::span<QPointF>(entry.pixels));
        entry.generation = generation;
        entry.transform = transform;
        ++mRemaps;
    };

    for (Entry& entry : mEntries)
    {
        if (entry.recording.lock() != recording)
            continue;
        entry.used = true;
        if (entry.generation != generation || !(entry.transform == transform))
            remap(entry);
        return std::span<const QPointF>(entry.pixels);
    }

    Entry& entry = mEntries.emplace_back();
    entry.recording = recording;
    entry.used = true;
    remap(entry);
    return std::span<const QPointF>(entry.pixels);
}

void QCPResolveCache::stroke(const std::shared_ptr<const std::vector<QPointF>>& recording,
                             std::span<const QPointF> pixels, const QCPTransform& transform,
                             const QPen& pen, float width, std::vector<float>& out)
{
    const auto entry = std::ranges::find_if(
        mEntries, [&](const Entry& e) { return e.recording.lock() == recording; });
    std::optional<Stroke>* const kept = entry == mEntries.end() ? nullptr : &entry->stroke;
    QPointF moved;
    const bool again = kept && *kept && (*kept)->width == width && (*kept)->pen == pen
        && transform.isTranslationOf((*kept)->transform, &moved)
        && moved.manhattanLength() < 65536; // further than that, a float has no exact pixels left
    // As bytes: a NaN parts the line, and equals nothing.
    const auto isUnchanged = [&](const std::vector<QPointF>& points)
    {
        return points.size() == recording->size()
            && std::memcmp(points.data(), recording->data(), points.size() * sizeof(QPointF)) == 0;
    };
    if (again && isUnchanged((*kept)->points))
    {
        out = (*kept)->vertices;
        const std::size_t stride = qcp::isDashed(pen) ? 7 : 6;
        for (std::size_t i = 0; i + 1 < out.size(); i += stride)
        {
            out[i] += static_cast<float>(moved.x());
            out[i + 1] += static_cast<float>(moved.y());
        }
        return;
    }
    qcp::extrudeStroke(pixels, pen, width, out, false);
    ++mExtrusions;
    if (!kept)
        return;
    *kept = Stroke { pen, width, transform, { }, { } };
    if (again)
    {
        (*kept)->points = *recording;
        (*kept)->vertices = out;
    }
}

bool QCPRecordingCache::reuse(const QCPDrawList& list, const QCPTransform& transform, double dpr,
                              const QRect& clip, QPointF* delta)
{
    const bool same = mReusable && mValid && !mClippedRaster && list.id == mList
        && qFuzzyCompare(dpr, mDpr) && clip == mClip
        && transform.isTranslationOf(mTransform, delta);
    if (!same)
        mValid = false;
    else
        mLastBuildZoomed = false; // a frame re-emitted the build: the streak, if any, is over
    return same;
}

bool QCPRecordingCache::beginBuild(const QCPDrawList& list, const QCPTransform& transform,
                                   double dpr, const QRect& clip)
{
    mSolid.clear();
    mDashed.clear();
    mRuns.clear();
    mRasterRuns = 0;
    mReusable = mayReuseGeometry(list); // once, at build time: not on every pan frame
    // Keeping is a copy of every vertex. A zoom streak builds on every frame and no frame of it
    // re-emits what the one before kept, so only its first build keeps: one zoom is still re-emitted
    // by the repaints that follow it. simplify: the frame after a streak builds once more before
    // it keeps; telling the last zoom of a streak apart needs the next frame's transform.
    const bool zoom = mBuilt && !transform.isTranslationOf(mTransform);
    const bool keeps = mReusable && !(zoom && mLastBuildZoomed);
    mBuilt = true;
    mLastBuildZoomed = zoom;
    mList = list.id;
    mTransform = transform;
    mDpr = dpr;
    mClip = clip;
    mValid = false;
    mSpoiled = !keeps;
    mClippedRaster = false;
    return keeps;
}

void QCPRecordingCache::keepSolid(std::span<const float> vertices, int fillVertexCount,
                                  bool movesWithData)
{
    if (vertices.empty())
        return;
    const auto first = int(mSolid.size() / 6);
    mSolid.insert(mSolid.end(), vertices.begin(), vertices.end());
    // A run only ends where its pixels would: same transform sensitivity. The fill prefix of the
    // run stays the first submission's, since the layers draw a run as one range.
    if (!mRuns.empty() && mRuns.back().kind == RunKind::Solid
        && mRuns.back().movesWithData == movesWithData
        && mRuns.back().first + mRuns.back().vertexCount == first)
    {
        mRuns.back().vertexCount += int(vertices.size()) / 6;
        return;
    }
    Run run;
    run.kind = RunKind::Solid;
    run.first = first;
    run.vertexCount = int(vertices.size()) / 6;
    run.fillVertexCount = fillVertexCount;
    run.movesWithData = movesWithData;
    mRuns.push_back(run);
}

void QCPRecordingCache::keepDashed(std::span<const float> vertices, std::span<const float> pattern,
                                   float dashOffset, bool movesWithData)
{
    if (vertices.empty() || pattern.empty())
        return;
    const auto first = int(mDashed.size() / 7);
    mDashed.insert(mDashed.end(), vertices.begin(), vertices.end());
    // Same pattern and phase: the dashes continue across the commands, so one run draws them.
    if (!mRuns.empty() && mRuns.back().kind == RunKind::Dashed
        && mRuns.back().movesWithData == movesWithData
        && mRuns.back().first + mRuns.back().vertexCount == first
        && qFuzzyCompare(mRuns.back().dashOffset, dashOffset)
        && mRuns.back().patternCount == int(std::min<std::size_t>(pattern.size(), 8))
        && std::equal(pattern.begin(), pattern.end(), mRuns.back().pattern))
    {
        mRuns.back().vertexCount += int(vertices.size()) / 7;
        return;
    }
    Run run;
    run.kind = RunKind::Dashed;
    run.first = first;
    run.vertexCount = int(vertices.size()) / 7;
    run.movesWithData = movesWithData;
    run.dashOffset = dashOffset;
    run.patternCount = int(std::min<std::size_t>(pattern.size(), 8));
    std::copy_n(pattern.begin(), run.patternCount, run.pattern);
    mRuns.push_back(run);
}

void QCPRecordingCache::keepRaster(int index, const QRectF& bounds, bool movesWithData,
                                   bool clipped)
{
    Run run;
    run.kind = RunKind::Raster;
    run.index = index;
    run.bounds = bounds;
    run.movesWithData = movesWithData;
    mRuns.push_back(run);
    ++mRasterRuns;
    mClippedRaster = mClippedRaster || clipped;
}

void QCPRecordingCache::keepCommandImage(int index, const QRectF& bounds, bool movesWithData)
{
    Run run;
    run.kind = RunKind::Image;
    run.index = index;
    run.bounds = bounds;
    run.movesWithData = movesWithData;
    mRuns.push_back(run);
}

void QCPRecordingCache::commit()
{
    mValid = !mSpoiled;
    if (mSpoiled)
    {
        mSolid.clear();
        mDashed.clear();
        mRuns.clear();
    }
    mSpoiled = false;
}

void QCPRecordingCache::invalidate()
{
    mSpoiled = true;
}

void qcpReplayWithRhi(const QCPDrawList& list, QCPPlottableRhiLayer& plottables,
                      QCPScatterRhiLayer& scatter, const QCPDrawFrame& frame,
                      QCPResolveCache& cache, qcp::QCPRasterFallback& fallback, double dpr,
                      const QSize& outputSize, quint64 generation, QCPRecordingCache* geometry,
                      float alpha, int firstCommand, int lastCommand)
{
    PROFILE_HERE_N("qcpReplayWithRhi");
    const QRect clip = frame.clip.isEmpty() ? QRect() : frame.clip.toAlignedRect();
    const int end = lastCommand < 0 ? int(list.commands.size()) : lastCommand;
    // A range is one run of a recording its caller splits in call order: nothing it builds can be
    // kept, and it never claims the recording whole (the caller's painter pass paints the rest).
    const bool partial = firstCommand != 0 || end != int(list.commands.size());

    QPointF delta;
    if (!partial && geometry && geometry->reuse(list, frame.transform, dpr, clip, &delta))
    {
        // The images it holds are still the layer's; when the re-recorded plottables took their
        // room, it is painted whole like a recording that does not fit when it is built.
        if (keptRasterOverflows(*geometry, plottables))
        {
            paintWholeRecording(list, plottables, fallback, geometry);
            return;
        }
        // A pan (or a frame that changed nothing): the recording is already built, it only needs
        // its data-space runs shifted. Markers live in another layer, which is rebuilt anyway.
        replayKept(list, *geometry, plottables, fallback, frame, generation, clip, dpr, delta,
                   alpha);
        addMarkers(list, scatter, cache, frame, generation, clip, dpr, alpha);
        return;
    }

    if (!partial && rasterOverflows(list, plottables))
    {
        // Not one image fits: the painter pass draws this recording whole, under the layer's GPU
        // content, rather than splitting it at the cap.
        paintWholeRecording(list, plottables, fallback, geometry);
        return;
    }

    // A range belongs to a recording whose caller began the replay once for all of its runs.
    if (!partial)
    {
        cache.beginReplay();
        fallback.beginReplay();
    }
    // The cache the build keeps into: none on a frame whose vertices no later frame can re-emit,
    // nor on a range of one.
    const bool canKeep
        = !partial && geometry && geometry->beginBuild(list, frame.transform, dpr, clip);
    QCPRecordingCache* const keep = canKeep ? geometry : nullptr;
    std::vector<QPointF>& pixels = pixelScratch();

    for (int i = firstCommand; i < end; ++i)
    {
        const qcp::QCPDrawCommand& command = list.commands[std::size_t(i)];
        // One visit answers both halves and the dashes, in every branch.
        // The dashed pipeline is built with the layer, so a layer that failed to build it can only
        // rasterise a dashed stroke; the painter copy would land under the layer's GPU content.
        const qcp::RasterNeeds needs = qcp::rasterNeedsOf(command);
        const bool strokeRaster = qcp::strokeGoesToRaster(command, plottables.dashedAvailable());
        const bool dataOnly = qcp::commandKind(command).dataOnly;
        const auto raster = [&]
        {
            addRasterCommand(list, plottables, command, frame, fallback, clip, dpr, outputSize,
                             generation, keep, needs.fill || strokeRaster, strokeRaster, alpha);
        };
        const auto stroke = [&](std::span<const QPointF> points, const QPen& pen,
                                bool closed = false, std::span<const QRgb> colours = { })
        {
            if (!strokeRaster)
                addPolyline(plottables, points, pen, clip, dpr, alpha, dataOnly, keep, closed,
                            colours);
        };
        std::visit(
            [&](const auto& cmd)
            {
                using T = std::decay_t<decltype(cmd)>;
                if constexpr (std::is_same_v<T, qcp::PolylineDataCmd>)
                {
                    const std::span<const QPointF> resolved
                        = cache.pixels(cmd.points, generation, frame.transform);
                    raster();
                    if (cmd.colours)
                        stroke(resolved, cmd.pen, false, *cmd.colours);
                    else if (!strokeRaster && qcp::canStrokeOnGpu(cmd.pen) && resolved.size() > 1)
                    {
                        const float width = qcp::extrusionPenWidth(cmd.pen, dpr);
                        std::vector<float>& verts = strokeScratch();
                        cache.stroke(cmd.points, resolved, frame.transform, cmd.pen, width, verts);
                        addStroke(plottables, verts, cmd.pen, width, clip, dpr, alpha, dataOnly, keep);
                    }
                }
                else if constexpr (std::is_same_v<T, qcp::PolylinePositionsCmd>)
                {
                    qcpResolveInto(cmd.points, frame, pixels);
                    raster();
                    stroke(pixels, cmd.pen);
                }
                else if constexpr (std::is_same_v<T, qcp::PolygonCmd>)
                {
                    // A free-form outline has no fan centre: its fill is a raster image, submitted
                    // before the stroke exactly as the painter draws it.
                    raster();
                    qcpResolveInto(cmd.points, frame, pixels);
                    stroke(qcpRingOf(pixels), cmd.pen, true);
                }
                else if constexpr (std::is_same_v<T, qcp::FillBetweenCmd>)
                {
                    const std::span<const QPointF> upper
                        = cache.pixels(cmd.upper, generation, frame.transform);
                    const std::span<const QPointF> lower
                        = cache.pixels(cmd.lower, generation, frame.transform);
                    // Pairing upper[i] with lower[i] is only a ribbon when the two series line up;
                    // otherwise the fill is an image.
                    if (qcp::gpuCanFill(cmd.brush) && upper.size() == lower.size())
                        addRibbonFill(plottables, upper, lower, cmd.brush.color(), clip, dpr, alpha,
                                      true, keep);
                    else
                        raster();
                }
                else if constexpr (std::is_same_v<T, qcp::TrianglesCmd>)
                {
                    addTriangles(plottables, cache.pixels(cmd.points, generation, frame.transform),
                                 *cmd.colours, clip, dpr, alpha, keep);
                }
                else if constexpr (std::is_same_v<T, qcp::RectCmd>)
                {
                    const QRectF box
                        = QRectF(qcpResolvePosition(frame, cmd.a), qcpResolvePosition(frame, cmd.b))
                              .normalized();
                    // The fill is submitted first: the stroke's inner half must stay visible.
                    if (qcp::gpuCanFill(cmd.brush) && !needs.fill && !strokeRaster)
                    {
                        const std::array<QPointF, 4> corners { box.topLeft(), box.topRight(),
                                                               box.bottomRight(),
                                                               box.bottomLeft() };
                        fanFill(plottables, box.center(), corners, cmd.brush.color(), clip, dpr,
                                alpha, dataOnly, keep);
                    }
                    raster();
                    pixels.assign({ box.topLeft(), box.topRight(), box.bottomRight(),
                                    box.bottomLeft(), box.topLeft() });
                    stroke(pixels, cmd.pen, true);
                }
                else if constexpr (std::is_same_v<T, qcp::EllipseCmd>)
                {
                    const QPointF a = qcpResolvePosition(frame, cmd.a);
                    const QPointF b = qcpResolvePosition(frame, cmd.b);
                    const QRectF box = QRectF(a, b).normalized();
                    const std::vector<QPointF> ring = qcpEllipseRing(box);
                    if (qcp::gpuCanFill(cmd.brush) && !needs.fill && !strokeRaster)
                        fanFill(plottables, box.center(), ring, cmd.brush.color(), clip, dpr, alpha,
                                dataOnly, keep);
                    raster();
                    stroke(qcpRingOf(ring), cmd.pen, true);
                }
                else if constexpr (std::is_same_v<T, qcp::LineCmd>)
                {
                    // Two ends on the stack: a lollipop records ten thousand lines a frame and must
                    // not allocate one vector each.
                    const std::array<QPointF, 2> ends { qcpResolvePosition(frame, cmd.a),
                                                        qcpResolvePosition(frame, cmd.b) };
                    raster();
                    stroke(ends, cmd.pen);
                }
                else if constexpr (std::is_same_v<T, qcp::CircleCmd>)
                {
                    const QPointF centre = qcpResolvePosition(frame, cmd.centre);
                    const QRectF box(centre.x() - cmd.radius, centre.y() - cmd.radius,
                                     2.0 * cmd.radius, 2.0 * cmd.radius);
                    const std::vector<QPointF> ring = qcpEllipseRing(box);
                    if (qcp::gpuCanFill(cmd.brush) && !needs.fill && !strokeRaster)
                        fanFill(plottables, centre, ring, cmd.brush.color(), clip, dpr, alpha,
                                dataOnly, keep);
                    raster();
                    stroke(qcpRingOf(ring), cmd.pen, true);
                }
                else if constexpr (std::is_same_v<T, qcp::RectsCmd>)
                {
                    // One command, many rects: the fan and the closed stroke RectCmd builds, in the
                    // order the bars were recorded. A fill the GPU cannot take is one image for the
                    // whole batch (the painter draws every rect into it), submitted before the
                    // strokes exactly as a single rect submits its own.
                    raster();
                    const bool fillEach = !needs.fill && !strokeRaster;
                    const qcp::BatchBoxes& boxes = *cmd.boxes;
                    // A batch of one colour asks the same question of every rect: answer it once.
                    const bool uniform = boxes.fills.empty();
                    const bool canFill = uniform ? qcp::gpuCanFill(cmd.brush) : true;
                    const std::size_t count = std::min(boxes.aKey.size(), boxes.bKey.size());
                    for (std::size_t i = 0; i < count; ++i)
                    {
                        const QPointF a
                            = qcpResolvePosition(frame, QCP::Data { boxes.aKey[i], boxes.aValue[i] });
                        const QPointF b
                            = qcpResolvePosition(frame, QCP::Data { boxes.bKey[i], boxes.bValue[i] });
                        const QRectF box = QRectF(a, b).normalized();
                        const QColor colour
                            = uniform ? cmd.brush.color() : QColor::fromRgba(boxes.fills[i]);
                        // The fill is submitted first: the stroke's inner half must stay visible.
                        if (fillEach && canFill && colour.alpha() != 0)
                        {
                            const std::array<QPointF, 4> corners { box.topLeft(), box.topRight(),
                                                                   box.bottomRight(),
                                                                   box.bottomLeft() };
                            fanFill(plottables, box.center(), corners, colour, clip, dpr, alpha,
                                    dataOnly, keep);
                        }
                        pixels.assign({ box.topLeft(), box.topRight(), box.bottomRight(),
                                        box.bottomLeft(), box.topLeft() });
                        stroke(pixels, cmd.pen, true);
                    }
                }
                else if constexpr (std::is_same_v<T, qcp::EllipsesCmd>)
                {
                    raster();
                    const bool fillEach = !needs.fill && !strokeRaster;
                    const qcp::BatchBoxes& boxes = *cmd.boxes;
                    const bool uniform = boxes.fills.empty();
                    const bool canFill = uniform ? qcp::gpuCanFill(cmd.brush) : true;
                    const std::size_t count = std::min(boxes.aKey.size(), boxes.bKey.size());
                    for (std::size_t i = 0; i < count; ++i)
                    {
                        const QPointF a
                            = qcpResolvePosition(frame, QCP::Data { boxes.aKey[i], boxes.aValue[i] });
                        const QPointF b
                            = qcpResolvePosition(frame, QCP::Data { boxes.bKey[i], boxes.bValue[i] });
                        const QRectF box = QRectF(a, b).normalized();
                        const QColor colour
                            = uniform ? cmd.brush.color() : QColor::fromRgba(boxes.fills[i]);
                        const std::vector<QPointF> ring = qcpEllipseRing(box);
                        if (fillEach && canFill && colour.alpha() != 0)
                            fanFill(plottables, box.center(), ring, colour, clip, dpr, alpha,
                                    dataOnly, keep);
                        stroke(qcpRingOf(ring), cmd.pen, true);
                    }
                }
                else if constexpr (std::is_same_v<T, qcp::ErrorBarsCmd>)
                {
                    // A bar is data: its corners (or its ends) have to be built and mapped, or a
                    // pan offset and a log axis land in the wrong place.
                    qcpErrorBarPixels(frame, cmd, pixels);
                    raster();
                    stroke(pixels, cmd.pen);
                }
                else if constexpr (std::is_same_v<T, qcp::MarkersCmd>)
                {
                    addMarker(scatter, cmd, cache, frame, generation, clip, dpr, alpha);
                }
                else if constexpr (std::is_same_v<T, qcp::ImageCmd>)
                {
                    // Both corners move with the data: the quad. Anything else is the painter's,
                    // which draws it on the PainterOnly pass; dataOnly is what commandKind()
                    // answered above.
                    if (dataOnly)
                        addCommandImage(list, plottables, command, frame, fallback, clip, dpr, keep,
                                        alpha);
                }
            },
            command);
    }
    if (geometry)
        geometry->commit();
}

bool qcpRasterOverflowsTheLayer(const QCPDrawList& list, QCPPlottableRhiLayer& plottables)
{
    return rasterOverflows(list, plottables);
}

quint64 qcpFillBuildCount()
{
    return fillBuilds();
}

bool qcpRecordingMovesWithTheData(const QCPDrawList& list, bool dashedAvailable)
{
    // Only GPU vertex geometry may be shifted. The painter draws text, paths and images into the
    // layer's paint buffer, and a rasterised command is an image clipped to the view it was painted
    // for: shifting the buffer moves what it holds, it cannot reveal what the clip cut away, so a
    // recording that holds either is replayed again instead. A dashed stroke the layer cannot draw
    // is an image too, whatever the pen's colour.
    return std::all_of(
        list.commands.begin(), list.commands.end(),
        [dashedAvailable](const qcp::QCPDrawCommand& command)
        {
            const qcp::RasterNeeds needs = qcp::rasterNeedsOf(command);
            const bool raster = needs.fill || needs.stroke || (!dashedAvailable && needs.dashed);
            return qcp::commandKind(command).dataOnly && !raster;
        });
}

std::vector<float> qcpFanFillVertices(const QPointF& centre, std::span<const QPointF> ring,
                                      const QColor& color)
{
    std::vector<float> verts;
    if (color.alpha() == 0 || ring.size() < 3)
        return verts;
    const std::array<float, 4> rgba = qcp::rhi::premultipliedColor(color);
    verts.reserve(ring.size() * 18);
    for (std::size_t i = 0; i < ring.size(); ++i)
    {
        appendVertex(verts, centre, rgba);
        appendVertex(verts, ring[i], rgba);
        appendVertex(verts, ring[(i + 1) % ring.size()], rgba);
    }
    return verts;
}
