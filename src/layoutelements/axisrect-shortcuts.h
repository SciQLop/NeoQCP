/*!
  The one-call annotations of an axis rect: a line of data, a colour map, a text, an ellipse, a zoom
  indicator, and a text joined to its target by a connector, each in the space it is given. They are
  add<T>() with the styling a caller would apply right after, so a call site reads as the picture it
  makes. Included by qcp.h after construct.h, where add<T>() lives.
*/

#ifndef QCP_LAYOUTELEMENT_AXISRECT_SHORTCUTS_H
#define QCP_LAYOUTELEMENT_AXISRECT_SHORTCUTS_H

#include <QSharedPointer>
#include <functional>
#include <memory>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

#include "../axis/axistickercategory.h"
#include "../items/item-annotation.h"
#include "../items/item-ellipse.h"
#include "../items/item-line.h"
#include "../items/item-rect.h"
#include "../items/item-span.h"
#include "../items/item-straightline.h"
#include "../items/item-text.h"
#include "../items/item-tracer.h"
#include "../items/item-zoom-indicator.h"
#include "../plottables/graph-fill.h"
#include "../plottables/plottable-graph.h"
#include "../plottables/plottable-fillbetween.h"
#include "../plottables/plottable-bars.h"
#include "../plottables/plottable-bubbles.h"
#include "../plottables/plottable-colormap.h"
#include "../plottables/plottable-curve.h"
#include "../plottables/plottable-events.h"
#include "../plottables/plottable-financial.h"
#include "../plottables/plottable-hexbin.h"
#include "../plottables/plottable-histogram.h"
#include "../plottables/plottable-stackedareas.h"
#include "../plottables/plottable-statisticalbox.h"
#include "../plottables/plottable-streamlines.h"
#include "../datasource/soa-datasource-2d.h"
#include "../plottables/plottable-vectorfield.h"
#include "../plottables/plottable-violin.h"
#include "../plottables/box-stats.h"
#include "../datasource/soa-datasource.h"
#include "construct.h"
#include "layoutelement-axisrect.h"

/*!
  How QCPAxisRect::candlestick() styles the candles it makes: their chart style, their width in key
  units, and the name. Unset width keeps the candles' own.
*/
struct QCPCandlestickOptions
{
    QCPFinancial::ChartStyle style = QCPFinancial::csCandlestick;
    std::optional<double> width = std::nullopt;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::stack() builds the stacked areas: one name per value column and the baseline
  they stack on. Names left out fall back to "series N".
*/
struct QCPStackOptions
{
    QStringList names = { };
    QCPStackedAreas::Baseline baseline = QCPStackedAreas::Baseline::Zero;
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

namespace qcp::detail
{
// The one place a line's options reach a line: the pen, width, name and marker style it names.
template <typename Line>
void styleLine(Line* line, const QCPLineOptions& options)
{
    if (options.pen)
        line->setPen(*options.pen);
    if (options.width)
        line->setPenWidth(*options.width);
    if (!options.name.isEmpty())
        line->setName(options.name);
    if (options.scatterStyle.shape() != QCPScatterStyle::ssNone)
        line->setScatterStyle(options.scatterStyle);
}

inline qcp::HandleFor<QCPGraph> styled(qcp::HandleFor<QCPGraph> graph, const QCPLineOptions& options)
{
    if (!graph)
        return graph;
    styleLine(graph.get(), options);
    return graph;
}

inline void styleBars(QCPBars* bars, const QCPBarOptions& options)
{
    if (options.brush)
        bars->setBrush(*options.brush);
    if (options.pen)
        bars->setPen(*options.pen);
    if (options.width)
        bars->setWidth(*options.width);
    if (!options.name.isEmpty())
        bars->setName(options.name);
}

// The pen of the markers is the graph's: a scatter style that names no pen takes the graph's.
inline void styleScatter(QCPGraph* graph, const QCPScatterOptions& options)
{
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(options.scatterStyle);
    if (options.pen)
        graph->setPen(*options.pen);
    if (!options.name.isEmpty())
        graph->setName(options.name);
}

// The bars run between the graph's columns 1 and 2, drawn at column 0: only that column takes the
// line through the values, the bounds stay undrawn.
inline void styleErrorbars(QCPGraph* graph, const QCPErrorbarOptions& options)
{
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setComponentLineStyle(0, options.line ? QCPGraph::lsLine : QCPGraph::lsNone);
    graph->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .pen = options.pen,
                                   .capWidth = options.capWidth });
    if (!options.name.isEmpty())
        graph->setName(options.name);
}

inline void styleHist(QCPHistogram* histogram, const QCPHistOptions& options)
{
    if (options.brush)
        histogram->setBrush(*options.brush);
    if (options.pen)
        histogram->setPen(*options.pen);
    if (!options.name.isEmpty())
        histogram->setName(options.name);
}

inline void styleBoxes(QCPStatisticalBox* box, const QCPBoxOptions& options)
{
    if (options.width)
        box->setWidth(*options.width);
    if (options.brush)
        box->setBrush(*options.brush);
    if (options.pen)
        box->setPen(*options.pen);
    if (!options.name.isEmpty())
        box->setName(options.name);
}

inline void styleCandles(QCPFinancial* candles, const QCPCandlestickOptions& options)
{
    candles->setChartStyle(options.style);
    if (options.width)
        candles->setWidth(*options.width);
    if (!options.name.isEmpty())
        candles->setName(options.name);
}

inline void styleText(QCPItemText* item, const QCPTextStyle& style)
{
    item->setFont(style.font);
    if (style.color.isValid())
        item->setColor(style.color);
    item->setPen(style.pen);
    item->setBrush(style.brush);
    item->setPositionAlignment(style.alignment);
    item->setTextAlignment(static_cast<Qt::Alignment>(style.textFlags));
    item->setRotation(QCP::Degrees { style.rotation });
    item->setPadding(style.padding.toMargins());
    item->setMathText(style.mathText);
}

inline void styleAnnotation(QCPItemAnnotation* item, const QCPAnnotationOptions& options)
{
    item->setConnector(options.connector);
    item->setPen(options.pen);
    item->setHead(options.head);
    item->setShrink(options.shrink);
    item->setTextStyle(options.textStyle);
}

inline void styleArrow(QCPItemLine* item, const QCPArrowOptions& options)
{
    item->setPen(options.pen);
    item->setHead(options.head);
}

// The axis a plottable is drawn on: the one its options name, or the rect's default when they name
// none. isUnset() tells an empty handle from a dead one, so a dead axis still reaches add() and is
// refused there.
template <typename Options>
QCPHandle<QCPAxis> keyAxisOf(const QCPAxisRect& rect, const Options& options)
{
    return options.keyAxis.isUnset() ? rect.xAxis() : options.keyAxis;
}

template <typename Options>
QCPHandle<QCPAxis> valueAxisOf(const QCPAxisRect& rect, const Options& options)
{
    return options.valueAxis.isUnset() ? rect.yAxis() : options.valueAxis;
}

// The keys of \a names on \a axis: its category ticker keeps the names, adding the unknown ones at
// the end. An axis without one takes \a names as its categories.
inline std::vector<double> categoryKeys(QCPAxis* axis, const QStringList& names)
{
    if (!axis)
    {
        std::vector<double> keys;
        keys.reserve(static_cast<std::size_t>(names.size()));
        for (qsizetype i = 0; i < names.size(); ++i)
            keys.push_back(double(i));
        return keys;
    }
    QStringList categories = axis->categories();
    const bool hadCategories
        = !qSharedPointerDynamicCast<QCPAxisTickerCategory>(axis->ticker()).isNull();
    bool grown = !hadCategories;
    if (!hadCategories)
        categories = names;
    for (const QString& name : names)
        if (!categories.contains(name))
        {
            categories.append(name);
            grown = true;
        }
    if (grown)
        axis->setCategories(categories);
    std::vector<double> keys;
    keys.reserve(static_cast<std::size_t>(names.size()));
    for (const QString& name : names)
        keys.push_back(double(categories.indexOf(name)));
    return keys;
}


inline qcp::HandleFor<QCPEvents> eventsFromColumns(QCPAxisRect& rect,
                                                   const std::vector<std::vector<double>>& rows,
                                                   const QCPEventsOptions& options)
{
    QCP_CHECK_OR_RETURN(options.offsets.empty() || options.offsets.size() == rows.size(),
                        "events need one offset per row", { });
    std::size_t count = 0;
    for (const auto& row : rows)
        count += row.size();
    std::vector<double> keys;
    std::vector<double> lines;
    keys.reserve(count);
    lines.reserve(count);
    for (std::size_t row = 0; row < rows.size(); ++row)
    {
        const double offset = options.offsets.empty() ? double(row) : options.offsets[row];
        if (!std::isfinite(offset))
        {
            qcp::reportMisuse(Q_FUNC_INFO, "offsets must be finite");
            return { };
        }
        for (double time : rows[row])
        {
            if (!std::isfinite(time))
            {
                qcp::reportMisuse(Q_FUNC_INFO, "event times must be finite");
                return { };
            }
            keys.push_back(time);
            lines.push_back(offset);
        }
    }
    const qcp::HandleFor<QCPEvents> events = rect.add<QCPEvents>(
        keyAxisOf(rect, options), valueAxisOf(rect, options));
    if (!events)
        return events;
    events->setLength(options.length);
    if (!options.name.isEmpty())
        events->setName(options.name);
    events->setData(keys, lines);
    return events;
}

struct BoxesOfSamples
{
    QVector<QCPStatisticalBoxData> boxes;
    QVector<double> outlierKeys, outlierValues;
};

// One box per key that has a finite sample; a key without one gets no box.
template <std::ranges::forward_range S>
BoxesOfSamples boxesOf(const std::vector<double>& keys, const S& samplesPerKey)
{
    BoxesOfSamples made;
    std::size_t index = 0;
    for (const auto& samples : samplesPerKey)
    {
        const double key = keys[index++];
        const std::optional<qcp::stats::BoxStats> stats
            = qcp::stats::boxStats(qcp::toDoubles(samples));
        if (!stats)
            continue;
        made.boxes.append(QCPStatisticalBoxData { .key = key,
                                               .minimum = stats->minimum,
                                               .lowerQuartile = stats->lowerQuartile,
                                               .median = stats->median,
                                               .upperQuartile = stats->upperQuartile,
                                               .maximum = stats->maximum });
        for (const double outlier : stats->outliers)
        {
            made.outlierKeys.append(key);
            made.outlierValues.append(outlier);
        }
    }
    return made;
}
} // namespace qcp::detail

