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

#include "plottable.h"
#include "../coordinate-system.h"
#include "../layoutelements/area.h"

#include "axis/axis.h"
#include <QScopeGuard>
#include <QSet>
#include <utility>
#include "core.h"
#include "layoutelements/layoutelement-axisrect.h"
#include "datasource/feed-channel.h"
#include "datasource/pipeline-scheduler.h"
#include "layoutelements/layoutelement-legend.h"
#include "plottable1d.h"
#include "misuse.h"
#include "painting/painter.h"
#include "theme.h"

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPSelectionDecorator
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPSelectionDecorator
  \brief Controls how a plottable's data selection is drawn

  Each \ref QCPPlottable instance has one \ref QCPSelectionDecorator (accessible via \ref
  QCPPlottable::selectionDecorator) and uses it when drawing selected segments of its data.

  The selection decorator controls both pen (\ref setPen) and brush (\ref setBrush), as well as the
  scatter style (\ref setScatterStyle) if the plottable draws scatters. Since a \ref
  QCPScatterStyle is itself composed of different properties such as color shape and size, the
  decorator allows specifying exactly which of those properties shall be used for the selected data
  point, via \ref setUsedScatterProperties.

  A \ref QCPSelectionDecorator subclass instance can be passed to a plottable via \ref
  QCPPlottable::setSelectionDecorator, allowing greater customizability of the appearance
  of selected segments.

  Use \ref copyFrom to easily transfer the settings of one decorator to another one. This is
  especially useful since plottables take ownership of the passed selection decorator, and thus the
  same decorator instance can not be passed to multiple plottables.

  Selection decorators can also themselves perform drawing operations by reimplementing \ref
  drawDecoration, which is called by the plottable's draw method. The base class \ref
  QCPSelectionDecorator does not make use of this however. For example, \ref
  QCPSelectionDecoratorBracket draws brackets around selected data segments.
*/

/*!
  Creates a new QCPSelectionDecorator instance with default values
*/
QCPSelectionDecorator::QCPSelectionDecorator()
        : mPen(QColor(80, 80, 255), 2.5)
        , mBrush(Qt::NoBrush)
        , mUsedScatterProperties(QCPScatterStyle::spNone)
        , mPlottable(nullptr)
{
}

QCPSelectionDecorator::~QCPSelectionDecorator() { }

/*!
  Sets the pen that will be used by the parent plottable to draw selected data segments.
*/
void QCPSelectionDecorator::setPen(const QPen& pen)
{
    mStyled = true;
    mPen = pen;
    if (mPlottable)
        mPlottable->update(); // the decorator paints through the plottable, which records its look
}

/*!
  Sets the brush that will be used by the parent plottable to draw selected data segments.
*/
void QCPSelectionDecorator::setBrush(const QBrush& brush)
{
    mStyled = true;
    mBrush = brush;
    if (mPlottable)
        mPlottable->update();
}

/*!
  Sets the scatter style that will be used by the parent plottable to draw scatters in selected
  data segments.

  \a usedProperties specifies which parts of the passed \a scatterStyle will be used by the
  plottable. The used properties can also be changed via \ref setUsedScatterProperties.
*/
void QCPSelectionDecorator::setScatterStyle(const QCPScatterStyle& scatterStyle,
                                            QCPScatterStyle::ScatterProperties usedProperties)
{
    mStyled = true;
    mScatterStyle = scatterStyle;
    setUsedScatterProperties(usedProperties);
    if (mPlottable)
        mPlottable->update(); // the decorator paints through the plottable, which records its look
}

/*!
  Use this method to define which properties of the scatter style (set via \ref setScatterStyle)
  will be used for selected data segments. All properties of the scatter style that are not
  specified in \a properties will remain as specified in the plottable's original scatter style.

  \see QCPScatterStyle::ScatterProperty
*/
void QCPSelectionDecorator::setUsedScatterProperties(
    const QCPScatterStyle::ScatterProperties& properties)
{
    mStyled = true;
    mUsedScatterProperties = properties;
    if (mPlottable)
        mPlottable->update(); // the decorator paints through the plottable, which records its look
}

/*!
  Returns the scatter style that the parent plottable shall use for selected scatter points. The
  plottable's original (unselected) scatter style must be passed as \a unselectedStyle. Depending
  on the setting of \ref setUsedScatterProperties, the returned scatter style is a mixture of this
  selecion decorator's scatter style (\ref setScatterStyle), and \a unselectedStyle.

  \see setScatterStyle
*/
QCPScatterStyle
QCPSelectionDecorator::getFinalScatterStyle(const QCPScatterStyle& unselectedStyle) const
{
    QCPScatterStyle result(unselectedStyle);
    result.setFromOther(mScatterStyle, mUsedScatterProperties);

    // if style shall inherit pen from plottable (has no own pen defined), give it the selected
    // plottable pen explicitly, so it doesn't use the unselected plottable pen when used in the
    // plottable:
    if (!result.isPenDefined())
        result.setPen(mPen);

    return result;
}

/*!
  Copies all properties (e.g. color, fill, scatter style) of the \a other selection decorator to
  this selection decorator.
*/
void QCPSelectionDecorator::copyFrom(const QCPSelectionDecorator* other)
{
    mPen = other->mPen;
    mBrush = other->mBrush;
    mScatterStyle = other->mScatterStyle;
    mUsedScatterProperties = other->mUsedScatterProperties;
    mStyled = other->mStyled;
    if (mPlottable)
        mPlottable->update();
}

/*!
  This method is called by all plottables' draw methods to allow custom selection decorations to be
  drawn. Use the passed \a painter to perform the drawing operations. \a selection carries the data
  selection for which the decoration shall be drawn.

  The default base class implementation of \ref QCPSelectionDecorator has no special decoration, so
  this method does nothing.
*/
void QCPSelectionDecorator::drawDecoration([[maybe_unused]] QCPPainter* painter,
                                           [[maybe_unused]] QCPDataSelection selection)
{
}

