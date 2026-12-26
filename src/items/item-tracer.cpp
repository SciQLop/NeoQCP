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

#include "item-tracer.h"

#include "../core.h"
#include "../misuse.h"
#include "../painting/draw-context.h"
#include "../plottables/graph-data.h"
#include "../plottables/plottable-graph.h"
#include <array>
#include <cmath>

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPItemTracer
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPItemTracer
  \brief Item that sticks to the data points of a QCPGraph component

  \image html QCPItemTracer.png "Tracer example. Blue dotted circles are anchors, solid blue discs
  are positions."

  The tracer can be connected with a component of a QCPGraph via \ref setGraph. Then it will automatically adopt
  the coordinate axes of the graph and update its \a position to be on the graph's data. This means
  the key stays controllable via \ref setGraphKey, but the value will follow the graph data. If a
  graph is connected, note that setting the coordinates of the tracer item directly via \a
  position will have no effect because they will be overriden in the next redraw (this is when the
  coordinate update happens).

  If the specified key in \ref setGraphKey is outside the key bounds of the graph, the tracer will
  stay at the corresponding end of the graph.

  With \ref setInterpolating you may specify whether the tracer may only stay exactly on data
  points or whether it interpolates data points linearly, if given a key that lies between two data
  points of the graph.

  The tracer has different visual styles, see \ref setStyle. It is also possible to make the tracer
  have no own visual appearance (set the style to \ref tsNone), and just connect other item
  positions to the tracer \a position (used as an anchor) via \ref
  QCPItemPosition::setParentAnchor.

  \note The tracer position is only automatically updated upon redraws. So when the data of the
  graph changes and immediately afterwards (without a redraw) the position coordinates of the
  tracer are retrieved, they will not reflect the updated data of the graph. In this case \ref
  updatePosition must be called manually, prior to reading the tracer coordinates.
*/

/*! \fn void QCPItemTracer::penChanged(const QPen& pen)

  This signal is emitted when \ref pen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemTracer::selectedPenChanged(const QPen& selectedPen)

  This signal is emitted when \ref selectedPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemTracer::brushChanged(const QBrush& brush)

  This signal is emitted when \ref brush changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemTracer::selectedBrushChanged(const QBrush& selectedBrush)

  This signal is emitted when \ref selectedBrush changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemTracer::sizeChanged(double size)

  This signal is emitted when \ref size changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemTracer::styleChanged(QCPItemTracer::TracerStyle style)

  This signal is emitted when \ref style changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemTracer::graphChanged(QCPGraph* graph)

  This signal is emitted when \ref graph changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemTracer::graphKeyChanged(double graphKey)

  This signal is emitted when \ref graphKey changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemTracer::interpolatingChanged(bool interpolating)

  This signal is emitted when \ref interpolating changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemTracer::componentChanged(int component)

  This signal is emitted when \ref component changes, after the plot delivers its deferred
  signals.
*/

QCPGraphOps<QCPGraph> QCPItemTracer::graph() const
{
    return qcp::makeHandle<QCPGraphOps<QCPGraph>>(mGraph);
}

/*!
  Creates a tracer item and sets default values.

  The item is built without a plot: its positions and anchors have no area until it is placed with
  QCustomPlot::add<T>() or QCPAxisRect::add<T>().
*/
QCPItemTracer::QCPItemTracer()
        : QCPItem()
        , position(createPosition(QLatin1String("position")))
        , mSize(6)
        , mStyle(tsCrosshair)
        , mGraphKey(0)
        , mInterpolating(false)
{
    raw(position)->assignCoords(0, 0);

    setBrush(Qt::NoBrush);
    setSelectedBrush(Qt::NoBrush);
    setPen(QPen(Qt::black));
    setSelectedPen(QPen(Qt::blue, 2));
}

QCPItemTracer::~QCPItemTracer() { }

/*!
  Sets the pen that will be used to draw the line of the tracer

  \see setSelectedPen, setBrush
*/
void QCPItemTracer::setPen(const QPen& pen)
{
    const QCPEmissionScope scope;
    if (pen == mPen)
        return;
    update();
    mPen = pen;
    qcpEmit(this, mParentPlot, &QCPItemTracer::penChanged, this->pen());
}

