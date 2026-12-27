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

#ifndef QCP_AXIS_H
#define QCP_AXIS_H

#include <type_traits>
#include "../handle-fwd.h"
#include "coords.h"
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include "../global.h"
#include "labelrenderer.h"
Q_MOC_INCLUDE(
    "layoutelements/layoutelement-axisrect.h") // Qt6 needs this if using forward declared types in
                                               // Q_PROPERTY; path is relative to .pro
#include "../layer.h"
#include "../layout.h"
#include "../lineending.h"
#include "../vector2d.h"
#include "axis-base.h"
#include "axisticker.h"
#include "range.h"

class QCPPainter;
class QCustomPlot;
class QCPAxis;
class QCPAxisRect;
class QCPAxisPainterPrivate;
class QCPPlottable;
class QCPGraph;
class QCPCoordinateSystem;
class QCPItem;
class QCPItemAxisTag;
class QCPGridRhiLayer;
class QCPContourOverlay;
struct QCPDrawnView;

struct QCPAxisLink;

namespace qcp::detail
{
// The system of two axes of one area, raw: the library's own lookups ask it, so QCPAxis hands it the
// rect raw rather than a handle.
QCP_LIB_DECL QCPCoordinateSystem* systemOfAxes(QCPAxis* keyAxis, QCPAxis* valueAxis);
} // namespace qcp::detail

namespace qcp::transform
{
struct Snapshot;
}

class QCP_LIB_DECL QCPGrid : public QCPLayerable
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPGrid)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(bool subGridVisible READ subGridVisible WRITE setSubGridVisible NOTIFY
                   subGridVisibleChanged)
    Q_PROPERTY(bool antialiasedSubGrid READ antialiasedSubGrid WRITE setAntialiasedSubGrid NOTIFY
                   antialiasedSubGridChanged)
    Q_PROPERTY(bool antialiasedZeroLine READ antialiasedZeroLine WRITE setAntialiasedZeroLine NOTIFY
                   antialiasedZeroLineChanged)
    Q_PROPERTY(QPen pen READ pen WRITE setPen NOTIFY penChanged)
    Q_PROPERTY(QPen subGridPen READ subGridPen WRITE setSubGridPen NOTIFY subGridPenChanged)
    Q_PROPERTY(QPen zeroLinePen READ zeroLinePen WRITE setZeroLinePen NOTIFY zeroLinePenChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPGridOps<T>;

    explicit QCPGrid(QCPAxis* parentAxis);

    // getters:
    [[nodiscard]] bool subGridVisible() const { return mSubGridVisible; }

    [[nodiscard]] bool antialiasedSubGrid() const { return mAntialiasedSubGrid; }

    [[nodiscard]] bool antialiasedZeroLine() const { return mAntialiasedZeroLine; }

    [[nodiscard]] QPen pen() const { return mPen; }

    [[nodiscard]] QPen subGridPen() const { return mSubGridPen; }

    [[nodiscard]] QPen zeroLinePen() const { return mZeroLinePen; }

    // setters:
    void setSubGridVisible(bool visible);
    void setAntialiasedSubGrid(bool enabled);
    void setAntialiasedZeroLine(bool enabled);
    void setPen(const QPen& pen);
    void setSubGridPen(const QPen& pen);
    void setZeroLinePen(const QPen& pen);

signals:
    void subGridVisibleChanged(bool subGridVisible);
    void antialiasedSubGridChanged(bool antialiasedSubGrid);
    void antialiasedZeroLineChanged(bool antialiasedZeroLine);
    void penChanged(const QPen& pen);
    void subGridPenChanged(const QPen& subGridPen);
    void zeroLinePenChanged(const QPen& zeroLinePen);

protected:
    // property members:
    bool mSubGridVisible;
    bool mAntialiasedSubGrid, mAntialiasedZeroLine;
    QPen mPen, mSubGridPen, mZeroLinePen;

    // non-property members:
    QCPAxis* mParentAxis;

    // reimplemented virtual methods:
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    virtual void draw(QCPPainter* painter) override;

    // non-virtual methods:
    [[nodiscard]] bool showsZeroLine() const;
    [[nodiscard]] bool isUnderZeroLine(double tick) const;
    void drawGridLines(QCPPainter* painter) const;
    void drawSubGridLines(QCPPainter* painter) const;

private:
    void followTheme(const QCPTheme& theme) override;

    friend class QCPAxis;
    friend class QCPGridRhiLayer; // draws the same lines on the GPU
};

