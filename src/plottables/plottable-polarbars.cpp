/***************************************************************************
**                                                                        **
**  NeoQCP                                                                **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
****************************************************************************/

#include "plottable-polarbars.h"

#include "../coordinate-system.h"
#include "../coords.h"
#include "../misuse.h"
#include "../painting/draw-context.h"
#include "../polar/angularaxis.h"
#include "../polar/polar-area.h"
#include "../polar/radialaxis.h"
#include <algorithm>
#include <cmath>

namespace
{
constexpr double kArcStepDegrees = 2.0;

QPolygonF wedgePolygon(const QCPPolarBarsData& bar, double angularLower, double angularSpan, double explode)
{
    if (!std::isfinite(bar.angle) || !std::isfinite(bar.radius) || !std::isfinite(bar.width)
        || !std::isfinite(bar.base) || !(angularSpan > 0.0))
        return { };
    const double width = std::abs(bar.width);
    const double outer = std::max(bar.base, bar.radius);
    const double inner = std::min(bar.base, bar.radius);
    if (!(width > 0.0) || outer == inner)
        return { };
    double start = bar.angle - width * 0.5;
    double end = bar.angle + width * 0.5;
    if (width >= angularSpan)
    {
        start = angularLower;
        end = angularLower + angularSpan;
    }
    if (end < start)
        std::swap(start, end);
    const double sweepDegrees = (end - start) / angularSpan * 360.0;
    const int steps = std::max(1, int(std::ceil(sweepDegrees / kArcStepDegrees - 1e-9)));
    QPolygonF polygon;
    polygon.reserve((steps + 1) * 2);
    for (int i = 0; i <= steps; ++i)
    {
        const double angle = start + (end - start) * i / steps;
        polygon << QPointF(angle, outer);
    }
    for (int i = steps; i >= 0; --i)
    {
        const double angle = start + (end - start) * i / steps;
        polygon << QPointF(angle, inner);
    }
    if (explode != 0.0 && width < angularSpan)
        for (QPointF& point : polygon)
        {
            // Seen from the middle of the wedge: the move is along x.
            const double turn = (point.x() - bar.angle) / angularSpan * 2 * M_PI;
            const double x = point.y() * std::cos(turn) + explode, y = point.y() * std::sin(turn);
            point = QPointF(bar.angle + std::atan2(y, x) / (2 * M_PI) * angularSpan, std::hypot(x, y));
        }
    return polygon;
}

bool angularGeometry(const QCPCoordinateSystem* system, double& lower, double& span)
{
    if (!system)
        return false;
    const auto* angular = qobject_cast<const QCPPolarAxisAngular*>(system->keyAxis());
    if (!angular)
        return false;
    const QCPRange range = angular->range();
    lower = range.lower;
    span = range.size();
    return span > 0.0;
}
} // namespace

QCPPolarBarsData::QCPPolarBarsData() : QCPPolarBarsData(0, 0, 0, 0) { }

QCPPolarBarsData::QCPPolarBarsData(double angle_, double radius_, double width_, double base_)
        : angle(angle_)
        , radius(radius_)
        , width(width_)
        , base(base_)
{
}

QCPPolarBars::QCPPolarBars() : QCPPlottable1D<QCPPolarBarsData>(QCP::Capabilities { })
{
    mPen.setColor(Qt::blue);
    mPen.setStyle(Qt::SolidLine);
    mBrush.setColor(QColor(0, 0, 0, 30));
    mBrush.setStyle(Qt::SolidPattern);
    mSelectionDecorator->setBrush(QBrush(QColor(160, 160, 255)));
}

QCPPolarBars::~QCPPolarBars()
{
    beginTeardown(this);
    closeFeed();
}

QCPRowsFeed<QCPPolarBars> QCPPolarBars::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return { feedChannel(), this };
}

QCPHandle<QCPPolarAxisAngular> QCPPolarBars::angularAxis() const
{
    return QCPHandle<QCPPolarAxisAngular>(
        qobject_cast<QCPPolarAxisAngular*>(system() ? system()->keyAxis() : nullptr));
}

