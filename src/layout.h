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

#ifndef QCP_LAYOUT_H
#define QCP_LAYOUT_H

#include <QHash>
#include <array>
#include "coords.h"
#include <memory>
#include <optional>

#include "coords.h"
#include "global.h"
#include "layer.h"

class QCPLayout;
class QCPLayoutElement;
class QCustomPlot;

class QCPAlignmentGroup;
class QCPColorScale;

class QCP_LIB_DECL QCPLayoutElement : public QCPLayerable
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QRect outerRect READ outerRect WRITE setOuterRect NOTIFY outerRectChanged)
    Q_PROPERTY(QMargins margins READ margins WRITE setMargins NOTIFY marginsChanged)
    Q_PROPERTY(QMargins minimumMargins READ minimumMargins WRITE setMinimumMargins NOTIFY
                   minimumMarginsChanged)
    Q_PROPERTY(QSize minimumSize READ minimumSize WRITE setMinimumSize NOTIFY minimumSizeChanged)
    Q_PROPERTY(QSize maximumSize READ maximumSize WRITE setMaximumSize NOTIFY maximumSizeChanged)
    Q_PROPERTY(SizeConstraintRect sizeConstraintRect READ sizeConstraintRect WRITE
                   setSizeConstraintRect NOTIFY sizeConstraintRectChanged)
    Q_PROPERTY(QCP::MarginSides autoMargins READ autoMargins WRITE setAutoMargins NOTIFY
                   autoMarginsChanged)
    /// \endcond

public:
    //! A layout element is one of the parts the plot hands out.
    [[nodiscard]] bool isAPlotPart() const override { return true; }
    /*!
      Defines the phases of the update process, that happens just before a replot. At each phase,
      \ref updateLayout is called with the according UpdatePhase value.
    */
    enum UpdatePhase
    {
        upPreparation ///< Phase used for any type of preparation that needs to be done before
                      ///< margin calculation and layout
        ,
        upMargins ///< Phase in which the margins are calculated and set
        ,
        upLayout ///< Final phase in which the layout system places the rects of the elements
    };
    Q_ENUM(UpdatePhase)

    /*!
      Defines to which rect of a layout element the size constraints that can be set via \ref
      setMinimumSize and \ref setMaximumSize apply. The outer rect (\ref outerRect) includes the
      margins (e.g. in the case of a QCPAxisRect the axis labels), whereas the inner rect (\ref
      rect) does not.

      \see setSizeConstraintRect
    */
    enum SizeConstraintRect
    {
        scrInnerRect ///< Minimum/Maximum size constraints apply to inner rect
        ,
        scrOuterRect ///< Minimum/Maximum size constraints apply to outer rect, thus include layout
                     ///< element margins
    };
    Q_ENUM(SizeConstraintRect)

    explicit QCPLayoutElement(QCustomPlot* parentPlot = nullptr);
    virtual ~QCPLayoutElement() override;

    // getters:
    // Out of line: the handle of the parent layout needs the complete QCPLayout.
    [[nodiscard]] QCPHandle<QCPLayout> layout() const;

    [[nodiscard]] QRect rect() const { return mRect; }

    [[nodiscard]] QRect outerRect() const { return mOuterRect; }

    [[nodiscard]] QMargins margins() const { return mMargins; }

    [[nodiscard]] QMargins minimumMargins() const { return mMinimumMargins; }

    [[nodiscard]] QCP::MarginSides autoMargins() const { return mAutoMargins; }

    [[nodiscard]] QSize minimumSize() const { return mMinimumSize; }

    [[nodiscard]] QSize maximumSize() const { return mMaximumSize; }

    [[nodiscard]] SizeConstraintRect sizeConstraintRect() const { return mSizeConstraintRect; }

    //! The group this element's \a side aligns with, if any: an element joins one group per side.
    [[nodiscard]] QPointer<QCPAlignmentGroup> alignmentGroup(QCP::MarginSide side) const;

    //! Whether this element's destructor has started: a slot that runs there must not free it again,
    //! and qcp::detail::removeObject() is the one place that asks before a plain delete.
    //! \see QCPLayerable::isBeingDestroyed()

    // setters:
    void setOuterRect(const QRect& rect);
    void setMargins(const QMargins& margins);
    void setMinimumMargins(const QMargins& margins);
    void setAutoMargins(QCP::MarginSides sides);
    void setMinimumSize(const QSize& size);
    void setMaximumSize(const QSize& size);
    void setSizeConstraintRect(SizeConstraintRect constraintRect);

    // introduced virtual methods:
    virtual void updateLayout(UpdatePhase phase);
    // A layout setter (margins, spacing, stretch, insets) must call this first: it invalidates what
    // this element draws and, for a layout, everything it arranges.
    virtual void markLayoutAppearanceDirty();
    [[nodiscard]] virtual QSize minimumOuterSizeHint() const;
    [[nodiscard]] virtual QSize maximumOuterSizeHint() const;
    //! Where an inset layout aligns this element, which \a size in \a area: \a current unless it has a better place.
    [[nodiscard]] virtual Qt::Alignment chosenAlignment(const QRect& area, const QSize& size, Qt::Alignment current) const;
    [[nodiscard]] virtual QList<QCPHandle<QCPLayoutElement>> elements(bool recursive) const;

    // reimplemented virtual methods:
    [[nodiscard]] virtual double selectTest(const QPointF& pos, bool onlySelectable,
                              QVariant* details = nullptr) const override;

