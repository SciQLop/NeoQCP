#pragma once

#include "coords.h"
#include "draw-commands.h"

#include <QColor>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <vector>

class QCPPlottableRhiLayer;
class QCPScatterRhiLayer;

namespace qcp
{
class QCPRasterFallback;
}

/*!
  Resolved pixels of recorded commands, kept across frames.

  A command is identified by \\a key (the address of the data it draws) and is mapped again only
  when \\a generation or the transform changed. This task caches the resolution alone; the recorded
  geometry is still extruded per frame.
*/
class QCPResolveCache
{
public:
    //! Marks the entries unused and sweeps those the previous replay did not touch.
    void beginReplay();

    /*!
      The pixels of \a recording through \a transform, remapped only when the generation or the
      transform changed. Keyed on the recording itself (a weak reference): a freed recording can
      never be matched by a new vector that happens to live at the same address.
    */
    [[nodiscard]] std::span<const QPointF>
    pixels(const std::shared_ptr<const std::vector<QPointF>>& recording, quint64 generation,
           const QCPTransform& transform);

    /*!
      Writes the triangles that stroke \a recording, mapped to \a pixels through \a transform, into
      \a out. Points drawn again after a pan keep their triangles, also in another recording: the
      contours over an image are the same when only the image is new.
    */
    void stroke(const std::shared_ptr<const std::vector<QPointF>>& recording,
                std::span<const QPointF> pixels, const QCPTransform& transform, const QPen& pen,
                float width, std::vector<float>& out);

    //! Test hook: how many times stroke() had to make the triangles.
    [[nodiscard]] quint64 extrusionCount() const { return mExtrusions; }

    //! Test hook: how many recordings the cache holds.
    [[nodiscard]] int entryCount() const { return int(mEntries.size()); }

    //! Test hook: how many times a recording was mapped again (the first map counts).
    [[nodiscard]] quint64 remapCount() const { return mRemaps; }

private:
    //! Kept from the second time on: most points are drawn by one recording only.
    struct Stroke
    {
        QPen pen;
        float width = 0;
        QCPTransform transform;
        std::vector<QPointF> points; //!< a copy: the owner may edit the recorded ones and update()
        std::vector<float> vertices;
    };

    struct Entry
    {
        std::weak_ptr<const std::vector<QPointF>> recording;
        quint64 generation = 0;
        QCPTransform transform;
        std::vector<QPointF> pixels;
        std::optional<Stroke> stroke;
        bool used = false;
    };

    // A deque keeps every entry (and the span handed out from it) at a stable address.
    std::deque<Entry> mEntries;
    quint64 mRemaps = 0;
    quint64 mExtrusions = 0;
};

/*!
  Keeps a recording's whole built geometry, so a pan re-emits it instead of building it again.

  One per recording. A replay that starts on the list this cache was built for, at the same device
  pixel ratio and clip, and with a transform the kept one only translates, hands every
  run back to the layer with one delta: no extrusion, no tessellation, no mapping. The runs are
  replayed in the recording's order, so a build frame and a pan frame stack identically. Anything
  else (a zoom, a re-record, a new device pixel ratio) rebuilds everything and keeps the result. A
  command the GPU draws as an image is kept as a run of its own: the image comes from the raster
  cache, which shifts it by the same delta, so it never invalidates the triangles beside it. A
  recording whose geometry moves in more than one way (a ratio, an anchor, a rect with one data and
  one pixel corner) is rebuilt, because a kept run can only be shifted by one delta or not at all.
*/
class QCPRecordingCache
{
public:
    //! What a kept submission is: a solid run, a dashed one, a rasterised command, or a recorded
    //! image whose texture the layer already holds.
    enum class RunKind
    {
        Solid,
        Dashed,
        Raster,
        Image
    };

    /*!
      One kept submission, in the recording's order.

      A pan frame re-submits the runs in this order, so a style never moves up or down the layer
      between the frame that built it and one that only shifts it. Neighbouring runs of the same
      kind and state merge (see the keep* calls); a raster run never merges, it is one image.
    */
    struct Run
    {
        RunKind kind = RunKind::Solid;
        int first = 0; //!< first vertex in \ref solidVertices() or \ref dashedVertices()
        int vertexCount = 0;
        int fillVertexCount = 0; //!< solid: the fill prefix; the rest is stroke (and later fills)
        bool movesWithData
            = false; //!< false: a pixel, ratio or anchor position must not be shifted
        float dashOffset = 0; //!< dashed: pixels
        float pattern[8] = { }; //!< dashed: the dash pattern
        int patternCount = 0;
        int index = 0; //!< raster or image: the command's place in the recording
        QRectF bounds; //!< raster: the clipped pixel rect the image covers; image: its corners
    };

    /*!
      True when the kept geometry of \a list may be re-emitted: same list, same device pixel ratio
      and clip, and \a transform a translation of the one it was built for. \a delta
      then holds the pixels to add to the runs that move with the data.

      False when a rasterised command was clipped by the view it was painted for: shifting its image
      moves what it holds, it cannot reveal what the clip cut away, so the recording is replayed.
    */
    [[nodiscard]] bool reuse(const QCPDrawList& list, const QCPTransform& transform, double dpr,
                             const QRect& clip, QPointF* delta);

    //! Drops the runs and starts a new build for \a list. Returns whether the build is kept: not
    //! when no frame could re-emit it (a recording whose commands move differently), nor for a zoom
    //! that follows a zoom.
    [[nodiscard]] bool beginBuild(const QCPDrawList& list, const QCPTransform& transform,
                                  double dpr, const QRect& clip);

