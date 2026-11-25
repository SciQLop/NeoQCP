#pragma once
#include <QImage>
#include <axis/axis.h>
#include <colorgradient.h>

class QCPPlottable;
class QCPColorMapData;

//! Colourises a grid and caches the image. Where and when it is drawn belongs to the plottable.
class QCPColormapRenderer
{
public:
    explicit QCPColormapRenderer(QCPPlottable* owner);

    // State
    void setGradient(const QCPColorGradient& gradient);

    [[nodiscard]] const QCPColorGradient& gradient() const { return mGradient; }

    void setDataRange(const QCPRange& range);

    [[nodiscard]] QCPRange dataRange() const { return mDataRange; }

    void setDataScale(const QCPScale& scale);

    [[nodiscard]] const QCPScale& dataScale() const { return mDataScale; }

    // Rendering
    //! Colourises \a data key-major, or transposed (key down the rows) for a vertical key axis.
    void updateMapImage(const QCPColorMapData* data, bool keyIsVertical);
    //! A horizontal ramp of the gradient over the data range: a legend icon's swatch.
    [[nodiscard]] QImage gradientImage(int width, int height);

    // Image cache
    [[nodiscard]] bool mapImageInvalidated() const { return mMapImageInvalidated; }

    void invalidateMapImage();

    [[nodiscard]] const QImage& mapImage() const { return mMapImage; }

    //! The orientation the cached image was built for.
    [[nodiscard]] bool keyIsVertical() const { return mKeyIsVertical; }

    //! How many times a grid was colourised (test hook).
    [[nodiscard]] int buildCount() const { return mBuildCount; }

private:
    QCPPlottable* mOwner;
    QCPColorGradient mGradient;
    QCPRange mDataRange;
    QCPScale mDataScale;
    QImage mMapImage;
    bool mMapImageInvalidated = true;
    bool mKeyIsVertical = false;
    int mBuildCount = 0;
};