signals:
    void outerRectChanged(const QRect& outerRect);
    void marginsChanged(const QMargins& margins);
    void minimumMarginsChanged(const QMargins& minimumMargins);
    void minimumSizeChanged(const QSize& minimumSize);
    void maximumSizeChanged(const QSize& maximumSize);
    void sizeConstraintRectChanged(QCPLayoutElement::SizeConstraintRect sizeConstraintRect);
    void autoMarginsChanged(QCP::MarginSides autoMargins);

protected:
    // property members:
    QCPLayout* mParentLayout;
    QSize mMinimumSize, mMaximumSize;
    SizeConstraintRect mSizeConstraintRect;
    QRect mRect, mOuterRect;
    QMargins mMargins, mMinimumMargins;
    QCP::MarginSides mAutoMargins;
    // One alignment group per side, in the order of alignmentSlot(): left, right, top, bottom.
    std::array<QPointer<QCPAlignmentGroup>, 4> mAlignmentGroups;

    //! Detaches \a element from the layout that holds it, leaving it to the plot: a move between
    //! cells releases first, then the new layout adopts. A layout being destroyed lets go.
    static void leaveLayoutOf(QCPLayoutElement* element);

    // introduced virtual methods:
    [[nodiscard]] virtual int calculateAutoMargin(QCP::MarginSide side);
    virtual void layoutChanged();
    //! The child elements raw, for the layout's own passes. The default converts elements().
    [[nodiscard]] virtual QList<QCPLayoutElement*> elementsRaw(bool recursive) const;
    //! Gives the plot to the parts this element owns himself, before its own layer change reaches
    //! them: a part with no plot yet has no layer to take and reports misuse. A legend's title and
    //! a colour scale's bar are such parts.
    virtual void initializeOwnedParts([[maybe_unused]] QCustomPlot* parentPlot) { }

    // reimplemented virtual methods:
    virtual void applyDefaultAntialiasingHint([[maybe_unused]] QCPPainter* painter) const override
    {
    }

    virtual void draw([[maybe_unused]] QCPPainter* painter) override { }

    virtual void parentPlotInitialized(QCustomPlot* parentPlot) override;
    virtual void leaveThePlot() override;

private:
    Q_DISABLE_COPY_MOVE(QCPLayoutElement)

    //! The index of \a side in mAlignmentGroups, or -1 for anything but one of the four sides.
    static int alignmentSlot(QCP::MarginSide side);
    [[nodiscard]] bool alignedEdgeMoved() const;

    friend class QCustomPlot;
    friend class QCPLayout;
    // Its own title and colour scale are QObject children of the plot: it takes them out itself.
    friend class QCPAxisRect;
    friend class QCPAlignmentGroup;
    //! An element no layout holds (a rect's title element) leaves the plot before its free.
    friend void qcp::detail::removeObject(QCPLayoutElement& element);
    friend class QCPPlottable; // walks the layout for the legend rows a name change touches
    friend class QCPColorScale; // reports user and size changes to the element that owns it
    friend class QCPColorScaleHost;
};

