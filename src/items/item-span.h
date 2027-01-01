#ifndef QCP_ITEM_SPAN_H
#define QCP_ITEM_SPAN_H

#include "../handle-fwd.h"
#include "item-spanbase.h"

class QCPPainter;
class QCustomPlot;

/*!
  A band across the whole axis rect, from \a lowerEdge to \a upperEdge.

  Qt::Vertical is a band between two keys, over the full height; Qt::Horizontal is the same band
  between two values, over the full width. The orientation is fixed at construction: the edges'
  position types are the vertical or the horizontal pair, and an orientation setter would have to
  rewrite them.
*/
class QCP_LIB_DECL QCPItemSpan : public QCPSpanItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPItemSpan)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCPRange range READ range WRITE setRange NOTIFY rangeChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPItemSpanOps<T>;

    QCPItemSpan(Qt::Orientation orientation);

    Qt::Orientation orientation() const { return mOrientation; }

    [[nodiscard]] QCPRange range() const;
    void setRange(const QCPRange& range);

    virtual void draw(QCPDrawContext& context) const override;
    [[nodiscard]] virtual std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;

    const QCPItemPositionOps lowerEdge;
    const QCPItemPositionOps upperEdge;
    const QCPItemAnchorOps center;

    enum class HitPart
    {
        None = -2,
        Fill = -1,
        LowerEdge = 0,
        UpperEdge = 1
    };
    Q_ENUM(HitPart)

    //! A resize across an edge, a move over the fill; none when the span is not movable.
    [[nodiscard]] std::optional<Qt::CursorShape>
    hoverCursor(const QPointF& pos, Qt::KeyboardModifiers modifiers) const override;

signals:
    void rangeChanged(const QCPRange& newRange);

protected:
    void positionMoved(const QCPItemPosition* position, QPointF before) override;

    const Qt::Orientation mOrientation;
    HitPart mDragPart = HitPart::None;
    //! The press pixel the drag is measured from: an edge follows the whole drag, not its last step.
    QCP::Pixels mDragPressPixels {};
    double mDragStartLower = 0.0;
    double mDragStartUpper = 0.0;

    //! The edge's pixel position along the range axis: x for a vertical span, y for a horizontal
    //! one.
    [[nodiscard]] double rangePixel(const QCPItemPosition* edge) const;
    //! Where the center anchor sits, in pixels.
    [[nodiscard]] QCP::Pixels centerPixel() const;
    virtual void mousePressEvent(QCPMouseEvent* event) override;
    virtual void mouseMoveEvent(QCPMouseEvent* event) override;
    virtual void mouseReleaseEvent(QCPMouseEvent* event) override;
};

// The fluent handle of a QCPItemSpan; see QCPItemOps for the subclass contract.
template <typename T, typename Self>
class QCPItemSpanOps : public QCPItemOps<T, qcp::OpsRet<Self, QCPItemSpanOps<T>>>
{
    using Base = QCPItemOps<T, qcp::OpsRet<Self, QCPItemSpanOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    Ret setLowerEdge(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.lowerEdge.set(position); });
    }

    Ret setUpperEdge(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.upperEdge.set(position); });
    }

    Ret setRange(const QCPRange& range)
    {
        return this->apply([&](T& o) { o.setRange(range); });
    }
};

#endif // QCP_ITEM_SPAN_H
