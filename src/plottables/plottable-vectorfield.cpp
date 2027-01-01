#include "plottable-vectorfield.h"

#include "../axis/axis.h"
#include "../core.h"
#include "../misuse.h"
#include "../painting/draw-context.h"
#include "../selection.h"
#include "../signal-delivery.h"
#include "../teardown.h"
#include "plottable-draw-utils.h"

#include <QBrush>
#include <QHashFunctions>
#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <algorithm>
#include <cmath>
#include <span>

QCPVectorFieldData::QCPVectorFieldData() : key(0), value(0), u(0), v(0) { }

QCPVectorFieldData::QCPVectorFieldData(double key, double value, double u, double v)
        : key(key), value(value), u(u), v(v)
{
}

QCPVectorField::QCPVectorField()
        : QCPPlottable1D<QCPVectorFieldData, QCPColorMapped>()
{
}

QCPVectorField::~QCPVectorField()
{
    beginTeardown(this);
    closeFeed();
}

QCPRowsFeed<QCPVectorField> QCPVectorField::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return { feedChannel(), this };
}

void QCPVectorField::setData(std::vector<double> keys, std::vector<double> values,
                             std::vector<double> u, std::vector<double> v,
                             bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values, u, v),
                        "keys, values, u and v have different sizes");
    setColumns(std::move(keys),
               qcp::detail::listOf(std::move(values), std::move(u), std::move(v)),
               alreadySorted);
}

void QCPVectorField::addData(std::vector<double> keys, std::vector<double> values,
                             std::vector<double> u, std::vector<double> v,
                             bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values, u, v),
                        "keys, values, u and v have different sizes");
    addColumns(keys,
               qcp::detail::listOf(std::move(values), std::move(u), std::move(v)),
               alreadySorted);
}

void QCPVectorField::addData(double key, double value, double u, double v)
{
    addRow(QCPVectorFieldData(key, value, u, v));
}

void QCPVectorField::setUnitsPerPixel(std::optional<double> unitsPerPixel)
{
    const QCPEmissionScope scope;
    QCP_CHECK_OR_RETURN(!unitsPerPixel
                            || (std::isfinite(*unitsPerPixel) && *unitsPerPixel > 0.0),
                        "unitsPerPixel must be finite and positive");
    if (mUnitsPerPixel == unitsPerPixel)
        return;
    mUnitsPerPixel = unitsPerPixel;
    update();
    markLegendRows();
    qcpEmit(this, mParentPlot, &QCPVectorField::unitsPerPixelChanged, mUnitsPerPixel);
}

void QCPVectorField::setPivot(Pivot pivot)
{
    change(mPivot, pivot, &QCPVectorField::pivotChanged);
}

void QCPVectorField::setShape(Shape shape)
{
    change(mShape, shape, &QCPVectorField::shapeChanged);
}

void QCPVectorField::setBarbLength(QCP::PixelLength length)
{
    QCP_CHECK_OR_RETURN(std::isfinite(length.px) && length.px > 0.0, "a barb has a finite length above 0", );
    change(mBarbLength, length, &QCPVectorField::barbLengthChanged);
}

qcp::detail::Barb qcp::detail::barbOf(double speed)
{
    // The proportions of matplotlib's barbs.
    constexpr double spacing = 0.125, height = 0.4, flagWidth = 0.25;
    Barb barb { .lines = { { QPointF(0, 0), QPointF(1, 0) } }, .flags = { } };
    double at = 1.0;
    int fives = int(std::nearbyint(std::min(speed, 1e6) / 5.0));
    const bool full = fives >= 2;
    for (; fives >= 10 && at > 0; fives -= 10)
    {
        if (at != 1.0)
            at += spacing / 2;
        barb.flags.push_back({ QPointF(at, 0), QPointF(at - flagWidth / 2, height), QPointF(at - flagWidth, 0) });
        at -= flagWidth + spacing;
    }
    for (; fives >= 2 && at > 0; fives -= 2, at -= spacing)
        barb.lines.push_back({ QPointF(at, 0), QPointF(at + flagWidth / 2, height) });
    if (!full) // a half line alone stands off the end, or it would read as a full one
        at -= 1.5 * spacing;
    if (fives == 1 && at > 0)
        barb.lines.push_back({ QPointF(at, 0), QPointF(at + flagWidth / 4, height / 2) });
    return barb;
}

