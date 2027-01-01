#include "item-span.h"
#include "item-mouse-event.h"

#include <array>
#include <utility>

#include "../core.h"
#include "../painting/draw-context.h"

namespace
{

//! The edge's position with the covered side pinned to the axis rect ratio \a ratio.
QCP::Position pinnedToRatio(const QCPItemPosition* edge, Qt::Orientation orientation, double ratio)
{
    [[maybe_unused]] bool snapshot = false;
    const QCP::Position at = edge->asPosition(&snapshot);
    if (orientation == Qt::Vertical)
    {
        if (const auto* pinned = std::get_if<QCP::DataXRatioY>(&at))
            return QCP::DataXRatioY { pinned->x, ratio };
        if (const auto* data = std::get_if<QCP::Data>(&at))
            return QCP::DataXRatioY { data->x, ratio };
    }
    else
    {
        if (const auto* pinned = std::get_if<QCP::RatioXDataY>(&at))
            return QCP::RatioXDataY { ratio, pinned->y };
        if (const auto* data = std::get_if<QCP::Data>(&at))
            return QCP::RatioXDataY { ratio, data->y };
    }
    return at;
}

//! Whether the position is resolved against the axis rect ratio, so a pan re-resolves it.
bool pinnedToTheRatio(const QCP::Position& at)
{
    return std::holds_alternative<QCP::DataXRatioY>(at)
        || std::holds_alternative<QCP::RatioXDataY>(at);
}

} // namespace

QCPItemSpan::QCPItemSpan(Qt::Orientation orientation)
        : QCPSpanItem()
        , lowerEdge(createPosition(QLatin1String("lowerEdge")))
        , upperEdge(createPosition(QLatin1String("upperEdge")))
        , center(createAnchor(QLatin1String("center"), [this] { return centerPixel(); }))
        , mOrientation(orientation)
{
    mPositionsSignal = true; // its range reads the edges
    const QScopedValueRollback quiet(mEdgesQuiet, true);
    if (mOrientation == Qt::Vertical)
    {
        raw(lowerEdge)->set(QCP::DataXRatioY { 0, 0 });
        raw(upperEdge)->set(QCP::DataXRatioY { 1, 1 });
    }
    else
    {
        raw(lowerEdge)->set(QCP::RatioXDataY { 0, 0 });
        raw(upperEdge)->set(QCP::RatioXDataY { 1, 1 });
    }

    setBrush(QBrush(QColor(0, 0, 255, 50)));
    setSelectedBrush(QBrush(QColor(0, 0, 255, 80)));
    mBorderPen = QPen(Qt::black, 2);
    mSelectedBorderPen = QPen(Qt::blue, 2);
}

double QCPItemSpan::rangePixel(const QCPItemPosition* edge) const
{
    const QPointF pixels = edge->pixelPosition();
    return mOrientation == Qt::Vertical ? pixels.x() : pixels.y();
}

QCPRange QCPItemSpan::range() const
{
    const QPointF lower = raw(lowerEdge)->coords();
    const QPointF upper = raw(upperEdge)->coords();
    const bool vertical = mOrientation == Qt::Vertical;
    return QCPRange(vertical ? lower.x() : lower.y(), vertical ? upper.x() : upper.y());
}

void QCPItemSpan::setRange(const QCPRange& range)
{
    const QCPEmissionScope scope;
    if (range == this->range())
        return;
    update();
    {
        // Quiet only while it writes: a slot of the signal below that moves an edge is heard.
        const QScopedValueRollback quiet(mEdgesQuiet, true);
        const bool vertical = mOrientation == Qt::Vertical;
        raw(lowerEdge)->writeCoords(vertical ? range.lower : 0, vertical ? 0 : range.lower);
        raw(upperEdge)->writeCoords(vertical ? range.upper : 1, vertical ? 1 : range.upper);
    }
    // Emit last: a slot may delete this span.
    qcpEmit(this, mParentPlot, &QCPItemSpan::rangeChanged, range);
}

void QCPItemSpan::positionMoved(const QCPItemPosition* position, QPointF before)
{
    const QCPEmissionScope scope;
    if (mEdgesQuiet || (position != raw(lowerEdge) && position != raw(upperEdge)))
        return;
    const bool vertical = mOrientation == Qt::Vertical;
    const QPointF now = position->coords();
    if ((vertical ? now.x() : now.y()) != (vertical ? before.x() : before.y()))
        qcpEmit(this, mParentPlot, &QCPItemSpan::rangeChanged, range());
}

void QCPItemSpan::draw(QCPDrawContext& context) const
{
    if (refusesAPixelOffset(raw(lowerEdge)) || refusesAPixelOffset(raw(upperEdge)))
        return;
    const QCP::Position lowStart = pinnedToRatio(raw(lowerEdge), mOrientation, 0.0);
    const QCP::Position lowEnd = pinnedToRatio(raw(lowerEdge), mOrientation, 1.0);
    const QCP::Position highStart = pinnedToRatio(raw(upperEdge), mOrientation, 0.0);
    const QCP::Position highEnd = pinnedToRatio(raw(upperEdge), mOrientation, 1.0);
    // An edge in pixels or on an anchor is placed against the axis rect, which moves: the recording
    // cannot outlive the frame.
    if (!pinnedToTheRatio(lowStart) || !pinnedToTheRatio(highStart))
        context.recordEveryFrame();

    context.rect(lowStart, highEnd, QPen(Qt::NoPen), mainBrush());

    // The band is filled and its edges are the border lines, as on screen (the GPU path): an
    // outline in the item pen framed every exported span along the axis rect edges.
    const QPen border = mainBorderPen();
    context.polyline(std::array<QCP::Position, 2> { lowStart, lowEnd }, border);
    context.polyline(std::array<QCP::Position, 2> { highStart, highEnd }, border);
}

