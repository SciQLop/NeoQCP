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
#include <source_location>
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
#include "../items/item-crosshair.h"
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
#include "../plottables/plottable-trianglemap.h"
#include "../plottables/plottable-histogram.h"
#include "../plottables/plottable-stackedareas.h"
#include "../plottables/plottable-statisticalbox.h"
#include "../plottables/plottable-streamlines.h"
#include "../datasource/soa-datasource-2d.h"
#include "../plottables/plottable-vectorfield.h"
#include "../plottables/plottable-violin.h"
#include "../plottables/box-stats.h"
#include "../plottables/density-2d.h"
#include "../datasource/soa-datasource.h"
#include "construct.h"
#include "layoutelement-axisrect.h"

namespace qcp::detail
{
//! Draws the contours \a options ask for on \a map; none without levels.
inline void applyContours(QCPContoured& map, const QCPContourOptions& options)
{
    if (!options.levels.active())
        return;
    if (!options.levels.explicitLevels.isEmpty())
        map.setContourLevels(options.levels.explicitLevels);
    else
        map.setAutoContourLevels(options.levels.autoCount);
    if (options.pen)
        map.setContourPen(*options.pen);
    if (!options.styles.isEmpty())
        map.setContourStyles(options.styles);
    map.setContourLabelFormat(options.labelFormat);
    if (options.labels)
        map.setContourLabelEnabled(true);
}

//! Fills between the levels \a map has, and fits its colours to them.
inline void fillContours(QCPContoured& map, const QCPContourFillOptions& options)
{
    map.setContourFill(options.fill);
    const QVector<double> levels = map.contourFillLevels();
    if (!options.dataRange && levels.size() > 1)
        map.setDataRange({ levels.first(), levels.last() });
}

inline void styleColorMap(QCPContoured& map, const QCPColorMapOptions& options)
{
    styleColors(map, options);
    applyContours(map, options.contours);
}

//! The map that contour() draws its lines on: it shows no colours, and no colour bar.
inline QCPColorMapOptions mapOptionsOf(const QCPContourPlotOptions& options)
{
    return { .colorBar = false,
             .name = options.name,
             .contours = { .levels = options.levels,
                           .pen = options.pen,
                           .styles = options.styles,
                           .labelFormat = options.labelFormat,
                           .labels = options.labels },
             .keyAxis = options.keyAxis,
             .valueAxis = options.valueAxis };
}

inline QCPColorMapOptions mapOptionsOf(const QCPContourFillOptions& options)
{
    return { .gradient = options.gradient,
             .dataScale = options.dataScale,
             .colorBar = options.colorBar,
             .dataRange = options.dataRange,
             .name = options.name,
             .contours = { .levels = options.levels,
                           .pen = options.pen.value_or(QPen(Qt::NoPen)),
                           .styles = options.styles,
                           .labelFormat = options.labelFormat,
                           .labels = options.labels },
             .keyAxis = options.keyAxis,
             .valueAxis = options.valueAxis };
}
} // namespace qcp::detail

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
    if (style.mathText)
        item->setMathText(*style.mathText);
}

inline void styleAnnotation(QCPItemAnnotation* item, const QCPAnnotationOptions& options)
{
    item->setConnector(options.connector);
    if (options.pen)
        item->setPen(*options.pen);
    item->setHead(options.head);
    item->setShrink(options.shrink);
    item->setTextStyle(options.textStyle);
}

inline void styleArrow(QCPItemLine* item, const QCPArrowOptions& options)
{
    if (options.pen)
        item->setPen(*options.pen);
    item->setHead(options.head);
}

