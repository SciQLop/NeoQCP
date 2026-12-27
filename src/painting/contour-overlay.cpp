#include "contour-overlay.h"
#include <Profiling.hpp>
#include <QFontMetricsF>
#include <QtMath>
#include <algorithm>
#include <axis/axis.h>
#include <cmath>
#include <core.h>
#include <layoutelements/layoutelement-axisrect.h>
#include <map>
#include <memory>
#include <optional>
#include <painting/draw-commands.h>
#include <painting/draw-context.h>
#include <datasource/colormap-data.h>
#include <misuse.h>
#include <utility>
#include <vector>

bool QCPContourOverlay::setLevels(const QVector<double>& levels)
{
    // Always applied: it also turns automatic levels off, which the levels alone do not show.
    const bool changed = mLevels != levels;
    mLevels = levels;
    mAutoCount = 0;
    invalidate();
    return changed;
}

bool QCPContourOverlay::setAutoLevels(int count)
{
    // Automatic levels drop the explicit ones.
    const bool changed = !mLevels.isEmpty();
    mAutoCount = qMax(0, count);
    mLevels.clear();
    invalidate();
    return changed;
}

bool QCPContourOverlay::setPen(const QPen& pen)
{
    if (pen == mPen)
        return false;
    mPen = pen;
    invalidate();
    return true;
}

bool QCPContourOverlay::setStyles(const QVector<QCPContourStyle>& styles)
{
    for (const QCPContourStyle& style : styles)
        QCP_CHECK_OR_RETURN(std::isfinite(style.level), "contour styles need finite levels", false);
    if (styles == mStyles)
        return false;
    mStyles = styles;
    invalidate();
    return true;
}

bool QCPContourOverlay::setLabelFormat(const QCPContourLabelFormat& format)
{
    QCP_CHECK_OR_RETURN(format.precision >= 0 && format.precision <= 99,
                        "contour label precision must be between 0 and 99", false);
    QCP_CHECK_OR_RETURN(format.format == 'e' || format.format == 'E' || format.format == 'f'
                            || format.format == 'g' || format.format == 'G',
                        "contour label format must be one of e, E, f, g, G", false);
    if (mLabelFormat == format)
        return false;
    mLabelFormat = format;
    invalidate();
    return true;
}

bool QCPContourOverlay::setLabelsEnabled(bool enabled)
{
    if (enabled == mLabelsEnabled)
        return false;
    mLabelsEnabled = enabled;
    return true;
}

