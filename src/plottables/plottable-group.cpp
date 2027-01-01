#include "plottable-group.h"
#include "plottable.h"
#include "plottable-graph.h"
#include "../core.h"
#include "../layer.h"
#include "../painting/painter.h"
#include "../axis/labelrenderer.h"
#include "../misuse.h"
#include <QScopedValueRollback>
#include <algorithm>

namespace
{
// Same dimming as a hidden plottable's row in SciQLopPlots.
constexpr int kHiddenRowAlpha = 90;

bool isShown(const QCPPlottable* plottable)
{
    if (!plottable->visible())
        return false;
    auto* graph = qobject_cast<const QCPGraph*>(plottable);
    // A graph with no data yet has no component the user could have hidden: it is shown.
    if (!graph || graph->componentCount() == 0)
        return true;
    for (int i = 0; i < graph->componentCount(); ++i)
        if (graph->component(i).visible)
            return true;
    return false;
}

// A graph is shown when visible with a visible component, or none yet (see isShown), so showing or hiding
// it as a group member sets its components too.
void setShown(const QPointer<QCPPlottable>& plottable, bool shown)
{
    plottable->setVisible(shown);
    if (auto* graph = qobject_cast<QCPGraph*>(plottable.data()))
        for (int i = 0; graph && i < graph->componentCount(); ++i)
            graph->setComponentVisible(i, shown);
}
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPPlottableGroup
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \fn void QCPPlottableGroup::nameChanged(const QString& name)

  This signal is emitted when \ref name changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPPlottableGroup::visibleChanged(bool visible)

