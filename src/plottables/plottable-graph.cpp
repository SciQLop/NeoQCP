#include "plottable-graph.h"
#include "../axis/axis.h"
#include "../core.h"
#include "../datasource/data-feed.h"
#include "../datasource/feed-channel.h"
#include "../datasource/graph-resampler.h"
#include "../datasource/resampled-datasource.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include "../layoutelements/layoutelement-legend-group.h"
#include "../misuse.h"
#include "../painting/draw-context.h"
#include "../painting/painter.h"
#include "../painting/plottable-rhi-layer.h"
#include "../painting/rhi-utils.h"
#include "../datasource/marker-rows.h"
#include "../painting/scatter-rhi-layer.h"
#include "../painting/viewport-offset.h"
#include "../selectiondecorator-bracket.h"
#include "../vector2d.h"
#include "nearest-row.h"
#include "plottable-draw-utils.h"
#include "plottable-l1-cache.h"
#include "plottable-linestyle.h"
#include <QPointer>
#include <algorithm>
#include <climits>
#include <cmath>
#include <concepts>
#include <numeric>
#include <optional>
#include <typeinfo>
#include <utility>

static void ensureL1Transform(QCPGraphPipeline& pipeline, qsizetype sourceSize,
                              int colCount, std::shared_ptr<std::atomic<bool>> wantOrigin,
                              const QCPScale& gapSpace);
static bool isAboveResampleThreshold(const QCPDataSource& src);

/*! \fn void QCPGraph::deferredDataSwapChanged(bool deferredDataSwap)

  This signal is emitted when \ref deferredDataSwap changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPGraph::gapThresholdChanged(double gapThreshold)

  This signal is emitted when \ref gapThreshold changes, after the plot delivers its deferred
  signals.
*/

QCPGraph::QCPGraph(QCP::Capabilities required)
        : QCPLine(required), mPipeline(nullptr, this)
{
    // The graph list, the legend row and the axes are wired when the graph is added: adoption
    // registers it (registerGraph included), addToLegend() is virtual by then, and
    // systemDidChange() calls followAxes().
    connect(&mPipeline, &QCPGraphPipeline::finished,
            this, [this](uint64_t gen) { onL1Ready(gen); });
    connect(&mPipeline, &QCPGraphPipeline::busyChanged,
            this, [this](bool) { updateEffectiveBusy(); });

    mViewportDebounce.setSingleShot(true);
    mViewportDebounce.setInterval(150);
    connect(&mViewportDebounce, &QTimer::timeout, this, &QCPGraph::redrawMovedLines);
}

QCPGraph::~QCPGraph()
{
    beginTeardown(this);
    closeFeed(); // an event loop a slot opens below must not feed a half-destroyed graph
    // Every part this level hands out is a member, freed right after this body - before the base
    // class reports the graph's destruction and before the pipeline member, whose destroyed() a slot
    // may read them from. Declare them gone first: the data source, the L1 cache and the L2 bins.
    beginPartsFreed<QCPGraph>();
    mDataSource.reset();
}

bool QCPGraph::drawsInDataSpace() const
{
    return mSystem && mSystem->kind() != QCPTransform::Kind::Cartesian;
}

// The axis the frame draws in is the system's own: on a cartesian system that is the key axis the
// graph was given, and on a user system it is the axis its reader sees, which is the space a step
// has to be measured in - keyAxisRaw() resolves no axis there.
QCPScale QCPGraph::shownKeyScale() const
{
    const QCPAxisBase* axis = keyAxisBase();
    return axis ? axis->scale() : QCPScale();
}

bool QCPGraph::areaIsAxisRect() const
{
    return mSystem && qobject_cast<QCPAxisRect*>(mSystem->area());
}

bool QCPGraph::colourNeedsAScale() const
{
    return drawsInDataSpace() && !areaIsAxisRect() && !hasUserColorScale();
}

double QCPGraph::dataSpaceBaseline() const
{
    // 2.x closes toward zero: on a linear axis that is value 0, on a log axis the range bound on
    // zero's side (upper on a negative range, lower on a positive one).
    const QCPAxis* valueAxis = qobject_cast<const QCPAxis*>(valueAxisBase());
    if (valueAxis && valueAxis->scale().isLog())
    {
        const QCPRange range = valueAxis->range();
        return range.upper < 0 ? range.upper : range.lower;
    }
    return 0.0;
}

std::optional<double> QCPGraph::impulseBaseline() const
{
    // Drawing decides per component: a component set to impulse draws stems even when the graph's
    // own style is a line, and a graph whose visible components all draw lines has none (I-3).
    const bool impulses = std::any_of(mComponents.cbegin(), mComponents.cend(),
                                      [](const QCPLineComponent& c) {
                                          return c.visible && c.lineStyle == lsImpulse;
                                      });
    if (!impulses)
        return std::nullopt;
    // On a log value axis the baseline is the current bound nearer zero, not a data value: holding
    // it in the fit would make the fit depend on the range it replaces, so it takes no part (I-2).
    const QCPAxis* valueAxis = qobject_cast<const QCPAxis*>(valueAxisBase());
    if (valueAxis && valueAxis->scale().isLog())
        return std::nullopt;
    return 0.0;
}

double QCPGraph::dataSpaceFillValue(double value) const
{
    const QCPAxis* valueAxis = qobject_cast<const QCPAxis*>(valueAxisBase());
    return valueAxis ? qcp::fill::fillValue(*valueAxis, value) : value;
}

quint64 QCPGraph::dependencyRevision() const
{
    // B4: on the data-space branch the recording reads the system's key window and its baseline,
    // so a mapping change has to make it stale even though no data or style moved.
    return drawsInDataSpace() ? qHashMulti(0, mRevision, mSystem->revision()) : mRevision;
}

// The axes belong to the plot it is leaving: their changes are no longer its own.
void QCPGraph::didLeavePlot()
{
    for (const auto& link : std::exchange(mAxisLinks, {}))
        disconnect(link);
}

// A retired graph draws nothing more: the pan that would rebuild its bins, and the resample that
// would install a recording, must not touch it (QCPTeardown::retireParts).
void QCPGraph::retireParts()
{
    mViewportDebounce.stop();
    mPipeline.retire();
    mCopyIsOfTheViewedRows = false; // it still runs, and is dropped when it ends
    QCPPlottable::retireParts();
}

void QCPGraph::followAxes()
{
    for (const auto& link : std::exchange(mAxisLinks, {}))
        disconnect(link);
    if (keyAxisRaw())
    {
        mAxisLinks << connect(keyAxisRaw(), &QCPAxis::rangeChanged, this,
                              &QCPGraph::onViewportChanged);
        mAxisLinks << connect(keyAxisRaw(), &QCPAxis::scaleChanged, this,
                              [this] { onKeyScaleChanged(); });
    }
    if (valueAxisRaw())
        mAxisLinks << connect(valueAxisRaw(), &QCPAxis::scaleChanged, this,
                              [this] { linesChanged(); });
    linesChanged(); // pixels computed for the old axes mean nothing on the new ones
    // An axis change inside the cartesian branch keeps the L1 only while gaps are measured in the
    // same space. A job already in flight matters as much as a cache -- it was made from a closure
    // baked in the old space.
    if ((mL1Cache || mPipeline.hasTransform()) && !measuresGapsLikeTheL1())
        restartL1Cache();
}

// The L1 job is viewport independent: the space it measures gaps in is captured here, so an axis
// with another one needs a new closure.
void QCPGraph::bakeL1Transform(const QCPDataSource& src)
{
    mL1GapSpace = qcp::algo::gapSpaceOf(keyAxisRaw() ? keyAxisRaw()->scale() : QCPScale());
    ensureL1Transform(mPipeline, src.size(), src.columnCount(), mWantOrigin, mL1GapSpace);
}

bool QCPGraph::measuresGapsLikeTheL1() const
{
    return qcp::algo::gapSpaceOf(keyAxisRaw() ? keyAxisRaw()->scale() : QCPScale()) == mL1GapSpace;
}

// The gap ratios of a summary hold in one space only. In another one they are wrong, not stale, so
// the summary goes and a job of the old space must never be installed -- the accepted generation
// moves, as dataChanged() moves it.
void QCPGraph::restartL1Cache()
{
    dropSummary(drawsRawRows());
    mL2Result.reset();
    if (drawsInDataSpace() || !mDataSource)
    {
        linesChanged();
        return;
    }
    if (mPendingSource)
    {
        // The staged source needs its own job in the new space; re-staging gives it a fresh
        // generation, so the result of the old one can never be committed.
        auto pending = mPendingSource;
        auto colours = std::move(mPendingColorValues);
        stagePendingSource(std::move(pending));
        mPendingColorValues = std::move(colours);
        linesChanged();
        return;
    }
    mNeedsResampling = isAboveResampleThreshold(*mDataSource);
    bakeL1Transform(*mDataSource);
    if (!mPipeline.hasTransform())
    {
        // Below the resample threshold there is nothing to bin again: the pixels of the old scale
        // are stale, not the data. Replotting here ran once per graph on a shared axis, inside the
        // setScale() that changed it; a scale change only dirties what it draws.
        mAcceptedGeneration = firstGenerationToAccept();
        linesChanged();
        return;
    }
    const QPointer<QCPGraph> alive(this);
    mPipeline.onDataChanged();
    if (!alive)
        return; // a busyChanged slot deleted this graph
    mAcceptedGeneration = mPipeline.currentGeneration();
    linesChanged();
}

void QCPGraph::systemDidChange()
{
    // B2: the pipeline belongs to the cartesian branch. Entering a user system drops its L1/L2 and
    // starts nothing; leaving one re-arms it for the displayed source. An axis change within the
    // cartesian branch is not a branch change: its L1 survives and followAxes() only dirties L2.
    followAxes();
    const bool dataSpace = drawsInDataSpace();
    if (dataSpace)
    {
        if (!mPipelineBypassed)
        {
            setSummary(nullptr);
            mL2Result.reset();
        }
        mPipelineBypassed = true;
        mNeedsResampling = false;
        mPipeline.clearTransform();
        mPipeline.setSource(nullptr);
        mAcceptedGeneration = firstGenerationToAccept();
        // I1: the job a pending source started on the cartesian branch has nothing to deliver to
        // this branch, and the staged source needs no L1 here. It is shown by the next swap.
        if (mPendingSource)
        {
            mPendingL1.reset();
            markPendingReady();
        }
        linesChanged();
        return;
    }
    if (!std::exchange(mPipelineBypassed, false))
        return; // a change within the cartesian branch
    setSummary(nullptr);
    mL2Result.reset();
    mRawRowsOnScreen = false; // no frame of this branch has drawn them yet
    mNeedsResampling = mDataSource && isAboveResampleThreshold(*mDataSource);
    // I2: returning to cartesian with a staged source re-stages that source, so its job carries
    // its own generation and its L1 can never be the displayed source's. Colour values stashed for
    // the staged source survive the re-stage.
    if (mPendingSource)
    {
        auto pending = mPendingSource;
        auto colours = std::move(mPendingColorValues);
        stagePendingSource(std::move(pending));
        mPendingColorValues = std::move(colours);
        linesChanged();
        return;
    }
    if (mDataSource)
    {
        bakeL1Transform(*mDataSource);
        const QPointer<QCPGraph> alive(this);
        mPipeline.setSource(mDataSource);
        if (!alive)
            return;
        mAcceptedGeneration = firstGenerationToAccept();
    }
    else
    {
        mPipeline.clearTransform();
        mPipeline.setSource(nullptr);
        mAcceptedGeneration = firstGenerationToAccept();
    }
    linesChanged();
}

// A finished resample, a rebuilt L2 or the settle after a pan changes what the recording says
// without changing the object: the revision is what the adapter watches, and the layer is painted
// again so it is asked for one.
void QCPGraph::linesChanged()
{
    ++mRevision;
    if (mLayer)
        mLayer->markDirty();
    // A graph filled to a component of this one draws this data: mark it wherever its layer is.
    markDependentsDirty();
}

QCPDataSourceOps<QCPGraph, QCPDataSource> QCPGraph::dataSource() const
{
    return QCPDataSourceOps<QCPGraph, QCPDataSource>(
        const_cast<QCPGraph*>(this),
        [](const QCPGraph& graph) -> QCPDataSource* { return graph.mDataSource.get(); });
}

void QCPGraph::setDataSource(std::unique_ptr<QCPDataSource> source)
{
    update();
    setDataSource(std::shared_ptr<QCPDataSource>(std::move(source)));
}

static void ensureL1Transform(QCPGraphPipeline& pipeline, qsizetype sourceSize,
                              int colCount, std::shared_ptr<std::atomic<bool>> wantOrigin,
                              const QCPScale& gapSpace)
{
    const bool needsResampling = colCount > 0
        && static_cast<int64_t>(sourceSize) * colCount >= qcp::algo::kResampleThreshold;
    if (needsResampling)
    {
        // The L1 job is viewport independent, so the space of the gaps reaches it through the
        // transform, not through the job's viewport (which is the default one). Re-baked on every
        // call: the axis' scale may have changed since the last one.
        pipeline.setTransform(TransformKind::ViewportIndependent,
            [wantOrigin, gapSpace](const QCPDataSource& src,
                                   const ViewportParams& vp,
                                   std::any& cache) -> std::shared_ptr<QCPDataSource> {
                ViewportParams scaled = vp;
                scaled.keyScale = gapSpace;
                return qcp::algo::buildL1Cache(src, scaled, cache, wantOrigin->load());
            });
    }
    else if (pipeline.hasTransform())
    {
        pipeline.clearTransform();
    }
}

static bool isAboveResampleThreshold(const QCPDataSource& src)
{
    return src.columnCount() > 0
        && static_cast<int64_t>(src.size()) * src.columnCount() >= qcp::algo::kResampleThreshold;
}

void QCPGraph::setDataSource(std::shared_ptr<QCPDataSource> source)
{
    // Any source installed this way is not the graph's: addData() appends only to the growable
    // source setData() built.
    mOwnedSource.reset();
    installSource(std::move(source));
}

void QCPGraph::setOwnedSource(std::shared_ptr<QCPGrowableDataSource> source)
{
    mOwnedSource = source;
    installSource(std::move(source));
}

void QCPGraph::installSource(std::shared_ptr<QCPDataSource> source)
{
    // Dropping the colour scale signals colorScaleChanged: deliver it once this graph is done,
    // so a slot may delete it.
    const QCPEmissionScope scope;
    mRoomCopyFailed = false;
    mCopyIsOfTheViewedRows = false;
    mFirstJobOnOwnRows = 0; // the old summary goes with its rows
    endWaitForRoom();
    // Keep the displayed geometry (and its GPU translation) alive while the
    // replacement is prepared; the plot commits it in one debounced swap.
    const bool canDefer = mDeferredDataSwap && source && mDataSource && hasRenderedRange()
        && mParentPlot;
    if (canDefer)
        stagePendingSource(std::move(source));
    else
        applySourceNow(std::move(source));
}

std::shared_ptr<QCPGrowableDataSource> QCPGraph::ownedSourceForAppend() const
{
    if (mPendingSource)
    {
        if (mOwnedSource && mPendingSource == mOwnedSource)
            return mOwnedSource;
        QCP_CHECK_OR_RETURN(false, "adding or removing data needs a source the graph owns", {});
    }
    if (!mDataSource)
        return {}; // no data yet: addData() starts the owned source
    if (mOwnedSource && mDataSource == mOwnedSource)
        return mOwnedSource;
    QCP_CHECK_OR_RETURN(false, "adding or removing data needs a source the graph owns", {});
}

void QCPGraph::ownedSourceChanged()
{
    // The size rule may drop the colour scale, and columns that go give their error bounds back to the
    // legend: deliver once this graph is done, so a slot may delete it.
    const QCPEmissionScope scope;
    const bool summaryFollows = !mOwnedSource->lastEdit().other && !drawsInDataSpace()
        && isAboveResampleThreshold(*mOwnedSource);
    if (mPendingSource && summaryFollows)
        stagedRowsStreamed();
    else if (mPendingSource)
        stagePendingSource(std::shared_ptr<QCPDataSource>(mPendingSource)); // a new generation
    else if (summaryFollows)
        shownRowsStreamed();
    else
        dataChanged();
}

void QCPGraph::shownRowsStreamed()
{
    shownRowsChanged();
    if (mL1Cache && mL1Cache->hasRowNumbers)
        mWantOrigin->store(true); // a job keeps them too: new colour values will need them
    const QPointer<QCPGraph> alive(this);
    if (mL1Cache || !jobIsOnItsWay(mAcceptedGeneration))
        followShownRows(mL1Cache ? mL1Cache : summaryToFill());
    if (alive) // a busyChanged slot may have deleted this graph
        emitDataCommitted();
}

void QCPGraph::stagedRowsStreamed()
{
    mPendingColorValues.reset(); // they were for another number of rows
    syncComponentCount(mPendingSource.get());
    bakeL1Transform(*mPendingSource);
    const auto present = mPendingL1.value_or(nullptr);
    if (present || !jobIsOnItsWay(mPendingGeneration))
        followStagedRows(present ? present : summaryToFill());
}

void QCPGraph::followShownRows(std::shared_ptr<qcp::algo::RowSummary> summary)
{
    auto followed = qcp::followStream(std::move(summary), *mOwnedSource, mWantOrigin->load());
    // The rows of the bins on screen may have moved: they give no colour any more.
    if (!followed.summary)
        mL2HasOrigin = false;
    if (followed.summary)
        setSummary(std::move(followed.summary));
    else if (followed.wantsJob)
        waitForSummary();
    else
        useNoSummary();
    if (followed.wantsJob)
        requestSummary(mAcceptedGeneration); // last: a slot may delete this graph
}

void QCPGraph::followStagedRows(std::shared_ptr<qcp::algo::RowSummary> summary)
{
    auto followed = qcp::followStream(std::move(summary), *mOwnedSource, mWantOrigin->load());
    // With nothing to draw from yet, the swap waits for the job. After a job without a summary it
    // does not: the raw rows are drawn until a later one has it.
    const bool drawsRawRows = mPendingL1 && !*mPendingL1;
    mPendingReady = followed.summary || !followed.wantsJob || drawsRawRows;
    mPendingL1.reset();
    if (mPendingReady)
    {
        mPendingL1 = std::move(followed.summary);
        markPendingReady();
    }
    if (followed.wantsJob)
        requestSummary(mPendingGeneration); // last: a slot may delete this graph
}

std::shared_ptr<qcp::algo::RowSummary> QCPGraph::summaryToFill() const
{
    auto summary = std::make_shared<qcp::algo::RowSummary>();
    summary->firstRow = mOwnedSource->firstRowNumber();
    summary->gapSpace = mL1GapSpace;
    summary->hasRowNumbers = mWantOrigin->load();
    return summary;
}

