#include "plottable-intervals.h"
#include "../core.h"
#include "../painting/painter.h"
#include "../painting/draw-context.h"
#include "../axis/axis.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include "../layoutelements/layoutelement-legend-intervals.h"
#include "../misuse.h"
#include <QByteArray>
#include <QScopedValueRollback>
#include <QFontMetricsF>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_set>

// Draws the owning QCPIntervals' bar labels, lane names, selection and preview. It has a layer of
// its own (see QCPIntervals::labelLayer), which is public API and carries what the plottable's
// recording does not; the stacking itself would no longer need one (call order) - see the comment
// on QCPIntervals::mLabelLayer.
class QCPIntervals::LabelLayer : public QCPLayerable
{
public:
    LabelLayer(QCustomPlot* plot, QCPIntervals* owner, QCPLayer* layer)
        : QCPLayerable(plot), mOwner(owner)
    {
        setLayer(QCPHandle<QCPLayer>(layer));
        setParentLayerable(owner);
    }

protected:
    void applyDefaultAntialiasingHint(QCPPainter* painter) const override
    {
        painter->setAntialiasing(true);
    }

    void draw(QCPPainter* painter) override
    {
        if (!mOwner) // the plottable left the plot, and the layerable outlives it
            return;
        if (!mOwner->laidOut()) // its labels were laid out on the lost axis or lanes
            return;
        painter->setFont(mParentPlot->font()); // the font the labels were measured with
        mOwner->drawLabels(painter);
        if (mOwner->drawsLaneNames())
            mOwner->drawLaneNames(painter);
        mOwner->drawSelection(painter);
        mOwner->drawPreview(painter);
    }

private:
    QPointer<QCPIntervals> mOwner;
};

namespace {
QCPLayer* layerAbove(QCustomPlot* plot, QCPLayer* base)
{
    const QString name = base->name() + QLatin1String(".intervals-labels");
    if (QCPLayer* existing = plot->layer(name))
        return existing;
    if (!plot->addLayer(name, QCPHandle<QCPLayer>(base), QCustomPlot::limAbove))
        return base;
    QCPLayer* created = plot->layer(name);
    // Its own paint buffer, not merged with the (logically adjacent) base layer's:
    // the compositor draws each buffer's texture once, attributed to whichever layer
    // reaches it first. Sharing with base would make the label text composite at
    // base's position in the draw order, i.e. before base's GPU bar quads, right
    // back under them.
    created->setMode(QCPLayer::lmBuffered);
    return created;
}
} // namespace

/*! \fn void QCPIntervals::stackModeChanged(QCPIntervals::StackMode stackMode)

  This signal is emitted when \ref stackMode changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPIntervals::forbidOverlapChanged(bool forbidOverlap)

  This signal is emitted when \ref forbidOverlap changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPIntervals::styleChanged(QCPIntervals::Style style)

  This signal is emitted when \ref style changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPIntervals::selectedRowsChanged(const QVector<qsizetype>& selectedRows)

  This signal is emitted when \ref selectedRows changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPIntervals::editableChanged(bool editable)

  This signal is emitted when \ref editable changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPIntervals::editModesChanged(QCPIntervals::EditModes editModes)

  This signal is emitted when \ref editModes changes, after the plot delivers its deferred
  signals.
*/

namespace {
//! The layout a caller named, or none. An unset handle is none. A dead one is reported once and
//! also means none: the intervals then get the default layout that a null one gets.
QCPLaneLayout* givenLaneLayout(const QCPHandle<QCPLaneLayout>& layout)
{
    return layout.read(nullptr, "the lane layout handle is dead").live();
}
} // namespace

QCPIntervals::QCPIntervals(QCPHandle<QCPLaneLayout> layout, QCP::Capabilities required)
        : QCPPlottable(required), mLayout(givenLaneLayout(layout)), mCallerLayout(!mLayout.isNull())
{
    setSelectable(QCP::stMultipleDataRanges);
    followLaneLayout();
    connect(this, &QCPPlottable::selectionChanged, this, &QCPIntervals::markLayersDirty);
    // Keep the label layerable one layer above wherever this plottable itself moves to.
    connect(this, &QCPLayerable::layerChanged, this, [this](QCPLayer* newLayer) {
        if (newLayer && mLabelLayer)
            mLabelLayer->setLayer(QCPHandle<QCPLayer>(layerAbove(mParentPlot, newLayer)));
    });
}

QCPIntervals::QCPIntervals(qcp::intervals::Columns columns, QCPHandle<QCPLaneLayout> layout)
        : QCPIntervals(layout)
{
    setData(std::move(columns));
}

void QCPIntervals::systemDidChange()
{
    followArrivalLayout();
    // The lane labels are layerables of one plot: leaving it drops them, so the next one makes its
    // own. Without that, a moved plottable would keep drawing through a layer of the plot it left.
    if (mLabelLayer && (!mSystem || mLabelLayer->parentPlot() != mParentPlot))
    {
        delete mLabelLayer;
        mLabelLayer = nullptr;
    }
    if (!mSystem || !mParentPlot || mLabelLayer)
        return;
    mLabelLayer = new LabelLayer(mParentPlot, this, layerAbove(mParentPlot, layer()));
}

void QCPIntervals::didLeavePlot()
{
    delete mLabelLayer;
    mLabelLayer = nullptr;
    // The plot's keys are no longer its own; the next plot connects its own (parentPlotInitialized).
    parentPlotInitialized(nullptr);
}

void QCPIntervals::parentPlotInitialized(QCustomPlot* parentPlot)
{
    if (mKeyPlot)
        disconnect(mKeyPlot, &QCustomPlot::keyPress, this, &QCPIntervals::handleKeyPress);
    mKeyPlot = parentPlot;
    if (mKeyPlot)
    {
        const QScopedValueRollback internally(qcp::detail::connectingInternally(), true);
        connect(mKeyPlot, &QCustomPlot::keyPress, this, &QCPIntervals::handleKeyPress);
    }
}

//! The lane layout of the plot the plottable arrives in: the default one add<T>() has always made
//! for an intervals (without a layout it drops every row: groupByLane() keeps only lanes the layout
//! names, and it draws nothing), unless the caller gave one.
void QCPIntervals::followArrivalLayout()
{
    if (!mSystem || !mParentPlot)
        return;
    // A default layout belongs to the plot that made it, so a plottable arriving in another plot
    // gets a fresh one there. A layout the caller gave stays, wherever the plottable goes.
    if (!mCallerLayout && mLayout && mLayout->parent() != mParentPlot)
        mLayout = nullptr;
    if (!mCallerLayout && !mLayout)
        mLayout = new QCPLaneLayout(mParentPlot);
    followLaneLayout();
}

//! Listens to the layout the plottable works with now, and only to that one: a layout replaced at
//! arrival (or one that died with its plot) must not keep a connection into this plottable.
void QCPIntervals::followLaneLayout()
{
    if (mFollowedLayout == mLayout)
        return;
    if (mFollowedLayout)
        disconnect(mFollowedLayout, nullptr, this, nullptr);
    mFollowedLayout = mLayout;
    if (!mLayout)
        return;
    connect(mLayout, &QCPLaneLayout::changed, this, [this] {
        regroupIfLanesWereAdded();
        update();
    });
}

static void throwIfInvalid(const qcp::intervals::Columns& columns)
{
    if (auto error = qcp::intervals::invalidColumns(columns))
        throw std::invalid_argument(*error);
}

void QCPIntervalsFeed::setData(qcp::intervals::Columns columns) const
{
    throwIfInvalid(columns);
    qcp::detail::post<QCPIntervals>(
        *this, [held = std::move(columns)](QCPIntervals& intervals) mutable { intervals.setData(std::move(held)); },
        std::source_location::current());
}

void QCPIntervalsFeed::addData(qcp::intervals::Columns columns) const
{
    throwIfInvalid(columns);
    qcp::detail::post<QCPIntervals>(
        *this, [held = std::move(columns)](QCPIntervals& intervals) mutable { intervals.addData(std::move(held)); },
        std::source_location::current());
}

void QCPIntervalsFeed::removeDataBefore(double key) const
{
    qcp::detail::post<QCPIntervals>(
        *this, [key](QCPIntervals& intervals) { intervals.removeDataBefore(key); },
        std::source_location::current());
}

void QCPIntervalsFeed::removeDataAfter(double key) const
{
    qcp::detail::post<QCPIntervals>(
        *this, [key](QCPIntervals& intervals) { intervals.removeDataAfter(key); },
        std::source_location::current());
}

void QCPIntervalsFeed::removeData(double from, double to) const
{
    qcp::detail::post<QCPIntervals>(
        *this, [from, to](QCPIntervals& intervals) { intervals.removeData(from, to); },
        std::source_location::current());
}

