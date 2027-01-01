#include "contour-overlay.h"
#include "colormap-renderer.h"
#include "colormap-rhi-layer.h"
#include "contour-labels.h"
#include <Profiling.hpp>
#include <QFontMetricsF>
#include <QImage>
#include <QPainterPath>
#include <QtMath>
#include <algorithm>
#include <array>
#include <atomic>
#include <axis/axis.h>
#include <cmath>
#include <core.h>
#include <datasource/abstract-datasource-2d.h>
#include <layoutelements/layoutelement-axisrect.h>
#include <limits>
#include <mutex>
#include <painting/painter.h>

namespace
{
constexpr double kHaloWidth = 3.0;

uint64_t nextId()
{
    static std::atomic<uint64_t> last { 0 };
    return ++last;
}

double toSpace(bool isLog, double value)
{
    if (!isLog)
        return value;
    return value > 0 ? std::log10(value) : std::numeric_limits<double>::quiet_NaN();
}

double fromSpace(bool isLog, double position)
{
    return isLog ? std::pow(10.0, position) : position;
}

// Equal ratios on a log scale: equal steps would bunch every line in the top decade.
QVector<double> automaticLevels(const QCPRange& bounds, int count, bool isLog)
{
    const double from = toSpace(isLog, bounds.lower);
    const double step = (toSpace(isLog, bounds.upper) - from) / (count + 1);
    QVector<double> levels;
    for (int i = 1; i <= count; ++i)
        levels << fromSpace(isLog, from + i * step);
    return levels;
}

//! Of the finite values, or only of those a log scale has a place for.
QCPRange valueBounds(const QCPAbstractDataSource2D& source, bool positiveOnly)
{
    QCPRange range; // the constructor would put these ends in order
    range.lower = qInf();
    range.upper = -qInf();
    for (int i = 0; i < source.xSize(); ++i)
        for (int j = 0; j < source.ySize(); ++j)
        {
            const double value = source.zAt(i, j);
            if (!std::isfinite(value) || (positiveOnly && value <= 0))
                continue;
            range.lower = std::min(range.lower, value);
            range.upper = std::max(range.upper, value);
        }
    return range;
}

QFont labelFont(const QPainter* painter)
{
    QFont font = painter->font();
    // Hinting fits letters to the pixel grid, which turned letters do not follow.
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}

QSizeF labelSize(const QFontMetricsF& metrics, const QString& text)
{
    return { metrics.horizontalAdvance(text), metrics.ascent() + metrics.descent() };
}

//! \a text centred on zero, over a halo in the opposite lightness: it stays readable on its line.
void paintText(QPainter* painter, const QFont& font, const QString& text, double angle, const QColor& color)
{
    const QFontMetricsF metrics(font);
    QPainterPath glyphs;
    glyphs.addText(-metrics.horizontalAdvance(text) / 2, (metrics.ascent() - metrics.descent()) / 2, font, text);
    const QPen halo(color.lightness() > 127 ? QColor(0, 0, 0, 170) : QColor(255, 255, 255, 170), kHaloWidth,
                    Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter->rotate(angle);
    painter->strokePath(glyphs, halo);
    painter->fillPath(glyphs, color);
}
} // namespace

// -- Data to pixels --

class QCPContourOverlay::Projection
{
public:
    Projection(const QCPAxis* keyAxis, const QCPAxis* valueAxis)
        : mKey(keyAxis), mValue(valueAxis), mArea(keyAxis->axisRect()->rect())
    {
    }

    [[nodiscard]] QPointF map(const QPointF& data) const { return { mKey.map(data.x()), mValue.map(data.y()) }; }
    [[nodiscard]] QPointF inverse(const QPointF& pixel) const
    {
        return { mKey.inverse(pixel.x()), mValue.inverse(pixel.y()) };
    }
    [[nodiscard]] QRectF boxOf(const QCPContourExtractor::ContourPiece& piece) const
    {
        return QRectF(map(piece.lowest), map(piece.highest)).normalized();
    }
    [[nodiscard]] const QRectF& area() const { return mArea; }

