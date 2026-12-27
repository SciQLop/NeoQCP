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

#ifndef QCP_RADIALAXIS_H
#define QCP_RADIALAXIS_H

#include "../handle-fwd.h"
#include "../coords.h"
#include "../axis/axis-base.h"
#include "polar-area.h"
#include "../axis/labelpainter.h"
#include "../global.h"
#include "../handle-ops.h"

class QCPPainter;
class QCustomPlot;
class QCPPolarArea;
class QCPPolarAxisRadial;
class QCPPolarAxisAngular;

/*!
  A radial axis of a polar plot: one spoke of the \ref QCPPolarArea that owns it, from the centre
  outwards. The range model is the one of \ref QCPAxisBase; the class adds the angle of the spoke
  and the polar pixel mapping.
*/
class QCP_LIB_DECL QCPPolarAxisRadial : public QCPAxisBase
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCP::Degrees angle READ angle WRITE setAngle NOTIFY angleChanged)
    Q_PROPERTY(AngleReference angleReference READ angleReference WRITE setAngleReference NOTIFY
                   angleReferenceChanged)
    Q_PROPERTY(bool ticks READ ticks WRITE setTicks NOTIFY ticksChanged)
    Q_PROPERTY(bool tickLabels READ tickLabels WRITE setTickLabels NOTIFY tickLabelsChanged)
    Q_PROPERTY(QCP::PixelLength tickLabelPadding READ tickLabelPadding WRITE setTickLabelPadding NOTIFY
                   tickLabelPaddingChanged)
    Q_PROPERTY(
        QFont tickLabelFont READ tickLabelFont WRITE setTickLabelFont NOTIFY tickLabelFontChanged)
    Q_PROPERTY(QColor tickLabelColor READ tickLabelColor WRITE setTickLabelColor NOTIFY
                   tickLabelColorChanged)
    Q_PROPERTY(QCP::Degrees tickLabelRotation READ tickLabelRotation WRITE setTickLabelRotation NOTIFY
                   tickLabelRotationChanged)
    Q_PROPERTY(LabelMode tickLabelMode READ tickLabelMode WRITE setTickLabelMode NOTIFY
                   tickLabelModeChanged)
    Q_PROPERTY(
        QCP::NumberFormat numberFormat READ numberFormat WRITE setNumberFormat NOTIFY numberFormatChanged)
    Q_PROPERTY(int numberPrecision READ numberPrecision WRITE setNumberPrecision NOTIFY
                   numberPrecisionChanged)
    Q_PROPERTY(QCP::PixelLength tickLengthIn READ tickLengthIn WRITE setTickLengthIn NOTIFY tickLengthInChanged)
    Q_PROPERTY(
        QCP::PixelLength tickLengthOut READ tickLengthOut WRITE setTickLengthOut NOTIFY tickLengthOutChanged)
    Q_PROPERTY(bool subTicks READ subTicks WRITE setSubTicks NOTIFY subTicksChanged)
    Q_PROPERTY(QCP::PixelLength subTickLengthIn READ subTickLengthIn WRITE setSubTickLengthIn NOTIFY
                   subTickLengthInChanged)
    Q_PROPERTY(QCP::PixelLength subTickLengthOut READ subTickLengthOut WRITE setSubTickLengthOut NOTIFY
                   subTickLengthOutChanged)
    Q_PROPERTY(QPen basePen READ basePen WRITE setBasePen NOTIFY basePenChanged)
    Q_PROPERTY(QPen tickPen READ tickPen WRITE setTickPen NOTIFY tickPenChanged)
    Q_PROPERTY(QPen subTickPen READ subTickPen WRITE setSubTickPen NOTIFY subTickPenChanged)
    Q_PROPERTY(QFont labelFont READ labelFont WRITE setLabelFont NOTIFY labelFontChanged)
    Q_PROPERTY(QColor labelColor READ labelColor WRITE setLabelColor NOTIFY labelColorChanged)
    Q_PROPERTY(QString label READ label WRITE setLabel NOTIFY labelChanged)
    Q_PROPERTY(QCP::PixelLength labelPadding READ labelPadding WRITE setLabelPadding NOTIFY labelPaddingChanged)
    Q_PROPERTY(QFont selectedTickLabelFont READ selectedTickLabelFont WRITE setSelectedTickLabelFont
                   NOTIFY selectedTickLabelFontChanged)
    Q_PROPERTY(QFont selectedLabelFont READ selectedLabelFont WRITE setSelectedLabelFont NOTIFY
                   selectedLabelFontChanged)
    Q_PROPERTY(QColor selectedTickLabelColor READ selectedTickLabelColor WRITE
                   setSelectedTickLabelColor NOTIFY selectedTickLabelColorChanged)
    Q_PROPERTY(QColor selectedLabelColor READ selectedLabelColor WRITE setSelectedLabelColor NOTIFY
                   selectedLabelColorChanged)
    Q_PROPERTY(QPen selectedBasePen READ selectedBasePen WRITE setSelectedBasePen NOTIFY
                   selectedBasePenChanged)
    Q_PROPERTY(QPen selectedTickPen READ selectedTickPen WRITE setSelectedTickPen NOTIFY
                   selectedTickPenChanged)
    Q_PROPERTY(QPen selectedSubTickPen READ selectedSubTickPen WRITE setSelectedSubTickPen NOTIFY
                   selectedSubTickPenChanged)
    /// \endcond