void QCPIntervalsFeed::clearData() const
{
    qcp::detail::post<QCPIntervals>(
        *this, [](QCPIntervals& intervals) { intervals.clearData(); }, std::source_location::current());
}

namespace
{
constexpr qint64 greatestId = std::numeric_limits<qint64>::max();

bool numberIds(qcp::intervals::Columns& columns, qint64 first)
{
    const std::size_t count = columns.start.size();
    if (count == 0)
        return true;
    if (first < 0 || count - 1 > static_cast<std::size_t>(greatestId - first))
        return false;
    columns.ids.resize(count);
    for (std::size_t row = 0; row < count; ++row)
        columns.ids[row] = first + static_cast<qint64>(row);
    return true;
}

std::optional<qint64> firstFreeId(const qcp::intervals::Columns& present)
{
    if (present.ids.empty())
        return qint64 { 0 };
    const qint64 greatest = *std::ranges::max_element(present.ids);
    if (greatest < 0)
        return qint64 { 0 };
    if (greatest == greatestId)
        return std::nullopt;
    return greatest + 1;
}

std::optional<qint64> firstRepeatedId(const qcp::intervals::Columns& added,
                                      const qcp::intervals::Columns& present)
{
    if (present.ids.empty())
        return std::nullopt;
    const std::unordered_set<qint64> presentIds(present.ids.begin(), present.ids.end());
    for (qint64 id : added.ids)
        if (presentIds.contains(id))
            return id;
    return std::nullopt;
}

void appendColumns(qcp::intervals::Columns& into, qcp::intervals::Columns&& added)
{
    if (added.start.empty())
        return;
    const qsizetype oldRows = std::ssize(into.start);
    const qsizetype newRows = std::ssize(added.start);
    if (!into.labels.isEmpty() && added.labels.isEmpty())
        for (qsizetype i = 0; i < newRows; ++i)
            into.labels.append(QString());
    else if (into.labels.isEmpty() && !added.labels.isEmpty())
        for (qsizetype i = 0; i < oldRows; ++i)
            into.labels.append(QString());
    if (!added.labels.isEmpty())
        into.labels.append(added.labels);
    auto append = [](auto& target, auto& source)
    {
        target.insert(target.end(), std::make_move_iterator(source.begin()),
                      std::make_move_iterator(source.end()));
    };
    append(into.start, added.start);
    append(into.stop, added.stop);
    append(into.lane, added.lane);
    append(into.category, added.category);
    append(into.ids, added.ids);
}

template <typename Predicate>
bool eraseWhere(qcp::intervals::Columns& columns, Predicate shouldRemove)
{
    const qsizetype count = std::ssize(columns.start);
    qsizetype kept = 0;
    bool removed = false;
    for (qsizetype row = 0; row < count; ++row)
    {
        if (shouldRemove(columns.start[row]))
        {
            removed = true;
            continue;
        }
        if (kept != row)
        {
            columns.start[kept] = columns.start[row];
            columns.stop[kept] = columns.stop[row];
            columns.lane[kept] = columns.lane[row];
            columns.category[kept] = columns.category[row];
            columns.ids[kept] = columns.ids[row];
            if (!columns.labels.isEmpty())
                columns.labels[kept] = std::move(columns.labels[row]);
        }
        ++kept;
    }
    if (!removed)
        return false;
    columns.start.resize(kept);
    columns.stop.resize(kept);
    columns.lane.resize(kept);
    columns.category.resize(kept);
    columns.ids.resize(kept);
    while (columns.labels.size() > kept)
        columns.labels.removeLast();
    return true;
}
} // namespace

QCPIntervalsFeed QCPIntervals::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return QCPIntervalsFeed(feedChannel(), this);
}

void QCPIntervals::setData(qcp::intervals::Columns columns)
{
    throwIfInvalid(columns);
    const bool numbered = columns.ids.empty() ? numberIds(columns, 0) : true;
    QCP_CHECK_OR_RETURN(numbered, "numbering the rows would pass the greatest id a qint64 holds");
    replaceColumns(std::move(columns), false);
}

void QCPIntervals::addData(qcp::intervals::Columns columns)
{
    throwIfInvalid(columns);
    if (columns.start.empty())
        return;
    if (columns.ids.empty())
    {
        const std::optional<qint64> first = firstFreeId(mColumns);
        const bool numbered = first && numberIds(columns, *first);
        QCP_CHECK_OR_RETURN(numbered,
                            "numbering the rows would pass the greatest id a qint64 holds");
    }
    const std::optional<qint64> clash = firstRepeatedId(columns, mColumns);
    if (clash)
    {
        const QByteArray message
            = QStringLiteral("id %1 is already in the timeline").arg(*clash).toUtf8();
        QCP_CHECK_OR_RETURN(false, message.constData());
    }
    qcp::intervals::Columns combined = mColumns;
    appendColumns(combined, std::move(columns));
    replaceColumns(std::move(combined), true);
}

void QCPIntervals::removeDataBefore(double key)
{
    QCP_CHECK_OR_RETURN(!std::isnan(key), "a NaN key bounds no rows: nothing to remove");
    qcp::intervals::Columns columns = mColumns;
    if (!eraseWhere(columns, [key](double start) { return start < key; }))
        return;
    replaceColumns(std::move(columns), true);
}

void QCPIntervals::removeDataAfter(double key)
{
    QCP_CHECK_OR_RETURN(!std::isnan(key), "a NaN key bounds no rows: nothing to remove");
    qcp::intervals::Columns columns = mColumns;
    if (!eraseWhere(columns, [key](double start) { return start > key; }))
        return;
    replaceColumns(std::move(columns), true);
}

void QCPIntervals::removeData(double from, double to)
{
    QCP_CHECK_OR_RETURN(!std::isnan(from) && !std::isnan(to),
                        "a NaN key bounds no rows: nothing to remove");
    if (!(from <= to))
        return;
    qcp::intervals::Columns columns = mColumns;
    if (!eraseWhere(columns, [from, to](double start) { return start >= from && start <= to; }))
        return;
    replaceColumns(std::move(columns), true);
}

void QCPIntervals::clearData()
{
    if (mColumns.start.empty())
        return;
    replaceColumns(qcp::intervals::Columns {}, true);
}

void QCPIntervals::replaceColumns(qcp::intervals::Columns columns, bool keepGesture)
{
    const QCPLaneLayout::Batch lanesChangedLast(mLayout);
    const QCPEmissionScope scope; // its slots run before the lanes report, once, what they changed too
    const QVector<qint64> selected = selectedIds();
    const std::optional<KeptGesture> kept = keepGesture ? saveGestureByIds() : std::nullopt;
    update();
    mRubberBand.reset();
    mGesture.reset();
    mColumns = std::move(columns);
    mLanes = qcp::intervals::groupByLane(mColumns, mLayout ? mLayout->laneNames().size() : 0);
    updateSubRows();
    markLayersDirty();
    setSelectedRows(rowsWithIds(selected));
    if (kept)
        mGesture = restoreGesture(*kept);
    emitDataCommitted();
}

std::optional<QCPIntervals::KeptGesture> QCPIntervals::saveGestureByIds() const
{
    if (!mGesture)
        return std::nullopt;
    const auto idOf = [&](qsizetype row, qint64& id)
    {
        if (row < 0 || row >= rowCount())
            return false;
        id = mColumns.ids[row];
        return true;
    };
    KeptGesture pending { *mGesture, {}, {} };
    for (const qcp::intervals::DraggedRow& row : pending.gesture.rows)
    {
        qint64 id = 0;
        if (!idOf(row.row, id))
            return std::nullopt;
        pending.draggedIds.push_back(id);
    }
    for (const qcp::intervals::Edit& edit : pending.gesture.preview)
    {
        if (edit.row < 0)
        {
            pending.previewIds.push_back(-1);
            continue;
        }
        qint64 id = 0;
        if (!idOf(edit.row, id))
            return std::nullopt;
        pending.previewIds.push_back(id);
    }
    return pending;
}

std::optional<QCPIntervals::Gesture> QCPIntervals::restoreGesture(const KeptGesture& kept) const
{
    const auto rowOfId = [&](qint64 id) -> qsizetype
    {
        const auto found = std::ranges::find(mColumns.ids, id);
        return found == mColumns.ids.end() ? -1 : static_cast<qsizetype>(found - mColumns.ids.begin());
    };
    Gesture gesture = kept.gesture;
    for (std::size_t i = 0; i < gesture.rows.size(); ++i)
    {
        const qsizetype row = rowOfId(kept.draggedIds[i]);
        if (row < 0)
            return std::nullopt;
        gesture.rows[i].row = row;
    }
    for (std::size_t i = 0; i < gesture.preview.size(); ++i)
    {
        if (gesture.preview[i].row < 0)
            continue;
        const qsizetype row = rowOfId(kept.previewIds[i]);
        if (row < 0)
            return std::nullopt;
        gesture.preview[i].row = row;
    }
    gesture.snapCandidates = snapCandidatesExcluding(gesture.rows);
    return gesture;
}

