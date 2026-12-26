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

#include "layoutelement-axisrect.h"
#include "layoutelement-colorscale.h"
#include "layoutelement-textelement.h"

#include "../Profiling.hpp"
#include "../axis/axis.h"
#include "../axis/axisticker.h"
#include "../axis/labelrenderer.h"
#include "../coordinate-system.h"
#include "../core.h"
#include "../items/item.h"
#include "../items/item-zoom-indicator.h"
#include "../misuse.h"
#include "../painting/grid-rhi-layer.h"
#include "../painting/painter.h"
#include "../plottables/plottable-colormapped.h"
#include "../plottables/plottable-graph.h"
#include "../plottables/plottable.h"
#include "../retire.h"
#include <QSet>
#include <algorithm>

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPAxisRect
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPAxisRect
  \brief Holds multiple axes and arranges them in a rectangular shape.

  This class represents an axis rect, a rectangular area that is bounded on all sides with an
  arbitrary number of axes.

  Initially QCustomPlot has one axis rect, accessible via QCustomPlot::axisRect(). However, the
  layout system allows to have multiple axis rects, e.g. arranged in a grid layout
  (QCustomPlot::plotLayout).

  By default, QCPAxisRect comes with four axes, at bottom, top, left and right. They can be
  accessed via \ref axis by providing the respective axis type (\ref QCPAxis::AxisType) and index.
  If you need all axes in the axis rect, use \ref axes. The top and right axes are set to be
  invisible initially (QCPAxis::setVisible). To add more axes to a side, use \ref addAxis or \ref
  addAxes. To remove an axis, use \ref removeAxis.

  The axis rect layerable itself only draws a background pixmap or color, if specified (\ref
  setBackground). It is placed on the "background" layer initially (see \ref QCPLayer for an
  explanation of the QCustomPlot layer system). The axes that are held by the axis rect can be
  placed on other layers, independently of the axis rect.

  Every axis rect has a child layout of type \ref QCPLayoutInset. It is accessible via \ref
  insetLayout and can be used to have other layout elements (or even other layouts with multiple
  elements) hovering inside the axis rect.

  If an axis rect is clicked and dragged, it processes this by moving certain axis ranges. The
  behaviour can be controlled with \ref setRangeDrag and \ref setRangeDragAxes. If the mouse wheel
  is scrolled while the cursor is on the axis rect, certain axes are scaled. This is controllable
  via \ref setRangeZoom, \ref setRangeZoomAxes and \ref setRangeZoomFactor. These interactions are
  only enabled if \ref QCustomPlot::setInteractions contains \ref QCP::iRangeDrag and \ref
  QCP::iRangeZoom.

  \image html AxisRectSpacingOverview.png
  <center>Overview of the spacings and paddings that define the geometry of an axis. The dashed
  line on the far left indicates the viewport/widget border.</center>
*/

/*! \fn void QCPAxisRect::rangeDragChanged(Qt::Orientations rangeDrag)

  This signal is emitted when \ref rangeDrag changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxisRect::rangeZoomChanged(Qt::Orientations rangeZoom)

  This signal is emitted when \ref rangeZoom changes, after the plot delivers its deferred
  signals.
*/

/* start documentation of inline functions */

/*! \fn QCPHandle<QCPLayoutInset> QCPAxisRect::insetLayout() const

  Returns the inset layout of this axis rect. It can be used to place other layout elements (or
  even layouts with multiple other elements) inside/on top of an axis rect.

  The inset layout belongs to its axis rect: it goes when the rect goes, and its own remove() is
  refused with one misuse, the layout left in place. Remove its elements instead.

  \see QCPLayoutInset
*/

/*! \fn int QCPAxisRect::left() const

  Returns the pixel position of the left border of this axis rect. Margins are not taken into
  account here, so the returned value is with respect to the inner \ref rect.
*/

/*! \fn int QCPAxisRect::right() const

  Returns the pixel position of the right border of this axis rect. Margins are not taken into
  account here, so the returned value is with respect to the inner \ref rect.
*/

/*! \fn int QCPAxisRect::top() const

  Returns the pixel position of the top border of this axis rect. Margins are not taken into
  account here, so the returned value is with respect to the inner \ref rect.
*/

/*! \fn int QCPAxisRect::bottom() const

  Returns the pixel position of the bottom border of this axis rect. Margins are not taken into
  account here, so the returned value is with respect to the inner \ref rect.
*/

/*! \fn int QCPAxisRect::width() const

  Returns the pixel width of this axis rect. Margins are not taken into account here, so the
  returned value is with respect to the inner \ref rect.
*/

/*! \fn int QCPAxisRect::height() const

  Returns the pixel height of this axis rect. Margins are not taken into account here, so the
  returned value is with respect to the inner \ref rect.
*/

/*! \fn QSize QCPAxisRect::size() const

  Returns the pixel size of this axis rect. Margins are not taken into account here, so the
  returned value is with respect to the inner \ref rect.
*/

/*! \fn QPoint QCPAxisRect::topLeft() const

  Returns the top left corner of this axis rect in pixels. Margins are not taken into account here,
  so the returned value is with respect to the inner \ref rect.
*/

/*! \fn QPoint QCPAxisRect::topRight() const

  Returns the top right corner of this axis rect in pixels. Margins are not taken into account
  here, so the returned value is with respect to the inner \ref rect.
*/

/*! \fn QPoint QCPAxisRect::bottomLeft() const

  Returns the bottom left corner of this axis rect in pixels. Margins are not taken into account
  here, so the returned value is with respect to the inner \ref rect.
*/

/*! \fn QPoint QCPAxisRect::bottomRight() const

  Returns the bottom right corner of this axis rect in pixels. Margins are not taken into account
  here, so the returned value is with respect to the inner \ref rect.
*/

/*! \fn QPoint QCPAxisRect::center() const

  Returns the center of this axis rect in pixels. Margins are not taken into account here, so the
  returned value is with respect to the inner \ref rect.
*/

/* end documentation of inline functions */

namespace
{
bool beingDestroyed(const QCustomPlot* plot)
{
    return qcp::detail::goingAway(plot);
}
} // namespace

/*!
  Creates a QCPAxisRect instance and sets default values. An axis is added for each of the four
  sides, the top and right axes are set invisible initially.
*/
QCPAxisRect::QCPAxisRect(QCustomPlot* parentPlot, bool setupDefaultAxes)
        : QCPArea(parentPlot)
        , mRangeDrag(Qt::Horizontal | Qt::Vertical)
        , mRangeZoom(Qt::Horizontal | Qt::Vertical)
        , mRangeZoomFactorHorz(0.85)
        , mRangeZoomFactorVert(0.85)
        , mDragging(false)
{
    mWheelZoomRestoreTimer.setSingleShot(true);
    mWheelZoomRestoreTimer.setInterval(300);
    connect(&mWheelZoomRestoreTimer, &QTimer::timeout, this,
            [this]()
            {
                if (mWheelZooming)
                {
                    mWheelZooming = false;
                    mParentPlot->setAntialiasedElements(mAAWheelBackup);
                    mParentPlot->setNotAntialiasedElements(mNotAAWheelBackup);
                    mParentPlot->replot(QCustomPlot::rpQueuedReplot);
                }
            });

    setMinimumSize(50, 50);
    setMinimumMargins(QMargins(15, 15, 15, 15));
    mAxes.insert(QCPAxis::atLeft, QList<QCPAxis*>());
    mAxes.insert(QCPAxis::atRight, QList<QCPAxis*>());
    mAxes.insert(QCPAxis::atTop, QList<QCPAxis*>());
    mAxes.insert(QCPAxis::atBottom, QList<QCPAxis*>());

    // A rect made while the plot dies stays bare and quiet: the plot answered nothing, and so does
    // its rect (a slot a child's teardown runs may still build one).
    if (setupDefaultAxes && !beingDestroyed(mParentPlot))
    {
        QCPAxis* xAxis = addAxis(QCPAxis::atBottom);
        QCPAxis* yAxis = addAxis(QCPAxis::atLeft);
        QCPAxis* xAxis2 = addAxis(QCPAxis::atTop);
        QCPAxis* yAxis2 = addAxis(QCPAxis::atRight);
        xAxis2->setVisible(false);
        yAxis2->setVisible(false);
        xAxis->grid()->setVisible(true);
        yAxis->grid()->setVisible(true);
        xAxis2->grid()->setVisible(false);
        yAxis2->grid()->setVisible(false);
        xAxis2->grid()->setZeroLinePen(Qt::NoPen);
        yAxis2->grid()->setZeroLinePen(Qt::NoPen);
        xAxis2->grid()->setVisible(false);
        yAxis2->grid()->setVisible(false);
    }
}

QCPAxisRect::~QCPAxisRect()
{
    beginTeardown(this);
    // A slot a parent destructor ran may have deleted the plot already. That changes nothing here:
    // the parts below are this rect's own QObject children and are still there, and every step that
    // needs the plot asks for one and finds none. The dead plot is dropped first, so the guarded
    // pointer below names only a plot that is still alive.
    forgetGonePlot();
    // A slot that a deletion below runs may delete this rect: it is going already, and the ways of
    // deleting it (its handle, its layout) ask isBeingDestroyed() before they free it again.
    // It may also delete the plot, as the grid's own cell drop allows: every step below that needs
    // the plot is inert once it is gone, and a null parent plot is what says so.
    // A rect that never had a plot, or one whose layout handed it out of its plot, still owns its
    // parts and still sits in a layout: the steps below that leave an owner run whatever
    // mParentPlot says.
    const QPointer<QCustomPlot> plot(mParentPlot);
    // Out of its layout; a slot the scope below runs may delete the plot, which would delete this
    // rect a second time.
    leaveLayoutOf(this);
    const QCPEmissionScope scope;
    // A rect deleted mid-gesture, by delete or deleteLater(), gives the plot its antialiasing back
    // here: it left no plot behind it to do that.
    restoreGestureAntialiasing();
    // Elements leave the inset layout by emitting, so they go while the plot still delivers. They
    // go one at a time, as the grid's own cell drop takes them: a slot may delete the plot between
    // two.
    if (!qcp::detail::dropInsetChildren(plot, *this))
    {
        // A child's teardown deleted the plot, or it was already gone: what is left of the inset
        // layout still names it, so it is given none, recursively, before those destructors read
        // it. A rect that never had a plot stops the same pass with nothing to drop; its children
        // are freed below, all at once, by destroyInsetLayout().
        forgetParentPlot(mInsetLayout);
        mParentPlot = nullptr;
    }
    destroyInsetLayout();
    forgetGonePlot();
    // The rect owns what is drawn in it: a plottable or an item left behind would draw into a frame
    // whose area is gone. The sweep refuses to run without a plot of its own.
    removeDrawables();
    forgetGonePlot();
    // The rect owns its scale: it goes with the rect, and its users detach (they emit inside the
    // scope above).
    if (mColorScale)
    {
        QCPColorScale* scale = mColorScale.data();
        scale->mOwnerRect = nullptr;
        delete scale;
        mColorScale = nullptr;
    }
    forgetGonePlot();
    // A title that left the plot is freed by the event loop; deleting it here would free it twice.
    if (mTitle && !qcp::detail::goingAway(mTitle.data()))
        delete mTitle.data();
    mTitle = nullptr;
    // Only a live plot can take objects off the layers it no longer has; a gone one took them with
    // it.
    forgetGonePlot();
    if (mParentPlot)
        removeOwnLayers();

    // The axes go one at a time too: a slot run by one of their destructors may delete the plot,
    // and an axis that still names a freed plot reads it when it goes.
    for (const auto& axis : qcp::guarded(axesRaw()))
    {
        if (!axis)
            continue;
        forgetGonePlot();
        if (!mParentPlot)
            axis->mParentPlot = nullptr;
        removeAxis(QCPHandle<QCPAxis>(axis.data()));
    }
}

namespace qcp::detail
{
//! Drops everything an area holds in its inset layout: nested rects take their own insets along.
bool dropInsetChildren(const QPointer<QCustomPlot>& plot, QCPArea& area)
{
    QCPLayoutInset* const inset = area.insetLayout().read(nullptr, nullptr).live();
    if (!inset)
        return static_cast<bool>(plot);
    const QList<QCPHandle<QCPLayoutElement>> children = inset->elements(false);
    for (const QCPHandle<QCPLayoutElement>& child : children)
    {
        if (!plot)
            return false;
        QCPLayoutElement* const element = child.read(nullptr, nullptr).live();
        if (!element)
            continue;
        if (!dropElement(plot, element))
            return false;
    }
    return true;
}

//! Drops a rect the way its owners do: its inset children first, then the rect, whose destructor
//! sweeps its plottables and items and drops its colour scale and inset layout.
bool dropRect(const QPointer<QCustomPlot>& plot, QCPAxisRect& rect)
{
    QCPHandle<QCPAxisRect> alive(&rect);
    if (!dropInsetChildren(plot, rect))
        return false;
    if (!plot || !alive) // a destroyed slot took the rect with its last inset child
        return static_cast<bool>(plot);
    alive.remove();
    return static_cast<bool>(plot);
}

//! Drops a layout element and, for a layout, its children first.
bool dropElement(const QPointer<QCustomPlot>& plot, QCPLayoutElement* element)
{
    if (!plot)
        return false;
    if (!element)
        return true;
    QCPHandle<QCPLayoutElement> alive(element);
    if (auto* rect = qobject_cast<QCPAxisRect*>(element))
        return dropRect(plot, *rect);
    if (auto* layout = qobject_cast<QCPLayout*>(element))
    {
        const QList<QCPHandle<QCPLayoutElement>> children = layout->elements(false);
        for (const QCPHandle<QCPLayoutElement>& child : children)
        {
            if (!plot)
                return false;
            QCPLayoutElement* const element = child.read(nullptr, nullptr).live();
            if (!element)
                continue;
            if (!dropElement(plot, element))
                return false;
        }
        if (!alive)
            return true;
    }
    alive.remove();
    return static_cast<bool>(plot);
}
} // namespace qcp::detail