template <typename Item>
void styleShape(Item* item, const QCPShapeOptions& options)
{
    if (options.pen)
        item->setPen(*options.pen);
    if (options.brush)
        item->setBrush(*options.brush);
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

//! A colour map of a grid whose shape was checked: what both forms of colorMap() end with.
inline qcp::HandleFor<QCPColorMap> mapOfGrid(QCPAxisRect& rect, std::vector<double> x,
                                             std::vector<double> y, std::vector<double> z,
                                             bool xEdges, bool yEdges,
                                             const QCPColorMapOptions& options)
{
    const qcp::HandleFor<QCPColorMap> map
        = rect.add<QCPColorMap>(keyAxisOf(rect, options), valueAxisOf(rect, options));
    if (!map)
        return map;
    map->setDataSource(
        std::make_shared<
            QCPSoADataSource2D<std::vector<double>, std::vector<double>, std::vector<double>>>(
            std::move(x), std::move(y), std::move(z), xEdges, yEdges));
    styleColorMap(*map, options);
    return map;
}

//! Error bars from \a lower to \a upper: what both forms of errorbar() end with.
inline qcp::HandleFor<QCPGraph> barsOfBounds(QCPAxisRect& rect, std::vector<double> keys,
                                             std::vector<double> values, std::vector<double> lower,
                                             std::vector<double> upper,
                                             const QCPErrorbarOptions& options)
{
    const qcp::HandleFor<QCPGraph> graph
        = rect.add<QCPGraph>(keyAxisOf(rect, options), valueAxisOf(rect, options), std::move(keys),
                             listOf(std::move(values), std::move(lower), std::move(upper)));
    if (graph)
        styleErrorbars(graph.get(), options);
    return graph;
}

inline qcp::HandleFor<QCPStreamlines> emptyStreamlines(QCPAxisRect& rect,
                                                       const QCPStreamlinesOptions& options)
{
    const qcp::HandleFor<QCPStreamlines> plot
        = rect.add<QCPStreamlines>(keyAxisOf(rect, options), valueAxisOf(rect, options));
    if (!plot)
        return plot;
    plot->setDensity(options.density);
    if (!options.name.isEmpty())
        plot->setName(options.name);
    return plot;
}

template <typename Item>
qcp::HandleFor<Item> itemBetween(QCPAxisRect& rect, QCP::Position a, QCP::Position b,
                                 const QCPShapeOptions& options)
{
    const qcp::HandleFor<Item> item = rect.add<Item>();
    if (!item)
        return item;
    item->topLeft->set(a);
    item->bottomRight->set(b);
    styleShape(item.get(), options);
    return item;
}

inline qcp::HandleFor<QCPItemStraightLine> lineThrough(QCPAxisRect& rect, QCP::Position a,
                                                       QCP::Position b,
                                                       const QCPStraightLineOptions& options)
{
    const qcp::HandleFor<QCPItemStraightLine> item = rect.add<QCPItemStraightLine>();
    if (!item)
        return item;
    item->point1->set(a);
    item->point2->set(b);
    if (options.pen)
        item->setPen(*options.pen);
    return item;
}

inline qcp::HandleFor<QCPItemSpan> spanOver(QCPAxisRect& rect, Qt::Orientation orientation,
                                            const QCPRange& range, const QCPShapeOptions& options)
{
    const qcp::HandleFor<QCPItemSpan> item = rect.add<QCPItemSpan>(orientation);
    if (!item)
        return item;
    item->setRange(range);
    if (options.pen)
        item->setBorderPen(*options.pen);
    if (options.brush)
        item->setBrush(*options.brush);
    return item;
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
    events->setData(std::move(keys), std::move(lines));
    return events;
}

struct BoxesOfSamples
{
    QVector<QCPStatisticalBoxData> boxes;
    std::vector<double> outlierKeys, outlierValues;
    std::vector<double> notchKeys, notches;
};

// One box per key that has a finite sample; a key without one gets no box.
inline BoxesOfSamples boxesOf(const std::vector<double>& keys,
                              std::vector<std::vector<double>> samplesPerKey)
{
    BoxesOfSamples made;
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        const double key = keys[i];
        const std::optional<qcp::stats::BoxStats> stats
            = qcp::stats::boxStats(std::move(samplesPerKey[i]));
        if (!stats)
            continue;
        made.boxes.append(QCPStatisticalBoxData { .key = key,
                                               .minimum = stats->minimum,
                                               .lowerQuartile = stats->lowerQuartile,
                                               .median = stats->median,
                                               .upperQuartile = stats->upperQuartile,
                                               .maximum = stats->maximum });
        made.notchKeys.push_back(key);
        made.notches.push_back(stats->notch);
        for (const double outlier : stats->outliers)
        {
            made.outlierKeys.push_back(key);
            made.outlierValues.push_back(outlier);
        }
    }
    return made;
}
} // namespace qcp::detail

/*!
  Draws \a values against \a keys on the axes \a options names: by default this rect's first bottom
  and left axes, styled by \a options.
  The data goes into the graph's data constructor, which is setData() without the call: it is
  copied, or taken as it is when a std::vector is moved in.

  A field of \a options left at its default leaves the graph's own: no pen keeps the plottable
  colour the rect gives a new graph, no name leaves an unnamed graph, no scatter style leaves a
  plain line. A pen that is set is used as it is, a plain black one included.

  Returns an empty handle when the rect has no such axis pair or the system refuses the graph, as
  add<QCPGraph>() does.
*/
template <QCPNumberRange K, QCPNumbersOnly V>
qcp::HandleFor<QCPGraph> QCPAxisRect::line(K&& keys, V&& values,
                                          const QCPLineOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPGraph> graph = add<QCPGraph>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options),
        std::forward<K>(keys), std::forward<V>(values));
    if (graph)
        qcp::detail::styleLine(graph.get(), options);
    return graph;
}

/*!
  The columns form of line(): one component per value column, as add<QCPGraph>(keys, columns) makes
  them, styled by \a options the same way.
*/
template <QCPNumberRange K, QCPColumns C>
qcp::HandleFor<QCPGraph> QCPAxisRect::line(K&& keys, C&& columns,
                                          const QCPLineOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPGraph> graph = add<QCPGraph>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options),
        std::forward<K>(keys), std::forward<C>(columns));
    if (graph)
        qcp::detail::styleLine(graph.get(), options);
    return graph;
}

template <QCPNumbersOnly V>
qcp::HandleFor<QCPGraph> QCPAxisRect::line(const QStringList& names, V&& values,
                                          const QCPLineOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const QCPHandle<QCPAxis> keyAxis = qcp::detail::keyAxisOf(*this, options);
    return line(qcp::detail::categoryKeys(keyAxis.get(), names), std::forward<V>(values), options);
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
    if (options.brush)
        fill->setBrush(*options.brush);
    fill->setBelowBrush(options.belowBrush);
    fill->setName(options.name);
    if (firstTarget == secondTarget)
        fill->moveBelow(firstTarget);
    else
        placeBelowTheLowerLine(*fill, *firstTarget, *secondTarget);
    return fill;
}

/*!
  A colour map of \a z over the grid of \a x and \a y, on the axes \a options names and styled by
  it. The ranges go through qcp::toDoubles into vectors the map takes over, and flat \a z is
  x-major, as QCPColorMap::setData reads it: z[i * y.size() + j] belongs to x[i], y[j].

  The shapes are checked here rather than in the map, which would drop a grid it cannot read with a
  bare warning and leave an empty map behind: \a x and \a y need a value each, and flat \a z needs
  x.size() * y.size() values. Anything else is misuse, reported once, and gives an empty handle.

  An empty handle also comes from add<QCPColorMap>() itself, when the rect has no axis pair to draw
  on.

  The map joins the rect's colour scale at the add, which is what makes the bar appear; the options
  then go through the map's own setters, which forward to that scale, so the gradient, the data
  scale and the range are the ones asked for. A map with \a options.colorBar false is detached from
  the scale first: it must not restyle a bar it does not show.
*/
template <QCPNumberRange X, QCPNumberRange Y, QCPNumbersOnly Z>
qcp::HandleFor<QCPColorMap> QCPAxisRect::colorMap(X&& x, Y&& y, Z&& z,
                                                   const QCPColorMapOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    std::vector<double> keys = qcp::toDoubles(std::forward<X>(x));
    std::vector<double> values = qcp::toDoubles(std::forward<Y>(y));
    std::vector<double> numbers = qcp::toDoubles(std::forward<Z>(z));
    QCP_CHECK_OR_RETURN(!keys.empty() && !values.empty(),
                        "x and y need at least one value each: a colour map is a grid",
                        qcp::HandleFor<QCPColorMap> { });
    const auto shape = qcp::algo2d::acceptedGridShape(Q_FUNC_INFO, keys, values, numbers);
    if (!shape)
        return {};
    return qcp::detail::mapOfGrid(*this, std::move(keys), std::move(values), std::move(numbers),
                                  shape->xEdges, shape->yEdges, options);
}