/*! \internal

  This method is called as soon as a selection decorator is associated with a plottable, by a call
  to \ref QCPPlottable::setSelectionDecorator. This way the selection decorator can obtain a
  pointer to the plottable that uses it (e.g. to access data points via the \ref
  QCPPlottable::interface1D interface).

  If the selection decorator was already added to a different plottable before, this method aborts
  the registration and returns false.
*/
bool QCPSelectionDecorator::registerWithPlottable(QCPPlottable* plottable)
{
    if (!mPlottable)
    {
        mPlottable = plottable;
        return true;
    }
    else
    {
        qDebug() << Q_FUNC_INFO << "This selection decorator is already registered with plottable:"
                 << reinterpret_cast<quintptr>(mPlottable);
        return false;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPPlottable
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPPlottable
  \brief The abstract base class for all data representing objects in a plot.

  It defines a very basic interface like name, pen, brush, visibility etc. Since this class is
  abstract, it can't be instantiated. Use one of the subclasses or create a subclass yourself to
  create new ways of displaying data (see "Creating own plottables" below). Plottables that display
  one-dimensional data (i.e. data points have a single key dimension and one or multiple values at
  each key) are based off of the template subclass \ref QCPPlottable1D, see details
  there.

  All further specifics are in the subclasses, for example:
  \li A normal graph with possibly a line and/or scatter points \ref QCPGraph
  (typically created with \ref QCustomPlot::addGraph)
  \li A parametric curve: \ref QCPCurve
  \li A bar chart: \ref QCPBars
  \li A statistical box plot: \ref QCPStatisticalBox
  \li A color encoded two-dimensional map: \ref QCPColorMap
  \li An OHLC/Candlestick chart: \ref QCPFinancial

  \section plottables-subclassing Creating own plottables

  Subclassing directly from QCPPlottable is only recommended if you wish to display
  two-dimensional data like \ref QCPColorMap, i.e. two logical key dimensions and one (or more)
  data dimensions. If you want to display data with only one logical key dimension, you should
  rather derive from \ref QCPPlottable1D.

  If subclassing QCPPlottable directly, these are the virtual functions you implement:
  \li \ref draw(QCPDrawContext&), which records what the plottable draws
  \li \ref drawLegendIcon(QCPDrawContext&), optionally, to record an icon of its own
  \li \ref selectTest, optionally: the base answers a click from the recording
  \li \ref getKeyRange and \ref getValueRange, optionally: the base answers from the recording

  See the documentation of those functions for what they need to do, and
  docs/writing-a-plot-type.md for a worked example.

  Record positions as \c QCP::Data: the frame maps them to pixels, a vertical key axis included.

  Here are some important members you inherit from QCPPlottable:
  <table>
  <tr>
    <td>QCustomPlot *\b mParentPlot</td>
    <td>A pointer to the parent QCustomPlot instance. The parent plot is inferred from the axes that
  are passed in the constructor.</td>
  </tr><tr>
    <td>QString \b mName</td>
    <td>The name of the plottable.</td>
  </tr><tr>
    <td>QPen \b mPen</td>
    <td>The generic pen of the plottable. You should use this pen for the most prominent data
  representing lines in the plottable (e.g QCPGraph uses this pen for its graph lines and
  scatters)</td>
  </tr><tr>
    <td>QBrush \b mBrush</td>
    <td>The generic brush of the plottable. You should use this brush for the most prominent
  fillable structures in the plottable (e.g. QCPGraph uses this brush to control filling under the
  graph)</td>
  </tr><tr>
    <td>\ref QCPAxis* \b keyAxisRaw(), \b valueAxisRaw()</td>
    <td>The key and value axes this plottable draws through, raw: the cartesian system's
  projection, null in any other system (use \ref system() there). Call their QCPAxis::coordToPixel
  functions to translate coordinates to pixels in either the key or value dimension. Make sure to
  check whether the pointer is \c nullptr before using it. If one of the axes is null, don't draw
  the plottable.</td>
  </tr><tr>
    <td>\ref QCPSelectionDecorator \b mSelectionDecorator</td>
    <td>The currently set selection decorator which specifies how selected data of the plottable
  shall be drawn and decorated. When drawing your data, you must consult this decorator for the
  appropriate pen/brush before drawing unselected/selected data segments. Finally, you should call
  its \ref QCPSelectionDecorator::drawDecoration method at the end of your \ref draw
  implementation.</td>
  </tr><tr>
    <td>\ref QCP::SelectionType \b mSelectable</td>
    <td>In which composition, if at all, this plottable's data may be selected. Enforcing this
  setting on the data selection is done by QCPPlottable automatically.</td>
  </tr><tr>
    <td>\ref QCPDataSelection \b mSelection</td>
    <td>Holds the current selection state of the plottable's data, i.e. the selected data ranges
  (\ref QCPDataRange).</td>
  </tr>
  </table>
*/

/* start of documentation of inline functions */

/*! \fn bool QCPPlottable::selected() const

  Returns true if there are any data points of the plottable currently selected. Use \ref selection
  to retrieve the current \ref QCPDataSelection.
*/

/*! \fn QCPDataSelection QCPPlottable::selection() const

  Returns a \ref QCPDataSelection encompassing all the data points that are currently selected on
  this plottable.

  \see selected, setSelection, setSelectable
*/

/* end of documentation of inline functions */
/* start of documentation of the drawing virtuals */

/*! \fn void QCPPlottable::drawLegendIcon(QCPPainter *painter, const QRectF &rect) const
  \internal

  called by QCPLegend::draw (via QCPPlottableLegendItem::draw) to create a graphical representation
  of this plottable inside \a rect, next to the plottable name.

  The passed \a painter has its cliprect set to \a rect, so painting outside of \a rect won't
  appear outside the legend icon border.

  It replays the icon recording, fitted to \a rect: the plottable's drawing by default, or the
  summary a class records through \ref drawLegendIcon(QCPDrawContext&).
*/

/*! \fn QCPRange QCPPlottable::getKeyRange(bool &foundRange, QCP::SignDomain inSignDomain)
  const

  Returns the coordinate range that all data in this plottable span in the key axis dimension. For
  logarithmic plots, one can set \a inSignDomain to either \ref QCP::sdNegative or \ref
  QCP::sdPositive in order to restrict the returned range to that sign domain. E.g. when only
  negative range is wanted, set \a inSignDomain to \ref QCP::sdNegative and all positive points
  will be ignored for range calculation. For no restriction, just set \a inSignDomain to \ref
  QCP::sdBoth (default). \a foundRange is an output parameter that indicates whether a range could
  be found or not. If this is false, you shouldn't use the returned range (e.g. no points in data).

  The default answers this from the recording's data box, without the log rule: a side that
  reaches zero stays, since the range is data, not an item index.

  Note that \a foundRange is not the same as \ref QCPRange::validRange, since the range returned by
  this function may have size zero (e.g. when there is only one data point). In this case \a
  foundRange would return true, but the returned range is not a valid range in terms of \ref
  QCPRange::validRange.

  \see rescaleAxes, getValueRange
*/

/*! \fn QCPRange QCPPlottable::getValueRange(bool &foundRange, QCP::SignDomain inSignDomain,
  const QCPRange &inKeyRange) const

  Returns the coordinate range that the data points in the specified key range (\a inKeyRange) span
  in the value axis dimension. For logarithmic plots, one can set \a inSignDomain to either \ref
  QCP::sdNegative or \ref QCP::sdPositive in order to restrict the returned range to that sign
  domain. E.g. when only negative range is wanted, set \a inSignDomain to \ref QCP::sdNegative and
  all positive points will be ignored for range calculation. For no restriction, just set \a
  inSignDomain to \ref QCP::sdBoth (default). \a foundRange is an output parameter that indicates
  whether a range could be found or not. If this is false, you shouldn't use the returned range
  (e.g. no points in data).

  If \a inKeyRange has both lower and upper bound set to zero (is equal to <tt>QCPRange()</tt>),
  all data points are considered, without any restriction on the keys.

  The default answers this from the recording's data box, which keeps no values per key: it ignores
  \a inKeyRange. A subclass that needs the visible-key rule overrides this function, as \ref
  QCPBars does.

  Note that \a foundRange is not the same as \ref QCPRange::validRange, since the range returned by
  this function may have size zero (e.g. when there is only one data point). In this case \a
  foundRange would return true, but the returned range is not a valid range in terms of \ref
  QCPRange::validRange.

  \see rescaleAxes, getKeyRange
*/

/* end of documentation of the drawing virtuals */
/* start of documentation of signals */

/*! \fn void QCPPlottable::penChanged(const QPen& pen)

  This signal is emitted when \ref setPen changes \ref pen, after the plot delivers its deferred
  signals. A call that only re-pens the components of a line repaints and emits nothing.
*/

/*! \fn void QCPPlottable::selectionChanged()

  This signal is emitted when the selection state of this plottable has changed, either by user
  interaction or by a direct call to \ref setSelection. The slot reads \ref selected to learn
  whether any points are selected, and \ref selection for the selected data ranges.

  \see setSelection
*/

/*! \fn void QCPPlottable::selectableChanged()

  This signal is emitted when the selectability of this plottable has changed. The slot reads
  \ref selectable.

  \see setSelectable
*/

/*! \fn void QCPPlottable::nameChanged(const QString& name)

  This signal is emitted when \ref name changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPPlottable::antialiasedFillChanged(bool antialiasedFill)

  This signal is emitted when \ref antialiasedFill changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPPlottable::antialiasedScattersChanged(bool antialiasedScatters)

  This signal is emitted when \ref antialiasedScatters changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPPlottable::brushChanged(const QBrush& brush)

  This signal is emitted when \ref brush changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPPlottable::keyAxisChanged(QCPAxis* keyAxis)

  This signal is emitted when \ref keyAxis changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPPlottable::valueAxisChanged(QCPAxis* valueAxis)

  This signal is emitted when \ref valueAxis changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPPlottable::selectionDecoratorChanged(QCPSelectionDecorator*
  selectionDecorator)

  This signal is emitted when \ref selectionDecorator changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPPlottable::dataCommitted()

  This signal is emitted when new data has reached the plottable's model: once per installed data
  source, and once for a deferred swap when it commits. The new data is drawn at the next repaint;
  \ref QCustomPlot::afterReplot says when the screen has caught up.

  The getters read the displayed data. While a deferred swap is pending, \ref
  QCPGraph::hasPendingData tells you it is staged and \ref QCPGraph::editedDataSource names the
  staged source. A viewport pan or zoom does not emit this signal.

  Calling setDataSource(nullptr) on a colour map or a histogram sends no dataCommitted. On a
  waterfall graph, the style setters (offset mode, uniform spacing, offsets, normalization, gain)
  send dataCommitted because they rebuild the shown values.
*/

/* end of documentation of signals */

void QCPPlottable::emitDataCommitted()
{
    qcpEmit(this, mParentPlot, &QCPPlottable::dataCommitted);
}

/*!
  Constructs an abstract plottable with no axes and no area: a plottable is built from its own
  arguments, and placed - bound to an axis rect's coordinate system - when it is added (see
  QCPAxisRect::add<T>() and QCustomPlot::add<T>()).

  \a required is what a frame must offer to draw this plottable; it is fixed at construction, and a
  frame that lacks one of these capabilities refuses the plottable at placement (see systemAdmits).

  Since QCPPlottable is an abstract class that defines the basic interface to plottables,
  it can't be directly instantiated.

  You probably want one of the subclasses like \ref QCPGraph or \ref QCPCurve instead.
*/
namespace
{
//! Whether \a system hands its plottables the 2.x axis pair: only today's cartesian frame does. A
//! plottable with no system at all keeps the axes it was built from; it is never drawn.
bool projectsOntoAxes(const QCPCoordinateSystem* system)
{
    return !system || system->kind() == QCPTransform::Kind::Cartesian;
}

} // namespace

bool QCPPlottable::systemAdmits(const QCPCoordinateSystem* system,
                                        QCP::Capabilities required)
{
    if (!system)
        return false;
    constexpr QCP::Capabilities axisPair
        = QCP::capRectangular | QCP::capStraightKey | QCP::capLanes | QCP::capColourScale;
    if ((required & axisPair) && system->kind() != QCPTransform::Kind::Cartesian)
    {
        qcp::reportMisuse(Q_FUNC_INFO,
                          "only a cartesian system hands out the axis pair this plottable needs");
        return false;
    }
    if (required & ~system->capabilities())
    {
        qcp::reportMisuse(Q_FUNC_INFO,
                          "the coordinate system lacks a capability this plottable needs");
        return false;
    }
    return true;
}

/*! \fn void QCPPlottable::systemChanged(QCPCoordinateSystem* system)

  This signal is emitted when \ref system changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPPlottable::wantsLegendChanged(bool wantsLegend)

  This signal is emitted when \ref wantsLegend changes, after the plot delivers its deferred
  signals.
*/

QCPPlottable::QCPPlottable(QCP::Capabilities required)
        : QCPLayerable(nullptr, QString(), nullptr)
        , mName()
        , mAntialiasedFill(true)
        , mAntialiasedScatters(true)
        , mPen(Qt::black)
        , mBrush(Qt::NoBrush)
        , mSystem(nullptr)
        , mRequiredCapabilities(required)
        , mSelectable(QCP::stWhole)
        , mSelectionDecorator(nullptr)
        , mKeyAxis(nullptr)
        , mValueAxis(nullptr)
{
    setSelectionDecorator(std::make_unique<QCPSelectionDecorator>());
    mBusyDebounceTimer.setSingleShot(true);
    connect(&mBusyDebounceTimer, &QTimer::timeout, this, &QCPPlottable::onDebounceTimeout);
    // Detached: no plot, no layer. A frame this one cannot be drawn in reports the refusal once at
    // placement (see systemAdmits), so the first draw owes no second report.
    mReportedLostAxis = true;
}

/*! \internal

  dependentLayers() raw: the default converts the public list (K8).
*/
QList<QCPLayer*> QCPPlottable::dependentLayersRaw() const
{
    return qcp::pointers(dependentLayers());
}

QCPAxisRect* QCPPlottable::axisRectOf(const QCPAxis* axis)
{
    return axis ? axis->axisRectRaw() : nullptr;
}

QCPHandle<QCPArea> QCPPlottable::area() const
{
    return QCPHandle<QCPArea>(mSystem ? mSystem->area().get() : nullptr);
}

QCPPlottable::~QCPPlottable()
{
    beginTeardown(this);
    closeFeed(); // before the slots below: one may open an event loop
    // The group's membersChanged and the plot's plottableDestroyed reach user slots while this
    // object is on its way out: asking to remove it again is not a mistake.
    if (mRegisteredPlot)
        leavePlotOnDestruction();
    // The parts this level hands out go now: the decorator below, and the member a resolver reads
    // for interface1D(). The reports above still read the decorator (a slot may set its pen), so
    // this level declares them gone only once they have run. A derived class that freed its own
    // parts earlier declared its own level: this call covers the base class's window.
    beginPartsFreed<QCPPlottable>();
    if (mSelectionDecorator)
    {
        delete mSelectionDecorator;
        mSelectionDecorator = nullptr;
    }
}

void QCPPlottable::retireParts()
{
    mBusyDebounceTimer.stop();
    closeFeed();
}

std::shared_ptr<qcp::detail::FeedChannel> QCPPlottable::feedChannel()
{
    if (qcp::detail::goingAway(this))
        closeFeed();
    else if (!mFeedChannel)
        mFeedChannel = std::make_shared<qcp::detail::FeedChannel>();
    return mFeedChannel;
}

void QCPPlottable::closeFeed()
{
    if (mFeedChannel)
        mFeedChannel->close();
}

void QCPPlottable::runFeedCall(const std::function<void(QCPPlottable&)>& call)
{
    const bool outer = std::exchange(mBeingFed, true);
    const auto restore = qScopeGuard(
        [alive = QPointer<QCPPlottable>(this), outer]
        {
            if (alive) // a slot of the call may delete the plottable
                alive->mBeingFed = outer;
        });
    call(*this);
}

/*!
  Replays the recording that \ref draw(QCPDrawContext&) made.
*/
void QCPPlottable::draw(QCPPainter* painter)
{
    mCore.paint(*this, *painter, view());
}

//! What the core reads from this plottable this frame.
QCPDrawnView QCPPlottable::view() const
{
    return qcpDrawnViewOf(*this, clipRect());
}

//! What the recording occupies in data coordinates.
std::optional<QCPDataBox> QCPPlottable::drawnDataRange() const
{
    return mCore.dataRange(*this, view());
}

//! The pixel distance from \a at to the recording, or none when it missed.
std::optional<double> QCPPlottable::hitTest(QCP::Pixels at, QVariant* details) const
{
    return mCore.hitTest(*this, at, details, view());
}

namespace qcp::detail
{
std::optional<FollowedRows> followedRows(const QCPPlottableInterface1D& data, double key,
                                         bool interpolating)
{
    const qsizetype count = data.dataCount();
    if (count <= 0)
        return std::nullopt;
    if (count == 1)
        return FollowedRows { 0, 0, 0.0 };
    const double firstKey = data.dataSortKey(0);
    const double lastKey = data.dataSortKey(count - 1);
    if (key <= firstKey)
        return FollowedRows { 0, 0, 0.0 };
    if (key >= lastKey)
        return FollowedRows { count - 1, count - 1, 0.0 };
    qsizetype previous = data.findBegin(key);
    if (previous < 0)
        previous = 0;
    const qsizetype next = qMin(previous + 1, count - 1);
    if (next == previous)
        return FollowedRows { previous, previous, 0.0 };
    const double previousKey = data.dataSortKey(previous);
    const double nextKey = data.dataSortKey(next);
    if (interpolating)
    {
        const double fraction
            = nextKey > previousKey ? (key - previousKey) / (nextKey - previousKey) : 0.0;
        return FollowedRows { previous, next, fraction };
    }
    if (key < (previousKey + nextKey) * 0.5)
        return FollowedRows { previous, previous, 0.0 };
    return FollowedRows { next, next, 0.0 };
}
} // namespace qcp::detail

std::optional<QCP::Data> QCPPlottable::followedPoint(double, int, bool) const
{
    return std::nullopt;
}

/*!
  A click inside the axis rect hits the recording. \a details then names the whole recording as a
  data selection: the recording keeps no per-point index to hand out, and an empty selection would
  make the click select nothing. A hit that names only a part keeps the part in its details map and
  carries that same whole-recording selection beside it, under "selection".
*/
double QCPPlottable::selectTest(const QPointF& pos, bool onlySelectable,
                                        QVariant* details) const
{
    // Built-in plottables miss outside the axis rect unless the plot opts in: their geometry may
    // still be painted there (an unclipped plottable), but a click does not grab it.
    if (!mSystem || !mSystem->contains(pos))
        return -1;

    const double hit = mCore.selectTest(*this, pos, onlySelectable, details, view());
    if (hit < 0 || !details)
        return hit;
    // The whole-plottable selection the details fall back on when the hit names no datum.
    const auto wholeSelection = [this]() -> std::optional<QVariant>
    {
        const QCPPlottableInterface1D* iface = const_cast<QCPPlottable*>(this)->doInterface1D();
        const qsizetype count = iface ? iface->dataCount() : 1;
        return QVariant::fromValue(QCPDataSelection(QCPDataRange(0, count)));
    };
    if (details->isValid() && !qcp::hitSelection(*details).isEmpty())
        return hit;
    // A tagged hit names one datum of this plottable: the caller gets a one-point selection, so a
    // click selects the row it landed on rather than everything the plottable holds.
    if (const auto index = qcp::hitDataIndex(*details); index && *index >= 0)
    {
        *details = QVariant::fromValue(QCPDataSelection(QCPDataRange(*index, *index + 1)));
        return hit;
    }
    // A hit that names only a part keeps its map, where the caller reads the part with qcpHitPart,
    // and carries the whole-plottable selection beside it: an empty selection would make the click
    // deselect the plottable it just hit.
    const auto whole = wholeSelection();
    if (!whole)
        return -1;
    if (qcpHitPart(*details) >= 0)
    {
        QVariantMap map = details->toMap();
        map.insert(QStringLiteral("selection"), *whole);
        *details = map;
        return hit;
    }
    *details = *whole;
    return hit;
}

//! The pixels a pan may shift this plottable's layer by instead of repainting it.
QPointF QCPPlottable::stallPixelOffset() const
{
    return mCore.stallOffset(*this, view());
}

/*!
  The setter rule: a new content generation, then the layer mark the base needs and the dependents
  that draw this plottable's data. A pan or a zoom never reaches it, so a range change still reuses
  the recording.
*/
void QCPPlottable::update()
{
    if (!mCore.newGeneration())
        return;
    QCPLayerable::update();
    markDependentsDirty();
}

/*!
  Registers \a dependent, a layerable whose drawing follows this plottable's data, so a content
  change repaints it wherever its own layer is. A null or already registered layerable is ignored.
*/
void QCPPlottable::addDependent(const QCPHandle<QCPLayerable>& dependent)
{
    const auto read = dependent.read(nullptr, "the dependent handle is dead");
    if (read.refused())
        return;
    QCPLayerable* const added = read.live();
    // mDependents holds QObject-tracked pointers, so a late entry would not dangle -- but the
    // plottable going away takes no new dependent.
    if (qcp::detail::goingAway(this))
        return;
    if (added && !mDependents.contains(added))
        mDependents.append(added);
}

/*!
  Unregisters \a dependent. A dependent that dies without calling this is forgotten on the next
  content change.
*/
void QCPPlottable::removeDependent(const QCPHandle<QCPLayerable>& dependent)
{
    const auto read = dependent.read("no dependent given", "the dependent handle is dead");
    if (read.refused() && read.state() != qcp::HandleState::GoingAway)
        return;
    if (QCPLayerable* const leaving = read.live())
        mDependents.removeAll(leaving);
    // A dependent on its way out still leaves the list: the list holds tracked pointers, and a
    // half-destroyed fill between two lines must not be marked dirty. It still is a QCPLayerable
    // here (its own destructor is what called this), so the cast names the entry it is.
    else if (read.state() == qcp::HandleState::GoingAway)
        mDependents.removeAll(static_cast<QCPLayerable*>(dependent.object()));
}

/*!
  Marks every live dependent dirty. Dependents may depend on each other (two graphs filled to one
  another, ...): a thread-local visit set stops the walk at a plottable already being marked, so a
  cycle marks each object once. A dependent that is not itself a plottable (a tracer, an item) ends
  its own branch.
*/
void QCPPlottable::markDependentsDirty()
{
    // Nearly every plottable has no dependent, and this runs on every setter: no set work then.
    if (mDependents.isEmpty())
        return;
    static thread_local QSet<const QCPPlottable*> beingMarked;
    if (beingMarked.contains(this))
        return;
    beingMarked.insert(this);
    struct RemoveOnExit
    {
        QSet<const QCPPlottable*>& set;
        const QCPPlottable* self;
        ~RemoveOnExit() { set.remove(self); }
    } removeOnExit { beingMarked, this };

    for (int i = int(mDependents.size()) - 1; i >= 0; --i)
    {
        QCPLayerable* dependent = mDependents.at(i).data();
        if (!dependent)
            mDependents.removeAt(i);
        else
            dependent->update();
    }
}

// Those that drew this plottable's data for another key range, and only moved since. One that is
// hidden may be shown again without any other change: it loses its recording too, and asks for no frame.
void QCPPlottable::updateMovedDependents()
{
    const QList<QPointer<QCPLayerable>> dependents = mDependents;
    for (const QPointer<QCPLayerable>& dependent : dependents)
    {
        auto* plottable = qobject_cast<QCPPlottable*>(dependent.data());
        if (!plottable || !plottable->mCore.drawnForAnotherRange(plottable->view()))
            continue;
        if (plottable->realVisibility())
            plottable->update();
        else
            plottable->mCore.dropRecording();
    }
}

QCPRange QCPPlottable::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    return qcpDrawnRange(mCore.dataRange(*this, view(), false), QCPDrawnSide::Key, foundRange,
                         inSignDomain);
}

QCPRange QCPPlottable::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                             const QCPRange& inKeyRange) const
{
    Q_UNUSED(inKeyRange) // simplify: a box keeps no per-key values, so it cannot be narrowed
    return qcpDrawnRange(mCore.dataRange(*this, view(), false), QCPDrawnSide::Value, foundRange,
                         inSignDomain);
}

