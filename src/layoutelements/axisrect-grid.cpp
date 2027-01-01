#include "axisrect-grid.h"

#include "../alignment-group.h"
#include "../construct.h" // QCPAxisRect::add()
#include "../core.h"
#include "../items/item-line.h"
#include "../items/item.h"
#include "../layout.h"
#include "../misuse.h"
#include "../plottables/plottable.h"

#include "layoutelement-axisrect.h"
#include "layoutelement-legend.h"

#include <algorithm>
#include <optional>
#include <utility>
#include <cmath>

namespace
{
//! True when every factor can reach the layout: a non-positive or NaN one must not.
bool usableStretch(const QList<double>& factors)
{
    for (const double factor : factors)
        if (!std::isfinite(factor) || factor <= 0.0)
            return false;
    return true;
}

//! A grid is built from axis rects only: a title row or a nested layout is refused.
bool gridCellsAreRects(QCPLayoutGrid& layout)
{
    for (int row = 0; row < layout.rowCount(); ++row)
        for (int column = 0; column < layout.columnCount(); ++column)
        {
            if (!layout.hasElement(row, column))
                continue;
            if (!qobject_cast<QCPAxisRect*>(layout.element(row, column).get()))
                return false;
        }
    return true;
}

//! Held while applyAxisRectGrid walks the layout: a slot that re-enters finds it set.
class RunningGuard
{
public:
    RunningGuard(QCustomPlot* plot, bool& flag)
        : mPlot(plot)
        , mFlag(flag)
    {
        mFlag = true;
    }
    // A slot may delete the plot mid-walk; the flag then lives in freed memory, so it is only
    // written while the plot is still there.
    ~RunningGuard()
    {
        if (mPlot)
            mFlag = false;
    }
    RunningGuard(const RunningGuard&) = delete;
    RunningGuard& operator=(const RunningGuard&) = delete;

private:
    QPointer<QCustomPlot> mPlot;
    bool& mFlag;
};

void dissolveGroup(const QPointer<QCPAlignmentGroup>& group)
{
    if (!group)
        return;
    const QList<QCPHandle<QCPLayoutElement>> members = group->elements();
    for (const QCPHandle<QCPLayoutElement>& member : members)
        if (member)
            group->remove(member);
}

QList<QCPHandle<QCPLayoutElement>> gridColumn(QCPLayoutGrid& layout, int column, int rows)
{
    QList<QCPHandle<QCPLayoutElement>> members;
    members.reserve(rows);
    for (int row = 0; row < rows; ++row)
        members.append(layout.element(row, column));
    return members;
}

QList<QCPHandle<QCPLayoutElement>> gridRow(QCPLayoutGrid& layout, int row, int columns)
{
    QList<QCPHandle<QCPLayoutElement>> members;
    members.reserve(columns);
    for (int column = 0; column < columns; ++column)
        members.append(layout.element(row, column));
    return members;
}

// Undoes the shares a previous call made: the grid's followers leave their sources, the axes
// the share handed over return to the source they had (a full axes box's top axis, say), and the
// tick labels the grid hid show again (even if the user set them while shared: the grid cannot
// tell). A label the user hid before the share stays hidden, and an axis the user relinked since
// is theirs: the grid leaves it as it is.
void unshare(QList<QCPAxisRectGridState::Share>& shares)
{
    QList<QCPAxisRectGridState::Share> records = shares;
    shares.clear();
    records.removeIf([](const QCPAxisRectGridState::Share& record)
                     { return !record.follower || record.follower->linkSource().get() != record.sharedSource; });
    for (const auto& record : records)
        if (record.follower)
            record.follower->unlink();
    for (const auto& record : records)
    {
        if (!record.follower)
            continue;
        if (record.originalSource)
            record.follower->linkTo(QCPHandle<QCPAxis>(record.originalSource));
        if (record.hidLabels)
            record.follower->setTickLabels(true);
    }
}

// The (follower, source) pairs the options ask for. A cell this call has not built yet gives a null
// axis: it will be a fresh one, with no link to check. A rect without the axis gives no pair.
QList<std::pair<QCPAxis*, QCPAxis*>> plannedShares(QCPLayoutGrid& layout, int rows, int columns,
                                                   const QCPAxisRectGridOptions& options)
{
    using Pick = QCPAxis* (*)(QCPAxisRect*);
    const auto axis = [&](int row, int column, Pick pick) -> std::optional<QCPAxis*>
    {
        if (row >= layout.rowCount() || column >= layout.columnCount())
            return nullptr;
        auto* rect = qobject_cast<QCPAxisRect*>(layout.element(row, column).get());
        if (!rect)
            return nullptr;
        if (QCPAxis* found = pick(rect))
            return found;
        return std::nullopt;
    };
    const Pick x = [](QCPAxisRect* rect) { return rect->xAxis().get(); };
    const Pick y = [](QCPAxisRect* rect) { return rect->yAxis().get(); };
    QList<std::pair<QCPAxis*, QCPAxis*>> pairs;
    const auto plan = [&](std::optional<QCPAxis*> follower, std::optional<QCPAxis*> source)
    {
        if (follower && source)
            pairs.append(std::pair { *follower, *source });
    };
    if (options.shareX)
        for (int column = 0; column < columns; ++column)
            for (int row = 0; row < rows - 1; ++row)
                plan(axis(row, column, x), axis(rows - 1, column, x));
    if (options.shareY)
        for (int row = 0; row < rows; ++row)
            for (int column = 1; column < columns; ++column)
                plan(axis(row, column, y), axis(row, 0, y));
    return pairs;
}

// Whether every planned share can be an identity link: no axis taking part follows or drives a
// link through functions (a top axis in other units, say), which a share would break, and no source
// already follows the axis that would follow it.
bool sharesAreLinkable(const QList<std::pair<QCPAxis*, QCPAxis*>>& pairs)
{
    const auto mapped = [](const QCPAxisBase* axis)
    { return axis->linkSource().get() && !axis->isIdentityFollower(); };
    const auto drivesMapped = [](const QCPAxisBase* axis)
    {
        const auto users = axis->linkedFollowers();
        return std::any_of(users.cbegin(), users.cend(),
                           [](const QCPHandle<QCPAxisBase>& user)
                           { return !user->isIdentityFollower(); });
    };
    return std::none_of(pairs.cbegin(), pairs.cend(),
                        [&](const auto& pair)
                        {
                            const auto [follower, source] = pair;
                            // A source that follows its own follower would turn the link round.
                            const bool reversed = follower && source && source->isIdentityFollower()
                                && source->linkSource().get() == follower;
                            return (follower && (mapped(follower) || drivesMapped(follower)))
                                || (source && mapped(source)) || reversed;
                        });
}

// Shares the planned pairs: records what unsharing restores first, for every axis taking part,
// before any link moves (the identity followers a follower drives are handed to its source),
// then links and hides the followers' tick labels.
void shareAxes(QCPLayoutGrid& layout, int rows, int columns, const QCPAxisRectGridOptions& options,
               QList<QCPAxisRectGridState::Share>& shares)
{
    QList<std::pair<QCPAxis*, QCPAxis*>> pairs = plannedShares(layout, rows, columns, options);
    pairs.removeIf([](const auto& pair) { return !pair.first || !pair.second; }); // every cell is built now
    const auto recorded = [&](const QCPAxis* axis)
    {
        return std::any_of(shares.cbegin(), shares.cend(),
                           [axis](const QCPAxisRectGridState::Share& s) { return s.follower == axis; });
    };
    for (const auto& [follower, source] : pairs)
    {
        if (!recorded(follower))
            shares.append(QCPAxisRectGridState::Share {
                .follower = follower,
                .originalSource = follower->isIdentityFollower()
                    ? qobject_cast<QCPAxis*>(follower->linkSource().get())
                    : nullptr });
        for (const QCPHandle<QCPAxisBase>& user : follower->identityFollowers())
            if (auto* axis = qobject_cast<QCPAxis*>(user.get()); axis && !recorded(axis))
                shares.append(QCPAxisRectGridState::Share { .follower = axis, .originalSource = follower });
    }
    for (const auto& [follower, source] : pairs)
    {
        if (follower == source)
            continue;
        follower->linkTo(QCPHandle<QCPAxis>(source));
        if (!follower->isIdentityFollower()) // refused (checked up front: a guard only)
            continue;
        auto& record = *std::find_if(shares.begin(), shares.end(),
                                     [follower](const auto& s) { return s.follower == follower; });
        if (follower->tickLabels() && !record.hidLabels)
        {
            record.hidLabels = true;
            follower->setTickLabels(false);
        }
    }
    for (auto& record : shares)
        if (record.follower && record.follower->isIdentityFollower())
            record.sharedSource = record.follower->linkSource().get();
}

//! Moves the plot's legend out of a dropped rect into the kept first cell, so the plot keeps its
//! legend. Returns whether it moved it: a legend the user had taken out of every layout stays out.
bool rescueLegend(QCPLayoutGrid& layout, const QPointer<QCPLayoutElement>& legend, int rows,
                  int columns)
{
    if (!legend)
        return false;
    auto* home = qobject_cast<QCPAxisRect*>(layout.element(0, 0).get());
    if (!home)
        return false;
    const int oldRows = layout.rowCount();
    const int oldColumns = layout.columnCount();
    for (int row = 0; row < oldRows; ++row)
        for (int column = 0; column < oldColumns; ++column)
        {
            if (row < rows && column < columns)
                continue;
            if (!layout.hasElement(row, column))
                continue;
            auto* rect = qobject_cast<QCPAxisRect*>(layout.element(row, column).get());
            if (!rect)
                continue;
            for (const QCPHandle<QCPLayoutElement>& child : rect->insetLayout()->elements(false))
                if (child.get() == legend.get())
                {
                    if (!home->insetLayout()->addElement(QCPHandle<QCPLayoutElement>(legend.data()),
                                                         Qt::AlignRight | Qt::AlignTop))
                        return false;
                    return true;
                }
        }
    return false;
}
} // namespace