/*!
  The columns form of colorMap(): one column of \a z per \a x value, each of y.size() values,
  flattened x-major so that a column is a column of the map. The flattening is the only place that
  knows which shape is wrong, so each mismatch is named on its own: ragged columns, a column length
  other than y.size(), a column count other than x.size(). Each is misuse, reported once, and gives
  an empty handle.
*/
template <QCPNumberRange X, QCPNumberRange Y, QCPColumns Z>
qcp::HandleFor<QCPColorMap> QCPAxisRect::colorMap(X&& x, Y&& y, Z&& z,
                                                   const QCPColorMapOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    std::vector<double> keys = qcp::toDoubles(std::forward<X>(x));
    std::vector<double> values = qcp::toDoubles(std::forward<Y>(y));
    std::vector<double> flat;
    std::size_t rows = 0;
    std::size_t columns = 0;
    for (const auto& column : qcp::columns(std::as_const(z)))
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
    return qcp::detail::mapOfGrid(*this, std::move(keys), std::move(values), std::move(flat),
                                  xEdges, yEdges, options);
}

/*!
  Contour lines of the grid (\a x, \a y, \a z), drawn as \a options asks for: a colour map without
  its colours or colour bar. \a z is flat or in columns, as for colorMap().
*/
template <QCPNumberRange X, QCPNumberRange Y, typename Z>
    requires QCPNumbersOnly<Z> || QCPColumns<Z>
qcp::HandleFor<QCPColorMap> QCPAxisRect::contour(X&& x, Y&& y, Z&& z,
                                                 const QCPContourPlotOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    QCP_CHECK_OR_RETURN(options.levels.active(), "contour needs at least one level", { });
    const qcp::HandleFor<QCPColorMap> map
        = colorMap(std::forward<X>(x), std::forward<Y>(y), std::forward<Z>(z),
                   qcp::detail::mapOptionsOf(options));
    if (map)
        map->setImageVisible(false);
    return map;
}

/*!
  The areas between the levels of the grid (\a x, \a y, \a z), each in one colour, as \a options asks for. \a z is
  flat or in columns, as for colorMap().
*/
template <QCPNumberRange X, QCPNumberRange Y, typename Z>
    requires QCPNumbersOnly<Z> || QCPColumns<Z>
qcp::HandleFor<QCPColorMap> QCPAxisRect::contourf(X&& x, Y&& y, Z&& z,
                                                  const QCPContourFillOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    QCP_CHECK_OR_RETURN(options.levels.active(), "contourf needs at least one level", { });
    const qcp::HandleFor<QCPColorMap> map
        = colorMap(std::forward<X>(x), std::forward<Y>(y), std::forward<Z>(z),
                   qcp::detail::mapOptionsOf(options));
    if (!map)
        return map;
    qcp::detail::fillContours(*map, options);
    return map;
}

/*!
  The values \a z at the points (\a x, \a y), which lie anywhere: each triangle between them in the colour of its
  mean. \a triangles names the corners of each triangle; without them they are the Delaunay ones.
*/
template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly Z>
qcp::HandleFor<QCPTriangleMap> QCPAxisRect::tripcolor(X&& x, Y&& y, Z&& z, const QCPColorMapOptions& options,
                                                      std::vector<std::array<int, 3>> triangles)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    std::vector<double> keys = qcp::toDoubles(std::forward<X>(x));
    std::vector<double> values = qcp::toDoubles(std::forward<Y>(y));
    std::vector<double> numbers = qcp::toDoubles(std::forward<Z>(z));
    const char* mistake = QCPTriangleData::mistakeIn(keys.size(), values.size(), numbers.size(), triangles);
    QCP_CHECK_OR_RETURN(!mistake, mistake, { });
    const qcp::HandleFor<QCPTriangleMap> map = add<QCPTriangleMap>(qcp::detail::keyAxisOf(*this, options),
                                                                   qcp::detail::valueAxisOf(*this, options));
    if (!map)
        return map;
    map->setData(std::move(keys), std::move(values), std::move(numbers), std::move(triangles));
    qcp::detail::styleColorMap(*map, options);
    return map;
}

/*!
  Contour lines of the values \a z at the points (\a x, \a y), which lie anywhere. \a triangles is as for tripcolor().
*/
template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly Z>
qcp::HandleFor<QCPTriangleMap> QCPAxisRect::tricontour(X&& x, Y&& y, Z&& z, const QCPContourPlotOptions& options,
                                                       std::vector<std::array<int, 3>> triangles)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    QCP_CHECK_OR_RETURN(options.levels.active(), "tricontour needs at least one level", { });
    const qcp::HandleFor<QCPTriangleMap> map
        = tripcolor(std::forward<X>(x), std::forward<Y>(y), std::forward<Z>(z), qcp::detail::mapOptionsOf(options),
                    std::move(triangles));
    if (map)
        map->setImageVisible(false);
    return map;
}

