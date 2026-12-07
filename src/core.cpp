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

/*! \file */

#include "alignment-group.h"
#include "construct.h"
#include "core.h"
#include <memory>
#include <algorithm>
#include <utility>
#include <vector>
#include "misuse.h"
#include "plottables/plottable-bars.h"
#include "plottables/plottable-group.h"
#include "item-creation-state.h"
#include "overlay.h"

#include "Profiling.hpp"
#include "axis/axis.h"
#include "axis/labelrenderer.h"
#include "coordinate-system.h"
#include "items/item.h"
#include "items/item-text.h"
#include "items/item-tracer.h"
#include "polar/angularaxis.h"
#include "polar/polargraph.h"
#include "polar/radialaxis.h"
#include "layer.h"
#include "layoutelements/area.h"
#include "layoutelements/layoutelement-axisrect.h"
#include "layoutelements/layoutelement-legend.h"
#include "painting/painter.h"
#include "painting/paintbuffer.h"
#include "painting/paintbuffer-pixmap.h"
#include "painting/paintbuffer-rhi.h"
#include "painting/plottable-rhi-layer.h"
#include "painting/grid-rhi-layer.h"
#include "painting/scatter-rhi-layer.h"
#include <QSet>
#include <QQueue>
#include <rhi/qrhi.h>
#include "embedded_shaders.h"
#include "painting/rhi-utils.h"
#include "plottables/plottable.h"
#include "plottables/plottable-bars.h"
#include "plottables/plottable-colormap.h"
#include "plottables/plottable-colormap2.h"
#include "plottables/plottable-errorbar.h"
#include "plottables/plottable-graph.h"
#include "plottables/plottable-histogram2d.h"
#include "selectionrect.h"
#include "theme.h"
#include "layoutelements/layoutelement-textelement.h"
#include "layoutelements/layoutelement-colorscale.h"

#include <QTimer>
#include "datasource/pipeline-scheduler.h"

#include <atomic>

quint64 qcp::nextFrameEpoch()
{
    // One counter for the process: a plot's address may be reused after it is deleted, an epoch may
    // not. See QCustomPlot::frameEpoch().
    static std::atomic<quint64> counter { 0 };
    return ++counter;
}

// Selection and input handlers call into layerables whose signals reach user slots, and a slot may
// delete any layerable: these loops walk guarded snapshots instead of the live lists.
namespace
{
using qcp::guarded;
} // namespace

namespace
{
//! Registers the pointer types the library's signals carry, once, at load: moc files such a pointer
//! as an unresolved metatype, so a reader that resolves it by name (a QSignalSpy, a queued call,
//! QMetaType::fromName) finds a registered type instead of relying on what Qt infers by itself.
struct SignalPointerTypes
{
    SignalPointerTypes()
    {
        qRegisterMetaType<QCPPlottable*>();
        qRegisterMetaType<QCPItem*>();
        qRegisterMetaType<QCPAxis*>();
        qRegisterMetaType<QCPLabelRenderer*>();
        qRegisterMetaType<QCPPolarAxisRadial*>();
        qRegisterMetaType<QCPLegend*>();
        qRegisterMetaType<QCPLegendItem*>();
        qRegisterMetaType<QCPSelectionRect*>();
        qRegisterMetaType<QCPSelectionDecorator*>();
        qRegisterMetaType<QCPCoordinateSystem*>();
        qRegisterMetaType<QCPLayer*>();
        qRegisterMetaType<QCPPlottableGroup*>();
        qRegisterMetaType<QCPBarsGroup*>();
        qRegisterMetaType<QCPAxisRect*>();
        qRegisterMetaType<QCPArea*>();
        qRegisterMetaType<QCPGraph*>();
        qRegisterMetaType<QCPLayoutElement*>();
    }
};

const SignalPointerTypes signalPointerTypes;
} // namespace


////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCustomPlot
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCustomPlot

  \brief The central class of the library. This is the QWidget which displays the plot and
  interacts with the user.

  For tutorials on how to use QCustomPlot, see the website\n
  https://www.qcustomplot.com/
*/

/* start of documentation of inline functions */

/*! \fn QCPSelectionRect *QCustomPlot::selectionRect() const

  Allows access to the currently used QCPSelectionRect instance (or subclass thereof), that is used
  to handle and draw selection rect interactions (see \ref setSelectionRectMode).

  Do not keep the returned pointer across a signal: a slot may delete or replace the rect. Read it
  again instead; it is null once the rect is gone.

  \see setSelectionRect
*/

/* end of documentation of inline functions */
/* start of documentation of signals */

/*! \fn void QCustomPlot::mouseDoubleClick(QMouseEvent *event)

  This signal is emitted when the QCustomPlot receives a mouse double click event.

  Like every input signal, it is delivered when QCustomPlot has handled the event, before Qt goes on
  with it, so a slot may delete the plot; \a event is the event itself.
*/

/*! \fn void QCustomPlot::mousePress(QMouseEvent *event)

  This signal is emitted when the QCustomPlot receives a mouse press event.

  Like every input signal, it is delivered when QCustomPlot has handled the event, before Qt goes on
  with it, so a slot may delete the plot; \a event is the event itself. Unlike in 2.x, a slot can
  no longer change how this press drags (\ref QCPAxisRect::setRangeDragAxes applies from the next
  press); an event filter on the plot sees the press first.
*/

/*! \fn void QCustomPlot::mouseMove(QMouseEvent *event)

  This signal is emitted when the QCustomPlot receives a mouse move event.

  Like every input signal, it is delivered when QCustomPlot has handled the event, before Qt goes on
  with it, so a slot may delete the plot; \a event is the event itself.
*/

/*! \fn void QCustomPlot::mouseRelease(QMouseEvent *event)

  This signal is emitted when the QCustomPlot receives a mouse release event.

  Like every input signal, it is delivered when QCustomPlot has handled the event, before Qt goes on
  with it, so a slot may delete the plot; \a event is the event itself.
*/

/*! \fn void QCustomPlot::mouseWheel(QMouseEvent *event)

  This signal is emitted when the QCustomPlot receives a mouse wheel event.

  Like every input signal, it is delivered when QCustomPlot has handled the event, before Qt goes on
  with it, so a slot may delete the plot; \a event is the event itself. Unlike in 2.x, a slot can
  no longer change how this wheel step zooms, but \c event->ignore() now passes the wheel on to
  the parent widget (once Qt::WA_NoMousePropagation, which QCustomPlot sets, is cleared).
*/

/*! \fn void QCustomPlot::plottableClick(QCPPlottable *plottable, int dataIndex, QMouseEvent
  *event)

  This signal is emitted when a plottable is clicked.

  \a event is the mouse event that caused the click and \a plottable is the plottable that received
  the click. The parameter \a dataIndex indicates the data point that was closest to the click
  position.

  \see plottableDoubleClick
*/

/*! \fn void QCustomPlot::plottableDoubleClick(QCPPlottable *plottable, int dataIndex,
  QMouseEvent *event)

  This signal is emitted when a plottable is double clicked.

  \a event is the mouse event that caused the click and \a plottable is the plottable that received
  the click. The parameter \a dataIndex indicates the data point that was closest to the click
  position.

  \see plottableClick
*/

/*! \fn void QCustomPlot::itemClick(QCPItem *item, QMouseEvent *event)

  This signal is emitted when an item is clicked.

  \a event is the mouse event that caused the click and \a item is the item that received the
  click.

  \see itemDoubleClick
*/

/*! \fn void QCustomPlot::itemDoubleClick(QCPItem *item, QMouseEvent *event)

  This signal is emitted when an item is double clicked.

  \a event is the mouse event that caused the click and \a item is the item that received the
  click.

  \see itemClick
*/

/*! \fn void QCustomPlot::axisClick(QCPAxis *axis, QCPAxis::SelectablePart part, QMouseEvent *event)

  This signal is emitted when an axis is clicked.

  \a event is the mouse event that caused the click, \a axis is the axis that received the click and
  \a part indicates the part of the axis that was clicked.

  \see axisDoubleClick
*/

/*! \fn void QCustomPlot::axisDoubleClick(QCPAxis *axis, QCPAxis::SelectablePart part, QMouseEvent
  *event)

  This signal is emitted when an axis is double clicked.

  \a event is the mouse event that caused the click, \a axis is the axis that received the click and
  \a part indicates the part of the axis that was clicked.

  \see axisClick
*/

/*! \fn void QCustomPlot::legendClick(QCPLegend *legend, QCPLegendItem *item, QMouseEvent
  *event)

  This signal is emitted when a legend (item) is clicked.

  \a event is the mouse event that caused the click, \a legend is the legend that received the
  click and \a item is the legend item that received the click. If only the legend and no item is
  clicked, \a item is \c nullptr. This happens for a click inside the legend padding or the space
  between two items.

  \see legendDoubleClick
*/

/*! \fn void QCustomPlot::legendDoubleClick(QCPLegend *legend,  QCPLegendItem *item,
  QMouseEvent *event)

  This signal is emitted when a legend (item) is double clicked.

  \a event is the mouse event that caused the click, \a legend is the legend that received the
  click and \a item is the legend item that received the click. If only the legend and no item is
  clicked, \a item is \c nullptr. This happens for a click inside the legend padding or the space
  between two items.

  \see legendClick
*/

/*! \fn void QCustomPlot::selectionChangedByUser()

  This signal is emitted after the user has changed the selection in the QCustomPlot, e.g. by
  clicking. It is not emitted when the selection state of an object has changed programmatically by
  a direct call to <tt>setSelected()</tt>/<tt>setSelection()</tt> on an object or by calling \ref
  deselectAll.

  In addition to this signal, selectable objects also provide individual signals, for example \ref
  QCPAxis::selectionChanged or \ref QCPPlottable::selectionChanged. Note that those signals
  are emitted even if the selection state is changed programmatically.

  See the documentation of \ref setInteractions for details about the selection mechanism.

  \see selectedPlottables, selectedGraphs, selectedItems, selectedAxes, selectedLegends
*/

/*! \fn void QCustomPlot::beforeReplot()

  This signal is emitted immediately before a replot takes place (caused by a call to the slot \ref
  replot). A slot may delete the plot; a \ref replot called from it does nothing.

  It is safe to mutually connect the replot slot with this signal on two QCustomPlots to make them
  replot synchronously, it won't cause an infinite recursion.

  \see replot, afterReplot, afterLayout
*/

/*! \fn void QCustomPlot::afterLayout()

  This signal is emitted immediately after the layout step has been completed, which occurs right
  before drawing the plot. This is typically during a call to \ref replot, and in such cases this
  signal is emitted in between the signals \ref beforeReplot and \ref afterReplot. Unlike those
  signals however, this signal is also emitted during off-screen painting, such as when calling
  \ref toPixmap or \ref savePdf.

  The layout step queries all layouts and layout elements in the plot for their proposed size and
  arranges the objects accordingly as preparation for the subsequent drawing step. Through this
  signal, you have the opportunity to update certain things in your plot that depend crucially on
  the exact dimensions/positioning of layout elements such as axes and axis rects.

  A slot may delete the plot; a \ref replot called from it does nothing.

  \warning However, changing any parameters of this QCustomPlot instance which would normally
  affect the layouting (e.g. axis range order of magnitudes, tick label sizes, etc.) will not issue
  a second run of the layout step. It will propagate directly to the draw step and may cause
  graphical inconsistencies such as overlapping objects, if sizes or positions have changed.

  \see updateLayout, beforeReplot, afterReplot
*/

/*! \fn void QCustomPlot::afterReplot()

  This signal is emitted after a replot has taken place (caused by a call to the slot \ref
  replot).

  It is delivered when the outermost NeoQCP call returns, after the plot is drawn, so a slot may
  delete the plot; what a slot changes shows in the next replot. A \ref replot called from its slot
  does nothing.

  It is safe to mutually connect the replot slot with this signal on two QCustomPlots to make them
  replot synchronously, it won't cause an infinite recursion.

  \see replot, beforeReplot, afterLayout
*/

/*! \fn void QCustomPlot::viewportChanged(const QRect& viewport)

  This signal is emitted when \ref viewport changes, after the plot delivers its deferred
  signals.

  An export (\ref toPixmap, \ref savePdf, \ref toPainter) lays the plot out at the export size and
  back: a listener gets the export value, then the screen value, both after the export is done.
*/

/*! \fn void QCustomPlot::backgroundChanged(const QPixmap& background)

  This signal is emitted when \ref background changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::backgroundScaledChanged(bool backgroundScaled)

  This signal is emitted when \ref backgroundScaled changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::backgroundScaledModeChanged(Qt::AspectRatioMode backgroundScaledMode)

  This signal is emitted when \ref backgroundScaledMode changes, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCustomPlot::autoAddPlottableToLegendChanged(bool autoAddPlottableToLegend)

  This signal is emitted when \ref autoAddPlottableToLegend changes, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCustomPlot::selectionToleranceChanged(int selectionTolerance)

  This signal is emitted when \ref selectionTolerance changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::noAntialiasingOnDragChanged(bool noAntialiasingOnDrag)

  This signal is emitted when \ref noAntialiasingOnDrag changes, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCustomPlot::multiSelectModifierChanged(Qt::KeyboardModifier multiSelectModifier)

  This signal is emitted when \ref multiSelectModifier changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::themeChanged()

  This signal is emitted when the theme the \c theme* properties read changes: \ref setTheme
  installs another one, or the theme changes a value (QCPTheme::changed, also through the
  forwarders such as \ref setThemeBackground). It carries no value: a slot reads the property it
  cares about. Delivered after the plot's deferred signals.

  It is one signal for the whole theme (E-5b): it also fires for a theme value no \c theme*
  property reads (the tooltip, crosshair and busy fields), and on \ref setTheme to a theme with the
  same colours.
*/

/* end of documentation of signals */
/* start of documentation of public members */

/*! \var QCPAxis *QCustomPlot::xAxis

  A pointer to the primary x Axis (bottom) of the main axis rect of the plot.

  QCustomPlot offers convenient pointers to the axes (\ref xAxis, \ref yAxis, \ref xAxis2, \ref
  yAxis2) and the \ref legend. They make it very easy working with plots that only have a single
  axis rect and at most one axis at each axis rect side. If you use \link thelayoutsystem the
  layout system\endlink to add multiple axis rects or multiple axes to one side, use the \ref
  QCPAxisRect::axis interface to access the new axes. If one of the four default axes or the
  default legend is removed due to manipulation of the layout system (e.g. by removing the main
  axis rect), the corresponding pointers become \c nullptr.

  If an axis convenience pointer is currently \c nullptr and a new axis rect or a corresponding
  axis is added in the place of the main axis rect, QCustomPlot resets the convenience pointers to
  the according new axes. Similarly the \ref legend convenience pointer will be reset if a legend
  is added after the main legend was removed before.
*/

/*! \var QCPAxis *QCustomPlot::yAxis

  A pointer to the primary y Axis (left) of the main axis rect of the plot.

  QCustomPlot offers convenient pointers to the axes (\ref xAxis, \ref yAxis, \ref xAxis2, \ref
  yAxis2) and the \ref legend. They make it very easy working with plots that only have a single
  axis rect and at most one axis at each axis rect side. If you use \link thelayoutsystem the
  layout system\endlink to add multiple axis rects or multiple axes to one side, use the \ref
  QCPAxisRect::axis interface to access the new axes. If one of the four default axes or the
  default legend is removed due to manipulation of the layout system (e.g. by removing the main
  axis rect), the corresponding pointers become \c nullptr.

  If an axis convenience pointer is currently \c nullptr and a new axis rect or a corresponding
  axis is added in the place of the main axis rect, QCustomPlot resets the convenience pointers to
  the according new axes. Similarly the \ref legend convenience pointer will be reset if a legend
  is added after the main legend was removed before.
*/

/*! \var QCPAxis *QCustomPlot::xAxis2

  A pointer to the secondary x Axis (top) of the main axis rect of the plot. Secondary axes are
  invisible by default. Use QCPAxis::setVisible to change this (or use \ref
  QCPAxisRect::setFrame).

  QCustomPlot offers convenient pointers to the axes (\ref xAxis, \ref yAxis, \ref xAxis2, \ref
  yAxis2) and the \ref legend. They make it very easy working with plots that only have a single
  axis rect and at most one axis at each axis rect side. If you use \link thelayoutsystem the
  layout system\endlink to add multiple axis rects or multiple axes to one side, use the \ref
  QCPAxisRect::axis interface to access the new axes. If one of the four default axes or the
  default legend is removed due to manipulation of the layout system (e.g. by removing the main
  axis rect), the corresponding pointers become \c nullptr.

  If an axis convenience pointer is currently \c nullptr and a new axis rect or a corresponding
  axis is added in the place of the main axis rect, QCustomPlot resets the convenience pointers to
  the according new axes. Similarly the \ref legend convenience pointer will be reset if a legend
  is added after the main legend was removed before.
*/

/*! \var QCPAxis *QCustomPlot::yAxis2

  A pointer to the secondary y Axis (right) of the main axis rect of the plot. Secondary axes are
  invisible by default. Use QCPAxis::setVisible to change this (or use \ref
  QCPAxisRect::setFrame).

  QCustomPlot offers convenient pointers to the axes (\ref xAxis, \ref yAxis, \ref xAxis2, \ref
  yAxis2) and the \ref legend. They make it very easy working with plots that only have a single
  axis rect and at most one axis at each axis rect side. If you use \link thelayoutsystem the
  layout system\endlink to add multiple axis rects or multiple axes to one side, use the \ref
  QCPAxisRect::axis interface to access the new axes. If one of the four default axes or the
  default legend is removed due to manipulation of the layout system (e.g. by removing the main
  axis rect), the corresponding pointers become \c nullptr.

  If an axis convenience pointer is currently \c nullptr and a new axis rect or a corresponding
  axis is added in the place of the main axis rect, QCustomPlot resets the convenience pointers to
  the according new axes. Similarly the \ref legend convenience pointer will be reset if a legend
  is added after the main legend was removed before.
*/

/*! \var QCPLegend *QCustomPlot::legend

  A pointer to the default legend of the main axis rect. The legend is invisible by default. Use
  QCPLegend::setVisible to change this.

  QCustomPlot offers convenient pointers to the axes (\ref xAxis, \ref yAxis, \ref xAxis2, \ref
  yAxis2) and the \ref legend. They make it very easy working with plots that only have a single
  axis rect and at most one axis at each axis rect side. If you use \link thelayoutsystem the
  layout system\endlink to add multiple legends to the plot, use the layout system interface to
  access the new legend. For example, legends can be placed inside an axis rect's \ref
  QCPAxisRect::insetLayout "inset layout", and must then also be accessed via the inset layout. If
  the default legend is removed due to manipulation of the layout system (e.g. by removing the main
  axis rect), the corresponding pointer becomes \c nullptr.

  If an axis convenience pointer is currently \c nullptr and a new axis rect or a corresponding
  axis is added in the place of the main axis rect, QCustomPlot resets the convenience pointers to
  the according new axes. Similarly the \ref legend convenience pointer will be reset if a legend
  is added after the main legend was removed before.
*/

/* end of documentation of public members */

/*! \fn void QCustomPlot::creationModeEnabledChanged(bool creationModeEnabled)

  This signal is emitted when \ref creationModeEnabled changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::creationModifierChanged(Qt::KeyboardModifier creationModifier)

  This signal is emitted when \ref creationModifier changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::bufferDevicePixelRatioChanged(double bufferDevicePixelRatio)

  This signal is emitted when \ref bufferDevicePixelRatio changes, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCustomPlot::antialiasedElementsChanged(QCP::AntialiasedElements antialiasedElements)

  This signal is emitted when \ref antialiasedElements changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::notAntialiasedElementsChanged(QCP::AntialiasedElements
  notAntialiasedElements)

  This signal is emitted when \ref notAntialiasedElements changes, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCustomPlot::interactionsChanged(QCP::Interactions interactions)

  This signal is emitted when \ref interactions changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::plottingHintsChanged(QCP::PlottingHints plottingHints)

  This signal is emitted when \ref plottingHints changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::selectionRectModeChanged(QCP::SelectionRectMode selectionRectMode)

  This signal is emitted when \ref selectionRectMode changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::selectionRectChanged(QCPSelectionRect* selectionRect)

  This signal is emitted when \ref selectionRect changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::skipReplotsWhenHiddenChanged(bool skipReplotsWhenHidden)

  This signal is emitted when \ref skipReplotsWhenHidden changes, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCustomPlot::itemIndexingChanged(bool itemIndexing)

  This signal is emitted when \ref itemIndexing changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::dataSwapDebounceMsChanged(int dataSwapDebounceMs)

  This signal is emitted when \ref dataSwapDebounceMs changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::dataSwapMaxWaitMsChanged(int dataSwapMaxWaitMs)

  This signal is emitted when \ref dataSwapMaxWaitMs changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCustomPlot::currentLayerChanged(QCPLayer* currentLayer)

  This signal is emitted when \ref currentLayer changes, after the plot delivers its deferred
  signals.
*/

/*! \internal

  A complete axis rect, built the way the constructor builds the default one: the constructor and
  setAxisRectGrid both come through here, so a grid's rects differ from the default one only by the
  legend it adds (C9).
*/
QCPAxisRect* QCustomPlot::createAxisRect()
{
    auto* rect = new QCPAxisRect(this, true);
    // The user may have removed a standard layer: the parts then land on the current layer.
    rect->setLayer(QCPLayerable::standardLayer(this, QLatin1String("background")));
    for (QCPAxis::AxisType type :
         { QCPAxis::atBottom, QCPAxis::atLeft, QCPAxis::atTop, QCPAxis::atRight })
    {
        QCPAxis* axis = rect->axis(type).get();
        axis->setLayer(QCPLayerable::standardLayer(this, QLatin1String("axes")));
        axis->grid()->setLayer(QCPLayerable::standardLayer(this, QLatin1String("grid")));
        if (mTheme)
            applyThemeToAxis(axis);
    }
    rect->insetLayout()->setMargins(QMargins(12, 12, 12, 12));
    return rect;
}

/*!
  Constructs a QCustomPlot and sets reasonable default values.
*/
QCustomPlot::QCustomPlot(QWidget* parent)
        : QRhiWidget(parent)
        , mBufferDevicePixelRatio(1.0)
        , // will be adapted to true value below
        mPlotLayout(nullptr)
        , mAutoAddPlottableToLegend(true)
        , mAntialiasedElements(QCP::aeLegendItems | QCP::aePlottables | QCP::aeItems | QCP::aeAxes
                               | QCP::aeSubGrid | QCP::aeLegend)
        , mNotAntialiasedElements(QCP::aeNone)
        , mInteractions(QCP::iRangeDrag | QCP::iRangeZoom)
        , mSelectionTolerance(8)
        , mNoAntialiasingOnDrag(true)
        , mBackgroundBrush(Qt::white, Qt::SolidPattern)
        , mBackgroundScaled(true)
        , mBackgroundScaledMode(Qt::KeepAspectRatioByExpanding)
        , mCurrentLayer(nullptr)
        , mPlottingHints(QCP::phImmediateRefresh)
        , mMultiSelectModifier(Qt::ControlModifier)
        , mSelectionRectMode(QCP::srmNone)
        , mSelectionRect(nullptr)
        , mOwnedTheme(nullptr)
        , mThemeDirty(false)
        , mMouseHasMoved(false)
        , mMouseEventLayerable(nullptr)
        , mMouseSignalLayerable(nullptr)
        , mReplotting(false)
        , mReplotQueued(false)
        , mReplotTime(0)
        , mReplotTimeAverage(0)
{
    setAttribute(Qt::WA_NoMousePropagation);
    // Allow forcing a specific RHI backend via environment variable.
    // NEOQCP_RHI_BACKEND=opengl|metal|vulkan|d3d11|d3d12
    if (const QByteArray backend = qgetenv("NEOQCP_RHI_BACKEND").toLower(); !backend.isEmpty()) {
        if (backend == "opengl")       setApi(Api::OpenGL);
        else if (backend == "vulkan")  setApi(Api::Vulkan);
        else if (backend == "metal")   setApi(Api::Metal);
        else if (backend == "d3d11")   setApi(Api::Direct3D11);
        else if (backend == "d3d12")   setApi(Api::Direct3D12);
    }
    // HiDPI displays (DPR >= 2) already provide sub-pixel smoothness, so MSAA=1 saves
    // bandwidth. Non-HiDPI gets 4x MSAA for proper antialiasing of GPU-rendered lines.
    // Users can override via setSampleCount() after construction.
    setSampleCount(devicePixelRatioF() >= 2.0 ? 1 : 4);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    QLocale currentLocale = locale();
    currentLocale.setNumberOptions(QLocale::OmitGroupSeparator);
    setLocale(currentLocale);
    setBufferDevicePixelRatio(QWidget::devicePixelRatioF());

    // create initial layers:
    mLayers.append(new QCPLayer(this, QLatin1String("background")));
    mLayers.append(new QCPLayer(this, QLatin1String("grid")));
    mLayers.append(new QCPLayer(this, QLatin1String("main")));
    mLayers.append(new QCPLayer(this, QLatin1String("annotations")));
    mLayers.append(new QCPLayer(this, QLatin1String("axes")));
    mLayers.append(new QCPLayer(this, QLatin1String("legend")));
    mLayers.append(new QCPLayer(this, QLatin1String("overlay")));
    updateLayerIndices();
    setCurrentLayer(QLatin1String("main"));
    layer(QLatin1String("overlay"))->setMode(QCPLayer::lmBuffered);
    layer(QLatin1String("main"))->setMode(QCPLayer::lmBuffered);
    layer(QLatin1String("annotations"))->setMode(QCPLayer::lmBuffered);

    // create initial layout, axis rect and legend:
    createPlotLayout();
    QCPAxisRect* defaultAxisRect = createAxisRect();
    mPlotLayout->addElement(0, 0, std::unique_ptr<QCPAxisRect>(defaultAxisRect));
    xAxis = defaultAxisRect->axis(QCPAxis::atBottom);
    yAxis = defaultAxisRect->axis(QCPAxis::atLeft);
    xAxis2 = defaultAxisRect->axis(QCPAxis::atTop);
    yAxis2 = defaultAxisRect->axis(QCPAxis::atRight);
    legend = new QCPLegend;
    legend->setVisible(false);
    defaultAxisRect->insetLayout()->addElement(std::unique_ptr<QCPLegend>(legend),
    Qt::AlignRight | Qt::AlignTop);
    legend->setLayer(QLatin1String("legend"));

    // create selection rect instance:
    mSelectionRect = new QCPSelectionRect(this);
    mSelectionRect->setLayer(QLatin1String("overlay"));

    adoptWidgetViewport(); // needs to be called after mPlotLayout has been created

    mTheme = ownedTheme();
    connectThemeSignal();

#ifdef Q_OS_WASM
    mPipelineScheduler = new QCPPipelineScheduler(QCPPipelineScheduler::browserPool(), 0, this);
#else
    mPipelineScheduler = new QCPPipelineScheduler(0, this);
#endif

    mDataSwapTimer.setSingleShot(true);
    connect(&mDataSwapTimer, &QTimer::timeout, this, &QCustomPlot::commitPendingData);

    // No replot here — initialize() + resizeEvent() will handle the first replot once
    // the RHI backend is ready, avoiding throwaway pixmap buffer creation.
}

void QCustomPlot::rememberRetired(QObject* object)
{
    // The list holds only what is still pending: a null QPointer names an object Qt already freed.
    // simplify: O(pending) per removal; the list stays short because it is trimmed here.
    mRetiredObjects.removeIf([](const QPointer<QObject>& retired) { return retired.isNull(); });
    mRetiredObjects.append(object);
}

void QCustomPlot::drainRetired()
{
    while (!mRetiredObjects.isEmpty())
    {
        const QPointer<QObject> retired = mRetiredObjects.takeFirst();
        // An object whose deferred delete is already running (a slot run by its destructor freed the
        // plot) is freed by that delete: freeing it here would destroy it a second time.
        const auto* const teardown = dynamic_cast<const QCPTeardown*>(retired.data());
        if (qcp::detail::destructorStarted(teardown))
            continue;
        delete retired.data();
    }
}

QCustomPlot::~QCustomPlot()
{
    mBeingDestroyed = true;
    // A retired object whose deferred delete never ran would outlive the plot that owned it. Free
    // it first, while mBeingDestroyed is set so its destructor sees a quiet plot.
    drainRetired();
    watchAncestors(); // stops filtering the ancestors, which outlive this plot
    if (insideWidgetEvent())
        qcp::reportMisuse(Q_FUNC_INFO, "QCustomPlot deleted inside its own resize, show or "
                                       "paint event (a replot signal's slot?): use deleteLater()");
    // A pass holds its own frames on the stack (a layer's draw, a layout element's virtual, a
    // selectTest): deleting the plot inside one frees what they return into, so it is out of
    // contract and said here, once, instead of showing up as a crash somewhere else. The parts it
    // frees stay quiet (their own report skips a plot being destroyed), which is why this is the
    // one place that speaks.
    if (mPassDepth > 0)
        qcp::reportMisuse(Q_FUNC_INFO, "QCustomPlot deleted inside a draw, hit test or layout pass: "
                                       "use deleteLater()");
    // Release paint buffer GPU resources before QRhiWidget tears down the RHI
    qDeleteAll(std::exchange(mPlottableRhiLayers, {}));
    qDeleteAll(std::exchange(mScatterRhiLayers, {}));
    mPaintBuffers.clear();

    // Before the plottables and the legend: a group's destructor touches both. As QObject
    // children the groups would otherwise be destroyed after them.
    while (!mPlottableGroups.isEmpty())
        delete mPlottableGroups.last();
    // While the layout stands: a destroyed() slot of these still sees a whole plot. The snapshot
    // is walked, not the list until empty: a plottable whose destructor deleted this plot is
    // already dying, and deleting it again is not the way to empty the list.
    for (const QPointer<QCPPlottable>& plottable : guarded(mPlottables))
        if (plottable)
            deletePlottable(plottable.data());
    const int itemsWanted = mItems.size();
    QCP_CHECK(deleteAllItems() == itemsWanted, "the plot cannot delete every item it holds");

    // Free what the removals above retired while the layout still stands: a destroyed() slot of a
    // plottable or an item sees the whole plot, as it did when the plot deleted them one by one.
    drainRetired();
    delete mPlotLayout.data();
    deleteLooseElements();
    // The steps above may have retired objects too: none may outlive the plot.
    drainRetired();

    mCurrentLayer = nullptr;
    // Unlisted first: a layer still listed would move its children to its neighbour as it dies.
    qDeleteAll(std::exchange(mLayers, {}));
    // Last: the spans and axes deleted above unregister from the span and grid GPU layers.
    releaseCompositeResources();
}

/*! \internal

  Deletes the layout elements still parented to the plot once the layout is gone: elements made on
  the plot but never placed in a layout (a colour scale, an axis rect, a polar area). As QObject
  children they would die in ~QWidget, after this destructor, and reach a plot that is no longer
  a QCustomPlot (their axes unregister from its GPU layers). Guarded: one may delete another.
*/
void QCustomPlot::deleteLooseElements()
{
    QList<QPointer<QCPLayoutElement>> loose;
    for (QCPLayoutElement* element : findChildren<QCPLayoutElement*>(Qt::FindDirectChildrenOnly))
        loose.append(element);
    for (const QPointer<QCPLayoutElement>& element : loose)
        delete element.data();
}

/*! \internal

  Makes an empty root layout: in the constructor, and when the user deleted the previous one.
*/
void QCustomPlot::createPlotLayout()
{
    mPlotLayout = new QCPLayoutGrid;
    mPlotLayout->initializeParentPlot(this);
    mPlotLayout->setParent(
        this); // important because if parent is QWidget, QCPLayout::sizeConstraintsChanged will
               // call QWidget::updateGeometry
    if (layer(QLatin1String("main")))
        mPlotLayout->setLayer(QLatin1String("main"));
    mPlotLayout->setOuterRect(mViewport);
}

/*!
  Returns the top level layout of this QCustomPlot instance. It is a \ref QCPLayoutGrid, initially
  containing just one cell with the main QCPAxisRect inside.

  Its handle is never dead: if the user deleted the layout, an empty one takes its place. The
  exception is a plot being destroyed (\ref isBeingDestroyed): then nothing is made.
*/
QCPHandle<QCPLayoutGrid> QCustomPlot::plotLayout() const
{
    return QCPHandle<QCPLayoutGrid>(plotLayoutRaw());
}