void QCPAxisRect::forgetParentPlot(QCPLayoutElement* element)
{
    if (!element)
        return;
    element->mParentPlot = nullptr;
    for (const QCPHandle<QCPLayoutElement>& child : element->elements(false))
        forgetParentPlot(child.get());
}

/*! \internal

  Gives the plot back the antialiasing a wheel zoom or a drag of this rect forced off, and forgets
  both gestures: called when the rect leaves the plot, and again from its destructor for a rect
  deleted mid-gesture, which never leaves.
*/
void QCPAxisRect::restoreGestureAntialiasing()
{
    QCustomPlot* const plot = mParentPlot;
    if (!plot || qcp::detail::goingAway(plot))
        return;
    if (mWheelZooming)
    {
        plot->setAntialiasedElements(mAAWheelBackup);
        plot->setNotAntialiasedElements(mNotAAWheelBackup);
        mWheelZooming = false;
    }
    if (mDragging && plot->noAntialiasingOnDrag())
    {
        plot->setAntialiasedElements(mAADragBackup);
        plot->setNotAntialiasedElements(mNotAADragBackup);
    }
    mDragging = false;
}

/*! \internal

  A rect that leaves the plot gives up what the plot owns through it first: its plottables and the
  items bound to it (they are deleted from the plot, as when the rect is deleted), the layers of an
  inset, and the axes the grid layer draws. Then its own title and colour scale leave, and the
  layerables under it; see \ref QCPLayerable::leaveThePlot.
*/
void QCPAxisRect::leaveThePlot()
{
    if (QCustomPlot* plot = mParentPlot; plot && !isBeingDestroyed())
    {
        // Removed mid-gesture (by a rangeChanged slot): give the plot its antialiasing back before
        // the drag that turned it off returns.
        restoreGestureAntialiasing();
        // An inset is content of this rect: a rect that leaves the plot takes its insets, and the
        // zoom indicators that frame them, out at once, so nothing they draw stays listed until
        // the free. The legend this layout holds is the plot's, not the rect's, and stays. A rect
        // handed over by take() keeps its insets.
        if (qcp::detail::goingAway(this))
        {
            if (mInsetLayout)
                for (const QCPHandle<QCPLayoutElement>& child : mInsetLayout->elements(false))
                    if (auto* inset = qobject_cast<QCPAxisRect*>(child.object());
                        inset && !qcp::detail::goingAway(inset))
                        qcp::detail::removeObject(*inset);
            // A zoom indicator is made on the rect it is drawn in, and names its inset only to
            // read the box: the one made on this rect goes with it, whether or not its inset is
            // already gone. One made on another rect stays, and draws nothing.
            for (int i = plot->itemCount() - 1; i >= 0; --i)
            {
                auto* const indicator
                    = qobject_cast<QCPItemZoomIndicator*>(plot->item(i).object());
                if (indicator && indicator->parentLayerable().object() == this)
                    plot->removeItem(QCPHandle<QCPItem>(indicator));
            }
        }
        if (QCPGridRhiLayer* grids = plot->gridRhiLayerIfExists())
            for (QCPAxis* axis : axesRaw())
                grids->unregisterAxis(axis);
        for (QCPAxis* axis : axesRaw())
            plot->axisRemoved(axis);
        removeDrawables();
        removeOwnLayers();
    }
    updateZoomIndicators();
    // The title and the scale belong to the rect, not to the plot it was built in.
    for (QCPLayerable* decoration : { static_cast<QCPLayerable*>(usedTitle()),
                                      static_cast<QCPLayerable*>(mColorScale.data()) })
        if (decoration)
        {
            decoration->leaveThePlot();
            decoration->setParent(this);
        }
    QCPLayoutElement::leaveThePlot();
}

/*! \internal

  A decoration that leaves (the title, removed on its own rather than with the rect) is dropped
  here: the rect holds it weakly, and a pending free would keep answering otherwise.
*/
void QCPAxisRect::decorationLeft(QCPLayerable* decoration)
{
    if (mTitle && decoration == static_cast<QCPLayerable*>(mTitle.data()))
        mTitle = nullptr;
}

/*! \internal

  Gives the rect its plot, and the layerables under it theirs, back: the axes and grids, the title
  and the colour scale are made once with the rect and join the plot again when it is added back.
*/
void QCPAxisRect::parentPlotInitialized(QCustomPlot* parentPlot)
{
    // Its own axes first: an inset places its stack by them, and they need a plot to change layer.
    initializeAxes(parentPlot);
    // An inset draws on its own layers: they went with the plot it left, so it makes them again,
    // and it makes them before its children initialise: a child places its stack above its
    // parent's, so a parent that placed its own afterwards would cover it. An inset that cannot
    // make its stack (makeOwnLayers reports the misuse) stops claiming to be one, and its axes take
    // the plot's layers like a rect's.
    if (mIsInset && !mOwnLayers.data)
    {
        auto* container = qobject_cast<QCPAxisRect*>(
            mParentLayout ? mParentLayout->parentLayerable() : nullptr);
        if (!makeOwnLayers(container))
            mIsInset = false;
    }
    // The elements it holds come last: their stacks go above this one.
    QCPLayoutElement::parentPlotInitialized(parentPlot);
    for (QCPAxis* axis : axesRaw())
    {
        if (!axis->layer())
            axis->setLayer(standardLayer(parentPlot, QLatin1String("axes")));
        if (QCPGrid* grid = axis->gridRaw())
            if (!grid->layer())
                grid->setLayer(standardLayer(parentPlot, QLatin1String("grid")));
    }
    for (QCPLayerable* decoration : { static_cast<QCPLayerable*>(usedTitle()),
                                      static_cast<QCPLayerable*>(mColorScale.data()) })
    {
        if (!decoration)
            continue;
        // The join puts it on the plot's current layer; a rect keeps its own on decorationLayer(),
        // and a decoration that left a plot has no layer to keep.
        const bool needsItsLayer = !decoration->layer();
        if (!decoration->parentPlot())
            decoration->initializeParentPlot(parentPlot);
        if (needsItsLayer)
            if (QCPLayer* layer = decorationLayer())
                decoration->setLayer(QCPHandle<QCPLayer>(layer));
    }
}

/*! \internal

  Removes the plottables whose frame is this rect and the items whose positions name it, the way the
  grid's own cell drop does before it deletes a cell.

  An item that only clips to this rect is not removed: it has a place of its own (pixels, viewport
  ratios), and its clip falls back to the viewport, as it did before the rect ever existed.

  Nothing is removed from a plot that is going: the plot deletes its plottables and items itself,
  and QCustomPlot::removePlottable refuses the call while that happens.
*/
void QCPAxisRect::removeDrawables()
{
    // simplify: each removal searches the plot's list again, so this is quadratic in the number of
    // items and plottables; a bulk removal on the plot would make it linear if a rect ever holds
    // hundreds of them.
    const QPointer<QCustomPlot> plot(mParentPlot);
    if (!plot || qcp::detail::goingAway(plot.data()))
        return;
    // Both listings while the plot is certainly alive: a slot a removal runs may take it, and the
    // listings themselves read the plot's own lists.
    const QList<QCPPlottableOps<QCPPlottable>> drawn = plottables();
    const QList<QCPHandle<QCPItem>> bound = ownedItems();
    for (const QCPHandle<QCPPlottable>& plottable : drawn)
    {
        if (!plottable)
            continue;
        if (!plot || qcp::detail::goingAway(plot.data())) // a destroyed slot took the plot
            return;
        plot->removePlottable(plottable);
    }
    for (const QCPHandle<QCPItem>& item : bound)
    {
        if (!item)
            continue;
        if (!plot || qcp::detail::goingAway(plot.data()))
            return;
        plot->removeItem(item);
    }
}

/*!
  Returns the number of axes on the axis rect side specified with \a type.

  \see axis
*/
int QCPAxisRect::axisCount(QCPAxis::AxisType type) const
{
    return mAxes.value(type).size();
}

/*!
  Returns the axis with the given \a index on the axis rect side specified with \a type.

  \see axisCount, axes
*/
qcp::HandleFor<QCPAxis> QCPAxisRect::axis(QCPAxis::AxisType type, int index) const
{
    const QList<QCPAxis*> ax(mAxes.value(type));
    if (index >= 0 && index < ax.size())
    {
        return qcp::HandleFor<QCPAxis>(ax.at(index));
    }
    else
    {
        qDebug() << Q_FUNC_INFO << "Axis index out of bounds:" << index;
        return { };
    }
}

/*!
  Returns the first axis on the bottom side of this axis rect: the x axis of the pair add<T>() binds
  a plottable to. An empty handle when the rect has no bottom axis, which is a question, not misuse.

  \see yAxis, axis
*/
qcp::HandleFor<QCPAxis> QCPAxisRect::xAxis() const
{
    return qcp::HandleFor<QCPAxis>(mAxes.value(QCPAxis::atBottom).value(0));
}

/*!
  Returns the first axis on the left side of this axis rect: the y axis of the pair add<T>() binds a
  plottable to. An empty handle when the rect has no left axis.

  \see xAxis, axis
*/
qcp::HandleFor<QCPAxis> QCPAxisRect::yAxis() const
{
    return qcp::HandleFor<QCPAxis>(mAxes.value(QCPAxis::atLeft).value(0));
}

/*!
  Returns all axes on the axis rect sides specified with \a types.

  \a types may be a single \ref QCPAxis::AxisType or an <tt>or</tt>-combination, to get the axes of
  multiple sides.

  \see axis
*/
QList<qcp::HandleFor<QCPAxis>> QCPAxisRect::axes(QCPAxis::AxisTypes types) const
{
    QList<qcp::HandleFor<QCPAxis>> result;
    for (QCPAxis* axis : axesRaw(types))
        result.append(qcp::HandleFor<QCPAxis>(axis));
    return result;
}

/*! \internal

  The axes of the given sides, raw: the rect's own update, zoom and range passes read this one (K8).
*/
QList<QCPAxis*> QCPAxisRect::axesRaw(QCPAxis::AxisTypes types) const
{
    QList<QCPAxis*> result;
    if (types.testFlag(QCPAxis::atLeft))
        result << mAxes.value(QCPAxis::atLeft);
    if (types.testFlag(QCPAxis::atRight))
        result << mAxes.value(QCPAxis::atRight);
    if (types.testFlag(QCPAxis::atTop))
        result << mAxes.value(QCPAxis::atTop);
    if (types.testFlag(QCPAxis::atBottom))
        result << mAxes.value(QCPAxis::atBottom);
    return result;
}

/*! \overload

  Returns all axes of this axis rect.
*/
QList<qcp::HandleFor<QCPAxis>> QCPAxisRect::axes() const
{
    QList<qcp::HandleFor<QCPAxis>> result;
    for (QCPAxis* axis : axesRaw())
        result.append(qcp::HandleFor<QCPAxis>(axis));
    return result;
}

/*! \internal

  Every axis of the rect, raw: the layout passes and the zoom read this one (K8).
*/
QList<QCPAxis*> QCPAxisRect::axesRaw() const
{
    QList<QCPAxis*> result;
    QHashIterator<QCPAxis::AxisType, QList<QCPAxis*>> it(mAxes);
    while (it.hasNext())
    {
        it.next();
        result << it.value();
    }
    return result;
}

/*! \overload

  Returns all axes of this axis rect as base pointers, the type the range model lives in.
*/
QList<QCPHandle<QCPAxisBase>> QCPAxisRect::allAxes() const
{
    QList<QCPHandle<QCPAxisBase>> result;
    const QList<QCPAxisBase*> rawAxes = allAxesRaw();
    result.reserve(rawAxes.size());
    for (QCPAxisBase* axis : rawAxes)
        result << QCPHandle<QCPAxisBase>(axis);
    return result;
}