    //! The view in the space of the axis scales: what the axes show, lower ends first.
    [[nodiscard]] QRectF frame() const
    {
        return { mKey.lower, mValue.lower, mKey.upper - mKey.lower, mValue.upper - mValue.lower };
    }
    [[nodiscard]] QPointF mapSpace(const QPointF& place) const
    {
        return { mKey.origin + place.x() * mKey.unit, mValue.origin + place.y() * mValue.unit };
    }
    [[nodiscard]] QPointF toSpace(const QPointF& data) const
    {
        return { ::toSpace(mKey.isLog, data.x()), ::toSpace(mValue.isLog, data.y()) };
    }
    [[nodiscard]] bool keyLog() const { return mKey.isLog; }
    [[nodiscard]] bool valueLog() const { return mValue.isLog; }
    [[nodiscard]] double keyUnit() const { return mKey.unit; }
    [[nodiscard]] double valueUnit() const { return mValue.unit; }

private:
    struct Side
    {
        bool isLog;
        double lower, upper, unit, origin;

        explicit Side(const QCPAxis* axis)
            : isLog(axis->scaleType() == QCPAxis::stLogarithmic)
            , lower(::toSpace(isLog, axis->range().lower))
            , upper(::toSpace(isLog, axis->range().upper))
            , unit((axis->coordToPixel(axis->range().upper) - axis->coordToPixel(axis->range().lower))
                   / (upper - lower))
            , origin(axis->coordToPixel(axis->range().lower) - lower * unit)
        {
        }
        [[nodiscard]] double map(double value) const { return origin + ::toSpace(isLog, value) * unit; }
        [[nodiscard]] double inverse(double pixel) const { return fromSpace(isLog, (pixel - origin) / unit); }
    };
    Side mKey, mValue;
    QRectF mArea;
};

bool QCPContourOverlay::LabelFrame::fits(const LabelFrame& other) const
{
    const auto close = [](double a, double b) { return std::abs(a - b) <= 1e-6 * std::abs(a); };
    return trace == other.trace && font == other.font && keyLog == other.keyLog && valueLog == other.valueLog
        && close(key, other.key) && close(value, other.value);
}

// -- Tracing --

struct QCPContourOverlay::Bounds
{
    struct Range
    {
        std::once_flag once; // an export may ask while a job does
        QCPRange range;
    };
    std::array<Range, 2> ranges; //!< of every value, and of the positive ones