QCPHandle<QCPPolarAxisRadial> QCPPolarBars::radialAxis() const
{
    return QCPHandle<QCPPolarAxisRadial>(
        qobject_cast<QCPPolarAxisRadial*>(system() ? system()->valueAxis() : nullptr));
}

void QCPPolarBars::setExplode(double distance)
{
    QCP_CHECK_OR_RETURN(std::isfinite(distance) && distance >= 0.0,
                        "a wedge moves outward by a finite distance, 0 or more", );
    change(mExplode, distance, &QCPPolarBars::explodeChanged);
}

void QCPPolarBars::setData(std::vector<double> angles, std::vector<double> radii,
                           std::vector<double> widths, std::vector<double> bases,
                           bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(angles, radii, widths, bases),
                        "angles, radii, widths and bases have different sizes");
    setColumns(std::move(angles),
               qcp::detail::listOf(std::move(radii), std::move(widths), std::move(bases)),
               alreadySorted);
}

void QCPPolarBars::addData(std::vector<double> angles, std::vector<double> radii,
                           std::vector<double> widths, std::vector<double> bases,
                           bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(angles, radii, widths, bases),
                        "angles, radii, widths and bases have different sizes");
    addColumns(angles,
               qcp::detail::listOf(std::move(radii), std::move(widths), std::move(bases)),
               alreadySorted);
}

void QCPPolarBars::addData(double angle, double radius, double width, double base)
{
    addRow(QCPPolarBarsData(angle, radius, width, base));
}

QCPDataSelection QCPPolarBars::selectTestRect(const QRectF& rect, bool onlySelectable) const
{
    QCPDataSelection result;
    if ((onlySelectable && mSelectable == QCP::stNone) || !hasRows() || !system())
        return result;
    double lower = 0, span = 0;
    if (!angularGeometry(system(), lower, span))
        return result;
    const QCPTransform frame = system()->transform();
    if (!frame.valid())
        return result;
    const Rows rows = currentRows();
    for (qsizetype i = 0; i < rows.size(); ++i)
    {
        const QPolygonF data = wedgePolygon(rows[i], lower, span, mExplode);
        if (data.isEmpty())
            continue;
        QPolygonF pixels;
        pixels.reserve(data.size());
        for (const QPointF& point : data)
        {
            const QCP::Pixels pixel = frame.map(QCP::Data { point.x(), point.y() });
            if (std::isfinite(pixel.x) && std::isfinite(pixel.y))
                pixels << QPointF(pixel.x, pixel.y);
        }
        if (pixels.isEmpty())
            continue;
        if (pixels.boundingRect().intersects(rect)
            && !pixels.intersected(QPolygonF(rect)).isEmpty())
            result.addDataRange(QCPDataRange(i, i + 1), false);
    }
    result.simplify();
    return result;
}

QCPRange QCPPolarBars::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    foundRange = false;
    double lower = 0, upper = 0;
    const Rows rows = currentRows();
    for (const QCPPolarBarsData& row : rows)
    {
        if (!std::isfinite(row.angle) || !std::isfinite(row.radius) || !std::isfinite(row.width)
            || !std::isfinite(row.base))
            continue;
        const bool inDomain = inSignDomain == QCP::sdBoth
            || (inSignDomain == QCP::sdNegative ? row.angle < 0 : row.angle > 0);
        if (!inDomain)
            continue;
        const double half = std::abs(row.width) * 0.5;
        const double a = row.angle - half;
        const double b = row.angle + half;
        if (!foundRange)
        {
            lower = a;
            upper = b;
            foundRange = true;
        }
        else
        {
            lower = std::min(lower, a);
            upper = std::max(upper, b);
        }
    }
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

