#include "plottable-vectorfield.h"

#include "../axis/axis.h"
#include "../core.h"
#include "../misuse.h"
#include "../painting/draw-context.h"
#include "../selection.h"
#include "../signal-delivery.h"
#include "../teardown.h"

#include <QBrush>
#include <QPen>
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
    QCP_CHECK_OR_RETURN(!unitsPerPixel
                            || (std::isfinite(*unitsPerPixel) && *unitsPerPixel > 0.0),
                        "unitsPerPixel must be finite and positive");
    if (mUnitsPerPixel == unitsPerPixel)
        return;
    mUnitsPerPixel = unitsPerPixel;
    update();
}

void QCPVectorField::setPivot(Pivot pivot)
{
    if (mPivot == pivot)
        return;
    mPivot = pivot;
    update();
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
    QCP_CHECK_OR_RETURN(std::isfinite(length) && length >= 0.0,
                        "the key arrow length must be finite and not negative");
    mKeyArrowLength = length;
    mKeyArrowText = text;
    if (!text.isEmpty())
        setName(text);
    update();
}

void QCPVectorField::rowsChanged()
{
    if (mColorByLength)
        rescaleDataRange();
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
    const bool bounded = window.keys.size() > 0.0;
    auto begin = bounded ? rows.findBegin(window.keys.lower, false) : rows.begin();
    auto end = bounded ? rows.findEnd(window.keys.upper, false) : rows.end();
    if (begin == end)
        return;
    const double pixelsPerUnit = bounded && window.pixelsPerKey > 0.0 ? window.pixelsPerKey : 1.0;
    double maxMagnitude = 0.0;
    double distanceSum = 0.0;
    qsizetype pairs = 0;
    bool hasPrevious = false;
    QCPVectorFieldData previous;
    for (auto it = begin; it != end; ++it)
    {
        const QCPVectorFieldData row = *it;
        if (!std::isfinite(row.key) || !std::isfinite(row.value) || !std::isfinite(row.u)
            || !std::isfinite(row.v))
            continue;
        maxMagnitude = std::max(maxMagnitude, std::hypot(row.u, row.v));
        if (hasPrevious)
        {
            distanceSum += std::hypot(row.key - previous.key, row.value - previous.value)
                * pixelsPerUnit;
            ++pairs;
        }
        previous = row;
        hasPrevious = true;
    }
    double scale = 0.0;
    if (mUnitsPerPixel)
        scale = 1.0 / *mUnitsPerPixel;
    else if (maxMagnitude > 0.0 && pairs > 0)
        scale = (distanceSum / double(pairs)) / maxMagnitude;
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
        const double dx = row.u * scale;
        const double dy = -row.v * scale;
        const double lengthPx = std::hypot(dx, dy);
        if (row.u == 0.0 && row.v == 0.0 || lengthPx <= 0.0)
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
    const QCP::AxisRatio tail { 0.1, 0.5 };
    const QCP::AxisRatio tip { 0.85, 0.5 };
    const QCP::AxisRatio left { 0.65, 0.2 };
    const QCP::AxisRatio right { 0.65, 0.8 };
    icon.line(tail, tip, mPen);
    const QCP::Position head[3] = { tip, left, right };
    icon.polygon(std::span<const QCP::Position>(head, 3), QPen(Qt::NoPen), QBrush(mPen.color()));
}