/*!
  Draws \a values against \a keys on the axes \a options names: by default this rect's first bottom
  and left axes, styled by \a options.
  The data goes into the graph's data constructor, which is setData() without the call: the same
  copy, one expression.

  A field of \a options left at its default leaves the graph's own: no pen keeps the plottable
  colour the rect gives a new graph, no name leaves an unnamed graph, no scatter style leaves a
  plain line. A pen that is set is used as it is, a plain black one included.

  Returns an empty handle when the rect has no such axis pair or the system refuses the graph, as
  add<QCPGraph>() does.
*/
template <QCPNumberRange K, QCPNumbersOnly V>
qcp::HandleFor<QCPGraph> QCPAxisRect::line(const K& keys, const V& values,
                                          const QCPLineOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return qcp::detail::styled(add<QCPGraph>(qcp::detail::keyAxisOf(*this, options),
                                             qcp::detail::valueAxisOf(*this, options), keys, values),
                               options);
}

/*!
  The columns form of line(): one component per value column, as add<QCPGraph>(keys, columns) makes
  them, styled by \a options the same way.
*/
template <QCPNumberRange K, QCPColumns C>
qcp::HandleFor<QCPGraph> QCPAxisRect::line(const K& keys, const C& columns,
                                          const QCPLineOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return qcp::detail::styled(add<QCPGraph>(qcp::detail::keyAxisOf(*this, options),
                                             qcp::detail::valueAxisOf(*this, options), keys, columns),
                               options);
}

template <QCPNumbersOnly V>
qcp::HandleFor<QCPGraph> QCPAxisRect::line(const QStringList& names, const V& values,
                                          const QCPLineOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const QCPHandle<QCPAxis> keyAxis = qcp::detail::keyAxisOf(*this, options);
    return line(qcp::detail::categoryKeys(keyAxis.get(), names), values, options);
}

inline std::optional<QCPAxisRect::FillFrame>
QCPAxisRect::fillFrameOf(const QCPGraph& line) const
{
    QCPCoordinateSystem* system = line.system().get();
    if (!system || system->area().get() != this)
        return std::nullopt;
    QCPAxis* keyAxis = line.keyAxis().get();
    QCPAxis* valueAxis = line.valueAxis().get();
    if (!keyAxis || !valueAxis)
    {
        // A user system keeps no key or value axis of its own: it maps through the pair it was made
        // with, and a system without a pair of QCPAxis has no fill to draw in.
        keyAxis = qobject_cast<QCPAxis*>(system->keyAxis().get());
        valueAxis = qobject_cast<QCPAxis*>(system->valueAxis().get());
    }
    const QList<QCPAxis*> own = axesRaw();
    if (!keyAxis || !valueAxis || !own.contains(keyAxis) || !own.contains(valueAxis))
        return std::nullopt;
    return FillFrame { system, keyAxis, valueAxis };
}

inline void QCPAxisRect::placeBelowTheLowerLine(QCPFillBetween& fill, const QCPGraph& first,
                                               const QCPGraph& second) const
{
    QCPLayer* const layer = first.layer().read(nullptr, nullptr).live();
    if (!layer)
        return;
    // The fill stays on the first line's layer: below both is below the first, unless the second
    // draws on that layer before it.
    const QCPGraph* lower = &first;
    if (second.layer() && second.layer().get() == layer)
    {
        for (const QCPHandle<QCPLayerable>& child : layer->children())
            if (child.get() == &first || child.get() == &second)
            {
                lower = child.get() == &first ? &first : &second;
                break;
            }
    }
    fill.moveBelow(lower);
}