class QCP_LIB_DECL QCPLayout : public QCPLayoutElement
{
    Q_OBJECT

public:
    explicit QCPLayout();

    // reimplemented virtual methods:
    virtual void updateLayout(UpdatePhase phase) override;
    [[nodiscard]] virtual QList<QCPHandle<QCPLayoutElement>> elements(bool recursive) const override;

    // introduced virtual methods:
    [[nodiscard]] virtual int elementCount() const = 0;
    [[nodiscard]] virtual QCPHandle<QCPLayoutElement> elementAt(int index) const = 0;
    //! takeAt() gives the element away: it leaves this layout and the plot, its plottables and
    //! items going with the rect they draw in, and the caller owns it. A bad index is misuse.
    //! Not invokable: a method a script calls cannot hand a pointer back.
    [[nodiscard]] std::unique_ptr<QCPLayoutElement> takeAt(int index);
    //! take() gives \a element away, found by handle: a dead handle is misuse, an element of
    //! another layout is not taken.
    [[nodiscard]] std::unique_ptr<QCPLayoutElement> take(
        const QCPHandle<QCPLayoutElement>& element);
    Q_INVOKABLE virtual void simplify();

    // non-virtual methods:
    Q_INVOKABLE void removeAt(int index);
    //! remove() deletes \a element, found by handle: a dead handle, or an element of another
    //! layout, is misuse and nothing changes.
    void remove(const QCPHandle<QCPLayoutElement>& element);
    Q_INVOKABLE void clear();

    // introduced virtual methods:
    void markLayoutAppearanceDirty() override;

signals:
    //! Announces that \a element has left this layout, the way a Qt model announces a removal: it is
    //! out of its cell when the signal runs, and it is still there to be read. It is freed when the
    //! event loop gets to it, and its QObject::destroyed follows that. take() and takeAt() announce
    //! too, and a container removed in the same call drops the announcements for its own children.
    //! A plain `delete` of the element is not announced: only its own destroyed() fires. A layout
    //! being destroyed announces nothing.
    void elementRemoved(QCPLayoutElement* element);

protected:
    virtual void layoutChildren();
    //! The child elements raw, for the layout's own passes.
    [[nodiscard]] virtual QList<QCPLayoutElement*> elementsRaw(bool recursive) const override;
    //! elementAt() raw, for the layout's own passes. The default converts elementAt().
    [[nodiscard]] virtual QCPLayoutElement* elementAtRaw(int index) const;

    //! Empties the cell \a index and returns the element raw; the caller drops its links.
    [[nodiscard]] virtual QCPLayoutElement* detachAt(int index) = 0;
    //! Takes \a element out of this layout and leaves it in the plot, which keeps it: a move
    //! between cells goes through here, and takeAt() is the one that gives it away.
    [[nodiscard]] bool release(QCPLayoutElement* element);
    //! Gives \a element away: it leaves the plot (its layer, its groups, its grab) and returns
    //! unparented. The callers hold a scope, so their leave paths deliver nothing before it.
    [[nodiscard]] static std::unique_ptr<QCPLayoutElement> handOver(QCPLayoutElement* element);
    // The one door every insertion path takes an element through: it releases it from the layout
    // that holds it. Its last step, so the insertion's own scope still holds the release's slots.
    void leavePreviousLayout(QCPLayoutElement* element);
    //! Marks \a element retired and hands it over: it is out of the layout and the plot at once,
    //! freed later, or now when this layout tears down (see qcp::detail::takeAndRetire).
    void retireElement(QCPLayoutElement* element);
    //! Tells whoever listens that \a element has left this layout: the one place both doors
    //! (retireElement and takeAt) go through, so no removal of an element misses it.
    void announceRemoval(QCPLayoutElement* element);
    //! Called once \a element has left this layout, whether it was deleted or handed over: a
    //! subclass keeps its own bookkeeping here (a legend rewraps its selection).
    virtual void elementLeft([[maybe_unused]] QCPLayoutElement* element) { }
    //! The cell \a element sits in, or -1.
    [[nodiscard]] virtual int indexOf(const QCPLayoutElement* element) const;

