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

#ifndef QCP_CORE_H
#define QCP_CORE_H

#include "axis/axis.h"
#include "coords.h"
#include "axis/range.h"
#include "global.h"
#include <chrono>
#include "handle-ops.h"
#include "items/item.h"
#include "layoutelements/axisrect-grid.h"
#include "layoutelements/layoutelement-axisrect.h"
#include "painting/paintbuffer.h"
#include "plottables/plottable-group.h"
#include "plottables/plottable.h"
#include "retire.h"
#include "selectionrect.h"
#include "signal-delivery.h"
#include "theme.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QRhiWidget>
#include <QTimer>
#include <atomic>
#include <concepts>
#include <functional>
#include <memory>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>

class QCPPainter;
class QCPLayer;
class QCPPaintBufferRhi;
class QKeyEvent;
class QInputEvent;
class QCPItem;
class QCPAxis;
class QCPArea;
class QCPAxisRect;
class QCPPolarArea;
class QCPGraph;
class QCPLegend;
class QCPLegendItem;
class QCPBarsGroup;
class QCPPlottableGroup;
class QRhi;
class QRhiCommandBuffer;
class QRhiGraphicsPipeline;
class QRhiResourceUpdateBatch;
class QRhiSampler;
class QRhiBuffer;
class QRhiShaderResourceBindings;
class QCPPlottableRhiLayer;
class QCPGridRhiLayer;
class QCPScatterRhiLayer;
class QCPPipelineScheduler;
class QCPOverlay;
class QCPItemCreationState;
class QCustomPlot;

namespace qcp::detail
{
// What the plot stores: the creation state calls both with raw pointers.
using ItemCreator
    = std::function<QCPItem*(QCustomPlot* plot, QCPAxis* keyAxis, QCPAxis* valueAxis)>;
using ItemPositioner = std::function<void(QCPItem* item, double anchorKey, double anchorValue,
                                          double currentKey, double currentValue)>;

// The item type a positioner takes: T for a T*, the Object of a handle to T (by value, by const
// reference) otherwise. void for anything else, which the adapter refuses with a message.
template <typename Arg, typename = void>
struct ItemArgument
{
    using type = void;
};
template <typename Arg>
struct ItemArgument<Arg, std::void_t<typename std::remove_cvref_t<Arg>::Object>>
{
    using type = typename std::remove_cvref_t<Arg>::Object;
};
template <typename T>
struct ItemArgument<T*, void>
{
    using type = T;
};
template <typename Arg>
using ItemOf = typename ItemArgument<Arg>::type;

// The first parameter of a callable: a lambda or functor with one call operator (const or not), or
// a function pointer. A generic lambda has no single call operator and takes the item untyped.
template <typename Call>
struct FirstParameter;
template <typename C, typename R, typename First, typename... Rest>
struct FirstParameter<R (C::*)(First, Rest...)>
{
    using type = First;
};
template <typename C, typename R, typename First, typename... Rest>
struct FirstParameter<R (C::*)(First, Rest...) const>
{
    using type = First;
};
template <typename R, typename First, typename... Rest>
struct FirstParameter<R (*)(First, Rest...)>
{
    using type = First;
};
template <typename F, typename = void>
struct FirstParameterOfCallable
{
    using type = QCPItem*;
};
template <typename F>
struct FirstParameterOfCallable<F, std::void_t<decltype(&F::operator())>>
{
    using type = typename FirstParameter<decltype(&F::operator())>::type;
};
template <typename R, typename First, typename... Rest>
struct FirstParameterOfCallable<R (*)(First, Rest...), void>
{
    using type = First;
};
template <typename F>
using FirstParameterOf = typename FirstParameterOfCallable<std::remove_cvref_t<F>>::type;

// The item as what the positioner takes: the raw pointer, or a handle built here by value, which
// binds to a by-value and to a const reference parameter alike.
template <typename Arg, typename T>
std::remove_cvref_t<Arg> asPositionerArgument(T* item)
{
    if constexpr (std::is_pointer_v<Arg>)
        return item;
    else
        return makeHandle<std::remove_cvref_t<Arg>>(item);
}

// Adapts a creator taking handles to the stored callable, which the creation state calls with raw
// pointers. A creator returning an empty handle gives nullptr, which refuses the creation.
template <typename F>
ItemCreator creatorAdapter(F creator)
{
    return [creator = std::move(creator)](QCustomPlot* plot, QCPAxis* keyAxis,
                                          QCPAxis* valueAxis) mutable -> QCPItem*
    { return creator(*plot, QCPHandle<QCPAxis>(keyAxis), QCPHandle<QCPAxis>(valueAxis)).get(); };
}

// Adapts a positioner taking the item type it names. An item of another type is not passed on: the
// positioner is skipped. The misuse is reported once per item, so one creation reports once, however
// many moves follow. The check cannot cancel the creation: the positioner is type-erased, and only
// the creation state can cancel, so it sees a refusal only through the report.
template <typename F>
ItemPositioner positionerAdapter(F positioner)
{
    using Arg = FirstParameterOf<F>;
    using Item = ItemOf<Arg>;
    static_assert(!std::is_void_v<Item> && std::derived_from<Item, QCPItem>,
                  "a positioner's first parameter is a pointer to a QCPItem subclass, or a handle "
                  "to one taken by value or by const reference");
    static_assert(!std::is_lvalue_reference_v<Arg> || std::is_const_v<std::remove_reference_t<Arg>>,
                  "a positioner takes its item handle by value or by const reference, not by a "
                  "non-const reference");
    return [positioner = std::move(positioner), reported = QPointer<QCPItem>()](
               QCPItem* item, double anchorKey, double anchorValue, double currentKey,
               double currentValue) mutable
    {
        Item* const typed = typedObject<Item>(item);
        if (!typed)
        {
            if (reported.data() != item)
            {
                reportMisuse("setItemPositioner",
                             "the positioner takes another item type than the item created: not called");
                reported = item;
            }
            return;
        }
        positioner(asPositionerArgument<Arg>(typed), anchorKey, anchorValue, currentKey,
                   currentValue);
    };
}
} // namespace qcp::detail

namespace qcp
{
// The construction rules of one family, see construct.h: what add<T>(args...) means for T.
template <typename T>
struct Construct;

/*!
  The epoch of the next painted frame: one process-wide counter, so no two plots - not even a plot
  that reuses the address of a deleted one - and no two frames of a plot ever share an epoch.
*/
[[nodiscard]] QCP_LIB_DECL quint64 nextFrameEpoch();
} // namespace qcp

//! What a hit test is for. A press and a wheel take any layerable that is hit, a selection only
//! those that can be selected (see QCustomPlot::hitsAt).
enum class QCPHitAction
{
    Press,
    Select
};

//! One hit of QCustomPlot::hitsAt: the layerable and the selection details of the hit.
struct QCPHit
{
    QCPLayerable* layerable = nullptr;
    QVariant details;
};

//! The data point a click hit: the row and the component (column) it belongs to. A miss has
//! row -1 and component -1; a plottable with one column answers component 0.
struct QCP_LIB_DECL QCPDataPoint
{
    qsizetype row = -1;
    int component = -1;

    [[nodiscard]] constexpr bool operator==(const QCPDataPoint&) const = default;
};
Q_DECLARE_METATYPE(QCPDataPoint)
QCP_LIB_DECL QDebug operator<<(QDebug debug, const QCPDataPoint& point);

namespace qcp
{
//! The data point a hit's \a details name: its row and its component, {-1, -1} when it names none.
[[nodiscard]] inline QCPDataPoint dataPointFromDetails(const QVariant& details)
{
    const auto row = hitDataIndex(details);
    if (!row || *row < 0)
        return { -1, -1 };
    return { *row, details.toMap().value(QStringLiteral("componentIndex"), 0).toInt() };
}
} // namespace qcp

//! What unlisting a plottable left behind: the group it was in, and its legend row, detached but
//! not deleted. The caller owns the row and deletes it in its own delete pass, where a slot the
//! deletion runs can be answered (see QCustomPlot::deletePlottables).
struct QCPUnlistedPlottable
{
    QPointer<QCPPlottableGroup> group;
    std::unique_ptr<QCPLayoutElement> legendRow;
};

// The bindings' hook for input events (key, mouse and wheel), called before and after the slots of each event
// (afterDelivery tells which). The bindings invalidate the Python wrapper after the slots, because a copy would
// break accept()/ignore(), which the plot reads back. Null unless a binding sets it. Returns the previous hook.
using InputEventHandler = void (*)(QInputEvent* event, bool afterDelivery);
[[nodiscard]] QCP_LIB_DECL InputEventHandler setInputEventHandler(InputEventHandler handler);

namespace qcp::detail
{
//! True on this thread while the library connects a slot of its own to a signal that hands out an input event.
//! Such a slot keeps no event, so the connection does not turn the bindings' hook on. Set it with a
//! QScopedValueRollback around the connect(): connectNotify runs on the connecting thread, inside that call.
[[nodiscard]] QCP_LIB_DECL bool& connectingInternally();
class InputEventScope;
} // namespace qcp::detail

struct QCP_LIB_DECL QCPExportOptions
{
    QSize size { };
    double scale = 1.0;
    int quality = -1;
    int resolution = 96;
    QCP::ResolutionUnit resolutionUnit = QCP::ruDotsPerInch;
    QCP::ExportPen exportPen = QCP::epAllowCosmetic;
    QString pdfCreator { };
    QString pdfTitle { };
};