/*!
  The area between \a first and \a second on this rect, styled by \a options.

  The fill draws under the lower of its two lines: the fill goes just below whichever of the two
  draws first, on that line's layer. For two lines on one key axis, the key axis decides the frame,
  and a fill across two value axes reads both.

  Both lines must be in this rect and must fill to each other: the same coordinate system, which
  may be a user system (the fill then draws in that frame, as the lines do), or 2.x's channel
  between y and y2 (one key axis, two value axes). A fill of a line with itself needs two different
  components, and a component a line does not have is refused too. Anything else is misuse,
  reported once, and gives an empty handle.
*/
inline qcp::HandleFor<QCPFillBetween> QCPAxisRect::fillBetween(const QCPHandle<QCPGraph>& first,
                                                               const QCPHandle<QCPGraph>& second,
                                                               const QCPFillOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    QCPGraph* const firstTarget
        = first.read("a fill needs two lines", "the first line handle is dead").live();
    if (!firstTarget)
        return { };
    QCPGraph* const secondTarget
        = second.read("a fill needs two lines", "the second line handle is dead").live();
    if (!secondTarget)
        return { };
    QCP_CHECK_OR_RETURN(firstTarget != secondTarget
                            || options.firstComponent != options.secondComponent,
                        "a fill of a line with itself needs two components of it", { });
    QCP_CHECK_OR_RETURN(firstTarget == secondTarget
                            || qcp::fill::canFillTo(*firstTarget, *secondTarget),
                        "the two lines of a fill must fill to each other", { });
    const std::optional<FillFrame> frame = fillFrameOf(*firstTarget);
    const std::optional<FillFrame> otherFrame
        = firstTarget == secondTarget ? frame : fillFrameOf(*secondTarget);
    QCP_CHECK_OR_RETURN(frame && otherFrame, "the two lines of a fill must be on this rect", { });
    const auto namesAColumn = [](const QCPGraph& line, int component)
    {
        const QCPDataSource* source = line.dataSource().get();
        return !source || source->empty()
            || (component >= 0 && component < source->columnCount()
                && component < line.componentCount());
    };
    QCP_CHECK_OR_RETURN(namesAColumn(*firstTarget, options.firstComponent)
                            && namesAColumn(*secondTarget, options.secondComponent),
                        "the fill's component does not name a column of its line", { });

    const qcp::HandleFor<QCPFillBetween> fill
        = add<QCPFillBetween>(QCPHandle<QCPAxis>(frame->keyAxis),
                              QCPHandle<QCPAxis>(frame->valueAxis));
    if (!fill)
        return fill;
    fill->setSystem(QCPHandle<QCPCoordinateSystem>(frame->system)); // the lines' own system, whatever pair its axes are on
    fill->setLines(first, options.firstComponent, second, options.secondComponent);
    if (options.brush.style() != Qt::NoBrush)
        fill->setBrush(options.brush); // no brush given keeps the cycle's translucent band
    fill->setBelowBrush(options.belowBrush);
    fill->setName(options.name);
    if (firstTarget == secondTarget)
        fill->moveBelow(firstTarget);
    else
        placeBelowTheLowerLine(*fill, *firstTarget, *secondTarget);
    return fill;
}

/*!
  A colour map of \a z over the grid of \a x and \a y, styled by \a options. The ranges go through
  qcp::toDoubles into vectors the map takes over, and flat \a z is x-major, as QCPColorMap::setData
  reads it: z[i * y.size() + j] belongs to x[i], y[j].

  The shapes are checked here rather than in the map, which would drop a grid it cannot read with a
  bare warning and leave an empty map behind: \a x and \a y need a value each, and flat \a z needs
  x.size() * y.size() values. Anything else is misuse, reported once, and gives an empty handle.

  An empty handle also comes from add<QCPColorMap>() itself, when the rect has no axis pair to draw
  on.

  The map joins the rect's colour scale at the add, which is what makes the bar appear; the options
  then go through the map's own setters, which forward to that scale, so the gradient, the data scale
  and the range are the ones asked for. A map with \a options.colorBar false is detached from the
  scale first: it must not restyle a bar it does not show.
*/
template <QCPNumberRange X, QCPNumberRange Y, QCPNumbersOnly Z>
qcp::HandleFor<QCPColorMap> QCPAxisRect::colorMap(const X& x, const Y& y, const Z& z,
                                                   const QCPColorMapOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    std::vector<double> keys = qcp::toDoubles(x);
    std::vector<double> values = qcp::toDoubles(y);
    std::vector<double> numbers = qcp::toDoubles(z);
    QCP_CHECK_OR_RETURN(!keys.empty() && !values.empty(),
                        "x and y need at least one value each: a colour map is a grid",
                        qcp::HandleFor<QCPColorMap> { });
    const qcp::algo2d::GridShapeResult shape = qcp::algo2d::gridShape(
        static_cast<qsizetype>(keys.size()), static_cast<qsizetype>(values.size()),
        static_cast<qsizetype>(numbers.size()));
    if (shape.status == qcp::algo2d::GridShapeStatus::SingleCentre)
        qcp::reportWarning(Q_FUNC_INFO, qcp::algo2d::kSingleCentreGridMessage);
    if (shape.status == qcp::algo2d::GridShapeStatus::Ambiguous)
    {
        QCP_CHECK_OR_RETURN(false, qcp::algo2d::kAmbiguousGridMessage,
                            qcp::HandleFor<QCPColorMap> { });
    }
    QCP_CHECK_OR_RETURN(shape.status == qcp::algo2d::GridShapeStatus::Ok,
                        "z needs one value per grid point: x.size() * y.size() values, or one "
                        "per cell when an axis gives cell edges",
                        qcp::HandleFor<QCPColorMap> { });
    const qcp::HandleFor<QCPColorMap> map = add<QCPColorMap>();
    if (!map)
        return map;
    map->setDataSource(std::make_shared<QCPSoADataSource2D<std::vector<double>, std::vector<double>,
                                                           std::vector<double>>>(
        std::move(keys), std::move(values), std::move(numbers), shape.shape.xEdges,
        shape.shape.yEdges));
    if (!options.colorBar)
        map->setColorScale(nullptr);
    map->setGradient(options.gradient);
    map->setDataScale(options.dataScale);
    map->setName(options.name);
    if (options.dataRange)
        map->setDataRange(*options.dataRange);
    else
        map->rescaleDataRange(true);
    if (options.contours.levels.active())
    {
        if (!options.contours.levels.explicitLevels.isEmpty())
            map->setContourLevels(options.contours.levels.explicitLevels);
        else
            map->setAutoContourLevels(options.contours.levels.autoCount);
        if (options.contours.pen)
            map->setContourPen(*options.contours.pen);
        if (!options.contours.styles.isEmpty())
            map->setContourStyles(options.contours.styles);
        map->setContourLabelFormat(options.contours.labelFormat);
        if (options.contours.labels)
            map->setContourLabelEnabled(true);
    }
    return map;
}