/*! \internal

  The raw root layout, made again when it is gone. The public getter hands out a handle; the
  library reads this one (K8).
*/
QCPLayoutGrid* QCustomPlot::plotLayoutRaw() const
{
    // A layout the user removed is gone even before its free: it takes nothing any more, so the
    // plot makes a new one.
    if ((!mPlotLayout || qcp::detail::goingAway(mPlotLayout.data())) && !isBeingDestroyed())
        const_cast<QCustomPlot*>(this)->createPlotLayout();
    return mPlotLayout.data();
}

/*! \internal

  The plot's own theme, used when no other is set. Made again if the user deleted it.
*/
QCPTheme* QCustomPlot::ownedTheme()
{
    if (!mOwnedTheme && !isBeingDestroyed())
        mOwnedTheme = new QCPTheme(this);
    return mOwnedTheme;
}

QCPHandle<QCPTheme> QCustomPlot::theme() const
{
    return mTheme;
}

void QCustomPlot::setTheme(const QCPHandle<QCPTheme>& theme)
{
    // The plot's own teardown answers quietly, before the handle is read.
    if (qcp::detail::goingAway(this))
        return;
    const auto read = theme.read(nullptr, "the theme handle is dead");
    if (read.refused())
        return;
    setThemeRaw(read.live());
}

void QCustomPlot::setThemeRaw(QCPTheme* theme)
{
    // A plot whose destructor started answers quietly, like every dying object: a slot one of its
    // children's teardown runs may still call into it.
    if (isBeingDestroyed())
        return;
    QCPTheme* resolved = theme ? theme : ownedTheme();
    if (mTheme == resolved)
        return;
    // Re-theming walks every axis, element and item and calls their emitting setters: their
    // signals and themeChanged wait for the scope, as a slot may delete any of them or the plot.
    const QCPEmissionScope scope;
    if (mTheme)
        disconnect(mTheme, &QCPTheme::changed, this, nullptr);
    mTheme = resolved;
    connectThemeSignal();
    applyTheme();
    qcpEmit(this, this, &QCustomPlot::themeChanged);
}

void QCustomPlot::connectThemeSignal()
{
    connect(mTheme, &QCPTheme::changed, this, [this]() {
        if (!mThemeDirty) {
            mThemeDirty = true;
            QTimer::singleShot(0, this, [this]() {
                if (!mThemeDirty) // settle() already applied it
                    return;
                mThemeDirty = false;
                applyTheme();
            });
        }
        // The theme* properties read the theme: they moved now (E-5b).
        qcpEmit(this, this, &QCustomPlot::themeChanged);
    });
}

void QCustomPlot::applyThemeToAxis(QCPAxis* axis)
{
    const QColor fg = mTheme->foreground();
    const QColor sel = mTheme->selection();
    auto recoloredPen = [](QPen pen, const QColor& c) { pen.setColor(c); return pen; };

    axis->setBasePen(recoloredPen(axis->basePen(), fg));
    axis->setTickPen(recoloredPen(axis->tickPen(), fg));
    axis->setSubTickPen(recoloredPen(axis->subTickPen(), fg));
    axis->setLabelColor(fg);
    axis->setTickLabelColor(fg);

    axis->setSelectedBasePen(recoloredPen(axis->selectedBasePen(), sel));
    axis->setSelectedTickPen(recoloredPen(axis->selectedTickPen(), sel));
    axis->setSelectedSubTickPen(recoloredPen(axis->selectedSubTickPen(), sel));
    axis->setSelectedLabelColor(sel);
    axis->setSelectedTickLabelColor(sel);

    QCPGrid* grid = axis->grid();
    grid->setPen(recoloredPen(grid->pen(), mTheme->grid()));
    grid->setSubGridPen(recoloredPen(grid->subGridPen(), mTheme->subGrid()));
    grid->setZeroLinePen(recoloredPen(grid->zeroLinePen(), mTheme->grid()));
}

void QCustomPlot::applyTheme()
{
    // The walk over the axes, elements and items must outlive every setter's signal (see setTheme).
    const QCPEmissionScope scope;
    if (!mTheme || isBeingDestroyed())
        return;

    ++mViewEpoch;

    auto recoloredPen = [](QPen pen, const QColor& c) { pen.setColor(c); return pen; };

    mBackgroundBrush.setColor(mTheme->background());

    const QColor fg = mTheme->foreground();
    const QColor sel = mTheme->selection();

    for (auto* rect : axisRectsRaw())
    {
        for (auto* axis : rect->axesRaw())
            applyThemeToAxis(axis);
        // The rect's own scale is outside the layout tree: theme its axis here.
        if (rect->mColorScale)
            applyThemeToAxis(rect->mColorScale->axis());
        // An inset is opaque in the plot's background colour (the rect it sits on shows through
        // no other way), until the user names a background of its own.
        if (rect->isInset() && !rect->backgroundSetByUser())
            rect->setThemedBackground(mBackgroundBrush);
    }

    if (legend) {
        legend->setBrush(QBrush(mTheme->legendBackground()));
        legend->setBorderPen(recoloredPen(legend->borderPen(), mTheme->legendBorder()));
        legend->setTextColor(fg);
        legend->setSelectedTextColor(sel);
        legend->setSelectedBorderPen(recoloredPen(legend->selectedBorderPen(), sel));
    }

    std::function<void(QCPLayoutElement*)> walkLayout = [&](QCPLayoutElement* el) {
        if (!el) return;
        if (auto* te = qobject_cast<QCPTextElement*>(el)) {
            te->setTextColor(fg);
            te->setSelectedTextColor(sel);
        }
        if (auto* cs = qobject_cast<QCPColorScale*>(el))
            applyThemeToAxis(cs->axis());
        if (auto* layout = qobject_cast<QCPLayout*>(el))
            for (QCPLayoutElement* child : layout->elementsRaw(false))
                walkLayout(child);
    };
    walkLayout(plotLayoutRaw());

    if (mSelectionRect)
        mSelectionRect->setPen(recoloredPen(mSelectionRect->pen(), sel));

    // A plottable without a colour of its own draws in the new cycle.
    for (QCPPlottable* plottable : mPlottables)
        plottable->applyCycleColors();

    // The setters above marked what they touch; the background brush is drawn outside every layer,
    // so invalidate them all and let the queued repaint do the work.
    // simplify: invalidates every layer even for a theme change that touches nothing, because
    // working out which layer a theme field reaches costs more than one repaint.
    for (QCPLayer* layer : mLayers)
        layer->invalidatePaintBuffer();
    requestRepaint();
}

QColor QCustomPlot::themeBackground() const { return mTheme ? mTheme->background() : QColor(); }
void QCustomPlot::setThemeBackground(const QColor& c) { if (mTheme) mTheme->setBackground(c); }

QColor QCustomPlot::themeForeground() const { return mTheme ? mTheme->foreground() : QColor(); }
void QCustomPlot::setThemeForeground(const QColor& c) { if (mTheme) mTheme->setForeground(c); }

QColor QCustomPlot::themeGrid() const { return mTheme ? mTheme->grid() : QColor(); }
void QCustomPlot::setThemeGrid(const QColor& c) { if (mTheme) mTheme->setGrid(c); }

QColor QCustomPlot::themeSubGrid() const { return mTheme ? mTheme->subGrid() : QColor(); }
void QCustomPlot::setThemeSubGrid(const QColor& c) { if (mTheme) mTheme->setSubGrid(c); }

QColor QCustomPlot::themeSelection() const { return mTheme ? mTheme->selection() : QColor(); }
void QCustomPlot::setThemeSelection(const QColor& c) { if (mTheme) mTheme->setSelection(c); }

QColor QCustomPlot::themeLegendBackground() const { return mTheme ? mTheme->legendBackground() : QColor(); }
void QCustomPlot::setThemeLegendBackground(const QColor& c) { if (mTheme) mTheme->setLegendBackground(c); }

QColor QCustomPlot::themeLegendBorder() const { return mTheme ? mTheme->legendBorder() : QColor(); }
void QCustomPlot::setThemeLegendBorder(const QColor& c) { if (mTheme) mTheme->setLegendBorder(c); }

void QCustomPlot::setMaxPipelineThreads(int count)
{
    mPipelineScheduler->setMaxThreads(count);
}

QCPHandle<QCPPipelineScheduler> QCustomPlot::pipelineScheduler() const
{
    return QCPHandle<QCPPipelineScheduler>(mPipelineScheduler);
}

QCPHandle<QCPOverlay> QCustomPlot::overlay()
{
    if (!mOverlay && !isBeingDestroyed()) {
        // The layer's mode signals: a slot may delete the plot. It runs once the overlay is made
        // and the handle taken, which then reads null.
        const QCPEmissionScope scope;
        QCPLayer* notifLayer = layer(QLatin1String("notification"));
        if (!notifLayer) {
            addLayer(QLatin1String("notification"));
            notifLayer = layer(QLatin1String("notification"));
        }
        notifLayer->setMode(QCPLayer::lmBuffered);
        setupPaintBuffers();

        mOverlay = new QCPOverlay(this);
        mOverlay->setLayer(QCPHandle<QCPLayer>(notifLayer));
        return QCPHandle<QCPOverlay>(mOverlay.data()); // made before the scope delivers
    }
    return QCPHandle<QCPOverlay>(mOverlay.data());
}

QCPGridRhiLayer* QCustomPlot::gridRhiLayer()
{
    if (!mGridRhiLayer && mRhi && !isBeingDestroyed())
        mGridRhiLayer = new QCPGridRhiLayer(mRhi);
    return mGridRhiLayer;
}

QCPGridRhiLayer* QCustomPlot::gridRhiLayerIfExists() const
{
    return mGridRhiLayer;
}

// The grid layer registers the axes of axisRectsRaw() only (see the frame setup): an axis
// elsewhere, such as a colour scale's, keeps its ticks and grid on the painter path.
bool QCustomPlot::gridLayerDraws(const QCPAxis* axis)
{
    if (!gridRhiLayer() || axis->doLinkSource())
        return false;
    // Every replot and layer replot starts a frame epoch, so the list follows the layout tree.
    if (mGridLayerRectsEpoch != mFrameEpoch)
    {
        // A rect with its own layers (an inset) paints its grid itself, on its background layer:
        // the grid layer draws far below the inset's opaque background, where the grid never shows.
        mGridLayerRects.clear();
        for (QCPAxisRect* rect : axisRectsRaw())
            if (!rect->isInset())
                mGridLayerRects.append(rect);
        mGridLayerRectsEpoch = mFrameEpoch;
    }
    return mGridLayerRects.contains(axis->axisRectRaw());
}

void QCustomPlot::setSkipReplotsWhenHidden(bool skip)
{
    if (skip == mSkipReplotsWhenHidden)
        return;
    mSkipReplotsWhenHidden = skip;
    qcpEmit(this, this, &QCustomPlot::skipReplotsWhenHiddenChanged, mSkipReplotsWhenHidden);
}

bool QCustomPlot::skipReplotsWhenHidden() const
{
    return mSkipReplotsWhenHidden;
}

void QCustomPlot::setItemIndexing(bool on)
{
    if (mItemIndexing == on)
        return;
    mItemIndexing = on;
    for (QCPLayer* layer : std::as_const(mLayers))
        layer->invalidateItemIndex();
    requestRepaint();
    qcpEmit(this, this, &QCustomPlot::itemIndexingChanged, itemIndexing());
}

/*!
  Sets which elements are forcibly drawn antialiased as an \a or combination of
  QCP::AntialiasedElement.

  This overrides the antialiasing settings for whole element groups, normally controlled with the
  \a setAntialiasing function on the individual elements. If an element is neither specified in
  \ref setAntialiasedElements nor in \ref setNotAntialiasedElements, the antialiasing setting on
  each individual element instance is used.

  For example, if \a antialiasedElements contains \ref QCP::aePlottables, all plottables will be
  drawn antialiased, no matter what the specific QCPPlottable::setAntialiased value was set
  to.

  if an element in \a antialiasedElements is already set in \ref setNotAntialiasedElements, it is
  removed from there.

  \see setNotAntialiasedElements
*/
void QCustomPlot::setAntialiasedElements(const QCP::AntialiasedElements& antialiasedElements)
{
    const AntialiasingState before { mAntialiasedElements, mNotAntialiasedElements };
    mAntialiasedElements = antialiasedElements;

    // make sure elements aren't in mNotAntialiasedElements and mAntialiasedElements simultaneously:
    if ((mNotAntialiasedElements & mAntialiasedElements) != 0)
        mNotAntialiasedElements &= ~mAntialiasedElements;
    notifyAntialiasing(before);
}

/*!
  Sets whether the specified \a antialiasedElement is forcibly drawn antialiased.

  See \ref setAntialiasedElements for details.

  \see setNotAntialiasedElement
*/
void QCustomPlot::setAntialiasedElement(QCP::AntialiasedElement antialiasedElement, bool enabled)
{
    const AntialiasingState before { mAntialiasedElements, mNotAntialiasedElements };
    if (!enabled && mAntialiasedElements.testFlag(antialiasedElement))
        mAntialiasedElements &= ~antialiasedElement;
    else if (enabled && !mAntialiasedElements.testFlag(antialiasedElement))
        mAntialiasedElements |= antialiasedElement;

    // make sure elements aren't in mNotAntialiasedElements and mAntialiasedElements simultaneously:
    if ((mNotAntialiasedElements & mAntialiasedElements) != 0)
        mNotAntialiasedElements &= ~mAntialiasedElements;
    notifyAntialiasing(before);
}

/*!
  Sets which elements are forcibly drawn not antialiased as an \a or combination of
  QCP::AntialiasedElement.

  This overrides the antialiasing settings for whole element groups, normally controlled with the
  \a setAntialiasing function on the individual elements. If an element is neither specified in
  \ref setAntialiasedElements nor in \ref setNotAntialiasedElements, the antialiasing setting on
  each individual element instance is used.

  For example, if \a notAntialiasedElements contains \ref QCP::aePlottables, no plottables will be
  drawn antialiased, no matter what the specific QCPPlottable::setAntialiased value was set
  to.

  if an element in \a notAntialiasedElements is already set in \ref setAntialiasedElements, it is
  removed from there.

  \see setAntialiasedElements
*/
void QCustomPlot::setNotAntialiasedElements(const QCP::AntialiasedElements& notAntialiasedElements)
{
    const AntialiasingState before { mAntialiasedElements, mNotAntialiasedElements };
    mNotAntialiasedElements = notAntialiasedElements;

    // make sure elements aren't in mNotAntialiasedElements and mAntialiasedElements simultaneously:
    if ((mNotAntialiasedElements & mAntialiasedElements) != 0)
        mAntialiasedElements &= ~mNotAntialiasedElements;
    notifyAntialiasing(before);
}

/*!
  Sets whether the specified \a notAntialiasedElement is forcibly drawn not antialiased.

  See \ref setNotAntialiasedElements for details.

  \see setAntialiasedElement
*/
void QCustomPlot::setNotAntialiasedElement(QCP::AntialiasedElement notAntialiasedElement,
                                           bool enabled)
{
    const AntialiasingState before { mAntialiasedElements, mNotAntialiasedElements };
    if (!enabled && mNotAntialiasedElements.testFlag(notAntialiasedElement))
        mNotAntialiasedElements &= ~notAntialiasedElement;
    else if (enabled && !mNotAntialiasedElements.testFlag(notAntialiasedElement))
        mNotAntialiasedElements |= notAntialiasedElement;

    // make sure elements aren't in mNotAntialiasedElements and mAntialiasedElements simultaneously:
    if ((mNotAntialiasedElements & mAntialiasedElements) != 0)
        mAntialiasedElements &= ~mNotAntialiasedElements;
    notifyAntialiasing(before);
}

/*! \internal

  Signals each of the two antialiasing sets that moved since \a before. Both can move in one call;
  the scope holds the first signal back while the second is queued, as its slot may delete the plot.
*/
void QCustomPlot::notifyAntialiasing(const AntialiasingState& before)
{
    const bool aaMoved = mAntialiasedElements != before.antialiased;
    const bool notAaMoved = mNotAntialiasedElements != before.notAntialiased;
    if (!aaMoved && !notAaMoved)
        return;
    const QCPEmissionScope scope;
    if (aaMoved)
        qcpEmit(this, this, &QCustomPlot::antialiasedElementsChanged, mAntialiasedElements);
    if (notAaMoved)
        qcpEmit(this, this, &QCustomPlot::notAntialiasedElementsChanged, mNotAntialiasedElements);
}

/*!
  If set to true, adding a plottable (e.g. a graph) to the QCustomPlot automatically also adds the
  plottable to the legend (QCustomPlot::legend).

  \see addGraph, QCPLegend::addItem
*/
void QCustomPlot::setAutoAddPlottableToLegend(bool on)
{
    if (mAutoAddPlottableToLegend == on)
        return;
    mAutoAddPlottableToLegend = on;
    qcpEmit(this, this, &QCustomPlot::autoAddPlottableToLegendChanged, autoAddPlottableToLegend());
}

/*!
  Sets the possible interactions of this QCustomPlot as an or-combination of \ref QCP::Interaction
  enums.

  A new plot already pans when the user drags with the left button and zooms when the wheel turns:
  \ref QCP::iRangeDrag and \ref QCP::iRangeZoom are on by default. To stop the mouse from moving
  the axes, pass \ref QCP::iNone.

  There are the following types of interactions:

  <b>Axis range manipulation</b> is controlled via \ref QCP::iRangeDrag and \ref QCP::iRangeZoom.
  When the respective interaction is enabled, the user may drag axes ranges and zoom with the mouse
  wheel. For details how to control which axes the user may drag/zoom and in what orientations, see
  \ref QCPAxisRect::setRangeDrag, \ref QCPAxisRect::setRangeZoom, \ref
  QCPAxisRect::setRangeDragAxes,
  \ref QCPAxisRect::setRangeZoomAxes.

  <b>Plottable data selection</b> is controlled by \ref QCP::iSelectPlottables. If \ref
  QCP::iSelectPlottables is set, the user may select plottables (graphs, curves, bars,...) and
  their data by clicking on them or in their vicinity (\ref setSelectionTolerance). Whether the
  user can actually select a plottable and its data can further be restricted with the \ref
  QCPPlottable::setSelectable method on the specific plottable. For details, see the
  special page about the \ref dataselection "data selection mechanism". To retrieve a list of all
  currently selected plottables, call \ref selectedPlottables. If you're only interested in
  QCPGraphs, you may use the convenience function \ref selectedGraphs.

  <b>Item selection</b> is controlled by \ref QCP::iSelectItems. If \ref QCP::iSelectItems is set,
  the user may select items (QCPItemLine, QCPItemText,...) by clicking on them or in their vicinity.
  To find out whether a specific item is selected, call QCPItem::selected(). To retrieve a
  list of all currently selected items, call \ref selectedItems.

  <b>Axis selection</b> is controlled with \ref QCP::iSelectAxes. If \ref QCP::iSelectAxes is set,
  the user may select parts of the axes by clicking on them. What parts exactly (e.g. Axis base
  line, tick labels, axis label) are selectable can be controlled via \ref
  QCPAxis::setSelectableParts for each axis. To retrieve a list of all axes that currently contain
  selected parts, call \ref selectedAxes. Which parts of an axis are selected, can be retrieved with
  QCPAxis::selectedParts().

  <b>Legend selection</b> is controlled with \ref QCP::iSelectLegend. If this is set, the user may
  select the legend itself or individual items by clicking on them. What parts exactly are
  selectable can be controlled via \ref QCPLegend::setSelectableParts. To find out whether the
  legend or any of its child items are selected, check the value of QCPLegend::selectedParts. To
  find out which child items are selected, call \ref QCPLegend::selectedItems.

  <b>All other selectable elements</b> The selection of all other selectable objects (e.g.
  QCPTextElement, or your own layerable subclasses) is controlled with \ref QCP::iSelectOther. If
  set, the user may select those objects by clicking on them. To find out which are currently
  selected, you need to check their selected state explicitly.

  If the selection state has changed by user interaction, the \ref selectionChangedByUser signal is
  emitted. Each selectable object additionally emits an individual selectionChanged signal whenever
  their selection state has changed, i.e. not only by user interaction.

  To allow multiple objects to be selected by holding the selection modifier (\ref
  setMultiSelectModifier), set the flag \ref QCP::iMultiSelect.

  \note In addition to the selection mechanism presented here, QCustomPlot always emits
  corresponding signals, when an object is clicked or double clicked. see \ref plottableClick and
  \ref plottableDoubleClick for example.

  \see setInteraction, setSelectionTolerance
*/
void QCustomPlot::setInteractions(const QCP::Interactions& interactions)
{
    if (interactions == mInteractions)
        return;
    mInteractions = interactions;
    updateGestureInput();
    qcpEmit(this, this, &QCustomPlot::interactionsChanged, mInteractions);
}

/*!
  Sets the single \a interaction of this QCustomPlot to \a enabled.

  For details about the interaction system, see \ref setInteractions.

  \see setInteractions
*/
void QCustomPlot::setInteraction(const QCP::Interaction& interaction, bool enabled)
{
    setInteractions(enabled ? mInteractions | interaction : mInteractions & ~interaction);
}

/*! \internal

  Touch input is only taken with \ref QCP::iGestures (see touchEvent).
*/
void QCustomPlot::updateGestureInput()
{
    setAttribute(Qt::WA_AcceptTouchEvents, mInteractions.testFlag(QCP::iGestures));
}

/*!
  Sets the tolerance that is used to decide whether a click selects an object (e.g. a plottable) or
  not.

  If the user clicks in the vicinity of the line of e.g. a QCPGraph, it's only regarded as a
  potential selection when the minimum distance between the click position and the graph line is
  smaller than \a pixels. Objects that are defined by an area (e.g. QCPBars) only react to clicks
  directly inside the area and ignore this selection tolerance. In other words, it only has meaning
  for parts of objects that are too thin to exactly hit with a click and thus need such a
  tolerance.

  \see setInteractions, QCPLayerable::selectTest
*/
void QCustomPlot::setSelectionTolerance(int pixels)
{
    if (mSelectionTolerance == pixels)
        return;
    mSelectionTolerance = pixels;
    qcpEmit(this, this, &QCustomPlot::selectionToleranceChanged, selectionTolerance());
}

/*!
  Sets whether antialiasing is disabled for this QCustomPlot while the user is dragging axes
  ranges. If many objects, especially plottables, are drawn antialiased, this greatly improves
  performance during dragging. Thus it creates a more responsive user experience. As soon as the
  user stops dragging, the last replot is done with normal antialiasing, to restore high image
  quality.

  \see setAntialiasedElements, setNotAntialiasedElements
*/
void QCustomPlot::setNoAntialiasingOnDrag(bool enabled)
{
    if (mNoAntialiasingOnDrag == enabled)
        return;
    mNoAntialiasingOnDrag = enabled;
    qcpEmit(this, this, &QCustomPlot::noAntialiasingOnDragChanged, noAntialiasingOnDrag());
}

/*!
  Sets the plotting hints for this QCustomPlot instance as an \a or combination of
  QCP::PlottingHint.

  \see setPlottingHint
*/
void QCustomPlot::setPlottingHints(const QCP::PlottingHints& hints)
{
    if (hints == mPlottingHints)
        return;
    mPlottingHints = hints;
    qcpEmit(this, this, &QCustomPlot::plottingHintsChanged, mPlottingHints);
}

/*!
  Sets the specified plotting \a hint to \a enabled.

  \see setPlottingHints
*/
void QCustomPlot::setPlottingHint(QCP::PlottingHint hint, bool enabled)
{
    QCP::PlottingHints newHints = mPlottingHints;
    if (!enabled)
        newHints &= ~hint;
    else
        newHints |= hint;

    if (newHints != mPlottingHints)
        setPlottingHints(newHints);
}

/*!
  Sets the keyboard modifier that will be recognized as multi-select-modifier.

  If \ref QCP::iMultiSelect is specified in \ref setInteractions, the user may select multiple
  objects (or data points) by clicking on them one after the other while holding down \a modifier.

  By default the multi-select-modifier is set to Qt::ControlModifier.

  \see setInteractions
*/
void QCustomPlot::setMultiSelectModifier(Qt::KeyboardModifier modifier)
{
    if (mMultiSelectModifier == modifier)
        return;
    mMultiSelectModifier = modifier;
    qcpEmit(this, this, &QCustomPlot::multiSelectModifierChanged, multiSelectModifier());
}

/*!
  Sets how QCustomPlot processes mouse click-and-drag interactions by the user.

  If \a mode is \ref QCP::srmNone, the mouse drag is forwarded to the underlying objects. For
  example, QCPAxisRect may process a mouse drag by dragging axis ranges, see \ref
  QCPAxisRect::setRangeDrag. If \a mode is not \ref QCP::srmNone, the current selection rect (\ref
  selectionRect) becomes activated and allows e.g. rect zooming and data point selection.

  If you wish to provide your user both with axis range dragging and data selection/range zooming,
  use this method to switch between the modes just before the interaction is processed, e.g. in
  reaction to the \ref mousePress or \ref mouseMove signals. For example you could check whether
  the user is holding a certain keyboard modifier, and then decide which \a mode shall be set.

  If a selection rect interaction is currently active, and \a mode is set to \ref QCP::srmNone, the
  interaction is canceled (\ref QCPSelectionRect::cancel). Switching between any of the other modes
  will keep the selection rect active. Upon completion of the interaction, the behaviour is as
  defined by the currently set \a mode, not the mode that was set when the interaction started.

  \see setInteractions, setSelectionRect, QCPSelectionRect
*/
void QCustomPlot::setSelectionRectMode(QCP::SelectionRectMode mode)
{
    // When switching to none, abort a potentially active selection rect. A canceled slot may
    // delete or replace it, or delete the plot.
    const QPointer<QCustomPlot> alive(this);
    if (mSelectionRect && mode == QCP::srmNone)
        mSelectionRect->cancel();
    if (!alive || mode == mSelectionRectMode)
        return;
    if (mSelectionRect)
    {
        // disconnect old connections:
        if (mSelectionRectMode == QCP::srmSelect)
            disconnect(mSelectionRect, &QCPSelectionRect::accepted, this, &QCustomPlot::processRectSelection);
        else if (mSelectionRectMode == QCP::srmZoom)
            disconnect(mSelectionRect, &QCPSelectionRect::accepted, this, &QCustomPlot::processRectZoom);

        // establish new ones:
        if (mode == QCP::srmSelect)
            connect(mSelectionRect, &QCPSelectionRect::accepted, this, &QCustomPlot::processRectSelection);
        else if (mode == QCP::srmZoom)
            connect(mSelectionRect, &QCPSelectionRect::accepted, this, &QCustomPlot::processRectZoom);
    }

    mSelectionRectMode = mode;
    qcpEmit(this, this, &QCustomPlot::selectionRectModeChanged, mSelectionRectMode);
}

/*!
  Sets the \ref QCPSelectionRect instance that QCustomPlot will use if \a mode is not \ref
  QCP::srmNone and the user performs a click-and-drag interaction. QCustomPlot takes ownership of
  the passed \a selectionRect. It can be accessed later via \ref selectionRect.

  This method is useful if you wish to replace the default QCPSelectionRect instance with an
  instance of a QCPSelectionRect subclass, to introduce custom behaviour of the selection rect.

  If the previous rect is being dragged, it is canceled before it is deleted. A slot connected to
  its \ref QCPSelectionRect::canceled signal that installs a rect of its own wins: the rect passed
  here is then deleted. Passing the current rect does nothing.

  \see setSelectionRectMode
*/
void QCustomPlot::setSelectionRect(const QCPHandle<QCPSelectionRect>& selectionRect)
{
    if (qcp::detail::goingAway(this))
        return;
    const auto read = selectionRect.read(nullptr, "the selection rect handle is dead");
    if (read.refused())
        return;
    setSelectionRectRaw(read.live());
}

void QCustomPlot::setSelectionRectRaw(QCPSelectionRect* selectionRect)
{
    if (isBeingDestroyed()) // the plot takes nothing while it goes, this rect included
        return;
    if (selectionRect == mSelectionRect)
        return;
    const QPointer<QCPSelectionRect> previous(mSelectionRect.get());
    mSelectionRect = selectionRect;

    // Unique: a canceled slot below may reinstall a rect that is still connected.
    if (mSelectionRect)
    {
        if (mSelectionRectMode == QCP::srmSelect)
            connect(mSelectionRect, &QCPSelectionRect::accepted, this,
                    &QCustomPlot::processRectSelection, Qt::UniqueConnection);
        else if (mSelectionRectMode == QCP::srmZoom)
            connect(mSelectionRect, &QCPSelectionRect::accepted, this, &QCustomPlot::processRectZoom,
                    Qt::UniqueConnection);
    }
    // Last: a canceled slot may install another rect, delete this one, reinstall it, or delete
    // the plot.
    const QPointer<QCustomPlot> alive(this);
    if (previous)
        previous->cancel();
    if (alive && previous && previous != mSelectionRect)
        qcp::detail::deleteUnlessDying(previous.data());
    // A canceled slot that installed another rect signaled it itself.
    if (alive && mSelectionRect == selectionRect)
        qcpEmit(this, this, &QCustomPlot::selectionRectChanged, selectionRect);
}

void QCustomPlot::installItemCreator(ItemCreator creator)
{
    if (!mCreationState) {
        mCreationState = new QCPItemCreationState(this);
        connect(mCreationState, &QCPItemCreationState::itemCreated,
                this, &QCustomPlot::itemCreated);
        connect(mCreationState, &QCPItemCreationState::itemCanceled,
                this, &QCustomPlot::itemCanceled);
    }
    mItemCreator = std::move(creator);
    if (!mItemCreator && mCreationState->state() == QCPItemCreationState::Drawing)
        mCreationState->cancel();
}

void QCustomPlot::setCreationModeEnabled(bool enabled)
{
    if (mCreationModeEnabled == enabled) return;
    // A slot of the cancel below may delete the plot before the replot and the signal.
    const QCPEmissionScope scope;
    mCreationModeEnabled = enabled;
    if (enabled)
        setCursor(Qt::CrossCursor);
    else {
        setCursor(Qt::ArrowCursor);
        if (mCreationState)
            mCreationState->cancel();
    }
    replot(rpQueuedReplot);
    qcpEmit(this, this, &QCustomPlot::creationModeEnabledChanged, mCreationModeEnabled);
}

void QCustomPlot::setCreationModifier(Qt::KeyboardModifier mod)
{
    if (mod == mCreationModifier)
        return;
    mCreationModifier = mod;
    qcpEmit(this, this, &QCustomPlot::creationModifierChanged, mCreationModifier);
}

void QCustomPlot::installItemPositioner(ItemPositioner positioner)
{
    mItemPositioner = std::move(positioner);
}

/*!
  Sets the viewport of this QCustomPlot. Usually users of QCustomPlot don't need to change the
  viewport manually.

  The viewport is the area in which the plot is drawn. All mechanisms, e.g. margin calculation take
  the viewport to be the outer border of the plot. The viewport normally is the rect() of the
  QCustomPlot widget, i.e. a rect with top left (0, 0) and size of the QCustomPlot widget.

  Don't confuse the viewport with the axis rect (QCustomPlot::axisRect). An axis rect is typically
  an area enclosed by four axes, where the graphs/plottables are drawn in. The viewport is larger
  and contains also the axes themselves, their tick numbers, their labels, or even additional axis
  rects, color scales and other layout elements.

  This function is used to allow arbitrary size exports with \ref toPixmap, \ref savePng, \ref
  savePdf, etc. by temporarily changing the viewport size.
*/
void QCustomPlot::adoptWidgetViewport()
{
    mViewportWidgetSize = size();
    setViewport(rect());
}

// Qt holds back a hidden widget's resize event until it is shown, so a plot resized while hidden
// would keep laying out at its old size: coordToPixel(), hit tests and the screen layout would all
// disagree with width() and height(). A size change no resize event reported is applied here.
void QCustomPlot::syncViewportToWidgetSize()
{
    if (size() != mViewportWidgetSize)
        adoptWidgetViewport();
}