QList<QCPAxisBase*> QCPAxisRect::allAxesRaw() const
{
    QList<QCPAxisBase*> result;
    const QList<QCPAxis*> cartesianAxes = axesRaw();
    result.reserve(cartesianAxes.size());
    for (QCPAxis* axis : cartesianAxes)
        result << axis;
    return result;
}

//! Returns the axis ratio mapping of this rect: an axis ratio is a fraction of the rect.
QCPRatioTransform QCPAxisRect::ratioTransform() const
{
    return QCPRatioTransform(this);
}

/*!
  Adds a new axis to the axis rect side specified with \a type, and returns it. QCustomPlot owns the
  returned axis, so if you want to remove an axis, use \ref removeAxis instead of deleting it
  manually.

  If an axis rect side already contains one or more axes, the lower and upper endings of the new
  axis (\ref QCPAxis::setLowerEnding, \ref QCPAxis::setUpperEnding) are set to \ref
  QCPLineEnding::esHalfBar.

  \see addAxes, setFrame
*/
qcp::HandleFor<QCPAxis> QCPAxisRect::addAxis(QCPAxis::AxisType type)
{
    // A rect on its way out adds nothing: a slot one of its parts runs may ask, and a new axis
    // would die in the rect's QObject teardown, after the rect could no longer hand it out.
    if (isBeingDestroyed())
        return { };
    if (beingDestroyed(mParentPlot))
        return { };
    QCPAxis* newAxis = new QCPAxis(this, type);
    const QCPEmissionScope scope;
    if (!mAxes[type].isEmpty()) // multiple axes on one side, add half-bar axis ending to additional
                                // axes with offset
    {
        bool invert = (type == QCPAxis::atRight) || (type == QCPAxis::atBottom);
        newAxis->setLowerEnding(QCPLineEnding(QCPLineEnding::esHalfBar, 6, 10, !invert));
        newAxis->setUpperEnding(QCPLineEnding(QCPLineEnding::esHalfBar, 6, 10, invert));
    }
    mAxes[type].append(newAxis);

    // reset convenience axis pointers on parent QCustomPlot if they are unset:
    if (mParentPlot && mParentPlot->axisRectCount() > 0 && mParentPlot->axisRect(0) == this)
    {
        switch (type)
        {
            case QCPAxis::atBottom:
            {
                if (!mParentPlot->xAxis)
                    mParentPlot->xAxis = newAxis;
                break;
            }
            case QCPAxis::atLeft:
            {
                if (!mParentPlot->yAxis)
                    mParentPlot->yAxis = newAxis;
                break;
            }
            case QCPAxis::atTop:
            {
                if (!mParentPlot->xAxis2)
                    mParentPlot->xAxis2 = newAxis;
                break;
            }
            case QCPAxis::atRight:
            {
                if (!mParentPlot->yAxis2)
                    mParentPlot->yAxis2 = newAxis;
                break;
            }
        }
    }

    return qcp::HandleFor<QCPAxis>(newAxis);
}

/*!
  Adds a new axis with \ref addAxis to each axis rect side specified in \a types. This may be an
  <tt>or</tt>-combination of QCPAxis::AxisType, so axes can be added to multiple sides at once.

  Returns a list of the added axes.

  \see addAxis, setFrame
*/
QList<qcp::HandleFor<QCPAxis>> QCPAxisRect::addAxes(QCPAxis::AxisTypes types)
{
    QList<qcp::HandleFor<QCPAxis>> result;
    if (isBeingDestroyed())
        return result;
    if (types.testFlag(QCPAxis::atLeft))
        result << addAxis(QCPAxis::atLeft);
    if (types.testFlag(QCPAxis::atRight))
        result << addAxis(QCPAxis::atRight);
    if (types.testFlag(QCPAxis::atTop))
        result << addAxis(QCPAxis::atTop);
    if (types.testFlag(QCPAxis::atBottom))
        result << addAxis(QCPAxis::atBottom);
    return result;
}

/*!
  Removes the specified \a axis from the axis rect and deletes it. An axis of another rect is
  reported as misuse; nothing is deleted.

  The axis leaves at once and is freed later, like every other removal: a slot it runs finds it
  gone from the rect, its handle reads GoingAway, and \ref QObject::destroyed fires when the event
  loop frees it.

  The plottables that mapped through the axis keep their place in the plot, but lose their
  coordinate system: they are not drawn and report it once, until given a system again with
  \ref QCPPlottable::setSystem. Removing the rect afterwards does not remove them: they are no
  longer in it.

  \see addAxis, takeAxis
*/
void QCPAxisRect::removeAxis(const QCPHandle<QCPAxis>& axis)
{
    QCPAxis* const target = axis.read("no axis given", "the axis handle is dead").live();
    if (!target)
        return;
    // The handle may name the plot's own axis member, which takeAxis empties: the membership check
    // reads the target once, before anything is unlisted.
    if (!axesRaw().contains(target))
    {
        qcp::reportMisuse(Q_FUNC_INFO, "the axis is not in this axis rect");
        return;
    }
    // A rect on its way out (its own destructor, or a plot's) takes its axes with it, and nothing is
    // left behind to free later. Both answers are read before the take, whose slots may delete the
    // plot and this rect.
    qcp::detail::takeAndRetire(target, [this, target] { return takeAxis(target); }, mParentPlot,
                               isBeingDestroyed());
}

/*! \internal

  Takes \a axis out of this rect and out of everything that reaches it, without freeing it: it is
  marked retired first (a slot the unlisting runs must find it gone), unlisted, off the grid layer,
  unlinked, and out of the plot and the rect it names. Null if \a axis is not this rect's.
*/
std::unique_ptr<QCPAxis> QCPAxisRect::takeAxis(QCPAxis* axis)
{
    if (!axis || !axesRaw().contains(axis))
        return {};
    // The caller holds the plot's scope (see takeAndRetire): the next axis's offsetChanged waits
    // until this one has been retired.
    qcp::detail::markRetired(*axis);
    QCP_CHECK(unlistAxis(axis), "the axis is not in this axis rect");
    // What ~QCPAxis does for a plain delete, done now: nothing it runs later may reach back into a
    // rect or a plot that is gone by then.
    if (QCustomPlot* const plot = mParentPlot; plot && !qcp::detail::goingAway(plot))
        if (QCPGridRhiLayer* const grids = plot->gridRhiLayerIfExists())
            grids->unregisterAxis(axis);
    axis->detachLinks();
    // The axis and its grid leave the plot as any layerable does, before the plot can go: off their
    // layers, out of the hit test and out of the grab. A layer that still listed them would draw
    // them until they are freed, and neither answers any more (no rect, no plot); an axis the plot
    // still routes mouse events to would map through the rect it no longer has.
    axis->forgetGonePlot();
    if (QCPGrid* const grid = axis->mGrid.get())
        grid->forgetGonePlot();
    axis->leaveThePlot();
    axis->setParent(nullptr);
    axis->mArea = nullptr;
    // The one place every axis removal passes, takeAxis included: the axis has left the rect, the
    // plot and the grid above, and it is not freed yet. A rect on its way out says nothing, since
    // its own destructor takes the axes with it.
    if (!isBeingDestroyed())
        qcpEmit(this, mParentPlot, &QCPAxisRect::axisRemoved, axis);
    return std::unique_ptr<QCPAxis>(axis);
}

/*! \internal

  The zoom indicators that frame this rect are told to repaint: their handle reads this rect as
  gone from the moment it leaves, so the box draws no more, and the layer it was drawn on is
  invalidated here rather than at the next unrelated replot.
*/
void QCPAxisRect::updateZoomIndicators()
{
    QCustomPlot* const plot = mParentPlot;
    if (!plot || qcp::detail::goingAway(plot))
        return;
    for (int i = 0; i < plot->itemCount(); ++i)
    {
        // The indicator's handle reads the inset as gone from here on: its box draws no more. This
        // repaints the layer it was drawn on, so the frame loses the box with the removal rather
        // than at the next unrelated replot.
        auto* const indicator = qobject_cast<QCPItemZoomIndicator*>(plot->item(i).get());
        if (indicator && indicator->inset().object() == this)
            indicator->update();
    }
}

QCPCoordinateSystem* QCPAxisRect::createSystem(QCPAxisBase* key, QCPAxisBase* value)
{
    // Every axis of a rect is a cartesian one, and a frame needs one of each direction.
    auto* keyAxis = static_cast<QCPAxis*>(key);
    auto* valueAxis = static_cast<QCPAxis*>(value);
    if (keyAxis->orientation() == valueAxis->orientation())
    {
        qcp::reportMisuse(Q_FUNC_INFO, "a cartesian system needs a horizontal and a vertical axis");
        return nullptr;
    }
    return new QCPCartesianSystem(this, keyAxis, valueAxis);
}

bool QCPAxisRect::unlistAxis(QCPAxis* axis)
{
    // Every deletion of an axis comes through here: it leaves the range lists as it leaves the
    // rect, so no getter hands out an axis that is gone.
    forgetRangeAxis(axis);
    // Not from ~QObject of a plot already destroyed (a rect in no layout is its QObject child).
    // Nothing may be dirtied or re-laid out once the plot is going away.
    QCustomPlot* plot = qobject_cast<QCustomPlot*>(parentPlot());
    const bool alive = plot && !qcp::detail::goingAway(plot);
    // don't access axis->axisType(): axis may be an invalid pointer, so go through all the lists
    for (auto it = mAxes.begin(); it != mAxes.end(); ++it)
    {
        QList<QCPAxis*>& sideAxes = it.value();
        if (!sideAxes.contains(axis))
            continue;
        if (alive && sideAxes.first() == axis
            && sideAxes.size() > 1) // the next axis inherits the offset
            sideAxes[1]->setOffset(axis->offset());
        sideAxes.removeOne(axis);
        if (plot)
        {
            if (alive)
            {
                markLayersUsingAxisDirty(axis);
                // The index groups by system now: the group of a removed axis must go at the next
                // build, not linger with a dead QPointer until some unrelated change rebuilds it.
                for (QCPLayer* layer : std::as_const(plot->mLayers))
                    if (layer->itemsUseAxis(axis))
                        layer->invalidateItemIndex();
            }
            plot->axisRemoved(axis);
        }
        // The systems that map through it go while it still exists.
        dropSystemsUsing(axis);
        return true;
    }
    return false;
}

void QCPAxisRect::markLayersUsingAxisDirty(const QCPAxis* axis)
{
    for (QCPPlottable* p : mParentPlot->mPlottables)
    {
        // Through the system, in any kind: a plottable on a system of the user's own has no
        // projection to compare with (J-2), and its axis is the system's.
        QCPCoordinateSystem* system = p->systemRaw();
        if (!(system && system->usesAxis(axis)))
            continue;
        if (QCPLayer* layer = p->layerRaw())
            layer->markDirty();
        for (QCPLayer* dependent : p->dependentLayersRaw())
            dependent->markDirty();
    }
    markItemsUsingAxisDirty(axis);
}

void QCPAxisRect::markItemsUsingAxisDirty(const QCPAxis* axis)
{
    if (!mParentPlot || !axis)
        return;
    // Each layer knows which axes its items follow (and the axes of the items their anchors
    // follow): a range change marks those layers, not every item of the plot.
    for (QCPLayer* layer : std::as_const(mParentPlot->mLayers))
        if (layer->itemsUseAxis(axis))
            layer->markDirty();
}

/*!
  Zooms in (or out) to the passed rectangular region \a pixelRect, given in pixel coordinates.

  All axes of this axis rect will have their range zoomed accordingly. If you only wish to zoom
  specific axes, use the overloaded version of this method.

  \see QCustomPlot::setSelectionRectMode
*/
namespace
{
// A rangeChanged slot may delete an axis or the axis rect, or edit the rect's axis lists: the
// loops below walk snapshots, and stop once the rect is gone.
template <typename Step>
void forEachAxis(const QPointer<QCPAxisRect>& rect, const QList<QPointer<QCPAxis>> axes, Step step)
{
    for (const QPointer<QCPAxis>& axis : axes)
    {
        if (!rect)
            return;
        // An axis a slot removed during this very gesture is still there until the event loop frees
        // it, and answers nothing: it has no rect to map through any more.
        if (axis && !qcp::detail::goingAway(axis.data()))
            step(axis.data());
    }
}

// Moves the axis from its range at the drag start by the pointer's travel.
void dragAxis(QCPAxis* axis, const QCPRange& start, double fromPixel, double toPixel)
{
    const QCPScale& scale = axis->scale();
    if (scale.isLinear())
    {
        const double diff = axis->pixelToCoord(fromPixel) - axis->pixelToCoord(toPixel);
        qcp::detail::commitRange(*axis, QCPRange(start.lower + diff, start.upper + diff),
                                 QCPAxisBase::RangeOrigin::Derived);
    }
    else if (scale.isLog())
    {
        const double ratio = axis->pixelToCoord(fromPixel) / axis->pixelToCoord(toPixel);
        qcp::detail::commitRange(*axis, QCPRange(start.lower * ratio, start.upper * ratio),
                                 QCPAxisBase::RangeOrigin::Derived);
    }
    else // symlog: the pointer's travel is an offset in scale space
    {
        const double travelled = scale.toScale(axis->pixelToCoord(fromPixel))
            - scale.toScale(axis->pixelToCoord(toPixel));
        qcp::detail::commitRange(*axis, scale.shifted(start, travelled),
                                 QCPAxisBase::RangeOrigin::Derived);
    }
}

void dragAxes(const QPointer<QCPAxisRect>& rect, const QList<QPointer<QCPAxis>> axes,
              const QList<QCPRange> starts, double fromPixel, double toPixel)
{
    for (qsizetype i = 0; i < std::min(axes.size(), starts.size()) && rect; ++i)
    {
        QCPAxis* const axis = axes.at(i);
        // An axis a slot removed during this very gesture moves nothing, and neither does one whose
        // source went: both left the plot, and have no rect left to map a pixel through.
        if (!axis || qcp::detail::goingAway(axis))
            continue;
        // A linked axis drags its source, through the source's pixels: the pointer's travel is
        // mapped onto the source's rect, which may be longer or shorter than this one.
        QCPAxis* const target = axis->moveTarget().get();
        if (!target)
            continue;
        dragAxis(target, starts.at(i), axis->pixelOnMoveTarget(fromPixel),
                 axis->pixelOnMoveTarget(toPixel));
    }
}
}

