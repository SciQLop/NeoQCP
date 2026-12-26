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

#ifndef QCP_ITEM_H
#define QCP_ITEM_H

#include "../handle-fwd.h"
#include "../drawable.h"
#include "axis/axis.h"
#include "coords.h"
#include "global.h"
#include "layer.h"
#include "spatial-index.h"
#include "vector2d.h"
#include <functional>
#include <optional>

class QCPEmissionScope;

class QCPMouseEvent;
class QCPPainter;
class QCustomPlot;
class QCPItemPosition;
class QCPItem;
class QCPItemSpan;
class QCPSpanItem;
namespace qcp::detail
{
// Declared so the item's destructor can friend it: it stops a remove() that a changed() slot makes
// while the item is already being torn down. Defined in core.cpp.
QCP_LIB_DECL void removeObject(QCPItem& item);
} // namespace qcp::detail
class QCPAxisRect;
class QCPArea;
class QCPCoordinateSystem;
class QCPItemAnchorOps;
class QCPItemPositionOps;

class QCP_LIB_DECL QCPItemAnchor
{
    Q_GADGET
    friend class QCPLayer; // reads mParentItem to follow an anchor chain for repaint marking

public:
    QCPItemAnchor(QCPItem* parentItem, const QString& name,
                  std::function<QCP::Position()> where = {});
    virtual ~QCPItemAnchor();

    // getters:
    [[nodiscard]] QString name() const { return mName; }

    [[nodiscard]] virtual QPointF pixelPosition() const;

protected:
    // property members:
    QString mName;

    // non-property members:
    QCustomPlot* mParentPlot;
    QCPItem* mParentItem;
    //! Where the anchor sits, in whatever terms the item names it; resolved through the item's frame.
    std::function<QCP::Position()> mWhere;
    QSet<QCPItemPosition*> mChildrenX, mChildrenY;
    //! The pixel position last reported, kept because a dying item can no longer compute one.
    mutable QPointF mLastPixel;

    // introduced virtual methods:
    virtual QCPItemPosition* toQCPItemPosition() { return nullptr; }

    // non-virtual methods:
    //! Resolves and caches the pixel position for its effect: the answer a dying item keeps.
    void resolvePixelPosition() const;
    //! Detaches every position anchored here; \a keepPixelPosition leaves them where they are.
    void detachChildren(bool keepPixelPosition);
    void addChildX(QCPItemPosition* pos); // called from pos when this anchor is set as parent
    void removeChildX(
        QCPItemPosition* pos); // called from pos when its parent anchor is reset or pos deleted
    void addChildY(QCPItemPosition* pos); // called from pos when this anchor is set as parent
    void removeChildY(
        QCPItemPosition* pos); // called from pos when its parent anchor is reset or pos deleted

private:
    Q_DISABLE_COPY(QCPItemAnchor)

    friend class QCPItemPosition;
    friend class QCustomPlot; // take()/add() move an item between plots
    friend class QCPItem; // marks the items that follow its anchors
};

class QCP_LIB_DECL QCPItemPosition : public QCPItemAnchor
{
    Q_GADGET

public:
    /*!
      Defines the ways an item position can be specified. Thus it defines what the coordinates of a
      \ref set(QCP::Position) value mean.

      \see setType
    */
    enum PositionType
    {
        ptAbsolute ///< Static positioning in pixels, starting from the top left corner of the
                   ///< viewport/widget.
        ,
        ptViewportRatio ///< Static positioning given by a fraction of the viewport size. For
                        ///< example, if you call setCoords(0, 0), the position will be at the top
                        ///< left corner of the viewport/widget. setCoords(1, 1) will be at the
                        ///< bottom right corner, setCoords(0.5, 0) will be horizontally centered
                        ///< and vertically at the top of the viewport/widget, etc.
        ,
        ptAxisRectRatio ///< Static positioning given by a fraction of the axis rect size (see \ref
                        ///< setAxisRect). For example, if you call setCoords(0, 0), the position
                        ///< will be at the top left corner of the axis rect. setCoords(1, 1) will
                        ///< be at the bottom right corner, setCoords(0.5, 0) will be horizontally
                        ///< centered and vertically at the top of the axis rect, etc. You can also
                        ///< go beyond the axis rect by providing negative coordinates or
                        ///< coordinates larger than 1.
        ,
        ptPlotCoords ///< Dynamic positioning at a plot coordinate defined by two axes (see \ref
                     ///< setAxes).
        ,
        ptAxisRectAbsolute ///< Static positioning in pixels, starting from the top left corner of
                           ///< the axis rect (see \ref setAxisRect). Unlike \ref ptAbsolute, which
                           ///< is measured from the widget origin and therefore lands inside the
                           ///< axis/label margins for small coordinates, this keeps the offset
                           ///< relative to the plotting area and follows it across resizes.
    };
    Q_ENUM(PositionType)