/*!
  Sets the pen that will be used to draw the line of the tracer when selected

  \see setPen, setSelected
*/
void QCPItemTracer::setSelectedPen(const QPen& pen)
{
    const QCPEmissionScope scope;
    if (pen == mSelectedPen)
        return;
    update();
    mSelectedPen = pen;
    qcpEmit(this, mParentPlot, &QCPItemTracer::selectedPenChanged, selectedPen());
}

/*!
  Sets the brush that will be used to draw any fills of the tracer

  \see setSelectedBrush, setPen
*/
void QCPItemTracer::setBrush(const QBrush& brush)
{
    const QCPEmissionScope scope;
    if (brush == mBrush)
        return;
    update();
    mBrush = brush;
    qcpEmit(this, mParentPlot, &QCPItemTracer::brushChanged, this->brush());
}

/*!
  Sets the brush that will be used to draw any fills of the tracer, when selected.

  \see setBrush, setSelected
*/
void QCPItemTracer::setSelectedBrush(const QBrush& brush)
{
    const QCPEmissionScope scope;
    if (brush == mSelectedBrush)
        return;
    update();
    mSelectedBrush = brush;
    qcpEmit(this, mParentPlot, &QCPItemTracer::selectedBrushChanged, selectedBrush());
}

/*!
  Sets the size of the tracer in pixels, if the style supports setting a size (e.g. \ref tsSquare
  does, \ref tsCrosshair does not).
*/
void QCPItemTracer::setSize(double size)
{
    const QCPEmissionScope scope;
    if (size == mSize)
        return;
    update();
    mSize = size;
    qcpEmit(this, mParentPlot, &QCPItemTracer::sizeChanged, this->size());
}

/*!
  Sets the style/visual appearance of the tracer.

  If you only want to use the tracer \a position as an anchor for other items, set \a style to
  \ref tsNone.
*/
void QCPItemTracer::setStyle(QCPItemTracer::TracerStyle style)
{
    const QCPEmissionScope scope;
    if (mStyle == style)
        return;
    update();
    mStyle = style;
    qcpEmit(this, mParentPlot, &QCPItemTracer::styleChanged, this->style());
}

/*!
  Sets the graph, and its component \a component, this tracer sticks to. The tracer \a position
  will be set to type QCPItemPosition::ptPlotCoords and the system of \a graph. Keys are read
  through the graph's 1D interface, values from the component.

  To free the tracer from any graph, set \a graph to \c nullptr. The tracer \a position can then be
  placed freely like any other item position. A tracer whose graph gets deleted while still
  attached to it, or whose graph lost the followed component, is neither drawn nor selectable, and
  \ref graph returns an empty handle once the graph is gone, until the next call of this function.

  A component outside the graph's columns is a misuse and nothing changes. A graph whose destructor
  has started is refused quietly, and the tracer keeps the graph it follows: a dying graph is not
  \c nullptr.

  \see setGraphKey, setComponent
*/
void QCPItemTracer::setGraph(const QCPHandle<QCPGraph>& graphHandle, int component)
{
    // Rule B: a graph on its way out is refused quietly before any misuse report, and nothing is
    // stored. A dying graph is not "no graph": the tracer keeps the graph it follows until that one
    // goes. A dying tracer takes no graph either, but a detach, which names none, still runs.
    const auto read = graphHandle.read(nullptr, "the graph handle is dead");
    if (read.refused())
        return;
    if (read.live() && qcp::detail::goingAway(this))
        return;
    QCPGraph* const graph = read.live();
    if (graph)
        QCP_CHECK_OR_RETURN(graph->isValidColumn(component),
                            "the component is outside the graph's columns");
    if (!graph && !liveTarget() && !mFollowsGraph)
        return;
    // Two signals: a slot of the first may delete the tracer.
    const QCPEmissionScope scope;
    const QCPGraph* const before = liveTarget();
    const int componentBefore = mComponent;
    if (QCPGraph* const previous = liveTarget())
        previous->removeDependent(QCPHandle<QCPLayerable>(this));
    update();
    if (graph && graph->parentPlot() == mParentPlot)
    {
        raw(position)->setType(QCPItemPosition::ptPlotCoords);
        raw(position)->setSystem(graph->system());
        mGraph = graph;
        mGraphBase = graph;
        mComponent = component;
        mFollowsGraph = true;
        // The tracer follows the graph's data wherever its own layer is: a data change must
        // repaint it even when the graph's layer is the only one the change marks.
        graph->addDependent(QCPHandle<QCPLayerable>(this));
        updatePosition();
    }
    else
    {
        if (graph)
            qDebug() << Q_FUNC_INFO << "graph isn't in same QCustomPlot instance as this item";
        mGraph = nullptr;
        mGraphBase = nullptr;
        mFollowsGraph = false;
    }
    if (liveTarget() != before)
        qcpEmit(this, mParentPlot, &QCPItemTracer::graphChanged, liveTarget());
    if (mComponent != componentBefore)
        qcpEmit(this, mParentPlot, &QCPItemTracer::componentChanged, mComponent);
}