// The handle of a grid: what QCPAxis::grid() hands out, so \c ax->xAxis().grid().setPen(...) chains.
template <typename T, typename Self>
class QCPGridOps : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPGridOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPGridOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setPen(const QPen& pen)
    {
        return this->apply([&](T& g) { g.setPen(pen); });
    }
    Ret setSubGridPen(const QPen& pen)
    {
        return this->apply([&](T& g) { g.setSubGridPen(pen); });
    }
    Ret setZeroLinePen(const QPen& pen)
    {
        return this->apply([&](T& g) { g.setZeroLinePen(pen); });
    }
    Ret setSubGridVisible(bool visible)
    {
        return this->apply([&](T& g) { g.setSubGridVisible(visible); });
    }
    Ret setAntialiasedSubGrid(bool enabled)
    {
        return this->apply([&](T& g) { g.setAntialiasedSubGrid(enabled); });
    }
    Ret setAntialiasedZeroLine(bool enabled)
    {
        return this->apply([&](T& g) { g.setAntialiasedZeroLine(enabled); });
    }
};

class QCP_LIB_DECL QCPAxis : public QCPAxisBase
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(AxisType axisType READ axisType CONSTANT)
    Q_PROPERTY(QCPAxisRect* axisRect READ axisRect CONSTANT)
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
    Q_PROPERTY(LabelSide tickLabelSide READ tickLabelSide WRITE setTickLabelSide NOTIFY
                   tickLabelSideChanged)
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
    Q_PROPERTY(QCP::PixelLength padding READ padding WRITE setPadding NOTIFY paddingChanged)
    Q_PROPERTY(QCP::PixelLength offset READ offset WRITE setOffset NOTIFY offsetChanged)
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
    Q_PROPERTY(
        QCPLineEnding lowerEnding READ lowerEnding WRITE setLowerEnding NOTIFY lowerEndingChanged)
    Q_PROPERTY(
        QCPLineEnding upperEnding READ upperEnding WRITE setUpperEnding NOTIFY upperEndingChanged)
    Q_PROPERTY(std::shared_ptr<QCPLabelRenderer> labelRenderer READ installedLabelRenderer WRITE
                   setLabelRenderer NOTIFY labelRendererChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPAxisOps<T>;

    /*!
      Defines at which side of the axis rect the axis will appear. This also affects how the tick
      marks are drawn, on which side the labels are placed etc.
    */
    enum AxisType
    {
        atLeft = 0x01 ///< <tt>0x01</tt> Axis is vertical and on the left side of the axis rect
        ,
        atRight = 0x02 ///< <tt>0x02</tt> Axis is vertical and on the right side of the axis rect
        ,
        atTop = 0x04 ///< <tt>0x04</tt> Axis is horizontal and on the top side of the axis rect
        ,
        atBottom
        = 0x08 ///< <tt>0x08</tt> Axis is horizontal and on the bottom side of the axis rect
    };
    Q_ENUM(AxisType)
    Q_DECLARE_FLAGS(AxisTypes, AxisType)
    Q_FLAG(AxisTypes)

    /*!
      Defines on which side of the axis the tick labels (numbers) shall appear.

      \see setTickLabelSide
    */
    enum LabelSide
    {
        lsInside ///< Tick labels will be displayed inside the axis rect and clipped to the inner
                 ///< axis rect
        ,
        lsOutside ///< Tick labels will be displayed outside the axis rect
    };
    Q_ENUM(LabelSide)

    explicit QCPAxis(QCPAxisRect* parent, AxisType type);
    virtual ~QCPAxis() override;

    // getters:
    //! True while the destructor runs: a removal a slot asks for during it is no mistake, the axis
    //! being already unlisted. \see QCPLayerable::isBeingDestroyed()
    [[nodiscard]] AxisType axisType() const { return mAxisType; }

    // Out of line: it reads the base's area pointer, and the rect type is complete in the .cpp.
    [[nodiscard]] QCPAxisRectOps<QCPAxisRect> axisRect() const;

    [[nodiscard]] QCPAxisRectOps<QCPAxisRect> area() const;

    [[nodiscard]] bool ticks() const { return mTicks; }

    [[nodiscard]] bool tickLabels() const { return mTickLabels; }

    [[nodiscard]] QCP::PixelLength tickLabelPadding() const;

    [[nodiscard]] QFont tickLabelFont() const { return mTickLabelFont; }

    [[nodiscard]] QColor tickLabelColor() const { return mTickLabelColor; }

    [[nodiscard]] QCP::Degrees tickLabelRotation() const;
    [[nodiscard]] LabelSide tickLabelSide() const;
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

    //! Makes an arrow-shaped label on this axis at \a value; an empty \a text shows the value as
    //! the axis labels it. The plot owns it, and it goes with the axis.
    [[nodiscard]] QCPHandle<QCPItemAxisTag> addTag(double value, const QString& text = { });

    //! The typesetter this axis labels through: what \ref setLabelRenderer installed, or
    //! QCPLabelRenderer::defaultRenderer() while it installed none. Never null.
    [[nodiscard]] std::shared_ptr<QCPLabelRenderer> labelRenderer() const;

    [[nodiscard]] QCP::PixelLength labelPadding() const;

    [[nodiscard]] QCP::PixelLength padding() const { return QCP::PixelLength { double(mPadding) }; }

    [[nodiscard]] QCP::PixelLength offset() const;

    [[nodiscard]] QFont selectedTickLabelFont() const { return mSelectedTickLabelFont; }

    [[nodiscard]] QFont selectedLabelFont() const { return mSelectedLabelFont; }

    [[nodiscard]] QColor selectedTickLabelColor() const { return mSelectedTickLabelColor; }

    [[nodiscard]] QColor selectedLabelColor() const { return mSelectedLabelColor; }

    [[nodiscard]] QPen selectedBasePen() const { return mSelectedBasePen; }

    [[nodiscard]] QPen selectedTickPen() const { return mSelectedTickPen; }

    [[nodiscard]] QPen selectedSubTickPen() const { return mSelectedSubTickPen; }

    [[nodiscard]] QCPLineEnding lowerEnding() const;
    [[nodiscard]] QCPLineEnding upperEnding() const;

    [[nodiscard]] QCPGridOps<QCPGrid> grid() const;

    // Never creates a grid: null once the user deleted it. For internal draw and dirty-marking
    // paths, which must not bring back a deleted grid.
    [[nodiscard]] qcp::HandleFor<QCPGrid> gridIfExists() const;

    // setters:
    void setTicks(bool show);
    void setTickLabels(bool show);
    void setTickLabelPadding(QCP::PixelLength padding);
    void setTickLabelFont(const QFont& font);
    void setTickLabelColor(const QColor& color);
    void setTickLabelRotation(QCP::Degrees degrees);
    void setTickLabelSide(LabelSide side);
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
    //! The colour of the label, the tick labels and of the base, tick and sub-tick pens.
    void setColor(const QColor& color);
    void setLabel(const QString& str);
    //! Draws the label through \a renderer, which the axis shares: one renderer can serve many axes.
    //! Null gives QCPLabelRenderer::defaultRenderer() back, whichever that is when the axis draws;
    //! QCPLabelRenderer::plainRenderer() draws the label as plain text.
    void setLabelRenderer(std::shared_ptr<QCPLabelRenderer> renderer);
    void setLabelPadding(QCP::PixelLength padding);
    void setPadding(QCP::PixelLength padding);
    void setOffset(QCP::PixelLength offset);
    void setSelectedTickLabelFont(const QFont& font);
    void setSelectedLabelFont(const QFont& font);
    void setSelectedTickLabelColor(const QColor& color);
    void setSelectedLabelColor(const QColor& color);
    void setSelectedBasePen(const QPen& pen);
    void setSelectedTickPen(const QPen& pen);
    void setSelectedSubTickPen(const QPen& pen);
    void setLowerEnding(const QCPLineEnding& ending);
    void setUpperEnding(const QCPLineEnding& ending);

    // non-property methods:
    Qt::Orientation orientation() const { return mOrientation; }

    [[nodiscard]] int pixelOrientation() const
    {
        return rangeReversed() != (orientation() == Qt::Vertical) ? -1 : 1;
    }

    void setScaleRatio(const QCPHandle<QCPAxis>& otherAxis, double ratio = 1.0);
    //! The category names of this axis, empty when its ticker is no category ticker.
    [[nodiscard]] QStringList categories() const;
    //! Installs a category ticker with \a names and, when there is at least one, sets the range to
    //! (-0.5, n - 0.5).
    void setCategories(const QStringList& names);
    //! The index of \a name in this axis' categories, -1 when the name is unknown or the ticker is
    //! no category ticker.
    [[nodiscard]] qsizetype categoryIndex(const QString& name) const;
protected:
    [[nodiscard]] bool ownDataRange(bool onlyVisiblePlottables, QCP::SignDomain signDomain, QCPRange& range,
                      QVector<double>& sticky) const override;
    [[nodiscard]] QCPAxis* doLinkSource() const override;
    [[nodiscard]] QCPAxis* doMoveTarget() const override;

public:
    [[nodiscard]] double pixelToCoord(double value) const;
    [[nodiscard]] double coordToPixel(double value) const;

    // linked axes:
    [[nodiscard]] QCPAxisOps<QCPAxis> linkSource() const;

    //! The axis a range move of this one acts on: the link's source when linked.
    [[nodiscard]] QCPAxisOps<QCPAxis> moveTarget() const;
    /*! \internal \a pixel seen on the move target's rect, at the same fraction of the axis. */
    [[nodiscard]] double pixelOnMoveTarget(double pixel) const;
    [[nodiscard]] QList<QCPGraphOps<QCPGraph>> graphs() const;
    [[nodiscard]] QList<QCPItemOps<QCPItem>> items() const;

    [[nodiscard]] static AxisType marginSideToAxisType(QCP::MarginSide side);

    [[nodiscard]] static Qt::Orientation orientation(AxisType type)
    {
        return type == atBottom || type == atTop ? Qt::Horizontal : Qt::Vertical;
    }

    [[nodiscard]] static AxisType opposite(AxisType type);

    // The part of this axis at pos, spNone where there is none. Public as in 2.x.
    [[nodiscard]] SelectablePart getPartAt(const QPointF& pos) const override;

signals:
    void labelChanged(const QString& label);
    void ticksChanged(bool ticks);
    void tickLabelsChanged(bool tickLabels);
    void tickLabelPaddingChanged(QCP::PixelLength tickLabelPadding);
    void tickLabelFontChanged(const QFont& tickLabelFont);
    void tickLabelColorChanged(const QColor& tickLabelColor);
    void tickLabelRotationChanged(QCP::Degrees tickLabelRotation);
    void tickLabelSideChanged(QCPAxis::LabelSide tickLabelSide);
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
    void labelPaddingChanged(QCP::PixelLength labelPadding);
    void paddingChanged(QCP::PixelLength padding);
    void offsetChanged(QCP::PixelLength offset);
    void selectedTickLabelFontChanged(const QFont& selectedTickLabelFont);
    void selectedLabelFontChanged(const QFont& selectedLabelFont);
    void selectedTickLabelColorChanged(const QColor& selectedTickLabelColor);
    void selectedLabelColorChanged(const QColor& selectedLabelColor);
    void selectedBasePenChanged(const QPen& selectedBasePen);
    void selectedTickPenChanged(const QPen& selectedTickPen);
    void selectedSubTickPenChanged(const QPen& selectedSubTickPen);
    void lowerEndingChanged(const QCPLineEnding& lowerEnding);
    void upperEndingChanged(const QCPLineEnding& upperEnding);
    void labelRendererChanged(const std::shared_ptr<QCPLabelRenderer>& labelRenderer);

protected:
    // property members:
    // axis base:
    AxisType mAxisType;
    // int mOffset; // in QCPAxisPainter
    int mPadding;
    QPen mBasePen, mSelectedBasePen;
    // QCPLineEnding mLowerEnding, mUpperEnding; // in QCPAxisPainter
    //  axis label:
    // int mLabelPadding; // in QCPAxisPainter
    QString mLabel;
    std::shared_ptr<QCPLabelRenderer> mLabelRenderer; // null: the default renderer
    QFont mLabelFont, mSelectedLabelFont;
    //! The fonts came from the plot-less constructor, so joining a plot refreshes them.
    bool mLabelFontFromPlot = false;
    bool mSelectedLabelFontFromPlot = false;
    QColor mLabelColor, mSelectedLabelColor;
    // tick labels:
    // int mTickLabelPadding; // in QCPAxisPainter
    bool mTickLabels;
    // double mTickLabelRotation; // in QCPAxisPainter
    QFont mTickLabelFont, mSelectedTickLabelFont;
    //! The font came from the plot-less constructor, so joining a plot refreshes it.
    bool mTickLabelFontFromPlot = false;
    bool mSelectedTickLabelFontFromPlot = false;
    QColor mTickLabelColor, mSelectedTickLabelColor;
    int mNumberPrecision;
    QLatin1Char mNumberFormatChar;
    bool mNumberBeautifulPowers;
    // bool mNumberMultiplyCross; // QCPAxisPainter
    //  ticks and subticks:
    bool mTicks;
    bool mSubTicks;
    // int mTickLengthIn, mTickLengthOut, mSubTickLengthIn, mSubTickLengthOut; // QCPAxisPainter
    QPen mTickPen, mSelectedTickPen;
    QPen mSubTickPen, mSelectedSubTickPen;

    // non-property members:
    mutable QCPHandle<QCPGrid> mGrid;
    QCPAxisPainterPrivate* mAxisPainter;
    bool mCachedMarginValid;
    int mCachedMargin;
    bool mDragging;
    QCPRange mDragStartRange;
    // The axis mDragStartRange belongs to: the link's source when the strip drags a linked axis.
    QPointer<QCPAxis> mDragTarget;
    QCP::AntialiasedElements mAADragBackup, mNotAADragBackup;

    // introduced virtual methods:
    [[nodiscard]] virtual int calculateMargin();
    void applyTickLabelFormat() const;
    [[nodiscard]] int tickLabelExtent() const;
    // A scale change stales the margin and every item tree of the plot, then moves the axes that
    // follow this one.
    [[nodiscard]] virtual bool scaleWillChange(const QCPScale& scale) override;
    // A look change moves every axis, grid and plottable of the rect.
    virtual void markAppearanceDirty() override;
    //! The body of a plain setter on a cartesian axis: markAppearanceDirty() replaces update().
    template <typename Value, typename Owner, typename Arg>
    void change(Value& member, const std::type_identity_t<Value>& value,
                void (Owner::*changed)(Arg))
    {
        this->changeWith(member, value, changed, [this] { markAppearanceDirty(); });
    }
    [[nodiscard]] virtual bool checkLinkSource(const QCPAxisBase* source) const override;
    virtual void rangeDidChange(const QCPRange& oldRange) override;

    // reimplemented virtual methods:
    virtual void parentPlotInitialized(QCustomPlot* parentPlot) override;
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    virtual void draw(QCPPainter* painter) override;
    // events:
    virtual void mousePressEvent(QMouseEvent* event, const QVariant& details) override;
    virtual void mouseMoveEvent(QMouseEvent* event, const QPointF& startPos) override;
    virtual void mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos) override;
    virtual void wheelEvent(QWheelEvent* event) override;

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
    Q_DISABLE_COPY_MOVE(QCPAxis)

    void markMarginDirty()
    {
        mCachedMarginValid = false;
        markAppearanceDirty();
    }
    void followTheme(const QCPTheme& theme) override;
    [[nodiscard]] double linkedCoordToPixel(double value) const;
    [[nodiscard]] double linkedPixelToCoord(double value) const;
    [[nodiscard]] double plainCoordToPixel(double value) const;
    [[nodiscard]] double plainPixelToCoord(double value) const;
    //! Where the value range sits on the axis: the pixel of its lower end and the step to its upper.
    struct PixelSpan
    {
        double origin;
        double extent;
    };
    [[nodiscard]] PixelSpan pixelSpan() const;
    [[nodiscard]] double fractionOfValue(double value) const;
    [[nodiscard]] double valueOfFraction(double fraction) const;
    [[nodiscard]] bool isOffLogScale(double value) const;
    [[nodiscard]] double offLogScalePixel() const;

    //! The rect this axis draws in raw, for the per-object and per-frame paths. Defined in axis.cpp.
    [[nodiscard]] QCPAxisRect* axisRectRaw() const;
    //! The grid raw, null until gridIfExists() would answer one: the range-change mark pass.
    [[nodiscard]] QCPGrid* gridRaw() const { return mGrid.get(); }
    //! The installed typesetter raw, null when none: the Q_PROPERTY, which cannot hold a reference.
    [[nodiscard]] std::shared_ptr<QCPLabelRenderer> installedLabelRenderer() const
    {
        return mLabelRenderer;
    }

    //! The range's ends in the scale's own space, with the range and scale they came from.
    struct ScaledEnds
    {
        QCPRange range;
        QCPScale scale;
        double lower = 0.0;
        double upper = 0.0;
        bool valid = false;
    };
    //! The ends the symlog pixel mapping interpolates between: two logarithms that only move with
    //! the range or the scale, kept next to the pair they came from.
    [[nodiscard]] const ScaledEnds& scaledEnds() const
    {
        if (!mScaledEnds.valid || !(mScaledEnds.range == mRange) || !(mScaledEnds.scale == mScale))
        {
            mScaledEnds.lower = mScale.toScale(mRange.lower);
            mScaledEnds.upper = mScale.toScale(mRange.upper);
            mScaledEnds.range = mRange;
            mScaledEnds.scale = mScale;
            mScaledEnds.valid = true;
        }
        return mScaledEnds;
    }
    mutable ScaledEnds mScaledEnds;

    friend class QCustomPlot;
    friend class QCPGrid;
    friend class QCPAxisRect;
    friend class QCPLayer; // pixelOffset() reads the rect raw per plottable
    friend class QCPItemAxisTag; // reads the tick label format and ticker
    friend class QCPGridRhiLayer; // groups axes by rect while rebuilding grid geometry
    friend class QCPContourOverlay; // records label tiles through the rect
    friend class QCPPlottable; // axisRectOf reads the rect raw per bar
    friend class QCPCartesianSystem; // clipRect and contains read the rect per hit test
    friend struct qcp::transform::Snapshot; // take reads the rect per axis snapshot
    friend QCPCoordinateSystem* qcp::detail::systemOfAxes(QCPAxis*, QCPAxis*);
    friend QCP_LIB_DECL QCPDrawnView qcpDrawnViewOf(const QCPItem& item, QRect clip);
    friend QCP_LIB_DECL QCPDrawnView qcpDrawnViewOf(const QCPPlottable& plottable, QRect clip);
};
Q_DECLARE_OPERATORS_FOR_FLAGS(QCPAxis::AxisTypes)

