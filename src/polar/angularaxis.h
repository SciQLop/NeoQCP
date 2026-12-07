#ifndef QCP_POLAR_ANGULARAXIS_H
#define QCP_POLAR_ANGULARAXIS_H

#include "../axis/axis-base.h"
#include "../axis/axistickerfixed.h"
#include "../axis/labelpainter.h"
#include "../global.h"
#include "../handle-fwd.h"
#include "../handle-ops.h"
#include "../layer.h"
#include "polar-area.h"

class QCPPainter;
class QCustomPlot;
class QCPPolarArea;
class QCPPolarAxisRadial;
class QCPPolarGrid;

/*!
  The angular axis of a polar plot: its range, ticks, labels and drawing, and the angle at which
  its zero coordinate points. It is a child of the \ref QCPPolarArea that lays it out and that owns
  its radial axes and graphs. The range model is the one of \ref QCPAxisBase.
*/
class QCP_LIB_DECL QCPPolarAxisAngular : public QCPAxisBase
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(double angle READ angle WRITE setAngle NOTIFY angleChanged)
    Q_PROPERTY(bool ticks READ ticks WRITE setTicks NOTIFY ticksChanged)
    Q_PROPERTY(bool tickLabels READ tickLabels WRITE setTickLabels NOTIFY tickLabelsChanged)
    Q_PROPERTY(int tickLabelPadding READ tickLabelPadding WRITE setTickLabelPadding NOTIFY
                   tickLabelPaddingChanged)
    Q_PROPERTY(
        QFont tickLabelFont READ tickLabelFont WRITE setTickLabelFont NOTIFY tickLabelFontChanged)
    Q_PROPERTY(QColor tickLabelColor READ tickLabelColor WRITE setTickLabelColor NOTIFY
                   tickLabelColorChanged)
    Q_PROPERTY(double tickLabelRotation READ tickLabelRotation WRITE setTickLabelRotation NOTIFY
                   tickLabelRotationChanged)
    Q_PROPERTY(LabelMode tickLabelMode READ tickLabelMode WRITE setTickLabelMode NOTIFY
                   tickLabelModeChanged)
    Q_PROPERTY(
        QString numberFormat READ numberFormat WRITE setNumberFormat NOTIFY numberFormatChanged)
    Q_PROPERTY(int numberPrecision READ numberPrecision WRITE setNumberPrecision NOTIFY
                   numberPrecisionChanged)
    Q_PROPERTY(int tickLengthIn READ tickLengthIn WRITE setTickLengthIn NOTIFY tickLengthInChanged)
    Q_PROPERTY(
        int tickLengthOut READ tickLengthOut WRITE setTickLengthOut NOTIFY tickLengthOutChanged)
    Q_PROPERTY(bool subTicks READ subTicks WRITE setSubTicks NOTIFY subTicksChanged)
    Q_PROPERTY(int subTickLengthIn READ subTickLengthIn WRITE setSubTickLengthIn NOTIFY
                   subTickLengthInChanged)
    Q_PROPERTY(int subTickLengthOut READ subTickLengthOut WRITE setSubTickLengthOut NOTIFY
                   subTickLengthOutChanged)
    Q_PROPERTY(QPen basePen READ basePen WRITE setBasePen NOTIFY basePenChanged)
    Q_PROPERTY(QPen tickPen READ tickPen WRITE setTickPen NOTIFY tickPenChanged)
    Q_PROPERTY(QPen subTickPen READ subTickPen WRITE setSubTickPen NOTIFY subTickPenChanged)
    Q_PROPERTY(QFont labelFont READ labelFont WRITE setLabelFont NOTIFY labelFontChanged)
    Q_PROPERTY(QColor labelColor READ labelColor WRITE setLabelColor NOTIFY labelColorChanged)
    Q_PROPERTY(QString label READ label WRITE setLabel NOTIFY labelChanged)
    Q_PROPERTY(int labelPadding READ labelPadding WRITE setLabelPadding NOTIFY labelPaddingChanged)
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
      Defines how the tick labels are turned around the circle.
    */
    enum LabelMode
    {
        lmUpright ///< The labels stay upright
        ,
        lmRotated ///< The labels follow the tick direction
    };
    Q_ENUM(LabelMode)

    template <typename T>
    using OpsFor = QCPPolarAxisAngularOps<T>;

private:
    friend class QCPPolarArea;
    explicit QCPPolarAxisAngular(QCPPolarArea* area);