//! Replays the icon recording, fitted to \a rect, with this plottable's antialiasing: the replay
//! keeps the painter's, which is the legend row's.
void QCPPlottable::drawLegendIcon(QCPPainter* painter, const QRectF& rect) const
{
    applyDefaultAntialiasingHint(painter);
    if (!legendIconAntialiased())
        painter->setAntialiasing(false);
    mCore.paintIcon(*this, *painter, rect, view());
}

/*!
   The name is the textual representation of this plottable as it is displayed in the legend
   (\ref QCPLegend). It may contain any UTF-8 characters, including newlines.
*/
/*! \internal

  Marks the legend rows that show \a plottable, in every legend the layout contains: the default
  legend sits in an axis rect's inset layout, so the walk descends the whole element tree. Raw, so a
  name change pays no handle per legend row (K8).
*/
void QCPPlottable::markLegendRows(QCPLayoutElement* element, QCPPlottable* plottable)
{
    if (!element)
        return;
    if (auto* legend = qobject_cast<QCPLegend*>(element))
    {
        for (int i = 0; i < legend->itemCount(); ++i)
        {
            QCPLegendItem* item = legend->itemRaw(i);
            auto* row = qobject_cast<QCPPlottableLegendItem*>(item);
            if (!row || row->plottableRaw() != plottable)
                continue;
            item->update();
            legend->update(); // the row may not carry the legend's layer yet
        }
    }
    for (QCPLayoutElement* child : element->elementsRaw(false))
        markLegendRows(child, plottable);
}

