#include "plottable-histogram.h"
#include <QPointer>
#include "plottable-draw-utils.h"
#include <axis/axis.h>
#include <core.h>
#include <layer.h>
#include <layoutelements/layoutelement-axisrect.h>
#include <misuse.h>
#include <painting/draw-context.h>
#include <Profiling.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using namespace qcp::algo;

namespace {

// Log bins need a positive range; BinAxis::make asserts it.
std::optional<QCPRange> usableRange(std::optional<QCPRange> range, const QCPScale& scale)
{
    if (range && scale.isLog() && range->lower <= 0)
        return std::nullopt;
    return range;
}

std::optional<QCPRange> binningRange(const QCPDataSource& src,
                                     std::optional<QCPRange> fixed,
                                     std::optional<QCPRange> autoRange,
                                     const QCPScale& scale)
{
    std::optional<QCPRange> range = usableRange(fixed, scale);
    if (!range)
    {
        const auto bounds = finiteValueBounds(src, scale.isLog());
        if (!bounds)
            return std::nullopt;
        range = widenedRange(usableRange(autoRange, scale), *bounds);
    }
    expandIfFlat(*range, scale);
    return range;
}

bool validBinned(const std::vector<double>& edges, const std::vector<std::vector<double>>& heights)
{
    return edges.size() >= 2 && !heights.empty()
        && std::all_of(heights.begin(), heights.end(),
                       [&](const auto& column) { return column.size() + 1 == edges.size(); });
}

std::optional<double> smallestPositive(const std::vector<std::vector<double>>& heights)
{
    std::optional<double> lowest;
    for (const auto& column : heights)
        for (double v : column)
            if (v > 0 && (!lowest || v < *lowest))
                lowest = v;
    return lowest;
}

double largest(const std::vector<std::vector<double>>& heights)
{
    double highest = 0;
    for (const auto& column : heights)
        for (double v : column)
            highest = std::max(highest, v);
    return highest;
}

} // namespace

/*! \fn void QCPHistogram::binsChanged(int bins)

  This signal is emitted when \ref bins changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPHistogram::normalizationChanged(QCP::HistogramNormalization normalization)

  This signal is emitted when \ref normalization changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPHistogram::styleChanged(QCPHistogram::Style style)

  This signal is emitted when \ref style changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPHistogram::columnColorsChanged(const QList<QColor>& columnColors)

  This signal is emitted when \ref columnColors changes, after the plot delivers its deferred
  signals.
*/

QCPHistogram::QCPHistogram() : QCPPlottable(), mPipeline(nullptr, this)
{
    installTransform();
    connect(&mPipeline, &QCPHistogram1DPipeline::finished, this, &QCPHistogram::onPipelineFinished);
    connect(&mPipeline, &QCPHistogram1DPipeline::busyChanged,
            this, [this](bool) { updateEffectiveBusy(); });
}

void QCPHistogram::retireParts()
{
    mPipeline.retire();
    QCPPlottable::retireParts();
}

// Edges in one scale mean nothing in the other: re-fit them when the key axis toggles.
void QCPHistogram::followKeyAxis()
{
    disconnect(mKeyScaleLink);
    if (keyAxisRaw())
        mKeyScaleLink = connect(keyAxisRaw(), &QCPAxis::scaleChanged, this, &QCPHistogram::resetEdges);
}

QCPHistogram::~QCPHistogram()
{
    beginTeardown(this);
    closeFeed();
    // The bins and the data source are the parts this level hands out, freed inside this body -
    // before its own members (the pipeline and the renderer) and before the base class's report:
    // declare them gone first.
    beginPartsFreed<QCPHistogram>();
    mResult.reset();
    mDataSource.reset();
}

QCPHistogramFeed QCPHistogram::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, {});
    return { feedChannel(), this };
}

QCPScale QCPHistogram::keyScale() const
{
    return keyAxisRaw() ? keyAxisRaw()->scale() : QCPScale();
}

// The transform's scale alone is not enough: rememberEdges() reinstalls it for the current axis
// when an older job's result lands, and that result keeps its own scale.
bool QCPHistogram::scaleIsStale() const
{
    const bool shownStale = mDataSource && mResult && mResult->scale != keyScale();
    return keyScale() != mBinnedKeyScale || shownStale;
}

bool QCPHistogram::autoEdges() const
{
    return !usableRange(mFixedRange, keyScale());
}

