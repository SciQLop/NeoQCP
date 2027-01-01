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

#ifndef QCP_LAYOUTELEMENT_COLORSCALE_H
#define QCP_LAYOUTELEMENT_COLORSCALE_H

#include "../axis/axis.h"
#include "../coords.h"
#include "../fit-options.h"
#include "../colorgradient.h"
#include "../global.h"
#include "../handle-fwd.h"
#include "../layout.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include <functional>

class QCPPainter;
class QCustomPlot;
class QCPArea;
class QCPColorMap;
class QCPColorScale;
class QCPColorMapped;
class QCPLayer;

namespace qcp::detail
{
//! The data range that shows data between \a bounds: \a bounds, or for data of one value a range as wide
//! as \a current with the value in its middle.
[[nodiscard]] QCPRange showableDataRange(const QCPRange& bounds, const QCPRange& current,
                                         const QCPScale& scale);
}

class QCPColorScaleAxisRectPrivate : public QCPAxisRect
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPColorScaleAxisRectPrivate)

public:
    explicit QCPColorScaleAxisRectPrivate(QCPColorScale* parentColorScale);

protected:
    QCPColorScale* mParentColorScale;
    QImage mGradientImage;
    bool mGradientImageInvalidated;

    // re-using some methods of QCPAxisRect to make them available to friend class QCPColorScale
    using QCPAxisRect::calculateAutoMargin;
    using QCPAxisRect::mouseMoveEvent;
    using QCPAxisRect::mousePressEvent;
    using QCPAxisRect::mouseReleaseEvent;
    using QCPAxisRect::wheelEvent;
    virtual void draw(QCPPainter* painter) override;
    void updateGradientImage();
    void drawBands(QCPPainter* painter) const;
    Q_SLOT void axisSelectionChanged();
    Q_SLOT void axisSelectableChanged();
    friend class QCPColorScale;
};

/*!
  The colour scale an area owns and places in its margin: creation, the room it needs, its
  placement, its users' visibility and its leaving and joining the plot, all in one place shared
  by QCPAxisRect and QCPPolarArea.
*/
class QCP_LIB_DECL QCPColorScaleHost
{
public:
    explicit QCPColorScaleHost(QCPArea& owner);

    //! Whether the area places a scale: it named the layer the scale goes on.
    [[nodiscard]] bool allowed() const { return bool(mLayerProvider); }
    void setLayerProvider(std::function<QCPLayer*()> provider)
    {
        mLayerProvider = std::move(provider);
    }

    [[nodiscard]] QCPColorScale* ensure();
    [[nodiscard]] QCPColorScale* used() const;
    [[nodiscard]] QCPColorScale* raw() const { return mScale.data(); }
    [[nodiscard]] int extent() const;
    void place(int topInset = 0);
    [[nodiscard]] int margin(QCP::MarginSide side, int base) const;
    [[nodiscard]] QCP::PixelLength gap() const { return mGap; }
    void setGap(QCP::PixelLength gap) { mGap = gap; }
    void destroy();
    void leavePlot();
    void joinPlot(QCustomPlot* parentPlot);
    void beginLayout(QCPLayoutElement::UpdatePhase phase);
    void endLayout(QCPLayoutElement::UpdatePhase phase, int topInset = 0);

private:
    QCPArea* mOwner = nullptr;
    QPointer<QCPColorScale> mScale;
    QCP::PixelLength mGap { 8.0 };
    std::function<QCPLayer*()> mLayerProvider;
};

