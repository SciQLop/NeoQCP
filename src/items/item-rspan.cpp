#include "item-rspan.h"
#include "item-mouse-event.h"

#include "../core.h"
#include <array>
#include <utility>

#include "../painting/draw-context.h"

namespace
{
QCP::Pixels toPixels(const QPointF& point)
{
    return { point.x(), point.y() };
}
} // namespace

QCPItemRSpan::QCPItemRSpan()
    : QCPSpanItem()
    , leftEdge(createPosition(QLatin1String("leftEdge")))
    , rightEdge(createPosition(QLatin1String("rightEdge")))
    , topEdge(createPosition(QLatin1String("topEdge")))
    , bottomEdge(createPosition(QLatin1String("bottomEdge")))
    , topLeft(createAnchor(QLatin1String("topLeft"),
                           [this] { return toPixels(anchorRect().topLeft()); }))
    , topRight(createAnchor(QLatin1String("topRight"),
                            [this] { return toPixels(anchorRect().topRight()); }))
    , bottomRight(createAnchor(QLatin1String("bottomRight"),
                               [this] { return toPixels(anchorRect().bottomRight()); }))
    , bottomLeft(createAnchor(QLatin1String("bottomLeft"),
                              [this] { return toPixels(anchorRect().bottomLeft()); }))
    , center(createAnchor(QLatin1String("center"),
                          [this] { return toPixels(anchorRect().center()); }))
{
    mPositionsSignal = true; // its ranges read the edges
    const QScopedValueRollback quiet(mEdgesQuiet, true);
    raw(leftEdge)->set(QCP::Data { 0, 0 });
    raw(rightEdge)->set(QCP::Data { 1, 0 });
    raw(topEdge)->set(QCP::Data { 0, 1 });
    raw(bottomEdge)->set(QCP::Data { 0, 0 });

    setBrush(QBrush(QColor(0, 0, 255, 50)));
    setSelectedBrush(QBrush(QColor(0, 0, 255, 80)));
    mBorderPen = QPen(Qt::black, 2);
    mSelectedBorderPen = QPen(Qt::blue, 2);
}

QCPRange QCPItemRSpan::keyRange() const
{
    return QCPRange(raw(leftEdge)->coords().x(), raw(rightEdge)->coords().x());
}

QCPRange QCPItemRSpan::valueRange() const
{
    return QCPRange(raw(bottomEdge)->coords().y(), raw(topEdge)->coords().y());
}

void QCPItemRSpan::setKeyRange(const QCPRange& range)
{
    const QCPEmissionScope scope;
    if (keyRange() == range)
        return;
    update();
    {
        // Quiet only while it writes: a slot of the signal below that moves an edge is heard.
        const QScopedValueRollback quiet(mEdgesQuiet, true);
        raw(leftEdge)->writeCoords(range.lower, raw(leftEdge)->coords().y());
        raw(rightEdge)->writeCoords(range.upper, raw(rightEdge)->coords().y());
    }
    // Emit last: a slot may delete this span.
    qcpEmit(this, mParentPlot, &QCPItemRSpan::keyRangeChanged, range);
}

void QCPItemRSpan::setValueRange(const QCPRange& range)
{
    const QCPEmissionScope scope;
    if (valueRange() == range)
        return;
    update();
    {
        // Quiet only while it writes: a slot of the signal below that moves an edge is heard.
        const QScopedValueRollback quiet(mEdgesQuiet, true);
        raw(bottomEdge)->writeCoords(raw(bottomEdge)->coords().x(), range.lower);
        raw(topEdge)->writeCoords(raw(topEdge)->coords().x(), range.upper);
    }
    // Emit last: a slot may delete this span.
    qcpEmit(this, mParentPlot, &QCPItemRSpan::valueRangeChanged, range);
}

void QCPItemRSpan::positionMoved(const QCPItemPosition* position, QPointF before)
{
    const QCPEmissionScope scope;
    if (mEdgesQuiet)
        return;
    const QPointF now = position->coords();
    if ((position == raw(leftEdge) || position == raw(rightEdge)) && now.x() != before.x())
        qcpEmit(this, mParentPlot, &QCPItemRSpan::keyRangeChanged, keyRange());
    else if ((position == raw(topEdge) || position == raw(bottomEdge)) && now.y() != before.y())
        qcpEmit(this, mParentPlot, &QCPItemRSpan::valueRangeChanged, valueRange());
}