void QCPGraph::requestSummary(uint64_t acceptedGeneration)
{
    if (!jobIsOnItsWay(acceptedGeneration))
        mPipeline.onDataChanged();
}

bool QCPGraph::jobIsOnItsWay(uint64_t acceptedGeneration) const
{
    return mPipeline.isBusy() && mPipeline.currentGeneration() >= acceptedGeneration;
}

bool QCPGraph::editOwnedSource(
    const std::function<bool(QCPGrowableDataSource&)>& edit)
{
    if (!mOwnedSource || !edit(*mOwnedSource))
        return false;
    const auto& done = mOwnedSource->lastEdit();
    if (!done.other && done.added == 0 && done.removedFront == 0)
        return false; // an empty block
    endWaitForRoom();
    const bool hasAppended = done.added > 0;
    const auto edited = mOwnedSource;
    const QPointer<QCPGraph> alive(this);
    ownedSourceChanged(); // first: when the copy cannot be started, the graph shows its rows all the same
    // A slot may have deleted this graph, or given it other data.
    if (alive && hasAppended && mOwnedSource == edited && edited->needsRoomAhead())
        startRoomCopy();
    if (alive)
        replaceOldSummary(); // last: a slot may delete this graph
    return true;
}

void QCPGraph::startRoomCopy(qsizetype waiting)
{
    if (mOwnedSource && !mRoomCopyRuns)
        makeOnAWorker(mOwnedSource->roomCopy(waiting));
}

void QCPGraph::makeOnAWorker(QCPGrowableDataSource::RoomCopy toMake)
{
    auto copy = std::make_shared<QCPGrowableDataSource::RoomCopy>(std::move(toMake));
    mPipeline.runOnPool([copy] { copy->make(); },
                        [this, copy]() mutable { roomCopyEnded(std::move(copy)); });
    mRoomCopyRuns = true; // not before: an append would wait for a copy that could not be started
}

// Whichever rows are not used any more die with the copy. Freeing many takes time, and freeing an array
// of Python's takes its lock.
static void freeOnAWorker(std::shared_ptr<QCPGrowableDataSource::RoomCopy> copy)
{
    QCPPipelineScheduler::sharedPool()->start([copy = std::move(copy)] { });
}

void QCPGraph::roomCopyEnded(std::shared_ptr<QCPGrowableDataSource::RoomCopy> copy)
{
    const QCPEmissionScope scope; // a take-over signals, and a slot may delete this graph
    mRoomCopyRuns = false;
    // Neither holds when the graph has other rows by now: the copy, or its failure, says nothing about them.
    if (std::exchange(mCopyIsOfTheViewedRows, false))
        mRoomCopyFailed = !takeOver(*copy);
    else if (mOwnedSource && mOwnedSource->isCopiedBy(*copy))
        mRoomCopyFailed = !mOwnedSource->adopt(*copy);
    endWaitForRoom();
    replaceOldSummaryLater();
    freeOnAWorker(std::move(copy));
}

bool QCPGraph::waitForRoom(qsizetype rows)
{
    const bool appendsToOwnRows = mOwnedSource && editedSource() == mOwnedSource;
    if (!appendsToOwnRows || !mOwnedSource->needsRoomFirst(rows) || mRoomCopyFailed)
        return false;
    startRoomCopy(rows); // first: when it throws, nothing waits
    holdFeed();
    return true;
}

void QCPGraph::holdFeed()
{
    feedChannel()->hold();
    mFeedWaitsForRoom = true;
}

bool QCPGraph::viewsItsRows() const
{
    return acceptsAppend() && editedSource() && editedSource() != mOwnedSource;
}

bool QCPGraph::waitForOwnRows(qsizetype rows)
{
    if (!viewsItsRows() || mRoomCopyFailed)
        return false;
    const auto& viewed = editedSource();
    if (QCPGrowableDataSource::movesOnTheSpot(viewed->size(), viewed->columnCount()))
        return false;
    // A copy that runs already is of these rows, or of earlier ones: then this call asks again after it.
    if (!mRoomCopyRuns)
    {
        makeOnAWorker(QCPGrowableDataSource::roomCopyOf(
            qcp::detail::sourceForJob(std::shared_ptr<const QCPDataSource>(viewed)), rows));
        mCopyIsOfTheViewedRows = true;
    }
    holdFeed();
    return true;
}

bool QCPGraph::ownRowsNow(qsizetype rows)
{
    if (!viewsItsRows())
        return true;
    if (mRoomCopyFailed)
        return false;
    const QCPEmissionScope scope; // the take-over signals, and a slot may delete this graph
    auto copy = std::make_shared<QCPGrowableDataSource::RoomCopy>(QCPGrowableDataSource::roomCopyOf(
        qcp::detail::sourceForJob(std::shared_ptr<const QCPDataSource>(editedSource())), rows));
    const bool isOwned = qcp::detail::succeeds([&] { copy->make(); }) && takeOver(*copy);
    mRoomCopyFailed = !isOwned;
    if (isOwned)
    {
        endWaitForRoom();
        replaceOldSummaryLater();
    }
    freeOnAWorker(std::move(copy));
    return isOwned;
}

// What is of the same rows stays: the bins, the colours, the selection, a job that runs. So does the summary,
// but the caller may have changed the viewed values since a job read them: see replaceOldSummary().
bool QCPGraph::takeOver(QCPGrowableDataSource::RoomCopy& copy)
{
    auto own = copy.takeSource();
    if (!own)
        return false;
    own->setGapThreshold(mGapThreshold); // it may have changed since the copy was asked for
    mCopyIsOfTheViewedRows = false;
    mOwnedSource = own;
    mPipeline.replaceSource(own);
    if (mPipeline.hasTransform() && (editedSummary() || mPipeline.isBusy()))
        mFirstJobOnOwnRows = mPipeline.currentGeneration() + 1;
    mExport = {};
    if (mPendingSource)
        mPendingSource = std::move(own); // its commit will signal
    else
    {
        mDataSource = std::move(own);
        linesChanged(); // the ones on screen may be of the values before the change
        emitDataCommitted();
    }
    return true;
}

std::shared_ptr<qcp::algo::RowSummary> QCPGraph::editedSummary() const
{
    return mPendingSource ? mPendingL1.value_or(nullptr) : mL1Cache;
}

// The old summary stays, with the line, until the job lands. A slot may delete this graph.
void QCPGraph::replaceOldSummary()
{
    // Too few rows are left for a summary. Without a transform a new generation has no job, and rows that come
    // later would wait for one: see jobIsOnItsWay().
    if (!mPipeline.hasTransform())
        mFirstJobOnOwnRows = 0;
    if (mFirstJobOnOwnRows > mPipeline.currentGeneration())
        mPipeline.onDataChanged();
}

// After the edit that needed the rows, which asks itself when it changes any: a job shares the rows, and a
// removal would then have to copy them.
void QCPGraph::replaceOldSummaryLater()
{
    QMetaObject::invokeMethod(this, [this] { replaceOldSummary(); }, Qt::QueuedConnection);
}

// With \a made, the summary of a job that has read the graph's own rows, the old one is of no use, but it may
// know rows that came since. Without, the rows give none, and an old one must not stand for them.
void QCPGraph::dropOldSummary(qcp::algo::RowSummary* made)
{
    mFirstJobOnOwnRows = 0;
    const auto old = editedSummary();
    if (!old)
        return;
    if (made)
    {
        qcp::catchUp(*made, *mOwnedSource);
        qcp::catchUpWith(*old, *made, *mOwnedSource);
    }
    if (mPendingSource)
        mPendingL1 = nullptr;
    else
        setSummary(nullptr);
}

bool qcp::detail::waitForOwnRows(QCPGraph& graph, qsizetype rows)
{
    return graph.waitForOwnRows(rows);
}

bool qcp::detail::ownRowsNow(QCPGraph& graph, qsizetype rows)
{
    return graph.ownRowsNow(rows);
}

bool qcp::detail::waitForRoom(QCPGraph& graph, qsizetype rows)
{
    return graph.waitForRoom(rows);
}

void QCPGraph::endWaitForRoom()
{
    if (std::exchange(mFeedWaitsForRoom, false))
        feedChannel()->release();
}

void QCPGraph::setData(const QVector<double>& keys, const QVector<double>& values,
                            bool alreadySorted)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, );
    QCP_CHECK_OR_RETURN(keys.size() == values.size(),
                        "keys and values have different sizes");
    auto source = std::make_shared<QCPGrowableDataSource>(
        std::vector<double>(keys.begin(), keys.end()),
        std::vector<std::vector<double>>{std::vector<double>(values.begin(), values.end())},
        alreadySorted);
    if (source->size() != keys.size() || source->columnCount() != 1)
        return; // the source refused the shape or a non-finite key: no change
    setOwnedSource(std::move(source));
}

void QCPGraph::setData(std::vector<double> keys, std::vector<double> values,
                       bool alreadySorted)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, );
    const auto keyCount = keys.size();
    QCP_CHECK_OR_RETURN(keyCount == values.size(), "keys and values have different sizes");
    std::vector<std::vector<double>> columns;
    columns.push_back(std::move(values)); // not {std::move(values)}: a braced list copies
    auto source = std::make_shared<QCPGrowableDataSource>(std::move(keys),
                                                               std::move(columns), alreadySorted);
    if (source->size() != static_cast<qsizetype>(keyCount) || source->columnCount() != 1)
        return; // the source refused the shape or a non-finite key: no change
    setOwnedSource(std::move(source));
}

void QCPGraph::addData(const QVector<double>& keys, const QVector<double>& values,
                            bool alreadySorted)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, );
    QCP_CHECK_OR_RETURN(acceptsAppend(), "addData needs a source the graph owns");
    auto owned = ownedSourceForAppend();
    if (!owned && (mDataSource || mPendingSource))
        return; // a non-owned source: ownedSourceForAppend() reported it
    QCP_CHECK_OR_RETURN(keys.size() == values.size(),
                        "keys and values have different sizes");
    if (owned)
    {
        QCP_CHECK_OR_RETURN(owned->columnCount() == 0 || owned->columnCount() == 1,
                            "a one-column addData needs a one-column graph");
        QCP_CHECK_OR_RETURN(owned->columnCount() > 0 || owned->size() == 0,
                            "a graph with rows and no value columns takes no addData");
    }

    if (!owned)
    {
        auto source = std::make_shared<QCPGrowableDataSource>();
        if (!source->append(keys, std::vector<QVector<double>>{values}, alreadySorted))
            return;
        setOwnedSource(std::move(source));
        return;
    }
    if (!editOwnedSource(
            [&](QCPGrowableDataSource& source)
            { return source.append(keys, std::vector<QVector<double>>{values}, alreadySorted); }))
        return;
}

void QCPGraph::addData(double key, double value)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, );
    QCP_CHECK_OR_RETURN(acceptsAppend(), "addData needs a source the graph owns");
    auto owned = ownedSourceForAppend();
    if (!owned && (mDataSource || mPendingSource))
        return;
    QCP_CHECK_OR_RETURN(std::isfinite(key), "keys must be finite");
    if (owned)
    {
        QCP_CHECK_OR_RETURN(owned->columnCount() == 0 || owned->columnCount() == 1,
                            "a single point needs a one-column graph");
        QCP_CHECK_OR_RETURN(owned->columnCount() > 0 || owned->size() == 0,
                            "a graph with rows and no value columns takes no addData");
    }
    const double values[] = { value };
    if (!owned)
    {
        auto source = std::make_shared<QCPGrowableDataSource>();
        if (!source->append(key, std::span<const double>(values, 1)))
            return;
        setOwnedSource(std::move(source));
        return;
    }
    if (!editOwnedSource(
            [&](QCPGrowableDataSource& source)
            { return source.append(key, std::span<const double>(values, 1)); }))
        return;
}

void QCPGraph::addData(const QVector<double>& keys, std::vector<QVector<double>> columns,
                            bool alreadySorted)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, );
    QCP_CHECK_OR_RETURN(acceptsAppend(), "addData needs a source the graph owns");
    auto owned = ownedSourceForAppend();
    if (!owned && (mDataSource || mPendingSource))
        return;
    QCP_CHECK_OR_RETURN(!columns.empty(), "addData needs at least one value column");
    for (const auto& column : columns)
        QCP_CHECK_OR_RETURN(column.size() == keys.size(),
                            "keys and a value column have different sizes");
    if (owned)
    {
        QCP_CHECK_OR_RETURN(owned->columnCount() == 0
                                || owned->columnCount() == static_cast<int>(columns.size()),
                            "the value column count does not match the graph's");
        QCP_CHECK_OR_RETURN(owned->columnCount() > 0 || owned->size() == 0,
                            "a graph with rows and no value columns takes no addData");
    }

    if (!owned)
    {
        auto source = std::make_shared<QCPGrowableDataSource>();
        if (!source->append(keys, std::move(columns), alreadySorted))
            return;
        setOwnedSource(std::move(source));
        return;
    }
    if (!editOwnedSource(
            [&](QCPGrowableDataSource& source)
            { return source.append(keys, std::move(columns), alreadySorted); }))
        return;
}

void QCPGraph::removeDataBefore(double key)
{
    QCP_CHECK_OR_RETURN(!std::isnan(key), "a NaN key bounds no rows: nothing to remove");
    removeOwnedRows([key](QCPGrowableDataSource& source) { return source.removeBefore(key); });
}

void QCPGraph::removeDataAfter(double key)
{
    QCP_CHECK_OR_RETURN(!std::isnan(key), "a NaN key bounds no rows: nothing to remove");
    removeOwnedRows([key](QCPGrowableDataSource& source) { return source.removeAfter(key); });
}

void QCPGraph::removeData(double fromKey, double toKey)
{
    QCP_CHECK_OR_RETURN(!std::isnan(fromKey) && !std::isnan(toKey),
                        "a NaN key bounds no rows: nothing to remove");
    removeOwnedRows([fromKey, toKey](QCPGrowableDataSource& source)
                    { return source.removeBetween(fromKey, toKey); });
}

void QCPGraph::removeOwnedRows(const std::function<bool(QCPGrowableDataSource&)>& remove)
{
    QCP_CHECK_OR_RETURN(acceptsAppend(), "removing data needs a source the graph owns");
    // Null: no data yet (nothing to remove), or a source the graph does not own (reported).
    // A removal the source finds nothing for leaves the data as it is.
    if (ownedSourceForAppend())
        if (!editOwnedSource(remove))
            return;
}

void QCPGraph::addData(double key, std::span<const double> values)
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, );
    QCP_CHECK_OR_RETURN(acceptsAppend(), "addData needs a source the graph owns");
    auto owned = ownedSourceForAppend();
    if (!owned && (mDataSource || mPendingSource))
        return;
    QCP_CHECK_OR_RETURN(!values.empty(), "addData needs at least one value");
    QCP_CHECK_OR_RETURN(std::isfinite(key), "keys must be finite");
    if (owned)
    {
        QCP_CHECK_OR_RETURN(owned->columnCount() == 0
                                || owned->columnCount() == static_cast<int>(values.size()),
                            "the value column count does not match the graph's");
        QCP_CHECK_OR_RETURN(owned->columnCount() > 0 || owned->size() == 0,
                            "a graph with rows and no value columns takes no addData");
    }

    if (!owned)
    {
        auto source = std::make_shared<QCPGrowableDataSource>();
        if (!source->append(key, values))
            return;
        setOwnedSource(std::move(source));
        return;
    }
    if (!editOwnedSource([&](QCPGrowableDataSource& source)
                         { return source.append(key, values); }))
        return;
}

QCPGraphFeed QCPGraph::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, QCPGraphFeed());
    return QCPGraphFeed(feedChannel(), this);
}

void QCPGraph::setDeferredDataSwap(bool enabled)
{
    if (enabled == mDeferredDataSwap)
        return;
    const QCPEmissionScope scope;
    mDeferredDataSwap = enabled;
    const QPointer<QCPGraph> alive(this);
    if (!enabled && mPendingSource && !commitPendingData())
    {
        // Not ready yet: apply it now, with the colours set for it, which applySourceNow() drops.
        auto colours = std::move(mPendingColorValues);
        applySourceNow(std::move(mPendingSource));
        if (alive && colours)
            setColorValues(std::move(colours));
    }
    if (alive)
        qcpEmit(this, mParentPlot, &QCPGraph::deferredDataSwapChanged, mDeferredDataSwap);
}

void QCPGraph::applySourceNow(std::shared_ptr<QCPDataSource> source)
{
    const QPointer<QCPGraph> alive(this);
    mPendingSource.reset();
    mPendingL1.reset();
    mPendingColorValues.reset();
    mPendingReady = false;
    mDataSource = std::move(source);
    mRawRowsOnScreen = false; // they were those of the old source
    if (mDataSource)
        mDataSource->setGapThreshold(mGapThreshold);
    applyColorSizeRule(mDataSource ? mDataSource->size() : 0);
    linesChanged();
    mL2HasOrigin = false;
    syncComponentCount(mDataSource.get());
    setSummary(nullptr);
    mL2Result.reset();
    mNeedsResampling = mDataSource && !drawsInDataSpace() && isAboveResampleThreshold(*mDataSource);
    if (drawsInDataSpace() || !mDataSource)
    {
        // B2: the displayed source is drawn directly; no job is started or consulted.
        mPipeline.clearTransform();
        mPipeline.setSource(nullptr);
        mPipelineBypassed = drawsInDataSpace();
        mAcceptedGeneration = firstGenerationToAccept();
        update();
        updateEffectiveBusy();
        if (!alive)
            return;
        emitDataCommitted();
        return;
    }
    mPipelineBypassed = false;
    bakeL1Transform(*mDataSource);
    // The pipeline's busyChanged slot may delete this graph.
    mPipeline.setSource(mDataSource);
    if (!alive)
        return;
    mAcceptedGeneration = firstGenerationToAccept();
    if (!mPipeline.hasTransform())
        update();
    updateEffectiveBusy();
    if (!alive)
        return;
    emitDataCommitted();
}

void QCPGraph::stagePendingSource(std::shared_ptr<QCPDataSource> source)
{
    mPendingSource = std::move(source);
    mPendingL1.reset();
    mPendingSource->setGapThreshold(mGapThreshold);
    // A newly-staged source supersedes whatever replacement (and colour values meant
    // for it) was staged before; setColorValues() re-stashes if called again.
    mPendingColorValues.reset();
    mPendingReady = false;
    syncComponentCount(mPendingSource.get());
    if (drawsInDataSpace())
    {
        // A staged source is committed by the plot's debounce, but there is no job to wait for.
        mPipeline.clearTransform();
        mPipeline.setSource(nullptr);
        markPendingReady();
        updateEffectiveBusy();
        return;
    }
    bakeL1Transform(*mPendingSource);
    // The pipeline's busyChanged slot may delete this graph.
    const QPointer<QCPGraph> alive(this);
    mPipeline.setSource(mPendingSource);
    if (!alive)
        return;
    mPendingGeneration = firstGenerationToAccept();
    if (!mPipeline.hasTransform())
        markPendingReady();
    updateEffectiveBusy();
}

