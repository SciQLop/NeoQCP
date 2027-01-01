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

#include "layout.h"
#include <cmath>

#include <memory>
#include <numeric>
#include <string>

#include "alignment-group.h"
#include "core.h"
#include "retire.h"
#include "misuse.h"

namespace
{
[[nodiscard]] bool validGridCell(const QCPGridCell& cell)
{
    return cell.row >= 0 && cell.column >= 0 && cell.rowSpan >= 1 && cell.columnSpan >= 1;
}

[[nodiscard]] int gridPixels(const QCP::PixelLength& length)
{
    return qRound(qBound(0.0, length.px, double(QWIDGETSIZE_MAX)));
}
} // namespace

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPLayoutElement
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPLayoutElement
  \brief The abstract base class for all objects that form \ref thelayoutsystem "the layout system".

  This is an abstract base class. As such, it can't be instantiated directly, rather use one of its
  subclasses.

  A Layout element is a rectangular object which can be placed in layouts. It has an outer rect
  (QCPLayoutElement::outerRect) and an inner rect (\ref QCPLayoutElement::rect). The difference
  between outer and inner rect is called its margin. The margin can either be set to automatic or
  manual (\ref setAutoMargins) on a per-side basis. If a side is set to manual, that margin can be
  set explicitly with \ref setMargins and will stay fixed at that value. If it's set to automatic,
  the layout element subclass will control the value itself (via \ref calculateAutoMargin).

  Layout elements can be placed in layouts (base class QCPLayout) like QCPLayoutGrid. The top level
  layout is reachable via \ref QCustomPlot::plotLayout, and is a \ref QCPLayoutGrid. Since \ref
  QCPLayout itself derives from \ref QCPLayoutElement, layouts can be nested.

  Thus in QCustomPlot one can divide layout elements into two categories: The ones that are
  invisible by themselves, because they don't draw anything. Their only purpose is to manage the
  position and size of other layout elements. This category of layout elements usually use
  QCPLayout as base class. Then there is the category of layout elements which actually draw
  something. For example, QCPAxisRect, QCPLegend and QCPTextElement are of this category. This does
  not necessarily mean that the latter category can't have child layout elements. QCPLegend for
  instance, actually derives from QCPLayoutGrid and the individual legend items are child layout
  elements in the grid layout.
*/

/*! \fn void QCPLayoutElement::outerRectChanged(const QRect& outerRect)

  This signal is emitted when \ref outerRect changes, after the plot delivers its deferred
  signals.

  An export (QCustomPlot::toPixmap, QCustomPlot::savePdf, QCustomPlot::toPainter) lays the plot out
  at the export size and back: a listener gets the export rect, then the screen rect, both after
  the export is done.
*/

/*! \fn void QCPLayoutElement::marginsChanged(const QMargins& margins)

  This signal is emitted when \ref margins changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLayoutElement::minimumMarginsChanged(const QMargins& minimumMargins)

  This signal is emitted when \ref minimumMargins changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLayoutElement::minimumSizeChanged(const QSize& minimumSize)

  This signal is emitted when \ref minimumSize changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLayoutElement::maximumSizeChanged(const QSize& maximumSize)

  This signal is emitted when \ref maximumSize changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLayoutElement::sizeConstraintRectChanged(QCPLayoutElement::SizeConstraintRect
  sizeConstraintRect)

  This signal is emitted when \ref sizeConstraintRect changes, after the plot delivers its deferred
  signals.
*/

/* start documentation of inline functions */

QCPHandle<QCPLayout> QCPLayoutElement::layout() const
{
    return QCPHandle<QCPLayout>(mParentLayout);
}

/*! \fn QRect QCPLayoutElement::rect() const

  Returns the inner rect of this layout element. The inner rect is the outer rect (\ref outerRect,
  \ref setOuterRect) shrinked by the margins (\ref setMargins, \ref setAutoMargins).

  In some cases, the area between outer and inner rect is left blank. In other cases the margin
  area is used to display peripheral graphics while the main content is in the inner rect. This is
  where automatic margin calculation becomes interesting because it allows the layout element to
  adapt the margins to the peripheral graphics it wants to draw. For example, \ref QCPAxisRect
  draws the axis labels and tick labels in the margin area, thus needs to adjust the margins (if
  \ref setAutoMargins is enabled) according to the space required by the labels of the axes.

  \see outerRect
*/

/*! \fn QRect QCPLayoutElement::outerRect() const

  Returns the outer rect of this layout element. The outer rect is the inner rect expanded by the
  margins (\ref setMargins, \ref setAutoMargins). The outer rect is used (and set via \ref
  setOuterRect) by the parent \ref QCPLayout to control the size of this layout element.

  \see rect
*/

/* end documentation of inline functions */

/*! \fn void QCPLayoutElement::autoMarginsChanged(QCP::MarginSides autoMargins)

  This signal is emitted when \ref autoMargins changes, after the plot delivers its deferred
  signals.
*/

/*!
  Creates an instance of QCPLayoutElement and sets default values.
*/
QCPLayoutElement::QCPLayoutElement(QCustomPlot* parentPlot)
        : QCPLayerable(parentPlot)
        , // parenthood is changed as soon as layout element gets inserted into a layout (except for
          // top level layout)
        mParentLayout(nullptr)
        , mMinimumSize()
        , mMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX)
        , mSizeConstraintRect(scrInnerRect)
        , mRect(0, 0, 0, 0)
        , mOuterRect(0, 0, 0, 0)
        , mMargins(0, 0, 0, 0)
        , mMinimumMargins(0, 0, 0, 0)
        , mAutoMargins(QCP::msAll)
{
}

QCPLayoutElement::~QCPLayoutElement()
{
    beginTeardown(this);
    // remove() clears every side the group holds, and may delete the group: read each slot afresh.
    for (const QPointer<QCPAlignmentGroup>& group : mAlignmentGroups)
        if (group)
            group->leave(this, QCP::msAll);
    // The qobject_cast is the safeguard for a layout that did not empty itself: a layout being
    // destroyed has no cell left to drop.
    leaveLayoutOf(this);
}

/*!
  Sets the outer rect of this layout element. If the layout element is inside a layout, the layout
  sets the position and size of this layout element using this function.

  Calling this function externally has no effect, since the layout will overwrite any changes to
  the outer rect upon the next replot.

  The layout element will adapt its inner \ref rect by applying the margins inward to the outer
  rect.

  \see rect
*/
void QCPLayoutElement::setOuterRect(const QRect& rect)
{
    if (mOuterRect != rect)
    {
        mOuterRect = rect;
        mRect = mOuterRect.adjusted(mMargins.left(), mMargins.top(), -mMargins.right(),
                                    -mMargins.bottom());
        qcpEmit(this, mParentPlot, &QCPLayoutElement::outerRectChanged, outerRect());
    }
}

/*!
  Sets the margins of this layout element. If \ref setAutoMargins is disabled for some or all
  sides, this function is used to manually set the margin on those sides. Sides that are still set
  to be handled automatically are ignored and may have any value in \a margins.

  The margin is the distance between the outer rect (controlled by the parent layout via \ref
  setOuterRect) and the inner \ref rect (which usually contains the main content of this layout
  element).

  \see setAutoMargins
*/
void QCPLayoutElement::setMargins(const QMargins& margins)
{
    if (mMargins != margins)
    {
        markLayoutAppearanceDirty();
        mMargins = margins;
        mRect = mOuterRect.adjusted(mMargins.left(), mMargins.top(), -mMargins.right(),
                                    -mMargins.bottom());
        qcpEmit(this, mParentPlot, &QCPLayoutElement::marginsChanged, this->margins());
    }
}

/*!
  If \ref setAutoMargins is enabled on some or all margins, this function is used to provide
  minimum values for those margins.

  The minimum values are not enforced on margin sides that were set to be under manual control via
  \ref setAutoMargins.

  \see setAutoMargins
*/
void QCPLayoutElement::setMinimumMargins(const QMargins& margins)
{
    changeWith(mMinimumMargins, margins, &QCPLayoutElement::minimumMarginsChanged,
               &QCPLayoutElement::markLayoutAppearanceDirty);
}

/*!
  Sets on which sides the margin shall be calculated automatically. If a side is calculated
  automatically, a minimum margin value may be provided with \ref setMinimumMargins. If a side is
  set to be controlled manually, the value may be specified with \ref setMargins.

  Margin sides that are under automatic control may join a \ref QCPAlignmentGroup, to align their
  edge with other layout elements, in this plot or another one.

  \see setMinimumMargins, setMargins, QCP::MarginSide
*/
void QCPLayoutElement::setAutoMargins(QCP::MarginSides sides)
{
    changeWith(mAutoMargins, sides, &QCPLayoutElement::autoMarginsChanged,
               &QCPLayoutElement::markLayoutAppearanceDirty);
}

/*!
  Sets the minimum size of this layout element. A parent layout tries to respect the \a size here
  by changing row/column sizes in the layout accordingly.

  If the parent layout size is not sufficient to satisfy all minimum size constraints of its child
  layout elements, the layout may set a size that is actually smaller than \a size. QCustomPlot
  propagates the layout's size constraints to the outside by setting its own minimum QWidget size
  accordingly, so violations of \a size should be exceptions.

  Whether this constraint applies to the inner or the outer rect can be specified with \ref
  setSizeConstraintRect (see \ref rect and \ref outerRect).
*/
void QCPLayoutElement::setMinimumSize(const QSize& size)
{
    if (mMinimumSize != size)
    {
        markLayoutAppearanceDirty();
        mMinimumSize = size;
        if (mParentLayout)
            mParentLayout->sizeConstraintsChanged();
        qcpEmit(this, mParentPlot, &QCPLayoutElement::minimumSizeChanged, minimumSize());
    }
}

/*! \overload

  Sets the minimum size of this layout element.

  Whether this constraint applies to the inner or the outer rect can be specified with \ref
  setSizeConstraintRect (see \ref rect and \ref outerRect).
*/
/*!
  Sets the maximum size of this layout element. A parent layout tries to respect the \a size here
  by changing row/column sizes in the layout accordingly.

  Whether this constraint applies to the inner or the outer rect can be specified with \ref
  setSizeConstraintRect (see \ref rect and \ref outerRect).
*/
void QCPLayoutElement::setMaximumSize(const QSize& size)
{
    if (mMaximumSize != size)
    {
        markLayoutAppearanceDirty();
        mMaximumSize = size;
        if (mParentLayout)
            mParentLayout->sizeConstraintsChanged();
        qcpEmit(this, mParentPlot, &QCPLayoutElement::maximumSizeChanged, maximumSize());
    }
}

/*! \overload

  Sets the maximum size of this layout element.

  Whether this constraint applies to the inner or the outer rect can be specified with \ref
  setSizeConstraintRect (see \ref rect and \ref outerRect).
*/
void QCPLayoutElement::markLayoutAppearanceDirty()
{
    update();
}

void QCPLayout::markLayoutAppearanceDirty()
{
    update();
    for (int i = 0; i < elementCount(); ++i)
        if (QCPLayoutElement* element = elementAtRaw(i))
            element->markLayoutAppearanceDirty();
}

/*!
  Sets to which rect of a layout element the size constraints apply. Size constraints can be set
  via \ref setMinimumSize and \ref setMaximumSize.

  The outer rect (\ref outerRect) includes the margins (e.g. in the case of a QCPAxisRect the axis
  labels), whereas the inner rect (\ref rect) does not.

  \see setMinimumSize, setMaximumSize
*/
void QCPLayoutElement::setSizeConstraintRect(SizeConstraintRect constraintRect)
{
    if (mSizeConstraintRect != constraintRect)
    {
        markLayoutAppearanceDirty();
        mSizeConstraintRect = constraintRect;
        if (mParentLayout)
            mParentLayout->sizeConstraintsChanged();
        qcpEmit(this, mParentPlot, &QCPLayoutElement::sizeConstraintRectChanged,
                sizeConstraintRect());
    }
}

QPointer<QCPAlignmentGroup> QCPLayoutElement::alignmentGroup(QCP::MarginSide side) const
{
    const int slot = alignmentSlot(side);
    QCP_CHECK_OR_RETURN(slot >= 0, "an alignment group is asked for one side", {});
    return mAlignmentGroups[slot];
}

int QCPLayoutElement::alignmentSlot(QCP::MarginSide side)
{
    switch (side)
    {
    case QCP::msLeft:
        return 0;
    case QCP::msRight:
        return 1;
    case QCP::msTop:
        return 2;
    case QCP::msBottom:
        return 3;
    default:
        return -1;
    }
}

//! True when one of this element's groups computed its margin from an edge the layout has moved.
bool QCPLayoutElement::alignedEdgeMoved() const
{
    for (const QPointer<QCPAlignmentGroup>& group : mAlignmentGroups)
        if (group && group->edgeMoved(this))
            return true;
    return false;
}

/*!
  Updates the layout element and sub-elements. This function is automatically called before every
  replot by the parent layout element. It is called multiple times, once for every \ref
  UpdatePhase. The phases are run through in the order of the enum values. For details about what
  happens at the different phases, see the documentation of \ref UpdatePhase.

  Layout elements that have child elements should call the \ref updateLayout method of their child
  elements, and pass the current \a phase unchanged.

  The default implementation executes the automatic margin mechanism in the \ref upMargins phase.
  Subclasses should make sure to call the base class implementation.
*/
void QCPLayoutElement::updateLayout(UpdatePhase phase)
{
    // The margins were computed from the outer rect of the previous pass. A resize only tightens
    // the rect in upLayout, so a pass whose rect no longer matches what its margin assumed must
    // run once more: this is what makes an aligned peer follow a resized member.
    if (phase == upLayout && alignedEdgeMoved())
        if (QCustomPlot* plot = parentPlot())
            plot->mAlignmentUnsettled = true; // its layout pass runs again (settleAlignment)
    if (phase == upMargins)
    {
        if (mAutoMargins != QCP::msNone)
        {
            // set the margins of this layout element according to automatic margin calculation,
            // either directly or via an alignment group:
            QMargins newMargins = mMargins;
            static constexpr QCP::MarginSide allMarginSides[] = {
                QCP::msLeft, QCP::msRight, QCP::msTop, QCP::msBottom
            };
            for (auto side : allMarginSides)
            {
                if (mAutoMargins.testFlag(
                        side)) // this side's margin shall be calculated automatically
                {
                    if (QCPAlignmentGroup* group = mAlignmentGroups[alignmentSlot(side)])
                        QCP::setMarginValue(newMargins, side,
                                            group->marginFor(
                                                this, side)); // this side aligns with other
                                                              // elements' edges
                    else
                        QCP::setMarginValue(newMargins, side, calculateAutoMargin(side));
                    // apply minimum margin restrictions:
                    if (QCP::getMarginValue(newMargins, side)
                        < QCP::getMarginValue(mMinimumMargins, side))
                        QCP::setMarginValue(newMargins, side,
                                            QCP::getMarginValue(mMinimumMargins, side));
                }
            }
            setMargins(newMargins);
        }
    }
}

