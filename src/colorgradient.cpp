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

#include "colorgradient.h"
#include "colorgradient-tables.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <span>

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPColorGradient
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPColorGradient
  \brief Defines a color gradient for use with e.g. \ref QCPColorMap

  This class describes a color gradient which can be used to encode data with color. For example,
  QCPColorMap and QCPColorScale have \ref QCPColorMap::setGradient "setGradient" methods which
  take an instance of this class. Colors are set with \ref setColorStopAt(double position, const
  QColor &color) with a \a position from 0 to 1. In between these defined color positions, the color
  will be interpolated linearly either in RGB or HSV space, see \ref setColorInterpolation.

  Alternatively, load one of the preset color gradients shown in the image below, with \ref
  loadPreset, or by directly specifying the preset in the constructor.

  Apart from red, green and blue components, the gradient also interpolates the alpha values of the
  configured color stops. This allows to display some portions of the data range as transparent in
  the plot.

  How NaN values are interpreted can be configured with \ref setNanHandling.

  \image html QCPColorGradient.png

  The constructor \ref QCPColorGradient(GradientPreset preset) allows directly converting a \ref
  GradientPreset to a QCPColorGradient. This means that you can directly pass \ref GradientPreset
  to all the \a setGradient methods, e.g.:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpcolorgradient-setgradient

  The total number of levels used in the gradient can be set with \ref setLevelCount. Whether the
  color gradient shall be applied periodically (wrapping around) to data values that lie outside
  the data range specified on the plottable instance can be controlled with \ref setPeriodic.
*/

/*!
  Constructs a new, empty QCPColorGradient with no predefined color stops. You can add own color
  stops with \ref setColorStopAt.

  The color level count is initialized to 350.
*/
QCPColorGradient::QCPColorGradient()
        : mLevelCount(350)
        , mColorInterpolation(ciRGB)
        , mNanHandling(nhNone)
        , mNanColor(Qt::black)
        , mPeriodic(false)
        , mColorBufferInvalidated(true)
{
    mColorBuffer.fill(qRgb(0, 0, 0), mLevelCount);
}

/*!
  Constructs a new QCPColorGradient initialized with the colors and color interpolation according
  to \a preset.

  The color level count is initialized to 350.
*/
QCPColorGradient::QCPColorGradient(GradientPreset preset)
        : mLevelCount(350)
        , mColorInterpolation(ciRGB)
        , mNanHandling(nhNone)
        , mNanColor(Qt::black)
        , mPeriodic(false)
        , mColorBufferInvalidated(true)
{
    mColorBuffer.fill(qRgb(0, 0, 0), mLevelCount);
    loadPreset(preset);
}

/* undocumented operator */
bool QCPColorGradient::operator==(const QCPColorGradient& other) const
{
    return ((other.mLevelCount == this->mLevelCount)
            && (other.mColorInterpolation == this->mColorInterpolation)
            && (other.mNanHandling == this->mNanHandling) && (other.mNanColor == this->mNanColor)
            && (other.mPeriodic == this->mPeriodic) && (other.mColorStops == this->mColorStops));
}

/*!
  Sets the number of discretization levels of the color gradient to \a n. The default is 350 which
  is typically enough to create a smooth appearance. The minimum number of levels is 2.

  \image html QCPColorGradient-levelcount.png
*/
void QCPColorGradient::setLevelCount(int n)
{
    if (n < 2)
    {
        qDebug() << Q_FUNC_INFO << "n must be greater or equal 2 but was" << n;
        n = 2;
    }
    if (n != mLevelCount)
    {
        mLevelCount = n;
        mColorBufferInvalidated = true;
    }
}

/*!
  Sets at which positions from 0 to 1 which color shall occur. The positions are the keys, the
  colors are the values of the passed QMap \a colorStops. In between these color stops, the color
  is interpolated according to \ref setColorInterpolation.

  A more convenient way to create a custom gradient may be to clear all color stops with \ref
  clearColorStops (or creating a new, empty QCPColorGradient) and then adding them one by one with
  \ref setColorStopAt.

  \see clearColorStops
*/
void QCPColorGradient::setColorStops(const QMap<double, QColor>& colorStops)
{
    mColorStops = colorStops;
    mColorBufferInvalidated = true;
}