void QCustomPlot::setViewport(const QRect& rect)
{
    // The layout's outerRectChanged waits for the scope: its slot may delete the plot.
    const QCPEmissionScope scope;
    ++mViewEpoch;
    const bool moved = rect != mViewport;
    mViewport = rect;
    if (mPlotLayout)
        mPlotLayout->setOuterRect(mViewport);
    if (moved)
        qcpEmit(this, this, &QCustomPlot::viewportChanged, mViewport);
}

/*!
  Sets the device pixel ratio used by the paint buffers of this QCustomPlot instance.

  Normally, this doesn't need to be set manually, because it is initialized with the regular \a
  QWidget::devicePixelRatio which is configured by Qt to fit the display device (e.g. 1 for normal
  displays, 2 for High-DPI displays).

  Device pixel ratios are supported by Qt only for Qt versions since 5.4. If this method is called
  when QCustomPlot is being used with older Qt versions, outputs an according qDebug message and
  leaves the internal buffer device pixel ratio at 1.0.
*/
void QCustomPlot::setBufferDevicePixelRatio(double ratio)
{
    if (!qFuzzyCompare(ratio, mBufferDevicePixelRatio))
    {
        mBufferDevicePixelRatio = ratio;
        ++mViewEpoch;
        for (auto& buffer : mPaintBuffers)
        {
            buffer->setDevicePixelRatio(mBufferDevicePixelRatio);
        }
        qcpEmit(this, this, &QCustomPlot::bufferDevicePixelRatioChanged, bufferDevicePixelRatio());
    }
}

QCPPlottableRhiLayer* QCustomPlot::plottableRhiLayer(QCPLayer* layer)
{
    if (!mRhi || isBeingDestroyed())
        return nullptr;
    if (!mPlottableRhiLayers.contains(layer))
    {
        auto* prl = new QCPPlottableRhiLayer(mRhi);
        mPlottableRhiLayers[layer] = prl;
    }
    return mPlottableRhiLayers[layer];
}

QCPScatterRhiLayer* QCustomPlot::scatterRhiLayer(QCPLayer* layer)
{
    if (!mRhi || isBeingDestroyed())
        return nullptr;
    if (!mScatterRhiLayers.contains(layer))
    {
        auto* srl = new QCPScatterRhiLayer(mRhi);
        mScatterRhiLayers[layer] = srl;
    }
    return mScatterRhiLayers[layer];
}

// The GPU content already on the screen where a layer's painter-only content would land: that of
// the layer itself, and that of the layers below it which share its paint buffer. A layer with a
// buffer of its own is composited after every earlier layer (see executeRenderPass), so their
// content already lies under its buffer and does not count.
bool QCustomPlot::gpuContentBefore(const QCPLayer* layer) const
{
    const auto hasGpu = [this](const QCPLayer* candidate)
    {
        const QCPPlottableRhiLayer* plottables
            = mPlottableRhiLayers.value(const_cast<QCPLayer*>(candidate));
        return plottables && plottables->hasGeometry();
    };
    // The layer's own content answers in one lookup, and a layer over another one's GPU content
    // usually draws some of its own: the walk below is the rare case.
    if (hasGpu(layer))
        return true;
    const QCPAbstractPaintBuffer* buffer = layer->mPaintBuffer.toStrongRef().data();
    for (const auto& candidate : mLayers)
    {
        if (candidate == layer)
            break;
        if (candidate->mPaintBuffer.toStrongRef().data() != buffer)
            continue;
        if (hasGpu(candidate))
            return true;
    }
    return false;
}

QSize QCustomPlot::rhiOutputSize() const
{
    return renderTarget() ? renderTarget()->pixelSize() : QSize();
}

/*!
  Sets \a pm as the viewport background pixmap (see \ref setViewport). The pixmap is always drawn
  below all other objects in the plot.

  For cases where the provided pixmap doesn't have the same size as the viewport, scaling can be
  enabled with \ref setBackgroundScaled and the scaling mode (whether and how the aspect ratio is
  preserved) can be set with \ref setBackgroundScaledMode. To set all these options in one call,
  consider using the overloaded version of this function.

  If a background brush was set with \ref setBackground(const QBrush &brush), the viewport will
  first be filled with that brush, before drawing the background pixmap. This can be useful for
  background pixmaps with translucent areas.

  \see setBackgroundScaled, setBackgroundScaledMode
*/
void QCustomPlot::setBackground(const QPixmap& pm)
{
    if (pm.cacheKey() == mBackgroundPixmap.cacheKey())
        return;
    mBackgroundPixmap = pm;
    mScaledBackgroundPixmap = QPixmap();
    qcpEmit(this, this, &QCustomPlot::backgroundChanged, mBackgroundPixmap);
}

/*!
  Sets the background brush of the viewport (see \ref setViewport).

  Before drawing everything else, the background is filled with \a brush. If a background pixmap
  was set with \ref setBackground(const QPixmap &pm), this brush will be used to fill the viewport
  before the background pixmap is drawn. This can be useful for background pixmaps with translucent
  areas.

  Set \a brush to Qt::NoBrush or Qt::Transparent to leave background transparent. This can be
  useful for exporting to image formats which support transparency, e.g. \ref savePng.

  \see setBackgroundScaled, setBackgroundScaledMode
*/
void QCustomPlot::setBackground(const QBrush& brush)
{
    mBackgroundBrush = brush;
    // An inset that follows the theme is opaque in the plot's colour: it takes the new brush, or
    // the rect it sits on would show through it.
    for (QCPAxisRect* rect : axisRectsRaw())
        if (rect->isInset() && !rect->backgroundSetByUser())
            rect->setThemedBackground(brush);
}

/*! \overload

  Allows setting the background pixmap of the viewport, whether it shall be scaled and how it
  shall be scaled in one call.

  \see setBackground(const QPixmap &pm), setBackgroundScaled, setBackgroundScaledMode
*/
void QCustomPlot::setBackground(const QPixmap& pm, bool scaled, Qt::AspectRatioMode mode)
{
    // Three properties at once: their signals wait for the scope, a slot may delete the plot.
    const QCPEmissionScope scope;
    mScaledBackgroundPixmap = QPixmap(); // a new mode alone must rescale too
    setBackground(pm);
    setBackgroundScaled(scaled);
    setBackgroundScaledMode(mode);
}

/*!
  Sets whether the viewport background pixmap shall be scaled to fit the viewport. If \a scaled is
  set to true, control whether and how the aspect ratio of the original pixmap is preserved with
  \ref setBackgroundScaledMode.

  Note that the scaled version of the original pixmap is buffered, so there is no performance
  penalty on replots. (Except when the viewport dimensions are changed continuously.)

  \see setBackground, setBackgroundScaledMode
*/
void QCustomPlot::setBackgroundScaled(bool scaled)
{
    if (mBackgroundScaled == scaled)
        return;
    mBackgroundScaled = scaled;
    qcpEmit(this, this, &QCustomPlot::backgroundScaledChanged, backgroundScaled());
}

/*!
  If scaling of the viewport background pixmap is enabled (\ref setBackgroundScaled), use this
  function to define whether and how the aspect ratio of the original pixmap is preserved.

  \see setBackground, setBackgroundScaled
*/
void QCustomPlot::setBackgroundScaledMode(Qt::AspectRatioMode mode)
{
    if (mBackgroundScaledMode == mode)
        return;
    mBackgroundScaledMode = mode;
    qcpEmit(this, this, &QCustomPlot::backgroundScaledModeChanged, backgroundScaledMode());
}

/*!
  Returns the plottable with \a index. If the index is invalid, returns an empty handle.

  There is an overloaded version of this function with no parameter which returns the last added
  plottable, see QCustomPlot::plottable()

  \see plottableCount
*/
qcp::HandleFor<QCPPlottable> QCustomPlot::plottable(int index)
{
    if (index >= 0 && index < mPlottables.size())
    {
        return qcp::HandleFor<QCPPlottable>(mPlottables.at(index));
    }
    else
    {
        qDebug() << Q_FUNC_INFO << "index out of bounds:" << index;
        return {};
    }
}

/*! \overload

  Returns the last plottable that was added to the plot. If there are no plottables in the plot,
  returns an empty handle.

  \see plottableCount
*/
qcp::HandleFor<QCPPlottable> QCustomPlot::plottable()
{
    if (!mPlottables.isEmpty())
    {
        return qcp::HandleFor<QCPPlottable>(mPlottables.last());
    }
    else
        return {};
}

/*!
  Removes the specified plottable from the plot and deletes it. If necessary, the corresponding
  legend item is also removed from the default legend (QCustomPlot::legend).

  A plottable of another plot is reported as misuse; nothing is deleted.

  \see clearPlottables
*/
void QCustomPlot::removePlottable(const QCPHandle<QCPPlottable>& plottable)
{
    // The quiet answers come first, before the argument checks: the plottable on its way out, and
    // this plot's own teardown, which deletes every plottable anyway (see QCPTeardown).
    if (qcp::detail::goingAway(this))
        return;
    QCPPlottable* const target
        = plottable.read("no plottable given", "the plottable handle is dead").live();
    if (!target)
        return;
    if (!mPlottables.contains(target))
    {
        qcp::reportMisuse(Q_FUNC_INFO, "the plottable is not in this plot");
        return;
    }
    deletePlottable(target);
    return;
}

namespace
{
// What still points at a bars plottable that leaves without being destroyed: its bars group and its
// stack. Destruction undoes these by itself.
void leaveSiblings(QCPPlottable* plottable)
{
    if (auto* bars = qobject_cast<QCPBars*>(plottable))
    {
        bars->setBarsGroup(nullptr);
        bars->moveBelow(nullptr);
    }
}
} // namespace

/*! \internal

  QCustomPlot::take for a plottable: everything the plot and its parts hold of it is let go, and the
  object is left whole, in the state of a plottable built without axes (inert, no parent).
*/
bool QCustomPlot::detach(QCPPlottable* plottable, bool leaving)
{
    QCP_CHECK_OR_RETURN(mPlottables.contains(plottable), "the object is not in this plot", false);
    // Its setters emit: every signal waits for the scope, so a slot that deletes the plottable or
    // the plot runs once this call is done with it.
    const QCPEmissionScope scope;
    // The scale stays the old plot's; the choice of one stays the plottable's (see adopt).
    if (auto* mapped = qobject_cast<QCPColorMapped*>(plottable))
        mapped->attachColorScale(nullptr);
    leaveSiblings(plottable);
    plottable->setPipelineScheduler(nullptr);
    QCPUnlistedPlottable left = unlistPlottable(plottable);
    plottable->mRegisteredPlot = nullptr;
    // Un-parented first: ~QObject sends destroyed() before it unregisters from its parent, so a
    // slot that deletes the plot would reach this plottable again and free it twice. It keeps its
    // parent plot until the last signal below, which must still be held by that plot's scope.
    plottable->setParent(nullptr);
    const QPointer<QCustomPlot> alive(this);
    // A row removed from a second legend is retired, and its destroyed() may run a slot now (a plot
    // already tearing down frees it at once) or later: that slot may delete this plot, and with it
    // legend the walk has not reached yet. The walk holds them weakly for that reason: a null entry
    // is a legend the slot took.
    const QList<QCPLegend*> foundLegends(findChildren<QCPLegend*>());
    QList<QPointer<QCPLegend>> legends;
    legends.reserve(foundLegends.size());
    for (QCPLegend* legend : foundLegends)
        legends.append(legend);
    for (const QPointer<QCPLegend>& legend : legends)
    {
        if (!alive)
            break;
        if (legend && legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(plottable)))
            QCP_CHECK(plottable->removeFromLegend(QCPHandle<QCPLegend>(legend)),
                      "the plottable cannot leave the legend it is in");
    }
    // A row removed above is retired: its destroyed() runs later, or at once while the plot tears
    // down, and that slot may delete this plot. The plottable has already left it, so only its free
    // is still owed.
    if (!alive)
    {
        // The main legend's row is off the plot already: it goes the way every removal goes, freed
        // by the event loop, not inside this call.
        qcp::detail::retire(std::move(left.legendRow), nullptr);
        plottable->mParentPlot = nullptr;
        return true;
    }
    // A tracer keeps the graph it follows as a QPointer: the taken graph outlives the take, so the
    // pointer would stay valid while the graph is no longer in this plot.
    for (QCPItem* item : std::as_const(mItems))
        if (auto* tracer = qobject_cast<QCPItemTracer*>(item);
            tracer && tracer->graphRaw() == plottable)
            tracer->setGraphRaw(nullptr);
    // Error bars read their data plottable's points: they would keep drawing the taken one's.
    for (QCPPlottable* other : std::as_const(mPlottables))
        if (auto* bars = qobject_cast<QCPErrorBars*>(other);
            bars && bars->dataPlottable().object() == plottable)
            bars->detachDataPlottable();
    deleteALegendRow(left.legendRow);
    plottable->moveToLayer(nullptr, false);
    plottable->setParentLayerable(nullptr);
    forgetSystemOf(plottable);
    if (leaving)
        qcp::detail::markRetired(*plottable);
    plottable->didLeavePlot();
    // Cleared after the leave path: its emissions must still be held by the plot's scope, not run
    // at once. A slot here that deleted the plot is answered below.
    plottable->mParentPlot = nullptr;
    plottable->mReportedLostAxis = true;
    if (!alive)
        return true;
    clearGrabOf(plottable);
    // What follows it (a band filled to it) learns it left: it drops the link.
    plottable->markDependentsDirty();
    if (left.group)
        left.group->memberLeft();
    // The removal is announced here, the one place every plottable removal passes: the object has
    // left every list above and is not freed yet, and the scope holds the signal until this returns.
    qcpEmit(this, this, &QCustomPlot::plottableRemoved, plottable);
    return true;
}

/*! \internal

  A taken plottable leaves its system and axes. Its signals go through this plot, which holds
  detach's scope: the plottable has no plot of its own any more when they are delivered.
*/
void QCustomPlot::forgetSystemOf(QCPPlottable* plottable)
{
    const bool hadSystem = plottable->mSystem;
    const bool hadKeyAxis = plottable->keyAxisRaw();
    const bool hadValueAxis = plottable->valueAxisRaw();
    plottable->forgetSystem();
    if (hadSystem)
        qcpEmit(plottable, this, &QCPPlottable::systemChanged,
                static_cast<QCPCoordinateSystem*>(nullptr));
    if (hadKeyAxis)
        qcpEmit(plottable, this, &QCPPlottable::keyAxisChanged,
                static_cast<QCPAxis*>(nullptr));
    if (hadValueAxis)
        qcpEmit(plottable, this, &QCPPlottable::valueAxisChanged,
                static_cast<QCPAxis*>(nullptr));
}

/*! \internal

  QCustomPlot::add(std::unique_ptr) for a plottable: the inverse of detach, onto the default axes.
*/
bool QCustomPlot::adopt(QCPPlottable* plottable)
{
    if (isBeingDestroyed())
        return false;
    QCP_CHECK_OR_RETURN(!plottable->parentPlot(), "the object already belongs to a plot: take it first",
                        false);
    // A polar graph draws through a polar area's frame: the default axes cannot carry it.
    QCP_CHECK_OR_RETURN(!qobject_cast<QCPPolarGraph*>(plottable),
                        "a polar graph is readded through a polar area, not on the default axes",
                        false);
    const auto [keyAxis, valueAxis] = axesForAdd();
    if (!keyAxis)
        return false;
    QCPCoordinateSystem* system
        = keyAxis->axisRect()->system(QCPHandle<QCPAxisBase>(keyAxis),
                                     QCPHandle<QCPAxisBase>(valueAxis));
    QCP_CHECK_OR_RETURN(system, "the default axes have no coordinate system", false);
    return adoptPlottable(plottable, system, keyAxis->axisRect());
}

/*! \internal

  The part of adopt() that is the same for every area of the plot: the plottable joins this plot in
  the given system, as the child of that system's area. An area reads its own objects back in with
  it (see QCPPolarArea::add(std::unique_ptr<T>)).
*/
bool QCustomPlot::adoptPlottable(QCPPlottable* plottable, QCPCoordinateSystem* system,
                                 QCPArea* area)
{
    QCP_CHECK_OR_RETURN(system && area, "the object has no coordinate system to join", false);
    // The one capability gate of adoption, for every add form: checked before the object is
    // touched, so a refusal leaves it exactly as it was, reports once (setSystem would report the
    // same mismatch a second time) and lets the caller delete it.
    if (!QCPPlottable::systemAdmits(system, plottable->requiredCapabilities()))
        return false;
    // Its setters emit: every signal waits for the scope, so a slot that deletes the plottable or
    // the plot runs once this call is done with it.
    const QCPEmissionScope scope;
    plottable->setParent(this);
    plottable->initializeParentPlot(this);
    // It joins the frame of the area it arrives in, like a plottable built there, through setSystem
    // so it rewires to the new axes: a plain move would keep following the old ones' signals.
    // The scheduler first: the transform the plottable deferred while it was outside a plot starts
    // now, and systemDidChange() below reads a plottable that already has one.
    plottable->setPipelineScheduler(QCPHandle<QCPPipelineScheduler>(mPipelineScheduler));
    plottable->setSystem(QCPHandle<QCPCoordinateSystem>(system));
    plottable->setParentLayerable(area);
    if (!registerJoinedPlottable(plottable))
        return false;
    // Its colour, before anything draws it: the area hands out the next cycle index, one per
    // component.
    plottable->joinCycle(area);
    // An inset draws above its parent: what is added to it goes to its own layer, unless the caller
    // put it on a layer of its own.
    if (const auto* rect = qobject_cast<QCPAxisRect*>(area))
        if (QCPLayer* own = rect->ownDataLayer();
            own && isDefaultOrInsetDataLayer(plottable->layer(), false))
            plottable->setLayer(QCPHandle<QCPLayer>(own));
    return true;
}

/*! \internal

  A plottable or an item whose area changed joins the data layer of the inset it now hangs on, and
  goes back to the layer it would have had outside one ("main" for a plottable, "annotations" for an
  item) when it leaves: an inset's opaque background covers everything under its own layers, so the
  plot's default layers would hide it. Only an object on one of those default layers, or on another
  inset's data layer, moves: a layer the user chose stays, and the inset's background covers the
  object instead.
*/
void QCustomPlot::followAreaLayer(QCPLayerable* object, const QCPArea* area)
{
    if (!object || isBeingDestroyed() || !object->layer())
        return;
    const bool item = qobject_cast<QCPItem*>(object) != nullptr;
    QCPLayer* own = nullptr;
    if (const auto* rect = qobject_cast<const QCPAxisRect*>(area))
        own = rect->ownDataLayer();
    QCPLayer* target = own;
    if (!target)
    {
        if (!isInsetDataLayer(object->layer()))
            return;
        target = item ? layer(QLatin1String("annotations")).get() : layer(QLatin1String("main")).get();
    }
    else if (!isDefaultOrInsetDataLayer(object->layer(), item))
        return;
    if (target && target != object->layer())
        object->setLayer(QCPHandle<QCPLayer>(target));
}

/*! \internal

  Whether a move onto an area may take \a layer away from an object: its default layer ("main" for a
  plottable, "annotations" for an item) or an inset's data layer. Anything else is the user's choice.
*/
bool QCustomPlot::isDefaultOrInsetDataLayer(const QCPLayer* layer, bool item) const
{
    if (!layer)
        return false;
    const QLatin1String defaultName(item ? "annotations" : "main");
    return layer->name() == defaultName || isInsetDataLayer(layer);
}

//! \internal

bool QCustomPlot::isInsetDataLayer(const QCPLayer* layer) const
{
    if (!layer)
        return false;
    for (const QCPAxisRect* rect : axisRectsRaw())
        if (rect->ownDataLayer() == layer)
            return true;
    return false;
}

/*! \internal

  Unlinks every parent anchor between \a item and the rest of the plot, both directions, keeping the
  pixel positions (the plot is still there to compute them).
*/
// A position keeps the pixel it had when its anchor is cut, which is what a user expects for a
// chain; a self-anchor only keeps the relative offset, so the item collapses onto (0, 0).
void QCustomPlot::cutAnchorLinks(QCPItem* item)
{
    const auto elsewhere = [item](const QCPItemAnchor* anchor)
    { return anchor && anchor->mParentItem != item; };
    for (QCPItemPosition* position : item->positionsRaw())
    {
        if (elsewhere(position->parentAnchorXRaw()))
            position->setParentAnchorX(QCPItemAnchorOps(), true);
        if (elsewhere(position->parentAnchorYRaw()))
            position->setParentAnchorY(QCPItemAnchorOps(), true);
    }
    for (QCPItemAnchor* anchor : item->anchorsRaw())
    {
        for (QCPItemPosition* child : anchor->mChildrenX.values())
            if (elsewhere(child))
                child->setParentAnchorX(QCPItemAnchorOps(), true);
        for (QCPItemPosition* child : anchor->mChildrenY.values())
            if (elsewhere(child))
                child->setParentAnchorY(QCPItemAnchorOps(), true);
    }
}

/*! \internal

  QCustomPlot::take for an item. Its positions forget their axes and axis rect, and the anchors the
  plot, so nothing of the old plot is reachable from it. Parent anchors between items are kept.
*/
bool QCustomPlot::detach(QCPItem* item, bool leaving)
{
    QCP_CHECK_OR_RETURN(mItems.contains(item), "the object is not in this plot", false);
    // Its setters emit: every signal waits for the scope, so a slot that deletes the item or the
    // plot runs once this call is done with it.
    const QCPEmissionScope scope;
    cutAnchorLinks(item);
    mItems.removeOne(item);
    ++mItemsEpoch;
    item->mRegisteredPlot = nullptr;
    // Un-parented first: the leave path below runs slots, and one that deletes the plot must not
    // find this item among its children, to free it again. It keeps its parent plot until its
    // setters are done, which emit through that plot's scope.
    item->setParent(nullptr);
    const QPointer<QCustomPlot> alive(this);
    item->setClipAxisRect(nullptr);
    item->moveToLayer(nullptr, false);
    item->setParentLayerable(nullptr);
    for (QCPItemPosition* position : item->mPositions)
    {
        position->setAxes(nullptr, nullptr);
        position->setArea(nullptr);
    }
    for (QCPItemAnchor* anchor : item->mAnchors)
        anchor->mParentPlot = nullptr;
    if (leaving)
        qcp::detail::markRetired(*item);
    item->didLeavePlot();
    // Cleared after the leave path, which may emit through the plot's scope; a slot it ran that
    // deleted the plot is answered below.
    item->mParentPlot = nullptr;
    if (!alive)
        return true;
    clearGrabOf(item);
    // The one place every item removal passes: the object has left every list above and is not
    // freed yet, and the scope holds the signal until this returns.
    qcpEmit(this, this, &QCustomPlot::itemRemoved, item);
    return true;
}

namespace
{
// An item built by hand may name axes of a plot it never joined: they cannot carry it here.
bool positionBoundElsewhere(const QCPItemPosition* position, const QCustomPlot* plot)
{
    const auto* area = position->area().get();
    const auto* axis = position->keyAxis().get();
    return (area && area->parentPlot() != plot) || (axis && axis->parentPlot() != plot);
}
} // namespace

/*! \internal

  QCustomPlot::add(std::unique_ptr) for an item: the item joins this plot, clipped to \a rect unless
  it asked not to be, on the annotations layer (see registerItem). A position that names no system, or
  one of another plot, is bound to \a rect's first bottom and left axes (unbound with no rect); a
  position that names this plot's axes keeps them, and one that already has an area of this plot keeps
  it too.
*/
bool QCustomPlot::adopt(QCPItem* item, QCPAxisRect* rect)
{
    if (isBeingDestroyed())
        return false;
    QCP_CHECK_OR_RETURN(!item->parentPlot(), "the object already belongs to a plot: take it first",
                        false);
    // A plot with no axis rect still holds items (a polar-only scene, or pixel-positioned ones):
    // they join with no area, and the positions that name no system stay unbound.
    QCPAxis* keyAxis = rect ? rect->xAxis() : nullptr;
    QCPAxis* valueAxis = rect ? rect->yAxis() : nullptr;
    const auto needsBinding = [this](const QCPItemPosition* position)
    {
        const bool unbound = !position->system() && !position->keyAxis() && !position->valueAxis();
        return unbound || positionBoundElsewhere(position, this);
    };
    // Every refusal comes before the first mutation: a refused item is left as it was.
    const bool anyToBind = std::ranges::any_of(item->mPositions, needsBinding);
    QCP_CHECK_OR_RETURN(!rect || !anyToBind || (keyAxis && valueAxis),
                        "the area the item is placed in has no bottom and left axis", false);
    // registerItem's layer and colours signal: they wait until the item is in, as a slot may
    // delete it or the plot.
    const QCPEmissionScope scope;
    item->setParent(this);
    item->initializeParentPlot(this);
    for (QCPItemAnchor* anchor : item->mAnchors)
        anchor->mParentPlot = this;
    for (QCPItemPosition* position : item->mPositions)
    {
        const bool elsewhere = positionBoundElsewhere(position, this);
        if (rect && needsBinding(position))
            position->setAxes(QCPHandle<QCPAxis>(keyAxis), QCPHandle<QCPAxis>(valueAxis));
        else if (elsewhere)
            position->setAxes(nullptr, nullptr);
        if (!rect && elsewhere)
            position->setAxisRect(nullptr);
        if (rect && (elsewhere || !position->area()))
            position->setAxisRect(QCPHandle<QCPAxisRect>(rect));
    }
    if (!registerItem(item))
        return false;
    // An inset draws above its parent, its items included.
    if (QCPLayer* own = rect ? rect->ownDataLayer() : nullptr)
        item->setLayer(QCPHandle<QCPLayer>(own));
    item->mRegisteredPlot = this;
    if (rect)
        // re-parents the layerable when the item clips
        item->setClipAxisRect(QCPHandle<QCPAxisRect>(rect));
    return true;
}

/*! \internal

  Whether a removal asked for \a object answers quietly: the object's destructor has started (a slot
  it ran asks for the removal again), or this plot's own teardown runs and deletes everything anyway.
  Both are a deletion in progress, not a mistake, so every removal asks this before its own checks
  (see QCPTeardown).
*/
bool QCustomPlot::removalIsInProgress(const QCPTeardown* object) const
{
    return qcp::detail::eitherDying(this, object);
}

/*! \internal

  Removes \a plottable, one of this plot's: it leaves at once, and it is freed later (see
  qcp::detail::retire).
*/
void QCustomPlot::deletePlottable(QCPPlottable* plottable)
{
    // Retired or already on its way out: it has left, and its free is pending. Asking again is not
    // a mistake (see QCPTeardown), and retiring it twice would free it twice.
    if (qcp::detail::goingAway(plottable))
        return;
    // A removal asked of a pass leaves the lists at once, like any other; the pass reports it and
    // walks a snapshot, so it never reads what left (see qcp::detail::PassScope).
    qcp::detail::reportARemovalInsideAPass(*plottable, this);
    // The legend re-wraps as the row leaves and signals: a slot may delete the plot or another
    // plottable, so it runs once this plottable has left and is pending its free. Nested scopes do
    // not deliver, so detach's own scope waits for this one. The retire stays inside it: the object
    // stops emitting before the scope delivers, so a queued signal is never heard for a removed
    // plottable.
    const QPointer<QCustomPlot> alive(this);
    bool retired = false;
    {
        const QCPEmissionScope scope;
        if (!detach(plottable, true))
            return;
        if (alive)
        {
            qcp::detail::retire(std::unique_ptr<QCPPlottable>(plottable), this);
            retired = true;
        }
    }
    // The plot was already gone when the plottable left, or a slot deleted it at the scope's
    // delivery (its teardown already freed what was pending): only the first case still owes a
    // free, and Qt's queue gives it.
    if (!retired)
        qcp::detail::retire(std::unique_ptr<QCPPlottable>(plottable), nullptr);
}

/*! \internal

  Removes the \a dying plottables one after the other, each through deletePlottable: every one of
  them has left the plot before the first signal is delivered, and none is freed before the call
  returns (see qcp::detail::retire). A slot a delivery runs that deletes this plot finds them all
  retired, and the plot's teardown frees what is pending.
*/
void QCustomPlot::deletePlottables(const QList<QPointer<QCPPlottable>>& dying)
{
    // One scope for the whole list: no delivery runs between two removals, so a slot cannot see a
    // half-removed set.
    const QCPEmissionScope scope;
    const QPointer<QCustomPlot> alive(this);
    for (const QPointer<QCPPlottable>& plottable : dying)
    {
        if (!alive)
            return; // a row's destroyed() slot deleted this plot, and the rest of the list with it
        if (plottable)
            deletePlottable(plottable.data());
    }
}

/*! \internal

  Takes \a plottable out of its group, the plot's legend and the plottable and graph lists, and
  returns the group it left (null if none). Safe to call twice: the second call finds nothing.

  Called from the plottable base destructor too, when the subclass parts are already gone: virtual
  calls reach the base versions and qobject_cast sees a QCPPlottable, so neither is relied
  on here. A subclass's own legend row leaves by itself (QCPLegendItem::leaveLegendWhenDestroyed).
*/
QCPUnlistedPlottable QCustomPlot::unlistPlottable(QCPPlottable* plottable)
{
    QCPUnlistedPlottable left;
    left.group = plottable->group().get();
    if (left.group)
        left.group->detach(plottable, false);
    // The row leaves here, but is not deleted: the caller retires it, so a slot on its destroyed()
    // runs when the deferred free comes.
    if (QCPLegend* const liveLegend = legend.read(nullptr, nullptr).live())
        if (QCPPlottableLegendItem* const row
            = liveLegend->itemWithPlottable(QCPHandle<QCPPlottable>(plottable)))
            left.legendRow = liveLegend->take(QCPHandle<QCPLayoutElement>(row));
    mGraphs.removeIf([plottable](const QCPGraph* graph) { return graph == plottable; });
    mPlottables.removeOne(plottable);
    return left;
}

/*! \internal

  Retires a legend row unlistPlottable() detached, and puts the legend's cells back together. The
  row has already left the layout, so the legend re-wraps at once; its free, and the destroyed()
  that comes with it, waits for the deferred delete like any other removal.
*/
void QCustomPlot::deleteALegendRow(std::unique_ptr<QCPLayoutElement>& row)
{
    if (!row)
        return;
    const QPointer<QCPLegend> aliveLegend(legend.read(nullptr, nullptr).live());
    qcp::detail::retire(std::move(row), this);
    if (aliveLegend)
        aliveLegend->setFillOrder(aliveLegend->fillOrder(), true);
}

/*! \internal

  Called by the destructor of \a plottable: a plain delete (or deleteLater) leaves no dead pointer
  in the plot, its group or its legend row.
*/
void QCustomPlot::plottableDestroyed(QCPPlottable* plottable)
{
    QCPUnlistedPlottable left = unlistPlottable(plottable);
    // This is the delete pass: the plottable is already going, and its row leaves with it.
    deleteALegendRow(left.legendRow);
    if (left.group)
        left.group->memberLeft();
}

/*! \overload

  Removes and deletes the plottable by its \a index.
*/
void QCustomPlot::removePlottable(int index)
{
    if (removalIsInProgress(nullptr))
        return;
    if (index >= 0 && index < mPlottables.size())
        return removePlottable(QCPHandle<QCPPlottable>(mPlottables[index]));
    else
    {
        qcp::reportMisuse(Q_FUNC_INFO, "no plottable at that index");
        return;
    }
}

/*!
  Removes all plottables from the plot and deletes them. Corresponding legend items are also
  removed from the default legend (QCustomPlot::legend).

  Returns the number of plottables removed.

  \see removePlottable
*/
/*!
  Creates an empty \ref QCPPlottableGroup named \a name. The plot owns it.

  \see removePlottableGroup
*/
qcp::HandleFor<QCPPlottableGroup> QCustomPlot::addPlottableGroup(const QString& name)
{
    if (isBeingDestroyed())
        return qcp::HandleFor<QCPPlottableGroup> {};
    auto* group = new QCPPlottableGroup(this, name);
    mPlottableGroups.append(group);
    return qcp::HandleFor<QCPPlottableGroup>(group);
}