/*!
  The columns form of colorMap(): one column of \a z per \a x value, each of y.size() values,
  flattened x-major so that a column is a column of the map. The flattening is the only place that
  knows which shape is wrong, so each mismatch is named on its own: ragged columns, a column length
  other than y.size(), a column count other than x.size(). Each is misuse, reported once, and gives
  an empty handle.
*/
template <QCPNumberRange X, QCPNumberRange Y, QCPColumns Z>
qcp::HandleFor<QCPColorMap> QCPAxisRect::colorMap(const X& x, const Y& y, const Z& z,
                                                   const QCPColorMapOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    std::vector<double> keys = qcp::toDoubles(x);
    std::vector<double> values = qcp::toDoubles(y);
    std::vector<double> flat;
    std::size_t rows = 0;
    std::size_t columns = 0;
    for (const auto& column : qcp::columns(z))
    {
        const std::vector<double> numbers = qcp::toDoubles(column);
        QCP_CHECK_OR_RETURN(columns == 0 || numbers.size() == rows,
                            "the columns of z are ragged: every one needs the same number of "
                            "values",
                            qcp::HandleFor<QCPColorMap> { });
        rows = columns == 0 ? numbers.size() : rows;
        ++columns;
        QCP_CHECK_OR_RETURN(rows > 0 && (numbers.size() == values.size()
                                         || numbers.size() + 1 == values.size()),
                            "each column of z needs one value per y value, or one fewer when y "
                            "gives cell edges",
                            qcp::HandleFor<QCPColorMap> { });
        flat.insert(flat.end(), numbers.begin(), numbers.end());
    }
    QCP_CHECK_OR_RETURN(!keys.empty() && !values.empty(),
                        "x and y need at least one value each: a colour map is a grid",
                        qcp::HandleFor<QCPColorMap> { });
    QCP_CHECK_OR_RETURN(columns > 0 && (keys.size() == columns || keys.size() == columns + 1),
                        "the columns of z are one per x value, or one fewer when x gives cell "
                        "edges",
                        qcp::HandleFor<QCPColorMap> { });
    const bool xEdges = keys.size() == columns + 1;
    const bool yEdges = values.size() == rows + 1;
    if ((columns == 1 && !xEdges) || (rows == 1 && !yEdges))
        qcp::reportWarning(Q_FUNC_INFO, qcp::algo2d::kSingleCentreGridMessage);
    const qcp::HandleFor<QCPColorMap> map = add<QCPColorMap>();
    if (!map)
        return map;
    map->setDataSource(std::make_shared<QCPSoADataSource2D<std::vector<double>, std::vector<double>,
                                                           std::vector<double>>>(
        std::move(keys), std::move(values), std::move(flat), xEdges, yEdges));
    if (!options.colorBar)
        map->setColorScale(nullptr);
    map->setGradient(options.gradient);
    map->setDataScale(options.dataScale);
    map->setName(options.name);
    if (options.dataRange)
        map->setDataRange(*options.dataRange);
    else
        map->rescaleDataRange(true);
    return map;
}

/*!
  Contours of the grid (\a x, \a y, \a z) at \a levels, without the colour map's picture or
  colour bar.
*/
template <QCPNumberRange X, QCPNumberRange Y, QCPNumbersOnly Z, QCPNumberRange L>
qcp::HandleFor<QCPColorMap> QCPAxisRect::contour(const X& x, const Y& y, const Z& z,
                                                 const L& levels)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const std::vector<double> levelValues = qcp::toDoubles(levels);
    QCP_CHECK_OR_RETURN(!levelValues.empty(), "contour needs at least one level", { });
    QCPColorMapOptions options;
    options.colorBar = false;
    options.contours = QCPContourOptions { .levels = levelValues };
    const qcp::HandleFor<QCPColorMap> map = colorMap(x, y, z, options);
    if (map)
        map->setImageVisible(false);
    return map;
}

template <QCPNumberRange X, QCPNumberRange Y, QCPColumns Z, QCPNumberRange L>
qcp::HandleFor<QCPColorMap> QCPAxisRect::contour(const X& x, const Y& y, const Z& z,
                                                 const L& levels)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const std::vector<double> levelValues = qcp::toDoubles(levels);
    QCP_CHECK_OR_RETURN(!levelValues.empty(), "contour needs at least one level", { });
    QCPColorMapOptions options;
    options.colorBar = false;
    options.contours = QCPContourOptions { .levels = levelValues };
    const qcp::HandleFor<QCPColorMap> map = colorMap(x, y, z, options);
    if (map)
        map->setImageVisible(false);
    return map;
}

template <QCPNumberRange X, QCPNumberRange Y, QCPNumbersOnly Z>
qcp::HandleFor<QCPColorMap> QCPAxisRect::contour(const X& x, const Y& y, const Z& z,
                                                 std::initializer_list<double> levels)
{
    return contour(x, y, z, std::vector<double>(levels));
}

template <QCPNumberRange X, QCPNumberRange Y, QCPColumns Z>
qcp::HandleFor<QCPColorMap> QCPAxisRect::contour(const X& x, const Y& y, const Z& z,
                                                 std::initializer_list<double> levels)
{
    return contour(x, y, z, std::vector<double>(levels));
}

/*!
  A text item at \a at, carrying \a text. \a at names its own space (data coordinates, pixels, a
  ratio of this rect, ...), and \a style is the same QCPTextStyle the drawing context takes.

  Every style field is applied, whatever its value: the defaults of QCPTextStyle are a drawing
  context's, not an item's, so a default style gives an item whose \a mathText is off, while an
  item built on its own measures and draws through the label renderer. A style colour that is not
  valid leaves the item's own, which is the colour the plot's theme gives a plain annotation.
*/
inline qcp::HandleFor<QCPItemText> QCPAxisRect::text(QCP::Position at, const QString& text,
                                                const QCPTextStyle& style)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPItemText> item = add<QCPItemText>();
    if (!item)
        return item;
    item->setPosition(at);
    item->setText(text);
    qcp::detail::styleText(item.get(), style);
    return item;
}

/*!
  \a text at \a at, joined to \a target by a connector: one QCPItemAnnotation, each end in whatever
  space it names, styled by \a options.

  The connector starts at the centre of the text's box and leaves it where its path crosses the
  box's edge, so the text never has a line drawn through it; it stops \a options.shrink pixels short
  of both ends, and \a options.head turns along the path at the target. A text with no box starts at
  \a at, and a target inside the box draws no connector while the text still draws.
*/
inline qcp::HandleFor<QCPItemAnnotation>
QCPAxisRect::annotation(QCP::Position target, QCP::Position at, const QString& text,
                        const QCPAnnotationOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPItemAnnotation> item = add<QCPItemAnnotation>();
    if (!item)
        return item;
    item->position->set(at);
    item->target->set(target);
    item->setText(text);
    qcp::detail::styleAnnotation(item.get(), options);
    return item;
}

/*!
  The built-in ellipse item between the corners \a a and \a b, each in its own space: a data corner
  and a pixel corner is a shape that follows the data on one side and the widget on the other. An
  anchored corner (QCPItemAnchor plus a pixel offset) keeps following its anchor.
*/
inline qcp::HandleFor<QCPItemEllipse> QCPAxisRect::ellipse(QCP::Position a, QCP::Position b,
                                                      const QCPShapeOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPItemEllipse> item = add<QCPItemEllipse>();
    if (!item)
        return item;
    item->topLeft->set(a);
    item->bottomRight->set(b);
    item->setPen(options.pen);
    item->setBrush(options.brush);
    return item;
}