void QCPGraph::markPendingReady()
{
    mPendingReady = true;
    if (mParentPlot)
        mParentPlot->requestDataSwap();
}

bool QCPGraph::commitPendingData()
{
    if (!mPendingSource || !mPendingReady)
        return false;
    // A busyChanged or colorScaleChanged slot may delete this graph mid-commit.
    const QCPEmissionScope scope;
    const QPointer<QCPGraph> alive(this);
    mDataSource = std::move(mPendingSource);
    mDataSource->setGapThreshold(mGapThreshold);
    mRawRowsOnScreen = false; // they were those of the old source
    const bool jobHasEnded = mPendingL1.has_value();
    setSummary(std::exchange(mPendingL1, std::nullopt).value_or(nullptr));
    mHasNoSummary = jobHasEnded && !mL1Cache;
    mPendingReady = false;
    mL2Result.reset();
    mNeedsResampling = !drawsInDataSpace() && isAboveResampleThreshold(*mDataSource);

    if (mPendingColorValues
        && static_cast<qsizetype>(mPendingColorValues->size()) == mDataSource->size())
    {
        const bool wasColoured = mColor.hasValues();
        mColor.setValues(std::move(mPendingColorValues));
        if (!wasColoured)
        {
            // The pipeline's busyChanged slot may delete this graph.
            startColouring();
            if (!alive)
                return true;
        }
    }
    else
    {
        applyColorSizeRule(mDataSource->size());
    }
    mPendingColorValues.reset();
    linesChanged();
    mL2HasOrigin = false;

    // Carry the barrier established while staging forward past the commit:
    // a job dispatched for the source this replaced must not be able to land
    // in mL1Cache/mL2Result once this source is the one being displayed.
    if (drawsBins() && !mL1Cache)
    {
        // A source staged on the data-space branch had no job. Now that it is the displayed
        // cartesian source, start one; otherwise the frame has no L1 to draw until something
        // else invalidates the pipeline.
        bakeL1Transform(*mDataSource);
        mPipeline.setSource(mDataSource);
        if (!alive)
            return true;
        mAcceptedGeneration = firstGenerationToAccept();
    }
    else
    {
        mAcceptedGeneration = mPendingGeneration;
    }
    updateEffectiveBusy();
    if (!alive)
        return true;
    emitDataCommitted();
    return true;
}

// A fill between lines draws under them, so it runs before they would rebuild their bins: it
// rebuilds them here, the same frame's, and the line's own draw then finds them fresh. Reading the
// raw data instead would make the band follow bins the line does not draw.
QCPDataSourceOps<QCPGraph, const QCPDataSource> QCPGraph::drawnDataSource() const
{
    return QCPDataSourceOps<QCPGraph, const QCPDataSource>(
        const_cast<QCPGraph*>(this),
        [](const QCPGraph& graph) -> const QCPDataSource* { return graph.drawnSource(false, 0.0).get(); });
}

QCPDataSourceOps<QCPGraph, const QCPDataSource> QCPGraph::editedDataSource() const
{
    return QCPDataSourceOps<QCPGraph, const QCPDataSource>(
        const_cast<QCPGraph*>(this), [](const QCPGraph& graph) -> const QCPDataSource* {
            return graph.editedSource().get();
        });
}

std::shared_ptr<const QCPDataSource> QCPGraph::drawnSource(bool exporting, double beside) const
{
    if (drawsInDataSpace())
        return mDataSource;
    const DrawnRows rows = drawnRows(exporting, beside);
    return rows.source ? rows.source : mDataSource;
}

// Bins without a summary hold the rows from before an insert or a removal elsewhere than at the
// front: the screen keeps them until the job lands. With neither, the frame a screen would record
// does not exist yet.
QCPGraph::DrawnRows QCPGraph::drawnRows(bool exporting, double beside) const
{
    if (exporting)
        return drawsBins() ? exportedRows() : DrawnRows { mDataSource };
    if (drawsBins())
        fitBinsToTheView(beside);
    mRawRowsOnScreen = !drawsBins() || (mL1Cache && !mL2Result);
    if (!drawsBins())
        return { mDataSource };
    if (mL2Result)
        return { mL2Result, mL2HasOrigin };
    return { mL1Cache ? mDataSource : nullptr };
}

// An export has another size, and draws the rows as they are now. The screen goes on with what it
// shows, so the export's bins are its own. A fill and the lines ask for them in the same frame.
QCPGraph::DrawnRows QCPGraph::exportedRows() const
{
    if (!keyAxisRaw())
        return { mDataSource };
    const ViewportParams view = viewToBin();
    if (mExport.view != view)
    {
        const auto summary = summaryForExport();
        mExport.bins = summary ? binsOf(*summary, view, 0.0) : DrawnRows();
        mExport.view = view;
    }
    return mExport.bins.source ? mExport.bins : DrawnRows { mDataSource };
}

// An export cannot wait for the job that is on its way.
std::shared_ptr<qcp::algo::RowSummary> QCPGraph::summaryForExport() const
{
    if (summaryIsComplete())
        return mL1Cache;
    if (!mExport.summary)
        mExport.summary = summaryOfTheShownRows();
    return *mExport.summary;
}

// Not through the pipeline: its source may be a staged one.
std::shared_ptr<qcp::algo::RowSummary> QCPGraph::summaryOfTheShownRows() const
{
    ViewportParams space;
    space.keyScale = mL1GapSpace;
    std::any made;
    const bool worked = qcp::detail::succeeds(
        [&] { qcp::algo::buildL1Cache(*mDataSource, space, made, mWantOrigin->load()); });
    return worked ? qcp::takeSummary(made) : nullptr;
}

bool QCPGraph::summaryIsComplete() const
{
    return mL1Cache && !mFirstJobOnOwnRows && mL1Cache->rowCount == mDataSource->size()
        && (mL1Cache->hasRowNumbers || !mWantOrigin->load());
}

void QCPGraph::shownRowsChanged()
{
    linesChanged();
    mExport = {};
    if (!mDataSource)
        return;
    applyColorSizeRule(mDataSource->size());
    syncComponentCount(mDataSource.get()); // the first rows of an empty source show its columns
    mNeedsResampling = !drawsInDataSpace() && isAboveResampleThreshold(*mDataSource);
    if (!drawsInDataSpace())
        bakeL1Transform(*mDataSource);
}

void QCPGraph::dataChanged()
{
    // The colour size rule may drop the scale and signal: deliver once this graph is done.
    const QCPEmissionScope scope;
    mCopyIsOfTheViewedRows = false; // the viewed rows may be others now
    const bool rawRowsWereShown = drawsRawRows();
    // Once per frame: each of many inserts in a turn would read all the rows again.
    const bool ownsTheShownRows = mOwnedSource && mOwnedSource == mDataSource; // else they may be staged
    const bool mayReadTheRows = ownsTheShownRows && (!mNeedsResampling || mBinnedView);
    shownRowsChanged();
    dropSummary(rawRowsWereShown);
    if (mHasNoSummary && mayReadTheRows)
    {
        summariseTheRawRows();
        return;
    }
    // The old bins stay on screen until a job replaces them. With no job to come, the raw rows are
    // what is drawn. The rows the old bins came from may have moved: they give no colour any more.
    mL2HasOrigin = false;
    if (!mPipeline.hasTransform())
        mL2Result.reset();

    const QPointer<QCPGraph> alive(this);
    if (mPipeline.hasTransform())
        mPipeline.onDataChanged();
    else if (mParentPlot)
        mParentPlot->replot(QCustomPlot::rpQueuedReplot); // once for a burst of edits
    if (!alive)
        return; // a busyChanged slot deleted this graph

    mAcceptedGeneration = firstGenerationToAccept();
    emitDataCommitted();
}

// The rows are read here when they are few enough, else they are drawn raw until a job has read them.
void QCPGraph::summariseTheRawRows()
{
    mAcceptedGeneration = mPipeline.currentGeneration() + 1; // a job on its way has read other rows
    mFirstJobOnOwnRows = 0; // the old summary is gone
    const QPointer<QCPGraph> alive(this);
    followShownRows(summaryToFill());
    if (alive) // a busyChanged slot may have deleted this graph
        emitDataCommitted();
}

void QCPGraph::onL1Ready(uint64_t generation)
{
    if (drawsInDataSpace())
        return; // a stale job of the cartesian branch: this branch never consults the pipeline
    if (generation < (mPendingSource ? mPendingGeneration : mAcceptedGeneration))
        return; // result of a source that was superseded before this job finished
    auto made = qcp::takeSummary(mPipeline.cache());
    if (mFirstJobOnOwnRows > 0 && generation >= mFirstJobOnOwnRows)
        dropOldSummary(made.get());
    if (mPendingSource)
        stagedJobEnded(std::move(made));
    else
        shownJobEnded(std::move(made), generation == mPipeline.currentGeneration());
}

void QCPGraph::shownJobEnded(std::shared_ptr<qcp::algo::RowSummary> made, bool isTheNewest)
{
    linesChanged();
    if (made && mOwnedSource)
    {
        qcp::catchUp(*made, *mOwnedSource);
        followShownRows(qcp::newerSummary(std::move(made), mL1Cache));
    }
    else if (made)
        setSummary(std::move(made));
    else if (rowsCameSinceTheLandingJob())
    {
        mHasNoSummary = true; // until one follows the rows, now or with the next job
        followShownRows(mL1Cache ? mL1Cache : summaryToFill());
    }
    // Rows that all share one key span no range to bin, or the job failed: the raw rows are what
    // there is to draw, unless a later job (for the colours) does better, or the summary that the
    // job was to replace is still good.
    else if (isTheNewest && !summaryIsComplete())
        useNoSummary();
}

void QCPGraph::stagedJobEnded(std::shared_ptr<qcp::algo::RowSummary> made)
{
    const auto present = mPendingL1.value_or(nullptr);
    if (made && mOwnedSource)
    {
        qcp::catchUp(*made, *mOwnedSource);
        followStagedRows(qcp::newerSummary(std::move(made), present));
        return;
    }
    if (!made && rowsCameSinceTheLandingJob())
    {
        mPendingL1 = nullptr; // the raw rows, if no summary follows them
        followStagedRows(present ? present : summaryToFill());
        return;
    }
    const bool presentIsGood = present && present->rowCount == mPendingSource->size();
    mPendingL1 = made || !presentIsGood ? made : present;
    markPendingReady();
}

bool QCPGraph::rowsCameSinceTheLandingJob() const
{
    return mOwnedSource && mPipeline.rowsRead() != qcp::detail::rowsHeldBy(mOwnedSource.get());
}

// A summary without bins says that the raw rows are drawn if the last frame did so: the view holds
// few of them. Before the first frame it says so of a small graph only, whose raw frame is quick.
bool QCPGraph::drawsRawRows() const
{
    if (!drawsBins())
        return true;
    const bool isSmall = static_cast<int64_t>(mDataSource->size()) * mDataSource->columnCount()
        <= qcp::kMostValuesToRead;
    return mL1Cache && !mL2Result && (mRawRowsOnScreen || isSmall);
}

// The summary is of no use any more. A graph below the threshold needs none.
void QCPGraph::dropSummary(bool rawRowsWereShown)
{
    mHasNoSummary = mNeedsResampling && rawRowsWereShown;
    waitForSummary();
}

// What is drawn until the job lands is decided here: the raw rows when they are on screen, else the
// old bins, else nothing.
void QCPGraph::waitForSummary()
{
    if (mHasNoSummary)
    {
        useNoSummary();
        return;
    }
    setSummary(nullptr);
    if (drawsBins())
        mRawRowsOnScreen = false;
}

void QCPGraph::useNoSummary()
{
    setSummary(nullptr);
    mHasNoSummary = true;
    mL2Result.reset();
}

void QCPGraph::setSummary(std::shared_ptr<qcp::algo::RowSummary> summary)
{
    mL1Cache = std::move(summary);
    mHasNoSummary = false;
    mExport = {};
    mBinnedView.reset(); // the bins there are come from other rows
}

ViewportParams QCPGraph::viewToBin() const
{
    const QCPAxis& keyAxis = *keyAxisRaw();
    ViewportParams view;
    view.keyRange = keyAxis.range();
    view.keyScale = keyAxis.scale();
    if (const QCPAxisRect* rect = keyAxis.axisRect())
        view.plotWidthPx = keyAxis.orientation() == Qt::Horizontal ? rect->width() : rect->height();
    return view;
}

bool QCPGraph::binsFitTheView(double beside) const
{
    return mBinnedView == viewToBin() && beside <= mBinnedBeside;
}

QCPGraph::DrawnRows QCPGraph::binsOf(const qcp::algo::RowSummary& summary,
                                     const ViewportParams& view, double beside) const
{
    const auto bins = qcp::algo::resampleL2Multi(summary, view, *mDataSource, beside);
    if (!bins)
        return {};
    bins->setGapThreshold(mGapThreshold);
    return { bins, summary.hasRowNumbers };
}

void QCPGraph::fitBinsToTheView(double beside) const
{
    if (!mL1Cache || !keyAxisRaw() || binsFitTheView(beside))
        return;
    mBinnedView = viewToBin();
    mBinnedBeside = beside;
    const DrawnRows bins = binsOf(*mL1Cache, *mBinnedView, beside);
    mL2HasOrigin = bins.source && bins.numbered;
    mL2Result = bins.source;
}

// Only a symlog axis measures gaps in its own space. A log axis that turns linear keeps its
// summary: the pixels moved, and the next frame makes the L2 bins, which follow the axis' scale, from it.
void QCPGraph::onKeyScaleChanged()
{
    if (measuresGapsLikeTheL1())
        linesChanged();
    else
        restartL1Cache();
}

void QCPGraph::onViewportChanged()
{
    if (mL1Cache)
        mViewportDebounce.start();
}

// A frame that keeps the recording only moves lines that hold the bins of an older view. What the
// frames showed is asked here, not at the range signal: the next frame lays the plot out first, and the
// pixels per key may change once more.
void QCPGraph::redrawMovedLines()
{
    if (mCore.drawnForAnotherRange(view()))
    {
        if (realVisibility())
            return linesChanged();
        ++mRevision; // drawn again when it is shown
    }
    // A band between lines of a hidden layer is still on the screen.
    updateMovedDependents();
}

QString QCPGraph::defaultComponentName(int index)
{
    return QStringLiteral("Component %1").arg(index);
}

QString QCPGraph::componentDefaultName(int index) const
{
    return defaultComponentName(index);
}

void QCPGraph::syncComponentCount(const QCPDataSource* source)
{
    // An empty fetch window says nothing about the columns: keep them and what they carry.
    if (source && source->size() == 0)
        return;
    const int newCount = source ? source->columnCount() : 0;
    int oldCount = mComponents.size();
    if (newCount > oldCount) {
        mComponents.resize(newCount);
        for (int i = oldCount; i < newCount; ++i) {
            auto& c = mComponents[i];
            // The first column takes the slot the empty graph reserved; a later one takes the
            // area's next, so a plottable added in between never shares its colour.
            c.cycleOffset = i == 0 ? 0 : takeCycleOffset();
            c.pen = QPen(cycleColor(c.cycleOffset), mPen.widthF());
            c.selectedPen = defaultSelectedPen(c.pen);
            c.name = defaultComponentName(i);
            c.lineStyle = mLineStyle;
            c.inLegend = !isErrorBound(i);
            c.hiddenByErrorBars = !c.inLegend;
            applyRememberedStyle(i);
        }
        // A column is a colour: the columns this graph grew take their places in the area's cycle.
        reserveCycleSlots(newCount);
    } else if (newCount < oldCount) {
        mComponents.resize(newCount);
    }
    if (source)
        dropDecorationsBeyond(newCount);
}

void QCPGraph::update()
{
    QCPLine::update();
}

// A decoration pointing at a column that no longer exists is dropped for good: a later, wider
// source puts unrelated data in that column.
void QCPGraph::dropDecorationsBeyond(int columnCount)
{
    const auto outside = [columnCount](const Fill& e)
    { return e.owner >= columnCount; };
    mFills.erase(std::remove_if(mFills.begin(), mFills.end(), outside), mFills.end());
    const auto barsOutside = [columnCount](const ErrorBars& e)
    { return std::max({ e.value, e.lower, e.upper }) >= columnCount; };
    QVector<ErrorBars> dropped;
    for (const auto& e : mErrorBars)
        if (barsOutside(e))
            dropped.append(e);
    mErrorBars.erase(std::remove_if(mErrorBars.begin(), mErrorBars.end(), barsOutside),
                     mErrorBars.end());
    for (const auto& spec : dropped)
        releaseErrorBounds(spec);
}

void QCPGraph::hideErrorBound(int column)
{
    if (column < 0 || column >= mComponents.size() || !mComponents[column].inLegend)
        return; // a bound the user already hid stays the user's
    setComponentInLegend(column, false);
    mComponents[column].hiddenByErrorBars = true;
}

// Bounds of removed bars come back to the legend, unless other bars still use them or the user
// hid them.
void QCPGraph::releaseErrorBounds(const ErrorBars& removed)
{
    for (int bound : {removed.lower, removed.upper})
        if (bound >= 0 && bound < mComponents.size() && mComponents[bound].hiddenByErrorBars
            && !isErrorBound(bound))
            setComponentInLegend(bound, true);
}

// Error bars can be set before the data that creates their bound components.
bool QCPGraph::isErrorBound(int column) const
{
    return std::any_of(mErrorBars.begin(), mErrorBars.end(), [column](const ErrorBars& e)
                       { return e.lower == column || e.upper == column; });
}

bool QCPGraph::isValidColumn(int column) const
{
    const auto& source = mPendingSource ? mPendingSource : mDataSource;
    if (!source)
        return column >= 0;
    // An empty window keeps the components (syncComponentCount), so they stay editable.
    const int columns = source->size() == 0 ? qMax(componentCount(), source->columnCount())
                                            : source->columnCount();
    return column >= 0 && column < columns;
}

// A default-brush fill or error band takes its owner's pen colour, which the GPU vertices have
// baked in.
void QCPGraph::decorationsChanged()
{
    linesChanged();
}

void QCPGraph::setFill(Fill fill)
{
    if (!isValidColumn(fill.owner))
        return;
    clearComponentFill(fill.owner);
    mFills.append(std::move(fill));
    decorationsChanged();
}

