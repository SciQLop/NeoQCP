#include "alignment-group.h"

#include <algorithm>
#include <climits>

#include "core.h"
#include "misuse.h"

namespace
{
//! The outer rect edge of \a element on \a side, in its window's pixels.
int windowEdge(const QCPLayoutElement* element, QCP::MarginSide side)
{
    const QCustomPlot* plot = element->parentPlot();
    const QPoint origin = plot->mapTo(plot->window(), QPoint(0, 0));
    const QRect outer = element->outerRect();
    switch (side)
    {
    case QCP::msLeft:
        return origin.x() + outer.left();
    case QCP::msRight:
        return origin.x() + outer.right();
    case QCP::msTop:
        return origin.y() + outer.top();
    default:
        return origin.y() + outer.bottom();
    }
}

bool inward(QCP::MarginSide side)
{
    return side == QCP::msLeft || side == QCP::msTop;
}

constexpr QCP::MarginSide everySide[] = { QCP::msLeft, QCP::msRight, QCP::msTop, QCP::msBottom };

// A hidden inset is not laid out: its rect is the one it had when it was last shown.
bool isShown(const QCPLayerable* part)
{
    for (; part; part = part->parentLayerable().get())
        if (!part->visible())
            return false;
    return true;
}

bool laidOut(const QCPLayoutElement* element)
{
    return element && element->layout() && element->parentPlot()
        && !element->outerRect().isEmpty() && isShown(element);
}

// Recorded for a member that had no geometry yet: any edge it gets later counts as a move.
constexpr int notLaidOut = INT_MIN;
} // namespace

QCPAlignmentGroup::QCPAlignmentGroup(QCP::MarginSides sides) : mSides(sides) { }

// Deleted by hand while members remain: they lay their freed sides out on their own.
QCPAlignmentGroup::~QCPAlignmentGroup()
{
    beginTeardown(this);
    invalidate();
}

bool QCPAlignmentGroup::eligible(const QCPLayoutElement* element)
{
    if (!element || !element->layout())
        return false;
    const QCustomPlot* plot = element->parentPlot();
    // Hiding a widget keeps its geometry, so the plot itself must still be shown; a member whose
    // outer rect is empty has not been laid out yet and would drag the shared edge elsewhere.
    return plot && plot->isVisible() && !element->outerRect().isEmpty() && isShown(element);
}

bool QCPAlignmentGroup::comparable(const QCPLayoutElement* asker, const QCPLayoutElement* member)
{
    if (!laidOut(member))
        return false;
    // The plot being laid out has its geometry even before it is shown; another plot's edge means
    // something only while both are on screen, in window coordinates.
    const QCustomPlot* own = asker->parentPlot();
    const QCustomPlot* plot = member->parentPlot();
    return plot == own || (plot->isVisible() && own->isVisible());
}

QList<QCPLayoutElement*> QCPAlignmentGroup::liveMembers() const
{
    QList<QCPLayoutElement*> live;
    for (const Member& member : mMembers)
        if (member.element)
            live.append(member.element);
    return live;
}

QList<QCPAlignmentGroup::Member>::iterator
QCPAlignmentGroup::findMember(const QCPLayoutElement* element)
{
    return std::find_if(mMembers.begin(), mMembers.end(),
                        [element](const Member& member) { return member.element == element; });
}

QPointer<QCPAlignmentGroup>
QCPAlignmentGroup::create(const QList<QCPHandle<QCPLayoutElement>>& members, QCP::MarginSides sides)
{
    QCP_CHECK_OR_RETURN(!members.isEmpty(), "an alignment group needs at least one member", {});
    QCP_CHECK_OR_RETURN(sides & (QCP::msLeft | QCP::msRight | QCP::msTop | QCP::msBottom),
                        "an alignment group aligns at least one side", {});
    // The plot a member needs is asked before any member joins: a live one without a plot is
    // reported here, and the group it would have left keeps every member that could join. A member
    // of a plot that is going away is skipped like one already leaving: the plot is taking its
    // elements, so a group made now would hold one only to lose it.
    for (const QCPHandle<QCPLayoutElement>& member : members)
    {
        if (member.state() == qcp::HandleState::GoingAway)
            continue;
        QCPLayoutElement* const target
            = member.read("an alignment group's members need a plot", "an element handle is dead")
                  .live();
        if (!target)
            return { };
        if (qcp::detail::goingAway(target->parentPlot().get()))
            continue;
        QCP_CHECK_OR_RETURN(target->parentPlot(),
                            "an alignment group's members need a plot", {});
    }
    QPointer<QCPAlignmentGroup> group(new QCPAlignmentGroup(sides));
    for (const QCPHandle<QCPLayoutElement>& member : members)
    {
        // add() emits membersChanged: a slot reached there may delete the group.
        if (!group)
            return { };
        group->add(member);
    }
    if (!group)
        return { };
    // Every member was refused because its own teardown had started. A group with no member only
    // frees itself from leave(), which nothing calls, so it would leak: hand out no group instead.
    if (group->mMembers.isEmpty())
    {
        delete group.data();
        return { };
    }
    return group;
}