void qcp::applyAxisRectGrid(QCPLayoutGrid& layout, int rows, int columns,
                            const QCPAxisRectGridOptions& options, QCPAxisRectGridState& state,
                            const std::function<QCPAxisRect*()>& makeRect)
{
    const QPointer<QCustomPlot> plot(layout.parentPlot().get());
    QCP_CHECK_OR_RETURN(!state.running,
                        "setAxisRectGrid is already running (re-entered from a slot?): nothing "
                        "changed");
    const RunningGuard running(plot, state.running);
    QCP_CHECK_OR_RETURN(rows > 0, "a grid needs at least one row");
    QCP_CHECK_OR_RETURN(columns > 0, "a grid needs at least one column");
    QCP_CHECK_OR_RETURN(options.rowStretch.size() <= rows,
                        "more row stretch factors than the grid has rows");
    QCP_CHECK_OR_RETURN(options.columnStretch.size() <= columns,
                        "more column stretch factors than the grid has columns");
    QCP_CHECK_OR_RETURN(usableStretch(options.rowStretch),
                        "row stretch factors must be finite and greater than zero");
    QCP_CHECK_OR_RETURN(usableStretch(options.columnStretch),
                        "column stretch factors must be finite and greater than zero");
    QCP_CHECK_OR_RETURN(plot, "the layout belongs to no plot");
    QCP_CHECK_OR_RETURN(gridCellsAreRects(layout),
                        "the plot layout holds something that is not an axis rect (a title row, a "
                        "nested layout, a polar area): setAxisRectGrid builds from axis rects only");
    QCP_CHECK_OR_RETURN(sharesAreLinkable(plannedShares(layout, rows, columns, options)),
                        "an axis the grid would share follows or drives a link through functions "
                        "(an axis in other units), or a source already follows the axis that would "
                        "follow it: unlink it first");

    // Undo the previous call's groups: their members are about to be regrouped by row and column.
    const QList<QPointer<QCPAlignmentGroup>> oldColumnGroups = state.columnGroups;
    const QList<QPointer<QCPAlignmentGroup>> oldRowGroups = state.rowGroups;
    state.columnGroups.clear();
    state.rowGroups.clear();
    unshare(state.shares); // the shares are rebuilt below from the new options
    if (!plot)
        return;
    for (const QPointer<QCPAlignmentGroup>& group : oldColumnGroups)
    {
        if (!plot)
            return;
        dissolveGroup(group);
    }
    for (const QPointer<QCPAlignmentGroup>& group : oldRowGroups)
    {
        if (!plot)
            return;
        dissolveGroup(group);
    }

    const QPointer<QCPLayoutElement> keptLegend(plot->legend.get());
    rescueLegend(layout, keptLegend, rows, columns);

    // Drop the rects outside the new grid, with everything they own.
    const int oldRows = layout.rowCount();
    const int oldColumns = layout.columnCount();
    for (int row = 0; row < oldRows; ++row)
        for (int column = 0; column < oldColumns; ++column)
        {
            if (row < rows && column < columns)
                continue;
            if (!layout.hasElement(row, column))
                continue;
            if (!qcp::detail::dropElement(plot, layout.element(row, column).get()))
                return;
        }

    if (!plot)
        return;
    layout.setFillOrder(QCPLayoutGrid::foColumnsFirst, false);
    if (!plot)
        return;

    // Fill the missing cells, keeping the rects already in the kept cells.
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column)
        {
            if (layout.hasElement(row, column))
                continue;
            std::unique_ptr<QCPAxisRect> rect(makeRect());
            if (!rect)
                continue;
            if (!layout.addElement(row, column, std::move(rect)))
                return;
        }

    // Only the rows and columns past the new grid are empty now: the kept ones were just filled.
    if (!plot)
        return;
    layout.simplify();
    if (!plot)
        return;

    QList<double> rowStretch;
    rowStretch.reserve(rows);
    for (int row = 0; row < rows; ++row)
        rowStretch.append(options.rowStretch.value(row, 1.0));
    layout.setRowStretchFactors(rowStretch);
    if (!plot)
        return;

    QList<double> columnStretch;
    columnStretch.reserve(columns);
    for (int column = 0; column < columns; ++column)
        columnStretch.append(options.columnStretch.value(column, 1.0));
    layout.setColumnStretchFactors(columnStretch);
    if (!plot)
        return;

    // One group per column and per row: every column's data edges share a left and a right edge,
    // every row's a top and a bottom one, shared axes or not. A single rect needs no group.
    for (int column = 0; column < columns; ++column)
    {
        const QList<QCPHandle<QCPLayoutElement>> members = gridColumn(layout, column, rows);
        if (members.size() > 1)
            state.columnGroups.append(
                QCPAlignmentGroup::create(members, QCP::msLeft | QCP::msRight));
    }
    for (int row = 0; row < rows; ++row)
    {
        const QList<QCPHandle<QCPLayoutElement>> members = gridRow(layout, row, columns);
        if (members.size() > 1)
            state.rowGroups.append(QCPAlignmentGroup::create(members, QCP::msTop | QCP::msBottom));
    }

    shareAxes(layout, rows, columns, options, state.shares);
    if (!plot)
        return;

    state.options = options;
    state.rows = rows;
    state.columns = columns;
}