/*!
  Returns the suggested minimum size this layout element (the \ref outerRect) may be compressed to,
  if no manual minimum size is set.

  if a minimum size (\ref setMinimumSize) was not set manually, parent layouts use the returned size
  (usually indirectly through \ref QCPLayout::getFinalMinimumOuterSize) to determine the minimum
  allowed size of this layout element.

  A manual minimum size is considered set if it is non-zero.

  The default implementation simply returns the sum of the horizontal margins for the width and the
  sum of the vertical margins for the height. Reimplementations may use their detailed knowledge
  about the layout element's content to provide size hints.
*/
QSize QCPLayoutElement::minimumOuterSizeHint() const
{
    return { mMargins.left() + mMargins.right(), mMargins.top() + mMargins.bottom() };
}

/*!
  Returns the suggested maximum size this layout element (the \ref outerRect) may be expanded to,
  if no manual maximum size is set.

  if a maximum size (\ref setMaximumSize) was not set manually, parent layouts use the returned
  size (usually indirectly through \ref QCPLayout::getFinalMaximumOuterSize) to determine the
  maximum allowed size of this layout element.

  A manual maximum size is considered set if it is smaller than Qt's \c QWIDGETSIZE_MAX.

  The default implementation simply returns \c QWIDGETSIZE_MAX for both width and height, implying
  no suggested maximum size. Reimplementations may use their detailed knowledge about the layout
  element's content to provide size hints.
*/
QSize QCPLayoutElement::maximumOuterSizeHint() const
{
    return { QWIDGETSIZE_MAX, QWIDGETSIZE_MAX };
}

/*!
  Returns a list of all child elements in this layout element. If \a recursive is true, all
  sub-child elements are included in the list, too.

  \warning There may be \c nullptr entries in the returned list. For example, QCPLayoutGrid may
  have empty cells which yield \c nullptr at the respective index.
*/
QList<QCPHandle<QCPLayoutElement>> QCPLayoutElement::elements([[maybe_unused]] bool recursive) const
{
    return { };
}

/*! \internal

  The child elements raw: the legend-row mark recurses through this one. The default converts
  elements(), so a subclass that answers elements() is still walked.
*/
QList<QCPLayoutElement*> QCPLayoutElement::elementsRaw(bool recursive) const
{
    return qcp::pointers(elements(recursive));
}

/*!
  Layout elements are sensitive to events inside their outer rect. If \a pos is within the outer
  rect, this method returns a value corresponding to 0.99 times the parent plot's selection
  tolerance. However, layout elements are not selectable by default. So if \a onlySelectable is
  true, -1.0 is returned.

  See \ref QCPLayerable::selectTest for a general explanation of this virtual method.

  QCPLayoutElement subclasses may reimplement this method to provide more specific selection test
  behaviour.
*/
double QCPLayoutElement::selectTest(const QPointF& pos, bool onlySelectable,
                                    [[maybe_unused]] QVariant* details) const
{

    if (onlySelectable)
        return -1;

    if (QRectF(mOuterRect).contains(pos))
    {
        if (mParentPlot)
            return mParentPlot->selectionTolerance().px * 0.99;
        else
        {
            qDebug() << Q_FUNC_INFO << "parent plot not defined";
            return -1;
        }
    }
    else
        return -1;
}

/*! \internal

  propagates the parent plot initialization to all child elements, by calling \ref
  QCPLayerable::initializeParentPlot on them. The parts this element owns himself get the plot
  first: its own layer change reaches them, and one without a plot cannot take a layer.
*/
void QCPLayoutElement::parentPlotInitialized(QCustomPlot* parentPlot)
{
    initializeOwnedParts(parentPlot);
    if (parentPlot && !layer())
        if (const QCPHandle<QCPLayer> current = parentPlot->currentLayer(); current)
            setLayer(current);
    for (QCPLayoutElement* el : elements(false))
    {
        if (!el->parentPlot())
            el->initializeParentPlot(parentPlot);
    }
}

/*! \internal

  Detaches \a element from the layout that holds it; the layout keeps the plot as the element's
  owner, so a caller that does not adopt it again leaves it to the plot, as before.
*/
void QCPLayoutElement::leaveLayoutOf(QCPLayoutElement* element)
{
    if (element && qobject_cast<QCPLayout*>(element->mParentLayout))
        QCP_CHECK(element->mParentLayout->release(element),
                  "the layout cannot release the element that leaves it");
}

/*! \internal

  Leaves the plot with the group that holds this element on each aligned side, then every
  layerable it owns; see \ref QCPLayerable::leaveThePlot.
*/
void QCPLayoutElement::leaveThePlot()
{
    for (const QPointer<QCPAlignmentGroup>& group : mAlignmentGroups)
        if (group)
            group->leave(this, QCP::msAll);
    QCPLayerable::leaveThePlot();
}

/*! \internal

  Returns the margin size for this \a side. It is used if automatic margins is enabled for this \a
  side (see \ref setAutoMargins). If a minimum margin was set with \ref setMinimumMargins, the
  returned value will not be smaller than the specified minimum margin.

  The default implementation just returns the respective manual margin (\ref setMargins) or the
  minimum margin, whichever is larger.
*/
int QCPLayoutElement::calculateAutoMargin(QCP::MarginSide side)
{
    return qMax(QCP::getMarginValue(mMargins, side), QCP::getMarginValue(mMinimumMargins, side));
}

/*! \internal

  This virtual method is called when this layout element was moved to a different QCPLayout, or
  when this layout element has changed its logical position (e.g. row and/or column) within the
  same QCPLayout. Subclasses may use this to react accordingly.

  Since this method is called after the completion of the move, you can access the new parent
  layout via \ref layout().

  The default implementation does nothing.
*/
void QCPLayoutElement::layoutChanged() { }

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPLayout
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPLayout
  \brief The abstract base class for layouts

  This is an abstract base class for layout elements whose main purpose is to define the position
  and size of other child layout elements. In most cases, layouts don't draw anything themselves
  (but there are exceptions to this, e.g. QCPLegend).

  QCPLayout derives from QCPLayoutElement, and thus can itself be nested in other layouts.

  QCPLayout introduces a common interface for accessing and manipulating the child elements. Those
  functions are most notably \ref elementCount, \ref elementAt, \ref takeAt, \ref take, \ref
  simplify, \ref removeAt, \ref remove and \ref clear. Individual subclasses may add more functions
  to this interface which are more specialized to the form of the layout. For example, \ref
  QCPLayoutGrid adds functions that take row and column indices to access cells of the layout grid
  more conveniently.

  Since this is an abstract base class, you can't instantiate it directly. Rather use one of its
  subclasses like QCPLayoutGrid or QCPLayoutInset.

  For a general introduction to the layout system, see the dedicated documentation page \ref
  thelayoutsystem "The Layout System".
*/

/* start documentation of pure virtual functions */

/*! \fn virtual int QCPLayout::elementCount() const = 0

  Returns the number of elements/cells in the layout.

  \see elements, elementAt
*/

/*! \fn virtual QCPHandle<QCPLayoutElement> QCPLayout::elementAt(int index) const = 0

  Returns the element in the cell with the given \a index. If \a index is invalid, returns \c
  nullptr.

  Note that even if \a index is valid, the respective cell may be empty in some layouts (e.g.
  QCPLayoutGrid), so this function may return \c nullptr in those cases. You may use this function
  to check whether a cell is empty or not.

  \see elements, elementCount, takeAt
*/

/*! \fn virtual std::unique_ptr<QCPLayoutElement> QCPLayout::takeAt(int index)

  Removes the element with the given \a index from the layout and hands it over: the element
  leaves the plot with everything it owns, and the caller owns the returned pointer.

  An invalid \a index is misuse and returns \c nullptr; so does an empty cell. Some layouts don't
  remove the respective cell right away but leave an empty cell behind, to collapse them use \ref
  simplify.

  \see elementAt, take, release
*/

/*! \fn virtual std::unique_ptr<QCPLayoutElement> QCPLayout::take(const QCPHandle<QCPLayoutElement>& element)

  Removes the \a element with the given handle from the layout and hands it over, as \ref takeAt
  does. A dead handle is misuse and returns \c nullptr; an element that sits in another layout is
  not taken and returns \c nullptr.

  \see takeAt, release
*/

/* end documentation of pure virtual functions */

/*!
  Creates an instance of QCPLayout and sets default values. Note that since QCPLayout
  is an abstract base class, it can't be instantiated directly.
*/
QCPLayout::QCPLayout() { }

/*!
  If \a phase is \ref upLayout, calls \ref layoutChildren, which subclasses may reimplement to
  reposition and resize their cells.

  Finally, the call is propagated down to all child \ref QCPLayoutElement "QCPLayoutElements".

  For details about this method and the update phases, see the documentation of \ref
  QCPLayoutElement::updateLayout.
*/
void QCPLayout::updateLayout(UpdatePhase phase)
{
    QCPLayoutElement::updateLayout(phase);

    // set child element rects according to layout:
    if (phase == upLayout)
        layoutChildren();

    // propagate update call to child elements:
    // A child's updateLayout is a virtual a user class may reimplement: it may remove, or plainly
    // delete, another cell. A removal retires (the memory stays readable); a plain delete frees at
    // once, so the walk asks the live cells every turn whether the element is still one of theirs,
    // before it reads it. The snapshot is index-aligned with the live cells, and a cell that
    // empties stays in place, so the same index answers in one step; a move shifts the cells, and
    // indexOf answers then. Both compare pointers only, so a freed one is never dereferenced.
    const QList<QCPLayoutElement*> elements = elementsRaw(false);
    for (int i = 0; i < elements.size(); ++i)
    {
        QCPLayoutElement* const el = elements.at(i);
        // Both tests compare pointers only: a plainly deleted cell frees at once, so the walk may
        // not read one before the live cells have said they still hold it.
        if (!el || (elementAtRaw(i) != el && indexOf(el) < 0))
            continue;
        if (qcp::detail::goingAway(el))
            continue;
        el->updateLayout(phase);
    }
}

/* inherits documentation from base class */
QList<QCPHandle<QCPLayoutElement>> QCPLayout::elements(bool recursive) const
{
    QList<QCPHandle<QCPLayoutElement>> result;
    for (QCPLayoutElement* element : elementsRaw(recursive))
        result.append(QCPHandle<QCPLayoutElement>(element));
    return result;
}

/*! \internal

  The child elements raw: the layout's own passes walk this one.
*/
QList<QCPLayoutElement*> QCPLayout::elementsRaw(bool recursive) const
{
    const int c = elementCount();
    QList<QCPLayoutElement*> result;
    result.reserve(c);
    for (int i = 0; i < c; ++i)
        result.append(elementAtRaw(i));
    if (recursive)
    {
        for (int i = 0; i < c; ++i)
        {
            if (QCPLayoutElement* element = result.at(i))
                result << element->elementsRaw(recursive);
        }
    }
    return result;
}

/*! \internal

  elementAt() raw: a layout's own passes list the cells without a handle per cell.
*/
QCPLayoutElement* QCPLayout::elementAtRaw(int index) const
{
    return elementAt(index).get();
}

/*!
  Simplifies the layout by collapsing empty cells. The exact behavior depends on subclasses, the
  default implementation does nothing.

  Not all layouts need simplification. For example, QCPLayoutInset doesn't use explicit
  simplification while QCPLayoutGrid does.
*/
void QCPLayout::simplify() { }

/*!
  Removes and deletes the element at the provided \a index. Returns true on success. If \a index is
  invalid or points to an empty cell, returns false.

  The element leaves the layout at once and is freed later, like every other removal: a slot it
  runs finds it gone from the layout, its handle reads GoingAway, and \ref QObject::destroyed fires
  when the event loop frees it. Note that some layouts don't remove the respective cell right away
  but leave an empty cell after successful removal of the layout element. To collapse empty cells,
  use \ref simplify.

  \see remove, takeAt
*/
void QCPLayout::removeAt(int index)
{
    QCP_CHECK_OR_RETURN(index >= 0 && index < elementCount(),
                        "the index is not a cell of this layout");
    // The scope is the plot's, as in clear() and takeAt(): the release, the leave path and the free
    // are one operation, and a slot any of them runs is delivered when it is over: the queue is the
    // thread's one, whether or not this layout has a plot.
    const QCPEmissionScope scope;
    QCPLayoutElement* const element = elementAtRaw(index);
    if (!element || !release(element))
        return;
    retireElement(element);
}

/*!
  Removes and deletes the provided \a element. An element that is not in this layout is reported as
  misuse and nothing changes.

  This function goes through \ref removeAt and \ref retireElement: the element leaves the layout at
  once and is freed when the event loop gets to it, as every removal of the plot is. Note that some
  layouts don't remove the respective cell right away but leave an empty cell after successful
  removal of the layout element. To collapse empty cells, use \ref simplify.

  \see removeAt, take
*/
void QCPLayout::remove(const QCPHandle<QCPLayoutElement>& elementHandle)
{
    const qcp::MisuseSite site(std::source_location::current());
    QCPLayoutElement* const target
        = elementHandle.read("no element given", "the element handle is dead").live();
    if (!target)
        return;
    // One path, like clear(): removeAt frees the element only when it is not already on its way
    // out (see QCPTeardown).
    const int index = indexOf(target);
    QCP_CHECK_OR_RETURN(index >= 0, "the element is not in this layout");
    removeAt(index);
}

/*!
  Removes and deletes all layout elements in this layout. Finally calls \ref simplify to make sure
  all empty cells are collapsed.

  Every element leaves the layout at once and is freed later, as \ref removeAt does.

  \see remove, removeAt
*/
void QCPLayout::clear()
{
    // The plot may already be gone (a slot a constructor above ran deleted it): a stale pointer is
    // dropped before anything asks it for a queue.
    const bool hadPlot = mParentPlot != nullptr;
    forgetGonePlot();
    const QPointer<QCustomPlot> plot(mParentPlot);
    const QPointer<QCPLayout> alive(this);
    const QCPEmissionScope scope;
    // Newest first, as the per-index loop this replaces: a slot sees the elements in the order it
    // used to, and a layout made first outlives the ones made after it.
    QList<QPointer<QCPLayoutElement>> elements;
    for (int i = elementCount() - 1; i >= 0; --i)
        if (QCPLayoutElement* const element = elementAtRaw(i))
            elements.append(element);
    // Every element leaves the layout before the first is handed over: a slot the hand-over runs
    // finds no cell it can still take.
    for (const QPointer<QCPLayoutElement>& element : std::as_const(elements))
        if (alive && element)
            QCP_CHECK(release(element), "the layout cannot remove an element it holds");
    // Then every released element is retired. The scope holds the slots of the leave paths back, so
    // nothing of this layout runs between the two passes. A destroyed() of an element retired
    // synchronously during teardown is not a qcpEmit, so the scope cannot hold it: that slot may
    // delete the plot or this layout, which is why both are asked before the last step.
    for (const QPointer<QCPLayoutElement>& element : std::as_const(elements))
        if (alive && element && !qcp::detail::goingAway(element.data()))
            retireElement(element.data());
    if (alive && (!hadPlot || plot))
        simplify();
}

/*!
  Subclasses call this method to report changed (minimum/maximum) size constraints.

  If the parent of this layout is again a QCPLayout, forwards the call to the parent's \ref
  sizeConstraintsChanged. If the parent is a QWidget (i.e. is the \ref QCustomPlot::plotLayout of
  QCustomPlot), calls QWidget::updateGeometry, so if the QCustomPlot widget is inside a Qt QLayout,
  it may update itself and resize cells accordingly.
*/
void QCPLayout::sizeConstraintsChanged() const
{
    if (QWidget* w = qobject_cast<QWidget*>(parent()))
        w->updateGeometry();
    else if (QCPLayout* l = qobject_cast<QCPLayout*>(parent()))
        l->sizeConstraintsChanged();
}