/*!
  Sets the \a color the gradient will have at the specified \a position (from 0 to 1). In between
  these color stops, the color is interpolated according to \ref setColorInterpolation.

  \see setColorStops, clearColorStops
*/
void QCPColorGradient::setColorStopAt(double position, const QColor& color)
{
    mColorStops.insert(position, color);
    mColorBufferInvalidated = true;
}

/*!
  Sets whether the colors in between the configured color stops (see \ref setColorStopAt) shall be
  interpolated linearly in RGB or in HSV color space.

  For example, a sweep in RGB space from red to green will have a muddy brown intermediate color,
  whereas in HSV space the intermediate color is yellow.
*/
void QCPColorGradient::setColorInterpolation(QCPColorGradient::ColorInterpolation interpolation)
{
    if (interpolation != mColorInterpolation)
    {
        mColorInterpolation = interpolation;
        mColorBufferInvalidated = true;
    }
}

/*!
  Sets how NaNs in the data are displayed in the plot.

  \see setNanColor
*/
void QCPColorGradient::setNanHandling(QCPColorGradient::NanHandling handling)
{
    mNanHandling = handling;
}

/*!
  Sets the color that NaN data is represented by, if \ref setNanHandling is set
  to ref nhNanColor.

  \see setNanHandling
*/
void QCPColorGradient::setNanColor(const QColor& color)
{
    mNanColor = color;
}

/*!
  Sets whether data points that are outside the configured data range (e.g. \ref
  QCPColorMap::setDataRange) are colored by periodically repeating the color gradient or whether
  they all have the same color, corresponding to the respective gradient boundary color.

  \image html QCPColorGradient-periodic.png

  As shown in the image above, gradients that have the same start and end color are especially
  suitable for a periodic gradient mapping, since they produce smooth color transitions throughout
  the color map. A preset that has this property is \ref gpHues.

  In practice, using periodic color gradients makes sense when the data corresponds to a periodic
  dimension, such as an angle or a phase. If this is not the case, the color encoding might become
  ambiguous, because multiple different data values are shown as the same color.
*/
void QCPColorGradient::setPeriodic(bool enabled)
{
    mPeriodic = enabled;
}