/*!
  The areas between levels of the values \a z at the points (\a x, \a y), which lie anywhere. \a triangles is as for
  tripcolor().
*/
template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly Z>
qcp::HandleFor<QCPTriangleMap> QCPAxisRect::tricontourf(X&& x, Y&& y, Z&& z, const QCPContourFillOptions& options,
                                                        std::vector<std::array<int, 3>> triangles)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    QCP_CHECK_OR_RETURN(options.levels.active(), "tricontourf needs at least one level", { });
    const qcp::HandleFor<QCPTriangleMap> map
        = tripcolor(std::forward<X>(x), std::forward<Y>(y), std::forward<Z>(z), qcp::detail::mapOptionsOf(options),
                    std::move(triangles));
    if (map)
        qcp::detail::fillContours(*map, options);
    return map;
}

/*!
  A text item at \a at, carrying \a text. \a at names its own space (data coordinates, pixels, a
  ratio of this rect, ...), and \a style is the same QCPTextStyle the drawing context takes.

  Every style field is applied, whatever its value, but two: a colour that is not valid leaves the
  item's own, which is the colour the plot's theme gives a plain annotation, and a \a mathText that
  is not set leaves the item's, which typesets formulas.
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
    return qcp::detail::itemBetween<QCPItemEllipse>(*this, a, b, options);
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
    qcp::detail::styleShape(item.get(), options);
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
  the bottom and the top of the value ratio: the line spans the rect on any value scale.
*/
inline qcp::HandleFor<QCPItemStraightLine>
QCPAxisRect::axvline(double key, const QCPStraightLineOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return qcp::detail::lineThrough(*this, QCP::DataXRatioY { key, 0 }, QCP::DataXRatioY { key, 1 },
                                    options);
}

/*!
  The line through \a value across the whole rect: axvline() turned about, its points on the key
  ratio's ends.
*/
inline qcp::HandleFor<QCPItemStraightLine>
QCPAxisRect::axhline(double value, const QCPStraightLineOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return qcp::detail::lineThrough(*this, QCP::RatioXDataY { 0, value },
                                    QCP::RatioXDataY { 1, value }, options);
}

/*!
  The band between \a lower and \a upper keys, over the whole height of the rect. The order of the
  two does not matter: the range is normalised.
*/
inline qcp::HandleFor<QCPItemSpan> QCPAxisRect::axvspan(double lower, double upper,
                                                       const QCPShapeOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return qcp::detail::spanOver(*this, Qt::Vertical, QCPRange(lower, upper), options);
}

/*!
  The band between \a lower and \a upper values, over the whole width of the rect.
*/
inline qcp::HandleFor<QCPItemSpan> QCPAxisRect::axhspan(double lower, double upper,
                                                       const QCPShapeOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return qcp::detail::spanOver(*this, Qt::Horizontal, QCPRange(lower, upper), options);
}

/*!
  The rectangle between the corners \a a and \b, each in its own space, styled by \a options.
*/
inline qcp::HandleFor<QCPItemRect> QCPAxisRect::rect(QCP::Position a, QCP::Position b,
                                                    const QCPShapeOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return qcp::detail::itemBetween<QCPItemRect>(*this, a, b, options);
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
  How QCPAxisRect::crosshair() makes its item: what the lines snap to (empty: they follow the mouse), whether the
  coordinates are written, and the pen, the theme's foreground when unset.
*/
struct QCP_LIB_DECL QCPCrosshairOptions
{
    QCPHandle<QCPPlottable> plottable = { };
    bool label = true;
    std::optional<QPen> pen = std::nullopt;
};

inline QCPItemOps<QCPItemCrosshair, void> QCPAxisRect::crosshair()
{
    return crosshair(QCPCrosshairOptions { });
}

inline QCPItemOps<QCPItemCrosshair, void> QCPAxisRect::crosshair(const QCPCrosshairOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const QCPItemOps<QCPItemCrosshair, void> item = add<QCPItemCrosshair>();
    if (!item)
        return item;
    item->setPlottable(options.plottable);
    item->setLabelVisible(options.label);
    if (options.pen)
        item->setPen(*options.pen);
    return item;
}

/*!
  How QCPAxisRect::tracer() styles the tracer it makes: its appearance, its size, and its pen and
  brush. The defaults are the item's own, and a pen or brush left unset keeps it.
*/
struct QCPTracerOptions
{
    QCPItemTracer::TracerStyle style = QCPItemTracer::tsCrosshair;
    QCP::PixelLength size = QCP::PixelLength { 6 };
    std::optional<QPen> pen = std::nullopt;
    std::optional<QBrush> brush = std::nullopt;
};

namespace qcp::detail
{
inline void styleTracer(QCPItemTracer* item, const QCPTracerOptions& options)
{
    item->setStyle(options.style);
    item->setSize(options.size);
    if (options.pen)
        item->setPen(*options.pen);
    if (options.brush)
        item->setBrush(*options.brush);
}

//! What tracer() of an axis rect and of a polar area do. \a foreign is the refusal of a target
//! elsewhere.
template <typename Area>
qcp::HandleFor<QCPItemTracer> tracerOn(Area& area, const QCPHandle<QCPPlottable>& targetHandle,
                                       double key, const QCPTracerOptions& options,
                                       const char* foreign)
{
    QCPPlottable* const target
        = targetHandle.read("a tracer needs a target", "the target handle is dead").live();
    if (!target)
        return { };
    QCP_CHECK_OR_RETURN(target->followedColumns() > 0,
                        "a tracer follows a QCPGraph, a QCPCurve or a QCPPolarGraph", { });
    QCP_CHECK_OR_RETURN(target->area() && target->area().get() == &area, foreign, { });
    const qcp::HandleFor<QCPItemTracer> item = area.template add<QCPItemTracer>();
    if (!item)
        return item;
    item->follow(targetHandle);
    item->setKey(key);
    styleTracer(item.get(), options);
    return item;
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
    const qcp::MisuseSite site(std::source_location::current());
    return qcp::detail::tracerOn(*this, targetHandle, key, options,
                                 "the tracer's target must be on this rect");
}

/*!
  Bars of \a values at \a keys, one bar per pair, styled by \a options. Returns an empty handle
  as add<QCPBars>() does.
*/
template <QCPNumberRange K, QCPNumbersOnly V>
qcp::HandleFor<QCPBars> QCPAxisRect::bar(K&& keys, V&& values, const QCPBarOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPBars> bars = add<QCPBars>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options),
        std::forward<K>(keys), std::forward<V>(values));
    if (bars)
        qcp::detail::styleBars(bars.get(), options);
    return bars;
}