/*! \internal

  Subclasses reimplement this method to update the position and sizes of the child elements/cells
  via calling their \ref QCPLayoutElement::setOuterRect. The default implementation does nothing.

  The geometry used as a reference is the inner \ref rect of this layout. Child elements should stay
  within that rect.

  \ref getSectionSizes may help with the reimplementation of this function.

  \see updateLayout
*/
void QCPLayout::layoutChildren() { }

void QCPLayout::tellOfNewCells(const QList<QPointer<QCPLayoutElement>>& elements)
{
    for (const QPointer<QCPLayoutElement>& element : elements) // a hook may take another one out
        if (element && element->mParentLayout == this)
            element->layoutChanged();
}

/*! \internal

  Associates \a el with this layout. This is done by setting the \ref QCPLayoutElement::layout, the
  \ref QCPLayerable::parentLayerable and the QObject parent to this layout.

  Further, if \a el didn't previously have a parent plot, calls \ref
  QCPLayerable::initializeParentPlot on \a el to set the paret plot.

  This method is used by subclass specific methods that add elements to the layout. Note that this
  method only changes properties in \a el. The removal from the old layout and the insertion into
  the new layout must be done additionally.
*/
void QCPLayout::adoptElement(QCPLayoutElement* el)
{
    if (el)
    {
        el->mParentLayout = this;
        el->setParentLayerable(this);
        el->setParent(this);
        // A layout with no plot adopts now and initialises when it joins one (see
        // QCPLayerable::initializeParentPlot). It only ever holds elements with no plot: the doors
        // refuse a plotted one (see insertionRefusal).
        if (mParentPlot && !el->parentPlot())
            el->initializeParentPlot(mParentPlot);
        if (mParentPlot && !el->layer())
            if (const QCPHandle<QCPLayer> current = mParentPlot->currentLayer(); current)
                el->setLayer(current);
        el->layoutChanged();
        if (mParentPlot)
            mParentPlot->layoutAdopted(el);
    }
    else
        qDebug() << Q_FUNC_INFO << "Null element passed";
}

//! Why \a el may not join this layout, or an empty text when it may: the one refusal every insertion
//! path shares. A layout with a plot refuses another plot's element: an area lives in the plot that
//! owns its axes and its systems, and moving one means building a new one there. A layout with no
//! plot refuses any element that still names one: it could not give that plot back to the element on
//! its own, so the layout joins the plot first and is filled after.
QCPLayout::RefusalText QCPLayout::insertionRefusal(const QCPLayoutElement* el) const
{
    if (!el || !el->parentPlot())
        return { nullptr, nullptr };
    if (!mParentPlot)
        return { "a layout with no plot cannot take a plotted element: add the layout to the plot "
                 "first, then fill it",
                 "a layout with no plot cannot take a plotted element: add the layout to the plot "
                 "first, then fill it — the element handed in was deleted" };
    if (el->parentPlot() != mParentPlot)
        return { "an element of another plot cannot join this layout: build a new one here",
                 "an element of another plot cannot join this layout: build a new one here — the "
                 "element handed in was deleted" };
    return { nullptr, nullptr };
}

//! Why \a el may not join this layout, written for a \c unique_ptr door: nullptr when it may,
//! otherwise the text that ends by saying the element handed in was deleted. One wording wherever
//! such a door refuses an element.
const char* QCPLayout::handedInRefusal(const QCPLayoutElement* el) const
{
    if (holdsThisLayout(el))
        return "an element that holds this layout cannot join it: it would become its own ancestor"
               " — the element handed in was deleted";
    const RefusalText refusal = insertionRefusal(el);
    if (refusal.deleted)
        return refusal.deleted;
    if (!admitsElement(el))
        return "this layout does not take that element — the element handed in was deleted";
    return nullptr;
}

//! Whether \a el is this plot's to move: it sits in a layout of this plot, or it is the plot's
//! legend, which no layout holds but the plot does.
bool QCPLayout::isThisPlotsElement(const QCPLayoutElement* el) const
{
    if (!el || !mParentPlot)
        return false;
    // The plot's legend is the one element no layout has to hold yet: a fresh legend joins a layout
    // before it belongs to any plot, and one that left the plot is no longer this legend, because
    // taking it out clears the member.
    if (mParentPlot->legend.object() == el
        && (!el->parentPlot() || el->parentPlot() == mParentPlot))
        return true;
    const QCPHandle<QCPLayout> layout = el->layout();
    return layout && layout->parentPlot() == mParentPlot;
}

//! Whether this layout can hold \a el at all: any element, unless a subclass says otherwise (a
//! legend takes its own rows and nothing else).
bool QCPLayout::admitsElement([[maybe_unused]] const QCPLayoutElement* el) const
{
    return true;
}

//! Whether \a el is this layout or holds it: a move of one of those in would make the element its
//! own ancestor, and the walks over it would not end.
bool QCPLayout::holdsThisLayout(const QCPLayoutElement* el) const
{
    if (el == this)
        return true;
    for (const QCPHandle<QCPLayoutElement>& held : el->elements(true))
        if (held.get() == this)
            return true;
    return false;
}

//! The element a move form was handed, or nullptr after one misuse report.
QCPLayoutElement* QCPLayout::movedElement(const QCPHandle<QCPLayoutElement>& element) const
{
    QCPLayoutElement* const moved
        = element.read("no element given", "the element handle is dead").live();
    if (!moved)
        return nullptr;
    // A dying layout neither takes nor is taken: the answer is quiet, and comes before the two
    // checks below, which read the dying layout's own state (its plot is already gone).
    if (refusesWhileDying())
        return nullptr;
    if (const RefusalText refusal = insertionRefusal(moved); refusal.kept)
    {
        qcp::reportMisuse(Q_FUNC_INFO, refusal.kept);
        return nullptr;
    }
    if (!isThisPlotsElement(moved))
    {
        qcp::reportMisuse(Q_FUNC_INFO,
                          "the element is not this plot's; hand it over with a unique_ptr");
        return nullptr;
    }
    if (holdsThisLayout(moved))
    {
        qcp::reportMisuse(Q_FUNC_INFO, "an element cannot be moved into itself");
        return nullptr;
    }
    if (!admitsElement(moved))
    {
        qcp::reportMisuse(Q_FUNC_INFO, "this layout does not take that element");
        return nullptr;
    }
    return moved;
}

/*! \internal

  Takes the \a element out of this layout and leaves it in its plot: its layer, its content and its
  plot link stay as they are, so it can join another cell of the same plot. Its \ref
  QCPLayoutElement::layout and \ref QCPLayerable::parentLayerable are cleared and the plot becomes
  its QObject parent, so it is never orphaned. Returns false when \a element does not sit in this
  layout.

  \see takeAt
*/
bool QCPLayout::release(QCPLayoutElement* element)
{
    const int index = indexOf(element);
    if (index < 0)
        return false;
    QCPLayoutElement* released = detachAt(index);
    released->mParentLayout = nullptr;
    // The plot keeps what no layout holds: an element between two cells is never an orphan. A
    // dying element is the exception: the plot's own teardown would free it a second time. So is a
    // layout whose plot a slot just deleted, this detach running in a destructor (see
    // QCPLayerable::forgetGonePlot).
    forgetGonePlot();
    const bool noPlot = qcp::detail::goingAway(element) || !mParentPlot;
    released->setParent(noPlot ? nullptr : mParentPlot);
    elementLeft(released);
    return true;
}

/*!
  Removes the element at \a index from the layout and hands it over: it leaves the layout and the
  plot (its layer, its groups, its mouse grab), and the caller owns the returned pointer. An
  invalid \a index is misuse and returns \c nullptr, as does an empty cell.

  A take asked for inside a draw, hit test or layout pass is not reported, unlike remove(): the
  caller keeps the element, and the passes walk snapshots anyway.

  \see removeAt, take, release
*/
std::unique_ptr<QCPLayoutElement> QCPLayout::takeAt(int index)
{
    QCP_CHECK_OR_RETURN(index >= 0 && index < elementCount(),
                        "the index is not a cell of this layout", nullptr);
    // The plot's scope covers the release as well as the hand-over: a legend's elementLeft() reaches
    // selectionChanged, and a slot there may delete the plot or the element a release just gave back
    // to the plot. Held until this returns, it finds the element already handed over.
    const QCPEmissionScope scope;
    QCPLayoutElement* const element = elementAtRaw(index);
    if (!element || !release(element))
        return nullptr;
    // A dying element has left this layout, and that is all it needs: handing it out would have the
    // caller free it again (see QCPTeardown).
    if (qcp::detail::goingAway(element))
        return nullptr;
    announceRemoval(element);
    return handOver(element);
}

/*! \internal

  One place, so that every element removal is announced once: the signal names this layout as its
  sender. A container removed in the same operation frees its cells in its own teardown, and the
  guard below keeps those quiet - the children of a removed container are not announced.
*/
void QCPLayout::announceRemoval(QCPLayoutElement* element)
{
    if (isBeingDestroyed())
        return;
    qcpEmit(this, mParentPlot, &QCPLayout::elementRemoved, element);
}

/* inherits documentation from base class */
std::unique_ptr<QCPLayoutElement> QCPLayout::handOver(QCPLayoutElement* element)
{
    // Unparented before the leave path runs, which queues slots: a slot that deletes the plot must
    // not free the element as its child, half way through the leave. Every caller holds a scope -
    // takeAt(), and retireElement() through takeAndRetire() - and the leave path's own setters
    // deliver nothing before it closes.
    element->setParent(nullptr);
    element->leaveThePlot();
    element->setParentLayerable(nullptr);
    return std::unique_ptr<QCPLayoutElement>(element);
}

/*! \internal

  Marks \a element retired and hands it over: it is out of this layout and out of the plot when this
  returns, and it is freed later, or now when this layout is itself tearing down (see
  qcp::detail::takeAndRetire). Every removal of an element goes through it.
*/
void QCPLayout::retireElement(QCPLayoutElement* element)
{
    // A killed element is not retreated, and one a destroyed() slot adopted into another layout is
    // no longer this layout's to give away: taking it would leave that layout listing a freed cell.
    if (!element || qcp::detail::goingAway(element) || element->layout().object())
        return;
    // Marked before the hand-over runs its leave path: a slot there must find it gone, not unlisted
    // but live. Both answers for the helper are read before it, whose slots may delete the plot and
    // this layout with it.
    qcp::detail::markRetired(*element);
    announceRemoval(element);
    qcp::detail::takeAndRetire(element, [element] { return handOver(element); }, mParentPlot,
                               isBeingDestroyed());
}

/*! \internal

  Takes \a element out of the layout that holds it, on its way into this one: the one door every
  insertion path uses. The scope of the insertion is still open around it, so nothing the previous
  layout's leave path emits is delivered before the caller has put \a element in its cell.

  It forwards to the layout's own leave and stays as the one name every insertion calls: the lint's
  insertion-funnel rule uses it as that marker.
*/
void QCPLayout::leavePreviousLayout(QCPLayoutElement* element)
{
    leaveLayoutOf(element);
}

/* inherits documentation from base class

  Like takeAt(), not reported when asked for inside a draw, hit test or layout pass.
*/
std::unique_ptr<QCPLayoutElement> QCPLayout::take(const QCPHandle<QCPLayoutElement>& element)
{
    QCPLayoutElement* const target
        = element.read("no element given", "the element handle is dead").live();
    if (!target)
        return nullptr;
    const int index = indexOf(target);
    if (index < 0)
    {
        qDebug() << Q_FUNC_INFO << "Element not in this layout, couldn't take";
        return nullptr;
    }
    // One answer for a dying element, in takeAt: it leaves, and nothing is handed over (see
    // QCPTeardown).
    return takeAt(index);
}

/*! \internal

  The cell \a element sits in, or -1 when it is not in this layout.
*/
int QCPLayout::indexOf(const QCPLayoutElement* element) const
{
    if (!element)
        return -1;
    for (int i = 0; i < elementCount(); ++i)
        if (elementAtRaw(i) == element)
            return i;
    return -1;
}

namespace
{
// The sizes the section layout works from: the limits and the stretch of each section.
struct SectionProblem
{
    QVector<int> maxSizes;
    QVector<int> minSizes;
    QVector<double> stretchFactors;
    int totalSize;
};

// The layout as it is being worked out: the sizes so far, the sections still growing with the free
// space, and the sections locked at their minimum.
struct SectionFill
{
    QVector<double> sizes;
    QList<int> unfinished;
    QList<int> minimumLocked;
    double freeSize;
};

struct NextMaximum
{
    int id;
    double at; // the stretch at which section id hits its maximum
};

NextMaximum nextMaximum(const SectionProblem& problem, const SectionFill& fill)
{
    NextMaximum next { -1, 1e12 };
    for (int secId : fill.unfinished)
    {
        const double hitsMaxAt = (problem.maxSizes.at(secId) - fill.sizes.at(secId))
            / problem.stretchFactors.at(secId);
        if (hitsMaxAt < next.at)
            next = { secId, hitsMaxAt };
    }
    return next;
}

double unfinishedStretchSum(const SectionProblem& problem, const SectionFill& fill)
{
    double sum = 0;
    for (int secId : fill.unfinished)
        sum += problem.stretchFactors.at(secId);
    return sum;
}

// Grows every unfinished section until the section with the next maximum hits it, then retires
// that section.
void growToMaximum(const SectionProblem& problem, SectionFill& fill, const NextMaximum& next)
{
    for (int secId : fill.unfinished)
    {
        const double growth = next.at * problem.stretchFactors.at(secId);
        fill.sizes[secId] += growth;
        fill.freeSize -= growth;
    }
    fill.unfinished.removeOne(next.id);
}

// No maximum is reached within the free space: the free space is shared by the unfinished sections.
void shareFreeSpace(const SectionProblem& problem, SectionFill& fill, double stretchSum)
{
    const double perStretch = fill.freeSize / stretchSum;
    for (int secId : fill.unfinished)
        fill.sizes[secId] += perStretch * problem.stretchFactors.at(secId);
    fill.unfinished.clear();
}

void growOnce(const SectionProblem& problem, SectionFill& fill)
{
    const NextMaximum next = nextMaximum(problem, fill);
    const double stretchSum = unfinishedStretchSum(problem, fill);
    if (next.at < fill.freeSize / stretchSum)
        growToMaximum(problem, fill, next);
    else
        shareFreeSpace(problem, fill, stretchSum);
}

// Returns how many passes it took.
int growUntilAllFinished(const SectionProblem& problem, SectionFill& fill)
{
    const int passLimit = problem.stretchFactors.size() * 2; // failsafe, see solveSections
    int passes = 0;
    while (!fill.unfinished.isEmpty() && passes < passLimit)
    {
        ++passes;
        growOnce(problem, fill);
    }
    return passes;
}

// Locks every section that fell below its minimum at that minimum. Returns whether one did.
bool lockMinimumViolations(const SectionProblem& problem, SectionFill& fill)
{
    bool foundViolation = false;
    for (int i = 0; i < fill.sizes.size(); ++i)
    {
        if (fill.minimumLocked.contains(i))
            continue;
        if (fill.sizes.at(i) < problem.minSizes.at(i))
        {
            fill.sizes[i] = problem.minSizes.at(i);
            foundViolation = true;
            fill.minimumLocked.append(i);
        }
    }
    return foundViolation;
}

// Puts the free space back in the pool of the sections that are not locked at their minimum.
void restartWithoutLockedSections(const SectionProblem& problem, SectionFill& fill)
{
    fill.freeSize = problem.totalSize;
    for (int i = 0; i < problem.stretchFactors.size(); ++i)
    {
        if (fill.minimumLocked.contains(i))
            fill.freeSize -= fill.sizes.at(i);
        else
            fill.unfinished.append(i);
    }
    for (int secId : fill.unfinished)
        fill.sizes[secId] = 0;
}

// simplify: the 2n outer and 2n inner passes are a failsafe, so the work is O(n^3) in the worst case
// (n sections, each pass scans them all). Upgrade path: sort the sections once by the stretch at
// which each hits its maximum, then fill them in a single pass, O(n log n).
void solveSections(const SectionProblem& problem, SectionFill& fill)
{
    const int sectionCount = problem.stretchFactors.size();
    int outerIterations = 0;
    while (!fill.unfinished.isEmpty() && outerIterations < sectionCount * 2)
    {
        ++outerIterations;
        const int innerIterations = growUntilAllFinished(problem, fill);
        if (innerIterations == sectionCount * 2)
            qDebug()
                << Q_FUNC_INFO
                << "Exceeded maximum expected inner iteration count, layouting aborted. Input was:"
                << problem.maxSizes << problem.minSizes << problem.stretchFactors
                << problem.totalSize;
        if (lockMinimumViolations(problem, fill))
            restartWithoutLockedSections(problem, fill);
    }
    if (outerIterations == sectionCount * 2)
        qDebug() << Q_FUNC_INFO
                 << "Exceeded maximum expected outer iteration count, layouting aborted. Input was:"
                 << problem.maxSizes << problem.minSizes << problem.stretchFactors
                 << problem.totalSize;
}

SectionFill freshFill(const SectionProblem& problem)
{
    SectionFill fill { QVector<double>(problem.stretchFactors.size()), {}, {},
                       double(problem.totalSize) };
    for (int i = 0; i < problem.stretchFactors.size(); ++i)
        fill.unfinished.append(i);
    return fill;
}

// If the total size is smaller than the minimum sizes add up to, the minimum sizes are dropped and
// the sections are squeezed in proportion to them.
void squeezeBelowMinimumSum(QVector<int>& minSizes, QVector<double>& stretchFactors, int totalSize)
{
    const int minSizeSum = std::accumulate(minSizes.cbegin(), minSizes.cend(), 0);
    if (totalSize >= minSizeSum)
        return;
    for (int i = 0; i < minSizes.size(); ++i)
    {
        stretchFactors[i] = minSizes.at(i);
        minSizes[i] = 0;
    }
}

} // namespace