/*! \overload

  This method is used to quickly convert a \a data array to colors. The colors will be output in
  the array \a scanLine. Both \a data and \a scanLine must have the length \a n when passed to this
  function. The data range that shall be used for mapping the data value to the gradient is passed
  in \a range. \a scale says how the data values map to colors: linearly, or logarithmically.

  if \a data actually contains 2D-data linearized via <tt>[row*columnCount + column]</tt>, you can
  set \a dataIndexFactor to <tt>columnCount</tt> to convert a column instead of a row of the data
  array, in \a scanLine. \a scanLine will remain a regular (1D) array. This works because \a data
  is addressed <tt>data[i*dataIndexFactor]</tt>.

  Use the overloaded method to additionally provide alpha map data.

  The QRgb values that are placed in \a scanLine have their r, g, and b components premultiplied
  with alpha (see QImage::Format_ARGB32_Premultiplied).
*/
namespace
{
// The value space of the colour lookup, chosen once per call. A template argument rather than a
// runtime flag: toScale() is out of line, and a call the compiler cannot see into must not sit in
// the per-value code of the linear and log rows, where it cost ~20 % of a colour-map row
// (resample.cpp's ValueSpace makes the same choice).
struct LinearPosition
{
    double lower = 0.0;
    double factor = 0.0;
    double operator()(double v) const { return (v - lower) * factor; }
};

struct LogPosition
{
    double lower = 0.0;
    double factor = 0.0;
    double operator()(double v) const { return qLn(v / lower) * factor; }
};

struct ScalePosition
{
    QCPScale scale;
    double scaledLower = 0.0;
    double factor = 0.0;
    double operator()(double v) const { return (scale.toScale(v) - scaledLower) * factor; }
};

// Colour level per unit of position. A range of zero width (a colormap whose data range was never
// set or rescaled) gives infinity, and casting the resulting position to an integer is undefined:
// x86 painted the first colour and ARM the last. Every value takes the first colour instead.
double finiteFactor(double factor)
{
    return qIsFinite(factor) ? factor : 0.0;
}

LinearPosition linearPosition(int levelCount, const QCPRange& range)
{
    return { range.lower, finiteFactor((levelCount - 1) / range.size()) };
}

LogPosition logPosition(int levelCount, const QCPRange& range)
{
    return { range.lower, finiteFactor((levelCount - 1) / qLn(range.upper / range.lower)) };
}

ScalePosition scalePosition(int levelCount, const QCPRange& range, const QCPScale& scale)
{
    const double lower = scale.toScale(range.lower);
    return { scale, lower, finiteFactor((levelCount - 1) / (scale.toScale(range.upper) - lower)) };
}

//! The gradient level a position names, for any double a position map can produce.
//
// A log or a symlog map sends a value at or across zero to an infinity, and an integer cast of one
// is undefined. The ends stand in for it: an infinite position takes the level it points past. A
// finite position past the integer range is clamped the same way before the cast, and a periodic
// gradient wraps it in double first, where the remainder still exists.
inline qint64 gradientIndex(double position, int levelCount, bool periodic)
{
    if (!std::isfinite(position))
        return position > 0.0 ? qint64(levelCount - 1) : qint64(0);
    constexpr double kIntLimit = double(std::numeric_limits<int>::max());
    if (std::fabs(position) < kIntLimit)
        return qint64(position);
    if (!periodic)
        return position > 0.0 ? qint64(levelCount - 1) : qint64(0);
    const double wrapped = position - std::floor(position / levelCount) * levelCount;
    return qint64(std::clamp(wrapped, 0.0, double(levelCount - 1)));
}

//! Runs \a f with the position map of \a scale's value space, built once. A log scale whose
//! range crosses zero has no log of both ends and stays linear.
template <typename F>
void dispatchPosition(const QCPScale& scale, int levelCount, const QCPRange& range, F&& f)
{
    const bool logRange = (range.lower > 0 && range.upper > 0)
        || (range.lower < 0 && range.upper < 0);
    if (scale.isLog() && logRange)
        f(logPosition(levelCount, range));
    else if (scale.isSymlog())
        f(scalePosition(levelCount, range, scale));
    else
        f(linearPosition(levelCount, range));
}
} // namespace

/*! \internal

  One scanline of \a n values through \a position, its value space's position map. \a alpha is read
  only when \a WithAlpha, so the opaque row keeps the loop it had.
*/
template <bool WithAlpha, typename Position>
void QCPColorGradient::colorizeRow(const Position& position, const double* data,
                                   const unsigned char* alpha, QRgb* scanLine, int n,
                                   int dataIndexFactor)
{
    const bool skipNanCheck = mNanHandling == nhNone;
    for (int i = 0; i < n; ++i)
    {
        const double value = data[dataIndexFactor * i];
        if (skipNanCheck || !std::isnan(value))
        {
            qint64 index = gradientIndex(position(value), mLevelCount, mPeriodic);
            if (!mPeriodic)
            {
                index = qBound(qint64(0), index, qint64(mLevelCount - 1));
            }
            else
            {
                index %= mLevelCount;
                if (index < 0)
                    index += mLevelCount;
            }
            if constexpr (WithAlpha)
            {
                if (alpha[dataIndexFactor * i] == 255)
                {
                    scanLine[i] = mColorBuffer.at(index);
                }
                else
                {
                    const QRgb rgb = mColorBuffer.at(index);
                    const float alphaF = alpha[dataIndexFactor * i] / 255.0f;
                    scanLine[i] = qRgba(
                        int(qRed(rgb) * alphaF), int(qGreen(rgb) * alphaF),
                        int(qBlue(rgb) * alphaF),
                        int(qAlpha(rgb) * alphaF)); // also multiply r,g,b with alpha, to conform to
                                                    // Format_ARGB32_Premultiplied
                }
            }
            else
                scanLine[i] = mColorBuffer.at(index);
        }
        else
        {
            switch (mNanHandling)
            {
                case nhLowestColor:
                    scanLine[i] = mColorBuffer.first();
                    break;
                case nhHighestColor:
                    scanLine[i] = mColorBuffer.last();
                    break;
                case nhTransparent:
                    scanLine[i] = qRgba(0, 0, 0, 0);
                    break;
                case nhNanColor:
                    scanLine[i] = mNanColor.rgba();
                    break;
                case nhNone:
                    break; // shouldn't happen
            }
        }
    }
}