/*!
  Deletes \a group. Its members stay, and get their own legend rows back.

  The group leaves at once and is freed later, like every other removal: a slot it runs finds it
  gone from the plot, its handle reads GoingAway, and \ref QObject::destroyed fires when the event
  loop frees it.

  A group of another plot is reported as misuse; nothing is deleted.
*/
void QCustomPlot::removePlottableGroup(const QCPHandle<QCPPlottableGroup>& group)
{
    // The quiet answers come first, as in removePlottable (see QCPTeardown).
    if (qcp::detail::goingAway(this))
        return;
    QCPPlottableGroup* const target
        = group.read("no plottable group given", "the plottable group handle is dead").live();
    if (!target)
        return;
    QCP_CHECK_OR_RETURN(mPlottableGroups.contains(target),
                        "the plottable group is not in this plot");
    // The take unparents the group and runs its leave path; takeAndRetire() guards this plot and
    // opens the scope those slots wait for.
    qcp::detail::takeAndRetire(target, [target] { return target->takeGroup(); }, this);
}

int QCustomPlot::clearPlottables()
{
    if (removalIsInProgress(nullptr))
        return 0; // the plot's own teardown deletes them all
    // simplify: one detach per plottable costs O(n) each (a legend walk, a scan of mItems and one of
    // mPlottables), so clearing or tearing down a plot with n plottables is O(n²), as it is for
    // items. Batch the walks on the leaving path if clearing plots with thousands of plottables
    // becomes hot.
    // One delivery after the loop: a slot may delete the plot.
    const QCPEmissionScope scope;
    const QList<QPointer<QCPPlottable>> dying = guarded(mPlottables);
    const int c = int(dying.size());
    deletePlottables(dying);
    return c;
}

/*!
  Returns the number of currently existing plottables in the plot

  \see plottable
*/
int QCustomPlot::plottableCount() const
{
    return mPlottables.size();
}

/*!
  Returns a list of the selected plottables. If no plottables are currently selected, the list is
  empty.

  There is a convenience function if you're only interested in selected graphs, see \ref
  selectedGraphs.

  \see setInteractions, QCPPlottable::setSelectable, QCPPlottable::setSelection
*/
QList<qcp::HandleFor<QCPPlottableGroup>> QCustomPlot::plottableGroups() const
{
    QList<qcp::HandleFor<QCPPlottableGroup>> result;
    result.reserve(mPlottableGroups.size());
    for (QCPPlottableGroup* group : mPlottableGroups)
        result.append(qcp::HandleFor<QCPPlottableGroup>(group));
    return result;
}

QList<QCPPlottableOps<QCPPlottable>> QCustomPlot::selectedPlottables() const
{
    QList<QCPPlottableOps<QCPPlottable>> result;
    for (QCPPlottable* plottable : mPlottables)
    {
        if (plottable->selected())
            result.append(QCPPlottableOps<QCPPlottable>(plottable));
    }
    return result;
}

/*!
  Returns any plottable at the pixel position \a pos. Since it can capture all plottables, the
  return type is the abstract base class of all plottables, QCPPlottable.

  For details, and if you wish to specify a certain plottable type (e.g. QCPGraph), see the
  template method plottableAt<PlottableType>()

  \see plottableAt<PlottableType>(), itemAt, layoutElementAt
*/
qcp::HandleFor<QCPPlottable> QCustomPlot::plottableAt(const QPointF& pos,
                                                         bool onlySelectable, int* dataIndex) const
{
    return plottableAt<QCPPlottable>(pos, onlySelectable, dataIndex);
}

/*!
  Returns whether this QCustomPlot instance contains the \a plottable.
*/
bool QCustomPlot::hasPlottable(const QCPHandle<QCPPlottable>& plottable) const
{
    const qcp::HandleRead<QCPPlottable> read = plottable.read(nullptr, nullptr);
    return read.live() && mPlottables.contains(read.live());
}

/*!
  Returns the graph with \a index. If the index is invalid, returns \c nullptr.

  There is an overloaded version of this function with no parameter which returns the last created
  graph, see QCustomPlot::graph()

  \see graphCount, addGraph
*/
QCPGraphOps<QCPGraph> QCustomPlot::graph(int index) const
{
    if (index >= 0 && index < mGraphs.size())
    {
        return QCPGraphOps<QCPGraph>(mGraphs.at(index));
    }
    else
    {
        qDebug() << Q_FUNC_INFO << "index out of bounds:" << index;
        return {};
    }
}

/*! \overload

  Returns the last graph, that was created with \ref addGraph. If there are no graphs in the plot,
  returns \c nullptr.

  \see graphCount, addGraph
*/
QCPGraphOps<QCPGraph> QCustomPlot::graph() const
{
    if (!mGraphs.isEmpty())
        return QCPGraphOps<QCPGraph>(mGraphs.last());
    return {};
}

/*!
  Creates a new graph inside the plot. If \a keyAxis and \a valueAxis are left unspecified (0), the
  bottom (xAxis) is used as key and the left (yAxis) is used as value axis. If specified, \a
  keyAxis and \a valueAxis must reside in this QCustomPlot.

  \a keyAxis will be used as key axis (typically "x") and \a valueAxis as value axis (typically
  "y") for the graph.

  Returns a pointer to the newly created graph, or \c nullptr if adding the graph failed.

  \see graph, graphCount, removeGraph, clearGraphs
*/
std::pair<QCPAxis*, QCPAxis*> QCustomPlot::axesForAdd() const
{
    if (isBeingDestroyed())
        return {};
    const QList<QCPAxisRect*> rects = axisRectsRaw();
    QCP_CHECK_OR_RETURN(!rects.isEmpty(), "the plot has no axis rect", {});
    const QList<QCPAxis*> keyAxes = rects.first()->axesRaw(QCPAxis::atBottom);
    const QList<QCPAxis*> valueAxes = rects.first()->axesRaw(QCPAxis::atLeft);
    QCP_CHECK_OR_RETURN(!keyAxes.isEmpty() && !valueAxes.isEmpty(),
                        "the default axis rect has no bottom or left axis", {});
    return {keyAxes.first(), valueAxes.first()};
}

QCPGraphOps<QCPGraph> QCustomPlot::addGraph(const QCPHandle<QCPAxis>& keyAxis,
                                            const QCPHandle<QCPAxis>& valueAxis)
{
    if (isBeingDestroyed())
        return {};
    const qcp::HandleRead<QCPAxis> keyRead = keyAxis.read(nullptr, "the key axis handle is dead");
    if (keyRead.refused())
        return {};
    const qcp::HandleRead<QCPAxis> valueRead =
        valueAxis.read(nullptr, "the value axis handle is dead");
    if (valueRead.refused())
        return {};
    QCPAxis* key = keyRead.live() ? keyRead.live() : xAxis.get();
    QCPAxis* value = valueRead.live() ? valueRead.live() : yAxis.get();
    if (!key || !value)
    {
        qDebug() << Q_FUNC_INFO
                 << "can't use default QCustomPlot xAxis or yAxis, because at least one is invalid "
                    "(has been deleted)";
        return {};
    }
    if (key->parentPlot() != this || value->parentPlot() != this)
    {
        qDebug() << Q_FUNC_INFO
                 << "passed keyAxis or valueAxis doesn't have this QCustomPlot as parent";
        return {};
    }

    auto newGraph = key->axisRect()->add<QCPGraph>(QCPHandle<QCPAxis>(key),
                                                   QCPHandle<QCPAxis>(value));
    if (!newGraph)
        return { };
    newGraph->setName(QLatin1String("Graph ") + QString::number(mGraphs.size()));
    return newGraph;
}

/*!
  Removes the specified \a graph from the plot and deletes it. If necessary, the corresponding
  legend item is also removed from the default legend (QCustomPlot::legend). A fill of another
  graph towards the removed graph goes with it.

  A graph of another plot is reported as misuse; nothing is deleted.

  \see clearGraphs
*/
void QCustomPlot::removeGraph(const QCPHandle<QCPGraph>& graph)
{
    // The quiet answers come first here too, so this path and removePlottable() agree (see
    // QCPTeardown).
    if (qcp::detail::goingAway(this))
        return;
    QCPGraph* const target = graph.read("no graph given", "the graph handle is dead").live();
    if (!target)
        return;
    return removePlottable(QCPHandle<QCPGraph>(target));
}

/*! \overload

  Removes and deletes the graph by its \a index.
*/
void QCustomPlot::removeGraph(int index)
{
    if (removalIsInProgress(nullptr))
        return;
    if (index >= 0 && index < mGraphs.size())
        return removeGraph(QCPHandle<QCPGraph>(mGraphs[index]));
    else
        qcp::reportMisuse(Q_FUNC_INFO, "no graph at that index");
}

/*!
  Removes all graphs from the plot and deletes them. Corresponding legend items are also removed
  from the default legend (QCustomPlot::legend).

  Returns the number of graphs removed.

  \see removeGraph
*/
int QCustomPlot::clearGraphs()
{
    if (removalIsInProgress(nullptr))
        return 0; // the plot's own teardown deletes them all
    // One delivery after the loop: a slot may delete the plot.
    const QCPEmissionScope scope;
    const QList<QPointer<QCPGraph>> listed = guarded(mGraphs);
    const QList<QPointer<QCPPlottable>> dying(listed.cbegin(), listed.cend());
    const int c = int(dying.size());
    deletePlottables(dying);
    return c;
}

/*!
  Returns the number of currently existing graphs in the plot

  \see graph, addGraph
*/
int QCustomPlot::graphCount() const
{
    return mGraphs.size();
}

/*!
  Returns a list of the selected graphs. If no graphs are currently selected, the list is empty.

  If you are not only interested in selected graphs but other plottables like QCPCurve, QCPBars,
  etc., use \ref selectedPlottables.

  \see setInteractions, selectedPlottables, QCPPlottable::setSelectable,
  QCPPlottable::setSelection
*/
QList<QCPGraphOps<QCPGraph>> QCustomPlot::selectedGraphs() const
{
    QList<QCPGraphOps<QCPGraph>> result;
    for (QCPGraph* graph : mGraphs)
    {
        if (graph->selected())
            result.append(QCPGraphOps<QCPGraph>(graph));
    }
    return result;
}

/*!
  Returns the item with \a index. If the index is invalid, returns an empty handle.

  There is an overloaded version of this function with no parameter which returns the last added
  item, see QCustomPlot::item()

  \see itemCount
*/
qcp::HandleFor<QCPItem> QCustomPlot::item(int index) const
{
    if (index >= 0 && index < mItems.size())
    {
        return qcp::HandleFor<QCPItem>(mItems.at(index));
    }
    else
    {
        qDebug() << Q_FUNC_INFO << "index out of bounds:" << index;
        return {};
    }
}

/*! \overload

  Returns the last item that was added to this plot. If there are no items in the plot,
  returns an empty handle.

  \see itemCount
*/
qcp::HandleFor<QCPItem> QCustomPlot::item() const
{
    if (!mItems.isEmpty())
    {
        return qcp::HandleFor<QCPItem>(mItems.last());
    }
    else
        return {};
}

/*!
  Removes the specified item from the plot and deletes it.

  An item of another plot is reported as misuse; nothing is deleted.

  It delivers no \ref QCPLayerable::layerChanged for the item, as \ref clearItems does not: the
  item is unlisted before the call returns, and its destroyed() is delivered with its deferred free
  (see qcp::detail::retire).

  \see clearItems
*/
void QCustomPlot::removeItem(const QCPHandle<QCPItem>& item)
{
    // The quiet answers come first: the item on its way out (a follower's report is delivered from
    // inside its destructor), and the plot's own teardown, which deletes every item anyway.
    if (qcp::detail::goingAway(this))
        return;
    QCPItem* const target = item.read("no item given", "the item handle is dead").live();
    if (!target)
        return;
    if (!mItems.contains(target))
    {
        // A live item that this plot does not list: the removal names something that is not here.
        qcp::reportMisuse(Q_FUNC_INFO, "the item is not in this plot");
        return;
    }
    qcp::detail::reportARemovalInsideAPass(*target, this);
    // The item leaves at once, as outside a pass: the passes walk snapshots and skip what left.
    // Unlisted before any signal: a slot on destroyed() that calls removeItem or clearItems must
    // find it gone. Its free, and that signal, wait for the deferred delete (see
    // qcp::detail::retire).
    const QPointer<QCustomPlot> alive(this);
    bool retired = false;
    {
        const QCPEmissionScope scope;
        if (!detach(target, true))
            return;
        // Inside the scope: the item stops emitting before the queued layerChanged is delivered.
        if (alive)
        {
            qcp::detail::retire(std::unique_ptr<QCPItem>(target), this);
            retired = true;
        }
    }
    // The plot was already gone when the item left, or a slot deleted it at the scope's delivery
    // (its teardown already freed what was pending): only the first case still owes a free.
    if (!retired)
        qcp::detail::retire(std::unique_ptr<QCPItem>(target), nullptr);
}

/*! \overload

  Removes and deletes the item by its \a index.
*/
void QCustomPlot::removeItem(int index)
{
    if (removalIsInProgress(nullptr))
        return;
    if (index >= 0 && index < mItems.size())
        return removeItem(QCPHandle<QCPItem>(mItems[index]));
    else
    {
        qcp::reportMisuse(Q_FUNC_INFO, "no item at that index");
        return;
    }
}

/*!
  Removes all items from the plot and deletes them.

  Returns the number of items removed.

  No \ref QCPLayerable::layerChanged is delivered, exactly as with \ref removeItem. The items leave
  the plot, its layers and its lists before the call returns, but they are freed, with their
  destroyed() signal, only once the call is done.

  \see removeItem
*/
int QCustomPlot::clearItems()
{
    if (removalIsInProgress(nullptr))
        return 0; // the plot's own teardown deletes them all
    return deleteAllItems();
}

int QCustomPlot::deleteAllItems()
{
    // simplify: one detach per item costs O(n) each (mItems.removeOne, the layer walk, the anchor
    // walk), so clearing or tearing down a plot with n items is O(n²). Batch the layer removal on
    // the leaving path if clearing plots with thousands of items becomes hot.
    // One scope for the whole list: no delivery runs between two removals, so a slot cannot see a
    // half-cleared set. Each item leaves at once and is freed after this call, the same way as in
    // removeItem, and the guarded copy skips one a slot already removed.
    const QCPEmissionScope scope;
    const QPointer<QCustomPlot> alive(this);
    int removed = 0;
    for (const QPointer<QCPItem>& item : guarded(mItems))
    {
        if (!alive)
            break; // a leave path's slot deleted this plot, and the rest of the items with it
        if (!item)
            continue;
        // One report per item removed, as removeItem makes: clearing a plot from inside a pass is
        // one removal per item, and each leaves at once like any other.
        qcp::detail::reportARemovalInsideAPass(*item, alive.data());
        if (detach(item.data(), true))
        {
            qcp::detail::retire(std::unique_ptr<QCPItem>(item.data()), alive.data());
            ++removed;
        }
    }
    return removed;
}

/*!
  Returns the number of currently existing items in the plot

  \see item
*/
int QCustomPlot::itemCount() const
{
    return mItems.size();
}

/*!
  Returns a list of the selected items. If no items are currently selected, the list is empty.

  \see setInteractions, QCPItem::setSelectable, QCPItem::setSelected
*/
QList<QCPItemOps<QCPItem>> QCustomPlot::selectedItems() const
{
    QList<QCPItemOps<QCPItem>> result;
    for (QCPItem* item : mItems)
    {
        if (item->selected())
            result.append(QCPItemOps<QCPItem>(item));
    }
    return result;
}

/*!
  Returns the item at the pixel position \a pos. Since it can capture all items, the
  return type is the abstract base class of all items, QCPItem.

  For details, and if you wish to specify a certain item type (e.g. QCPItemLine), see the
  template method itemAt<ItemType>()

  \see itemAt<ItemType>(), plottableAt, layoutElementAt
*/
qcp::HandleFor<QCPItem> QCustomPlot::itemAt(const QPointF& pos, bool onlySelectable) const
{
    return itemAt<QCPItem>(pos, onlySelectable);
}

/*!
  Returns whether this QCustomPlot contains the \a item.

  \see item
*/
bool QCustomPlot::hasItem(const QCPHandle<QCPItem>& item) const
{
    const qcp::HandleRead<QCPItem> read = item.read(nullptr, nullptr);
    return read.live() && mItems.contains(read.live());
}

/*!
  Returns the layer with the specified \a name. If there is no layer with the specified name, an
  empty handle is returned.

  Layer names are case-sensitive.

  \see addLayer, moveLayer, removeLayer
*/
QCPHandle<QCPLayer> QCustomPlot::layer(const QString& name) const
{
    for (QCPLayer* layer : mLayers)
    {
        if (layer->name() == name)
            return QCPHandle<QCPLayer>(layer);
    }
    return {};
}

/*! \overload

  Returns the layer by \a index. If the index is invalid, an empty handle is returned.

  \see addLayer, moveLayer, removeLayer
*/
QCPHandle<QCPLayer> QCustomPlot::layer(int index) const
{
    if (index >= 0 && index < mLayers.size())
    {
        return QCPHandle<QCPLayer>(mLayers.at(index));
    }
    else
    {
        qDebug() << Q_FUNC_INFO << "index out of bounds:" << index;
        return {};
    }
}

/*!
  Returns the layer that is set as current layer (see \ref setCurrentLayer).
*/
QCPHandle<QCPLayer> QCustomPlot::currentLayer() const
{
    return mCurrentLayer;
}

/*!
  Sets the layer with the specified \a name to be the current layer. All layerables (\ref
  QCPLayerable), e.g. plottables and items, are created on the current layer, except items: they
  default to the "annotations" layer (see \ref QCPItem).

  A name this plot does not know is reported as misuse; the current layer stays.

  Layer names are case-sensitive.

  \see addLayer, moveLayer, removeLayer, QCPLayerable::setLayer
*/
void QCustomPlot::setCurrentLayer(const QString& name)
{
    if (isBeingDestroyed())
        return;
    if (const QCPHandle<QCPLayer> newCurrentLayer = layer(name))
        setCurrentLayer(newCurrentLayer);
    else
        qcp::reportMisuse(Q_FUNC_INFO, "no layer of that name in the plot");
}

/*! \overload

  Sets the provided \a layer to be the current layer.

  A layer of another plot is reported as misuse; the current layer stays.

  \see addLayer, moveLayer, removeLayer
*/
void QCustomPlot::setCurrentLayer(const QCPHandle<QCPLayer>& layer)
{
    if (qcp::detail::goingAway(this))
        return;
    const auto read = layer.read(nullptr, "the layer handle is dead");
    if (read.refused())
        return;
    setCurrentLayerRaw(read.live());
}

void QCustomPlot::setCurrentLayerRaw(QCPLayer* layer)
{
    if (isBeingDestroyed())
        return;
    // A layer whose destructor started has already left this plot's list: its own teardown asking
    // for it again is not a mistake (see removeLayer).
    if (qcp::detail::goingAway(layer))
        return;
    if (!mLayers.contains(layer))
    {
        qcp::reportMisuse(Q_FUNC_INFO, "the layer is not a layer of this plot");
        return;
    }

    if (layer == mCurrentLayer)
        return;
    mCurrentLayer = layer;
    qcpEmit(this, this, &QCustomPlot::currentLayerChanged, layer);
}

/*!
  Returns the number of currently existing layers in the plot

  \see layer, addLayer
*/
int QCustomPlot::layerCount() const
{
    return mLayers.size();
}

/*!
  Adds a new layer to this QCustomPlot instance. The new layer will have the name \a name, which
  must be unique. Depending on \a insertMode, it is positioned either below or above \a otherLayer.

  Returns the new layer, or an empty handle when \a otherLayer is not a layer of this plot or a
  layer named \a name already exists. Either of those is reported as misuse.

  If \a otherLayer is 0, the highest layer in the QCustomPlot will be used.

  For an explanation of what layers are in QCustomPlot, see the documentation of \ref QCPLayer.

  \see layer, moveLayer, removeLayer
*/
QCPHandle<QCPLayer> QCustomPlot::addLayer(const QString& name,
                                          const QCPHandle<QCPLayer>& otherLayer,
                                          QCustomPlot::LayerInsertMode insertMode)
{
    if (isBeingDestroyed())
        return {};
    const qcp::HandleRead<QCPLayer> otherRead =
        otherLayer.read(nullptr, "the layer handle is dead");
    if (otherRead.refused())
        return {};
    // A plain delete can remove every layer (removeLayer keeps one): the new one is then the only one.
    const bool onlyLayer = mLayers.isEmpty();
    QCPLayer* below = otherRead.live();
    // A layer on its way out has left the list and names no position: it is taken as none, quietly.
    if (below && qcp::detail::goingAway(below))
        below = nullptr;
    if (!below && !onlyLayer)
        below = mLayers.last();
    if (!onlyLayer && !mLayers.contains(below))
        QCP_CHECK_OR_RETURN(false, "the other layer is not a layer of this plot", {});
    if (layer(name))
        QCP_CHECK_OR_RETURN(false, "a layer with that name already exists", {});

    QCPLayer* newLayer = new QCPLayer(this, name);
    mLayers.insert(onlyLayer ? 0 : below->index() + (insertMode == limAbove ? 1 : 0), newLayer);
    updateLayerIndices();
    setupPaintBuffers(); // associates new layer with the appropriate paint buffer
    // Buffers are matched to layers by index, so inserting a layer shifts later layers onto
    // buffers that still hold another layer's pixels: repaint them all instead of compositing
    // stale content.
    for (auto& buffer : std::as_const(mPaintBuffers))
        buffer->setInvalidated();
    return QCPHandle<QCPLayer>(newLayer);
}

/*!
  Removes the specified \a layer. A layer of another plot, or the plot's last layer, is reported
  as misuse and stays.

  All layerables (e.g. plottables and items) on the removed layer will be moved to the layer below
  \a layer. If \a layer is the bottom layer, the layerables are moved to the layer above. In both
  cases, the total rendering order of all layerables in the QCustomPlot is preserved.

  If \a layer is the current layer (\ref setCurrentLayer), the layer below (or above, if bottom
  layer) becomes the new current layer.

  The layer leaves at once and is freed later, like every other removal: a slot it runs finds it
  gone from the plot, its handle reads GoingAway, and \ref QObject::destroyed fires when the event
  loop frees it.

  It is not possible to remove the last layer of the plot.

  \see layer, addLayer, moveLayer, takeLayer
*/
void QCustomPlot::removeLayer(const QCPHandle<QCPLayer>& layer)
{
    // The quiet answers come first: the layer on its way out, and the plot's own teardown, which
    // deletes every layer anyway (see QCPTeardown).
    if (qcp::detail::goingAway(this))
        return;
    QCPLayer* const removed = layer.read("no layer given", "the layer handle is dead").live();
    if (!removed)
        return;
    QCP_CHECK_OR_RETURN(mLayers.contains(removed), "the layer is not a layer of this plot");
    QCP_CHECK_OR_RETURN(mLayers.size() >= 2, "can't remove the plot's last layer");

    // The take runs the unlisting, and a slot there may delete this plot: takeAndRetire() guards it.
    qcp::detail::takeAndRetire(removed, [this, removed] { return takeLayer(removed); }, this);
}

/*! \internal

  Takes \a layer out of the plot without freeing it: it is marked retired first (a slot the
  unlisting runs must find it gone), its layerables go to the neighbouring layer, and it leaves
  the plot that would otherwise name it. Null if \a layer is not this plot's, or is its last.
*/
std::unique_ptr<QCPLayer> QCustomPlot::takeLayer(QCPLayer* layer)
{
    if (!layer || !mLayers.contains(layer) || mLayers.size() < 2)
        return {};
    // The caller holds the plot's scope (see takeAndRetire): the currentLayerChanged slot waits until
    // this layer has been retired.
    qcp::detail::markRetired(*layer);
    unlistLayer(layer);
    layer->setParent(nullptr);
    layer->mParentPlot = nullptr;
    if (!isBeingDestroyed())
        qcpEmit(this, this, &QCustomPlot::layerRemoved, layer);
    return std::unique_ptr<QCPLayer>(layer);
}

void QCustomPlot::unlistLayer(QCPLayer* layer)
{
    // Children go to the layer below (above, for the bottom layer), keeping the total rendering
    // order. The last layer has no neighbour: ~QCPLayer detaches its children.
    const int removedIndex = layer->index();
    const bool isFirstLayer = removedIndex == 0;
    QCPLayer* targetLayer = mLayers.size() < 2
        ? nullptr
        : mLayers.at(isFirstLayer ? removedIndex + 1 : removedIndex - 1);
    if (targetLayer)
    {
        QList<QCPLayerable*> children = layer->childrenRaw();
        if (isFirstLayer) // prepend in reverse order (such that relative order stays the same)
            std::reverse(children.begin(), children.end());
        for (QCPLayerable* child : children)
            child->moveToLayer(targetLayer, isFirstLayer);
    }

    if (layer == mCurrentLayer)
    {
        mCurrentLayer = targetLayer;
        qcpEmit(this, this, &QCustomPlot::currentLayerChanged, targetLayer);
    }

    if (QSharedPointer<QCPAbstractPaintBuffer> pb = layer->mPaintBuffer.toStrongRef())
        pb->setInvalidated();

    // Later replots and renders must never dereference the stale QCPLayer* keys.
    delete mPlottableRhiLayers.take(layer);
    delete mScatterRhiLayers.take(layer);
    mLayers.removeOne(layer);
    updateLayerIndices();
}

/*!
  Moves the specified \a layer either above or below \a otherLayer. Whether it's placed above or
  below is controlled with \a insertMode.

  Returns true when the layer moved. A \a layer or \a otherLayer that is not one of this plot's is
  reported as misuse and leaves the stack as it was.

  \see layer, addLayer, moveLayer
*/
bool QCustomPlot::moveLayer(const QCPHandle<QCPLayer>& layer,
                            const QCPHandle<QCPLayer>& otherLayer,
                            QCustomPlot::LayerInsertMode insertMode)
{
    if (isBeingDestroyed())
        return false;
    QCPLayer* const layerTarget = layer.read("no layer given", "the layer handle is dead").live();
    if (!layerTarget)
        return false;
    QCPLayer* const otherTarget
        = otherLayer.read("no other layer given", "the other layer handle is dead").live();
    if (!otherTarget)
        return false;
    QCPLayer* moved = layerTarget;
    QCPLayer* other = otherTarget;
    // A dying layer is no layer of this plot any more: the quiet answer, as in removeLayer.
    if (qcp::detail::goingAway(moved) || qcp::detail::goingAway(other))
        return false;
    if (!mLayers.contains(moved))
        QCP_CHECK_OR_RETURN(false, "the layer is not a layer of this plot", false);
    if (!mLayers.contains(other))
        QCP_CHECK_OR_RETURN(false, "the other layer is not a layer of this plot", false);

    if (moved->index() > other->index())
        mLayers.move(moved->index(), other->index() + (insertMode == limAbove ? 1 : 0));
    else if (moved->index() < other->index())
        mLayers.move(moved->index(), other->index() + (insertMode == limAbove ? 0 : -1));

    // invalidate the paint buffers that are responsible for the layers:
    if (QSharedPointer<QCPAbstractPaintBuffer> pb = moved->mPaintBuffer.toStrongRef())
        pb->setInvalidated();
    if (QSharedPointer<QCPAbstractPaintBuffer> pb = other->mPaintBuffer.toStrongRef())
        pb->setInvalidated();

    updateLayerIndices();
    return true;
}

/*!
  Makes the plot layout a \a rows by \a columns grid of axis rects. \a options sets the shares and
  the stretch factors of the rows and columns.

  With \c shareX, the bottom x axis of every rect of a column follows the bottom rect's, linked
  without functions: one range, one scale and one rescale union for the column, and only the bottom
  rect shows its tick labels. \c shareY does the same for each row's left y axes, the leftmost rect
  being the source. Axis labels stay. A second call undoes the previous call's shares first: links
  removed, axes the share handed over linked back to the source they had, hidden tick labels shown.
  An axis the user relinked since the share is left as it is.

  The rects already in the grid stay in their cells as long as the cell is inside the new grid: in
  particular the default rect in cell (0, 0) keeps its plottables, items, colour scale, insets and
  the legend. A rect outside the new grid is removed with everything it owns - its plottables,
  items, colour scale and insets (and theirs) - the way QCPHandle::remove() removes a rect. Handles
  to it become empty and the legend loses the plottables' rows. A legend that sat in a dropped
  rect's inset moves back to the rect in cell (0, 0), at its default top-right placement, so the
  plot never loses it; a legend the user had taken out of every layout stays out. A legend inside a
  rect nested in a dropped rect is deleted with it, and \ref legend becomes null.

  Every column shares a left and a right edge and every row a top and a bottom edge, whether the
  axes are shared or not, so the data areas line up like matplotlib subplots (P-1). A second call
  undoes the previous grid's alignment groups and stretch factors before applying the new ones; a
  row or column whose stretch factor is missing from \a options is reset to 1 (M9).

  Refused with one misuse report and no change: a non-positive row or column count, more stretch
  factors than rows or columns, a stretch factor that is not finite and greater than zero, and a
  plot layout holding anything but axis rects in its cells (a title row from insertRow, a legend
  added to the main layout, a nested layout or a polar area), and a share that would replace or
  break a link through functions (an axis in other units following or followed by a shared axis) or
  turn a user's link round (a source already following its follower). The call does nothing, quietly,
  while the plot is being destroyed, and holds the signals its removals queue until it is done, so a
  slot cannot run in the middle of the walk. A call made while one is running (from a
  destroyed() slot of something it removes, say) is refused the same way: the grid it is building
  is half done.

  \see axisRect(int, int), axisRects, QCPAxisRectGridOptions
*/
void QCustomPlot::setAxisRectGrid(int rows, int columns, const QCPAxisRectGridOptions& options)
{
    if (isBeingDestroyed())
        return;
    const QCPEmissionScope scope;
    QCPLayoutGrid* layout = plotLayoutRaw(); // a user-deleted layout is made again
    QCP_CHECK_OR_RETURN(layout, "the plot has no layout", );
    if (!qcp::applyAxisRectGrid(*layout, rows, columns, options, mAxisRectGrid,
                                [this] { return createAxisRect(); }))
        return;
}

/*!
  Returns the number of axis rects in the plot.

  All axis rects can be accessed via QCustomPlot::axisRect().

  Initially, only one axis rect exists in the plot.

  \see axisRect, axisRects
*/
int QCustomPlot::axisRectCount() const
{
    return axisRectsRaw().size();
}

/*!
  Returns the axis rect with \a index.

  Initially, only one axis rect (with index 0) exists in the plot. If multiple axis rects were
  added, all of them may be accessed with this function in a linear fashion (even when they are
  nested in a layout hierarchy or inside other axis rects via QCPAxisRect::insetLayout).

  The rects are listed breadth-first in layout order: the cells of the plot layout first, in its
  fill order (row after row for a grid built by setAxisRectGrid(), which sets \ref
  QCPLayoutGrid::foColumnsFirst "foColumnsFirst"), then the rects nested in those cells, their
  inset layouts included, in the order their layouts list them. So in a grid, index 0 is the cell
  (0, 0).

  To address a cell of the plot layout grid by row and column, use axisRect(int, int).

  \see axisRectCount, axisRect(int, int), axisRects, QCPLayoutGrid::setFillOrder
*/
QCPAxisRect* QCustomPlot::firstAxisRect() const
{
    // Same breadth-first order as axisRects(), stopping at the first rect: allocating the full list
    // per item dominated the add benchmark.
    QQueue<QCPLayoutElement*> queue;
    if (mPlotLayout)
        queue.enqueue(mPlotLayout);
    while (!queue.isEmpty())
    {
        QCPLayoutElement* element = queue.dequeue();
        for (QCPLayoutElement* child : element->elementsRaw(false))
        {
            if (!child)
                continue;
            if (auto* rect = qobject_cast<QCPAxisRect*>(child))
                return rect;
            queue.enqueue(child);
        }
    }
    return nullptr;
}

qcp::HandleFor<QCPAxisRect> QCustomPlot::axisRect(int index) const
{
    // The default index is asked per created item position: walk to the first rect only.
    if (index == 0)
    {
        QCPAxisRect* first = firstAxisRect();
        if (!first)
            qDebug() << Q_FUNC_INFO << "invalid axis rect index" << index;
        return qcp::HandleFor<QCPAxisRect>(first);
    }
    const QList<QCPAxisRect*> rectList = axisRectsRaw();
    if (index >= 0 && index < rectList.size())
    {
        return qcp::HandleFor<QCPAxisRect>(rectList.at(index));
    }
    else
    {
        qDebug() << Q_FUNC_INFO << "invalid axis rect index" << index;
        return {};
    }
}