class QCP_LIB_DECL QCustomPlot : public QRhiWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCustomPlot)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QRect viewport READ viewport WRITE setViewport NOTIFY viewportChanged)
    Q_PROPERTY(QPixmap background READ background WRITE setBackground NOTIFY backgroundChanged)
    Q_PROPERTY(bool backgroundScaled READ backgroundScaled WRITE setBackgroundScaled NOTIFY
                   backgroundScaledChanged)
    Q_PROPERTY(Qt::AspectRatioMode backgroundScaledMode READ backgroundScaledMode WRITE
                   setBackgroundScaledMode NOTIFY backgroundScaledModeChanged)
    Q_PROPERTY(bool autoAddPlottableToLegend READ autoAddPlottableToLegend WRITE
                   setAutoAddPlottableToLegend NOTIFY autoAddPlottableToLegendChanged)
    Q_PROPERTY(QCP::PixelLength selectionTolerance READ selectionTolerance WRITE setSelectionTolerance NOTIFY
                   selectionToleranceChanged)
    Q_PROPERTY(bool noAntialiasingOnDrag READ noAntialiasingOnDrag WRITE setNoAntialiasingOnDrag
                   NOTIFY noAntialiasingOnDragChanged)
    Q_PROPERTY(Qt::KeyboardModifier multiSelectModifier READ multiSelectModifier WRITE
                   setMultiSelectModifier NOTIFY multiSelectModifierChanged)
    Q_PROPERTY(
        QColor themeBackground READ themeBackground WRITE setThemeBackground NOTIFY themeChanged)
    Q_PROPERTY(
        QColor themeForeground READ themeForeground WRITE setThemeForeground NOTIFY themeChanged)
    Q_PROPERTY(QColor themeGrid READ themeGrid WRITE setThemeGrid NOTIFY themeChanged)
    Q_PROPERTY(QColor themeSubGrid READ themeSubGrid WRITE setThemeSubGrid NOTIFY themeChanged)
    Q_PROPERTY(
        QColor themeSelection READ themeSelection WRITE setThemeSelection NOTIFY themeChanged)
    Q_PROPERTY(QColor themeLegendBackground READ themeLegendBackground WRITE
                   setThemeLegendBackground NOTIFY themeChanged)
    Q_PROPERTY(QColor themeLegendBorder READ themeLegendBorder WRITE setThemeLegendBorder NOTIFY
                   themeChanged)
    Q_PROPERTY(bool creationModeEnabled READ creationModeEnabled WRITE setCreationModeEnabled NOTIFY
                   creationModeEnabledChanged)
    Q_PROPERTY(Qt::KeyboardModifier creationModifier READ creationModifier WRITE setCreationModifier
                   NOTIFY creationModifierChanged)
    Q_PROPERTY(double bufferDevicePixelRatio READ bufferDevicePixelRatio WRITE
                   setBufferDevicePixelRatio NOTIFY bufferDevicePixelRatioChanged)
    Q_PROPERTY(QCP::AntialiasedElements antialiasedElements READ antialiasedElements WRITE
                   setAntialiasedElements NOTIFY antialiasedElementsChanged)
    Q_PROPERTY(QCP::AntialiasedElements notAntialiasedElements READ notAntialiasedElements WRITE
                   setNotAntialiasedElements NOTIFY notAntialiasedElementsChanged)
    Q_PROPERTY(QCP::Interactions interactions READ interactions WRITE setInteractions NOTIFY
                   interactionsChanged)
    Q_PROPERTY(QCP::PlottingHints plottingHints READ plottingHints WRITE setPlottingHints NOTIFY
                   plottingHintsChanged)
    Q_PROPERTY(QCP::SelectionRectMode selectionRectMode READ selectionRectMode WRITE
                   setSelectionRectMode NOTIFY selectionRectModeChanged)
    Q_PROPERTY(QCPSelectionRect* selectionRect READ selectionRect WRITE setSelectionRectRaw NOTIFY
                   selectionRectChanged)
    Q_PROPERTY(QCPTheme* theme READ theme WRITE setThemeRaw NOTIFY themeChanged)
    Q_PROPERTY(bool skipReplotsWhenHidden READ skipReplotsWhenHidden WRITE setSkipReplotsWhenHidden
                   NOTIFY skipReplotsWhenHiddenChanged)
    Q_PROPERTY(bool itemIndexing READ itemIndexing WRITE setItemIndexing NOTIFY itemIndexingChanged)
    Q_PROPERTY(std::chrono::milliseconds dataSwapDebounce READ dataSwapDebounce WRITE setDataSwapDebounce NOTIFY
                   dataSwapDebounceChanged)
    Q_PROPERTY(std::chrono::milliseconds dataSwapMaxWait READ dataSwapMaxWait WRITE setDataSwapMaxWait NOTIFY
                   dataSwapMaxWaitChanged)
    Q_PROPERTY(
        QCPLayer* currentLayer READ currentLayer WRITE setCurrentLayerRaw NOTIFY currentLayerChanged)
    /// \endcond

