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

#ifndef QCP_LAYER_H
#define QCP_LAYER_H

#include "spatial-index.h"
#include <QSet>

#include <QImage>
#include <QPointer>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

#include "global.h"
#include "handle-ops.h"
#include "teardown.h"
#include "themed-colors.h"
Q_MOC_INCLUDE("core.h") // Qt6 needs this if using forward declared types in Q_PROPERTY
#include "painting/paintbuffer.h"

class QCPPainter;
class QCustomPlot;
class QCPLayerable;
class QCPLayoutElement;
class QCPLayout;
class QCPAxis;
class QCPArea;
class QCPCoordinateSystem;
class QCPItem;
class QCPPlottable;
class QCPDrawnCore;
class QCPTheme;
class QCPContourOverlay;
class QCPColormapRenderer;
struct QCPDrawFrame;

namespace qcp::detail
{
//! The one place that lets an element no layout holds leave before a plain delete.
void removeObject(class QCPLayoutElement& element);
} // namespace qcp::detail
struct QCPDrawList;
struct QCPDrawnView;

class QCP_LIB_DECL QCPLayer : public QObject, public QCPTeardown
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCustomPlot* parentPlot READ parentPlot CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(bool visible READ visible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(LayerMode mode READ mode WRITE setMode NOTIFY modeChanged)
    /// \endcond

public:
    /*!
      Defines the different rendering modes of a layer. Depending on the mode, certain layers can be
      replotted individually, without the need to replot (possibly complex) layerables on other
      layers.

      \see setMode
    */
    enum LayerMode
    {
        lmLogical ///< Layer is used only for rendering order, and shares paint buffer with all
                  ///< other adjacent logical layers.
        ,
        lmBuffered ///< Layer has its own paint buffer and may be replotted individually (see \ref
                   ///< replot).
    };
    Q_ENUM(LayerMode)

    QCPLayer(QCustomPlot* parentPlot, const QString& layerName);
    virtual ~QCPLayer();

    // getters:
    [[nodiscard]] QCPHandle<QCustomPlot> parentPlot() const;

    //! The plot this layer draws in, for the report beginTeardown makes.
    [[nodiscard]] QCustomPlot* teardownPlot() const override { return mParentPlot; }

    //! A layer is one of the parts the plot hands out.
    [[nodiscard]] bool isAPlotPart() const override { return true; }

    [[nodiscard]] QString name() const { return mName; }

    [[nodiscard]] int index() const { return mIndex; }

    [[nodiscard]] QList<QCPLayerableOps<QCPLayerable>> children() const;

    // One flag per child: 0 means the child is indexed and lies outside \a pixelArea on screen, so
    // it need not be drawn or hit tested; 1 means "look at it" (unindexed, on the side list, or a
    // hit). Const because a lookup may rebuild the index.
    [[nodiscard]] const std::vector<std::uint8_t>& itemCandidates(const QRectF& pixelArea) const;

    [[nodiscard]] bool visible() const { return mVisible; }

    [[nodiscard]] LayerMode mode() const { return mMode; }

    [[nodiscard]] QPointF pixelOffset() const;
    [[nodiscard]] bool canSkipRepaintForTranslation() const;
    [[nodiscard]] bool canTranslateInsteadOfRepaint() const;
    void invalidatePaintBuffer();

    // setters:
    void setVisible(bool visible);
    void setMode(LayerMode mode);

    // non-virtual methods:
    void replot();
    // Marks the layer for the next turn's repaint; a pan may still shift its old frame. GUI thread
    // only.
    void markDirty();

signals:
    void visibleChanged(bool visible);
    void modeChanged(QCPLayer::LayerMode mode);

protected:
    // property members:
    QCustomPlot* mParentPlot;
    QString mName;
    int mIndex;
    QList<QCPLayerable*> mChildren;
    bool mVisible;
    LayerMode mMode;

    // non-property members:
    QWeakPointer<QCPAbstractPaintBuffer> mPaintBuffer;
    //! Whether mPaintBuffer is this layer's alone: a buffered layer with nothing on it shares the
    //! buffer below (QCustomPlot::assignLayerBuffers), and a replot of it alone would clear that.
    bool mOwnsPaintBuffer = false;
    bool mHiDpiScreenPass = false; // drawToPaintBuffer on a device pixel ratio above 1
    quint64 mDirtyGeneration = 0;
    quint64 mDrawnGeneration = 0;
    //! The images of the painter slices this layer submitted, indexed by slice. Reserved to the
    //! slice cap once so that a QPainter holding one never outlives its storage.
    std::vector<QImage> mSliceImages;
    std::unique_ptr<QCPPainter> mSlicePainter; //!< the painter of the slice that is open, if any
    int mSliceCount = 0; //!< the slices this pass opened: the next free image index
    int mOpenSlice = -1; //!< the index of the open slice, or -1
    //! What an export paints at the end of this layer's pass, in the order it was recorded. Each
    //! entry owns the marker commands it paints: their object may be deleted before they land.
    std::vector<std::function<void(QCPPainter&)>> mDeferredMarkers;
    //! Whether this pass paints the layer's own buffer. An export paints every layerable into its
    //! painter: it opens no slice, and never reads or writes the screen's GPU state.
    bool mScreenPass = false;
    //! Whether GPU content is on this layer in this pass (see gpuContentSeen).
    bool mGpuContentSeen = false;

    // non-virtual methods:
    void noteDirtied();

    //! Whether painter-only content is currently going into a slice of this layer.
    [[nodiscard]] bool hasOpenPainterSlice() const { return mOpenSlice >= 0; }

    //! How many painter slices this pass can still open on this layer: zero when it can take none
    //! (no screen pass, no backend, or the cap spent), so a caller knows before it splits a
    //! recording across them.
    [[nodiscard]] int painterSlicesLeft();

    //! Whether GPU content is on this layer as it draws: its own, that of an earlier child of this
    //! pass, or that of the layers below it which share its paint buffer.
    [[nodiscard]] bool gpuContentSeen() const { return mGpuContentSeen; }

    //! Notes that a GPU run of this pass submitted content: painter-only content after it belongs
    //! over that content.
    void noteGpuContent() { mGpuContentSeen = true; }

    // The slice painter-only content draws into once GPU content is on this layer: \a from's state
    // on a transparent image of the output, submitted over the GPU content when the slice is
    // closed. The caller paints through the returned painter, then calls restoreSlicePainter().
    // Null when the layer cannot take one (the cap, a broken pipeline), and the caller then keeps
    // painting into the buffer, under that GPU content.
    [[nodiscard]] QCPPainter* painterSlice(const QCPPainter& from);
    void restoreSlicePainter();
    void closePainterSlice(QCPPainter& bufferPainter);

    [[nodiscard]] bool dirtiedAfterDraw() const { return mDirtyGeneration > mDrawnGeneration; }

    void draw(QCPPainter* painter);

    //! Defers \a list's markers to the end of this layer's pass: the screen draws a layer's markers
    //! in a scatter pass above the rest of it, and an export has to agree. They paint in \a from's
    //! state, the one their child would have painted them in.
    void deferMarkers(const QCPDrawList& list, const QCPDrawFrame& frame, const QCPPainter& from);
    void drawToPaintBuffer();
    void addChild(QCPLayerable* layerable, bool prepend);
    void removeChild(QCPLayerable* layerable);
    //! Detaches every child in \a dying in one pass. The caller says who hears it (a slot here
    //! would run inside a loop it can change); a caller that reports takes its own weak snapshot
    //! before the call, since the pass changes \a mChildren.
    void removeChildren(const QSet<QCPLayerable*>& dying);

private:
    // The image of the next slice, and the painter that fills it: does not touch the state of the
    // painter the caller paints with, which painterSlice() copies per use.
    bool openSlice();

    // The per-child item index: one packed R-tree per (key axis, value axis) pair, in data
    // coordinates so that it survives range changes. Kinds are 0 unindexed, 1 indexed, 2 side
    // (extent changed since the build: tested one by one).
    void rebuildItemIndex() const;
    mutable std::vector<std::uint8_t> mItemKind;
    mutable std::vector<int> mItemGroup;
    mutable std::vector<std::uint8_t> mItemCandidates;

    struct ItemIndexGroup
    {
        // QPointers: removeAxis() deletes an axis and this group outlives it until the next
        // rebuild. A dead axis makes the group unusable, and its items are then simply not culled.
        QPointer<QCPAxis> keyAxis;
        QPointer<QCPAxis> valueAxis;
        //! The frame the group's box is in, when it is keyed by a system rather than by a bare
        //! axis pair. A dead system makes the group unusable, like a dead axis.
        QPointer<QCPCoordinateSystem> system;
        bool systemKeyed = false;
        QCPSpatialIndex index;
        double maxPad = 0.0;
    };

    mutable std::vector<ItemIndexGroup> mItemGroups;
    mutable std::vector<int> mItemSide;
    mutable bool mItemIndexDirty = true;
    //! Whether the child list changed since the last build: a set of boxes that did not move still
    //! has to be sorted again when an item joined or left the layer.
    mutable bool mItemIndexMembershipChanged = true;
    mutable int mItemIndexBuilds = 0;

    // Every cache derived from the child list (index, axes, plottables) is stale after it changes.
    // The raw list the library's hot paths read.
    [[nodiscard]] QList<QCPLayerable*> childrenRaw() const { return mChildren; }
    //! Whether \a layerable is still one of this layer's children: a pass asks the list before it
    //! reads an object a draw override may have deleted outright.
    [[nodiscard]] bool hasChild(const QCPLayerable* layerable) const
    {
        return mChildren.contains(layerable);
    }
    //! The same, asked against \a snapshot, a copy of this list a pass took before it ran: the two
    //! share their data until one of them is written, so a list no removal touched is one pointer
    //! compare, and only a detached one is searched. A per-child scan of the live list would make
    //! every layer draw and every hit test quadratic in the number of children.
    [[nodiscard]] bool stillHolds(const QCPLayerable* layerable,
                                  const QList<QCPLayerable*>& snapshot) const
    {
        return mChildren.constData() == snapshot.constData() || mChildren.contains(layerable);
    }
    void childrenChanged();
    void invalidateItemIndex();
    void noteItemExtentChanged(QCPItem* item);

    // The frames the item children of this layer follow: the axes, the systems and the areas of
    // their positions. A range change on an axis, or a mapping change on a system, marks this
    // layer without walking every item of the plot. Rebuilt lazily from the child list; a moved
    // item unions its own frames in, and a superset only costs a repaint.
    void rebuildItemFrames() const;
    //! The frames an item follows changed (a position was rebound): collect them again before the
    //! next query. Cheap and rare, so the setters call it after they assigned.
    void invalidateItemFrames();
    void noteItemFrames(QCPItem* item);
    void collectItemFrames(QCPItem* item, std::vector<QPointer<QCPAxis>>& axes,
                           std::vector<QPointer<QCPCoordinateSystem>>& systems,
                           std::vector<QPointer<QCPArea>>& areas) const;
    [[nodiscard]] bool itemsUseAxis(const QCPAxis* axis) const;
    //! Whether an item position of this layer measures itself in \a area (its frame or its own
    //! ratio/pixel area): what a polar area marks dirty when its disc moves.
    [[nodiscard]] bool itemsUseArea(const QCPArea* area) const;
    mutable std::vector<QPointer<QCPAxis>> mItemAxes;
    mutable std::vector<QPointer<QCPCoordinateSystem>> mItemSystems;
    mutable std::vector<QPointer<QCPArea>> mItemAreas;
    mutable bool mItemFramesDirty = true;

    // The plottable children, in child order. Frame code asks for them on every replot; a cast per
    // child was a sixth of a frame on a layer of 10 000 items. Rebuilt lazily: a layerable joins
    // its layer from the base constructor, before it is a plottable.
    [[nodiscard]] const QList<QCPPlottable*>& plottableChildren() const;
    mutable QList<QCPPlottable*> mPlottableChildren;
    mutable bool mPlottableChildrenDirty = true;

    friend class QCPItem;
    friend class QCPAxis; // a scale type change invalidates the item index
    friend class QCPAxisRect; // a range change asks which layers follow the axis
    friend class QCPPolarArea; // it asks which layers draw items in its disc
    friend class QCPCoordinateSystem; // a system's own parameters move without an axis
    friend class TestItemIndex;

    Q_DISABLE_COPY_MOVE(QCPLayer)

    friend class QCustomPlot;
    friend class QCPLayerable;
    friend class TestPaintBuffer;
    friend class TestBusyIndicator;
    friend class TestQCPLegend;
    friend class TestPlottableGroup;
    friend class TestOverlay;
    friend class TestHistogramPlottable;
    friend class TestPipeline;
    friend class TestRepaint;
    friend class TestVectorField;
    friend class QCPDrawnCore;
};