/*!
  Bars of \a values at the category \a names, one bar per name at its index on the category axis,
  styled by \a options. Unknown names are added to the axis at the end.
*/
template <QCPNumbersOnly V>
qcp::HandleFor<QCPBars> QCPAxisRect::bar(const QStringList& names, V&& values,
                                        const QCPBarOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const QCPHandle<QCPAxis> keyAxis = qcp::detail::keyAxisOf(*this, options);
    return bar(qcp::detail::categoryKeys(keyAxis.get(), names), std::forward<V>(values), options);
}

/*!
  Markers of \a values at \a keys, styled by \a options: the graph draws no line, only the
  markers of its scatter style, in the pen \a options names or the graph's own.
*/
template <QCPNumberRange K, QCPNumbersOnly V>
qcp::HandleFor<QCPGraph> QCPAxisRect::scatter(K&& keys, V&& values,
                                             const QCPScatterOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPGraph> graph = add<QCPGraph>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options),
        std::forward<K>(keys), std::forward<V>(values));
    if (graph)
        qcp::detail::styleScatter(graph.get(), options);
    return graph;
}

/*!
  Markers of \a values at the category \a names, one marker per name at its index on the category
  axis, styled by \a options. Unknown names are added to the axis at the end.
*/
template <QCPNumbersOnly V>
qcp::HandleFor<QCPGraph> QCPAxisRect::scatter(const QStringList& names, V&& values,
                                             const QCPScatterOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const QCPHandle<QCPAxis> keyAxis = qcp::detail::keyAxisOf(*this, options);
    return scatter(qcp::detail::categoryKeys(keyAxis.get(), names), std::forward<V>(values),
                   options);
}

/*!
  A marker on a stem for each of \a values at \a keys, styled by \a options.
*/
template <QCPNumberRange K, QCPNumbersOnly V>
qcp::HandleFor<QCPGraph> QCPAxisRect::stem(K&& keys, V&& values, const QCPStemOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const qcp::HandleFor<QCPGraph> graph
        = scatter(std::forward<K>(keys), std::forward<V>(values),
                  { .scatterStyle = options.scatterStyle, .pen = options.pen, .name = options.name,
                    .keyAxis = options.keyAxis, .valueAxis = options.valueAxis });
    if (!graph)
        return graph;
    graph->setLineStyle(QCPGraph::lsImpulse);
    graph->setBaseline(options.baseline);
    return graph;
}

/*!
  How densely the points (\a x, \a y) lie: a Gaussian at each, as scipy's gaussian_kde adds them, shown as contourf()
  or contour() shows a grid. The density of all the plane is 1. Points that are not finite do not count.
*/
template <QCPNumbersOnly X, QCPNumbersOnly Y>
qcp::HandleFor<QCPColorMap> QCPAxisRect::kde(X&& x, Y&& y, const QCPKdeOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const std::vector<double> keys = qcp::toDoubles(std::forward<X>(x));
    const std::vector<double> values = qcp::toDoubles(std::forward<Y>(y));
    QCP_CHECK_OR_RETURN(keys.size() == values.size(), "kde needs one y per x", { });
    QCP_CHECK_OR_RETURN(!options.bandwidth || (std::isfinite(*options.bandwidth) && *options.bandwidth > 0),
                        "a bandwidth must be finite and positive", { });
    QCP_CHECK_OR_RETURN(options.cells >= 2 && options.cells <= 2048, "kde takes 2 to 2048 cells", { });
    qcp::stats::Density2D density = qcp::stats::density2D(keys, values, options.bandwidth, options.cells);
    QCP_CHECK_OR_RETURN(!density.z.empty(), "kde needs three points that do not lie on one line", { });
    if (options.filled)
        return contourf(std::move(density.x), std::move(density.y), std::move(density.z),
                        { .levels = options.levels, .gradient = options.gradient, .colorBar = options.colorBar,
                          .pen = options.pen, .name = options.name, .keyAxis = options.keyAxis,
                          .valueAxis = options.valueAxis });
    return contour(std::move(density.x), std::move(density.y), std::move(density.z),
                   { .levels = options.levels, .pen = options.pen, .name = options.name, .keyAxis = options.keyAxis,
                     .valueAxis = options.valueAxis });
}

/*!
  Error bars of \a errors either side of \a values at \a keys: each bar runs from value - error to
  value + error. The graph holds the value and both bounds as its three columns, and the bars are
  drawn between the two bounds through setComponentErrorBars(). A value and an error of a different
  count are misuse: one report and an empty handle.
*/
template <QCPNumberRange K, QCPNumbersOnly V, QCPNumbersOnly E>
qcp::HandleFor<QCPGraph> QCPAxisRect::errorbar(K&& keys, V&& values, E&& errors,
                                              const QCPErrorbarOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    std::vector<double> value = qcp::toDoubles(std::forward<V>(values));
    std::vector<double> error = qcp::toDoubles(std::forward<E>(errors));
    QCP_CHECK_OR_RETURN(error.size() == value.size(),
                        "each value needs one error: the errors and values differ in length",
                        qcp::HandleFor<QCPGraph> { });
    std::vector<double> lower(value.size());
    std::ranges::transform(value, error, lower.begin(), std::minus<> {});
    std::ranges::transform(value, error, error.begin(), std::plus<> {});
    return qcp::detail::barsOfBounds(*this, qcp::toDoubles(std::forward<K>(keys)), std::move(value),
                                     std::move(lower), std::move(error), options);
}