void QCPGraph::setComponentFill(const Fill& fill)
{
    QCP_CHECK_OR_RETURN(isValidColumn(fill.owner),
                        "the fill column is not a column of this graph");
    setFill(fill);
}

void QCPGraph::setComponentFillBrush(int owner, const QBrush& brush)
{
    const auto it = std::find_if(mFills.begin(), mFills.end(),
                                 [owner](const Fill& e) { return e.owner == owner; });
    if (it == mFills.end() || it->brush == brush)
        return;
    update();
    it->brush = brush;
    decorationsChanged();
}

void QCPGraph::clearComponentFill(int owner)
{
    const auto before = mFills.size();
    mFills.erase(std::remove_if(mFills.begin(), mFills.end(),
                                [owner](const Fill& e) { return e.owner == owner; }),
                 mFills.end());
    if (mFills.size() != before)
        decorationsChanged();
}

std::optional<QCPGraph::Fill> QCPGraph::componentFill(int owner) const
{
    for (const auto& e : mFills)
        if (e.owner == owner)
            return e;
    return std::nullopt;
}

QBrush QCPGraph::effectiveFillBrush(const Fill& fill) const
{
    if (fill.brush.style() != Qt::NoBrush)
        return fill.brush;
    const QColor c
        = fill.owner < mComponents.size() ? mComponents[fill.owner].pen.color() : QColor(Qt::gray);
    return QBrush(QColor(c.red(), c.green(), c.blue(), 64));
}

QBrush QCPGraph::fillRunBrush(const Fill& fill, bool selected) const
{
    const QBrush unselected = effectiveFillBrush(fill);
    if (!selected)
        return unselected;
    if (decoratorIsTheUsers() && mSelectionDecorator->brush().style() != Qt::NoBrush)
        return mSelectionDecorator->brush();
    const QColor base = fill.owner < mComponents.size()
        ? mComponents[fill.owner].selectedPen.color()
        : QColor(Qt::gray);
    return QBrush(QColor(base.red(), base.green(), base.blue(), unselected.color().alpha()));
}

void QCPGraph::setComponentErrorBars(const ErrorBars& bars)
{
    QCP_CHECK_OR_RETURN(isValidColumn(bars.value) && isValidColumn(bars.lower) && isValidColumn(bars.upper),
                        "an error bar column is not a column of this graph");
    QCP_CHECK_OR_RETURN(bars.lower != bars.upper && bars.value != bars.lower && bars.value != bars.upper,
                        "an error bar needs three different columns");
    // Hiding a bound signals componentVisibilityChanged: deliver it once this graph is done, so a
    // slot may delete it.
    const QCPEmissionScope scope;
    clearComponentErrorBars(bars.value);
    mErrorBars.append(bars);
    hideErrorBound(bars.lower);
    hideErrorBound(bars.upper);
    decorationsChanged();
}

void QCPGraph::clearComponentErrorBars(int value)
{
    const auto old = componentErrorBars(value);
    if (!old)
        return;
    // Showing a bound again signals componentVisibilityChanged: deliver it once this graph is
    // done, so a slot may delete it.
    const QCPEmissionScope scope;
    mErrorBars.erase(std::remove_if(mErrorBars.begin(), mErrorBars.end(),
                                    [value](const ErrorBars& e) { return e.value == value; }),
                     mErrorBars.end());
    releaseErrorBounds(*old);
    decorationsChanged();
}

std::optional<QCPGraph::ErrorBars> QCPGraph::componentErrorBars(int value) const
{
    for (const auto& e : mErrorBars)
        if (e.value == value)
            return e;
    return std::nullopt;
}

void QCPGraph::updateBaseSelection()
{
    // The components' selections changed: their pens are in the recording.
    update();
    QCPDataSelection combined;
    for (const auto& c : mComponents) {
        for (int i = 0; i < c.selection.dataRangeCount(); ++i)
            combined.addDataRange(c.selection.dataRange(i), false);
    }
    combined.simplify();
    if (mSelection != combined)
    {
        mSelection = combined;
        emitSelectionChanged();
    }
}

// --- Component API ---

void QCPGraph::doSetSystemRaw(QCPCoordinateSystem* system)
{
    // A9: an area that is not an axis rect hands out no colour scale to join, so colour values
    // need an explicit one before the frame is taken.
    if (system && system->kind() != QCPTransform::Kind::Cartesian && mColor.hasValues()
        && !hasUserColorScale() && !qobject_cast<QCPAxisRect*>(system->area()))
    {
        QCP_CHECK_OR_RETURN(false,
                            "colour values on a non-rect area need an explicit colour scale");
    }
    // The base's signals wait for the colour scale join below: a slot may delete this graph.
    const QCPEmissionScope scope;
    QCPColorMapped::doSetSystemRaw(system);
    // I6: colour values join the colour scale of the area they are on. A move inside one plot is
    // not an adoption, so the join has to be redone here; an explicit scale is the user's and stays.
    if (mColor.hasValues() && !hasUserColorScale() && areaIsAxisRect())
        followKeyAxisRectScale();
}

void QCPGraph::setColorScale(const QCPHandle<QCPColorScale>& colorScale)
{
    const auto read = colorScale.read(nullptr, "the colour scale handle is dead");
    if (read.refused())
        return;
    // Taking away the only scale on a non-rect frame would leave its colour values unmappable.
    if (!read.live() && drawsInDataSpace() && mColor.hasValues() && !areaIsAxisRect())
    {
        QCP_CHECK_OR_RETURN(false,
                            "colour values on a non-rect area need an explicit colour scale");
    }
    QCPColorMapped::setColorScale(colorScale);
}

void QCPGraph::setColorValues(std::shared_ptr<const std::vector<double>> values)
{
    if (values && !values->empty() && colourNeedsAScale())
    {
        QCP_CHECK_OR_RETURN(false,
                            "colour values on a non-rect area need an explicit colour scale");
    }
    QCPLine::setColorValues(std::move(values));
}

void QCPGraph::setColorValues(std::vector<double> values)
{
    if (!values.empty() && colourNeedsAScale())
    {
        QCP_CHECK_OR_RETURN(false,
                            "colour values on a non-rect area need an explicit colour scale");
    }
    QCPLine::setColorValues(std::move(values));
}

/*! \fn void QCPGraph::adaptiveSamplingChanged(bool adaptiveSampling)

  This signal is emitted when \ref adaptiveSampling changes, after the plot delivers its deferred
  signals.
*/

void QCPGraph::setAdaptiveSampling(bool enabled)
{
    const QCPEmissionScope scope;
    if (mAdaptiveSampling == enabled)
        return;
    update();
    mAdaptiveSampling = enabled;
    linesChanged();
    qcpEmit(this, mParentPlot, &QCPGraph::adaptiveSamplingChanged, adaptiveSampling());
}

void QCPGraph::setGapThreshold(double threshold)
{
    const QCPEmissionScope scope;
    if (mGapThreshold == threshold)
        return;
    update();
    mGapThreshold = threshold;
    // The threshold lives on the source the drawing reads; it is set here and when a source is
    // installed, never from the draw, which a pipeline job may be running beside.
    if (mDataSource)
        mDataSource->setGapThreshold(threshold);
    if (mPendingSource)
        mPendingSource->setGapThreshold(threshold);
    if (mL2Result)
        mL2Result->setGapThreshold(threshold);
    if (mExport.bins.source)
        mExport.bins.source->setGapThreshold(threshold);
    linesChanged();
    qcpEmit(this, mParentPlot, &QCPGraph::gapThresholdChanged, mGapThreshold);
}

void QCPGraph::lineChanged()
{
    linesChanged();
    update();
}

void QCPGraph::componentVisibilityToggled()
{
    // A rebuild while the component was hidden dropped its cached lines: rebuild again.
    linesChanged();
    if (mLayer)
        mLayer->invalidatePaintBuffer();
}

void QCPGraph::applyBrushToComponent(int index, const QBrush& brush)
{
    // 2.x's brush coloured the channel: a fill keeps what it fills to (another graph, a constant,
    // a column), and no brush meant no channel.
    if (brush.style() == Qt::NoBrush)
        clearComponentFill(index);
    else if (componentFill(index))
        setComponentFillBrush(index, brush);
    else
        setComponentFill(Fill { .owner = index, .target = 0.0, .brush = brush });
}

// A staged source is what the values will colour once the swap lands.
std::optional<qsizetype> QCPGraph::colorValueCount() const
{
    const QCPDataSource* target = mPendingSource ? mPendingSource.get() : mDataSource.get();
    return target ? std::optional<qsizetype>(target->size()) : std::nullopt;
}

bool QCPGraph::hasPendingDataSource() const { return mPendingSource != nullptr; }

void QCPGraph::colorValuesStarted()
{
    // The setter on this class refuses first; this guards the base pointer a generic caller may
    // hold, so colour values cannot reach a frame that has no scale to map them.
    if (colourNeedsAScale())
    {
        QCP_CHECK(false, "colour values on a non-rect area need an explicit colour scale");
        clearColorValues();
        return;
    }
    requestOrigin();
}

QVector<qsizetype> QCPGraph::lineIndices(LineStyle style, const QVector<qsizetype>& dataIdx)
{
    switch (style)
    {
        case lsStepLeft:   return qcp::stepLeftIndices(dataIdx);
        case lsStepRight:  return qcp::stepRightIndices(dataIdx);
        case lsStepCenter: return qcp::stepCenterIndices(dataIdx);
        case lsImpulse:    return qcp::impulseIndices(dataIdx);
        default:           return dataIdx;
    }
}

// One async L1 rebuild, the first time the graph is coloured; later colour changes never touch
// L1/L2, and a summary that follows a stream keeps its row numbers.
void QCPGraph::requestOrigin()
{
    if (mWantOrigin->exchange(true))
        return;
    mExport = {}; // it was made without the row numbers
    if (mL1Cache && mL1Cache->hasRowNumbers)
        return;
    if (mPipeline.hasTransform())
        mPipeline.onDataChanged();
}

// Same-size-keeps/other-size-clears colour rule, applied whenever a new mDataSource is
// installed without new colour values to go with it (applySourceNow, commitPendingData
// when nothing was stashed for the committed source, and dataChanged on an in-place mutation).
void QCPGraph::applyColorSizeRule(qsizetype newSize)
{
    // Only a resize that clears the values leaves the rect's scale; a scale the user picked stays.
    const bool clearedValues = mColor.hasValues() && mColor.size() != newSize;
    if (clearedValues)
        mColor.clearValues();
    if (mColor.hasValues())
        return;
    mWantOrigin->store(false);
    if (clearedValues)
        leaveRectScale();
}

double QCPGraph::componentValueAt(int column, qsizetype index) const
{
    // componentCount() may already count the columns of a wider source that is not shown yet.
    return isDataRow(index) && column >= 0 && column < mDataSource->columnCount()
        ? mDataSource->valueAt(column, index) : 0.0;
}

QCPDataSelection QCPGraph::componentSelection(int index) const
{
    return (index >= 0 && index < mComponents.size()) ? mComponents[index].selection : QCPDataSelection();
}

void QCPGraph::setComponentSelection(int index, QCPDataSelection sel)
{
    if (!hasComponent(index))
        return;
    sel.enforceType(mSelectable); // sorted and disjoint too: the draw searches the ranges
    if (mComponents[index].selection == sel)
        return;
    update();
    mComponents[index].selection = sel;
    updateBaseSelection();
}

// --- QCPPlottableInterface1D ---

qsizetype QCPGraph::dataCount() const
{
    return mDataSource ? mDataSource->size() : 0;
}

// 2.x's 1D accessors answered 0 for a row outside the data: a selection is not clamped when rows
// go, and the decorators read its ends.
bool QCPGraph::isDataRow(qsizetype index) const
{
    return mDataSource && mDataSource->columnCount() > 0 && index >= 0
        && index < mDataSource->size();
}

double QCPGraph::dataMainKey(qsizetype index) const
{
    return isDataRow(index) ? mDataSource->keyAt(index) : 0.0;
}

double QCPGraph::dataSortKey(qsizetype index) const
{
    return dataMainKey(index);
}

double QCPGraph::dataMainValue(qsizetype index) const
{
    return isDataRow(index) ? mDataSource->valueAt(0, index) : 0.0;
}

QCPRange QCPGraph::dataValueRange(qsizetype index) const
{
    if (!isDataRow(index))
        return QCPRange(0, 0);
    double vmin = std::numeric_limits<double>::max();
    double vmax = std::numeric_limits<double>::lowest();
    for (int c = 0; c < mDataSource->columnCount(); ++c) {
        if (c < mComponents.size() && !mComponents[c].visible) continue;
        double v = mDataSource->valueAt(c, index);
        if (v < vmin) vmin = v;
        if (v > vmax) vmax = v;
    }
    return QCPRange(vmin, vmax);
}

QPointF QCPGraph::dataPixelPosition(qsizetype index) const
{
    if (!isDataRow(index))
        return {};
    const double key = mDataSource->keyAt(index);
    const double value = mDataSource->valueAt(0, index);
    if (drawsInDataSpace())
    {
        if (!mSystem)
            return {};
        const QCP::Pixels pixel = mSystem->transform().map(QCP::Data { key, value });
        return QPointF(pixel.x, pixel.y);
    }
    if (!keyAxisRaw() || !valueAxisRaw())
        return {};
    return coordsToPixels(key, value);
}

qsizetype QCPGraph::findBegin(double sortKey, bool expandedRange) const
{
    return mDataSource ? mDataSource->findBegin(sortKey, expandedRange) : 0;
}

qsizetype QCPGraph::findEnd(double sortKey, bool expandedRange) const
{
    return mDataSource ? mDataSource->findEnd(sortKey, expandedRange) : 0;
}

// --- Range queries ---

QCPRange QCPGraph::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    if (!mDataSource || mDataSource->empty()) {
        foundRange = false;
        return {};
    }
    return mDataSource->keyRange(foundRange, inSignDomain);
}