    const QCPRange& of(const QCPAbstractDataSource2D& source, bool positiveOnly)
    {
        Range& bounds = ranges[positiveOnly];
        std::call_once(bounds.once, [&] { bounds.range = valueBounds(source, positiveOnly); });
        return bounds.range;
    }
};

QCPContourOverlay::QCPContourOverlay(QCPColormapRenderer& renderer, QCPPipelineScheduler* scheduler)
    : mRenderer(renderer), mPipeline(scheduler)
{
}

void QCPContourOverlay::setLevels(const QVector<double>& levels)
{
    mLevels = levels;
    mAutoCount = 0;
}

void QCPContourOverlay::setAutoLevels(int count)
{
    mAutoCount = qMax(0, count);
    mLevels.clear();
}

void QCPContourOverlay::setSource(std::shared_ptr<const QCPAbstractDataSource2D> source)
{
    mSource = std::move(source);
    mSourceId = nextId();
    mBounds = std::make_shared<Bounds>();
}

std::optional<QCPContourOverlay::Wanted> QCPContourOverlay::wanted() const
{
    if (!active() || !mSource)
        return std::nullopt;
    return Wanted { mSourceId, mLevels, mAutoCount, mOptions, mView };
}

std::shared_ptr<QCPContourTrace> QCPContourOverlay::trace(const QCPAbstractDataSource2D& source,
                                                          const Wanted& wanted, Bounds& bounds, uint64_t id)
{
    auto result = std::make_shared<QCPContourTrace>();
    result->id = id;
    const QCPRange& all = bounds.of(source, false);
    if (!(all.lower < all.upper))
        return result;
    if (!wanted.levels.isEmpty())
        std::ranges::copy_if(wanted.levels, std::back_inserter(result->levels),
                             [](double level) { return std::isfinite(level); });
    else if (const QCPRange& range = bounds.of(source, wanted.options.dataLog); range.lower < range.upper)
        result->levels = automaticLevels(range, wanted.autoCount, wanted.options.dataLog);
    result->lines = QCPContourExtractor::extract(source, result->levels, wanted.view, wanted.options);
    return result;
}

void QCPContourOverlay::retrace()
{
    const auto now = wanted();
    if (now == mTraced)
        return;
    mTraced = now;
    if (!now)
    {
        mPipeline.clearTransform();
        mPipeline.setSource(nullptr); // the data may be replaced meanwhile: do not keep it
        mOldestId = nextId();
        return;
    }
    mPipeline.setTransform(TransformKind::ViewportIndependent,
                           [now = *now, bounds = mBounds, id = nextId()](const QCPAbstractDataSource2D& source,
                                                          const ViewportParams&, std::any&)
                           { return trace(source, now, *bounds, id); });
    mPipeline.setSource(mSource); // last: a slot of busyChanged may delete the owner
}

const QCPContourTrace* QCPContourOverlay::traceToDraw(bool exporting)
{
    if (!exporting)
    {
        // A job that was running when the contours were turned off may land after they are on again.
        const QCPContourTrace* latest = mTraced ? mPipeline.result() : nullptr;
        return latest && latest->id > mOldestId ? latest : nullptr;
    }
    const auto now = wanted();
    if (!now)
        return nullptr;
    if (now == mTraced && !mPipeline.isBusy() && mPipeline.result())
        return mPipeline.result();
    if (now != mExported)
    {
        mExportTrace = trace(*mSource, *now, *mBounds, nextId());
        mExported = now;
        ++mTracesWhileDrawing;
    }
    return mExportTrace.get();
}

// -- Drawing --

void QCPContourOverlay::clearGpu()
{
    if (auto* layer = mRenderer.rhiLayer())
    {
        layer->clearContourLines();
        layer->clearOverlay();
    }
}

void QCPContourOverlay::draw(QCPPainter* painter, const QCPAxis* keyAxis, const QCPAxis* valueAxis)
{
    PROFILE_HERE_N("QCPContourOverlay::draw");
    mLastLevels.clear();
    mLastLabels.clear();
    mLastLineCount = 0;
    const bool exporting = painter->modes().testFlag(QCPPainter::pmNoCaching);
    const QCPContourTrace* trace = traceToDraw(exporting);
    if (!trace || trace->lines.empty() || !keyAxis || !valueAxis || !keyAxis->axisRect())
    {
        if (!exporting)
            clearGpu();
        if (trace)
            mLastLevels = trace->levels;
        return;
    }
    mLastLevels = trace->levels;
    for (const auto& line : trace->lines)
        mLastLineCount += int(line.pieces.size());

    const Projection projection(keyAxis, valueAxis);
    const QFont font = labelFont(painter);
    std::vector<PlacedLabel> exported;
    if (exporting && mLabelsEnabled)
        placeLabels(exported, *trace, projection, font);
    else if (!exporting && mLabelsEnabled)
        updateLabels(*trace, projection, font);
    else if (!exporting)
        mLabels.clear(), mLabelFrame = {};
    const std::vector<PlacedLabel>& labels = exporting ? exported : mLabels;

    // The GPU image is composited after this layer's paint buffer: what is painted there would end
    // up under it.
    if (!exporting && mRenderer.imageOnGpu())
    {
        uploadLines(*trace, projection);
        uploadLabels(projection, font, keyAxis->parentPlot()->bufferDevicePixelRatio());
    }
    else
    {
        painter->save();
        painter->setClipRect(projection.area());
        painter->setRenderHint(QPainter::Antialiasing);
        paintLines(painter, *trace, projection);
        paintLabels(painter, labels, projection, font);
        painter->restore();
    }
    reportLabels(labels, projection);
}

void QCPContourOverlay::paintLines(QPainter* painter, const QCPContourTrace& trace,
                                   const Projection& projection) const
{
    painter->setPen(mPen);
    painter->setBrush(Qt::NoBrush);
    const double margin = mPen.widthF() + 2;
    const QRectF visible = projection.area().adjusted(-margin, -margin, margin, margin);
    std::vector<QPointF> pixels;
    for (const auto& line : trace.lines)
        for (const auto& piece : line.pieces)
        {
            const QRectF box = projection.boxOf(piece);
            if (box.left() > visible.right() || box.right() < visible.left() || box.top() > visible.bottom()
                || box.bottom() < visible.top())
                continue;
            pixels.clear();
            for (std::size_t i = piece.begin; i < piece.end; ++i)
                pixels.push_back(projection.map(line.points[i]));
            for (const auto& strand : qcpVisibleStrands(pixels, visible, 0))
                painter->drawPolyline(strand.data(), int(strand.size()));
        }
}

void QCPContourOverlay::uploadLines(const QCPContourTrace& trace, const Projection& projection)
{
    auto* layer = mRenderer.rhiLayer();
    if (!layer)
        return;
    const QRectF view = projection.frame();
    constexpr double kFar = 32;
    const auto isFar = [](double at, double size, double frameAt, double frameSize)
    {
        return size > kFar * frameSize || size * kFar < frameSize
            || std::abs(at + size / 2 - frameAt - frameSize / 2) > kFar * frameSize;
    };
    const bool isFrameGood = mLineFrameKeyLog == projection.keyLog() && mLineFrameValueLog == projection.valueLog()
        && mLineFrame.width() > 0 && mLineFrame.height() > 0
        && !isFar(view.x(), view.width(), mLineFrame.x(), mLineFrame.width())
        && !isFar(view.y(), view.height(), mLineFrame.y(), mLineFrame.height());
    if (!isFrameGood || layer->contourLinesId() != trace.id)
    {
        PROFILE_HERE_N("QCPContourOverlay::uploadLines");
        mLineFrame = view;
        mLineFrameKeyLog = projection.keyLog();
        mLineFrameValueLog = projection.valueLog();
        const auto relative = [&](const QPointF& data)
        {
            const QPointF place = projection.toSpace(data);
            return QPointF((place.x() - view.x()) / view.width(), (place.y() - view.y()) / view.height());
        };
        QVector<float> segments;
        for (const auto& line : trace.lines)
            for (const auto& piece : line.pieces)
            {
                QPointF from = relative(line.points[piece.begin]);
                for (std::size_t i = piece.begin + 1; i < piece.end; ++i)
                {
                    const QPointF to = relative(line.points[i]);
                    // Not finite: the lines are still those of the axes' previous scales.
                    if (std::isfinite(from.x() + from.y() + to.x() + to.y()))
                        segments << float(from.x()) << float(from.y()) << float(to.x()) << float(to.y());
                    from = to;
                }
            }
        layer->setContourLines(std::move(segments), trace.id);
    }
    const double width = mPen.widthF() > 0 ? mPen.widthF() : 1.0;
    layer->setContourPlacement(projection.mapSpace(mLineFrame.topLeft()), projection.mapSpace(mLineFrame.bottomRight()),
                               mPen.style() == Qt::NoPen ? QColor(Qt::transparent) : mPen.color(), width);
}

// -- Labels --

void QCPContourOverlay::placeLabels(std::vector<PlacedLabel>& labels, const QCPContourTrace& trace,
                                    const Projection& projection, const QFont& font) const
{
    PROFILE_HERE_N("QCPContourOverlay::placeLabels");
    const QFontMetricsF metrics(font);
    const QRectF area = projection.area();
    std::vector<QPointF> pixels;
    for (std::size_t l = 0; l < trace.lines.size(); ++l)
    {
        const auto& line = trace.lines[l];
        const QString text = QString::number(line.level, 'g', 4);
        const QSizeF size = labelSize(metrics, text);
        // simplify: looks at every label for every place tried; fine for the few dozen a plot holds.
        const auto fits = [&](const QPointF& at)
        {
            return std::ranges::none_of(labels, [&](const PlacedLabel& other)
            {
                const double distance = QLineF(projection.map(other.place), at).length();
                return distance < kLabelClearance || (other.level == line.level && distance < kLabelSpacing);
            });
        };
        for (std::size_t p = 0; p < line.pieces.size(); ++p)
        {
            const auto& piece = line.pieces[p];
            // A label lies along its line: one that spans less than the text has no room for it.
            const QRectF box = projection.boxOf(piece);
            const double width = std::min(box.right(), area.right()) - std::max(box.left(), area.left());
            const double height = std::min(box.bottom(), area.bottom()) - std::max(box.top(), area.top());
            if (width < 0 || height < 0 || width * width + height * height < size.width() * size.width())
                continue;
            if (std::ranges::any_of(labels, [&](const PlacedLabel& label) { return label.line == l && label.piece == p; }))
                continue;
            pixels.clear();
            for (std::size_t i = piece.begin; i < piece.end; ++i)
                pixels.push_back(projection.map(line.points[i]));
            if (const auto spot = qcpContourLabelSpot(pixels, size, area, fits))
                labels.push_back({ l, p, line.level, text, projection.inverse(spot->box.center()), spot->angle });
        }
    }
}

// A label stays where it is while the plot pans, until it is out of view: only then another place on
// its line is looked for.
void QCPContourOverlay::updateLabels(const QCPContourTrace& trace, const Projection& projection, const QFont& font)
{
    const LabelFrame now { trace.id, font, projection.keyUnit(), projection.valueUnit(), projection.keyLog(),
                           projection.valueLog() };
    std::size_t gone = mLabels.size();
    if (now.fits(mLabelFrame))
        gone = std::erase_if(mLabels, [&](const PlacedLabel& label)
                             { return !projection.area().contains(projection.map(label.place)); });
    else
    {
        mLabels.clear();
        mLabelFrame = now;
    }
    const std::size_t kept = mLabels.size();
    placeLabels(mLabels, trace, projection, font);
    if (gone > 0 || mLabels.size() != kept)
        mLabelsId = nextId();
}

void QCPContourOverlay::paintLabels(QPainter* painter, const std::vector<PlacedLabel>& labels,
                                    const Projection& projection, const QFont& font) const
{
    for (const PlacedLabel& label : labels)
    {
        painter->save();
        painter->translate(projection.map(label.place));
        paintText(painter, font, label.text, label.angle, mPen.color());
        painter->restore();
    }
}

// One tile for each label, side by side in one image. A pan only moves them.
void QCPContourOverlay::uploadLabels(const Projection& projection, const QFont& font, double dpr)
{
    auto* layer = mRenderer.rhiLayer();
    if (!layer)
        return;
    if (mLabels.empty())
    {
        layer->clearOverlay();
        return;
    }
    const int count = int(mLabels.size());
    const int columns = qCeil(std::sqrt(count));
    const TileKey key { mLabelsId, dpr, mPen.color() };
    if (!(key == mTileKey) || !layer->hasOverlay())
    {
        PROFILE_HERE_N("QCPContourOverlay::paintTiles");
        mTileKey = key;
        const QFontMetricsF metrics(font);
        double side = 0;
        for (const PlacedLabel& label : mLabels)
        {
            const QSizeF size = labelSize(metrics, label.text);
            side = std::max(side, std::hypot(size.width(), size.height()) + 2 * kHaloWidth);
        }
        const int pixels = qCeil(side * dpr);
        mTileSize = QSize(pixels, pixels);
        QImage image(columns * pixels, ((count + columns - 1) / columns) * pixels, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < count; ++i)
        {
            painter.resetTransform();
            painter.translate((i % columns + 0.5) * pixels, (i / columns + 0.5) * pixels);
            painter.scale(dpr, dpr);
            paintText(&painter, font, mLabels[std::size_t(i)].text, mLabels[std::size_t(i)].angle, mPen.color());
        }
        painter.end();
        layer->setOverlay(image);
    }
    QVector<QCPColormapRhiLayer::OverlayTile> tiles;
    for (int i = 0; i < count; ++i)
    {
        // On whole pixels: the tiles are drawn without smoothing.
        const QPointF centre = projection.map(mLabels[std::size_t(i)].place) * dpr;
        const QPointF corner(std::round(centre.x() - mTileSize.width() / 2.0),
                             std::round(centre.y() - mTileSize.height() / 2.0));
        tiles.append({ QRectF(corner / dpr, QSizeF(mTileSize) / dpr),
                       QRect(QPoint(i % columns * mTileSize.width(), i / columns * mTileSize.height()), mTileSize) });
    }
    layer->setOverlayTiles(tiles);
}

void QCPContourOverlay::reportLabels(const std::vector<PlacedLabel>& labels, const Projection& projection)
{
    for (const PlacedLabel& label : labels)
        mLastLabels.append({ label.level, projection.map(label.place) });
}
