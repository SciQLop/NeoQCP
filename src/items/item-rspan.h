#ifndef QCP_ITEM_RSPAN_H
#define QCP_ITEM_RSPAN_H

#include "../handle-fwd.h"
#include "item-spanbase.h"

class QCPPainter;
class QCustomPlot;

class QCP_LIB_DECL QCPItemRSpan : public QCPSpanItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPItemRSpan)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCPRange keyRange READ keyRange WRITE setKeyRange NOTIFY keyRangeChanged)
    Q_PROPERTY(QCPRange valueRange READ valueRange WRITE setValueRange NOTIFY valueRangeChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPItemRSpanOps<T>;

    QCPItemRSpan();

    [[nodiscard]] QCPRange keyRange() const;
    [[nodiscard]] QCPRange valueRange() const;
    void setKeyRange(const QCPRange& range);
    void setValueRange(const QCPRange& range);

    virtual void draw(QCPDrawContext& context) const override;
    [[nodiscard]] virtual std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;

    const QCPItemPositionOps leftEdge;
    const QCPItemPositionOps rightEdge;
    const QCPItemPositionOps topEdge;
    const QCPItemPositionOps bottomEdge;

    const QCPItemAnchorOps topLeft;
    const QCPItemAnchorOps topRight;
    const QCPItemAnchorOps bottomRight;
    const QCPItemAnchorOps bottomLeft;
    const QCPItemAnchorOps center;

    enum class HitPart
    {
        None = -2,
        Fill = -1,
        Left = 0,
        Right = 1,
        Top = 2,
        Bottom = 3
    };
    Q_ENUM(HitPart)

    //! A resize across a side, a move over the fill; none when the span is not movable.
    [[nodiscard]] std::optional<Qt::CursorShape>
    hoverCursor(const QPointF& pos, Qt::KeyboardModifiers modifiers) const override;

signals:
    void keyRangeChanged(const QCPRange& newRange);
    void valueRangeChanged(const QCPRange& newRange);

protected:
    void positionMoved(const QCPItemPosition* position, QPointF before) override;
    HitPart mDragPart = HitPart::None;
    //! The press pixel the drag is measured from: an edge follows the whole drag, not its last step.
    QCP::Pixels mDragPressPixels {};
    double mDragStartLeft = 0, mDragStartRight = 0;
    double mDragStartTop = 0, mDragStartBottom = 0;

    //! The band the anchors sit on, in pixels.
    [[nodiscard]] QRectF anchorRect() const;
    virtual void mousePressEvent(QCPMouseEvent* event) override;
    virtual void mouseMoveEvent(QCPMouseEvent* event) override;
    virtual void mouseReleaseEvent(QCPMouseEvent* event) override;

private:
    void emitDraggedRanges();
};

// The fluent handle of a QCPItemRSpan; see QCPItemOps for the subclass contract.
template <typename T, typename Self>
class QCPItemRSpanOps : public QCPItemOps<T, qcp::OpsRet<Self, QCPItemRSpanOps<T>>>
{
    using Base = QCPItemOps<T, qcp::OpsRet<Self, QCPItemRSpanOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setLeftEdge(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.leftEdge.set(position); });
    }

    Ret setRightEdge(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.rightEdge.set(position); });
    }

    Ret setTopEdge(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.topEdge.set(position); });
    }

    Ret setBottomEdge(const QCP::Position& position)
    {
        return this->apply([&](T& i) { i.bottomEdge.set(position); });
    }

    Ret setKeyRange(const QCPRange& range)
    {
        return this->apply([&](T& o) { o.setKeyRange(range); });
    }

    Ret setValueRange(const QCPRange& range)
    {
        return this->apply([&](T& o) { o.setValueRange(range); });
    }
};

#endif // QCP_ITEM_RSPAN_H