void QCPHistogram::installTransform()
{
    const int bins = mBins;
    const QCPScale scale = keyScale();
    mBinnedKeyScale = scale;
    const auto normalization = mNormalization;
    const auto fixed = mFixedRange;
    const auto autoRange = mAutoRange;
    mPipeline.setTransform(TransformKind::ViewportIndependent,
        [bins, scale, normalization, fixed, autoRange](const QCPDataSource& src,
                                                     const ViewportParams&,
                                                     std::any&) -> std::shared_ptr<Histogram1D> {
            const auto range = binningRange(src, fixed, autoRange, scale);
            // An empty histogram, not nullptr: to runSynchronously() that is a run without a
            // result, and an export would go on with the bars of the old settings.
            if (!range)
                return std::make_shared<Histogram1D>();
            auto h = std::make_shared<Histogram1D>(bin1d(src, *range, bins, scale));
            normalize(*h, normalization);
            return h;
        });
}

void QCPHistogram::refreshBinning()
{
    installTransform();
    // Its busyChanged slot may delete this histogram.
    const QPointer<QCPHistogram> alive(this);
    mPipeline.onDataChanged();
    if (alive)
        mAcceptedGeneration = mPipeline.currentGeneration();
}

// A job queued behind a running one captured the edges from before that job's result,
// so its result can be narrower than the edges now shown: bin it again, never shrink.
bool QCPHistogram::coversAutoEdges(const Histogram1D& h) const
{
    const auto known = autoEdges() ? usableRange(mAutoRange, keyScale()) : std::nullopt;
    return !known || (h.edges.front() <= known->lower && h.edges.back() >= known->upper);
}

void QCPHistogram::onPipelineFinished(uint64_t generation)
{
    if (generation < mAcceptedGeneration)
        return;
    const QCPEmissionScope scope; // a slot may delete this histogram: it runs once we are done
    mResetForScale.reset();
    auto result = pipelineResult();
    // A job started before the key scale changed: its bins mean nothing in the new scale.
    if (result && result->scale != keyScale())
    {
        resetEdges();
        return;
    }
    if (result && !coversAutoEdges(*result))
    {
        refreshBinning();
        return;
    }
    takeResult(std::move(result));
    if (generation >= mDataGeneration && !mDataAnnounced)
        announceData();
}

void QCPHistogram::announceData()
{
    mDataAnnounced = true;
    emitDataCommitted();
}

std::shared_ptr<Histogram1D> QCPHistogram::pipelineResult() const
{
    const auto* result = mPipeline.result();
    if (!result || result->edges.empty())
        return nullptr;
    return std::make_shared<Histogram1D>(*result);
}

QCPHistogram1DOps QCPHistogram::histogram() const
{
    return QCPHistogram1DOps(const_cast<QCPHistogram*>(this),
                             [](const QCPHistogram& histogram) -> const qcp::algo::Histogram1D* {
                                 return histogram.mResult.get();
                             });
}

void QCPHistogram::setData(std::vector<std::vector<double>> columns)
{
    if (mRows.setColumns(std::move(columns)))
        countRows();
}

void QCPHistogram::setData(std::vector<double> values)
{
    setData(qcp::detail::listOf(std::move(values)));
}

void QCPHistogram::addData(double value)
{
    if (mRows.addRow(std::span(&value, 1)))
        countRows();
}

void QCPHistogram::addData(std::vector<double> values)
{
    addData(qcp::detail::listOf(std::move(values)));
}

void QCPHistogram::addData(std::vector<std::vector<double>> columns)
{
    if (mRows.addColumns(columns))
        countRows();
}

void QCPHistogram::removeFirst(qsizetype count)
{
    if (mRows.removeFirst(count))
        countRows();
}

void QCPHistogram::setDataSource(std::shared_ptr<QCPDataSource> source)
{
    const bool none = !source;
    mRows.show(std::move(source));
    if (!none)
        return countRows();
    update();
    mDataSource.reset();
    mDataAnnounced = true; // there is nothing to announce
    const QPointer<QCPHistogram> alive(this);
    mPipeline.setSource(nullptr);
    if (alive)
        clearResult();
}

// A worker reads the rows while more may be added here, hence the lasting ones.
void QCPHistogram::countRows()
{
    update();
    mDataSource = mRows.lasting();
    mDataAnnounced = false;
    reserveCycleSlots(cycleSlots()); // a column draws its own colour: take them before a neighbour joins
    const QCPEmissionScope scope;
    const QPointer<QCPHistogram> alive(this);
    mPipeline.setSource(mDataSource);
    if (alive)
        mDataGeneration = mPipeline.currentGeneration();
}