QCPRange QCPGraph::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                       const QCPRange& inKeyRange) const
{
    foundRange = false;
    if (!mDataSource || mDataSource->empty())
        return {};

    double lower = std::numeric_limits<double>::max();
    double upper = std::numeric_limits<double>::lowest();
    // mComponents may be sized for a wider pending source than the one
    // currently displayed — clamp to avoid reading past its columns.
    const int nc = qMin(mComponents.size(), mDataSource->columnCount());
    // A view may have rows without a key, which the summary leaves out; own rows all have one.
    const bool summaryTells = inKeyRange == QCPRange() && mOwnedSource && mDataSource == mOwnedSource
        && summaryIsComplete();
    for (int c = 0; c < nc; ++c) {
        if (!mComponents[c].visible) continue;
        bool colFound = false;
        auto colRange = summaryTells
            ? qcp::algo::valueRangeOf(*mL1Cache, *mDataSource, c, colFound, inSignDomain)
            : mDataSource->valueRange(c, colFound, inSignDomain, inKeyRange);
        if (colFound) {
            if (colRange.lower < lower) lower = colRange.lower;
            if (colRange.upper > upper) upper = colRange.upper;
            foundRange = true;
        }
    }
    if (foundRange) {
        // An impulse stem is drawn from the baseline, so the fit has to hold the baseline too.
        if (const std::optional<double> baseline = impulseBaseline()) {
            lower = qMin(lower, *baseline);
            upper = qMax(upper, *baseline);
        }
    }
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

QVector<double> QCPGraph::stickyValues(QCPDrawnSide side) const
{
    // The stem of an impulse starts on the baseline, so the fit keeps the baseline on the axis.
    if (side != QCPDrawnSide::Value) return {};
    const std::optional<double> baseline = impulseBaseline();
    return baseline ? QVector<double>{*baseline} : QVector<double>{};
}

// --- Selection ---

int QCPGraph::followedColumns() const
{
    return qMax(componentCount(), 1);
}

std::optional<QCP::Data> QCPGraph::followedPoint(double key, int column, bool interpolating) const
{
    const QCPPlottableInterface1D* data
        = const_cast<QCPGraph*>(this)->interface1D().get();
    if (!data || column < 0 || column >= followedColumns()
        || (componentCount() > 0 && column >= componentCount()))
        return std::nullopt;
    const std::optional<qcp::detail::FollowedRows> rows
        = qcp::detail::followedRows(*data, key, interpolating);
    if (!rows)
        return std::nullopt;
    if (rows->previous == rows->next)
        return QCP::Data { data->dataSortKey(rows->previous),
                           componentValueAt(column, rows->previous) };
    const double previousValue = componentValueAt(column, rows->previous);
    const double nextValue = componentValueAt(column, rows->next);
    return QCP::Data { key, previousValue + (nextValue - previousValue) * rows->fraction };
}

double QCPGraph::selectTest(const QPointF& pos, bool onlySelectable, QVariant* details) const
{
    if ((onlySelectable && mSelectable == QCP::stNone) || !mDataSource || mDataSource->empty())
        return -1;
    const bool beyond = mParentPlot
        && mParentPlot->interactions().testFlag(QCP::iSelectPlottablesBeyondAxisRect);
    if (drawsInDataSpace())
    {
        if (!mSystem)
            return -1;
        if (!mSystem->contains(pos) && !beyond)
            return -1;
        return nearestMappedPoint(pos, details).value_or(-1);
    }
    if (!keyAxisRaw() || !valueAxisRaw())
        return -1;

    auto* axisRect = axisRectOf(keyAxisRaw());
    if (!axisRect || (!axisRect->rect().contains(pos.toPoint()) && !beyond))
        return -1;

    return nearestDataPoint(pos, details).value_or(-1);
}

namespace
{
//! The runs of rows in [begin, end) that \a inside keeps. A run ends at the first row it drops.
template <std::invocable<qsizetype> Inside>
QCPDataSelection collectRuns(qsizetype begin, qsizetype end, Inside inside)
{
    QCPDataSelection runs;
    qsizetype segmentBegin = -1;
    for (qsizetype i = begin; i < end; ++i)
    {
        const bool kept = inside(i);
        if (segmentBegin == -1)
        {
            if (kept)
                segmentBegin = i;
        }
        else if (!kept)
        {
            runs.addDataRange(QCPDataRange(segmentBegin, i), false);
            segmentBegin = -1;
        }
    }
    if (segmentBegin != -1)
        runs.addDataRange(QCPDataRange(segmentBegin, end), false);
    runs.simplify();
    return runs;
}
} // namespace

QCPDataSelection QCPGraph::selectTestRect(const QRectF& rect, bool onlySelectable) const
{
    QCPDataSelection unionResult;
    mLastRectSelections.clear();
    if ((onlySelectable && mSelectable == QCP::stNone) || !mDataSource || mDataSource->empty())
        return unionResult;
    const qsizetype count = mDataSource->size();

    if (drawsInDataSpace())
    {
        // B3: every candidate row is mapped once, in one batch, and kept when its pixel is in the
        // band. The key window reads a cartesian key axis, so there is none here.
        const int columns = qMin(mComponents.size(), mDataSource->columnCount());
        std::vector<int> shown;
        for (int c = 0; c < columns; ++c)
            if (mComponents[c].visible)
                shown.push_back(c);
        mLastRectSelections.resize(mComponents.size());
        if (shown.empty() || !mSystem)
            return unionResult;
        const std::size_t total = std::size_t(count) * shown.size();
        std::vector<double> keys;
        std::vector<double> values;
        keys.reserve(total);
        values.reserve(total);
        for (int c : shown)
            for (qsizetype i = 0; i < count; ++i)
            {
                keys.push_back(mDataSource->keyAt(i));
                values.push_back(mDataSource->valueAt(c, i));
            }
        std::vector<QPointF> pixels(total);
        mSystem->transform().map(std::span<const double>(keys), std::span<const double>(values),
                                 std::span<QPointF>(pixels));
        for (std::size_t k = 0; k < shown.size(); ++k)
        {
            const int c = shown[k];
            const std::size_t offset = k * std::size_t(count);
            const QCPDataSelection colSel = collectRuns(0, count, [&](qsizetype i) {
                const QPointF& pixel = pixels[offset + std::size_t(i)];
                return std::isfinite(pixel.x()) && std::isfinite(pixel.y()) && rect.contains(pixel);
            });
            mLastRectSelections[c] = colSel;
            for (int r = 0; r < colSel.dataRangeCount(); ++r)
                unionResult.addDataRange(colSel.dataRange(r), false);
        }
        unionResult.simplify();
        return unionResult;
    }

    if (!keyAxisRaw() || !valueAxisRaw())
        return unionResult;

    double key1, value1, key2, value2;
    pixelsToCoords(rect.topLeft(), key1, value1);
    pixelsToCoords(rect.bottomRight(), key2, value2);
    if (key1 > key2) qSwap(key1, key2);
    if (value1 > value2) qSwap(value1, value2);
    QCPRange keyRange(key1, key2);
    QCPRange valueRange(value1, value2);

    const qsizetype begin = mDataSource->findBegin(keyRange.lower, false);
    const qsizetype end = mDataSource->findEnd(keyRange.upper, false);

    mLastRectSelections.resize(mComponents.size());
    // mComponents may be sized for a wider pending source than the one
    // currently displayed — clamp to avoid reading past its columns.
    const int nc = qMin(mComponents.size(), mDataSource->columnCount());
    for (int c = 0; c < nc; ++c) {
        if (!mComponents[c].visible) continue;
        const QCPDataSelection colSel = collectRuns(begin, end, [&](qsizetype i) {
            return keyRange.contains(mDataSource->keyAt(i))
                && valueRange.contains(mDataSource->valueAt(c, i));
        });
        mLastRectSelections[c] = colSel;
        for (int r = 0; r < colSel.dataRangeCount(); ++r)
            unionResult.addDataRange(colSel.dataRange(r), false);
    }
    unionResult.simplify();
    return unionResult;
}

// The rows each component's hit holds: a rect's per-component rows, or the clicked row.
QVector<QCPDataSelection> QCPGraph::componentHits(const QVariant& details) const
{
    QVector<QCPDataSelection> hits(mComponents.size());
    if (details.canConvert<QCPDataSelection>())
    {
        // A rect selection: selectTestRect kept each component's rows; a caller without them hands
        // the union, which every component shares.
        const auto rects = std::exchange(mLastRectSelections, {});
        for (int c = 0; c < hits.size(); ++c)
            hits[c] = rects.isEmpty() ? details.value<QCPDataSelection>()
                                      : c < rects.size() ? rects[c] : QCPDataSelection();
        return hits;
    }
    const QVariantMap map = details.toMap();
    const int component = map.value(QStringLiteral("componentIndex"), -1).toInt();
    const qsizetype row = map.value(QStringLiteral("dataIndex"), -1).toLongLong();
    if (component >= 0 && component < hits.size() && row >= 0)
        hits[component] = QCPDataSelection(QCPDataRange(row, row + 1));
    else // a part-only hit names no row: it selects the whole plottable, as selectTest said
        hits.fill(qcp::hitSelection(details));
    return hits;
}

// 2.x's rules (QCPPlottable::selectEvent): the type decides. A whole or single-row
// selection selects the graph's rows on every component, through the base. Ranges stay per
// component (a click picks one column of a multi-column graph), with the same additive toggle.
void QCPGraph::selectEvent(QMouseEvent* event, bool additive, const QVariant& details,
                           bool* selectionStateChanged)
{
    const QVector<QCPDataSelection> hits = componentHits(details);
    if (mSelectable == QCP::stWhole || mSelectable == QCP::stSingleData)
    {
        QCPDataSelection hit;
        for (const QCPDataSelection& rows : hits)
            hit += rows;
        QCPPlottable::selectEvent(event, additive, QVariant::fromValue(hit),
                                          selectionStateChanged);
        return;
    }
    if (mSelectable == QCP::stNone)
        return;
    selectComponentRows(hits, additive, selectionStateChanged);
}

void QCPGraph::selectComponentRows(const QVector<QCPDataSelection>& hits, bool additive,
                                   bool* selectionStateChanged)
{
    bool changed = false;
    for (int c = 0; c < mComponents.size(); ++c)
    {
        QCPDataSelection& current = mComponents[c].selection;
        const QCPDataSelection& hit = hits[c];
        QCPDataSelection next = !additive ? hit
            : hit.isEmpty()               ? current
            : current.contains(hit)       ? current - hit
                                          : current + hit;
        next.enforceType(mSelectable);
        if (next != current)
        {
            current = next;
            changed = true;
        }
    }
    const QPointer<QCPGraph> alive(this);
    if (changed)
        updateBaseSelection();
    if (selectionStateChanged)
        *selectionStateChanged = !alive || changed;
}

bool QCPGraph::assignSelection(const QCPDataSelection& selection)
{
    bool changed = mSelection != selection;
    for (auto& c : mComponents)
    {
        if (c.selection != selection)
        {
            c.selection = selection;
            changed = true;
        }
    }
    mSelection = selection;
    return changed;
}

void QCPGraph::deselectEvent(bool* selectionStateChanged)
{
    bool changed = false;
    for (auto& c : mComponents) {
        if (!c.selection.isEmpty()) {
            c.selection = QCPDataSelection();
            changed = true;
        }
    }
    if (changed) {
        updateBaseSelection();
        if (selectionStateChanged)
            *selectionStateChanged = true;
    }
}

// --- Drawing ---

bool QCPGraph::canProduceContent() const
{
    if (!mDataSource || mDataSource->empty())
        return false;
    // B2: the data-space branch draws the displayed source, whatever the pipeline holds.
    if (drawsInDataSpace())
        return true;
    // A lost system is not "waiting for data": the layer must draw the object so drawableAxes()
    // gives its one report, which the stale-buffer path would otherwise skip forever.
    if (!mSystem)
        return true;
    if (!keyAxisRaw() || !valueAxisRaw())
        return false;
    // Pipeline active but L1 not ready — draw() will bail out
    if (drawsBins() && !mL1Cache && !mL2Result)
        return false;
    return true;
}

std::optional<double> QCPGraph::hitTest(QCP::Pixels at, QVariant* details) const
{
    if (!mDataSource || mDataSource->empty())
        return std::nullopt;
    if (!drawsInDataSpace() && (!keyAxisRaw() || !valueAxisRaw()))
        return std::nullopt;
    return nearestDataPoint(QPointF(at.x, at.y), details);
}

namespace
{
//! The nearest candidate so far: its squared pixel distance and where it sits in the data.
struct NearestHit
{
    double distSqr = (std::numeric_limits<double>::max)();
    qsizetype index = -1;
    int component = -1;
};

//! Keeps the candidate when it is nearer than the best so far.
void updateNearest(NearestHit& best, double distSqr, qsizetype index, int component)
{
    if (distSqr < best.distSqr)
        best = {distSqr, index, component};
}

//! Fills \a details with the hit's component, row, key and value. Keys and values are read only
//! for the winning row, not for every candidate.
void setHitDetails(QVariant* details, const NearestHit& hit, const QCPDataSource& source)
{
    if (!details)
        return;
    QVariantMap map;
    map["componentIndex"] = hit.component;
    map["dataIndex"] = qlonglong(hit.index);
    map["key"] = source.keyAt(hit.index);
    map["value"] = source.valueAt(hit.component, hit.index);
    details->setValue(map);
}

//! The key halfway between two others on screen.
double middleKey(const qcp::fill::StepSpace& space, double from, double to)
{
    return space.isLinear() ? (from + to) / 2
                            : space.keyAt((space.position(from) + space.position(to)) / 2);
}

std::size_t verticesPerRow(QCPLine::LineStyle style)
{
    return style == QCPLine::lsImpulse ? 2 : 1 + qcp::cornersBetween(style, {}, {}, 0).count;
}

//! The line of one column in data space, verticesPerRow() vertices for each row: the row itself, then
//! the foot of its impulse or the corners up to the next row.
std::vector<QPointF> styledVertices(const QCPDataSource& source, int column, QCPLine::LineStyle style,
                                    double impulseBaseline, const qcp::fill::StepSpace& space)
{
    const qsizetype count = source.size();
    const auto pointAt = [&](qsizetype row)
    { return QPointF(source.keyAt(row), source.valueAt(column, row)); };
    std::vector<QPointF> vertices;
    vertices.reserve(static_cast<std::size_t>(count) * verticesPerRow(style));
    for (qsizetype row = 0; row < count; ++row)
    {
        const QPointF point = pointAt(row), next = pointAt(std::min(row + 1, count - 1));
        vertices.push_back(point);
        if (style == QCPLine::lsImpulse)
            vertices.emplace_back(point.x(), impulseBaseline);
        for (const QPointF& corner :
             qcp::cornersBetween(style, point, next, middleKey(space, point.x(), next.x())))
            vertices.push_back(corner);
    }
    return vertices;
}
} // namespace

// On the data-space branch a click is a search over all the mapped rows, with no key window: under a
// shear the click's x is not its key.
std::optional<double> QCPGraph::nearestMappedPoint(const QPointF& pos, QVariant* details) const
{
    if (!mDataSource || mDataSource->size() <= 0 || !mSystem)
        return std::nullopt;

    NearestHit best;
    const int columns = qMin(mComponents.size(), mDataSource->columnCount());
    for (int c = 0; c < columns; ++c)
    {
        if (!mComponents[c].visible)
            continue;
        const qcp::NearestRow found = nearestOnMappedLine(c, pos);
        if (found.row >= 0)
            updateNearest(best, found.distanceSqr(), found.row, c);
    }

    if (best.index < 0)
        return std::nullopt;
    setHitDetails(details, best, *mDataSource);
    return qSqrt(best.distSqr);
}

// The shape is built in data space and mapped as a whole, as drawInDataSpace() records it: the corner
// of a step has no place of its own among the pixels of a custom system.
qcp::NearestRow QCPGraph::nearestOnMappedLine(int column, const QPointF& pos) const
{
    const LineStyle style = mComponents[column].lineStyle;
    const std::vector<QPointF> vertices = styledVertices(*mDataSource, column, style, dataSpaceBaseline(),
                                                         qcp::fill::StepSpace(keyAxisBase()));
    std::vector<QPointF> pixels(vertices.size());
    mSystem->transform().map(std::span<const QPointF>(vertices), std::span<QPointF>(pixels));

    qcp::NearestRow found;
    const std::size_t perRow = verticesPerRow(style);
    for (std::size_t first = 0; first < pixels.size(); first += perRow)
    {
        found.addRow(QCPVector2D(pixels[first] - pos).lengthSquared(), qsizetype(first / perRow));
        const std::size_t strokes = style == lsNone ? 0 : style == lsImpulse ? 1 : perRow;
        const std::size_t last = std::min(first + strokes, pixels.size() - 1);
        for (std::size_t k = first; k < last; ++k)
            found.addLine(QCPVector2D(pos).distanceSquaredToLine(pixels[k], pixels[k + 1]));
    }
    return found;
}

// The nearest row of any visible component, in pixels, or the line that runs past it. Sets \a details to
// its component, row, key and value on a hit. Many rows can share a pixel of the key axis, so the row
// with the nearest key can be far from the click: every row around the click counts.
std::optional<double> QCPGraph::nearestDataPoint(const QPointF& pos, QVariant* details) const
{
    if (drawsInDataSpace())
        return nearestMappedPoint(pos, details);
    const QCPDataSource& source = *mDataSource;
    const auto [lower, upper] = keysAround(pos);
    const qcp::algo::IndexRange rows { source.findBegin(lower), source.findEnd(upper) };
    const bool keyIsVertical = keyAxisRaw()->orientation() == Qt::Vertical;
    double key, value;
    pixelsToCoords(pos, key, value);
    const qcp::NearestRowSearch search(pos, source, rows, source.findBegin(key, false),
                                       summaryIsComplete() ? mL1Cache.get() : nullptr, keyIsVertical,
                                       [this](double k, double v) { return coordsToPixels(k, v); });

    NearestHit best;
    const double baseline = dataSpaceBaseline();
    const int nComponents = qMin(mComponents.size(), source.columnCount());
    for (int c = 0; c < nComponents; ++c)
    {
        if (!mComponents[c].visible)
            continue;
        const qcp::NearestRow found = search.in({ c, mComponents[c].lineStyle, baseline });
        if (found.row >= 0)
            updateNearest(best, found.distanceSqr(), found.row, c);
    }

    if (best.index < 0)
        return std::nullopt;
    setHitDetails(details, best, source);
    return qSqrt(best.distSqr);
}

namespace
{

//! The colour of the data point \a dataIndex, transparent where it has none (a gap).
QRgb pointColour(const qcp::ColorScalarMapper& mapper, qsizetype dataIndex)
{
    const int bucket = mapper.bucket(dataIndex);
    return bucket == qcp::ColorScalarMapper::kGap ? qRgba(0, 0, 0, 0)
                                                  : qcp::runColor(mapper, bucket).rgba();
}

//! One colour per vertex of a shaped line. The index tables are built for a k+1 lookup, so a
//! segment takes the colour of the point it ends on and the last vertex repeats the one before it.
std::shared_ptr<const std::vector<QRgb>> segmentColours(const qcp::ColorScalarMapper& mapper,
                                                       const QVector<qsizetype>& vertexIndices)
{
    const qsizetype count = vertexIndices.size();
    auto colours
        = std::make_shared<std::vector<QRgb>>(static_cast<std::size_t>(count), qRgba(0, 0, 0, 0));
    for (qsizetype k = 0; k < count; ++k)
        (*colours)[static_cast<std::size_t>(k)]
            = pointColour(mapper, vertexIndices[std::min(k + 1, count - 1)]);
    return colours;
}

//! The same indices with a transparent vertex between each pair, aligned with separatedPairs().
QVector<qsizetype> separatedPairIndices(const QVector<qsizetype>& pairIndices)
{
    QVector<qsizetype> separated;
    separated.reserve(pairIndices.size() * 3 / 2);
    for (qsizetype i = 0; i + 1 < pairIndices.size(); i += 2)
    {
        if (i > 0)
            separated.append(-1);
        separated.append(pairIndices[i]);
        separated.append(pairIndices[i + 1]);
    }
    return separated;
}

//! One line of pairs with a vertex a polyline must not join through between them.
QVector<QPointF> separatedPairs(const QVector<QPointF>& vertices)
{
    const QPointF breakpoint(std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::quiet_NaN());
    QVector<QPointF> separated;
    separated.reserve(vertices.size() * 3 / 2);
    for (int i = 0; i + 1 < vertices.size(); i += 2)
    {
        if (i > 0)
            separated.append(breakpoint);
        separated.append(vertices[i]);
        separated.append(vertices[i + 1]);
    }
    return separated;
}

// A centre step sits halfway between two points on screen: on a log key axis that is halfway in
// log10(key), on a symlog one halfway in its scale space, so the steps are built there and mapped
// back.
QVector<QPointF> stepCentreLines(QVector<QPointF> points, const qcp::fill::StepSpace& space)
{
    if (space.isLinear())
        return qcp::toStepCenterLines(points, /*keyIsVertical=*/false);
    for (QPointF& point : points)
        point.setX(space.position(point.x()));
    QVector<QPointF> vertices = qcp::toStepCenterLines(points, /*keyIsVertical=*/false);
    for (QPointF& vertex : vertices)
        vertex.setX(space.keyAt(vertex.x()));
    return vertices;
}

std::shared_ptr<const std::vector<QPointF>> sharedPoints(const QVector<QPointF>& points)
{
    return std::make_shared<const std::vector<QPointF>>(points.begin(), points.end());
}

} // namespace

namespace
{
// [begin, end) holds the rows of \a keys and at most one more on each side, wherever that one lies.
qcp::algo::IndexRange rowsInside(const QCPDataSource& ds, qsizetype begin, qsizetype end,
                                 const QCPRange& keys)
{
    const qsizetype first = ds.keyAt(begin) < keys.lower ? begin + 1 : begin;
    const qsizetype last = end > first && ds.keyAt(end - 1) > keys.upper ? end - 1 : end;
    return { first, last };
}

// One row far outside the window makes dense rows look too few to thin, and one a log axis cannot
// place has no decade to count in.
bool rowsOutsideChangeTheThinning(const QCPDataSource& ds, qcp::algo::IndexRange taken,
                                  qcp::algo::IndexRange inside, double pixelsPerKey,
                                  const QCPScale& keyScale)
{
    if (!(pixelsPerKey > 0.0) || inside.begin >= inside.end
        || (inside.begin == taken.begin && inside.end == taken.end))
        return false;
    const auto spanOf = [&](qcp::algo::IndexRange rows)
    {
        return qcp::algo::detail::keySpanOf(ds.keyAt(rows.begin), ds.keyAt(rows.end - 1),
                                            rows.end - rows.begin, pixelsPerKey, keyScale);
    };
    return !spanOf(inside).thinsLike(spanOf(taken));
}

// One column's line, and the row each point comes from when they were asked for.
struct ColumnLine
{
    std::vector<QPointF> points;
    std::vector<qsizetype> rows;
};

// How a graph asks a source for the lines of one column.
struct LineRequest
{
    const QCPDataSource& source;
    int column;
    double pixelsPerKey;
    bool wantsRows;
    const QCPScale& keyScale;

    [[nodiscard]] ColumnLine over(qcp::algo::IndexRange rows) const { return ask(rows, pixelsPerKey, true); }
    // Every row, and no trace in the source's gap cache, which holds the marks of the whole line.
    [[nodiscard]] ColumnLine every(qcp::algo::IndexRange rows) const { return ask(rows, 0.0, false); }

private:
    [[nodiscard]] ColumnLine ask(qcp::algo::IndexRange rows, double pixels, bool cacheGaps) const
    {
        ColumnLine line;
        line.points = source.linesInData(column, rows.begin, rows.end, pixels,
                                         wantsRows ? &line.rows : nullptr, keyScale, cacheGaps);
        return line;
    }
};

// Puts the points [first, last) of \a edge into \a line at \a at. A line that lost track of its
// rows has none, and is drawn without them.
void insertPoints(ColumnLine& line, std::ptrdiff_t at, const ColumnLine& edge, std::ptrdiff_t first,
                  std::ptrdiff_t last)
{
    const auto drawn = [](const QPointF& point) { return !std::isnan(point.x()); };
    if (std::none_of(edge.points.begin() + first, edge.points.begin() + last, drawn))
        return; // a row without a value: there is nothing to go to
    const bool rowsKnown = line.rows.size() == line.points.size()
        && edge.rows.size() == edge.points.size();
    line.points.insert(line.points.begin() + at, edge.points.begin() + first, edge.points.begin() + last);
    if (rowsKnown)
        line.rows.insert(line.rows.begin() + at, edge.rows.begin() + first, edge.rows.begin() + last);
    else
        line.rows.clear();
}

// The line of the rows \a inside, thinned as they alone decide, and joined to the rows of \a taken
// beside them. The source draws each part itself: how it does so is its own affair. It is asked for
// three rows at each edge, not the two that make the segment: a source that looks for gaps only
// among the rows it is given needs a second distance to compare with.
ColumnLine lineDecidedInside(const LineRequest& request, qcp::algo::IndexRange taken,
                             qcp::algo::IndexRange inside)
{
    ColumnLine line = request.over(inside);
    if (taken.begin < inside.begin)
    {
        const ColumnLine edge = request.every({ taken.begin, std::min(taken.begin + 3, taken.end) });
        const double firstKey = request.source.keyAt(inside.begin);
        const auto next = std::ranges::find_if(edge.points, [&](const QPointF& p) { return p.x() >= firstKey; });
        insertPoints(line, 0, edge, 0, next - edge.points.begin());
    }
    if (inside.end < taken.end)
    {
        const ColumnLine edge = request.every({ std::max(taken.end - 3, taken.begin), taken.end });
        const double lastKey = request.source.keyAt(inside.end - 1);
        const auto previous = std::find_if(edge.points.rbegin(), edge.points.rend(),
                                           [&](const QPointF& p) { return p.x() <= lastKey; });
        insertPoints(line, std::ssize(line.points), edge, previous.base() - edge.points.begin(),
                     std::ssize(edge.points));
    }
    return line;
}
} // namespace

void QCPGraph::draw(QCPDrawContext& context) const
{
    PROFILE_HERE_N("QCPGraph::draw");
    if (drawsInDataSpace())
    {
        drawInDataSpace(context);
        return;
    }
    if (!keyAxisRaw() || !valueAxisRaw() || !mDataSource || mDataSource->empty())
        return;
    if (keyAxisRaw()->range().size() <= 0)
        return;

    context.spareZooms();
    // An empty window is unbounded, not the range [0, 0]: the whole source is drawn.
    const QCPKeyWindow window = context.keyWindow();
    // The bins are made here for this frame, and the revision does not move, since the recording
    // being made right now is made from them.
    const DrawnRows rows = drawnRows(context.exporting(), context.keyReach());
    const auto& ds = rows.source;
    if (!ds || ds->empty())
        return;
    const bool unbounded = !(window.keys.size() > 0.0);

    const qsizetype begin = unbounded ? 0 : ds->findBegin(window.keys.lower);
    const qsizetype end = unbounded ? ds->size() : ds->findEnd(window.keys.upper);
    if (begin >= end)
        return;

    const QCPScale keyScale = keyAxisRaw()->scale();
    const bool logKeyAxis = keyScale.isLog();
    // The thinning buckets are equal spans of the key, mapped to equal pixel spans: on a log axis
    // that span is a decade, so pixelsPerKey counts pixels per decade there; on a symlog axis it is
    // equal spans of scale space, so it counts pixels per scale unit.
    const double axisPixels = window.pixelsPerKey > 0.0
        ? window.pixelsPerKey * keyAxisRaw()->range().size()
        : (keyAxisRaw()->coordToPixel(keyAxisRaw()->range().upper)
           - keyAxisRaw()->coordToPixel(keyAxisRaw()->range().lower));
    double pixelsPerKey = window.pixelsPerKey > 0.0 ? window.pixelsPerKey
                                                    : qcpKeyPixelsPerUnit(keyAxisRaw());
    if (logKeyAxis)
    {
        const QCPRange keyRange = keyAxisRaw()->range();
        const double decades = qAbs(std::log10(keyRange.upper / keyRange.lower));
        pixelsPerKey = decades > 0.0 ? axisPixels / decades : 0.0;
    }
    else if (keyScale.isSymlog())
        pixelsPerKey = window.pixelsPerScale > 0.0 ? window.pixelsPerScale
                                                   : qcpKeyPixelsPerScaleUnit(keyAxisRaw());
    if (!mAdaptiveSampling)
        pixelsPerKey = 0.0; // every row
    const bool coloured = mColor.hasValues() && rows.numbered;

    // Fills and error bars are commands built in data space: the replays turn them into ribbons,
    // polygons or strokes. They record before the lines so both replays keep fills under bars
    // under lines.
    recordFills(context, *ds, begin, end);
    recordErrorBars(context, *ds, ds == mDataSource, begin, end);

    // In data space the impulse baseline is a value: zero, or on a log value axis the range bound
    // nearer zero, as 2.x closed it.
    const bool logValueAxis = valueAxisRaw()->scale().isLog();
    const double impulseBaseline = dataSpaceBaseline();
    const bool impulses = std::any_of(mComponents.begin(), mComponents.end(), [](const QCPLineComponent& c)
                                      { return c.visible && c.lineStyle == lsImpulse; });
    if (logValueAxis && impulses)
        context.noteTransformDependency(); // the baseline follows the axis' range bound

    const qcp::algo::IndexRange taken { begin, end };
    const qcp::algo::IndexRange inside = unbounded ? taken : rowsInside(*ds, begin, end, window.keys);
    // The bins know the rows they added around the view: they are asked as they are.
    const bool insideDecides = ds == mDataSource
        && rowsOutsideChangeTheThinning(*ds, taken, inside, pixelsPerKey, keyScale);

    const int columns = std::min(componentCount(), ds->columnCount());
    for (int c = 0; c < columns; ++c)
    {
        const QCPLineComponent& comp = component(c);
        if (!comp.visible)
            continue;
        if (comp.lineStyle == lsNone && comp.scatterStyle.isNone())
            continue;

        // The rows a vertex comes from are only asked for when a colour or a selection needs them.
        const bool wantsRows = coloured || !comp.selection.isEmpty();
        const LineRequest request { *ds, c, pixelsPerKey, wantsRows, keyScale };
        ColumnLine line = insideDecides ? lineDecidedInside(request, taken, inside) : request.over(taken);
        if (line.points.empty())
            continue;
        recordComponent(context, c, std::move(line.points), line.rows, *ds, coloured, impulseBaseline);
    }
    recordSelectionDecoration(context);
}

// B2/P-4: the data-space branch on a system that is not cartesian. It records positions and the
// fill, error-bar and colour commands the replay maps through the frame's transform; it reads the
// displayed source directly, with no thinning (pixelsPerKey = 0) and no L1/L2.
void QCPGraph::drawInDataSpace(QCPDrawContext& context) const
{
    PROFILE_HERE_N("QCPGraph::drawInDataSpace");
    if (!mDataSource || mDataSource->empty() || !mSystem)
        return;

    QCPDataSource& ds = *mDataSource;
    const QCPKeyWindow window = context.keyWindow();
    const bool unbounded = !(window.keys.size() > 0.0);
    const qsizetype begin = unbounded ? 0 : ds.findBegin(window.keys.lower);
    const qsizetype end = unbounded ? ds.size() : ds.findEnd(window.keys.upper);
    if (begin >= end)
        return;

    const double baseline = dataSpaceBaseline();
    const QCPScale keyScale = shownKeyScale();
    const bool logValueAxis = [this]
    {
        const QCPAxis* axis = qobject_cast<const QCPAxis*>(valueAxisBase());
        return axis && axis->scale().isLog();
    }();
    const bool impulses = std::any_of(mComponents.begin(), mComponents.end(), [](const QCPLineComponent& c)
                                      { return c.visible && c.lineStyle == lsImpulse; });
    if (logValueAxis && impulses)
        context.noteTransformDependency(); // the baseline follows the value axis' range bound

    // Fills and error bars are data-space commands too; both record before the lines so the replay
    // keeps fills under bars under lines.
    recordFills(context, ds, begin, end);
    recordErrorBars(context, ds, /*rawRows=*/true, begin, end);

    const int columns = std::min(componentCount(), ds.columnCount());
    const bool coloured = mColor.hasValues();
    for (int c = 0; c < columns; ++c)
    {
        const QCPLineComponent& comp = component(c);
        if (!comp.visible)
            continue;
        if (comp.lineStyle == lsNone && comp.scatterStyle.isNone())
            continue;

        // simplify: no decimation on this branch; every row is recorded and mapped per frame.
        // Upgrade: the J-6 box query and data-space decimation by keyWindow().
        const bool wantsRows = coloured || !comp.selection.isEmpty();
        std::vector<qsizetype> sourceIndices;
        std::vector<QPointF> line
            = ds.linesInData(c, begin, end, /*pixelsPerKey=*/0.0,
                             wantsRows ? &sourceIndices : nullptr, /*keyScale=*/keyScale,
                             /*cacheGaps=*/false);
        if (line.empty())
            continue;
        recordComponent(context, c, std::move(line), sourceIndices, ds, coloured, baseline);
    }
    recordSelectionDecoration(context);
}

namespace
{
// The selection is simplified (sorted, disjoint): a binary search finds the one range that can
// hold a row or a key, so a selection of many ranges costs log(ranges) per vertex.
template <typename Reaches>
qsizetype firstRangeReaching(const QCPDataSelection& selection, const Reaches& reaches)
{
    qsizetype lo = 0, hi = selection.dataRangeCount();
    while (lo < hi)
    {
        const qsizetype mid = lo + (hi - lo) / 2;
        if (reaches(selection.dataRange(mid)))
            hi = mid;
        else
            lo = mid + 1;
    }
    return lo;
}
} // namespace

namespace
{
struct SelectionRun
{
    std::size_t first = 0, last = 0;
    bool selected = false;
};

// Runs of equally selected vertices, the unselected ones first so the selected pen draws over the
// vertex they share. An unselected run reaches one vertex into each selected neighbour, so the two
// pens meet, as 2.x widened its unselected segments.
std::vector<SelectionRun> selectionRuns(const std::vector<char>& selected)
{
    const std::size_t count = selected.size();
    std::vector<SelectionRun> runs;
    for (std::size_t first = 0; first < count;)
    {
        std::size_t last = first + 1;
        while (last < count && selected[last] == selected[first])
            ++last;
        if (selected[first])
            runs.push_back({ first, last, true });
        else
            runs.push_back({ first > 0 ? first - 1 : 0, std::min(count, last + 1), false });
        first = last;
    }
    std::stable_partition(runs.begin(), runs.end(), [](const SelectionRun& run) { return !run.selected; });
    return runs;
}
} // namespace

std::vector<char> QCPGraph::selectedVertices(int column, const QCPDataSource& ds,
                                                  const std::vector<QPointF>& line,
                                                  const std::vector<qsizetype>& rows) const
{
    const bool byRow = &ds == mDataSource.get();
    std::vector<char> selected(line.size(), 0);
    char previous = 0;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        if (byRow && rows[i] >= 0)
            previous = rowIsSelected(column, ds, rows[i]) ? 1 : 0;
        else if (!byRow && std::isfinite(line[i].x()))
            previous = keyIsSelected(column, line[i].x()) ? 1 : 0;
        selected[i] = previous;
    }
    return selected;
}