namespace
{
//! Whether a log scale spaces \a range by decades: on either side of zero.
bool sameSign(const QCPRange& range)
{
    return range.lower > 0 || range.upper < 0;
}

bool drawable(const QCPColorMapData* grid)
{
    if (!grid || grid->keySize() < 2 || grid->valueSize() < 2)
        return false;
    const QCPRange bounds = grid->dataBounds();
    const double keySpan = grid->keyRange().size();
    const double valueSpan = grid->valueRange().size();
    return bounds.lower < bounds.upper && std::isfinite(bounds.lower) && std::isfinite(bounds.upper)
        && keySpan > 0 && valueSpan > 0 && std::isfinite(keySpan) && std::isfinite(valueSpan);
}

QRectF gridRect(const QCPColorMapData* grid, const QCPAxis* keyAxis, const QCPAxis* valueAxis)
{
    const QCPRange keys = grid->keyRange();
    const QCPRange values = grid->valueRange();
    if (keyAxis->orientation() == Qt::Vertical)
        return QRectF(QPointF(valueAxis->coordToPixel(values.upper), keyAxis->coordToPixel(keys.lower)),
                      QPointF(valueAxis->coordToPixel(values.lower), keyAxis->coordToPixel(keys.upper)));
    return QRectF(QPointF(keyAxis->coordToPixel(keys.lower), valueAxis->coordToPixel(values.upper)),
                  QPointF(keyAxis->coordToPixel(keys.upper), valueAxis->coordToPixel(values.lower)));
}

QPointF dataPoint(const QCPColorMapData* grid, const QLineF& segment, bool second,
                  const QCPScale& keyScale, const QCPScale& valueScale)
{
    const QCPRange keys = grid->keyRange();
    const QCPRange values = grid->valueRange();
    const double u = second ? segment.x2() : segment.x1();
    const double v = second ? segment.y2() : segment.y1();
    const double key = keyScale.isLog() && sameSign(keys)
        ? keys.lower * std::pow(keys.upper / keys.lower, u)
        : (keyScale.isSymlog()
               ? keyScale.fromScale(keyScale.toScale(keys.lower)
                                    + u * (keyScale.toScale(keys.upper)
                                           - keyScale.toScale(keys.lower)))
               : keys.lower + u * keys.size());
    const double value = valueScale.isLog() && sameSign(values)
        ? values.upper * std::pow(values.lower / values.upper, v)
        : (valueScale.isSymlog()
               ? valueScale.fromScale(valueScale.toScale(values.upper)
                                      + v * (valueScale.toScale(values.lower)
                                             - valueScale.toScale(values.upper)))
               : values.upper - v * values.size());
    return QPointF(key, value);
}

QPointF gridToPixel(const QRectF& imageRect, bool keyIsVertical, double u, double v)
{
    return keyIsVertical
        ? QPointF(imageRect.left() + v * imageRect.width(), imageRect.top() + u * imageRect.height())
        : QPointF(imageRect.left() + u * imageRect.width(),
                  imageRect.top() + v * imageRect.height());
}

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

//! A place for a label: the box it fills, its angle, and how far the line bends under it, then how
//! far it is from the middle of the line. The lowest rank is the best place.
struct LabelSpot
{
    QRectF box;
    double angle = 0;
    std::pair<int, double> rank;
};

double pixelsBetween(const QPointF& a, const QPointF& b)
{
    return std::hypot(b.x() - a.x(), b.y() - a.y());
}

template <typename Segments>
std::vector<Strand> visibleStrands(const Segments& segments, const QRectF& imageRect,
                                   bool keyIsVertical, const QRectF& visible)
{
    std::vector<Strand> strands;
    for (const auto& segment : segments)
    {
        QPointF a = gridToPixel(imageRect, keyIsVertical, segment.a.x(), segment.a.y());
        QPointF b = gridToPixel(imageRect, keyIsVertical, segment.b.x(), segment.b.y());
        if (!clipToRect(a, b, visible))
            continue;
        if (strands.empty() || pixelsBetween(strands.back().back(), a) > 1e-3)
            strands.push_back({ a });
        const int steps = std::max(1, qCeil(pixelsBetween(a, b) / kSpotStep));
        for (int i = 1; i <= steps; ++i)
            strands.back().push_back(a + (b - a) * i / steps);
    }
    return strands;
}

//! The place of a label of \a size whose text starts at \a first of \a strand; none where the line
//! ends or bends before the text does.
std::optional<LabelSpot> spotAt(const Strand& strand, std::size_t first, const QSizeF& size)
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
    return LabelSpot { box, angle, { qRound(bend), offMiddle } };
}

void appendSpots(std::vector<LabelSpot>& spots, const Strand& strand, const QSizeF& size)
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

QVector<double> QCPContourOverlay::resolveLevels(const QCPColorMapData* grid,
                                                 const QCPScale& dataScale) const
{
    QVector<double> levels;
    if (!mLevels.isEmpty())
    {
        std::copy_if(mLevels.cbegin(), mLevels.cend(), std::back_inserter(levels),
                     [](double level) { return std::isfinite(level); });
        return levels;
    }
    const QCPRange bounds = grid->dataBounds();
    if (dataScale.isLog() && sameSign(bounds))
    {
        const double ratio = std::pow(bounds.upper / bounds.lower, 1.0 / (mAutoCount + 1));
        for (int i = 1; i <= mAutoCount; ++i)
            levels.append(bounds.lower * std::pow(ratio, i));
    }
    else if (dataScale.isSymlog())
    {
        const double lo = dataScale.toScale(bounds.lower);
        const double step = (dataScale.toScale(bounds.upper) - lo) / (mAutoCount + 1);
        for (int i = 1; i <= mAutoCount; ++i)
            levels.append(dataScale.fromScale(lo + i * step));
    }
    else
    {
        const double step = (bounds.upper - bounds.lower) / (mAutoCount + 1);
        for (int i = 1; i <= mAutoCount; ++i)
            levels.append(bounds.lower + i * step);
    }
    return levels;
}

