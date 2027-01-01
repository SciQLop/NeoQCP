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

#ifndef QCP_COLORGRADIENT_H
#define QCP_COLORGRADIENT_H

#include "axis/range.h"
#include "axis/scale.h"
#include "global.h"
#include <cmath>

class QCP_LIB_DECL QCPColorGradient
{
    Q_GADGET
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(int levelCount READ levelCount WRITE setLevelCount)
    Q_PROPERTY(QMap<double, QColor> colorStops READ colorStops WRITE setColorStops)
    Q_PROPERTY(
        ColorInterpolation colorInterpolation READ colorInterpolation WRITE setColorInterpolation)
    Q_PROPERTY(NanHandling nanHandling READ nanHandling WRITE setNanHandling)
    Q_PROPERTY(QColor nanColor READ nanColor WRITE setNanColor)
    Q_PROPERTY(bool periodic READ periodic WRITE setPeriodic)
    /// \endcond

public:
    /*!
      Defines the color spaces in which color interpolation between gradient stops can be performed.

      \see setColorInterpolation
    */
    enum ColorInterpolation
    {
        ciRGB ///< Color channels red, green and blue are linearly interpolated
        ,
        ciHSV ///< Color channels hue, saturation and value are linearly interpolated (The hue is
              ///< interpolated over the shortest angle distance)
    };
    Q_ENUM(ColorInterpolation)

    /*!
      Defines how NaN data points shall appear in the plot.

      \see setNanHandling, setNanColor
    */
    enum NanHandling
    {
        nhNone ///< NaN data points are not explicitly handled and shouldn't occur in the data (this
               ///< gives slight performance improvement)
        ,
        nhLowestColor ///< NaN data points appear as the lowest color defined in this
                      ///< QCPColorGradient
        ,
        nhHighestColor ///< NaN data points appear as the highest color defined in this
                       ///< QCPColorGradient
        ,
        nhTransparent ///< NaN data points appear transparent
        ,
        nhNanColor ///< NaN data points appear as the color defined with \ref setNanColor
    };
    Q_ENUM(NanHandling)

    /*!
      Defines the available presets that can be loaded with \ref loadPreset. See the documentation
      there for an image of the presets.
    */
    enum GradientPreset
    {
        gpGrayscale ///< Continuous lightness from black to white (suited for non-biased data
                    ///< representation)
        ,
        gpHot ///< Continuous lightness from black over firey colors to white (suited for non-biased
              ///< data representation)
        ,
        gpCold ///< Continuous lightness from black over icey colors to white (suited for non-biased
               ///< data representation)
        ,
        gpNight ///< Continuous lightness from black over weak blueish colors to white (suited for
                ///< non-biased data representation)
        ,
        gpCandy ///< Blue over pink to white
        ,
        gpGeography ///< Colors suitable to represent different elevations on geographical maps
        ,
        gpIon ///< Half hue spectrum from black over purple to blue and finally green (creates
              ///< banding illusion but allows more precise magnitude estimates)
        ,
        gpThermal ///< Colors suitable for thermal imaging, ranging from dark blue over purple to
                  ///< orange, yellow and white
        ,
        gpPolar ///< Colors suitable to emphasize polarity around the center, with blue for
                ///< negative, black in the middle and red for positive values
        ,
        gpSpectrum ///< An approximation of the visible light spectrum (creates banding illusion but
                   ///< allows more precise magnitude estimates)
        ,
        gpJet ///< Hue variation similar to a spectrum, often used in numerical visualization
              ///< (creates banding illusion but allows more precise magnitude estimates)
        ,
        gpHues ///< Full hue cycle, with highest and lowest color red (suitable for periodic data,
               ///< such as angles and phases, see \ref setPeriodic)
        ,
        gpViridis ///< Perceptually uniform, dark blue over green to yellow, colour-blind safe
        ,
        gpCividis ///< Perceptually uniform, blue to yellow, tuned for colour-vision deficiency
        ,
        gpMagma ///< Perceptually uniform, black over purple and orange to pale yellow
        ,
        gpInferno ///< Perceptually uniform, black over purple and orange to yellow
        ,
        gpPlasma ///< Perceptually uniform, dark blue over magenta to yellow
        ,
        gpTurbo ///< Smooth, perceptually improved replacement for gpJet
        ,
        gpCoolwarm ///< Diverging, blue over light grey to red (Moreland), colour-blind safe
    };
    Q_ENUM(GradientPreset)