void QCPPlottable::setName(const QString& name)
{
    const QCPEmissionScope scope;
    if (name == mName)
        return;
    if (mParentPlot) // an orphan plottable has no legend to mark, but still has a name
        markLegendRows(mParentPlot->plotLayout(), this);
    mName = name;
    qcpEmit(this, mParentPlot, &QCPPlottable::nameChanged, this->name());
}

/*!
  Sets whether fills of this plottable are drawn antialiased or not.

  Note that this setting may be overridden by \ref QCustomPlot::setAntialiasedElements and \ref
  QCustomPlot::setNotAntialiasedElements.
*/
void QCPPlottable::setAntialiasedFill(bool enabled)
{
    const QCPEmissionScope scope;
    if (mAntialiasedFill == enabled)
        return;
    update();
    mAntialiasedFill = enabled;
    qcpEmit(this, mParentPlot, &QCPPlottable::antialiasedFillChanged, antialiasedFill());
}

/*!
  Sets whether the scatter symbols of this plottable are drawn antialiased or not.

  Note that this setting may be overridden by \ref QCustomPlot::setAntialiasedElements and \ref
  QCustomPlot::setNotAntialiasedElements.
*/
void QCPPlottable::setAntialiasedScatters(bool enabled)
{
    const QCPEmissionScope scope;
    if (mAntialiasedScatters == enabled)
        return;
    update();
    mAntialiasedScatters = enabled;
    qcpEmit(this, mParentPlot, &QCPPlottable::antialiasedScattersChanged,
            antialiasedScatters());
}

/*!
  The pen is used to draw basic lines that make up the plottable representation in the
  plot.

  For example, the \ref QCPGraph subclass draws its graph lines with this pen.

  \see setBrush
*/
void QCPPlottable::setPen(const QPen& pen)
{
    const QCPEmissionScope scope;
    mPenThemed = false; // a colour named here is the plottable's own, even one it already shows
    if (mPen == pen)
        return;
    update();
    mPen = pen;
    qcpEmit(this, mParentPlot, &QCPPlottable::penChanged, mPen);
}

/*!
  The brush is used to draw basic fills of the plottable representation in the
  plot. The Fill can be a color, gradient or texture, see the usage of QBrush.

  For example, the \ref QCPGraph subclass draws the fill under the graph with this brush, when
  it's not set to Qt::NoBrush.

  \see setPen
*/
void QCPPlottable::setBrush(const QBrush& brush)
{
    const QCPEmissionScope scope;
    mBrushThemed = false; // as with the pen: naming a brush claims it
    if (mBrush == brush)
        return;
    update();
    mBrush = brush;
    qcpEmit(this, mParentPlot, &QCPPlottable::brushChanged, this->brush());
}

/*!
  The colour this plottable draws in when nobody gave it one: the plot theme's cycle at
  \ref cycleIndex() plus \a component, or QCPTheme::defaultColorCycle() without a plot. A theme
  change recolours the plottables that take their colour from the cycle.
*/
QColor QCPPlottable::cycleColor(int component) const
{
    const QCPTheme* theme = mParentPlot ? mParentPlot->theme().get() : nullptr;
    const QList<QColor> cycle = theme ? theme->colorCycle() : QCPTheme::defaultColorCycle();
    return cycle[(qMax(0, mCycleIndex) + component) % cycle.size()];
}

/*!
  Joins \a area's colour cycle: the plottable takes the area's next index, and one per component it
  draws (\ref cycleSlots()), so a three-column graph leaves the next three colours for the
  plottables added after it. The area's counter only moves forward: removing a plottable does not
  recolour the ones that came after it.
*/
void QCPPlottable::joinCycle(QCPArea* area)
{
    if (!area)
        return;
    mCycleSlots = qMax(0, cycleSlots());
    if (mCycleSlots == 0) // draws no colour of its own: the next plottable keeps the index
    {
        mCycleIndex = -1;
        applyCycleColors();
        return;
    }
    mCycleIndex = area->nextCycleIndex();
    area->advanceCycleIndices(mCycleSlots);
    cycleJoined();
    applyCycleColors();
}

/*! \internal

  The cycle offset of a column that arrives after the plottable joined: the area's next index, so a
  plottable added between this one and its data never shares its colour.
*/
int QCPPlottable::takeCycleOffset()
{
    QCPArea* own = area().get();
    if (!own)
        return mCycleSlots++;
    const int offset = own->nextCycleIndex() - qMax(0, mCycleIndex);
    own->advanceCycleIndices(1);
    ++mCycleSlots;
    return offset;
}

/*! \internal

  A plottable that grew a component takes the colours it now needs. Only the growth moves the
  counter: the colours it already had were taken when it joined.
*/
void QCPPlottable::reserveCycleSlots(int count)
{
    if (mCycleSlots <= 0)
        return;
    count = qMax(1, count);
    if (count <= mCycleSlots)
        return;
    if (QCPArea* own = area().get())
        own->advanceCycleIndices(count - mCycleSlots);
    mCycleSlots = count;
}