const QCPContourOverlay::Lines& QCPContourOverlay::linesFor(const QCPColorMapData* grid,
                                                            const Key& key, bool exporting)
{
    for (const Lines& cached : mCache)
        if (cached.key == key)
            return cached;
    PROFILE_HERE_N("QCPContourOverlay::extract");
    Lines& slot = mCache[exporting ? 1 : 0];
    slot.key = key;
    slot.lines = QCPContourExtractor::extract(grid, key.levels, key.maxDim);
    slot.chains = buildChains(slot.lines);
    return slot;
}

QVector<QCPContourOverlay::Chain> QCPContourOverlay::buildChains(
    const QVector<QCPContourExtractor::ContourLine>& lines) const
{
    QVector<Chain> chains;
    for (const QCPContourExtractor::ContourLine& line : lines)
    {
        QVector<ChainSegment> segments;
        segments.reserve(line.segments.size());
        for (const QLineF& segment : line.segments)
            if (QLineF(segment.p1(), segment.p2()).length() > 1e-12)
                segments.append({ segment.p1(), segment.p2() });
        if (segments.isEmpty())
            continue;
        const auto keyOf = [](const QPointF& point)
        {
            return std::pair<qint64, qint64> { qRound64(point.x() * 1e8), qRound64(point.y() * 1e8) };
        };
        std::map<std::pair<qint64, qint64>, std::vector<std::pair<int, int>>> incidence;
        for (int i = 0; i < int(segments.size()); ++i)
        {
            incidence[keyOf(segments[std::size_t(i)].a)].push_back({ i, 0 });
            incidence[keyOf(segments[std::size_t(i)].b)].push_back({ i, 1 });
        }
        QVector<bool> used(segments.size(), false);
        const auto unusedAt = [&](const std::pair<qint64, qint64>& key)
            -> std::optional<std::pair<int, int>>
        {
            const auto found = incidence.find(key);
            if (found == incidence.end())
                return std::nullopt;
            for (const auto& entry : found->second)
                if (!used[std::size_t(entry.first)])
                    return entry;
            return std::nullopt;
        };
        for (int start = 0; start < int(segments.size()); ++start)
        {
            if (used[std::size_t(start)])
                continue;
            used[std::size_t(start)] = true;
            QVector<ChainSegment> forward;
            forward.append(segments[std::size_t(start)]);
            auto forwardKey = keyOf(segments[std::size_t(start)].b);
            while (const auto next = unusedAt(forwardKey))
            {
                const int index = next->first;
                const int end = next->second;
                used[std::size_t(index)] = true;
                const ChainSegment& segment = segments[std::size_t(index)];
                if (end == 0)
                {
                    forward.append({ segment.a, segment.b });
                    forwardKey = keyOf(segment.b);
                }
                else
                {
                    forward.append({ segment.b, segment.a });
                    forwardKey = keyOf(segment.a);
                }
            }
            QVector<ChainSegment> backward;
            auto backwardKey = keyOf(segments[std::size_t(start)].a);
            while (const auto next = unusedAt(backwardKey))
            {
                const int index = next->first;
                const int end = next->second;
                used[std::size_t(index)] = true;
                const ChainSegment& segment = segments[std::size_t(index)];
                if (end == 1)
                {
                    backward.prepend({ segment.a, segment.b });
                    backwardKey = keyOf(segment.a);
                }
                else
                {
                    backward.prepend({ segment.b, segment.a });
                    backwardKey = keyOf(segment.b);
                }
            }
            backward += forward;
            chains.append({ line.level, backward });
        }
    }
    return chains;
}

QPen QCPContourOverlay::penForLevel(double level) const
{
    for (const QCPContourStyle& style : mStyles)
    {
        if (style.level == level && style.pen)
            return *style.pen;
    }
    return mPen;
}

QString QCPContourOverlay::labelForLevel(double level) const
{
    for (const QCPContourStyle& style : mStyles)
    {
        if (style.level == level && !style.label.isEmpty())
            return style.label;
    }
    const char format = mLabelFormat.format == 'e' || mLabelFormat.format == 'E'
            || mLabelFormat.format == 'f' || mLabelFormat.format == 'g'
            || mLabelFormat.format == 'G'
        ? mLabelFormat.format
        : 'g';
    return QString::number(level, format, qBound(0, mLabelFormat.precision, 99));
}

void QCPContourOverlay::clear()
{
    mDrawn = nullptr;
    mLastLevels.clear();
    mLastLabels.clear();
}

