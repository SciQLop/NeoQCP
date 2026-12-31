#pragma once

#include <QColor>
#include <QHash>
#include <QImage>
#include <QRect>
#include <QSize>
#include <QVector>
#include <cstdlib>
#include <rhi/qrhi.h>
#include <span>

class QCPPlottableRhiLayer
{
public:
    struct DrawEntry
    {
        int vertexOffset = 0; //!< first vertex of the run, in submission order
        int vertexCount = 0; //!< the whole run: fill vertices first, then the stroke
        int fillVertexCount = 0; //!< how many of \a vertexCount are fill (0 for a stroke only)
        float offsetX = 0; // per-draw pixel offset (applied in vertex shader)
        float offsetY = 0;
        float alpha = 1; // busy fade, multiplies the premultiplied vertex colour
        QRect scissorRect; // device pixels, top-left origin: flipped against the render target at
                           // render
    };

    //! A dashed stroke: 7 floats per vertex (x, y, r, g, b, a, arc length in pixels).
    struct DashedEntry
    {
        int vertexOffset = 0;
        int vertexCount = 0;
        float offsetX = 0;
        float offsetY = 0;
        float alpha = 1;
        float dashOffset = 0; // pixels
        float patternLength = 0; // pixels
        float pattern[8] = { };
        int patternCount = 0;
        QRect scissorRect;
    };

    explicit QCPPlottableRhiLayer(QRhi* rhi);
    ~QCPPlottableRhiLayer();

    // Geometry accumulation (called during replot)
    void clear();
    void addPlottable(std::span<const float> fillVerts, std::span<const float> strokeVerts,
                      const QRect& clipRect, double dpr, float offsetX = 0, float offsetY = 0,
                      float alpha = 1);

    // Dashed strokes have their own pipeline and vertex buffer: the solid path keeps its 6-float
    // format and pays nothing for this one.
    void addDashedPlottable(std::span<const float> strokeVerts, std::span<const float> dashPattern,
                            float dashOffset, const QRect& clipRect, double dpr, float offsetX = 0,
                            float offsetY = 0, float alpha = 1);

    //! Adds \a image at \a pixelRect (device pixels) in the submission order. False when the layer
    //! cannot take another image (kMaxImages, a null image, or no image pipeline): the caller then
    //! leaves the command to the layer's painter pass. Re-adding the same image (same cache key)
    //! re-uses its texture and uploads nothing.
    [[nodiscard]] bool addImage(const QImage& image, const QRectF& pixelRect, const QRect& clipRect,
                                double dpr, float offsetX = 0, float offsetY = 0, float alpha = 1);

    //! Adds the picture of a recorded image command: \a a is where its top-left texel lands and
    //! \a b where its bottom-right one does, in device pixels (on a reversed axis b is the smaller
    //! corner), \a source picks the texels to show and \a smooth the sampler. A pan only rewrites
    //! the quad's uniform. False when the layer cannot take it (kMaxCommandImages, a picture
    //! larger than the GPU's largest texture, or no image pipeline): the caller then leaves the
    //! command to the painter.
    [[nodiscard]] bool addCommandImage(const QImage& image, const QPointF& a, const QPointF& b,
                                       const QRectF& source, bool smooth, const QRect& clipRect,
                                       double dpr, float offsetX = 0, float offsetY = 0,
                                       float alpha = 1);

    //! Adds the picture of one painter slice: \a image covers the whole output at device resolution
    //! and is uploaded on every frame it is submitted, since its pixels are this frame's. \a
    //! imageKey is the slice's stable key, so its texture survives a pan and a rebuild. False when
    //! the layer cannot take it (kMaxSlices, a broken image pipeline): the caller then paints the
    //! pixels into the layer's buffer, under this layer's GPU content.
    [[nodiscard]] bool addSliceImage(const QImage& image, qint64 imageKey, const QRect& clipRect,
                                     double dpr);

    //! What an image entry is: a rasterised fill the GPU cannot express, a recorded image command,
    //! or the picture of one painter slice. Each kind has its own budget.
    enum class ImageKind
    {
        Raster,
        Command,
        Slice
    };