/*! \internal

  Re-reads the cycle: called when the plottable is added and when the theme changes. A pen that
  still comes from the cycle takes the new colour, an explicit one keeps its own; the components
  follow through cycleColorsChanged().
*/
void QCPPlottable::applyCycleColors()
{
    if (cycleSlots() <= 0) // the colour it draws is its own, whatever the cycle says
        return;
    bool moved = false;
    if (mPenThemed)
    {
        const QColor color = cycleColor();
        if (mPen.color() != color)
        {
            mPen.setColor(color);
            moved = true;
            qcpEmit(this, mParentPlot, &QCPPlottable::penChanged, mPen);
        }
    }
    if (mBrushThemed && mBrush.style() != Qt::NoBrush)
    {
        QColor color = cycleColor();
        color.setAlpha(mBrush.color().alpha()); // a fill keeps the transparency it was given
        if (mBrush.color() != color)
        {
            mBrush.setColor(color);
            moved = true;
            qcpEmit(this, mParentPlot, &QCPPlottable::brushChanged, mBrush);
        }
    }
    if (!moved)
        return; // a theme change that names no new colour for this plottable repaints nothing
    cycleColorsChanged();
    update();
}

/*!
  The key axis of a plottable can be set to any axis of a QCustomPlot, as long as it is orthogonal
  to the plottable's value axis. This function performs no checks to make sure this is the case.
  The typical mathematical choice is to use the x-axis (QCustomPlot::xAxis) as key axis and the
  y-axis (QCustomPlot::yAxis) as value axis.

  Normally, the key and value axes are set in the constructor of the plottable (or \ref
  QCustomPlot::addGraph when working with QCPGraphs through the dedicated graph interface).

  \see setValueAxis
*/
void QCPPlottable::setKeyAxis(const QCPHandle<QCPAxis>& axis)
{
    const auto read = axis.read(nullptr, "the key axis handle is dead");
    if (read.refused())
        return;
    QCP_CHECK_OR_RETURN(!read.live() || read.live()->parentPlot() == mParentPlot,
                        "the axis belongs to another plot", );
    resolveAxes(read.live(), valueAxisRaw());
}

void QCPPlottable::setValueAxis(const QCPHandle<QCPAxis>& axis)
{
    const auto read = axis.read(nullptr, "the value axis handle is dead");
    if (read.refused())
        return;
    QCP_CHECK_OR_RETURN(!read.live() || read.live()->parentPlot() == mParentPlot,
                        "the axis belongs to another plot", );
    resolveAxes(keyAxisRaw(), read.live());
}

//! The 2.x pair resolves to the system of that pair on the axes' area; the pair itself stays the
//! projection a non-cartesian system cannot answer.
void QCPPlottable::resolveAxes(QCPAxis* key, QCPAxis* value)
{
    // A dying axis, or the area it draws in, is going away: joining the system it still names would
    // leave the live one this plottable has, for a rect that is already deleting its plottables. A
    // dying plottable is not handed a new binding either. Quiet, and the binding stays what it was.
    if (qcp::detail::goingAway(this) || qcp::detail::goingAwayWithArea(key)
        || qcp::detail::goingAwayWithArea(value))
        return;
    QCPCoordinateSystem* resolved = qcp::detail::systemOfAxes(key, value);
    const QCPAxis* keyBefore = keyAxisRaw();
    const QCPAxis* valueBefore = valueAxisRaw();
    if (mSystem.names(resolved))
    {
        if (projectsOntoAxes(resolved))
        {
            mKeyAxis = key;
            mValueAxis = value;
        }
        update();
        systemDidChange();
        return axesMoved(keyBefore, valueBefore);
    }
    if (!resolved)
    {
        // The system and the axes signal: a slot of the first may delete this plottable.
        const QCPEmissionScope scope;
        const bool hadSystem = mSystem;
        if (hadSystem)
            systemWillChange(nullptr);
        mSystem = nullptr;
        mKeyAxis = key;
        mValueAxis = value;
        update();
        systemDidChange();
        if (hadSystem)
            qcpEmit(this, mParentPlot, &QCPPlottable::systemChanged,
                    static_cast<QCPCoordinateSystem*>(nullptr));
        return axesMoved(keyBefore, valueBefore);
    }
    setSystemRaw(resolved);
}

void QCPPlottable::setSystem(const QCPHandle<QCPCoordinateSystem>& system)
{
    const auto read = system.read(nullptr, "the coordinate system handle is dead");
    if (read.refused())
        return;
    setSystemRaw(read.live());
}

void QCPPlottable::setPipelineScheduler(const QCPHandle<QCPPipelineScheduler>& scheduler)
{
    const auto read = scheduler.read(nullptr, "the scheduler handle is dead");
    if (read.refused())
        return;
    doSetPipelineScheduler(read.live());
}

void QCPPlottable::setSystemRaw(QCPCoordinateSystem* system)
{
    if (mSystem.names(system))
        return;
    // A dying system, or the dying area it belongs to, is going away: joining it would leave this
    // plottable hanging on a frame that is being freed, and the plot check below would read the
    // dying area's state. A dying plottable joins none either. Quiet. Asked here rather than in
    // doSetSystemRaw so that no family's own refusal can report first.
    if (qcp::detail::goingAway(this) || qcp::detail::goingAwayWithArea(system))
        return;
    doSetSystemRaw(system);
}

void QCPPlottable::doSetSystemRaw(QCPCoordinateSystem* system)
{
    if (system)
    {
        QCP_CHECK_OR_RETURN(system->area() && system->area()->parentPlot() == mParentPlot,
                            "the coordinate system belongs to another plot");
        // One place decides what a system can host: the constructor and every setSystem agree.
        if (!systemAdmits(system, requiredCapabilities()))
            return;
    }
    const QCPAxis* keyBefore = keyAxisRaw();
    const QCPAxis* valueBefore = valueAxisRaw();
    // A late join (registerJoinedPlottable) and the axes signal: everything waits until the frame
    // is taken, as a slot may delete this plottable or the plot.
    const QCPEmissionScope scope;
    systemWillChange(system);
    mSystem = system;
    // The area it draws in is the one it hangs on: hiding the area it left must not hide it, and
    // an onlyVisible rescale of the new area must find it.
    setParentLayerable(system ? system->area() : nullptr);
    // The area it hangs on decides its layer too: an inset's data layer, above the inset's opaque
    // background, and the plot's "main" again when it leaves one.
    if (mParentPlot)
        mParentPlot->followAreaLayer(this, system ? system->area() : nullptr);
    mKeyAxis = system && projectsOntoAxes(system) ? qobject_cast<QCPAxis*>(system->keyAxis())
                                                  : nullptr;
    mValueAxis = system && projectsOntoAxes(system) ? qobject_cast<QCPAxis*>(system->valueAxis())
                                                    : nullptr;
    // A plottable told to drop its system is inert on purpose: it draws nothing and says nothing.
    // A system that goes away under it is reported once, on the next draw, by dropSystem() below.
    mReportedLostAxis = mSystem == nullptr;
    // A plottable refused at construction registered nowhere. A later system that accepts it joins
    // the plot through the one path adoption uses: lists, legend row, graph list, colour scale.
    if (mSystem && !mRegisteredPlot && mParentPlot)
        QCP_CHECK(mParentPlot->registerJoinedPlottable(this),
                  "the plottable cannot join its parent plot");
    update(); // the new frame's recording, then whatever follows an axis pair
    systemDidChange();
    qcpEmit(this, mParentPlot, &QCPPlottable::systemChanged, mSystem.get());
    axesMoved(keyBefore, valueBefore);
}

/*! \internal

  Emits keyAxisChanged and valueAxisChanged for the axes that moved since \a key and \a value:
  setKeyAxis, setValueAxis and setSystem all move them. Both wait for one scope, as a slot of the
  first may delete this plottable.
*/
void QCPPlottable::axesMoved(const QCPAxis* key, const QCPAxis* value)
{
    const bool keyMoved = keyAxisRaw() != key;
    const bool valueMoved = valueAxisRaw() != value;
    if (!keyMoved && !valueMoved)
        return;
    const QCPEmissionScope scope;
    if (keyMoved)
        qcpEmit(this, mParentPlot, &QCPPlottable::keyAxisChanged, keyAxisRaw());
    if (valueMoved)
        qcpEmit(this, mParentPlot, &QCPPlottable::valueAxisChanged, valueAxisRaw());
}

/*!
  Sets which data ranges of this plottable are selected. Selected data ranges are drawn differently
  (e.g. color) in the plot. This can be controlled via the selection decorator (see \ref
  selectionDecorator).

  The entire selection mechanism for plottables is handled automatically when \ref
  QCustomPlot::setInteractions contains iSelectPlottables. You only need to call this function when
  you wish to change the selection state programmatically.

  Using \ref setSelectable you can further specify for each plottable whether and to which
  granularity it is selectable. If \a selection is not compatible with the current \ref
  QCP::SelectionType set via \ref setSelectable, the resulting selection will be adjusted
  accordingly (see \ref QCPDataSelection::enforceType).

  emits the \ref selectionChanged signal when \a selected is different from the previous selection
  state.

  \see setSelectable, selectTest
*/
void QCPPlottable::setSelection(QCPDataSelection selection)
{
    selection.enforceType(mSelectable);
    if (assignSelection(selection))
    {
        update(); // the selection decides what a plottable draws: the next frame must not reuse the last one
        emitSelectionChanged();
    }
}