    // non-virtual methods:
    void sizeConstraintsChanged() const;
    void adoptElement(QCPLayoutElement* el);
    void tellOfNewCells(const QList<QPointer<QCPLayoutElement>>& elements);
    //! A refusal in its two forms: \c kept leaves the element where it is, the text a handle door
    //! reports, and \c deleted adds what a \c unique_ptr door did with the element it was handed,
    //! which it deletes.
    struct RefusalText
    {
        const char* kept;
        const char* deleted;
    };
    //! Why \a el may not join this layout, or an empty text when it may: the one refusal every
    //! insertion path shares. A layout with a plot refuses another plot's element, since an area
    //! lives in the plot that owns its axes and systems and moving one means building a new one
    //! there. A layout with no plot refuses any element that still names one: attach the layout to
    //! the plot first, then fill it.
    [[nodiscard]] RefusalText insertionRefusal(const QCPLayoutElement* el) const;
    //! Why \a el may not join this layout, written for a \c unique_ptr door: nullptr when it may,
    //! otherwise the text that ends by saying the element handed in was deleted. Every \c unique_ptr
    //! adder asks this once, in place of the three checks it shares with the move forms.
    [[nodiscard]] const char* handedInRefusal(const QCPLayoutElement* el) const;
    //! Whether \a el is this plot's to move: it sits in a layout of this plot, or it is the plot's
    //! legend. Everything else is handed over with a unique_ptr, the form that may take ownership.
    [[nodiscard]] bool isThisPlotsElement(const QCPLayoutElement* el) const;
    //! Whether \a el is this layout or holds it: moving one of those in would make it its own
    //! ancestor. Looks through the elements \a el holds.
    [[nodiscard]] bool holdsThisLayout(const QCPLayoutElement* el) const;
    //! The element a move form was handed, or nullptr after one misuse report: the checks every
    //! move shares, in the order a caller reads them.
    [[nodiscard]] QCPLayoutElement* movedElement(const QCPHandle<QCPLayoutElement>& element) const;
    //! Whether every adder here answers quietly: this layout's destructor has started, so it holds
    //! nothing more and is about to free what it holds (see QCPTeardown). The adders ask this once
    //! their arguments are usable, so a real misuse is still reported. A unique_ptr handed to one of
    //! them is deleted as the adder returns: it never became the layout's.
    [[nodiscard]] bool refusesWhileDying() const { return isBeingDestroyed(); }
    //! Whether this layout can hold \a el at all: a legend takes its own rows and nothing else, and
    //! every other layout takes any element. The forms that add or move an element ask it before the
    //! element joins.
    [[nodiscard]] virtual bool admitsElement(const QCPLayoutElement* el) const;
    [[nodiscard]] QVector<int> getSectionSizes(QVector<int> maxSizes, QVector<int> minSizes,
                                 QVector<double> stretchFactors, int totalSize) const;
    [[nodiscard]] static QSize getFinalMinimumOuterSize(const QCPLayoutElement* el);
    [[nodiscard]] static QSize getFinalMaximumOuterSize(const QCPLayoutElement* el);

private:
    Q_DISABLE_COPY_MOVE(QCPLayout)
    friend class QCPLayoutElement;
    friend class QCPLayoutGrid;
    friend class QCustomPlot; // its own walks read the children raw
    friend void qcp::detail::removeObject(QCPLayoutElement& element); // releases, then deletes
};

//! Where a grid holds an element: its top left cell and how far it covers.
struct QCPGridCell
{
    int row = 0;
    int column = 0;
    int rowSpan = 1;
    int columnSpan = 1;

    [[nodiscard]] bool operator==(const QCPGridCell&) const = default;
};