/*!
  Returns the axis rect in \a row and \a column of the plot layout grid, normally built by
  setAxisRectGrid().

  A cell outside the layout, or a cell that holds another layout element, is misuse (one report) and
  returns an empty handle.

  \see setAxisRectGrid, axisRect(int), axisRects
*/
qcp::HandleFor<QCPAxisRect> QCustomPlot::axisRect(int row, int column) const
{
    QCP_CHECK_OR_RETURN(row >= 0 && column >= 0, "a grid cell needs a non-negative row and column",
                        { });
    if (mPlotLayout && mPlotLayout->hasElement(row, column))
        if (auto* rect = qobject_cast<QCPAxisRect*>(mPlotLayout->element(row, column).get()))
            return qcp::HandleFor<QCPAxisRect>(rect);
    QCP_CHECK_OR_RETURN(false, "there is no axis rect in that grid cell", { });
}

/*!
  Returns all axis rects in the plot, breadth-first in layout order: the cells of the plot layout
  first, in its fill order (row after row for a grid built by setAxisRectGrid(), which sets \ref
  QCPLayoutGrid::foColumnsFirst "foColumnsFirst"), then the rects nested in those cells, their
  inset layouts included, in the order their layouts list them.

  \see axisRectCount, axisRect, axisRect(int, int), QCPLayoutGrid::setFillOrder
*/
QList<qcp::HandleFor<QCPAxisRect>> QCustomPlot::axisRects() const
{
    QList<qcp::HandleFor<QCPAxisRect>> result;
    const QList<QCPAxisRect*> rawRects = axisRectsRaw();
    result.reserve(rawRects.size());
    for (QCPAxisRect* rect : rawRects)
        result.append(qcp::HandleFor<QCPAxisRect>(rect));
    return result;
}

/*! \internal

  The same list as axisRects(), raw: the library's loops read this one (K8).
*/
QList<QCPAxisRect*> QCustomPlot::axisRectsRaw() const
{
    QList<QCPAxisRect*> result;
    for (QCPArea* area : areasRaw())
        if (QCPAxisRect* rect = qobject_cast<QCPAxisRect*>(area))
            result.append(rect);
    return result;
}

QList<QCPHandle<QCPArea>> QCustomPlot::areas() const
{
    QList<QCPHandle<QCPArea>> result;
    const QList<QCPArea*> rawAreas = areasRaw();
    result.reserve(rawAreas.size());
    for (QCPArea* area : rawAreas)
        result.append(QCPHandle<QCPArea>(area));
    return result;
}

/*! \internal

  The same list as areas(), raw: axisRectsRaw() and the library's loops read this one (K8).
*/
QList<QCPArea*> QCustomPlot::areasRaw() const
{
    QList<QCPArea*> result;
    QQueue<QCPLayoutElement*> elementQueue;
    if (mPlotLayout)
        elementQueue.enqueue(mPlotLayout);

    // Breadth-first: the layout's own cells first, in the fill order, then the rects nested in them
    // (insets, nested layouts), in layout order (M1, P-7).
    while (!elementQueue.isEmpty())
    {
        for (QCPLayoutElement* element : elementQueue.dequeue()->elementsRaw(false))
        {
            if (element)
            {
                elementQueue.enqueue(element);
                if (QCPArea* area = qobject_cast<QCPArea*>(element))
                    result.append(area);
            }
        }
    }

    return result;
}

/*!
  Returns the area \a pos falls in: the deepest area among the layout elements at that pixel, so a
  rect inside a grid of the plot layout answers, not the layout. An empty handle where no area is.

  \see layoutElementAt, axisRectAt
*/
QCPHandle<QCPArea> QCustomPlot::areaAt(const QPointF& pos) const
{
    return QCPHandle<QCPArea>(areaAtRaw(pos));
}

/*! \internal

  areaAt() raw: the mouse handlers and the selection code read this one (K8).
*/
QCPArea* QCustomPlot::areaAtRaw(const QPointF& pos) const
{
    for (QCPLayoutElement* element = layoutElementAtRaw(pos); element; element = element->layout())
        if (QCPArea* area = qobject_cast<QCPArea*>(element))
            return area;
    return nullptr;
}

/*!
  Returns the layout element at pixel position \a pos. If there is no element at that position,
  returns an empty handle.

  Only visible elements are used. If \ref QCPLayoutElement::setVisible on the element itself or on
  any of its parent elements is set to false, it will not be considered.

  \see itemAt, plottableAt
*/
QCPHandle<QCPLayoutElement> QCustomPlot::layoutElementAt(const QPointF& pos) const
{
    return QCPHandle<QCPLayoutElement>(layoutElementAtRaw(pos));
}

/*! \internal

  layoutElementAt() raw: the hit tests, mouse handlers and the library's loops read this one (K8).
*/
QCPLayoutElement* QCustomPlot::layoutElementAtRaw(const QPointF& pos) const
{
    QCPLayoutElement* currentElement = mPlotLayout;
    bool searchSubElements = true;
    while (searchSubElements && currentElement)
    {
        searchSubElements = false;
        for (QCPLayoutElement* subElement : currentElement->elementsRaw(false))
        {
            if (subElement && subElement->realVisibility()
                && subElement->selectTest(pos, false) >= 0)
            {
                currentElement = subElement;
                searchSubElements = true;
                break;
            }
        }
    }
    return currentElement;
}

/*!
  Returns the layout element of type \ref QCPAxisRect at pixel position \a pos. This method ignores
  other layout elements even if they are visually in front of the axis rect (e.g. a \ref
  QCPLegend). If there is no axis rect at that position, returns an empty handle.

  Only visible axis rects are used. If \ref QCPLayoutElement::setVisible on the axis rect itself or
  on any of its parent elements is set to false, it will not be considered.

  \see layoutElementAt
*/
qcp::HandleFor<QCPAxisRect> QCustomPlot::axisRectAt(const QPointF& pos) const
{
    return qcp::HandleFor<QCPAxisRect>(axisRectAtRaw(pos));
}

/*! \internal

  axisRectAt() raw: the mouse handlers read this one (K8).
*/
QCPAxisRect* QCustomPlot::axisRectAtRaw(const QPointF& pos) const
{
    for (QCPLayoutElement* el = layoutElementAtRaw(pos); el; el = el->layout())
    {
        if (auto* ar = qobject_cast<QCPAxisRect*>(el))
            return ar;
    }
    return nullptr;
}

/*!
  Returns the axes that currently have selected parts, i.e. whose selection state is not \ref
  QCPAxis::spNone.

  \see selectedPlottables, selectedLegends, setInteractions, QCPAxis::setSelectedParts,
  QCPAxis::setSelectableParts
*/
QList<qcp::HandleFor<QCPAxis>> QCustomPlot::selectedAxes() const
{
    QList<qcp::HandleFor<QCPAxis>> result;
    for (QCPAxisRect* rect : axisRectsRaw())
        for (QCPAxis* axis : rect->axes())
            if (axis->selectedParts() != QCPAxis::spNone)
                result.append(qcp::HandleFor<QCPAxis>(axis));
    return result;
}

/*!
  Returns the legends that currently have selected parts, i.e. whose selection state is not \ref
  QCPLegend::spNone.

  \see selectedPlottables, selectedAxes, setInteractions, QCPLegend::setSelectedParts,
  QCPLegend::setSelectableParts, QCPLegend::selectedItems
*/
QList<QCPLegendOps<QCPLegend>> QCustomPlot::selectedLegends() const
{
    QList<QCPLegendOps<QCPLegend>> result;

    QStack<QCPLayoutElement*> elementStack;
    if (mPlotLayout)
        elementStack.push(mPlotLayout);

    while (!elementStack.isEmpty())
    {
        for (QCPLayoutElement* subElement : elementStack.pop()->elementsRaw(false))
        {
            if (subElement)
            {
                elementStack.push(subElement);
                if (QCPLegend* leg = qobject_cast<QCPLegend*>(subElement))
                {
                    if (leg->selectedParts() != QCPLegend::spNone)
                        result.append(QCPLegendOps<QCPLegend>(leg));
                }
            }
        }
    }

    return result;
}

/*! \internal

  The layerables a deselect pass must visit, guarded because a selectionChanged slot may delete any
  of them. Only those that may be selected: guarding all of them was most of a click with thousands
  of items.

  simplify: still one virtual call per child, ~15 us per click at 10 000 items; a plot-wide set of
  selected layerables is the upgrade if clicks over 100 000 items matter.
*/
QList<QPointer<QCPLayerable>>
QCustomPlot::guardedSelectedLayerables(const QList<QCPLayer*>& layers,
                                       const QCPLayerable* kept) const
{
    QList<QPointer<QCPLayerable>> result;
    for (QCPLayer* layer : layers)
        for (QCPLayerable* layerable : layer->childrenRaw())
            if (layerable != kept && layerable->mayBeSelected())
                result.append(layerable);
    return result;
}

/*!
  Deselects all layerables (plottables, items, axes, legends,...) of the QCustomPlot.

  Since calling this function is not a user interaction, this does not emit the \ref
  selectionChangedByUser signal. The individual selectionChanged signals are emitted though, if the
  objects were previously selected.

  \see setInteractions, selectedPlottables, selectedItems, selectedAxes, selectedLegends
*/
void QCustomPlot::deselectAll()
{
    for (const auto& layerable : guardedSelectedLayerables(mLayers))
        if (layerable)
            layerable->deselectEvent(nullptr);
}

/*! \internal

  Sends a deselectEvent to every layerable but \a kept whose selection category is enabled in the
  interactions. Returns whether any selection changed.
*/
bool QCustomPlot::deselectAllExcept(const QCPLayerable* kept)
{
    bool changed = false;
    for (const auto& layerable : guardedSelectedLayerables(mLayers, kept))
    {
        if (layerable
            && mInteractions.testFlag(layerable->selectionCategory()))
        {
            bool selChanged = false;
            layerable->deselectEvent(&selChanged);
            changed |= selChanged;
        }
    }
    return changed;
}

/*!
  Causes a complete replot into the internal paint buffer(s). Finally, the widget surface is
  refreshed with the new buffer contents. This is the method that must be called to make changes to
  the plot, e.g. on the axis ranges or data points of graphs, visible.

  The parameter \a refreshPriority can be used to fine-tune the timing of the replot. For example
  if your application calls \ref replot very quickly in succession (e.g. multiple independent
  functions change some aspects of the plot and each wants to make sure the change gets replotted),
  it is advisable to set \a refreshPriority to \ref QCustomPlot::rpQueuedReplot. This way, the
  actual replotting is deferred to the next event loop iteration. Multiple successive calls of \ref
  replot with this priority will only cause a single replot, avoiding redundant replots and
  improving performance.

  Under a few circumstances, QCustomPlot causes a replot by itself. Those are resize events of the
  QCustomPlot widget and user interactions (object selection and range dragging/zooming).

  Before the replot happens, the signal \ref beforeReplot is emitted. After the replot, \ref
  afterReplot is delivered when the outermost NeoQCP call returns (\ref deliver). It is safe to mutually connect the replot slot
  with any of those signals on two QCustomPlots to make them replot synchronously, it won't cause
  an infinite recursion.

  If a layer is in mode \ref QCPLayer::lmBuffered (\ref QCPLayer::setMode), it is also possible to
  replot only that specific layer via \ref QCPLayer::replot. See the documentation there for
  details.

  \see replotTime
*/
void QCustomPlot::requestDataSwap()
{
    // Leading-edge window: later requests ride along instead of restarting the
    // timer, so the swap latency is bounded by one window under streaming data.
    if (!mDataSwapTimer.isActive())
    {
        mDataSwapTimer.start(mDataSwapDebounceMs);
        mDataSwapRequested.start();
    }
}

void QCustomPlot::setDataSwapDebounceMs(int ms)
{
    if (qMax(0, ms) == mDataSwapDebounceMs)
        return;
    mDataSwapDebounceMs = qMax(0, ms);
    qcpEmit(this, this, &QCustomPlot::dataSwapDebounceMsChanged, mDataSwapDebounceMs);
}

void QCustomPlot::setDataSwapMaxWaitMs(int ms)
{
    if (qMax(0, ms) == mDataSwapMaxWaitMs)
        return;
    mDataSwapMaxWaitMs = qMax(0, ms);
    qcpEmit(this, this, &QCustomPlot::dataSwapMaxWaitMsChanged, mDataSwapMaxWaitMs);
}

void QCustomPlot::commitPendingData()
{
    // Swapping mid-pan costs one full repaint in the middle of a drag; wait for
    // the view to be still for one window, but never longer than the cap so an
    // auto-scrolling plot still gets its data.
    const bool panning = mLastTranslation.isValid()
        && mLastTranslation.elapsed() < mDataSwapDebounceMs;
    const bool capped = mDataSwapRequested.elapsed() >= mDataSwapMaxWaitMs;
    if (panning && !capped)
    {
        mDataSwapTimer.start(mDataSwapDebounceMs);
        return;
    }

    if (commitEveryPendingSource())
        replot(QCustomPlot::rpQueuedReplot);
}

bool QCustomPlot::commitEveryPendingSource()
{
    // A commit's busyChanged slot may remove plottables: walk a snapshot, skip the gone ones.
    bool committed = false;
    const QList<QPointer<QCPPlottable>> plottables(mPlottables.cbegin(), mPlottables.cend());
    for (const auto& plottable : plottables)
        if (plottable)
            committed |= plottable->commitPendingData();
    return committed;
}

void QCustomPlot::requestRepaint()
{
    if (isBeingDestroyed())
        return;
    if (mReplotting)
        mRepaintAskedDuringReplot = true;
    else
        scheduleRepaint();
}

// Refuses during a replot: the end of that replot reschedules what was marked after its draw.
void QCustomPlot::scheduleRepaint()
{
    if (isBeingDestroyed() || mReplotting || mReplotQueued)
        return;
    if (replotDeferredWhileHidden())
    {
        mReplotSkippedWhileHidden = true;
        return;
    }
    mReplotQueued = true;
    // A synchronous replot() in between already drew it, and a later request posts its own timer:
    // only the latest request's timer replots.
    const quint64 ticket = ++mRepaintTicket;
    QTimer::singleShot(0, this, [this, ticket] {
        if (mReplotQueued && ticket == mRepaintTicket)
            replot();
    });
}

// Exports draw the model directly (draw() lays out first), so the screen's queued repaint is not
// needed: it would draw a second time, at the widget's size. The screen catches up next turn.
void QCustomPlot::settle()
{
    const QCPEmissionScope scope;
    if (isBeingDestroyed() || mReplotting)
        return;
    if (mThemeDirty) // a theme change waits for the event loop; settling means the new picture
    {
        mThemeDirty = false;
        applyTheme();
    }
    keepNotificationLayerOnTop();
    if (mDataSwapTimer.isActive())
    {
        mDataSwapTimer.stop();
        if (commitEveryPendingSource())
            scheduleRepaint();
    }
}

void QCustomPlot::keepNotificationLayerOnTop()
{
    if (!mOverlay)
        return;
    if (QCPLayer* notifLayer = layer(QLatin1String("notification"));
        notifLayer && notifLayer != mLayers.last())
    {
        mLayers.removeOne(notifLayer);
        mLayers.append(notifLayer);
        updateLayerIndices();
    }
}

bool QCustomPlot::replotDeferredWhileHidden() const
{
    return mSkipReplotsWhenHidden && mWasShown && !isVisible();
}

// Flags are cleared at the end of a replot, so a layer marked after it was drawn is marked again.
bool QCustomPlot::remarkLayersDirtiedAfterDraw()
{
    bool any = false;
    for (auto* layer : std::as_const(mLayers))
    {
        if (!layer->dirtiedAfterDraw())
            continue;
        if (auto pb = layer->mPaintBuffer.toStrongRef())
            pb->setInvalidated();
        any = true;
    }
    return any;
}

void QCustomPlot::deliver(QObject* sender, std::function<void()> emission)
{
    if (QCPEmissionQueue* queue = holdingQueue())
        queue->push(this, sender, std::move(emission));
    else
        emission();
}

void QCustomPlot::replot(QCustomPlot::RefreshPriority refreshPriority)
{
    PROFILE_HERE;
    const QCPEmissionScope scope;
    if (isBeingDestroyed())
        return;
    if (refreshPriority == QCustomPlot::rpQueuedReplot)
        return requestRepaint();

    if (mReplotting || mDeliveringReplotSignal) // a replot signal's slot calls replot
        return;

    if (replotDeferredWhileHidden())
    {
        // Defer all painting to the next show: showEvent() replots, since a show at the same
        // size (a tab switch, a sleep) does not run initialize(). Buffer dirty/invalidated
        // flags are intentionally left untouched. Never-shown widgets fall through: classic
        // behavior, required for offscreen rendering.
        mReplotQueued = false;
        mReplotSkippedWhileHidden = true;
        return;
    }

    mReplotQueued = false;
    syncViewportToWidgetSize();
    if (!emitReplotSignal(&QCustomPlot::beforeReplot))
        return;
    mReplotting = true;
    mRepaintAskedDuringReplot = false;
    keepNotificationLayerOnTop();

    QElapsedTimer replotTimer;
    replotTimer.start();

    // After the beforeReplot slot, whose data and ranges win, and before the draw, which paints
    // what the fit dirties: a range it moves is no reason for a second replot.
    fitAutoscalingAxes();
    mRepaintAskedDuringReplot = false;

    const QPointer<QCustomPlot> alive(this);
    updateLayout();
    if (!alive)
        return;
    // An empty plot has nothing to draw, and a zero-sized buffer is not a paint device.
    if (!size().isEmpty())
    {
        // The whole paint is one pass: a layer, a plottable or an item removed from a draw override
        // leaves its lists at once and is reported, so every list this frame walks is a snapshot
        // (see qcp::detail::PassScope).
        const qcp::detail::PassScope pass(this);
        ensureAtLeastOneBufferDirty();
        // draw all layered objects (grid, axes, plottables, items, legend,...) into their buffers:
        setupPaintBuffers();
        for (auto it = mPlottableRhiLayers.begin(); it != mPlottableRhiLayers.end(); ++it)
        {
            QCPLayer* layer = it.key();
            auto pb = layer->mPaintBuffer.toStrongRef();
            if (!pb || !pb->contentDirty())
                continue;
            if (layer->canSkipRepaintForTranslation())
            {
                // Paint buffer skipped (compositor shifts old texture).
                // PRL geometry is unchanged — update per-draw offsets
                // to match the current pixel offset.
                QPointF offset = layer->pixelOffset();
                it.value()->setAllOffsets(static_cast<float>(offset.x()),
                                          static_cast<float>(offset.y()));
            }
            else
            {
                it.value()->clear();
            }
        }
        for (auto it = mScatterRhiLayers.begin(); it != mScatterRhiLayers.end(); ++it)
        {
            QCPLayer* layer = it.key();
            auto pb = layer->mPaintBuffer.toStrongRef();
            if (!pb || !pb->contentDirty())
                continue;
            if (layer->canSkipRepaintForTranslation())
            {
                QPointF offset = layer->pixelOffset();
                it.value()->setAllOffsets(static_cast<float>(offset.x()),
                                          static_cast<float>(offset.y()));
            }
            else
            {
                it.value()->clear();
            }
        }
        // One frame for the layer paints below: an everyFrame() recording is rebuilt once for it, and
        // the queries made while painting it read what it built.
        mFrameEpoch = qcp::nextFrameEpoch();
        bool translated = false;
        // A snapshot: a draw override may remove a layer, and the one after it is the next to paint.
        const QList<QCPLayer*> layers = mLayers;
        for (QCPLayer* const layer : layers)
        {
            // A draw may delete the plot, which frees every layer: the snapshot keeps its own
            // buffer alive, and this is the last turn that may run.
            if (!alive)
                return;
            if (!mLayers.contains(layer))
                continue; // removed by a draw of an earlier layer: it is retired, not painted again
            // Drawn, translated or kept as it is: this replot has dealt with every mark made so far.
            layer->mDrawnGeneration = mPaintGeneration;
            if (QSharedPointer<QCPAbstractPaintBuffer> pb = layer->mPaintBuffer.toStrongRef();
                pb && pb->contentDirty())
            {
                if (layer->canSkipRepaintForTranslation())
                    translated = true;
                else
                    layer->drawToPaintBuffer();
            }
        }
        if (translated)
            mLastTranslation.start();
        for (auto& buffer : mPaintBuffers)
        {
            buffer->setInvalidated(false);
            buffer->setContentDirty(false);
        }
    }
    // A draw override may have deleted the plot: the paint's pass is closed, and nothing below
    // writes to a plot that went with it.
    if (!alive)
        return;
    // QRhiWidget rendering is compositor-driven; always use update() to schedule the next frame.
    // repaint() would attempt a synchronous paint which is not compatible with QRhiWidget.
    update();

    mReplotTime = replotTimer.nsecsElapsed() * 1e-6;

    if (!qFuzzyIsNull(mReplotTimeAverage))
        mReplotTimeAverage = mReplotTimeAverage * 0.9
            + mReplotTime
                * 0.1; // exponential moving average with a time constant of 10 last replots
    else
        mReplotTimeAverage
            = mReplotTime; // no previous replots to average with, so initialize with replot time

    const bool asked = std::exchange(mRepaintAskedDuringReplot, false);
    const bool dirtied = remarkLayersDirtiedAfterDraw();
    deliver(this,
            [this]
            {
                if (!emitReplotSignal(&QCustomPlot::afterReplot))
                    return;
            });
    mReplotting = false;
    if (asked || dirtied)
        scheduleRepaint();
}

// Returns false when a slot deleted the plot.
bool QCustomPlot::emitReplotSignal(void (QCustomPlot::*signal)())
{
    const QPointer<QCustomPlot> alive(this);
    const bool outer = std::exchange(mDeliveringReplotSignal, true);
    (this->*signal)();
    if (!alive)
        return false;
    mDeliveringReplotSignal = outer;
    return true;
}

/*!
  Returns the time in milliseconds that the last replot took. If \a average is set to true, an
  exponential moving average over the last couple of replots is returned.

  \see replot
*/
double QCustomPlot::replotTime(bool average) const
{
    return average ? mReplotTimeAverage : mReplotTime;
}

/*!
  Rescales the axes such that all plottables (like graphs) in the plot are fully visible.

  Only the plottables whose visibility is set to true (QCPLayerable::setVisible) are used, as the
  fit every replot makes does; pass \a onlyVisiblePlottables false to include the hidden ones.

  Each axis leaves its own rescaleMargin() blank on each side of what it fits.

  \see QCPPlottable::rescaleAxes, QCPAxis::rescale, QCPAxisBase::setRescaleMargin
*/
void QCustomPlot::rescaleAxes(bool onlyVisiblePlottables)
{
    rescaleAxesWith(onlyVisiblePlottables, std::nullopt);
}

/*! \overload

  Same as above, but with \a margin of the fitted span left blank on each side of every axis of this
  call, whatever their rescaleMargin(): one fit that does not depend on the axes' properties. \a
  margin is no property, so a later rescaleAxes() is not affected.

  \see QCPAxisBase::rescale
*/
void QCustomPlot::rescaleAxes(bool onlyVisiblePlottables, double margin)
{
    rescaleAxesWith(onlyVisiblePlottables, margin);
}

void QCustomPlot::rescaleAxesWith(bool onlyVisiblePlottables, std::optional<double> margin)
{
    // One report for the call, not one per axis: the axes' own rescale() would report it again.
    QCP_CHECK_OR_RETURN(!margin || qcp::validRescaleMargin(*margin),
                        "a rescale margin is a fraction: finite and not negative", );
    const QCPEmissionScope scope;
    const QList<QPointer<QCPAxisBase>> axes = allAxes();

    // An identity follower is fitted with its source, once per link (decision 13), unless the source
    // is outside the layout (a rect taken out and still held): then the follower fits the link.
    const auto walked = [&](const QCPAxisBase* source)
    {
        return std::any_of(axes.cbegin(), axes.cend(),
                           [source](const QPointer<QCPAxisBase>& a) { return a.data() == source; });
    };
    for (const auto& axis : axes)
        if (axis && !(axis->isIdentityFollower() && walked(axis->doLinkSource())))
            // a rangeChanged slot may delete the others
            axis->rescale(onlyVisiblePlottables, margin.value_or(axis->receivingMargin()));
}

QList<QPointer<QCPAxisBase>> QCustomPlot::allAxes() const
{
    QList<QPointer<QCPAxisBase>> axes;
    for (QCPArea* area : areasRaw())
        axes << guarded(qcp::pointers(area->allAxes()));
    return axes;
}

void QCustomPlot::fitAutoscalingAxes()
{
    // Only the axis that owns a range fits: a follower shows its source's range and its source's
    // answer, and rescale() already fits a source with the data of every identity follower.
    for (const auto& axis : allAxes())
    {
        if (!axis || !axis->autoscale() || axis->doLinkSource() || axis->fitIsCurrent())
            continue;
        axis->fitData(true, axis->receivingMargin());
        if (axis) // a rangeChanged slot may delete it
            axis->markFitCurrent();
    } // a rangeChanged slot may delete the other axes
}

/*!
  Saves a PDF with the vectorized plot to the file \a fileName. The axis ratio as well as the scale
  of texts and lines will be derived from the specified \a width and \a height. This means, the
  output will look like the normal on-screen output of a QCustomPlot widget with the corresponding
  pixel width and height. If either \a width or \a height is zero, the exported image will have the
  same dimensions as the QCustomPlot widget currently has.

  Setting \a exportPen to \ref QCP::epNoCosmetic allows to disable the use of cosmetic pens when
  drawing to the PDF file. Cosmetic pens are pens with numerical width 0, which are always drawn as
  a one pixel wide line, no matter what zoom factor is set in the PDF-Viewer. For more information
  about cosmetic pens, see the QPainter and QPen documentation.

  The objects of the plot will appear in the current selection state. If you don't want any
  selected objects to be painted in their selected look, deselect everything with \ref deselectAll
  before calling this function.

  Returns true on success.

  \warning
  \li If you plan on editing the exported PDF file with a vector graphics editor like Inkscape, it
  is advised to set \a exportPen to \ref QCP::epNoCosmetic to avoid losing those cosmetic lines
  (which might be quite many, because cosmetic pens are the default for e.g. axes and tick marks).
  \li If calling this function inside the constructor of the parent of the QCustomPlot widget
  (i.e. the MainWindow constructor, if QCustomPlot is inside the MainWindow), always provide
  explicit non-zero widths and heights. If you leave \a width or \a height as 0 (default), this
  function uses the current width and height of the QCustomPlot widget. However, in Qt, these
  aren't defined yet inside the constructor, so you would get an image that has strange
  widths/heights.

  \a pdfCreator and \a pdfTitle may be used to set the according metadata fields in the resulting
  PDF file.

  \note On Android systems, this method does nothing and issues an according qDebug warning
  message. This is also the case if for other reasons the define flag \c QT_NO_PRINTER is set.

  \see savePng, saveBmp, saveJpg, saveRastered
*/
bool QCustomPlot::savePdf([[maybe_unused]] const QString& fileName, [[maybe_unused]] int width,
                          [[maybe_unused]] int height, [[maybe_unused]] QCP::ExportPen exportPen,
                          [[maybe_unused]] const QString& pdfCreator,
                          [[maybe_unused]] const QString& pdfTitle)
{
    bool success = false;
#ifdef QT_NO_PRINTER
    qDebug() << Q_FUNC_INFO
             << "Qt was built without printer support (QT_NO_PRINTER). PDF not created.";
#else
    const QCPEmissionScope scope;
    const QPointer<QCustomPlot> alive(this); // an afterLayout slot may delete the plot
    settle();
    if (!alive)
        return false;
    int newWidth, newHeight;
    if (width == 0 || height == 0)
    {
        newWidth = this->width();
        newHeight = this->height();
    }
    else
    {
        newWidth = width;
        newHeight = height;
    }

    QPrinter printer(QPrinter::ScreenResolution);
    printer.setOutputFileName(fileName);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setColorMode(QPrinter::Color);
    printer.printEngine()->setProperty(QPrintEngine::PPK_Creator, pdfCreator);
    printer.printEngine()->setProperty(QPrintEngine::PPK_DocumentName, pdfTitle);
    syncViewportToWidgetSize();
    QRect oldViewport = viewport();
    setViewport(QRect(0, 0, newWidth, newHeight));

    QPageLayout pageLayout;
    pageLayout.setMode(QPageLayout::FullPageMode);
    pageLayout.setOrientation(QPageLayout::Portrait);
    pageLayout.setMargins(QMarginsF(0, 0, 0, 0));
    pageLayout.setPageSize(
        QPageSize(viewport().size(), QPageSize::Point, QString(), QPageSize::ExactMatch));
    printer.setPageLayout(pageLayout);

    QCPPainter printpainter;
    if (printpainter.begin(&printer))
    {
        printpainter.setMode(QCPPainter::pmVectorized);
        printpainter.setMode(QCPPainter::pmNoCaching);
        printpainter.setMode(QCPPainter::pmNonCosmetic, exportPen == QCP::epNoCosmetic);
        printpainter.setWindow(mViewport);
        if (mBackgroundBrush.style() != Qt::NoBrush && mBackgroundBrush.color() != Qt::white
            && mBackgroundBrush.color() != Qt::transparent
            && mBackgroundBrush.color().alpha()
                > 0) // draw pdf background color if not white/transparent
            printpainter.fillRect(viewport(), mBackgroundBrush);
        draw(&printpainter);
        printpainter.end();
        success = alive;
    }
    if (alive)
        restoreViewportAfterExport(oldViewport);
#endif // QT_NO_PRINTER
    return success;
}

/*!
  Saves a PNG image file to \a fileName on disc. The output plot will have the dimensions \a width
  and \a height in pixels, multiplied by \a scale. If either \a width or \a height is zero, the
  current width and height of the QCustomPlot widget is used instead. Line widths and texts etc.
  are not scaled up when larger widths/heights are used. If you want that effect, use the \a scale
  parameter.

  For example, if you set both \a width and \a height to 100 and \a scale to 2, you will end up with
  an image file of size 200*200 in which all graphical elements are scaled up by factor 2 (line
  widths, texts, etc.). This scaling is not done by stretching a 100*100 image, the result will have
  full 200*200 pixel resolution.

  If you use a high scaling factor, it is recommended to enable antialiasing for all elements by
  temporarily setting \ref QCustomPlot::setAntialiasedElements to \ref QCP::aeAll as this allows
  QCustomPlot to place objects with sub-pixel accuracy.

  image compression can be controlled with the \a quality parameter which must be between 0 and 100
  or -1 to use the default setting.

  The \a resolution will be written to the image file header and has no direct consequence for the
  quality or the pixel size. However, if opening the image with a tool which respects the metadata,
  it will be able to scale the image to match either a given size in real units of length (inch,
  centimeters, etc.), or the target display DPI. You can specify in which units \a resolution is
  given, by setting \a resolutionUnit. The \a resolution is converted to the format's expected
  resolution unit internally.

  Returns true on success. If this function fails, most likely the PNG format isn't supported by
  the system, see Qt docs about QImageWriter::supportedImageFormats().

  The objects of the plot will appear in the current selection state. If you don't want any selected
  objects to be painted in their selected look, deselect everything with \ref deselectAll before
  calling this function.

  If you want the PNG to have a transparent background, call \ref setBackground(const QBrush &brush)
  with no brush (Qt::NoBrush) or a transparent color (Qt::transparent), before saving.

  \warning If calling this function inside the constructor of the parent of the QCustomPlot widget
  (i.e. the MainWindow constructor, if QCustomPlot is inside the MainWindow), always provide
  explicit non-zero widths and heights. If you leave \a width or \a height as 0 (default), this
  function uses the current width and height of the QCustomPlot widget. However, in Qt, these
  aren't defined yet inside the constructor, so you would get an image that has strange
  widths/heights.

  \see savePdf, saveBmp, saveJpg, saveRastered
*/
bool QCustomPlot::savePng(const QString& fileName, int width, int height, double scale, int quality,
                          int resolution, QCP::ResolutionUnit resolutionUnit)
{
    return saveRastered(fileName, width, height, scale, "PNG", quality, resolution, resolutionUnit);
}