/*! \internal

  This is a helper function for the implementation of \ref layoutChildren in subclasses.

  It calculates the sizes of one-dimensional sections with provided constraints on maximum section
  sizes, minimum section sizes, relative stretch factors and the final total size of all sections.

  The QVector entries refer to the sections. Thus all QVectors must have the same size.

  \a maxSizes gives the maximum allowed size of each section. If there shall be no maximum size
  imposed, set all vector values to Qt's QWIDGETSIZE_MAX.

  \a minSizes gives the minimum allowed size of each section. If there shall be no minimum size
  imposed, set all vector values to zero. If the \a minSizes entries add up to a value greater than
  \a totalSize, sections will be scaled smaller than the proposed minimum sizes. (In other words,
  not exceeding the allowed total size is taken to be more important than not going below minimum
  section sizes.)

  \a stretchFactors give the relative proportions of the sections to each other. If all sections
  shall be scaled equally, set all values equal. If the first section shall be double the size of
  each individual other section, set the first number of \a stretchFactors to double the value of
  the other individual values (e.g. {2, 1, 1, 1}).

  \a totalSize is the value that the final section sizes will add up to. Due to rounding, the
  actual sum may differ slightly. If you want the section sizes to sum up to exactly that value,
  you could distribute the remaining difference on the sections.

  The return value is a QVector containing the section sizes.
*/
QVector<int> QCPLayout::getSectionSizes(QVector<int> maxSizes, QVector<int> minSizes,
                                        QVector<double> stretchFactors, int totalSize) const
{
    if (maxSizes.size() != minSizes.size() || minSizes.size() != stretchFactors.size())
    {
        qDebug() << Q_FUNC_INFO << "Passed vector sizes aren't equal:" << maxSizes << minSizes
                 << stretchFactors;
        return QVector<int>();
    }
    if (stretchFactors.isEmpty())
        return QVector<int>();
    squeezeBelowMinimumSum(minSizes, stretchFactors, totalSize);
    const SectionProblem problem { maxSizes, minSizes, stretchFactors, totalSize };
    SectionFill fill = freshFill(problem);
    solveSections(problem, fill);
    QVector<int> result(problem.stretchFactors.size());
    for (int i = 0; i < result.size(); ++i)
        result[i] = qRound(fill.sizes.at(i));
    return result;
}

/*! \internal

  This is a helper function for the implementation of subclasses.

  It returns the minimum size that should finally be used for the outer rect of the passed layout
  element \a el.

  It takes into account whether a manual minimum size is set (\ref
  QCPLayoutElement::setMinimumSize), which size constraint is set (\ref
  QCPLayoutElement::setSizeConstraintRect), as well as the minimum size hint, if no manual minimum
  size was set (\ref QCPLayoutElement::minimumOuterSizeHint).
*/
QSize QCPLayout::getFinalMinimumOuterSize(const QCPLayoutElement* el)
{
    QSize minOuterHint = el->minimumOuterSizeHint();
    QSize minOuter = el->minimumSize(); // depending on sizeConstraitRect this might be with respect
                                        // to inner rect, so possibly add margins in next four lines
                                        // (preserving unset minimum of 0)
    if (minOuter.width() > 0 && el->sizeConstraintRect() == QCPLayoutElement::scrInnerRect)
        minOuter.rwidth() += el->margins().left() + el->margins().right();
    if (minOuter.height() > 0 && el->sizeConstraintRect() == QCPLayoutElement::scrInnerRect)
        minOuter.rheight() += el->margins().top() + el->margins().bottom();

    return { minOuter.width() > 0 ? minOuter.width() : minOuterHint.width(),
             minOuter.height() > 0 ? minOuter.height() : minOuterHint.height() };
}