QVector<qsizetype> QCPIntervals::rowsWithIds(const QVector<qint64>& ids) const
{
    const QSet<qint64> wanted(ids.begin(), ids.end());
    QVector<qsizetype> rows;
    for (qsizetype row = 0; row < rowCount(); ++row)
        if (wanted.contains(mColumns.ids[row]))
            rows.append(row);
    return rows;
}

// Rows on a lane the layout did not know yet were dropped by groupByLane.
QCPIntervals::~QCPIntervals()
{
    beginTeardown(this);
    closeFeed();
    delete mLabelLayer; // the plot owns it, so leaving does not take it
    // The layer's deletion reaches a slot, which may delete the plot: a layout the plot owned went
    // with it (see QCPLayerable::forgetGonePlot), and mLayout is guarded.
    forgetGonePlot();
    // The lane layout is the owner, not the plot: a plottable the caller made with no plot, or one
    // the plot took out, still drops the rows it asked that shared layout for.
    if (mLayout)
        mLayout->removeLaneRows(this);
}

void QCPIntervals::regroupIfLanesWereAdded()
{
    if (!mLayout || static_cast<int>(mLanes.size()) == mLayout->laneNames().size())
        return;
    mLanes = qcp::intervals::groupByLane(mColumns, mLayout->laneNames().size());
    updateSubRows();
}

void QCPIntervals::updateSubRows()
{
    if (!mLayout)
        return;
    ++mSubRowGeneration;
    mRowCategories.clear();
    if (mStack == StackMode::None)
    {
        mSubRow.clear();
        mLayout->removeLaneRows(this);
        return;
    }
    mSubRow.assign(mColumns.start.size(), 0);
    std::vector<qsizetype> rowsPerLane;
    const auto ranks = qcp::intervals::categoryRanks(mColumns, mCategoryOrder);
    for (const auto& lane : mLanes)
    {
        if (mStack == StackMode::Time)
        {
            rowsPerLane.push_back(qcp::intervals::packSubRows(lane, mColumns, mSubRow));
            continue;
        }
        rowsPerLane.push_back(qcp::intervals::packByCategory(lane, mColumns, ranks, mSubRow));
        std::vector<int> categories(rowsPerLane.back(), -1);
        for (const qsizetype row : lane.rows)
            categories[mSubRow[row]] = mColumns.category[row];
        mRowCategories.push_back(std::move(categories));
    }
    mLayout->setLaneRows(this, std::move(rowsPerLane));
}

bool QCPIntervals::verticalKey() const
{
    const QCPAxis* axis = keyAxisRaw();
    return axis && axis->orientation() == Qt::Vertical;
}

QPointF QCPIntervals::toLogical(const QPointF& screen) const
{
    return verticalKey() ? QPointF(screen.y(), screen.x()) : screen;
}

QPointF QCPIntervals::fromLogical(const QPointF& logical) const
{
    return verticalKey() ? QPointF(logical.y(), logical.x()) : logical;
}

QRectF QCPIntervals::fromLogical(const QRectF& logical) const
{
    if (!verticalKey())
        return logical;
    return QRectF(fromLogical(logical.topLeft()), fromLogical(logical.bottomRight())).normalized();
}

double QCPIntervals::alongCoordinate(const QPointF& screen) const
{
    return verticalKey() ? screen.y() : screen.x();
}

double QCPIntervals::acrossCoordinate(const QPointF& screen) const
{
    return verticalKey() ? screen.x() : screen.y();
}

QRect QCPIntervals::laneLayoutRect(const QRect& axisRect) const
{
    if (!verticalKey())
        return axisRect;
    return QRect(axisRect.left(), axisRect.left(), 1, axisRect.width());
}

QRectF QCPIntervals::logicalAxisRect(const QRect& axisRect) const
{
    if (!verticalKey())
        return QRectF(axisRect);
    return QRectF(axisRect.top(), axisRect.left(), axisRect.height(), axisRect.width());
}

std::optional<QCPLaneBand> QCPIntervals::rowBand(int lane, int subRow) const
{
    if (!mLayout || !keyAxisRaw())
        return std::nullopt;
    const QRect rect = axisRectOf(keyAxisRaw())->rect();
    const auto band = mLayout->laneBand(lane, laneLayoutRect(rect));
    if (!band || mStack == StackMode::None)
        return band;
    const double row = mLayout->lanePixelHeight(laneLayoutRect(rect));
    const double top = band->top + subRow * row;
    return QCPLaneBand { top, top + row };
}

void QCPIntervals::setCategoryNames(const QStringList& names)
{
    if (mCategoryNames == names)
        return;
    update();
    mCategoryNames = names;
}

std::vector<std::pair<QString, QColor>> QCPIntervals::legendEntries() const
{
    const auto ranks = qcp::intervals::categoryRanks(mColumns, mCategoryOrder);
    std::vector<int> used;
    for (int category = 0; category < static_cast<int>(ranks.size()); ++category)
        if (ranks[category] >= 0)
            used.push_back(category);
    std::ranges::sort(used, {}, [&](int category) { return ranks[category]; });
    std::vector<std::pair<QString, QColor>> entries;
    for (int category : used)
        entries.emplace_back(mCategoryNames.value(category, QString::number(category)),
                             categoryColor(category));
    return entries;
}

void QCPIntervals::doAddToLegend(QCPLegend* legend)
{
    QCP_CHECK_OR_RETURN(legendAllowed(), "the intervals are grouped or do not want a legend row");
    QCP_CHECK_OR_RETURN(legend->parentPlot() == mParentPlot,
                        "the legend isn't in the same QCustomPlot as these intervals");
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPIntervalsLegendItem*>(legend->item(i)); item && item->intervals() == this)
            return;
    legend->addItem(std::make_unique<QCPIntervalsLegendItem>(legend, this));
}

void QCPIntervals::doRemoveFromLegend(QCPLegend* legend) const
{
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPIntervalsLegendItem*>(legend->item(i));
            item && item->intervals() == this)
        {
            legend->removeItem(QCPHandle<QCPLegendItem>(item));
            return;
        }
    // A plain row for this plottable (a group's, say) still names it: the base finds that one.
    QCPPlottable::doRemoveFromLegend(legend);
}

void QCPIntervals::setCategoryColors(const QVector<QColor>& colors)
{
    if (colors == mCategoryColors)
        return;
    update();
    mCategoryColors = colors;
}

QColor QCPIntervals::categoryColor(int category) const
{
    if (category >= 0 && category < mCategoryColors.size())
        return mCategoryColors[category];
    // golden-angle hue steps keep neighbouring categories far apart
    return QColor::fromHsv((std::max(0, category) * 137) % 360, 160, 220);
}

QCPHandle<QCPLayer> QCPIntervals::labelLayer() const
{
    return mLabelLayer ? mLabelLayer->layer() : QCPHandle<QCPLayer>();
}

QList<QCPHandle<QCPLayer>> QCPIntervals::dependentLayers() const
{
    if (mLabelLayer)
        return { mLabelLayer->layer() };
    return {};
}

QList<QCPLayer*> QCPIntervals::dependentLayersRaw() const
{
    if (mLabelLayer)
        return { mLabelLayer->layer().get() };
    return {};
}

// The overlay is a layer of its own: nothing else marks it dirty when the bars change. Marking
// it alone would also stop QCustomPlot's fallback from repainting the bars' layer, so both go.
void QCPIntervals::markLayersDirty()
{
    if (QCPLayer* own = layer().get())
        own->markDirty();
    if (QCPLayer* overlay = mLabelLayer ? mLabelLayer->layer().get() : nullptr)
        overlay->markDirty();
}

void QCPIntervals::requestRepaint()
{
    markLayersDirty(); // marking schedules the repaint
}

void QCPIntervals::update()
{
    if (!mCore.newGeneration())
        return;
    markLayersDirty(); // the labels are made from the same geometry
    markDependentsDirty();
}

bool QCPIntervals::hasLaneLayout() const
{
    if (mLayout)
    {
        mReportedNoLayout = false;
        return true;
    }
    if (!mReportedNoLayout)
    {
        mReportedNoLayout = true;
        qcp::reportMisuse(Q_FUNC_INFO, "it has no lane layout: it draws and edits nothing");
    }
    return false;
}