// No job runs for a null source, so nothing would replace the old bars; one still running for
// the old source must not land either.
void QCPHistogram::clearResult()
{
    mAcceptedGeneration = mPipeline.currentGeneration();
    takeResult(nullptr);
}

void QCPHistogram::setBinned(std::vector<double> edges, std::vector<std::vector<double>> heights)
{
    if (!validBinned(edges, heights))
    {
        qWarning() << "QCPHistogram::setBinned: every column needs edges.size() - 1 heights, ignored";
        return;
    }
    mRows.show(nullptr);
    mDataSource.reset();
    mAutoRange.reset();
    installTransform();
    const QCPEmissionScope scope;
    update(); // before the pipeline signals below: a slot may delete this histogram
    const QPointer<QCPHistogram> alive(this);
    mPipeline.setSource(nullptr);
    if (!alive)
        return;
    mAcceptedGeneration = mPipeline.currentGeneration();
    const std::size_t columns = heights.size();
    takeResult(std::make_shared<Histogram1D>(
        Histogram1D { std::move(edges), std::move(heights), std::vector<int>(columns, 0), keyScale() }));
    announceData();
}

void QCPHistogram::setBins(int bins)
{
    QCP_CHECK_OR_RETURN(bins > 0, "a histogram needs at least one bin", );
    if (bins == mBins)
        return;
    // The rebinning may signal busyChanged: a slot may delete this histogram.
    const QCPEmissionScope scope;
    update();
    mBins = bins;
    refreshBinning();
    qcpEmit(this, mParentPlot, &QCPHistogram::binsChanged, mBins);
}

void QCPHistogram::setFixedRange(std::optional<QCPRange> range)
{
    if (range && keyScale().isLog() && range->lower <= 0)
    {
        qWarning() << "QCPHistogram::setFixedRange: log bins need a positive range, ignored";
        return;
    }
    update();
    mFixedRange = range;
    refreshBinning();
}

void QCPHistogram::setNormalization(QCP::HistogramNormalization norm)
{
    if (norm == mNormalization)
        return;
    // The rebinning may signal busyChanged: a slot may delete this histogram.
    const QCPEmissionScope scope;
    update();
    mNormalization = norm;
    refreshBinning();
    qcpEmit(this, mParentPlot, &QCPHistogram::normalizationChanged, mNormalization);
}

void QCPHistogram::setStyle(Style style)
{
    const QCPEmissionScope scope;
    if (style == mStyle)
        return;
    mStyle = style;
    requestReplot();
    qcpEmit(this, mParentPlot, &QCPHistogram::styleChanged, mStyle);
}

void QCPHistogram::setColumnColors(const QList<QColor>& colors)
{
    const QCPEmissionScope scope;
    if (colors == mColors)
        return;
    mColors = colors;
    requestReplot();
    qcpEmit(this, mParentPlot, &QCPHistogram::columnColorsChanged, mColors);
}

void QCPHistogram::resetEdges()
{
    mAutoRange.reset();
    refreshBinning();
}

void QCPHistogram::storeResult(std::shared_ptr<Histogram1D> result)
{
    const bool edgesMoved = result && (!mResult || mResult->edges != result->edges);
    mResult = std::move(result);
    if (edgesMoved)
        rememberEdges();
    reserveCycleSlots(cycleSlots()); // each column draws a colour of the cycle
}

int QCPHistogram::cycleSlots() const
{
    // The source knows its columns before the first result lands, so a line added in between keeps
    // its own colour instead of colliding with column 1.
    if (mDataSource)
        return qMax(1, mDataSource->columnCount());
    return mResult ? qMax(1, int(mResult->heights.size())) : 1;
}

// Repaints before it signals: a slot may delete this histogram.
void QCPHistogram::takeResult(std::shared_ptr<Histogram1D> result)
{
    storeResult(std::move(result));
    requestReplot();
    // A slot may delete this histogram: deliver at the outermost call.
    const QCPEmissionScope scope;
    qcpEmit(this, mParentPlot, &QCPHistogram::histogramReady);
}