    //! A rasterised fill the GPU cannot express, drawn as a textured quad in submission order. A
    //! recorded image travels the same path, with its own source rect and sampler.
    struct ImageEntry
    {
        qint64 imageKey = 0; //!< identifies the texture: a cache key, or a slice's stable one
        QRectF pixelRect; //!< device pixels the quad covers (pan offset applied by the shader)
        QRectF source; //!< texels of \a deviceSize to show
        QSize deviceSize; //!< texture size, device pixels
        float offsetX = 0;
        float offsetY = 0;
        float alpha = 1;
        QRect scissorRect;
        bool smooth = true; //!< a linear sampler, else nearest
        ImageKind kind = ImageKind::Raster;
    };

    //! One record per submission: which list it went to and where in that list. Drawing walks this
    //! in submission order, so a pen or brush style never moves an object up or down the layer.
    enum class DrawKind
    {
        Solid,
        Dashed,
        Image
    };

    struct OrderedDraw
    {
        DrawKind kind;
        int index;
    };

    //! At most this many rasterised fills per layer per frame; the rest is painted by QPainter,
    //! under this layer's GPU content.
    static constexpr int kMaxImages = 4;

    //! At most this many recorded image commands per layer per frame, a budget of their own: they
    //! are the picture the colour maps draw, not a fallback, so they must not be squeezed by the
    //! four a rasterised fill gets. Past it, the painter draws the rest.
    static constexpr int kMaxCommandImages = 16;

    //! At most this many painter slices per layer per frame. Past it, the painter-only content goes
    //! into the layer's buffer, under the GPU content it was meant to cover.
    static constexpr int kMaxSlices = 8;

    // Offset-only update (no geometry change, no vertex re-upload)
    void setAllOffsets(float offsetX, float offsetY);

    [[nodiscard]] QPointF lastUniformOffset() const { return QPointF(mLastOffsetX, mLastOffsetY); }

    // GPU resource management
    void invalidatePipeline(); // call on resize (render pass descriptor change)
    [[nodiscard]] bool ensurePipeline(QRhiRenderPassDescriptor* rpDesc, int sampleCount);
    void uploadResources(QRhiResourceUpdateBatch* updates, const QSize& outputSize, float dpr,
                         bool isYUpInNDC);
    void render(QRhiCommandBuffer* cb, const QSize& outputSize);

    [[nodiscard]] bool isDirty() const { return mDirty; }

    //! False once the dashed pipeline failed to build: a dashed stroke must then be painted
    //! instead.
    [[nodiscard]] bool dashedAvailable() const { return !mDashBroken; }

    //! Test hook: how many times the vertex buffers were uploaded (a pan must not add one).
    [[nodiscard]] int solidVertexUploads() const { return mSolidVertexUploads; }

    [[nodiscard]] bool hasGeometry() const
    {
        return !mDrawEntries.isEmpty() || !mDashEntries.isEmpty() || !mImageEntries.isEmpty();
    }

    [[nodiscard]] const QVector<DrawEntry>& drawEntries() const { return mDrawEntries; }

    [[nodiscard]] const QVector<DashedEntry>& dashedDrawEntries() const { return mDashEntries; }

    //! False once the image pipeline failed to build: a rasterised fill must be painted instead.
    //! Every image goes through this one predicate, which also carries the per-frame cap.
    [[nodiscard]] bool canAddImage() const { return !mImageBroken && mRasterImages < kMaxImages; }

    //! False when the layer cannot take the picture of a recorded image command: no image
    //! pipeline, its budget spent, or a picture the GPU cannot hold as one texture (Metal aborts
    //! on an oversized texture instead of failing the call).
    [[nodiscard]] bool canAddCommandImage(const QSize& imageSize) const
    {
        if (mImageBroken || imageSize.isEmpty() || mCommandImages >= kMaxCommandImages)
            return false;
        if (!mRhi)
            return true;
        const int limit = mRhi->resourceLimit(QRhi::TextureSizeMax);
        return imageSize.width() <= limit && imageSize.height() <= limit;
    }