public:
    /*!
      Defines the reference of the angle at which a radial axis is tilted (\ref setAngle).
    */
    enum AngleReference
    {
        arAbsolute ///< The axis tilt is given in absolute degrees. The zero is to the right and
                   ///< positive angles are measured clockwise (screen y points down).
        ,
        arAngularAxis ///< The axis tilt is measured in the angular coordinate system given by the
                      ///< parent angular axis.
    };
    Q_ENUM(AngleReference)

    enum LabelMode
    {
        lmUpright ///<
        ,
        lmRotated ///<
    };
    Q_ENUM(LabelMode)

    template <typename T>
    using OpsFor = QCPPolarAxisRadialOps<T>;

private:
    friend class QCPPolarArea;
    explicit QCPPolarAxisRadial(QCPPolarArea* area);

public:
    virtual ~QCPPolarAxisRadial();

    // getters:
    [[nodiscard]] QCPPolarAreaOps<QCPPolarArea> area() const
    {
        return QCPPolarAreaOps<QCPPolarArea>(polarArea());
    }

    // Out of line: QCPPolarArea is incomplete here.
    [[nodiscard]] QCPPolarAxisAngularOps<QCPPolarAxisAngular> angularAxis() const;

    [[nodiscard]] QCP::Degrees angle() const { return QCP::Degrees { mAngle }; }

    [[nodiscard]] AngleReference angleReference() const { return mAngleReference; }

    [[nodiscard]] bool ticks() const { return mTicks; }

    [[nodiscard]] bool tickLabels() const { return mTickLabels; }

    [[nodiscard]] QCP::PixelLength tickLabelPadding() const { return QCP::PixelLength { double(mLabelPainter.padding()) }; }

    [[nodiscard]] QFont tickLabelFont() const { return mTickLabelFont; }

    [[nodiscard]] QColor tickLabelColor() const { return mTickLabelColor; }

    [[nodiscard]] QCP::Degrees tickLabelRotation() const { return QCP::Degrees { mLabelPainter.rotation() }; }

    [[nodiscard]] LabelMode tickLabelMode() const;
    [[nodiscard]] QCP::NumberFormat numberFormat() const;

    [[nodiscard]] int numberPrecision() const { return mNumberPrecision; }

    [[nodiscard]] QCP::PixelLength tickLengthIn() const;
    [[nodiscard]] QCP::PixelLength tickLengthOut() const;

    [[nodiscard]] bool subTicks() const { return mSubTicks; }

    [[nodiscard]] QCP::PixelLength subTickLengthIn() const;
    [[nodiscard]] QCP::PixelLength subTickLengthOut() const;

    [[nodiscard]] QPen basePen() const { return mBasePen; }

    [[nodiscard]] QPen tickPen() const { return mTickPen; }

    [[nodiscard]] QPen subTickPen() const { return mSubTickPen; }

    [[nodiscard]] QFont labelFont() const { return mLabelFont; }

    [[nodiscard]] QColor labelColor() const { return mLabelColor; }

    [[nodiscard]] QString label() const { return mLabel; }

    [[nodiscard]] QCP::PixelLength labelPadding() const;

    [[nodiscard]] QFont selectedTickLabelFont() const { return mSelectedTickLabelFont; }

    [[nodiscard]] QFont selectedLabelFont() const { return mSelectedLabelFont; }

    [[nodiscard]] QColor selectedTickLabelColor() const { return mSelectedTickLabelColor; }

    [[nodiscard]] QColor selectedLabelColor() const { return mSelectedLabelColor; }

    [[nodiscard]] QPen selectedBasePen() const { return mSelectedBasePen; }

    [[nodiscard]] QPen selectedTickPen() const { return mSelectedTickPen; }

    [[nodiscard]] QPen selectedSubTickPen() const { return mSelectedSubTickPen; }

    // setters:
    void setAngle(QCP::Degrees degrees);
    void setAngleReference(AngleReference reference);
    void setTicks(bool show);
    void setTickLabels(bool show);
    void setTickLabelPadding(QCP::PixelLength padding);
    void setTickLabelFont(const QFont& font);
    void setTickLabelColor(const QColor& color);
    void setTickLabelRotation(QCP::Degrees degrees);
    void setTickLabelMode(LabelMode mode);
    void setNumberFormat(QCP::NumberFormat format);
    void setNumberPrecision(int precision);
    void setTickLengthIn(QCP::PixelLength inside);
    void setTickLengthOut(QCP::PixelLength outside);
    void setSubTicks(bool show);
    void setSubTickLengthIn(QCP::PixelLength inside);
    void setSubTickLengthOut(QCP::PixelLength outside);
    void setBasePen(const QPen& pen);
    void setTickPen(const QPen& pen);
    void setSubTickPen(const QPen& pen);
    void setLabelFont(const QFont& font);
    void setLabelColor(const QColor& color);
    void setLabel(const QString& str);
    void setLabelPadding(QCP::PixelLength padding);
    void setSelectedTickLabelFont(const QFont& font);
    void setSelectedLabelFont(const QFont& font);
    void setSelectedTickLabelColor(const QColor& color);
    void setSelectedLabelColor(const QColor& color);
    void setSelectedBasePen(const QPen& pen);
    void setSelectedTickPen(const QPen& pen);
    void setSelectedSubTickPen(const QPen& pen);

    // non-property methods:
    // rescale() is the base's: it reads the drawn data ranges of the systems that use this axis.
    void pixelToCoord(QPointF pixelPos, double& angleCoord, double& radiusCoord) const;
    [[nodiscard]] QPointF coordToPixel(double angleCoord, double radiusCoord) const;
    [[nodiscard]] double coordToRadius(double coord) const;
    [[nodiscard]] double radiusToCoord(double radius) const;

    // The part of this axis at pos, spNone where there is none. Public as in 2.x.
    [[nodiscard]] SelectablePart getPartAt(const QPointF& pos) const override;