class QCP_LIB_DECL QCPLayerable : public QObject, public QCPTeardown
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(bool visible READ visible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(QCPLayer* layer READ layer WRITE setLayerRaw NOTIFY layerChanged)
    Q_PROPERTY(bool antialiased READ antialiased WRITE setAntialiased NOTIFY antialiasedChanged)
    Q_PROPERTY(bool mouseTransparent READ mouseTransparent WRITE setMouseTransparent NOTIFY
                   mouseTransparentChanged)
    /// \endcond

public:
    // The handle of a layerable that declares neither Handle nor its own OpsFor (see QCPObjectOps).
    template <typename T>
    using OpsFor = QCPLayerableOps<T>;

    QCPLayerable(QCustomPlot* plot, QString targetLayer = QString(),
                 QCPLayerable* parentLayerable = nullptr);
    virtual ~QCPLayerable();

    // getters:
    [[nodiscard]] bool visible() const { return mVisible; }

    [[nodiscard]] QCPHandle<QCustomPlot> parentPlot() const;

    //! The plot this layerable draws in, for the report beginTeardown makes: null once the plot is
    //! gone, which the watcher tells without reading the freed object.
    [[nodiscard]] QCustomPlot* teardownPlot() const override
    {
        return mPlotWatch ? mParentPlot : nullptr;
    }

    [[nodiscard]] QCPLayerableOps<QCPLayerable> parentLayerable() const;

    [[nodiscard]] QCPHandle<QCPLayer> layer() const { return QCPHandle<QCPLayer>(mLayer); }

    [[nodiscard]] bool antialiased() const { return mAntialiased; }

    // When true, this layerable is skipped by hit-testing (layerableListAt), so
    // it never captures mouse clicks/hover nor shadows interactive elements
    // beneath it. Use for purely decorative overlays (e.g. a crosshair) that
    // would otherwise steal clicks from the legend/plottables below.
    [[nodiscard]] bool mouseTransparent() const { return mMouseTransparent; }

    // setters:
    void setVisible(bool on);
    void setLayer(const QCPHandle<QCPLayer>& layer);
    void setLayer(const QString& layerName);
    void setAntialiased(bool enabled);

    void setMouseTransparent(bool transparent);

    // introduced virtual methods:
    [[nodiscard]] virtual double selectTest(const QPointF& pos, bool onlySelectable,
                                            QVariant* details = nullptr) const;

    //! The cursor the mouse shows over this layerable at \a pos (widget pixels) while no button is
    //! held: the shape of the drag a press there, with \a modifiers held, would start, a resize or
    //! a move. None where a press drags nothing, which is the default. The plot asks on every
    //! hovering move and when a modifier key goes down or up, topmost first, and keeps the press's
    //! cursor for the whole drag: an answer must be cheap, and must not change the plot.
    [[nodiscard]] virtual std::optional<Qt::CursorShape>
    hoverCursor([[maybe_unused]] const QPointF& pos,
                [[maybe_unused]] Qt::KeyboardModifiers modifiers) const
    {
        return std::nullopt;
    }

    // non-property methods:
    [[nodiscard]] bool realVisibility() const;

    // False only when deselectEvent() would change nothing, so a deselect pass may skip this
    // layerable. The default answers "maybe"; items know exactly.
    [[nodiscard]] virtual bool mayBeSelected() const { return true; }

    // Schedules a full repaint of this layerable's layer next turn; a no-op without a plot or a
    // layer. GUI thread only. Virtual so an item can tell its layer that its extent may have
    // changed: an item that moves leaves the index and is tested one by one until the next rebuild.
    virtual void update();

signals:
    void layerChanged(QCPLayer* newLayer);
    void visibleChanged(bool visible);
    void antialiasedChanged(bool antialiased);
    void mouseTransparentChanged(bool mouseTransparent);

protected:
    // property members:
    bool mVisible;
    QCustomPlot* mParentPlot;
    QPointer<QCPLayerable> mParentLayerable;
    QCPLayer* mLayer;
    bool mAntialiased;
    bool mMouseTransparent = false;
    //! The colours the user gave this part: a theme leaves them alone.
    qcp::detail::ThemedColors mThemedColors;

    // introduced virtual methods:
    virtual void parentPlotInitialized(QCustomPlot* parentPlot);
    //! Takes this layerable, and every layerable it owns, out of its plot: the QObject children
    //! first, then the layer, the mouse grab and the plot link. Nothing signals, so the caller may
    //! keep the object.
    virtual void leaveThePlot();
    //! Called on the layerable a decoration named as its parent, when that decoration leaves the
    //! plot: the owner drops what it still names (an axis rect's title). Both are alive here.
    virtual void decorationLeft([[maybe_unused]] QCPLayerable* decoration) { }
    [[nodiscard]] virtual QCP::Interaction selectionCategory() const;
    [[nodiscard]] virtual QRect clipRect() const;
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const = 0;
    virtual void draw(QCPPainter* painter) = 0;
    // selection events:
    virtual void selectEvent(QMouseEvent* event, bool additive, const QVariant& details,
                             bool* selectionStateChanged);
    virtual void deselectEvent(bool* selectionStateChanged);
    //! The whole-object selectEvent(): selects, or toggles with \a additive, when \a selectable.
    //! Reports whether the state moved, even when a slot of setSelected() deleted \a object.
    template <typename Selectable>
    static void selectWhole(Selectable* object, bool selectable, bool additive,
                            bool* selectionStateChanged)
    {
        if (!selectable)
            return;
        const bool before = object->selected();
        const QPointer<Selectable> alive(object);
        object->setSelected(additive ? !before : true);
        if (selectionStateChanged)
            *selectionStateChanged = !alive || object->selected() != before;
    }
    //! The whole-object deselectEvent(), with the same report.
    template <typename Selectable>
    static void deselectWhole(Selectable* object, bool selectable, bool* selectionStateChanged)
    {
        if (!selectable)
            return;
        const bool before = object->selected();
        const QPointer<Selectable> alive(object);
        object->setSelected(false);
        if (selectionStateChanged)
            *selectionStateChanged = !alive || object->selected() != before;
    }
    // low-level mouse events:
    virtual void mousePressEvent(QMouseEvent* event, const QVariant& details);
    virtual void mouseMoveEvent(QMouseEvent* event, const QPointF& startPos);
    virtual void mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos);
    virtual void mouseDoubleClickEvent(QMouseEvent* event, const QVariant& details);
    virtual void wheelEvent(QWheelEvent* event);

    //! The body of a plain setter: the same value does nothing; another one asks for a redraw, is
    //! stored and is announced.
    template <typename Value, typename Owner, typename Arg>
    void change(Value& member, const std::type_identity_t<Value>& value,
                void (Owner::*changed)(Arg));

    //! The same, with \a redraw called instead of update() after the new value is stored, so it
    //! sees it. \a redraw is a callable or a member function of the class that announces the
    //! value; a class whose look change dirties more than its own layer calls this from its own
    //! change().
    template <typename Value, typename Owner, typename Arg, typename Redraw>
    void changeWith(Value& member, const std::type_identity_t<Value>& value,
                    void (Owner::*changed)(Arg), Redraw&& redraw);

    // non-property methods:
    //! The layer called \a name in \a plot, or the plot's current layer when the user removed it:
    //! library code that places a part on a standard layer reports nothing then.
    [[nodiscard]] static QCPHandle<QCPLayer> standardLayer(const QCustomPlot* plot,
                                                           const QString& name);
    void initializeParentPlot(QCustomPlot* parentPlot);
    //! Gives this part the plot's theme where the user set no colour. It happens when the part
    //! joins a plot and at every theme change; a class whose constructor is given the plot asks for
    //! it at the end of that constructor.
    void takeTheme();
    void setParentLayerable(QCPLayerable* parentLayerable);
    // Keeps its answer: moveBelow() aborts the reorder when the move was refused.
    bool moveToLayer(QCPLayer* layer, bool prepend);
    //! Moves this layerable to just below \a other in its layer, so \a other draws over it; a
    //! layerable on another layer moves to \a other's layer first. Nothing to do (already
    //! directly below it) or \a other without a layer is a silent no-op.
    void moveBelow(const QCPLayerable* other);
    void emitLayerChanged();
    //! Leaves the layer without a signal: for a destructor, where nothing may listen any more.
    void leaveLayerSilently();
    //! Drops the plot and the layer this object names when the plot has been deleted: its own
    //! teardown deletes it, and a slot a destructor ran may delete it too. Both were the plot's, so
    //! no step after this one reads freed memory. A no-op while the plot lives.
    void forgetGonePlot();
    void applyAntialiasingHint(QCPPainter* painter, bool localAntialiased,
                               QCP::AntialiasedElement overrideElement) const;