//! Where a tick label starts and ends along its axis; none for an empty label.
using QCPTickLabelSpan = std::optional<std::pair<double, double>>;

class QCPAxisPainterPrivate
{
public:
    explicit QCPAxisPainterPrivate(QCustomPlot* parentPlot);
    virtual ~QCPAxisPainterPrivate();

    virtual void draw(QCPPainter* painter);
    [[nodiscard]] virtual int size();
    void clearCache();
    //! The plot whose pixel ratio, hints and locale this painter reads: a taken area brings it to
    //! another one, and the cached labels were measured for the old one.
    void setParentPlot(QCustomPlot* parentPlot);

    [[nodiscard]] QSize largestTickLabel(const QVector<QString>& labels);

    [[nodiscard]] QRect axisSelectionBox() const { return mAxisSelectionBox; }

    [[nodiscard]] QRect tickLabelsSelectionBox() const { return mTickLabelsSelectionBox; }

    [[nodiscard]] QRect labelSelectionBox() const { return mLabelSelectionBox; }

    // public property members:
    QCPAxis::AxisType type;
    QPen basePen;
    QCPLineEnding lowerEnding, upperEnding; // directly accessed by QCPAxis setters/getters
    int labelPadding; // directly accessed by QCPAxis setters/getters
    QFont labelFont;
    QColor labelColor;
    QString label;
    std::shared_ptr<QCPLabelRenderer> labelRenderer;
    int tickLabelPadding; // directly accessed by QCPAxis setters/getters
    double tickLabelRotation; // directly accessed by QCPAxis setters/getters
    QCPAxis::LabelSide tickLabelSide; // directly accessed by QCPAxis setters/getters
    bool substituteExponent;
    bool numberMultiplyCross; // directly accessed by QCPAxis setters/getters
    int tickLengthIn, tickLengthOut, subTickLengthIn,
        subTickLengthOut; // directly accessed by QCPAxis setters/getters
    QPen tickPen, subTickPen;
    QFont tickLabelFont;
    QColor tickLabelColor;
    QRect axisRect, viewportRect;
    int offset; // directly accessed by QCPAxis setters/getters
    bool abbreviateDecimalPowers;
    bool reversedEndings;