QVector<QCPContourOverlay::PlacedLabel> QCPContourOverlay::placeLabels(
    const QCPColorMapData* grid, const Lines& lines, const QCPAxis* keyAxis,
    const QCPAxis* valueAxis)
{
    QVector<PlacedLabel> placed;
    if (!keyAxis || !valueAxis || !keyAxis->axisRectRaw())
        return placed;
    const bool keyIsVertical = keyAxis->orientation() == Qt::Vertical;
    const QRectF imageRect = gridRect(grid, keyAxis, valueAxis);
    const QRectF visible = imageRect.normalized().intersected(keyAxis->axisRectRaw()->rect());
    if (visible.isEmpty())
        return placed;

    for (const Chain& chain : lines.chains)
    {
        const QPen pen = penForLevel(chain.level);
        QCPTextStyle style;
        style.font = QFont();
        style.color = pen.color();
        style.alignment = Qt::AlignCenter;
        style.textFlags = Qt::AlignCenter;
        const QString text = labelForLevel(chain.level);
        const QSize glyphSize = qcpMeasureText(style, text);
        std::vector<LabelSpot> spots;
        for (const Strand& strand : visibleStrands(chain.segments, imageRect, keyIsVertical, visible))
            appendSpots(spots, strand, glyphSize);
        std::ranges::stable_sort(spots, {}, &LabelSpot::rank);
        const auto spot = std::ranges::find_if(
            spots, [&](const LabelSpot& at)
            { return visible.contains(at.box) && labelFits(at.box.center(), chain.level); });
        if (spot == spots.end())
            continue;
        placed.append(PlacedLabel { chain.level, spot->box.center(), text, glyphSize, spot->angle, pen });
        mLastLabels.append({ chain.level, spot->box.center() });
    }
    return placed;
}

void QCPContourOverlay::update(const QCPColorMapData* grid, QCPDrawContext& context,
                               const QCPScale& dataScale, const QCPAxis* keyAxis,
                               const QCPAxis* valueAxis)
{
    if (!active() || !drawable(grid) || !keyAxis || !valueAxis)
    {
        clear();
        return;
    }
    const bool exportMode = context.exporting();
    const int fullDim = std::max(grid->keySize(), grid->valueSize());
    Key key { mGeneration, resolveLevels(grid, dataScale), std::min(kScreenMaxDim, fullDim) };
    mDrawn = &linesFor(grid, key, false);
    if (exportMode)
    {
        key.maxDim = fullDim;
        mDrawn = &linesFor(grid, key, true);
    }
    mLastLevels = key.levels;
    mLastLabels.clear();
    QVector<PlacedLabel> placed;
    if (mLabelsEnabled && keyAxis->axisRectRaw() && !mDrawn->lines.isEmpty())
    {
        context.noteTransformDependency(); // also without a label: there may be room after a zoom
        placed = placeLabels(grid, *mDrawn, keyAxis, valueAxis);
    }
    recordLines(context, grid, *mDrawn, keyAxis->scale(), valueAxis->scale(), placed);
    recordLabels(context, placed);
}