bool QCPPlottable::assignSelection(const QCPDataSelection& selection)
{
    if (mSelection == selection)
        return false;
    mSelection = selection;
    return true;
}

/*! \internal

  Emits \ref selectionChanged, at the outermost call: a slot may delete this plottable, and the
  selection is read with \ref selection when the signal is delivered.
*/
void QCPPlottable::emitSelectionChanged()
{
    qcpEmit(this, mParentPlot, &QCPPlottable::selectionChanged);
}

/*!
  If this plottable is a one-dimensional plottable, i.e. it implements the \ref
  QCPPlottableInterface1D, returns a part handle of this plottable carrying that interface.
  Otherwise (e.g. in the case of a \ref QCPColorMap) it answers an empty handle.

  You can use this method to gain read access to data coordinates while holding a pointer to the
  abstract base class only.
*/
QCPPlottableInterface1DOps QCPPlottable::interface1D()
{
    // Asked again on every access: the plottable itself says whether it has the interface, so the
    // answer follows what its destructor has taken apart.
    return QCPPlottableInterface1DOps(
        this, [](const QCPPlottable& plottable) {
            return const_cast<QCPPlottable&>(plottable).doInterface1D();
        });
}

/*!
  Provides access to the selection decorator of this plottable, as a part handle: the decorator is
  no QObject, so the handle watches the plottable that owns it. The selection decorator controls
  how selected data ranges are drawn (e.g. their pen color and fill), see \ref
  QCPSelectionDecorator for details.

  If you wish to use an own \ref QCPSelectionDecorator subclass, pass an instance of it to \ref
  setSelectionDecorator.
*/
QCPSelectionDecoratorOps QCPPlottable::selectionDecorator() const
{
    return QCPSelectionDecoratorOps(
        const_cast<QCPPlottable*>(this),
        [](const QCPPlottable& plottable) { return plottable.mSelectionDecorator; });
}

/*!
  Use this method to set an own QCPSelectionDecorator (subclass) instance. This allows you to
  customize the visual representation of selected data ranges further than by using the default
  QCPSelectionDecorator.

  The plottable takes ownership of the \a decorator. An empty pointer removes the decorator.

  The currently set decorator can be accessed via \ref selectionDecorator.
*/
void QCPPlottable::setDefaultSelectedBrush(const QBrush& brush)
{
    if (mSelectionDecorator)
        mSelectionDecorator->mBrush = brush;
}

void QCPPlottable::setSelectionDecorator(std::unique_ptr<QCPSelectionDecorator> decorator)
{
    const QCPEmissionScope scope;
    if (decorator && !decorator->registerWithPlottable(this))
    {
        decorator.release(); // it already watches another plottable, which keeps it
        return;
    }
    if (mSelectionDecorator == decorator.get())
        return;
    update(); // the recording baked the old decorator's look, or a callback to it
    delete mSelectionDecorator;
    mSelectionDecorator = decorator.release();
    qcpEmit(this, mParentPlot, &QCPPlottable::selectionDecoratorChanged, mSelectionDecorator);
}

/*!
  Sets whether and to which granularity this plottable can be selected.

  A selection can happen by clicking on the QCustomPlot surface (When \ref
  QCustomPlot::setInteractions contains \ref QCP::iSelectPlottables), by dragging a selection rect
  (When \ref QCustomPlot::setSelectionRectMode is \ref QCP::srmSelect), or programmatically by
  calling \ref setSelection.

  \see setSelection, QCP::SelectionType
*/
void QCPPlottable::setSelectable(QCP::SelectionType selectable)
{
    if (mSelectable != selectable)
    {
        mSelectable = selectable;
        QCPDataSelection trimmed = mSelection;
        trimmed.enforceType(mSelectable);
        // Through the hook: a subclass that spreads its selection (a graph's components) trims too.
        const bool selectionTrimmed = trimmed != mSelection && assignSelection(trimmed);
        if (selectionTrimmed)
            update();
        const QCPEmissionScope scope;
        qcpEmit(this, mParentPlot, &QCPPlottable::selectableChanged);
        if (selectionTrimmed)
            emitSelectionChanged();
    }
}

/*!
  Convenience function for transforming a key/value pair to pixels on the QCustomPlot surface,
  taking the orientations of the axes associated with this plottable into account (e.g. whether key
  represents x or y).

  \a key and \a value are transformed to the coodinates in pixels and are written to \a x and \a y.

  \see pixelsToCoords, QCPAxis::coordToPixel
*/
void QCPPlottable::coordsToPixels(double key, double value, double& x, double& y) const
{
    QCPAxis* keyAxis = keyAxisRaw();
    QCPAxis* valueAxis = valueAxisRaw();
    if (!keyAxis || !valueAxis)
    {
        if (!mSystem)
        {
            return;
        }
        const QCP::Pixels pixel = mSystem->transform().map(QCP::Data { key, value });
        x = pixel.x;
        y = pixel.y;
        return;
    }

    if (keyAxis->orientation() == Qt::Horizontal)
    {
        x = keyAxis->coordToPixel(key);
        y = valueAxis->coordToPixel(value);
    }
    else
    {
        y = keyAxis->coordToPixel(key);
        x = valueAxis->coordToPixel(value);
    }
}

/*! \overload

  Transforms the given \a key and \a value to pixel coordinates and returns them in a QPointF.
*/
QPointF QCPPlottable::coordsToPixels(double key, double value) const
{
    QCPAxis* keyAxis = keyAxisRaw();
    QCPAxis* valueAxis = valueAxisRaw();
    if (!keyAxis || !valueAxis)
    {
        if (!mSystem)
        {
            return QPointF();
        }
        const QCP::Pixels pixel = mSystem->transform().map(QCP::Data { key, value });
        return QPointF(pixel.x, pixel.y);
    }

    if (keyAxis->orientation() == Qt::Horizontal)
        return QPointF(keyAxis->coordToPixel(key), valueAxis->coordToPixel(value));
    else
        return QPointF(valueAxis->coordToPixel(value), keyAxis->coordToPixel(key));
}

QCPRange QCPPlottable::keysAround(const QPointF& pos) const
{
    const QCPAxis* axis = keyAxisRaw();
    const double at = axis->orientation() == Qt::Horizontal ? pos.x() : pos.y();
    const double tolerance = mParentPlot ? mParentPlot->selectionTolerance().px : 0.0;
    const double one = axis->pixelToCoord(at - tolerance), other = axis->pixelToCoord(at + tolerance);
    return { qMin(one, other), qMax(one, other) };
}

/*!
  Convenience function for transforming a x/y pixel pair on the QCustomPlot surface to plot
  coordinates, taking the orientations of the axes associated with this plottable into account (e.g.
  whether key represents x or y).

  \a x and \a y are transformed to the plot coodinates and are written to \a key and \a value.

  \see coordsToPixels, QCPAxis::coordToPixel
*/
void QCPPlottable::pixelsToCoords(double x, double y, double& key, double& value) const
{
    QCPAxis* keyAxis = keyAxisRaw();
    QCPAxis* valueAxis = valueAxisRaw();
    if (!keyAxis || !valueAxis)
    {
        if (!mSystem)
        {
            return;
        }
        const QCP::Data data = mSystem->transform().inverse(QPointF(x, y));
        key = data.x;
        value = data.y;
        return;
    }

    if (keyAxis->orientation() == Qt::Horizontal)
    {
        key = keyAxis->pixelToCoord(x);
        value = valueAxis->pixelToCoord(y);
    }
    else
    {
        key = keyAxis->pixelToCoord(y);
        value = valueAxis->pixelToCoord(x);
    }
}

/*! \overload

  Returns the pixel input \a pixelPos as plot coordinates \a key and \a value.
*/
void QCPPlottable::pixelsToCoords(const QPointF& pixelPos, double& key, double& value) const
{
    pixelsToCoords(pixelPos.x(), pixelPos.y(), key, value);
}

/*!
  Rescales the key and value axes associated with this plottable to contain all displayed data, so
  the whole plottable is visible. If the scaling of an axis is logarithmic, rescaleAxes will make
  sure not to rescale to an illegal range i.e. a range containing different signs and/or zero.
  Instead it will stay in the current sign domain and ignore all parts of the plottable that lie
  outside of that domain.

  \a onlyEnlarge makes sure the ranges are only expanded, never reduced. So it's possible to show
  multiple plottables in their entirety by multiple calls to rescaleAxes where the first call has
  \a onlyEnlarge set to false (the default), and all subsequent set to true.

  The fit is an answer to "which range", as setRange is: the axes it fits stop following their
  data, so a fit that differs from the replot's is not undone by the next replot.

  \see rescaleKeyAxis, rescaleValueAxis, QCustomPlot::rescaleAxes, QCPAxis::rescale
*/
void QCPPlottable::rescaleAxes(bool onlyEnlarge) const
{
    rescaleKeyAxis(onlyEnlarge);
    rescaleValueAxis(onlyEnlarge);
}