// setTransform does not restart the pipeline, so reinstalling here cannot loop.
void QCPHistogram::rememberEdges()
{
    if (!mDataSource || !autoEdges())
        return;
    mAutoRange = widenedRange(usableRange(mAutoRange, keyScale()),
                              QCPRange(mResult->edges.front(), mResult->edges.back()));
    installTransform();
}

void QCPHistogram::requestReplot()
{
    update(); // marking schedules the repaint
}

bool QCPHistogram::binForExport()
{
    if (!mDataSource || !keyAxisRaw() || !valueAxisRaw())
        return true;
    if (scaleIsStale())
    {
        mAutoRange.reset();
        installTransform();
    }
    // No signals: their receivers (auto-scale) must not run in the middle of a paint.
    if (mPipeline.runSynchronously(ViewportParams::fromAxes(keyAxisRaw(), valueAxisRaw())))
        storeResult(pipelineResult());
    return !mPipeline.resultIsOfOlderData();
}

// resetEdges() emits busyChanged at once, and nothing may emit during a paint. The scale may be
// fresh again when this runs (set back, or re-binned by an export): a reset would then only drop
// auto edges that are still right.
void QCPHistogram::queueResetEdges()
{
    if (mResetQueued)
        return;
    mResetQueued = true;
    QMetaObject::invokeMethod(this, [this] {
        mResetQueued = false;
        resetForTheStaleScale();
    }, Qt::QueuedConnection);
}

// One reset per scale until its job delivers: every frame showing stale bars asks again, and
// each new reset would supersede the job before it, so a steady replot stream would keep the
// stale bars up.
void QCPHistogram::resetForTheStaleScale()
{
    if (!scaleIsStale() || mResetForScale == keyScale())
        return;
    mResetForScale = keyScale();
    resetEdges();
}

bool QCPHistogram::canProduceContent() const
{
    return keyAxisRaw() && valueAxisRaw() && (mResult || mPipeline.isBusy());
}

void QCPHistogram::draw(QCPDrawContext& context) const
{
    PROFILE_HERE_N("QCPHistogram::draw");
    auto* self = const_cast<QCPHistogram*>(this);
    const bool staleScale = scaleIsStale();
    if (staleScale)
        self->queueResetEdges();
    // Export does not pump the event loop, so a background result would never arrive.
    if (context.exporting() && (staleScale || !mResult || mPipeline.isBusy()) && !self->binForExport())
        return;
    if (!mResult || !keyAxisRaw() || !valueAxisRaw())
        return;
    for (int c = 0; c < int(mResult->heights.size()); ++c)
    {
        const ColumnLook look = columnLook(c);
        if (mStyle == Style::Bars)
            recordBars(context, c, look);
        else
            recordStep(context, c, look);
    }
}

// One rect per drawable bin. The same pen and brush join the whole column into one batch, so a
// pan only moves it.
void QCPHistogram::recordRects(QCPDrawContext& context, int column, const QPen& pen,
                               const QBrush& brush) const
{
    const auto& heights = mResult->heights[std::size_t(column)];
    const bool log = valueAxisRaw()->scale().isLog();
    const double base = baseValue(context);
    for (std::size_t b = 0; b < heights.size(); ++b)
    {
        if (!drawableHeight(heights[b], log))
            continue;
        context.rect(QCP::Data{ mResult->edges[b], base },
                     QCP::Data{ mResult->edges[b + 1], heights[b] }, pen, brush);
    }
}

void QCPHistogram::recordBars(QCPDrawContext& context, int column, const ColumnLook& look) const
{
    recordRects(context, column, look.outline, look.fill);
}

// The top profile in data space: up from the base where a run starts, across each bin's top, down
// to the base where the run ends, one NaN break per gap. Inner edges only step between heights,
// or the outline would close a box around every bin.
void QCPHistogram::recordStep(QCPDrawContext& context, int column, const ColumnLook& look) const
{
    // The fill has no edge of its own: the polyline below is the only outline of a step.
    if (look.fill.alpha() > 0)
        recordRects(context, column, QPen(Qt::NoPen), look.fill);
    const auto& heights = mResult->heights[std::size_t(column)];
    const bool log = valueAxisRaw()->scale().isLog();
    const double base = baseValue(context);
    const QPointF breakPoint(qQNaN(), qQNaN());
    std::vector<QPointF> points;
    points.reserve(4 * heights.size() + 2);
    bool inRun = false;
    for (std::size_t b = 0; b < heights.size(); ++b)
    {
        if (absentHeight(heights[b], log))
        {
            inRun = false;
            continue;
        }
        const double left = mResult->edges[b];
        if (!inRun)
        {
            if (!points.empty())
            {
                points.emplace_back(points.back().x(), base);
                points.push_back(breakPoint);
            }
            points.emplace_back(left, base);
        }
        inRun = true;
        points.emplace_back(left, heights[b]);
        points.emplace_back(mResult->edges[b + 1], heights[b]);
    }
    if (points.empty())
        return;
    points.emplace_back(points.back().x(), base);
    context.polyline(std::make_shared<const std::vector<QPointF>>(std::move(points)),
                     look.outline);
}