QRectF QCPIntervals::logicalBarRect(qsizetype row) const
{
    const auto band = rowBand(mColumns.lane[row], subRowOf(row));
    if (!band)
        return {};
    const auto bar = qcp::intervals::toPixelBar(keyAxisRaw()->coordToPixel(mColumns.start[row]),
                                                keyAxisRaw()->coordToPixel(mColumns.stop[row]),
                                                band->top + 1, band->bottom - 1, 0, row);
    return QRectF(QPointF(bar.x0, bar.y0), QPointF(bar.x1, bar.y1));
}

QRectF QCPIntervals::barRect(qsizetype row) const
{
    return fromLogical(logicalBarRect(row));
}

std::optional<QPointF> QCPIntervals::pixelOf(double key, int lane) const
{
    if (!laidOut())
        return std::nullopt;
    const auto band = mLayout->laneBand(lane, laneLayoutRect(axisRectOf(keyAxisRaw())->rect()));
    if (!band)
        return std::nullopt;
    return fromLogical(QPointF(keyAxisRaw()->coordToPixel(key), (band->top + band->bottom) / 2));
}

namespace {
//! A wide bar has its edge zones on its ends. A narrow one has no room for them inside, so
//! they sit just outside its ends: a bar shrunk to a few pixels can still be resized, and a
//! press inside it moves it. An instant event (start == stop) only moves.
QCPIntervals::HitPart partOf(const QRectF& bar, double x, bool instant)
{
    constexpr double edgeGrab = 4, minEdgeWidth = 10;
    if (instant)
        return QCPIntervals::HitPart::Body;
    const bool wide = bar.width() >= minEdgeWidth;
    if (x < bar.left() || (wide && x - bar.left() <= edgeGrab))
        return QCPIntervals::HitPart::LeftEdge;
    if (x > bar.right() || (wide && bar.right() - x <= edgeGrab))
        return QCPIntervals::HitPart::RightEdge;
    return QCPIntervals::HitPart::Body;
}

double distanceToBar(const QRectF& bar, double x)
{
    return x < bar.left() ? bar.left() - x : (x > bar.right() ? x - bar.right() : 0);
}
} // namespace

QCPIntervals::Hit QCPIntervals::hitTest(const QPointF& pos) const
{
    if (!laidOut())
        return {};
    const QPointF point = toLogical(pos);
    const QRect rect = axisRectOf(keyAxisRaw())->rect();
    const int lane = mLayout->laneAt(point.y(), laneLayoutRect(rect));
    if (lane < 0 || lane >= static_cast<int>(mLanes.size()))
        return lane < 0 ? Hit {} : Hit { -1, lane, HitPart::Empty };
    const double grabKeys = std::abs(keyAxisRaw()->pixelToCoord(point.x() + 4) - keyAxisRaw()->pixelToCoord(point.x()));
    const double key = keyAxisRaw()->pixelToCoord(point.x());
    const auto& rows = mLanes[lane];
    const auto [begin, end] = qcp::intervals::candidateRange(rows, key - grabKeys, key + grabKeys);
    Hit best { -1, lane, HitPart::Empty };
    double bestDistance = 4.0 + 1e-9;
    for (qsizetype i = begin; i < end; ++i)
    {
        const qsizetype row = rows.rows[i];
        const QRectF bar = logicalBarRect(row);
        if (mStack != StackMode::None && (point.y() < bar.top() - 1 || point.y() > bar.bottom() + 1))
            continue; // another sub-row of this lane
        // later rows are drawn on top, so they win ties
        if (const double d = distanceToBar(bar, point.x()); d <= bestDistance)
        {
            bestDistance = d;
            best = { row, lane, partOf(bar, point.x(), mColumns.start[row] == mColumns.stop[row]) };
        }
    }
    return best;
}

double QCPIntervals::selectTest(const QPointF& pos, bool onlySelectable, QVariant* details) const
{
    if (onlySelectable && selectable() == QCP::stNone)
        return -1;
    const Hit hit = hitTest(pos);
    // Empty lane space is not selectable, so a click there reaches a sibling
    // timeline's bar on the same layout (or deselects through the core).
    if (hit.part == HitPart::None || (hit.part == HitPart::Empty && onlySelectable))
        return -1;
    if (details)
        *details = QVariant::fromValue(hit.row >= 0 ? QCPDataSelection(QCPDataRange(hit.row, hit.row + 1))
                                                    : QCPDataSelection());
    // Just inside the tolerance: still a press/hover target, but any bar beats it.
    return hit.part == HitPart::Empty ? mParentPlot->selectionTolerance().px * 0.99 : 0;
}

bool QCPIntervals::siblingHasBarAt(const QPointF& pos) const
{
    for (QCPPlottable* plottable : mParentPlot->plottablesRaw())
        if (auto* other = qobject_cast<QCPIntervals*>(plottable);
            other && other != this && other->mLayout == mLayout && other->realVisibility()
            && other->hitTest(pos).row >= 0)
            return true;
    return false;
}

void QCPIntervals::selectEvent(QMouseEvent*, bool additive, const QVariant& details,
                               bool* selectionStateChanged)
{
    const QCPDataSelection hit = qcp::hitSelection(details);
    const QCPDataSelection before = mSelection;
    const QPointer<QCPIntervals> alive(this);
    if (!additive)
        setSelection(hit);
    else if (!hit.isEmpty() && mSelection.contains(hit))
        setSelection(mSelection - hit);
    else
        setSelection(mSelection + hit);
    // setSelection only emits on a change, so a timeline a slot deleted did change.
    if (selectionStateChanged)
        *selectionStateChanged = !alive || mSelection != before;
}

void QCPIntervals::deselectEvent(bool* selectionStateChanged)
{
    const bool had = selected();
    setSelection(QCPDataSelection());
    if (selectionStateChanged)
        *selectionStateChanged = had;
}

/*! \internal

  The selected rows are read from the selection: every selection change may move them. Two
  signals, so a slot of the first may delete these intervals.
*/
void QCPIntervals::emitSelectionChanged()
{
    const QCPEmissionScope scope;
    QCPPlottable::emitSelectionChanged();
    QVector<qsizetype> rows = selectedRows();
    if (rows == mNotifiedRows)
        return;
    mNotifiedRows = std::move(rows);
    qcpEmit(this, mParentPlot, &QCPIntervals::selectedRowsChanged, mNotifiedRows);
}

QVector<qsizetype> QCPIntervals::selectedRows() const
{
    QVector<qsizetype> rows;
    for (const QCPDataRange& range : mSelection.dataRanges())
        for (qsizetype row = range.begin(); row < range.end(); ++row)
            rows.append(row);
    return rows;
}

QVector<qint64> QCPIntervals::selectedIds() const
{
    QVector<qint64> ids;
    for (const qsizetype row : selectedRows())
        ids.append(mColumns.ids[row]);
    return ids;
}

void QCPIntervals::setSelectedRows(const QVector<qsizetype>& rows)
{
    QCPDataSelection sel;
    for (const qsizetype row : rows)
        if (row >= 0 && row < rowCount())
            sel.addDataRange(QCPDataRange(row, row + 1), false);
    sel.simplify();
    update();
    setSelection(sel);
}

QVector<qsizetype> QCPIntervals::rowsInRect(const QRectF& rect) const
{
    QVector<qsizetype> rows;
    if (!laidOut())
        return rows;
    const QRectF logical = QRectF(toLogical(rect.topLeft()), toLogical(rect.bottomRight())).normalized();
    const double a = keyAxisRaw()->pixelToCoord(logical.left());
    const double b = keyAxisRaw()->pixelToCoord(logical.right());
    const QRect laneRect = laneLayoutRect(axisRectOf(keyAxisRaw())->rect());
    for (int lane = 0; lane < static_cast<int>(mLanes.size()); ++lane)
    {
        const auto band = mLayout->laneBand(lane, laneRect);
        if (!band || band->bottom < logical.top() || band->top > logical.bottom())
            continue;
        const auto [begin, end] = qcp::intervals::candidateRange(mLanes[lane], std::min(a, b), std::max(a, b));
        for (qsizetype i = begin; i < end; ++i)
            if (const qsizetype row = mLanes[lane].rows[i]; logicalBarRect(row).intersects(logical))
                rows.append(row);
    }
    std::ranges::sort(rows);
    return rows;
}

QCPDataSelection QCPIntervals::selectTestRect(const QRectF& rect, bool onlySelectable) const
{
    QCPDataSelection sel;
    if (onlySelectable && selectable() == QCP::stNone)
        return sel;
    for (const qsizetype row : rowsInRect(rect.normalized()))
        sel.addDataRange(QCPDataRange(row, row + 1), false);
    sel.simplify();
    return sel;
}