void QCPColorGradient::colorize(const double* data, const QCPRange& range, QRgb* scanLine, int n,
                                int dataIndexFactor, const QCPScale& scale)
{
    // If you change something here, make sure to also adapt color() and the other colorize()
    // overload
    if (!data)
    {
        qDebug() << Q_FUNC_INFO << "null pointer given as data";
        return;
    }
    if (!scanLine)
    {
        qDebug() << Q_FUNC_INFO << "null pointer given as scanLine";
        return;
    }
    if (mColorBufferInvalidated)
        updateColorBuffer();

    dispatchPosition(scale, mLevelCount, range,
                     [&](const auto& position) {
                         colorizeRow<false>(position, data, nullptr, scanLine, n, dataIndexFactor);
                     });
}

/*! \overload

  Additionally to the other overload of \ref colorize, this method takes the array \a alpha, which
  has the same size and structure as \a data and encodes the alpha information per data point.

  The QRgb values that are placed in \a scanLine have their r, g and b components premultiplied
  with alpha (see QImage::Format_ARGB32_Premultiplied).
*/
void QCPColorGradient::colorize(const double* data, const unsigned char* alpha,
                                const QCPRange& range, QRgb* scanLine, int n, int dataIndexFactor,
                                const QCPScale& scale)
{
    // If you change something here, make sure to also adapt color() and the other colorize()
    // overload
    if (!data)
    {
        qDebug() << Q_FUNC_INFO << "null pointer given as data";
        return;
    }
    if (!alpha)
    {
        qDebug() << Q_FUNC_INFO << "null pointer given as alpha";
        return;
    }
    if (!scanLine)
    {
        qDebug() << Q_FUNC_INFO << "null pointer given as scanLine";
        return;
    }
    if (mColorBufferInvalidated)
        updateColorBuffer();

    dispatchPosition(scale, mLevelCount, range,
                     [&](const auto& position) {
                         colorizeRow<true>(position, data, alpha, scanLine, n, dataIndexFactor);
                     });
}

/*! \internal

  This method is used to colorize a single data value given in \a position, to colors. The data
  range that shall be used for mapping the data value to the gradient is passed in \a range. \a
  scale says how the data value maps to a color: linearly, logarithmically, or through a symlog
  scale's own space.

  If an entire array of data values shall be converted, rather use \ref colorize, for better
  performance.

  The returned QRgb has its r, g and b components premultiplied with alpha (see
  QImage::Format_ARGB32_Premultiplied).
*/
QRgb QCPColorGradient::color(double position, const QCPRange& range, const QCPScale& scale)
{
    // If you change something here, make sure to also adapt ::colorize()
    if (mColorBufferInvalidated)
        updateColorBuffer();

    const bool skipNanCheck = mNanHandling == nhNone;
    if (!skipNanCheck && std::isnan(position))
    {
        switch (mNanHandling)
        {
            case nhLowestColor:
                return mColorBuffer.first();
            case nhHighestColor:
                return mColorBuffer.last();
            case nhTransparent:
                return qRgba(0, 0, 0, 0);
            case nhNanColor:
                return mNanColor.rgba();
            case nhNone:
                return qRgba(0, 0, 0, 0); // shouldn't happen
        }
    }

    int index = 0;
    dispatchPosition(scale, mLevelCount, range,
                     [&](const auto& map)
                     { index = int(gradientIndex(map(position), mLevelCount, mPeriodic)); });
    if (!mPeriodic)
    {
        index = qBound(0, index, mLevelCount - 1);
    }
    else
    {
        index %= mLevelCount;
        if (index < 0)
            index += mLevelCount;
    }
    return mColorBuffer.at(index);
}