/*!
  Error bars at \a keys from \a lower to \a upper, around \a values, styled by \a options. Each
  bound is a value of its own, as the bars are drawn between them. Bounds of a count other than the
  values' are misuse: one report and an empty handle.
*/
template <QCPNumberRange K, QCPNumbersOnly V, QCPNumbersOnly L, QCPNumbersOnly U>
qcp::HandleFor<QCPGraph> QCPAxisRect::errorbar(K&& keys, V&& values, L&& lower,
                                              U&& upper, const QCPErrorbarOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    std::vector<double> value = qcp::toDoubles(std::forward<V>(values));
    std::vector<double> low = qcp::toDoubles(std::forward<L>(lower));
    std::vector<double> high = qcp::toDoubles(std::forward<U>(upper));
    QCP_CHECK_OR_RETURN(low.size() == value.size() && high.size() == value.size(),
                        "each bound needs one value per point", qcp::HandleFor<QCPGraph> { });
    return qcp::detail::barsOfBounds(*this, qcp::toDoubles(std::forward<K>(keys)), std::move(value),
                                     std::move(low), std::move(high), options);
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
    histogram->setNormalization(options.normalization);
    histogram->setFixedRange(options.range);
    if (std::vector<double> values = qcp::stats::finiteValues(qcp::toDoubles(samples)); !values.empty())
        histogram->setData(std::move(values));
    qcp::detail::styleHist(histogram.get(), options);
    return histogram;
}

/*!
  One box per key from its samples, styled by \a options: the quartiles, whiskers at the most
  extreme samples within 1.5 IQR of the box, and the samples beyond them as outliers. A key with no
  finite sample gets no box. \a samplesPerKey needs one list of samples per key, or the call is
  misuse: one report and an empty handle.
*/
template <QCPNumberRange K, QCPColumns S>
qcp::HandleFor<QCPStatisticalBox> QCPAxisRect::boxplot(K&& keys, S&& samplesPerKey,
                                                      const QCPBoxOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const std::vector<double> keyValues = qcp::toDoubles(std::forward<K>(keys));
    auto samples = qcp::detail::toColumnsOfDoubles(std::forward<S>(samplesPerKey));
    QCP_CHECK_OR_RETURN(samples.size() == keyValues.size(),
                        "boxplot needs one list of samples per key",
                        qcp::HandleFor<QCPStatisticalBox> { });
    const qcp::HandleFor<QCPStatisticalBox> box
        = add<QCPStatisticalBox>(qcp::detail::keyAxisOf(*this, options),
                                 qcp::detail::valueAxisOf(*this, options));
    if (!box)
        return box;
    qcp::detail::BoxesOfSamples made = qcp::detail::boxesOf(keyValues, std::move(samples));
    box->setData(made.boxes);
    box->setOutliers(std::move(made.outlierKeys), std::move(made.outlierValues));
    if (options.notch)
        box->setNotches(std::move(made.notchKeys), std::move(made.notches));
    qcp::detail::styleBoxes(box.get(), options);
    return box;
}

/*!
  One box per category \a name from its samples, at the name's index on the category axis.
  Unknown names are added to the axis at the end.
*/
template <QCPColumns S>
qcp::HandleFor<QCPStatisticalBox> QCPAxisRect::boxplot(const QStringList& names, S&& samplesPerKey,
                                                      const QCPBoxOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const QCPHandle<QCPAxis> keyAxis = qcp::detail::keyAxisOf(*this, options);
    return boxplot(qcp::detail::categoryKeys(keyAxis.get(), names), std::forward<S>(samplesPerKey),
                   options);
}

/*!
  One box per key from the five statistics as they are: the minimum, the lower quartile, the median,
  the upper quartile and the maximum, styled by \a options. Each list needs one value per key.
*/
template <QCPNumberRange K, QCPNumbersOnly MN, QCPNumbersOnly LQ, QCPNumbersOnly MD,
          QCPNumbersOnly UQ, QCPNumbersOnly MX>
qcp::HandleFor<QCPStatisticalBox> QCPAxisRect::boxplot(K&& keys, MN&& minimum,
                                                      LQ&& lowerQuartile, MD&& median,
                                                      UQ&& upperQuartile, MX&& maximum,
                                                      const QCPBoxOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    QCP_CHECK_OR_RETURN(!options.notch, "a notch needs the samples: give their lists, or call setNotches()",
                        qcp::HandleFor<QCPStatisticalBox> { });
    const qcp::HandleFor<QCPStatisticalBox> box = add<QCPStatisticalBox>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options),
        std::forward<K>(keys), std::forward<MN>(minimum), std::forward<LQ>(lowerQuartile),
        std::forward<MD>(median), std::forward<UQ>(upperQuartile), std::forward<MX>(maximum));
    if (box)
        qcp::detail::styleBoxes(box.get(), options);
    return box;
}

/*!
  Stacked areas of \a columns over \a keys, with the default names and zero baseline:
  stack(keys, columns, {}).
*/
template <QCPNumberRange K, QCPColumns C>
qcp::HandleFor<QCPStackedAreas> QCPAxisRect::stack(K&& keys, C&& columns)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return stack(std::forward<K>(keys), std::forward<C>(columns), QCPStackOptions { });
}