/*!
  The zoom indicator of \a inset: the box its bottom and left axis ranges cover in this rect, and
  the connectors that join the box to the inset's corners, styled by \a options.

  An empty handle, and a rect that is not an inset of this one (a layout cell, an inset of another
  rect or plot), are misuse: one report and an empty handle. The report for the rect comes from
  setInset(), which is the rule's only home. An item may be given no inset later with setInset(nullptr).
*/
inline qcp::HandleFor<QCPItemZoomIndicator>
QCPAxisRect::zoomIndicator(const QCPHandle<QCPAxisRect>& inset, const QCPShapeOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    QCP_CHECK_OR_RETURN(inset, "a zoom indicator needs an inset", { });
    const qcp::HandleFor<QCPItemZoomIndicator> item = add<QCPItemZoomIndicator>();
    if (!item)
        return item;
    item->setPen(options.pen);
    item->setBrush(options.brush);
    item->setInset(inset); // a rect that is not an inset of this one is reported there
    if (!item->inset())
    {
        item.remove();
        return qcp::HandleFor<QCPItemZoomIndicator>();
    }
    return item;
}

/*!
  The line through \a key across the whole rect. A line is two points, so both sit on \a key, at
  the bottom and the top of the value ratio: the line spans the rect on any value scale. Its brush
  is unused, a line having none.
*/
inline qcp::HandleFor<QCPItemStraightLine> QCPAxisRect::axvline(double key,
                                                               const QCPShapeOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPItemStraightLine> item = add<QCPItemStraightLine>();
    if (!item)
        return item;
    item->point1->set(QCP::DataXRatioY { key, 0 });
    item->point2->set(QCP::DataXRatioY { key, 1 });
    item->setPen(options.pen);
    return item;
}

/*!
  The line through \a value across the whole rect: axvline() turned about, its points on the key
  ratio's ends. Its brush is unused, as for axvline().
*/
inline qcp::HandleFor<QCPItemStraightLine> QCPAxisRect::axhline(double value,
                                                               const QCPShapeOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPItemStraightLine> item = add<QCPItemStraightLine>();
    if (!item)
        return item;
    item->point1->set(QCP::RatioXDataY { 0, value });
    item->point2->set(QCP::RatioXDataY { 1, value });
    item->setPen(options.pen);
    return item;
}

/*!
  The band between \a lower and \a upper keys, over the whole height of the rect. The order of the
  two does not matter: the range is normalised.
*/
inline qcp::HandleFor<QCPItemSpan> QCPAxisRect::axvspan(double lower, double upper,
                                                       const QCPShapeOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPItemSpan> item = add<QCPItemSpan>(Qt::Vertical);
    if (!item)
        return item;
    item->setRange(QCPRange(lower, upper));
    item->setBorderPen(options.pen);
    item->setBrush(options.brush);
    return item;
}

/*!
  The band between \a lower and \a upper values, over the whole width of the rect.
*/
inline qcp::HandleFor<QCPItemSpan> QCPAxisRect::axhspan(double lower, double upper,
                                                       const QCPShapeOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPItemSpan> item = add<QCPItemSpan>(Qt::Horizontal);
    if (!item)
        return item;
    item->setRange(QCPRange(lower, upper));
    item->setBorderPen(options.pen);
    item->setBrush(options.brush);
    return item;
}

/*!
  The rectangle between the corners \a a and \b, each in its own space, styled by \a options.
*/
inline qcp::HandleFor<QCPItemRect> QCPAxisRect::rect(QCP::Position a, QCP::Position b,
                                                    const QCPShapeOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPItemRect> item = add<QCPItemRect>();
    if (!item)
        return item;
    item->topLeft->set(a);
    item->bottomRight->set(b);
    item->setPen(options.pen);
    item->setBrush(options.brush);
    return item;
}

/*!
  The line from \a from to \a to, each end in its own space, with the head \a options names at \a to.
*/
inline qcp::HandleFor<QCPItemLine> QCPAxisRect::arrow(QCP::Position from, QCP::Position to,
                                                     const QCPArrowOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPItemLine> item = add<QCPItemLine>();
    if (!item)
        return item;
    item->start->set(from);
    item->end->set(to);
    qcp::detail::styleArrow(item.get(), options);
    return item;
}

/*!
  How QCPAxisRect::tracer() styles the tracer it makes: its appearance, its size, and its pen and
  brush. The defaults are the item's own.
*/
struct QCPTracerOptions
{
    QCPItemTracer::TracerStyle style = QCPItemTracer::tsCrosshair;
    QCP::PixelLength size = QCP::PixelLength { 6 };
    QPen pen = { };
    QBrush brush = { };
};

namespace qcp::detail
{
inline void styleTracer(QCPItemTracer* item, const QCPTracerOptions& options)
{
    item->setStyle(options.style);
    item->setSize(options.size);
    item->setPen(options.pen);
    item->setBrush(options.brush);
}
} // namespace qcp::detail

/*!
  A tracer that follows \a target at \a key, styled by \a options. The target must be a QCPGraph, a
  QCPCurve or a QCPPolarGraph on this rect: a dead, foreign or unfollowable target is misuse,
  reported once, and gives an empty handle.
*/
inline qcp::HandleFor<QCPItemTracer> QCPAxisRect::tracer(const QCPHandle<QCPPlottable>& target,
                                                        double key)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return tracer(target, key, QCPTracerOptions {});
}

inline qcp::HandleFor<QCPItemTracer> QCPAxisRect::tracer(const QCPHandle<QCPPlottable>& targetHandle,
                                                        double key, const QCPTracerOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    QCPPlottable* const target
        = targetHandle.read("a tracer needs a target", "the target handle is dead").live();
    if (!target)
        return { };
    QCP_CHECK_OR_RETURN(target->followedColumns() > 0,
                        "a tracer follows a QCPGraph, a QCPCurve or a QCPPolarGraph", { });
    QCP_CHECK_OR_RETURN(target->area() && target->area().get() == this,
                        "the tracer's target must be on this rect", { });
    const qcp::HandleFor<QCPItemTracer> item = add<QCPItemTracer>();
    if (!item)
        return item;
    item->follow(targetHandle);
    item->setKey(key);
    qcp::detail::styleTracer(item.get(), options);
    return item;
}

/*!
  Bars of \a values at \a keys, one bar per pair, styled by \a options. Returns an empty handle
  as add<QCPBars>() does.
*/
template <QCPNumberRange K, QCPNumbersOnly V>
qcp::HandleFor<QCPBars> QCPAxisRect::bar(const K& keys, const V& values, const QCPBarOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPBars> bars = add<QCPBars>(qcp::detail::keyAxisOf(*this, options),
                                                      qcp::detail::valueAxisOf(*this, options),
                                                      keys, values);
    if (bars)
        qcp::detail::styleBars(bars.get(), options);
    return bars;
}