class QCP_LIB_DECL QCPLayoutGrid : public QCPLayout
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QList<double> columnStretchFactors READ columnStretchFactors WRITE
                   setColumnStretchFactors NOTIFY columnStretchFactorsChanged)
    Q_PROPERTY(QList<double> rowStretchFactors READ rowStretchFactors WRITE setRowStretchFactors
                   NOTIFY rowStretchFactorsChanged)
    Q_PROPERTY(
        QCP::PixelLength columnSpacing READ columnSpacing WRITE setColumnSpacing NOTIFY columnSpacingChanged)
    Q_PROPERTY(QCP::PixelLength rowSpacing READ rowSpacing WRITE setRowSpacing NOTIFY rowSpacingChanged)
    Q_PROPERTY(FillOrder fillOrder READ fillOrder WRITE setFillOrder NOTIFY fillOrderChanged)
    Q_PROPERTY(int wrap READ wrap WRITE setWrap NOTIFY wrapChanged)
    /// \endcond

public:
    /*!
      Defines in which direction the grid is filled when using
      \ref addElement(std::unique_ptr<QCPLayoutElement>).
      The column/row at which wrapping into the next row/column occurs can be specified with \ref
      setWrap.

      \see setFillOrder
    */
    enum FillOrder
    {
        foRowsFirst ///< Rows are filled first, and a new element is wrapped to the next column if
                    ///< the row count would exceed \ref setWrap.
        ,
        foColumnsFirst ///< Columns are filled first, and a new element is wrapped to the next row
                       ///< if the column count would exceed \ref setWrap.
    };
    Q_ENUM(FillOrder)

    explicit QCPLayoutGrid();
    virtual ~QCPLayoutGrid() override;

    // getters:
    [[nodiscard]] int rowCount() const { return mElements.size(); }

    [[nodiscard]] int columnCount() const { return mElements.size() > 0 ? mElements.first().size() : 0; }

    [[nodiscard]] QList<double> columnStretchFactors() const { return mColumnStretchFactors; }

    [[nodiscard]] QList<double> rowStretchFactors() const { return mRowStretchFactors; }

    [[nodiscard]] QCP::PixelLength columnSpacing() const { return QCP::PixelLength { double(mColumnSpacing) }; }

    [[nodiscard]] QCP::PixelLength rowSpacing() const { return QCP::PixelLength { double(mRowSpacing) }; }

    [[nodiscard]] int wrap() const { return mWrap; }

    [[nodiscard]] FillOrder fillOrder() const { return mFillOrder; }

    [[nodiscard]] std::optional<QCP::PixelLength> rowHeight(int row) const;
    [[nodiscard]] std::optional<QCP::PixelLength> columnWidth(int column) const;

    // setters:
    void setColumnStretchFactor(int column, double factor);
    void setColumnStretchFactors(const QList<double>& factors);
    void setRowStretchFactor(int row, double factor);
    void setRowStretchFactors(const QList<double>& factors);
    void setColumnSpacing(QCP::PixelLength pixels);
    void setRowSpacing(QCP::PixelLength pixels);
    void setWrap(int count);
    void setFillOrder(FillOrder order, bool rearrange = true);
    void setRowHeight(int row, std::optional<QCP::PixelLength> height);
    void setColumnWidth(int column, std::optional<QCP::PixelLength> width);

    // reimplemented virtual methods:
    virtual void layoutChildren() override;

    [[nodiscard]] virtual int elementCount() const override { return rowCount() * columnCount(); }

    [[nodiscard]] virtual QCPHandle<QCPLayoutElement> elementAt(int index) const override;
    virtual void simplify() override;
    [[nodiscard]] virtual QSize minimumOuterSizeHint() const override;
    [[nodiscard]] virtual QSize maximumOuterSizeHint() const override;

    // non-virtual methods:
    [[nodiscard]] QCPHandle<QCPLayoutElement> element(int row, int column) const;
    //! The span of \a element in this grid; a dead handle, an element no longer here or an element
    //! of another layout is misuse and returns an empty cell.
    [[nodiscard]] QCPGridCell span(const QCPHandle<QCPLayoutElement>& element) const;
    //! addElement() takes \a element over and returns the handle of what it now holds; an empty
    //! pointer and a refused element are misuse, and a refused element is deleted.
    QCPHandle<QCPLayoutElement> addElement(QCPGridCell cell,
                                           std::unique_ptr<QCPLayoutElement> element);
    QCPHandle<QCPLayoutElement> addElement(int row, int column,
                                           std::unique_ptr<QCPLayoutElement> element);
    QCPHandle<QCPLayoutElement> addElement(std::unique_ptr<QCPLayoutElement> element);
    //! The handle forms move an element this plot already owns, out of the cell it sits in: a dead
    //! handle, an element this plot does not own, an element that holds this layout and an
    //! occupied cell are misuse, and nothing moves. A null pointer names neither form.
    QCPHandle<QCPLayoutElement> addElement(QCPGridCell cell,
                                           const QCPHandle<QCPLayoutElement>& element);
    QCPHandle<QCPLayoutElement> addElement(int row, int column,
                                           const QCPHandle<QCPLayoutElement>& element);
    QCPHandle<QCPLayoutElement> addElement(const QCPHandle<QCPLayoutElement>& element);
    [[nodiscard]] bool hasElement(int row, int column) const;
    Q_INVOKABLE void expandTo(int newRowCount, int newColumnCount);
    Q_INVOKABLE void insertRow(int newIndex);
    Q_INVOKABLE void insertColumn(int newIndex);
    [[nodiscard]] int rowColToIndex(int row, int column) const;
    void indexToRowCol(int index, int& row, int& column) const;