namespace
{
//! The rows of \a data that the selected vertices of \a line stand at, ascending. The vertices of bins have no
//! \a rows: theirs is the first row that is not before them.
std::vector<qsizetype> rowsOfSelected(const std::vector<QPointF>& line, const std::vector<char>& selected,
                                      const std::vector<qsizetype>* rows, const QCPDataSource& data)
{
    std::vector<qsizetype> found;
    for (std::size_t i = 0; i < line.size(); ++i)
        if (selected[i] && std::isfinite(line[i].x()) && std::isfinite(line[i].y()))
            found.push_back(rows ? (*rows)[i] : data.findBegin(line[i].x(), /*expandedRange=*/false));
    return found;
}

//! The rows of \a data that start a new part of \a line, after a break. \a rows as above.
std::vector<qsizetype> rowsAfterBreaks(const std::vector<QPointF>& line, const std::vector<qsizetype>* rows,
                                       const QCPDataSource& data)
{
    std::vector<qsizetype> found;
    std::optional<std::size_t> before;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        if (!std::isfinite(line[i].x()))
            continue;
        if (before && i - *before > 1)
        {
            // A thinned vertex is beside its row, on either side: the middle of the hole is not.
            const double middle = std::midpoint(line[*before].x(), line[i].x());
            const qsizetype cut = data.findBegin(middle, /*expandedRange=*/false);
            // A hole between equal keys has no middle.
            found.push_back(rows ? std::clamp(cut, (*rows)[*before] + 1, std::max((*rows)[*before] + 1, (*rows)[i]))
                                 : cut);
        }
        before = i;
    }
    return found;
}

//! \a range without the rows at its ends that have no key.
qcp::algo::IndexRange withKeysAtItsEnds(qcp::algo::IndexRange range, const QCPDataSource& data)
{
    while (range.begin < range.end && !std::isfinite(data.keyAt(range.begin)))
        ++range.begin;
    while (range.begin < range.end && !std::isfinite(data.keyAt(range.end - 1)))
        --range.end;
    return range;
}

//! The selected ranges in \a shown, cut at each row of \a cuts.
std::vector<qcp::algo::IndexRange> piecesIn(const QCPDataSelection& selection, qcp::algo::IndexRange shown,
                                            const std::vector<qsizetype>& cuts)
{
    std::vector<qcp::algo::IndexRange> pieces;
    auto cut = cuts.begin();
    const qsizetype first = firstRangeReaching(selection, [&](const QCPDataRange& r) { return r.end() > shown.begin; });
    for (qsizetype i = first; i < selection.dataRangeCount() && selection.dataRange(i).begin() < shown.end; ++i)
    {
        qsizetype begin = std::max<qsizetype>(selection.dataRange(i).begin(), shown.begin);
        const qsizetype end = std::min<qsizetype>(selection.dataRange(i).end(), shown.end);
        for (cut = std::upper_bound(cut, cuts.end(), begin); cut != cuts.end() && *cut < end; ++cut)
            pieces.push_back({ std::exchange(begin, *cut), *cut });
        pieces.push_back({ begin, end });
    }
    return pieces;
}

//! Takes the mark off the vertices of \a line inside \a ranges of the rows of \a data.
void unmark(std::vector<char>& selected, const std::vector<QPointF>& line,
            const std::vector<qcp::algo::IndexRange>& ranges, const QCPDataSource& data)
{
    auto range = ranges.begin();
    bool isInside = false; // a break goes with the vertex before it
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        if (const double key = line[i].x(); std::isfinite(key))
        {
            while (range != ranges.end() && data.keyAt(range->end - 1) < key)
                ++range;
            isInside = range != ranges.end() && data.keyAt(range->begin) <= key;
        }
        if (isInside)
            selected[i] = 0;
    }
}
} // namespace

double QCPGraph::thinnedPixelsPerScale(const QCPDrawContext& context, const QCPDataSource& ds) const
{
    if (drawsInDataSpace() || (&ds == mDataSource.get() && !mAdaptiveSampling))
        return 0.0;
    const double recorded = context.keyWindow().pixelsPerScale;
    return recorded > 0.0 ? recorded : qcpKeyPixelsPerScaleUnit(keyAxisRaw());
}

qcp::algo::IndexRange QCPGraph::rowsInWindow(const QCPDrawContext& context) const
{
    const QCPRange keys = context.keyWindow().keys;
    if (!(keys.size() > 0.0))
        return { 0, mDataSource->size() };
    return { mDataSource->findBegin(keys.lower), mDataSource->findEnd(keys.upper) };
}

bool QCPGraph::hasMarkerIn(int column, qcp::algo::IndexRange rows) const
{
    const QCPDataSource& data = *mDataSource;
    for (qsizetype row = qcp::algo::firstMarkedRow(data, rows.begin, mScatterSkip); row < rows.end;
         row += qsizetype(mScatterSkip) + 1)
        if (std::isfinite(data.keyAt(row)) && std::isfinite(data.valueAt(column, row)))
            return true;
    return false;
}

std::vector<qcp::algo::IndexRange> QCPGraph::loneSelectedRows(
    const QCPDrawContext& context, int column, const QCPDataSource& ds, const std::vector<QPointF>& line,
    const std::vector<qsizetype>& rows, const std::vector<char>& selected) const
{
    const QCPLineComponent& comp = component(column);
    const QCPDataSource& data = *mDataSource;
    const bool isBinned = &ds != &data;
    const QCPScale keyScale = shownKeyScale();
    const double pixelsPerScale = thinnedPixelsPerScale(context, ds);
    const auto pixelsBetween = [&](qsizetype first, qsizetype last)
    { return qAbs(keyScale.toScale(data.keyAt(last)) - keyScale.toScale(data.keyAt(first))) * pixelsPerScale; };

    const qcp::algo::IndexRange shown = rowsInWindow(context);
    const std::vector<qsizetype>* rowsOfLine = isBinned ? nullptr : &rows;
    const std::vector<qsizetype> vertices = rowsOfSelected(line, selected, rowsOfLine, data);
    const bool isSeenAlone
        = comp.lineStyle == lsImpulse || (!comp.scatterStyle.isNone() && mScatterSkip == 0);
    const std::ptrdiff_t enough = isSeenAlone ? 1 : 2;

    std::vector<qcp::algo::IndexRange> lone;
    // Without a line, a row whose marker is skipped is not seen.
    if (comp.lineStyle == lsNone)
    {
        for (const qcp::algo::IndexRange& piece : piecesIn(comp.selection, shown, {}))
            if (!hasMarkerIn(column, piece))
                lone.push_back(piece);
        return lone;
    }
    auto vertex = vertices.begin();
    for (const qcp::algo::IndexRange& cut : piecesIn(comp.selection, shown, rowsAfterBreaks(line, rowsOfLine, data)))
    {
        const qcp::algo::IndexRange piece = withKeysAtItsEnds(cut, data);
        if (piece.begin >= piece.end)
            continue;
        vertex = std::lower_bound(vertex, vertices.end(), piece.begin);
        const auto end = std::lower_bound(vertex, vertices.end(), piece.end);
        // A bin has the values of its rows, selected or not: fewer than two pixels of them are not trusted.
        const bool isDrawn = end - vertex >= enough
            && (!isBinned
                || (pixelsBetween(piece.begin, piece.end - 1) >= 2.0 && pixelsBetween(piece.begin, *vertex) <= 2.0
                    && pixelsBetween(*(end - 1), piece.end - 1) <= 2.0));
        if (!isDrawn)
            lone.push_back(piece);
        vertex = end;
    }
    return lone;
}

