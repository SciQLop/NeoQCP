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
#include <painting/draw-commands.h>
#include <painting/draw-context.h>
#include <datasource/colormap-data.h>
#include <utility>
#include <vector>

void QCPContourOverlay::setLevels(const QVector<double>& levels)
{
    mLevels = levels;
    mAutoCount = 0;
    invalidate();
}

void QCPContourOverlay::setAutoLevels(int count)
{
    mAutoCount = qMax(0, count);
    mLevels.clear();
    invalidate();
}

void QCPContourOverlay::setPen(const QPen& pen)
{
    mPen = pen;
    invalidate();
}

void QCPContourOverlay::setStyles(const QVector<QCPContourStyle>& styles)
{
    mStyles = styles;
    invalidate();
}

void QCPContourOverlay::setLabelFormat(const QCPContourLabelFormat& format)
{
    if (mLabelFormat.format == format.format && mLabelFormat.precision == format.precision)
        return;
    mLabelFormat = format;
    invalidate();
}

namespace
{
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
    const double key = keyScale.isLog() && keys.lower > 0 && keys.upper > 0
        ? keys.lower * std::pow(keys.upper / keys.lower, u)
        : (keyScale.isSymlog()
               ? keyScale.fromScale(keyScale.toScale(keys.lower)
                                    + u * (keyScale.toScale(keys.upper)
                                           - keyScale.toScale(keys.lower)))
               : keys.lower + u * keys.size());
    const double value = valueScale.isLog() && values.lower > 0 && values.upper > 0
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

QLineF pixelToUv(const QRectF& imageRect, bool keyIsVertical, const QPointF& a, const QPointF& b)
{
    const auto uv = [&](const QPointF& point)
    {
        return keyIsVertical
            ? QPointF((point.y() - imageRect.top()) / imageRect.height(),
                      (point.x() - imageRect.left()) / imageRect.width())
            : QPointF((point.x() - imageRect.left()) / imageRect.width(),
                      (point.y() - imageRect.top()) / imageRect.height());
    };
    const QPointF ua = uv(a), ub = uv(b);
    return QLineF(ua, ub);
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
    if (dataScale.isLog() && bounds.lower > 0 && bounds.upper > 0)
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
    return slot;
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

namespace
{
struct ChainSegment
{
    QPointF a;
    QPointF b;
};

struct PlacedBox
{
    QPointF a, b;
};
} // namespace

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

    for (const QCPContourExtractor::ContourLine& line : lines.lines)
    {
        const QPen pen = penForLevel(line.level);
        QCPTextStyle style;
        style.font = QFont();
        style.color = pen.color();
        style.alignment = Qt::AlignCenter;
        style.textFlags = Qt::AlignCenter;
        const QString text = labelForLevel(line.level);
        const QSize glyphSize = qcpMeasureText(style, text);
        struct Segment
        {
            QLineF uv;
            QPointF a, b;
            bool used = false;
        };
        std::vector<Segment> segments;
        segments.reserve(static_cast<std::size_t>(line.segments.size()));
        for (const QLineF& segment : line.segments)
        {
            const QPointF a = gridToPixel(imageRect, keyIsVertical, segment.x1(), segment.y1());
            const QPointF b = gridToPixel(imageRect, keyIsVertical, segment.x2(), segment.y2());
            if (QLineF(a, b).length() <= 1e-9)
                continue;
            segments.push_back({ segment, a, b, false });
        }
        if (segments.empty())
            continue;
        const auto keyOf = [](double u, double v)
        {
            return std::pair<qint64, qint64> { qRound64(u * 1e8), qRound64(v * 1e8) };
        };
        std::map<std::pair<qint64, qint64>, std::vector<std::pair<int, int>>> incidence;
        for (int i = 0; i < int(segments.size()); ++i)
        {
            incidence[keyOf(segments[std::size_t(i)].uv.x1(), segments[std::size_t(i)].uv.y1())]
                .push_back({ i, 0 });
            incidence[keyOf(segments[std::size_t(i)].uv.x2(), segments[std::size_t(i)].uv.y2())]
                .push_back({ i, 1 });
        }
        const auto unusedAt = [&](const std::pair<qint64, qint64>& key)
            -> std::optional<std::pair<int, int>>
        {
            const auto found = incidence.find(key);
            if (found == incidence.end())
                return std::nullopt;
            for (const auto& entry : found->second)
                if (!segments[std::size_t(entry.first)].used)
                    return entry;
            return std::nullopt;
        };
        for (int start = 0; start < int(segments.size()); ++start)
        {
            if (segments[std::size_t(start)].used)
                continue;
            segments[std::size_t(start)].used = true;
            QVector<ChainSegment> chain;
            chain.append({ segments[std::size_t(start)].a, segments[std::size_t(start)].b });
            auto forwardKey = keyOf(segments[std::size_t(start)].uv.x2(),
                                    segments[std::size_t(start)].uv.y2());
            while (const auto next = unusedAt(forwardKey))
            {
                const int index = next->first;
                const int end = next->second;
                segments[std::size_t(index)].used = true;
                const Segment& segment = segments[std::size_t(index)];
                if (end == 0)
                {
                    chain.append({ segment.a, segment.b });
                    forwardKey = keyOf(segment.uv.x2(), segment.uv.y2());
                }
                else
                {
                    chain.append({ segment.b, segment.a });
                    forwardKey = keyOf(segment.uv.x1(), segment.uv.y1());
                }
            }
            QVector<ChainSegment> backward;
            auto backwardKey = keyOf(segments[std::size_t(start)].uv.x1(),
                                     segments[std::size_t(start)].uv.y1());
            while (const auto next = unusedAt(backwardKey))
            {
                const int index = next->first;
                const int end = next->second;
                segments[std::size_t(index)].used = true;
                const Segment& segment = segments[std::size_t(index)];
                if (end == 1)
                {
                    backward.prepend({ segment.a, segment.b });
                    backwardKey = keyOf(segment.uv.x1(), segment.uv.y1());
                }
                else
                {
                    backward.prepend({ segment.b, segment.a });
                    backwardKey = keyOf(segment.uv.x2(), segment.uv.y2());
                }
            }
            QVector<ChainSegment> full = backward;
            full += chain;
            double chainLength = 0.0;
            for (const ChainSegment& segment : full)
                chainLength += QLineF(segment.a, segment.b).length();
            if (chainLength < double(glyphSize.width()) + 8.0)
                continue;
            struct Run
            {
                int begin = 0;
                int end = 0;
                double length = 0;
                QPointF direction;
            };
            QVector<Run> runs;
            int index = 0;
            const double cosTolerance = std::cos(5.0 * M_PI / 180.0);
            while (index < full.size())
            {
                const QPointF startPoint = full[index].a;
                QPointF endPoint = full[index].b;
                const double firstLength = QLineF(startPoint, endPoint).length();
                if (firstLength <= 1e-9)
                {
                    ++index;
                    continue;
                }
                const QPointF direction = (endPoint - startPoint) / firstLength;
                int next = index + 1;
                double length = firstLength;
                while (next < full.size())
                {
                    const QPointF nextStart = full[next].a;
                    const QPointF nextEnd = full[next].b;
                    const double nextLength = QLineF(nextStart, nextEnd).length();
                    if (nextLength <= 1e-9)
                    {
                        ++next;
                        continue;
                    }
                    const QPointF nextDirection = (nextEnd - nextStart) / nextLength;
                    if (QPointF::dotProduct(direction, nextDirection) < cosTolerance)
                        break;
                    length += nextLength;
                    endPoint = nextEnd;
                    ++next;
                }
                const QPointF overall = endPoint - startPoint;
                const double overallLength = QLineF(startPoint, endPoint).length();
                if (overallLength > 1e-9)
                    runs.append({ index, next, length, overall / overallLength });
                index = next;
            }
            if (runs.isEmpty())
                continue;
            const Run& longest = *std::max_element(
                runs.begin(), runs.end(),
                [](const Run& a, const Run& b) { return a.length < b.length; });
            double remaining = longest.length * 0.5;
            QPointF anchor;
            bool hasAnchor = false;
            for (int i = longest.begin; i < longest.end; ++i)
            {
                const double length = QLineF(full[i].a, full[i].b).length();
                if (length <= 1e-9)
                    continue;
                if (remaining <= length)
                {
                    anchor = full[i].a + (full[i].b - full[i].a) * (remaining / length);
                    hasAnchor = true;
                    break;
                }
                remaining -= length;
            }
            if (!hasAnchor || !visible.contains(anchor) || !labelFits(anchor, line.level))
                continue;
            double angle = qRadiansToDegrees(std::atan2(longest.direction.y(),
                                                        longest.direction.x()));
            if (angle > 90.0)
                angle -= 180.0;
            else if (angle <= -90.0)
                angle += 180.0;
            placed.append(PlacedLabel { line.level, anchor, text, glyphSize, angle, pen });
            mLastLabels.append({ line.level, anchor });
        }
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
        placed = placeLabels(grid, *mDrawn, keyAxis, valueAxis);
    if (!placed.isEmpty())
        context.noteTransformDependency();
    recordLines(context, grid, *mDrawn, keyAxis->scale(), valueAxis->scale(), placed);
    recordLabels(context, placed);
}

void QCPContourOverlay::recordLines(QCPDrawContext& context, const QCPColorMapData* grid,
                                    const Lines& lines, const QCPScale& keyScale,
                                    const QCPScale& valueScale,
                                    const QVector<PlacedLabel>& labels) const
{
    const QCPTransform pixelFrame = labels.isEmpty() ? QCPTransform() : context.transform();
    for (const QCPContourExtractor::ContourLine& line : lines.lines)
    {
        auto points = std::make_shared<std::vector<QPointF>>();
        points->reserve(size_t(line.segments.size()) * 3);
        const QPen pen = penForLevel(line.level);
        for (const QLineF& segment : line.segments)
        {
            if (segment.x1() == segment.x2() && segment.y1() == segment.y2())
                continue;
            const QPointF dataA = dataPoint(grid, segment, false, keyScale, valueScale);
            const QPointF dataB = dataPoint(grid, segment, true, keyScale, valueScale);
            const bool hasLevelLabels = std::any_of(
                labels.begin(), labels.end(),
                [&](const PlacedLabel& label) { return label.level == line.level; });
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
            for (const PlacedLabel& label : labels)
            {
                if (label.level != line.level)
                    continue;
                QVector<Piece> remaining;
                for (const Piece& piece : pieces)
                {
                    const double radians = label.angle * M_PI / 180.0;
                    const QPointF direction(std::cos(radians), std::sin(radians));
                    const QPointF normal(-direction.y(), direction.x());
                    const double halfWidth = label.glyphSize.width() * 0.5 + 3.0;
                    const double halfHeight = label.glyphSize.height() * 0.5 + 2.0;
                    const auto local = [&](const QPointF& point)
                    {
                        const QPointF offset = point - label.position;
                        return QPointF(QPointF::dotProduct(offset, direction),
                                       QPointF::dotProduct(offset, normal));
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
                    clipAxis(localA.x(), localB.x() - localA.x(), halfWidth);
                    if (intersects)
                        clipAxis(localA.y(), localB.y() - localA.y(), halfHeight);
                    if (!intersects)
                    {
                        remaining.append(piece);
                        continue;
                    }
                    const QPointF delta = piece.b - piece.a;
                    if (tMin > 1e-9)
                        remaining.append({ piece.a, piece.a + delta * tMin });
                    if (tMax < 1.0 - 1e-9)
                        remaining.append({ piece.a + delta * tMax, piece.b });
                }
                pieces = remaining;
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
        style.rotationDegrees = label.angle;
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