std::optional<double> QCPItemSpan::hitTest(QCP::Pixels at, QVariant* details) const
{
    // Resolve through the positions so their type (plot coords, absolute pixels,
    // axis-rect pixels, ...) is honoured; coordToPixel() would reinterpret
    // already-pixel coords as data values.
    const bool vertical = mOrientation == Qt::Vertical;
    const double along = vertical ? at.x : at.y;
    const double across = vertical ? at.y : at.x;
    const QRectF axisRect = clipRect();
    const double acrossStart = vertical ? axisRect.top() : axisRect.left();
    const double acrossEnd = vertical ? axisRect.bottom() : axisRect.right();
    const bool insideTheBand = acrossStart <= across && across <= acrossEnd;

    const double lowerPx = rangePixel(raw(lowerEdge));
    const double upperPx = rangePixel(raw(upperEdge));
    const double tolerance = mParentPlot ? mParentPlot->selectionTolerance().px : 0.0;

    const double distLower = qAbs(along - lowerPx);
    if (distLower <= tolerance && insideTheBand)
    {
        if (details)
            details->setValue(std::to_underlying(HitPart::LowerEdge));
        return distLower;
    }
    const double distUpper = qAbs(along - upperPx);
    if (distUpper <= tolerance && insideTheBand)
    {
        if (details)
            details->setValue(std::to_underlying(HitPart::UpperEdge));
        return distUpper;
    }

    const bool filledRect = mBrush.style() != Qt::NoBrush && mBrush.color().alpha() != 0;
    const double low = qMin(lowerPx, upperPx);
    const double high = qMax(lowerPx, upperPx);
    if (filledRect && low <= along && along <= high && insideTheBand)
    {
        if (details)
            details->setValue(std::to_underlying(HitPart::Fill));
        return 0.0;
    }

    return std::nullopt;
}

/*! \internal

  The middle of the band, halfway across the area it spans: where the center anchor sits.
*/
QCP::Pixels QCPItemSpan::centerPixel() const
{
    const double mid = (rangePixel(raw(lowerEdge)) + rangePixel(raw(upperEdge))) * 0.5;
    const QRectF axRect = clipRect();
    return mOrientation == Qt::Vertical
        ? QCP::Pixels { mid, (axRect.top() + axRect.bottom()) * 0.5 }
        : QCP::Pixels { (axRect.left() + axRect.right()) * 0.5, mid };
}

std::optional<Qt::CursorShape> QCPItemSpan::hoverCursor(const QPointF& pos, Qt::KeyboardModifiers) const
{
    const std::optional<int> part = draggedPartAt(pos);
    if (!part)
        return std::nullopt;
    switch (static_cast<HitPart>(*part))
    {
        case HitPart::LowerEdge:
        case HitPart::UpperEdge:
            // A vertical span's edges are vertical lines, dragged sideways.
            return mOrientation == Qt::Vertical ? Qt::SizeHorCursor : Qt::SizeVerCursor;
        case HitPart::Fill:
            return Qt::SizeAllCursor;
        case HitPart::None:
            break;
    }
    return std::nullopt;
}

void QCPItemSpan::mousePressEvent(QCPMouseEvent* event)
{
    if (!mMovable)
    {
        event->ignore();
        return;
    }
    // The span names its own parts: a press's details are one of HitPart, not a tagged map.
    mDragPart = static_cast<HitPart>(event->details().toInt());
    mDragPressPixels = event->pixels();
    mDragStartLower = rangePixel(raw(lowerEdge));
    mDragStartUpper = rangePixel(raw(upperEdge));
    event->accept();
}

void QCPItemSpan::mouseMoveEvent(QCPMouseEvent* event)
{
    const QCPEmissionScope scope;
    if (mDragPart == HitPart::None)
        return;
    // The drag signals the range itself, once, below.
    mEdgesQuiet = true;

    const bool vertical = mOrientation == Qt::Vertical;
    const Qt::Orientation edgeAxis = vertical ? Qt::Horizontal : Qt::Vertical;
    const QCP::PixelOffset dragged = event->pixels() - mDragPressPixels;
    const double delta = vertical ? dragged.dx : dragged.dy;

    switch (mDragPart)
    {
        case HitPart::LowerEdge:
            setEdgePixel(raw(lowerEdge), edgeAxis, mDragStartLower + delta);
            break;
        case HitPart::UpperEdge:
            setEdgePixel(raw(upperEdge), edgeAxis, mDragStartUpper + delta);
            break;
        case HitPart::Fill:
            setEdgePixel(raw(lowerEdge), edgeAxis, mDragStartLower + delta);
            setEdgePixel(raw(upperEdge), edgeAxis, mDragStartUpper + delta);
            break;
        default:
            break;
    }
    mEdgesQuiet = false; // a slot of the signal below that moves an edge is heard
    // Emit last: a slot may delete this span.
    if (mParentPlot)
        mParentPlot->requestReplot();
    qcpEmit(this, mParentPlot, &QCPItemSpan::rangeChanged, range());
}

void QCPItemSpan::mouseReleaseEvent([[maybe_unused]] QCPMouseEvent* event)
{
    mDragPart = HitPart::None;
}
