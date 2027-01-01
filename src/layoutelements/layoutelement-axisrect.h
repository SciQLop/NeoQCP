/***************************************************************************
**                                                                        **
**  QCustomPlot, an easy to use, modern plotting widget for Qt            **
**  Copyright (C) 2011-2022 Emanuel Eichhammer                            **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
**  This program is distributed in the hope that it will be useful,       **
**  but WITHOUT ANY WARRANTY; without even the implied warranty of        **
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         **
**  GNU General Public License for more details.                          **
**                                                                        **
**  You should have received a copy of the GNU General Public License     **
**  along with this program.  If not, see http://www.gnu.org/licenses/.   **
**                                                                        **
****************************************************************************
**           Author: Emanuel Eichhammer                                   **
**  Website/Contact: https://www.qcustomplot.com/                         **
**             Date: 06.11.22                                             **
**          Version: 2.1.1                                                **
****************************************************************************/

#ifndef QCP_LAYOUTELEMENT_AXISRECT_H
#define QCP_LAYOUTELEMENT_AXISRECT_H

#include "../axis/axis.h"
#include "../colorgradient.h"
#include "../coords.h"
#include "../global.h"
#include "../handle-fwd.h"
#include "../items/connector.h"
#include "../lineending.h"
#include "../painting/contour-overlay.h"
#include "../painting/draw-context.h"
#include "../scatterstyle.h"
#include "area.h"
#include "layoutelement-textelement.h"
#include <QStringList>
#include <concepts>
#include <ranges>
#include <memory>
#include <optional>
#include <tuple>
#include <vector>

namespace qcp
{
// The first argument of QCPAxisRect::add<T>() is an axis pair when it converts to QCPAxis*: the
// two-axis overload must take that call, not the data pack (a handle converts).
template <typename... Args>
concept FirstArgumentIsNotAnAxis = sizeof...(Args) == 0
    || !std::convertible_to<std::tuple_element_t<0, std::tuple<Args...>>, QCPAxis*>;
} // namespace qcp

class QCPPainter;
class QCustomPlot;
class QCPAxis;
class QCPPlottable;
class QCPGraph;
class QCPItem;
class QCPItemEllipse;
class QCPItemText;
class QCPColorScale;
class QCPTextElement;
class QCPColorMap;
class QCPFillBetween;
class QCPBars;
class QCPFinancial;
struct QCPCandlestickOptions;
struct QCPTracerOptions;
class QCPCurve;
class QCPHistogram;
class QCPStatisticalBox;
class QCPStackedAreas;
struct QCPStackOptions;
class QCPEvents;
struct QCPEventsOptions;
class QCPLegend;
class QCPBubbles;
class QCPHexbin;
class QCPTriangleMap;
struct QCPBubbleOptions;
struct QCPHexbinOptions;
class QCPViolin;
struct QCPViolinOptions;
class QCPVectorField;
struct QCPVectorFieldOptions;
struct QCPBarbOptions;
class QCPDataSource2D;
class QCPStreamlines;
class QCPItemAnnotation;
class QCPItemZoomIndicator;
class QCPItemCrosshair;
struct QCPCrosshairOptions;
class QCPItemStraightLine;
class QCPItemSpan;
class QCPItemRect;
class QCPItemLine;
class QCPItemTracer;

namespace qcp::detail
{
// How a rect's owners take it down, and how its destructor takes its insets down: everything it
// draws first, then the rects, with a check of the plot between every step, since a slot may delete
// it.
bool dropElement(const QPointer<QCustomPlot>& plot, QCPLayoutElement* element);
bool dropRect(const QPointer<QCustomPlot>& plot, QCPAxisRect& rect);
bool dropInsetChildren(const QPointer<QCustomPlot>& plot, QCPArea& area);
} // namespace qcp::detail

/*!
  How QCPAxisRect::setFrame() draws its frame. A field left \c true leaves what the axes already
  have; a \c false one takes that part of the frame away.

  \a ticks false takes the ticks and their labels away from the four axes: it calls setTicks(false),
  which stops both being drawn while \c tickLabels() keeps reading true. \a grid false hides their
  grids.
*/
struct QCPFrameOptions
{
    bool ticks = true;
    bool grid = true;
};

/*!
  How QCPAxisRect::line() styles the graph it makes, and which axes it uses: the graph setters a
  one-call line needs, and its two axes. Each field is named after the setter it feeds, so a
  designated initialiser list reads as the setters it replaces. A field left at its default leaves
  the graph's own: no pen keeps the plottable colour the rect's cycle gives a new graph, no width
  the pen's own, no name an unnamed graph, no scatter style a plain line. A pen that is set is used
  as it is, a plain \c Qt::black one included; \c Qt::NoPen draws the markers of \a scatterStyle
  only.
*/
struct QCPLineOptions
{
    std::optional<QPen> pen = std::nullopt;
    //! The pen width, colours kept: a line that takes its colour from the cycle stays on it.
    std::optional<QCP::PixelLength> width = std::nullopt;
    QString name = { };
    QCPScatterStyle scatterStyle = { };
    //! The key axis of the line; empty keeps the rect's bottom axis. Must be one of this rect's axes.
    QCPHandle<QCPAxis> keyAxis = { };
    //! The value axis of the line; empty keeps the rect's left axis. Must be one of this rect's axes.
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::fillBetween() styles the fill it makes: the brush of the side where the first
  line is above the second, the brush of the side where it is below, which components of each line
  bound the band, and its name in the legend.