private:
    void reportConnectionsToThePlot();
    //! The identity of this object raw, for the per-object view builders.
    [[nodiscard]] QCustomPlot* parentPlotRaw() const { return mParentPlot; }
    [[nodiscard]] QCPLayer* layerRaw() const { return mLayer; }
    void setLayerRaw(QCPLayer* layer);
    //! The plot's theme raw, for the per-object view builders. Defined in layer.cpp.
    [[nodiscard]] QCPTheme* themeRaw() const;

    //! Writes \a theme into the colours this class has, those the user set apart. A subclass with
    //! colours of its own overrides it; code that draws reads QCPDrawContext::theme() instead.
    virtual void followTheme(const QCPTheme& theme);

    Q_DISABLE_COPY_MOVE(QCPLayerable)

    //! The plot as a guarded pointer, so forgetGonePlot() can tell that it was deleted. Only asked
    //! while mParentPlot is set: a path that clears mParentPlot leaves this one as it was.
    QPointer<QObject> mPlotWatch;

    friend class QCustomPlot;
    friend class QCPLayer;
    friend class QCPAxisRect;
    friend class QCPColorScaleHost;
    friend class QCPLegend; // its title is a child layerable, as the rect's
    friend class QCPLayout; // a hand-over drops the decoration an element named as its parent
    friend class QCPArea; // it hands its inset layout a parent plot and itself as parent
    friend class QCPPolarArea; // its mark pass reads the axes', grid's and plottables' layers raw
    friend class QCPCoordinateSystem; // reads its area's plot raw on the per-frame paths
    friend class QCPContourOverlay; // reads the parent plot raw while recording label tiles
    friend class QCPColormapRenderer; // reads the layer raw when invalidating its map image
    //! An element no layout holds tells the owner it named as its parent that it left.
    friend void qcp::detail::removeObject(QCPLayoutElement& element);
    friend QCP_LIB_DECL QCPDrawnView qcpDrawnViewOf(const QCPItem& item, QRect clip);
    friend QCP_LIB_DECL QCPDrawnView qcpDrawnViewOf(const QCPPlottable& plottable, QRect clip);
};

#endif // QCP_LAYER_H