    //! True the first time: the cap warning is one per layer, for the plot's lifetime.
    [[nodiscard]] bool warnRasterCapOnce()
    {
        const bool first = !mRasterCapWarned;
        mRasterCapWarned = true;
        return first;
    }

    //! True the first time: the command image cap warns once, like the raster one.
    [[nodiscard]] bool warnCommandImageCapOnce()
    {
        const bool first = !mCommandImageCapWarned;
        mCommandImageCapWarned = true;
        return first;
    }

    //! False when the layer cannot take another painter slice: no image pipeline, or the cap spent.
    [[nodiscard]] bool canAddSlice() const { return !mImageBroken && mSlices < kMaxSlices; }

    //! True the first time: the slice cap warns once per layer, for the plot's lifetime.
    [[nodiscard]] bool warnSliceCapOnce()
    {
        const bool first = !mSliceCapWarned;
        mSliceCapWarned = true;
        return first;
    }

    //! Test hook: how many rasterised fills reached a texture.
    [[nodiscard]] int imageUploads() const { return mImageUploads; }

    //! Test hook: how many textures the layer keeps for the images it drew.
    [[nodiscard]] int imageTextureCount() const { return mImageTextures.size(); }

    //! Test hook: pretend the image pipeline failed to build.
    void breakImagePipelineForTest() { mImageBroken = true; }

    //! Test hook: pretend the dashed pipeline failed to build.
    void breakDashedPipelineForTest() { mDashBroken = true; }

    [[nodiscard]] const QVector<ImageEntry>& imageDrawEntries() const { return mImageEntries; }

    //! How many rasterised fills hold a quad now: the raster cap counts only them.
    [[nodiscard]] int rasterImageCount() const { return mRasterImages; }

    //! How many recorded image commands hold a quad now: their cap counts only them.
    [[nodiscard]] int commandImageCount() const { return mCommandImages; }

    //! How many painter slices the layer took in the frame it is building: their cap counts only
    //! them.
    [[nodiscard]] int sliceImageCount() const { return mSlices; }

private:
    // Per-draw uniform data, aligned to GPU requirements.
    // Matches the ViewportParams UBO in plottable.vert.
    struct alignas(16) PerDrawUniforms
    {
        float width, height, yFlip, dpr;
        float offsetX, offsetY, alpha;
        float _pad; // pad to 32 bytes for std140
    };

    static_assert(sizeof(PerDrawUniforms) == 32);

    //! Matches the ViewportParams UBO in plottable_dashed.vert/.frag.
    struct alignas(16) DashUniforms
    {
        float width, height, yFlip, dpr;
        float offsetX, offsetY, alpha, dashOffset;
        float patternLength, patternCount, _pad0, _pad1;
        float pattern[2][4];
    };

    static_assert(sizeof(DashUniforms) == 80);

    //! Matches the ImageParams UBO in plottable_image.vert/.frag. The pan offset is already folded
    //! into \a x0..\a y1 when the slot is written, and \a u0..\a v1 name the texels to show.
    struct alignas(16) ImageUniforms
    {
        float x0, y0, x1, y1;
        float width, height, yFlip, alpha;
        float u0, v0, u1, v1;
    };

    static_assert(sizeof(ImageUniforms) == 48);

    //! One image on the GPU. The texture and its SRBs outlive a frame; the pending image is what
    //! still has to be uploaded (an unchanged replay leaves it null and uploads nothing). Two SRBs
    //! share the texture so the sampler is chosen per draw, not by a second pipeline.
    struct ImageTexture
    {
        QRhiTexture* texture = nullptr;
        QRhiShaderResourceBindings* srb = nullptr; //!< the linear sampler
        QRhiShaderResourceBindings* srbNearest = nullptr;
        QImage pending;
        bool used = false;
    };

    //! The one place an image entry is created, whether a rasterised fill, a recorded command or a
    //! slice.
    [[nodiscard]] bool addImageEntry(const QImage& image, qint64 imageKey, const QRectF& pixelRect,
                                     const QRectF& source, bool smooth, ImageKind kind,
                                     const QRect& clipRect, double dpr, float offsetX,
                                     float offsetY, float alpha);