    QCPItemPosition(QCPItem* parentItem, const QString& name);
    virtual ~QCPItemPosition() override;

    // getters:
    [[nodiscard]] PositionType type() const { return typeX(); }

    [[nodiscard]] PositionType typeX() const { return mPositionTypeX; }

    [[nodiscard]] PositionType typeY() const { return mPositionTypeY; }

    [[nodiscard]] QCPItemAnchorOps parentAnchor() const;

    [[nodiscard]] QCPItemAnchorOps parentAnchorX() const;

    [[nodiscard]] QCPItemAnchorOps parentAnchorY() const;

    [[nodiscard]] double key() const { return mKey; }

    [[nodiscard]] double value() const { return mValue; }

    [[nodiscard]] QPointF coords() const { return QPointF(mKey, mValue); }

    [[nodiscard]] qcp::HandleFor<QCPAxis> keyAxis() const
    {
        return qcp::makeHandle<qcp::HandleFor<QCPAxis>>(mKeyAxis);
    }

    [[nodiscard]] qcp::HandleFor<QCPAxis> valueAxis() const
    {
        return qcp::makeHandle<qcp::HandleFor<QCPAxis>>(mValueAxis);
    }

    [[nodiscard]] QCPAxisRectOps<QCPAxisRect> axisRect() const;

    //! The coordinate system this position maps plot coordinates through; null without one (the
    //! cartesian one-axis idiom, or a position with no plot-coordinate slot).
    [[nodiscard]] QCPHandle<QCPCoordinateSystem> system() const;
    //! The area this position measures ratios and pixels in: the axis rect for the cartesian types,
    //! a polar area for a position bound to a polar system.
    [[nodiscard]] QCPHandle<QCPArea> area() const;
    //! (0, 0) for an item outside a plot: built but not placed yet, or taken (QCustomPlot::take).
    [[nodiscard]] virtual QPointF pixelPosition() const override;

    // setters:
    void setType(PositionType type);
    void setTypeX(PositionType type);
    void setTypeY(PositionType type);
    void setParentAnchor(const QCPItemAnchorOps& parentAnchor, bool keepPixelPosition = false);
    void setParentAnchorX(const QCPItemAnchorOps& parentAnchor, bool keepPixelPosition = false);
    void setParentAnchorY(const QCPItemAnchorOps& parentAnchor, bool keepPixelPosition = false);
    //! Writes two numbers in the space chosen by setType(X/Y) and setParentAnchor(X/Y): the only
    //! case a single QCP::Position cannot name is a mixed pair or a one-sided anchor. Prefer set().
    void setCoords(double key, double value);
    //! Names the two axes the plot-coordinate slots map through; two null axes unbind. A dead
    //! handle is refused as misuse, and the binding stays.
    void setAxes(const QCPHandle<QCPAxis>& keyAxis, const QCPHandle<QCPAxis>& valueAxis);
    void setAxisRect(const QCPHandle<QCPAxisRect>& axisRect);
    //! Binds this position to \a system: its plot-coordinate slots map through the system, and its
    //! area becomes the system's area unless one was set explicitly. A system of another plot is
    //! refused as misuse, and the old binding stays.
    void setSystem(const QCPHandle<QCPCoordinateSystem>& system);
    //! Sets the area ratios and axis-rect pixels are measured in. setAxisRect() is the cartesian
    //! form; a null area leaves the position without one.
    void setArea(const QCPHandle<QCPArea>& area);
    //! Moves the position to a pixel, keeping its space and its type.
    void setPixelPosition(const QCP::Pixels& pixelPosition);
    //! Writes the position in a typed space (see coords.h).
    void set(const QCP::Position& position);
    //! Reads the position back; a 2.x combination the variant does not model comes back as pixels.
    //! Named asPosition() because value() already returns the value coordinate. \a snapshot is set
    //! to true by that fallback: the pixels are this instant's, and only a re-read moves them.
    [[nodiscard]] QCP::Position asPosition(bool* snapshot = nullptr) const;

protected:
    // property members:
    PositionType mPositionTypeX, mPositionTypeY;
    //! The frame the plot-coordinate slots map through, when the position has one.
    QCPHandle<QCPCoordinateSystem> mSystem;
    QCPHandle<QCPArea> mArea;
    double mKey, mValue;
    QCPItemAnchor *mParentAnchorX, *mParentAnchorY;