/*!
  Bars of \a values at the category \a names, one bar per name at its index on the category axis,
  styled by \a options. Unknown names are added to the axis at the end.
*/
template <QCPNumbersOnly V>
qcp::HandleFor<QCPBars> QCPAxisRect::bar(const QStringList& names, const V& values,
                                        const QCPBarOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const QCPHandle<QCPAxis> keyAxis = qcp::detail::keyAxisOf(*this, options);
    return bar(qcp::detail::categoryKeys(keyAxis.get(), names), values, options);
}

/*!
  Markers of \a values at \a keys, styled by \a options: the graph draws no line, only the
  markers of its scatter style, in the pen \a options names or the graph's own.
*/
template <QCPNumberRange K, QCPNumbersOnly V>
qcp::HandleFor<QCPGraph> QCPAxisRect::scatter(const K& keys, const V& values,
                                             const QCPScatterOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPGraph> graph = add<QCPGraph>(qcp::detail::keyAxisOf(*this, options),
                                                         qcp::detail::valueAxisOf(*this, options),
                                                         keys, values);
    if (graph)
        qcp::detail::styleScatter(graph.get(), options);
    return graph;
}

/*!
  Markers of \a values at the category \a names, one marker per name at its index on the category
  axis, styled by \a options. Unknown names are added to the axis at the end.
*/
template <QCPNumbersOnly V>
qcp::HandleFor<QCPGraph> QCPAxisRect::scatter(const QStringList& names, const V& values,
                                             const QCPScatterOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const QCPHandle<QCPAxis> keyAxis = qcp::detail::keyAxisOf(*this, options);
    return scatter(qcp::detail::categoryKeys(keyAxis.get(), names), values, options);
}

/*!
  Error bars of \a errors either side of \a values at \a keys: each bar runs from value - error to
  value + error. The graph holds the value and both bounds as its three columns, and the bars are
  drawn between the two bounds through setComponentErrorBars(). A value and an error of a different
  count are misuse: one report and an empty handle.
*/
template <QCPNumberRange K, QCPNumbersOnly V, QCPNumbersOnly E>
qcp::HandleFor<QCPGraph> QCPAxisRect::errorbar(const K& keys, const V& values, const E& errors,
                                              const QCPErrorbarOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const std::vector<double> value = qcp::toDoubles(values);
    const std::vector<double> error = qcp::toDoubles(errors);
    QCP_CHECK_OR_RETURN(error.size() == value.size(),
                        "each value needs one error: the errors and values differ in length",
                        qcp::HandleFor<QCPGraph> { });
    std::vector<double> lower(value.size()), upper(value.size());
    std::ranges::transform(value, error, lower.begin(), std::minus<> {});
    std::ranges::transform(value, error, upper.begin(), std::plus<> {});
    return errorbar(keys, value, lower, upper, options);
}

/*!
  Error bars at \a keys from \a lower to \a upper, around \a values, styled by \a options. Each
  bound is a value of its own, as the bars are drawn between them. Bounds of a count other than the
  values' are misuse: one report and an empty handle.
*/
template <QCPNumberRange K, QCPNumbersOnly V, QCPNumbersOnly L, QCPNumbersOnly U>
qcp::HandleFor<QCPGraph> QCPAxisRect::errorbar(const K& keys, const V& values, const L& lower,
                                              const U& upper, const QCPErrorbarOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const std::vector<double> value = qcp::toDoubles(values);
    const std::vector<double> low = qcp::toDoubles(lower);
    const std::vector<double> high = qcp::toDoubles(upper);
    QCP_CHECK_OR_RETURN(low.size() == value.size() && high.size() == value.size(),
                        "each bound needs one value per point", qcp::HandleFor<QCPGraph> { });
    const std::vector<std::vector<double>> columns { value, low, high };
    const qcp::HandleFor<QCPGraph> graph = add<QCPGraph>(qcp::detail::keyAxisOf(*this, options),
                                                         qcp::detail::valueAxisOf(*this, options),
                                                         keys, columns);
    if (graph)
        qcp::detail::styleErrorbars(graph.get(), options);
    return graph;
}

/*!
  The histogram of \a samples, binned into options.bins bins, styled by \a options. NaN and
  infinite samples are left out. Samples that are empty once they are left out give a histogram
  with nothing to draw; the bins come in the background, as they do for any histogram.
*/
template <QCPNumbersOnly S>
qcp::HandleFor<QCPHistogram> QCPAxisRect::hist(const S& samples, const QCPHistOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPHistogram> histogram
        = add<QCPHistogram>(qcp::detail::keyAxisOf(*this, options),
                            qcp::detail::valueAxisOf(*this, options));
    if (!histogram)
        return histogram;
    histogram->setBins(options.bins);
    if (std::vector<double> values = qcp::stats::finiteValues(qcp::toDoubles(samples)); !values.empty())
        histogram->setData(values);
    qcp::detail::styleHist(histogram.get(), options);
    return histogram;
}

/*!
  One box per key from its samples, styled by \a options: the quartiles, whiskers at the most
  extreme samples within 1.5 IQR of the box, and the samples beyond them as outliers. A key with no
  finite sample gets no box. \a samplesPerKey needs one list of samples per key, or the call is
  misuse: one report and an empty handle.
*/
template <QCPNumberRange K, std::ranges::forward_range S>
qcp::HandleFor<QCPStatisticalBox> QCPAxisRect::boxplot(const K& keys, const S& samplesPerKey,
                                                      const QCPBoxOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const std::vector<double> keyValues = qcp::toDoubles(keys);
    QCP_CHECK_OR_RETURN(std::ranges::distance(samplesPerKey) == std::ssize(keyValues),
                        "boxplot needs one list of samples per key",
                        qcp::HandleFor<QCPStatisticalBox> { });
    const qcp::HandleFor<QCPStatisticalBox> box
        = add<QCPStatisticalBox>(qcp::detail::keyAxisOf(*this, options),
                                 qcp::detail::valueAxisOf(*this, options));
    if (!box)
        return box;
    const qcp::detail::BoxesOfSamples made = qcp::detail::boxesOf(keyValues, samplesPerKey);
    box->setData(made.boxes);
    box->setOutliers(made.outlierKeys, made.outlierValues);
    qcp::detail::styleBoxes(box.get(), options);
    return box;
}

/*!
  One box per category \a name from its samples, at the name's index on the category axis.
  Unknown names are added to the axis at the end.
*/
template <std::ranges::forward_range S>
qcp::HandleFor<QCPStatisticalBox> QCPAxisRect::boxplot(const QStringList& names, const S& samplesPerKey,
                                                      const QCPBoxOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const QCPHandle<QCPAxis> keyAxis = qcp::detail::keyAxisOf(*this, options);
    return boxplot(qcp::detail::categoryKeys(keyAxis.get(), names), samplesPerKey, options);
}

/*!
  One box per key from the five statistics as they are: the minimum, the lower quartile, the median,
  the upper quartile and the maximum, styled by \a options. Each list needs one value per key.
*/
template <QCPNumberRange K, QCPNumbersOnly MN, QCPNumbersOnly LQ, QCPNumbersOnly MD,
          QCPNumbersOnly UQ, QCPNumbersOnly MX>