public:
    /*!
      Defines how a layer should be inserted relative to an other layer.

      \see addLayer, moveLayer
    */
    enum LayerInsertMode
    {
        limBelow ///< Layer is inserted below other layer
        ,
        limAbove ///< Layer is inserted above other layer
    };
    Q_ENUM(LayerInsertMode)

    /*!
      Defines with what timing the QCustomPlot surface is refreshed after a replot.

      \see replot
    */
    enum RefreshPriority
    {
        rpImmediateRefresh ///< Replots immediately. Under QRhiWidget, the
                           ///< widget repaint is always queued via update().
        ,
#ifndef QCP_SHIBOKEN_GENERATOR // the Python generator would emit duplicate case labels for these aliases
        rpQueuedRefresh [[deprecated("Use rpImmediateRefresh — identical under QRhiWidget")]]
        = rpImmediateRefresh ///< Deprecated. Identical to rpImmediateRefresh.
        ,
        rpRefreshHint [[deprecated("Use rpImmediateRefresh — identical under QRhiWidget")]]
        = rpImmediateRefresh ///< Deprecated. Identical to rpImmediateRefresh.
        ,
#endif
        rpQueuedReplot
        = 3 ///< Queues the entire replot for the next event loop iteration. This way
            ///< multiple redundant replots can be avoided.
            ///< (Value 3 preserves ABI; 1–2 were the former rpQueuedRefresh/rpRefreshHint.)
    };
    Q_ENUM(RefreshPriority)

    explicit QCustomPlot(QWidget* parent = nullptr);
    virtual ~QCustomPlot() override;

    // getters:
    [[nodiscard]] QRect viewport() const { return mViewport; }

    [[nodiscard]] double bufferDevicePixelRatio() const { return mBufferDevicePixelRatio; }

    /*!
      Bumped whenever the viewport size, the device pixel ratio or the theme changes.

      A recording that contains view-dependent commands (text, images, painter paths, raw painter
      code) is keyed on this on top of the object's own generation, so a resize re-records it while
      a pan or a zoom, which changes neither, does not.
    */
    [[nodiscard]] quint64 viewEpoch() const { return mViewEpoch; }

    /*!
      Bumped whenever an item is removed or deleted from the plot.

      A recording that holds a QCP::AnchorOffset keeps a handle on the anchor. The item that owns
      that anchor may be gone, and the handle then reads none, but the recording would still show
      the old picture, so such a recording is keyed on this epoch as well.
    */
    [[nodiscard]] quint64 itemsEpoch() const { return mItemsEpoch; }

    /*!
      Bumped once per painted frame, from one process-wide counter (qcp::nextFrameEpoch()).

      An \ref QCPDrawContext::recordEveryFrame "everyFrame()" recording is rebuilt by the frame it
      is painted in, and every query of that frame - the paint itself, a hit test, a range - sees
      the recording the frame built, not one per query. A per-plot counter would repeat itself
      across plots, and a frame cached for one plot (drawable.cpp keys it on the epoch) would then
      answer for another one that happened to reuse its address.
    */
    [[nodiscard]] quint64 frameEpoch() const { return mFrameEpoch; }

    [[nodiscard]] QRhi* rhi() const { return mRhi; }

    [[nodiscard]] QCPPlottableRhiLayer* plottableRhiLayer(QCPLayer* layer);
    [[nodiscard]] QCPScatterRhiLayer* scatterRhiLayer(QCPLayer* layer);
    //! Whether GPU content is already on screen where \a layer's painter-only content would land:
    //! the layer's own, and that of the layers below it sharing its paint buffer.
    [[nodiscard]] bool gpuContentBefore(const QCPLayer* layer) const;
    [[nodiscard]] QSize rhiOutputSize() const;

    [[nodiscard]] QPixmap background() const { return mBackgroundPixmap; }

    [[nodiscard]] QBrush backgroundBrush() const { return mBackgroundBrush; }

    [[nodiscard]] bool backgroundScaled() const { return mBackgroundScaled; }

    [[nodiscard]] Qt::AspectRatioMode backgroundScaledMode() const { return mBackgroundScaledMode; }

    // Never an empty handle: a deleted root layout is replaced by an empty one.
    [[nodiscard]] QCPHandle<QCPLayoutGrid> plotLayout() const;

    [[nodiscard]] QCP::AntialiasedElements antialiasedElements() const
    {
        return mAntialiasedElements;
    }

    [[nodiscard]] QCP::AntialiasedElements notAntialiasedElements() const
    {
        return mNotAntialiasedElements;
    }

    [[nodiscard]] bool autoAddPlottableToLegend() const { return mAutoAddPlottableToLegend; }

    [[nodiscard]] QCP::Interactions interactions() const { return mInteractions; }

    [[nodiscard]] QCP::PixelLength selectionTolerance() const { return QCP::PixelLength { mSelectionTolerance }; }

    [[nodiscard]] bool noAntialiasingOnDrag() const { return mNoAntialiasingOnDrag; }

    [[nodiscard]] QCP::PlottingHints plottingHints() const { return mPlottingHints; }

    [[nodiscard]] Qt::KeyboardModifier multiSelectModifier() const { return mMultiSelectModifier; }

    [[nodiscard]] QCP::SelectionRectMode selectionRectMode() const { return mSelectionRectMode; }

    [[nodiscard]] QCPHandle<QCPSelectionRect> selectionRect() const { return mSelectionRect; }

    // Item creation mode. The creator takes the plot and its two axes as handles and returns a handle
    // to the item it made (empty: the creation is refused and canceled). The positioner takes the
    // item type its first parameter names; an item of another type is refused with one misuse.
    template <typename F>
    void setItemCreator(F creator)
    {
        installItemCreator(qcp::detail::creatorAdapter(std::move(creator)));
    }
    void setItemCreator(std::nullptr_t) { installItemCreator(nullptr); }

    template <typename F>
    void setItemPositioner(F positioner)
    {
        installItemPositioner(qcp::detail::positionerAdapter(std::move(positioner)));
    }
    void setItemPositioner(std::nullptr_t) { installItemPositioner(nullptr); }

    void setCreationModeEnabled(bool enabled);

    [[nodiscard]] bool creationModeEnabled() const { return mCreationModeEnabled; }

    void setCreationModifier(Qt::KeyboardModifier mod);

    [[nodiscard]] Qt::KeyboardModifier creationModifier() const { return mCreationModifier; }

    // setters:
    void setViewport(const QRect& rect);
    void setBufferDevicePixelRatio(double ratio);
    void setBackground(const QPixmap& pm);
    void setBackground(const QPixmap& pm, bool scaled,
                       Qt::AspectRatioMode mode = Qt::KeepAspectRatioByExpanding);
    void setBackground(const QBrush& brush);
    void setBackgroundScaled(bool scaled);
    void setBackgroundScaledMode(Qt::AspectRatioMode mode);
    void setAntialiasedElements(const QCP::AntialiasedElements& antialiasedElements);
    void setAntialiasedElement(QCP::AntialiasedElement antialiasedElement, bool enabled = true);
    void setNotAntialiasedElements(const QCP::AntialiasedElements& notAntialiasedElements);
    void setNotAntialiasedElement(QCP::AntialiasedElement notAntialiasedElement,
                                  bool enabled = true);
    void setAutoAddPlottableToLegend(bool on);
    void setInteractions(const QCP::Interactions& interactions);
    void setInteraction(const QCP::Interaction& interaction, bool enabled = true);
    void setSelectionTolerance(QCP::PixelLength pixels);
    void setNoAntialiasingOnDrag(bool enabled);
    void setPlottingHints(const QCP::PlottingHints& hints);
    void setPlottingHint(QCP::PlottingHint hint, bool enabled = true);
    void setMultiSelectModifier(Qt::KeyboardModifier modifier);
    void setSelectionRectMode(QCP::SelectionRectMode mode);
    //! Takes \a selectionRect over, deleting the one it replaces. A dead handle is one misuse and
    //! changes nothing; `nullptr` leaves the plot without a selection rect.
    void setSelectionRect(const QCPHandle<QCPSelectionRect>& selectionRect);
    // theme:
    [[nodiscard]] QCPHandle<QCPTheme> theme() const;
    //! A dead handle is one misuse and changes nothing; `nullptr` goes back to the plot's own theme.
    void setTheme(const QCPHandle<QCPTheme>& theme);
    void applyTheme();
    [[nodiscard]] QColor themeBackground() const;
    void setThemeBackground(const QColor& color);
    [[nodiscard]] QColor themeForeground() const;
    void setThemeForeground(const QColor& color);
    [[nodiscard]] QColor themeGrid() const;
    void setThemeGrid(const QColor& color);
    [[nodiscard]] QColor themeSubGrid() const;
    void setThemeSubGrid(const QColor& color);
    [[nodiscard]] QColor themeSelection() const;
    void setThemeSelection(const QColor& color);
    [[nodiscard]] QColor themeLegendBackground() const;
    void setThemeLegendBackground(const QColor& color);
    [[nodiscard]] QColor themeLegendBorder() const;
    void setThemeLegendBorder(const QColor& color);

    // True from the first line of ~QCustomPlot's body (a subclass destructor has already run by
    // then). It is what mutators called from children's destroyed() slots see: they refuse, and
    // the getters make nothing. qcpEmit* delivers nothing while it is set, so a slot is never
    // handed half a plot; Qt's own QObject::destroyed still arrives.
    [[nodiscard]] bool isBeingDestroyed() const { return mBeingDestroyed; }

    [[nodiscard]] bool isReplotting() const { return mReplotting; }

    // Schedules one queued replot for the next event-loop turn; requests and layer marks coalesce
    // into it. Asked during a replot, it runs in the turn after that replot. GUI thread only.
    Q_INVOKABLE void requestRepaint();

    // False also while a hidden plot owes a change: it is drawn when the plot shows again, and
    // nothing is queued meanwhile (setSkipReplotsWhenHidden).
    [[nodiscard]] bool isRepaintQueued() const { return mReplotQueued; }

    // The export barrier, run first by every export: commits pending data swaps that are ready, so
    // the export shows the newest data. Does not wait for worker-thread pipelines, and does not
    // repaint the screen (that follows next turn).
    Q_INVOKABLE void settle();
    // overlay:
    [[nodiscard]] QCPHandle<QCPOverlay> overlay();
    // grid GPU layer:
    [[nodiscard]] QCPGridRhiLayer* gridRhiLayer();
    // Non-lazy accessor: returns the grid RHI layer only if it already exists and
    // never creates one. Safe to call from destructors (e.g. ~QCPAxis).
    [[nodiscard]] QCPGridRhiLayer* gridRhiLayerIfExists() const;
    // True when the GPU grid layer draws \a axis' grid lines and tick marks on screen, so its
    // painter leaves them out: an axis of one of the plot's axis rects, not linked.
    [[nodiscard]] bool gridLayerDraws(const QCPAxis* axis);
    // When enabled, replot() does nothing while the widget is hidden after having
    // been shown at least once, avoiding wasted CPU painting into invisible paint
    // buffers. Never-shown widgets (offscreen rendering, tests) keep the classic
    // behavior regardless of this flag. Dirty flags are preserved, so the first
    // visible replot repaints everything. Default: false (classic QCustomPlot
    // behavior, required for offscreen rendering).
    void setSkipReplotsWhenHidden(bool skip);
    [[nodiscard]] bool skipReplotsWhenHidden() const;
    // Whether a layer culls its items through its spatial index (default true). Off: every item is
    // drawn and hit tested, which is what the randomized tests compare against. Items opt out
    // themselves by returning no data extent.
    /*! Sets whether layers use the item index (see QCPItem::indexExtent()).

  On (the default) each layer keeps a packed R-tree of its items' data boxes and skips the ones
  whose extents miss the queried pixel area, for drawing and for hit testing. Off, every item is
  drawn and tested, which is what the randomized tests use as the oracle. Toggling invalidates the
  indices and asks for one repaint.
  */
    void setItemIndexing(bool on);

    [[nodiscard]] bool itemIndexing() const { return mItemIndexing; }

    // Deferred data swap: plottables that staged a replacement data source call
    // requestDataSwap() once it is ready. The first request opens a window of
    // dataSwapDebounce; every plottable ready by the end of it is committed and
    // drawn in a single replot. Swapping mid-pan costs a full repaint in the
    // middle of a drag, so the window also acts as a settle timer: if the view
    // translated (panned) within the last dataSwapDebounce, the commit is
    // deferred by another window — but never later than dataSwapMaxWait after
    // the original request, so a continuously panning/auto-scrolling plot still
    // gets its data.
    Q_INVOKABLE void requestDataSwap();
    void setDataSwapDebounce(std::chrono::milliseconds delay);

    [[nodiscard]] std::chrono::milliseconds dataSwapDebounce() const { return mDataSwapDebounce; }

    void setDataSwapMaxWait(std::chrono::milliseconds delay);

    [[nodiscard]] std::chrono::milliseconds dataSwapMaxWait() const { return mDataSwapMaxWait; }

    // Whether the widget has been shown at least once (used by the hidden-replot guard).
    [[nodiscard]] bool wasShown() const { return mWasShown; }

    // pipeline:
    [[nodiscard]] QCPHandle<QCPPipelineScheduler> pipelineScheduler() const;
    //! Sets the size of the process-wide pool every plot's pipeline runs on.
    static void setMaxPipelineThreads(int count);
    //! The size of the process-wide pool every plot's pipeline runs on.
    [[nodiscard]] static int maxPipelineThreads();

    // non-property methods:
    // plottable interface:
    [[nodiscard]] qcp::HandleFor<QCPPlottable> plottable(int index);
    [[nodiscard]] qcp::HandleFor<QCPPlottable> plottable();
    void removePlottable(const QCPHandle<QCPPlottable>& plottable);
    Q_INVOKABLE void removePlottable(int index);
    Q_INVOKABLE int clearPlottables();
    [[nodiscard]] int plottableCount() const;
    // plottable groups: one legend row for several plottables (QCPPlottableGroup)
    qcp::HandleFor<QCPPlottableGroup> addPlottableGroup(const QString& name);
    void removePlottableGroup(const QCPHandle<QCPPlottableGroup>& group);
    [[nodiscard]] QList<qcp::HandleFor<QCPPlottableGroup>> plottableGroups() const;
    [[nodiscard]] QList<QCPPlottableOps<QCPPlottable>> selectedPlottables() const;
    template <class PlottableType>
    [[nodiscard]] qcp::HandleFor<PlottableType>
    plottableAt(const QPointF& pos, bool onlySelectable = false, QCPDataPoint* point = nullptr) const;
    [[nodiscard]] qcp::HandleFor<QCPPlottable>
    plottableAt(const QPointF& pos, bool onlySelectable = false, QCPDataPoint* point = nullptr) const;
    [[nodiscard]] bool hasPlottable(const QCPHandle<QCPPlottable>& plottable) const;

    // Creates a T the plot owns and returns its fluent handle (qcp::HandleFor<T>). What args mean
    // depends on T's family (qcp::Construct<T>, construct.h):
    //  - plottable: add<QCPGraph>(keys, values): its constructor arguments, joined to the default
    //    axis rect's system and the current layer (a plottable takes its data in its constructor);
    //  - item: add<QCPItemLine>(args...): its constructor arguments, placed on the default axis
    //  rect;
    //  - layout part: add<QCPTextElement>(row, column, text): inserted in the plot layout; the
    //    arguments after the cell go to the constructor after the plot;
    //  - group: add<QCPBarsGroup>(), add<QCPPlottableGroup>(name).
    // An axis is not built here: axisRect()->addAxis(type) adds it to the rect that owns it.
    // A refusal (no default axes, a taken cell, ...) reports misuse (qcp::reportMisuse) and
    // returns an empty handle; a plot whose destructor started answers quietly with an empty
    // handle instead, as every attach does (see teardown.h). addGraph() refuses the same way.
    template <typename T, typename... Args>
    qcp::HandleFor<T> add(Args&&... args);

    // Hands over an object built outside the plot (or taken from one) with the ownership of the
    // plot: reparents it, gives it its kind's default layer (the current layer for plottables,
    // "annotations" for items; re-target with the returned handle's setters). A plottable attaches
    // to the default axes and adds the legend row as addGraph() does; an item lands in the default
    // axis rect, which binds the positions that name no system and clips the item, and a plot
    // without an axis rect holds it unbound.
    // An empty pointer, an object that already belongs to a plot or a plot whose axes cannot take
    // a plottable: one misuse and an empty handle. A refused add DESTROYS the object (it was moved
    // in): keep no raw pointer to it. A plot whose destructor started answers quietly with an
    // empty handle, and the object is deleted the same way.
    template <typename T>
    qcp::HandleFor<T> add(std::unique_ptr<T> object);

    // The inverse of add: removes the object from the plot without deleting it and returns the
    // ownership. It leaves the lists, its legend rows, its plottable group, bars group and stack,
    // its colour scale, its layer and its axes (set to null); it is unparented. A dead handle or an
    // object of another plot: one misuse and an empty pointer. A plot or an object whose destructor
    // started answers quietly with an empty pointer.
    // Plottables, items and polar graphs. Axes and layers have no take: they leave only through
    // remove(), which deletes them. A layout part (axis rect, legend, text element, colour scale)
    // leaves through its layout's take() or takeAt(), which give it away.
    // The plot has
    // no item-removed signal, so taking an item emits none (plottables leave their group with
    // membersChanged, as when deleted).
    // A take asked for inside a draw, hit test or layout pass is not reported, unlike remove(): the
    // caller keeps the object, so nothing the pass walks loses one it owns, and the passes walk
    // snapshots anyway.
    template <typename T>
    [[nodiscard]] std::unique_ptr<T> take(QCPHandle<T> handle);

    // The graph list (2.x's spellings): every QCPGraph of this plot, multi-column and
    // waterfall ones included. addGraph returns the handle add<QCPGraph>() returns.
    [[nodiscard]] QCPGraphOps<QCPGraph> graph(int index) const;
    [[nodiscard]] QCPGraphOps<QCPGraph> graph() const;
    QCPGraphOps<QCPGraph, void> addGraph(const QCPHandle<QCPAxis>& keyAxis = nullptr,
                                         const QCPHandle<QCPAxis>& valueAxis = nullptr);
    void removeGraph(const QCPHandle<QCPGraph>& graph);
    Q_INVOKABLE void removeGraph(int index);
    Q_INVOKABLE int clearGraphs();
    [[nodiscard]] int graphCount() const;
    [[nodiscard]] QList<QCPGraphOps<QCPGraph>> selectedGraphs() const;

    // item interface:
    [[nodiscard]] qcp::HandleFor<QCPItem> item(int index) const;
    [[nodiscard]] qcp::HandleFor<QCPItem> item() const;
    void removeItem(const QCPHandle<QCPItem>& item);
    Q_INVOKABLE void removeItem(int index);
    Q_INVOKABLE int clearItems();
    [[nodiscard]] int itemCount() const;
    [[nodiscard]] QList<QCPItemOps<QCPItem>> selectedItems() const;
    template <class ItemType>
    [[nodiscard]] qcp::HandleFor<ItemType> itemAt(const QPointF& pos,
                                                  bool onlySelectable = false) const;
    [[nodiscard]] qcp::HandleFor<QCPItem> itemAt(const QPointF& pos,
                                                 bool onlySelectable = false) const;
    [[nodiscard]] bool hasItem(const QCPHandle<QCPItem>& item) const;

    // layer interface:
    [[nodiscard]] QCPHandle<QCPLayer> layer(const QString& name) const;
    [[nodiscard]] QCPHandle<QCPLayer> layer(int index) const;
    [[nodiscard]] QCPHandle<QCPLayer> currentLayer() const;
    void setCurrentLayer(const QString& name);
    void setCurrentLayer(const QCPHandle<QCPLayer>& layer);
    [[nodiscard]] int layerCount() const;
    QCPHandle<QCPLayer> addLayer(const QString& name,
                                 const QCPHandle<QCPLayer>& otherLayer = nullptr,
                                 LayerInsertMode insertMode = limAbove);
    void removeLayer(const QCPHandle<QCPLayer>& layer);
    void moveLayer(const QCPHandle<QCPLayer>& layer,
                   const QCPHandle<QCPLayer>& otherLayer,
                   LayerInsertMode insertMode = limAbove);

    // axis rect/layout interface:
    //! Makes a \a rows by \a columns grid of axis rects in the plot layout, keeping the rects in
    //! the kept cells and dropping the others with their plottables, items, colour scale and
    //! insets.
    void setAxisRectGrid(int rows, int columns, const QCPAxisRectGridOptions& options = { });
    [[nodiscard]] int axisRectCount() const;
    [[nodiscard]] qcp::HandleFor<QCPAxisRect> axisRect(int index = 0) const;
    //! The rect in \a row and \a column of the grid; a cell holding no rect is misuse and an empty
    //! handle.
    [[nodiscard]] qcp::HandleFor<QCPAxisRect> axisRect(int row, int column) const;
    //! The polar area in \a row and \a column of the grid, made by the first call: it takes the place
    //! of an axis rect that holds no plottable and no item yet.
    QCPPolarAreaOps<QCPPolarArea> polarArea(int row = 0, int column = 0);
    [[nodiscard]] QList<qcp::HandleFor<QCPAxisRect>> axisRects() const;
    //! The areas of the plot, in layout order: axis rects and polar areas alike.
    [[nodiscard]] QList<QCPHandle<QCPArea>> areas() const;
    [[nodiscard]] QCPHandle<QCPLayoutElement> layoutElementAt(const QPointF& pos) const;
    //! The area \a pos falls in: the deepest one of the layout elements at that pixel.
    [[nodiscard]] QCPHandle<QCPArea> areaAt(const QPointF& pos) const;
    [[nodiscard]] qcp::HandleFor<QCPAxisRect> axisRectAt(const QPointF& pos) const;
    Q_SLOT void rescaleAxes(bool onlyVisiblePlottables = true);
    //! rescaleAxes(), leaving \a margin on each side of every axis' fitted range instead of each
    //! axis' own rescaleMargin().
    Q_SLOT void rescaleAxes(bool onlyVisiblePlottables, double margin);

    [[nodiscard]] QList<qcp::HandleFor<QCPAxis>> selectedAxes() const;
    [[nodiscard]] QList<QCPLegendOps<QCPLegend>> selectedLegends() const;
    Q_SLOT void deselectAll();

    Q_INVOKABLE [[nodiscard]] bool savePdf(const QString& fileName,
                                           const QCPExportOptions& options = { });
    Q_INVOKABLE [[nodiscard]] bool savePng(const QString& fileName,
                                           const QCPExportOptions& options = { });
    Q_INVOKABLE [[nodiscard]] bool saveJpg(const QString& fileName,
                                           const QCPExportOptions& options = { });
    Q_INVOKABLE [[nodiscard]] bool saveBmp(const QString& fileName,
                                           const QCPExportOptions& options = { });
    [[nodiscard]] bool saveRastered(const QString& fileName, const char* format,
                                    const QCPExportOptions& options = { });
    [[nodiscard]] QPixmap toPixmap(const QCPExportOptions& options = { });
    void toPainter(QCPPainter* painter, int width = 0, int height = 0);
    Q_SLOT void replot(QCustomPlot::RefreshPriority refreshPriority
                       = QCustomPlot::rpImmediateRefresh);
    [[nodiscard]] double replotTime(bool average = false) const;

    // ~QCPAxis calls axisRemoved and ~QCPLegend calls legendRemoved, and both drop the matching
    // member here (M3): a slot on a removed axis's system finds the plot's own axis gone, as 2.x
    // had it. The handle also observes the deletion by itself (QPointer).
    QCPHandle<QCPAxis> xAxis, yAxis, xAxis2, yAxis2;
    QCPHandle<QCPLegend> legend;