    // reimplemented virtual methods:
    virtual QCPItemPosition* toQCPItemPosition() override { return this; }

    [[nodiscard]] bool mayFollow(const QCPItemAnchor* parentAnchor) const;
    //! The one refusal check of setParentAnchor/X/Y: a report per misused call.
    [[nodiscard]] bool refusesParentAnchor(const QCPItemAnchorOps& parentAnchor) const;
    void setParentAnchorXUnchecked(QCPItemAnchor* parentAnchor, bool keepPixelPosition);
    void setParentAnchorYUnchecked(QCPItemAnchor* parentAnchor, bool keepPixelPosition);

private:
    Q_DISABLE_COPY(QCPItemPosition)
    friend class QCPItemTracer;
    friend class QCPItemRSpan; // reads its edge's axes on every anchor read
    friend class QCPItemSpan; // keeps its edges' mixed coordinate types
    friend class QCPSpanItem; // moves an edge to a pixel, keeping its type
    // The 2.x projections, cached so per-frame paths read them without a qobject_cast. With a
    // cartesian system, the pair is its projection; with no system, the unresolved pair (a one-axis
    // position keeps its axis, 4i R-2); null on any other system. The rect is the area as an axis
    // rect, null on any other area. Only setSystem, setAxes and setArea write them.
    QCPHandle<QCPAxis> mKeyAxis, mValueAxis;
    QCPHandle<QCPAxisRect> mAxisRect;
    //! The pixels a QCP::DataOffset adds to its data point, zero otherwise. Only set() writes it:
    //! every setter that speaks about the coordinates alone clears it, because the 2.x slots hold a
    //! data point and nothing else. The tracer's silent coordinate write keeps it, for the same
    //! reason: it writes the data point the offset rides on.
    QCP::PixelOffset mPixelOffset;
    // K8: the per-item-per-frame paths read the frame raw instead of building a handle per
    // position. keyAxisRaw and valueAxisRaw are inline; the other three are out of line.
    [[nodiscard]] QCPAxis* keyAxisRaw() const { return mKeyAxis.get(); }
    [[nodiscard]] QCPAxis* valueAxisRaw() const { return mValueAxis.get(); }
    //! The key axis, unless it left the plot: a removed axis maps nothing, and a position that named
    //! one names none any more (the same answer a free leaves).
    [[nodiscard]] QCPAxis* liveKeyAxis() const;
    [[nodiscard]] QCPAxis* liveValueAxis() const;
    [[nodiscard]] QCPItemAnchor* parentAnchorXRaw() const { return mParentAnchorX; }
    [[nodiscard]] QCPItemAnchor* parentAnchorYRaw() const { return mParentAnchorY; }
    //! The handle of \a anchor, owned by the item the anchor belongs to, not by this position's.
    [[nodiscard]] QCPItemAnchorOps anchorHandle(QCPItemAnchor* anchor) const;
    // Out of line, so a PIC build does not inline it even in item.cpp (+6 % on item creation):
    // the position's own code reads mAxisRect directly.
    [[nodiscard]] QCPAxisRect* axisRectRaw() const;
    [[nodiscard]] QCPCoordinateSystem* systemRaw() const;
    [[nodiscard]] QCPArea* areaRaw() const;

    [[nodiscard]] bool isOfAnotherPlot(const QCPLayerable* part) const;
    //! Drops a parent anchor the caller already knows is set, without turning the type ptAbsolute.
    void detachFromParent();

    friend class QCPItem;
    friend class QCPAxis;
    friend class QCPAxisRect;
    friend class QCPLayer;
    friend class QCPItemAnchor; // detaches its children by the raw link, while the item tears down
    friend class QCustomPlot; // cuts the anchor links of an item it removes
    friend class QCPItemPositionOps; // builds the anchor handle of the parent anchor
    friend QCP_LIB_DECL QCPDrawnView qcpDrawnViewOf(const QCPItem& item, QRect clip);

    // True when the pixel dependency graph above  parent comes back here: a position depends on its
    // own parent anchor on the same axis, a plain anchor on every position of its item.
    [[nodiscard]] bool parentChainReachesThis(QCPItemAnchor* parent) const;

    //! Whether this position needs its frame (system transform + area ratio) rather than the 2.x
    //! per-slot projections: a plot slot without both axes, or a ratio slot measured in an area
    //! whose ratio does not separate.
    [[nodiscard]] bool needsFrame() const;
    //! The pixel pixelPosition reports, before its NaN clamp.
    [[nodiscard]] QPointF resolvePixel() const;