std::optional<double> QCPItemRSpan::hitTest(QCP::Pixels at, QVariant* details) const
{
    const QPointF pos(at.x, at.y);

    // Resolve through the positions so their type (plot coords, absolute pixels,
    // axis-rect pixels, ...) is honoured; coordToPixel() would reinterpret
    // already-pixel coords as data values.
    const double leftPx = raw(leftEdge)->pixelPosition().x();
    const double rightPx = raw(rightEdge)->pixelPosition().x();
    const double topPx = raw(topEdge)->pixelPosition().y();
    const double bottomPx = raw(bottomEdge)->pixelPosition().y();

    const double pxLeft = qMin(leftPx, rightPx);
    const double pxRight = qMax(leftPx, rightPx);
    const double pxTop = qMin(topPx, bottomPx);
    const double pxBottom = qMax(topPx, bottomPx);

    const double tolerance = mParentPlot ? mParentPlot->selectionTolerance().px : 0.0;

    const bool inXBand = pos.x() >= pxLeft - tolerance && pos.x() <= pxRight + tolerance;
    const bool inYBand = pos.y() >= pxTop - tolerance && pos.y() <= pxBottom + tolerance;

    const double distLeft = qAbs(pos.x() - leftPx);
    if (distLeft <= tolerance && inYBand)
    {
        if (details)
            details->setValue(std::to_underlying(HitPart::Left));
        return distLeft;
    }

    const double distRight = qAbs(pos.x() - rightPx);
    if (distRight <= tolerance && inYBand)
    {
        if (details)
            details->setValue(std::to_underlying(HitPart::Right));
        return distRight;
    }

    const double distTop = qAbs(pos.y() - topPx);
    if (distTop <= tolerance && inXBand)
    {
        if (details)
            details->setValue(std::to_underlying(HitPart::Top));
        return distTop;
    }

    const double distBottom = qAbs(pos.y() - bottomPx);
    if (distBottom <= tolerance && inXBand)
    {
        if (details)
            details->setValue(std::to_underlying(HitPart::Bottom));
        return distBottom;
    }

    bool filledRect = mBrush.style() != Qt::NoBrush && mBrush.color().alpha() != 0;
    if (filledRect && pos.x() >= pxLeft && pos.x() <= pxRight
        && pos.y() >= pxTop && pos.y() <= pxBottom)
    {
        if (details)
            details->setValue(std::to_underlying(HitPart::Fill));
        return 0.0;
    }

    return std::nullopt;
}

void QCPItemRSpan::draw(QCPDrawContext& context) const
{
    if (refusesAPixelOffset(raw(leftEdge)) || refusesAPixelOffset(raw(rightEdge))
        || refusesAPixelOffset(raw(topEdge)) || refusesAPixelOffset(raw(bottomEdge)))
        return;
    // A corner is data only when both of its edges are: an edge in pixels or on an anchor is
    // placed against the axis rect, which moves, so the recording cannot outlive the frame.
    const auto dataOf = [](const QCPItemPosition* edge) -> std::optional<QCP::Data>
    {
        [[maybe_unused]] bool snapshot = false;
        const QCP::Position at = edge->asPosition(&snapshot);
        if (const auto* data = std::get_if<QCP::Data>(&at))
            return *data;
        return std::nullopt;
    };
    const std::optional<QCP::Data> left = dataOf(raw(leftEdge));
    const std::optional<QCP::Data> right = dataOf(raw(rightEdge));
    const std::optional<QCP::Data> top = dataOf(raw(topEdge));
    const std::optional<QCP::Data> bottom = dataOf(raw(bottomEdge));
    const bool allData = left && right && top && bottom;
    if (!allData)
        context.recordEveryFrame();

    // A corner takes its x from a vertical edge and its y from a horizontal one; without the data
    // form it is the pair of pixels those edges sit at.
    const auto at = [&](const std::optional<QCP::Data>& x, const std::optional<QCP::Data>& y,
                        const QCPItemPosition* xEdge, const QCPItemPosition* yEdge)
        -> QCP::Position
    {
        if (allData)
            return QCP::Data { x->x, y->y };
        return QCP::Pixels { xEdge->pixelPosition().x(), yEdge->pixelPosition().y() };
    };

    const QCP::Position leftTop = at(left, top, raw(leftEdge), raw(topEdge));
    const QCP::Position leftBottom = at(left, bottom, raw(leftEdge), raw(bottomEdge));
    const QCP::Position rightTop = at(right, top, raw(rightEdge), raw(topEdge));
    const QCP::Position rightBottom = at(right, bottom, raw(rightEdge), raw(bottomEdge));
    context.rect(leftTop, rightBottom, QPen(Qt::NoPen), mainBrush());

    // The band is filled and its edges are the border lines, as on screen (the GPU path): an
    // outline in the item pen framed every exported span along the axis rect edges.
    const QPen border = mainBorderPen();
    context.polyline(std::array<QCP::Position, 2> { leftTop, leftBottom }, border);
    context.polyline(std::array<QCP::Position, 2> { rightTop, rightBottom }, border);
    context.polyline(std::array<QCP::Position, 2> { leftTop, rightTop }, border);
    context.polyline(std::array<QCP::Position, 2> { leftBottom, rightBottom }, border);
}