void QCPAxisRect::zoom(const QRectF& pixelRect)
{
    QList<QCPHandle<QCPAxis>> axes;
    for (QCPAxis* axis : axesRaw())
        axes.append(QCPHandle<QCPAxis>(axis));
    zoom(pixelRect, axes);
}

/*! \overload

  Zooms in (or out) to the passed rectangular region \a pixelRect, given in pixel coordinates.

  Only the axes passed in \a affectedAxes will have their ranges zoomed accordingly.

  \see QCustomPlot::setSelectionRectMode
*/
void QCPAxisRect::zoom(const QRectF& pixelRect, const QList<QCPHandle<QCPAxis>>& affectedAxes)
{
    if (refuseRangeAxes(affectedAxes))
        return;
    QList<QPointer<QCPAxis>> axes;
    for (QCPAxis* axis : moveRepresentatives(qcp::pointers(affectedAxes)))
        axes.append(axis);
    forEachAxis(this, axes,
                [&pixelRect](QCPAxis* axis)
                {
                    const QCPRange pixelRange = axis->orientation() == Qt::Horizontal
                        ? QCPRange(pixelRect.left(), pixelRect.right())
                        : QCPRange(pixelRect.top(), pixelRect.bottom());
                    QCPAxis* target = axis->doMoveTarget(); // a linked axis zooms its source
                    const double lower
                        = target->pixelToCoord(axis->pixelOnMoveTarget(pixelRange.lower));
                    const double upper
                        = target->pixelToCoord(axis->pixelOnMoveTarget(pixelRange.upper));
                    if (target->scale().sanitized(QCPRange(lower, upper)) == target->range())
                        return; // a rect with no span is no answer: the axis keeps following
                    qcp::detail::commitRange(*target, QCPRange(lower, upper),
                                             QCPAxisBase::RangeOrigin::Derived);
                });
}

/*!
  Shows a frame: an axis on each of the rect's four sides, all visible, created on a side that has
  none. Further, the top/right axes are assigned the following properties of the bottom/left axes:

  \li range (\ref QCPAxis::setRange)
  \li range reversed (\ref QCPAxis::setRangeReversed)
  \li scale (\ref QCPAxis::setScale)
  \li tick visibility (\ref QCPAxis::setTicks)
  \li number format (\ref QCPAxis::setNumberFormat)
  \li number precision (\ref QCPAxis::setNumberPrecision)
  \li tick count of ticker (\ref QCPAxisTicker::setTickCount)
  \li tick origin of ticker (\ref QCPAxisTicker::setTickOrigin)

  Tick label visibility (\ref QCPAxis::setTickLabels) of the right and top axes are set to false.

  The top and right axes are linked to the bottom and left ones (\ref QCPAxis::linkTo): moving
  either end of a pair moves the other, and a drag or a zoom moves the pair once.

  \a options only takes things away: \c ticks \c false hides the ticks and tick labels of the four
  axes, \c grid \c false their grids. A field left \c true leaves the axes as they were, so a frame
  around axes whose ticks you turned off keeps them off, and tick settings made before the call
  still reach the top and right axes through the copy above. Calling the function again re-uses the
  axes that are there and re-copies the bottom/left properties, so it is harmless.
*/
void QCPAxisRect::setFrame(QCPFrameOptions options)
{
    // A rect on its way out adds nothing on a side that has no axis, for the reason addAxis() gives.
    if (isBeingDestroyed())
        return;
    if (beingDestroyed(mParentPlot))
        return;
    // Four axes get a dozen setters: their signals wait for the scope, a slot may delete one.
    const QCPEmissionScope scope;
    QCPAxis *xAxis, *yAxis, *xAxis2, *yAxis2;
    if (axisCount(QCPAxis::atBottom) == 0)
        xAxis = addAxis(QCPAxis::atBottom);
    else
        xAxis = axis(QCPAxis::atBottom);

    if (axisCount(QCPAxis::atLeft) == 0)
        yAxis = addAxis(QCPAxis::atLeft);
    else
        yAxis = axis(QCPAxis::atLeft);

    if (axisCount(QCPAxis::atTop) == 0)
        xAxis2 = addAxis(QCPAxis::atTop);
    else
        xAxis2 = axis(QCPAxis::atTop);

    if (axisCount(QCPAxis::atRight) == 0)
        yAxis2 = addAxis(QCPAxis::atRight);
    else
        yAxis2 = axis(QCPAxis::atRight);

    xAxis->setVisible(true);
    yAxis->setVisible(true);
    xAxis2->setVisible(true);
    yAxis2->setVisible(true);
    xAxis2->setTickLabels(false);
    yAxis2->setTickLabels(false);

    // A second call must re-copy from plain axes, whatever it does with the ranges afterwards.
    xAxis2->unlink();
    yAxis2->unlink();

    xAxis2->setRange(xAxis->range());
    xAxis2->setRangeReversed(xAxis->rangeReversed());
    xAxis2->setScale(xAxis->scale());
    xAxis2->setTicks(xAxis->ticks());
    xAxis2->setNumberFormat(xAxis->numberFormat());
    xAxis2->setNumberPrecision(xAxis->numberPrecision());
    xAxis2->ticker()->setTickCount(xAxis->ticker()->tickCount());
    xAxis2->ticker()->setTickOrigin(xAxis->ticker()->tickOrigin());

    yAxis2->setRange(yAxis->range());
    yAxis2->setRangeReversed(yAxis->rangeReversed());
    yAxis2->setScale(yAxis->scale());
    yAxis2->setTicks(yAxis->ticks());
    yAxis2->setNumberFormat(yAxis->numberFormat());
    yAxis2->setNumberPrecision(yAxis->numberPrecision());
    yAxis2->ticker()->setTickCount(yAxis->ticker()->tickCount());
    yAxis2->ticker()->setTickOrigin(yAxis->ticker()->tickOrigin());

    xAxis2->linkTo(QCPHandle<QCPAxis>(xAxis));
    yAxis2->linkTo(QCPHandle<QCPAxis>(yAxis));

    if (!options.ticks)
        for (QCPAxis* axis : { xAxis, yAxis, xAxis2, yAxis2 })
            axis->setTicks(false);
    if (!options.grid)
        for (QCPAxis* axis : { xAxis, yAxis, xAxis2, yAxis2 })
            axis->grid()->setVisible(false);
}

namespace
{
// An axis that is gone (deleted, or removed from its rect) is on no rect.
bool isOn(const QCPAxis* axis, const QCPAxisRect* rect)
{
    return axis && axis->axisRect() == rect;
}

// A position placed in the viewport alone (pixels or viewport ratios) names no rect: it outlives
// the rect it was made on, as it did before a rect ever existed.
bool namesAFrame(const QCPItemPosition* position)
{
    const auto frameType = [](QCPItemPosition::PositionType type)
    { return type != QCPItemPosition::ptAbsolute && type != QCPItemPosition::ptViewportRatio; };
    return frameType(position->typeX()) || frameType(position->typeY());
}
} // namespace

/*!
  Returns a list of all the plottables that are associated with this axis rect.

  A plottable is considered associated with an axis rect if it is drawn in a coordinate system of
  this axis rect.

  \see graphs, items
*/
QList<QCPPlottableOps<QCPPlottable>> QCPAxisRect::plottables() const
{
    // Note: don't append all QCPAxis::plottables() into a list, because we might get duplicate
    // entries
    QList<QCPPlottableOps<QCPPlottable>> result;
    for (QCPPlottable* plottable : mParentPlot->mPlottables)
    {
        // By the system, not by the axes: what a plottable sits in is the frame it is drawn in.
        if (plottable->system() && plottable->system()->area() == this)
            result.append(QCPPlottableOps<QCPPlottable>(plottable));
    }
    return result;
}

/*!
  Returns a list of all the graphs that are associated with this axis rect.

  A graph is considered associated with an axis rect if it is drawn in a coordinate system of this
  axis rect.

  \see plottables, items
*/
QList<QCPGraphOps<QCPGraph>> QCPAxisRect::graphs() const
{
    // Note: don't append all QCPAxis::graphs() into a list, because we might get duplicate entries
    QList<QCPGraphOps<QCPGraph>> result;
    for (QCPGraph* graph : mParentPlot->mGraphs)
    {
        if (graph->system() && graph->system()->area() == this)
            result.append(QCPGraphOps<QCPGraph>(graph));
    }
    return result;
}

/*!
  Returns a list of all the items that are associated with this axis rect.

  An item is considered associated with an axis rect if any of its positions has key or value axis
  set to an axis that is in this axis rect, or if any of its positions has \ref
  QCPItemPosition::setAxisRect set to the axis rect, or if the clip axis rect (\ref
  QCPItem::setClipAxisRect) is set to this axis rect.

  \see plottables, graphs
*/
QList<QCPItemOps<QCPItem>> QCPAxisRect::items() const
{
    // Note: don't just append all QCPAxis::items() into a list, because we might get duplicate
    // entries
    //       and miss those items that have this axis rect as clipAxisRect.
    QList<QCPItemOps<QCPItem>> result;
    for (QCPItem* item : mParentPlot->mItems)
    {
        if (item->clipAxisRect().object() == this)
        {
            result.append(QCPItemOps<QCPItem>(item));
            continue;
        }
        for (QCPItemPosition* position : item->positionsRaw())
        {
            // The rect each names, not the live answer: an item still drawn in a rect that left is
            // found by the rect's own bookkeeping.
            if (position->axisRect().object() == this || isOn(position->keyAxisRaw(), this)
                || isOn(position->valueAxisRaw(), this))
            {
                result.append(QCPItemOps<QCPItem>(item));
                break;
            }
        }
    }
    return result;
}

//! The items drawn in this rect: the ones whose positions name it, and the ones that have no
//! position at all (they draw in the rect they clip to).
QList<QCPHandle<QCPItem>> QCPAxisRect::ownedItems() const
{
    QList<QCPHandle<QCPItem>> result;
    for (QCPItem* item : mParentPlot->mItems)
    {
        if (item->positionsRaw().isEmpty())
        {
            if (item->clipAxisRect().object() == this)
                result.append(QCPHandle<QCPItem>(item));
            continue;
        }
        for (QCPItemPosition* position : item->positionsRaw())
        {
            if (!namesAFrame(position))
                continue;
            const QCPHandle<QCPCoordinateSystem> system = position->system();
            // The rect each names, not the live answer: this runs while the rect is leaving, when
            // it already reads as gone through a handle.
            if (position->axisRect().object() == this || isOn(position->keyAxisRaw(), this)
                || isOn(position->valueAxisRaw(), this) || (system && system->area() == this))
            {
                result.append(QCPHandle<QCPItem>(item));
                break;
            }
        }
    }
    return result;
}