void QCPAlignmentGroup::add(const QCPHandle<QCPLayoutElement>& element)
{
    QCPLayoutElement* const moving
        = element.read("no element given", "the element handle is dead").live();
    if (!moving)
        return;
    // A member whose destructor started is leaving every group it holds: it joins none again, and
    // nothing is reported, as a removal asked for during teardown. The group's own teardown is
    // answered the same way, so neither end takes the other. A live member of a dying plot is
    // answered quietly too: that plot is taking its elements, so a group made now would hold one
    // only to lose it.
    if (qcp::detail::goingAway(this) || qcp::detail::goingAway(moving->parentPlot().get()))
        return;
    QCP_CHECK_OR_RETURN(moving->parentPlot(), "an alignment group's members need a plot", );
    // A leave() in the loop emits: a slot there may delete this group, or the plot, and everything
    // this call reads afterwards: the guarded pointers answer for that.
    const QPointer<QCPAlignmentGroup> alive(this);
    const QPointer<QCustomPlot> plot(moving->parentPlot().get());
    // A leave() below signals, and a slot may delete the element as well as this group: nothing is
    // read or written on it after an emission, the snapshot of the element is what says so.
    const QPointer<QCPLayoutElement> movingGuard(moving);
    for (QCP::MarginSide side : everySide)
    {
        if (!alive || !plot || !movingGuard)
            return;
        if (!mSides.testFlag(side))
            continue;
        QCPAlignmentGroup* previous
            = moving->mAlignmentGroups[QCPLayoutElement::alignmentSlot(side)];
        if (previous && previous != this)
            previous->leave(moving, side);
    }
    if (!alive || !plot || !movingGuard)
        return;
    QCPLayoutElement* const target = moving;
    auto member = findMember(target);
    if (member == mMembers.end())
        member = mMembers.insert(mMembers.end(), Member { target, QCP::msNone });
    else if ((member->sides & mSides) == mSides)
        return;
    member->sides = mSides;
    for (QCP::MarginSide side : everySide)
        if (mSides.testFlag(side))
            target->mAlignmentGroups[QCPLayoutElement::alignmentSlot(side)] = this;
    plot->watchAncestors();
    invalidate();
    qcpEmit(this, plot.data(), &QCPAlignmentGroup::membersChanged);
}

void QCPAlignmentGroup::remove(const QCPHandle<QCPLayoutElement>& element)
{
    QCPLayoutElement* const target
        = element.read("no element given", "the element handle is dead").live();
    if (!target)
        return;
    leave(target, QCP::msAll);
}

void QCPAlignmentGroup::leave(QCPLayoutElement* element, QCP::MarginSides sides)
{
    const auto member = findMember(element);
    if (!element || member == mMembers.end() || !(member->sides & sides))
        return;
    const QCP::MarginSides leaving = member->sides & sides;
    member->sides &= ~sides;
    for (QCP::MarginSide side : everySide)
        if (leaving.testFlag(side))
            element->mAlignmentGroups[QCPLayoutElement::alignmentSlot(side)] = nullptr;
    QCustomPlot* plot = element->parentPlot();
    if (member->sides == QCP::msNone)
    {
        mMembers.erase(member);
        mUsedEdges.remove(element);
    }
    if (plot)
        plot->watchAncestors();
    invalidate();
    // The emission runs a slot that may delete this group, or the plot: neither member is read
    // after it, only the guarded pointers.
    const QPointer<QCPAlignmentGroup> alive(this);
    const QPointer<QCustomPlot> plotGuard(plot);
    qcpEmit(this, plot, &QCPAlignmentGroup::membersChanged);
    if (!alive)
        return;
    if (mMembers.isEmpty())
    {
        // A plot being torn down may never run the event loop again: waiting for a deferred
        // delete would leak the group for the life of the process.
        if (qcp::detail::goingAway(plotGuard.data()))
            delete this;
        else
            deleteLater();
    }
}