signals:
    void angleChanged(QCP::Degrees angle);
    void angleReferenceChanged(QCPPolarAxisRadial::AngleReference angleReference);
    void ticksChanged(bool ticks);
    void tickLabelsChanged(bool tickLabels);
    void tickLabelPaddingChanged(QCP::PixelLength tickLabelPadding);
    void tickLabelFontChanged(const QFont& tickLabelFont);
    void tickLabelColorChanged(const QColor& tickLabelColor);
    void tickLabelRotationChanged(QCP::Degrees tickLabelRotation);
    void tickLabelModeChanged(QCPPolarAxisRadial::LabelMode tickLabelMode);
    void numberFormatChanged(const QCP::NumberFormat& numberFormat);
    void numberPrecisionChanged(int numberPrecision);
    void tickLengthInChanged(QCP::PixelLength tickLengthIn);
    void tickLengthOutChanged(QCP::PixelLength tickLengthOut);
    void subTicksChanged(bool subTicks);
    void subTickLengthInChanged(QCP::PixelLength subTickLengthIn);
    void subTickLengthOutChanged(QCP::PixelLength subTickLengthOut);
    void basePenChanged(const QPen& basePen);
    void tickPenChanged(const QPen& tickPen);
    void subTickPenChanged(const QPen& subTickPen);
    void labelFontChanged(const QFont& labelFont);
    void labelColorChanged(const QColor& labelColor);
    void labelChanged(const QString& label);
    void labelPaddingChanged(QCP::PixelLength labelPadding);
    void selectedTickLabelFontChanged(const QFont& selectedTickLabelFont);
    void selectedLabelFontChanged(const QFont& selectedLabelFont);
    void selectedTickLabelColorChanged(const QColor& selectedTickLabelColor);
    void selectedLabelColorChanged(const QColor& selectedLabelColor);
    void selectedBasePenChanged(const QPen& selectedBasePen);
    void selectedTickPenChanged(const QPen& selectedTickPen);
    void selectedSubTickPenChanged(const QPen& selectedSubTickPen);