void QCPItemTracer::setGraphRaw(QCPGraph* graph, int component)
{
    setGraph(QCPHandle<QCPGraph>(graph), component);
}

void QCPItemTracer::setComponent(int component)
{
    const QCPEmissionScope scope;
    QCPGraph* const graph = liveTarget();
    if (!graph)
        return; // no target: nothing to select a column of
    if (component == mComponent)
        return;
    QCP_CHECK_OR_RETURN(component >= 0 && graph->isValidColumn(component),
                        "the component is outside the graph's columns");
    update();
    mComponent = component;
    updatePosition();
    qcpEmit(this, mParentPlot, &QCPItemTracer::componentChanged, mComponent);
}

/*!
  Sets the key of the graph's data point the tracer will be positioned at. This is the only free
  coordinate of a tracer when attached to a graph.

  Depending on \ref setInterpolating, the tracer will be either positioned on the data point
  closest to \a key, or will stay exactly at \a key and interpolate the value linearly.

  \see setGraph, setInterpolating
*/
void QCPItemTracer::setGraphKey(double key)
{
    const QCPEmissionScope scope;
    if (key == mGraphKey)
        return;
    update();
    mGraphKey = key;
    qcpEmit(this, mParentPlot, &QCPItemTracer::graphKeyChanged, graphKey());
}

/*!
  Sets whether the value of the graph's data points shall be interpolated, when positioning the
  tracer.

  If \a enabled is set to false and a key is given with \ref setGraphKey, the tracer is placed on
  the data point of the graph which is closest to the key, but which is not necessarily exactly
  there. If \a enabled is true, the tracer will be positioned exactly at the specified key, and
  the appropriate value will be interpolated from the graph's data points linearly.

  \see setGraph, setGraphKey
*/
void QCPItemTracer::setInterpolating(bool enabled)
{
    const QCPEmissionScope scope;
    if (enabled == mInterpolating)
        return;
    update();
    mInterpolating = enabled;
    qcpEmit(this, mParentPlot, &QCPItemTracer::interpolatingChanged, interpolating());
}

namespace
{
//! The scatter shape a tracer style draws as one marker on plot coordinates.
QCPScatterStyle::ScatterShape markerShapeOf(QCPItemTracer::TracerStyle style)
{
    switch (style)
    {
        case QCPItemTracer::tsCircle:
            return QCPScatterStyle::ssCircle;
        case QCPItemTracer::tsSquare:
            return QCPScatterStyle::ssSquare;
        case QCPItemTracer::tsPlus:
            return QCPScatterStyle::ssPlus;
        default:
            return QCPScatterStyle::ssNone;
    }
}
} // namespace