class QCP_LIB_DECL QCPColorScale : public QCPLayoutElement
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCPAxis::AxisType type READ type WRITE setType NOTIFY typeChanged)
    Q_PROPERTY(QCPRange dataRange READ dataRange WRITE setDataRange NOTIFY dataRangeChanged)
    Q_PROPERTY(QCPScale dataScale READ dataScale WRITE setDataScale NOTIFY dataScaleChanged)
    Q_PROPERTY(QCPColorGradient gradient READ gradient WRITE setGradient NOTIFY gradientChanged)
    Q_PROPERTY(QString label READ label WRITE setLabel NOTIFY labelChanged)
    Q_PROPERTY(QCP::PixelLength barWidth READ barWidth WRITE setBarWidth NOTIFY barWidthChanged)
    Q_PROPERTY(bool rangeDrag READ rangeDrag WRITE setRangeDrag NOTIFY rangeDragChanged)
    Q_PROPERTY(bool rangeZoom READ rangeZoom WRITE setRangeZoom NOTIFY rangeZoomChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPColorScaleOps<T>;

    explicit QCPColorScale(QCustomPlot* parentPlot);
    virtual ~QCPColorScale() override;

    // getters:
    [[nodiscard]] qcp::HandleFor<QCPAxis> axis() const
    {
        return qcp::makeHandle<qcp::HandleFor<QCPAxis>>(mColorAxis);
    }

    [[nodiscard]] QCPAxis::AxisType type() const { return mType; }

    [[nodiscard]] QCPRange dataRange() const { return mDataRange; }

    [[nodiscard]] const QCPScale& dataScale() const { return mDataScale; }

    [[nodiscard]] QCPColorGradient gradient() const { return mGradient; }

    [[nodiscard]] QString label() const;

    [[nodiscard]] QCP::PixelLength barWidth() const { return QCP::PixelLength { double(mBarWidth) }; }

    [[nodiscard]] bool rangeDrag() const;
    [[nodiscard]] bool rangeZoom() const;

    // setters:
    void setType(QCPAxis::AxisType type);
    Q_SLOT void setDataRange(const QCPRange& dataRange);
    Q_SLOT void setDataScale(const QCPScale& scale);
    Q_SLOT void setGradient(const QCPColorGradient& gradient);
    void setLabel(const QString& str);
    void setBarWidth(QCP::PixelLength width);
    void setRangeDrag(bool enabled);
    void setRangeZoom(bool enabled);

    // non-property methods:
    [[nodiscard]] QList<QCPColorMapOps<QCPColorMap>> colorMaps() const;

    //! Every plottable that takes its gradient, range and data scale from this scale.
    [[nodiscard]] QList<QCPHandle<QCPColorMapped>> users() const;

    void rescaleDataRange(const QCPColorFitOptions& options = { });

    // reimplemented virtual methods:
    virtual void updateLayout(UpdatePhase phase) override;

signals:
    void dataRangeChanged(const QCPRange& newRange);
    void dataScaleChanged(const QCPScale& scale);
    void gradientChanged(const QCPColorGradient& newGradient);
    void typeChanged(QCPAxis::AxisType type);
    void labelChanged(const QString& label);
    void barWidthChanged(QCP::PixelLength barWidth);
    void rangeDragChanged(bool rangeDrag);
    void rangeZoomChanged(bool rangeZoom);

protected:
    // property members:
    QCPAxis::AxisType mType;
    QCPRange mDataRange;
    QCPScale mDataScale;
    QCPColorGradient mGradient;
    int mBarWidth;

    // non-property members:
    QPointer<QCPColorScaleAxisRectPrivate> mAxisRect;
    QCPHandle<QCPAxis> mColorAxis;
    QList<QCPColorMapped*> mUsers;
    // The area that owns and places this scale, null for a scale the user put in a layout.
    QPointer<QCPLayoutElement> mOwnerRect;

    // reimplemented virtual methods:
    virtual void initializeOwnedParts(QCustomPlot* parentPlot) override;
    virtual void leaveThePlot() override;
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    [[nodiscard]] virtual int calculateAutoMargin(QCP::MarginSide side) override;
    // events:
    virtual void mousePressEvent(QMouseEvent* event, const QVariant& details) override;
    virtual void mouseMoveEvent(QMouseEvent* event, const QPointF& startPos) override;
    virtual void mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos) override;
    virtual void wheelEvent(QWheelEvent* event) override;

private:
    Q_DISABLE_COPY_MOVE(QCPColorScale)

    // The owner reports a user or size change, which moves the margin the scale sits in.
    void usersChanged();
    // Shows the steps its users show, when they all show the same, with a tick at each level.
    void followBands();
    [[nodiscard]] QCPColorBands commonBands() const;
    void setLevelTicker();

    QCPColorBands mBands;
    QSharedPointer<QCPAxisTicker> mLevelTicker;
    QSharedPointer<QCPAxisTicker> mReplacedTicker; // back when there are no steps any more

    friend class QCPAxisRect;
    friend class QCPPolarArea;
    friend class QCPColorScaleAxisRectPrivate;
    friend class QCPColorScaleHost;
    friend class QCPColorMapped;
};

// The handle of a colour scale: created in the layout by QCustomPlot::add<QCPColorScale>(row,
// column).
template <typename T, typename Self>
class QCPColorScaleOps : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPColorScaleOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPColorScaleOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    Ret setType(QCPAxis::AxisType type)
    {
        return this->apply([&](T& p) { p.setType(type); });
    }

    Ret setLabel(const QString& label)
    {
        return this->apply([&](T& p) { p.setLabel(label); });
    }

    Ret setBarWidth(const QCP::PixelLength& width)
    {
        return this->apply([&](T& p) { p.setBarWidth(width); });
    }

    Ret setGradient(const QCPColorGradient& gradient)
    {
        return this->apply([&](T& p) { p.setGradient(gradient); });
    }

    Ret setDataRange(const QCPRange& range)
    {
        return this->apply([&](T& p) { p.setDataRange(range); });
    }

    Ret setDataScale(const QCPScale& scale)
    {
        return this->apply([&](T& p) { p.setDataScale(scale); });
    }
    Ret setRangeDrag(bool enabled)
    {
        return this->apply([&](T& o) { o.setRangeDrag(enabled); });
    }
    Ret setRangeZoom(bool enabled)
    {
        return this->apply([&](T& o) { o.setRangeZoom(enabled); });
    }
    Ret rescaleDataRange(const QCPColorFitOptions& options = { })
    {
        return this->apply([&](T& o) { o.rescaleDataRange(options); });
    }
};

#endif // QCP_LAYOUTELEMENT_COLORSCALE_H