/*!
  Returns the colour scale this rect owns, making it on the first call.

  The scale sits in the margin of the side its \ref QCPColorScale::type names, outside that side's
  axes, and this rect's auto margin on that side grows to hold it. It is visible exactly while a
  plottable colours through it: a scale nobody colours through takes no room and is never laid out.

  A colour map, a 2D histogram or a line with colour values on this rect joins the scale on its
  own, unless \ref QCPColorMapped::setColorScale picked another scale or none for it. That
  choice sticks: new colour values, new data and moves never join this scale again.

  The rect deletes the scale with itself. Removing the scale leaves this rect working; the next
  call makes a new scale.

  \see QCPColorScale
*/
QCPColorScaleOps<QCPColorScale> QCPAxisRect::colorScale()
{
    // A plot that is being destroyed takes no new element: the scale would die with it.
    if (!mayOwnColorScale() || !mParentPlot || isBeingDestroyed()
        || qcp::detail::goingAway(mParentPlot))
        return { };
    if (!mColorScale)
    {
        mColorScale = new QCPColorScale(mParentPlot);
        mColorScale->mOwnerRect = this;
        mColorScale->setParentLayerable(this); // hidden with the rect, as its axes are
        // The rect hands the scale the data area's extent: the free scale's 6 px of room at the
        // bar's ends would make the bar shorter than the data it colours.
        mColorScale->setMinimumMargins(QMargins());
        // Off the data layer: a visible bar there would make every pan repaint that layer instead
        // of shifting it. The axes layer repaints on a pan anyway, for its ticks. An inset's own
        // scale goes on its own axes layer, above its data, like its title.
        if (QCPLayer* layer = decorationLayer())
            mColorScale->setLayer(QCPHandle<QCPLayer>(layer));
        // A theme set before this scale existed must reach it like any other axis.
        if (mParentPlot->mTheme)
            mParentPlot->applyThemeToAxis(mColorScale->axis());
        colorScaleUsersChanged();
    }
    return qcp::makeHandle<QCPColorScaleOps<QCPColorScale>>(mColorScale.data());
}

/*! \internal

  Returns the rect's own title while it has not left the plot, otherwise null: a title that left
  names nothing any more, even before its free, so it takes no margin and is never restyled, placed
  or reparented to this rect again.
*/
QCPTextElement* QCPAxisRect::usedTitle() const
{
    return mTitle && !qcp::detail::goingAway(mTitle.data()) ? mTitle.data() : nullptr;
}

/*! \internal

  Returns the rect's own scale while at least one of its users colours through it, otherwise null.
  A curve whose colour values no longer match its data is a user that colours nothing. A hidden
  scale costs nothing per replot.
*/
QCPColorScale* QCPAxisRect::usedColorScale() const
{
    if (!mColorScale)
        return nullptr;
    const auto users = mColorScale->users();
    const bool shown = std::any_of(users.begin(), users.end(), [](const auto& user)
                                   { return user && user->showsColorScale(); });
    return shown ? mColorScale.data() : nullptr;
}

/*! \fn void QCPAxisRect::colorScaleGapChanged(QCP::PixelLength gap)

  Emitted when the space between the data rect and this rect's own colour bar changes, by
  \ref setColorScaleGap.
*/
void QCPAxisRect::setColorScaleGap(QCP::PixelLength gap)
{
    QCP_CHECK_OR_RETURN(std::isfinite(gap.px) && gap.px >= 0.0,
                        "a colour scale gap is zero or more");
    if (gap.px == mColorScaleGap.px)
        return;
    mColorScaleGap = gap;
    markLayoutAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxisRect::colorScaleGapChanged, this->colorScaleGap());
}

/*! \internal

  The width a vertical scale takes in a left or right margin, or the height a horizontal scale
  takes in a top or bottom margin, its own margins included.
*/
int QCPAxisRect::colorScaleExtent() const
{
    if (!mColorScale)
        return 0;
    const bool vertical = QCPAxis::orientation(mColorScale->type()) == Qt::Vertical;
    const QSize barSize = mColorScale->minimumSize();
    const QMargins barMargins = mColorScale->margins();
    return vertical ? barSize.width() + barMargins.left() + barMargins.right()
                    : barSize.height() + barMargins.top() + barMargins.bottom();
}

/*! \internal

  Puts the rect's scale in the margin of the side its type names, outside that side's axes.
*/
void QCPAxisRect::placeColorScale()
{
    const int extent = colorScaleExtent();
    QRect scaleOuterRect;
    switch (mColorScale->type())
    {
        case QCPAxis::atLeft:
            scaleOuterRect = QRect(outerRect().left(), rect().top(), extent, rect().height());
            break;
        case QCPAxis::atBottom:
            scaleOuterRect
                = QRect(rect().left(), outerRect().bottom() - extent + 1, rect().width(), extent);
            break;
        case QCPAxis::atTop:
            scaleOuterRect
                = QRect(rect().left(), outerRect().top() + titleExtent(), rect().width(), extent);
            break;
        default:
            scaleOuterRect
                = QRect(outerRect().right() - extent + 1, rect().top(), extent, rect().height());
            break;
    }
    mColorScale->setOuterRect(scaleOuterRect);
}

/*! \internal

  Called when the rect's scale gains or loses a user or changes the room it needs: the margin
  holding it moves.
*/
void QCPAxisRect::colorScaleUsersChanged()
{
    markLayoutAppearanceDirty();
}

/*!
  Sets the line of text centred above the rect, in its top margin, as QGroupBox::setTitle. Its
  font is the top axis' label font at 1.2 times its point size, in that axis' label colour, so a
  theme reaches it through the axis. An empty \a title takes no room. A title wider than the rect
  is drawn whole, centred, over its neighbours: it is not elided.

  The title is drawn on the "axes" layer and exported with the plot. In a grid of rects (\ref
  QCustomPlot::setAxisRectGrid) the rects of a row keep their data tops aligned, titled or not.
*/
void QCPAxisRect::setTitle(const QString& title)
{
    if (title == this->title() || !mParentPlot || isBeingDestroyed()
        || qcp::detail::goingAway(mParentPlot))
        return;
    // A title that left the plot, through a layout or on its own, is no title of this rect any more:
    // it is dropped, and the text asked for goes into a new one.
    if (mTitle && qcp::detail::goingAway(mTitle.data()))
        mTitle = nullptr;
    if (!mTitle)
    {
        mTitle = new QCPTextElement(mParentPlot);
        mTitle->setParentLayerable(this); // hidden with the rect, as its axes are
        if (QCPLayer* layer = decorationLayer())
            mTitle->setLayer(QCPHandle<QCPLayer>(layer));
        connect(mTitle, &QCPTextElement::textChanged, this,
                [this](const QString& text)
                {
                    mTitle->setVisible(!text.isEmpty());
                    markLayoutAppearanceDirty();
                    qcpEmitCurrent(this, mParentPlot, &QCPAxisRect::titleChanged,
                                   [this] { return this->title(); });
                });
    }
    mTitle->setText(title);
    markLayoutAppearanceDirty();
}

qcp::HandleFor<QCPTextElement> QCPAxisRect::titleElement() const
{
    // Built from the title this rect still has: one that left the plot names none, as everywhere else.
    return qcp::HandleFor<QCPTextElement>(usedTitle());
}

/*!
  Sets the title and the style it draws with. Its \a style.font and \a style.color are the ones
  used; unset, they are the top axis' label font at 1.2 times its point size and that axis' label
  colour, so a theme reaches the rest. The style is kept until another call replaces it, through
  every relayout and theme change. The rest of \a style is not used: the title is centred over the
  rect, not rotated.
*/
void QCPAxisRect::setTitle(const QString& title, const QCPTextStyle& style)
{
    mTitleStyle = style;
    if (title == this->title())
    {
        markLayoutAppearanceDirty();
        return;
    }
    setTitle(title);
}

QString QCPAxisRect::title() const
{
    const QCPTextElement* const title = usedTitle();
    return title ? title->text() : QString();
}

QCPTextStyle QCPAxisRect::titleStyle() const
{
    return mTitleStyle;
}

/*!
  Creates a rect drawn inside this one, as matplotlib's \c inset_axes: its data rect sits from \a
  topLeft to \a bottomRight of this rect's data rect, and its tick labels fall outside that rect.
  It has its own four axes, the plot's theme and an opaque background in the plot's background
  colour.

  It draws above everything of this rect, plottables added to this rect later included: it gets
  its own layers right above the plot's "axes" layer, and the plottables and items added to it go
  to the middle one. Mouse interactions inside it reach it first. It follows this rect when the
  plot resizes, is listed by QCustomPlot::axisRects after the grid's cells, is not a cell itself,
  and is deleted with this rect.

  A non-finite corner or a bottom right not below and right of \a topLeft is misuse: nothing is
  created and the handle is empty.
*/
QCPAxisRectOps<QCPAxisRect> QCPAxisRect::addInset(QCP::AxisRatio topLeft,
                                                   QCP::AxisRatio bottomRight)
{
    // The inset layout is the first thing this rect's destructor frees: an inset asked for after
    // that has nowhere to go, and the answer is quiet like every other teardown refusal.
    if (isBeingDestroyed())
        return { };
    // An inset needs a live plot to be made in. A plot being destroyed takes nothing, its own parts
    // included, and answers quietly; a rect that has no plot at all (made without one, or forgotten
    // by the one being destroyed) is a caller holding a rect it can no longer use, and is told so.
    if (qcp::detail::goingAway(mParentPlot))
        return { };
    QCP_CHECK_OR_RETURN(mParentPlot, "an inset needs a rect of a live plot",
                        QCPAxisRectOps<QCPAxisRect> { });
    const bool finite = std::isfinite(topLeft.x) && std::isfinite(topLeft.y)
        && std::isfinite(bottomRight.x) && std::isfinite(bottomRight.y);
    QCP_CHECK_OR_RETURN(finite && bottomRight.x > topLeft.x && bottomRight.y > topLeft.y,
                        "an inset needs a ratio rect of positive, finite size",
                        QCPAxisRectOps<QCPAxisRect> { });
    const QCPEmissionScope scope;
    QCPAxisRect* inset = mParentPlot->createAxisRect();
    if (!inset->makeOwnLayers(this))
    {
        // No element yet: the rect is the only thing that was made, and it leaves like every other
        // part of a plot that is busy.
        qcp::detail::retire(std::unique_ptr<QObject>(inset), mParentPlot);
        return { };
    }
    inset->setThemedBackground(mParentPlot->backgroundBrush());
    QCPLayoutInset* layout = mInsetLayout;
    layout->addElement(std::unique_ptr<QCPAxisRect>(inset),
                       QRectF(topLeft.x, topLeft.y, bottomRight.x - topLeft.x,
                              bottomRight.y - topLeft.y));
    layout->setInsetPlacement(layout->elementCount() - 1, QCPLayoutInset::ipInnerRect);
    return QCPAxisRectOps<QCPAxisRect>(inset);
}

/*! \internal

  The topmost layer of this rect's inset subtree: its own axes layer, or those of the insets nested
  in it. An inset made after a nested one goes above it, not under it.
*/
QCPLayer* QCPAxisRect::subtreeTopLayer() const
{
    QCPLayer* top = ownTopLayer();
    if (!mInsetLayout)
        return top;
    for (const QCPHandle<QCPLayoutElement>& child : mInsetLayout->elements(false))
        if (const auto* rect = qobject_cast<const QCPAxisRect*>(child.get()))
            if (QCPLayer* nested = rect->subtreeTopLayer();
                nested && (!top || nested->index() > top->index()))
                top = nested;
    return top;
}

/*! \internal

  Gives an inset three layers: its background and grids, its plottables and items, its axes. They
  sit above every inset's layers, so a newer inset draws on top of the older ones; an inset of an
  inset takes its layers above its parent's whole subtree, so it stays inside the parent's stack
  instead of jumping over the insets made after that parent. The background and data layers are
  buffered, so the render loop composites each one where it lands: the inset's GPU lines stay above
  its background. The rect, its grids and its axes move there now; what is added to it later goes to
  the middle one.
*/
bool QCPAxisRect::makeOwnLayers(const QCPAxisRect* container)
{
    QCP_CHECK_OR_RETURN(mParentPlot, "an inset needs a plot for its layers", false);
    QCPLayer* below = container ? container->subtreeTopLayer() : nullptr;
    if (!below)
        for (QCPAxisRect* rect : mParentPlot->axisRectsRaw())
            if (QCPLayer* top = rect->subtreeTopLayer();
                top && (!below || top->index() > below->index()))
                below = top;
    if (!below)
        below = mParentPlot->layer(QLatin1String("axes")).get();
    if (!below && !mParentPlot->mLayers.isEmpty())
        below = mParentPlot->mLayers.last();
    // A name counts the plot's insets, so it does not depend on where the rect landed in memory.
    const QString base = QStringLiteral("inset %1 ").arg(++mParentPlot->mInsetLayerOrdinal);
    const QCPLayer::LayerMode modes[3]
        = { QCPLayer::lmBuffered, QCPLayer::lmBuffered, QCPLayer::lmLogical };
    const char* names[3] = { "back", "data", "axes" };
    QCPLayer* made[3] = { };
    for (int i = 0; i < 3; ++i)
    {
        const QString name = base + QLatin1String(names[i]);
        if (mParentPlot->layer(name)
            || !mParentPlot->addLayer(name, QCPHandle<QCPLayer>(below), QCustomPlot::limAbove))
        {
            // Half an inset is worse than none: the layers made before the failure go too.
            for (QCPLayer* layer : made)
                if (layer)
                    mParentPlot->removeLayer(QCPHandle<QCPLayer>(layer));
            qcp::reportMisuse(Q_FUNC_INFO,
                              "an inset cannot make its own layers: a layer of that name exists");
            return false;
        }
        made[i] = mParentPlot->layer(name).get();
        made[i]->setMode(modes[i]);
        below = made[i];
    }
    mOwnLayers = { made[0], made[1], made[2] };
    mIsInset = true;
    setLayer(QCPHandle<QCPLayer>(made[0]));
    for (QCPAxis* axis : axesRaw())
    {
        axis->grid()->setLayer(QCPHandle<QCPLayer>(made[0]));
        axis->setLayer(QCPHandle<QCPLayer>(made[2]));
    }
    return true;
}