/*!
  Saves a JPEG image file to \a fileName on disc. The output plot will have the dimensions \a width
  and \a height in pixels, multiplied by \a scale. If either \a width or \a height is zero, the
  current width and height of the QCustomPlot widget is used instead. Line widths and texts etc.
  are not scaled up when larger widths/heights are used. If you want that effect, use the \a scale
  parameter.

  For example, if you set both \a width and \a height to 100 and \a scale to 2, you will end up with
  an image file of size 200*200 in which all graphical elements are scaled up by factor 2 (line
  widths, texts, etc.). This scaling is not done by stretching a 100*100 image, the result will have
  full 200*200 pixel resolution.

  If you use a high scaling factor, it is recommended to enable antialiasing for all elements by
  temporarily setting \ref QCustomPlot::setAntialiasedElements to \ref QCP::aeAll as this allows
  QCustomPlot to place objects with sub-pixel accuracy.

  image compression can be controlled with the \a quality parameter which must be between 0 and 100
  or -1 to use the default setting.

  The \a resolution will be written to the image file header and has no direct consequence for the
  quality or the pixel size. However, if opening the image with a tool which respects the metadata,
  it will be able to scale the image to match either a given size in real units of length (inch,
  centimeters, etc.), or the target display DPI. You can specify in which units \a resolution is
  given, by setting \a resolutionUnit. The \a resolution is converted to the format's expected
  resolution unit internally.

  Returns true on success. If this function fails, most likely the JPEG format isn't supported by
  the system, see Qt docs about QImageWriter::supportedImageFormats().

  The objects of the plot will appear in the current selection state. If you don't want any selected
  objects to be painted in their selected look, deselect everything with \ref deselectAll before
  calling this function.

  \warning If calling this function inside the constructor of the parent of the QCustomPlot widget
  (i.e. the MainWindow constructor, if QCustomPlot is inside the MainWindow), always provide
  explicit non-zero widths and heights. If you leave \a width or \a height as 0 (default), this
  function uses the current width and height of the QCustomPlot widget. However, in Qt, these
  aren't defined yet inside the constructor, so you would get an image that has strange
  widths/heights.

  \see savePdf, savePng, saveBmp, saveRastered
*/
bool QCustomPlot::saveJpg(const QString& fileName, int width, int height, double scale, int quality,
                          int resolution, QCP::ResolutionUnit resolutionUnit)
{
    return saveRastered(fileName, width, height, scale, "JPG", quality, resolution, resolutionUnit);
}

/*!
  Saves a BMP image file to \a fileName on disc. The output plot will have the dimensions \a width
  and \a height in pixels, multiplied by \a scale. If either \a width or \a height is zero, the
  current width and height of the QCustomPlot widget is used instead. Line widths and texts etc.
  are not scaled up when larger widths/heights are used. If you want that effect, use the \a scale
  parameter.

  For example, if you set both \a width and \a height to 100 and \a scale to 2, you will end up with
  an image file of size 200*200 in which all graphical elements are scaled up by factor 2 (line
  widths, texts, etc.). This scaling is not done by stretching a 100*100 image, the result will have
  full 200*200 pixel resolution.

  If you use a high scaling factor, it is recommended to enable antialiasing for all elements by
  temporarily setting \ref QCustomPlot::setAntialiasedElements to \ref QCP::aeAll as this allows
  QCustomPlot to place objects with sub-pixel accuracy.

  The \a resolution will be written to the image file header and has no direct consequence for the
  quality or the pixel size. However, if opening the image with a tool which respects the metadata,
  it will be able to scale the image to match either a given size in real units of length (inch,
  centimeters, etc.), or the target display DPI. You can specify in which units \a resolution is
  given, by setting \a resolutionUnit. The \a resolution is converted to the format's expected
  resolution unit internally.

  Returns true on success. If this function fails, most likely the BMP format isn't supported by
  the system, see Qt docs about QImageWriter::supportedImageFormats().

  The objects of the plot will appear in the current selection state. If you don't want any selected
  objects to be painted in their selected look, deselect everything with \ref deselectAll before
  calling this function.

  \warning If calling this function inside the constructor of the parent of the QCustomPlot widget
  (i.e. the MainWindow constructor, if QCustomPlot is inside the MainWindow), always provide
  explicit non-zero widths and heights. If you leave \a width or \a height as 0 (default), this
  function uses the current width and height of the QCustomPlot widget. However, in Qt, these
  aren't defined yet inside the constructor, so you would get an image that has strange
  widths/heights.

  \see savePdf, savePng, saveJpg, saveRastered
*/
bool QCustomPlot::saveBmp(const QString& fileName, int width, int height, double scale,
                          int resolution, QCP::ResolutionUnit resolutionUnit)
{
    return saveRastered(fileName, width, height, scale, "BMP", -1, resolution, resolutionUnit);
}

/*! \internal

  Returns a minimum size hint that corresponds to the minimum size of the top level layout
  (\ref plotLayout). To prevent QCustomPlot from being collapsed to size/width zero, set a minimum
  size (setMinimumSize) either on the whole QCustomPlot or on any layout elements inside the plot.
  This is especially important, when placed in a QLayout where other components try to take in as
  much space as possible (e.g. QMdiArea).
*/
QSize QCustomPlot::minimumSizeHint() const
{
    const QCPLayoutGrid* layout = plotLayoutRaw();
    return layout ? layout->minimumOuterSizeHint() : QSize();
}

/*! \internal

  Returns a size hint that is the same as \ref minimumSizeHint.

*/
QSize QCustomPlot::sizeHint() const
{
    return QCustomPlot::minimumSizeHint();
}

/*! \internal

  Called by QRhiWidget when the RHI instance is ready. Creates GPU resources needed for
  compositing paint buffer textures onto the widget surface.
*/
void QCustomPlot::initialize(QRhiCommandBuffer* cb)
{
    // Delivers at its own return, also under a method scope (grabFramebuffer() from an export):
    // the paint event's scope does not cover that path.
    const QCPEmissionScope scope(QCPEmissionScope::Kind::WidgetEvent, this);
    PROFILE_HERE_N("QCustomPlot::initialize");

    // QRhiWidget calls initialize() on resize (when the backing texture is recreated).
    // Most RHI resources (sampler, buffers) are still valid, but the pipeline depends on the
    // render pass descriptor which may change. Invalidate it for lazy recreation in render().
    if (mRhiInitialized)
    {
        delete mCompositePipeline;
        mCompositePipeline = nullptr;
        delete mLayoutSrb;
        mLayoutSrb = nullptr;
        delete mCompositeUbo;
        mCompositeUbo = nullptr;
        for (const auto& buffer : mPaintBuffers)
        {
            if (auto* rhiBuffer = dynamic_cast<QCPPaintBufferRhi*>(buffer.data()))
                rhiBuffer->setSrb(nullptr, nullptr);
        }
        for (auto* prl : mPlottableRhiLayers)
            prl->invalidatePipeline();
        for (auto* srl : mScatterRhiLayers)
            srl->invalidatePipeline();
        if (mGridRhiLayer)
            mGridRhiLayer->invalidatePipeline();
        // QRhiWidget calls initialize() on resize BEFORE resizeEvent() fires.
        // Regenerate geometry now so render() has fresh data for the new size.
        adoptWidgetViewport();
        replot(rpImmediateRefresh);
        return;
    }

    mRhi = QRhiWidget::rhi();
    if (!mRhi)
    {
        qDebug() << Q_FUNC_INFO << "No QRhi instance available";
        return;
    }

    // Create sampler for texture compositing
    mSampler = mRhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear,
                                 QRhiSampler::None,
                                 QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge);
    mSampler->create();

    // Fullscreen quad: position (x,y) + texcoord (u,v)
    // QImage origin is top-left. In Y-up NDC (OpenGL), (-1,-1) is bottom-left so V must be
    // flipped. In Y-down NDC (Metal/D3D), (-1,-1) is top-left so V maps directly.
    const float v0 = mRhi->isYUpInNDC() ? 1.0f : 0.0f; // V at NDC bottom
    const float v1 = mRhi->isYUpInNDC() ? 0.0f : 1.0f; // V at NDC top
    const float quadVertices[] = {
        -1.0f, -1.0f,  0.0f, v0,
         1.0f, -1.0f,  1.0f, v0,
         1.0f,  1.0f,  1.0f, v1,
        -1.0f,  1.0f,  0.0f, v1,
    };
    mQuadVertexBuffer = mRhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer,
                                         sizeof(quadVertices));
    mQuadVertexBuffer->create();

    static const quint16 quadIndices[] = { 0, 1, 2, 0, 2, 3 };
    mQuadIndexBuffer = mRhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::IndexBuffer,
                                        sizeof(quadIndices));
    mQuadIndexBuffer->create();

    // Upload vertex/index data
    QRhiResourceUpdateBatch* updates = mRhi->nextResourceUpdateBatch();
    updates->uploadStaticBuffer(mQuadVertexBuffer, quadVertices);
    updates->uploadStaticBuffer(mQuadIndexBuffer, quadIndices);
    cb->resourceUpdate(updates);

    // Uniform buffer for per-layer composite translation (5 floats, padded to 32 for std140)
    mCompositeUbo = mRhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 32);
    mCompositeUbo->create();

    // Recreate paint buffers now that we have an RHI instance
    mPaintBuffers.clear();
    setupPaintBuffers();

    mRhiInitialized = true;

    // Draw content into the fresh buffers so the first frame is not blank.
    // This handles widgets that are initially hidden (e.g. in a QTabWidget).
    adoptWidgetViewport();
    replot(rpImmediateRefresh);
}

/*! \internal

  Called by QRhiWidget each frame. Uploads paint buffer staging images to GPU textures
  and composites them onto the widget render target.
*/
void QCustomPlot::ensureCompositePipeline()
{
    if (mCompositePipeline)
        return;

    auto vertShader = qcp::rhi::loadEmbeddedShader(composite_vert_qsb_data, composite_vert_qsb_data_len);
    auto fragShader = qcp::rhi::loadEmbeddedShader(composite_frag_qsb_data, composite_frag_qsb_data_len);

    if (!vertShader.isValid() || !fragShader.isValid())
    {
        qDebug() << Q_FUNC_INFO << "Failed to deserialize compositing shaders";
        return;
    }

    mCompositePipeline = mRhi->newGraphicsPipeline();
    mCompositePipeline->setShaderStages({
        { QRhiShaderStage::Vertex, vertShader },
        { QRhiShaderStage::Fragment, fragShader }
    });

    QRhiVertexInputLayout inputLayout;
    inputLayout.setBindings({ { 4 * sizeof(float) } });
    inputLayout.setAttributes({
        { 0, 0, QRhiVertexInputAttribute::Float2, 0 },
        { 0, 1, QRhiVertexInputAttribute::Float2, 2 * sizeof(float) }
    });
    mCompositePipeline->setVertexInputLayout(inputLayout);

    mCompositePipeline->setTargetBlends({qcp::rhi::premultipliedAlphaBlend()});

    mCompositePipeline->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
    delete mLayoutSrb;
    mLayoutSrb = mRhi->newShaderResourceBindings();
    mLayoutSrb->setBindings({
        QRhiShaderResourceBinding::sampledTexture(
            0, QRhiShaderResourceBinding::FragmentStage,
            nullptr, mSampler),
        QRhiShaderResourceBinding::uniformBuffer(
            1, QRhiShaderResourceBinding::VertexStage,
            mCompositeUbo)
    });
    mLayoutSrb->create();
    mCompositePipeline->setShaderResourceBindings(mLayoutSrb);
    mCompositePipeline->setSampleCount(sampleCount());
    mCompositePipeline->setFlags(mCompositePipeline->flags()
                                 | QRhiGraphicsPipeline::UsesScissor);
    mCompositePipeline->create();
}

/*! \internal

  Refreshes the GPU translation offsets of layers that are skipping their repaint
  via translation, using the freshest axis ranges. replot() sets these offsets too,
  but replots are coalesced (rpQueuedReplot): a range change landing between the
  last replot and this frame would otherwise leave plottable/scatter/colormap
  geometry trailing render-time-updated layers (spans, grid) by up to a frame.

  The canSkipRepaintForTranslation() guard makes this a no-op whenever the offset
  is invalid (zoom, pan beyond one viewport, invalidated buffer) — those frames are
  owned by the replot's full-repaint path and behave exactly as before.
*/
void QCustomPlot::refreshLayerTranslationOffsets()
{
    for (auto it = mPlottableRhiLayers.begin(); it != mPlottableRhiLayers.end(); ++it)
    {
        if (it.key()->canSkipRepaintForTranslation())
        {
            const QPointF offset = it.key()->pixelOffset();
            it.value()->setAllOffsets(static_cast<float>(offset.x()),
                                      static_cast<float>(offset.y()));
        }
    }
    for (auto it = mScatterRhiLayers.begin(); it != mScatterRhiLayers.end(); ++it)
    {
        if (it.key()->canSkipRepaintForTranslation())
        {
            const QPointF offset = it.key()->pixelOffset();
            it.value()->setAllOffsets(static_cast<float>(offset.x()),
                                      static_cast<float>(offset.y()));
        }
    }
}

void QCustomPlot::uploadLayerTextures(QRhiResourceUpdateBatch* updates, const QSize& outputSize)
{
    // Freshen translation offsets first — the PRL/SRL/colormap uploadResources()
    // calls below upload per-draw uniforms every frame.
    refreshLayerTranslationOffsets();

    for (const auto& buffer : mPaintBuffers)
    {
        auto* rhiBuffer = static_cast<QCPPaintBufferRhi*>(buffer.data());
        if (rhiBuffer->texture() && rhiBuffer->needsUpload())
        {
            QRhiTextureSubresourceUploadDescription subDesc(rhiBuffer->stagingImage());
            QRhiTextureUploadDescription uploadDesc(
                QRhiTextureUploadEntry(0, 0, subDesc));
            updates->uploadTexture(rhiBuffer->texture(), uploadDesc);
            rhiBuffer->setUploaded();
        }
    }

    for (auto* prl : mPlottableRhiLayers)
    {
        prl->ensurePipeline(renderTarget()->renderPassDescriptor(), sampleCount());
        prl->uploadResources(updates, outputSize, mBufferDevicePixelRatio,
                              mRhi->isYUpInNDC());
    }

    for (auto* srl : mScatterRhiLayers)
    {
        if (!srl->ensurePipeline(renderTarget()->renderPassDescriptor(), sampleCount()))
            continue;
        srl->uploadResources(updates, outputSize, mBufferDevicePixelRatio,
                              mRhi->isYUpInNDC());
    }

    if (!mCompositeUbo)
    {
        mCompositeUbo = mRhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 32);
        mCompositeUbo->create();
    }

    // Register all axes with the grid RHI layer
    if (mGridRhiLayer || mRhi)
    {
        auto* grl = gridRhiLayer();
        if (grl)
        {
            for (auto* ar : axisRectsRaw())
            {
                if (ar->isInset())
                    continue; // an inset paints its grid itself, on its background layer
                for (auto* axis : ar->axesRaw())
                    grl->registerAxis(axis);
            }
        }
    }

    // Upload grid RHI resources (must run before hasContent() check in render loop,
    // since uploadResources() triggers the first geometry build after axis registration)
    if (mGridRhiLayer)
    {
        if (!mGridRhiLayer->ensurePipeline(renderTarget()->renderPassDescriptor(), sampleCount()))
            return;
        mGridRhiLayer->uploadResources(updates, outputSize, mBufferDevicePixelRatio,
                                        mRhi->isYUpInNDC());
    }
}

void QCustomPlot::executeRenderPass(QRhiCommandBuffer* cb, QRhiResourceUpdateBatch* updates,
                                     const QSize& outputSize)
{
    QColor clearColor = (mBackgroundBrush.style() == Qt::SolidPattern)
        ? mBackgroundBrush.color() : Qt::white;

    cb->beginPass(renderTarget(), clearColor, { 1.0f, 0 }, updates);

    const QRhiCommandBuffer::VertexInput vbufBinding(mQuadVertexBuffer, 0);

    // Iterate over layers (not paint buffers) — mPaintBuffers and mLayers are NOT 1:1.
    // Multiple logical layers share a single paint buffer. Track which buffers we've
    // already composited to avoid double-drawing.
    QSet<QCPAbstractPaintBuffer*> compositedBuffers;

    for (QCPLayer* layer : mLayers)
    {
        // Composite the layer's paint buffer texture (if not already done)
        if (auto pb = layer->mPaintBuffer.toStrongRef())
        {
            if (!compositedBuffers.contains(pb.data()))
            {
                compositedBuffers.insert(pb.data());
                auto* rhiBuffer = static_cast<QCPPaintBufferRhi*>(pb.data());
                if (rhiBuffer->texture())
                {
                    if (!rhiBuffer->srb() || !rhiBuffer->srbMatchesTexture())
                    {
                        auto* srb = mRhi->newShaderResourceBindings();
                        srb->setBindings({
                            QRhiShaderResourceBinding::sampledTexture(
                                0, QRhiShaderResourceBinding::FragmentStage,
                                rhiBuffer->texture(), mSampler),
                            QRhiShaderResourceBinding::uniformBuffer(
                                1, QRhiShaderResourceBinding::VertexStage,
                                mCompositeUbo)
                        });
                        srb->create();
                        rhiBuffer->setSrb(srb, rhiBuffer->texture());
                    }
                    QPointF layerOffset = layer->canTranslateInsteadOfRepaint()
                        ? layer->pixelOffset() : QPointF();
                    struct {
                        float translateX, translateY, viewportW, viewportH, yFlip;
                    } compositeParams = {
                        float(layerOffset.x()),
                        float(layerOffset.y()),
                        float(outputSize.width()),
                        float(outputSize.height()),
                        mRhi->isYUpInNDC() ? -1.0f : 1.0f
                    };
                    QRhiResourceUpdateBatch* uboUpdates = mRhi->nextResourceUpdateBatch();
                    uboUpdates->updateDynamicBuffer(mCompositeUbo, 0, sizeof(compositeParams), &compositeParams);
                    cb->resourceUpdate(uboUpdates);

                    bool needsScissor = !layerOffset.isNull();
                    if (needsScissor)
                    {
                        QRect clipRect;
                        for (QCPPlottable* plottable : layer->plottableChildren())
                            clipRect = clipRect.isNull() ? plottable->clipRect()
                                                         : clipRect.united(plottable->clipRect());
                        if (!clipRect.isNull())
                        {
                            double dpr = bufferDevicePixelRatio();
                            int sx = static_cast<int>(clipRect.x() * dpr);
                            int sy = static_cast<int>(clipRect.y() * dpr);
                            int sw = static_cast<int>(clipRect.width() * dpr);
                            int sh = static_cast<int>(clipRect.height() * dpr);
                            if (mRhi->isYUpInFramebuffer())
                                sy = outputSize.height() - sy - sh;
                            cb->setScissor({sx, sy, sw, sh});
                        }
                        else
                        {
                            needsScissor = false;
                        }
                    }

                    cb->setGraphicsPipeline(mCompositePipeline);
                    cb->setViewport({0, 0, float(outputSize.width()), float(outputSize.height())});
                    if (!needsScissor)
                        cb->setScissor({0, 0, outputSize.width(), outputSize.height()});
                    cb->setShaderResources(rhiBuffer->srb());
                    cb->setVertexInput(0, 1, &vbufBinding, mQuadIndexBuffer, 0,
                                       QRhiCommandBuffer::IndexUInt16);
                    cb->drawIndexed(6);
                }
            }
        }

        // Draw GPU plottable geometry for this layer (after its paint buffer)
        if (auto* prl = mPlottableRhiLayers.value(layer, nullptr))
        {
            if (prl->hasGeometry())
                prl->render(cb, outputSize);
        }

        // Draw GPU scatter geometry for this layer (after lines)
        if (auto* srl = mScatterRhiLayers.value(layer, nullptr))
        {
            if (srl->hasGeometry())
                srl->render(cb, outputSize);
        }

        // Draw GPU grid lines on the "grid" layer
        if (layer == this->layer(QLatin1String("grid"))
            && mGridRhiLayer && mGridRhiLayer->hasContent())
            mGridRhiLayer->renderGridLines(cb, outputSize);

        // Draw GPU tick marks on the "axes" layer
        if (layer == this->layer(QLatin1String("axes"))
            && mGridRhiLayer && mGridRhiLayer->hasContent())
            mGridRhiLayer->renderTickMarks(cb, outputSize);
    }

    cb->endPass();
}

void QCustomPlot::render(QRhiCommandBuffer* cb)
{
    // Delivers at its own return, also under a method scope (grabFramebuffer() from an export):
    // the paint event's scope does not cover that path.
    const QCPEmissionScope scope(QCPEmissionScope::Kind::WidgetEvent, this);
    PROFILE_FRAME_MARK;
    PROFILE_HERE_N("QCustomPlot::render");

    if (!mRhiInitialized || !mRhi)
        return;

    // Detect DPR changes (e.g. window moved between Retina and non-Retina displays)
    if (const auto newDpr = devicePixelRatioF(); !qFuzzyCompare(mBufferDevicePixelRatio, newDpr))
    {
        const int autoSample = mBufferDevicePixelRatio >= 2.0 ? 1 : 4;
        const bool userOverrode = sampleCount() != autoSample;
        setBufferDevicePixelRatio(newDpr);
        if (!userOverrode)
            setSampleCount(newDpr >= 2.0 ? 1 : 4);
        replot(QCustomPlot::rpImmediateRefresh);
        return;
    }

    const QSize outputSize = renderTarget()->pixelSize();
    QRhiResourceUpdateBatch* updates = mRhi->nextResourceUpdateBatch();

    uploadLayerTextures(updates, outputSize);
    ensureCompositePipeline();
    if (!mCompositePipeline)
        return;
    executeRenderPass(cb, updates, outputSize);
}

/*! \internal

  Called by QRhiWidget when GPU resources should be released.
*/
void QCustomPlot::releaseResources()
{
    PROFILE_HERE_N("QCustomPlot::releaseResources");
    // Release paint buffer GPU resources while the RHI is still valid
    qDeleteAll(mPlottableRhiLayers);
    mPlottableRhiLayers.clear();
    qDeleteAll(mScatterRhiLayers);
    mScatterRhiLayers.clear();
    mPaintBuffers.clear();
    releaseCompositeResources();
    mRhi = nullptr;
    mRhiInitialized = false;
}

/*! \internal

  Frees the grid GPU layer and the compositing resources. Safe to call twice: by
  releaseResources, then by the destructor.
*/
void QCustomPlot::releaseCompositeResources()
{
    delete std::exchange(mGridRhiLayer, nullptr);
    delete std::exchange(mCompositePipeline, nullptr);
    delete std::exchange(mLayoutSrb, nullptr);
    delete std::exchange(mCompositeUbo, nullptr);
    delete std::exchange(mSampler, nullptr);
    delete std::exchange(mQuadVertexBuffer, nullptr);
    delete std::exchange(mQuadIndexBuffer, nullptr);
}

/*! \internal

  Event handler for a resize of the QCustomPlot widget. The viewport (which becomes the outer rect
  of mPlotLayout) is resized appropriately. Finally a \ref replot is performed.
*/
void QCustomPlot::resizeEvent([[maybe_unused]] QResizeEvent* event)
{
    // resize and repaint the buffer:
    adoptWidgetViewport();
    if (mGridRhiLayer)
        mGridRhiLayer->markGeometryDirty();
    notifyAlignmentGroups();
    replot(rpImmediateRefresh);
}

/*! \internal

  Event handler for a move of the QCustomPlot widget. The elements' groups compare their edges in
  window coordinates, so a move of the widget moves one member relative to its peers: this plot
  relays out, and its group marks the peers only if the shared edge actually changed.
*/
void QCustomPlot::moveEvent(QMoveEvent* event)
{
    notifyAlignmentGroups();
    QRhiWidget::moveEvent(event);
}

/*! \internal

  Watches the ancestors below the window for a move: a container moved inside the window (a
  splitter handle, a dock) moves this plot in window coordinates without moving it in its parent.
  An ancestor's resize moves this plot only through a move of a widget in between, which is
  watched too. A reparent anywhere in the chain changes the chain, so it is watched afresh.
*/
bool QCustomPlot::eventFilter(QObject* watched, QEvent* event)
{
    // The plot may be installed as a filter elsewhere: only the watched ancestors concern it.
    const bool ancestor = std::ranges::any_of(
        mWatchedAncestors, [watched](const QPointer<QWidget>& w) { return w.data() == watched; });
    if (!ancestor)
        return QRhiWidget::eventFilter(watched, event);
    switch (event->type())
    {
    case QEvent::Move:
        // A whole window moving does not move anything relative to the window.
        if (const auto* widget = qobject_cast<QWidget*>(watched);
            widget && !isBeingDestroyed() && !widget->isWindow())
            notifyAlignmentGroups();
        break;
    case QEvent::ParentChange:
        if (!isBeingDestroyed())
        {
            watchAncestors();
            notifyAlignmentGroups();
        }
        break;
    default:
        break;
    }
    return QRhiWidget::eventFilter(watched, event);
}

bool QCustomPlot::isAligned(const QCPLayoutElement* element)
{
    return element && std::ranges::any_of(element->mAlignmentGroups, [](const auto& group) {
        return !group.isNull();
    });
}

bool QCustomPlot::hasAlignedElements() const
{
    const QCPLayoutGrid* layout = plotLayoutRaw();
    return layout && std::ranges::any_of(layout->elementsRaw(true), isAligned);
}

namespace
{
//! The widgets from \a widget's parent up to and including its window.
QList<QWidget*> ancestorChain(const QWidget* widget)
{
    QList<QWidget*> chain;
    for (QWidget* ancestor = widget->parentWidget(); ancestor; ancestor = ancestor->parentWidget())
    {
        chain.append(ancestor);
        if (ancestor->isWindow()) // its own move does not count, its reparent does
            break;
    }
    return chain;
}
} // namespace

/*! \internal

  Filters the events of the widgets from this plot's parent up to its window while one of its
  elements is in an alignment group, and of none otherwise: an unaligned plot costs its ancestors
  nothing. Only widgets that left or joined the chain are touched: this runs from an ancestor's
  ParentChange, while Qt walks that ancestor's filter list.
*/
void QCustomPlot::watchAncestors()
{
    const QList<QWidget*> chain
        = isBeingDestroyed() || !hasAlignedElements() ? QList<QWidget*>() : ancestorChain(this);
    for (const QPointer<QWidget>& ancestor : std::as_const(mWatchedAncestors))
        if (ancestor && !chain.contains(ancestor.data()))
            ancestor->removeEventFilter(this);
    for (QWidget* ancestor : chain)
        if (!mWatchedAncestors.contains(ancestor))
            ancestor->installEventFilter(this);
    mWatchedAncestors = QList<QPointer<QWidget>>(chain.cbegin(), chain.cend());
}

/*! \internal

  Called by a layout that just took \a element in: an element grouped while out of the layout tree
  brings the plot its first aligned element.
*/
void QCustomPlot::layoutAdopted(QCPLayoutElement* element)
{
    if (isAligned(element) || std::ranges::any_of(element->elementsRaw(true), isAligned))
        watchAncestors();
}

/*! \internal

  Relays out this plot's grouped elements, which recompute the shared edges from their new
  geometry. Peers are left alone unless a shared edge changed, so moving or resizing one plot of a
  splitter does not repaint the whole stack. The relayout is a queued repaint, so several moves in
  one event-loop turn relay out once.
*/
void QCustomPlot::notifyAlignmentGroups()
{
    for (QCPLayoutElement* element : plotLayoutRaw()->elementsRaw(true))
        if (isAligned(element))
            element->markLayoutAppearanceDirty();
}

/*! \internal

  Relays out every member of this plot's alignment groups, so they pick up a member that was just
  hidden or shown: a hidden plot does not lay out, so its peers must be told instead.
*/
void QCustomPlot::relayoutAlignmentGroups()
{
    QSet<QCPAlignmentGroup*> groups;
    for (QCPLayoutElement* element : plotLayoutRaw()->elementsRaw(true))
        if (element)
            for (const QPointer<QCPAlignmentGroup>& group : element->mAlignmentGroups)
                if (group)
                    groups.insert(group.data());
    for (QCPAlignmentGroup* group : groups)
        group->relayoutMembers();
}

/*! \internal

  Event handler for when the widget is shown. Records that the widget has been
  shown at least once (mWasShown), which the skipReplotsWhenHidden guard uses to
  only skip replots for widgets that are hidden after a real show — never-shown
  widgets (offscreen rendering, tests) keep classic replot behavior.
*/
void QCustomPlot::showEvent(QShowEvent* event)
{
    QRhiWidget::showEvent(event);
    mWasShown = true;
    if (std::exchange(mReplotSkippedWhileHidden, false))
        replot(rpQueuedReplot);
    relayoutAlignmentGroups();
}

/*! \internal

  Event handler for when the widget is hidden. The peers of the alignment groups this plot's
  elements belong to relay out, so a hidden member stops widening their shared edge.
*/
void QCustomPlot::hideEvent(QHideEvent* event)
{
    relayoutAlignmentGroups();
    QRhiWidget::hideEvent(event);
}

/*! \internal

 Event handler for when a double click occurs. Emits the \ref mouseDoubleClick signal, then
 determines the layerable under the cursor and forwards the event to it. Finally, emits the
 specialized signals when certain objecs are clicked (e.g. \ref plottableDoubleClick, \ref
 axisDoubleClick, etc.).

 \see mousePressEvent, mouseReleaseEvent
*/
void QCustomPlot::mouseDoubleClickEvent(QMouseEvent* event)
{
    const QPointer<QCustomPlot> alive(this); // a layerable's slot may delete the plot
    deliver(this, [this, event] { emit mouseDoubleClick(event); });
    mMouseHasMoved = false;
    mMousePressPos = event->pos();
    // A double click is the press that starts its drag: it clears the last grab like one.
    mMouseEventLayerable = nullptr;
    mMouseEventLayerableDetails.clear();

    // determine layerable under the cursor (this event is called instead of the second press event
    // in a double-click):
    QList<QVariant> details;
    const auto candidates = guarded(layerableListAt(mMousePressPos, false, &details));
    for (int i = 0; i < candidates.size(); ++i)
    {
        if (!candidates.at(i))
            continue;
        event->accept(); // default impl of QCPLayerable's mouse events ignore the event, in that
                         // case propagate to next candidate in list
        candidates.at(i)->mouseDoubleClickEvent(event, details.at(i));
        if (!alive)
            return;
        if (event->isAccepted())
        {
            grabIfOurs(candidates.at(i), details.at(i));
            break;
        }
    }

    if (!candidates.isEmpty() && candidates.first())
        emitDoubleClickSignal(candidates.first(), details.first(), event);

    event->accept(); // in case QCPLayerable reimplementation manipulates event accepted state. In
                     // QWidget event system, QCustomPlot wants to accept the event.
}

/*! \internal

  Event handler for when a mouse button is pressed. Emits the mousePress signal.

  If the current \ref setSelectionRectMode is not \ref QCP::srmNone, passes the event to the
  selection rect. Otherwise determines the layerable under the cursor and forwards the event to it.

  \see mouseMoveEvent, mouseReleaseEvent
*/
void QCustomPlot::mousePressEvent(QMouseEvent* event)
{
    const QPointer<QCustomPlot> alive(this); // a layerable's slot may delete the plot
    deliver(this, [this, event] { emit mousePress(event); });
    // save some state to tell in releaseEvent whether it was a click:
    mMouseHasMoved = false;
    mMousePressPos = event->pos();

    // A press begins a new grab, even one nothing accepts: the layerable that took the last press
    // must not go on receiving moves because this press found nothing (a lost release, a press in
    // the gap between two rects, a press on something that ignores the mouse).
    mMouseEventLayerable = nullptr;
    mMouseEventLayerableDetails.clear();

    // Right-click cancels in-progress creation
    if (event->button() == Qt::RightButton && mCreationState
        && mCreationState->state() == QCPItemCreationState::Drawing)
    {
        mCreationState->cancel();
        event->accept();
        return;
    }

    // Item creation intercept (highest priority). The creator is user code: it may delete the plot.
    if (mCreationState)
    {
        const QPointer<QCustomPlot> alive(this);
        bool creationActive = (mCreationState->state() == QCPItemCreationState::Drawing)
            || (mCreationModeEnabled && mItemCreator)
            || ((event->modifiers() & mCreationModifier) && mItemCreator);
        const bool creationHandled = creationActive && mCreationState->handleMousePress(event);
        if (!alive)
            return;
        if (creationHandled)
        {
            event->accept();
            return;
        }
    }

    if (mSelectionRect && mSelectionRectMode != QCP::srmNone)
    {
        if (mSelectionRectMode != QCP::srmZoom
            || qobject_cast<QCPAxisRect*>(axisRectAtRaw(
                mMousePressPos))) // in zoom mode only activate selection rect if on an axis rect
            mSelectionRect->startSelection(event);
    }
    else
    {
        // no selection rect interaction, prepare for click signal emission and forward event to
        // layerable under the cursor:
        QList<QVariant> details;
        const auto candidates = guarded(layerableListAt(mMousePressPos, false, &details));
        if (!candidates.isEmpty())
        {
            mMouseSignalLayerable
                = candidates.first(); // candidate for signal emission is always topmost hit
                                      // layerable (signal emitted in release event)
            mMouseSignalLayerableDetails = details.first();
        }
        // forward event to topmost candidate which accepts the event:
        for (int i = 0; i < candidates.size(); ++i)
        {
            if (!candidates.at(i))
                continue;
            event->accept(); // default impl of QCPLayerable's mouse events call ignore() on the
                             // event, in that case propagate to next candidate in list
            candidates.at(i)->mousePressEvent(event, details.at(i));
            if (!alive)
                return;
            if (event->isAccepted())
            {
                grabIfOurs(candidates.at(i), details.at(i));
                break;
            }
        }
    }

    event->accept(); // in case QCPLayerable reimplementation manipulates event accepted state. In
                     // QWidget event system, QCustomPlot wants to accept the event.
}