/*!
  Rescales the key axis of the plottable so the whole plottable is visible.

  See \ref rescaleAxes for detailed behaviour.
*/
void QCPPlottable::rescaleKeyAxis(bool onlyEnlarge) const
{
    // The system's own axis, whatever its kind: a user system on a QCPAxis rect has an ordinary
    // axis to fit. A polar system's axis is not a QCPAxis, so the cast answers null and the area
    // keeps rescaling the whole frame, as before.
    QCPAxis* keyAxis = qobject_cast<QCPAxis*>(keyAxisBase());
    if (!keyAxis)
        return;

    QCP::SignDomain signDomain = QCP::sdBoth;
    if (keyAxis->scale().isLog())
        signDomain = (keyAxis->range().upper < 0 ? QCP::sdNegative : QCP::sdPositive);

    bool foundRange;
    const QCPRange newRange = getKeyRange(foundRange, signDomain);
    if (foundRange)
        qcp::detail::commitRange(
            *keyAxis,
            qcp::fittedRange(keyAxis->scale(), newRange, keyAxis->range(),
                             keyAxis->receivingMargin(), onlyEnlarge,
                             stickyValues(QCPDrawnSide::Key)),
            QCPAxisBase::RangeOrigin::Derived);
}

/*!
  Rescales the value axis of the plottable so the whole plottable is visible. If \a inKeyRange is
  set to true, only the data points which are in the currently visible key axis range are
  considered.

  Returns true if the axis was actually scaled. This might not be the case if this plottable has an
  invalid range, e.g. because it has no data points.

  See \ref rescaleAxes for detailed behaviour.
*/
void QCPPlottable::rescaleValueAxis(bool onlyEnlarge, bool inKeyRange) const
{
    // Same side as rescaleKeyAxis: the system's own axes when they are ordinary QCPAxis objects,
    // null and silent on a polar frame.
    QCPAxis* keyAxis = qobject_cast<QCPAxis*>(keyAxisBase());
    QCPAxis* valueAxis = qobject_cast<QCPAxis*>(valueAxisBase());
    if (!valueAxis)
        return;

    QCP::SignDomain signDomain = QCP::sdBoth;
    if (valueAxis->scale().isLog())
        signDomain = (valueAxis->range().upper < 0 ? QCP::sdNegative : QCP::sdPositive);

    bool foundRange;
    const QCPRange newRange = getValueRange(foundRange, signDomain,
                                            inKeyRange && keyAxis ? keyAxis->range() : QCPRange());
    if (foundRange)
        qcp::detail::commitRange(
            *valueAxis,
            qcp::fittedRange(valueAxis->scale(), newRange, valueAxis->range(),
                             valueAxis->receivingMargin(), onlyEnlarge,
                             stickyValues(QCPDrawnSide::Value)),
            QCPAxisBase::RangeOrigin::Derived);
}

QVector<double> QCPPlottable::stickyValues(QCPDrawnSide side) const
{
    Q_UNUSED(side);
    return {};
}

QVector<double> QCPPlottable::stickyDataRange(QCPDrawnSide side) const
{
    bool foundRange = false;
    const QCPRange range = side == QCPDrawnSide::Key ? getKeyRange(foundRange)
                                                     : getValueRange(foundRange);
    if (!foundRange)
        return {};
    return {range.lower, range.upper};
}

/*! \overload

  Adds this plottable to the specified \a legend. An empty or dead handle is misuse and adds
  nothing; the argument-less overload names the plot's legend.

  Creates a QCPPlottableLegendItem which is inserted into the legend. A plottable that already has
  a row in the legend is left as it is.

  If the plottable needs a more specialized representation in the legend, you can create a
  corresponding subclass of \ref QCPPlottableLegendItem and add it to the legend manually instead
  of calling this method.

  \see removeFromLegend, QCPLegend::addItem
*/
void QCPPlottable::addToLegend(const QCPHandle<QCPLegend>& legend)
{
    QCPLegend* const target = legend.read("no legend given", "the legend handle is dead").live();
    if (!target)
        return;
    // A dying plottable makes no row, and no more does one whose plot is on its way out: the row
    // would take a cell nothing would ever draw, or outlive the legend holding it. Quiet, as every
    // teardown refusal is.
    if (qcp::detail::goingAway(this) || qcp::detail::goingAway(mParentPlot))
        return;
    doAddToLegend(target);
}

void QCPPlottable::doAddToLegend(QCPLegend* legend)
{
    QCP_CHECK_OR_RETURN(legendAllowed(), "the plottable is grouped or does not want a legend row");
    QCP_CHECK_OR_RETURN(legend->parentPlot() == mParentPlot,
                        "the legend isn't in the same QCustomPlot as this plottable");
    if (legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(this)))
        return;
    legend->addItem(std::make_unique<QCPPlottableLegendItem>(legend, this));
}

/*!
  Sets whether this plottable wants a legend row. False removes its row and keeps it out of the
  legend, also when it leaves a \ref QCPPlottableGroup. True adds the row back, unless the
  plottable is grouped (its group's row stands for it).
*/
void QCPPlottable::setWantsLegend(bool wants)
{
    if (mWantsLegend == wants)
        return;
    // A dying plottable joins no legend, and says nothing: a group's membersChanged, run from its
    // destructor, asks for the row back, and the refusal is the answer rather than a misuse. Nor
    // does one whose plot is being destroyed, whose legend takes no new row either. Leaving is
    // still answered: taking a row away harms nothing, and a detach the caller asked for is done.
    if (wants && (qcp::detail::goingAway(this) || qcp::detail::goingAway(mParentPlot)))
        return;
    // The legend's rows signal before this one: a slot of theirs may delete this plottable.
    const QCPEmissionScope scope;
    update();
    mWantsLegend = wants;
    if (mGroup)
        mRowOnLeave = wants;
    else if (wants && mParentPlot && mParentPlot->legend)
        addToLegend();
    else if (mParentPlot && mParentPlot->legend
             && !qcp::detail::goingAway(mParentPlot->legend.get())
             && mParentPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(this)))
        removeFromLegend();
    qcpEmit(this, mParentPlot, &QCPPlottable::wantsLegendChanged, mWantsLegend);
}

/*! \overload

  Adds this plottable to the legend of the parent QCustomPlot (\ref QCustomPlot::legend).

  \see removeFromLegend
*/
void QCPPlottable::addToLegend()
{
    if (mParentPlot && mParentPlot->legend)
        addToLegend(mParentPlot->legend);
}

/*! \overload

  Removes the plottable from the specifed \a legend. This means the \ref QCPPlottableLegendItem
  that is associated with this plottable is removed. A plottable without a row there is left as it
  is.

  \see addToLegend, QCPLegend::removeItem
*/
void QCPPlottable::removeFromLegend(const QCPHandle<QCPLegend>& legend) const
{
    QCPLegend* const target = legend.read("no legend given", "the legend handle is dead").live();
    if (!target)
        return;
    doRemoveFromLegend(target);
}

void QCPPlottable::doRemoveFromLegend(QCPLegend* legend) const
{
    if (QCPPlottableLegendItem* lip
        = legend->itemWithPlottable(QCPHandle<QCPPlottable>(const_cast<QCPPlottable*>(this))))
        legend->removeItem(QCPHandle<QCPLegendItem>(lip));
}

/*! \overload

  Removes the plottable from the legend of the parent QCustomPlot.

  \see addToLegend
*/
void QCPPlottable::removeFromLegend() const
{
    if (mParentPlot && mParentPlot->legend)
        removeFromLegend(mParentPlot->legend);
}

/*! \internal
  The system under this plottable went away: its area or one of its axes was deleted. The plottable
  drops it silently like setSystem(nullptr), but re-arms the one report the next draw gives, so the
  user learns why it stopped being drawn.
*/
void QCPPlottable::dropSystem()
{
    // setSystem's signals wait for the write below: a slot may delete this plottable.
    const QCPEmissionScope scope;
    if (mSystem)
        setSystem(nullptr);
    mReportedLostAxis = false;
}

/*! \internal

  A plain delete of a plottable still in its plot: the plot unlists it, which signals (the legend's
  rows, the group). A slot may delete the plot, so everything that reaches the plot happens before
  the scope delivers, and nothing after it does. The QObject parent is already gone:
  beginTeardown() cleared it as the destructor's first line.
*/
void QCPPlottable::leavePlotOnDestruction()
{
    QCustomPlot* plot = mRegisteredPlot;
    const QCPEmissionScope scope;
    plot->plottableDestroyed(this);
    leaveLayerSilently();
}

bool QCPPlottable::drawableAxes() const
{
    if (mSystem)
    {
        mReportedLostAxis = false;
        return true;
    }
    if (!mReportedLostAxis)
    {
        mReportedLostAxis = true;
        qcp::reportMisuse(Q_FUNC_INFO, "it has no coordinate system: it is not drawn");
    }
    return false;
}

/* inherits documentation from base class */
QRect QCPPlottable::clipRect() const
{
    return mSystem ? mSystem->clipRect() : QRect();
}

/* inherits documentation from base class */
QCP::Interaction QCPPlottable::selectionCategory() const
{
    return QCP::iSelectPlottables;
}