    QVector<double> subTickPositions;
    QVector<double> tickPositions;
    QVector<QString> tickLabels;
    bool skipTickDrawing = false;
    //! Ticks are category indices and the first one's index: crowded labels thin by index.
    bool numberedTicks = false;
    long long firstTickIndex = 0;

protected:
    struct CachedLabel
    {
        QPointF offset;
        QPixmap pixmap;
    };

    struct TickLabelData
    {
        QString basePart, expPart, suffixPart;
        QRect baseBounds, expBounds, suffixBounds, totalBounds, rotatedTotalBounds;
        QFont baseFont, expFont;
    };

    // Laying out the axis label is costly (a QTextLayout, or a LaTeX parse) and it rarely
    // changes, so its size and a picture of it are kept until one of these changes.
    struct AxisLabelKey
    {
        std::shared_ptr<QCPLabelRenderer> renderer;
        QString text;
        QFont font;
        QColor color;
        bool operator==(const AxisLabelKey&) const = default;
    };

    struct CachedAxisLabel
    {
        AxisLabelKey key;
        QSize size;
        QSize box;
        double dpr = 0.;
        QString drawn; // the text in the picture: the label, or its elided form
        QPixmap pixmap;
    };

    QCustomPlot* mParentPlot;
    CachedAxisLabel mAxisLabel;
    QByteArray mLabelParameterHash; // to determine whether mLabelCache needs to be cleared due to
                                    // changed parameters
    QCache<QString, CachedLabel> mLabelCache;
    QRect mAxisSelectionBox, mTickLabelsSelectionBox, mLabelSelectionBox;
    QFont mCachedMetricsFont;
    QFontMetrics mCachedFontMetrics {QFont()};
    // Along the axis, where the tick label drawn last spans; empty before the first of a draw.
    QCPTickLabelSpan mLastTickLabelSpan;

