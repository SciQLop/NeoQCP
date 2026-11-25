#pragma once

#include <QBrush>
#include <QImage>
#include <QPen>
#include <QRect>
#include <QVector>
#include <rhi/qrhi.h>
#include <span>
#include <cstdlib>
#include <vector>
#include "../scatterstyle.h"

class QCPScatterRhiLayer
{
public:
    struct DrawEntry
    {
        int instanceOffset = 0;
        int instanceCount = 0;
        float offsetX = 0;
        float offsetY = 0;
        float alpha = 1;
        QRect scissorRect;
        float halfSize = 0;
        bool useColorAxis = false;
        int colorOffset = -1; // first colour of this draw in the colour buffer, -1 = plain
        int look = 0;         // index into mLooks
    };

    explicit QCPScatterRhiLayer(QRhi* rhi);
    ~QCPScatterRhiLayer();

    void clear();

    void addScatter(std::span<const float> points,
                    const QCPScatterStyle& style,
                    const QRect& clipRect, double dpr, int outputHeight,
                    float offsetX = 0, float offsetY = 0,
                    const QImage& colormapImage = {},
                    float alpha = 1);

    // xy: 2 floats per marker; rgba: 4 premultiplied floats per marker.
    void addScatterColored(std::span<const float> xy, std::span<const float> rgba,
                           const QCPScatterStyle& style, const QRect& clipRect, double dpr,
                           int outputHeight, float offsetX = 0, float offsetY = 0,
                           float alpha = 1);

    void setAllOffsets(float offsetX, float offsetY);
    [[nodiscard]] QPointF lastUniformOffset() const { return QPointF(mLastOffsetX, mLastOffsetY); }

    void invalidatePipeline();
    [[nodiscard]] bool ensurePipeline(QRhiRenderPassDescriptor* rpDesc, int sampleCount);
    void uploadResources(QRhiResourceUpdateBatch* updates,
                          const QSize& outputSize, float dpr, bool isYUpInNDC);
    void render(QRhiCommandBuffer* cb, const QSize& outputSize);

    [[nodiscard]] bool isDirty() const { return mDirty; }
    [[nodiscard]] bool hasGeometry() const { return !mDrawEntries.isEmpty(); }
    [[nodiscard]] const QVector<DrawEntry>& drawEntries() const { return mDrawEntries; }

private:
    friend class TestColorByScalar;

    struct alignas(16) PerDrawUniforms
    {
        float width, height, yFlip, dpr;
        float offsetX, offsetY;
        float halfSize;
        float useColorAxis;
        float alpha;
        float _pad[3]; // pad to 48 bytes for std140
    };
    static_assert(sizeof(PerDrawUniforms) == 48);

    [[nodiscard]] int ubufStride() const;
    [[nodiscard]] bool createColoredPipeline(QRhiRenderPassDescriptor* rpDesc, int sampleCount);
    [[nodiscard]] bool uploadColors(QRhiResourceUpdateBatch* updates);
    void addDraw(std::span<const float> xyz, const QCPScatterStyle& style, const QRect& clipRect,
                 double dpr, int outputHeight, float offsetX, float offsetY, float alpha,
                 const QImage& colormapImage, int colorOffset);

    // Draws sharing a layer each keep their own marker sprite and colormap: one
    // texture pair (and its bindings) per distinct look, not one per layer.
    struct Look
    {
        QCPScatterStyle style;
        QImage colormapImage;
        QImage spriteImage;
        QRhiTexture* spriteTexture = nullptr;
        QRhiTexture* colormapTexture = nullptr;
        QRhiShaderResourceBindings* srb = nullptr;
        bool used = true;
    };
    [[nodiscard]] int lookFor(const QCPScatterStyle& style, const QImage& colormapImage);
    void dropUnusedLooks();
    [[nodiscard]] bool createLookResources(Look& look, QRhiResourceUpdateBatch* updates);
    static void releaseLookResources(Look& look);
    [[nodiscard]] QRhiTexture* uploadedTexture(const QImage& image, QRhiResourceUpdateBatch* updates);
    [[nodiscard]] QList<QRhiShaderResourceBinding> bindings(QRhiTexture* sprite,
                                              QRhiTexture* colormap) const;
    float* mStagingData = nullptr;
    int mStagingSize = 0;
    int mStagingCapacity = 0;
    std::vector<float> mColorStaging; // 4 floats per coloured instance

    QRhi* mRhi;
    QVector<DrawEntry> mDrawEntries;

    QRhiBuffer* mQuadVertexBuffer = nullptr;
    QRhiBuffer* mQuadIndexBuffer = nullptr;
    QRhiBuffer* mInstanceBuffer = nullptr;
    int mInstanceBufferSize = 0;
    QRhiBuffer* mColorBuffer = nullptr;
    int mColorBufferSize = 0;

    QRhiBuffer* mUniformBuffer = nullptr;
    int mUniformBufferSize = 0;

    std::vector<Look> mLooks;
    QRhiTexture* mPlaceholderTexture = nullptr;
    QRhiSampler* mSampler = nullptr;

    // Layout template the pipelines are built against; draws bind their look's srb.
    QRhiShaderResourceBindings* mSrb = nullptr;
    QRhiGraphicsPipeline* mPipeline = nullptr;
    QRhiGraphicsPipeline* mColoredPipeline = nullptr;
    int mLastSampleCount = 0;

    bool mDirty = false;
    bool mQuadUploaded = false;
    float mLastOffsetX = 0;
    float mLastOffsetY = 0;
};