signals:
    void columnStretchFactorsChanged(const QList<double>& columnStretchFactors);
    void rowStretchFactorsChanged(const QList<double>& rowStretchFactors);
    void columnSpacingChanged(QCP::PixelLength columnSpacing);
    void rowSpacingChanged(QCP::PixelLength rowSpacing);
    void fillOrderChanged(QCPLayoutGrid::FillOrder fillOrder);
    void wrapChanged(int wrap);

protected:
    [[nodiscard]] int indexOf(const QCPLayoutElement* element) const override;
    [[nodiscard]] virtual QCPLayoutElement* elementAtRaw(int index) const override;
    [[nodiscard]] virtual QCPLayoutElement* detachAt(int index) override;

    // property members:
    QList<QList<QCPLayoutElement*>> mElements;
    QList<double> mColumnStretchFactors;
    QList<double> mRowStretchFactors;
    QList<std::optional<QCP::PixelLength>> mColumnWidths;
    QList<std::optional<QCP::PixelLength>> mRowHeights;
    QHash<QCPLayoutElement*, QCPGridCell> mSpans;
    int mColumnSpacing, mRowSpacing;
    int mWrap;
    FillOrder mFillOrder;

    // non-virtual methods:
    void getMinimumRowColSizes(QVector<int>* minColWidths, QVector<int>* minRowHeights) const;
    void getMaximumRowColSizes(QVector<int>* maxColWidths, QVector<int>* maxRowHeights) const;

private:
    friend class QCustomPlot; // mStretchInside
    //! Along this axis of a broken axis the stretch factors share the inner rects, not the outer ones: the
    //! parts show their ranges at one scale, though only the outer ones carry labels.
    std::optional<Qt::Orientation> mStretchInside;
    [[nodiscard]] QVector<int> sectionSizes(Qt::Orientation orientation, QVector<int> largest, QVector<int> smallest,
                                            int total) const;
    void stretchFactorsMoved(const QList<double>& columns, const QList<double>& rows);
    [[nodiscard]] QCPGridCell cellOf(QCPLayoutElement* element) const;
    //! The next cell the fill order and the wrap give for a rectangle of \a rowSpan rows and
    //! \a columnSpan columns, without an element in it.
    [[nodiscard]] QPoint nextFreeCell(int rowSpan = 1, int columnSpan = 1, QPoint from = {});
    [[nodiscard]] QList<QPointer<QCPLayoutElement>> fillCells(const QList<QCPLayoutElement*>& elements);
    void occupy(const QCPGridCell& cell, QCPLayoutElement* element);
    //! Whether any element other than \a exceptEl covers a cell of \a cell.
    [[nodiscard]] bool overlapsOther(const QCPGridCell& cell,
                                     const QCPLayoutElement* exceptEl) const;
    //! Puts \a element in a cell without asking whether it may move: the move forms have asked.
    //! Returns the element as a handle, built inside its scope, so a slot the growth runs cannot
    //! leave the caller a raw pointer to read.
    QCPHandle<QCPLayoutElement> placeElement(QCPGridCell cell, QCPLayoutElement* element);
    QCPHandle<QCPLayoutElement> placeElement(int row, int column, QCPLayoutElement* element);
    //! setFillOrder() takes every element out and back: it signals the lists once, at the end.
    bool mRearranging = false;

    Q_DISABLE_COPY_MOVE(QCPLayoutGrid)
};

