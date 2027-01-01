#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QVector>
#include <rhi/qrhi.h>

class QCPLayer;
class QCPLayerable;

class QCPColormapRhiLayer
{
public:
    explicit QCPColormapRhiLayer(QRhi* rhi);
    ~QCPColormapRhiLayer();

    void setImage(const QImage& image);
    void setQuadRect(const QRectF& pixelRect);
    [[nodiscard]] QRectF quadRect() const { return mImageRect; }

    // Pan compensation. On frames where this layer skips its repaint (the
    // translate fast path), QCPColorMap2::draw() never runs, so setQuadRect() is
    // never called and the quad rect still holds the PREVIOUS range's pixel
    // rect. The compositor shifts the quad by this offset instead — the colormap
    // counterpart of QCPPlottableRhiLayer/QCPScatterRhiLayer::setAllOffsets().
    // Without it the image stays put while the axes move.
    void setPixelOffset(float offsetX, float offsetY);
    [[nodiscard]] QPointF pixelOffset() const { return { mOffsetX, mOffsetY }; }
    [[nodiscard]] QRectF effectiveQuadRect() const
    {
        return mImageRect.translated(mOffsetX, mOffsetY);
    }
    void setScissorRect(const QRect& scissor);
    void setLayer(QCPLayer* layer) { mLayer = layer; }
    QCPLayer* layer() const { return mLayer; }

    // The colormap plottable this RHI layer renders for. The compositor skips
    // layers whose owner is not really visible — without this a hidden colormap
    // keeps compositing its last frame (its draw() stops being called, so the
    // quad is never updated and it freezes in place during pans).
    void setOwner(QCPLayerable* owner) { mOwner = owner; }
    QCPLayerable* owner() const { return mOwner; }
    bool ownerVisible() const;

    //! Contour lines over the image, as segments: both ends, in a frame that setContourPlacement()
    //! puts on the plot. \a id names them, so the owner can tell whether they are still here.
    void setContourLines(QVector<float> segments, quint64 id);
    void clearContourLines();
    //! 0 for none.
    [[nodiscard]] quint64 contourLinesId() const { return mContourId; }
    //! Where (0, 0) and (1, 1) of the frame are drawn, and how wide the lines are: logical pixels.
    void setContourPlacement(const QPointF& origin, const QPointF& end, const QColor& color, double width);

    //! A part of the overlay image (in its own pixels), and where it is drawn (logical pixels).
    struct OverlayTile
    {
        QRectF target;
        QRect source;
        bool operator==(const OverlayTile&) const = default;
    };
    //! An image of tiles drawn over the colour map and its contour lines, following the same pan
    //! offset and scissor: the contour labels.
    void setOverlay(const QImage& image);
    void setOverlayTiles(const QVector<OverlayTile>& tiles);
    void clearOverlay();
    [[nodiscard]] bool hasOverlay() const { return !mOverlay.staging.isNull(); }

    void invalidatePipeline();
    bool ensurePipeline(QRhiRenderPassDescriptor* rpDesc, int sampleCount,
                        QRhiBuffer* compositeUbo);
    void uploadResources(QRhiResourceUpdateBatch* updates,
                         const QSize& outputSize, float dpr, bool isYUpInNDC,
                         QRhiBuffer* compositeUbo);
    void render(QRhiCommandBuffer* cb, const QSize& outputSize);

    bool hasContent() const { return !mImage.staging.isNull(); }
    // Exposed for tests: true when the next uploadResources() call will
    // actually re-upload the staged image to the GPU texture.
    bool textureUploadPending() const { return mImage.textureDirty; }
    // Exposed for tests: the contour line segments held, and a pending label overlay upload.
    [[nodiscard]] qsizetype contourSegmentCount() const { return mContourSegments.size() / 4; }
    [[nodiscard]] bool overlayUploadPending() const { return mOverlay.textureDirty; }
    void clear();

    // A resample can produce an image wider or taller than the RHI backend allows in
    // a texture (Metal aborts the whole process on an oversized descriptor rather than
    // failing create() gracefully, see ensureTexture()). Callers deciding whether to
    // even attempt the GPU path should check this first.
    bool fitsInTexture(const QSize& imgSize) const;

private:
    QRhi* mRhi;
    QCPLayer* mLayer = nullptr;
    QCPLayerable* mOwner = nullptr;

    // One texture drawn as rectangles: the colour map image, or the label overlay.
    struct Quad
    {
        QImage staging;
        QVector<OverlayTile> tiles;
        bool textureDirty = false;
        bool geometryDirty = false;
        QRhiTexture* texture = nullptr;
        QRhiShaderResourceBindings* srb = nullptr;
        QRhiBuffer* vertexBuffer = nullptr;
        int vertexBufferTiles = 0;
        QSize textureSize;
        QSize lastOutputSize;
    };
    QRectF mImageRect;
    Quad mImage;
    Quad mOverlay;
    float mOffsetX = 0;
    float mOffsetY = 0;
    QRect mScissorRect;

    // CPU staging — contour lines (4 floats per segment)
    QVector<float> mContourSegments;
    quint64 mContourId = 0;
    QPointF mContourOrigin, mContourEnd;
    QColor mContourColor{Qt::white};
    double mContourWidth = 1;
    bool mContourLinesDirty = false;

    // GPU resources shared by both quads
    QRhiSampler* mSampler = nullptr;
    QRhiGraphicsPipeline* mPipeline = nullptr;

    // GPU resources — contour lines
    QRhiBuffer* mLineVbo = nullptr;
    QRhiBuffer* mLineUbo = nullptr;
    QRhiShaderResourceBindings* mLineSrb = nullptr;
    QRhiGraphicsPipeline* mLinePipeline = nullptr;
    int mLineCount = 0;
    int mLineVboSize = 0;

    int mLastSampleCount = 0;

    bool ensureTexture(Quad& quad, QRhiBuffer* compositeUbo);
    void uploadQuad(Quad& quad, QRhiResourceUpdateBatch* updates, const QSize& outputSize,
                    float dpr, bool isYUpInNDC, QRhiBuffer* compositeUbo);
    void updateQuadGeometry(Quad& quad, QRhiResourceUpdateBatch* updates,
                            const QSize& outputSize, float dpr, bool isYUpInNDC);
    void uploadContourLines(QRhiResourceUpdateBatch* updates, const QSize& outputSize, float dpr,
                            bool isYUpInNDC);
    void drawQuad(const Quad& quad, QRhiCommandBuffer* cb, const QSize& outputSize);
    static void releaseQuad(Quad& quad);
};