/*! \internal

  Event handler for when the cursor is moved. Emits the \ref mouseMove signal.

  If the selection rect (\ref setSelectionRect) is currently active, the event is forwarded to it
  in order to update the rect geometry.

  Otherwise, if a layout element has mouse capture focus (a mousePressEvent happened on top of the
  layout element before), the mouseMoveEvent is forwarded to that element.

  \see mousePressEvent, mouseReleaseEvent
*/
void QCustomPlot::mouseMoveEvent(QMouseEvent* event)
{
    deliver(this, [this, event] { emit mouseMove(event); });

    if (!mMouseHasMoved && (mMousePressPos - event->pos()).manhattanLength() > 3)
        mMouseHasMoved = true; // moved too far from mouse press position, don't handle as click on
                               // mouse release

    // The positioner is user code: it may delete the plot.
    if (mCreationState)
    {
        const QPointer<QCustomPlot> alive(this);
        const bool creationHandled = mCreationState->handleMouseMove(event);
        if (!alive)
            return;
        if (creationHandled)
        {
            event->accept();
            return;
        }
    }

    if (mSelectionRect && mSelectionRect->isActive())
        mSelectionRect->moveSelection(event);
    else if (mMouseEventLayerable && mMouseHasMoved) // a press that jitters is still a click, and
                                                     // a click moves no range
        mMouseEventLayerable->mouseMoveEvent(event, mMousePressPos);

    event->accept(); // in case QCPLayerable reimplementation manipulates event accepted state. In
                     // QWidget event system, QCustomPlot wants to accept the event.
}

/*! \internal

  Event handler for when a mouse button is released. Emits the \ref mouseRelease signal.

  If the mouse was moved less than a certain threshold in any direction since the \ref
  mousePressEvent, it is considered a click which causes the selection mechanism (if activated via
  \ref setInteractions) to possibly change selection states accordingly. Further, specialized mouse
  click signals are emitted (e.g. \ref plottableClick, \ref axisClick, etc.)

  If a layerable is the mouse capturer (a \ref mousePressEvent happened on top of the layerable
  before), the \ref mouseReleaseEvent is forwarded to that element.

  \see mousePressEvent, mouseMoveEvent
*/
void QCustomPlot::mouseReleaseEvent(QMouseEvent* event)
{
    // Every step below can reach a slot that deletes the plot.
    const QPointer<QCustomPlot> alive(this);
    deliver(this, [this, event] { emit mouseRelease(event); });
    if (alive && !mMouseHasMoved) // mouse hasn't moved (much) between press and release
        releaseAsClick(event);
    if (alive)
        releaseDrag(event);
    if (alive && noAntialiasingOnDrag())
        replot(rpQueuedReplot);

    event->accept(); // in case QCPLayerable reimplementation manipulates event accepted state. In
                     // QWidget event system, QCustomPlot wants to accept the event.
}

// A click: cancels a selection rect, selects, and emits the specialized click signal.
void QCustomPlot::releaseAsClick(QMouseEvent* event)
{
    const QPointer<QCustomPlot> alive(this);
    // a simple click shouldn't successfully finish a selection rect, so cancel it here
    if (mSelectionRect && mSelectionRect->isActive())
        mSelectionRect->cancel();
    if (alive && event->button() == Qt::LeftButton)
        processPointSelection(event);
    if (alive)
        emitClickSignal(event);
}

namespace
{
int clickedDataIndex(const QVariant& details) { return qcp::hitDataIndex(details).value_or(0); }
} // namespace

// Each is delivered only while the clicked object lives.
void QCustomPlot::emitClickSignal(QMouseEvent* event)
{
    QCPLayerable* clicked = std::exchange(mMouseSignalLayerable, nullptr);
    const QVariant details = mMouseSignalLayerableDetails;
    if (auto* ap = qobject_cast<QCPPlottable*>(clicked))
        deliver(ap, [this, ap, i = clickedDataIndex(details), event] {
            emit plottableClick(ap, i, event);
        });
    else if (auto* ax = qobject_cast<QCPAxis*>(clicked))
        deliver(ax, [this, ax, part = details.value<QCPAxis::SelectablePart>(), event] {
            emit axisClick(ax, part, event);
        });
    else if (auto* ai = qobject_cast<QCPItem*>(clicked))
        deliver(ai, [this, ai, event] { emit itemClick(ai, event); });
    else if (auto* lg = qobject_cast<QCPLegend*>(clicked))
        deliver(lg, [this, lg, event] { emit legendClick(lg, nullptr, event); });
    else if (auto* li = qobject_cast<QCPLegendItem*>(clicked))
        deliver(li, [this, li, event] { emit legendClick(li->parentLegend(), li, event); });
}

void QCustomPlot::emitDoubleClickSignal(QCPLayerable* clicked, const QVariant& details,
                                        QMouseEvent* event)
{
    if (auto* ap = qobject_cast<QCPPlottable*>(clicked))
        deliver(ap, [this, ap, i = clickedDataIndex(details), event] {
            emit plottableDoubleClick(ap, i, event);
        });
    else if (auto* ax = qobject_cast<QCPAxis*>(clicked))
        deliver(ax, [this, ax, part = details.value<QCPAxis::SelectablePart>(), event] {
            emit axisDoubleClick(ax, part, event);
        });
    else if (auto* ai = qobject_cast<QCPItem*>(clicked))
        deliver(ai, [this, ai, event] { emit itemDoubleClick(ai, event); });
    else if (auto* lg = qobject_cast<QCPLegend*>(clicked))
        deliver(lg, [this, lg, event] { emit legendDoubleClick(lg, nullptr, event); });
    else if (auto* li = qobject_cast<QCPLegendItem*>(clicked))
        deliver(li, [this, li, event] { emit legendDoubleClick(li->parentLegend(), li, event); });
}

// Finishes the selection rect (the action runs from its accepted signal), or the captured drag.
void QCustomPlot::releaseDrag(QMouseEvent* event)
{
    if (mSelectionRect && mSelectionRect->isActive()) // a click above already canceled it
        mSelectionRect->endSelection(event);
    else if (const QPointer<QCPLayerable> target = std::exchange(mMouseEventLayerable, nullptr))
        target->mouseReleaseEvent(event, QPointF(mMousePressPos));
}

// An object leaving this plot cannot keep receiving its drags, nor be the target of the click its
// press started: that would reach something that no longer belongs to the plot.
void QCustomPlot::clearGrabOf(const QCPLayerable* layerable)
{
    if (mMouseEventLayerable == layerable)
    {
        mMouseEventLayerable = nullptr;
        mMouseEventLayerableDetails.clear();
    }
    if (mMouseSignalLayerable == layerable)
    {
        mMouseSignalLayerable = nullptr;
        mMouseSignalLayerableDetails.clear();
    }
}

// A press grabs a layerable only while it still belongs to this plot: its handler may have taken it
// to another one, or deleted it, and the drags here must not reach it. The candidate list hands a
// deleted one over as a null pointer.
void QCustomPlot::grabIfOurs(QCPLayerable* layerable, const QVariant& details)
{
    if (!layerable || layerable->parentPlot().get() != this)
        return;
    mMouseEventLayerable = layerable;
    mMouseEventLayerableDetails = details;
}

namespace
{
QCPEmissionScope::Kind scopeKindOf(QEvent::Type type)
{
    switch (type)
    {
        case QEvent::Resize:
        case QEvent::Show:
        case QEvent::Paint:
            return QCPEmissionScope::Kind::WidgetEvent;
        default:
            return QCPEmissionScope::Kind::Event;
    }
}
} // namespace

/*! \internal

  The signals the handlers queue are delivered as this returns: after QCustomPlot handled the
  event, before Qt goes on with it. Their slots get the event itself, so \c ignore() in a slot
  lets the event go on to the parent widget (once Qt::WA_NoMousePropagation is cleared).
*/
bool QCustomPlot::event(QEvent* event)
{
    // A deleteLater() teardown delivers like a plain delete: no scope to hold its signals back.
    if (event->type() == QEvent::DeferredDelete)
        return handleEvent(event);
    const QPointer<QCustomPlot> alive(this);
    const bool handled = handleInScope(event);
    if (alive)
        return handled;
    // QApplication passes an ignored mouse or wheel event on through this widget, now deleted.
    event->accept();
    return true;
}

bool QCustomPlot::handleInScope(QEvent* event)
{
    const QCPEmissionScope scope(scopeKindOf(event->type()), this);
    return handleEvent(event);
}

bool QCustomPlot::handleEvent(QEvent* event)
{
    if (event->type() == QEvent::ParentChange && !isBeingDestroyed())
    {
        watchAncestors();
        notifyAlignmentGroups();
    }
    if (mInteractions.testFlag(QCP::iGestures))
    {
        switch (event->type())
        {
            case QEvent::TouchBegin:
            case QEvent::TouchUpdate:
            case QEvent::TouchEnd:
            case QEvent::TouchCancel:
                return touchEvent(static_cast<QTouchEvent*>(event));
            default:
                break;
        }
        if (event->type() == QEvent::NativeGesture
            && nativeGestureEvent(static_cast<QNativeGestureEvent*>(event)))
            return true;
    }
    return QRhiWidget::event(event);
}

/*! \internal

  Touch with \ref QCP::iGestures. One finger acts as the mouse: drag, click. Two fingers pinch:
  the data under their midpoint is scaled by the change of their distance, then follows the
  midpoint. Each finger's last position is kept here, by id: in the browser every finger moves in
  its own event, and the other one carries a stale lastPosition(). Qt's QPinchGesture counted
  those steps twice.
*/
bool QCustomPlot::touchEvent(QTouchEvent* event)
{
    event->accept();
    const QPointer<QCustomPlot> alive(this); // the mouse and range slots may delete the plot
    const auto& points = event->points();
    const bool ending = event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel;
    if (event->type() == QEvent::TouchBegin && points.size() == 1)
        mTouch = {};   // a browser sends a second TouchBegin when the second finger lands
    if (!mTouch.pinching && points.size() >= 2 && !ending)
    {
        mTouch.pinching = true;
        if (mTouch.mouseDown)   // a second finger ends the drag, without a click
        {
            mMouseHasMoved = true;
            forwardTouchAsMouse(QEvent::MouseButtonRelease, points.first(), event);
            if (!alive)
                return true;
        }
    }
    if (mTouch.pinching && points.size() >= 2 && !ending)
        pinchStep(points.at(0), points.at(1));
    else if (!mTouch.pinching && points.size() == 1)
    {
        const QEventPoint& point = points.first();
        if (point.state() == QEventPoint::Pressed)
            forwardTouchAsMouse(QEvent::MouseButtonPress, point, event);
        else if (point.state() == QEventPoint::Released)
            forwardTouchAsMouse(QEvent::MouseButtonRelease, point, event);
        else if (mTouch.mouseDown)
            forwardTouchAsMouse(QEvent::MouseMove, point, event);
    }
    if (!alive)
        return true;
    for (const QEventPoint& point : points)
        mTouch.positions[point.id()] = touchPosition(point);
    if (ending)
    {
        const bool mouseDown = mTouch.mouseDown;
        mTouch = {}; // first: the release may delete the plot
        if (mouseDown)
            forwardTouchAsMouse(QEvent::MouseButtonRelease, points.first(), event);
    }
    return true;
}

void QCustomPlot::forwardTouchAsMouse(QEvent::Type type, const QEventPoint& point,
                                      const QTouchEvent* touch)
{
    // On the mouse, not the touch screen: an event shares its point's state with its device, so a
    // mouse event on touch point 0 would end the touch sequence.
    const bool release = type == QEvent::MouseButtonRelease;
    QMouseEvent mouse(type, point.position(), point.scenePosition(), point.globalPosition(),
                      Qt::LeftButton, release ? Qt::NoButton : Qt::LeftButton, touch->modifiers(),
                      QPointingDevice::primaryPointingDevice());
    mTouch.mouseDown = !release; // first: the mouse handlers may delete the plot
    // Delivers before the event on this stack dies.
    const QCPEmissionScope scope(QCPEmissionScope::Kind::Event);
    if (type == QEvent::MouseButtonPress)
        mousePressEvent(&mouse);
    else if (release)
        mouseReleaseEvent(&mouse);
    else
        mouseMoveEvent(&mouse);
}

// A finger that did not move is where it was: some platforms report no position for it.
QPointF QCustomPlot::touchPosition(const QEventPoint& point) const
{
    return point.state() == QEventPoint::Stationary
        ? mTouch.positions.value(point.id(), point.position())
        : point.position();
}

void QCustomPlot::pinchStep(const QEventPoint& a, const QEventPoint& b)
{
    const QPointF posA = touchPosition(a), posB = touchPosition(b);
    const QPointF lastA = mTouch.positions.value(a.id(), posA);
    const QPointF lastB = mTouch.positions.value(b.id(), posB);
    const QPointF lastMid = (lastA + lastB) / 2;
    const QPointF mid = (posA + posB) / 2;
    const double lastSpan = QLineF(lastA, lastB).length();
    const double span = QLineF(posA, posB).length();
    // A rangeChanged slot may delete the axis rect, or the plot with it.
    const QPointer<QCustomPlot> alive(this);
    const QPointer<QCPAxisRect> rect = axisRectAtRaw(lastMid);
    if (!rect)
        return;
    if (mInteractions.testFlag(QCP::iRangeZoom) && lastSpan > 0 && span > 0)
        rect->zoomAt(lastMid, lastSpan / span);
    if (rect && mInteractions.testFlag(QCP::iRangeDrag))
        rect->panByPixels(mid - lastMid);
    if (alive)
        replot(rpQueuedReplot);
}

/*! \internal

  A native trackpad pinch (macOS): value() is the change in magnification.
*/
bool QCustomPlot::nativeGestureEvent(QNativeGestureEvent* event)
{
    if (event->gestureType() != Qt::ZoomNativeGesture)
        return false;
    QCPAxisRect* rect = axisRectAtRaw(event->position());
    if (!rect || !mInteractions.testFlag(QCP::iRangeZoom) || event->value() <= -1)
        return false; // left ignored: the parent widget gets the pinch
    // Before the zoom: QApplication ignores the event first, and an ignored one goes on to the
    // widget's parent through the widget, which a rangeChanged slot may have deleted.
    event->accept();
    const QPointer<QCustomPlot> alive(this); // a rangeChanged slot may delete the plot
    rect->zoomAt(event->position(), 1.0 / (1.0 + event->value()));
    if (alive)
        replot(rpQueuedReplot);
    return true;
}

/*! \internal

  Event handler for mouse wheel events. First, the \ref mouseWheel signal is emitted. Then
  determines the affected layerable and forwards the event to it.
*/
void QCustomPlot::wheelEvent(QWheelEvent* event)
{
    deliver(this, [this, event] { emit mouseWheel(event); });

    // forward event to layerable under cursor:
    for (const auto& candidate : guarded(layerableListAt(event->position(), false)))
    {
        if (!candidate)
            continue;
        event->accept(); // default impl of QCPLayerable's mouse events ignore the event, in that
                         // case propagate to next candidate in list
        candidate->wheelEvent(event);
        if (event->isAccepted())
            break;
    }
    event->accept(); // in case QCPLayerable reimplementation manipulates event accepted state. In
                     // QWidget event system, QCustomPlot wants to accept the event.
}

/*! \internal

  Event handler for key press events. Emits \ref keyPress first, then, unless a slot accepted the
  key, emits \ref deleteRequested on all selected items when the Delete or Backspace key is pressed.
*/
void QCustomPlot::keyPressEvent(QKeyEvent* event)
{
    // A rubber band being dragged gets the key first: Escape cancels it.
    if (mSelectionRect && mSelectionRect->isActive())
    {
        const QPointer<QCustomPlot> alive(this);
        mSelectionRect->keyPressEvent(event);
        if (!alive)
            return;
        if (!mSelectionRect || !mSelectionRect->isActive())
        {
            event->accept();
            return;
        }
    }

    // A cancel emits itemCanceled, and a slot may delete the plot.
    if (mCreationState)
    {
        const QPointer<QCustomPlot> alive(this);
        const bool creationHandled = mCreationState->handleKeyPress(event);
        if (!alive)
            return;
        if (creationHandled)
        {
            event->accept();
            return;
        }
    }

    // Delivered before the built-in handling below, so that a slot accepting the key stops it.
    if (!offerKey(event, &QCustomPlot::keyPress))
        return;
    if (event->isAccepted())
        return;

    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace)
    {
        for (const auto& item : guarded(mItems))
        {
            if (item && item->selected())
                deliver(item, [item = item.data()] { emit item->deleteRequested(); });
        }
    }
    QRhiWidget::keyPressEvent(event);
}

/*! \internal

  Event handler for key release events. Emits \ref keyRelease, so that a program holding keys while
  they are down learns that one came up.
*/
void QCustomPlot::keyReleaseEvent(QKeyEvent* event)
{
    if (!offerKey(event, &QCustomPlot::keyRelease))
        return;
    QRhiWidget::keyReleaseEvent(event);
}

/*! \internal

  Offers \a event to the slots of one of the key signals, \a signal. The scope flushes as it closes,
  so the slot runs before the caller goes on and its accept() is already known. Returns false when a
  slot deleted the plot: the event is accepted on the dead widget's behalf by the outer scope.
*/
bool QCustomPlot::offerKey(QKeyEvent* event, void (QCustomPlot::*signal)(QKeyEvent*))
{
    event->ignore(); // the plot hands the key to its parent, unless a slot takes it
    const QPointer<QCustomPlot> alive(this);
    {
        const QCPEmissionScope scope(QCPEmissionScope::Kind::Event);
        deliver(this, [this, event, signal] { (this->*signal)(event); });
    }
    return bool(alive);
}

/*! \internal

  This function draws the entire plot, including background pixmap, with the specified \a painter.
  It does not make use of the paint buffers like \ref replot, so this is the function typically
  used by saving/exporting methods such as \ref savePdf or \ref toPainter.

  Note that it does not fill the background with the background brush (as the user may specify with
  \ref setBackground(const QBrush &brush)), this is up to the respective functions calling this
  method.
*/
void QCustomPlot::draw(QCPPainter* painter)
{
    PROFILE_HERE_N("QCustomPlot::draw");
    // The scope first: a slot its flush runs is delivered after every pass closed, so a removal
    // from one is not a removal inside a pass. Each phase then holds its own pass, and the signals
    // between them (afterLayout) see none open: they are the documented hooks to remove from.
    const QCPEmissionScope scope;
    const QPointer<QCustomPlot> alive(this); // an afterLayout slot may delete the plot
    mFrameEpoch = qcp::nextFrameEpoch(); // an export frame remakes everyFrame() recordings once
    // No pass around the fit: getKeyRange()/getValueRange() are range queries, not draw, hit test or
    // layout virtuals, so a removal from one is treated here as it is on screen (see replot()).
    fitAutoscalingAxes(); // an export draws the data the widgets would: fit it first
    if (!alive)
        return;
    updateLayout();
    if (!alive)
        return;
    {
        const qcp::detail::PassScope pass(this);
        drawBackground(painter);
        // draw all layered objects (grid, axes, plottables, items, legend,...), over a snapshot: a
        // draw override may remove a layer, and the one after it is the next to paint.
        const QList<QCPLayer*> layers = mLayers;
        for (QCPLayer* const layer : layers)
        {
            if (!alive)
                return; // a draw deleted the plot, and every layer with it
            if (mLayers.contains(layer))
                layer->draw(painter);
        }
    }

    /* Debug code to draw all layout element rects
    for (QCPLayoutElement *el : findChildren<QCPLayoutElement*>())
    {
      painter->setBrush(Qt::NoBrush);
      painter->setPen(QPen(QColor(0, 0, 0, 100), 0, Qt::DashLine));
      painter->drawRect(el->rect());
      painter->setPen(QPen(QColor(255, 0, 0, 100), 0, Qt::DashLine));
      painter->drawRect(el->outerRect());
    }
    */
}

/*! \internal

  Performs the layout update steps defined by \ref QCPLayoutElement::UpdatePhase, by calling \ref
  QCPLayoutElement::updateLayout on the main plot layout.

  Here, the layout elements calculate their positions and margins, and prepare for the following
  draw call.
*/
// An export lays the plot out at its own size. Laying it out again for the screen keeps
// coordToPixel(), axis rects and hit tests describing the widget once the export returns.
void QCustomPlot::restoreViewportAfterExport(const QRect& screenViewport)
{
    setViewport(screenViewport);
    updateLayout();
}

void QCustomPlot::updateLayout()
{
    PROFILE_HERE_N("QCustomPlot::updateLayout");
    // A layout element's virtual may delete the plot: that is out of contract and reported by
    // ~QCustomPlot, and this check only keeps the afterLayout signal off a freed plot.
    const QPointer<QCustomPlot> alive(this);
    if (!runLayoutPass())
        return;
    // afterLayout is a documented hook, like beforeReplot: a slot that removes a part is legitimate,
    // so it runs after the pass closed, not inside it (see qcp::detail::PassScope).
    if (!alive)
        return;
    if (!emitReplotSignal(&QCustomPlot::afterLayout))
        return;
}

/*! \internal

  Places every layout element, inside one draw/hit test/layout pass. Returns false when the plot has
  no layout to place; a removal asked of an element's own updateLayout is reported, and it leaves
  the lists at once like any other removal, so the walk over the cells is a snapshot (see
  qcp::detail::PassScope).
*/
bool QCustomPlot::runLayoutPass()
{
    const qcp::detail::PassScope pass(this);
    QCPLayoutGrid* layout = plotLayoutRaw();
    if (!layout)
        return false;
    mAlignmentUnsettled = false;
    layout->updateLayout(QCPLayoutElement::upPreparation);
    layout->updateLayout(QCPLayoutElement::upMargins);
    layout->updateLayout(QCPLayoutElement::upLayout);
    settleAlignment(layout);
    return true;
}

/*! \internal

  An aligned element computes its margin from the outer rect of the pass before. When the pass
  moved that rect (the first layout, a resize), the margin and layout phases run again, so one
  replot or export already gives aligned edges. The ticks are not prepared again: the extra pass
  only places the edges.
*/
void QCustomPlot::settleAlignment(QCPLayoutGrid* layout)
{
    // Two passes settle every in-tree layout; a third covers a rect whose size follows its margin.
    constexpr int maxExtraPasses = 3;
    for (int pass = 0; pass < maxExtraPasses && std::exchange(mAlignmentUnsettled, false); ++pass)
    {
        layout->updateLayout(QCPLayoutElement::upMargins);
        layout->updateLayout(QCPLayoutElement::upLayout);
    }
    if (!std::exchange(mAlignmentUnsettled, false))
    {
        mUnsettledLayouts = 0;
        return;
    }
    // Still moving: the next replot carries on, once. A layout still moving after that oscillates
    // (a size that follows its own margin) and would replot forever.
    mUnsettledLayouts = qMin(mUnsettledLayouts + 1, 3); // 3: reported, quiet from now on
    if (mUnsettledLayouts == 1)
        requestRepaint();
    else if (mUnsettledLayouts == 2)
        qcp::reportMisuse(Q_FUNC_INFO, "an aligned layout never settles: an element's size follows "
                                       "its own margin");
}

/*! \internal

  Draws the viewport background pixmap of the plot.

  If a pixmap was provided via \ref setBackground, this function buffers the scaled version
  depending on \ref setBackgroundScaled and \ref setBackgroundScaledMode and then draws it inside
  the viewport with the provided \a painter. The scaled version is buffered in
  mScaledBackgroundPixmap to prevent expensive rescaling at every redraw. It is only updated, when
  the axis rect has changed in a way that requires a rescale of the background pixmap (this is
  dependent on the \ref setBackgroundScaledMode), or when a differend axis background pixmap was
  set.

  Note that this function does not draw a fill with the background brush
  (\ref setBackground(const QBrush &brush)) beneath the pixmap.

  \see setBackground, setBackgroundScaled, setBackgroundScaledMode
*/
void QCustomPlot::drawBackground(QCPPainter* painter)
{
    // Note: background color is handled in individual replot/save functions

    // draw background pixmap (on top of fill, if brush specified):
    PROFILE_HERE_N("QCustomPlot::drawBackground");
    if (!mBackgroundPixmap.isNull())
    {
        if (mBackgroundScaled)
        {
            // check whether mScaledBackground needs to be updated:
            QSize scaledSize(mBackgroundPixmap.size());
            scaledSize.scale(mViewport.size(), mBackgroundScaledMode);
            if (mScaledBackgroundPixmap.size() != scaledSize)
                mScaledBackgroundPixmap = mBackgroundPixmap.scaled(
                    mViewport.size(), mBackgroundScaledMode, Qt::SmoothTransformation);
            painter->drawPixmap(mViewport.topLeft(), mScaledBackgroundPixmap,
                                QRect(0, 0, mViewport.width(), mViewport.height())
                                    & mScaledBackgroundPixmap.rect());
        }
        else
        {
            painter->drawPixmap(mViewport.topLeft(), mBackgroundPixmap,
                                QRect(0, 0, mViewport.width(), mViewport.height()));
        }
    }
}

/*! \internal

  Goes through the layers and makes sure this QCustomPlot instance holds the correct number of
  paint buffers and that they have the correct configuration (size, pixel ratio, etc.).
  Allocations, reallocations and deletions of paint buffers are performed as necessary. It also
  associates the paint buffers with the layers, so they draw themselves into the right buffer when
  \ref QCPLayer::drawToPaintBuffer is called. This means it associates adjacent \ref
  QCPLayer::lmLogical layers to a mutual paint buffer and creates dedicated paint buffers for
  layers in \ref QCPLayer::lmBuffered mode.

  This method uses \ref createPaintBuffer to create new paint buffers.

  After this method, the paint buffers are empty (filled with \c Qt::transparent) and invalidated
  (so an attempt to replot only a single buffered layer causes a full replot).

  This method is called in every \ref replot call, prior to actually drawing the layers (into their
  associated paint buffer). If the paint buffers don't need changing/reallocating, this method
  basically leaves them alone and thus finishes very fast.
*/
void QCustomPlot::setupPaintBuffers()
{
    PROFILE_HERE;
    int bufferIndex = 0;
    if (mPaintBuffers.isEmpty())
        mPaintBuffers.append(QSharedPointer<QCPAbstractPaintBuffer>(createPaintBuffer("default")));

    for (int layerIndex = 0; layerIndex < mLayers.size(); ++layerIndex)
    {
        QCPLayer* layer = mLayers.at(layerIndex);
        if (layer->mode() == QCPLayer::lmLogical)
        {
            layer->mPaintBuffer = mPaintBuffers.at(bufferIndex).toWeakRef();
        }
        else if (layer->mode() == QCPLayer::lmBuffered)
        {
            ++bufferIndex;
            if (bufferIndex >= mPaintBuffers.size())
                mPaintBuffers.append(
                    QSharedPointer<QCPAbstractPaintBuffer>(createPaintBuffer(layer->name())));
            layer->mPaintBuffer = mPaintBuffers.at(bufferIndex).toWeakRef();
            if (layerIndex < mLayers.size() - 1
                && mLayers.at(layerIndex + 1)->mode()
                    == QCPLayer::lmLogical) // not last layer, and next one is logical, so prepare
                                            // another buffer for next layerables
            {
                ++bufferIndex;
                if (bufferIndex >= mPaintBuffers.size())
                    mPaintBuffers.append(QSharedPointer<QCPAbstractPaintBuffer>(
                        createPaintBuffer(layer->name() + "_logical")));
            }
        }
    }
    // remove unneeded buffers:
    while (mPaintBuffers.size() - 1 > bufferIndex)
        mPaintBuffers.removeLast();
    // resize buffers to viewport size and clear dirty ones:
    for (auto& buffer : mPaintBuffers)
    {
        buffer->setSize(viewport().size()); // may set contentDirty if size changed
        if (buffer->contentDirty())
        {
            // Check if all layers on this buffer can skip repaint via translation.
            // If so, the old content is still valid — the compositor shifts it.
            bool allCanTranslate = true;
            for (auto* layer : std::as_const(mLayers))
            {
                if (layer->mPaintBuffer.toStrongRef() == buffer)
                {
                    if (!layer->canSkipRepaintForTranslation())
                    {
                        allCanTranslate = false;
                        break;
                    }
                }
            }
            if (!allCanTranslate)
            {
                // If the buffer has plottables but none can produce content
                // right now (async pipeline hasn't delivered data), preserve
                // the stale buffer instead of clearing to transparent — avoids
                // a blank-frame blink while the pipeline catches up.
                // Buffers with no plottables (axes, legend) always clear.
                bool hasPlottables = false;
                bool anyCanProduce = false;
                bool hasAnyChildren = false;
                for (auto* layer : std::as_const(mLayers))
                {
                    if (layer->mPaintBuffer.toStrongRef() == buffer)
                    {
                        hasAnyChildren |= !layer->mChildren.isEmpty();
                        for (QCPPlottable* p : layer->plottableChildren())
                        {
                            hasPlottables = true;
                            if (p->canProduceContent())
                            {
                                anyCanProduce = true;
                                break;
                            }
                        }
                        if (anyCanProduce)
                            break;
                    }
                }
                if (!hasAnyChildren && !buffer->invalidated())
                {
                    buffer->setContentDirty(false);
                }
                else if (!hasPlottables || anyCanProduce)
                {
                    buffer->clear(Qt::transparent);
                    buffer->setInvalidated();
                }
                else
                {
                    // Plottables exist but none can produce content (async
                    // pipeline busy). Skip both clearing and redrawing so
                    // the stale frame stays on screen instead of blinking.
                    buffer->setContentDirty(false);
                }
            }
        }
    }
}

/*! \internal

  This method is used by \ref setupPaintBuffers when it needs to create new paint buffers.

  Creates a new \ref QCPPaintBufferPixmap initialized with the proper size and device pixel ratio,
  and returns it.
*/
QCPAbstractPaintBuffer* QCustomPlot::createPaintBuffer(const QString& layerName)
{
    if (mRhi)
        return new QCPPaintBufferRhi(viewport().size(), mBufferDevicePixelRatio, layerName, mRhi);
    return new QCPPaintBufferPixmap(viewport().size(), mBufferDevicePixelRatio, layerName);
}

/*!
  This method returns whether any of the paint buffers held by this QCustomPlot instance are
  invalidated.

  If any buffer is invalidated, a partial replot (\ref QCPLayer::replot) is not allowed and always
  causes a full replot (\ref QCustomPlot::replot) of all layers. This is the case when for example
  the layer order has changed, new layers were added or removed, layer modes were changed (\ref
  QCPLayer::setMode), or layerables were added or removed.

  \see QCPAbstractPaintBuffer::setInvalidated
*/
bool QCustomPlot::hasInvalidatedPaintBuffers()
{
    for (auto& buffer : mPaintBuffers)
    {
        if (buffer->invalidated())
            return true;
    }
    return false;
}

