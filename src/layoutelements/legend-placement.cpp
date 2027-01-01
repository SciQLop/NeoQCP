#include "legend-placement.h"
#include "../core.h"
#include "../layout.h"
#include "../plottables/plottable-bars.h"
#include "../plottables/plottable-curve.h"
#include "../plottables/plottable-graph.h"
#include "../plottables/plottable-histogram.h"
#include "layoutelement-axisrect.h"
#include <algorithm>
#include <cmath>

namespace
{
using qcp::detail::DrawnPoints;
using Joined = DrawnPoints::Joined;

// simplify: of longer data, every n-th row counts. The places are compared with each other, and all lose the same share.
constexpr qsizetype kMostRows = 2000;

struct ShownRows
{
    qsizetype begin = 0, end = 0, step = 1;
};

ShownRows shownRows(const QCPPlottable& plottable, const QCPPlottableInterface1D& data)
{
    ShownRows rows { 0, data.dataCount(), 1 };
    if (const auto key = plottable.keyAxis(); key && data.sortKeyIsMainKey())
    {
        rows.begin = data.findBegin(key->range().lower);
        rows.end = data.findEnd(key->range().upper);
    }
    rows.step = std::max<qsizetype>(1, (rows.end - rows.begin) / kMostRows);
    return rows;
}

void addGraph(const QCPGraph& graph, const ShownRows& rows, std::vector<DrawnPoints>& drawn)
{
    const auto data = const_cast<QCPGraph&>(graph).interface1D();
    for (int c = 0; c < graph.componentCount(); ++c)
    {
        const QCPLineComponent& component = graph.component(c);
        if (!component.visible)
            continue;
        DrawnPoints line;
        line.joined = component.lineStyle == QCPGraph::lsNone ? Joined::No : Joined::InALine;
        for (qsizetype row = rows.begin; row < rows.end; row += rows.step)
            line.points.push_back(graph.coordsToPixels(data->dataMainKey(row), graph.componentValueAt(c, row)));
        drawn.push_back(std::move(line));
    }
}

void addHistogram(const QCPHistogram& histogram, std::vector<DrawnPoints>& drawn)
{
    DrawnPoints bins { .points = { }, .joined = Joined::InPairs };
    const auto result = histogram.histogram();
    const std::vector<double> edges = result.edges();
    for (const std::vector<double>& heights : result.heights())
        for (std::size_t i = 0; i < heights.size() && i + 1 < edges.size(); ++i)
        {
            const double middle = (edges[i] + edges[i + 1]) / 2;
            bins.points.push_back(histogram.coordsToPixels(middle, 0));
            bins.points.push_back(histogram.coordsToPixels(middle, heights[i]));
        }
    drawn.push_back(std::move(bins));
}

void addRows(const QCPPlottable& plottable, const QCPPlottableInterface1D& data, const ShownRows& rows,
             std::vector<DrawnPoints>& drawn)
{
    const auto* bars = qobject_cast<const QCPBars*>(&plottable);
    const bool curve = qobject_cast<const QCPCurve*>(&plottable);
    DrawnPoints found { .points = { }, .joined = curve ? Joined::InALine : Joined::InPairs };
    for (qsizetype row = rows.begin; row < rows.end; row += rows.step)
    {
        const QCPRange range = data.dataValueRange(row);
        const QPointF at = data.dataPixelPosition(row);
        if (curve)
            found.points.push_back(at);
        else if (bars)
            found.points.insert(found.points.end(),
                                { plottable.coordsToPixels(data.dataMainKey(row), bars->baseValue()), at });
        else
            found.points.insert(found.points.end(), { plottable.coordsToPixels(data.dataMainKey(row), range.lower),
                                                      plottable.coordsToPixels(data.dataMainKey(row), range.upper) });
    }
    drawn.push_back(std::move(found));
}

bool crosses(const QRectF& box, const QPointF& a, const QPointF& b)
{
    const QPointF way = b - a;
    if (!std::isfinite(way.x()) || !std::isfinite(way.y())) // a gap, or a value the axis does not show
        return false;
    // The part of the line inside the box, side after side (Liang and Barsky).
    double from = 0, to = 1;
    const auto clip = [&](double speed, double room)
    {
        if (speed == 0)
            return room >= 0;
        const double t = room / speed;
        (speed < 0 ? from : to) = speed < 0 ? std::max(from, t) : std::min(to, t);
        return from <= to;
    };
    return clip(-way.x(), a.x() - box.left()) && clip(way.x(), box.right() - a.x())
        && clip(-way.y(), a.y() - box.top()) && clip(way.y(), box.bottom() - a.y());
}
} // namespace

std::vector<DrawnPoints> qcp::detail::drawnPoints(const QCPAxisRect& rect)
{
    std::vector<DrawnPoints> drawn;
    for (const auto& handle : rect.plottables())
    {
        QCPPlottable* const plottable = handle.get();
        if (!plottable || !plottable->realVisibility())
            continue;
        if (const auto* histogram = qobject_cast<const QCPHistogram*>(plottable))
        {
            addHistogram(*histogram, drawn);
            continue;
        }
        const QCPPlottableInterface1D* const data = plottable->interface1D().get();
        if (!data)
            continue;
        const ShownRows rows = shownRows(*plottable, *data);
        if (const auto* graph = qobject_cast<const QCPGraph*>(plottable))
            addGraph(*graph, rows, drawn);
        else
            addRows(*plottable, *data, rows, drawn);
    }
    return drawn;
}

int qcp::detail::coveredBy(const QRectF& box, const std::vector<DrawnPoints>& drawn)
{
    int covered = 0;
    for (const auto& [points, joined] : drawn)
    {
        if (joined != Joined::InPairs)
            covered += int(std::ranges::count_if(points, [&](const QPointF& p) { return box.contains(p); }));
        const std::size_t step = joined == Joined::InPairs ? 2 : 1;
        for (std::size_t i = 0; joined != Joined::No && i + 1 < points.size(); i += step)
            if (crosses(box, points[i], points[i + 1]))
            {
                ++covered;
                if (joined == Joined::InALine)
                    break;
            }
    }
    return covered;
}

Qt::Alignment qcp::detail::leastCovering(const QRect& area, const QSize& size, Qt::Alignment current,
                                         const std::vector<DrawnPoints>& drawn)
{
    const auto covered = [&](Qt::Alignment place) { return coveredBy(alignedIn(area, size, place), drawn); };
    Qt::Alignment best = current;
    int least = covered(current);
    // matplotlib's order.
    for (const Qt::Alignment place : { Qt::AlignRight | Qt::AlignTop, Qt::AlignLeft | Qt::AlignTop,
                                       Qt::AlignLeft | Qt::AlignBottom, Qt::AlignRight | Qt::AlignBottom,
                                       Qt::AlignLeft | Qt::AlignVCenter, Qt::AlignRight | Qt::AlignVCenter,
                                       Qt::AlignHCenter | Qt::AlignBottom, Qt::AlignHCenter | Qt::AlignTop,
                                       Qt::AlignHCenter | Qt::AlignVCenter })
        if (least > 0)
            if (const int found = covered(place); found < least)
            {
                least = found;
                best = place;
            }
    return best;
}
