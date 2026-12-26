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
        : QCPPlottable1D<QCPVectorFieldData, QCPColorMapped>(QCP::Capabilities { })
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

void QCPVectorField::setData(const QVector<double>& keys, const QVector<double>& values,
                             const QVector<double>& u, const QVector<double>& v,
                             bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values, u, v),
                        "keys, values, u and v have different sizes");
    setColumns(keys, { values, u, v }, alreadySorted);
}

void QCPVectorField::addData(const QVector<double>& keys, const QVector<double>& values,
                             const QVector<double>& u, const QVector<double>& v,
                             bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values, u, v),
                        "keys, values, u and v have different sizes");
    addColumns(keys, { values, u, v }, alreadySorted);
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
    qcpEmit(this, mParentPlot, &QCPVectorField::unitsPerPixelChanged, mUnitsPerPixel);
}

void QCPVectorField::setPivot(Pivot pivot)
{
    const QCPEmissionScope scope;
    if (mPivot == pivot)
        return;
    mPivot = pivot;
    update();
    qcpEmit(this, mParentPlot, &QCPVectorField::pivotChanged, mPivot);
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
    qcpEmit(this, mParentPlot, &QCPVectorField::keyArrowChanged);
}

void QCPVectorField::rowsChanged()
{
    mStatsDirty = true;
    if (mColorByLength)
        rescaleDataRange();
}

const QCPVectorField::AllRowsStats& QCPVectorField::allRowsStats() const
{
    if (!mStatsDirty)
        return mStats;
    mStats = AllRowsStats();
    const Rows rows = currentRows();
    for (const QCPVectorFieldData& row : rows)
    {
        if (!std::isfinite(row.key) || !std::isfinite(row.value) || !std::isfinite(row.u)
            || !std::isfinite(row.v))
            continue;
        if (!mStats.valid)
        {
            mStats.keyMin = mStats.keyMax = row.key;
            mStats.valueMin = mStats.valueMax = row.value;
            mStats.valid = true;
        }
        else
        {
            mStats.keyMin = std::min(mStats.keyMin, row.key);
            mStats.keyMax = std::max(mStats.keyMax, row.key);
            mStats.valueMin = std::min(mStats.valueMin, row.value);
            mStats.valueMax = std::max(mStats.valueMax, row.value);
        }
        mStats.maxMagnitude = std::max(mStats.maxMagnitude, std::hypot(row.u, row.v));
        ++mStats.count;
    }
    mStatsDirty = false;
    return mStats;
}

double QCPVectorField::defaultScale(double keyPixels, double valuePixels) const
{
    const AllRowsStats& stats = allRowsStats();
    if (!stats.valid || stats.maxMagnitude <= 0.0 || stats.count <= 0)
        return 0.0;
    const double keySpanPx = (stats.keyMax - stats.keyMin) * keyPixels;
    const double valueSpanPx = (stats.valueMax - stats.valueMin) * valuePixels;
    const double area = keySpanPx * valueSpanPx;
    const double meanDistance = area > 0.0
        ? std::sqrt(area / double(stats.count))
        : std::max(keySpanPx, valueSpanPx);
    return meanDistance / stats.maxMagnitude;
}

double QCPVectorField::arrowScale() const
{
    if (mUnitsPerPixel)
        return 1.0 / *mUnitsPerPixel;
    return defaultScale(qcpKeyPixelsPerUnit(keyAxisRaw()), qcpKeyPixelsPerUnit(valueAxisRaw()));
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
    const QCPKeyWindow window = context.keyWindow();
    const double scale = arrowScale();
    const double keyPixels = window.pixelsPerKey > 0.0 ? window.pixelsPerKey : 1.0;
    QCPRange keys = window.keys;
    if (keys.size() > 0.0)
    {
        const double reachPx = std::max(allRowsStats().maxMagnitude * scale, 2.0);
        const double reachKeys = reachPx / keyPixels;
        keys = QCPRange(keys.lower - reachKeys, keys.upper + reachKeys);
    }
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

void QCPVectorField::drawLegendIcon(QCPDrawContext& icon) const
{
    icon.painter([this](QCPPainter& painter, const QCPTransform& transform)
                 { paintLegendIcon(&painter, qcp::unitBoxPixels(transform)); });
}

void QCPVectorField::paintLegendIcon(QCPPainter* painter, const QRectF& rect) const
{
    const double lengthPx = mKeyArrowLength * arrowScale();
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