void QCPGraph::recordComponent(QCPDrawContext& context, int column, std::vector<QPointF> line,
                                    const std::vector<qsizetype>& rows,
                                    const QCPDataSource& ds, bool coloured,
                                    double impulseBaseline) const
{
    const QCPLineComponent& comp = component(column);
    // Defensive: indices that do not match the points are never used.
    const bool aligned = rows.size() == line.size();
    const bool indexed = coloured && aligned;
    QVector<qsizetype> dataIdx;
    if (indexed)
    {
        dataIdx.reserve(static_cast<qsizetype>(rows.size()));
        for (const qsizetype row : rows)
            dataIdx.append(row);
    }
    const bool hasMarkers = !comp.scatterStyle.isNone();
    if (comp.lineStyle == lsNone && mScatterSkip == 0)
    {
        if (hasMarkers)
            recordMarkers(context, column, coloured); // a selected row always has one
        return;
    }

    // Without the rows a selection cannot be placed: the whole line takes it, as a whole selection
    // does.
    if (comp.selection.isEmpty() || !aligned || mSelectable == QCP::stWhole)
    {
        const bool selected = !comp.selection.isEmpty();
        recordLine(context, comp.lineStyle, std::move(line), dataIdx,
                   selected ? selectedLinePen(comp) : comp.pen, impulseBaseline);
        if (hasMarkers)
            recordMarkers(context, column, coloured);
        return;
    }

    std::vector<char> selected = selectedVertices(column, ds, line, rows);
    const std::vector<qcp::algo::IndexRange> lone = loneSelectedRows(context, column, ds, line, rows, selected);
    if (&ds != mDataSource.get())
        unmark(selected, line, lone, *mDataSource);
    for (const SelectionRun& run : selectionRuns(selected))
    {
        const auto first = std::ptrdiff_t(run.first);
        const auto last = std::ptrdiff_t(run.last);
        recordLine(context, comp.lineStyle,
                   std::vector<QPointF>(line.begin() + first, line.begin() + last),
                   indexed ? dataIdx.mid(first, last - first) : QVector<qsizetype>(),
                   run.selected ? selectedLinePen(comp) : comp.pen, impulseBaseline);
    }
    if (hasMarkers)
        recordMarkers(context, column, coloured);
    recordLoneRows(context, column, lone, coloured, impulseBaseline, thinnedPixelsPerScale(context, ds));
}

namespace
{
//! The lowest and the highest of the selected rows in one pixel's span of keys.
struct PixelRows
{
    double pixel = 0.0;
    bool continues = false; //!< the selected range of the pixel before
    std::pair<qsizetype, QPointF> lowest, highest;

    void add(qsizetype row, QPointF point)
    {
        if (point.y() < lowest.second.y())
            lowest = { row, point };
        if (point.y() > highest.second.y())
            highest = { row, point };
    }
    [[nodiscard]] bool isOneRow() const { return lowest.first == highest.first; }
};

// simplify: a million selected rows are read here at most, evenly spread, each time the line is recorded.
// Upgrade: a summary of the selected rows, made by a worker.
constexpr qsizetype kLoneRowsRead = 1'000'000;

std::vector<PixelRows> pixelsOf(const std::vector<qcp::algo::IndexRange>& ranges, const QCPDataSource& data,
                                int column, double pixelsPerScale, const QCPScale& keyScale)
{
    qsizetype selected = 0;
    for (const qcp::algo::IndexRange& range : ranges)
        selected += range.end - range.begin;
    const qsizetype step = selected / kLoneRowsRead + 1;
    std::vector<PixelRows> pixels;
    qsizetype skipped = 0; // of the rows before the next one to read, those already behind
    for (const qcp::algo::IndexRange& range : ranges)
    {
        qsizetype row = range.begin + skipped;
        bool continues = false;
        for (; row < range.end; row += step)
        {
            const QPointF point(data.keyAt(row), data.valueAt(column, row));
            if (!std::isfinite(point.x()) || !std::isfinite(point.y()))
                continue;
            // Without thinning every row is on its own, as its vertex is.
            const double pixel = pixelsPerScale > 0.0 ? std::floor(keyScale.toScale(point.x()) * pixelsPerScale)
                                                      : double(row);
            if (!std::isfinite(pixel))
                continue; // a log axis has no place for it
            if (pixels.empty() || pixels.back().pixel != pixel)
                pixels.push_back({ pixel, continues, { row, point }, { row, point } });
            else
                pixels.back().add(row, point);
            continues = true;
        }
        skipped = row - range.end;
    }
    return pixels;
}

//! Whether pixel \a i would hardly be seen without a dot: nothing is drawn on either side of it.
bool standsAlone(const std::vector<PixelRows>& pixels, std::size_t i)
{
    const auto isJoined = [&](std::size_t left, std::size_t right)
    {
        return pixels[right].continues
            || (!pixels[left].isOneRow() && !pixels[right].isOneRow()
                && pixels[right].pixel - pixels[left].pixel <= 1.0);
    };
    return !(i > 0 && isJoined(i - 1, i)) && !(i + 1 < pixels.size() && isJoined(i, i + 1));
}
} // namespace

// A selection names rows; the line on screen has a few vertices per pixel. The rows of a rect on a noisy
// line, or one clicked row, have no segment there: each pixel draws the lowest and the highest of its own.
// A row on its own is a dot, since a line needs two.
void QCPGraph::recordLoneRows(QCPDrawContext& context, int column,
                              const std::vector<qcp::algo::IndexRange>& lone, bool coloured,
                              double impulseBaseline, double pixelsPerScale) const
{
    if (lone.empty())
        return;
    const QCPLineComponent& comp = component(column);
    const bool hasMarkers = !comp.scatterStyle.isNone();
    const bool allHaveMarkers = hasMarkers && mScatterSkip == 0;
    const std::vector<PixelRows> pixels
        = pixelsOf(lone, *mDataSource, column, pixelsPerScale, shownKeyScale());

    ColumnLine strokes, dots;
    const auto append = [](ColumnLine& to, const std::pair<qsizetype, QPointF>& row)
    {
        to.points.push_back(row.second);
        to.rows.push_back(row.first);
    };
    for (std::size_t i = 0; i < pixels.size(); ++i)
    {
        const auto [first, last] = std::minmax(pixels[i].lowest, pixels[i].highest,
                                               [](const auto& a, const auto& b) { return a.first < b.first; });
        if (!strokes.points.empty() && !pixels[i].continues)
            append(strokes, { -1, QPointF(qQNaN(), qQNaN()) });
        append(strokes, first);
        if (!pixels[i].isOneRow())
            append(strokes, last);
        if (allHaveMarkers || (!hasMarkers && comp.lineStyle != lsImpulse && !standsAlone(pixels, i)))
            continue;
        append(dots, first);
        if (!pixels[i].isOneRow())
            append(dots, last);
    }
    if (strokes.points.empty())
        return;

    const QPen pen = selectedLinePen(comp);
    recordLine(context, comp.lineStyle, std::move(strokes.points),
               coloured ? QVector<qsizetype>(strokes.rows.begin(), strokes.rows.end()) : QVector<qsizetype>(),
               pen, impulseBaseline);
    if (dots.points.empty() || (!hasMarkers && (comp.lineStyle == lsImpulse || pen.style() == Qt::NoPen)))
        return;
    std::shared_ptr<std::vector<QRgb>> colours;
    if (coloured)
    {
        colours = std::make_shared<std::vector<QRgb>>();
        std::ranges::transform(dots.rows, std::back_inserter(*colours),
                               [this](qsizetype row) { return pointColour(mColor, row); });
    }
    const QCPScatterStyle dot(QCPScatterStyle::ssDisc, QPen(pen.color(), pen.widthF()), QBrush(pen.color()),
                              QCP::PixelLength { pen.widthF() + 4.0 }); // stands out of the line
    context.markers(std::make_shared<const std::vector<QPointF>>(std::move(dots.points)), colours,
                    hasMarkers ? selectedMarkerStyle(comp) : dot);
}

void QCPGraph::recordLine(QCPDrawContext& context, LineStyle style, std::vector<QPointF> line,
                               const QVector<qsizetype>& dataIdx, QPen pen,
                               double impulseBaseline) const
{
    const bool indexed = !dataIdx.isEmpty();
    if (style == lsNone)
        return;
    if (style == lsLine)
    {
        if (line.size() >= 2)
            context.polyline(std::make_shared<const std::vector<QPointF>>(std::move(line)),
                             indexed ? segmentColours(mColor, dataIdx) : nullptr, pen);
        return;
    }
    const QVector<QPointF> points(line.begin(), line.end());
    QVector<QPointF> vertices;
    switch (style)
    {
        case lsStepLeft:
            vertices = qcp::toStepLeftLines(points, /*keyIsVertical=*/false);
            break;
        case lsStepRight:
            vertices = qcp::toStepRightLines(points, /*keyIsVertical=*/false);
            break;
        case lsStepCenter:
            vertices = stepCentreLines(points, qcp::fill::StepSpace(keyAxisBase()));
            break;
        case lsImpulse:
            vertices = separatedPairs(
                qcp::toImpulseLines(points, /*keyIsVertical=*/false, impulseBaseline));
            pen.setCapStyle(Qt::FlatCap);
            break;
        default:
            vertices = points;
            break;
    }
    if (vertices.size() < 2)
        return;
    std::shared_ptr<const std::vector<QRgb>> colours;
    if (indexed)
    {
        QVector<qsizetype> vertexIdx = lineIndices(style, dataIdx);
        if (style == lsImpulse)
            vertexIdx = separatedPairIndices(vertexIdx);
        colours = segmentColours(mColor, vertexIdx);
    }
    context.polyline(sharedPoints(vertices), colours, pen);
}

namespace
{
//! What \a all holds beside \a taken, which is ascending.
std::vector<qcp::algo::IndexRange> rowsBeside(const std::vector<qcp::algo::IndexRange>& taken,
                                              qcp::algo::IndexRange all)
{
    std::vector<qcp::algo::IndexRange> rest;
    for (const qcp::algo::IndexRange& range : taken)
    {
        if (all.begin < range.begin)
            rest.push_back({ all.begin, range.begin });
        all.begin = range.end;
    }
    if (all.begin < all.end)
        rest.push_back(all);
    return rest;
}
}

// Markers sit at the rows, not at the vertices of the line: many rows have none.
void QCPGraph::recordMarkers(QCPDrawContext& context, int column, bool coloured) const
{
    if (column >= mDataSource->columnCount())
        return; // the bins on screen are those of the source before
    const QCPLineComponent& comp = component(column);
    const qcp::algo::IndexRange shown = rowsInWindow(context);
    const bool allSelected = mSelectable == QCP::stWhole && !comp.selection.isEmpty();
    const std::vector<qcp::algo::IndexRange> selected = allSelected
        ? std::vector { shown }
        : piecesIn(comp.selection, shown, {});
    const auto cells = markerCells(context, shown);
    const auto mark = [&](const std::vector<qcp::algo::IndexRange>& rows, const QCPScatterStyle& style)
    {
        auto points = std::make_shared<std::vector<QPointF>>();
        auto colours = coloured ? std::make_shared<std::vector<QRgb>>() : nullptr;
        for (const qsizetype row : qcp::algo::rowsToMark(*mDataSource, column, rows, mScatterSkip, cells))
        {
            const QPointF point(mDataSource->keyAt(row), mDataSource->valueAt(column, row));
            if (!qIsFinite(point.x()) || !qIsFinite(point.y()))
                continue;
            points->push_back(point);
            if (coloured)
                colours->push_back(pointColour(mColor, row));
        }
        if (!points->empty())
            context.markers(points, colours, style);
    };
    mark(rowsBeside(selected, shown), markerStyle(comp.scatterStyle, comp.pen));
    mark(selected, selectedMarkerStyle(comp));
}

std::optional<qcp::algo::MarkerCells> QCPGraph::markerCells(const QCPDrawContext& context,
                                                            qcp::algo::IndexRange rows) const
{
    if (drawsInDataSpace() || !mAdaptiveSampling
        || (rows.end - rows.begin) / (qsizetype(mScatterSkip) + 1) <= qcp::algo::kMostMarkersAsTheyAre)
        return std::nullopt;
    const QCPAxis& valueAxis = *valueAxisRaw();
    const qcp::algo::MarkerCells cells { keyAxisRaw()->scale(), qcpKeyPixelsPerScaleUnit(keyAxisRaw()), context.keyWindow().keys,
                                         valueAxis.scale(), qcpKeyPixelsPerScaleUnit(&valueAxis),
                                         context.valueWindow() };
    const bool hasPixels = cells.pixelsPerKey > 0.0 && cells.pixelsPerValue > 0.0 && cells.values.size() > 0.0
        && std::isfinite(cells.values.size());
    return hasPixels ? std::optional(cells) : std::nullopt;
}

bool QCPGraph::decoratorIsTheUsers() const
{
    if (!mSelectionDecorator)
        return false;
    if (typeid(*mSelectionDecorator) != typeid(QCPSelectionDecorator))
        return true;
    return mSelectionDecorator->isStyled();
}

QPen QCPGraph::selectedLinePen(const QCPLineComponent& comp) const
{
    return decoratorIsTheUsers() ? mSelectionDecorator->pen() : comp.selectedPen;
}

QCPScatterStyle QCPGraph::selectedMarkerStyle(const QCPLineComponent& comp) const
{
    return decoratorIsTheUsers() ? mSelectionDecorator->getFinalScatterStyle(comp.scatterStyle)
                                 : markerStyle(comp.scatterStyle, comp.selectedPen);
}

void QCPGraph::recordSelectionDecoration(QCPDrawContext& context) const
{
    // Only a decorator subclass draws a decoration of its own: the base class's is empty, and
    // recording a painter callback for it would make every selection change a view change.
    if (!mSelectionDecorator || selection().isEmpty()
        || typeid(*mSelectionDecorator) == typeid(QCPSelectionDecorator))
        return;
    // The built-in bracket's shapes are recorded after the lines, so the replay draws them over
    // what the GPU draws. A custom style, or a subclass that may redraw its brackets, stays on the
    // painter callback.
    const auto* bracket = dynamic_cast<const QCPSelectionDecoratorBracket*>(mSelectionDecorator);
    const bool builtInBracket = bracket && typeid(*bracket) == typeid(QCPSelectionDecoratorBracket);
    if (builtInBracket && bracket->recordDecoration(context, selection()))
        return;
    context.painter(
        [this](QCPPainter& painter, const QCPTransform&)
        {
            if (mSelectionDecorator)
                mSelectionDecorator->drawDecoration(&painter, selection());
        });
}

bool QCPGraph::fillDrawable(const Fill& fill, int columnCount) const
{
    const auto shown = [&](int column)
    {
        return column >= 0 && column < columnCount && column < mComponents.size()
            && mComponents[column].visible;
    };
    return shown(fill.owner) && mComponents[fill.owner].lineStyle != lsImpulse;
}

qcp::fill::Step QCPGraph::ownerStep(const QCPLineComponent& owner)
{
    switch (owner.lineStyle) {
        case lsStepLeft:   return qcp::fill::Step::Left;
        case lsStepRight:  return qcp::fill::Step::Right;
        case lsStepCenter: return qcp::fill::Step::Center;
        default:           return qcp::fill::Step::None;
    }
}

std::vector<qcp::fill::StripPoint>
QCPGraph::fillRows(const Fill& fill, const QCPDataSource& ds, qsizetype begin,
                   qsizetype end) const
{
    const QCPScale keyScale = shownKeyScale();
    const auto gaps = ds.gapsBefore(begin, end, /*cacheGaps=*/!drawsInDataSpace(), keyScale);
    const auto edge = [this](double value)
    {
        return drawsInDataSpace() ? dataSpaceFillValue(value)
                                  : qcp::fill::fillValue(*valueAxisRaw(), value);
    };
    Q_ASSERT(gaps.size() == std::max<qsizetype>(0, end - begin)); // gapsBefore() holds one entry per row
    const double constant = edge(fill.target);
    std::vector<qcp::fill::StripPoint> rows;
    rows.reserve(static_cast<std::size_t>(std::max<qsizetype>(0, end - begin)));
    for (qsizetype i = begin; i < end; ++i)
        rows.push_back({ ds.keyAt(i), edge(ds.valueAt(fill.owner, i)), constant,
                         gaps[static_cast<std::size_t>(i - begin)] != 0, i });
    return rows;
}

// A straight-segment frame spaces its corners in the space its reader sees. Binned when the rows
// outnumber 4 per pixel, the lines' own L2 density (kLevel2PixelMultiplier), and then the recording
// depends on the transform: a replay at another zoom remakes its bins.
std::vector<qcp::fill::StripPoint> QCPGraph::shapeFillRows(
    QCPDrawContext& context, const Fill& fill, std::vector<qcp::fill::StripPoint> rows) const
{
    // The data-space branch has no key pixel: it keeps every row (the simplify note in
    // drawInDataSpace names the ceiling).
    if (!drawsInDataSpace())
        rows = qcp::fill::binnedForAxis(context, *keyAxisRaw(), std::move(rows));
    return qcp::fill::steppedOnScreen(std::move(rows), ownerStep(mComponents[fill.owner]),
                                      qcp::fill::StepSpace(keyAxisBase()));
}

bool QCPGraph::rowIsSelected(int column, const QCPDataSource& ds, qsizetype row) const
{
    if (column < 0 || column >= mComponents.size())
        return false;
    const QCPDataSelection& selection = mComponents[column].selection;
    if (selection.isEmpty())
        return false;
    if (mSelectable == QCP::stWhole) // 2.x: any selection draws the whole plottable selected
        return true;
    if (mDataSource && &ds == mDataSource.get())
    {
        const qsizetype i = firstRangeReaching(selection,
                                         [row](const QCPDataRange& r) { return r.end() > row; });
        return i < selection.dataRangeCount() && selection.dataRange(i).begin() <= row;
    }
    return row >= 0 && row < ds.size() && keyIsSelected(column, ds.keyAt(row));
}