/*!
  Clears the current color stops and loads the specified \a preset. A preset consists of predefined
  color stops and the corresponding color interpolation method.

  The available presets are:
  \image html QCPColorGradient.png
*/
namespace
{
// One colour stop of a preset: its position on the gradient and its 8-bit colour.
struct Stop
{
    double position;
    std::array<std::uint8_t, 3> rgb;
};

// Stops at evenly spaced positions, as the 8-bit tables are sampled.
template <std::size_t N>
constexpr std::array<Stop, N> evenlySpaced(const std::array<std::array<std::uint8_t, 3>, N>& table)
{
    std::array<Stop, N> stops {};
    for (std::size_t i = 0; i < N; ++i)
        stops[i] = { double(i) / double(N - 1), table[i] };
    return stops;
}

constexpr std::array<Stop, 2> kGrayscaleStops { { { 0.0, { 0, 0, 0 } }, { 1.0, { 255, 255, 255 } } } };
constexpr std::array<Stop, 6> kHotStops { { { 0.0, { 50, 0, 0 } },
                                            { 0.2, { 180, 10, 0 } },
                                            { 0.4, { 245, 50, 0 } },
                                            { 0.6, { 255, 150, 10 } },
                                            { 0.8, { 255, 255, 50 } },
                                            { 1.0, { 255, 255, 255 } } } };
constexpr std::array<Stop, 6> kColdStops { { { 0.0, { 0, 0, 50 } },
                                             { 0.2, { 0, 10, 180 } },
                                             { 0.4, { 0, 50, 245 } },
                                             { 0.6, { 10, 150, 255 } },
                                             { 0.8, { 50, 255, 255 } },
                                             { 1.0, { 255, 255, 255 } } } };
constexpr std::array<Stop, 2> kNightStops { { { 0.0, { 10, 20, 30 } }, { 1.0, { 250, 255, 250 } } } };
constexpr std::array<Stop, 2> kCandyStops { { { 0.0, { 0, 0, 255 } }, { 1.0, { 255, 250, 250 } } } };
constexpr std::array<Stop, 9> kGeographyStops { { { 0.0, { 70, 170, 210 } },
                                                  { 0.20, { 90, 160, 180 } },
                                                  { 0.25, { 45, 130, 175 } },
                                                  { 0.30, { 100, 140, 125 } },
                                                  { 0.5, { 100, 140, 100 } },
                                                  { 0.6, { 130, 145, 120 } },
                                                  { 0.7, { 140, 130, 120 } },
                                                  { 0.9, { 180, 190, 190 } },
                                                  { 1.0, { 210, 210, 230 } } } };
constexpr std::array<Stop, 4> kIonStops { { { 0.0, { 50, 10, 10 } },
                                            { 0.45, { 0, 0, 255 } },
                                            { 0.8, { 0, 255, 255 } },
                                            { 1.0, { 0, 255, 0 } } } };
constexpr std::array<Stop, 6> kThermalStops { { { 0.0, { 0, 0, 50 } },
                                                { 0.15, { 20, 0, 120 } },
                                                { 0.33, { 200, 30, 140 } },
                                                { 0.6, { 255, 100, 0 } },
                                                { 0.85, { 255, 255, 40 } },
                                                { 1.0, { 255, 255, 255 } } } };
constexpr std::array<Stop, 7> kPolarStops { { { 0.0, { 50, 255, 255 } },
                                              { 0.18, { 10, 70, 255 } },
                                              { 0.28, { 10, 10, 190 } },
                                              { 0.5, { 0, 0, 0 } },
                                              { 0.72, { 190, 10, 10 } },
                                              { 0.82, { 255, 70, 10 } },
                                              { 1.0, { 255, 255, 50 } } } };
constexpr std::array<Stop, 6> kSpectrumStops { { { 0.0, { 50, 0, 50 } },
                                                 { 0.15, { 0, 0, 255 } },
                                                 { 0.35, { 0, 255, 255 } },
                                                 { 0.6, { 255, 255, 0 } },
                                                 { 0.75, { 255, 30, 0 } },
                                                 { 1.0, { 50, 0, 0 } } } };
constexpr std::array<Stop, 6> kJetStops { { { 0.0, { 0, 0, 100 } },
                                            { 0.15, { 0, 50, 255 } },
                                            { 0.35, { 0, 255, 255 } },
                                            { 0.65, { 255, 255, 0 } },
                                            { 0.85, { 255, 30, 0 } },
                                            { 1.0, { 100, 0, 0 } } } };
constexpr std::array<Stop, 4> kHuesStops { { { 0.0, { 255, 0, 0 } },
                                             { 1.0 / 3.0, { 0, 0, 255 } },
                                             { 2.0 / 3.0, { 0, 255, 0 } },
                                             { 1.0, { 255, 0, 0 } } } };

constexpr auto kViridisStops = evenlySpaced(qcp::gradient_tables::kViridis);
constexpr auto kCividisStops = evenlySpaced(qcp::gradient_tables::kCividis);
constexpr auto kMagmaStops = evenlySpaced(qcp::gradient_tables::kMagma);
constexpr auto kInfernoStops = evenlySpaced(qcp::gradient_tables::kInferno);
constexpr auto kPlasmaStops = evenlySpaced(qcp::gradient_tables::kPlasma);
constexpr auto kTurboStops = evenlySpaced(qcp::gradient_tables::kTurbo);
constexpr auto kCoolwarmStops = evenlySpaced(qcp::gradient_tables::kCoolwarm);

// What loadPreset sets for one preset.
struct PresetSpec
{
    QCPColorGradient::GradientPreset preset;
    QCPColorGradient::ColorInterpolation interpolation;
    std::span<const Stop> stops;
};

constexpr std::array kPresetSpecs { PresetSpec { QCPColorGradient::gpGrayscale, QCPColorGradient::ciRGB, kGrayscaleStops },
                                    PresetSpec { QCPColorGradient::gpHot, QCPColorGradient::ciRGB, kHotStops },
                                    PresetSpec { QCPColorGradient::gpCold, QCPColorGradient::ciRGB, kColdStops },
                                    PresetSpec { QCPColorGradient::gpNight, QCPColorGradient::ciHSV, kNightStops },
                                    PresetSpec { QCPColorGradient::gpCandy, QCPColorGradient::ciHSV, kCandyStops },
                                    PresetSpec { QCPColorGradient::gpGeography, QCPColorGradient::ciRGB, kGeographyStops },
                                    PresetSpec { QCPColorGradient::gpIon, QCPColorGradient::ciHSV, kIonStops },
                                    PresetSpec { QCPColorGradient::gpThermal, QCPColorGradient::ciRGB, kThermalStops },
                                    PresetSpec { QCPColorGradient::gpPolar, QCPColorGradient::ciRGB, kPolarStops },
                                    PresetSpec { QCPColorGradient::gpSpectrum, QCPColorGradient::ciHSV, kSpectrumStops },
                                    PresetSpec { QCPColorGradient::gpJet, QCPColorGradient::ciRGB, kJetStops },
                                    PresetSpec { QCPColorGradient::gpHues, QCPColorGradient::ciHSV, kHuesStops },
                                    PresetSpec { QCPColorGradient::gpViridis, QCPColorGradient::ciRGB, kViridisStops },
                                    PresetSpec { QCPColorGradient::gpCividis, QCPColorGradient::ciRGB, kCividisStops },
                                    PresetSpec { QCPColorGradient::gpMagma, QCPColorGradient::ciRGB, kMagmaStops },
                                    PresetSpec { QCPColorGradient::gpInferno, QCPColorGradient::ciRGB, kInfernoStops },
                                    PresetSpec { QCPColorGradient::gpPlasma, QCPColorGradient::ciRGB, kPlasmaStops },
                                    PresetSpec { QCPColorGradient::gpTurbo, QCPColorGradient::ciRGB, kTurboStops },
                                    PresetSpec { QCPColorGradient::gpCoolwarm, QCPColorGradient::ciRGB, kCoolwarmStops } };

// Null for a preset that has no spec.
const PresetSpec* findPresetSpec(QCPColorGradient::GradientPreset preset)
{
    const auto it = std::ranges::find(kPresetSpecs, preset, &PresetSpec::preset);
    return it == kPresetSpecs.end() ? nullptr : &*it;
}
}