public:
    // Out of line: it unlists from the area, whose definition needs this class complete.
    virtual ~QCPPolarAxisAngular() override;

    // getters:
    [[nodiscard]] QCPPolarAreaOps<QCPPolarArea> area() const
    {
        return QCPPolarAreaOps<QCPPolarArea>(polarArea());
    }

    [[nodiscard]] double angle() const { return mAngle; }

    [[nodiscard]] bool ticks() const { return mTicks; }

    [[nodiscard]] bool tickLabels() const { return mTickLabels; }

    [[nodiscard]] int tickLabelPadding() const { return mLabelPainter.padding(); }

    [[nodiscard]] QFont tickLabelFont() const { return mTickLabelFont; }

    [[nodiscard]] QColor tickLabelColor() const { return mTickLabelColor; }

    [[nodiscard]] double tickLabelRotation() const { return mLabelPainter.rotation(); }

    [[nodiscard]] LabelMode tickLabelMode() const;
    [[nodiscard]] QString numberFormat() const;

    [[nodiscard]] int numberPrecision() const { return mNumberPrecision; }

    [[nodiscard]] int tickLengthIn() const { return mTickLengthIn; }

    [[nodiscard]] int tickLengthOut() const { return mTickLengthOut; }

    [[nodiscard]] bool subTicks() const { return mSubTicks; }

    [[nodiscard]] int subTickLengthIn() const { return mSubTickLengthIn; }

    [[nodiscard]] int subTickLengthOut() const { return mSubTickLengthOut; }

    [[nodiscard]] QPen basePen() const { return mBasePen; }

    [[nodiscard]] QPen tickPen() const { return mTickPen; }

    [[nodiscard]] QPen subTickPen() const { return mSubTickPen; }

    [[nodiscard]] QFont labelFont() const { return mLabelFont; }

    [[nodiscard]] QColor labelColor() const { return mLabelColor; }

    [[nodiscard]] QString label() const { return mLabel; }

    [[nodiscard]] int labelPadding() const { return mLabelPadding; }

    [[nodiscard]] QFont selectedTickLabelFont() const { return mSelectedTickLabelFont; }

    [[nodiscard]] QFont selectedLabelFont() const { return mSelectedLabelFont; }

    [[nodiscard]] QColor selectedTickLabelColor() const { return mSelectedTickLabelColor; }

    [[nodiscard]] QColor selectedLabelColor() const { return mSelectedLabelColor; }

    [[nodiscard]] QPen selectedBasePen() const { return mSelectedBasePen; }

    [[nodiscard]] QPen selectedTickPen() const { return mSelectedTickPen; }

    [[nodiscard]] QPen selectedSubTickPen() const { return mSelectedSubTickPen; }

    // setters:
    void setAngle(double degrees);
    void setTicks(bool show);
    void setTickLabels(bool show);
    void setTickLabelPadding(int padding);
    void setTickLabelFont(const QFont& font);
    void setTickLabelColor(const QColor& color);
    void setTickLabelRotation(double degrees);
    void setTickLabelMode(LabelMode mode);
    void setNumberFormat(const QString& formatCode);
    void setNumberPrecision(int precision);
    void setTickLength(int inside, int outside = 0);
    void setTickLengthIn(int inside);
    void setTickLengthOut(int outside);
    void setSubTicks(bool show);
    void setSubTickLength(int inside, int outside = 0);
    void setSubTickLengthIn(int inside);
    void setSubTickLengthOut(int outside);
    void setBasePen(const QPen& pen);
    void setTickPen(const QPen& pen);
    void setSubTickPen(const QPen& pen);
    void setLabelFont(const QFont& font);
    void setLabelColor(const QColor& color);
    void setLabel(const QString& str);
    void setLabelPadding(int padding);
    void setLabelPosition(Qt::AlignmentFlag position);
    void setSelectedTickLabelFont(const QFont& font);
    void setSelectedLabelFont(const QFont& font);
    void setSelectedTickLabelColor(const QColor& color);
    void setSelectedLabelColor(const QColor& color);
    void setSelectedBasePen(const QPen& pen);
    void setSelectedTickPen(const QPen& pen);
    void setSelectedSubTickPen(const QPen& pen);

    // non-property methods:

protected:
    // The angular axis keeps its full turn: it has no data range to fit.
    bool ownDataRange(bool, QCP::SignDomain, QCPRange&, QVector<double>&) const override
    {
        return false;
    }

public:
    [[nodiscard]] double coordToAngleRad(double coord) const
    {
        return mAngleRad
            + (coord - mRange.lower) / mRange.size() * (mRangeReversed ? -2.0 * M_PI : 2.0 * M_PI);
    } // mention in doc that return doesn't wrap

    [[nodiscard]] double angleRadToCoord(double angleRad) const
    {
        return mRange.lower
            + (angleRad - mAngleRad) / (mRangeReversed ? -2.0 * M_PI : 2.0 * M_PI) * mRange.size();
    }

    void pixelToCoord(QPointF pixelPos, double& angleCoord, double& radiusCoord) const;
    [[nodiscard]] QPointF coordToPixel(double angleCoord, double radiusCoord) const;

    // The part of this axis at pos, spNone where there is none. Public as in 2.x.
    [[nodiscard]] SelectablePart getPartAt(const QPointF& pos) const override;