/*!
  Stacked areas of \a columns over \a keys, one area per column, with the names and baseline
  \a options names.
*/
template <QCPNumberRange K, QCPColumns C>
qcp::HandleFor<QCPStackedAreas> QCPAxisRect::stack(K&& keys, C&& columns,
                                                   const QCPStackOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const qcp::HandleFor<QCPStackedAreas> plot = add<QCPStackedAreas>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options));
    if (!plot)
        return plot;
    plot->setData(std::forward<K>(keys), std::forward<C>(columns));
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
qcp::HandleFor<QCPStreamlines> QCPAxisRect::streamlines(X&& x, Y&& y, U&& u,
                                                        V&& v,
                                                        const QCPStreamlinesOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    std::vector<double> xs = qcp::toDoubles(std::forward<X>(x));
    std::vector<double> ys = qcp::toDoubles(std::forward<Y>(y));
    std::vector<double> us = qcp::toDoubles(std::forward<U>(u));
    std::vector<double> vs = qcp::toDoubles(std::forward<V>(v));
    QCP_CHECK_OR_RETURN((xs.empty() && ys.empty() && us.empty() && vs.empty())
                            || (!xs.empty() && !ys.empty()
                                && us.size() == xs.size() * ys.size()
                                && vs.size() == xs.size() * ys.size()),
                        "u and v need one value per grid point: x.size() * y.size()", { });
    const qcp::HandleFor<QCPStreamlines> plot = qcp::detail::emptyStreamlines(*this, options);
    if (!plot)
        return plot;
    plot->setData(std::move(xs), std::move(ys), std::move(us), std::move(vs));
    return plot;
}

inline qcp::HandleFor<QCPStreamlines> QCPAxisRect::streamlines(
    std::shared_ptr<const QCPDataSource2D> u, std::shared_ptr<const QCPDataSource2D> v,
    const QCPStreamlinesOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    QCP_CHECK_OR_RETURN(u && v, "streamlines need both a u and a v field source", { });
    QCP_CHECK_OR_RETURN(u->xSize() == v->xSize() && u->ySize() == v->ySize()
                            && u->yIs2D() == v->yIs2D(),
                        "u and v need the same grid", { });
    const qcp::HandleFor<QCPStreamlines> plot = qcp::detail::emptyStreamlines(*this, options);
    if (!plot)
        return plot;
    plot->setDataSource(std::move(u), std::move(v));
    return plot;
}

/*!
  A vector field of arrows (\a u, \a v) at (\a x, \a y) with the default scale, pivot and colour:
  quiver(x, y, u, v, {}).
*/
template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly U, QCPNumbersOnly W>
qcp::HandleFor<QCPVectorField> QCPAxisRect::quiver(X&& x, Y&& y, U&& u, W&& v)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return quiver(std::forward<X>(x), std::forward<Y>(y), std::forward<U>(u), std::forward<W>(v),
                  QCPVectorFieldOptions { });
}

/*!
  A vector field of arrows (\a u, \a v) at (\a x, \a y), scaled and coloured by \a options.
*/
template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly U, QCPNumbersOnly W>
qcp::HandleFor<QCPVectorField> QCPAxisRect::quiver(X&& x, Y&& y, U&& u, W&& v,
                                                   const QCPVectorFieldOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    std::vector<double> keys = qcp::toDoubles(std::forward<X>(x));
    std::vector<double> values = qcp::toDoubles(std::forward<Y>(y));
    std::vector<double> us = qcp::toDoubles(std::forward<U>(u));
    std::vector<double> vs = qcp::toDoubles(std::forward<W>(v));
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
    if (options.gradient)
        field->setGradient(*options.gradient);
    if (!options.name.isEmpty())
        field->setName(options.name);
    field->setData(std::move(keys), std::move(values), std::move(us), std::move(vs));
    if (options.colorByLength)
        field->rescaleDataRange();
    return field;
}

template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly U, QCPNumbersOnly W>
qcp::HandleFor<QCPVectorField> QCPAxisRect::barbs(X&& x, Y&& y, U&& u, W&& v)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return barbs(std::forward<X>(x), std::forward<Y>(y), std::forward<U>(u), std::forward<W>(v), QCPBarbOptions { });
}

template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly U, QCPNumbersOnly W>
qcp::HandleFor<QCPVectorField> QCPAxisRect::barbs(X&& x, Y&& y, U&& u, W&& v, const QCPBarbOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    QCP_CHECK_OR_RETURN(std::isfinite(options.length.px) && options.length.px > 0.0,
                        "a barb has a finite length above 0", { });
    const qcp::HandleFor<QCPVectorField> field
        = quiver(std::forward<X>(x), std::forward<Y>(y), std::forward<U>(u), std::forward<W>(v),
                 { .pivot = options.pivot, .colorByLength = options.colorByLength, .gradient = options.gradient,
                   .name = options.name, .keyAxis = options.keyAxis, .valueAxis = options.valueAxis });
    if (!field)
        return field;
    field->setShape(QCPVectorField::Shape::Barb);
    field->setBarbLength(options.length);
    if (options.pen)
        field->setPen(*options.pen);
    return field;
}

/*!
  Violins of \a keys from one list of samples per key, styled by \a options. A key without a
  finite sample gets no violin; mismatched key and sample counts are misuse and add nothing.
*/
template <QCPNumberRange K, QCPColumns S>
qcp::HandleFor<QCPViolin> QCPAxisRect::violin(K&& keys, S&& samplesPerKey,
                                              const QCPViolinOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    std::vector<double> keyValues = qcp::toDoubles(std::forward<K>(keys));
    auto samples = qcp::detail::toColumnsOfDoubles(std::forward<S>(samplesPerKey));
    QCP_CHECK_OR_RETURN(samples.size() == keyValues.size(),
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
    plot->setMean(options.mean);
    plot->setExtrema(options.extrema);
    plot->setBandwidth(options.bandwidth);
    if (!options.name.isEmpty())
        plot->setName(options.name);
    plot->setData(std::move(keyValues), std::move(samples));
    return plot;
}

/*!
  Hexagonal bins of \a x and \a y, coloured by count or by the mean of \a options.values, with
  \a options.columns hexagon columns across the key extent of the data.
*/
template <QCPNumberRange X, QCPNumbersOnly Y>
qcp::HandleFor<QCPHexbin> QCPAxisRect::hexbin(X&& x, Y&& y)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return hexbin(std::forward<X>(x), std::forward<Y>(y), QCPHexbinOptions { });
}