    // Writes the pixels a QCP::DataOffset rides on, and repaints when they move: an offset-only
    // change still changes what the item draws.
    void setPixelOffset(const QCP::PixelOffset& offset);

    void writeCoords(double key, double value);
    void writePixelPosition(const QPointF& pixelPosition);

    // The tracer derives this position from its graph on every draw: storing must not mark, or the
    // draw itself would dirty the layer and the plot would never settle.
    void assignCoords(double key, double value);
};

// What an item occupies, for the layer's spatial index, is QCPItemExtent (drawable.h): the data box
// of its recording on one axis pair, plus the pixels its drawing may add around it. A side that
// cannot be expressed in data coordinates is infinite.

class QCP_LIB_DECL QCPItem : public QCPLayerable, public QCPDrawable
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(bool clipToAxisRect READ clipToAxisRect WRITE setClipToAxisRect NOTIFY
                   clipToAxisRectChanged)
    Q_PROPERTY(QCPAxisRect* clipAxisRect READ clipAxisRect WRITE setClipAxisRectRaw NOTIFY
                   clipAxisRectChanged)
    Q_PROPERTY(
        QCP::SelectionType selectable READ selectable WRITE setSelectable NOTIFY selectableChanged)
    Q_PROPERTY(bool selected READ selected WRITE setSelected NOTIFY selectionChanged)
    Q_PROPERTY(QCPArea* clipArea READ clipArea WRITE setClipAreaRaw NOTIFY clipAreaChanged)
    /// \endcond

public:
    //! An item is one of the parts the plot hands out.
    [[nodiscard]] bool isAPlotPart() const override { return true; }
    template <typename T>
    using OpsFor = QCPItemOps<T>;

    QCPItem();
    virtual ~QCPItem() override;

    // getters:
    [[nodiscard]] bool clipToAxisRect() const { return mClipToAxisRect; }

    [[nodiscard]] QCPAxisRectOps<QCPAxisRect> clipAxisRect() const;
    //! The area this item is clipped to; the cartesian form (clipAxisRect()) projects it.
    [[nodiscard]] QCPHandle<QCPArea> clipArea() const;

    [[nodiscard]] QCP::SelectionType selectable() const
    {
        return mSelectable ? QCP::stWhole : QCP::stNone;
    }

    [[nodiscard]] bool selected() const { return mSelected; }
    [[nodiscard]] bool mayBeSelected() const override { return mSelected; }

    // setters:
    void setClipToAxisRect(bool clip);
    void setClipAxisRect(const QCPHandle<QCPAxisRect>& rect);
    //! Clips this item to \a area: any area, so a polar item clips to its disc. setClipAxisRect() is
    //! the cartesian form. A null area means the plot viewport.
    void setClipArea(const QCPHandle<QCPArea>& area);
    Q_SLOT void setSelectable(QCP::SelectionType selectable);
    Q_SLOT void setSelected(bool selected);
    // Tells the layer that this item may have moved (see QCPLayer::noteItemExtentChanged).
    void update() override;

    //! The data box this item's recording covers, in the axes it measures in: left is the lower key,
    //! top the lower value, width and height positive. Empty when the recording holds no data
    //! position, and empty for an item that draws through positions alone. Answering before the
    //! first replot records the item, so it is the box the item is about to draw.
    [[nodiscard]] QRectF dataRect() const;

    // reimplemented virtual methods:
    //! The click path: the distance to the recording, or -1 when the click misses it.
    [[nodiscard]] double selectTest(const QPointF& pos, bool onlySelectable,
                      QVariant* details = nullptr) const override;

    // introduced virtual methods:
    //! The recording: append what this item draws to \a context. Pure: an item that forgot it would
    //! otherwise compile and draw nothing.
    virtual void draw(QCPDrawContext& context) const = 0;

    //! What the recording occupies in data coordinates.
    [[nodiscard]] std::optional<QCPDataBox> drawnDataRange() const override;
    //! The pixel distance from \a at to the recording, or none when it missed.
    [[nodiscard]] std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;

    /*!
      What this item's drawing depends on besides its own content: the items its positions hang
      from, hashed in order by their content generation and their own dependency revision. An item
      without parent anchors answers 0, and the walk costs only the null checks of its positions.
    */
    [[nodiscard]] quint64 dependencyRevision() const override;

    //! Tells the layer the frames its positions follow changed (a position was rebound): the
    //! layer's frame lists are rebuilt before the next repaint or hit test.
    void noteFramesChanged();
    //! Moves the item onto the data layer of the inset its positions measure in, and back when they
    //! leave one.
    void followPositionsLayer();

    //! The first position: what a recording reads the item's axes from.
    [[nodiscard]] QCPItemPositionOps firstPosition() const;

    //! The legend icon: the recording, unless the class records its own.
    void drawLegendIcon(QCPDrawContext& icon) const override { draw(icon); }


    // Child slot in the owning layer, written when that layer rebuilds its index (QCPLayer).
    mutable int mItemSlot = -1;

    // non-virtual methods:
    [[nodiscard]] QList<QCPItemPositionOps> positions() const;

    [[nodiscard]] QList<QCPItemAnchorOps> anchors() const;

    [[nodiscard]] QCPItemPositionOps position(const QString& name) const;
    [[nodiscard]] QCPItemAnchorOps anchor(const QString& name) const;
    [[nodiscard]] bool hasAnchor(const QString& name) const;