void QCustomPlot::ensureAtLeastOneBufferDirty()
{
    for (const auto& b : mPaintBuffers)
    {
        if (b->contentDirty())
            return;
    }
    // No buffer is dirty — use markAffectedLayersDirty() to precisely dirty
    // only range-dependent layers (axes, grid, plottables), skipping static
    // buffers (background, empty overlay) to avoid needless memset clears.
    for (auto* ar : axisRectsRaw())
        ar->markAffectedLayersDirty();
    // Fallback if nothing got dirtied (e.g. no axis rects)
    for (const auto& b : mPaintBuffers)
    {
        if (b->contentDirty())
            return;
    }
    for (auto& b : mPaintBuffers)
        b->setContentDirty(true);
}

/*! \internal

  This method is used by \ref QCPAxisRect::removeAxis to report removed axes to the QCustomPlot. The
  default axis members are dropped here, as in 2.x: the systems that map through the axis are
  deleted right after this hook, so a slot on their destroyed() finds the plot's own axis gone.
*/
void QCustomPlot::axisRemoved(QCPAxis* axis)
{
    // The object each member names, not the live answer: the axis is reported while it leaves, and
    // reads as gone through a handle by then.
    if (xAxis.object() == axis)
        xAxis = nullptr;
    if (yAxis.object() == axis)
        yAxis = nullptr;
    if (xAxis2.object() == axis)
        xAxis2 = nullptr;
    if (yAxis2.object() == axis)
        yAxis2 = nullptr;
}

/*! \internal

  This method is used by the \ref QCPLegend destructor to report legend removal to the
  QCustomPlot. The default legend member is dropped here, as in 2.x.
*/
void QCustomPlot::legendRemoved(QCPLegend* legend)
{
    if (this->legend.object() == legend)
        this->legend = nullptr;
}

/*! \internal

  This slot is connected to the selection rect's \ref QCPSelectionRect::accepted signal when \ref
  setSelectionRectMode is set to \ref QCP::srmSelect.

  First, it determines which axis rect was the origin of the selection rect judging by the starting
  point of the selection. Then it goes through the plottables (\ref QCPPlottable1D to be
  precise) associated with that axis rect and finds the data points that are in \a rect. It does
  this by querying their \ref QCPPlottable1D::selectTestRect method.

  Then, the actual selection is done by calling the plottables' \ref
  QCPPlottable::selectEvent, placing the found selected data points in the \a details
  parameter as <tt>QVariant(\ref QCPDataSelection)</tt>. All plottables that weren't touched by \a
  rect receive a \ref QCPPlottable::deselectEvent.

  \see processRectZoom
*/
void QCustomPlot::processRectSelection(QRect rect, QMouseEvent* event)
{
    using SelectionCandidate = QPair<QPointer<QCPPlottable>, QCPDataSelection>;
    using SelectionCandidates = QMultiMap<int, SelectionCandidate>; // map key is number of selected data points, so we have selections sorted by size

    const QPointer<QCustomPlot> alive(this); // a (de)selection slot may delete the plot
    bool selectionStateChanged = false;

    if (mInteractions.testFlag(QCP::iSelectPlottables))
    {
        SelectionCandidates potentialSelections;
        QRectF rectF(rect.normalized());
        if (QCPArea* affectedArea = areaAtRaw(rectF.topLeft()))
        {
            // determine plottables that were hit by the rect and thus are candidates for selection,
            // in the plot's own order as 2.x collected them: going system by system would hand the
            // same plottables over grouped by system instead.
            for (auto plottable : std::as_const(mPlottables))
            {
                if (!plottable->system() || plottable->system()->area() != affectedArea)
                    continue;
                if (QCPPlottableInterface1D* plottableInterface = plottable->interface1D().get())
                {
                    QCPDataSelection dataSel = plottableInterface->selectTestRect(rectF, true);
                    if (!dataSel.isEmpty())
                        potentialSelections.insert(dataSel.dataPointCount(),
                                                   SelectionCandidate(plottable, dataSel));
                }
            }

            if (!mInteractions.testFlag(QCP::iMultiSelect))
            {
                // only leave plottable with most selected points in map, since we will only select
                // a single plottable:
                if (!potentialSelections.isEmpty())
                {
                    SelectionCandidates::iterator it = potentialSelections.begin();
                    while (it
                           != std::prev(potentialSelections.end())) // erase all except last element
                        it = potentialSelections.erase(it);
                }
            }

            bool additive = event->modifiers().testFlag(mMultiSelectModifier);
            // deselect all other layerables if not additive selection, except the plottable
            // selected afterwards:
            if (!additive)
                selectionStateChanged |= deselectAllExcept(
                    potentialSelections.isEmpty() ? nullptr
                                                  : potentialSelections.constBegin()->first.data());

            // go through selections in reverse (largest selection first) and emit select events:
            SelectionCandidates::const_iterator it = potentialSelections.constEnd();
            while (it != potentialSelections.constBegin())
            {
                --it;
                QCPPlottable* plottable = it.value().first;
                if (plottable && mInteractions.testFlag(plottable->selectionCategory()))
                {
                    bool selChanged = false;
                    plottable->selectEvent(event, additive, QVariant::fromValue(it.value().second),
                                           &selChanged);
                    selectionStateChanged |= selChanged;
                }
            }
        }
    }

    if (!alive)
        return;
    if (selectionStateChanged)
        announceUserSelection();
    else if (QCPLayer* band = mSelectionRect ? mSelectionRect->layer() : nullptr)
        band->replot();
}

/*! \internal

  This slot is connected to the selection rect's \ref QCPSelectionRect::accepted signal when \ref
  setSelectionRectMode is set to \ref QCP::srmZoom.

  It determines which axis rect was the origin of the selection rect judging by the starting point
  of the selection, and then zooms the axes defined via \ref QCPAxisRect::setRangeZoomAxes to the
  provided \a rect (see \ref QCPAxisRect::zoom).

  \see processRectSelection
*/
void QCustomPlot::processRectZoom(QRect rect, [[maybe_unused]] QMouseEvent* event)
{
    if (QCPAxisRect* axisRect = qobject_cast<QCPAxisRect*>(areaAtRaw(rect.topLeft())))
    {
        QList<QCPHandle<QCPAxis>> affectedAxes;
        for (Qt::Orientation orientation : { Qt::Horizontal, Qt::Vertical })
            for (const QCPHandle<QCPAxis>& axis : axisRect->rangeZoomAxes(orientation))
                affectedAxes.append(axis);
        affectedAxes.removeIf([](const QCPHandle<QCPAxis>& axis) { return !axis; });
        const QPointer<QCustomPlot> alive(this); // a rangeChanged slot may delete the plot
        axisRect->zoom(QRectF(rect), affectedAxes);
        if (!alive)
            return;
    }
    replot(rpQueuedReplot); // always replot to make selection rect disappear
}

/*! \internal

  This method is called when a simple left mouse click was detected on the QCustomPlot surface.

  It first determines the layerable that was hit by the click, and then calls its \ref
  QCPLayerable::selectEvent. All other layerables receive a QCPLayerable::deselectEvent (unless the
  multi-select modifier was pressed, see \ref setMultiSelectModifier).

  In this method the hit layerable is determined a second time using \ref layerableAt (after the
  one in \ref mousePressEvent), because we want \a onlySelectable set to true this time. This
  implies that the mouse event grabber (mMouseEventLayerable) may be a different one from the
  clicked layerable determined here. For example, if a non-selectable layerable is in front of a
  selectable layerable at the click position, the front layerable will receive mouse events but the
  selectable one in the back will receive the \ref QCPLayerable::selectEvent.

  \see processRectSelection, QCPLayerable::selectTest
*/
void QCustomPlot::processPointSelection(QMouseEvent* event)
{
    const QPointer<QCustomPlot> alive(this); // a (de)selection slot may delete the plot
    QVariant details;
    const QPointer<QCPLayerable> clickedLayerable = layerableAt(event->pos(), true, &details);
    bool selectionStateChanged = false;
    bool additive = mInteractions.testFlag(QCP::iMultiSelect)
        && event->modifiers().testFlag(mMultiSelectModifier);
    // deselect all other layerables if not additive selection:
    if (!additive)
        selectionStateChanged |= deselectAllExcept(clickedLayerable);
    if (clickedLayerable && mInteractions.testFlag(clickedLayerable->selectionCategory()))
    {
        // a layerable was actually clicked, call its selectEvent:
        bool selChanged = false;
        clickedLayerable->selectEvent(event, additive, details, &selChanged);
        selectionStateChanged |= selChanged;
    }
    if (alive && selectionStateChanged)
        announceUserSelection();
}

void QCustomPlot::announceUserSelection()
{
    replot(rpQueuedReplot);
    qcpEmit(this, this, &QCustomPlot::selectionChangedByUser); // last: a slot may delete the plot
}

/*! \internal

  Registers the specified plottable with this QCustomPlot and, if \ref setAutoAddPlottableToLegend
  is enabled, adds it to the legend (QCustomPlot::legend). QCustomPlot takes ownership of the
  plottable.

  Returns true on success, i.e. when \a plottable isn't already in this plot and the parent plot of
  \a plottable is this QCustomPlot.

  This method is called automatically in the QCPPlottable base class constructor.
*/
bool QCustomPlot::registerPlottable(QCPPlottable* plottable)
{
    if (isBeingDestroyed())
        return false;
    if (mPlottables.contains(plottable))
    {
        qDebug() << Q_FUNC_INFO << "plottable already added to this QCustomPlot:"
                 << reinterpret_cast<quintptr>(plottable);
        return false;
    }
    if (plottable->parentPlot() != this)
    {
        qDebug() << Q_FUNC_INFO << "plottable not created with this QCustomPlot as parent:"
                 << reinterpret_cast<quintptr>(plottable);
        return false;
    }

    mPlottables.append(plottable);
    // possibly add plottable to legend:
    if (mAutoAddPlottableToLegend && legend && plottable->legendAllowed())
    {
        const bool added = plottable->addToLegend(QCPHandle<QCPLegend>(legend));
        // The legend here may be on its way out: a slot the legend's teardown runs can add a
        // plottable, and the row is then refused quietly. Every live participant answers, so the
        // row is there (or the legend already had one) or the registration is a real misuse.
        if (!qcp::detail::goingAway(legend.get()) && !qcp::detail::goingAway(this)
            && !qcp::detail::goingAway(plottable))
            QCP_CHECK(added || legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(plottable)),
                      "a live legend takes every plottable it allows");
    }
    if (!plottable->layer()) // usually the layer is already set in the constructor of the plottable
                             // (via QCPLayerable constructor)
        plottable->setLayerRaw(mCurrentLayer.get());
    return true;
}

bool QCustomPlot::registerJoinedPlottable(QCPPlottable* plottable)
{
    if (!plottable)
        return false;
    if (plottable->mRegisteredPlot == this)
        return true;
    if (isBeingDestroyed())
        return false;
    if (!registerPlottable(plottable))
        return false;
    plottable->mRegisteredPlot = this;
    if (auto* graph = qobject_cast<QCPGraph*>(plottable))
        QCP_CHECK(registerGraph(graph), "the plot cannot register a graph it made");
    // The scale it followed belonged to the plot it left: join the new rect's, as a fresh one does,
    // unless it chose a scale or none (followKeyAxisRectScale() then does nothing).
    if (auto* mapped = qobject_cast<QCPColorMapped*>(plottable);
        mapped && mapped->joinsOnArrival())
        mapped->followKeyAxisRectScale();
    return true;
}

/*! \internal

  In order to maintain the simplified graph interface of QCustomPlot, this method is called by the
  QCPGraph constructor to register itself with this QCustomPlot's internal graph list. Returns true
  on success, i.e. if \a graph is valid and wasn't already registered with this QCustomPlot.

  This graph specific registration happens in addition to the call to \ref registerPlottable by the
  QCPPlottable base class.
*/
bool QCustomPlot::registerGraph(QCPGraph* graph)
{
    if (isBeingDestroyed()) // the plot is going: quiet, as registerPlottable is
        return false;
    if (!graph)
    {
        qDebug() << Q_FUNC_INFO << "passed graph is zero";
        return false;
    }
    if (mGraphs.contains(graph))
    {
        qDebug() << Q_FUNC_INFO << "graph already registered with this QCustomPlot";
        return false;
    }

    mGraphs.append(graph);
    return true;
}

/*! \internal

  Called by the destructor of \a item: a plain delete (or deleteLater) leaves no dead pointer in
  the item list.
*/
void QCustomPlot::itemDestroyed(QCPItem* item)
{
    // simplify: one linear search per deleted item (~1 us at 10k items, the order of Qt's own
    // children search). item(index) needs the order; an index stored on the item or tombstones
    // would make it O(1) if one-by-one deletes of very large sets ever matter.
    mItems.removeOne(item);
    ++mItemsEpoch;
}

/*! \internal

  Registers the specified item with this QCustomPlot. QCustomPlot takes ownership of the item.

  Returns true on success, i.e. when \a item wasn't already in the plot and the parent plot of \a
  item is this QCustomPlot.

  This method is called automatically in the QCPItem base class constructor.
*/
bool QCustomPlot::registerItem(QCPItem* item)
{
    if (isBeingDestroyed())
        return false;
    // A live item knows the plot that lists it (registerItem sets it below, detach clears it), so
    // the duplicate test needs no scan.
    if (item->mRegisteredPlot == this)
    {
        qDebug() << Q_FUNC_INFO
                 << "item already added to this QCustomPlot:" << reinterpret_cast<quintptr>(item);
        return false;
    }
    if (item->parentPlot() != this)
    {
        qDebug() << Q_FUNC_INFO << "item not created with this QCustomPlot as parent:"
                 << reinterpret_cast<quintptr>(item);
        return false;
    }

    mItems.append(item);
    // Items annotate the data, so they go to the "annotations" layer whatever the current layer
    // is (a user who removed that layer keeps the current-layer default). An explicit setLayer
    // afterwards still moves them.
    if (const QCPHandle<QCPLayer> annotations = layer(QLatin1String("annotations")))
        item->setLayer(annotations);
    else if (!item->layer())
        item->setLayerRaw(mCurrentLayer.get());
    return true;
}

/*! \internal

  Assigns all layers their index (QCPLayer::mIndex) in the mLayers list. This method is thus called
  after every operation that changes the layer indices, like layer removal, layer creation, layer
  moving.
*/
void QCustomPlot::updateLayerIndices() const
{
    for (int i = 0; i < mLayers.size(); ++i)
        mLayers.at(i)->mIndex = i;
}

/*! \internal

  Returns every layerable hit at pixel position \a pos, topmost first: the one rule behind the
  press, the double-click, the wheel and the selection.

  \a action says what the hit is for: Select skips the layerables that cannot be selected (a
  layerable says so by returning -1 from selectTest() when only selectable ones are asked for),
  Press takes any layerable that is hit, and a wheel asks for Press too. A layerable is hit when its
  selectTest() distance is below the selection tolerance, whatever the action: there is no
  "anywhere in my rectangle" shortcut any more.

  Precedence is the mouse grabber (mMouseEventLayerable, which the event handlers consult before
  this list), then this list. The axis rect lies under the drawables, so it comes last: its own
  drag and its wheel zoom win whenever no drawable above it accepts the event.

  \see layerableAt, layerableListAt
*/
QList<QCPHit> QCustomPlot::hitsAt(const QPointF& pos, QCPHitAction action) const
{
    const qcp::detail::PassScope pass(this);
    // A selectTest is a user virtual: it may remove what it is asked about, or delete the plot.
    const QPointer<QCustomPlot> alive(const_cast<QCustomPlot*>(this));
    const bool onlySelectable = action == QCPHitAction::Select;
    const double tol = selectionTolerance();
    QList<QCPHit> result;
    // The layer each hit came from, one per entry of \a result: a later selectTest may remove that
    // layerable, and only its layer's live list can tell without reading it.
    QList<const QCPLayer*> owners;
    // A snapshot, topmost first: a selectTest may remove a layer or a layerable, and the walk must
    // neither skip the next entry nor read one that left (a removal is retired, not freed).
    const QList<QCPLayer*> layers = mLayers;
    for (int layerIndex = layers.size() - 1; layerIndex >= 0; --layerIndex)
    {
        const QCPLayer* layer = layers.at(layerIndex);
        if (!mLayers.contains(layer))
            continue; // removed by a selectTest of a layerable above
        const QList<QCPLayerable*> layerables = layer->childrenRaw();
        // One tree lookup per layer, for the click point inflated by the selection tolerance: an
        // indexed item whose box misses it cannot be hit, so its selectTest() is not called. A copy,
        // because a selectTest may add a child and have the layer rebuild that cache underneath.
        const std::vector<std::uint8_t> candidates
            = mItemIndexing && !layerables.isEmpty()
            ? layer->itemCandidates(QRectF(pos, QSizeF(0, 0)).adjusted(-tol, -tol, tol, tol))
            : std::vector<std::uint8_t>();
        for (int i = layerables.size() - 1; i >= 0; --i)
        {
            QCPLayerable* layerable = layerables.at(i);
            if (!candidates.empty() && !candidates[static_cast<std::size_t>(i)])
                continue;
            // A plain delete frees at once, where a removal only retires: ask the layer's list
            // before reading the object, then whether it is still the one this layer holds.
            if (!layer->stillHolds(layerable, layerables))
                continue;
            if (qcp::detail::goingAway(layerable) || layerable->layer().get() != layer)
                continue;
            if (!layerable->realVisibility())
                continue;
            if (layerable->mouseTransparent())
                continue;
            QVariant details;
            const double dist = layerable->selectTest(pos, onlySelectable, &details);
            if (!alive)
                return {}; // the selectTest deleted the plot, and every hit with it
            if (!mLayers.contains(layer))
                break; // ... or removed the layer this one came from, so no hit above survives
            if (dist >= 0 && dist < tol)
            {
                result.append({ layerable, details });
                owners.append(layer);
            }
        }
    }
    // A later selectTest may have removed, or plainly deleted, a layerable an earlier one hit: its
    // layer's live list answers for it, by pointer, without reading it. A layer that left takes its
    // hits with it. What left is not handed to the mouse handlers.
    QList<QCPHit> kept;
    for (int i = 0; i < result.size(); ++i)
    {
        const QCPHit& hit = result.at(i);
        const QCPLayer* const owner = owners.at(i);
        if (mLayers.contains(owner) && owner->hasChild(hit.layerable)
            && !qcp::detail::goingAway(hit.layerable))
            kept.append(hit);
    }
    return kept;
}

/*! \internal

  Returns the top-most layerable at pixel position \a pos. If \a onlySelectable is set to true,
  only those layerables that are selectable will be considered. (Layerable subclasses communicate
  their selectability via the QCPLayerable::selectTest method, by returning -1.) This is the first
  entry of \ref hitsAt, with action Select when \a onlySelectable is set and Press otherwise.

  \a selectionDetails is an output parameter that contains selection specifics of the affected
  layerable. This is useful if the respective layerable shall be given a subsequent
  QCPLayerable::selectEvent (like in \ref mouseReleaseEvent). \a selectionDetails usually contains
  information about which part of the layerable was hit, in multi-part layerables (e.g.
  QCPAxis::SelectablePart). If the layerable is a plottable, \a selectionDetails contains a \ref
  QCPDataSelection instance with the single data point which is closest to \a pos.

  \see layerableListAt, layoutElementAt, axisRectAt
*/
QCPLayerable* QCustomPlot::layerableAt(const QPointF& pos, bool onlySelectable,
                                       QVariant* selectionDetails) const
{
    const QList<QCPHit> hits
        = hitsAt(pos, onlySelectable ? QCPHitAction::Select : QCPHitAction::Press);
    if (hits.isEmpty())
        return nullptr;
    if (selectionDetails)
        *selectionDetails = hits.first().details;
    return hits.first().layerable;
}

/*! \internal

  Returns the layerables at pixel position \a pos. If \a onlySelectable is set to true, only those
  layerables that are selectable will be considered. (Layerable subclasses communicate their
  selectability via the QCPLayerable::selectTest method, by returning -1.)

  The returned list is sorted by the layerable/drawing order such that the layerable that appears
  on top in the plot is at index 0 of the returned list. If you only need to know the top
  layerable, rather use \ref layerableAt. This is \ref hitsAt with action Select when \a
  onlySelectable is set and Press otherwise.

  \a selectionDetails is an output parameter that contains selection specifics of the affected
  layerable. This is useful if the respective layerable shall be given a subsequent
  QCPLayerable::selectEvent (like in \ref mouseReleaseEvent). \a selectionDetails usually contains
  information about which part of the layerable was hit, in multi-part layerables (e.g.
  QCPAxis::SelectablePart). If the layerable is a plottable, \a selectionDetails contains a \ref
  QCPDataSelection instance with the single data point which is closest to \a pos.

  \see layerableAt, layoutElementAt, axisRectAt
*/
QList<QCPLayerable*> QCustomPlot::layerableListAt(const QPointF& pos, bool onlySelectable,
                                                  QList<QVariant>* selectionDetails) const
{
    QList<QCPLayerable*> result;
    for (const QCPHit& hit :
         hitsAt(pos, onlySelectable ? QCPHitAction::Select : QCPHitAction::Press))
    {
        result.append(hit.layerable);
        if (selectionDetails)
            selectionDetails->append(hit.details);
    }
    return result;
}

/*!
  Saves the plot to a rastered image file \a fileName in the image format \a format. The plot is
  sized to \a width and \a height in pixels and scaled with \a scale. (width 100 and scale 2.0 lead
  to a full resolution file with width 200.) If the \a format supports compression, \a quality may
  be between 0 and 100 to control it.

  Returns true on success. If this function fails, most likely the given \a format isn't supported
  by the system, see Qt docs about QImageWriter::supportedImageFormats().

  The \a resolution will be written to the image file header (if the file format supports this) and
  has no direct consequence for the quality or the pixel size. However, if opening the image with a
  tool which respects the metadata, it will be able to scale the image to match either a given size
  in real units of length (inch, centimeters, etc.), or the target display DPI. You can specify in
  which units \a resolution is given, by setting \a resolutionUnit. The \a resolution is converted
  to the format's expected resolution unit internally.

  \see saveBmp, saveJpg, savePng, savePdf
*/
bool QCustomPlot::saveRastered(const QString& fileName, int width, int height, double scale,
                               const char* format, int quality, int resolution,
                               QCP::ResolutionUnit resolutionUnit)
{
    QImage buffer = toPixmap(width, height, scale).toImage();

    int dotsPerMeter = 0;
    switch (resolutionUnit)
    {
        case QCP::ruDotsPerMeter:
            dotsPerMeter = resolution;
            break;
        case QCP::ruDotsPerCentimeter:
            dotsPerMeter = resolution * 100;
            break;
        case QCP::ruDotsPerInch:
            dotsPerMeter = int(resolution / 0.0254);
            break;
    }
    buffer.setDotsPerMeterX(dotsPerMeter); // this is saved together with some image formats, e.g.
                                           // PNG, and is relevant when opening image in other tools
    buffer.setDotsPerMeterY(dotsPerMeter); // this is saved together with some image formats, e.g.
                                           // PNG, and is relevant when opening image in other tools
    if (!buffer.isNull())
        return buffer.save(fileName, format, quality);
    else
        return false;
}

/*!
  Renders the plot to a pixmap and returns it.

  The plot is sized to \a width and \a height in pixels and scaled with \a scale. (width 100 and
  scale 2.0 lead to a full resolution pixmap with width 200.)

  \see toPainter, saveRastered, saveBmp, savePng, saveJpg, savePdf
*/
QPixmap QCustomPlot::toPixmap(int width, int height, double scale)
{
    const QCPEmissionScope scope;
    const QPointer<QCustomPlot> alive(this); // an afterLayout slot may delete the plot
    settle();
    if (!alive)
        return QPixmap();
    // Temporarily mutates mViewport for export. Safe because single-threaded and mReplotting
    // prevents recursive replot. Viewport is restored before returning.
    int newWidth, newHeight;
    if (width == 0 || height == 0)
    {
        newWidth = this->width();
        newHeight = this->height();
    }
    else
    {
        newWidth = width;
        newHeight = height;
    }
    int scaledWidth = qRound(scale * newWidth);
    int scaledHeight = qRound(scale * newHeight);
    QCP_CHECK_OR_RETURN(scaledWidth > 0 && scaledHeight > 0,
                        "cannot export a plot with a zero size", QPixmap());

    QPixmap result(scaledWidth, scaledHeight);
    result.fill(mBackgroundBrush.style() == Qt::SolidPattern
                    ? mBackgroundBrush.color()
                    : Qt::transparent); // if using non-solid pattern, make transparent now and draw
                                        // brush pattern later
    QCPPainter painter;
    if (!painter.begin(&result)) // might happen if pixmap has width or height zero
    {
        qDebug() << Q_FUNC_INFO << "Couldn't activate painter on pixmap";
        return QPixmap();
    }
    syncViewportToWidgetSize();
    QRect oldViewport = viewport();
    setViewport(QRect(0, 0, newWidth, newHeight));
    painter.setMode(QCPPainter::pmNoCaching);
    if (!qFuzzyCompare(scale, 1.0))
    {
        if (scale > 1.0) // for scale < 1 we always want cosmetic pens where possible, because
                         // else lines might disappear for very small scales
            painter.setMode(QCPPainter::pmNonCosmetic);
        painter.scale(scale, scale);
    }
    if (mBackgroundBrush.style() != Qt::SolidPattern
        && mBackgroundBrush.style()
            != Qt::NoBrush) // solid fills were done a few lines above with QPixmap::fill
        painter.fillRect(mViewport, mBackgroundBrush);
    draw(&painter);
    if (alive)
        restoreViewportAfterExport(oldViewport);
    painter.end();
    return result;
}

/*!
  Renders the plot using the passed \a painter.

  The plot is sized to \a width and \a height in pixels. If the \a painter's scale is not 1.0, the
  resulting plot will appear scaled accordingly.

  \note If you are restricted to using a QPainter (instead of QCPPainter), create a temporary
  QPicture and open a QCPPainter on it. Then call \ref toPainter with this QCPPainter. After ending
  the paint operation on the picture, draw it with the QPainter. This will reproduce the painter
  actions the QCPPainter took, with a QPainter.

  \see toPixmap
*/
void QCustomPlot::toPainter(QCPPainter* painter, int width, int height)
{
    const QCPEmissionScope scope;
    const QPointer<QCustomPlot> alive(this); // an afterLayout slot may delete the plot
    settle();
    if (!alive)
        return;
    // this method is somewhat similar to toPixmap. Change something here, and a change in toPixmap
    // might be necessary, too.
    int newWidth, newHeight;
    if (width == 0 || height == 0)
    {
        newWidth = this->width();
        newHeight = this->height();
    }
    else
    {
        newWidth = width;
        newHeight = height;
    }

    if (painter->isActive())
    {
        syncViewportToWidgetSize();
        QRect oldViewport = viewport();
        setViewport(QRect(0, 0, newWidth, newHeight));
        painter->setMode(QCPPainter::pmNoCaching);
        if (mBackgroundBrush.style()
            != Qt::NoBrush) // unlike in toPixmap, we can't do QPixmap::fill for Qt::SolidPattern
                            // brush style, so we also draw solid fills with fillRect here
            painter->fillRect(mViewport, mBackgroundBrush);
        draw(painter);
        if (alive)
            restoreViewportAfterExport(oldViewport);
    }
    else
        qDebug() << Q_FUNC_INFO << "Passed painter is not active";
}

// The owner of each family removes its member (see qcp::detail::removeObject in handle.h).
namespace qcp::detail
{
void removeObject(QCPPlottable& plottable)
{
    // One rule for every family: a slot a destructor ran may ask for the removal again, and the
    // object is already on its way out (see QCPTeardown).
    if (qcp::detail::goingAway(&plottable))
        return;
    if (QCustomPlot* const plot = plottable.parentPlot().get())
        plot->removePlottable(QCPHandle<QCPPlottable>(&plottable));
    else
        retire(std::unique_ptr<QCPPlottable>(&plottable), nullptr);
}
void removeObject(QCPItem& item)
{
    if (qcp::detail::goingAway(&item))
        return;
    if (QCustomPlot* const plot = item.parentPlot().get())
        plot->removeItem(QCPHandle<QCPItem>(&item));
    else
        retire(std::unique_ptr<QCPItem>(&item), nullptr);
}
void removeObject(QCPBarsGroup& group)
{
    if (qcp::detail::goingAway(&group))
        return;
    // The plot owns no group list, and a group is a child of the plot that built it: the parent is
    // the plot whose scope the clears wait for. The take unparents the group and clears it.
    qcp::detail::takeAndRetire(&group, [&group] { return group.takeGroup(); },
                               qobject_cast<QCustomPlot*>(group.parent()));
}
void removeObject(QCPPlottableGroup& group)
{
    if (qcp::detail::goingAway(&group))
        return;
    if (QCustomPlot* const plot = group.parentPlot().get())
        plot->removePlottableGroup(QCPHandle<QCPPlottableGroup>(&group));
    else
        qcp::detail::takeAndRetire(&group, [&group] { return group.takeGroup(); }, nullptr);
}

void removeObject(QCPAxis& axis)
{
    if (qcp::detail::goingAway(&axis))
        return;
    if (QCPAxisRect* rect = axis.axisRect())
        rect->removeAxis(QCPHandle<QCPAxis>(&axis));
    else
        retire(std::unique_ptr<QCPAxis>(&axis), nullptr);
}

void removeObject(QCPLayer& layer)
{
    if (qcp::detail::goingAway(&layer))
        return;
    if (QCustomPlot* plot = layer.parentPlot())
    {
        plot->removeLayer(QCPHandle<QCPLayer>(&layer));
    }
    else
        retire(std::unique_ptr<QCPLayer>(&layer), nullptr);
}

void removeObject(QCPLayoutElement& element)
{
    // A slot run by a destructor reaches an element that is going: it must not be deleted twice.
    if (qcp::detail::goingAway(&element))
        return;
    // The element's layout takes it out and frees it later, like its own remove() (see
    // QCPLayout::removeAt).
    if (QCPLayout* layout = element.layout())
    {
        QCP_CHECK(layout->remove(QCPHandle<QCPLayoutElement>(&element)),
                  "the layout cannot let the element go");
        return;
    }
    // An area's inset layout is a piece of the area, like a label layer, not a part the plot hands
    // out: the area keeps its raw pointer to it and draws into it on every layout pass, so freeing
    // it on its own would leave the area writing into freed memory and freeing it a second time.
    // The question is identity, not liveness: a retired area still owns its inset layout, and its
    // own free is what frees it, so a slot running then must be answered quietly (Rule B) instead of
    // taking the inset out from under the area that is about to free it.
    if (const auto* const area = qobject_cast<QCPArea*>(element.parentLayerable().object());
        area && area->insetLayout().object() == &element)
    {
        if (qcp::detail::goingAway(area))
            return;
        qcp::reportMisuse(Q_FUNC_INFO,
                          "an area's inset layout goes with its area: remove its elements instead");
        return;
    }
    // What is left is a decoration its owner names (a rect's title) or an element no layout holds.
    // It leaves through the one take funnel, so the scope its slots wait for, the pass report and
    // the plot's memory of the retired object are the ones every other removal has. The element is
    // marked retired by the take, once the lambda returns. A loose layout clears its rows there and
    // is itself the announcer they would come from, so those announcements are queued and then
    // skipped: the object that would send them is already on its way out.
    const QPointer<QCPLayerable> owner(element.parentLayerable().get());
    const QCPHandle<QCustomPlot> plot = element.parentPlot();
    qcp::detail::takeAndRetire(
        &element,
        [&element, owner] {
            // A layout takes what it holds with it: its cells leave the plot here, so that nothing
            // reads them through a layout that is only waiting for its free.
            if (auto* const layout = dynamic_cast<QCPLayout*>(&element))
                layout->clear();
            // Unparented before the leave path runs, which queues slots: a slot that deletes the
            // plot must not free the element as its child, half way through the leave.
            element.setParent(nullptr);
            element.leaveThePlot();
            element.setParentLayerable(nullptr);
            // The owner drops the decoration before its free: a pending free would keep answering
            // for a title that no longer belongs to anything.
            if (owner)
                owner->decorationLeft(&element);
            return std::unique_ptr<QObject>(&element);
        },
        plot.get());
}
} // namespace qcp::detail