signals:
    void mouseDoubleClick(QMouseEvent* event);
    void mousePress(QMouseEvent* event);
    void mouseMove(QMouseEvent* event);
    void mouseRelease(QMouseEvent* event);
    void mouseWheel(QWheelEvent* event);
    void keyPress(QKeyEvent* event);
    void keyRelease(QKeyEvent* event);
    void viewportChanged(const QRect& viewport);
    void backgroundChanged(const QPixmap& background);
    void backgroundScaledChanged(bool backgroundScaled);
    void backgroundScaledModeChanged(Qt::AspectRatioMode backgroundScaledMode);
    void autoAddPlottableToLegendChanged(bool autoAddPlottableToLegend);
    void selectionToleranceChanged(QCP::PixelLength selectionTolerance);
    void noAntialiasingOnDragChanged(bool noAntialiasingOnDrag);
    void multiSelectModifierChanged(Qt::KeyboardModifier multiSelectModifier);
    void themeChanged();

    void plottableClick(const QCPHandle<QCPPlottable>& plottable, QCPDataPoint point,
                        QMouseEvent* event);
    void plottableDoubleClick(const QCPHandle<QCPPlottable>& plottable, QCPDataPoint point,
                              QMouseEvent* event);
    void itemClick(const QCPHandle<QCPItem>& item, QMouseEvent* event);
    void itemDoubleClick(const QCPHandle<QCPItem>& item, QMouseEvent* event);
    void axisClick(const QCPHandle<QCPAxis>& axis, QCPAxis::SelectablePart part,
                   QMouseEvent* event);
    void axisDoubleClick(const QCPHandle<QCPAxis>& axis, QCPAxis::SelectablePart part,
                         QMouseEvent* event);
    void legendClick(const QCPHandle<QCPLegend>& legend, const QCPHandle<QCPLegendItem>& item,
                     QMouseEvent* event);
    void legendDoubleClick(const QCPHandle<QCPLegend>& legend,
                           const QCPHandle<QCPLegendItem>& item, QMouseEvent* event);

    void selectionChangedByUser();
    void beforeReplot();
    void afterLayout();
    void afterReplot();

    void itemCreated(QCPItem* item);
    void itemCanceled();
    void creationModeEnabledChanged(bool creationModeEnabled);
    void creationModifierChanged(Qt::KeyboardModifier creationModifier);
    void bufferDevicePixelRatioChanged(double bufferDevicePixelRatio);
    void antialiasedElementsChanged(QCP::AntialiasedElements antialiasedElements);
    void notAntialiasedElementsChanged(QCP::AntialiasedElements notAntialiasedElements);
    void interactionsChanged(QCP::Interactions interactions);
    void plottingHintsChanged(QCP::PlottingHints plottingHints);
    void selectionRectModeChanged(QCP::SelectionRectMode selectionRectMode);
    void selectionRectChanged(QCPSelectionRect* selectionRect);
    void skipReplotsWhenHiddenChanged(bool skipReplotsWhenHidden);
    void itemIndexingChanged(bool itemIndexing);
    void dataSwapDebounceChanged(std::chrono::milliseconds dataSwapDebounce);
    void dataSwapMaxWaitChanged(std::chrono::milliseconds dataSwapMaxWait);
    void currentLayerChanged(QCPLayer* currentLayer);

    //! Announces that \a plottable has left this plot, the way a Qt model announces a removal: it is
    //! out of every list of the plot when the signal runs, and it is still there to be read. It is
    //! freed when the event loop gets to it, and its QObject::destroyed follows that. Every removal
    //! through the plot goes through this one signal, take() included, and the plot is the sender,
    //! never the object. A plain `delete` of the plottable is not announced: it unlists itself and
    //! the only thing that fires is its own destroyed(). A direct connection reads the object while
    //! it is still there; a queued one may be delivered after the deferred delete, when the pointer
    //! already dangles, so it may use the argument only as a key. A dying plot announces nothing; a
    //! plottable removed with the axis rect it was drawn in is announced, since the plot is not the
    //! one dying.
    void plottableRemoved(QCPPlottable* plottable);
    //! Announces that \a item has left this plot: the contract is plottableRemoved's.
    void itemRemoved(QCPItem* item);
    //! Announces that \a layer has left this plot: the contract is plottableRemoved's. Its
    //! children have left it by the time a direct slot runs.
    void layerRemoved(QCPLayer* layer);
    //! Announces that \a group has left this plot: the contract is plottableRemoved's. Its members
    //! have been ungrouped by the time a direct slot runs.
    void plottableGroupRemoved(QCPPlottableGroup* group);
    //! Announces that \a group has left this plot: the contract is plottableRemoved's. The bars it
    //! grouped have left it by the time a direct slot runs.
    void barsGroupRemoved(QCPBarsGroup* group);