qsizetype QCPIntervals::findBegin(double, bool) const { return 0; }

qsizetype QCPIntervals::findEnd(double, bool) const { return rowCount(); }

void QCPIntervals::mousePressEvent(QMouseEvent* event, const QVariant&)
{
    const Hit hit = hitTest(event->pos());
    if (event->button() != Qt::LeftButton || hit.part == HitPart::None
        || (hit.part == HitPart::Empty && siblingHasBarAt(event->pos())))
    {
        event->ignore();
        return;
    }
    if (event->modifiers() & Qt::ShiftModifier)
    {
        mRubberBand = QRectF(event->pos(), event->pos());
        event->accept();
        return;
    }
    if (mEditable && startGesture(hit, event->pos()))
    {
        event->accept();
        return;
    }
    event->ignore();
}

void QCPIntervals::mouseMoveEvent(QMouseEvent* event, const QPointF& startPos)
{
    if (mRubberBand)
    {
        mRubberBand = QRectF(startPos, event->pos()).normalized();
        requestRepaint();
    }
    else if (mGesture)
        updateGesture(event->pos());
}

void QCPIntervals::mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos)
{
    if (mRubberBand)
    {
        // Selecting last: a selection slot may delete this timeline.
        mRubberBand.reset();
        requestRepaint();
        setSelectedRows(rowsInRect(QRectF(startPos, event->pos()).normalized()));
    }
    else if (mGesture)
        finishGesture();
}

void QCPIntervals::drawSelection(QCPPainter* painter) const
{
    const QRectF visible = axisRectOf(keyAxisRaw())->rect();
    painter->setBrush(Qt::NoBrush);
    painter->setPen(mSelectionDecorator ? mSelectionDecorator->pen() : QPen(Qt::black, 2));
    for (const qsizetype row : selectedRows())
        if (const QRectF bar = barRect(row); !bar.isEmpty() && bar.intersects(visible))
            painter->drawRect(bar);
    if (mRubberBand)
    {
        painter->setPen(QPen(keyAxisRaw()->tickLabelColor(), 1, Qt::DashLine));
        painter->drawRect(*mRubberBand);
    }
}

qcp::intervals::DragKind QCPIntervals::dragKind(Gesture::Kind kind)
{
    switch (kind)
    {
        case Gesture::ResizeLeft:
            return qcp::intervals::DragKind::ResizeLeft;
        case Gesture::ResizeRight:
            return qcp::intervals::DragKind::ResizeRight;
        default:
            return qcp::intervals::DragKind::Move;
    }
}

std::optional<QCPIntervals::Gesture::Kind> QCPIntervals::gestureKindFor(const Hit& hit) const
{
    const bool canMove = mEditModes & (EditMode::Move | EditMode::ChangeLane);
    switch (hit.part)
    {
        case HitPart::Body:
            return canMove ? std::optional(Gesture::Move) : std::nullopt;
        case HitPart::LeftEdge:
            return (mEditModes & EditMode::Resize) ? std::optional(Gesture::ResizeLeft)
                                           : (canMove ? std::optional(Gesture::Move) : std::nullopt);
        case HitPart::RightEdge:
            return (mEditModes & EditMode::Resize) ? std::optional(Gesture::ResizeRight)
                                           : (canMove ? std::optional(Gesture::Move) : std::nullopt);
        case HitPart::Empty:
            return (mEditModes & EditMode::Create) ? std::optional(Gesture::Create) : std::nullopt;
        case HitPart::None:
            break;
    }
    return std::nullopt;
}

bool QCPIntervals::startGesture(const Hit& hit, const QPointF& pos)
{
    const auto kind = gestureKindFor(hit);
    if (!kind)
        return false;
    const double key = keyAxisRaw()->pixelToCoord(alongCoordinate(pos));
    Gesture g { *kind, pos, *kind == Gesture::Create ? snappedToStep(key) : key, hit.lane };
    g.rows = draggedRowsFor(hit, *kind);
    g.snapCandidates = snapCandidatesExcluding(g.rows);
    mGesture = std::move(g);
    return true;
}

std::vector<qcp::intervals::DraggedRow> QCPIntervals::draggedRowsFor(const Hit& hit, Gesture::Kind kind) const
{
    if (kind == Gesture::Create)
        return {};
    auto dragged = [this](qsizetype row) {
        return qcp::intervals::DraggedRow { row, mColumns.start[row], mColumns.stop[row], mColumns.lane[row] };
    };
    std::vector<qcp::intervals::DraggedRow> rows { dragged(hit.row) };
    const QVector<qsizetype> selection = selectedRows();
    if (kind == Gesture::Move && selection.contains(hit.row))
        for (const qsizetype row : selection)
            if (row != hit.row)
                rows.push_back(dragged(row));
    return rows;
}

std::vector<double> QCPIntervals::snapCandidatesExcluding(const std::vector<qcp::intervals::DraggedRow>& rows) const
{
    std::vector<double> edges;
    if (!mLayout || !keyAxisRaw())
        return edges;
    const QCPRange range = keyAxisRaw()->range();
    auto isDragged = [&](qsizetype row) { return std::ranges::any_of(rows, [&](const auto& d) { return d.row == row; }); };
    for (int lane : mLayout->displayLanes())
    {
        if (lane >= static_cast<int>(mLanes.size()))
            continue;
        const auto [begin, end] = qcp::intervals::candidateRange(mLanes[lane], range.lower, range.upper);
        for (qsizetype i = begin; i < end; ++i)
            if (const qsizetype row = mLanes[lane].rows[i]; !isDragged(row))
                edges.insert(edges.end(), { mColumns.start[row], mColumns.stop[row] });
    }
    std::ranges::sort(edges);
    return edges;
}

double QCPIntervals::snappedToStep(double key) const
{
    return mSnap == SnapMode::Step ? key + qcp::intervals::snapToStep(key, 0, mSnapStep) : key;
}

double QCPIntervals::keysPerPixels(double px) const
{
    return std::abs(keyAxisRaw()->pixelToCoord(px) - keyAxisRaw()->pixelToCoord(0));
}

double QCPIntervals::snappedDelta(double raw) const
{
    const auto& g = *mGesture;
    const std::vector<double> edges = g.kind == Gesture::Create
        ? std::vector<double> { g.pressKey }
        : qcp::intervals::movingEdges(g.rows.front(), dragKind(g.kind));
    switch (mSnap)
    {
        case SnapMode::Step:
            return qcp::intervals::snapToStep(edges.front(), raw, mSnapStep);
        case SnapMode::Edges:
            return qcp::intervals::snapToEdges(edges, raw, g.snapCandidates, keysPerPixels(8));
        case SnapMode::Times:
            return qcp::intervals::snapToEdges(edges, raw, mSnapTimes, keysPerPixels(8));
        case SnapMode::None:
            break;
    }
    return raw;
}

int QCPIntervals::laneStepsTo(const QPointF& pos) const
{
    if (mGesture->kind != Gesture::Move || !(mEditModes & EditMode::ChangeLane) || !mLayout || !keyAxisRaw())
        return 0;
    // Lanes can differ in thickness (stacked overlaps): count lanes, not pixels.
    const QRect rect = axisRectOf(keyAxisRaw())->rect();
    const double low = verticalKey() ? rect.left() : rect.top();
    const double high = verticalKey() ? rect.right() : rect.bottom();
    const double across = std::clamp(acrossCoordinate(pos), low, high - 1);
    const int lane = mLayout->laneAt(across, laneLayoutRect(rect));
    if (lane < 0)
        return 0;
    return mLayout->positionOf(lane) - mLayout->positionOf(mGesture->pressLane);
}

void QCPIntervals::updateGesture(const QPointF& pos)
{
    if (!laidOut()) // the axis or lanes were deleted mid-gesture: drop the edit
    {
        mGesture.reset();
        requestRepaint();
        return;
    }
    auto& g = *mGesture;
    g.moved = g.moved || (pos - g.pressPos).manhattanLength() > 3;
    const bool keyMoves = g.kind != Gesture::Move || (mEditModes & EditMode::Move);
    const double wanted = keyMoves
        ? snappedDelta(keyAxisRaw()->pixelToCoord(alongCoordinate(pos)) - g.pressKey)
        : 0.0;
    if (g.kind == Gesture::Create)
    {
        const double dt = createWithoutOverlaps(g.pressKey, g.pressLane,
                                                categoryRowAt(g.pressLane, acrossCoordinate(g.pressPos)),
                                                wanted);
        g.preview = { { -1, std::min(g.pressKey, g.pressKey + dt), std::max(g.pressKey, g.pressKey + dt), g.pressLane } };
    }
    else
    {
        const auto shift = withoutOverlaps(g.rows, dragKind(g.kind), { wanted, laneStepsTo(pos) });
        g.preview = qcp::intervals::applyDrag(g.rows, dragKind(g.kind), shift.dt, shift.laneSteps,
                                              mLayout->displayLanes());
    }
    requestRepaint();
}