/*! \internal

  The band the anchors sit on: its edges' pixels, or an empty rectangle while the band has no axes
  to measure on (its anchors then report the origin, as they always did).
*/
QRectF QCPItemRSpan::anchorRect() const
{
    if (!raw(leftEdge)->keyAxisRaw() || !raw(leftEdge)->valueAxisRaw())
        return {};
    return QRectF(
        QPointF(raw(leftEdge)->pixelPosition().x(), raw(topEdge)->pixelPosition().y()),
        QPointF(raw(rightEdge)->pixelPosition().x(), raw(bottomEdge)->pixelPosition().y()));
}

std::optional<Qt::CursorShape> QCPItemRSpan::hoverCursor(const QPointF& pos, Qt::KeyboardModifiers) const
{
    const std::optional<int> part = draggedPartAt(pos);
    if (!part)
        return std::nullopt;
    switch (static_cast<HitPart>(*part))
    {
        case HitPart::Left:
        case HitPart::Right:
            return Qt::SizeHorCursor;
        case HitPart::Top:
        case HitPart::Bottom:
            return Qt::SizeVerCursor;
        case HitPart::Fill:
            return Qt::SizeAllCursor;
        case HitPart::None:
            break;
    }
    return std::nullopt;
}

void QCPItemRSpan::mousePressEvent(QCPMouseEvent* event)
{
    if (!mMovable)
    {
        event->ignore();
        return;
    }
    // The span names its own parts: a press's details are one of HitPart, not a tagged map.
    mDragPart = static_cast<HitPart>(event->details().toInt());
    mDragPressPixels = event->pixels();
    mDragStartLeft = raw(leftEdge)->pixelPosition().x();
    mDragStartRight = raw(rightEdge)->pixelPosition().x();
    mDragStartTop = raw(topEdge)->pixelPosition().y();
    mDragStartBottom = raw(bottomEdge)->pixelPosition().y();
    event->accept();
}

void QCPItemRSpan::mouseMoveEvent(QCPMouseEvent* event)
{
    if (mDragPart == HitPart::None)
        return;
    // The drag signals both ranges itself, once, below.
    mEdgesQuiet = true;

    const QCP::PixelOffset dragged = event->pixels() - mDragPressPixels;
    const double dx = dragged.dx;
    const double dy = dragged.dy;

    switch (mDragPart)
    {
        case HitPart::Left:
            setEdgePixel(raw(leftEdge), Qt::Horizontal, mDragStartLeft + dx);
            break;
        case HitPart::Right:
            setEdgePixel(raw(rightEdge), Qt::Horizontal, mDragStartRight + dx);
            break;
        case HitPart::Top:
            setEdgePixel(raw(topEdge), Qt::Vertical, mDragStartTop + dy);
            break;
        case HitPart::Bottom:
            setEdgePixel(raw(bottomEdge), Qt::Vertical, mDragStartBottom + dy);
            break;
        case HitPart::Fill:
            setEdgePixel(raw(leftEdge), Qt::Horizontal, mDragStartLeft + dx);
            setEdgePixel(raw(rightEdge), Qt::Horizontal, mDragStartRight + dx);
            setEdgePixel(raw(topEdge), Qt::Vertical, mDragStartTop + dy);
            setEdgePixel(raw(bottomEdge), Qt::Vertical, mDragStartBottom + dy);
            break;
        default:
            break;
    }

    mEdgesQuiet = false; // a slot of the signal below that moves an edge is heard
    if (mParentPlot)
        mParentPlot->requestReplot();
    emitDraggedRanges();
}

// A drag moves both ranges, and a slot may delete this span: deliver at the outermost call, reading
// each value when it is delivered.
void QCPItemRSpan::emitDraggedRanges()
{
    const bool keyMoved = mDragPart == HitPart::Left || mDragPart == HitPart::Right || mDragPart == HitPart::Fill;
    const bool valueMoved = mDragPart == HitPart::Top || mDragPart == HitPart::Bottom || mDragPart == HitPart::Fill;
    const QCPEmissionScope scope;
    if (keyMoved)
        qcpEmit(this, mParentPlot, &QCPItemRSpan::keyRangeChanged, keyRange());
    if (valueMoved)
        qcpEmitCurrent(this, mParentPlot, &QCPItemRSpan::valueRangeChanged,
                       [this] { return valueRange(); });
}

void QCPItemRSpan::mouseReleaseEvent([[maybe_unused]] QCPMouseEvent* event)
{
    mDragPart = HitPart::None;
}