qcp::HandleFor<QCPStatisticalBox> QCPAxisRect::boxplot(const K& keys, const MN& minimum,
                                                      const LQ& lowerQuartile, const MD& median,
                                                      const UQ& upperQuartile, const MX& maximum,
                                                      const QCPBoxOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPStatisticalBox> box
        = add<QCPStatisticalBox>(qcp::detail::keyAxisOf(*this, options),
                                 qcp::detail::valueAxisOf(*this, options), keys, minimum,
                                 lowerQuartile, median, upperQuartile, maximum);
    if (box)
        qcp::detail::styleBoxes(box.get(), options);
    return box;
}

/*!
  Stacked areas of \a columns over \a keys, with the default names and zero baseline:
  stack(keys, columns, {}).
*/
template <QCPNumberRange K, QCPColumns C>
qcp::HandleFor<QCPStackedAreas> QCPAxisRect::stack(const K& keys, const C& columns)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return stack(keys, columns, QCPStackOptions { });
}

/*!
  Stacked areas of \a columns over \a keys, one area per column, with the names and baseline
  \a options names.
*/
template <QCPNumberRange K, QCPColumns C>
qcp::HandleFor<QCPStackedAreas> QCPAxisRect::stack(const K& keys, const C& columns,
                                                   const QCPStackOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const qcp::HandleFor<QCPStackedAreas> plot = add<QCPStackedAreas>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options));
    if (!plot)
        return plot;
    plot->setData(keys, columns);
    plot->setNames(options.names);
    plot->setBaseline(options.baseline);
    return plot;
}

/*!
  Streamlines of the field (\a u, \a v) on the grid \a x x \a y, flat x-major: u[i * y.size() + j]
  at x[i], y[j]. \a options names the seed density and the axes; mismatched grid sizes are misuse
  and add nothing.
*/
template <QCPNumberRange X, QCPNumberRange Y, QCPNumbersOnly U, QCPNumbersOnly V>
qcp::HandleFor<QCPStreamlines> QCPAxisRect::streamlines(const X& x, const Y& y, const U& u,
                                                        const V& v,
                                                        const QCPStreamlinesOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const std::vector<double> xs = qcp::toDoubles(x);
    const std::vector<double> ys = qcp::toDoubles(y);
    const std::vector<double> us = qcp::toDoubles(u);
    const std::vector<double> vs = qcp::toDoubles(v);
    QCP_CHECK_OR_RETURN((xs.empty() && ys.empty() && us.empty() && vs.empty())
                            || (!xs.empty() && !ys.empty()
                                && us.size() == xs.size() * ys.size()
                                && vs.size() == xs.size() * ys.size()),
                        "u and v need one value per grid point: x.size() * y.size()", { });
    const qcp::HandleFor<QCPStreamlines> plot = add<QCPStreamlines>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options));
    if (!plot)
        return plot;
    plot->setDensity(options.density);
    if (!options.name.isEmpty())
        plot->setName(options.name);
    plot->setData(xs, ys, us, vs);
    return plot;
}

qcp::HandleFor<QCPStreamlines> QCPAxisRect::streamlines(
    std::shared_ptr<const QCPDataSource2D> u, std::shared_ptr<const QCPDataSource2D> v,
    const QCPStreamlinesOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    QCP_CHECK_OR_RETURN(u && v, "streamlines need both a u and a v field source", { });
    QCP_CHECK_OR_RETURN(u->xSize() == v->xSize() && u->ySize() == v->ySize()
                            && u->yIs2D() == v->yIs2D(),
                        "u and v need the same grid", { });
    const qcp::HandleFor<QCPStreamlines> plot = add<QCPStreamlines>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options));
    if (!plot)
        return plot;
    plot->setDensity(options.density);
    if (!options.name.isEmpty())
        plot->setName(options.name);
    plot->setDataSource(std::move(u), std::move(v));
    return plot;
}

/*!
  A vector field of arrows (\a u, \a v) at (\a x, \a y) with the default scale, pivot and colour:
  quiver(x, y, u, v, {}).
*/
template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly U, QCPNumbersOnly W>
qcp::HandleFor<QCPVectorField> QCPAxisRect::quiver(const X& x, const Y& y, const U& u, const W& v)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return quiver(x, y, u, v, QCPVectorFieldOptions { });
}

/*!
  A vector field of arrows (\a u, \a v) at (\a x, \a y), scaled and coloured by \a options.
*/
template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly U, QCPNumbersOnly W>
qcp::HandleFor<QCPVectorField> QCPAxisRect::quiver(const X& x, const Y& y, const U& u, const W& v,
                                                   const QCPVectorFieldOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const std::vector<double> keys = qcp::toDoubles(x);
    const std::vector<double> values = qcp::toDoubles(y);
    const std::vector<double> us = qcp::toDoubles(u);
    const std::vector<double> vs = qcp::toDoubles(v);
    QCP_CHECK_OR_RETURN(keys.size() == values.size() && keys.size() == us.size()
                            && keys.size() == vs.size(),
                        "quiver needs one value, one u and one v per key", { });
    QCP_CHECK_OR_RETURN(std::all_of(keys.begin(), keys.end(),
                                    [](double key) { return std::isfinite(key); }),
                        "keys must be finite", { });
    QCP_CHECK_OR_RETURN(!options.unitsPerPixel
                            || (std::isfinite(*options.unitsPerPixel) && *options.unitsPerPixel > 0.0),
                        "unitsPerPixel must be finite and positive", { });
    const qcp::HandleFor<QCPVectorField> field = add<QCPVectorField>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options));
    if (!field)
        return field;
    field->setUnitsPerPixel(options.unitsPerPixel);
    field->setPivot(options.pivot);
    field->setColorByLength(options.colorByLength);
    if (!options.name.isEmpty())
        field->setName(options.name);
    field->setData(keys, values, us, vs);
    if (options.colorByLength)
        field->rescaleDataRange();
    return field;
}

/*!
  Violins of \a keys from one list of samples per key, styled by \a options. A key without a
  finite sample gets no violin; mismatched key and sample counts are misuse and add nothing.
*/
template <QCPNumberRange K, std::ranges::forward_range S>
qcp::HandleFor<QCPViolin> QCPAxisRect::violin(const K& keys, const S& samplesPerKey,
                                              const QCPViolinOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const std::vector<double> keyValues = qcp::toDoubles(keys);
    QCP_CHECK_OR_RETURN(std::ranges::distance(samplesPerKey) == std::ssize(keyValues),
                        "violin needs one list of samples per key", { });
    QCP_CHECK_OR_RETURN(std::all_of(keyValues.begin(), keyValues.end(),
                                    [](double key) { return std::isfinite(key); }),
                        "keys must be finite", { });
    QCP_CHECK_OR_RETURN(std::isfinite(options.width) && options.width >= 0.0,
                        "a violin width must be finite and not negative", { });
    QCP_CHECK_OR_RETURN(!options.bandwidth
                            || (std::isfinite(*options.bandwidth) && *options.bandwidth > 0.0),
                        "a bandwidth must be finite and positive", { });
    const qcp::HandleFor<QCPViolin> plot = add<QCPViolin>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options));
    if (!plot)
        return plot;
    plot->setWidth(options.width);
    plot->setMedian(options.median);
    plot->setQuartiles(options.quartiles);
    plot->setBandwidth(options.bandwidth);
    if (!options.name.isEmpty())
        plot->setName(options.name);
    plot->setData(keyValues, samplesPerKey);
    return plot;
}