void QCPContourOverlay::recordLines(QCPDrawContext& context, const QCPColorMapData* grid,
                                    const Lines& lines, const QCPScale& keyScale,
                                    const QCPScale& valueScale,
                                    const QVector<PlacedLabel>& labels) const
{
    struct Cut
    {
        QPointF position;
        QPointF direction;
        QPointF normal;
        double halfWidth = 0;
        double halfHeight = 0;
    };
    std::map<double, std::vector<Cut>> cuts;
    for (const PlacedLabel& label : labels)
    {
        const double radians = label.angle * M_PI / 180.0;
        const QPointF direction(std::cos(radians), std::sin(radians));
        cuts[label.level].push_back({ label.position, direction, QPointF(-direction.y(), direction.x()),
                                     label.glyphSize.width() * 0.5 + 3.0,
                                     label.glyphSize.height() * 0.5 + 2.0 });
    }
    const QCPTransform pixelFrame = labels.isEmpty() ? QCPTransform() : context.transform();
    for (const QCPContourExtractor::ContourLine& line : lines.lines)
    {
        auto points = std::make_shared<std::vector<QPointF>>();
        points->reserve(size_t(line.segments.size()) * 3);
        const QPen pen = penForLevel(line.level);
        const auto foundCuts = cuts.find(line.level);
        const bool hasLevelLabels = foundCuts != cuts.end();
        const std::vector<Cut> noCuts;
        const std::vector<Cut>& levelCuts = hasLevelLabels ? foundCuts->second : noCuts;
        for (const QLineF& segment : line.segments)
        {
            if (segment.x1() == segment.x2() && segment.y1() == segment.y2())
                continue;
            const QPointF dataA = dataPoint(grid, segment, false, keyScale, valueScale);
            const QPointF dataB = dataPoint(grid, segment, true, keyScale, valueScale);
            if (!hasLevelLabels)
            {
                if (!points->empty())
                    points->emplace_back(qQNaN(), qQNaN());
                points->push_back(dataA);
                points->push_back(dataB);
                continue;
            }
            struct Piece
            {
                QPointF a, b;
            };
            const auto toPixel = [&](const QPointF& point)
            {
                const QCP::Pixels pixel = pixelFrame.map(QCP::Data { point.x(), point.y() });
                return QPointF(pixel.x, pixel.y);
            };
            QVector<Piece> pieces { { toPixel(dataA), toPixel(dataB) } };
            bool cut = false;
            for (const Cut& label : levelCuts)
            {
                QVector<Piece> remaining;
                for (const Piece& piece : pieces)
                {
                    const auto local = [&](const QPointF& point)
                    {
                        const QPointF offset = point - label.position;
                        return QPointF(QPointF::dotProduct(offset, label.direction),
                                       QPointF::dotProduct(offset, label.normal));
                    };
                    const QPointF localA = local(piece.a);
                    const QPointF localB = local(piece.b);
                    double tMin = 0.0, tMax = 1.0;
                    bool intersects = true;
                    const auto clipAxis = [&](double start, double delta, double limit)
                    {
                        if (std::abs(delta) < 1e-12)
                        {
                            if (start < -limit || start > limit)
                                intersects = false;
                            return;
                        }
                        double first = (-limit - start) / delta;
                        double second = (limit - start) / delta;
                        if (first > second)
                            std::swap(first, second);
                        tMin = std::max(tMin, first);
                        tMax = std::min(tMax, second);
                        if (tMin >= tMax)
                            intersects = false;
                    };
                    clipAxis(localA.x(), localB.x() - localA.x(), label.halfWidth);
                    if (intersects)
                        clipAxis(localA.y(), localB.y() - localA.y(), label.halfHeight);
                    if (!intersects)
                    {
                        remaining.append(piece);
                        continue;
                    }
                    // A piece wholly under the label leaves nothing.
                    cut = true;
                    const QPointF delta = piece.b - piece.a;
                    if (tMin > 1e-9)
                        remaining.append({ piece.a, piece.a + delta * tMin });
                    if (tMax < 1.0 - 1e-9)
                        remaining.append({ piece.a + delta * tMax, piece.b });
                }
                pieces = remaining;
            }
            if (!cut)
            {
                if (!points->empty())
                    points->emplace_back(qQNaN(), qQNaN());
                points->push_back(dataA);
                points->push_back(dataB);
                continue;
            }
            for (const Piece& piece : pieces)
            {
                const QCP::Data first = pixelFrame.inverse(piece.a);
                const QCP::Data second = pixelFrame.inverse(piece.b);
                if (!std::isfinite(first.x) || !std::isfinite(first.y) || !std::isfinite(second.x)
                    || !std::isfinite(second.y))
                    continue;
                if (!points->empty())
                    points->emplace_back(qQNaN(), qQNaN());
                points->push_back(QPointF(first.x, first.y));
                points->push_back(QPointF(second.x, second.y));
            }
        }
        if (!points->empty())
            context.polyline(points, pen);
    }
}

void QCPContourOverlay::recordLabels(QCPDrawContext& context,
                                     const QVector<PlacedLabel>& labels) const
{
    for (const PlacedLabel& label : labels)
    {
        QCPTextStyle style;
        style.font = QFont();
        style.color = label.pen.color();
        style.alignment = Qt::AlignCenter;
        style.textFlags = Qt::AlignCenter;
        style.rotation = QCP::Degrees { label.angle };
        context.text(QCP::Pixels { label.position.x(), label.position.y() }, label.text, style,
                     label.glyphSize);
    }
}

bool QCPContourOverlay::labelFits(const QPointF& at, double level) const
{
    return std::none_of(mLastLabels.cbegin(), mLastLabels.cend(),
                        [&](const Label& placed)
                        {
                            const double d = QLineF(placed.position, at).length();
                            return d < kLabelClearance
                                || (placed.level == level && d < kLabelSpacing);
                        });
}