signals:
    //! Sent once per update(): the item's recording, and what hangs off it, has changed. A slot may
    //! delete the item or the plot. An item that hangs off a deleted item sends it once the deleted
    //! item has let go of it, before the delete returns.
    void changed();
    void selectionChanged();
    void selectableChanged();
    void deleteRequested();
    void clipToAxisRectChanged(bool clipToAxisRect);
    void clipAxisRectChanged(QCPAxisRect* clipAxisRect);
    void clipAreaChanged(QCPArea* clipArea);

protected:
    // property members:
    bool mClipToAxisRect;
    QCPHandle<QCPArea> mClipArea;
    QList<QCPItemPosition*> mPositions;
    QList<QCPItemAnchor*> mAnchors;
    bool mSelectable, mSelected;

    // The index box is protected on purpose; the suites that check it read it here.
    friend class TestItemIndex;
    friend class TestItemPosition;
    friend class TestRepaint;

    // reimplemented virtual methods:
    [[nodiscard]] virtual QCP::Interaction selectionCategory() const override;
    [[nodiscard]] virtual QRect clipRect() const override;
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    //! Replays the recording. Every item records, so this is final: draw(QCPDrawContext&) is the
    //! one an item overrides.
    void draw(QCPPainter* painter) final;

    /*! Returns the box the layer's spatial index uses, in data coordinates, or none when a box
      cannot describe it.

      The layer's spatial index skips the item in a frame or a hit test that cannot touch it. The
      box must contain everything draw() paints and every point selectTest() can return a distance
      below the selection tolerance for; \a pixelPad is the slack around it that pens, line endings
      and other pixel-space growth need.

      An item that records answers from its recording, once it has one: the box of what draw()
      appended, made of data positions only. An item that does not record keeps the positions-based
      answer of its subclass; the default here returns none, so a user item is drawn and tested
      exactly as before. */
    [[nodiscard]] virtual std::optional<QCPItemExtent> indexExtent() const;

    // The mouse handlers, as QCPLayerable knows them: final, because an item handles the mouse with
    // the value event below. This is where the press part is remembered and the drag is kept.
    void mousePressEvent(QMouseEvent* event, const QVariant& details) final;
    void mouseMoveEvent(QMouseEvent* event, const QPointF& startPos) final;
    void mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos) final;
    void mouseDoubleClickEvent(QMouseEvent* event, const QVariant& details) final;

    /*! The mouse handlers an item overrides, and the ones a plot reaches through the four final
      methods above. All four ignore the event: an item that wants a press calls accept() on it,
      and then it gets the whole drag, with the part the press hit. */
    virtual void mousePressEvent(QCPMouseEvent* event);
    virtual void mouseMoveEvent(QCPMouseEvent* event);
    virtual void mouseReleaseEvent(QCPMouseEvent* event);
    virtual void mouseDoubleClickEvent(QCPMouseEvent* event);

    //! What the core reads from this item this frame.
    [[nodiscard]] QCPDrawnView view() const;

    //! The recording, its keys and its caches.
    mutable QCPDrawnCore mCore;

    //! Where the previous mouse event of the drag was: the press for the first move.
    QCP::Pixels mMouseLastPixels {};
    //! The part the press hit, kept for the whole drag.
    int mMousePressPart = -1;
    //! What the press's hitTest answered, for an item whose details are its own.
    QVariant mMousePressDetails;

    friend class QCPMouseEvent; // reads the recording's frame for data() and lastData()
    void markFollowersDirty();
    bool mMarking = false;
    //! How many of the positions hang from another item's anchor, so that an item that hangs from
    //! nothing can answer dependencyRevision() without walking them.
    void noteAnchoredPosition(int change) { mAnchoredPositions += change; }
    int mAnchoredPositions = 0;
    //! What the layer's index saw of this item at its last build. A restyle marks the item and moves
    //! no box, and comparing against this one is what lets the index keep its sort.
    QCPItemExtent mIndexExtent;
    bool mIndexExtentValid = false;
    // The extent of these positions, or nullopt when they do not share one axis pair or when both
    // axes are unusable. \a pixelPad is the room the drawing needs around the positions.
    [[nodiscard]] std::optional<QCPItemExtent>
    positionsExtent(double pixelPad, const QList<QCPItemPosition*>& positions) const;

    // events:
    virtual void selectEvent(QMouseEvent* event, bool additive, const QVariant& details,
                             bool* selectionStateChanged) override;
    virtual void deselectEvent(bool* selectionStateChanged) override;

    // introduced virtual methods:
    //! Called when a plot takes this item out, after its positions forgot that plot: a subclass
    //! drops what it holds of the plot's other objects (a graph it follows, an inset it points at).
    virtual void didLeavePlot() { }
    //! Called by \a position after its coordinates moved from \a before, as its last action, when
    //! \ref mPositionsSignal is set: an item whose properties read its positions signals them here.
    virtual void positionMoved(const QCPItemPosition* position, QPointF before)
    {
        Q_UNUSED(position)
        Q_UNUSED(before)
    }

    // non-virtual methods:
    [[nodiscard]] double rectDistance(const QRectF& rect, const QPointF& pos, bool filledRect) const;
    [[nodiscard]] QCPItemPositionOps createPosition(const QString& name);
    [[nodiscard]] QCPItemAnchorOps createAnchor(const QString& name,
                                                std::function<QCP::Position()> where);