protected:
    // The area as the polar one it always is: the base stores it as a plain QCPArea.
    QCPPolarArea* polarArea() const { return static_cast<QCPPolarArea*>(mArea); }

    //! A radius starts at the centre: a fit of data that reaches it keeps 0 on the axis, where the
    //! margin would otherwise push the range below a radius that does not exist.
    [[nodiscard]] bool ownDataRange(bool onlyVisiblePlottables, QCP::SignDomain signDomain, QCPRange& range,
                      QVector<double>& sticky) const override
    {
        if (!QCPAxisBase::ownDataRange(onlyVisiblePlottables, signDomain, range, sticky))
            return false;
        if (range.lower <= 0.0)
            sticky.append(0.0);
        return true;
    }

    // property members:
    // axis base:
    double mAngle;
    AngleReference mAngleReference;
    QPen mBasePen, mSelectedBasePen;
    // axis label:
    int mLabelPadding;
    QString mLabel;
    QFont mLabelFont, mSelectedLabelFont;
    //! The fonts came from the plot-less constructor, so joining a plot refreshes them.
    bool mLabelFontFromPlot = false;
    bool mSelectedLabelFontFromPlot = false;
    QColor mLabelColor, mSelectedLabelColor;
    // tick labels:
    // int mTickLabelPadding; in label painter
    bool mTickLabels;
    // double mTickLabelRotation; in label painter
    QFont mTickLabelFont, mSelectedTickLabelFont;
    bool mTickLabelFontFromPlot = false;
    bool mSelectedTickLabelFontFromPlot = false;
    QColor mTickLabelColor, mSelectedTickLabelColor;
    int mNumberPrecision;
    QLatin1Char mNumberFormatChar;
    bool mNumberBeautifulPowers;
    bool mNumberMultiplyCross;
    // ticks and subticks:
    bool mTicks;
    bool mSubTicks;
    int mTickLengthIn, mTickLengthOut, mSubTickLengthIn, mSubTickLengthOut;
    QPen mTickPen, mSelectedTickPen;
    QPen mSubTickPen, mSelectedSubTickPen;

    // non-property members:
    QPointF mCenter;
    double mRadius;
    // The boxes of the tick labels last drawn: what a click on a label lands in.
    QList<QPolygonF> mTickLabelBoxes;
    QCPLabelPainterPrivate mLabelPainter;

    // reimplemented virtual methods:
    virtual void parentPlotInitialized(QCustomPlot* parentPlot) override;
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    virtual void draw(QCPPainter* painter) override;
    void markAppearanceDirty() override;
    void rangeDidChange(const QCPRange& oldRange) override;
    [[nodiscard]] bool checkLinkSource(const QCPAxisBase* source) const override;

    // non-virtual methods:
    void updateGeometry(const QPointF& center, double radius);
    void setupTickVectors();
    [[nodiscard]] QPen getBasePen() const;
    [[nodiscard]] QPen getTickPen() const;
    [[nodiscard]] QPen getSubTickPen() const;
    [[nodiscard]] QFont getTickLabelFont() const;
    [[nodiscard]] QFont getLabelFont() const;
    [[nodiscard]] QColor getTickLabelColor() const;
    [[nodiscard]] QColor getLabelColor() const;

private:
    Q_DISABLE_COPY_MOVE(QCPPolarAxisRadial)

    void followTheme(const QCPTheme& theme) override;

    friend class QCustomPlot;
    friend class QCPPolarArea;
};