// A resampled row is not a source row: a selection range becomes the key interval its first and
// last source rows span.
bool QCPGraph::keyIsSelected(int column, double key) const
{
    if (!mDataSource || mDataSource->empty())
        return false;
    const QCPDataSelection& selection = mComponents[column].selection;
    const qsizetype size = mDataSource->size();
    const auto keyAtRow = [&](qsizetype r)
    { return mDataSource->keyAt(std::clamp(r, qsizetype{0}, size - 1)); };
    const qsizetype i = firstRangeReaching(
        selection, [&](const QCPDataRange& r) { return r.end() > 0 && keyAtRow(r.end() - 1) >= key; });
    for (qsizetype k = i; k < selection.dataRangeCount(); ++k)
    {
        const QCPDataRange range = selection.dataRange(k);
        const qsizetype begin = std::clamp<qsizetype>(range.begin(), 0, size);
        const qsizetype end = std::clamp<qsizetype>(range.end(), begin, size);
        if (begin >= end)
            continue;
        return keyAtRow(begin) <= key && key <= keyAtRow(end - 1);
    }
    return false;
}

// One fillBetween command per selected/unselected run of this graph's component selection. The
// split is decided on the raw source rows, before binning or step expansion changes the indices. A
// gap pinches both series together, so neither the polygon nor the ribbon spans it.
void QCPGraph::recordFills(QCPDrawContext& context, const QCPDataSource& ds,
                                qsizetype begin, qsizetype end) const
{
    for (const Fill& fill : mFills)
    {
        if (!fillDrawable(fill, ds.columnCount()))
            continue;
        const std::vector<qcp::fill::StripPoint> raw = fillRows(fill, ds, begin, end);
        if (raw.empty())
            continue;

        const QCPAxis* valueAxis = qobject_cast<const QCPAxis*>(valueAxisBase());
        if (valueAxis && valueAxis->scale().isLog())
            context.noteTransformDependency(); // the baseline follows the axis' bound nearer zero

        const auto recordRun = [&](std::size_t first, std::size_t last, bool selected) {
            const QBrush brush = fillRunBrush(fill, selected);
            if (brush.color().alpha() == 0)
                return;
            std::vector<qcp::fill::StripPoint> run(raw.begin() + std::ptrdiff_t(first),
                                                   raw.begin() + std::ptrdiff_t(last));
            const std::vector<qcp::fill::StripPoint> rows
                = shapeFillRows(context, fill, std::move(run));
            if (rows.empty())
                return;
            const auto [upper, lower] = qcp::fill::fillSeries(rows);
            if (!upper)
                return;
            context.fillBetween(upper, lower, brush);
        };
        const auto selectedAt = [&](std::size_t index)
        {
            const qsizetype row
                = raw[index].sourceRow >= 0 ? raw[index].sourceRow : static_cast<qsizetype>(index);
            return rowIsSelected(fill.owner, ds, row);
        };

        if (mComponents[fill.owner].selection.isEmpty())
        {
            recordRun(0, raw.size(), false);
            continue;
        }

        std::size_t first = 0;
        while (first < raw.size())
        {
            const bool selected = selectedAt(first);
            std::size_t last = first + 1;
            while (last < raw.size() && selectedAt(last) == selected)
                ++last;
            // The next run's first row closes this run's last segment; both may draw it.
            recordRun(first, std::min(last + 1, raw.size()), selected);
            first = last;
        }
    }
}

bool QCPGraph::errorBarsDrawable(const ErrorBars& spec, int columnCount) const
{
    const int last = std::min<int>(columnCount, mComponents.size());
    return std::max({spec.value, spec.lower, spec.upper}) < last && mComponents[spec.value].visible;
}

QPen QCPGraph::errorBarPen(const ErrorBars& spec) const
{
    return spec.pen.value_or(mComponents[spec.value].pen);
}

std::vector<qcp::errorbars::Bar> QCPGraph::errorBarRows(const ErrorBars& spec,
                                                             const QCPDataSource& ds,
                                                             qsizetype begin,
                                                             qsizetype end) const
{
    std::vector<qcp::errorbars::Bar> bars;
    bars.reserve(static_cast<std::size_t>(std::max<qsizetype>(0, end - begin)));
    const bool dataSpace = drawsInDataSpace();
    const auto edge = [this, dataSpace](double value)
    { return dataSpace ? value : qcp::fill::fillValue(*valueAxisRaw(), value); };
    for (qsizetype i = begin; i < end; ++i)
    {
        const double y = edge(ds.valueAt(spec.value, i));
        // std::min/max return their first argument when either is NaN, so a NaN bound stays NaN.
        // Unlike the helpers they replace, a -inf lower or +inf upper value now wins over the
        // bound. On the data-space branch the values stay raw: a log frame maps what it can and a
        // side it cannot place is dropped by the replay, never clamped onto another value.
        bars.push_back({ ds.keyAt(i), y,
                         edge(std::min(ds.valueAt(spec.lower, i), y)),
                         edge(std::max(ds.valueAt(spec.upper, i), y)) });
    }
    return bars;
}

// The fit question is asked in pixels: a bar outside the view, or one without a value, does not
// count.
bool QCPGraph::errorBarsFitInView(std::span<const qcp::errorbars::Bar> bars,
                                       double minSpacingPx) const
{
    const QRect rect = axisRectOf(keyAxisRaw())->rect();
    const bool vertical = keyAxisRaw()->orientation() == Qt::Vertical;
    const double first = vertical ? rect.top() : rect.left();
    const double last = vertical ? rect.bottom() : rect.right();
    std::vector<qcp::errorbars::Bar> shown;
    for (qcp::errorbars::Bar bar : bars)
    {
        const double pixel = keyAxisRaw()->coordToPixel(bar.key);
        if (std::isfinite(pixel) && pixel >= first && pixel <= last && qcp::errorbars::resolve(bar))
        {
            bar.key = pixel;
            shown.push_back(bar);
        }
    }
    return qcp::errorbars::barsFit(shown, minSpacingPx);
}

std::vector<qcp::fill::StripPoint> QCPGraph::errorBandRows(
    const ErrorBars& spec, const QCPDataSource& ds, qsizetype begin, qsizetype end) const
{
    const auto bars = errorBarRows(spec, ds, begin, end);
    const QCPScale keyScale = shownKeyScale();
    const auto gaps = ds.gapsBefore(begin, end, /*cacheGaps=*/!drawsInDataSpace(), keyScale);
    Q_ASSERT(gaps.size() == static_cast<qsizetype>(bars.size())); // gapsBefore() holds one entry per row
    std::vector<qcp::fill::StripPoint> rows;
    rows.reserve(bars.size());
    for (std::size_t k = 0; k < bars.size(); ++k)
    {
        qcp::errorbars::Bar bar = bars[k];
        qcp::errorbars::resolve(bar);
        rows.push_back({bar.key, bar.lower, bar.upper, gaps[static_cast<std::size_t>(k)] != 0});
    }
    return qcp::fill::binnedWhenDense(*keyAxisRaw(), std::move(rows));
}

namespace
{
//! Each resolvable bar as its centre and its two data-space ends: the replay maps them and turns
//! the cap into a pixel whisker, so it is the same width on both sides on any key scale.
std::pair<std::vector<QPointF>, std::vector<QPointF>>
errorBarCentresAndEnds(const std::vector<qcp::errorbars::Bar>& bars)
{
    std::vector<QPointF> centres, ends;
    centres.reserve(bars.size());
    ends.reserve(2 * bars.size());
    for (qcp::errorbars::Bar bar : bars)
    {
        if (!qcp::errorbars::resolve(bar) || !std::isfinite(bar.key))
            continue;
        centres.emplace_back(bar.key, 0.5 * (bar.lower + bar.upper));
        ends.emplace_back(bar.key, bar.lower);
        ends.emplace_back(bar.key, bar.upper);
    }
    return { std::move(centres), std::move(ends) };
}
} // namespace

// Sparse bars are one command per selection state: the replay draws every stem and cap. Dense bars
// are the band they were, a fillBetween at the bars' colour, alpha 64, one for the selected rows and
// one for the others, their runs joined with breakBefore.
void QCPGraph::recordErrorBars(QCPDrawContext& context, const QCPDataSource& ds,
                                    bool rawRows, qsizetype begin, qsizetype end) const
{
    const bool dataSpace = drawsInDataSpace();
    for (const ErrorBars& spec : mErrorBars)
    {
        if (!errorBarsDrawable(spec, ds.columnCount()))
            continue;
        if (!dataSpace)
            context.noteTransformDependency(); // the caps are a pixel width and the fit is a pixel question
        const std::vector<qcp::errorbars::Bar> bars = errorBarRows(spec, ds, begin, end);
        const QCPLineComponent& comp = mComponents[spec.value];
        // There is no dense band in a data-space frame: the band is a pixel binning of the key
        // axis, which that frame does not have. A band builds its own rows: its bounds <= 0 on a
        // log axis stop at the axis edge.
        if (!dataSpace && (!rawRows || !errorBarsFitInView(bars, 3.0 * spec.capWidth.px)))
        {
            const auto bandBrush = [](QColor color)
            {
                color.setAlpha(64);
                return QBrush(color);
            };
            const auto recordBand = [&](std::span<const qcp::fill::StripPoint> rows,
                                        const QBrush& brush)
            {
                const auto [upper, lower] = qcp::fill::fillSeries(rows);
                if (!upper)
                    return;
                context.fillBetween(upper, lower, brush);
            };
            if (comp.selection.isEmpty())
            {
                const std::vector<qcp::fill::StripPoint> rows = errorBandRows(spec, ds, begin, end);
                recordBand(rows, bandBrush(errorBarPen(spec).color()));
                continue;
            }
            std::vector<qcp::fill::StripPoint> plainRows, selectedRows;
            const auto appendBand = [&](std::vector<qcp::fill::StripPoint>& into, qsizetype first,
                                        qsizetype last)
            {
                std::vector<qcp::fill::StripPoint> rows = errorBandRows(spec, ds, first, last);
                if (rows.empty())
                    return;
                if (!into.empty())
                    rows.front().breakBefore = true;
                into.insert(into.end(), rows.begin(), rows.end());
            };
            qsizetype first = begin;
            while (first < end)
            {
                const bool selected = rowIsSelected(spec.value, ds, first);
                qsizetype last = first + 1;
                while (last < end && rowIsSelected(spec.value, ds, last) == selected)
                    ++last;
                appendBand(selected ? selectedRows : plainRows, first, std::min(last + 1, end));
                first = last;
            }
            recordBand(plainRows, bandBrush(errorBarPen(spec).color()));
            recordBand(selectedRows, bandBrush(comp.selectedPen.color()));
            continue;
        }
        const auto recordBars = [&](std::vector<qcp::errorbars::Bar> group, const QPen& pen)
        {
            auto [centres, ends] = errorBarCentresAndEnds(group);
            if (centres.empty())
                return;
            context.errorBars(std::make_shared<const std::vector<QPointF>>(std::move(centres)),
                              std::make_shared<const std::vector<QPointF>>(std::move(ends)),
                              /*alongKeys=*/false, spec.capWidth.px, /*symbolGap=*/0.0, pen);
        };
        if (comp.selection.isEmpty())
        {
            recordBars(bars, errorBarPen(spec));
            continue;
        }
        std::vector<qcp::errorbars::Bar> plain, selected;
        for (std::size_t k = 0; k < bars.size(); ++k)
        {
            const qsizetype row = begin + static_cast<qsizetype>(k);
            (rowIsSelected(spec.value, ds, row) ? selected : plain).push_back(bars[k]);
        }
        recordBars(std::move(plain), errorBarPen(spec));
        recordBars(std::move(selected), comp.selectedPen);
    }
}

// The icon is a recording of its own: one unit-wide segment per shown component, fitted into the
// rect by the replay, so it never depends on the plot's data or axis ranges.
void QCPGraph::drawLegendIcon(QCPDrawContext& icon) const
{
    if (mComponents.isEmpty())
    {
        icon.rect(QCP::Data { 0.0, -0.5 }, QCP::Data { 1.0, 0.5 }, QPen(Qt::NoPen),
                  QBrush(Qt::NoBrush));
        recordLegendSegment(icon, firstComponentStyle(), emptyGraphFillBrush(), 0.0);
        return;
    }
    const QVector<int> shown = legendComponents();
    if (shown.isEmpty())
        return;

    const double segments = shown.size();
    // The visible extent: it gives the fitted transform the icon's box.
    icon.rect(QCP::Data { 0.0, -0.5 }, QCP::Data { segments, 0.5 }, QPen(Qt::NoPen),
              QBrush(Qt::NoBrush));
    for (int k = 0; k < shown.size(); ++k)
    {
        const QCPLineComponent& comp = mComponents[shown[k]];
        if (!comp.visible)
            continue;
        const auto fill = componentFill(shown[k]);
        recordLegendSegment(icon, comp,
                            fill ? std::optional<QBrush>(effectiveFillBrush(*fill)) : std::nullopt,
                            k);
        if (const auto bars = componentErrorBars(shown[k]))
        {
            // 5 px half stem, 3 px half cap on a 20 px segment, in segment fractions.
            icon.errorBars(sharedPoints(QVector<QPointF> { QPointF(k + 0.5, 0.0) }),
                           sharedPoints(QVector<QPointF> { QPointF(0.15, 0.25) }),
                           errorBarPen(*bars));
        }
    }
}

void QCPGraph::recordLegendSegment(QCPDrawContext& icon, const QCPLineComponent& comp,
                                        const std::optional<QBrush>& fill, double x0) const
{
    const double x1 = x0 + 1;
    const double centre = x0 + 0.5;
    if (fill)
        icon.rect(QCP::Data { x0, -0.3 }, QCP::Data { x1, 0.3 }, QPen(Qt::NoPen), *fill);
    if (mColor.hasValues())
    {
        std::vector<QPointF> points;
        std::vector<QRgb> colours;
        for (int s = 0; s <= 4; ++s)
        {
            points.emplace_back(x0 + (x1 - x0) * s / 4.0, 0.0);
            colours.push_back(qcp::runColor(mColor, s * 255 / 4).rgba());
        }
        icon.polyline(std::make_shared<const std::vector<QPointF>>(std::move(points)),
                      std::make_shared<const std::vector<QRgb>>(std::move(colours)), comp.pen);
    }
    else if (comp.lineStyle != lsNone)
    {
        icon.polyline(sharedPoints(QVector<QPointF> { QPointF(x0, 0.0), QPointF(x1, 0.0) }),
                      comp.pen);
    }
    if (!comp.scatterStyle.isNone())
        icon.markers(sharedPoints(QVector<QPointF> { QPointF(centre, 0.0) }),
                     markerStyle(comp.scatterStyle, comp.pen));
}

// A graph without data has no component: its legend shows the one its first column will be, as
// 2.x drew an empty graph's pen.
QCPLineComponent QCPGraph::firstComponentStyle() const
{
    QCPLineComponent style;
    style.pen = mExplicitPen.value_or(QPen(cycleColor(0), mPen.widthF()));
    style.lineStyle = mLineStyle;
    if (mExplicitScatterStyle)
        style.scatterStyle = *mExplicitScatterStyle;
    return style;
}

std::optional<QBrush> QCPGraph::emptyGraphFillBrush() const
{
    if (mBrush.style() == Qt::NoBrush)
        return std::nullopt;
    return mBrush;
}

static void drawErrorBarGlyph(QCPPainter* painter, const QPointF& center, const QPen& pen)
{
    constexpr double halfStem = 5, halfCap = 3;
    painter->setPen(pen);
    painter->drawLine(QLineF(center.x(), center.y() - halfStem, center.x(), center.y() + halfStem));
    for (const double y : {center.y() - halfStem, center.y() + halfStem})
        painter->drawLine(QLineF(center.x() - halfCap, y, center.x() + halfCap, y));
}

static QRectF legendSwatchRect(const QLineF& line)
{
    constexpr double swatchHeight = 12; // ~60 % of a legend row at the default font
    return QRectF(line.x1(), line.y1() - swatchHeight / 2, line.length(), swatchHeight);
}

void QCPGraph::drawComponentLegendIcon(QCPPainter* painter, int component, const QLineF& line) const
{
    const auto fill = componentFill(component);
    drawLegendGlyph(painter, mComponents[component],
                    fill ? std::optional<QBrush>(effectiveFillBrush(*fill)) : std::nullopt, line);
    if (const auto bars = componentErrorBars(component))
        drawErrorBarGlyph(painter, line.center(), errorBarPen(*bars));
}

void QCPGraph::drawEmptyLegendIcon(QCPPainter* painter, const QLineF& line) const
{
    drawLegendGlyph(painter, firstComponentStyle(), emptyGraphFillBrush(), line);
}

void QCPGraph::drawLegendGlyph(QCPPainter* painter, const QCPLineComponent& comp,
                                    const std::optional<QBrush>& fill, const QLineF& line) const
{
    if (fill)
        painter->fillRect(legendSwatchRect(line), *fill);
    QPen pen = comp.pen;
    if (mColor.hasValues())
    {
        QLinearGradient gradient(line.p1(), line.p2());
        for (int s = 0; s <= 4; ++s)
            gradient.setColorAt(s / 4.0, qcp::runColor(mColor, s * 255 / 4));
        pen.setBrush(gradient);
    }
    painter->setPen(pen);
    if (comp.lineStyle != lsNone)
        painter->drawLine(line);
    if (!comp.scatterStyle.isNone())
    {
        QCPScatterStyle icon = comp.scatterStyle;
        icon.setSize(qMin(icon.size(), QCP::PixelLength { line.length() * 0.5 }));
        icon.applyTo(painter, pen);
        icon.drawShape(painter, line.center().x(), line.center().y());
    }
}

// --- Legend ---

void QCPGraph::doAddToLegend(QCPLegend* legend)
{
    QCP_CHECK_OR_RETURN(legendAllowed(), "the graph is grouped or does not want a legend row");
    QCP_CHECK_OR_RETURN(legend->parentPlot() == mParentPlot,
                        "the legend isn't in the same QCustomPlot as this graph");
    if (legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(this)))
        return;
    legend->addItem(std::make_unique<QCPGroupLegendItem>(legend, this));
}

void QCPGraph::doRemoveFromLegend(QCPLegend* legend) const
{
    if (!legend) {
        if (mParentPlot)
            legend = mParentPlot->legend;
        else
            return;
    }
    QCPPlottable::doRemoveFromLegend(legend);
}