private:
    Q_DISABLE_COPY_MOVE(QCPItem)

    QPointer<QCustomPlot> mRegisteredPlot; // the plot whose item list holds this one
    // What the Q_PROPERTY WRITEs name: Qt's property system hands a pointer, the public setters
    // take a handle and refuse a dead one.
    void setClipAxisRectRaw(QCPAxisRect* rect);
    void setClipAreaRaw(QCPArea* area);
    void leavePlot();
    void releaseAnchors();

    friend void qcp::detail::removeObject(QCPItem& item); // asks whether the item is already dying

protected:
    //! Set by an item whose properties read its positions (the spans): its positions call
    //! positionMoved and hold an emission scope in their multi-step setters. Off, a position write
    //! costs neither, which item creation (two positions per item) would feel.
    bool mPositionsSignal = false;

    friend class QCustomPlot;
    friend class QCPItemAnchor;
    friend class QCPItemPosition; // keeps mAnchoredPositions true
    friend class QCPAxis;         // asks which items hang from it, on a range change
    friend class QCPAxisRect;     // the frames an item follows, at a range change
    friend class QCPItemCreationState; // moves the positions of the item being created

    // K8: the per-frame paths read the lists raw, the public getters build a handle per element.
    [[nodiscard]] const QList<QCPItemPosition*>& positionsRaw() const { return mPositions; }
    [[nodiscard]] const QList<QCPItemAnchor*>& anchorsRaw() const { return mAnchors; }
    [[nodiscard]] const QCPItemPosition* firstPositionRaw() const { return mPositions.value(0); }
    //! The part a member handle names, for the item's own per-frame code (R-6). The item is alive
    //! while its own code runs, so the handle's owner check is skipped.
    template <typename Handle>
    [[nodiscard]] static auto raw(const Handle& handle)
    {
        return handle.rawPart();
    }
    // Writes mItemSlot at rebuild, so a move costs no search, and reads mIndexExtent to see whether
    // a rebuild has anything to re-sort.
    friend class QCPLayer;

    // K8: the drawn view reads the clip raw, once per item per frame.
    [[nodiscard]] QCPArea* clipAreaRaw() const;
    [[nodiscard]] QCPAxisRect* clipAxisRectRaw() const;
    friend QCP_LIB_DECL QCPDrawnView qcpDrawnViewOf(const QCPItem& item, QRect clip);
};