private:
    template <typename T>
    friend struct qcp::Construct;
    // rescaleAxes() and its overload, landed on rescaleAxesWith: the margin, when the call gives
    // one rather than the axes' own (a slot signature takes no sentinel).
    void rescaleAxesWith(bool onlyVisiblePlottables, std::optional<double> margin);
    // What the Q_PROPERTY WRITEs name: Qt's property system hands a pointer, the public setters
    // take a handle and refuse a dead one.
    void setSelectionRectRaw(QCPSelectionRect* selectionRect);
    void setThemeRaw(QCPTheme* theme);
    void writeOwnTheme(const std::function<void(QCPTheme&)>& write);
    // The stored callables the templates above adapt: the creation state calls them with raw items.
    void installItemCreator(qcp::detail::ItemCreator creator);
    [[nodiscard]] const qcp::detail::ItemCreator& itemCreator() const { return mItemCreator; }
    void installItemPositioner(qcp::detail::ItemPositioner positioner);
    [[nodiscard]] const qcp::detail::ItemPositioner& itemPositioner() const { return mItemPositioner; }
    void setCurrentLayerRaw(QCPLayer* layer);
    // Every axis of the plot's areas, in the layout's order: what rescaleAxes() walks and what the
    // replot fits.
    [[nodiscard]] QList<QPointer<QCPAxisBase>> allAxes() const;
    // Fits every axis that still follows its data, once per replot: see QCPAxisBase::autoscale.
    void fitAutoscalingAxes();
    // The axes add<T>() puts a new plottable on; both null (one misuse) when it must refuse.
    [[nodiscard]] std::pair<QCPAxis*, QCPAxis*> axesForAdd() const;
    // \a leaving marks the object retired before its leave path runs: the slots that path runs
    // must find it gone from the plot, not unlisted but live. take() leaves it alone.
    bool detach(QCPPlottable* plottable, bool leaving = false);
    void forgetSystemOf(QCPPlottable* plottable);
    bool detach(QCPItem* item, bool leaving = false);
    bool adopt(QCPPlottable* plottable);
    // The one adoption of an item, for both the plot's add<T>() and an area's add<T>(): \a area is
    // where it lands (null when the plot has none) and \a system is the frame its positions that
    // name none are bound to, or null when there is none.
    bool adopt(QCPItem* item, QCPArea* area, QCPCoordinateSystem* system);
    // The part of adopt() after the default axes are known: a plottable joins this plot in the
    // given system, owned by the given area. What an area uses to readd an object of its own kind.
    bool adoptPlottable(QCPPlottable* plottable, QCPCoordinateSystem* system, QCPArea* area);
    // The one place a plottable or an item re-picks its layer when the area it hangs on changes:
    // onto an inset's data layer, or back to the layer it would have outside one.
    void followAreaLayer(QCPLayerable* object, const QCPArea* area);
    //! Whether \a layer is the data layer of one of this plot's insets.
    [[nodiscard]] bool isInsetDataLayer(const QCPLayer* layer) const;
    // Whether a layer may be replaced by a move onto an area: the object's default one ("main" for
    // a plottable, "annotations" for an item) or an inset's data layer. A layer the user chose
    // stays where it is.
    [[nodiscard]] bool isDefaultOrInsetDataLayer(const QCPLayer* layer, bool item) const;
    void cutAnchorLinks(QCPItem* item);
    // Also themes a rect's own colour scale, which QCPAxisRect makes after the theme was set.
    void applyThemeToAxis(QCPAxis* axis);
    // The ancestor watch of an aligned plot; QCPAlignmentGroup and QCPLayout call in as friends.
    static bool isAligned(const QCPLayoutElement* element);
    [[nodiscard]] bool hasAlignedElements() const;
    void watchAncestors();
    void layoutAdopted(QCPLayoutElement* element);
    // The widgets between this plot and its window, filtered while an element is aligned.
    QList<QPointer<QWidget>> mWatchedAncestors;
    // The objects retire() handed to deleteLater and that are still pending: the destructor frees
    // them, before any other teardown work, so a plot never outlives what it removed.
    QList<QPointer<QObject>> mRetiredObjects;