    void createImagePipeline(QRhiRenderPassDescriptor* rpDesc, int sampleCount);
    [[nodiscard]] bool ensureImageTexture(ImageTexture& texture, const QSize& size);
    void uploadImages(QRhiResourceUpdateBatch* updates, const QSize& outputSize, float dpr,
                      float yFlip);

    void createDashedPipeline(QRhiRenderPassDescriptor* rpDesc, int sampleCount);
    void uploadSolid(QRhiResourceUpdateBatch* updates, const QSize& outputSize, float dpr,
                     float yFlip);
    void uploadDashed(QRhiResourceUpdateBatch* updates, const QSize& outputSize, float dpr,
                      float yFlip);

    [[nodiscard]] int ubufStride() const; // aligned slot size for dynamic UBO offsets
    [[nodiscard]] int dashUbufStride() const;
    [[nodiscard]] int imageUbufStride() const;

    //! Extends the last submission when \a entry continues it with the same draw state, so a
    //! hundred thousand consecutive shapes are one draw. False when it has to be its own entry.
    [[nodiscard]] bool extendLastSolid(const DrawEntry& entry);
    [[nodiscard]] bool extendLastDashed(const DashedEntry& entry);

    // Raw staging buffer — avoids QVector::resize zero-initialization overhead
    float* mStagingData = nullptr;
    int mStagingSize = 0; // floats used
    int mStagingCapacity = 0; // floats allocated

    QRhi* mRhi; // non-owned; lifetime managed by QRhiWidget
    QVector<DrawEntry> mDrawEntries;
    QVector<OrderedDraw> mDrawOrder; //!< submission order across both lists

    float* mDashStagingData = nullptr;
    int mDashStagingSize = 0;
    int mDashStagingCapacity = 0;
    QVector<DashedEntry> mDashEntries;
    QRhiBuffer* mDashVertexBuffer = nullptr;
    QRhiBuffer* mDashUniformBuffer = nullptr;
    QRhiShaderResourceBindings* mDashSrb = nullptr;
    QRhiGraphicsPipeline* mDashPipeline = nullptr;
    int mDashVertexBufferSize = 0;
    int mDashUniformBufferSize = 0;
    int mLastDashSampleCount = 0; //!< the sample count the dashed pipeline was attempted for
    bool mDashBroken = false; //!< the dashed pipeline failed to build for that sample count
    int mSolidVertexUploads = 0; //!< instrumentation for the pan test

    QVector<ImageEntry> mImageEntries;
    QHash<qint64, ImageTexture*> mImageTextures; //!< keyed by QImage::cacheKey()
    QRhiBuffer* mImageUniformBuffer = nullptr; //!< one slot per image, never resized
    QRhiBuffer* mImageVertexBuffer = nullptr; //!< the shared unit quad
    QRhiGraphicsPipeline* mImagePipeline = nullptr;
    QRhiSampler* mImageSampler = nullptr;
    QRhiSampler* mImageNearestSampler = nullptr;
    int mRasterImages = 0; //!< the entries that are rasterised fills
    int mCommandImages = 0; //!< the entries that are recorded image commands
    int mSlices = 0; //!< the entries that are painter slices
    int mLastImageSampleCount = 0;
    bool mImageBroken = false;
    bool mRasterCapWarned = false; //!< the raster cap warned once for this plot
    bool mCommandImageCapWarned = false; //!< the command image cap warned once
    bool mSliceCapWarned = false; //!< the slice cap warned once
    bool mImageQuadUploaded = false;
    int mImageUploads = 0;

    QRhiBuffer* mVertexBuffer = nullptr;
    QRhiBuffer* mUniformBuffer = nullptr;
    QRhiShaderResourceBindings* mSrb = nullptr;
    QRhiGraphicsPipeline* mPipeline = nullptr;
    int mVertexBufferSize = 0;
    int mUniformBufferSize = 0;
    int mLastSampleCount = 0;
    bool mDirty = false;
    float mLastOffsetX = 0;
    float mLastOffsetY = 0;
};