  This signal is emitted when \ref visible changes, after the plot delivers its deferred
  signals.
*/

QCPPlottableGroup::QCPPlottableGroup(QCustomPlot* parentPlot, const QString& name)
        : QObject(parentPlot), mParentPlot(parentPlot), mName(name)
{
    const QScopedValueRollback internally(qcp::detail::connectingInternally(), true);
    connect(mParentPlot, &QCustomPlot::legendDoubleClick, this,
            [this](const QCPHandle<QCPLegend>&, const QCPHandle<QCPLegendItem>& item, QMouseEvent*)
            {
                if (item && item.get() == mLegendRow)
                    qcpEmit(this, mParentPlot, &QCPPlottableGroup::doubleClicked);
            });
}

QCPPlottableGroup::~QCPPlottableGroup()
{
    beginTeardown(this);
    // A group on its way out takes its leave itself: its destructor and removePlottableGroup() run
    // the same path.
    leaveThePlot();
}

/*! \internal

  Takes the group out of the plot and out of its members, without freeing it: it is marked retired
  first (a slot the detach runs must find it gone), it is unparented before its row goes (a slot
  that deletes the plot must not free the group as its child, mid-leave), its row goes, and every
  member that stays gets its own row back.
*/
std::unique_ptr<QCPPlottableGroup> QCPPlottableGroup::takeGroup()
{
    qcp::detail::markRetired(*this);
    // Held before the leave path clears it: the removal is announced by the plot, like every other,
    // and the take's scope keeps that plot alive for the emission below.
    const QPointer<QCustomPlot> plot(mParentPlot);
    setParent(nullptr);
    leaveThePlot();
    if (plot && !qcp::detail::goingAway(plot.data()))
        qcpEmit(plot.data(), plot.data(), &QCustomPlot::plottableGroupRemoved, this);
    return std::unique_ptr<QCPPlottableGroup>(this);
}

void QCPPlottableGroup::leaveThePlot()
{
    // The row below reaches a slot that may delete the plot: a guarded pointer is what tells, and
    // the group is no layerable, so it keeps its own (see QCPLayerable::forgetGonePlot). It is
    // already unparented here, either by beginTeardown() or by takeGroup(): the plot's teardown
    // cannot free it under this leave.
    const QPointer<QCustomPlot> plot(mParentPlot);
    if (mParentPlot)
        mParentPlot->mPlottableGroups.removeOne(this);
    if (mLegendRow && plot && mLegendRow->parentLegend())
        mLegendRow->parentLegend()->removeItem(QCPHandle<QCPLegendItem>(mLegendRow.data()));
    // The row's destroyed() reaches a slot while this runs, and that slot may delete the plot: the
    // members went with it, so none of them is left to detach.
    if (!plot)
    {
        mParentPlot = nullptr;
        setParent(nullptr);
        return;
    }
    // A detach re-wraps the members' legend rows, and a slot there may delete a member listed after
    // this one: the guarded snapshot answers, not the raw list.
    for (const QPointer<QCPPlottable>& member : qcp::guarded(membersRaw()))
        if (member)
            detach(member.data(), true);
    mParentPlot = nullptr;
    setParent(nullptr);
}

void QCPPlottableGroup::setName(const QString& name)
{
    const QCPEmissionScope scope;
    if (name == mName)
        return;
    markRowDirty(); // the only surface a group draws: its legend row
    mName = name;
    markRowDirty();
    qcpEmit(this, mParentPlot, &QCPPlottableGroup::nameChanged, mName);
}

QList<QCPPlottable*> QCPPlottableGroup::membersRaw() const
{
    QList<QCPPlottable*> live;
    for (const auto& member : mMembers)
        if (member)
            live.append(member);
    return live;
}

QList<QCPPlottableOps<QCPPlottable>> QCPPlottableGroup::members() const
{
    QList<QCPPlottableOps<QCPPlottable>> live;
    for (QCPPlottable* member : membersRaw())
        live.append(QCPPlottableOps<QCPPlottable>(member));
    return live;
}

QCPHandle<QCustomPlot> QCPPlottableGroup::parentPlot() const
{
    return QCPHandle<QCustomPlot>(mParentPlot);
}

QCPPlottableGroupOps<QCPPlottableGroup> QCPPlottableGroupLegendItem::group() const
{
    return QCPPlottableGroupOps<QCPPlottableGroup>(mGroup.data());
}

QCPPlottableGroupOps<QCPPlottableGroup> QCPPlottable::group() const
{
    return QCPPlottableGroupOps<QCPPlottableGroup>(mGroup);
}

void QCPPlottableGroup::addMember(const QCPHandle<QCPPlottable>& member)
{
    QCPPlottable* const plottable
        = member.read("no plottable given", "the plottable handle is dead").live();
    if (!plottable)
        return;
    // A group whose destructor started detaches its members and is about to be freed: it takes no
    // new one, and the call answers quietly.
    if (qcp::detail::goingAway(this))
        return;
    QCP_CHECK_OR_RETURN(plottable->parentPlot().get() == mParentPlot,
                        "the plottable is in another plot");
    if (plottable->mGroup == this)
        return;
    // Taken over before anyone is told: a membersChanged slot may remove the plottable or delete
    // a group, so every signal waits until the state is consistent, and is guarded.
    QPointer<QCPPlottableGroup> previous = plottable->mGroup;
    if (previous)
        previous->detach(plottable, false); // still out of the legend; its row-on-leave stays
    else
    {
        // Asked before the row goes, so a later restore knows to give it back.
        QCPLegend* const home = plottable->homeLegend();
        plottable->mRowOnLeave = home && home->hasItemWithPlottable(QCPHandle<QCPPlottable>(plottable));
        plottable->removeFromLegend();
    }
    plottable->mGroup = this;
    mMembers.append(plottable);
    const auto shownChanged = [this]
    {
        markRowDirty();
        noteVisibility();
    };
    connect(plottable, &QCPLayerable::visibleChanged, this, shownChanged);
    connect(plottable, &QCPPlottable::visuallyBusyChanged, this,
            &QCPPlottableGroup::markRowDirty);
    if (auto* graph = qobject_cast<QCPGraph*>(plottable))
        connect(graph, &QCPGraph::componentVisibilityChanged, this, shownChanged);
    updateLegendRow();

    // Two groups are told, and a slot may delete either: deliver at the outermost call.
    const QCPEmissionScope scope;
    if (previous)
    {
        previous->updateLegendRow();
        qcpEmit(previous.data(), mParentPlot, &QCPPlottableGroup::membersChanged);
        previous->noteVisibility();
    }
    qcpEmit(this, mParentPlot, &QCPPlottableGroup::membersChanged);
    noteVisibility();
}

void QCPPlottableGroup::removeMember(const QCPHandle<QCPPlottable>& member)
{
    QCPPlottable* const plottable
        = member.read("no plottable given", "the plottable handle is dead").live();
    if (!plottable)
        return;
    QCP_CHECK_OR_RETURN(plottable->mGroup == this, "the plottable is not a member of this group");
    detach(plottable, true);
    memberLeft();
}

/*! \internal

  What follows a member leaving, by removeMember or by the plot (take, removal, delete): the
  legend row, membersChanged, and visibleChanged when the last shown member left. Two signals: a
  slot of the first may delete this group.
*/
void QCPPlottableGroup::memberLeft()
{
    const QCPEmissionScope scope;
    updateLegendRow();
    qcpEmit(this, mParentPlot, &QCPPlottableGroup::membersChanged);
    noteVisibility();
}

/*! \internal
  \a restoreRow is false when the plottable is about to be deleted: no point making it a row.
*/
void QCPPlottableGroup::detach(QCPPlottable* plottable, bool restoreRow)
{
    disconnect(plottable, nullptr, this, nullptr);
    mMembers.removeAll(plottable);
    plottable->mGroup = nullptr;
    // A legend that is going away takes no new row, and that refusal is the answer rather than a
    // misuse: addToLegend says so quietly, so the restore asks it and reports nothing of its own.
    if (restoreRow && plottable->mRowOnLeave && plottable->homeLegend())
        plottable->addToLegend();
}

bool QCPPlottableGroup::visible() const
{
    const auto live = membersRaw();
    return std::any_of(live.cbegin(), live.cend(), isShown);
}

void QCPPlottableGroup::setVisible(bool visible)
{
    // The members' signals, and this group's relayed from them, wait for the loop: a slot may
    // delete a member, this group or the plot.
    const QCPEmissionScope scope;
    markRowDirty();
    for (QCPPlottable* member : membersRaw())
        setShown(member, visible);
    markRowDirty();
    noteVisibility();
}

void QCPPlottableGroup::noteVisibility()
{
    const bool shown = visible();
    if (shown == mShown)
        return;
    mShown = shown;
    qcpEmit(this, mParentPlot, &QCPPlottableGroup::visibleChanged, shown);
}

void QCPPlottableGroup::updateLegendRow()
{
    // A group on its way out makes no row, and says nothing: its members leave one by one in its
    // destructor, and a member's removal reaching here would leave a row nothing owns. Quiet, as
    // every teardown refusal is.
    if (qcp::detail::goingAway(this) || !mParentPlot)
        return;
    // The legend of its first member: the members may be in several rects.
    const auto members = membersRaw();
    QCPLegend* const legend = members.isEmpty() ? nullptr : members.first()->homeLegend();
    QCPLegend* const before = mLegendRow ? mLegendRow->parentLegend().get() : nullptr;
    const bool wantsRow = legend;
    if (before && legend && before != legend)
    {
        before->removeItem(QCPHandle<QCPLegendItem>(mLegendRow.data()));
        mLegendRow = nullptr;
    }
    if (wantsRow && !mLegendRow)
    {
        auto row = std::make_unique<QCPPlottableGroupLegendItem>(legend, this);
        mLegendRow = row.get();
        legend->addItem(std::move(row));
    }
    else if (!wantsRow && before)
    {
        before->removeItem(QCPHandle<QCPLegendItem>(mLegendRow.data()));
        // The row left the legend at once and is freed later: the group names it no more, or a row
        // nothing shows would keep a member from making a new one.
        mLegendRow = nullptr;
    }
    else
        markRowDirty();
}

void QCPPlottableGroup::markRowDirty()
{
    if (mLegendRow && mLegendRow->layer())
        mLegendRow->layer()->markDirty();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPPlottableGroupLegendItem
////////////////////////////////////////////////////////////////////////////////////////////////////

QCPPlottableGroupLegendItem::QCPPlottableGroupLegendItem(QCPLegend* parent,
                                                         QCPPlottableGroup* group)
        : QCPLegendItem(parent), mGroup(group)
{
    setAntialiased(false);
}

QCPPlottable* QCPPlottableGroupLegendItem::iconMember() const
{
    if (!mGroup)
        return nullptr;
    const auto live = mGroup->membersRaw();
    auto shown = std::find_if(live.cbegin(), live.cend(), ::isShown);
    if (shown != live.cend())
        return *shown;
    return live.isEmpty() ? nullptr : live.first();
}

QCPPlottable* QCPPlottableGroupLegendItem::busyMember() const
{
    if (!mGroup)
        return nullptr;
    const auto live = mGroup->membersRaw();
    auto busy = std::find_if(live.cbegin(), live.cend(),
                             [](const QCPPlottable* p) { return p->visuallyBusy(); });
    return busy == live.cend() ? nullptr : *busy;
}

QString QCPPlottableGroupLegendItem::rowText(bool withBusySymbol) const
{
    if (!mGroup)
        return {};
    if (withBusySymbol)
        if (auto* busy = busyMember())
            if (const QString symbol = busy->effectiveBusyIndicatorSymbol(); !symbol.isEmpty())
                return symbol + QStringLiteral(" ") + mGroup->name();
    return mGroup->name();
}

QColor QCPPlottableGroupLegendItem::effectiveTextColor() const
{
    QColor color = mSelected ? mSelectedTextColor : mTextColor;
    if (mGroup && !mGroup->visible())
        color.setAlpha(kHiddenRowAlpha);
    return color;
}

void QCPPlottableGroupLegendItem::draw(QCPPainter* painter)
{
    QCPPlottable* icon = iconMember();
    if (!icon)
        return;

    const bool showBusy = busyMember() && !painter->modes().testFlag(QCPPainter::pmVectorized);
    const bool hidden = !mGroup->visible();
    const QString text = rowText(showBusy);

    painter->setFont(mSelected ? mSelectedFont : mFont);
    painter->setPen(QPen(effectiveTextColor()));
    const QSize iconSize = legendIconSize();

    const std::shared_ptr<QCPLabelRenderer> renderer = QCPLabelRenderer::defaultRenderer();
    const QSize textSize = QCPLabelRenderer::measureWith(renderer.get(), painter->font(), text);
    const QRect iconRect(mRect.topLeft(), iconSize);
    const int textHeight = qMax(textSize.height(), iconSize.height());
    QCPLabelRenderer::drawWith(
        renderer.get(), painter,
        QRect(mRect.x() + iconSize.width() + legendIconTextPadding(), mRect.y(),
              textSize.width(), textHeight),
        painter->font(), painter->pen().color(), text,
        Qt::TextDontClip | Qt::AlignLeft | Qt::AlignVCenter);
    if (iconSize.isEmpty())
        return;

    painter->save();
    painter->setClipRect(iconRect, Qt::IntersectClip);
    if (hidden)
        painter->setOpacity(kHiddenRowAlpha / 255.0);
    else if (showBusy)
        painter->setOpacity(busyMember()->effectiveBusyFadeAlpha());
    icon->drawLegendIcon(painter, iconRect);
    painter->restore();

    const QPen border = legendIconBorderPen();
    if (border.style() != Qt::NoPen)
    {
        painter->setPen(border);
        painter->setBrush(Qt::NoBrush);
        const int halfPen = qCeil(painter->pen().widthF() * 0.5) + 1;
        painter->setClipRect(mOuterRect.adjusted(-halfPen, -halfPen, halfPen, halfPen));
        painter->drawRect(iconRect);
    }
}

QSize QCPPlottableGroupLegendItem::minimumOuterSizeHint() const
{
    if (!iconMember())
        return {};
    const QSize iconSize = legendIconSize();
    const QSize textSize = QCPLabelRenderer::measureWith(
        QCPLabelRenderer::defaultRenderer().get(), mSelected ? mSelectedFont : mFont, rowText());
    return { iconSize.width() + legendIconTextPadding() + textSize.width()
                 + mMargins.left() + mMargins.right(),
             qMax(textSize.height(), iconSize.height()) + mMargins.top() + mMargins.bottom() };
}

void QCPPlottableGroupLegendItem::toggleAt(const QPointF&)
{
    if (mGroup)
        mGroup->setVisible(!mGroup->visible());
}