protected:
    // property members:
    QRect mViewport;
    QSize mViewportWidgetSize; // the widget size the viewport was last taken from
    quint64 mViewEpoch = 0; // bumped on a viewport, device pixel ratio or theme change (viewEpoch)
    quint64 mItemsEpoch = 0; // bumped when an item is removed (itemsEpoch)
    quint64 mFrameEpoch = qcp::nextFrameEpoch(); // bumped when a frame starts painting (frameEpoch)
    double mBufferDevicePixelRatio;
    QPointer<QCPLayoutGrid> mPlotLayout;
    QCPAxisRectGridState mAxisRectGrid;
    bool mAutoAddPlottableToLegend;
    QList<QCPPlottable*> mPlottables;
    QList<QCPPlottableGroup*> mPlottableGroups;
    QList<QCPGraph*> mGraphs; // the graphs of mPlottables, in creation order
    QList<QCPItem*> mItems;
    QList<QCPLayer*> mLayers;
    QCP::AntialiasedElements mAntialiasedElements, mNotAntialiasedElements;
    QCP::Interactions mInteractions;
    double mSelectionTolerance;
    bool mNoAntialiasingOnDrag;
    QBrush mBackgroundBrush;
    QPixmap mBackgroundPixmap;
    QPixmap mScaledBackgroundPixmap;
    bool mBackgroundScaled;
    Qt::AspectRatioMode mBackgroundScaledMode;
    QCPHandle<QCPLayer> mCurrentLayer;
    QCP::PlottingHints mPlottingHints;
    Qt::KeyboardModifier mMultiSelectModifier;
    QCP::SelectionRectMode mSelectionRectMode;
    QCPHandle<QCPSelectionRect> mSelectionRect; // a slot may delete it
    QPointer<QCPTheme> mOwnedTheme;
    QCPHandle<QCPTheme> mTheme;
    bool mThemeDirty;
    // non-property members:
    QList<QSharedPointer<QCPAbstractPaintBuffer>> mPaintBuffers;
    QPoint mMousePressPos;
    bool mMouseHasMoved;
    QPointer<QCPLayerable> mMouseEventLayerable;
    QPointer<QCPLayerable> mMouseSignalLayerable;
    QVariant mMouseEventLayerableDetails;
    QVariant mMouseSignalLayerableDetails;
    bool mReplotting;
    bool mReplotQueued;
    // Restarted whenever a replot() translates (skips repainting) at least one
    // layer instead of redrawing it, i.e. the view is being panned.
    QElapsedTimer mLastTranslation;
    QTimer mDataSwapTimer;
    std::chrono::milliseconds mDataSwapDebounce { 200 };
    // Started when requestDataSwap() arms mDataSwapTimer (not on ride-along
    // calls), so commitPendingData() can cap how long it defers for a settling pan.
    QElapsedTimer mDataSwapRequested;
    std::chrono::milliseconds mDataSwapMaxWait { 1000 };
    // Runs every plottable's commitPendingData() and replots (queued, robust
    // against a replot already in progress) only if at least one actually
    // committed — a window where every pending source was superseded is a
    // no-op and must not force a replot.
    void commitPendingData();
    [[nodiscard]] bool commitEveryPendingSource();
    //! True when a plottable changed what the layout has to hold.
    [[nodiscard]] bool prepareEveryExport();
    void takeEveryEdit();
    // Bumped by every layer mark; a replot reaching a layer in its draw loop records the current
    // one.
    quint64 mPaintGeneration = 0;
    // An explicit rpQueuedReplot during a replot: the end of that replot schedules it.
    bool mRepaintAskedDuringReplot = false;
    // An aligned element's layout moved an edge its margin was computed from (settleAlignment).
    bool mAlignmentUnsettled = false;
    // Layout updates in a row that ended unsettled: the second one stops asking for more.
    int mUnsettledLayouts = 0;
    quint64 mRepaintTicket = 0;
    void scheduleRepaint();
    void keepNotificationLayerOnTop();
    [[nodiscard]] bool replotDeferredWhileHidden() const;
    [[nodiscard]] bool remarkLayersDirtiedAfterDraw();
    bool mSkipReplotsWhenHidden = false;
    bool mItemIndexing = true;
    bool mWasShown = false;
    bool mReplotSkippedWhileHidden = false; // drawn by the next showEvent
    double mReplotTime, mReplotTimeAverage;
    // RHI compositing resources (mRhi cached from rhi() in initialize(); Qt docs only guarantee
    // rhi() during initialize/render/releaseResources, but the pointer is stable in practice):
    QRhi* mRhi = nullptr;
    QRhiGraphicsPipeline* mCompositePipeline = nullptr;
    QRhiShaderResourceBindings* mLayoutSrb = nullptr;
    QRhiSampler* mSampler = nullptr;
    QRhiBuffer* mQuadVertexBuffer = nullptr;
    QRhiBuffer* mQuadIndexBuffer = nullptr;
    QRhiBuffer* mCompositeUbo = nullptr;
    bool mRhiInitialized = false;
    QMap<QCPLayer*, QCPPlottableRhiLayer*> mPlottableRhiLayers;
    QMap<QCPLayer*, QCPScatterRhiLayer*> mScatterRhiLayers;
    // Calls fn(layer, rhiLayer) for every plottable RHI layer, then for every scatter RHI layer.
    template <typename Fn>
    void forEachRhiLayer(Fn&& fn)
    {
        for (auto it = mPlottableRhiLayers.begin(); it != mPlottableRhiLayers.end(); ++it)
            fn(it.key(), it.value());
        for (auto it = mScatterRhiLayers.begin(); it != mScatterRhiLayers.end(); ++it)
            fn(it.key(), it.value());
    }
    QCPGridRhiLayer* mGridRhiLayer = nullptr;
    // axisRectsRaw() as gridLayerDraws() last read it, and the frame it read it in: one layout walk
    // per frame instead of one per axis draw.
    QList<QCPAxisRect*> mGridLayerRects;
    quint64 mGridLayerRectsEpoch = 0;
    // The count the next inset's layers are named with: one per plot, so a name does not depend on
    // where the rect landed in memory.
    int mInsetLayerOrdinal = 0;
    QCPPipelineScheduler* mPipelineScheduler = nullptr;
    QPointer<QCPOverlay> mOverlay;
    qcp::detail::ItemCreator mItemCreator;
    qcp::detail::ItemPositioner mItemPositioner;
    bool mCreationModeEnabled = false;
    Qt::KeyboardModifier mCreationModifier = Qt::ShiftModifier;
    QCPItemCreationState* mCreationState = nullptr;
    bool mBeingDestroyed = false;
    // The widget events open on this plot right now: deleting the plot inside one is misuse.
    int mWidgetEventDepth = 0;
    // The draw, hit test and layout passes open on this plot right now: removing a part inside one
    // is reported, and runs like any other removal (see qcp::detail::PassScope).
    int mPassDepth = 0;
    // A slot may hold an input event: the bindings' hook has work. Atomic: a thread may connect while the GUI thread
    // reads it. Relaxed: the flag only ever goes from false to true and guards no other data.
    std::atomic<bool> mInputSlotsConnected = false;
    bool mDeliveringReplotSignal = false; // a replot() from its slot is ignored, as in 2.x
    // reimplemented virtual methods:
    [[nodiscard]] virtual QSize minimumSizeHint() const override;
    [[nodiscard]] virtual QSize sizeHint() const override;
    void initialize(QRhiCommandBuffer* cb) override;
    void render(QRhiCommandBuffer* cb) override;
    void releaseResources() override;
    void ensureCompositePipeline();
    void refreshLayerTranslationOffsets();
    void uploadLayerTextures(QRhiResourceUpdateBatch* updates, const QSize& outputSize);
    void executeRenderPass(QRhiCommandBuffer* cb, QRhiResourceUpdateBatch* updates,
                           const QSize& outputSize);
    void compositeBuffer(QRhiCommandBuffer* cb, QCPPaintBufferRhi* rhiBuffer, QCPLayer* layer,
                         const QSize& outputSize);
    virtual void resizeEvent(QResizeEvent* event) override;
    virtual void moveEvent(QMoveEvent* event) override;
    [[nodiscard]] bool eventFilter(QObject* watched, QEvent* event) override;
    virtual void showEvent(QShowEvent* event) override;
    // An override must call this one: it tells the plot that a slot may keep an input event.
    void connectNotify(const QMetaMethod& signal) override;
    void watchInputConnection(const QMetaMethod& signal);
    virtual void hideEvent(QHideEvent* event) override;
    virtual void mouseDoubleClickEvent(QMouseEvent* event) override;
    virtual void mousePressEvent(QMouseEvent* event) override;
    virtual void mouseMoveEvent(QMouseEvent* event) override;
    virtual void mouseReleaseEvent(QMouseEvent* event) override;
    virtual void wheelEvent(QWheelEvent* event) override;
    virtual void keyPressEvent(QKeyEvent* event) override;
    virtual void keyReleaseEvent(QKeyEvent* event) override;
    [[nodiscard]] virtual bool event(QEvent* event) override;
    [[nodiscard]] bool handleInScope(QEvent* event);
    [[nodiscard]] bool handleEvent(QEvent* event);
    [[nodiscard]] bool offerKey(QKeyEvent* event, void (QCustomPlot::*signal)(QKeyEvent*));

    // introduced methods:
    struct AntialiasingState
    {
        QCP::AntialiasedElements antialiased, notAntialiased;
    };

    void notifyAntialiasing(const AntialiasingState& before);
    void updateGestureInput();
    [[nodiscard]] bool touchEvent(QTouchEvent* event);
    void forwardTouchAsMouse(QEvent::Type type, const QEventPoint& point, const QTouchEvent* touch);
    void releaseAsClick(QMouseEvent* event);
    // The signal each kind of clicked object reports, for a single click or for a double click.
    struct ClickSignals
    {
        void (QCustomPlot::*plottable)(const QCPHandle<QCPPlottable>&, QCPDataPoint,
                                       QMouseEvent*);
        void (QCustomPlot::*axis)(const QCPHandle<QCPAxis>&, QCPAxis::SelectablePart, QMouseEvent*);
        void (QCustomPlot::*item)(const QCPHandle<QCPItem>&, QMouseEvent*);
        void (QCustomPlot::*legend)(const QCPHandle<QCPLegend>&,
                                    const QCPHandle<QCPLegendItem>&, QMouseEvent*);
    };
    void emitClickSignal(QMouseEvent* event);
    void emitDoubleClickSignal(QCPLayerable* clicked, const QVariant& details, QMouseEvent* event);
    void dispatchClickSignal(QCPLayerable* clicked, const QVariant& details, QMouseEvent* event,
                             const ClickSignals& clickSignals);
    [[nodiscard]] bool emitReplotSignal(void (QCustomPlot::*signal)());
    void releaseDrag(QMouseEvent* event);
    void clearGrabOf(const QCPLayerable* layerable);
    void grabIfOurs(QCPLayerable* layerable, const QVariant& details);
    void announceUserSelection();
    void pinchStep(const QEventPoint& a, const QEventPoint& b);
    [[nodiscard]] QPointF touchPosition(const QEventPoint& point) const;

    struct TouchState
    {
        bool pinching = false; // two fingers were down: no mouse until all are lifted
        bool mouseDown = false; // one finger is acting as the left mouse button
        QHash<int, QPointF> positions; // each finger's position after the previous event
    } mTouch;

    [[nodiscard]] bool nativeGestureEvent(QNativeGestureEvent* event);

    // introduced virtual methods:
    virtual void draw(QCPPainter* painter);
    virtual void updateLayout();
    [[nodiscard]] bool runLayoutPass();
    void settleAlignment(QCPLayoutGrid* layout);
    void notifyAlignmentGroups();
    void relayoutAlignmentGroups();
    // Lays the plot out at an export size for as long as the guard lives. The widget's viewport
    // comes back when the guard ends, unless the plot was deleted meanwhile.
    class ExportViewport
    {
    public:
        ExportViewport(QCustomPlot* plot, int width, int height);
        ~ExportViewport();
        ExportViewport(const ExportViewport&) = delete;
        ExportViewport& operator=(const ExportViewport&) = delete;

    private:
        QPointer<QCustomPlot> mPlot;
        QRect mScreenViewport;
    };
    void restoreViewportAfterExport(const QRect& screenViewport);
    void adoptWidgetViewport();
    void syncViewportToWidgetSize();
    virtual void axisRemoved(QCPAxis* axis);
    virtual void legendRemoved(QCPLegend* legend);
    Q_SLOT virtual void processRectSelection(QRect rect, QMouseEvent* event);
    Q_SLOT virtual void processRectZoom(QRect rect, QMouseEvent* event);
    Q_SLOT virtual void processPointSelection(QMouseEvent* event);

    // non-virtual methods:
    [[nodiscard]] bool registerPlottable(QCPPlottable* plottable);
    [[nodiscard]] bool registerGraph(QCPGraph* graph);
    //! Registers a plottable that joins a frame after construction (a refused one that setSystem()
    //! accepts later, or an adopted one): the one path both go through.
    [[nodiscard]] bool registerJoinedPlottable(QCPPlottable* plottable);
    //! Takes \a plottable out of every list, its group and the legend; safe to call twice.
    [[nodiscard]] QCPUnlistedPlottable unlistPlottable(QCPPlottable* plottable);
    void deleteALegendRow(std::unique_ptr<QCPLayoutElement>& row);
    void plottableDestroyed(QCPPlottable* plottable);
    void deletePlottable(QCPPlottable* plottable);
    //! Removes each plottable in \a dying through deletePlottable, inside one scope.
    void deletePlottables(const QList<QPointer<QCPPlottable>>& dying);
    //! Whether a removal asked for \a object answers quietly: its destructor has started, or this
    //! plot's own teardown is deleting everything anyway (see QCPTeardown).
    [[nodiscard]] bool removalIsInProgress(const QCPTeardown* object) const;
    int deleteAllItems();
    void releaseCompositeResources();
    [[nodiscard]] bool registerItem(QCPItem* item);
    // The first of axisRects() in layout order, without building the list (it is called per item).
    [[nodiscard]] QCPAxisRect* firstAxisRect() const;
    // Raw views for the library's hot paths: the public getters hand out handles, and a QPointer
    // per element would sit in loops that run per frame or per point (K8).
    [[nodiscard]] QCPLayoutGrid* plotLayoutRaw() const;
    [[nodiscard]] QList<QCPArea*> areasRaw() const;
    [[nodiscard]] QList<QCPAxisRect*> axisRectsRaw() const;
    [[nodiscard]] QCPLayoutElement* layoutElementAtRaw(const QPointF& pos) const;
    [[nodiscard]] QCPArea* areaAtRaw(const QPointF& pos) const;
    [[nodiscard]] QCPAxisRect* axisRectAtRaw(const QPointF& pos) const;

    [[nodiscard]] const QList<QCPPlottable*>& plottablesRaw() const { return mPlottables; }

    void itemDestroyed(QCPItem* item);
    //! Moves the layer's children to the layer below (above for the bottom one) and drops every
    //! reference to the layer, without deleting it. Called by removeLayer and ~QCPLayer.
    void unlistLayer(QCPLayer* layer);
    //! Takes the layer out of the plot without freeing it: retired, unlisted, out of the plot's
    //! parent. Null if it is not this plot's, or is its last layer. Called by removeLayer.
    [[nodiscard]] std::unique_ptr<QCPLayer> takeLayer(QCPLayer* layer);
    void createPlotLayout();
    //! A full axis rect the way the constructor makes the default one: four axes on the axes layer,
    //! their grids on the grid layer, the rect on the background layer, themed and with the default
    //! inset-layout margins. The grid and the constructor both build through here (C9).
    [[nodiscard]] QCPAxisRect* createAxisRect();
    void deleteLooseElements();
    //! Remembers \a object as retired, so ~QCustomPlot frees it if the deferred delete never ran.
    //! Called only by qcp::detail::retire().
    void rememberRetired(QObject* object);
    //! Frees every retired object still pending, until the list is empty: a destructor may retire
    //! another. Called at both points of ~QCustomPlot where earlier work may have retired one.
    void drainRetired();
    //! How many retired objects are still pending. The tests that prove the list drains read it.
    [[nodiscard]] int retiredObjectCount() const { return mRetiredObjects.size(); }
    friend void qcp::detail::retire(std::unique_ptr<QObject> object, QCustomPlot* plot);
    friend void qcp::detail::takeAndRetire(QObject* object,
                                           std::function<std::unique_ptr<QObject>()> take,
                                           QCustomPlot* plot, bool ownerTeardown);
    friend class qcp::detail::PassScope; // counts the passes open on this plot
    friend void qcp::detail::reportARemovalInsideAPass(const QObject& object,
                                                       const QCustomPlot* plot);
    friend void qcp::detail::reportAPlainDeleteInsideAnOperation(const QCPTeardown& part,
                                                                QCustomPlot* plot);
    friend class TestRetire; // reads retiredObjectCount()
    [[nodiscard]] QCPTheme* ownedTheme();
    void updateLayerIndices() const;
    [[nodiscard]] bool deselectAllExcept(const QCPLayerable* kept);
    [[nodiscard]] QCPLayerable* layerableAt(const QPointF& pos, bool onlySelectable,
                              QVariant* selectionDetails = nullptr) const;
    [[nodiscard]] QList<QCPLayerable*> layerableListAt(const QPointF& pos, bool onlySelectable,
                                         QList<QVariant>* selectionDetails = nullptr) const;
    // The layerables a deselect pass must visit: raw, because a click at 10 000 items pays per
    // child (K8).
    [[nodiscard]] QList<QPointer<QCPLayerable>> guardedSelectedLayerables(const QList<QCPLayer*>& layers,
                                                            const QCPLayerable* kept
                                                            = nullptr) const;
    [[nodiscard]] QList<QCPHit> hitsAt(const QPointF& pos, QCPHitAction action) const;
    void drawBackground(QCPPainter* painter);
    void connectThemeSignal();
    void preparePaintPass();
    [[nodiscard]] bool paintLayers(const QPointer<QCustomPlot>& alive);
    void resetPaintBuffers();
    void recordReplotTime(const QElapsedTimer& replotTimer);
    void setupPaintBuffers();
    void assignLayerBuffers();
    [[nodiscard]] bool bufferNeedsClear(const QSharedPointer<QCPAbstractPaintBuffer>& buffer) const;
    [[nodiscard]] QCPAbstractPaintBuffer* createPaintBuffer(const QString& layerName);
    [[nodiscard]] bool hasInvalidatedPaintBuffers();
    void ensureAtLeastOneBufferDirty();
    // Runs \a emission now if no emission scope is open on this thread, else when the outermost
    // one closes (or the innermost event scope, see QCPEmissionScope::Kind); skipped if \a sender
    // is deleted by then.
    void deliver(QObject* sender, std::function<void()> emission);
    // Where an emission is held right now: the thread's queue while any scope is open on it, else
    // null (deliver at once). One thread-local access and two compares when no scope is open: the
    // queue's lazy allocation and its depth.
    [[nodiscard]] static QCPEmissionQueue* holdingQueue()
    {
        QCPEmissionQueue& queue = qcp::detail::threadEmissions();
        return queue.isOpen() ? &queue : nullptr;
    }
    // A widget event can open under a method scope (processEvents() from a rangeChanged slot).
    [[nodiscard]] bool insideWidgetEvent() const { return mWidgetEventDepth > 0; }
    friend class QCPLegend;
    friend class QCPSelectionRect; // tells the plot when a slot connects to its signals
    friend class QCPTextElement;
    friend class QCPLayerable; // tells the plot of the connections it got before it joined the plot
    friend class qcp::detail::InputEventScope; // reads mInputSlotsConnected
    friend class QCPPlottableGroup;
    friend class QCPAxis;
    friend class QCPAxisBase; // its raw plottable list is the plot's, in the plot's order
    friend class QCPLayer;
    friend class QCPCoordinateSystem;
    friend class QCPIntervals;
    friend class QCPItemCreationState;
    friend class TestPaintBuffer;
    friend class QCPAxisRect;
    friend class QCPPolarArea;
    friend class QCPColorScaleHost;
    friend class QCPPlottable;
    friend class QCPGraph;
    friend class QCPItem;
    friend class QCPItemTracer; // its per-frame membership check reads plottablesRaw()
    friend class QCPLayerable;
    friend class QCPAlignmentGroup; // a member joining or leaving changes what the plot watches
    friend class QCPLayout; // an element put back in the tree may be aligned
    friend class QCPLayoutElement; // marks the alignment unsettled during the layout pass
    friend class QCPEmissionScope;
    template <typename Sender, typename... SignalArgs, typename... Args>
    friend void qcpEmit(Sender* sender, QCustomPlot* plot, void (Sender::*signal)(SignalArgs...),
                        Args&&... args);
    template <typename Sender, typename... SignalArgs, typename... Args>
    friend void qcpEmitHeard(Sender* sender, QCustomPlot* plot,
                             void (Sender::*signal)(SignalArgs...), Args&&... args);
    template <typename Sender, typename... SignalArgs, typename StillValid, typename... Args>
    friend void qcpEmitIf(Sender* sender, QCustomPlot* plot, void (Sender::*signal)(SignalArgs...),
                          StillValid stillValid, Args&&... args);
    template <typename Sender, typename Arg, typename Current>
    friend void qcpEmitCurrent(Sender* sender, QCustomPlot* plot, void (Sender::*signal)(Arg),
                               Current current);
    friend class TestSignalDelivery;
    friend class TestRepaint;
    friend class TestItemIndex;
    friend class TestHitRule;
};