/*!
  Hexagonal bins of \a x and \a y, coloured by count or by the mean of \a options.values, with
  \a options.columns hexagon columns across the key extent of the data.
*/
template <QCPNumberRange X, QCPNumbersOnly Y>
qcp::HandleFor<QCPHexbin> QCPAxisRect::hexbin(const X& x, const Y& y)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return hexbin(x, y, QCPHexbinOptions { });
}

template <QCPNumberRange X, QCPNumbersOnly Y>
qcp::HandleFor<QCPHexbin> QCPAxisRect::hexbin(const X& x, const Y& y,
                                               const QCPHexbinOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const std::vector<double> keys = qcp::toDoubles(x);
    const std::vector<double> values = qcp::toDoubles(y);
    QCP_CHECK_OR_RETURN(keys.size() == values.size(), "hexbin needs one y per x", { });
    QCP_CHECK_OR_RETURN(options.columns > 0, "a hexbin needs at least one column", { });
    QCP_CHECK_OR_RETURN(options.minimumCount >= 0, "a hexbin minimum count cannot be negative", { });
    if (options.values)
        QCP_CHECK_OR_RETURN(options.values->size() == keys.size(),
                            "each hexbin point needs one value", { });
    const qcp::HandleFor<QCPHexbin> plot = add<QCPHexbin>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options));
    if (!plot)
        return plot;
    plot->setColumns(options.columns);
    plot->setMinimumCount(options.minimumCount);
    if (options.gradient)
        plot->setGradient(*options.gradient);
    if (!options.name.isEmpty())
        plot->setName(options.name);
    if (options.values)
        plot->setData(keys, values, *options.values);
    else
        plot->setData(keys, values);
    plot->rescaleDataRange(true);
    return plot;
}

/*!
  One violin per category \a name from its samples, at the name's index on the category axis.
  Unknown names are added to the axis at the end.
*/
template <std::ranges::forward_range S>
qcp::HandleFor<QCPViolin> QCPAxisRect::violin(const QStringList& names, const S& samplesPerKey,
                                              const QCPViolinOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const QCPHandle<QCPAxis> keyAxis = qcp::detail::keyAxisOf(*this, options);
    return violin(qcp::detail::categoryKeys(keyAxis.get(), names), samplesPerKey, options);
}

/*!
  Bubbles of \a sizes at (\a x, \a y) with the default colour and diameters:
  bubbles(x, y, sizes, {}).
*/
template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly S>
qcp::HandleFor<QCPBubbles> QCPAxisRect::bubbles(const X& x, const Y& y, const S& sizes)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return bubbles(x, y, sizes, QCPBubbleOptions { });
}

/*!
  Bubbles of \a sizes at (\a x, \a y), coloured by \a options.values when given, between
  \a options.diameters, on the axes \a options names.
*/
template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly S>
qcp::HandleFor<QCPBubbles> QCPAxisRect::bubbles(const X& x, const Y& y, const S& sizes,
                                                const QCPBubbleOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const std::vector<double> keys = qcp::toDoubles(x);
    const std::vector<double> values = qcp::toDoubles(y);
    const std::vector<double> bubbleSizes = qcp::toDoubles(sizes);
    QCP_CHECK_OR_RETURN(keys.size() == values.size() && keys.size() == bubbleSizes.size(),
                        "bubbles need one value and one size per key", { });
    if (options.values)
        QCP_CHECK_OR_RETURN(options.values->size() == keys.size(),
                            "each bubble needs one colour value", { });
    const qcp::HandleFor<QCPBubbles> plot = add<QCPBubbles>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options));
    if (!plot)
        return plot;
    plot->setDiameters(options.diameters.first, options.diameters.second);
    if (!options.name.isEmpty())
        plot->setName(options.name);
    if (options.values)
    {
        plot->setData(keys, values, bubbleSizes, *options.values);
        plot->rescaleDataRange();
    }
    else
        plot->setData(keys, values, bubbleSizes);
    return plot;
}

/*!
  Event ticks of one row of times per line, each row on the offset \a options names (0, 1, 2...
  when no offsets are given), styled by \a options.
*/
template <QCPColumns C>
qcp::HandleFor<QCPEvents> QCPAxisRect::events(const C& timesPerRow, const QCPEventsOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return qcp::detail::eventsFromColumns(*this, qcp::detail::toColumnsOfDoubles(timesPerRow),
                                          options);
}

/*!
  The one-line form of events(): one row of times on the line offset 0 (or options.offsets' first).
*/
template <QCPNumbersOnly T>
qcp::HandleFor<QCPEvents> QCPAxisRect::events(const T& times, const QCPEventsOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    std::vector<std::vector<double>> rows { qcp::toDoubles(times) };
    return qcp::detail::eventsFromColumns(*this, rows, options);
}

/*!
  The curve through \a t, \a keys and \a values, styled by \a options as line() styles a graph.
*/
template <QCPNumberRange T, QCPNumberRange K, QCPNumbersOnly V>
qcp::HandleFor<QCPCurve> QCPAxisRect::curve(const T& t, const K& keys, const V& values,
                                           const QCPLineOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPCurve> curve
        = add<QCPCurve>(qcp::detail::keyAxisOf(*this, options),
                        qcp::detail::valueAxisOf(*this, options), t, keys, values);
    if (curve)
        qcp::detail::styleLine(curve.get(), options);
    return curve;
}

/*!
  The candles of \a open, \a high, \a low and \a close at \a keys with the default style, width and
  name: candlestick(keys, open, high, low, close, {}).
*/
template <QCPNumberRange K, QCPNumbersOnly O, QCPNumbersOnly H, QCPNumbersOnly L, QCPNumbersOnly C>
qcp::HandleFor<QCPFinancial> QCPAxisRect::candlestick(const K& keys, const O& open, const H& high,
                                                     const L& low, const C& close)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return candlestick(keys, open, high, low, close, QCPCandlestickOptions {});
}

/*!
  The candles of \a open, \a high, \a low and \a close at \a keys, one per key, styled by
  \a options.
*/
template <QCPNumberRange K, QCPNumbersOnly O, QCPNumbersOnly H, QCPNumbersOnly L, QCPNumbersOnly C>
qcp::HandleFor<QCPFinancial> QCPAxisRect::candlestick(const K& keys, const O& open, const H& high,
                                                     const L& low, const C& close,
                                                     const QCPCandlestickOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPFinancial> candles
        = add<QCPFinancial>(qcp::detail::keyAxisOf(*this, options),
                            qcp::detail::valueAxisOf(*this, options), keys, open, high, low, close);
    if (candles)
        qcp::detail::styleCandles(candles.get(), options);
    return candles;
}

#endif // QCP_LAYOUTELEMENT_AXISRECT_SHORTCUTS_H