    QCPColorGradient();
    QCPColorGradient(GradientPreset preset);
    [[nodiscard]] bool operator==(const QCPColorGradient& other) const;

    [[nodiscard]] bool operator!=(const QCPColorGradient& other) const { return !(*this == other); }

    // getters:
    [[nodiscard]] int levelCount() const { return mLevelCount; }

    [[nodiscard]] QMap<double, QColor> colorStops() const { return mColorStops; }

    [[nodiscard]] ColorInterpolation colorInterpolation() const { return mColorInterpolation; }

    [[nodiscard]] NanHandling nanHandling() const { return mNanHandling; }

    [[nodiscard]] QColor nanColor() const { return mNanColor; }

    [[nodiscard]] bool periodic() const { return mPeriodic; }

    // setters:
    void setLevelCount(int n);
    void setColorStops(const QMap<double, QColor>& colorStops);
    void setColorStopAt(double position, const QColor& color);
    void setColorInterpolation(ColorInterpolation interpolation);
    void setNanHandling(NanHandling handling);
    void setNanColor(const QColor& color);
    void setPeriodic(bool enabled);

    // non-property methods:
    // The colour stops as a QLinearGradient from \a start to \a finalStop, e.g. for a legend icon.
    [[nodiscard]] QLinearGradient toLinearGradient(const QPointF& start, const QPointF& finalStop) const;
    void colorize(const double* data, const QCPRange& range, QRgb* scanLine, int n,
                  int dataIndexFactor = 1, const QCPScale& scale = QCPScale::linear());
    void colorize(const double* data, const unsigned char* alpha, const QCPRange& range,
                  QRgb* scanLine, int n, int dataIndexFactor = 1,
                  const QCPScale& scale = QCPScale::linear());
    [[nodiscard]] QRgb color(double position, const QCPRange& range,
                            const QCPScale& scale = QCPScale::linear());
    void loadPreset(GradientPreset preset);
    void clearColorStops();
    [[nodiscard]] QCPColorGradient inverted() const;

protected:
    // property members:
    int mLevelCount;
    QMap<double, QColor> mColorStops;
    ColorInterpolation mColorInterpolation;
    NanHandling mNanHandling;
    QColor mNanColor;
    bool mPeriodic;

    // non-property members:
    QVector<QRgb> mColorBuffer; // have colors premultiplied with alpha (for usage with
                                // QImage::Format_ARGB32_Premultiplied)
    bool mColorBufferInvalidated;

    // non-virtual methods:
    [[nodiscard]] bool stopsUseAlpha() const;
    void updateColorBuffer();
    //! One scanline through a value space's position map: the linear, log and scale-space rows.
    template <bool WithAlpha, typename Position>
    void colorizeRow(const Position& position, const double* data, const unsigned char* alpha,
                     QRgb* scanLine, int n, int dataIndexFactor);
};

/*!
  The values a plottable shows in steps, one colour between each level and the next, for the colour scale to show
  the same. \\a below and \\a above tell whether the steps go on beyond the outer levels. No level: no steps.
*/
struct QCP_LIB_DECL QCPColorBands
{
    QVector<double> levels; //!< rising
    bool below = false;
    bool above = false;

    bool operator==(const QCPColorBands&) const = default;

    //! The value whose colour stands for everything between \\a lower and \\a upper, which may be infinite.
    [[nodiscard]] static double middle(double lower, double upper, const QCPScale& scale)
    {
        return scale.isLog() && lower > 0 ? std::sqrt(lower) * std::sqrt(upper) : lower / 2 + upper / 2;
    }
};

#endif // QCP_COLORGRADIENT_H