void QCPVectorField::setColorByLength(bool enabled)
{
    const QCPEmissionScope scope;
    if (mColorByLength == enabled)
        return;
    mColorByLength = enabled;
    if (enabled)
    {
        followKeyAxisRectScale();
        rescaleDataRange();
    }
    else
        leaveRectScale();
    update();
    qcpEmit(this, mParentPlot, &QCPVectorField::colorByLengthChanged, mColorByLength);
}

void QCPVectorField::setKeyArrow(double length, const QString& text)
{
    const QCPEmissionScope scope;
    QCP_CHECK_OR_RETURN(std::isfinite(length) && length >= 0.0,
                        "the key arrow length must be finite and not negative");
    if (mKeyArrowLength == length && mKeyArrowText == text)
        return;
    mKeyArrowLength = length;
    mKeyArrowText = text;
    update();
    markLegendRows();
    qcpEmit(this, mParentPlot, &QCPVectorField::keyArrowChanged);
}

void QCPVectorField::rowsChanged()
{
    mPlaced.reset();
    followKeyArrowScale();
    if (mColorByLength)
        rescaleDataRange();
}

void QCPVectorField::systemDidChange()
{
    dropAxisLinks();
    const auto follow = [this](const QCPAxis* axis)
    {
        if (!axis)
            return;
        mAxisLinks << connect(axis, &QCPAxis::rangeChanged, this,
                              &QCPVectorField::followKeyArrowScale)
                   << connect(axis, &QCPAxis::scaleChanged, this,
                              &QCPVectorField::followKeyArrowScale);
    };
    follow(keyAxisRaw());
    follow(valueAxisRaw());
    followKeyArrowScale();
}

void QCPVectorField::didLeavePlot()
{
    dropAxisLinks();
}

void QCPVectorField::dropAxisLinks()
{
    for (const QMetaObject::Connection& link : std::exchange(mAxisLinks, { }))
        disconnect(link);
}

// The key arrow in the legend is as long as an arrow of the plot: an automatic scale follows the axes.
void QCPVectorField::followKeyArrowScale()
{
    if (!mUnitsPerPixel && mKeyArrowLength > 0.0 && arrowScale() != mKeyArrowScale)
        markLegendRows();
}

namespace
{
QCP::SignDomain shownSigns(const QCPAxis* axis)
{
    if (!axis || !axis->scale().isLog())
        return QCP::sdBoth;
    return axis->range().upper < 0 ? QCP::sdNegative : QCP::sdPositive;
}

bool hasSign(double value, QCP::SignDomain signs)
{
    return signs == QCP::sdBoth || (signs == QCP::sdNegative ? value < 0 : value > 0);
}

double pixelsBetween(const QCPAxis* axis, double lower, double upper)
{
    return axis ? std::abs(axis->coordToPixel(upper) - axis->coordToPixel(lower)) : 0.0;
}
} // namespace

const QCPVectorField::PlacedRows& QCPVectorField::placedRows() const
{
    const QCP::SignDomain keySigns = shownSigns(keyAxisRaw());
    const QCP::SignDomain valueSigns = shownSigns(valueAxisRaw());
    if (mPlaced && mPlaced->keySigns == keySigns && mPlaced->valueSigns == valueSigns)
        return *mPlaced;
    PlacedRows placed { .keySigns = keySigns, .valueSigns = valueSigns };
    const Rows rows = currentRows();
    for (const QCPVectorFieldData& row : rows)
    {
        if (!std::isfinite(row.key) || !std::isfinite(row.value) || !std::isfinite(row.u)
            || !std::isfinite(row.v) || !hasSign(row.key, keySigns) || !hasSign(row.value, valueSigns))
            continue;
        const bool first = placed.count == 0;
        placed.keyMin = first ? row.key : std::min(placed.keyMin, row.key);
        placed.keyMax = first ? row.key : std::max(placed.keyMax, row.key);
        placed.valueMin = first ? row.value : std::min(placed.valueMin, row.value);
        placed.valueMax = first ? row.value : std::max(placed.valueMax, row.value);
        placed.maxMagnitude = std::max(placed.maxMagnitude, std::hypot(row.u, row.v));
        ++placed.count;
    }
    return mPlaced.emplace(placed);
}