/*!
  The fluent handle of an item: what QCustomPlot::add<T>() and QCPAxisRect::add<T>() return. The item
  is built from the arguments of add<T>(args...), then placed and bound to the area it lands in.
  Subclass contract as in QCPObjectOps; the position setters of a concrete item (setStart/setEnd,
  ...) take a QCP::Position, written with QCP::Data, QCP::Pixels, QCP::AxisRatio or their mixed
  forms.
*/
template <typename T, typename Self>
class QCPItemOps : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPItemOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPItemOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setClipToAxisRect(bool clip)
    {
        return this->apply([&](T& i) { i.setClipToAxisRect(clip); });
    }
    Ret setPen(const QPen& pen)
    {
        return this->apply([&](T& i) { i.setPen(pen); });
    }
    Ret setClipAxisRect(const QCPHandle<QCPAxisRect>& rect)
    {
        return this->apply([&](T& o) { o.setClipAxisRect(rect); });
    }
    Ret setClipArea(const QCPHandle<QCPArea>& area)
    {
        return this->apply([&](T& o) { o.setClipArea(area); });
    }
    Ret setSelectable(QCP::SelectionType selectable)
    {
        return this->apply([&](T& o) { o.setSelectable(selectable); });
    }
    Ret setSelected(bool selected)
    {
        return this->apply([&](T& o) { o.setSelected(selected); });
    }
};


/*!
  The handle of one of an item's anchors: it is not a QObject, so the item that owns it watches it.
  \c anchor.name() is the fluent, refusal-checked read; \c anchor-> is the QCPHandle-style fast path.
*/
class QCP_LIB_DECL QCPItemAnchorOps : public QCPPartHandle<QCPItem, QCPItemAnchor>
{
public:
    using Base = QCPPartHandle<QCPItem, QCPItemAnchor>;
    using Base::Base;
    QCPItemAnchorOps() = default;
    //! The handle a QCP::AnchorOffset keeps, as the ops that take an anchor.
    QCPItemAnchorOps(const Base& base) : Base(base) { }

    [[nodiscard]] QString name() const
    {
        return this->read(QString(), [](const QCPItemAnchor& anchor) { return anchor.name(); });
    }
    [[nodiscard]] QPointF pixelPosition() const
    {
        return this->read(QPointF(),
                          [](const QCPItemAnchor& anchor) { return anchor.pixelPosition(); });
    }
    //! The anchor plus a pixel offset, the 2.x `anchor + offset`: a position takes it as its
    //! coordinates, and refuses it once the anchor's item is gone.
    [[nodiscard]] QCP::AnchorOffset operator+(QCP::PixelOffset offset) const
    {
        return QCP::AnchorOffset { std::make_shared<const Base>(*this), offset };
    }
};

/*!
  The handle of one of an item's positions. The setters chain, each one a misuse report and no change
  once the item is gone; the reads answer their default there.
*/
class QCP_LIB_DECL QCPItemPositionOps : public QCPPartHandle<QCPItem, QCPItemPosition>
{
public:
    using Base = QCPPartHandle<QCPItem, QCPItemPosition>;
    using Base::Base;

    // reads:
    [[nodiscard]] QString name() const
    {
        return this->read(QString(), [](const QCPItemPosition& p) { return p.name(); });
    }
    [[nodiscard]] QCPItemPosition::PositionType type() const
    {
        return this->read(QCPItemPosition::ptAbsolute, [](const QCPItemPosition& p) { return p.type(); });
    }
    [[nodiscard]] QCPItemPosition::PositionType typeX() const
    {
        return this->read(QCPItemPosition::ptAbsolute,
                          [](const QCPItemPosition& p) { return p.typeX(); });
    }
    [[nodiscard]] QCPItemPosition::PositionType typeY() const
    {
        return this->read(QCPItemPosition::ptAbsolute,
                          [](const QCPItemPosition& p) { return p.typeY(); });
    }
    [[nodiscard]] double key() const
    {
        return this->read(0.0, [](const QCPItemPosition& p) { return p.key(); });
    }
    [[nodiscard]] double value() const
    {
        return this->read(0.0, [](const QCPItemPosition& p) { return p.value(); });
    }
    [[nodiscard]] QPointF coords() const
    {
        return this->read(QPointF(), [](const QCPItemPosition& p) { return p.coords(); });
    }
    [[nodiscard]] QPointF pixelPosition() const
    {
        return this->read(QPointF(), [](const QCPItemPosition& p) { return p.pixelPosition(); });
    }
    [[nodiscard]] QCP::Position asPosition(bool* snapshot = nullptr) const
    {
        return this->read(QCP::Position(),
                          [&](const QCPItemPosition& p) { return p.asPosition(snapshot); });
    }
    [[nodiscard]] qcp::HandleFor<QCPAxis> keyAxis() const
    {
        return this->read(qcp::HandleFor<QCPAxis>(),
                          [](const QCPItemPosition& p) { return p.keyAxis(); });
    }
    [[nodiscard]] qcp::HandleFor<QCPAxis> valueAxis() const
    {
        return this->read(qcp::HandleFor<QCPAxis>(),
                          [](const QCPItemPosition& p) { return p.valueAxis(); });
    }
    [[nodiscard]] QCPAxisRectOps<QCPAxisRect> axisRect() const;
    [[nodiscard]] QCPHandle<QCPCoordinateSystem> system() const
    {
        return this->read(QCPHandle<QCPCoordinateSystem>(),
                          [](const QCPItemPosition& p) { return p.system(); });
    }
    [[nodiscard]] QCPHandle<QCPArea> area() const
    {
        return this->read(QCPHandle<QCPArea>(), [](const QCPItemPosition& p) { return p.area(); });
    }
    [[nodiscard]] QCPItemAnchorOps parentAnchor() const { return parentAnchorX(); }
    [[nodiscard]] QCPItemAnchorOps parentAnchorX() const;
    [[nodiscard]] QCPItemAnchorOps parentAnchorY() const;