/*! \internal

  The layer a rect's own title and colour scale draw on: an inset's axes layer, above its data, or
  the plot's "axes" layer when the rect is not an inset (or lost its own layers).
*/
QCPLayer* QCPAxisRect::decorationLayer() const
{
    if (mIsInset && mOwnLayers.axes)
        return mOwnLayers.axes.data();
    return mParentPlot ? mParentPlot->layer(QLatin1String("axes")).get() : nullptr;
}

/*! \internal

  Removes an inset's own layers when it goes; whatever the user moved onto them goes to the layer
  below, as QCustomPlot::removeLayer does.
*/
void QCPAxisRect::removeOwnLayers()
{
    if (!mParentPlot || qcp::detail::goingAway(mParentPlot))
        return;
    if (mOwnLayers.data)
        // The plot's own layers may be gone: a user who removed "main" or "annotations" gets the
        // children on the layer the plot falls back to instead of a report.
        for (const QCPHandle<QCPLayerable>& child : mOwnLayers.data->children())
            if (QCPLayerable* const layerable = child.read(nullptr, nullptr).live())
                layerable->setLayer(standardLayer(mParentPlot,
                                                  qobject_cast<QCPItem*>(layerable)
                                                      ? QStringLiteral("annotations")
                                                      : QStringLiteral("main")));
    for (QCPLayer* layer :
         { mOwnLayers.axes.data(), mOwnLayers.data.data(), mOwnLayers.back.data() })
        if (layer)
            mParentPlot->removeLayer(QCPHandle<QCPLayer>(layer));
    mOwnLayers = { };
}

/*! \internal

  The height the title takes in the top margin, its own margins included; 0 without one.
*/
int QCPAxisRect::titleExtent() const
{
    const QCPTextElement* const title = usedTitle();
    if (!title || title->text().isEmpty())
        return 0;
    const QSize text = QCPLabelRenderer::measureWith(&QCPLabelRenderer::defaultRenderer(),
                                                     title->font(), title->text());
    return text.height() + title->margins().top() + title->margins().bottom();
}

/*! \internal

  Gives the title the top axis' label font, 1.2 times larger, and its label colour, except where
  the style given to setTitle() names its own font or colour.
*/
void QCPAxisRect::styleTitle()
{
    QCPTextElement* const title = usedTitle();
    if (!title)
        return;
    const QCPAxis* top = mAxes.value(QCPAxis::atTop).value(0);
    QFont font = top ? top->labelFont() : mParentPlot->font();
    if (mTitleStyle.font.resolveMask() != 0)
        font = mTitleStyle.font;
    else if (font.pointSizeF() > 0)
        font.setPointSizeF(font.pointSizeF() * 1.2);
    else
        font.setPixelSize(qRound(font.pixelSize() * 1.2));
    const QColor themed = mParentPlot ? mParentPlot->themeForeground() : QColor();
    const QColor color = mTitleStyle.color.isValid()
        ? mTitleStyle.color
        : (top ? top->labelColor() : (themed.isValid() ? themed : QColor(Qt::black)));
    if (title->font() != font)
        title->setFont(font);
    if (title->textColor() != color)
        title->setTextColor(color);
}

/*! \internal

  Puts the title at the top of the margin, outside the top axes and a colour scale above them,
  as wide as the data rect.
*/
void QCPAxisRect::placeTitle()
{
    QCPTextElement* const title = usedTitle();
    if (title)
        title->setOuterRect(QRect(rect().left(), outerRect().top(), rect().width(), titleExtent()));
}

/*!
  This method is called automatically upon replot and doesn't need to be called by users of
  QCPAxisRect.

  Calls the base class implementation to update the margins (see \ref QCPArea::updateLayout), which
  also lays out the inset layout inside the rect, then prepares the axes' ticks.

  \seebaseclassmethod
*/
void QCPAxisRect::updateLayout(UpdatePhase phase)
{
    QCPColorScale* scale = usedColorScale();
    if (mColorScale)
        mColorScale->setVisible(scale != nullptr);
    // A hidden scale is not touched at all: no layout pass, no draw, no cost per replot.
    if (scale && phase == upMargins)
        scale->updateLayout(phase); // its minimum size is the margin this rect has to add
    if (usedTitle() && phase == upMargins)
        styleTitle(); // its font is the top margin it adds

    QCPArea::updateLayout(phase);

    if (phase == upPreparation)
        for (QCPAxis* axis : axesRaw())
            axis->setupTickVectors();

    if (usedTitle() && phase == upLayout)
        placeTitle();

    if (scale)
    {
        if (phase == upLayout)
            placeColorScale();
        if (phase != upMargins) // already done before the margins were computed
            scale->updateLayout(phase);
    }
}

/*! \internal

  The axes of \a orientation a drag (\a drag true) or a zoom moves. A list the user set wins
  whole; otherwise it is every axis of that orientation in the rect, bottom then top (left then
  right), that allows the interaction: a 2.x plot dragged its bottom and left axes only, this one
  moves all four unless an axis opted out.
*/
QList<QCPAxis*> QCPAxisRect::effectiveRangeAxes(bool drag, Qt::Orientation orientation) const
{
    const bool explicitSet = drag ? mRangeDragAxesSet : mRangeZoomAxesSet;
    const QList<QCPHandle<QCPAxis>>& stored = drag
        ? (orientation == Qt::Horizontal ? mRangeDragHorzAxis : mRangeDragVertAxis)
        : (orientation == Qt::Horizontal ? mRangeZoomHorzAxis : mRangeZoomVertAxis);
    QList<QCPAxis*> result;
    if (explicitSet)
    {
        for (const QCPHandle<QCPAxis>& axis : stored)
            if (QCPAxis* const liveAxis = axis.read(nullptr, nullptr).live())
                result.append(liveAxis);
        return result;
    }
    const QList<QCPAxis::AxisType> sides = orientation == Qt::Horizontal
        ? QList<QCPAxis::AxisType> { QCPAxis::atBottom, QCPAxis::atTop }
        : QList<QCPAxis::AxisType> { QCPAxis::atLeft, QCPAxis::atRight };
    for (QCPAxis::AxisType side : sides)
    {
        for (QCPAxis* axis : axesRaw(side))
        {
            if (!axis || (drag ? !axis->rangeDraggable() : !axis->rangeZoomable()))
                continue;
            // A linked axis only stands in for its source while the source allows it too: opting
            // the source out must stop the link as well.
            QCPAxis* source = axis->doLinkSource();
            if (source && (drag ? !source->rangeDraggable() : !source->rangeZoomable()))
                continue;
            result.append(axis);
        }
    }
    return result;
}

/*! \internal

  Turns \a axes into the axes that actually move: one per source. A source listed itself wins and
  moves once; otherwise the first listed axis linked to it moves it, through its own pixel motion
  and the link's write-back, so a linked axis and its source never move twice.
*/
QList<QCPAxis*> QCPAxisRect::moveRepresentatives(const QList<QCPAxis*>& axes) const
{
    QList<QCPAxis*> moved;
    QSet<QCPAxis*> covered;
    for (QCPAxis* axis : axes)
    {
        if (!axis || axis->doLinkSource() || covered.contains(axis))
            continue;
        covered.insert(axis);
        moved.append(axis);
    }
    for (QCPAxis* axis : axes)
    {
        QCPAxis* source = axis ? axis->doLinkSource() : nullptr;
        if (!source || covered.contains(source))
            continue;
        covered.insert(source);
        moved.append(axis);
    }
    return moved;
}

/*!
  Returns the range drag axis of the \a orientation provided. If multiple axes were set, returns
  the first one (use \ref rangeDragAxes to retrieve a list with all set axes).

  \see setRangeDragAxes
*/
QCPAxisOps<QCPAxis> QCPAxisRect::rangeDragAxis(Qt::Orientation orientation)
{
    const QList<QCPHandle<QCPAxis>> axes = rangeAxes(true, orientation);
    return axes.isEmpty() ? QCPAxisOps<QCPAxis>()
                          : qcp::makeHandle<QCPAxisOps<QCPAxis>>(axes.first());
}

/*!
  Returns the range zoom axis of the \a orientation provided. If multiple axes were set, returns
  the first one (use \ref rangeZoomAxes to retrieve a list with all set axes).

  \see setRangeZoomAxes
*/
QCPAxisOps<QCPAxis> QCPAxisRect::rangeZoomAxis(Qt::Orientation orientation)
{
    const QList<QCPHandle<QCPAxis>> axes = rangeAxes(false, orientation);
    return axes.isEmpty() ? QCPAxisOps<QCPAxis>()
                          : qcp::makeHandle<QCPAxisOps<QCPAxis>>(axes.first());
}

namespace
{
// A list of one kind hands out the fluent handle, like the getter of one axis does.
QList<qcp::HandleFor<QCPAxis>> fluentAxes(const QList<QCPHandle<QCPAxis>>& axes)
{
    QList<qcp::HandleFor<QCPAxis>> result;
    result.reserve(axes.size());
    for (const QCPHandle<QCPAxis>& axis : axes)
        result.append(qcp::makeHandle<qcp::HandleFor<QCPAxis>>(axis));
    return result;
}
} // namespace

/*!
  Returns all range drag axes of the \a orientation provided.

  \see rangeZoomAxis, setRangeZoomAxes
*/
QList<qcp::HandleFor<QCPAxis>> QCPAxisRect::rangeDragAxes(Qt::Orientation orientation)
{
    return fluentAxes(rangeAxes(true, orientation));
}

/*!
  Returns all range zoom axes of the \a orientation provided.

  \see rangeDragAxis, setRangeDragAxes
*/
QList<qcp::HandleFor<QCPAxis>> QCPAxisRect::rangeZoomAxes(Qt::Orientation orientation)
{
    return fluentAxes(rangeAxes(false, orientation));
}

/*! \internal

  The handles a drag (\a drag true) or a zoom moves: a list the user set as it was given, otherwise
  the axes the interaction picks out. Every getter reads through here, so a single axis and its
  list cannot disagree.
*/
QList<QCPHandle<QCPAxis>> QCPAxisRect::rangeAxes(bool drag, Qt::Orientation orientation) const
{
    const bool explicitSet = drag ? mRangeDragAxesSet : mRangeZoomAxesSet;
    if (explicitSet)
        return drag ? (orientation == Qt::Horizontal ? mRangeDragHorzAxis : mRangeDragVertAxis)
                    : (orientation == Qt::Horizontal ? mRangeZoomHorzAxis : mRangeZoomVertAxis);
    QList<QCPHandle<QCPAxis>> result;
    for (QCPAxis* axis : effectiveRangeAxes(drag, orientation))
        result.append(QCPHandle<QCPAxis>(axis));
    return result;
}

/*!
  Returns the range zoom factor of the \a orientation provided.

  \see setRangeZoomFactor
*/
double QCPAxisRect::rangeZoomFactor(Qt::Orientation orientation)
{
    return (orientation == Qt::Horizontal ? mRangeZoomFactorHorz : mRangeZoomFactorVert);
}

/*!
  Sets which axis orientation may be range dragged by the user with mouse interaction.
  What orientation corresponds to which specific axis can be set with
  \ref setRangeDragAxes(QCPAxis *horizontal, QCPAxis *vertical). By default every axis of the rect
  of that orientation moves, unless it opted out with \ref QCPAxis::setRangeDraggable.

  To disable range dragging entirely, pass \c nullptr as \a orientations or remove \ref
  QCP::iRangeDrag from \ref QCustomPlot::setInteractions. To enable range dragging for both
  directions, pass <tt>Qt::Horizontal | Qt::Vertical</tt> as \a orientations.

  In addition to setting \a orientations to a non-zero value, make sure \ref
  QCustomPlot::setInteractions contains \ref QCP::iRangeDrag to enable the range dragging
  interaction.

  \see setRangeZoom, setRangeDragAxes, QCustomPlot::setNoAntialiasingOnDrag
*/
void QCPAxisRect::setRangeDrag(Qt::Orientations orientations)
{
    if (mRangeDrag == orientations)
        return;
    mRangeDrag = orientations;
    qcpEmit(this, mParentPlot, &QCPAxisRect::rangeDragChanged, rangeDrag());
}