void QCPIntervals::finishGesture()
{
    const Gesture g = std::move(*mGesture);
    mGesture.reset();
    requestRepaint();
    if (!g.moved || g.preview.empty() || !laidOut())
        return;
    if (g.kind != Gesture::Create)
        emitEdits(g.preview);
    else if (g.preview[0].stop > g.preview[0].start)
        qcpEmit(this, mParentPlot, &QCPIntervals::intervalCreated, g.preview[0].start,
                g.preview[0].stop, g.preview[0].lane,
                categoryRowAt(g.pressLane, acrossCoordinate(g.pressPos)).value_or(-1));
}

bool QCPIntervals::changesAnyRow(const std::vector<qcp::intervals::Edit>& edits) const
{
    return std::ranges::any_of(edits, [this](const qcp::intervals::Edit& e) {
        return e.start != mColumns.start[e.row] || e.stop != mColumns.stop[e.row]
            || e.lane != mColumns.lane[e.row];
    });
}

void QCPIntervals::emitEdits(const std::vector<qcp::intervals::Edit>& edits)
{
    if (!changesAnyRow(edits))
        return;
    QVector<QCPIntervalEdit> out;
    for (const auto& e : edits)
        out.append({ mColumns.ids[e.row], e.start, e.stop, e.lane });
    qcpEmit(this, mParentPlot, &QCPIntervals::intervalsEdited, out);
}

void QCPIntervals::handleKeyPress(QKeyEvent* event)
{
    if (!realVisibility())
        return;
    if (event->key() == Qt::Key_Escape && (mGesture || mRubberBand))
    {
        mGesture.reset();
        mRubberBand.reset();
        requestRepaint();
        event->accept();
        return;
    }
    if (mEditable && selected() && takeKey(event->key()))
        event->accept();
}

bool QCPIntervals::takeKey(int key)
{
    switch (key)
    {
        case Qt::Key_Delete:
        case Qt::Key_Backspace:
            if (!(mEditModes & EditMode::Delete))
                return false;
            qcpEmit(this, mParentPlot, &QCPIntervals::deleteRequested, selectedIds());
            return true;
        case Qt::Key_Left:
            return verticalKey() ? nudge(0, -1) : nudge(-1, 0);
        case Qt::Key_Right:
            return verticalKey() ? nudge(0, 1) : nudge(1, 0);
        case Qt::Key_Up:
            return verticalKey() ? nudge(1, 0) : nudge(0, -1);
        case Qt::Key_Down:
            return verticalKey() ? nudge(-1, 0) : nudge(0, 1);
        default:
            return false;
    }
}

bool QCPIntervals::nudge(int keySteps, int laneSteps)
{
    if ((keySteps && !(mEditModes & EditMode::Move)) || (laneSteps && !(mEditModes & EditMode::ChangeLane))
        || !laidOut())
        return false;
    const double step = mSnap == SnapMode::Step && mSnapStep > 0 ? mSnapStep : keysPerPixels(1);
    std::vector<qcp::intervals::DraggedRow> rows;
    for (const qsizetype row : selectedRows())
        rows.push_back({ row, mColumns.start[row], mColumns.stop[row], mColumns.lane[row] });
    const auto shift = withoutOverlaps(rows, qcp::intervals::DragKind::Move, { keySteps * step, laneSteps });
    emitEdits(qcp::intervals::applyDrag(rows, qcp::intervals::DragKind::Move, shift.dt, shift.laneSteps,
                                        mLayout->displayLanes()));
    return true;
}

std::optional<Qt::CursorShape> QCPIntervals::cursorAt(const QPointF& pos) const
{
    if (!mEditable)
        return std::nullopt;
    const auto kind = gestureKindFor(hitTest(pos));
    if (!kind)
        return std::nullopt;
    switch (*kind)
    {
        case Gesture::Move:
            return Qt::SizeAllCursor;
        case Gesture::Create:
            return Qt::CrossCursor;
        default:
            return verticalKey() ? Qt::SizeVerCursor : Qt::SizeHorCursor;
    }
}

void QCPIntervals::drawPreview(QCPPainter* painter) const
{
    if (!mGesture)
        return;
    for (const auto& e : mGesture->preview)
    {
        const bool sameLane = e.row >= 0 && e.lane == mColumns.lane[e.row];
        const auto band = rowBand(e.lane, sameLane ? subRowOf(e.row) : 0);
        if (!band)
            continue;
        const auto bar = qcp::intervals::toPixelBar(keyAxisRaw()->coordToPixel(e.start),
                                                    keyAxisRaw()->coordToPixel(e.stop),
                                                    band->top + 1, band->bottom - 1, 0, e.row);
        QColor fill = categoryColor(e.row >= 0 ? mColumns.category[e.row] : 0);
        fill.setAlphaF(0.5);
        painter->setBrush(fill);
        painter->setPen(QPen(keyAxisRaw()->tickLabelColor(), 1, Qt::DashLine));
        painter->drawRect(fromLogical(QRectF(QPointF(bar.x0, bar.y0), QPointF(bar.x1, bar.y1))));
    }
}

void QCPIntervals::setEditable(bool editable)
{
    const QCPEmissionScope scope;
    if (editable == mEditable)
        return;
    update();
    mEditable = editable;
    if (!editable)
        mGesture.reset();
    qcpEmit(this, mParentPlot, &QCPIntervals::editableChanged, mEditable);
}

void QCPIntervals::setEditModes(EditModes modes) {
    const QCPEmissionScope scope;
    if (mEditModes == modes)
        return;
    update();
    mEditModes = modes;
    qcpEmit(this, mParentPlot, &QCPIntervals::editModesChanged, mEditModes);
}

void QCPIntervals::setSnap(SnapMode mode, double step)
{
    if (mode == mSnap && step == mSnapStep)
        return;
    update();
    mSnap = mode;
    mSnapStep = step;
}

void QCPIntervals::setStackMode(StackMode mode)
{
    if (mStack == mode)
        return;
    // Outlives the batch: the lane layout's signal and this one are delivered together.
    const QCPEmissionScope scope;
    update();
    const QCPLaneLayout::Batch lanesChangedLast(mLayout);
    mStack = mode;
    updateSubRows();
    markLayersDirty();
    qcpEmit(this, mParentPlot, &QCPIntervals::stackModeChanged, mStack);
}

void QCPIntervals::setCategoryOrder(std::vector<int> order)
{
    if (mCategoryOrder == order)
        return;
    update();
    const QCPLaneLayout::Batch lanesChangedLast(mLayout);
    mCategoryOrder = std::move(order);
    updateSubRows();
    markLayersDirty();
}

std::optional<int> QCPIntervals::rowCategory(qsizetype row) const
{
    return mStack == StackMode::Category ? std::optional(mColumns.category[row]) : std::nullopt;
}

//! The category of the sub-row under \a across in \a lane, when stacking by category.
std::optional<int> QCPIntervals::categoryRowAt(int lane, double across) const
{
    if (mStack != StackMode::Category || lane < 0 || lane >= static_cast<int>(mRowCategories.size()))
        return std::nullopt;
    const auto& categories = mRowCategories[lane];
    for (int k = 0; k < static_cast<int>(categories.size()); ++k)
        if (const auto band = rowBand(lane, k); band && across >= band->top && across < band->bottom)
            return categories[k];
    return std::nullopt;
}

std::vector<qcp::intervals::Span>
QCPIntervals::obstaclesIn(int lane, const std::vector<qcp::intervals::DraggedRow>& dragged,
                          std::optional<int> category) const
{
    std::vector<qcp::intervals::Span> spans;
    if (lane < 0 || lane >= static_cast<int>(mLanes.size()))
        return spans;
    for (const qsizetype row : mLanes[lane].rows)
        if ((!category || mColumns.category[row] == *category)
            && std::ranges::none_of(dragged, [row](const auto& d) { return d.row == row; }))
            spans.push_back({ mColumns.start[row], mColumns.stop[row] });
    return spans;
}