namespace qcp::detail
{
// How a deferred emission keeps an argument until delivery: a pointer to a QObject is held by a
// QPointer, so a slot gets null, not a dangling pointer, when the object died in between.
template <typename T>
T held(T value)
{
    return value;
}

template <typename T>
    requires std::is_base_of_v<QObject, std::remove_cv_t<T>>
QPointer<T> held(T* value)
{
    return QPointer<T>(value);
}

template <typename T>
T& delivered(T& value)
{
    return value;
}

template <typename T>
T* delivered(QPointer<T>& value)
{
    return value.data();
}

template <typename... Args>
auto holdForDelivery(Args&&... args)
{
    return std::make_tuple(held(std::decay_t<Args>(std::forward<Args>(args)))...);
}

// A plot being destroyed delivers nothing: a slot would be handed half a plot. Its layout's
// teardown emits the stretch changes, for one, and a layer's teardown takes its children out
// without a layerChanged, so none arrives from there either. Qt's own destroyed() is not sent
// through qcpEmit and still arrives.
inline bool plotIsBeingDestroyed(const QCustomPlot* plot)
{
    return qcp::detail::goingAway(plot);
}
} // namespace qcp::detail

/*!
  qcpEmit for a sender that counts the receivers of \a signal itself (connectNotify) and calls
  only when there is one: the probe would repeat what it knows, at the cost of a mutex
  (QObject::isSignalConnected), on every range set of a pan.
*/
template <typename Sender, typename... SignalArgs, typename... Args>
void qcpEmitHeard(Sender* sender, QCustomPlot* plot, void (Sender::*signal)(SignalArgs...),
                  Args&&... args)
{
    if (qcp::detail::plotIsBeingDestroyed(plot))
        return;
    // Nothing is deferred, so the tuple and the std::function (a heap allocation per emit) would be
    // pure overhead. Every range setter of a drag or a pan lands here: it pays the one thread-local
    // access and two compares that holdingQueue() is (see threadEmissions()).
    QCPEmissionQueue* queue = QCustomPlot::holdingQueue();
    if (!queue)
    {
        (sender->*signal)(std::forward<Args>(args)...);
        return;
    }
    auto copied = qcp::detail::holdForDelivery(std::forward<Args>(args)...);
    // The entry is decided by its sender, which the lambda captures: it names no plot, so a sender
    // that left its plot inside the same scope still delivers. The emit-time check above already
    // refused a plot that is dying.
    queue->push(nullptr, sender,
                [sender, signal, copied = std::move(copied)]() mutable
                {
                    std::apply([&](auto&... values)
                               { (sender->*signal)(qcp::detail::delivered(values)...); }, copied);
                });
}