/*!
  Sets which axis orientation may be zoomed by the user with the mouse wheel. What orientation
  corresponds to which specific axis can be set with \ref setRangeZoomAxes(QCPAxis *horizontal,
  QCPAxis *vertical). By default every axis of the rect of that orientation zooms, unless it opted
  out with \ref QCPAxis::setRangeZoomable.

  To disable range zooming entirely, pass \c nullptr as \a orientations or remove \ref
  QCP::iRangeZoom from \ref QCustomPlot::setInteractions. To enable range zooming for both
  directions, pass <tt>Qt::Horizontal | Qt::Vertical</tt> as \a orientations.

  In addition to setting \a orientations to a non-zero value, make sure \ref
  QCustomPlot::setInteractions contains \ref QCP::iRangeZoom to enable the range zooming
  interaction.

  \see setRangeZoomFactor, setRangeZoomAxes, setRangeDrag
*/
void QCPAxisRect::setRangeZoom(Qt::Orientations orientations)
{
    if (mRangeZoom == orientations)
        return;
    mRangeZoom = orientations;
    qcpEmit(this, mParentPlot, &QCPAxisRect::rangeZoomChanged, rangeZoom());
}

/*! \overload

  Sets the axes whose range will be dragged when \ref setRangeDrag enables mouse range dragging on
  the QCustomPlot widget. Pass \c nullptr if no axis shall be dragged in the respective
  orientation.

  Use the overload taking a list of axes, if multiple axes (more than one per orientation) shall
  react to dragging interactions.

  \see setRangeZoomAxes
*/
void QCPAxisRect::forgetRangeAxis(const QCPAxis* axis)
{
    for (QList<QCPHandle<QCPAxis>>* axes :
         { &mRangeDragHorzAxis, &mRangeDragVertAxis, &mRangeZoomHorzAxis, &mRangeZoomVertAxis })
        // The object it names, not the live answer: the axis forgets its range row while leaving,
        // when it already reads as gone through a handle.
        axes->removeIf([axis](const QCPHandle<QCPAxis>& held) { return held.object() == axis; });
}

bool QCPAxisRect::refuseRangeAxes(const QList<QCPHandle<QCPAxis>>& axes)
{
    for (const QCPHandle<QCPAxis>& axis : axes)
        if (!axis.read("no axis given", "a passed axis was dead").live())
            return true;
    return false;
}

void QCPAxisRect::setRangeDragAxes(const QCPHandle<QCPAxis>& horizontal,
                                   const QCPHandle<QCPAxis>& vertical)
{
    const qcp::MisuseSite site(std::source_location::current());
    const auto horizontalRead = horizontal.read(nullptr, "the horizontal drag axis handle is dead");
    if (horizontalRead.refused())
        return;
    const qcp::HandleRead<QCPAxis> verticalRead =
        vertical.read(nullptr, "the vertical drag axis handle is dead");
    if (verticalRead.refused())
        return;
    QList<QCPHandle<QCPAxis>> horz, vert;
    if (horizontalRead.live())
        horz.append(horizontal);
    if (verticalRead.live())
        vert.append(vertical);
    setRangeDragAxes(horz, vert);
}

/*! \overload

  This method allows to set up multiple axes to react to horizontal and vertical dragging. The drag
  orientation that the respective axis will react to is deduced from its orientation (\ref
  QCPAxis::orientation).

  In the unusual case that you wish to e.g. drag a vertically oriented axis with a horizontal drag
  motion, use the overload taking two separate lists for horizontal and vertical dragging.
*/
void QCPAxisRect::setRangeDragAxes(const QList<QCPHandle<QCPAxis>>& axes)
{
    const qcp::MisuseSite site(std::source_location::current());
    if (refuseRangeAxes(axes))
        return;
    QList<QCPHandle<QCPAxis>> horz, vert;
    for (const QCPHandle<QCPAxis>& axis : axes)
        (axis->orientation() == Qt::Horizontal ? horz : vert).append(axis);
    setRangeDragAxes(horz, vert);
}

/*! \overload

  This method allows to set multiple axes up to react to horizontal and vertical dragging, and
  define specifically which axis reacts to which drag orientation (irrespective of the axis
  orientation).
*/
void QCPAxisRect::setRangeDragAxes(const QList<QCPHandle<QCPAxis>>& horizontal,
                                   const QList<QCPHandle<QCPAxis>>& vertical)
{
    const qcp::MisuseSite site(std::source_location::current());
    if (refuseRangeAxes(horizontal) || refuseRangeAxes(vertical))
        return;
    mRangeDragAxesSet = true;
    mRangeDragHorzAxis = horizontal;
    mRangeDragVertAxis = vertical;
}

/*!
  Sets the axes whose range will be zoomed when \ref setRangeZoom enables mouse wheel zooming on
  the QCustomPlot widget. Pass \c nullptr if no axis shall be zoomed in the respective orientation.

  The two axes can be zoomed with different strengths, when different factors are passed to \ref
  setRangeZoomFactor(double horizontalFactor, double verticalFactor).

  Use the overload taking a list of axes, if multiple axes (more than one per orientation) shall
  react to zooming interactions.

  \see setRangeDragAxes
*/
void QCPAxisRect::setRangeZoomAxes(const QCPHandle<QCPAxis>& horizontal,
                                   const QCPHandle<QCPAxis>& vertical)
{
    const qcp::MisuseSite site(std::source_location::current());
    const auto horizontalRead = horizontal.read(nullptr, "the horizontal zoom axis handle is dead");
    if (horizontalRead.refused())
        return;
    const qcp::HandleRead<QCPAxis> verticalRead =
        vertical.read(nullptr, "the vertical zoom axis handle is dead");
    if (verticalRead.refused())
        return;
    QList<QCPHandle<QCPAxis>> horz, vert;
    if (horizontalRead.live())
        horz.append(horizontal);
    if (verticalRead.live())
        vert.append(vertical);
    setRangeZoomAxes(horz, vert);
}

/*! \overload

  This method allows to set up multiple axes to react to horizontal and vertical range zooming. The
  zoom orientation that the respective axis will react to is deduced from its orientation (\ref
  QCPAxis::orientation).

  In the unusual case that you wish to e.g. zoom a vertically oriented axis with a horizontal zoom
  interaction, use the overload taking two separate lists for horizontal and vertical zooming.
*/
void QCPAxisRect::setRangeZoomAxes(const QList<QCPHandle<QCPAxis>>& axes)
{
    const qcp::MisuseSite site(std::source_location::current());
    if (refuseRangeAxes(axes))
        return;
    QList<QCPHandle<QCPAxis>> horz, vert;
    for (const QCPHandle<QCPAxis>& axis : axes)
        (axis->orientation() == Qt::Horizontal ? horz : vert).append(axis);
    setRangeZoomAxes(horz, vert);
}

/*! \overload

  This method allows to set multiple axes up to react to horizontal and vertical zooming, and
  define specifically which axis reacts to which zoom orientation (irrespective of the axis
  orientation).
*/
void QCPAxisRect::setRangeZoomAxes(const QList<QCPHandle<QCPAxis>>& horizontal,
                                   const QList<QCPHandle<QCPAxis>>& vertical)
{
    const qcp::MisuseSite site(std::source_location::current());
    if (refuseRangeAxes(horizontal) || refuseRangeAxes(vertical))
        return;
    mRangeZoomAxesSet = true;
    mRangeZoomHorzAxis = horizontal;
    mRangeZoomVertAxis = vertical;
}

/*!
  Forgets the explicit drag axis lists and returns to dragging every axis of the rect that allows
  it (see \ref QCPAxis::setRangeDraggable).

  \see setRangeDragAxes
*/
void QCPAxisRect::resetRangeDragAxes()
{
    mRangeDragAxesSet = false;
    mRangeDragHorzAxis.clear();
    mRangeDragVertAxis.clear();
}

/*!
  Forgets the explicit zoom axis lists and returns to zooming every axis of the rect that allows
  it (see \ref QCPAxis::setRangeZoomable).

  \see setRangeZoomAxes
*/
void QCPAxisRect::resetRangeZoomAxes()
{
    mRangeZoomAxesSet = false;
    mRangeZoomHorzAxis.clear();
    mRangeZoomVertAxis.clear();
}

/*!
  Sets how strong one rotation step of the mouse wheel zooms, when range zoom was activated with
  \ref setRangeZoom. The two parameters \a horizontalFactor and \a verticalFactor provide a way to
  let the horizontal axis zoom at different rates than the vertical axis. Which axis is horizontal
  and which is vertical, can be set with \ref setRangeZoomAxes.

  When the zoom factor is greater than one, scrolling the mouse wheel backwards (towards the user)
  will zoom in (make the currently visible range smaller). For zoom factors smaller than one, the
  same scrolling direction will zoom out.
*/
void QCPAxisRect::setRangeZoomFactor(double horizontalFactor, double verticalFactor)
{
    mRangeZoomFactorHorz = horizontalFactor;
    mRangeZoomFactorVert = verticalFactor;
}

/*! \overload

  Sets both the horizontal and vertical zoom \a factor.
*/
void QCPAxisRect::setRangeZoomFactor(double factor)
{
    mRangeZoomFactorHorz = factor;
    mRangeZoomFactorVert = factor;
}

/*! \internal

  This function makes sure multiple axes on the side specified with \a type don't collide, but are
  distributed according to their respective space requirement (QCPAxis::calculateMargin).

  It does this by setting an appropriate offset (\ref QCPAxis::setOffset) on all axes except the
  one with index zero.

  This function is called by \ref calculateAutoMargin.
*/
void QCPAxisRect::updateAxesOffset(QCPAxis::AxisType type)
{
    const QList<QCPAxis*> axesList = mAxes.value(type);
    if (axesList.isEmpty())
        return;

    // calculateMargin() is a virtual a user class may reimplement: it may remove an axis, or plainly
    // delete one (which unlists it here). Every turn asks the live list before it reads an axis, so
    // a freed one is only ever compared, never dereferenced; the previous axis is the last one that
    // is still there.
    QCPAxis* previous = nullptr;
    bool isFirstVisible = false;
    for (QCPAxis* const axis : axesList)
    {
        if (!mAxes.value(type).contains(axis))
            continue;
        if (!previous)
        {
            // if the first axis is visible, the second axis isn't the first visible axis
            previous = axis;
            isFirstVisible = !axis->visible();
            continue;
        }
        int offset = previous->offset();
        offset += previous->calculateMargin();
        if (!mAxes.value(type).contains(axis))
            continue; // the margin above removed this axis
        if (axis->visible()) // only add inner tick length to offset if this axis is visible and
                             // it's not the first visible one (might happen if true first axis is
                             // invisible)
        {
            if (!isFirstVisible)
                offset += axis->tickLengthIn();
            isFirstVisible = false;
        }
        axis->setOffset(offset);
        previous = axis;
    }
}

/* inherits documentation from base class */
int QCPAxisRect::calculateAutoMargin(QCP::MarginSide side)
{
    if (!mAutoMargins.testFlag(side))
        qDebug() << Q_FUNC_INFO << "Called with side that isn't specified as auto margin";

    updateAxesOffset(QCPAxis::marginSideToAxisType(side));

    // note: only need to look at the last (outer most) axis to determine the total margin, due to
    // updateAxisOffset call
    const QList<QCPAxis*> axesList = mAxes.value(QCPAxis::marginSideToAxisType(side));
    int margin = 0;
    if (!axesList.isEmpty())
    {
        // The list is the live one, taken after the walk: calculateMargin() is a virtual that may
        // have removed the outer axis, so the last entry is the outermost one still there.
        QCPAxis* const outer = axesList.last();
        margin = outer->offset();
        margin += outer->calculateMargin();
    }
    if (const QCPColorScale* scale = usedColorScale())
        if (QCPAxis::marginSideToAxisType(side) == scale->type())
            margin += colorScaleExtent() + qRound(colorScaleGap().px);
    if (side == QCP::msTop)
        margin += titleExtent();
    return margin;
}

/*! \internal

  Reacts to a change in layout to potentially set the convenience axis pointers \ref
  QCustomPlot::xAxis, \ref QCustomPlot::yAxis, etc. of the parent QCustomPlot to the respective
  axes of this axis rect. This is only done if the respective convenience pointer is currently zero
  and if there is no QCPAxisRect at position (0, 0) of the plot layout.

  This automation makes it simpler to replace the main axis rect with a newly created one, without
  the need to manually reset the convenience pointers.
*/
void QCPAxisRect::layoutChanged()
{
    if (mParentPlot && mParentPlot->axisRectCount() > 0 && mParentPlot->axisRect(0) == this)
    {
        if (axisCount(QCPAxis::atBottom) > 0 && !mParentPlot->xAxis)
            mParentPlot->xAxis = axis(QCPAxis::atBottom);
        if (axisCount(QCPAxis::atLeft) > 0 && !mParentPlot->yAxis)
            mParentPlot->yAxis = axis(QCPAxis::atLeft);
        if (axisCount(QCPAxis::atTop) > 0 && !mParentPlot->xAxis2)
            mParentPlot->xAxis2 = axis(QCPAxis::atTop);
        if (axisCount(QCPAxis::atRight) > 0 && !mParentPlot->yAxis2)
            mParentPlot->yAxis2 = axis(QCPAxis::atRight);
    }
}