// simplify: in forbid mode a block changes lane only if it fits at the drop position; it is not
// slid along the target lane to the nearest free gap. Add that search if users ask for it.
QCPIntervals::Shift QCPIntervals::withoutOverlaps(const std::vector<qcp::intervals::DraggedRow>& rows,
                                                  qcp::intervals::DragKind kind, Shift wanted) const
{
    using qcp::intervals::DragKind;
    if (!mForbid || rows.empty() || !mLayout)
        return wanted;
    const auto& order = mLayout->displayLanes();
    auto targetLane = [&](const auto& r, int steps) {
        return kind == DragKind::Move ? qcp::intervals::shiftLane(r.lane, steps, order) : r.lane;
    };
    auto fitsIn = [&](int steps, double dt) {
        return std::ranges::all_of(rows, [&](const auto& r) {
            return qcp::intervals::freeShiftRange(r.start + dt, r.stop + dt,
                                                  obstaclesIn(targetLane(r, steps), rows, rowCategory(r.row)))
                .has_value();
        });
    };
    Shift shift = wanted;
    if (shift.laneSteps != 0 && !fitsIn(shift.laneSteps, shift.dt))
        shift.laneSteps = 0;
    double lo = -std::numeric_limits<double>::infinity(), hi = std::numeric_limits<double>::infinity();
    for (const auto& r : rows)
    {
        const int lane = targetLane(r, shift.laneSteps);
        // In its own lane a block stays in the gap it starts in; in another one, in the gap it
        // was dropped into (checked free above).
        const double offset = lane == r.lane ? 0.0 : shift.dt;
        const auto range = qcp::intervals::freeShiftRange(r.start + offset, r.stop + offset,
                                                          obstaclesIn(lane, rows, rowCategory(r.row)));
        if (!range)
            continue; // already overlapping before the edit: nothing to keep
        if (kind != DragKind::ResizeRight)
            lo = std::max(lo, offset + range->first);
        if (kind != DragKind::ResizeLeft)
            hi = std::min(hi, offset + range->second);
    }
    shift.dt = lo <= hi ? std::clamp(shift.dt, lo, hi) : 0.0;
    return shift;
}

double QCPIntervals::createWithoutOverlaps(double pressKey, int lane, std::optional<int> category,
                                          double dt) const
{
    if (!mForbid)
        return dt;
    const auto range = qcp::intervals::freeShiftRange(pressKey, pressKey, obstaclesIn(lane, {}, category));
    return range ? std::clamp(dt, range->first, range->second) : dt;
}

void QCPIntervals::setSnapTimes(std::vector<double> times)
{
    std::ranges::sort(times);
    if (times == mSnapTimes && mSnap == SnapMode::Times)
        return;
    update();
    mSnapTimes = std::move(times);
    mSnap = SnapMode::Times;
}

QCPRange QCPIntervals::getKeyRange(bool& foundRange, QCP::SignDomain) const
{
    foundRange = !mColumns.start.empty();
    if (!foundRange)
        return {};
    return { *std::ranges::min_element(mColumns.start), *std::ranges::max_element(mColumns.stop) };
}

QCPRange QCPIntervals::getValueRange(bool& foundRange, QCP::SignDomain, const QCPRange&) const
{
    foundRange = false;
    return {};
}

void QCPIntervals::draw(QCPDrawContext& context) const
{
    if (!laidOut())
        return;
    // The bars are merged per pixel and laid out in pixel bands, and the wave style slants their
    // ends: the geometry is pixels, so the recording is made from the view and remade whenever the
    // view changes, a pan included (P-6). The recording is the only cache the bars need.
    mRecordedBarsTransform = context.transform();
    mRecordedBars = mergedBars();
    mRecordedBarsValid = true;
    if (mStyle == Style::Wave)
        appendLaneBackdrops(context);
    for (const auto& bar : mRecordedBars)
        recordBar(context, bar);
}

void QCPIntervals::drawLegendIcon(QCPDrawContext& icon) const
{
    // The icon names positions in the icon rect: the swatch is its middle half.
    icon.rect(QCP::AxisRatio { 0.0, 0.25 }, QCP::AxisRatio { 1.0, 0.75 }, QPen(Qt::NoPen),
              QBrush(categoryColor(0)));
}

namespace {
//! The rectangle a polygon fills, when it is an axis-aligned one: a plain bar is recorded as a
//! rect, which the replay draws as a quad instead of triangulating it.
std::optional<QRectF> axisAlignedRect(const QPolygonF& polygon)
{
    if (polygon.size() != 4)
        return std::nullopt;
    const QRectF box = polygon.boundingRect();
    for (const QPointF& point : polygon)
        if ((point.x() != box.left() && point.x() != box.right())
            || (point.y() != box.top() && point.y() != box.bottom()))
            return std::nullopt;
    return box;
}
} // namespace

// simplify: the bars are merged per pixel over the visible rows on every recording, so a pan costs
// one scan of the visible rows. Upgrade path: record a wider key range once and translate it while
// panning, as QCPGraph does.
std::vector<qcp::intervals::PixelBar> QCPIntervals::mergedBars() const
{
    std::vector<qcp::intervals::PixelBar> bars;
    for (int lane = 0; lane < static_cast<int>(mLanes.size()); ++lane)
        if (const auto band = mLayout->laneBand(lane, laneLayoutRect(axisRectOf(keyAxisRaw())->rect())))
            appendLaneBars(bars, lane, *band);
    return bars;
}

//! The bars the labels are put on. The recording has just made them for this view: reusing them
//! saves the label layer the scan of the same rows in the same frame. When the transform the
//! recording read no longer matches the axes, that recording is stale (its layer was repainted
//! alone), and the layer scans for itself.
const std::vector<qcp::intervals::PixelBar>& QCPIntervals::labelBars()
{
    const QCPTransform now(keyAxisRaw(), valueAxisRaw());
    if (!mRecordedBarsValid || mRecordedBarsTransform != now)
    {
        mRecordedBars = mergedBars();
        mRecordedBarsTransform = now;
        mRecordedBarsValid = true;
    }
    return mRecordedBars;
}

void QCPIntervals::recordBar(QCPDrawContext& context, const qcp::intervals::PixelBar& bar) const
{
    const QColor colour = fillColor(bar.category);
    const QPolygonF shape = barShape(bar);
    if (const auto box = axisAlignedRect(shape))
    {
        context.rect(QCP::Pixels { box->left(), box->top() },
                     QCP::Pixels { box->right(), box->bottom() }, QPen(Qt::NoPen), colour);
        return;
    }
    std::vector<QCP::Position> points;
    points.reserve(shape.size());
    for (const QPointF& point : shape)
        points.emplace_back(QCP::Pixels { point.x(), point.y() });
    context.polygon(points, QPen(Qt::NoPen), colour);
}

namespace {
constexpr double kWaveSlant = 4;
constexpr double kWaveInset = 2;

QColor withAlpha(QColor c, double alpha)
{
    c.setAlphaF(alpha);
    return c;
}

QPolygonF rectPolygon(const QRectF& r)
{
    return QPolygonF({ r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft() });
}
} // namespace

/*! \internal

  The wave style shades its lanes and draws its idle lines in the key axis's tick label colour,
  which no setter of this plottable moves: a theme change or setTickLabelColor has to remake the
  recording, so the colour is part of its key.
*/
quint64 QCPIntervals::dependencyRevision() const
{
    return qHashMulti(0, keyAxisRaw() ? keyAxisRaw()->tickLabelColor().rgba() : 0u);
}

//! Wave style: every other lane shaded, and a thin idle line through each lane, under the bars.
void QCPIntervals::appendLaneBackdrops(QCPDrawContext& context) const
{
    const QColor ink = keyAxisRaw()->tickLabelColor();
    const QRect axisRect = axisRectOf(keyAxisRaw())->rect();
    const QRectF logicalRect = logicalAxisRect(axisRect);
    const auto record = [&context, this](const QRectF& logical, const QColor& colour)
    {
        const QRectF box = fromLogical(logical);
        context.rect(QCP::Pixels { box.left(), box.top() },
                     QCP::Pixels { box.right(), box.bottom() }, QPen(Qt::NoPen), colour);
    };
    const auto& lanes = mLayout->displayLanes();
    for (std::size_t position = 0; position < lanes.size(); ++position)
    {
        const auto band = mLayout->laneBand(lanes[position], laneLayoutRect(axisRect));
        if (!band)
            continue;
        if (position % 2 == 1)
            record(QRectF(logicalRect.left(), band->top, logicalRect.width(),
                           band->bottom - band->top),
                   withAlpha(ink, 0.06));
        // One idle line per row: in a stacked lane each sub-row is its own signal.
        const qsizetype rows = mStack != StackMode::None ? mLayout->laneRows(lanes[position]) : 1;
        const double rowHeight = (band->bottom - band->top) / rows;
        for (qsizetype r = 0; r < rows; ++r)
        {
            const double mid = std::floor(band->top + (r + 0.5) * rowHeight);
            record(QRectF(logicalRect.left(), mid, logicalRect.width(), 1),
                   withAlpha(ink, 0.45));
        }
    }
}