  \a brush unset keeps the fill's own, the translucent colour of the rect's cycle. \a belowBrush
  unset fills both sides with \a brush. A \c Qt::NoBrush leaves its side empty. The same graph may
  be named twice, with two components: that is a fill between two columns.
*/
struct QCPFillOptions
{
    std::optional<QBrush> brush = std::nullopt;
    std::optional<QBrush> belowBrush = std::nullopt;
    int firstComponent = 0;
    int secondComponent = 0;
    QString name = { };
};

/*!
  How QCPAxisRect::ellipse(), rect(), axvspan(), axhspan() and zoomIndicator() style the item they
  make: its outline pen and its fill brush. One left unset keeps the item's own.
*/
struct QCPShapeOptions
{
    std::optional<QPen> pen = std::nullopt;
    std::optional<QBrush> brush = std::nullopt;
};

/*!
  How QCPAxisRect::axvline() and axhline() style the line they make. No pen keeps the item's own.
*/
struct QCPStraightLineOptions
{
    std::optional<QPen> pen = std::nullopt;
};

/*!
  How QCPAxisRect::arrow() styles the arrow it makes: the pen of its shaft, unset for the item's
  own, and the ending of its head, which sits at the \a to end.
*/
struct QCPArrowOptions
{
    std::optional<QPen> pen = std::nullopt;
    QCPLineEnding head = QCPLineEnding::esSpikeArrow;
};

/*!
  How QCPAxisRect::annotation() styles the annotation it makes: the connector's shape, the pen and
  the head of its line, how far it stops short of both ends, and the text's own style. Each field is
  named after the setter it feeds, so a designated initialiser list reads as the setters it
  replaces.

  \a shrink applies to both ends, the text's box and the target; a negative shrink counts as zero.
  No \a pen keeps the item's own. \a textStyle is the same QCPTextStyle the drawing context takes;
  its padding is inside the box the connector leaves.
*/
struct QCPAnnotationOptions
{
    QCPConnector connector = { };
    std::optional<QPen> pen = std::nullopt;
    QCPLineEnding head = { };
    QCP::PixelLength shrink = { };
    QCPTextStyle textStyle = { };
};

/*!
  How QCPAxisRect::colorMap() styles the map it makes: its gradient and data scale, whether it takes
  the rect's colour bar, the range there, and its name. Each field is named after the setter it
  feeds, so a designated initialiser list reads as the setters it replaces.

  \a colorBar is \c true for the rect's shared colour scale, which the add joins by itself, and
  \c false for no colour scale at all: the map is then coloured by its own gradient and data scale,
  and an unused bar takes no room. \a dataRange unset fits the range on the data given, as
  rescaleDataRange() does.
*/
struct QCPColorMapOptions
{
    QCPColorGradient gradient = QCPColorGradient::gpViridis;
    QCPScale dataScale = QCPScale::linear();
    bool colorBar = true;
    std::optional<QCPRange> dataRange = std::nullopt;
    QString name = { };
    QCPContourOptions contours = { };
    //! The key axis of the map; empty keeps the rect's bottom axis. Must be one of this rect's
    //! axes.
    QCPHandle<QCPAxis> keyAxis = { };
    //! The value axis of the map; empty keeps the rect's left axis. Must be one of this rect's
    //! axes.
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::contour() draws its lines: the levels, five automatic ones when none are given,
  the pen of the lines, a style of its own for some levels, the format of the labels and whether
  they show, and the name and axes. No \a pen keeps the lines' own.
*/
struct QCPContourPlotOptions
{
    QCPContourLevels levels = true;
    std::optional<QPen> pen = std::nullopt;
    QVector<QCPContourStyle> styles = { };
    QCPContourLabelFormat labelFormat = { };
    bool labels = false;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::contourf() fills the areas between its levels: about seven automatic round ones when none are
  given, which areas, the gradient and data scale, and whether the rect's colour bar shows them. Each area takes
  the colour of the middle of its two levels, on a range from the lowest level to the highest unless \a dataRange
  says another. No lines are drawn without a \a pen.
*/
struct QCPContourFillOptions
{
    QCPContourLevels levels = 7;
    QCP::ContourFill fill = QCP::ContourFill::BetweenLevels;
    QCPColorGradient gradient = QCPColorGradient::gpViridis;
    QCPScale dataScale = QCPScale::linear();
    bool colorBar = true;
    std::optional<QCPRange> dataRange = std::nullopt;
    std::optional<QPen> pen = std::nullopt;
    QVector<QCPContourStyle> styles = { };
    QCPContourLabelFormat labelFormat = { };
    bool labels = false;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::bar() styles the bars it makes: the brush and pen of the bars, their width in key
  units, and their name. A field left unset keeps the bars' own, as QCPLineOptions does.
*/
struct QCPBarOptions
{
    std::optional<QBrush> brush = std::nullopt;
    std::optional<QPen> pen = std::nullopt;
    std::optional<double> width = std::nullopt;
    QString name = { };
    //! The key axis of the bars; empty keeps the rect's bottom axis. Must be one of this rect's axes.
    QCPHandle<QCPAxis> keyAxis = { };
    //! The value axis of the bars; empty keeps the rect's left axis. Must be one of this rect's axes.
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::scatter() styles the markers it makes: their scatter style, the pen they are drawn
  with when set, and the graph's name. The graph draws no line, only the markers.
*/
struct QCPScatterOptions
{
    QCPScatterStyle scatterStyle = QCPScatterStyle(QCPScatterStyle::ssDisc);
    std::optional<QPen> pen = std::nullopt;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::stem() styles the stems it makes: the value they stand on, the marker at their end, the pen of
  both (unset keeps the colour the rect's cycle gives), the name and axes.
*/
struct QCPStemOptions
{
    double baseline = 0;
    QCPScatterStyle scatterStyle = QCPScatterStyle(QCPScatterStyle::ssDisc);
    std::optional<QPen> pen = std::nullopt;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::kde() shows the density it makes: as filled areas or as lines, at which levels, and how far each
  point spreads. \a bandwidth times the standard deviation of the points is the width of the Gaussian at each point;
  unset follows Scott's rule, n^(-1/6). \a cells is the grid the density is computed on.
*/
struct QCPKdeOptions
{
    QCPContourLevels levels = 7;
    bool filled = true;
    std::optional<double> bandwidth = std::nullopt;
    int cells = 128;
    QCPColorGradient gradient = QCPColorGradient::gpViridis;
    bool colorBar = true;
    std::optional<QPen> pen = std::nullopt;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::errorbar() styles the error bars it makes: the pen of the bars (unset takes the
  value's pen), the full width of their caps in pixels, the graph's name, and whether the values are
  joined by a line, as in matplotlib. \c line false leaves only the bars.
*/
struct QCPErrorbarOptions
{
    std::optional<QPen> pen = std::nullopt;
    QCP::PixelLength capWidth = QCP::PixelLength { 6 };
    bool line = true;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::hist() makes its histogram: the number of bins, what their heights mean, the range
  the bins share (unset: all the samples), the brush and pen of the bars, and the name. Unset brush and
  pen keep the plottable colour the rect's cycle gives.
*/
struct QCPHistOptions
{
    int bins = 10;
    QCP::HistogramNormalization normalization = QCP::HistogramNormalization::Count;
    std::optional<QCPRange> range = std::nullopt;
    std::optional<QBrush> brush = std::nullopt;
    std::optional<QPen> pen = std::nullopt;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::streamlines() styles the lines it makes: the seed density, the name and axes.
*/
struct QCPStreamlinesOptions
{
    double density = 1.0;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::violin() styles the violins it makes: their width in key units, the fixed
  bandwidth (unset follows Scott's rule), whether the median and quartile marks show, and the name
  and axes.
*/
struct QCPViolinOptions
{
    double width = 0.8;
    std::optional<double> bandwidth = std::nullopt;
    bool median = true;
    bool quartiles = true;
    bool mean = false;
    //! Marks the smallest and the largest sample, and joins them.
    bool extrema = false;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::events() styles the ticks it makes: each row of times sits on its offset line
  (0, 1, 2... when empty) and its tick is \a length value units long, plus the name and axes.
*/
struct QCPEventsOptions
{
    std::vector<double> offsets = { };
    double length = 0.8;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

/*!
  How QCPAxisRect::boxplot() styles the boxes it makes: their width in key units, the brush and pen
  of the box, and the name. Unset fields keep the box's own.
*/
struct QCPBoxOptions
{
    std::optional<double> width = std::nullopt;
    std::optional<QBrush> brush = std::nullopt;
    std::optional<QPen> pen = std::nullopt;
    //! Narrows each box round its median, over the 95 % confidence interval of it. Needs the samples.
    bool notch = false;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

class QCP_LIB_DECL QCPAxisRect : public QCPArea
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(Qt::Orientations rangeDrag READ rangeDrag WRITE setRangeDrag NOTIFY rangeDragChanged)
    Q_PROPERTY(Qt::Orientations rangeZoom READ rangeZoom WRITE setRangeZoom NOTIFY rangeZoomChanged)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QCP::PixelLength colorScaleGap READ colorScaleGap WRITE setColorScaleGap NOTIFY
                   colorScaleGapChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPAxisRectOps<T>;

    explicit QCPAxisRect(QCustomPlot* parentPlot, bool setupDefaultAxes = true);
    virtual ~QCPAxisRect() override;

    // getters:
    Qt::Orientations rangeDrag() const { return mRangeDrag; }

    Qt::Orientations rangeZoom() const { return mRangeZoom; }

    [[nodiscard]] QCPAxisOps<QCPAxis> rangeDragAxis(Qt::Orientation orientation);
    [[nodiscard]] QCPAxisOps<QCPAxis> rangeZoomAxis(Qt::Orientation orientation);
    [[nodiscard]] QList<qcp::HandleFor<QCPAxis>> rangeDragAxes(Qt::Orientation orientation);
    [[nodiscard]] QList<qcp::HandleFor<QCPAxis>> rangeZoomAxes(Qt::Orientation orientation);
    [[nodiscard]] double rangeZoomFactor(Qt::Orientation orientation);

    // setters:
    void setRangeDrag(Qt::Orientations orientations);
    void setRangeZoom(Qt::Orientations orientations);
    void setRangeDragAxes(const QList<QCPHandle<QCPAxis>>& axes);
    void setRangeDragAxes(const QList<QCPHandle<QCPAxis>>& horizontal,
                          const QList<QCPHandle<QCPAxis>>& vertical);
    void setRangeZoomAxes(const QList<QCPHandle<QCPAxis>>& axes);
    void setRangeZoomAxes(const QList<QCPHandle<QCPAxis>>& horizontal,
                          const QList<QCPHandle<QCPAxis>>& vertical);
    // Back to dragging/zooming every axis of the rect that allows it.
    void resetRangeDragAxes();
    void resetRangeZoomAxes();
    void setRangeZoomFactor(Qt::Orientation orientation, double factor);
    void setRangeZoomFactor(double factor);

    // non-property methods:
    [[nodiscard]] int axisCount(QCPAxis::AxisType type) const;
    [[nodiscard]] qcp::HandleFor<QCPAxis> axis(QCPAxis::AxisType type, int index = 0) const;
    // The rect's first bottom and left axes: the pair add<T>() binds a plottable to. Empty when the
    // rect has no axis of that side (removed, or not made yet): asking is not misuse.
    [[nodiscard]] qcp::HandleFor<QCPAxis> xAxis() const;
    [[nodiscard]] qcp::HandleFor<QCPAxis> yAxis() const;
    [[nodiscard]] QList<qcp::HandleFor<QCPAxis>> axes(QCPAxis::AxisTypes types) const;
    [[nodiscard]] QList<qcp::HandleFor<QCPAxis>> axes() const;
    // The one mixed list: an axis rect can hold cartesian and polar axes, so it hands out plain
    // handles.
    [[nodiscard]] QList<QCPHandle<QCPAxisBase>> allAxes() const override;
    [[nodiscard]] QCPRatioTransform ratioTransform() const override;

    // The handle form of a plottable constructor: the plottable belongs to this rect and is drawn
    // in the system of its bottom and left axes, or of \a key and \a value; the args are the
    // plottable's constructor arguments (its data, for the built-in types). Defined in construct.h,
    // where the construction rules live.
    template <typename T, typename... Args>
        requires std::derived_from<T, QCPPlottable> && qcp::FirstArgumentIsNotAnAxis<Args...>
    qcp::HandleFor<T> add(Args&&... args);

    template <typename T, typename... Args>
        requires std::derived_from<T, QCPPlottable>
    qcp::HandleFor<T> add(const QCPHandle<QCPAxis>& key, const QCPHandle<QCPAxis>& value,
                          Args&&... args);

    // The handle form of an item constructor: built with the item's own arguments, adopted into
    // this rect, clipped to it and bound to its first bottom and left axes. Defined in construct.h.
    template <typename T, typename... Args>
        requires std::derived_from<T, QCPItem>
    qcp::HandleFor<T> add(Args&&... args);

    // A graph of \a keys and \a values on this rect's axes, in one call: the data goes to the
    // graph's data constructor, and \a options feeds its pen, name and scatter style. Defined in
    // axisrect-shortcuts.h, after the graph and the items exist.
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPGraphOps<QCPGraph, void> line(K&& keys, V&& values,
                                     const QCPLineOptions& options = { });
    //! One component per value column, as add<QCPGraph>(keys, columns) draws them.
    template <QCPNumberRange K, QCPColumns C>
    QCPGraphOps<QCPGraph, void> line(K&& keys, C&& columns,
                                     const QCPLineOptions& options = { });
    //! The category form of line(): one point per name, at its index on the category axis.
    template <QCPNumbersOnly V>
    QCPGraphOps<QCPGraph, void> line(const QStringList& names, V&& values,
                                     const QCPLineOptions& options = { });
    // The area between \a first and \a second, in one call: the fill draws under both lines and
    // takes \a options' brushes, components and name. Lines on another rect's axes, or on systems
    // that cannot fill to each other, are misuse: one report and an empty handle. Defined in
    // axisrect-shortcuts.h, after the fill exists.
    QCPPlottableOps<QCPFillBetween, void> fillBetween(const QCPHandle<QCPGraph>& first,
                                                      const QCPHandle<QCPGraph>& second,
                                                      const QCPFillOptions& options = { });
    // A text item at \a at, in whatever space \a at names, carrying \a text and \a style.
    QCPItemTextOps<QCPItemText, void> text(QCP::Position at, const QString& text,
                                           const QCPTextStyle& style = { });
    // The text at \a at joined to \a target by a connector, each end in its own space: one
    // annotation item, styled by \a options. Defined in axisrect-shortcuts.h, after the item
    // exists.
    QCPItemOps<QCPItemAnnotation, void> annotation(QCP::Position target, QCP::Position at,
                                                   const QString& text,
                                                   const QCPAnnotationOptions& options = { });
    // The built-in ellipse item between the corners \a a and \a b, each in its own space.
    QCPItemEllipseOps<QCPItemEllipse, void> ellipse(QCP::Position a, QCP::Position b,
                                                    const QCPShapeOptions& options = { });
    // The vertical line through \a key and the horizontal line through \a value, each across the
    // whole rect. Defined in axisrect-shortcuts.h.
    QCPItemStraightLineOps<QCPItemStraightLine, void>
    axvline(double key, const QCPStraightLineOptions& options = { });
    QCPItemStraightLineOps<QCPItemStraightLine, void>
    axhline(double value, const QCPStraightLineOptions& options = { });
    // The band between two keys, or between two values, across the whole rect.
    QCPItemSpanOps<QCPItemSpan, void> axvspan(double lower, double upper,
                                              const QCPShapeOptions& options = { });
    QCPItemSpanOps<QCPItemSpan, void> axhspan(double lower, double upper,
                                              const QCPShapeOptions& options = { });
    // The rectangle between the corners \a a and \b, each in its own space, like ellipse().
    // The using keeps QCPLayoutElement::rect() visible beside this overload.
    using QCPLayoutElement::rect;
    QCPItemRectOps<QCPItemRect, void> rect(QCP::Position a, QCP::Position b,
                                           const QCPShapeOptions& options = { });
    // The line from \a from to \a to with an arrow head at \a to, each end in its own space.
    QCPItemLineOps<QCPItemLine, void> arrow(QCP::Position from, QCP::Position to,
                                            const QCPArrowOptions& options = { });
    // A tracer on \a key of \a graph, which must be on this rect: a dead or foreign graph is misuse,
    // one report and an empty handle. Defined in axisrect-shortcuts.h, after the tracer exists.
    QCPItemTracerOps<QCPItemTracer, void> tracer(const QCPHandle<QCPPlottable>& target, double key);
    QCPItemTracerOps<QCPItemTracer, void> tracer(const QCPHandle<QCPPlottable>& target, double key,
                                                 const QCPTracerOptions& options);
    // The zoom indicator of \a inset: the box its ranges cover in this rect, and the connectors
    // that join the box to the inset's corners. A rect that is not an inset of this one is misuse:
    // one report and an empty handle. Defined in axisrect-shortcuts.h.
    QCPItemOps<QCPItemZoomIndicator, void> zoomIndicator(const QCPHandle<QCPAxisRect>& inset,
                                                         const QCPShapeOptions& options = { });

    // A colour map of \a z over the grid of \a x and \a y, in one call: the ranges go through
    // qcp::toDoubles into the map's own storage, and \a options feeds its gradient, data scale,
    // name, colour bar and data range. Flat \a z is x-major: z[i * y.size() + j] belongs to
    // x[i], y[j] (x.size() * y.size() values), which is the layout QCPColorMap::setData takes.
    // x and y need a value each and z exactly that many, or the call is misuse: one report and an
    // empty handle. Defined in axisrect-shortcuts.h, after the map exists.
    template <QCPNumberRange X, QCPNumberRange Y, QCPNumbersOnly Z>
    QCPColorMapOps<QCPColorMap, void> colorMap(X&& x, Y&& y, Z&& z,
                                                 const QCPColorMapOptions& options = { });
    // The columns form of colorMap(): one column of \a z per \a x value, each of y.size() values,
    // flattened x-major. Ragged columns, a column length other than y.size(), or a count other than
    // x.size(), are misuse: one report and an empty handle.
    template <QCPNumberRange X, QCPNumberRange Y, QCPColumns Z>
    QCPColorMapOps<QCPColorMap, void> colorMap(X&& x, Y&& y, Z&& z,
                                                 const QCPColorMapOptions& options = { });

    // Bars of \a values at \a keys, one bar per pair, on the axes \a options names. Defined in
    // axisrect-shortcuts.h.
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPBarsOps<QCPBars, void> bar(K&& keys, V&& values, const QCPBarOptions& options = { });
    //! The category form of bar(): one bar per name, at its index on the category axis.
    template <QCPNumbersOnly V>
    QCPBarsOps<QCPBars, void> bar(const QStringList& names, V&& values,
                                  const QCPBarOptions& options = { });
    // Markers of \a values at \a keys, with no line between them. Defined in axisrect-shortcuts.h.
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPGraphOps<QCPGraph, void> scatter(K&& keys, V&& values,
                                        const QCPScatterOptions& options = { });
    // A marker on a stem for each of \a values at \a keys. Defined in axisrect-shortcuts.h.
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPGraphOps<QCPGraph, void> stem(K&& keys, V&& values, const QCPStemOptions& options = { });
    // How densely the points (x, y) lie, as contours of a Gaussian estimate. Defined in axisrect-shortcuts.h.
    template <QCPNumbersOnly X, QCPNumbersOnly Y>
    QCPColorMapOps<QCPColorMap, void> kde(X&& x, Y&& y, const QCPKdeOptions& options = { });
    //! The category form of scatter(): one marker per name, at its index on the category axis.
    template <QCPNumbersOnly V>
    QCPGraphOps<QCPGraph, void> scatter(const QStringList& names, V&& values,
                                        const QCPScatterOptions& options = { });
    // Error bars of \a errors either side of \a values, at \a keys: the bars run from value - error
    // to value + error. The bounds form takes the two ends of each bar, \a lower and \a upper, as
    // they are. Both are one graph with the bars drawn through setComponentErrorBars(), and a line
    // through the values unless options.line is false. Defined in axisrect-shortcuts.h.
    template <QCPNumberRange K, QCPNumbersOnly V, QCPNumbersOnly E>
    QCPGraphOps<QCPGraph, void> errorbar(K&& keys, V&& values, E&& errors,
                                         const QCPErrorbarOptions& options = { });
    template <QCPNumberRange K, QCPNumbersOnly V, QCPNumbersOnly L, QCPNumbersOnly U>
    QCPGraphOps<QCPGraph, void> errorbar(K&& keys, V&& values, L&& lower,
                                         U&& upper, const QCPErrorbarOptions& options = { });
    // The histogram of \a samples, NaN and infinities left out, binned by options.bins. Empty
    // samples give an empty histogram. Defined in axisrect-shortcuts.h.
    template <QCPNumbersOnly S>
    QCPHistogramOps<QCPHistogram, void> hist(const S& samples, const QCPHistOptions& options = { });
    // One box per key from its samples: quartiles and 1.5 IQR whiskers, as matplotlib draws them,
    // with the outliers beyond the whiskers. A key without a finite sample gets no box. The other
    // form takes the five statistics as they are. Defined in axisrect-shortcuts.h.
    template <QCPNumberRange K, QCPColumns S>
    QCPStatisticalBoxOps<QCPStatisticalBox, void> boxplot(K&& keys, S&& samplesPerKey,
                                                          const QCPBoxOptions& options = { });
    //! The category form of boxplot(): one box per name, at its index on the category axis.
    template <QCPColumns S>
    QCPStatisticalBoxOps<QCPStatisticalBox, void> boxplot(const QStringList& names,
                                                          S&& samplesPerKey,
                                                          const QCPBoxOptions& options = { });
    template <QCPNumberRange K, QCPNumbersOnly MN, QCPNumbersOnly LQ, QCPNumbersOnly MD,
              QCPNumbersOnly UQ, QCPNumbersOnly MX>
    QCPStatisticalBoxOps<QCPStatisticalBox, void> boxplot(K&& keys, MN&& minimum,
                                                          LQ&& lowerQuartile, MD&& median,
                                                          UQ&& upperQuartile, MX&& maximum,
                                                          const QCPBoxOptions& options = { });
    // Stacked areas of one column per value column in \a columns, over \a keys, with the names and
    // baseline \a options names. Defined in axisrect-shortcuts.h. The options struct is defined
    // there, after this class.
    template <QCPNumberRange K, QCPColumns C>
    QCPStackedAreasOps<QCPStackedAreas, void> stack(K&& keys, C&& columns);
    template <QCPNumberRange K, QCPColumns C>
    QCPStackedAreasOps<QCPStackedAreas, void> stack(K&& keys, C&& columns,
                                                    const QCPStackOptions& options);
    // Bubbles of \a sizes at (\a x, \a y), with optional colour values and diameters. Defined in
    // axisrect-shortcuts.h; the options struct is defined in plottable-bubbles.h.
    template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly S>
    QCPBubblesOps<QCPBubbles, void> bubbles(X&& x, Y&& y, S&& sizes);
    template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly S>
    QCPBubblesOps<QCPBubbles, void> bubbles(X&& x, Y&& y, S&& sizes,
                                            const QCPBubbleOptions& options);
    // Contour lines of the grid (x, y, z), without the colour map's colours or colour bar. \a z is
    // flat or in columns, as for colorMap(). Defined in axisrect-shortcuts.h.
    template <QCPNumberRange X, QCPNumberRange Y, typename Z>
        requires QCPNumbersOnly<Z> || QCPColumns<Z>
    QCPColorMapOps<QCPColorMap, void> contour(X&& x, Y&& y, Z&& z,
                                              const QCPContourPlotOptions& options = { });
    // The areas between the levels of the grid (x, y, z), each in one colour, as matplotlib's contourf().
    template <QCPNumberRange X, QCPNumberRange Y, typename Z>
        requires QCPNumbersOnly<Z> || QCPColumns<Z>
    QCPColorMapOps<QCPColorMap, void> contourf(X&& x, Y&& y, Z&& z,
                                              const QCPContourFillOptions& options = { });
    // Values at points that lie anywhere, as coloured triangles, contour lines or the areas between them. Defined in
    // axisrect-shortcuts.h.
    template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly Z>
    QCPTriangleMapOps<QCPTriangleMap, void> tripcolor(X&& x, Y&& y, Z&& z, const QCPColorMapOptions& options = { },
                                                      std::vector<std::array<int, 3>> triangles = { });
    template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly Z>
    QCPTriangleMapOps<QCPTriangleMap, void> tricontour(X&& x, Y&& y, Z&& z, const QCPContourPlotOptions& options = { },
                                                       std::vector<std::array<int, 3>> triangles = { });
    template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly Z>
    QCPTriangleMapOps<QCPTriangleMap, void> tricontourf(X&& x, Y&& y, Z&& z,
                                                        const QCPContourFillOptions& options = { },
                                                        std::vector<std::array<int, 3>> triangles = { });
    // Hexagonal bins of scattered (x, y) samples, coloured by count or by the mean of
    // options.values. Defined in axisrect-shortcuts.h; the options struct is in
    // plottable-hexbin.h.
    template <QCPNumberRange X, QCPNumbersOnly Y>
    QCPHexbinOps<QCPHexbin, void> hexbin(X&& x, Y&& y);
    template <QCPNumberRange X, QCPNumbersOnly Y>
    QCPHexbinOps<QCPHexbin, void> hexbin(X&& x, Y&& y,
                                         const QCPHexbinOptions& options);
    // Event ticks of one row of times per line: offsets and tick length are options. Defined in
    // axisrect-shortcuts.h.
    template <QCPColumns C>
    QCPEventsOps<QCPEvents, void> events(C&& timesPerRow,
                                         const QCPEventsOptions& options = { });
    template <QCPNumbersOnly T>
    QCPEventsOps<QCPEvents, void> events(T&& times, const QCPEventsOptions& options = { });
    // Vector fields: one arrow per (x, y, u, v), with scale, pivot and colour options. Defined in
    // axisrect-shortcuts.h; the options struct is defined in plottable-vectorfield.h.
    template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly U, QCPNumbersOnly W>
    QCPVectorFieldOps<QCPVectorField, void> quiver(X&& x, Y&& y, U&& u, W&& v);
    template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly U, QCPNumbersOnly W>
    QCPVectorFieldOps<QCPVectorField, void> quiver(X&& x, Y&& y, U&& u, W&& v,
                                                   const QCPVectorFieldOptions& options);
    //! Wind barbs at (\a x, \a y) for the wind (\a u, \a v): see \ref QCPVectorField::Shape::Barb.
    template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly U, QCPNumbersOnly W>
    QCPVectorFieldOps<QCPVectorField, void> barbs(X&& x, Y&& y, U&& u, W&& v);
    template <QCPNumberRange X, QCPNumbersOnly Y, QCPNumbersOnly U, QCPNumbersOnly W>
    QCPVectorFieldOps<QCPVectorField, void> barbs(X&& x, Y&& y, U&& u, W&& v, const QCPBarbOptions& options);
    // Streamlines of a field (x, y, u, v) on the grid x x y, with the density and name of
    // \a options. Defined in axisrect-shortcuts.h.
    template <QCPNumberRange X, QCPNumberRange Y, QCPNumbersOnly U, QCPNumbersOnly V>
    QCPStreamlinesOps<QCPStreamlines, void> streamlines(X&& x, Y&& y, U&& u,
                                                        V&& v,
                                                        const QCPStreamlinesOptions& options = { });
    //! The source form of streamlines(): two field sources of a colour map, u and v.
    QCPStreamlinesOps<QCPStreamlines, void> streamlines(std::shared_ptr<const QCPDataSource2D> u,
                                                        std::shared_ptr<const QCPDataSource2D> v,
                                                        const QCPStreamlinesOptions& options = { });
    // Violins: one Gaussian density per key from its samples, styled by \a options. Defined in
    // axisrect-shortcuts.h.
    template <QCPNumberRange K, QCPColumns S>
    QCPViolinOps<QCPViolin, void> violin(K&& keys, S&& samplesPerKey,
                                         const QCPViolinOptions& options = { });
    //! The category form of violin(): one violin per name, at its index on the category axis.
    template <QCPColumns S>
    QCPViolinOps<QCPViolin, void> violin(const QStringList& names, S&& samplesPerKey,
                                         const QCPViolinOptions& options = { });
    // The curve through \a t, \a keys and \a values, styled by \a options. Defined in
    // axisrect-shortcuts.h.
    template <QCPNumberRange T, QCPNumberRange K, QCPNumbersOnly V>
    QCPCurveOps<QCPCurve, void> curve(T&& t, K&& keys, V&& values,
                                      const QCPLineOptions& options = { });
    // The candles of open, high, low and close at \a keys, styled by \a options. Defined in
    // axisrect-shortcuts.h.
    // The options struct is defined in axisrect-shortcuts.h, after this class, so the form with
    // options is declared here and the one without takes its defaults there.
    template <QCPNumberRange K, QCPNumbersOnly O, QCPNumbersOnly H, QCPNumbersOnly L,
              QCPNumbersOnly C>
    QCPFinancialOps<QCPFinancial, void> candlestick(K&& keys, O&& open, H&& high,
                                                    L&& low, C&& close);
    template <QCPNumberRange K, QCPNumbersOnly O, QCPNumbersOnly H, QCPNumbersOnly L,
              QCPNumbersOnly C>
    QCPFinancialOps<QCPFinancial, void> candlestick(K&& keys, O&& open, H&& high,
                                                    L&& low, C&& close,
                                                    const QCPCandlestickOptions& options);

    qcp::HandleFor<QCPAxis> addAxis(QCPAxis::AxisType type);
    QList<qcp::HandleFor<QCPAxis>> addAxes(QCPAxis::AxisTypes types);
    //! A second value axis, on the right: visible, without a grid, with a range of its own. Each call
    //! gives another one. Draw against it with <tt>line(x, y, { .valueAxis = twin })</tt>.
    qcp::HandleFor<QCPAxis> twinY() { return twinAxis(QCPAxis::atRight); }
    //! A second key axis, at the top. See twinY().
    qcp::HandleFor<QCPAxis> twinX() { return twinAxis(QCPAxis::atTop); }
    void removeAxis(const QCPHandle<QCPAxis>& axis);

    void zoom(const QRectF& pixelRect);
    void zoom(const QRectF& pixelRect, const QList<QCPHandle<QCPAxis>>& affectedAxes);
    // The data follows a pointer moved by delta pixels, on the range drag axes and orientations.
    void panByPixels(QCP::PixelOffset delta);
    // Scales the range zoom axes by factor (< 1 zooms in) around the pixel pos.
    void zoomAt(QCP::Pixels pos, double factor);
    // The rect framed by four visible axes: the top and right ones follow the bottom and left
    // ones and show no tick labels. \a options takes the ticks or the grid away.
    void setFrame(QCPFrameOptions options = { });
    [[nodiscard]] QList<QCPPlottableOps<QCPPlottable>> plottables() const;
    [[nodiscard]] QList<QCPGraphOps<QCPGraph>> graphs() const;
    [[nodiscard]] QList<QCPItemOps<QCPItem>> items() const;
    //! The colour scale this rect owns and places in its margin, made on first call. It is visible
    //! exactly while a plottable colours through it.
    [[nodiscard]] QCPColorScaleOps<QCPColorScale> colorScale();

    //! The space between the data rect and the colour bar this rect places, 8 pixels in a new rect.
    //! Zero puts the bar flush against the axes, as 2.x drew it.
    [[nodiscard]] QCP::PixelLength colorScaleGap() const;

    //! Sets the space between the data rect and this rect's own colour bar. A negative gap is
    //! misuse and leaves the gap as it was. A colour scale that is not the rect's is not moved.
    void setColorScaleGap(QCP::PixelLength gap);
    //! A line of text centred above the rect, in its top margin, as QGroupBox::setTitle. An empty
    //! title takes no room.
    void setTitle(const QString& title);
    //! The same title, drawn with \a style: its font and colour are the ones given, the rest of the
    //! layout stays the rect's, and fields left unset keep the themed default. An empty style,
    //! \c QCPTextStyle \c { }, gives the title back to the themed default.
    void setTitle(const QString& title, const QCPTextStyle& style);
    [[nodiscard]] QString title() const;
    //! The element the title draws in, empty while the rect has no title.
    /*! Writing to its text is the same as calling \ref setTitle: the rect follows it, and
        \ref titleChanged is emitted. Its font and colour are the style \ref setTitle was given
        (write them there), and its visibility follows its text. */
    [[nodiscard]] qcp::HandleFor<QCPTextElement> titleElement() const;
    //! The style the title draws with; fields left unset are the themed default.
    [[nodiscard]] QCPTextStyle titleStyle() const;
    //! A new rect drawn inside this one, its data rect placed from \a topLeft to \a bottomRight
    //! of this rect's data rect, with its own four axes, drawn above everything of this rect. It
    //! follows this rect and goes with it.
    QCPAxisRectOps<QCPAxisRect> addInset(QCP::AxisRatio topLeft, QCP::AxisRatio bottomRight);

    //! Two lines through the point under the mouse, with its coordinates beside them: see QCPItemCrosshair.
    QCPItemOps<QCPItemCrosshair, void> crosshair();
    QCPItemOps<QCPItemCrosshair, void> crosshair(const QCPCrosshairOptions& options);

    //! A legend of this rect's own, in its top right corner: the plottables of this rect have their rows there, no
    //! longer in QCustomPlot::legend. Asked again, it gives the same one.
    QCPLegendOps<QCPLegend> addLegend();
    //! The legend addLegend() made; empty without one.
    [[nodiscard]] QCPLegendOps<QCPLegend> legend() const;

    //! Whether addInset() made this rect (it has layers of its own and is not a cell of a grid).
    [[nodiscard]] bool isInset() const { return mIsInset; }

    // read-only interface imitating a QRect:
    [[nodiscard]] int left() const { return mRect.left(); }

    [[nodiscard]] int right() const { return mRect.right(); }

    [[nodiscard]] int top() const { return mRect.top(); }

    [[nodiscard]] int bottom() const { return mRect.bottom(); }

    [[nodiscard]] int width() const { return mRect.width(); }

    [[nodiscard]] int height() const { return mRect.height(); }

    [[nodiscard]] QSize size() const { return mRect.size(); }

    [[nodiscard]] QPoint topLeft() const { return mRect.topLeft(); }

    [[nodiscard]] QPoint topRight() const { return mRect.topRight(); }

    [[nodiscard]] QPoint bottomLeft() const { return mRect.bottomLeft(); }

    [[nodiscard]] QPoint bottomRight() const { return mRect.bottomRight(); }

    [[nodiscard]] QPoint center() const { return mRect.center(); }

    // reimplemented virtual methods:
    virtual void updateLayout(UpdatePhase phase) override;
    [[nodiscard]] virtual int calculateAutoMargin(QCP::MarginSide side) override;

signals:
    void rangeDragChanged(Qt::Orientations rangeDrag);
    void rangeZoomChanged(Qt::Orientations rangeZoom);
    void titleChanged(const QString& title);
    void colorScaleGapChanged(QCP::PixelLength gap);
    //! Announces that \a axis has left this rect, the way a Qt model announces a removal: it is out
    //! of the rect's lists, the plot's and the grid's when the signal runs, and it is still there to
    //! be read. It is freed when the event loop gets to it, and its QObject::destroyed follows that.
    //! A plain `delete` of the axis is not announced: only its own destroyed() fires. A rect being
    //! destroyed announces nothing.
    void axisRemoved(QCPAxis* axis);

protected:
    //! Stops the wheel-zoom restore timer, which a rect that left its layout no longer needs.
    void retireParts() override
    {
        mWheelZoomRestoreTimer.stop();
        QCPArea::retireParts();
    }

    // The pair the rect maps, refused as misuse when both axes grow the same way.
    QCPCoordinateSystem* createSystem(QCPAxisBase* key, QCPAxisBase* value) override;

    //! Reports the first entry of \a axes that names nothing, and answers true: every list a
    //! setter takes is checked whole before anything is stored.
    [[nodiscard]] static bool refuseRangeAxes(const QList<QCPHandle<QCPAxis>>& axes);
    void forgetRangeAxis(const QCPAxis* axis);

    // property members:
    Qt::Orientations mRangeDrag, mRangeZoom;
    QList<QCPHandle<QCPAxis>> mRangeDragHorzAxis, mRangeDragVertAxis;
    QList<QCPHandle<QCPAxis>> mRangeZoomHorzAxis, mRangeZoomVertAxis;
    // A list set by the user wins whole; otherwise every axis of the rect that allows it is moved.
    bool mRangeDragAxesSet = false, mRangeZoomAxesSet = false;
    double mRangeZoomFactorHorz, mRangeZoomFactorVert;

    // non-property members:
    // The axes a drag in progress moves, one per source, snapshotted at the press.
    QList<QPointer<QCPAxis>> mDragHorzAxes, mDragVertAxes;
    QList<QCPRange> mDragStartHorzRange, mDragStartVertRange;
    QCP::AntialiasedElements mAADragBackup, mNotAADragBackup;
    QCP::AntialiasedElements mAAWheelBackup, mNotAAWheelBackup;
    QPointer<QCPLegend> mLegend;
    bool mDragging;
    bool mWheelZooming = false;
    QTimer mWheelZoomRestoreTimer;
    QHash<QCPAxis::AxisType, QList<QCPAxis*>> mAxes;
    QPointer<QCPTextElement> mTitle;
    QCPTextStyle mTitleStyle;
    // Kept apart from mOwnLayers, which a user's removeLayer() empties: whether a rect is an inset
    // stays true while its layers can still be made again or its background still follows the plot.
    bool mIsInset = false;

    // An inset's own layers, right above the plot's axes layer: its background and grids, its
    // colour maps, its other plottables and its items, its axes. Empty for a rect that is not an
    // inset.
    struct OwnLayers
    {
        QPointer<QCPLayer> back, maps, data, axes;
    } mOwnLayers;

    // reimplemented virtual methods:
    virtual void layoutChanged() override;
    virtual void parentPlotInitialized(QCustomPlot* parentPlot) override;
    virtual void leaveThePlot() override;
    //! Gives the plot the antialiasing a wheel zoom or a drag forced off; called on leaving and from
    //! the destructor.
    void restoreGestureAntialiasing();
    virtual void decorationLeft(QCPLayerable* decoration) override;

    // events:
    virtual void mousePressEvent(QMouseEvent* event, const QVariant& details) override;
    virtual void mouseMoveEvent(QMouseEvent* event, const QPointF& startPos) override;
    virtual void mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos) override;
    virtual void wheelEvent(QWheelEvent* event) override;

    // non-property methods:
    // The plottables and items drawn in this rect go with it: see the destructor.
    void removeDrawables();
    //! Gives \a element and everything under it no parent plot: the plot they name is gone.
    static void forgetParentPlot(QCPLayoutElement* element);
    [[nodiscard]] QList<QCPAxisBase*> allAxesRaw() const override;
    void updateAxesOffset(QCPAxis::AxisType type);
    void zoomAxesAt(const QPointF& pos, double horizontalFactor, double verticalFactor);
    void markAffectedLayersDirty(bool invalidate = false) override;
    // A margin or size change moves the inner rect, so every axis, grid and plottable in it draws
    // at new pixels.
    void markLayoutAppearanceDirty() override;

private:
    [[nodiscard]] qcp::HandleFor<QCPAxis> twinAxis(QCPAxis::AxisType type);
    Q_DISABLE_COPY_MOVE(QCPAxisRect)

    // The items whose positions name this rect, one of its axes or one of its systems: the ones
    // that go with it. An item that only clips to it stays (its clip falls back to the viewport).
    [[nodiscard]] QList<QCPHandle<QCPItem>> ownedItems() const;

    // The axes one of a fill's lines draws through on this rect: its own pair, or the pair its user
    // system maps through. Null when the line is drawn elsewhere, or has no pair of axes here.
    struct FillFrame
    {
        QCPCoordinateSystem* system = nullptr;
        QCPAxis* keyAxis = nullptr;
        QCPAxis* valueAxis = nullptr;
    };

    [[nodiscard]] std::optional<FillFrame> fillFrameOf(const QCPGraph& line) const;
    // Puts \a fill just below the lower of the two lines, scanning their layer once.
    void placeBelowTheLowerLine(QCPFillBetween& fill, const QCPGraph& first,
                                const QCPGraph& second) const;
    // The rect's own title while it has not left the plot, otherwise null.
    [[nodiscard]] QCPTextElement* usedTitle() const;
    // The height the title takes in the top margin, its own margins included; 0 without one.
    [[nodiscard]] int titleExtent() const;
    void styleTitle();
    void followTheme(const QCPTheme& theme) override;
    void followPlotBackground();
    void placeTitle();
    // Gives an inset its own layers above \a container's own (an inset of an inset) or above every
    // inset's, and moves its rect, grids and axes there. False, with nothing left behind, when a
    // layer of that name already exists.
    [[nodiscard]] bool makeOwnLayers(const QCPAxisRect* container);

    // The topmost of an inset's own layers.
    QCPLayer* ownTopLayer() const { return mOwnLayers.axes.data(); }

    // The topmost layer of this rect's inset subtree: its own, and those of the insets nested in
    // it.
    [[nodiscard]] QCPLayer* subtreeTopLayer() const;
    // Where a rect's own title and colour scale go: an inset's axes layer, the plot's otherwise.
    [[nodiscard]] QCPLayer* decorationLayer() const;
    void removeOwnLayers();

    // Where a plottable or an item added to this rect goes, if the rect has layers of its own: the
    // maps layer for a plottable that defaults to the plot's "maps", the data layer otherwise.
    [[nodiscard]] QCPLayer* ownDataLayer(const QCPLayerable* object) const;
    [[nodiscard]] bool ownsDataLayer(const QCPLayer* layer) const
    {
        return layer && (layer == mOwnLayers.data || layer == mOwnLayers.maps);
    }

    // The axes raw, for the rect's own layout and range passes: the public lists hand out
    // handles.
    [[nodiscard]] QList<QCPAxis*> axesRaw(QCPAxis::AxisTypes types) const;
    [[nodiscard]] QList<QCPAxis*> axesRaw() const;
    // The axes of that orientation a drag (or zoom) moves: the explicit set, or the default one.
    [[nodiscard]] QList<QCPAxis*> effectiveRangeAxes(bool drag, Qt::Orientation orientation) const;
    [[nodiscard]] QList<QCPHandle<QCPAxis>> rangeAxes(bool drag, Qt::Orientation orientation) const;
    // One axis per source: a listed source moves itself, otherwise the first listed axis linked
    // to it moves it through its own pixel motion.
    [[nodiscard]] QList<QCPAxis*> moveRepresentatives(const QList<QCPAxis*>& axes) const;

    // Takes axis out of mAxes and the plot's shortcuts, without deleting it. False if not listed.
    [[nodiscard]] bool unlistAxis(QCPAxis* axis);
    // Takes the axis out without freeing it: retired, unlisted, unlinked, out of the plot. Null if
    // it is not this rect's.
    [[nodiscard]] std::unique_ptr<QCPAxis> takeAxis(QCPAxis* axis);
    // The zoom indicators that frame this rect lose it before the rect is gone.
    void updateZoomIndicators();
    // Afterwards the plottables' and items' axis pointers are null and nothing can find them.
    void markLayersUsingAxisDirty(const QCPAxis* axis);
    // Only the item layers: markAffectedLayersDirty() already covers plottables.
    void markItemsUsingAxisDirty(const QCPAxis* axis);

    friend class QCPAxis; // rangeDidChange() -> markAffectedLayersDirty(), ~QCPAxis -> unlistAxis()
    friend class QCPColorScale; // it reports user and size changes that move this rect's margin
    friend class QCPColorMapped; // it seeds the scale it causes this rect to make

    friend class QCustomPlot;
    friend class TestPaintBuffer;
};

// The handle of an axis rect: created in the layout by QCustomPlot::add<QCPAxisRect>(row, column).
template <typename T, typename Self>
class QCPAxisRectOps : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPAxisRectOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPAxisRectOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    Ret setBackground(const QBrush& brush)
    {
        return this->apply([&](T& p) { p.setBackground(brush); });
    }

    Ret setBackground(const QPixmap& pixmap)
    {
        return this->apply([&](T& p) { p.setBackground(pixmap); });
    }

    Ret setRangeDrag(Qt::Orientations orientations)
    {
        return this->apply([&](T& p) { p.setRangeDrag(orientations); });
    }

    Ret setRangeZoom(Qt::Orientations orientations)
    {
        return this->apply([&](T& p) { p.setRangeZoom(orientations); });
    }

    Ret setRangeZoomFactor(Qt::Orientation orientation, double factor)
    {
        return this->apply([&](T& p) { p.setRangeZoomFactor(orientation, factor); });
    }

    Ret setRangeZoomFactor(double factor)
    {
        return this->apply([&](T& p) { p.setRangeZoomFactor(factor); });
    }

    Ret setFrame(QCPFrameOptions options = { })
    {
        return this->apply([&](T& p) { p.setFrame(options); });
    }

    //! Chains \ref QCPAxisRect::setColorScaleGap.
    Ret setColorScaleGap(QCP::PixelLength gap)
    {
        return this->apply([&](T& p) { p.setColorScaleGap(gap); });
    }
    Ret setRangeDragAxes(const QList<QCPHandle<QCPAxis>>& axes)
    {
        return this->apply([&](T& o) { o.setRangeDragAxes(axes); });
    }
    Ret setRangeDragAxes(const QList<QCPHandle<QCPAxis>>& horizontal, const QList<QCPHandle<QCPAxis>>& vertical)
    {
        return this->apply([&](T& o) { o.setRangeDragAxes(horizontal, vertical); });
    }
    Ret setRangeZoomAxes(const QList<QCPHandle<QCPAxis>>& axes)
    {
        return this->apply([&](T& o) { o.setRangeZoomAxes(axes); });
    }
    Ret setRangeZoomAxes(const QList<QCPHandle<QCPAxis>>& horizontal, const QList<QCPHandle<QCPAxis>>& vertical)
    {
        return this->apply([&](T& o) { o.setRangeZoomAxes(horizontal, vertical); });
    }
    Ret setTitle(const QString& title)
    {
        return this->apply([&](T& o) { o.setTitle(title); });
    }
    Ret setTitle(const QString& title, const QCPTextStyle& style)
    {
        return this->apply([&](T& o) { o.setTitle(title, style); });
    }
};

#endif // QCP_LAYOUTELEMENT_AXISRECT_H