template <QCPNumberRange X, QCPNumbersOnly Y>
qcp::HandleFor<QCPHexbin> QCPAxisRect::hexbin(X&& x, Y&& y,
                                               const QCPHexbinOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    std::vector<double> keys = qcp::toDoubles(std::forward<X>(x));
    std::vector<double> values = qcp::toDoubles(std::forward<Y>(y));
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
    plot->setReduce(options.reduce);
    if (options.gradient)
        plot->setGradient(*options.gradient);
    if (!options.name.isEmpty())
        plot->setName(options.name);
    if (options.values)
        plot->setData(std::move(keys), std::move(values), *options.values);
    else
        plot->setData(std::move(keys), std::move(values));
    plot->rescaleDataRange();
    return plot;
}

/*!
  One violin per category \a name from its samples, at the name's index on the category axis.
  Unknown names are added to the axis at the end.
*/
template <QCPColumns S>
qcp::HandleFor<QCPViolin> QCPAxisRect::violin(const QStringList& names, S&& samplesPerKey,
                                              const QCPViolinOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const QCPHandle<QCPAxis> keyAxis = qcp::detail::keyAxisOf(*this, options);
    return violin(qcp::detail::categoryKeys(keyAxis.get(), names), std::forward<S>(samplesPerKey),
                  options);
}

/*!
  Bubbles of \a sizes at (\a x, \a y) with the default colour and diameters:
  bubbles(x, y, sizes, {}).
*/
template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly S>
qcp::HandleFor<QCPBubbles> QCPAxisRect::bubbles(X&& x, Y&& y, S&& sizes)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return bubbles(std::forward<X>(x), std::forward<Y>(y), std::forward<S>(sizes),
                   QCPBubbleOptions { });
}

/*!
  Bubbles of \a sizes at (\a x, \a y), coloured by \a options.values when given, between
  \a options.diameters, on the axes \a options names.
*/
template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly S>
qcp::HandleFor<QCPBubbles> QCPAxisRect::bubbles(X&& x, Y&& y, S&& sizes,
                                                const QCPBubbleOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    const qcp::MisuseSite site(std::source_location::current());
    return qcp::detail::bubblesOf(
        [&]
        {
            return add<QCPBubbles>(qcp::detail::keyAxisOf(*this, options),
                                   qcp::detail::valueAxisOf(*this, options));
        },
        qcp::toDoubles(std::forward<X>(x)), qcp::toDoubles(std::forward<Y>(y)),
        qcp::toDoubles(std::forward<S>(sizes)), options);
}

/*!
  Event ticks of one row of times per line, each row on the offset \a options names (0, 1, 2...
  when no offsets are given), styled by \a options.
*/
template <QCPColumns C>
qcp::HandleFor<QCPEvents> QCPAxisRect::events(C&& timesPerRow, const QCPEventsOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return qcp::detail::eventsFromColumns(
        *this, qcp::detail::toColumnsOfDoubles(std::forward<C>(timesPerRow)), options);
}

/*!
  The one-line form of events(): one row of times on the line offset 0 (or options.offsets' first).
*/
template <QCPNumbersOnly T>
qcp::HandleFor<QCPEvents> QCPAxisRect::events(T&& times, const QCPEventsOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return qcp::detail::eventsFromColumns(
        *this, qcp::detail::listOf(qcp::toDoubles(std::forward<T>(times))), options);
}

/*!
  The curve through \a t, \a keys and \a values, styled by \a options as line() styles a graph.
*/
template <QCPNumberRange T, QCPNumberRange K, QCPNumbersOnly V>
qcp::HandleFor<QCPCurve> QCPAxisRect::curve(T&& t, K&& keys, V&& values,
                                           const QCPLineOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPCurve> curve = add<QCPCurve>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options),
        std::forward<T>(t), std::forward<K>(keys), std::forward<V>(values));
    if (curve)
        qcp::detail::styleLine(curve.get(), options);
    return curve;
}

/*!
  The candles of \a open, \a high, \a low and \a close at \a keys with the default style, width and
  name: candlestick(keys, open, high, low, close, {}).
*/
template <QCPNumberRange K, QCPNumbersOnly O, QCPNumbersOnly H, QCPNumbersOnly L, QCPNumbersOnly C>
qcp::HandleFor<QCPFinancial> QCPAxisRect::candlestick(K&& keys, O&& open, H&& high,
                                                     L&& low, C&& close)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return candlestick(std::forward<K>(keys), std::forward<O>(open), std::forward<H>(high),
                       std::forward<L>(low), std::forward<C>(close), QCPCandlestickOptions { });
}

/*!
  The candles of \a open, \a high, \a low and \a close at \a keys, one per key, styled by
  \a options.
*/
template <QCPNumberRange K, QCPNumbersOnly O, QCPNumbersOnly H, QCPNumbersOnly L, QCPNumbersOnly C>
qcp::HandleFor<QCPFinancial> QCPAxisRect::candlestick(K&& keys, O&& open, H&& high,
                                                     L&& low, C&& close,
                                                     const QCPCandlestickOptions& options)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    const qcp::HandleFor<QCPFinancial> candles = add<QCPFinancial>(
        qcp::detail::keyAxisOf(*this, options), qcp::detail::valueAxisOf(*this, options),
        std::forward<K>(keys), std::forward<O>(open), std::forward<H>(high), std::forward<L>(low),
        std::forward<C>(close));
    if (candles)
        qcp::detail::styleCandles(candles.get(), options);
    return candles;
}

#endif // QCP_LAYOUTELEMENT_AXISRECT_SHORTCUTS_H
