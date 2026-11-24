#include "contour-overlay.h"
#include <Profiling.hpp>
#include <QFontMetricsF>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <algorithm>
#include <axis/axis.h>
#include <cmath>
#include <core.h>
#include <layoutelements/layoutelement-axisrect.h>
#include <memory>
#include <painting/draw-context.h>
#include <plottables/plottable-colormap.h> // QCPColorMapData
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

//! The grid's extent in pixels, signed: a reversed axis runs the rect backwards, and the label
//! painter needs that direction. Only the visibility intersection wants it normalized.
//! A vertical key axis runs the key down the rows, with the value along them.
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

//! A point of a contour segment (in the extractor's UV space) in data coordinates.
//!
//! The grid is uniform in pixels, not in data: a log key axis spans its columns geometrically
//! (bins are even in log10 space), a symlog axis spans them evenly in scale space, and the same
//! holds for the rows. Mapping u and v accordingly is what puts a contour on its pixel, exactly
//! like the image's two data corners do for the texture.
QPointF dataPoint(const QCPColorMapData* grid, const QLineF& segment, bool second,
                  const QCPScale& keyScale, const QCPScale& valueScale)
{
    const QCPRange keys = grid->keyRange();
    const QCPRange values = grid->valueRange();
    const double u = second ? segment.x2() : segment.x1();
    const double v = second ? segment.y2() : segment.y1();
    // The log and linear formulas stay the exact ones they have always been: toScale computes
    // log/ln(base), and a picture must not move for one ulp.
    const double key = keyScale.isLog() && keys.lower > 0 && keys.upper > 0
        ? keys.lower * std::pow(keys.upper / keys.lower, u)
        : (keyScale.isSymlog()
               ? keyScale.fromScale(keyScale.toScale(keys.lower)
                                    + u * (keyScale.toScale(keys.upper)
                                           - keyScale.toScale(keys.lower)))
               : keys.lower + u * keys.size());
    // v runs from the upper bound down: the image's rows are stored top-down.
    const double value = valueScale.isLog() && values.lower > 0 && values.upper > 0
        ? values.upper * std::pow(values.lower / values.upper, v)
        : (valueScale.isSymlog()
               ? valueScale.fromScale(valueScale.toScale(values.upper)
                                      + v * (valueScale.toScale(values.lower)
                                             - valueScale.toScale(values.upper)))
               : values.upper - v * values.size());
    return QPointF(key, value);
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
        // Geometric spacing: equal ratios put one line per decade band
        // instead of bunching every line at the top decade.
        const double ratio = std::pow(bounds.upper / bounds.lower, 1.0 / (mAutoCount + 1));
        for (int i = 1; i <= mAutoCount; ++i)
            levels.append(bounds.lower * std::pow(ratio, i));
    }
    else if (dataScale.isSymlog())
    {
        // Even steps of the scale: a linear spacing would draw every line in the linear band.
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

void QCPContourOverlay::clear()
{
    mDrawn = nullptr;
    mLastLevels.clear();
    mLastLabels.clear();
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
    // Keyed on the resolution actually marched, so a grid smaller than the screen limit is
    // marched once for both screen and export.
    const int fullDim = std::max(grid->keySize(), grid->valueSize());
    Key key { mGeneration, resolveLevels(grid, dataScale), std::min(kScreenMaxDim, fullDim) };
    mDrawn = &linesFor(grid, key, false);
    if (exportMode)
    {
        key.maxDim = fullDim;
        mDrawn = &linesFor(grid, key, true);
    }
    // The axes' scales are what the bins and the resampler followed: a log axis spans its
    // columns or rows geometrically, any other evenly in its own scale space (see dataPoint).
    recordLines(context, grid, *mDrawn, keyAxis->scale(), valueAxis->scale());
    mLastLevels = key.levels;
    mLastLabels.clear();
    if (mLabelsEnabled && keyAxis->axisRectRaw() && !mDrawn->lines.isEmpty())
        recordLabels(context, grid, keyAxis, valueAxis);
}

void QCPContourOverlay::recordLines(QCPDrawContext& context, const QCPColorMapData* grid,
                                    const Lines& lines, const QCPScale& keyScale,
                                    const QCPScale& valueScale) const
{
    for (const auto& line : lines.lines)
    {
        // One polyline per level, every segment kept apart by a NaN so the replays never join
        // the ends of segments the extractor did not connect.
        auto points = std::make_shared<std::vector<QPointF>>();
        points->reserve(size_t(line.segments.size()) * 3);
        for (const QLineF& segment : line.segments)
        {
            if (!points->empty())
                points->emplace_back(qQNaN(), qQNaN());
            points->push_back(dataPoint(grid, segment, false, keyScale, valueScale));
            points->push_back(dataPoint(grid, segment, true, keyScale, valueScale));
        }
        if (!points->empty())
            context.polyline(points, mPen);
    }
}

void QCPContourOverlay::recordLabels(QCPDrawContext& context, const QCPColorMapData* grid,
                                     const QCPAxis* keyAxis, const QCPAxis* valueAxis)
{
    // The tile holds pixels, not data, so it cannot be teleported into a new frame: reading the
    // transform marks the recording for a rebuild on every zoom and pan while labels are on.
    context.noteTransformDependency();
    const QRectF imageRect = gridRect(grid, keyAxis, valueAxis);
    const QRectF visible = imageRect.normalized().intersected(keyAxis->axisRectRaw()->rect());
    if (visible.isEmpty())
        return;
    // Labels drawn under the image would be hidden: they go in one raster over the part of the
    // grid the axes show, recorded after the lines so it draws above both.
    // simplify: a zoom rebuilds the whole tile, only while labels are on. Upgrade path: one small
    // tile per label in an atlas, drawn as one quad each.
    const double dpr = keyAxis->parentPlotRaw()->bufferDevicePixelRatio();
    QImage overlay(QSize(qCeil(visible.width() * dpr), qCeil(visible.height() * dpr)),
                   QImage::Format_ARGB32_Premultiplied);
    overlay.fill(Qt::transparent);
    const bool keyIsVertical = keyAxis->orientation() == Qt::Vertical;
    QPainter painter(&overlay);
    painter.scale(dpr, dpr);
    painter.translate(-visible.topLeft());
    painter.setFont(QFont());
    paintLabels(&painter, imageRect, visible, keyIsVertical);
    painter.end();

    // The tile is screen pixels: its corners are the visible rect's pixels read back through
    // whichever axis runs along that screen direction.
    const QCP::Data topLeft = keyIsVertical
        ? QCP::Data { keyAxis->pixelToCoord(visible.top()), valueAxis->pixelToCoord(visible.left()) }
        : QCP::Data { keyAxis->pixelToCoord(visible.left()), valueAxis->pixelToCoord(visible.top()) };
    const QCP::Data bottomRight = keyIsVertical
        ? QCP::Data { keyAxis->pixelToCoord(visible.bottom()), valueAxis->pixelToCoord(visible.right()) }
        : QCP::Data { keyAxis->pixelToCoord(visible.right()), valueAxis->pixelToCoord(visible.bottom()) };
    context.image(topLeft, bottomRight, overlay);
}

bool QCPContourOverlay::labelFits(const QPointF& at, double level) const
{
    // simplify: O(labels) per candidate; fine for the few dozen labels a plot can hold.
    return std::none_of(mLastLabels.cbegin(), mLastLabels.cend(),
                        [&](const Label& placed)
                        {
                            const double d = QLineF(placed.position, at).length();
                            return d < kLabelClearance
                                || (placed.level == level && d < kLabelSpacing);
                        });
}

void QCPContourOverlay::paintLabels(QPainter* painter, const QRectF& imageRect,
                                    const QRectF& visible, bool keyIsVertical)
{
    const QFontMetricsF metrics(painter->font());
    const QColor color = mPen.color();
    // The line cannot leave a gap for the text: a halo in the opposite lightness keeps the
    // label readable over its own line.
    const QPen halo(color.lightness() > 127 ? QColor(0, 0, 0, 170) : QColor(255, 255, 255, 170),
                    3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    // u runs along the grid's keys, v along its values; on a vertical key axis the keys run down
    // the screen and the values across it.
    const auto toPixel = [&](double u, double v)
    {
        return keyIsVertical
            ? QPointF(imageRect.left() + v * imageRect.width(),
                      imageRect.top() + u * imageRect.height())
            : QPointF(imageRect.left() + u * imageRect.width(),
                      imageRect.top() + v * imageRect.height());
    };
    painter->setRenderHint(QPainter::Antialiasing);
    for (const auto& line : mDrawn->lines)
    {
        const QString text = QString::number(line.level, 'g', 4);
        QPainterPath glyphs;
        glyphs.addText(-metrics.horizontalAdvance(text) / 2,
                       metrics.ascent() / 2 - metrics.descent() / 2, painter->font(), text);
        for (const QLineF& segment : line.segments)
        {
            const QPointF a = toPixel(segment.x1(), segment.y1());
            const QPointF b = toPixel(segment.x2(), segment.y2());
            const QPointF at = (a + b) / 2;
            if (a == b || !visible.contains(at) || !labelFits(at, line.level))
                continue;
            double angle = qRadiansToDegrees(std::atan2(b.y() - a.y(), b.x() - a.x()));
            if (angle > 90)
                angle -= 180;
            else if (angle <= -90)
                angle += 180;
            painter->save();
            painter->translate(at);
            painter->rotate(angle);
            painter->strokePath(glyphs, halo);
            painter->fillPath(glyphs, color);
            painter->restore();
            mLastLabels.append({ line.level, at });
        }
    }
}