    [[nodiscard]] QSize axisLabelSize();
    [[nodiscard]] bool overlapsLastTickLabel(double from, double to);
    void drawLabelInRect(QCPPainter* painter, const QRect& rect);
    [[nodiscard]] virtual QByteArray generateLabelParameterHash() const;
    [[nodiscard]] const QFontMetrics& fontMetricsFor(const QFont& font);

    [[nodiscard]] QPointF snappedToDevicePixels(const QPointF& point) const;
    virtual void placeTickLabel(QCPPainter* painter, double position, int distanceToAxis,
                                const QString& text, QSize* tickLabelsSize);
    virtual void drawTickLabel(QCPPainter* painter, double x, double y,
                               const TickLabelData& labelData) const;
    [[nodiscard]] virtual TickLabelData getTickLabelData(const QFont& font, const QString& text);
    [[nodiscard]] virtual QPointF getTickLabelDrawOffset(const TickLabelData& labelData) const;
    virtual void getMaxTickLabelSize(const QFont& font, const QString& text,
                                     QSize* tickLabelsSize);

private:
    void invalidateLabelCacheIfStale();
    [[nodiscard]] QPoint axisOrigin() const;
    [[nodiscard]] QPointF paintCorrection() const;
    QLineF drawBaseline(QCPPainter* painter, const QPoint& origin);
    void drawTicks(QCPPainter* painter, const QPoint& origin,
                   const QVector<double>& positions, int lengthIn, int lengthOut,
                   const QPen& pen);
    void drawEndings(QCPPainter* painter, const QLineF& baseLine);
    std::vector<QCPTickLabelSpan> tickLabelSpans(int count);
    int drawTickLabels(QCPPainter* painter, int margin, QSize& tickLabelsSize);
    QSize drawAxisLabel(QCPPainter* painter, const QPoint& origin, int margin);
    void updateSelectionBoxes(const QPoint& origin, const QSize& tickLabelsSize,
                              const QSize& labelSize);
};