QCPRange QCPPolarBars::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                     const QCPRange& inKeyRange) const
{
    foundRange = false;
    const bool restricted = inKeyRange != QCPRange();
    double lower = 0, upper = 0;
    auto add = [&](double value)
    {
        if (!std::isfinite(value))
            return;
        const bool inDomain = inSignDomain == QCP::sdBoth
            || (inSignDomain == QCP::sdNegative ? value < 0 : value > 0);
        if (!inDomain)
            return;
        if (!foundRange)
        {
            lower = upper = value;
            foundRange = true;
        }
        else
        {
            lower = std::min(lower, value);
            upper = std::max(upper, value);
        }
    };
    double firstAngle = 0, turn = 0;
    const bool wraps = angularGeometry(system(), firstAngle, turn);
    const auto reachesTheKeyRange = [&](const QCPPolarBarsData& row)
    {
        const double width = std::abs(row.width);
        double begin = row.angle - width * 0.5;
        if (wraps) // of the bar's places, one per turn, the last that begins in or before the range
            begin += std::floor((inKeyRange.upper - begin) / turn) * turn;
        return begin <= inKeyRange.upper && begin + width >= inKeyRange.lower;
    };
    const Rows rows = currentRows();
    for (const QCPPolarBarsData& row : rows)
    {
        if (!std::isfinite(row.angle) || !std::isfinite(row.radius) || !std::isfinite(row.width)
            || !std::isfinite(row.base))
            continue;
        if (restricted && !reachesTheKeyRange(row))
            continue;
        // What is moved outward reaches its radius further out, whatever its width.
        const bool moved = mExplode != 0.0 && !(wraps && std::abs(row.width) >= turn);
        add(row.base);
        add(row.radius + (moved ? mExplode : 0.0));
    }
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

quint64 QCPPolarBars::dependencyRevision() const
{
    double lower = 0, span = 0; // what a full ring is, and where its points lie
    const bool known = system() && angularGeometry(system(), lower, span);
    return qHashMulti(QCPPlottable1D<QCPPolarBarsData>::dependencyRevision(), known, lower, span);
}

void QCPPolarBars::draw(QCPDrawContext& context) const
{
    if (!hasRows() || !system())
        return;
    double lower = 0, span = 0;
    if (!angularGeometry(system(), lower, span))
        return;
    const bool selectedAny = selected();
    const Rows rows = currentRows();
    for (qsizetype i = 0; i < rows.size(); ++i)
    {
        const QPolygonF polygon = wedgePolygon(rows[i], lower, span, mExplode);
        if (polygon.isEmpty())
            continue;
        const bool selectedRow = selectedAny && selection().contains(i);
        const QPen pen = selectedRow && mSelectionDecorator ? mSelectionDecorator->pen() : mPen;
        const QBrush brush
            = selectedRow && mSelectionDecorator ? mSelectionDecorator->brush() : mBrush;
        context.setDataIndex(i);
        const bool fullRing = std::abs(rows[i].width) >= span;
        if (!fullRing)
        {
            context.polygon(polygon, pen, brush);
            continue;
        }
        context.polygon(polygon, QPen(Qt::NoPen), brush);
        if (pen.style() == Qt::NoPen)
            continue;
        const double outer = std::max(rows[i].base, rows[i].radius);
        const double inner = std::min(rows[i].base, rows[i].radius);
        const double sweepDegrees = 360.0;
        const int steps = std::max(1, int(std::ceil(sweepDegrees / kArcStepDegrees - 1e-9)));
        const auto ringPoints = [&](double radius)
        {
            auto points = std::make_shared<std::vector<QPointF>>();
            points->reserve(static_cast<std::size_t>(steps) + 2);
            for (int k = 0; k <= steps; ++k)
                points->emplace_back(lower + span * double(k) / double(steps), radius);
            points->push_back(points->front());
            return points;
        };
        context.polyline(ringPoints(outer), pen);
        context.polyline(ringPoints(inner), pen);
    }
    context.setDataIndex(-1);
}

void QCPPolarBars::drawLegendIcon(QCPDrawContext& icon) const
{
    icon.rect(QCP::AxisRatio { 0.165, 0.165 }, QCP::AxisRatio { 0.835, 0.835 }, mPen, mBrush);
}