// The handle of QCPPolarAxisRadial: what add<T>() returns for it.
template <typename T, typename Self>
class QCPPolarAxisRadialOps : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPPolarAxisRadialOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPPolarAxisRadialOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    Ret setRange(double lower, double upper)
    {
        return this->apply([&](T& o) { o.setRange(lower, upper); });
    }

    Ret setRangeLower(double lower)
    {
        return this->apply([&](T& o) { o.setRangeLower(lower); });
    }

    Ret setRangeUpper(double upper)
    {
        return this->apply([&](T& o) { o.setRangeUpper(upper); });
    }

    Ret setRangeReversed(bool reversed)
    {
        return this->apply([&](T& o) { o.setRangeReversed(reversed); });
    }

    Ret setAngle(QCP::Degrees degrees)
    {
        return this->apply([&](T& o) { o.setAngle(degrees); });
    }

    Ret setAngleReference(QCPPolarAxisRadial::AngleReference reference)
    {
        return this->apply([&](T& o) { o.setAngleReference(reference); });
    }

    Ret setTicks(bool show)
    {
        return this->apply([&](T& o) { o.setTicks(show); });
    }

    Ret setTickLabels(bool show)
    {
        return this->apply([&](T& o) { o.setTickLabels(show); });
    }

    Ret setTickLabelPadding(const QCP::PixelLength& padding)
    {
        return this->apply([&](T& o) { o.setTickLabelPadding(padding); });
    }

    Ret setTickLabelFont(const QFont& font)
    {
        return this->apply([&](T& o) { o.setTickLabelFont(font); });
    }

    Ret setTickLabelColor(const QColor& color)
    {
        return this->apply([&](T& o) { o.setTickLabelColor(color); });
    }

    Ret setTickLabelRotation(QCP::Degrees degrees)
    {
        return this->apply([&](T& o) { o.setTickLabelRotation(degrees); });
    }

    Ret setNumberFormat(const QCP::NumberFormat& format)
    {
        return this->apply([&](T& o) { o.setNumberFormat(format); });
    }

    Ret setNumberPrecision(int precision)
    {
        return this->apply([&](T& o) { o.setNumberPrecision(precision); });
    }

    Ret setTickLengthIn(const QCP::PixelLength& inside)
    {
        return this->apply([&](T& o) { o.setTickLengthIn(inside); });
    }
    Ret setTickLengthOut(const QCP::PixelLength& outside)
    {
        return this->apply([&](T& o) { o.setTickLengthOut(outside); });
    }

    Ret setSubTicks(bool show)
    {
        return this->apply([&](T& o) { o.setSubTicks(show); });
    }

    Ret setSubTickLengthIn(const QCP::PixelLength& inside)
    {
        return this->apply([&](T& o) { o.setSubTickLengthIn(inside); });
    }
    Ret setSubTickLengthOut(const QCP::PixelLength& outside)
    {
        return this->apply([&](T& o) { o.setSubTickLengthOut(outside); });
    }

    Ret setBasePen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setBasePen(pen); });
    }

    Ret setTickPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setTickPen(pen); });
    }

    Ret setSubTickPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setSubTickPen(pen); });
    }

    Ret setLabelFont(const QFont& font)
    {
        return this->apply([&](T& o) { o.setLabelFont(font); });
    }

    Ret setLabelColor(const QColor& color)
    {
        return this->apply([&](T& o) { o.setLabelColor(color); });
    }

    Ret setLabel(const QString& str)
    {
        return this->apply([&](T& o) { o.setLabel(str); });
    }

    Ret setLabelPadding(const QCP::PixelLength& padding)
    {
        return this->apply([&](T& o) { o.setLabelPadding(padding); });
    }

    Ret setRangeDraggable(bool draggable)
    {
        return this->apply([&](T& o) { o.setRangeDraggable(draggable); });
    }

    Ret setRangeZoomable(bool zoomable)
    {
        return this->apply([&](T& o) { o.setRangeZoomable(zoomable); });
    }

    //! Chains \ref QCPAxisBase::setAutoscale.
    Ret setAutoscale(bool enabled)
    {
        return this->apply([&](T& o) { o.setAutoscale(enabled); });
    }
    Ret setTickLabelMode(QCPPolarAxisRadial::LabelMode mode)
    {
        return this->apply([&](T& o) { o.setTickLabelMode(mode); });
    }
    Ret setSelectedTickLabelFont(const QFont& font)
    {
        return this->apply([&](T& o) { o.setSelectedTickLabelFont(font); });
    }
    Ret setSelectedLabelFont(const QFont& font)
    {
        return this->apply([&](T& o) { o.setSelectedLabelFont(font); });
    }
    Ret setSelectedTickLabelColor(const QColor& color)
    {
        return this->apply([&](T& o) { o.setSelectedTickLabelColor(color); });
    }
    Ret setSelectedLabelColor(const QColor& color)
    {
        return this->apply([&](T& o) { o.setSelectedLabelColor(color); });
    }
    Ret setSelectedBasePen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setSelectedBasePen(pen); });
    }
    Ret setSelectedTickPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setSelectedTickPen(pen); });
    }
    Ret setSelectedSubTickPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setSelectedSubTickPen(pen); });
    }
};

#endif // QCP_RADIALAXIS_H