/*! \internal

  A convenience function to easily set the QPainter::Antialiased hint on the provided \a painter
  before drawing plottable lines.

  This is the antialiasing state the painter passed to the \ref draw method is in by default.

  This function takes into account the local setting of the antialiasing flag as well as the
  overrides set with \ref QCustomPlot::setAntialiasedElements and \ref
  QCustomPlot::setNotAntialiasedElements.

  \seebaseclassmethod

  \see setAntialiased
*/
void QCPPlottable::applyDefaultAntialiasingHint(QCPPainter* painter) const
{
    applyAntialiasingHint(painter, mAntialiased, QCP::aePlottables);
}

/* inherits documentation from base class */
void QCPPlottable::selectEvent([[maybe_unused]] QMouseEvent* event, bool additive,
                                       const QVariant& details, bool* selectionStateChanged)
{

    if (mSelectable != QCP::stNone)
    {
        QCPDataSelection newSelection = qcp::hitSelection(details);
        QCPDataSelection selectionBefore = mSelection;
        const QPointer<QCPPlottable> alive(this);
        if (additive)
        {
            if (mSelectable == QCP::stWhole) // in whole selection mode, we toggle to no selection
                                             // even if currently unselected point was hit
            {
                if (selected())
                    setSelection(QCPDataSelection());
                else
                    setSelection(newSelection);
            }
            else // in all other selection modes we toggle selections of homogeneously
                 // selected/unselected segments
            {
                if (mSelection.contains(newSelection)) // if entire newSelection is already
                                                       // selected, toggle selection
                    setSelection(mSelection - newSelection);
                else
                    setSelection(mSelection + newSelection);
            }
        }
        else
            setSelection(newSelection);
        // setSelection only emits on a change, so a plottable a slot deleted did change.
        if (selectionStateChanged)
            *selectionStateChanged = !alive || mSelection != selectionBefore;
    }
}

/* inherits documentation from base class */
void QCPPlottable::deselectEvent(bool* selectionStateChanged)
{
    if (mSelectable != QCP::stNone)
    {
        QCPDataSelection selectionBefore = mSelection;
        const QPointer<QCPPlottable> alive(this);
        setSelection(QCPDataSelection());
        if (selectionStateChanged)
            *selectionStateChanged = !alive || mSelection != selectionBefore;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// Busy indicator
////////////////////////////////////////////////////////////////////////////////////////////////////

bool QCPPlottable::busy() const
{
    return mEffectiveBusy;
}

void QCPPlottable::setBusy(bool busy)
{
    if (mExternalBusy != busy)
    {
        mExternalBusy = busy;
        updateEffectiveBusy();
    }
}

void QCPPlottable::updateEffectiveBusy()
{
    const bool newBusy = awaitsContent();
    if (newBusy == mEffectiveBusy)
        return;

    mEffectiveBusy = newBusy;
    mBusyDebounceTimer.stop();
    const std::chrono::milliseconds delay
        = mEffectiveBusy ? effectiveBusyShowDelay() : effectiveBusyHideDelay();
    mBusyDebounceTimer.start(int(delay.count()));
    // Last: a slot may delete this plottable.
    qcpEmit(this, mParentPlot, &QCPPlottable::busyChanged, mEffectiveBusy);
}

void QCPPlottable::onDebounceTimeout()
{
    if (mVisuallyBusy == mEffectiveBusy)
        return;

    mVisuallyBusy = mEffectiveBusy;
    // The GPU entries carry the fade alpha; a translating layer would keep the
    // stale ones, so force one real repaint of this layer.
    if (mLayer)
        mLayer->invalidatePaintBuffer(); // invalidating schedules the repaint
    // Last: a slot may delete this plottable.
    qcpEmit(this, mParentPlot, &QCPPlottable::visuallyBusyChanged, mVisuallyBusy);
}

// per-plottable overrides

void QCPPlottable::setBusyIndicatorSymbol(const QString& symbol)
{
    mBusyIndicatorSymbol = symbol;
}

void QCPPlottable::resetBusyIndicatorSymbol()
{
    mBusyIndicatorSymbol.reset();
}

void QCPPlottable::setBusyFadeAlpha(qreal alpha)
{
    mBusyFadeAlpha = alpha;
}

void QCPPlottable::resetBusyFadeAlpha()
{
    mBusyFadeAlpha.reset();
}

void QCPPlottable::setBusyShowDelay(std::chrono::milliseconds delay)
{
    mBusyShowDelay = delay;
}

void QCPPlottable::resetBusyShowDelay()
{
    mBusyShowDelay.reset();
}

void QCPPlottable::setBusyHideDelay(std::chrono::milliseconds delay)
{
    mBusyHideDelay = delay;
}

void QCPPlottable::resetBusyHideDelay()
{
    mBusyHideDelay.reset();
}

// effective values: per-plottable override, then theme, then hardcoded fallback

QString QCPPlottable::effectiveBusyIndicatorSymbol() const
{
    if (mBusyIndicatorSymbol)
        return *mBusyIndicatorSymbol;
    if (mParentPlot && mParentPlot->theme())
        return mParentPlot->theme()->busyIndicatorSymbol();
    return QStringLiteral("\u27F3");
}

qreal QCPPlottable::effectiveBusyFadeAlpha() const
{
    if (mBusyFadeAlpha)
        return *mBusyFadeAlpha;
    if (mParentPlot && mParentPlot->theme())
        return mParentPlot->theme()->busyFadeAlpha();
    return 0.3;
}

std::chrono::milliseconds QCPPlottable::effectiveBusyShowDelay() const
{
    if (mBusyShowDelay)
        return *mBusyShowDelay;
    if (mParentPlot && mParentPlot->theme())
        return mParentPlot->theme()->busyShowDelay();
    return std::chrono::milliseconds { 500 };
}

std::chrono::milliseconds QCPPlottable::effectiveBusyHideDelay() const
{
    if (mBusyHideDelay)
        return *mBusyHideDelay;
    if (mParentPlot && mParentPlot->theme())
        return mParentPlot->theme()->busyHideDelay();
    return std::chrono::milliseconds { 500 };
}

namespace qcp::ops
{
void setLayer(QCPLayerable& layerable, const QString& layerName)
{
    QCustomPlot* plot = layerable.parentPlot();
    QCP_CHECK_OR_RETURN(plot && plot->layer(layerName), "no layer of that name in the plot");
    layerable.setLayer(layerName);
}

void setAxes(QCPPlottable& plottable, const QCPHandle<QCPAxis>& keyAxis,
             const QCPHandle<QCPAxis>& valueAxis)
{
    const auto keyRead = keyAxis.read(nullptr, "the key axis handle is dead");
    if (keyRead.refused())
        return;
    const auto valueRead = valueAxis.read(nullptr, "the value axis handle is dead");
    if (valueRead.refused())
        return;
    QCP_CHECK_OR_RETURN(keyRead.live() && valueRead.live(),
                        "a plottable needs a key axis and a value axis");
    QCP_CHECK_OR_RETURN(keyRead.live()->parentPlot() == plottable.parentPlot()
                            && valueRead.live()->parentPlot() == plottable.parentPlot(),
                        "the axes belong to another plot");
    QCP_CHECK_OR_RETURN(keyRead.live()->orientation() != valueRead.live()->orientation(),
                        "the key and value axes must be orthogonal");
    plottable.setKeyAxis(keyAxis);
    plottable.setValueAxis(valueAxis);
}

namespace
{
// axis(type) would log on a missing type; a refusal here is already reported as misuse.
QCPAxis* firstAxis(const QCPAxisRect* rect, QCPAxis::AxisType type)
{
    const QList<qcp::HandleFor<QCPAxis>> axes = rect->axes(type);
    return axes.isEmpty() ? nullptr : axes.first().get();
}

void setAxesOfRect(QCPPlottable& plottable, QCPAxisRect* rect, QCPAxis::AxisType keyType,
                   QCPAxis::AxisType valueType)
{
    QCPAxis* keyAxis = firstAxis(rect, keyType);
    QCPAxis* valueAxis = firstAxis(rect, valueType);
    QCP_CHECK_OR_RETURN(keyAxis && valueAxis, "the axis rect has no axis of that type");
    setAxes(plottable, QCPHandle<QCPAxis>(keyAxis), QCPHandle<QCPAxis>(valueAxis));
}
} // namespace

void setAxes(QCPPlottable& plottable, QCPAxis::AxisType keyType,
             QCPAxis::AxisType valueType)
{
    QCPAxis* current = plottable.keyAxis();
    QCP_CHECK_OR_RETURN(current, "the plottable has lost its key axis, so it has no axis rect");
    setAxesOfRect(plottable, static_cast<QCPAxisRect*>(current->area()), keyType,
                  valueType);
}

void setAxisRect(QCPPlottable& plottable, const QCPHandle<QCPAxisRect>& rect)
{
    const auto read = rect.read(nullptr, "the axis rect handle is dead");
    if (read.refused())
        return;
    QCP_CHECK_OR_RETURN(read.live() && read.live()->parentPlot() == plottable.parentPlot(),
                        "the axis rect belongs to another plot");
    setAxesOfRect(plottable, read.live(), QCPAxis::atBottom, QCPAxis::atLeft);
}
} // namespace qcp::ops