// A log axis has no zero: the bars start at its lower bound, so the recording follows that bound.
double QCPHistogram::baseValue(QCPDrawContext& context) const
{
    if (valueAxisRaw()->scale().isLinear())
        return 0.0;
    context.noteTransformDependency();
    return valueAxisRaw()->range().lower;
}

// A zero height covers no pixels, and a log axis can only place positive ones.
bool QCPHistogram::drawableHeight(double height, bool log)
{
    return std::isfinite(height) && (log ? height > 0 : height != 0);
}

// A step run still visits an empty bin on a linear axis, at the base: only a bar the axis cannot
// place is a gap.
bool QCPHistogram::absentHeight(double height, bool log)
{
    return !std::isfinite(height) || (log && height <= 0);
}

QCPHistogram::ColumnLook QCPHistogram::columnLook(int column) const
{
    const QColor color = column < mColors.size() && mColors[column].isValid()
        ? mColors[column] : cycleColor(column);
    if (mStyle == Style::Bars)
        return {color, QPen(color.darker(125), 1)};
    // One step outline reads alone; several overlap, and a light fill tells them apart.
    QColor fill = color;
    fill.setAlpha(mResult && mResult->heights.size() > 1 ? 64 : 0);
    return {fill, QPen(color, 1)};
}

// The icon is the unit square in data space; one slot per column, full height.
void QCPHistogram::drawLegendIcon(QCPDrawContext& icon) const
{
    // The icon names positions in the icon rect, so it needs no data of its own.
    const int columns = mResult ? std::max(1, int(mResult->heights.size())) : 1;
    for (int c = 0; c < columns; ++c)
    {
        const ColumnLook look = columnLook(c);
        const double left = double(c) / columns;
        const double right = double(c + 1) / columns;
        if (mStyle == Style::Bars)
        {
            icon.rect(QCP::AxisRatio { left, 0.0 }, QCP::AxisRatio { right, 1.0 }, look.outline,
                      look.fill);
            continue;
        }
        const double middle = (left + right) / 2.0;
        const std::vector<QCP::Position> steps { QCP::AxisRatio { left, 1.0 },
                                                 QCP::AxisRatio { left, 0.55 },
                                                 QCP::AxisRatio { middle, 0.55 },
                                                 QCP::AxisRatio { middle, 0.3 },
                                                 QCP::AxisRatio { right, 0.3 },
                                                 QCP::AxisRatio { right, 1.0 } };
        if (look.fill.alpha() > 0)
            icon.polygon(steps, QPen(Qt::NoPen), look.fill);
        icon.polyline(steps, look.outline);
    }
}

QCPRange QCPHistogram::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    foundRange = false;
    if (!mResult)
        return {};
    const auto& edges = mResult->edges;
    auto lower = edges.begin();
    if (inSignDomain == QCP::sdPositive)
        lower = std::find_if(edges.begin(), edges.end(), [](double e) { return e > 0; });
    if (lower == edges.end())
        return {};
    foundRange = true;
    return QCPRange(*lower, edges.back());
}

QCPRange QCPHistogram::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                     const QCPRange&) const
{
    foundRange = false;
    if (!mResult)
        return {};
    const double upper = largest(mResult->heights);
    if (!(upper > 0))
        return {};
    if (inSignDomain != QCP::sdPositive)
    {
        foundRange = true;
        return QCPRange(0, upper);
    }
    const auto lower = smallestPositive(mResult->heights);
    if (!lower)
        return {};
    foundRange = true;
    return QCPRange(*lower, upper);
}

// simplify: not selectable in v1, draw() has no selected look. Hit-test the recorded bar rects
// when a selected look is added.
double QCPHistogram::selectTest(const QPointF&, bool, QVariant*) const
{
    return -1;
}