signals:
    void angleChanged(double angle);
    void ticksChanged(bool ticks);
    void tickLabelsChanged(bool tickLabels);
    void tickLabelPaddingChanged(int tickLabelPadding);
    void tickLabelFontChanged(const QFont& tickLabelFont);
    void tickLabelColorChanged(const QColor& tickLabelColor);
    void tickLabelRotationChanged(double tickLabelRotation);
    void tickLabelModeChanged(QCPPolarAxisAngular::LabelMode tickLabelMode);
    void numberFormatChanged(const QString& numberFormat);
    void numberPrecisionChanged(int numberPrecision);
    void tickLengthInChanged(int tickLengthIn);
    void tickLengthOutChanged(int tickLengthOut);
    void subTicksChanged(bool subTicks);
    void subTickLengthInChanged(int subTickLengthIn);
    void subTickLengthOutChanged(int subTickLengthOut);
    void basePenChanged(const QPen& basePen);
    void tickPenChanged(const QPen& tickPen);
    void subTickPenChanged(const QPen& subTickPen);
    void labelFontChanged(const QFont& labelFont);
    void labelColorChanged(const QColor& labelColor);
    void labelChanged(const QString& label);
    void labelPaddingChanged(int labelPadding);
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

    // property members:
    double mAngle, mAngleRad;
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
    QVector<QPointF> mTickVectorCosSin;
    QVector<QPointF> mSubTickVectorCosSin;
    // The boxes of the tick labels last drawn: what a click on a label lands in.
    QList<QRectF> mTickLabelBoxes;
    QCPLabelPainterPrivate mLabelPainter;

    // reimplemented virtual methods:
    virtual void parentPlotInitialized(QCustomPlot* parentPlot) override;
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    virtual void draw(QCPPainter* painter) override;
    void markAppearanceDirty() override;
    [[nodiscard]] bool scaleWillChange(const QCPScale& scale) override;
    [[nodiscard]] QSharedPointer<QCPAxisTicker> defaultTicker(const QCPScale& scale) override;
    void rangeDidChange(const QCPRange& oldRange) override;
    [[nodiscard]] bool checkLinkSource(const QCPAxisBase* source) const override;

    // non-virtual methods:
    void setupTickVectors();
    [[nodiscard]] QPen getBasePen() const;
    [[nodiscard]] QPen getTickPen() const;
    [[nodiscard]] QPen getSubTickPen() const;
    [[nodiscard]] QFont getTickLabelFont() const;
    [[nodiscard]] QFont getLabelFont() const;
    [[nodiscard]] QColor getTickLabelColor() const;
    [[nodiscard]] QColor getLabelColor() const;

private:
    Q_DISABLE_COPY_MOVE(QCPPolarAxisAngular)

    friend class QCustomPlot;
    friend class QCPPolarArea;
    friend class QCPPolarGrid;
};

// The handle of QCPPolarAxisAngular: what add<T>() returns for it.
template <typename T, typename Self>
class QCPPolarAxisAngularOps
        : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPPolarAxisAngularOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPPolarAxisAngularOps<T>>>;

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

    Ret setAngle(double degrees)
    {
        return this->apply([&](T& o) { o.setAngle(degrees); });
    }

    Ret setTicks(bool show)
    {
        return this->apply([&](T& o) { o.setTicks(show); });
    }

    Ret setTickLabels(bool show)
    {
        return this->apply([&](T& o) { o.setTickLabels(show); });
    }

    Ret setTickLabelPadding(int padding)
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

    Ret setTickLabelRotation(double degrees)
    {
        return this->apply([&](T& o) { o.setTickLabelRotation(degrees); });
    }

    Ret setNumberFormat(const QString& formatCode)
    {
        return this->apply([&](T& o) { o.setNumberFormat(formatCode); });
    }

    Ret setNumberPrecision(int precision)
    {
        return this->apply([&](T& o) { o.setNumberPrecision(precision); });
    }

    Ret setTickLength(int inside, int outside)
    {
        return this->apply([&](T& o) { o.setTickLength(inside, outside); });
    }

    Ret setSubTicks(bool show)
    {
        return this->apply([&](T& o) { o.setSubTicks(show); });
    }

    Ret setSubTickLength(int inside, int outside)
    {
        return this->apply([&](T& o) { o.setSubTickLength(inside, outside); });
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

    Ret setLabelPadding(int padding)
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
};

// The handle is complete with only this header included: the area's angularAxis() handle is usable
// without polargraph.h (a graph needs the polar area's own header).
static_assert(
    requires(qcp::HandleFor<QCPPolarAxisAngular> handle) { handle.setRange(0.0, 1.0); },
    "the angular axis handle must be complete in this header");

#endif // QCP_POLAR_ANGULARAXIS_H
