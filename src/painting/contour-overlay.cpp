#include "contour-overlay.h"
#include <Profiling.hpp>
#include <QLineF>
#include <QtMath>
#include <algorithm>
#include <axis/axis.h>
#include <cmath>
#include <core.h>
#include <layoutelements/layoutelement-axisrect.h>
#include <memory>
#include <mutex>
#include <optional>
#include <painting/draw-commands.h>
#include <painting/draw-context.h>
#include <datasource/datasource-2d.h>
#include <misuse.h>
#include <span>
#include <utility>
#include <vector>

bool QCPContourOverlay::setLevels(const QVector<double>& levels)
{
    // Always applied: it also turns automatic levels off, which the levels alone do not show.
    const bool changed = mLevels != levels;
    mLevels = levels;
    mAutoCount = 0;
    retrace();
    return changed;
}

bool QCPContourOverlay::setAutoLevels(int count)
{
    // Automatic levels drop the explicit ones.
    const bool changed = !mLevels.isEmpty();
    mAutoCount = qMax(0, count);
    mLevels.clear();
    retrace();
    return changed;
}

bool QCPContourOverlay::setPen(const QPen& pen)
{
    if (pen == mPen)
        return false;
    mPen = pen;
    mPlaced.reset();
    return true;
}

bool QCPContourOverlay::setStyles(const QVector<QCPContourStyle>& styles)
{
    for (const QCPContourStyle& style : styles)
        QCP_CHECK_OR_RETURN(std::isfinite(style.level), "contour styles need finite levels", false);
    if (styles == mStyles)
        return false;
    mStyles = styles;
    mPlaced.reset();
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
    mPlaced.reset();
    return true;
}

namespace
{
//! Whether a log scale spaces \a range by decades: on either side of zero.
bool sameSign(const QCPRange& range)
{
    return range.lower > 0 || range.upper < 0;
}

} // namespace

bool QCPContourOverlay::setFill(QCP::ContourFill fill)
{
    const bool changed = std::exchange(mFill, fill) != fill;
    retrace();
    return changed;
}

QVector<double> QCPContourOverlay::automaticLevels(const QCPRange& bounds, int count, const QCPScale& dataScale,
                                                   QCP::ContourFill fill)
{
    using enum QCP::ContourFill;
    const bool isLinear = dataScale.isLinear() || (dataScale.isLog() && !sameSign(bounds));
    if (isLinear && fill != None)
    {
        // The outer two enclose the values, which an area that goes on beyond does not need.
        QVector<double> levels = QCPContourExtractor::roundLevels(bounds.lower, bounds.upper, count);
        if ((fill == AndBelow || fill == Everywhere) && !levels.isEmpty() && levels.first() <= bounds.lower)
            levels.removeFirst();
        if ((fill == AndAbove || fill == Everywhere) && !levels.isEmpty() && levels.last() >= bounds.upper)
            levels.removeLast();
        return levels;
    }
    const double sign = !isLinear && dataScale.isLog() && bounds.upper < 0 ? -1.0 : 1.0;
    const auto position = [&](double value) { return isLinear ? value : dataScale.toScale(value); };
    const double from = position(bounds.lower);
    const double step = (position(bounds.upper) - from) / (count + 1);
    const int outer = fill == BetweenLevels ? 0 : 1;
    QVector<double> levels;
    for (int i = outer; i <= count + 1 - outer; ++i)
        levels << (isLinear ? from + i * step : sign * dataScale.fromScale(from + i * step));
    return levels;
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
    const QPointF way = b - a; // not std::hypot: pixels do not overflow, and it takes much longer
    return std::sqrt(QPointF::dotProduct(way, way));
}