void QCPColorGradient::loadPreset(GradientPreset preset)
{
    clearColorStops();
    const PresetSpec* spec = findPresetSpec(preset);
    if (!spec)
        return;
    setColorInterpolation(spec->interpolation);
    for (const Stop& stop : spec->stops)
        setColorStopAt(stop.position, QColor(stop.rgb[0], stop.rgb[1], stop.rgb[2]));
}

/*!
  Clears all color stops.

  \see setColorStops, setColorStopAt
*/
void QCPColorGradient::clearColorStops()
{
    mColorStops.clear();
    mColorBufferInvalidated = true;
}

/*!
  Returns an inverted gradient. The inverted gradient has all properties as this \ref
  QCPColorGradient, but the order of the color stops is inverted.

  \see setColorStops, setColorStopAt
*/
QCPColorGradient QCPColorGradient::inverted() const
{
    QCPColorGradient result(*this);
    result.clearColorStops();
    for (QMap<double, QColor>::const_iterator it = mColorStops.constBegin();
         it != mColorStops.constEnd(); ++it)
        result.setColorStopAt(1.0 - it.key(), it.value());
    return result;
}

/*! \internal

  Returns true if the color gradient uses transparency, i.e. if any of the configured color stops
  has an alpha value below 255.
*/
bool QCPColorGradient::stopsUseAlpha() const
{
    for (QMap<double, QColor>::const_iterator it = mColorStops.constBegin();
         it != mColorStops.constEnd(); ++it)
    {
        if (it.value().alpha() < 255)
            return true;
    }
    return false;
}