double QCPVectorField::arrowScale() const
{
    if (mUnitsPerPixel)
        return 1.0 / *mUnitsPerPixel;
    const PlacedRows& placed = placedRows();
    if (placed.maxMagnitude <= 0.0)
        return 0.0;
    const double width = pixelsBetween(keyAxisRaw(), placed.keyMin, placed.keyMax);
    const double height = pixelsBetween(valueAxisRaw(), placed.valueMin, placed.valueMax);
    const double area = width * height;
    double length = 0.0; // the mean distance between the arrows
    if (area > 0.0)
        length = std::sqrt(area / double(placed.count));
    else if (width > 0.0 || height > 0.0)
        length = std::max(width, height) / double(placed.count - 1);
    else if (const QCPAxis* const key = keyAxisRaw()) // all at one place: a tenth of the axis
        length = pixelsBetween(key, key->range().lower, key->range().upper) / 10.0;
    return length / placed.maxMagnitude;
}

quint64 QCPVectorField::dependencyRevision() const
{
    // The offsets of an arrow are pixels, so they hold the direction of both axes.
    const QCPAxis* key = keyAxisRaw();
    const QCPAxis* value = valueAxisRaw();
    return qHashMulti(0, QCPPlottable1D<QCPVectorFieldData, QCPColorMapped>::dependencyRevision(),
                      key ? key->pixelOrientation() : 0, value ? value->pixelOrientation() : 0);
}

QCPRange QCPVectorField::colorDataBounds(bool& found) const
{
    found = false;
    if (!mColorByLength)
        return QCPRange();
    double lower = 0, upper = 0;
    const Rows rows = currentRows();
    for (const QCPVectorFieldData& row : rows)
    {
        if (!std::isfinite(row.u) || !std::isfinite(row.v))
            continue;
        const double length = std::hypot(row.u, row.v);
        if (!found)
        {
            lower = upper = length;
            found = true;
        }
        else
        {
            lower = std::min(lower, length);
            upper = std::max(upper, length);
        }
    }
    return found ? QCPRange(lower, upper) : QCPRange();
}

QCPRange QCPVectorField::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    foundRange = false;
    double lower = 0, upper = 0;
    const Rows rows = currentRows();
    for (const QCPVectorFieldData& row : rows)
    {
        if (!std::isfinite(row.key) || !std::isfinite(row.value) || !std::isfinite(row.u)
            || !std::isfinite(row.v))
            continue;
        const bool inDomain = inSignDomain == QCP::sdBoth
            || (inSignDomain == QCP::sdNegative ? row.key < 0 : row.key > 0);
        if (!inDomain)
            continue;
        if (!foundRange)
        {
            lower = upper = row.key;
            foundRange = true;
        }
        else
        {
            lower = std::min(lower, row.key);
            upper = std::max(upper, row.key);
        }
    }
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