QList<QCPHandle<QCPLayoutElement>> QCPAlignmentGroup::elements() const
{
    QList<QCPHandle<QCPLayoutElement>> result;
    const QList<QCPLayoutElement*> members = liveMembers();
    result.reserve(members.size());
    for (QCPLayoutElement* member : members)
        result.append(QCPHandle<QCPLayoutElement>(member));
    return result;
}

// simplify: every member asks for the shared edge and this recomputes each member's requirement,
// so a pass costs O(n^2) calculateAutoMargin calls. Compute the shared edge once per pass when a
// profile shows it.
int QCPAlignmentGroup::marginFor(QCPLayoutElement* element, QCP::MarginSide side)
{
    if (!element)
        return 0;
    const auto self = findMember(element);
    if (self == mMembers.end() || !self->sides.testFlag(side)
        || !element->autoMargins().testFlag(side))
        return element->calculateAutoMargin(side);
    if (!laidOut(element))
    {
        // The first pass has no edge to compare; the one that gives it an edge runs again.
        mUsedEdges[element][side] = notLaidOut;
        return element->calculateAutoMargin(side);
    }

    QList<QCPLayoutElement*> peers;
    for (const Member& member : mMembers)
        if (member.sides.testFlag(side) && comparable(element, member.element)
            && member.element->autoMargins().testFlag(side))
            peers.append(member.element);

    const bool growsInward = inward(side);
    int shared = growsInward ? INT_MIN : INT_MAX;
    int own = 0;
    for (QCPLayoutElement* member : peers)
    {
        const int edge = windowEdge(member, side);
        const int need = qMax(member->calculateAutoMargin(side),
                              QCP::getMarginValue(member->minimumMargins(), side));
        const int requirement = growsInward ? edge + need : edge - need;
        shared = growsInward ? qMax(shared, requirement) : qMin(shared, requirement);
        if (member == element)
            own = edge;
    }
    mUsedEdges[element][side] = own;
    // A hidden plot's member saw its own plot's members only: its shared edge is not the group's,
    // and those members are laid out in this very pass anyway.
    if (element->parentPlot()->isVisible() && mLastEdge.value(side, INT_MIN) != shared)
    {
        mLastEdge[side] = shared;
        for (QCPLayoutElement* member : peers)
            if (member != element)
                member->markLayoutAppearanceDirty();
    }
    return growsInward ? shared - own : own - shared;
}

bool QCPAlignmentGroup::edgeMoved(const QCPLayoutElement* element) const
{
    const auto used = mUsedEdges.constFind(element);
    if (used == mUsedEdges.constEnd() || !laidOut(element))
        return false;
    // The record of a side outlives its part in the group (a margin switched to manual keeps it
    // until the next invalidate): only a side the element still aligns can be unsettled.
    const QCP::MarginSides aligned = alignedSides(element);
    for (auto it = used->constBegin(); it != used->constEnd(); ++it)
        if (aligned.testFlag(it.key()) && windowEdge(element, it.key()) != it.value())
            return true;
    return false;
}

QCP::MarginSides QCPAlignmentGroup::alignedSides(const QCPLayoutElement* element) const
{
    const auto member
        = std::find_if(mMembers.cbegin(), mMembers.cend(),
                       [element](const Member& candidate) { return candidate.element == element; });
    return member == mMembers.cend() ? QCP::msNone : member->sides & element->autoMargins();
}

void QCPAlignmentGroup::invalidate()
{
    mLastEdge.clear();
    mUsedEdges.clear();
    for (QCPLayoutElement* member : liveMembers())
        if (eligible(member))
            member->markLayoutAppearanceDirty();
}

/*! \internal

  Marks every member's layout dirty without forgetting the shared edges: a member that was hidden
  or shown changes the requirements, and the next pass tells whether the shared edge moved.
*/
void QCPAlignmentGroup::relayoutMembers()
{
    for (QCPLayoutElement* member : liveMembers())
        member->markLayoutAppearanceDirty();
}