/*! \internal

  Updates the internal color buffer which will be used by \ref colorize and \ref color, to quickly
  convert positions to colors. This is where the interpolation between color stops is calculated.
*/
void QCPColorGradient::updateColorBuffer()
{
    if (mColorBuffer.size() != mLevelCount)
        mColorBuffer.resize(mLevelCount);
    if (mColorStops.size() > 1)
    {
        double indexToPosFactor = 1.0 / double(mLevelCount - 1);
        const bool useAlpha = stopsUseAlpha();
        for (int i = 0; i < mLevelCount; ++i)
        {
            double position = i * indexToPosFactor;
            QMap<double, QColor>::const_iterator it
                = const_cast<const QMap<double, QColor>*>(&mColorStops)
                      ->lowerBound(position); // force using the const lowerBound method
            if (it
                == mColorStops
                       .constEnd()) // position is on or after last stop, use color of last stop
            {
                if (useAlpha)
                {
                    const QColor col = std::prev(it).value();
                    const double alphaPremultiplier
                        = col.alpha() / 255.0; // since we use QImage::Format_ARGB32_Premultiplied
                    mColorBuffer[i] = qRgba(int(col.red() * alphaPremultiplier),
                                            int(col.green() * alphaPremultiplier),
                                            int(col.blue() * alphaPremultiplier), col.alpha());
                }
                else
                    mColorBuffer[i] = std::prev(it).value().rgba();
            }
            else if (it == mColorStops.constBegin()) // position is on or before first stop, use
                                                     // color of first stop
            {
                if (useAlpha)
                {
                    const QColor& col = it.value();
                    const double alphaPremultiplier
                        = col.alpha() / 255.0; // since we use QImage::Format_ARGB32_Premultiplied
                    mColorBuffer[i] = qRgba(int(col.red() * alphaPremultiplier),
                                            int(col.green() * alphaPremultiplier),
                                            int(col.blue() * alphaPremultiplier), col.alpha());
                }
                else
                    mColorBuffer[i] = it.value().rgba();
            }
            else // position is in between stops (or on an intermediate stop), interpolate color
            {
                QMap<double, QColor>::const_iterator high = it;
                QMap<double, QColor>::const_iterator low = std::prev(it);
                double t = (position - low.key())
                    / (high.key() - low.key()); // interpolation factor 0..1
                switch (mColorInterpolation)
                {
                    case ciRGB:
                    {
                        if (useAlpha)
                        {
                            const int alpha
                                = int((1 - t) * low.value().alpha() + t * high.value().alpha());
                            const double alphaPremultiplier
                                = alpha / 255.0; // since we use QImage::Format_ARGB32_Premultiplied
                            mColorBuffer[i] = qRgba(
                                int(((1 - t) * low.value().red() + t * high.value().red())
                                    * alphaPremultiplier),
                                int(((1 - t) * low.value().green() + t * high.value().green())
                                    * alphaPremultiplier),
                                int(((1 - t) * low.value().blue() + t * high.value().blue())
                                    * alphaPremultiplier),
                                alpha);
                        }
                        else
                        {
                            mColorBuffer[i] = qRgb(
                                int(((1 - t) * low.value().red() + t * high.value().red())),
                                int(((1 - t) * low.value().green() + t * high.value().green())),
                                int(((1 - t) * low.value().blue() + t * high.value().blue())));
                        }
                        break;
                    }
                    case ciHSV:
                    {
                        QColor lowHsv = low.value().toHsv();
                        QColor highHsv = high.value().toHsv();
                        double hue = 0;
                        double hueDiff = highHsv.hueF() - lowHsv.hueF();
                        if (hueDiff > 0.5)
                            hue = lowHsv.hueF() - t * (1.0 - hueDiff);
                        else if (hueDiff < -0.5)
                            hue = lowHsv.hueF() + t * (1.0 + hueDiff);
                        else
                            hue = lowHsv.hueF() + t * hueDiff;
                        if (hue < 0)
                            hue += 1.0;
                        else if (hue >= 1.0)
                            hue -= 1.0;
                        if (useAlpha)
                        {
                            const QRgb rgb
                                = QColor::fromHsvF(hue,
                                                   (1 - t) * lowHsv.saturationF()
                                                       + t * highHsv.saturationF(),
                                                   (1 - t) * lowHsv.valueF() + t * highHsv.valueF())
                                      .rgb();
                            const double alpha = (1 - t) * lowHsv.alphaF() + t * highHsv.alphaF();
                            mColorBuffer[i]
                                = qRgba(int(qRed(rgb) * alpha), int(qGreen(rgb) * alpha),
                                        int(qBlue(rgb) * alpha), int(255 * alpha));
                        }
                        else
                        {
                            mColorBuffer[i]
                                = QColor::fromHsvF(hue,
                                                   (1 - t) * lowHsv.saturationF()
                                                       + t * highHsv.saturationF(),
                                                   (1 - t) * lowHsv.valueF() + t * highHsv.valueF())
                                      .rgb();
                        }
                        break;
                    }
                }
            }
        }
    }
    else if (mColorStops.size() == 1)
    {
        const QRgb rgb = mColorStops.constBegin().value().rgb();
        const double alpha = mColorStops.constBegin().value().alphaF();
        mColorBuffer.fill(qRgba(int(qRed(rgb) * alpha), int(qGreen(rgb) * alpha),
                                int(qBlue(rgb) * alpha), int(255 * alpha)));
    }
    else // mColorStops is empty, fill color buffer with black
    {
        mColorBuffer.fill(qRgb(0, 0, 0));
    }
    mColorBufferInvalidated = false;
}

QLinearGradient QCPColorGradient::toLinearGradient(const QPointF& start, const QPointF& finalStop) const
{
    QLinearGradient result(start, finalStop);
    for (auto it = mColorStops.cbegin(); it != mColorStops.cend(); ++it)
        result.setColorAt(it.key(), it.value());
    return result;
}