QCPRange QCPVectorField::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                       const QCPRange& inKeyRange) const
{
    foundRange = false;
    const bool restricted = inKeyRange != QCPRange();
    double lower = 0, upper = 0;
    const Rows rows = currentRows();
    for (const QCPVectorFieldData& row : rows)
    {
        if (!std::isfinite(row.key) || !std::isfinite(row.value) || !std::isfinite(row.u)
            || !std::isfinite(row.v))
            continue;
        if (restricted && !inKeyRange.contains(row.key))
            continue;
        const bool inDomain = inSignDomain == QCP::sdBoth
            || (inSignDomain == QCP::sdNegative ? row.value < 0 : row.value > 0);
        if (!inDomain)
            continue;
        if (!foundRange)
        {
            lower = upper = row.value;
            foundRange = true;
        }
        else
        {
            lower = std::min(lower, row.value);
            upper = std::max(upper, row.value);
        }
    }
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

void QCPVectorField::draw(QCPDrawContext& context) const
{
    if (!hasRows() || !keyAxisRaw() || !valueAxisRaw())
        return;
    const Rows rows = currentRows();
    const double scale = arrowScale();
    // The default scale follows both axes: a zoom of either one records again.
    [[maybe_unused]] const QCPRange values = context.valueWindow();
    const QCPRange keys = context.keyWindow().widened(
        mShape == Shape::Barb ? 1.2 * mBarbLength.px : std::max(placedRows().maxMagnitude * scale, 2.0));
    const bool bounded = keys.size() > 0.0;
    auto begin = bounded ? rows.findBegin(keys.lower, false) : rows.begin();
    auto end = bounded ? rows.findEnd(keys.upper, false) : rows.end();
    if (begin == end)
        return;
    const QCPAxis* keyAxis = keyAxisRaw();
    const QCPAxis* valueAxis = valueAxisRaw();
    const bool keyHorizontal = keyAxis->orientation() == Qt::Horizontal;
    const bool valueHorizontal = valueAxis->orientation() == Qt::Horizontal;
    const double keySign = double(keyAxis->pixelOrientation());
    const double valueSign = double(valueAxis->pixelOrientation());
    QCPColorGradient gradient = this->gradient();
    const QCPRange colorRange = dataRange();
    const QCPScale colorScale = dataScale();
    auto colorOf = [&](const QCPVectorFieldData& row)
    {
        if (!mColorByLength)
            return mPen.color();
        return QColor::fromRgba(qUnpremultiply(
            gradient.color(std::hypot(row.u, row.v), colorRange, colorScale)));
    };
    for (auto it = begin; it != end; ++it)
    {
        const QCPVectorFieldData row = *it;
        if (!std::isfinite(row.key) || !std::isfinite(row.value) || !std::isfinite(row.u)
            || !std::isfinite(row.v))
            continue;
        const bool selectedRow = selected() && selection().contains(it.index());
        QColor color = colorOf(row);
        QPen pen = mPen;
        pen.setColor(color);
        QBrush brush(color);
        if (selectedRow && mSelectionDecorator)
        {
            pen = mSelectionDecorator->pen();
            if (mSelectionDecorator->brush().style() != Qt::NoBrush)
                brush = mSelectionDecorator->brush();
        }
        const QCP::Data at { row.key, row.value };
        context.setDataIndex(it.index());
        double dx = 0.0, dy = 0.0;
        if (keyHorizontal)
            dx += row.u * keySign;
        else
            dy += row.u * keySign;
        if (valueHorizontal)
            dx += row.v * valueSign;
        else
            dy += row.v * valueSign;
        if (mShape == Shape::Barb)
        {
            drawBarb(context, at, QPointF(dx, dy), pen, brush);
            continue;
        }
        dx *= scale;
        dy *= scale;
        const double lengthPx = std::hypot(dx, dy);
        if ((row.u == 0.0 && row.v == 0.0) || lengthPx <= 0.0)
        {
            context.circle(at, QCP::PixelLength { 2.0 }, pen, brush);
            continue;
        }
        QCP::PixelOffset start { 0, 0 };
        QCP::PixelOffset tip { dx, dy };
        if (mPivot == Pivot::Middle)
        {
            start = { -dx / 2.0, -dy / 2.0 };
            tip = { dx / 2.0, dy / 2.0 };
        }
        else if (mPivot == Pivot::Tip)
        {
            start = { -dx, -dy };
            tip = { 0, 0 };
        }
        context.line(at + start, at + tip, pen);
        const double ux = dx / lengthPx, uy = dy / lengthPx;
        const double headLength = std::min(8.0, lengthPx * 0.5);
        const double headWidth = headLength * 0.5;
        const QCP::PixelOffset base { tip.dx - ux * headLength, tip.dy - uy * headLength };
        const QCP::PixelOffset left { base.dx - uy * headWidth / 2.0,
                                      base.dy + ux * headWidth / 2.0 };
        const QCP::PixelOffset right { base.dx + uy * headWidth / 2.0,
                                       base.dy - ux * headWidth / 2.0 };
        const QCP::Position head[3] = { at + tip, at + left, at + right };
        context.polygon(std::span<const QCP::Position>(head, 3), QPen(Qt::NoPen), brush);
    }
    context.setDataIndex(-1);
}

void QCPVectorField::drawBarb(QCPDrawContext& context, QCP::Data at, QPointF wind, const QPen& pen,
                              const QBrush& brush) const
{
    const double speed = std::hypot(wind.x(), wind.y()), length = mBarbLength.px;
    if (speed <= 2.5)
    {
        context.circle(at, QCP::PixelLength { 0.15 * length }, pen, Qt::NoBrush);
        return;
    }
    const QPointF way = wind / speed, side(way.y(), -way.x());
    const double head = mPivot == Pivot::Tip ? 0.0 : mPivot == Pivot::Middle ? 0.5 : 1.0;
    const auto place = [&](const QPointF& p)
    {
        const QPointF offset = length * ((head - p.x()) * way + p.y() * side);
        return QCP::Position(at + QCP::PixelOffset { offset.x(), offset.y() });
    };
    const qcp::detail::Barb barb = qcp::detail::barbOf(speed);
    for (const auto& [from, to] : barb.lines)
        context.line(place(from), place(to), pen);
    for (const auto& [a, b, c] : barb.flags)
    {
        const QCP::Position flag[3] = { place(a), place(b), place(c) };
        context.polygon(std::span<const QCP::Position>(flag, 3), pen, brush);
    }
}

void QCPVectorField::drawLegendIcon(QCPDrawContext& icon) const
{
    icon.painter([this](QCPPainter& painter, const QCPTransform& transform)
                 { paintLegendIcon(&painter, qcp::unitBoxPixels(transform)); });
}

void QCPVectorField::paintLegendBarb(QCPPainter* painter, const QRectF& rect) const
{
    const qcp::detail::Barb barb = qcp::detail::barbOf(mKeyArrowLength > 0.0 ? mKeyArrowLength : 15.0);
    const double length = rect.width() / 1.125; // a line at the end leans past it
    const auto place = [&](const QPointF& p)
    { return QPointF(rect.right() - p.x() * length, rect.center().y() + (0.2 - p.y()) * length); };
    painter->setPen(mPen);
    painter->setBrush(mPen.color());
    for (const auto& [from, to] : barb.lines)
        painter->drawLine(place(from), place(to));
    for (const auto& [a, b, c] : barb.flags)
        painter->drawPolygon(QPolygonF { place(a), place(b), place(c) });
}

void QCPVectorField::paintLegendIcon(QCPPainter* painter, const QRectF& rect) const
{
    if (mShape == Shape::Barb)
        return paintLegendBarb(painter, rect);
    mKeyArrowScale = arrowScale();
    const double lengthPx = mKeyArrowLength * mKeyArrowScale;
    const QPointF centre = rect.center();
    painter->setPen(mPen);
    painter->setBrush(mPen.color());
    if (!(lengthPx > 0.0))
    {
        painter->drawEllipse(centre, 2.0, 2.0);
        return;
    }
    const QPointF tail(centre.x() - lengthPx / 2.0, centre.y());
    const QPointF tip(centre.x() + lengthPx / 2.0, centre.y());
    painter->drawLine(tail, tip);
    const double headLength = std::min(8.0, lengthPx * 0.5);
    const double headWidth = headLength * 0.5;
    const QPointF base(tip.x() - headLength, tip.y());
    QPolygonF head;
    head << tip << QPointF(base.x(), base.y() - headWidth / 2.0)
         << QPointF(base.x(), base.y() + headWidth / 2.0);
    painter->drawPolygon(head);
}