/*! \internal

  This is a helper function for the implementation of subclasses.

  It returns the maximum size that should finally be used for the outer rect of the passed layout
  element \a el.

  It takes into account whether a manual maximum size is set (\ref
  QCPLayoutElement::setMaximumSize), which size constraint is set (\ref
  QCPLayoutElement::setSizeConstraintRect), as well as the maximum size hint, if no manual maximum
  size was set (\ref QCPLayoutElement::maximumOuterSizeHint).
*/
QSize QCPLayout::getFinalMaximumOuterSize(const QCPLayoutElement* el)
{
    QSize maxOuterHint = el->maximumOuterSizeHint();
    QSize maxOuter = el->maximumSize(); // depending on sizeConstraitRect this might be with respect
                                        // to inner rect, so possibly add margins in next four lines
                                        // (preserving unset maximum of QWIDGETSIZE_MAX)
    if (maxOuter.width() < QWIDGETSIZE_MAX
        && el->sizeConstraintRect() == QCPLayoutElement::scrInnerRect)
        maxOuter.rwidth() += el->margins().left() + el->margins().right();
    if (maxOuter.height() < QWIDGETSIZE_MAX
        && el->sizeConstraintRect() == QCPLayoutElement::scrInnerRect)
        maxOuter.rheight() += el->margins().top() + el->margins().bottom();

    return { maxOuter.width() < QWIDGETSIZE_MAX ? maxOuter.width() : maxOuterHint.width(),
             maxOuter.height() < QWIDGETSIZE_MAX ? maxOuter.height() : maxOuterHint.height() };
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPLayoutGrid
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPLayoutGrid
  \brief A layout that arranges child elements in a grid

  Elements are laid out in a grid with configurable stretch factors (\ref setColumnStretchFactor,
  \ref setRowStretchFactor) and spacing (\ref setColumnSpacing, \ref setRowSpacing).

  Elements can be added to cells via \ref addElement. The grid is expanded if the specified row or
  column doesn't exist yet. Whether a cell contains a valid layout element can be checked with \ref
  hasElement, that element can be retrieved with \ref element. If rows and columns that only have
  empty cells shall be removed, call \ref simplify. Removal of elements is either done by just
  adding the element to a different layout or by using the QCPLayout interface \ref take or \ref
  remove.

  If you use \ref addElement(QCPLayoutElement*) without explicit parameters for \a row and \a
  column, the grid layout will choose the position according to the current \ref setFillOrder and
  the wrapping (\ref setWrap).

  Row and column insertion can be performed with \ref insertRow and \ref insertColumn.
*/

/*! \fn void QCPLayoutGrid::columnStretchFactorsChanged(const QList<double>& columnStretchFactors)

  This signal is emitted when \ref columnStretchFactors changes, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCPLayoutGrid::rowStretchFactorsChanged(const QList<double>& rowStretchFactors)

  This signal is emitted when \ref rowStretchFactors changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLayoutGrid::columnSpacingChanged(QCP::PixelLength columnSpacing)

  This signal is emitted when \ref columnSpacing changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLayoutGrid::rowSpacingChanged(QCP::PixelLength rowSpacing)

  This signal is emitted when \ref rowSpacing changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLayoutGrid::fillOrderChanged(QCPLayoutGrid::FillOrder fillOrder)

  This signal is emitted when \ref fillOrder changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLayoutGrid::wrapChanged(int wrap)

  This signal is emitted when \ref wrap changes, after the plot delivers its deferred
  signals.
*/

/* start documentation of inline functions */

/*! \fn int QCPLayoutGrid::rowCount() const

  Returns the number of rows in the layout.

  \see columnCount
*/

/*! \fn int QCPLayoutGrid::columnCount() const

  Returns the number of columns in the layout.

  \see rowCount
*/

/* end documentation of inline functions */

/*!
  Creates an instance of QCPLayoutGrid and sets default values.
*/
QCPLayoutGrid::QCPLayoutGrid()
        : mColumnSpacing(5), mRowSpacing(5), mWrap(0), mFillOrder(foColumnsFirst)
{
}

QCPLayoutGrid::~QCPLayoutGrid()
{
    beginTeardown(this);
    // clear all child layout elements. This is important because only the specific layouts know how
    // to handle removing elements (clear calls virtual removeAt method to do that).
    clear();
}

/*!
  Returns the element in the cell in \a row and \a column.

  Returns \c nullptr if either the row/column is invalid or if the cell is empty. In those cases, a
  qDebug message is printed. To check whether a cell exists and isn't empty, use \ref hasElement.

  \see addElement, hasElement
*/
QCPHandle<QCPLayoutElement> QCPLayoutGrid::element(int row, int column) const
{
    if (row >= 0 && row < mElements.size())
    {
        if (column >= 0 && column < mElements.first().size())
        {
            if (QCPLayoutElement* result = mElements.at(row).at(column))
                return QCPHandle<QCPLayoutElement>(result);
            else
                qDebug() << Q_FUNC_INFO << "Requested cell is empty. Row:" << row
                         << "Column:" << column;
        }
        else
            qDebug() << Q_FUNC_INFO << "Invalid column. Row:" << row << "Column:" << column;
    }
    else
        qDebug() << Q_FUNC_INFO << "Invalid row. Row:" << row << "Column:" << column;
    return { };
}

/*!
  Returns where \a element sits in this grid and how far it covers.
*/
QCPGridCell QCPLayoutGrid::span(const QCPHandle<QCPLayoutElement>& element) const
{
    const qcp::MisuseSite site(std::source_location::current());
    QCPLayoutElement* const el = element.read("no element given", "the element handle is dead").live();
    if (!el)
        return {};
    const auto it = mSpans.constFind(el);
    QCP_CHECK_OR_RETURN(it != mSpans.constEnd(), "the element is not in this layout", QCPGridCell {});
    return it.value();
}

QCPGridCell QCPLayoutGrid::cellOf(QCPLayoutElement* element) const
{
    const auto it = mSpans.constFind(element);
    Q_ASSERT(it != mSpans.constEnd());
    return it.value();
}

/*!
  Returns the height given to \a row by \ref setRowHeight, or nullopt when the row follows its
  elements and stretch factor.
*/
std::optional<QCP::PixelLength> QCPLayoutGrid::rowHeight(int row) const
{
    if (row >= 0 && row < mRowHeights.size())
        return mRowHeights.at(row);
    return std::nullopt;
}

/*!
  Returns the width given to \a column by \ref setColumnWidth, or nullopt when the column follows
  its elements and stretch factor.
*/
std::optional<QCP::PixelLength> QCPLayoutGrid::columnWidth(int column) const
{
    if (column >= 0 && column < mColumnWidths.size())
        return mColumnWidths.at(column);
    return std::nullopt;
}

/*!
  Gives \a row the height \a height in pixels, which wins over the minimum size of its elements
  and takes part in this layout's minimum and maximum sizes. Passing nullopt gives the row back to
  its elements and stretch factor.
*/
void QCPLayoutGrid::setRowHeight(int row, std::optional<QCP::PixelLength> height)
{
    if (row < 0 || row >= mRowHeights.size())
    {
        qDebug() << Q_FUNC_INFO << "Invalid row:" << row;
        return;
    }
    if (mRowHeights.at(row) == height)
        return;
    markLayoutAppearanceDirty();
    mRowHeights[row] = height;
    if (mParentLayout)
        mParentLayout->sizeConstraintsChanged();
}

/*!
  Gives \a column the width \a width in pixels, which wins over the minimum size of its elements
  and takes part in this layout's minimum and maximum sizes. Passing nullopt gives the column back
  to its elements and stretch factor.
*/
void QCPLayoutGrid::setColumnWidth(int column, std::optional<QCP::PixelLength> width)
{
    if (column < 0 || column >= mColumnWidths.size())
    {
        qDebug() << Q_FUNC_INFO << "Invalid column:" << column;
        return;
    }
    if (mColumnWidths.at(column) == width)
        return;
    markLayoutAppearanceDirty();
    mColumnWidths[column] = width;
    if (mParentLayout)
        mParentLayout->sizeConstraintsChanged();
}

/*! \overload

  Adds the \a element to cell with \a row and \a column. If \a row or \a column don't exist yet, the
  layout is expanded accordingly.

  A layout that has no plot refuses an element that still belongs to one: attach the layout to the
  plot first, then fill it. A refused \c unique_ptr is deleted, and so is the element it holds. The
  handle form, below, is how an element that already sits in a layout is moved; it leaves a refused
  element where it is.

  Returns the added element as a handle, empty when the element was refused.

  Use the overload of this method without explicit row/column index to place the element according
  to the configured fill order and wrapping settings.

  \see element, hasElement, take, remove
*/
QCPHandle<QCPLayoutElement> QCPLayoutGrid::addElement(QCPGridCell cell,
                                                      std::unique_ptr<QCPLayoutElement> element)
{
    const qcp::MisuseSite site(std::source_location::current());
    QCP_CHECK_OR_RETURN(element, "the pointer is empty", {});
    // Before the checks that read this layout's own state: a dying layout answers quietly, and so
    // does the layout of a plot that is being destroyed.
    if (refusesWhileDying() || qcp::detail::goingAway(mParentPlot))
        return {};
    // A refusal deletes the element the caller handed in: the library's free, not the caller's. The
    // parameter dies after the body's locals, so a refused one is reset here, under the bracket.
    const auto refuse = [&element](QCPHandle<QCPLayoutElement> answer)
    {
        const qcp::detail::LibraryFree libraryFree;
        element.reset();
        return answer;
    };
    if (!validGridCell(cell))
        QCP_CHECK_OR_RETURN(false, "the cell needs a non-negative row and column and spans of at "
                                   "least one",
                            refuse({}));
    QCPLayoutElement* const added = element.get();
    if (const char* refusal = handedInRefusal(added))
        QCP_CHECK_OR_RETURN(false, refusal, refuse({}));
    if (overlapsOther(cell, nullptr))
        QCP_CHECK_OR_RETURN(false, "that cell of the layout is taken — the element handed in was "
                                   "deleted",
                            refuse({}));
    element.release(); // the layout owns it from here, before any slot can delete it
    return placeElement(cell, added);
}

/*! \overload */
QCPHandle<QCPLayoutElement> QCPLayoutGrid::addElement(int row, int column,
                                                      std::unique_ptr<QCPLayoutElement> element)
{
    return addElement(QCPGridCell { row, column, 1, 1 }, std::move(element));
}

/*! \overload

  Moves \a element into the cell at \a row and \a column. It must already belong to this plot,
  which means it sits in a layout of this plot or it is the plot's legend: anything else is handed
  over with a unique_ptr. A dead handle, an element that holds this layout and an occupied cell are
  each one misuse report, and the layout is left as it was.

  \see setFillOrder, setWrap, element, hasElement, take, remove
*/
QCPHandle<QCPLayoutElement> QCPLayoutGrid::addElement(QCPGridCell cell,
                                                      const QCPHandle<QCPLayoutElement>& element)
{
    const qcp::MisuseSite site(std::source_location::current());
    QCPLayoutElement* const moved = movedElement(element);
    if (!moved)
        return {};
    QCP_CHECK_OR_RETURN(validGridCell(cell),
                        "the cell needs a non-negative row and column and spans of at least one",
                        {});
    if (overlapsOther(cell, moved))
        QCP_CHECK_OR_RETURN(false, "that cell of the layout is taken", {});
    return placeElement(cell, moved);
}

/*! \overload */
QCPHandle<QCPLayoutElement> QCPLayoutGrid::addElement(int row, int column,
                                                      const QCPHandle<QCPLayoutElement>& element)
{
    return addElement(QCPGridCell { row, column, 1, 1 }, element);
}

/*! \overload

  Adds the \a element to the next empty cell according to the current fill order (\ref
  setFillOrder) and wrapping (\ref setWrap). If necessary, the layout is expanded to hold the new
  element.

  A layout that has no plot refuses an element that still belongs to one: attach the layout to the
  plot first, then fill it. A refused \c unique_ptr is deleted, and so is the element it holds. The
  handle form moves an element that already sits in a layout, and leaves a refused one where it is.

  Returns the added element as a handle, empty when the element was refused.

  \see setFillOrder, setWrap, element, hasElement, take, remove
*/
QCPHandle<QCPLayoutElement> QCPLayoutGrid::addElement(std::unique_ptr<QCPLayoutElement> element)
{
    const qcp::MisuseSite site(std::source_location::current());
    QCP_CHECK_OR_RETURN(element, "the pointer is empty", {});
    if (refusesWhileDying() || qcp::detail::goingAway(mParentPlot))
        return {};
    const QPoint cell = nextFreeCell(1, 1);
    return addElement(cell.x(), cell.y(), std::move(element));
}

//! The next top left cell the fill order and the wrap give for a rectangle of \a rowSpan rows and
//! \a columnSpan columns, with every cell of the rectangle free.
//! The search starts at \a from: no cell before it may be free.
QPoint QCPLayoutGrid::nextFreeCell(int rowSpan, int columnSpan, QPoint from)
{
    const auto free = [this, rowSpan, columnSpan](int row, int column)
    {
        for (int r = row; r < row + rowSpan; ++r)
            for (int c = column; c < column + columnSpan; ++c)
                if (hasElement(r, c))
                    return false;
        return true;
    };
    int rowIndex = from.x();
    int colIndex = from.y();
    if (mFillOrder == foColumnsFirst)
    {
        const int wrapWidth = mWrap > 0 ? qMax(mWrap, columnSpan) : 0;
        const auto isPastTheWrap = [&] { return wrapWidth > 0 && colIndex + columnSpan > wrapWidth; };
        while (isPastTheWrap() || !free(rowIndex, colIndex))
        {
            const bool wraps = isPastTheWrap();
            colIndex = wraps ? 0 : colIndex + 1;
            rowIndex += wraps ? 1 : 0;
        }
    }
    else
    {
        const int wrapHeight = mWrap > 0 ? qMax(mWrap, rowSpan) : 0;
        const auto isPastTheWrap = [&] { return wrapHeight > 0 && rowIndex + rowSpan > wrapHeight; };
        while (isPastTheWrap() || !free(rowIndex, colIndex))
        {
            const bool wraps = isPastTheWrap();
            rowIndex = wraps ? 0 : rowIndex + 1;
            colIndex += wraps ? 1 : 0;
        }
    }
    return QPoint(rowIndex, colIndex);
}

//! Lays the present \a elements out again, in this order, with the fill order and the wrap. They stay
//! in the layout: only their cells change. Returns those that have another cell now.
QList<QPointer<QCPLayoutElement>> QCPLayoutGrid::fillCells(const QList<QCPLayoutElement*>& elements)
{
    const QHash<QCPLayoutElement*, QCPGridCell> spans = std::exchange(mSpans, {});
    mElements.clear();
    mColumnStretchFactors.clear();
    mRowStretchFactors.clear();
    mColumnWidths.clear();
    mRowHeights.clear();
    QPoint firstFree;
    QList<QPointer<QCPLayoutElement>> moved;
    for (QCPLayoutElement* const element : elements)
    {
        firstFree = nextFreeCell(1, 1, firstFree);
        QCPGridCell cell = spans.value(element);
        const QPoint origin = nextFreeCell(cell.rowSpan, cell.columnSpan, firstFree);
        if (origin != QPoint(cell.row, cell.column))
            moved << element;
        cell.row = origin.x();
        cell.column = origin.y();
        occupy(cell, element);
    }
    return moved;
}

//! Puts \a element in \a cell and grows the grid to hold it.
void QCPLayoutGrid::occupy(const QCPGridCell& cell, QCPLayoutElement* element)
{
    expandTo(cell.row + cell.rowSpan, cell.column + cell.columnSpan);
    for (int row = cell.row; row < cell.row + cell.rowSpan; ++row)
        for (int column = cell.column; column < cell.column + cell.columnSpan; ++column)
            mElements[row][column] = element;
    mSpans.insert(element, cell);
}

bool QCPLayoutGrid::overlapsOther(const QCPGridCell& cell,
                                  const QCPLayoutElement* exceptEl) const
{
    for (int row = cell.row; row < cell.row + cell.rowSpan; ++row)
        for (int column = cell.column; column < cell.column + cell.columnSpan; ++column)
            if (row >= 0 && row < rowCount() && column >= 0 && column < columnCount())
            {
                QCPLayoutElement* const existing = mElements.at(row).at(column);
                if (existing && existing != exceptEl)
                    return true;
            }
    return false;
}

//! Puts \a element in \a cell without asking whether it may move: the move forms have asked. The handle is built before the
//! scope closes: a slot the growth runs may delete the element, and the caller must not read it raw.
QCPHandle<QCPLayoutElement> QCPLayoutGrid::placeElement(QCPGridCell cell,
                                                        QCPLayoutElement* element)
{
    // Growing the grid signals its stretch factors: the slots run once the element is in.
    const QCPEmissionScope scope;
    leavePreviousLayout(element);
    occupy(cell, element);
    adoptElement(element);
    return QCPHandle<QCPLayoutElement>(element);
}

/*! \overload */
QCPHandle<QCPLayoutElement> QCPLayoutGrid::placeElement(int row, int column,
                                                        QCPLayoutElement* element)
{
    return placeElement(QCPGridCell { row, column, 1, 1 }, element);
}

/*! \overload

  Moves \a element to the next empty cell according to the current fill order (\ref setFillOrder)
  and wrapping (\ref setWrap). It must already belong to this plot, which means it sits in a layout
  of this plot or it is the plot's legend: anything else is handed over with a unique_ptr.

  \see setFillOrder, setWrap, element, hasElement, take, remove
*/
QCPHandle<QCPLayoutElement> QCPLayoutGrid::addElement(const QCPHandle<QCPLayoutElement>& element)
{
    const qcp::MisuseSite site(std::source_location::current());
    QCPLayoutElement* const moved = movedElement(element);
    if (!moved)
        return {};
    const QPoint cell = nextFreeCell(1, 1);
    return placeElement(cell.x(), cell.y(), moved);
}

/*!
  Returns whether the cell at \a row and \a column exists and contains a valid element, i.e. isn't
  empty.

  \see element
*/
bool QCPLayoutGrid::hasElement(int row, int column) const
{
    if (row >= 0 && row < rowCount() && column >= 0 && column < columnCount())
        return mElements.at(row).at(column);
    else
        return false;
}

/*!
  Sets the stretch \a factor of \a column.

  Stretch factors control the relative sizes of rows and columns. Cells will not be resized beyond
  their minimum and maximum widths/heights, regardless of the stretch factor. (see \ref
  QCPLayoutElement::setMinimumSize, \ref QCPLayoutElement::setMaximumSize, \ref
  QCPLayoutElement::setSizeConstraintRect.)

  The default stretch factor of newly created rows/columns is 1.

  \see setColumnStretchFactors, setRowStretchFactor
*/
void QCPLayoutGrid::setColumnStretchFactor(int column, double factor)
{
    if (column >= 0 && column < columnCount())
    {
        if (factor > 0)
        {
            if (factor == mColumnStretchFactors.at(column))
                return;
            markLayoutAppearanceDirty();
            mColumnStretchFactors[column] = factor;
            qcpEmit(this, mParentPlot, &QCPLayoutGrid::columnStretchFactorsChanged,
                    mColumnStretchFactors);
        }
        else
            qDebug() << Q_FUNC_INFO << "Invalid stretch factor, must be positive:" << factor;
    }
    else
        qDebug() << Q_FUNC_INFO << "Invalid column:" << column;
}

/*!
  Sets the stretch \a factors of all columns. \a factors must have the size \ref columnCount.

  Stretch factors control the relative sizes of rows and columns. Cells will not be resized beyond
  their minimum and maximum widths/heights, regardless of the stretch factor. (see \ref
  QCPLayoutElement::setMinimumSize, \ref QCPLayoutElement::setMaximumSize, \ref
  QCPLayoutElement::setSizeConstraintRect.)

  The default stretch factor of newly created rows/columns is 1.

  \see setColumnStretchFactor, setRowStretchFactors
*/
void QCPLayoutGrid::setColumnStretchFactors(const QList<double>& factors)
{
    if (factors.size() != mColumnStretchFactors.size())
    {
        qDebug() << Q_FUNC_INFO
                 << "Column count not equal to passed stretch factor count:" << factors;
        return;
    }
    QList<double> sane = factors;
    for (double& factor : sane)
        if (factor <= 0)
        {
            qDebug() << Q_FUNC_INFO << "Invalid stretch factor, must be positive:" << factor;
            factor = 1;
        }
    changeWith(mColumnStretchFactors, sane, &QCPLayoutGrid::columnStretchFactorsChanged,
               &QCPLayoutElement::markLayoutAppearanceDirty);
}

/*!
  Sets the stretch \a factor of \a row.

  Stretch factors control the relative sizes of rows and columns. Cells will not be resized beyond
  their minimum and maximum widths/heights, regardless of the stretch factor. (see \ref
  QCPLayoutElement::setMinimumSize, \ref QCPLayoutElement::setMaximumSize, \ref
  QCPLayoutElement::setSizeConstraintRect.)

  The default stretch factor of newly created rows/columns is 1.

  \see setColumnStretchFactors, setRowStretchFactor
*/
void QCPLayoutGrid::setRowStretchFactor(int row, double factor)
{
    if (row >= 0 && row < rowCount())
    {
        if (factor > 0)
        {
            if (factor == mRowStretchFactors.at(row))
                return;
            markLayoutAppearanceDirty();
            mRowStretchFactors[row] = factor;
            qcpEmit(this, mParentPlot, &QCPLayoutGrid::rowStretchFactorsChanged,
                    mRowStretchFactors);
        }
        else
            qDebug() << Q_FUNC_INFO << "Invalid stretch factor, must be positive:" << factor;
    }
    else
        qDebug() << Q_FUNC_INFO << "Invalid row:" << row;
}

/*!
  Sets the stretch \a factors of all rows. \a factors must have the size \ref rowCount.

  Stretch factors control the relative sizes of rows and columns. Cells will not be resized beyond
  their minimum and maximum widths/heights, regardless of the stretch factor. (see \ref
  QCPLayoutElement::setMinimumSize, \ref QCPLayoutElement::setMaximumSize, \ref
  QCPLayoutElement::setSizeConstraintRect.)

  The default stretch factor of newly created rows/columns is 1.

  \see setRowStretchFactor, setColumnStretchFactors
*/
void QCPLayoutGrid::setRowStretchFactors(const QList<double>& factors)
{
    if (factors.size() != mRowStretchFactors.size())
    {
        qDebug() << Q_FUNC_INFO << "Row count not equal to passed stretch factor count:" << factors;
        return;
    }
    QList<double> sane = factors;
    for (double& factor : sane)
        if (factor <= 0)
        {
            qDebug() << Q_FUNC_INFO << "Invalid stretch factor, must be positive:" << factor;
            factor = 1;
        }
    changeWith(mRowStretchFactors, sane, &QCPLayoutGrid::rowStretchFactorsChanged,
               &QCPLayoutElement::markLayoutAppearanceDirty);
}

/*!
  Sets the gap that is left blank between columns to \a pixels.

  \see setRowSpacing
*/
void QCPLayoutGrid::setColumnSpacing(QCP::PixelLength pixels)
{
    const int rounded = int(std::lround(pixels.px));
    changeWith(mColumnSpacing, rounded, &QCPLayoutGrid::columnSpacingChanged,
               &QCPLayoutElement::markLayoutAppearanceDirty);
}

/*!
  Sets the gap that is left blank between rows to \a pixels.

  \see setColumnSpacing
*/
void QCPLayoutGrid::setRowSpacing(QCP::PixelLength pixels)
{
    const int rounded = int(std::lround(pixels.px));
    changeWith(mRowSpacing, rounded, &QCPLayoutGrid::rowSpacingChanged,
               &QCPLayoutElement::markLayoutAppearanceDirty);
}

/*!
  Sets the maximum number of columns or rows that are used, before new elements added with \ref
  addElement(QCPLayoutElement*) will start to fill the next row or column, respectively. It depends
  on \ref setFillOrder, whether rows or columns are wrapped.

  If \a count is set to zero, no wrapping will ever occur.

  If you wish to re-wrap the elements currently in the layout, call \ref setFillOrder with \a
  rearrange set to true (the actual fill order doesn't need to be changed for the rearranging to be
  done).

  Note that the method \ref addElement(int row, int column, QCPLayoutElement *element) with
  explicitly stated row and column is not subject to wrapping and can place elements even beyond
  the specified wrapping point.

  \see setFillOrder
*/
void QCPLayoutGrid::setWrap(int count)
{
    count = qMax(0, count);
    changeWith(mWrap, count, &QCPLayoutGrid::wrapChanged,
               &QCPLayoutElement::markLayoutAppearanceDirty);
}

/*!
  Sets the filling order and wrapping behaviour that is used when adding new elements with the
  method \ref addElement(QCPLayoutElement*).

  The specified \a order defines whether rows or columns are filled first. Using \ref setWrap, you
  can control at which row/column count wrapping into the next column/row will occur. If you set it
  to zero, no wrapping will ever occur. Changing the fill order also changes the meaning of the
  linear index used e.g. in \ref elementAt and \ref takeAt. The default fill order for \ref
  QCPLayoutGrid is \ref foColumnsFirst.

  If you want to have all current elements arranged in the new order, set \a rearrange to true. The
  elements will be rearranged in a way that tries to preserve their linear index. However, empty
  cells are skipped during build-up of the new cell order, which shifts the succeeding element's
  index. The rearranging is performed even if the specified \a order is already the current fill
  order. Thus this method can be used to re-wrap the current elements.

  If \a rearrange is false, the current element arrangement is not changed, which means the
  linear indexes change (because the linear index is dependent on the fill order).

  Note that the method \ref addElement(int row, int column, QCPLayoutElement *element) with
  explicitly stated row and column is not subject to wrapping and can place elements even beyond
  the specified wrapping point.

  \see setWrap, addElement(QCPLayoutElement*)
*/
void QCPLayoutGrid::setFillOrder(FillOrder order, bool rearrange)
{
    if (order == mFillOrder && !rearrange)
        return;
    // Rearranging moves elements and may reshape the grid: every signal waits for the scope.
    const QCPEmissionScope scope;
    const bool orderChanged = order != mFillOrder;
    markLayoutAppearanceDirty();
    const QList<double> columns = mColumnStretchFactors, rows = mRowStretchFactors;
    const QList<std::optional<QCP::PixelLength>> columnWidths = mColumnWidths;
    const QList<std::optional<QCP::PixelLength>> rowHeights = mRowHeights;
    mRearranging = rearrange;
    QList<QCPLayoutElement*> elements;
    if (rearrange)
        elements = elementsRaw(false); // in the old order, empty cells too
    elements.removeAll(nullptr);
    QList<QPointer<QCPLayoutElement>> moved;
    mFillOrder = order;
    if (rearrange)
    {
        moved = fillCells(elements);
        for (int i = 0; i < columnCount() && i < columnWidths.size(); ++i)
            mColumnWidths[i] = columnWidths.at(i);
        for (int i = 0; i < rowCount() && i < rowHeights.size(); ++i)
            mRowHeights[i] = rowHeights.at(i);
        for (int i = 0; i < columnCount() && i < columns.size(); ++i)
            mColumnStretchFactors[i] = columns.at(i);
        for (int i = 0; i < rowCount() && i < rows.size(); ++i)
            mRowStretchFactors[i] = rows.at(i);
    }
    mRearranging = false;
    tellOfNewCells(moved);
    stretchFactorsMoved(columns, rows);
    if (orderChanged)
        qcpEmit(this, mParentPlot, &QCPLayoutGrid::fillOrderChanged, mFillOrder);
}

/*!
  Expands the layout to have \a newRowCount rows and \a newColumnCount columns. So the last valid
  row index will be \a newRowCount-1, the last valid column index will be \a newColumnCount-1.

  If the current column/row count is already larger or equal to \a newColumnCount/\a newRowCount,
  this function does nothing in that dimension.

  Newly created cells are empty, new rows and columns have the stretch factor 1.

  Note that upon a call to \ref addElement, the layout is expanded automatically to contain the
  specified row and column, using this function.

  \see simplify
*/
void QCPLayoutGrid::expandTo(int newRowCount, int newColumnCount)
{
    const QList<double> columns = mColumnStretchFactors, rows = mRowStretchFactors;
    const int newColCount = qMax(columnCount(), newColumnCount);
    if (newColCount > columnCount())
        for (QList<QCPLayoutElement*>& row : mElements)
            row.resize(newColCount, nullptr);
    while (rowCount() < newRowCount)
    {
        mElements.append(QList<QCPLayoutElement*>(newColCount, nullptr));
        mRowStretchFactors.append(1);
        mRowHeights.append(std::nullopt);
    }
    while (mColumnStretchFactors.size() < newColCount)
        mColumnStretchFactors.append(1);
    while (mColumnWidths.size() < newColCount)
        mColumnWidths.append(std::nullopt);
    stretchFactorsMoved(columns, rows);
}

/*!
  Inserts a new row with empty cells at the row index \a newIndex. Valid values for \a newIndex
  range from 0 (inserts a row at the top) to \a rowCount (appends a row at the bottom).

  \see insertColumn
*/
void QCPLayoutGrid::insertRow(int newIndex)
{
    if (mElements.isEmpty()
        || mElements.first().isEmpty()) // if grid is completely empty, add first cell
    {
        expandTo(1, 1);
        return;
    }

    if (newIndex < 0)
        newIndex = 0;
    if (newIndex > rowCount())
        newIndex = rowCount();

    mRowStretchFactors.insert(newIndex, 1);
    mRowHeights.insert(newIndex, std::nullopt);
    QList<QCPLayoutElement*> newRow;
    for (int col = 0; col < columnCount(); ++col)
        newRow.append(nullptr);
    mElements.insert(newIndex, newRow);
    for (auto it = mSpans.begin(); it != mSpans.end(); ++it)
    {
        QCPGridCell& span = it.value();
        if (newIndex <= span.row)
            ++span.row;
        else if (newIndex < span.row + span.rowSpan)
        {
            ++span.rowSpan;
            for (int col = span.column; col < span.column + span.columnSpan; ++col)
                mElements[newIndex][col] = it.key();
        }
    }
    qcpEmit(this, mParentPlot, &QCPLayoutGrid::rowStretchFactorsChanged, mRowStretchFactors);
}

/*!
  Inserts a new column with empty cells at the column index \a newIndex. Valid values for \a
  newIndex range from 0 (inserts a column at the left) to \a columnCount (appends a column at the
  right).

  \see insertRow
*/
void QCPLayoutGrid::insertColumn(int newIndex)
{
    if (mElements.isEmpty()
        || mElements.first().isEmpty()) // if grid is completely empty, add first cell
    {
        expandTo(1, 1);
        return;
    }

    if (newIndex < 0)
        newIndex = 0;
    if (newIndex > columnCount())
        newIndex = columnCount();

    mColumnStretchFactors.insert(newIndex, 1);
    mColumnWidths.insert(newIndex, std::nullopt);
    for (int row = 0; row < rowCount(); ++row)
        mElements[row].insert(newIndex, nullptr);
    for (auto it = mSpans.begin(); it != mSpans.end(); ++it)
    {
        QCPGridCell& span = it.value();
        if (newIndex <= span.column)
            ++span.column;
        else if (newIndex < span.column + span.columnSpan)
        {
            ++span.columnSpan;
            for (int row = span.row; row < span.row + span.rowSpan; ++row)
                mElements[row][newIndex] = it.key();
        }
    }
    qcpEmit(this, mParentPlot, &QCPLayoutGrid::columnStretchFactorsChanged, mColumnStretchFactors);
}

/*!
  Converts the given \a row and \a column to the linear index used by some methods of \ref
  QCPLayoutGrid and \ref QCPLayout.

  The way the cells are indexed depends on \ref setFillOrder. If it is \ref foRowsFirst, the
  indices increase left to right and then top to bottom. If it is \ref foColumnsFirst, the indices
  increase top to bottom and then left to right.

  For the returned index to be valid, \a row and \a column must be valid indices themselves, i.e.
  greater or equal to zero and smaller than the current \ref rowCount/\ref columnCount.

  \see indexToRowCol
*/
int QCPLayoutGrid::rowColToIndex(int row, int column) const
{
    if (row >= 0 && row < rowCount())
    {
        if (column >= 0 && column < columnCount())
        {
            switch (mFillOrder)
            {
                case foRowsFirst:
                    return column * rowCount() + row;
                case foColumnsFirst:
                    return row * columnCount() + column;
            }
        }
        else
            qDebug() << Q_FUNC_INFO << "row index out of bounds:" << row;
    }
    else
        qDebug() << Q_FUNC_INFO << "column index out of bounds:" << column;
    return 0;
}

/*!
  Converts the linear index to row and column indices and writes the result to \a row and \a
  column.

  The way the cells are indexed depends on \ref setFillOrder. If it is \ref foRowsFirst, the
  indices increase left to right and then top to bottom. If it is \ref foColumnsFirst, the indices
  increase top to bottom and then left to right.

  If there are no cells (i.e. column or row count is zero), sets \a row and \a column to -1.

  For the retrieved \a row and \a column to be valid, the passed \a index must be valid itself,
  i.e. greater or equal to zero and smaller than the current \ref elementCount.

  \see rowColToIndex
*/
void QCPLayoutGrid::indexToRowCol(int index, int& row, int& column) const
{
    row = -1;
    column = -1;
    const int nCols = columnCount();
    const int nRows = rowCount();
    if (nCols == 0 || nRows == 0)
        return;
    if (index < 0 || index >= elementCount())
    {
        qDebug() << Q_FUNC_INFO << "index out of bounds:" << index;
        return;
    }

    switch (mFillOrder)
    {
        case foRowsFirst:
        {
            column = index / nRows;
            row = index % nRows;
            break;
        }
        case foColumnsFirst:
        {
            row = index / nCols;
            column = index % nCols;
            break;
        }
    }
}

/* inherits documentation from base class */
int QCPLayoutGrid::indexOf(const QCPLayoutElement* element) const
{
    const auto cell = mSpans.constFind(const_cast<QCPLayoutElement*>(element)); // looked up, never read
    return cell == mSpans.cend() ? -1 : rowColToIndex(cell->row, cell->column);
}

QVector<int> QCPLayoutGrid::sectionSizes(Qt::Orientation orientation, QVector<int> largest, QVector<int> smallest,
                                         int total) const
{
    const bool columns = orientation == Qt::Horizontal;
    const QVector<double> stretch = (columns ? mColumnStretchFactors : mRowStretchFactors).toVector();
    if (mStretchInside != orientation)
        return getSectionSizes(largest, smallest, stretch, total);
    QVector<int> frames(stretch.size());
    for (const auto& row : mElements)
        for (const QCPLayoutElement* const element : row)
            if (element)
            {
                const QCPGridCell cell = cellOf(const_cast<QCPLayoutElement*>(element)); // looked up, never read
                int& frame = frames[columns ? cell.column : cell.row];
                const QMargins margins = element->margins();
                frame = std::max(frame, columns ? margins.left() + margins.right() : margins.top() + margins.bottom());
            }
    for (qsizetype i = 0; i < frames.size(); ++i)
    {
        largest[i] = std::max(0, largest[i] - frames[i]);
        smallest[i] = std::max(0, smallest[i] - frames[i]);
        total -= frames[i];
    }
    QVector<int> sizes = getSectionSizes(largest, smallest, stretch, std::max(0, total));
    for (qsizetype i = 0; i < frames.size(); ++i)
        sizes[i] += frames[i];
    return sizes;
}

/* inherits documentation from base class */
void QCPLayoutGrid::layoutChildren()
{
    QVector<int> minColWidths, minRowHeights, maxColWidths, maxRowHeights;
    getMinimumRowColSizes(&minColWidths, &minRowHeights);
    getMaximumRowColSizes(&maxColWidths, &maxRowHeights);

    int totalRowSpacing = (rowCount() - 1) * mRowSpacing;
    int totalColSpacing = (columnCount() - 1) * mColumnSpacing;
    QVector<int> colWidths
        = sectionSizes(Qt::Horizontal, maxColWidths, minColWidths, mRect.width() - totalColSpacing);
    QVector<int> rowHeights
        = sectionSizes(Qt::Vertical, maxRowHeights, minRowHeights, mRect.height() - totalRowSpacing);

    QVector<int> colOffsets(columnCount()), rowOffsets(rowCount());
    int offset = mRect.left();
    for (int col = 0; col < columnCount(); ++col)
    {
        colOffsets[col] = offset;
        offset += colWidths.at(col) + mColumnSpacing;
    }
    offset = mRect.top();
    for (int row = 0; row < rowCount(); ++row)
    {
        rowOffsets[row] = offset;
        offset += rowHeights.at(row) + mRowSpacing;
    }

    // go through cells and set rects accordingly:
    for (int row = 0; row < rowCount(); ++row)
    {
        for (int col = 0; col < columnCount(); ++col)
        {
            QCPLayoutElement* const element = mElements.at(row).at(col);
            if (!element)
                continue;
            const QCPGridCell span = cellOf(element);
            if (span.row != row || span.column != col)
                continue;
            int width = (span.columnSpan - 1) * mColumnSpacing;
            for (int c = span.column; c < span.column + span.columnSpan; ++c)
                width += colWidths.at(c);
            int height = (span.rowSpan - 1) * mRowSpacing;
            for (int r = span.row; r < span.row + span.rowSpan; ++r)
                height += rowHeights.at(r);
            element->setOuterRect(
                QRect(colOffsets.at(span.column), rowOffsets.at(span.row), width, height));
        }
    }
}

/*!
  \seebaseclassmethod

  Note that the association of the linear \a index to the row/column based cells depends on the
  current setting of \ref setFillOrder.

  \see rowColToIndex
*/
QCPHandle<QCPLayoutElement> QCPLayoutGrid::elementAt(int index) const
{
    return QCPHandle<QCPLayoutElement>(elementAtRaw(index));
}

QCPLayoutElement* QCPLayoutGrid::elementAtRaw(int index) const
{
    if (index >= 0 && index < elementCount())
    {
        int row, col;
        indexToRowCol(index, row, col);
        QCPLayoutElement* const element = mElements.at(row).at(col);
        if (!element)
            return nullptr;
        const QCPGridCell span = cellOf(element);
        if (span.row != row || span.column != col)
            return nullptr;
        return element;
    }
    return nullptr;
}

/*!
  \seebaseclassmethod

  Note that the association of the linear \a index to the row/column based cells depends on the
  current setting of \ref setFillOrder.

  \see rowColToIndex
*/
QCPLayoutElement* QCPLayoutGrid::detachAt(int index)
{
    int row = 0, col = 0;
    indexToRowCol(index, row, col);
    if (row < 0 || row >= rowCount() || col < 0 || col >= columnCount())
        return nullptr;
    QCPLayoutElement* const el = elementAtRaw(index);
    if (!el)
        return nullptr;
    const QCPGridCell span = cellOf(el);
    mSpans.remove(el);
    for (int r = span.row; r < span.row + span.rowSpan && r < rowCount(); ++r)
        for (int c = span.column; c < span.column + span.columnSpan && c < columnCount(); ++c)
            if (mElements.at(r).at(c) == el)
                mElements[r][c] = nullptr;
    return el;
}

/*!
  Simplifies the layout by collapsing rows and columns which only contain empty cells.
*/
void QCPLayoutGrid::simplify()
{
    const QList<double> columns = mColumnStretchFactors, rows = mRowStretchFactors;
    // remove rows with only empty cells:
    for (int row = rowCount() - 1; row >= 0; --row)
    {
        bool hasElements = false;
        for (int col = 0; col < columnCount(); ++col)
        {
            if (mElements.at(row).at(col))
            {
                hasElements = true;
                break;
            }
        }
        if (!hasElements)
        {
            mRowStretchFactors.removeAt(row);
            if (row < mRowHeights.size())
                mRowHeights.removeAt(row);
            mElements.removeAt(row);
            for (auto& span : mSpans)
                if (span.row > row)
                    --span.row;
            if (mElements.isEmpty()) // removed last element, also remove stretch factors (wouldn't
                                     // happen below because also columnCount changed to 0 now)
            {
                mColumnStretchFactors.clear();
                mColumnWidths.clear();
            }
        }
    }

    // remove columns with only empty cells:
    for (int col = columnCount() - 1; col >= 0; --col)
    {
        bool hasElements = false;
        for (int row = 0; row < rowCount(); ++row)
        {
            if (mElements.at(row).at(col))
            {
                hasElements = true;
                break;
            }
        }
        if (!hasElements)
        {
            mColumnStretchFactors.removeAt(col);
            if (col < mColumnWidths.size())
                mColumnWidths.removeAt(col);
            for (int row = 0; row < rowCount(); ++row)
                mElements[row].removeAt(col);
            for (auto& span : mSpans)
                if (span.column > col)
                    --span.column;
        }
    }
    stretchFactorsMoved(columns, rows);
}

/*! \internal

  Emits the stretch factor signals whose list moved since \a columns and \a rows: adding,
  inserting and collapsing rows and columns move them as the setters do. Both wait for one scope,
  as a slot of the first may delete the grid.
*/
void QCPLayoutGrid::stretchFactorsMoved(const QList<double>& columns, const QList<double>& rows)
{
    if (mRearranging)
        return;
    const bool columnsMoved = columns != mColumnStretchFactors;
    const bool rowsMoved = rows != mRowStretchFactors;
    if (!columnsMoved && !rowsMoved)
        return;
    const QCPEmissionScope scope;
    if (columnsMoved)
        qcpEmit(this, mParentPlot, &QCPLayoutGrid::columnStretchFactorsChanged,
                mColumnStretchFactors);
    if (rowsMoved)
        qcpEmit(this, mParentPlot, &QCPLayoutGrid::rowStretchFactorsChanged, mRowStretchFactors);
}

/* inherits documentation from base class */
QSize QCPLayoutGrid::minimumOuterSizeHint() const
{
    QVector<int> minColWidths, minRowHeights;
    getMinimumRowColSizes(&minColWidths, &minRowHeights);
    QSize result(0, 0);
    for (int w : minColWidths)
        result.rwidth() += w;
    for (int h : minRowHeights)
        result.rheight() += h;
    result.rwidth() += qMax(0, columnCount() - 1) * mColumnSpacing;
    result.rheight() += qMax(0, rowCount() - 1) * mRowSpacing;
    result.rwidth() += mMargins.left() + mMargins.right();
    result.rheight() += mMargins.top() + mMargins.bottom();
    return result;
}

/* inherits documentation from base class */
QSize QCPLayoutGrid::maximumOuterSizeHint() const
{
    QVector<int> maxColWidths, maxRowHeights;
    getMaximumRowColSizes(&maxColWidths, &maxRowHeights);

    QSize result(0, 0);
    for (int w : maxColWidths)
        result.setWidth(qMin(result.width() + w, QWIDGETSIZE_MAX));
    for (int h : maxRowHeights)
        result.setHeight(qMin(result.height() + h, QWIDGETSIZE_MAX));
    result.rwidth() += qMax(0, columnCount() - 1) * mColumnSpacing;
    result.rheight() += qMax(0, rowCount() - 1) * mRowSpacing;
    result.rwidth() += mMargins.left() + mMargins.right();
    result.rheight() += mMargins.top() + mMargins.bottom();
    if (result.height() > QWIDGETSIZE_MAX)
        result.setHeight(QWIDGETSIZE_MAX);
    if (result.width() > QWIDGETSIZE_MAX)
        result.setWidth(QWIDGETSIZE_MAX);
    return result;
}

/*! \internal

  Places the minimum column widths and row heights into \a minColWidths and \a minRowHeights
  respectively.

  The minimum height of a row is the largest minimum height of any element's outer rect in that
  row. The minimum width of a column is the largest minimum width of any element's outer rect in
  that column.

  This is a helper function for \ref layoutChildren.

  \see getMaximumRowColSizes
*/
void QCPLayoutGrid::getMinimumRowColSizes(QVector<int>* minColWidths,
                                          QVector<int>* minRowHeights) const
{
    const int cols = columnCount(), rows = rowCount();
    *minColWidths = QVector<int>(cols, 0);
    *minRowHeights = QVector<int>(rows, 0);
    struct Entry
    {
        QCPGridCell cell;
        QSize minSize;
    };
    QVector<Entry> entries;
    for (int row = 0; row < rows; ++row)
    {
        for (int col = 0; col < cols; ++col)
        {
            if (QCPLayoutElement* el = mElements.at(row).at(col))
            {
                const QCPGridCell span = cellOf(el);
                if (span.row != row || span.column != col)
                    continue;
                const QSize minSize = getFinalMinimumOuterSize(el);
                entries.append(Entry { span, minSize });
                if (span.columnSpan == 1 && minColWidths->at(col) < minSize.width())
                    (*minColWidths)[col] = minSize.width();
                if (span.rowSpan == 1 && minRowHeights->at(row) < minSize.height())
                    (*minRowHeights)[row] = minSize.height();
            }
        }
    }
    for (int col = 0; col < cols && col < mColumnWidths.size(); ++col)
        if (mColumnWidths.at(col))
            (*minColWidths)[col] = gridPixels(*mColumnWidths.at(col));
    for (int row = 0; row < rows && row < mRowHeights.size(); ++row)
        if (mRowHeights.at(row))
            (*minRowHeights)[row] = gridPixels(*mRowHeights.at(row));

    const auto shareDeficit = [](QVector<int>& sizes, int start, int count, int spacing,
                                 const QList<std::optional<QCP::PixelLength>>& fixed,
                                 const QList<double>& stretchFactors, int required)
    {
        int current = (count - 1) * spacing;
        for (int i = 0; i < count; ++i)
            current += sizes.at(start + i);
        const int deficit = required - current;
        if (deficit <= 0)
            return;
        double totalWeight = 0.0;
        for (int i = 0; i < count; ++i)
        {
            const int index = start + i;
            if (index >= fixed.size() || !fixed.at(index))
                totalWeight += stretchFactors.at(index);
        }
        if (totalWeight <= 0.0)
            return;
        double cumulative = 0.0;
        int allocated = 0;
        for (int i = 0; i < count; ++i)
        {
            const int index = start + i;
            if (index < fixed.size() && fixed.at(index))
                continue;
            cumulative += stretchFactors.at(index);
            const int target = qRound(deficit * cumulative / totalWeight);
            sizes[index] += target - allocated;
            allocated = target;
        }
    };
    for (const Entry& entry : entries)
    {
        if (entry.cell.columnSpan > 1)
            shareDeficit(*minColWidths, entry.cell.column, entry.cell.columnSpan,
                         mColumnSpacing, mColumnWidths, mColumnStretchFactors,
                         entry.minSize.width());
        if (entry.cell.rowSpan > 1)
            shareDeficit(*minRowHeights, entry.cell.row, entry.cell.rowSpan, mRowSpacing,
                         mRowHeights, mRowStretchFactors, entry.minSize.height());
    }
}

/*! \internal

  Places the maximum column widths and row heights into \a maxColWidths and \a maxRowHeights
  respectively.

  The maximum height of a row is the smallest maximum height of any element's outer rect in that
  row. The maximum width of a column is the smallest maximum width of any element's outer rect in
  that column.

  This is a helper function for \ref layoutChildren.

  \see getMinimumRowColSizes
*/
void QCPLayoutGrid::getMaximumRowColSizes(QVector<int>* maxColWidths,
                                          QVector<int>* maxRowHeights) const
{
    const int cols = columnCount(), rows = rowCount();
    *maxColWidths = QVector<int>(cols, QWIDGETSIZE_MAX);
    *maxRowHeights = QVector<int>(rows, QWIDGETSIZE_MAX);
    struct Entry
    {
        QCPGridCell cell;
        QSize maxSize;
    };
    QVector<Entry> entries;
    for (int row = 0; row < rows; ++row)
    {
        for (int col = 0; col < cols; ++col)
        {
            if (QCPLayoutElement* el = mElements.at(row).at(col))
            {
                const QCPGridCell span = cellOf(el);
                if (span.row != row || span.column != col)
                    continue;
                const QSize maxSize = getFinalMaximumOuterSize(el);
                entries.append(Entry { span, maxSize });
                if (span.columnSpan == 1 && maxColWidths->at(col) > maxSize.width())
                    (*maxColWidths)[col] = maxSize.width();
                if (span.rowSpan == 1 && maxRowHeights->at(row) > maxSize.height())
                    (*maxRowHeights)[row] = maxSize.height();
            }
        }
    }
    for (int col = 0; col < cols && col < mColumnWidths.size(); ++col)
        if (mColumnWidths.at(col))
            (*maxColWidths)[col] = gridPixels(*mColumnWidths.at(col));
    for (int row = 0; row < rows && row < mRowHeights.size(); ++row)
        if (mRowHeights.at(row))
            (*maxRowHeights)[row] = gridPixels(*mRowHeights.at(row));

    const auto constrainSpan = [](QVector<int>& sizes, int start, int count, int spacing,
                                  const QList<std::optional<QCP::PixelLength>>& fixed,
                                  int maxTotal)
    {
        if (count <= 1 || maxTotal >= QWIDGETSIZE_MAX)
            return;
        const int budget = qMax(0, maxTotal - (count - 1) * spacing);
        int fixedSum = 0;
        QVector<int> indexes;
        for (int i = 0; i < count; ++i)
        {
            const int index = start + i;
            if (index < fixed.size() && fixed.at(index))
                fixedSum += sizes.at(index);
            else
                indexes.append(index);
        }
        if (indexes.isEmpty())
            return;
        const int remaining = qMax(0, budget - fixedSum);
        long long sum = 0;
        QVector<int> original;
        original.reserve(indexes.size());
        for (int index : std::as_const(indexes))
        {
            original.append(sizes.at(index));
            sum += sizes.at(index);
        }
        if (sum <= remaining)
            return;
        int low = 0, high = remaining;
        while (low < high)
        {
            const int mid = low + (high - low + 1) / 2;
            long long capped = 0;
            for (int cap : std::as_const(original))
                capped += qMin(cap, mid);
            if (capped <= remaining)
                low = mid;
            else
                high = mid - 1;
        }
        long long used = 0;
        for (int i = 0; i < indexes.size(); ++i)
        {
            const int value = qMin(original.at(i), low);
            sizes[indexes.at(i)] = value;
            used += value;
        }
        int leftover = int(remaining - used);
        for (int i = 0; i < indexes.size() && leftover > 0; ++i)
            if (original.at(i) > low)
            {
                ++sizes[indexes.at(i)];
                --leftover;
            }
    };
    for (const Entry& entry : entries)
    {
        if (entry.cell.columnSpan > 1)
            constrainSpan(*maxColWidths, entry.cell.column, entry.cell.columnSpan,
                          mColumnSpacing, mColumnWidths, entry.maxSize.width());
        if (entry.cell.rowSpan > 1)
            constrainSpan(*maxRowHeights, entry.cell.row, entry.cell.rowSpan, mRowSpacing,
                          mRowHeights, entry.maxSize.height());
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPLayoutInset
////////////////////////////////////////////////////////////////////////////////////////////////////
/*! \class QCPLayoutInset
  \brief A layout that places child elements aligned to the border or arbitrarily positioned

  Elements are placed either aligned to the border or at arbitrary position in the area of the
  layout. Which placement applies is controlled with the \ref InsetPlacement (\ref
  setInsetPlacement).

  Elements are added via \ref addElement(QCPLayoutElement *element, Qt::Alignment alignment) or
  addElement(QCPLayoutElement *element, const QRectF &rect). If the first method is used, the inset
  placement will default to \ref ipBorderAligned and the element will be aligned according to the
  \a alignment parameter. The second method defaults to \ref ipFree and allows placing elements at
  arbitrary position and size, defined by \a rect.

  The alignment or rect can be set via \ref setInsetAlignment or \ref setInsetRect, respectively.

  This is the layout that every QCPAxisRect has as \ref QCPAxisRect::insetLayout.
*/

/* start documentation of inline functions */

/*! \fn virtual void QCPLayoutInset::simplify()

  The QCPInsetLayout does not need simplification since it can never have empty cells due to its
  linear index structure. This method does nothing.
*/

/* end documentation of inline functions */

/*!
  Creates an instance of QCPLayoutInset and sets default values.
*/
QCPLayoutInset::QCPLayoutInset() { }

QCPLayoutInset::~QCPLayoutInset()
{
    beginTeardown(this);
    // clear all child layout elements. This is important because only the specific layouts know how
    // to handle removing elements (clear calls virtual removeAt method to do that).
    clear();
}

/*!
  Returns the placement type of the element with the specified \a index.
*/
QCPLayoutInset::InsetPlacement QCPLayoutInset::insetPlacement(int index) const
{
    if (elementAt(index))
        return mInsetPlacement.at(index);
    else
    {
        qDebug() << Q_FUNC_INFO << "Invalid element index:" << index;
        return ipFree;
    }
}

/*!
  Returns the alignment of the element with the specified \a index. The alignment only has a
  meaning, if the inset placement (\ref setInsetPlacement) is \ref ipBorderAligned.
*/
Qt::Alignment QCPLayoutInset::insetAlignment(int index) const
{
    if (elementAt(index))
        return mInsetAlignment.at(index);
    else
    {
        qDebug() << Q_FUNC_INFO << "Invalid element index:" << index;
        return {};
    }
}

/*!
  Returns the rect of the element with the specified \a index. The rect only has a
  meaning, if the inset placement (\ref setInsetPlacement) is \ref ipFree.
*/
QRectF QCPLayoutInset::insetRect(int index) const
{
    if (elementAt(index))
        return mInsetRect.at(index);
    else
    {
        qDebug() << Q_FUNC_INFO << "Invalid element index:" << index;
        return {};
    }
}

/*!
  Sets the inset placement type of the element with the specified \a index to \a placement.

  \see InsetPlacement
*/
void QCPLayoutInset::setInsetPlacement(int index, QCPLayoutInset::InsetPlacement placement)
{
    if (!elementAt(index))
    {
        qDebug() << Q_FUNC_INFO << "Invalid element index:" << index;
        return;
    }
    if (placement == mInsetPlacement.at(index))
        return;
    markLayoutAppearanceDirty();
    mInsetPlacement[index] = placement;
}

/*!
  If the inset placement (\ref setInsetPlacement) is \ref ipBorderAligned, this function
  is used to set the alignment of the element with the specified \a index to \a alignment.

  \a alignment is an or combination of the following alignment flags: Qt::AlignLeft,
  Qt::AlignHCenter, Qt::AlighRight, Qt::AlignTop, Qt::AlignVCenter, Qt::AlignBottom. Any other
  alignment flags will be ignored.
*/
void QCPLayoutInset::setInsetAlignment(int index, Qt::Alignment alignment)
{
    if (!elementAt(index))
    {
        qDebug() << Q_FUNC_INFO << "Invalid element index:" << index;
        return;
    }
    if (alignment == mInsetAlignment.at(index))
        return;
    markLayoutAppearanceDirty();
    mInsetAlignment[index] = alignment;
}

void QCPLayoutInset::setInsetAlignment(const QCPHandle<QCPLayoutElement>& elementHandle,
                                       Qt::Alignment alignment)
{
    // The gate first: an element past its type is a dead handle, not an element of this inset.
    QCPLayoutElement* const element
        = elementHandle.read("no element given", "the element handle is dead").live();
    if (!element)
        return;
    for (int i = 0; i < elementCount(); ++i)
        if (elementAt(i) == element)
        {
            setInsetAlignment(i, alignment);
            return;
        }
    qcp::reportMisuse(Q_FUNC_INFO, "the element is not in this inset layout");
}

/*!
  If the inset placement (\ref setInsetPlacement) is \ref ipFree, this function is used to set the
  position and size of the element with the specified \a index to \a rect.

  \a rect is given in fractions of the whole inset layout rect. So an inset with rect (0, 0, 1, 1)
  will span the entire layout. An inset with rect (0.6, 0.1, 0.35, 0.35) will be in the top right
  corner of the layout, with 35% width and height of the parent layout.

  Note that the minimum and maximum sizes of the embedded element (\ref
  QCPLayoutElement::setMinimumSize, \ref QCPLayoutElement::setMaximumSize) are enforced.
*/
void QCPLayoutInset::setInsetRect(int index, const QRectF& rect)
{
    if (!elementAt(index))
    {
        qDebug() << Q_FUNC_INFO << "Invalid element index:" << index;
        return;
    }
    if (rect == mInsetRect.at(index))
        return;
    markLayoutAppearanceDirty();
    mInsetRect[index] = rect;
}

QRect qcp::detail::alignedIn(const QRect& area, const QSize& size, Qt::Alignment alignment)
{
    QRect placed(QPoint(int(area.x() + area.width() * 0.5 - size.width() * 0.5),
                        int(area.y() + area.height() * 0.5 - size.height() * 0.5)), size);
    if (alignment.testFlag(Qt::AlignLeft))
        placed.moveLeft(area.x());
    else if (alignment.testFlag(Qt::AlignRight))
        placed.moveRight(area.right());
    if (alignment.testFlag(Qt::AlignTop))
        placed.moveTop(area.y());
    else if (alignment.testFlag(Qt::AlignBottom))
        placed.moveBottom(area.bottom());
    return placed;
}

Qt::Alignment QCPLayoutElement::chosenAlignment(const QRect&, const QSize&, Qt::Alignment current) const
{
    return current;
}

/* inherits documentation from base class */
void QCPLayoutInset::layoutChildren()
{
    // The cells are placed from a snapshot of the four parallel lists: a placement may run a hook
    // that removes one of them (see qcp::detail::PassScope), and the lists must stay aligned.
    const QList<QCPLayoutElement*> elements = mElements;
    const QList<InsetPlacement> placements = mInsetPlacement;
    const QList<Qt::Alignment> alignments = mInsetAlignment;
    const QList<QRectF> rects = mInsetRect;
    for (int i = 0; i < elements.size(); ++i)
    {
        QCPLayoutElement* el = elements.at(i);
        // A plain delete frees at once: a changed list of cells means the walk asks them whether
        // this one is still theirs, before it reads it.
        if (!el || (elements.constData() != mElements.constData() && !mElements.contains(el)))
            continue;
        if (qcp::detail::goingAway(el) || el->layout().get() != this)
            continue;
        if (!el->visible()) // it takes no room, and a hidden legend of a thousand graphs takes time
            continue;
        QRect insetRect;
        QSize finalMinSize = getFinalMinimumOuterSize(el);
        QSize finalMaxSize = getFinalMaximumOuterSize(el);
        if (placements.at(i) == ipFree)
        {
            insetRect = QRect(int(rect().x() + rect().width() * rects.at(i).x()),
                              int(rect().y() + rect().height() * rects.at(i).y()),
                              int(rect().width() * rects.at(i).width()),
                              int(rect().height() * rects.at(i).height()));
            if (insetRect.size().width() < finalMinSize.width())
                insetRect.setWidth(finalMinSize.width());
            if (insetRect.size().height() < finalMinSize.height())
                insetRect.setHeight(finalMinSize.height());
            if (insetRect.size().width() > finalMaxSize.width())
                insetRect.setWidth(finalMaxSize.width());
            if (insetRect.size().height() > finalMaxSize.height())
                insetRect.setHeight(finalMaxSize.height());
        }
        else if (placements.at(i) == ipInnerRect)
        {
            const auto* area = qobject_cast<const QCPLayoutElement*>(mParentLayerable.data());
            const QRect base = area ? area->rect() : rect();
            const QRectF& ratio = rects.at(i);
            const QRect inner(int(base.x() + base.width() * ratio.x()),
                              int(base.y() + base.height() * ratio.y()),
                              int(base.width() * ratio.width()),
                              int(base.height() * ratio.height()));
            insetRect = inner.marginsAdded(el->margins());
        }
        else if (placements.at(i) == ipBorderAligned)
        {
            const Qt::Alignment chosen = el->chosenAlignment(rect(), finalMinSize, alignments.at(i));
            if (chosen != alignments.at(i) && i < mElements.size() && mElements.at(i) == el)
                mInsetAlignment[i] = chosen;
            insetRect = qcp::detail::alignedIn(rect(), finalMinSize, chosen);
        }
        el->setOuterRect(insetRect);
    }
}

/* inherits documentation from base class */
int QCPLayoutInset::elementCount() const
{
    return mElements.size();
}

/* inherits documentation from base class */
QCPHandle<QCPLayoutElement> QCPLayoutInset::elementAt(int index) const
{
    return QCPHandle<QCPLayoutElement>(elementAtRaw(index));
}

QCPLayoutElement* QCPLayoutInset::elementAtRaw(int index) const
{
    if (index >= 0 && index < mElements.size())
        return mElements.at(index);
    return nullptr;
}

/* inherits documentation from base class */
QCPLayoutElement* QCPLayoutInset::detachAt(int index)
{
    QCPLayoutElement* el = mElements.at(index);
    mElements.removeAt(index);
    mInsetPlacement.removeAt(index);
    mInsetAlignment.removeAt(index);
    mInsetRect.removeAt(index);
    return el;
}

/*!
  The inset layout is sensitive to events only at areas where its (visible) child elements are
  sensitive. If the selectTest method of any of the child elements returns a positive number for \a
  pos, this method returns a value corresponding to 0.99 times the parent plot's selection
  tolerance. The inset layout is not selectable itself by default. So if \a onlySelectable is true,
  -1.0 is returned.

  See \ref QCPLayerable::selectTest for a general explanation of this virtual method.
*/
double QCPLayoutInset::selectTest(const QPointF& pos, bool onlySelectable,
                                  [[maybe_unused]] QVariant* details) const
{
    if (onlySelectable)
        return -1;

    // A child's selectTest is a user virtual: it may remove another inset, or delete the plot, so
    // the walk is a snapshot and the tolerance is read through a guarded pointer (see
    // qcp::detail::PassScope).
    const QPointer<QCustomPlot> plot(mParentPlot);
    const QList<QCPLayoutElement*> elements = mElements;
    for (QCPLayoutElement* el : elements)
    {
        // A plain delete frees at once: ask the live cells before reading one that may be gone.
        if (!el || (elements.constData() != mElements.constData() && !mElements.contains(el)))
            continue;
        if (qcp::detail::goingAway(el) || el->layout().get() != this)
            continue;
        // inset layout shall only return positive selectTest, if actually an inset object is at pos
        // else it would block the entire underlying QCPAxisRect with its surface.
        const double childDistance
            = el->realVisibility() ? el->selectTest(pos, onlySelectable) : -1;
        // Asked after every child, hit or miss: the plot may have gone with the call, and the next
        // turn would read this inset's own cells, which went with it.
        if (!plot)
            return -1;
        if (childDistance >= 0)
            return plot->selectionTolerance().px * 0.99;
    }
    return -1;
}

/*!
  Adds the specified \a element to the layout as an inset aligned at the border (\ref
  setInsetAlignment is initialized with \ref ipBorderAligned). The alignment is set to \a
  alignment.

  \a alignment is an or combination of the following alignment flags: Qt::AlignLeft,
  Qt::AlignHCenter, Qt::AlighRight, Qt::AlignTop, Qt::AlignVCenter, Qt::AlignBottom. Any other
  alignment flags will be ignored.

  A layout that has no plot refuses an element that still belongs to one: attach the layout to the
  plot first, then fill it. A refused \c unique_ptr is deleted, and so is the element it holds. The
  handle forms move an element that already sits in a layout, and leave a refused one where it is.

  \see addElement(QCPLayoutElement *element, const QRectF &rect)
*/
QCPHandle<QCPLayoutElement> QCPLayoutInset::addElement(std::unique_ptr<QCPLayoutElement> element,
                                                       Qt::Alignment alignment)
{
    const qcp::MisuseSite site(std::source_location::current());
    QCP_CHECK_OR_RETURN(element, "the pointer is empty", {});
    // Before the checks that read this layout's own state: a dying layout answers quietly, and so
    // does the layout of a plot that is being destroyed.
    if (refusesWhileDying() || qcp::detail::goingAway(mParentPlot))
        return {};
    // A refusal deletes the element the caller handed in: the library's free, not the caller's. The
    // parameter dies after the body's locals, so a refused one is reset here, under the bracket.
    const auto refuse = [&element](QCPHandle<QCPLayoutElement> answer)
    {
        const qcp::detail::LibraryFree libraryFree;
        element.reset();
        return answer;
    };
    QCPLayoutElement* const added = element.get();
    if (const char* refusal = handedInRefusal(added))
        QCP_CHECK_OR_RETURN(false, refusal, refuse({}));
    element.release(); // the layout owns it from here, before any slot can delete it
    // The scope covers the move and the adoption: the leave path and the layer change emit, and a
    // slot there may delete this inset, the element or the plot.
    const QCPEmissionScope scope;
    leavePreviousLayout(added);
    mElements.append(added);
    mInsetPlacement.append(ipBorderAligned);
    mInsetAlignment.append(alignment);
    mInsetRect.append(QRectF(0.6, 0.6, 0.4, 0.4));
    adoptElement(added);
    return QCPHandle<QCPLayoutElement>(added);
}

/*!
  Adds the specified \a element to the layout as an inset with free positioning/sizing (\ref
  setInsetAlignment is initialized with \ref ipFree). The position and size is set to \a
  rect.

  \a rect is given in fractions of the whole inset layout rect. So an inset with rect (0, 0, 1, 1)
  will span the entire layout. An inset with rect (0.6, 0.1, 0.35, 0.35) will be in the top right
  corner of the layout, with 35% width and height of the parent layout.

  A layout that has no plot refuses an element that still belongs to one: attach the layout to the
  plot first, then fill it. A refused \c unique_ptr is deleted, and so is the element it holds. The
  handle forms move an element that already sits in a layout, and leave a refused one where it is.

  \see addElement(QCPLayoutElement *element, Qt::Alignment alignment)
*/
QCPHandle<QCPLayoutElement> QCPLayoutInset::addElement(std::unique_ptr<QCPLayoutElement> element,
                                                       const QRectF& rect)
{
    const qcp::MisuseSite site(std::source_location::current());
    QCP_CHECK_OR_RETURN(element, "the pointer is empty", {});
    // Before the checks that read this layout's own state: a dying layout answers quietly, and so
    // does the layout of a plot that is being destroyed.
    if (refusesWhileDying() || qcp::detail::goingAway(mParentPlot))
        return {};
    // A refusal deletes the element the caller handed in: the library's free, not the caller's. The
    // parameter dies after the body's locals, so a refused one is reset here, under the bracket.
    const auto refuse = [&element](QCPHandle<QCPLayoutElement> answer)
    {
        const qcp::detail::LibraryFree libraryFree;
        element.reset();
        return answer;
    };
    QCPLayoutElement* const added = element.get();
    if (const char* refusal = handedInRefusal(added))
        QCP_CHECK_OR_RETURN(false, refusal, refuse({}));
    element.release(); // the layout owns it from here, before any slot can delete it
    // See the alignment form above: the scope covers the move and the adoption.
    const QCPEmissionScope scope;
    leavePreviousLayout(added);
    mElements.append(added);
    mInsetPlacement.append(ipFree);
    mInsetAlignment.append(Qt::AlignRight | Qt::AlignTop);
    mInsetRect.append(rect);
    adoptElement(added);
    return QCPHandle<QCPLayoutElement>(added);
}

/*! \overload

  Moves \a element into the inset, aligned at \a alignment. It must already belong to this plot,
  which means it sits in a layout of this plot or it is the plot's legend: anything else is handed
  over with a unique_ptr. A dead handle, an empty one and an element that holds this inset are each
  one misuse report, and nothing moves.

  \see addElement(QCPLayoutElement *element, const QRectF &rect)
*/
QCPHandle<QCPLayoutElement> QCPLayoutInset::addElement(
    const QCPHandle<QCPLayoutElement>& element, Qt::Alignment alignment)
{
    const qcp::MisuseSite site(std::source_location::current());
    QCPLayoutElement* const moved = movedElement(element);
    if (!moved)
        return {};
    // The scope covers the move: the element's leave path and its adoption emit, and a slot there
    // must not run before the element is in this inset's lists.
    const QCPEmissionScope scope;
    leavePreviousLayout(moved);
    mElements.append(moved);
    mInsetPlacement.append(ipBorderAligned);
    mInsetAlignment.append(alignment);
    mInsetRect.append(QRectF(0.6, 0.6, 0.4, 0.4));
    adoptElement(moved);
    return QCPHandle<QCPLayoutElement>(moved);
}

/*! \overload

  Moves \a element into the inset, positioned and sized by \a rect, which is given in fractions of
  the whole inset layout rect. The element must already belong to this plot, which means it sits in
  a layout of this plot or it is the plot's legend: anything else is handed over with a
  unique_ptr.

  \see addElement(QCPLayoutElement *element, Qt::Alignment alignment)
*/
QCPHandle<QCPLayoutElement> QCPLayoutInset::addElement(const QCPHandle<QCPLayoutElement>& element,
                                                       const QRectF& rect)
{
    const qcp::MisuseSite site(std::source_location::current());
    QCPLayoutElement* const moved = movedElement(element);
    if (!moved)
        return {};
    // See the alignment form above: the scope covers the move.
    const QCPEmissionScope scope;
    leavePreviousLayout(moved);
    mElements.append(moved);
    mInsetPlacement.append(ipFree);
    mInsetAlignment.append(Qt::AlignRight | Qt::AlignTop);
    mInsetRect.append(rect);
    adoptElement(moved);
    return QCPHandle<QCPLayoutElement>(moved);
}