namespace qcp::detail
{
//! A rect of \a size at the side or corner of \a area; centred along a direction \a alignment does not name.
[[nodiscard]] QCP_LIB_DECL QRect alignedIn(const QRect& area, const QSize& size, Qt::Alignment alignment);
}

class QCP_LIB_DECL QCPLayoutInset : public QCPLayout
{
    Q_OBJECT

public:
    /*!
      Defines how the placement and sizing is handled for a certain element in a QCPLayoutInset.
    */
    enum InsetPlacement
    {
        ipFree ///< The element may be positioned/sized arbitrarily, see \ref setInsetRect
        ,
        ipBorderAligned ///< The element is aligned to one of the layout sides, see \ref
                        ///< setInsetAlignment
        ,
        ipInnerRect ///< The element's inner rect (its outer rect less its margins) takes the inset
                    ///< rect, measured in the rect of the area the layout belongs to, not in this
                    ///< layout's own (margin-reduced) rect: see QCPAxisRect::addInset
    };
    Q_ENUM(InsetPlacement)

    explicit QCPLayoutInset();
    virtual ~QCPLayoutInset() override;

    // getters:
    [[nodiscard]] InsetPlacement insetPlacement(int index) const;
    [[nodiscard]] Qt::Alignment insetAlignment(int index) const;
    [[nodiscard]] QRectF insetRect(int index) const;

    // setters:
    void setInsetPlacement(int index, InsetPlacement placement);
    void setInsetAlignment(int index, Qt::Alignment alignment);
    //! The same, for the element itself; an empty or foreign handle is misuse.
    void setInsetAlignment(const QCPHandle<QCPLayoutElement>& element, Qt::Alignment alignment);
    void setInsetRect(int index, const QRectF& rect);

    // reimplemented virtual methods:
    virtual void layoutChildren() override;
    [[nodiscard]] virtual int elementCount() const override;
    [[nodiscard]] virtual QCPHandle<QCPLayoutElement> elementAt(int index) const override;

    virtual void simplify() override { }

    [[nodiscard]] virtual double selectTest(const QPointF& pos, bool onlySelectable,
                              QVariant* details = nullptr) const override;

    // non-virtual methods:
    //! addElement() takes \a element over and returns the handle of what it now holds; an empty
    //! pointer and a refused element are misuse, and a refused element is deleted.
    QCPHandle<QCPLayoutElement> addElement(std::unique_ptr<QCPLayoutElement> element,
                                           Qt::Alignment alignment);
    QCPHandle<QCPLayoutElement> addElement(std::unique_ptr<QCPLayoutElement> element,
                                           const QRectF& rect);
    //! The handle forms move an element this plot already owns: a dead handle, an empty one, an
    //! element this plot does not own and one that holds this inset are misuse, and nothing moves.
    //! A null pointer names neither form.
    QCPHandle<QCPLayoutElement> addElement(const QCPHandle<QCPLayoutElement>& element,
                                           Qt::Alignment alignment);
    QCPHandle<QCPLayoutElement> addElement(const QCPHandle<QCPLayoutElement>& element,
                                           const QRectF& rect);

protected:
    [[nodiscard]] virtual QCPLayoutElement* elementAtRaw(int index) const override;
    [[nodiscard]] virtual QCPLayoutElement* detachAt(int index) override;

    // property members:
    QList<QCPLayoutElement*> mElements;
    QList<InsetPlacement> mInsetPlacement;
    QList<Qt::Alignment> mInsetAlignment;
    QList<QRectF> mInsetRect;

private:
    Q_DISABLE_COPY_MOVE(QCPLayoutInset)
};

#endif // QCP_LAYOUT_H