void QCPBrokenAxisState::undo()
{
    for (const auto& mark : std::exchange(marks, { }))
        if (mark)
            mark.remove();
    for (const Side& side : std::exchange(sides, { }))
        if (side.axis)
        {
            side.axis->setBasePen(side.basePen);
            side.axis->setTicks(side.ticks);
            side.axis->setSubTicks(side.subTicks);
        }
    for (const auto& [element, before] : std::exchange(margins, { }))
        if (element)
            element->setMinimumMargins(before);
}

void QCPBrokenAxisState::cut(const QList<QCPHandle<QCPAxisRect>>& rects, Qt::Orientation orientation)
{
    const bool horizontal = orientation == Qt::Horizontal;
    const auto hide = [this](QCPAxis* axis)
    {
        if (!axis)
            return;
        sides << Side { .axis = axis, .ticks = axis->ticks(), .subTicks = axis->subTicks(), .basePen = axis->basePen() };
        axis->setBasePen(Qt::NoPen); // not setVisible(false): that takes the grid along
        axis->setTicks(false);
        axis->setSubTicks(false);
    };
    const auto mark = [&](QCPAxisRect& rect, QCP::AxisRatio at, const QPen& pen)
    {
        const auto line = rect.add<QCPItemLine>();
        if (!line)
            return;
        line->setClipToAxisRect(false); // half of it is outside
        line->setSelectable(QCP::stNone);
        line->setPen(pen);
        line->start->set(at + QCP::PixelOffset { -4, 5 });
        line->end->set(at + QCP::PixelOffset { 4, -5 });
        marks << QCPHandle<QCPItem>(line);
    };
    for (qsizetype i = 0; i < rects.size(); ++i)
    {
        QCPAxisRect* const rect = rects[i].get();
        if (!rect)
            continue;
        const bool after = i > 0, before = i + 1 < rects.size();
        // The lines that are cut: along the axis, and on the far side when it is shown.
        QCPAxis* const near = (horizontal ? rect->xAxis() : rect->yAxis()).get();
        QCPAxis* const far = (horizontal ? rect->axis(QCPAxis::atTop) : rect->axis(QCPAxis::atRight)).get();
        for (QCPAxis* axis : { near, far })
            if (axis && axis->visible())
                for (const auto& [cut, end] : { std::pair(after, 0.0), std::pair(before, 1.0) })
                    if (cut)
                        mark(*rect, horizontal ? QCP::AxisRatio { end, axis == near ? 1.0 : 0.0 }
                                               : QCP::AxisRatio { axis == near ? 0.0 : 1.0, 1.0 - end },
                             axis->basePen());
        QMargins margins = rect->minimumMargins();
        this->margins << std::pair(QPointer<QCPLayoutElement>(rect), margins);
        if (after)
        {
            hide((horizontal ? rect->yAxis() : rect->xAxis()).get());
            horizontal ? margins.setLeft(3) : margins.setBottom(3);
        }
        if (before)
        {
            hide((horizontal ? rect->axis(QCPAxis::atRight) : rect->axis(QCPAxis::atTop)).get());
            horizontal ? margins.setRight(3) : margins.setTop(3);
        }
        rect->setMinimumMargins(margins);
    }
}