/* inherits documentation from base class */
void QCPItemTracer::draw(QCPDrawContext& context) const
{
    // The position store deliberately does not mark the item (see QCPItemPosition): the graph's
    // data decides where the marker is, and reading it here must not dirty the tracer.
    const_cast<QCPItemTracer*>(this)->updatePosition();
    if (mStyle == tsNone || lostGraph())
        return;

    bool snapshot = false;
    const QCP::Position at = raw(position)->asPosition(&snapshot);
    // A tracer that follows a graph sits on plot coordinates: what it draws is data, so a pan only
    // shifts it and the recording is kept. The graph's revision makes it stale when the data moves.
    if (!snapshot && std::holds_alternative<QCP::Data>(at))
    {
        const QCP::Data point = std::get<QCP::Data>(at);
        const QPen pen = mainPen();
        if (mStyle == tsCrosshair)
        {
            if (!clipToAxisRect())
            {
                // An unclipped crosshair spans the widget, not the axis rect.
                context.recordEveryFrame();
                const QCP::Pixels centre = context.transform().map(QCP::Data { point.x, point.y });
                const QRect clip = clipRect();
                const auto at = [](double x, double y) { return QCP::Pixels { x, y }; };
                if (centre.y > clip.top() && centre.y < clip.bottom())
                    context.polyline(std::array<QCP::Position, 2> { at(clip.left(), centre.y),
                                                                   at(clip.right(), centre.y) },
                                     pen);
                if (centre.x > clip.left() && centre.x < clip.right())
                    context.polyline(std::array<QCP::Position, 2> { at(centre.x, clip.top()),
                                                                   at(centre.x, clip.bottom()) },
                                     pen);
                return;
            }
            // The clipped crosshair spans its axis rect, which is also its clip rect.
            context.polyline(std::array<QCP::Position, 2> { QCP::RatioXDataY { 0.0, point.y },
                                                            QCP::RatioXDataY { 1.0, point.y } },
                             pen);
            context.polyline(std::array<QCP::Position, 2> { QCP::DataXRatioY { point.x, 0.0 },
                                                            QCP::DataXRatioY { point.x, 1.0 } },
                             pen);
            return;
        }
        // The marker is one scatter symbol of the tracer's size, as the old painter drew it.
        const auto points = std::make_shared<const std::vector<QPointF>>(1, QPointF(point.x, point.y));
        context.markers(points, QCPScatterStyle(markerShapeOf(mStyle), pen, mainBrush(), mSize));
        return;
    }

    // A position in pixels or anchored is a snapshot of this frame: the recording is remade every
    // frame (P-5).
    context.recordEveryFrame();
    const QPointF center(raw(position)->pixelPosition());
    const double w = mSize / 2.0;
    const QRect clip = clipRect();
    const QPen pen = mainPen();
    const auto pixels = [](const QPointF& at)
    { return QCP::Pixels { at.x(), at.y() }; };
    switch (mStyle)
    {
        case tsNone:
            return;
        case tsPlus:
        {
            if (clip.intersects(QRectF(center - QPointF(w, w), center + QPointF(w, w)).toRect()))
            {
                context.polyline(std::array<QCP::Position, 2> { pixels(center + QPointF(-w, 0)),
                                                               pixels(center + QPointF(w, 0)) },
                                 pen);
                context.polyline(std::array<QCP::Position, 2> { pixels(center + QPointF(0, -w)),
                                                               pixels(center + QPointF(0, w)) },
                                 pen);
            }
            break;
        }
        case tsCrosshair:
        {
            if (center.y() > clip.top() && center.y() < clip.bottom())
                context.polyline(
                    std::array<QCP::Position, 2> {
                        QCP::Pixels { double(clip.left()), center.y() },
                        QCP::Pixels { double(clip.right()), center.y() } },
                    pen);
            if (center.x() > clip.left() && center.x() < clip.right())
                context.polyline(
                    std::array<QCP::Position, 2> {
                        QCP::Pixels { center.x(), double(clip.top()) },
                        QCP::Pixels { center.x(), double(clip.bottom()) } },
                    pen);
            break;
        }
        case tsCircle:
        {
            if (clip.intersects(QRectF(center - QPointF(w, w), center + QPointF(w, w)).toRect()))
                context.ellipse(pixels(center - QPointF(w, w)), pixels(center + QPointF(w, w)), pen,
                                mainBrush());
            break;
        }
        case tsSquare:
        {
            if (clip.intersects(QRectF(center - QPointF(w, w), center + QPointF(w, w)).toRect()))
                context.rect(pixels(center - QPointF(w, w)), pixels(center + QPointF(w, w)), pen,
                             mainBrush());
            break;
        }
    }
}