/*!
  Emits \a signal of \a sender, through the thread's queue while a scope is open, so its slots run
  when the outermost scope closes rather than inside the setter. The arguments are copied, so a
  deferred slot sees the values the setter emitted. Outside every scope the signal is emitted at
  once. A deferred emission nobody receives is not queued.
*/
template <typename Sender, typename... SignalArgs, typename... Args>
void qcpEmit(Sender* sender, QCustomPlot* plot, void (Sender::*signal)(SignalArgs...),
             Args&&... args)
{
    // Layout passes set properties of every element inside replot's scope: an emission nobody
    // receives must not cost a queue entry and a heap allocation each. The probe takes Qt's
    // connection mutex, about what the entry costs, so only the property signals pay it: the range
    // and state signals (qcpEmitIf, qcpEmitCurrent) do not fire per layout pass.
    if (qcp::detail::threadEmissions().isOpen() && !qcp::hasReceivers(sender, signal))
        return;
    qcpEmitHeard(sender, plot, signal, std::forward<Args>(args)...);
}

/*!
  Like qcpEmit, for a signal that reports a state: \a current is read when the signal is
  delivered, not when it is queued. A setter that queues it after a nested call (setScale after
  setRange) stays right when a slot of that nested call sets the state again: the last signal a
  listener gets carries the current state.
*/
template <typename Sender, typename Arg, typename Current>
void qcpEmitCurrent(Sender* sender, QCustomPlot* plot, void (Sender::*signal)(Arg), Current current)
{
    if (qcp::detail::plotIsBeingDestroyed(plot))
        return;
    QCPEmissionQueue* queue = QCustomPlot::holdingQueue();
    if (!queue)
        return (sender->*signal)(current());
    // Decided by the sender, as qcpEmitHeard does.
    queue->push(nullptr, sender, [sender, signal, current]() { (sender->*signal)(current()); });
}

/*!
  Like qcpEmit, but a deferred emission is dropped when \a stillValid returns false at delivery:
  the item it names was deleted, or the state it reports was replaced by a slot that ran first
  (whose own signal the listeners already heard).
*/
template <typename Sender, typename... SignalArgs, typename StillValid, typename... Args>
void qcpEmitIf(Sender* sender, QCustomPlot* plot, void (Sender::*signal)(SignalArgs...),
               StillValid stillValid, Args&&... args)
{
    if (qcp::detail::plotIsBeingDestroyed(plot))
        return;
    QCPEmissionQueue* queue = QCustomPlot::holdingQueue();
    if (!queue)
        return (sender->*signal)(std::forward<Args>(args)...);
    auto copied = qcp::detail::holdForDelivery(std::forward<Args>(args)...);
    // Decided by the sender, as qcpEmitHeard does.
    queue->push(nullptr, sender,
                [sender, signal, stillValid, copied = std::move(copied)]() mutable
                {
                    if (stillValid())
                        std::apply([&](auto&... values)
                                   { (sender->*signal)(qcp::detail::delivered(values)...); },
                                   copied);
                });
}

// implementation of template functions:

template <typename T, typename... Args>
qcp::HandleFor<T> QCustomPlot::add(Args&&... args)
{
    return qcp::Construct<T>::make(*this, std::forward<Args>(args)...);
}

template <typename T>
qcp::HandleFor<T> QCustomPlot::add(std::unique_ptr<T> object)
{
    static_assert(std::derived_from<T, QCPPlottable> || std::derived_from<T, QCPItem>,
                  "add(std::unique_ptr<T>) takes plottables and items");
    using Handle = qcp::HandleFor<T>;
    QCP_CHECK_OR_RETURN(object, "the pointer is empty", Handle { });
    // Joining signals (its layer, the legend's rows): they wait until the object is dirtied, as a
    // slot may delete it or the plot.
    const QCPEmissionScope scope;
    // An item lands in the plot's first axis rect, on its bottom and left axes' system; a
    // plottable resolves its system in its own adopt().
    const bool joined = [&]
    {
        if constexpr (std::derived_from<T, QCPItem>)
        {
            QCPAxisRect* const rect = firstAxisRect();
            QCPCoordinateSystem* system = nullptr;
            if (rect)
            {
                const QCPHandle<QCPAxis> key = rect->axis(QCPAxis::atBottom);
                const QCPHandle<QCPAxis> value = rect->axis(QCPAxis::atLeft);
                if (key && value)
                    system = rect->system(key, value).get();
            }
            return adopt(object.get(), rect, system);
        }
        else
            return adopt(object.get());
    }();
    if (!joined)
        return Handle { };
    Handle handle = qcp::makeHandle<Handle>(object.release());
    handle.get()->update();
    return handle;
}

template <typename T>
std::unique_ptr<T> QCustomPlot::take(QCPHandle<T> handle)
{
    static_assert(std::derived_from<T, QCPPlottable> || std::derived_from<T, QCPItem>,
                  "take(handle) works on plottables and items");
    // The quiet answers come first here too, so this path and removeGraph() agree (see
    // QCPTeardown): a plot taking itself down deletes every plottable and item anyway, and a take
    // asked of it changes nothing and reports nothing.
    if (qcp::detail::goingAway(this))
        return nullptr;
    T* const target = handle.read("no object given", "the object handle is dead").live();
    if (!target)
        return nullptr;
    T* object = target;
    return detach(object) ? std::unique_ptr<T>(object) : nullptr;
}

/*!
  Returns the plottable at the pixel position \a pos. The plottable type (a QCPPlottable
  subclass) that shall be taken into consideration can be specified via the template parameter.

  Plottables that only consist of single lines (like graphs) have a tolerance band around them, see
  \ref setSelectionTolerance. If multiple plottables come into consideration, the one closest to \a
  pos is returned.

  If \a onlySelectable is true, only plottables that are selectable
  (QCPPlottable::setSelectable) are considered.

  If \a point is given, it receives the row and the component of the data point the click lands on,
  or {-1, -1} when there is no plottable at \a pos.

  If there is no plottable of the specified type at \a pos, returns \c nullptr.

  \see itemAt, layoutElementAt
*/
template <class PlottableType>
qcp::HandleFor<PlottableType> QCustomPlot::plottableAt(const QPointF& pos, bool onlySelectable,
                                                       QCPDataPoint* point) const
{
    PlottableType* resultPlottable = nullptr;
    QVariant resultDetails;
    double resultDistance
        = mSelectionTolerance; // only regard clicks with distances smaller than mSelectionTolerance
                               // as selections, so initialize with that value

    for (QCPPlottable* plottable : mPlottables)
    {
        PlottableType* currentPlottable = qcp::detail::typedObject<PlottableType>(plottable);
        if (!currentPlottable
            || (onlySelectable
                && currentPlottable->selectable()
                    == QCP::stNone)) // we could have also passed onlySelectable to
                                     // the selectTest function, but checking here
                                     // is faster, because we have access to
                                     // QCPPlottable::selectable
            continue;
        if (currentPlottable->clipRect().contains(
                pos.toPoint())) // only consider clicks where the plottable is actually visible
        {
            QVariant details;
            double currentDistance
                = currentPlottable->selectTest(pos, false, point ? &details : nullptr);
            if (currentDistance >= 0 && currentDistance < resultDistance)
            {
                resultPlottable = currentPlottable;
                resultDetails = details;
                resultDistance = currentDistance;
            }
        }
    }

    if (point)
        *point = resultPlottable ? qcp::dataPointFromDetails(resultDetails) : QCPDataPoint { -1, -1 };
    return qcp::HandleFor<PlottableType>(resultPlottable);
}

/*!
  Returns the item at the pixel position \a pos. The item type (a QCPItem subclass) that
  shall be taken into consideration can be specified via the template parameter. Items that only
  consist of single lines (e.g. \ref QCPItemLine or \ref QCPItemCurve) have a tolerance band around
  them, see \ref setSelectionTolerance. If multiple items come into consideration, the one closest
  to \a pos is returned.

  If \a onlySelectable is true, only items that are selectable (QCPItem::setSelectable) are
  considered.

  If there is no item at \a pos, returns \c nullptr.

  \see plottableAt, layoutElementAt
*/
template <class ItemType>
qcp::HandleFor<ItemType> QCustomPlot::itemAt(const QPointF& pos, bool onlySelectable) const
{
    ItemType* resultItem = nullptr;
    double resultDistance
        = mSelectionTolerance; // only regard clicks with distances smaller than mSelectionTolerance
                               // as selections, so initialize with that value

    for (QCPItem* item : mItems)
    {
        ItemType* currentItem = qcp::detail::typedObject<ItemType>(item);
        if (!currentItem
            || (onlySelectable
                && currentItem->selectable()
                    == QCP::stNone)) // we could have also passed onlySelectable to the
                                     // selectTest function, but checking here is faster,
                                     // because we have access to QCPItem::selectable
            continue;
        if (!currentItem->clipToAxisRect()
            || currentItem->clipRect().contains(
                pos.toPoint())) // only consider clicks inside axis cliprect of the item if actually
                                // clipped to it
        {
            double currentDistance = currentItem->selectTest(pos, false);
            if (currentDistance >= 0 && currentDistance < resultDistance)
            {
                resultItem = currentItem;
                resultDistance = currentDistance;
            }
        }
    }

    return qcp::HandleFor<ItemType>(resultItem);
}


#endif // QCP_CORE_H
