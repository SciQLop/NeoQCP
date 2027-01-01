#include "contour-labels.h"
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace
{
bool clipToRect(QPointF& a, QPointF& b, const QRectF& rect)
{
    double tMin = 0.0, tMax = 1.0;
    const QPointF delta = b - a;
    const auto clipAxis = [&](double start, double span, double low, double high)
    {
        if (std::abs(span) < 1e-12)
            return start >= low && start <= high;
        double first = (low - start) / span;
        double second = (high - start) / span;
        if (first > second)
            std::swap(first, second);
        tMin = std::max(tMin, first);
        tMax = std::min(tMax, second);
        return tMin < tMax;
    };
    if (!clipAxis(a.x(), delta.x(), rect.left(), rect.right())
        || !clipAxis(a.y(), delta.y(), rect.top(), rect.bottom()))
        return false;
    const QPointF start = a;
    if (tMin > 0.0)
        a = start + delta * tMin;
    if (tMax < 1.0)
        b = start + delta * tMax;
    return true;
}

//! The pixels of a contour line without a gap, no more than kSpotStep apart where it is straight.
using Strand = std::vector<QPointF>;
constexpr double kSpotStep = 4.0;

double pixelsBetween(const QPointF& a, const QPointF& b)
{
    const QPointF way = b - a; // not std::hypot: pixels do not overflow, and it takes much longer
    return std::sqrt(QPointF::dotProduct(way, way));
}

//! The place of a label of \a size whose text starts at \a first of \a strand; none where the line
//! ends or bends before the text does.
std::optional<QCPContourLabelSpot> spotAt(const Strand& strand, std::size_t first, const QSizeF& size)
{
    std::size_t last = first + 1;
    double along = 0;
    while (last < strand.size() && pixelsBetween(strand[first], strand[last]) < size.width())
    {
        along += pixelsBetween(strand[last - 1], strand[last]);
        if (along > 3 * size.width()) // it curls up here: no use following it to its end
            return std::nullopt;
        ++last;
    }
    if (last >= strand.size())
        return std::nullopt;
    const QPointF chord = strand[last] - strand[first];
    const double length = pixelsBetween(strand[first], strand[last]);
    const QPointF normal(-chord.y() / length, chord.x() / length);
    double low = 0, high = 0;
    for (std::size_t i = first + 1; i < last; ++i)
    {
        const double beside = QPointF::dotProduct(strand[i] - strand[first], normal);
        low = std::min(low, beside);
        high = std::max(high, beside);
    }
    const double bend = (high - low) / 2;
    if (bend > size.height() / 4)
        return std::nullopt;
    double angle = qRadiansToDegrees(std::atan2(chord.y(), chord.x()));
    if (angle > 90.0)
        angle -= 180.0;
    else if (angle <= -90.0)
        angle += 180.0;
    const double c = std::abs(chord.x()) / length, d = std::abs(chord.y()) / length;
    QRectF box(0, 0, c * size.width() + d * size.height(), d * size.width() + c * size.height());
    box.moveCenter((strand[first] + strand[last]) / 2 + normal * (low + high) / 2);
    const double offMiddle = std::abs(double(first + last) - double(strand.size() - 1));
    return QCPContourLabelSpot { box, angle, { qRound(bend), offMiddle } };
}

void appendSpots(std::vector<QCPContourLabelSpot>& spots, const Strand& strand, const QSizeF& size)
{
    double sinceLast = kSpotStep;
    for (std::size_t first = 0; first + 1 < strand.size(); ++first)
    {
        if (sinceLast >= kSpotStep)
        {
            sinceLast = 0;
            if (const auto spot = spotAt(strand, first, size))
                spots.push_back(*spot);
        }
        sinceLast += pixelsBetween(strand[first], strand[first + 1]);
    }
}
} // namespace

std::vector<std::vector<QPointF>> qcpVisibleStrands(std::span<const QPointF> line, const QRectF& visible,
                                                    double step)
{
    std::vector<Strand> strands;
    for (std::size_t i = 1; i < line.size(); ++i)
    {
        QPointF a = line[i - 1], b = line[i];
        if (!clipToRect(a, b, visible))
            continue;
        if (strands.empty() || pixelsBetween(strands.back().back(), a) > 1e-3)
            strands.push_back({ a });
        const int steps = step > 0 ? std::max(1, qCeil(pixelsBetween(a, b) / step)) : 1;
        for (int k = 1; k <= steps; ++k)
            strands.back().push_back(a + (b - a) * k / steps);
    }
    return strands;
}

std::optional<QCPContourLabelSpot> qcpContourLabelSpot(std::span<const QPointF> line, const QSizeF& size,
                                                       const QRectF& visible,
                                                       const std::function<bool(const QPointF&)>& fits)
{
    std::vector<QCPContourLabelSpot> spots;
    for (const Strand& strand : qcpVisibleStrands(line, visible, kSpotStep))
        appendSpots(spots, strand, size);
    std::ranges::stable_sort(spots, {}, &QCPContourLabelSpot::rank);
    const auto spot = std::ranges::find_if(spots, [&](const QCPContourLabelSpot& at)
                                           { return visible.contains(at.box) && fits(at.box.center()); });
    return spot != spots.end() ? std::optional(*spot) : std::nullopt;
}