/*! \internal

  The revision of the graph whose data the recorded position came from: a new sample moves the
  tracer, so the recording is stale even though nothing on the tracer itself changed. An item
  anchored to this tracer follows it through the base's answer too, so both are hashed in order.
*/
quint64 QCPItemTracer::dependencyRevision() const
{
    const QCPGraph* const followed = liveTarget();
    const quint64 graph
        = followed ? qHashMulti(qcpDependencyKey(followed), mComponent) : 0;
    return qHashMulti(graph, QCPItem::dependencyRevision());
}

/*!
  If the tracer is connected with a graph (\ref setGraph), this function updates the tracer's \a
  position to reside on the graph data, depending on the configured key (\ref setGraphKey).

  It is called automatically on every redraw and normally doesn't need to be called manually. One
  exception is when you want to read the tracer coordinates via \a position and are not sure that
  the graph's data (or the tracer key with \ref setGraphKey) hasn't changed since the last redraw.
  In that situation, call this function before accessing \a position, to make sure you don't get
  out-of-date coordinates.

  If there is no graph set on this tracer, this function does nothing.
*/
void QCPItemTracer::updatePosition()
{
    QCPGraph* const graph = liveTarget();
    if (graph && mParentPlot)
    {
        if (!mParentPlot->plottablesRaw().contains(graph))
        {
            qDebug() << Q_FUNC_INFO << "graph not contained in QCustomPlot instance (anymore)";
            return;
        }
        QCPPlottableInterface1D* data = graph->interface1D().get();
        if (!data || mComponent < 0 || mComponent >= graph->componentCount())
            return;
        const qsizetype count = data->dataCount();
        if (count > 1)
        {
            const double firstKey = data->dataSortKey(0);
            const double lastKey = data->dataSortKey(count - 1);
            if (mGraphKey <= firstKey)
                raw(position)->assignCoords(firstKey, graph->componentValueAt(mComponent, 0));
            else if (mGraphKey >= lastKey)
                raw(position)->assignCoords(lastKey,
                                       graph->componentValueAt(mComponent, count - 1));
            else
            {
                qsizetype previous = data->findBegin(mGraphKey);
                if (previous < 0)
                    previous = 0;
                const qsizetype next = previous + 1;
                if (next >= count)
                    raw(position)->assignCoords(lastKey,
                                           graph->componentValueAt(mComponent, count - 1));
                else
                {
                    const double previousKey = data->dataSortKey(previous);
                    const double nextKey = data->dataSortKey(next);
                    const double previousValue
                        = graph->componentValueAt(mComponent, previous);
                    const double nextValue = graph->componentValueAt(mComponent, next);
                    if (mInterpolating)
                    {
                        double slope = 0;
                        if (!qFuzzyCompare(nextKey, previousKey))
                            slope = (nextValue - previousValue) / (nextKey - previousKey);
                        raw(position)->assignCoords(
                            mGraphKey,
                            (mGraphKey - previousKey) * slope + previousValue);
                    }
                    else if (mGraphKey < (previousKey + nextKey) * 0.5)
                        raw(position)->assignCoords(previousKey, previousValue);
                    else
                        raw(position)->assignCoords(nextKey, nextValue);
                }
            }
        }
        else if (count == 1)
            raw(position)->assignCoords(data->dataSortKey(0),
                                   graph->componentValueAt(mComponent, 0));
        else
            qDebug() << Q_FUNC_INFO << "graph has no data";
    }
}

/*! \internal

  Returns the pen that should be used for drawing lines. Returns mPen when the item is not selected
  and mSelectedPen when it is.
*/
QPen QCPItemTracer::mainPen() const
{
    return mSelected ? mSelectedPen : mPen;
}

/*! \internal

  Returns the brush that should be used for drawing fills of the item. Returns mBrush when the item
  is not selected and mSelectedBrush when it is.
*/
QBrush QCPItemTracer::mainBrush() const
{
    return mSelected ? mSelectedBrush : mBrush;
}