    /*!
      Keeps \a vertices as the run a submission built; \a fillVertexCount of them are its fill.
      Consecutive runs that move alike are kept as one, so a re-emit is a handful of submissions
      whatever the recording's command count.
    */
    void keepSolid(std::span<const float> vertices, int fillVertexCount, bool movesWithData);

    //! Keeps a dashed stroke, with the \a pattern (pixels) and \a dashOffset it is drawn with.
    void keepDashed(std::span<const float> vertices, std::span<const float> pattern,
                    float dashOffset, bool movesWithData);

    //! Keeps command \a index, rasterised over \a bounds, as a run of its own. \a clipped is true
    //! when the frame's clip cut the image down: what it cut away was never painted, so the command
    //! can only be replayed, not shifted (see reuse()).
    void keepRaster(int index, const QRectF& bounds, bool movesWithData, bool clipped);

    //! Keeps command \a index, an image the layer holds as a quad, as a run of its own: \a bounds
    //! is the rect its two corners span. Its texture is the layer's, keyed by the picture, so a
    //! reuse frame only rewrites the quad's uniform: nothing is uploaded.
    void keepCommandImage(int index, const QRectF& bounds, bool movesWithData);

    //! Commits the build, unless a rasterised command spoiled it.
    void commit();

    //! The recording holds something this cache cannot reproduce: it must be rebuilt.
    void invalidate();

    [[nodiscard]] std::span<const float> solidVertices() const { return mSolid; }

    [[nodiscard]] std::span<const float> dashedVertices() const { return mDashed; }

    //! The kept submissions, in the recording's order: a reuse frame replays exactly this.
    [[nodiscard]] std::span<const Run> runs() const { return mRuns; }

    //! The images the kept recording holds. Counted at build, so a reuse frame does not rescan it.
    [[nodiscard]] int rasterRunCount() const { return mRasterRuns; }

private:
    std::vector<float> mSolid; //!< six floats per vertex, in record order
    std::vector<float> mDashed; //!< seven floats per vertex (the seventh is the arc length)
    std::vector<Run> mRuns;
    int mRasterRuns = 0; //!< the Raster runs in \ref mRuns
    QCPTransform mTransform;
    QRect mClip;
    quint64 mList = 0;
    double mDpr = 0;
    bool mReusable = false; //!< every kept command moves alike: see beginBuild()
    bool mBuilt = false; //!< \ref mTransform is the last build's
    bool mLastBuildZoomed = false; //!< the last build scaled the one before, and none re-emitted it
    bool mValid = false;
    bool mSpoiled = false;
    bool mClippedRaster = false; //!< an image was cut by the clip: it cannot be shifted
};

/*!
  Draws the GPU kinds of \a list on \a plottables and \a scatter.

  Polylines in data or mixed spaces, fills, rects, ellipses, error bars and markers become triangles
  or instanced sprites, dashed or solid depending on the pen, at \a alpha. A fill or stroke the GPU
  cannot express becomes an image through \a fallback. Text, painter paths, images and free-form
  callbacks are skipped: the QPainter replay (QCPReplayKinds::PainterOnly) draws those.

  With \a geometry, the replay keeps what it built for this recording and re-emits it on a frame
  that only translates it, instead of building it again.

  Only the commands \a firstCommand to \a lastCommand (exclusive, -1: the end) are replayed. A range
  owns no kept geometry and is never painted whole: it is one run of a recording the caller walks in
  call order, so a slice submitted after it lands over it. Such a caller opens the replay of the
  recording with QCPResolveCache::beginReplay() and QCPRasterFallback::beginReplay() once, then calls
  this per run: a sweep per run would drop the raster images of the runs before it.
*/
void qcpReplayWithRhi(const QCPDrawList& list, QCPPlottableRhiLayer& plottables,
                      QCPScatterRhiLayer& scatter, const QCPDrawFrame& frame,
                      QCPResolveCache& cache, qcp::QCPRasterFallback& fallback, double dpr,
                      const QSize& outputSize, quint64 generation = 0,
                      QCPRecordingCache* geometry = nullptr, float alpha = 1.0f,
                      int firstCommand = 0, int lastCommand = -1);

//! Whether \a list needs more rasterised fills than \a plottables can hold: it then has to be
//! painted whole, under the layer's GPU content, rather than split at the cap - one object may not
//! have half of its content in the buffer and half on the GPU.
[[nodiscard]] bool qcpRasterOverflowsTheLayer(const QCPDrawList& list,
                                              QCPPlottableRhiLayer& plottables);

//! Test hook: how many fill vertex sets the replay has built (a pan must not add one). Counts the
//! fan and ribbon fills together, like QCPLineExtruder::extruderCallCount() counts strokes.
[[nodiscard]] quint64 qcpFillBuildCount();

/*!
  True when \\a list holds GPU vertex geometry only, every position of it a data one, so a pan moves
  the whole drawing by one delta: its layer may shift the texture it already has instead of
  repainting it.

  A painter command (text, a path, an image, an opaque callback) or a command the raster fallback
  draws is not vertex geometry: the painter wrote it into the layer's buffer, or the image was
  clipped to the view it was painted for, so shifting the buffer cannot reveal what the clip cut
  away. Such a recording keeps the layer off that path.
*/
[[nodiscard]] bool qcpRecordingMovesWithTheData(const QCPDrawList& list, bool dashedAvailable = true);

//! Triangles of a fan fill from \a centre over an open \a ring: six floats per vertex.
std::vector<float> qcpFanFillVertices(const QPointF& centre, std::span<const QPointF> ring,
                                      const QColor& color);