/*! \internal

  Event handler for when a mouse button is pressed on the axis rect. If the left mouse button is
  pressed, the range dragging interaction is initialized (the actual range manipulation happens in
  the \ref mouseMoveEvent).

  The mDragging flag is set to true and some anchor points are set that are needed to determine the
  distance the mouse was dragged in the mouse move/release events later.

  \see mouseMoveEvent, mouseReleaseEvent
*/
void QCPAxisRect::mousePressEvent(QMouseEvent* event, [[maybe_unused]] const QVariant& details)
{
    if (event->buttons() & Qt::LeftButton)
    {
        mDragging = true;
        // initialize antialiasing backup in case we start dragging:
        if (mParentPlot->noAntialiasingOnDrag())
        {
            // Inside a wheel zoom's restore window the plot shows the wheel's forced state.
            mAADragBackup = mWheelZooming ? mAAWheelBackup : mParentPlot->antialiasedElements();
            mNotAADragBackup
                = mWheelZooming ? mNotAAWheelBackup : mParentPlot->notAntialiasedElements();
        }
        // Mouse range dragging interaction:
        if (mParentPlot->interactions().testFlag(QCP::iRangeDrag))
        {
            mDragHorzAxes.clear();
            mDragStartHorzRange.clear();
            for (QCPAxis* axis : moveRepresentatives(effectiveRangeAxes(true, Qt::Horizontal)))
            {
                mDragHorzAxes.append(axis);
                mDragStartHorzRange.append(axis->doMoveTarget()->range());
            }
            mDragVertAxes.clear();
            mDragStartVertRange.clear();
            for (QCPAxis* axis : moveRepresentatives(effectiveRangeAxes(true, Qt::Vertical)))
            {
                mDragVertAxes.append(axis);
                mDragStartVertRange.append(axis->doMoveTarget()->range());
            }
        }
    }
}

/*! \internal

  Event handler for when the mouse is moved on the axis rect. If range dragging was activated in a
  preceding \ref mousePressEvent, the range is moved accordingly.

  \see mousePressEvent, mouseReleaseEvent
*/
void QCPAxisRect::mouseMoveEvent(QMouseEvent* event, const QPointF& startPos)
{
    // Mouse range dragging interaction:
    if (!mDragging || !mParentPlot->interactions().testFlag(QCP::iRangeDrag))
        return;
    const QPointer<QCPAxisRect> alive(this);
    const QPointF pos = event->pos();
    if (mRangeDrag.testFlag(Qt::Horizontal))
        dragAxes(alive, mDragHorzAxes, mDragStartHorzRange, startPos.x(), pos.x());
    if (alive && mRangeDrag.testFlag(Qt::Vertical))
        dragAxes(alive, mDragVertAxes, mDragStartVertRange, startPos.y(), pos.y());

    if (alive && mRangeDrag != 0) // if either vertical or horizontal drag was enabled, do a replot
    {
        if (mParentPlot->noAntialiasingOnDrag())
            mParentPlot->setNotAntialiasedElements(QCP::aeAll);
        mParentPlot->replot(QCustomPlot::rpQueuedReplot);
    }
}

/* inherits documentation from base class */
void QCPAxisRect::mouseReleaseEvent([[maybe_unused]] QMouseEvent* event,
                                    [[maybe_unused]] const QPointF& startPos)
{
    mDragging = false;
    if (mParentPlot->noAntialiasingOnDrag())
    {
        mParentPlot->setAntialiasedElements(mAADragBackup);
        mParentPlot->setNotAntialiasedElements(mNotAADragBackup);
    }
}

/*! \internal

  Event handler for mouse wheel events. If rangeZoom is Qt::Horizontal, Qt::Vertical or both, the
  ranges of the axes defined as rangeZoomHorzAxis and rangeZoomVertAxis are scaled. The center of
  the scaling operation is the current cursor position inside the axis rect. The scaling factor is
  dependent on the mouse wheel delta (which direction the wheel was rotated) to provide a natural
  zooming feel. The Strength of the zoom can be controlled via \ref setRangeZoomFactor.

  Note, that event->angleDelta() is usually +/-120 for single rotation steps. However, if the mouse
  wheel is turned rapidly, many steps may bunch up to one event, so the delta may then be multiples
  of 120. This is taken into account here, by calculating \a wheelSteps and using it as exponent of
  the range zoom factor. This takes care of the wheel direction automatically, by inverting the
  factor, when the wheel step is negative (f^-1 = 1/f).
*/
namespace
{
// Moves the axis so its data follows a pointer moved by pixels along it, as a drag does.
void followPointer(QCPAxis* axis, double pixels)
{
    // A linked axis pans its source, through the source's pixels.
    QCPAxis* target = axis->moveTarget().get();
    const QCPRange range = target->range();
    const double from = axis->pixelOnMoveTarget(0.0);
    const double to = axis->pixelOnMoveTarget(pixels);
    const QCPScale& scale = target->scale();
    if (scale.isLog())
    {
        const double ratio = target->pixelToCoord(from) / target->pixelToCoord(to);
        qcp::detail::commitRange(*target, QCPRange(range.lower * ratio, range.upper * ratio),
                                 QCPAxisBase::RangeOrigin::Derived);
    }
    else if (scale.isLinear())
    {
        const double diff = target->pixelToCoord(from) - target->pixelToCoord(to);
        qcp::detail::commitRange(*target, QCPRange(range.lower + diff, range.upper + diff),
                                 QCPAxisBase::RangeOrigin::Derived);
    }
    else // symlog: the pointer's travel is an offset in scale space
    {
        const double travelled
            = scale.toScale(target->pixelToCoord(from)) - scale.toScale(target->pixelToCoord(to));
        qcp::detail::commitRange(*target, scale.shifted(range, travelled),
                                 QCPAxisBase::RangeOrigin::Derived);
    }
}

// A trackpad reports the swipe in pixels; a mouse wheel only in angle steps.
QPointF swipePixels(const QWheelEvent* event)
{
    constexpr double pixelsPerWheelStep = 50.0;
    return event->pixelDelta().isNull()
        ? QPointF(event->angleDelta()) * (pixelsPerWheelStep / 120.0)
        : QPointF(event->pixelDelta());
}
}

void QCPAxisRect::panByPixels(QCP::PixelOffset delta)
{
    const QPointer<QCPAxisRect> alive(this);
    QList<QPointer<QCPAxis>> moved;
    if (mRangeDrag.testFlag(Qt::Horizontal))
    {
        for (QCPAxis* axis : moveRepresentatives(effectiveRangeAxes(true, Qt::Horizontal)))
            moved.append(axis);
        forEachAxis(alive, moved, [&](QCPAxis* axis) { followPointer(axis, delta.dx); });
    }
    if (alive && mRangeDrag.testFlag(Qt::Vertical))
    {
        moved.clear();
        for (QCPAxis* axis : moveRepresentatives(effectiveRangeAxes(true, Qt::Vertical)))
            moved.append(axis);
        forEachAxis(alive, moved, [&](QCPAxis* axis) { followPointer(axis, delta.dy); });
    }
}

void QCPAxisRect::zoomAt(QCP::Pixels pos, double factor)
{
    zoomAxesAt(QPointF(pos.x, pos.y), factor, factor);
}

void QCPAxisRect::zoomAxesAt(const QPointF& pos, double horizontalFactor, double verticalFactor)
{
    const QPointer<QCPAxisRect> alive(this);
    QList<QPointer<QCPAxis>> moved;
    if (mRangeZoom.testFlag(Qt::Horizontal))
    {
        for (QCPAxis* axis : moveRepresentatives(effectiveRangeAxes(false, Qt::Horizontal)))
            moved.append(axis);
        forEachAxis(alive, moved,
                    [&](QCPAxis* axis)
                    {
                        QCPAxis* target = axis->doMoveTarget(); // a linked axis zooms its source
                        qcp::detail::scaleRange(*target, horizontalFactor,
                                                target->pixelToCoord(
                                                    axis->pixelOnMoveTarget(pos.x())));
                    });
    }
    if (alive && mRangeZoom.testFlag(Qt::Vertical))
    {
        moved.clear();
        for (QCPAxis* axis : moveRepresentatives(effectiveRangeAxes(false, Qt::Vertical)))
            moved.append(axis);
        forEachAxis(alive, moved,
                    [&](QCPAxis* axis)
                    {
                        QCPAxis* target = axis->doMoveTarget(); // a linked axis zooms its source
                        qcp::detail::scaleRange(*target, verticalFactor,
                                                target->pixelToCoord(
                                                    axis->pixelOnMoveTarget(pos.y())));
                    });
    }
}

void QCPAxisRect::wheelEvent(QWheelEvent* event)
{
    PROFILE_HERE_N("QCPAxisRect::wheelEvent");
    const QPointF pos = event->position();

    // With gestures, a swipe pans; a pinch arrives as Ctrl+wheel and zooms below.
    if (mParentPlot->interactions().testFlag(QCP::iGestures)
        && !event->modifiers().testFlag(Qt::ControlModifier))
    {
        const QPointF pixels = swipePixels(event);
        if (pixels.isNull()) // a swipe that moves nothing is no answer: the axis keeps following
            return;
        if (mParentPlot->interactions().testFlag(QCP::iRangeDrag))
        {
            const QPointer<QCPAxisRect> alive(this); // a rangeChanged slot may delete this rect
            panByPixels(QCP::PixelOffset { pixels.x(), pixels.y() });
            if (alive)
                mParentPlot->replot(QCustomPlot::rpQueuedReplot);
        }
        return;
    }

    // A browser pinch can come with a pixel delta only.
    const double delta
        = event->angleDelta().y() != 0 ? event->angleDelta().y() : event->pixelDelta().y();
    if (delta == 0) // no step asked for: a zoom that changes no range is no answer
        return;

    // Mouse range zooming interaction:
    if (mParentPlot->interactions().testFlag(QCP::iRangeZoom))
    {
        if (mRangeZoom != 0)
        {
            if (mParentPlot->noAntialiasingOnDrag())
            {
                if (!mWheelZooming)
                {
                    mWheelZooming = true;
                    // During a drag the plot shows the drag's forced state.
                    const bool dragForced = mDragging && mParentPlot->noAntialiasingOnDrag();
                    mAAWheelBackup
                        = dragForced ? mAADragBackup : mParentPlot->antialiasedElements();
                    mNotAAWheelBackup
                        = dragForced ? mNotAADragBackup : mParentPlot->notAntialiasedElements();
                }
                mParentPlot->setNotAntialiasedElements(QCP::aeAll);
                mWheelZoomRestoreTimer.start();
            }

            const double wheelSteps = delta / 120.0;
            const QPointer<QCPAxisRect> alive(this); // a rangeChanged slot may delete this rect
            zoomAxesAt(pos, qPow(mRangeZoomFactorHorz, wheelSteps),
                       qPow(mRangeZoomFactorVert, wheelSteps));
            if (alive)
                mParentPlot->replot(QCustomPlot::rpQueuedReplot);
        }
    }
}

void QCPAxisRect::markLayoutAppearanceDirty()
{
    if (!mParentPlot) // the constructor sets sizes before there is a plot to mark
        return QCPLayoutElement::markLayoutAppearanceDirty();
    // Not just the rect's own layer: a pending pan translation would keep the axes, grids and
    // plottables of this rect at their old pixels.
    markAffectedLayersDirty(true);
    QCPLayoutElement::markLayoutAppearanceDirty();
}

void QCPAxisRect::markAffectedLayersDirty(bool invalidate)
{
    // Collect unique layers from axes, grids, and plottables in this rect.
    // Typically <=4 unique layers, so linear scan is fine.
    QVarLengthArray<QCPLayer*, 8> seen;
    auto markOnce = [&](QCPLayer* l)
    {
        if (l && !seen.contains(l))
        {
            seen.append(l);
            if (invalidate)
                l->invalidatePaintBuffer();
            else
                l->markDirty();
        }
    };

    const bool gpuGrid = mParentPlot && mParentPlot->gridRhiLayer() != nullptr;
    for (const auto& axisList : mAxes)
    {
        for (QCPAxis* ax : axisList)
        {
            markOnce(ax->layerRaw());
            // A linked axis' grid is drawn by the CPU while the GPU grid has it skipped.
            if (QCPGrid* grid = ax->gridRaw(); grid && (!gpuGrid || ax->doLinkSource()))
                markOnce(grid->layerRaw());
        }
    }
    for (QCPPlottable* p : mParentPlot ? mParentPlot->mPlottables : QList<QCPPlottable*> { })
    {
        // One pass over the plot's plottables, selected by the system they are drawn in: a
        // plottable whose system died (its axis was removed) is skipped as it draws nothing.
        if (QCPCoordinateSystem* system = p->systemRaw(); system && system->areaRaw() == this)
        {
            markOnce(p->layerRaw());
            for (QCPLayer* dependent : p->dependentLayersRaw())
                markOnce(dependent);
        }
    }
}