void QCPIntervals::appendRowNames(const QRect& axisRect)
{
    const QFontMetricsF fm = QCP::paintedMetricsF(mParentPlot->font());
    const QRectF logicalRect = logicalAxisRect(axisRect);
    for (int lane : mLayout->displayLanes())
    {
        if (lane >= static_cast<int>(mRowCategories.size()))
            continue;
        for (int k = 0; k < static_cast<int>(mRowCategories[lane].size()); ++k)
            if (const auto band = rowBand(lane, k))
            {
                const QString name = mCategoryNames.value(mRowCategories[lane][k]);
                mRowNames.emplace_back(
                    fromLogical(QRectF(logicalRect.left() + 3, band->top,
                                       fm.horizontalAdvance(name) + 6, band->bottom - band->top)),
                    name);
            }
    }
}

QPolygonF QCPIntervals::barShape(const qcp::intervals::PixelBar& bar) const
{
    const QRectF rect(QPointF(bar.x0, bar.y0), QPointF(bar.x1, bar.y1));
    QPolygonF shape;
    if (bar.instant)
    {
        const QPointF m = rect.center();
        shape = QPolygonF(
            { m + QPointF(0, -4), m + QPointF(4, 0), m + QPointF(0, 4), m + QPointF(-4, 0) });
    }
    else if (mStyle == Style::Wave)
        shape = qcp::intervals::busShape(rect, std::min(kWaveSlant, rect.height() / 2));
    else
        shape = rectPolygon(rect);
    if (!verticalKey())
        return shape;
    QPolygonF screen;
    screen.reserve(shape.size());
    for (const QPointF& point : shape)
        screen.append(fromLogical(point));
    return screen;
}

bool QCPIntervals::sameLabelAsLastBar(const std::vector<qcp::intervals::PixelBar>& bars,
                                      qsizetype row) const
{
    if (bars.empty() || bars.back().row == -1 || mColumns.labels.isEmpty())
        return false;
    return mColumns.labels[bars.back().row] == mColumns.labels[row];
}

void QCPIntervals::appendLaneBars(std::vector<qcp::intervals::PixelBar>& bars, int lane,
                                  const QCPLaneBand& band) const
{
    const QCPRange range = keyAxisRaw()->range();
    const auto& rows = mLanes[lane];
    const double inset = mStyle == Style::Wave ? kWaveInset : 1;
    const auto [begin, end] = qcp::intervals::candidateRange(rows, range.lower, range.upper);
    for (qsizetype i = begin; i < end; ++i)
    {
        const qsizetype row = rows.rows[i];
        if (mColumns.stop[row] < range.lower)
            continue;
        const QCPLaneBand rows = mStack != StackMode::None ? *rowBand(lane, subRowOf(row)) : band;
        qcp::intervals::appendMerged(
            bars, qcp::intervals::toPixelBar(keyAxisRaw()->coordToPixel(mColumns.start[row]),
                                             keyAxisRaw()->coordToPixel(mColumns.stop[row]),
                                             rows.top + inset, rows.bottom - inset,
                                             mColumns.category[row], row),
            sameLabelAsLastBar(bars, row));
    }
}

//! The label sits in the visible part of its bar, so a long interval keeps its text while
//! panning; it is elided, or left out when not even a few characters fit.
void QCPIntervals::appendLabelRect(const qcp::intervals::PixelBar& bar)
{
    if (mColumns.labels.isEmpty() || bar.instant)
        return;
    const QString& text = mColumns.labels[bar.row];
    if (text.isEmpty())
        return;
    const QRect axisRect = axisRectOf(keyAxisRaw())->rect();
    const double start = verticalKey() ? axisRect.top() : axisRect.left();
    const double end = verticalKey() ? axisRect.bottom() : axisRect.right();
    const double left = std::max(bar.x0, start);
    const double right = std::min(bar.x1, end);
    const double ends = mStyle == Style::Wave ? 2 * kWaveSlant : 0;
    const auto fitted = qcp::intervals::fittedLabel(QCP::paintedMetricsF(mParentPlot->font()), text,
                                                    right - left - ends - 4);
    if (fitted)
        mLabelRects.push_back(
            { fromLogical(QRectF(QPointF(left, bar.y0), QPointF(right, bar.y1))), bar.row, *fitted });
}

double QCPIntervals::fillOpacity() const
{
    return mLayout->placement() == QCPLaneLayout::Placement::Strip ? 0.7 : 1.0;
}

QColor QCPIntervals::fillColor(int category) const
{
    QColor c = categoryColor(category);
    c.setAlphaF(c.alphaF() * fillOpacity());
    return c;
}

void QCPIntervals::setForbidOverlap(bool forbid)
{
    const QCPEmissionScope scope;
    if (forbid == mForbid)
        return;
    mForbid = forbid;
    qcpEmit(this, mParentPlot, &QCPIntervals::forbidOverlapChanged, mForbid);
}

void QCPIntervals::setStyle(Style style)
{
    const QCPEmissionScope scope;
    if (mStyle == style)
        return;
    update(); // it marks the label layer too
    mStyle = style;
    qcpEmit(this, mParentPlot, &QCPIntervals::styleChanged, mStyle);
}

void QCPIntervals::drawLabels(QCPPainter* painter)
{
    mLabelRects.clear();
    mRowNames.clear();
    // No label text, no second scan of the bars: the labels are the only reason this layer reads
    // the geometry at all.
    if (!mColumns.labels.isEmpty())
        for (const auto& bar : labelBars())
        {
            // Merged bars (row == -1, see appendMerged) never get a label: it's ambiguous which
            // source row's text a bar spanning several rows would show.
            if (bar.row != -1)
                appendLabelRect(bar);
        }
    if (mStack == StackMode::Category)
        appendRowNames(axisRectOf(keyAxisRaw())->rect());
    painter->setPen(keyAxisRaw()->tickLabelColor());
    const auto drawAlong = [this, painter](const QRectF& box, const QString& text)
    {
        if (!verticalKey())
        {
            painter->drawText(box, Qt::AlignCenter, text);
            return;
        }
        painter->save();
        painter->translate(box.center());
        painter->rotate(-90);
        const QRectF local(-box.height() / 2, -box.width() / 2, box.height(), box.width());
        painter->drawText(local, Qt::AlignCenter, text);
        painter->restore();
    };
    for (const auto& label : mLabelRects)
        drawAlong(label.rect, label.text);
    for (const auto& [box, name] : mRowNames)
    {
        painter->fillRect(box, withAlpha(mParentPlot->backgroundBrush().color(), 0.85));
        drawAlong(box, name);
    }
}

bool QCPIntervals::drawsLaneNames() const
{
    if (!mLayout || mLayout->placement() != QCPLaneLayout::Placement::Strip)
        return false;
    for (QCPPlottable* plottable : mParentPlot->plottablesRaw())
        if (auto* other = qobject_cast<QCPIntervals*>(plottable);
            other && other->mLayout == mLayout && other->realVisibility())
            return other == this;
    return false;
}

void QCPIntervals::drawLaneNames(QCPPainter* painter) const
{
    const QRect rect = axisRectOf(keyAxisRaw())->rect();
    const QRectF logicalRect = logicalAxisRect(rect);
    painter->setPen(keyAxisRaw()->tickLabelColor());
    const QStringList names = mLayout->laneNames();
    for (int lane = 0; lane < names.size(); ++lane)
        if (const auto band = mLayout->laneBand(lane, laneLayoutRect(rect)))
        {
            const QRectF box(fromLogical(QRectF(logicalRect.left() + 3, band->top,
                                                logicalRect.width() / 3.0, band->bottom - band->top)));
            if (!verticalKey())
            {
                const QRectF text = painter->boundingRect(box, Qt::AlignVCenter | Qt::AlignLeft, names[lane]);
                painter->fillRect(text.adjusted(-3, 0, 3, 0),
                                  withAlpha(mParentPlot->backgroundBrush().color(), 0.85));
                painter->drawText(box, Qt::AlignVCenter | Qt::AlignLeft, names[lane]);
                continue;
            }
            painter->save();
            painter->translate(box.center());
            painter->rotate(-90);
            const QRectF local(-box.height() / 2, -box.width() / 2, box.height(), box.width());
            const QRectF text = painter->boundingRect(local, Qt::AlignVCenter | Qt::AlignRight, names[lane]);
            painter->fillRect(text.adjusted(-3, 0, 3, 0),
                              withAlpha(mParentPlot->backgroundBrush().color(), 0.85));
            painter->drawText(local, Qt::AlignVCenter | Qt::AlignRight, names[lane]);
            painter->restore();
        }
}