// The handle of an axis: the layerable setters and the axis' own.
template <typename T, typename Self>
class QCPAxisOps : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPAxisOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPAxisOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    //! The axis' grid as a fluent handle, empty on a dead handle: \c ax.grid().setPen(pen).
    [[nodiscard]] QCPGridOps<QCPGrid> grid() const
    {
        T* axis = this->get();
        return axis ? axis->grid() : QCPGridOps<QCPGrid> { };
    }
    Ret setLabel(const QString& text)
    {
        return this->apply([&](T& a) { a.setLabel(text); });
    }
    Ret setRange(double lower, double upper)
    {
        return this->apply([&](T& a) { a.setRange(lower, upper); });
    }
    //! \overload Takes a range value, as the axis and rescaleAxes() hand one out.
    Ret setRange(const QCPRange& range)
    {
        return this->apply([&](T& a) { a.setRange(range); });
    }
    Ret setScale(const QCPScale& scale)
    {
        return this->apply([&](T& a) { a.setScale(scale); });
    }
    Ret setColor(const QColor& color)
    {
        return this->apply([&](T& a) { a.setColor(color); });
    }
    Ret setTicker(const QSharedPointer<QCPAxisTicker>& ticker)
    {
        return this->apply([&](T& a) { a.setTicker(ticker); });
    }
    Ret setCategories(const QStringList& names)
    {
        return this->apply([&](T& a) { a.setCategories(names); });
    }
    [[nodiscard]] QStringList categories() const
    {
        T* axis = this->get();
        return axis ? axis->categories() : QStringList { };
    }
    [[nodiscard]] qsizetype categoryIndex(const QString& name) const
    {
        T* axis = this->get();
        return axis ? axis->categoryIndex(name) : -1;
    }
    Ret setTicks(bool show)
    {
        return this->apply([&](T& a) { a.setTicks(show); });
    }
    Ret setSubTicks(bool show)
    {
        return this->apply([&](T& a) { a.setSubTicks(show); });
    }
    Ret setTickLabels(bool show)
    {
        return this->apply([&](T& a) { a.setTickLabels(show); });
    }

    Ret setTickLengthIn(const QCP::PixelLength& inside)
    {
        return this->apply([&](T& a) { a.setTickLengthIn(inside); });
    }
    Ret setTickLengthOut(const QCP::PixelLength& outside)
    {
        return this->apply([&](T& a) { a.setTickLengthOut(outside); });
    }
    Ret setSubTickLengthIn(const QCP::PixelLength& inside)
    {
        return this->apply([&](T& a) { a.setSubTickLengthIn(inside); });
    }
    Ret setSubTickLengthOut(const QCP::PixelLength& outside)
    {
        return this->apply([&](T& a) { a.setSubTickLengthOut(outside); });
    }

    Ret setNumberFormat(const QCP::NumberFormat& format)
    {
        return this->apply([&](T& a) { a.setNumberFormat(format); });
    }
    //! Chains \ref QCPAxis::setUpperEnding.
    Ret setUpperEnding(const QCPLineEnding& ending)
    {
        return this->apply([&](T& a) { a.setUpperEnding(ending); });
    }

    //! Sets the rotation of the tick labels, in degrees. \since 3.0
    Ret setTickLabelRotation(QCP::Degrees degrees)
    {
        return this->apply([&](T& a) { a.setTickLabelRotation(degrees); });
    }
    Ret setRangeReversed(bool reversed)
    {
        return this->apply([&](T& a) { a.setRangeReversed(reversed); });
    }
    Ret setRangeDraggable(bool draggable)
    {
        return this->apply([&](T& a) { a.setRangeDraggable(draggable); });
    }
    Ret setRangeZoomable(bool zoomable)
    {
        return this->apply([&](T& a) { a.setRangeZoomable(zoomable); });
    }
    //! Chains \ref QCPAxisBase::setAutoscale.
    Ret setAutoscale(bool enabled)
    {
        return this->apply([&](T& a) { a.setAutoscale(enabled); });
    }
    //! Chains \ref QCPAxisBase::rescale: fits the range to the data now, and stops the autoscale.
    Ret rescale(const QCPRescaleOptions& options = { })
    {
        return this->apply([&](T& a) { a.rescale(options); });
    }
    Ret linkTo(const QCPHandle<QCPAxis>& source, const QCPAxisFunction& forward = {},
               const QCPAxisFunction& inverse = {})
    {
        return this->apply([&](T& a) { a.linkTo(source, forward, inverse); });
    }
    Ret setTickLabelPadding(QCP::PixelLength padding)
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
    Ret setTickLabelSide(QCPAxis::LabelSide side)
    {
        return this->apply([&](T& o) { o.setTickLabelSide(side); });
    }
    Ret setNumberPrecision(int precision)
    {
        return this->apply([&](T& o) { o.setNumberPrecision(precision); });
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
    Ret setLabelRenderer(const std::shared_ptr<QCPLabelRenderer>& renderer)
    {
        return this->apply([&](T& o) { o.setLabelRenderer(renderer); });
    }
    Ret setLabelPadding(QCP::PixelLength padding)
    {
        return this->apply([&](T& o) { o.setLabelPadding(padding); });
    }
    Ret setPadding(QCP::PixelLength padding)
    {
        return this->apply([&](T& o) { o.setPadding(padding); });
    }
    Ret setOffset(QCP::PixelLength offset)
    {
        return this->apply([&](T& o) { o.setOffset(offset); });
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
    Ret setLowerEnding(const QCPLineEnding& ending)
    {
        return this->apply([&](T& o) { o.setLowerEnding(ending); });
    }
    Ret setScaleRatio(const QCPHandle<QCPAxis>& otherAxis, double ratio = 1.0)
    {
        return this->apply([&](T& o) { o.setScaleRatio(otherAxis, ratio); });
    }
    Ret setRangeLower(double lower)
    {
        return this->apply([&](T& o) { o.setRangeLower(lower); });
    }
    Ret setRangeUpper(double upper)
    {
        return this->apply([&](T& o) { o.setRangeUpper(upper); });
    }
    Ret setRescaleMargin(double fraction)
    {
        return this->apply([&](T& o) { o.setRescaleMargin(fraction); });
    }
    Ret setSelectableParts(const QCPAxisBase::SelectableParts& selectableParts)
    {
        return this->apply([&](T& o) { o.setSelectableParts(selectableParts); });
    }
    Ret setSelectedParts(const QCPAxisBase::SelectableParts& selectedParts)
    {
        return this->apply([&](T& o) { o.setSelectedParts(selectedParts); });
    }
};

#endif // QCP_AXIS_H