//! The parts of a line that lie in \a visible, with a point every few pixels.
std::vector<Strand> visibleStrands(std::span<const QPointF> line, const QRectF& visible)
{
    std::vector<Strand> strands;
    for (std::size_t i = 1; i < line.size(); ++i)
    {
        QPointF a = line[i - 1], b = line[i];
        if (!clipToRect(a, b, visible))
            continue;
        if (strands.empty() || pixelsBetween(strands.back().back(), a) > 1e-3)
            strands.push_back({ a });
        const int steps = std::max(1, qCeil(pixelsBetween(a, b) / kSpotStep));
        for (int k = 1; k <= steps; ++k)
            strands.back().push_back(a + (b - a) * k / steps);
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

QRectF boxOf(std::span<const QPointF> points)
{
    double left = qInf(), right = -qInf(), top = qInf(), bottom = -qInf();
    for (const QPointF& point : points)
    {
        left = std::min(left, point.x());
        right = std::max(right, point.x());
        top = std::min(top, point.y());
        bottom = std::max(bottom, point.y());
    }
    return QRectF(QPointF(left, top), QPointF(right, bottom));
}

//! The best place on \a line of a label that \a fits beside the others.
std::optional<LabelSpot> spotFor(std::span<const QPointF> line, const QRectF& box, const QSizeF& size,
                                 const QRectF& visible, const auto& fits)
{
    // A label lies along its line: one that spans less than the text has no room for it.
    const double width = std::min(box.right(), visible.right()) - std::max(box.left(), visible.left());
    const double height = std::min(box.bottom(), visible.bottom()) - std::max(box.top(), visible.top());
    if (width < 0 || height < 0 || std::hypot(width, height) < size.width())
        return std::nullopt;
    std::vector<LabelSpot> spots;
    for (const Strand& strand : visibleStrands(line, visible))
        appendSpots(spots, strand, size);
    std::ranges::stable_sort(spots, {}, &LabelSpot::rank);
    const auto spot = std::ranges::find_if(
        spots, [&](const LabelSpot& at) { return visible.contains(at.box) && fits(at.box.center()); });
    return spot != spots.end() ? std::optional(*spot) : std::nullopt;
}

//! The pieces of \a points, which NaN points part: where each starts and ends.
std::vector<std::pair<std::size_t, std::size_t>> piecesOf(std::span<const QPointF> points)
{
    std::vector<std::pair<std::size_t, std::size_t>> pieces;
    for (std::size_t begin = 0; begin < points.size();)
    {
        std::size_t end = begin;
        while (end < points.size() && !std::isnan(points[end].x()))
            ++end;
        pieces.emplace_back(begin, end);
        begin = end + 1;
    }
    return pieces;
}

//! The turned box a label takes out of its line, a little larger than its text.
struct Cut
{
    QPointF centre;
    QPointF direction;
    double halfWidth = 0;
    double halfHeight = 0;

    Cut(const LabelSpot& spot, const QSizeF& text)
        : centre(spot.box.center())
        , direction(std::cos(qDegreesToRadians(spot.angle)), std::sin(qDegreesToRadians(spot.angle)))
        , halfWidth(text.width() / 2 + 3.0)
        , halfHeight(text.height() / 2 + 2.0)
    {
    }

    //! In the label's own frame, where the box is upright and centred on zero.
    [[nodiscard]] QPointF local(const QPointF& point) const
    {
        const QPointF offset = point - centre;
        return { QPointF::dotProduct(offset, direction),
                 QPointF::dotProduct(offset, QPointF(-direction.y(), direction.x())) };
    }

    [[nodiscard]] bool mayTouch(const QRectF& box) const
    {
        const double reach = std::hypot(halfWidth, halfHeight);
        return box.left() <= centre.x() + reach && box.right() >= centre.x() - reach
            && box.top() <= centre.y() + reach && box.bottom() >= centre.y() - reach;
    }

    //! Which part of the way from \a a to \a b is under the label; 1 to 0 for none.
    [[nodiscard]] std::pair<double, double> hidden(const QPointF& a, const QPointF& b) const
    {
        const QPointF from = local(a), way = local(b) - from;
        double begin = 0, end = 1;
        const auto clip = [&](double start, double delta, double limit)
        {
            if (std::abs(delta) < 1e-12)
            {
                if (std::abs(start) > limit)
                    end = -1;
                return;
            }
            const auto [first, second] = std::minmax({ (-limit - start) / delta, (limit - start) / delta });
            begin = std::max(begin, first);
            end = std::min(end, second);
        };
        clip(from.x(), way.x(), halfWidth);
        clip(from.y(), way.y(), halfHeight);
        return begin < end ? std::pair(begin, end) : std::pair(1.0, 0.0);
    }
};

//! Writes a line without what its labels hide. A point that stays is the data's own, and only the
//! new ends are turned back from pixels.
class CutLine
{
public:
    CutLine(std::vector<QPointF>& out, const std::vector<Cut>& cuts, const QCPTransform& frame)
        : mOut(out), mCuts(cuts), mFrame(frame)
    {
    }

    void append(std::span<const QPointF> data, std::span<const QPointF> pixels)
    {
        const QRectF box = boxOf(pixels);
        mNear.clear();
        std::ranges::copy_if(mCuts, std::back_inserter(mNear), [&](const Cut& cut) { return cut.mayTouch(box); });
        partFromLast();
        if (mNear.empty())
        {
            mOut.insert(mOut.end(), data.begin(), data.end());
            return;
        }
        mIsJoined = false;
        for (std::size_t i = 1; i < data.size(); ++i)
            appendSegment(data[i - 1], data[i], pixels[i - 1], pixels[i]);
    }

private:
    void appendSegment(const QPointF& dataA, const QPointF& dataB, const QPointF& a, const QPointF& b)
    {
        mHidden.clear();
        for (const Cut& cut : mNear)
            if (const auto part = cut.hidden(a, b); part.first < part.second)
                mHidden.push_back(part);
        std::ranges::sort(mHidden);
        const auto pointAt = [&](double t)
        {
            if (t <= 0 || t >= 1)
                return t <= 0 ? dataA : dataB;
            const QCP::Data at = mFrame.inverse(a + (b - a) * t);
            return QPointF(at.x, at.y);
        };
        const auto show = [&](double from, double to)
        {
            if (to - from < 1e-9)
                return;
            if (!mIsJoined)
            {
                partFromLast();
                mOut.push_back(pointAt(from));
            }
            mOut.push_back(pointAt(to));
            mIsJoined = true;
        };
        double from = 0;
        for (const auto& [begin, end] : mHidden)
        {
            show(from, begin);
            mIsJoined = false;
            from = std::max(from, end);
        }
        show(from, 1);
    }

    void partFromLast()
    {
        if (!mOut.empty() && !std::isnan(mOut.back().x()))
            mOut.emplace_back(qQNaN(), qQNaN());
    }

    std::vector<QPointF>& mOut;
    const std::vector<Cut>& mCuts;
    const QCPTransform& mFrame;
    std::vector<Cut> mNear;
    std::vector<std::pair<double, double>> mHidden;
    bool mIsJoined = false; //!< the last point written is where the next segment starts
};
} // namespace

// -- Tracing --

struct QCPContourOverlay::Bounds
{
    std::once_flag once; // an export may ask while a job does
    QCPRange range;
    bool found = false;

    void find(const QCPContourSource& source)
    {
        std::call_once(once, [&] { range = source.valueRange(found); });
    }
};

namespace
{
class GridContours final : public QCPContourSource
{
public:
    explicit GridContours(std::shared_ptr<const QCPDataSource2D> grid) : mGrid(std::move(grid)) { }

    QCPRange valueRange(bool& found) const override { return mGrid->zRange(found); }
    QCPContourExtractor::View viewFor(const ViewportParams& viewport) const override
    {
        return QCPContourExtractor::viewFor(*mGrid, viewport);
    }
    QCPContourExtractor::Traced trace(const QVector<double>& levels, const QVector<double>& edges,
                                      const QCPContourExtractor::View& view,
                                      const QCPContourExtractor::Options& options) const override
    {
        return QCPContourExtractor::trace(*mGrid, levels, edges, view, options);
    }

private:
    std::shared_ptr<const QCPDataSource2D> mGrid;
};
} // namespace

void QCPContourOverlay::setSource(const std::shared_ptr<const QCPDataSource2D>& grid)
{
    setSource(grid ? std::make_shared<const GridContours>(grid) : std::shared_ptr<const QCPContourSource>());
}

void QCPContourOverlay::setSource(std::shared_ptr<const QCPContourSource> source)
{
    mSource = std::move(source);
    mBounds = std::make_shared<Bounds>();
    mIsNewSource = true; // the same source may hold other values now, and none clears the lines
}

void QCPContourOverlay::setOptions(const QCPContourExtractor::Options& options)
{
    mOptions = options;
}

std::optional<QCPContourOverlay::Wanted> QCPContourOverlay::wanted() const
{
    if (!active() || !mSource || !mKeyAxis || !mValueAxis || !mKeyAxis->axisRectRaw())
        return std::nullopt;
    const auto viewport = ViewportParams::fromAxes(mKeyAxis, mValueAxis);
    return Wanted { mSource, mLevels, mAutoCount, mOptions,
                    mSource->viewFor(viewport), mFill };
}

namespace
{
// An area holds its upper level and not its lower one. So data that start at the lowest level would be
// left out there: that area then reaches down, as matplotlib's does.
QVector<double> edgesOf(QVector<double> levels, QCP::ContourFill fill, const QCPRange& values)
{
    using enum QCP::ContourFill;
    if (fill == None || levels.isEmpty())
        return {};
    constexpr double infinity = std::numeric_limits<double>::infinity();
    if (fill == AndBelow || fill == Everywhere)
        levels.prepend(-infinity);
    else if (levels.first() == values.lower)
        levels.first() = std::nextafter(levels.first(), -infinity);
    if (fill == AndAbove || fill == Everywhere)
        levels.append(infinity);
    return levels;
}
} // namespace

// Values that are all the same cross no level, but lie in an area.
QVector<double> QCPContourOverlay::levelsOf(const QVector<double>& levels, int autoCount, const QCPScale& dataScale,
                                            QCP::ContourFill fill, const Bounds& bounds)
{
    const auto& [lower, upper] = bounds.range;
    const bool isFlat = lower >= upper;
    if (!bounds.found || !std::isfinite(lower) || !std::isfinite(upper)
        || (isFlat && (fill == QCP::ContourFill::None || levels.isEmpty())))
        return {};
    if (levels.isEmpty())
        return automaticLevels(bounds.range, autoCount, dataScale, fill);
    QVector<double> finite;
    std::ranges::copy_if(levels, std::back_inserter(finite), [](double level) { return std::isfinite(level); });
    std::ranges::sort(finite);
    finite.erase(std::unique(finite.begin(), finite.end()), finite.end());
    return finite;
}

QCPColorBands QCPContourOverlay::bands() const
{
    if (!fills() || !mSource || !mBounds)
        return {};
    mBounds->find(*mSource);
    using enum QCP::ContourFill;
    return { levelsOf(mLevels, mAutoCount, mOptions.dataScale, mFill, *mBounds),
             mFill == AndBelow || mFill == Everywhere, mFill == AndAbove || mFill == Everywhere };
}

std::shared_ptr<QCPContourTrace> QCPContourOverlay::trace(const QCPContourSource& source,
                                                          const Wanted& wanted, Bounds& bounds)
{
    bounds.find(source);
    auto result = std::make_shared<QCPContourTrace>();
    result->levels = levelsOf(wanted.levels, wanted.autoCount, wanted.options.dataScale, wanted.fill, bounds);
    if (result->levels.isEmpty())
        return result;
    auto traced = source.trace(result->levels, edgesOf(result->levels, wanted.fill, bounds.range),
                                             wanted.view, wanted.options);
    result->lines = std::move(traced.lines);
    result->areas = std::move(traced.areas);
    return result;
}

void QCPContourOverlay::freeSource()
{
    mPipeline.retire();
    mPipeline.setSource(nullptr);
    mSource.reset();
}

void QCPContourOverlay::retrace()
{
    auto now = wanted();
    if (isTraced(now))
        return;
    mIsNewSource = false;
    mTraced = now;
    const auto source = now ? std::exchange(now->source, nullptr) : nullptr;
    if (now)
        mPipeline.setTransform(TransformKind::ViewportIndependent,
                               [now = *std::move(now), bounds = mBounds](const QCPContourSource& cells,
                                                                         const ViewportParams&, std::any&)
                               { return trace(cells, now, *bounds); });
    mPipeline.setSource(source); // last: a slot of busyChanged may delete the owner
}

void QCPContourOverlay::followAxes(QCPAxis* keyAxis, QCPAxis* valueAxis)
{
    for (const auto& link : std::exchange(mLinks, {}))
        QObject::disconnect(link);
    mKeyAxis = keyAxis;
    mValueAxis = valueAxis;
    for (QCPAxis* axis : { keyAxis, valueAxis })
    {
        if (!axis)
            continue;
        mLinks << QObject::connect(axis, &QCPAxis::rangeChanged, &mPipeline, [this] { retrace(); })
               << QObject::connect(axis, &QCPAxis::scaleChanged, &mPipeline, [this] { retrace(); });
    }
    // A resize changes how many cells a pixel shows, and no axis tells it. Later, for a layout can be
    // part of a paint.
    if (QCustomPlot* plot = keyAxis ? keyAxis->parentPlot().get() : nullptr)
        mLinks << QObject::connect(plot, &QCustomPlot::afterLayout, &mPipeline, [this]
        {
            if (!isTraced(wanted()))
                QMetaObject::invokeMethod(&mPipeline, [this] { retrace(); }, Qt::QueuedConnection);
        });
    retrace();
}

// -- Drawing --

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

void QCPContourOverlay::draw(QCPDrawContext& context, const std::function<QRgb(double)>& colourOf)
{
    mLastLevels.clear();
    mLastLabels.clear();
    const auto record = [&](const QCPContourTrace& trace)
    {
        drawAreas(context, trace, colourOf);
        drawLines(context, trace);
    };
    if (!context.exporting())
    {
        if (const auto* trace = mPipeline.result())
            record(*trace);
        return;
    }
    const auto now = wanted();
    if (!now)
        return;
    if (isTraced(now) && !mPipeline.isBusy() && mPipeline.result())
        return record(*mPipeline.result());
    std::shared_ptr<QCPContourTrace> made;
    if (qcp::detail::succeeds([&] { made = trace(*mSource, *now, *mBounds); }))
        record(*made);
}

void QCPContourOverlay::drawAreas(QCPDrawContext& context, const QCPContourTrace& trace,
                                  const std::function<QRgb(double)>& colourOf) const
{
    for (const auto& area : trace.areas)
        context.triangles(area.corners, std::make_shared<std::vector<QRgb>>(
                                            area.corners->size() / 3, colourOf(QCPColorBands::middle(area.lower, area.upper, mOptions.dataScale))));
}

int QCPContourOverlay::directionsOfLabels() const
{
    if (!mLabelsEnabled || !mKeyAxis || !mValueAxis)
        return 0;
    return (mKeyAxis->orientation() == Qt::Vertical ? 20 : 10) + 3 * mKeyAxis->pixelOrientation()
        + mValueAxis->pixelOrientation();
}

struct QCPContourOverlay::Placed
{
    struct Text
    {
        double level;
        QCP::Data at;
        QString text;
        QCPTextStyle style;
        QSize size;
    };
    std::vector<std::pair<std::shared_ptr<const std::vector<QPointF>>, QPen>> lines;
    std::vector<Text> texts;
    // What it is good for.
    std::vector<std::shared_ptr<const std::vector<QPointF>>> uncut;
    std::optional<QCPKeyWindow> keys;
    std::optional<QCPKeyWindow> values;
    int directions = 0;
};

void QCPContourOverlay::drawLines(QCPDrawContext& context, const QCPContourTrace& trace)
{
    PROFILE_HERE_N("QCPContourOverlay::drawLines");
    mLastLevels = trace.levels;
    if (mPen.style() == Qt::NoPen && mStyles.isEmpty())
        return;
    if (!mLabelsEnabled || trace.lines.empty() || !mKeyAxis || !mValueAxis || !mKeyAxis->axisRectRaw())
    {
        for (const auto& line : trace.lines)
            context.polyline(line.points, penForLevel(line.level));
        return;
    }
    const auto isStillGood = [&]
    {
        return mPlaced && mPlaced->keys && mPlaced->directions == directionsOfLabels()
            && std::ranges::equal(mPlaced->uncut, trace.lines, {}, {}, &QCPContourExtractor::ContourLine::points)
            && !qcpLeftTheWindow(mKeyAxis, mPlaced->keys) && !qcpLeftTheWindow(mValueAxis, mPlaced->values);
    };
    if (!context.exporting() && isStillGood())
        context.keepWindows(*mPlaced->keys, *mPlaced->values);
    else
        placeLabels(context, trace);
    for (const auto& [points, pen] : mPlaced->lines)
        context.polyline(points, pen);
    const QCPTransform frame(mKeyAxis, mValueAxis);
    const QRectF view = mKeyAxis->axisRectRaw()->rect();
    for (const auto& text : mPlaced->texts)
    {
        context.text(text.at, text.text, text.style, text.size);
        const QCP::Pixels at = frame.map(text.at);
        if (view.contains(QPointF(at.x, at.y)))
            mLastLabels.append({ text.level, QPointF(at.x, at.y) });
    }
}

void QCPContourOverlay::placeLabels(QCPDrawContext& context, const QCPContourTrace& trace)
{
    PROFILE_HERE_N("QCPContourOverlay::placeLabels");
    mPlaced = std::make_shared<Placed>();
    mPlaced->directions = directionsOfLabels();
    for (const auto& line : trace.lines)
        mPlaced->uncut.push_back(line.points);

    const QCPTransform frame(mKeyAxis, mValueAxis);
    const QRectF view = mKeyAxis->axisRectRaw()->rect();
    // The view first: a line that shows has its label where it can be read at once.
    std::vector<QRectF> places { view };
    if (!context.exporting())
    {
        context.spareZooms();
        const QCPRange keys = context.keyWindow().keys;
        const QCPRange values = context.valueWindow();
        mPlaced->keys = context.drawList().keyWindow;
        mPlaced->values = context.drawList().valueWindow;
        const QCP::Pixels a = frame.map(QCP::Data { keys.lower, values.lower });
        const QCP::Pixels b = frame.map(QCP::Data { keys.upper, values.upper });
        const QRectF window = QRectF(QPointF(a.x, a.y), QPointF(b.x, b.y)).normalized();
        for (const int i : { -1, 0, 1 })
            for (const int j : { -1, 0, 1 })
                if (i != 0 || j != 0)
                    places.push_back(view.translated(i * view.width(), j * view.height()).intersected(window));
    }

    std::vector<Label> taken;
    std::vector<QPointF> pixels;
    for (const auto& line : trace.lines)
    {
        const QPen pen = penForLevel(line.level);
        const QString text = labelForLevel(line.level);
        QCPTextStyle style;
        // Hinting fits letters to the pixel grid, which turned letters do not follow. It takes most of
        // the time here, for each angle has letters of its own.
        style.font.setHintingPreference(QFont::PreferNoHinting);
        style.color = pen.color();
        style.alignment = Qt::AlignCenter;
        style.textFlags = Qt::AlignCenter;
        const QSize size = qcpMeasureText(style, text);
        const auto fits = [&](const QPointF& at)
        {
            return std::ranges::none_of(taken, [&](const Label& other)
            {
                const double distance = pixelsBetween(other.position, at);
                return distance < kLabelClearance || (other.level == line.level && distance < kLabelSpacing);
            });
        };

        const std::span<const QPointF> data(*line.points);
        pixels.resize(data.size());
        frame.map(data, pixels);
        const auto pieces = piecesOf(data);
        std::vector<Cut> cuts;
        for (const auto& [begin, end] : pieces)
        {
            const auto piece = std::span<const QPointF>(pixels).subspan(begin, end - begin);
            const QRectF box = boxOf(piece);
            for (const QRectF& place : places)
            {
                const auto spot = spotFor(piece, box, size, place, fits);
                if (!spot)
                    continue;
                const QPointF centre = spot->box.center();
                taken.push_back({ line.level, centre });
                cuts.emplace_back(*spot, size);
                style.rotation = QCP::Degrees { spot->angle };
                mPlaced->texts.push_back({ line.level, frame.inverse(centre), text, style, size });
            }
        }
        if (cuts.empty())
        {
            mPlaced->lines.emplace_back(line.points, pen);
            continue;
        }
        auto points = std::make_shared<std::vector<QPointF>>();
        points->reserve(data.size() + 4 * cuts.size());
        CutLine cutLine(*points, cuts, frame);
        for (const auto& [begin, end] : pieces)
            cutLine.append(data.subspan(begin, end - begin),
                           std::span<const QPointF>(pixels).subspan(begin, end - begin));
        mPlaced->lines.emplace_back(std::move(points), pen);
    }
}