    //! Every position is also an anchor: the handle hands it out as one.
    //! Built from the base handle: from *this, the copy would pick this very operator and call
    //! itself without end, which clang takes as undefined and traps.
    operator QCPItemAnchorOps() const { return QCPItemAnchorOps(static_cast<const Base&>(*this)); }
    //! The position as an anchor plus a pixel offset, the 2.x `position + offset` (see
    //! QCP::AnchorOffset).
    [[nodiscard]] QCP::AnchorOffset operator+(QCP::PixelOffset offset) const
    {
        const auto anchor = std::make_shared<const QCP::AnchorHandle>(static_cast<QCPItemAnchorOps>(*this));
        return QCP::AnchorOffset { anchor, offset };
    }

    // setters:
    // Setters are const, as the handle is: a const member handle still moves its part.
    QCPItemPositionOps set(const QCP::Position& position) const
    {
        this->change([&](QCPItemPosition& p) { p.set(position); });
        return *this;
    }
    QCPItemPositionOps setCoords(double key, double value) const
    {
        this->change([&](QCPItemPosition& p) { p.setCoords(key, value); });
        return *this;
    }
    QCPItemPositionOps setType(QCPItemPosition::PositionType type) const
    {
        this->change([&](QCPItemPosition& p) { p.setType(type); });
        return *this;
    }
    QCPItemPositionOps setTypeX(QCPItemPosition::PositionType type) const
    {
        this->change([&](QCPItemPosition& p) { p.setTypeX(type); });
        return *this;
    }
    QCPItemPositionOps setTypeY(QCPItemPosition::PositionType type) const
    {
        this->change([&](QCPItemPosition& p) { p.setTypeY(type); });
        return *this;
    }
    QCPItemPositionOps setAxes(const QCPHandle<QCPAxis>& keyAxis,
                               const QCPHandle<QCPAxis>& valueAxis) const
    {
        this->change([&](QCPItemPosition& p) { p.setAxes(keyAxis, valueAxis); });
        return *this;
    }
    QCPItemPositionOps setAxisRect(const QCPHandle<QCPAxisRect>& axisRect) const
    {
        this->change([&](QCPItemPosition& p) { p.setAxisRect(axisRect); });
        return *this;
    }
    QCPItemPositionOps setSystem(const QCPHandle<QCPCoordinateSystem>& system) const
    {
        this->change([&](QCPItemPosition& p) { p.setSystem(system); });
        return *this;
    }
    QCPItemPositionOps setArea(const QCPHandle<QCPArea>& area) const
    {
        this->change([&](QCPItemPosition& p) { p.setArea(area); });
        return *this;
    }
    QCPItemPositionOps setPixelPosition(const QCP::Pixels& pixels) const
    {
        this->change([&](QCPItemPosition& p) { p.setPixelPosition(pixels); });
        return *this;
    }
    QCPItemPositionOps setParentAnchor(const QCPItemAnchorOps& anchor,
                                       bool keepPixelPosition = false) const
    {
        this->change([&](QCPItemPosition& p) { p.setParentAnchor(anchor, keepPixelPosition); });
        return *this;
    }
    QCPItemPositionOps setParentAnchorX(const QCPItemAnchorOps& anchor,
                                        bool keepPixelPosition = false) const
    {
        this->change([&](QCPItemPosition& p) { p.setParentAnchorX(anchor, keepPixelPosition); });
        return *this;
    }
    QCPItemPositionOps setParentAnchorY(const QCPItemAnchorOps& anchor,
                                        bool keepPixelPosition = false) const
    {
        this->change([&](QCPItemPosition& p) { p.setParentAnchorY(anchor, keepPixelPosition); });
        return *this;
    }
};

#endif // QCP_ITEM_H
