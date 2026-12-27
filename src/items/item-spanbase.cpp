#include "item-spanbase.h"

#include "../core.h"
#include "../misuse.h"

/*! \fn void QCPSpanItem::brushChanged(const QBrush& brush)

  This signal is emitted when \ref brush changes, after the plot delivers its deferred signals.
*/

/*! \fn void QCPSpanItem::selectedBrushChanged(const QBrush& selectedBrush)

  This signal is emitted when \ref selectedBrush changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPSpanItem::borderPenChanged(const QPen& borderPen)

  This signal is emitted when \ref borderPen changes, after the plot delivers its deferred signals.
*/

/*! \fn void QCPSpanItem::selectedBorderPenChanged(const QPen& selectedBorderPen)

  This signal is emitted when \ref selectedBorderPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPSpanItem::movableChanged(bool movable)

  This signal is emitted when \ref movable changes, after the plot delivers its deferred signals.
*/

QCPSpanItem::~QCPSpanItem() = default;

bool QCPSpanItem::refusesAPixelOffset(const QCPItemPosition* edge) const
{
    [[maybe_unused]] bool snapshot = false;
    if (!std::holds_alternative<QCP::DataOffset>(edge->asPosition(&snapshot)))
        return false;
    if (!mRefusedAPixelOffset)
    {
        mRefusedAPixelOffset = true;
        qcp::reportMisuse(Q_FUNC_INFO,
                          "a span edge cannot carry a pixel offset: the band spans the axis rect, "
                          "so the offset would move the edge across it; the span is not drawn");
    }
    return true;
}

void QCPSpanItem::setBrush(const QBrush& brush)
{
    const QCPEmissionScope scope;
    if (brush == mBrush)
        return;
    update();
    mBrush = brush;
    qcpEmit(this, mParentPlot, &QCPSpanItem::brushChanged, mBrush);
}

void QCPSpanItem::setSelectedBrush(const QBrush& brush)
{
    const QCPEmissionScope scope;
    if (brush == mSelectedBrush)
        return;
    update();
    mSelectedBrush = brush;
    qcpEmit(this, mParentPlot, &QCPSpanItem::selectedBrushChanged, mSelectedBrush);
}

//! \internal The band keeps its translucent fill, which shows on a light and on a dark background.
void QCPSpanItem::followTheme(const QCPTheme& theme)
{
    using enum qcp::detail::ThemedColor;
    mThemedColors.follow(*this, BorderPen, theme.foreground(), &QCPSpanItem::borderPen,
                         &QCPSpanItem::setBorderPen);
    mThemedColors.follow(*this, SelectedBorderPen, theme.selection(),
                         &QCPSpanItem::selectedBorderPen, &QCPSpanItem::setSelectedBorderPen);
}

void QCPSpanItem::setBorderPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::BorderPen);
    const QCPEmissionScope scope;
    if (pen == mBorderPen)
        return;
    update();
    mBorderPen = pen;
    qcpEmit(this, mParentPlot, &QCPSpanItem::borderPenChanged, mBorderPen);
}

void QCPSpanItem::setSelectedBorderPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedBorderPen);
    const QCPEmissionScope scope;
    if (pen == mSelectedBorderPen)
        return;
    update();
    mSelectedBorderPen = pen;
    qcpEmit(this, mParentPlot, &QCPSpanItem::selectedBorderPenChanged, mSelectedBorderPen);
}

void QCPSpanItem::setMovable(bool movable)
{
    const QCPEmissionScope scope;
    if (movable == mMovable)
        return;
    mMovable = movable;
    qcpEmit(this, mParentPlot, &QCPSpanItem::movableChanged, mMovable);
}

void QCPSpanItem::setEdgePixel(QCPItemPosition* edge, Qt::Orientation orientation,
                                       double pixel)
{
    // the edge position marks its item, so no extra dirty call here
    const QPointF otherCoords = edge->coords();
    QPointF px = edge->pixelPosition();
    (orientation == Qt::Horizontal ? px.rx() : px.ry()) = pixel;
    edge->writePixelPosition(px);
    edge->writeCoords(orientation == Qt::Horizontal ? edge->coords().x() : otherCoords.x(),
                      orientation == Qt::Horizontal ? otherCoords.y() : edge->coords().y());
}
