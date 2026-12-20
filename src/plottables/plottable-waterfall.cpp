#include "plottable-waterfall.h"
#include "datasource/algorithms.h"

// --- QCPWaterfallDataAdapter ---

QCPWaterfallDataAdapter::QCPWaterfallDataAdapter(
    std::shared_ptr<QCPMultiDataSource> source,
    QVector<double> offsets, QVector<double> normFactors, double gain)
    : mSource(std::move(source))
    , mOffsets(std::move(offsets))
    , mNormFactors(std::move(normFactors))
    , mGain(gain)
{
}

int QCPWaterfallDataAdapter::columnCount() const { return mSource ? mSource->columnCount() : 0; }
qsizetype QCPWaterfallDataAdapter::size() const { return mSource ? mSource->size() : 0; }
double QCPWaterfallDataAdapter::keyAt(qsizetype i) const { return mSource ? mSource->keyAt(i) : 0.0; }
QCPRange QCPWaterfallDataAdapter::keyRange(bool& found, QCP::SignDomain sd) const
{
    if (!mSource) { found = false; return QCPRange(); }
    return mSource->keyRange(found, sd);
}
qsizetype QCPWaterfallDataAdapter::findBegin(double sortKey, bool expandedRange) const { return mSource ? mSource->findBegin(sortKey, expandedRange) : 0; }
qsizetype QCPWaterfallDataAdapter::findEnd(double sortKey, bool expandedRange) const { return mSource ? mSource->findEnd(sortKey, expandedRange) : 0; }

double QCPWaterfallDataAdapter::transform(int column, double rawValue) const
{
    double offset = (column < mOffsets.size()) ? mOffsets[column] : 0.0;
    double norm = (column < mNormFactors.size()) ? mNormFactors[column] : 1.0;
    return offset + rawValue * norm * mGain;
}

double QCPWaterfallDataAdapter::valueAt(int column, qsizetype i) const
{
    if (!mSource) return 0.0;
    return transform(column, mSource->valueAt(column, i));
}

QCPRange QCPWaterfallDataAdapter::valueRange(int column, bool& found, QCP::SignDomain sd,
                                              const QCPRange& inKeyRange) const
{
    if (!mSource) { found = false; return QCPRange(); }
    QCPRange raw = mSource->valueRange(column, found, QCP::sdBoth, inKeyRange);
    if (!found) return QCPRange();
    double a = transform(column, raw.lower);
    double b = transform(column, raw.upper);
    QCPRange result(qMin(a, b), qMax(a, b));
    if (sd == QCP::sdPositive) result.lower = qMax(result.lower, 0.0);
    if (sd == QCP::sdNegative) result.upper = qMin(result.upper, 0.0);
    found = (result.lower < result.upper);
    return result;
}

QCPWaterfallDataAdapter::TransformedWindow
QCPWaterfallDataAdapter::transformedWindow(int column, qsizetype begin, qsizetype end) const
{
    TransformedWindow window;
    window.keys.resize(static_cast<std::size_t>(end - begin));
    window.values.resize(static_cast<std::size_t>(end - begin));
    for (qsizetype i = begin; i < end; ++i) {
        window.keys[static_cast<std::size_t>(i - begin)] = mSource->keyAt(i);
        window.values[static_cast<std::size_t>(i - begin)] = transform(column, mSource->valueAt(column, i));
    }
    return window;
}

std::vector<QPointF> QCPWaterfallDataAdapter::linesInData(int column, qsizetype begin, qsizetype end,
                                                           double pixelsPerKey,
                                                           std::vector<qsizetype>* sourceIndices,
                                                           const QCPScale& keyScale,
                                                           bool /*cacheGaps*/) const
{
    if (!mSource || begin >= end) {
        if (sourceIndices) sourceIndices->clear();
        return {};
    }
    const auto w = transformedWindow(column, begin, end);
    const auto gaps = qcp::algo::detectKeyGaps(w.keys, 0, end - begin, gapThreshold(), keyScale);
    auto pts = qcp::algo::linesInData(w.keys, w.values, 0, end - begin, pixelsPerKey,
                                      sourceIndices, gapThreshold(), &gaps, keyScale);
    if (sourceIndices)
        for (qsizetype& i : *sourceIndices)
            if (i >= 0) i += begin;
    return pts;
}

// --- QCPWaterfallGraph ---

/*! \fn void QCPWaterfallGraph::offsetModeChanged(QCPWaterfallGraph::OffsetMode offsetMode)

  This signal is emitted when \ref offsetMode changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPWaterfallGraph::uniformSpacingChanged(double uniformSpacing)

  This signal is emitted when \ref uniformSpacing changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPWaterfallGraph::offsetsChanged(const QVector<double>& offsets)

  This signal is emitted when \ref offsets changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPWaterfallGraph::normalizeChanged(bool normalize)

  This signal is emitted when \ref normalize changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPWaterfallGraph::gainChanged(double gain)

  This signal is emitted when \ref gain changes, after the plot delivers its deferred
  signals.
*/

QCPWaterfallGraph::QCPWaterfallGraph()
        : QCPGraph(QCP::capRectangular | QCP::capStraightKey)
{
}

void QCPWaterfallGraph::setDataSource(std::shared_ptr<QCPMultiDataSource> source)
{
    update();
    mOriginalSource = std::move(source);
    mNormDirty = true;
    rebuildAdapter();
}

void QCPWaterfallGraph::setOwnedSource(std::shared_ptr<QCPGrowableMultiDataSource> source)
{
    // setData() still builds the growable source, but the waterfall draws its adapter and owns
    // neither: take the data through the normal setter, without recording an owned source.
    setDataSource(std::shared_ptr<QCPMultiDataSource>(std::move(source)));
}

void QCPWaterfallGraph::setOffsetMode(OffsetMode mode)
{
    if (mode == mOffsetMode)
        return;
    // The new source restarts the pipeline, which may signal: a slot may delete this graph.
    const QCPEmissionScope scope;
    update();
    mOffsetMode = mode;
    rebuildAdapter();
    qcpEmit(this, mParentPlot, &QCPWaterfallGraph::offsetModeChanged, mOffsetMode);
}
void QCPWaterfallGraph::setUniformSpacing(double spacing)
{
    if (spacing == mUniformSpacing)
        return;
    // The new source restarts the pipeline, which may signal: a slot may delete this graph.
    const QCPEmissionScope scope;
    update();
    mUniformSpacing = spacing;
    rebuildAdapter();
    qcpEmit(this, mParentPlot, &QCPWaterfallGraph::uniformSpacingChanged, mUniformSpacing);
}
void QCPWaterfallGraph::setOffsets(const QVector<double>& offsets)
{
    if (offsets == mUserOffsets)
        return;
    // The new source restarts the pipeline, which may signal: a slot may delete this graph.
    const QCPEmissionScope scope;
    update();
    mUserOffsets = offsets;
    rebuildAdapter();
    qcpEmit(this, mParentPlot, &QCPWaterfallGraph::offsetsChanged, mUserOffsets);
}
void QCPWaterfallGraph::setNormalize(bool enabled)
{
    if (enabled == mNormalize)
        return;
    // The new source restarts the pipeline, which may signal: a slot may delete this graph.
    const QCPEmissionScope scope;
    update();
    mNormalize = enabled;
    mNormDirty = true;
    rebuildAdapter();
    qcpEmit(this, mParentPlot, &QCPWaterfallGraph::normalizeChanged, mNormalize);
}
void QCPWaterfallGraph::setGain(double gain)
{
    if (gain == mGain)
        return;
    // The new source restarts the pipeline, which may signal: a slot may delete this graph.
    const QCPEmissionScope scope;
    update();
    mGain = gain;
    rebuildAdapter();
    qcpEmit(this, mParentPlot, &QCPWaterfallGraph::gainChanged, mGain);
}
void QCPWaterfallGraph::invalidateNormalization() { mNormDirty = true; rebuildAdapter(); }

double QCPWaterfallGraph::effectiveOffset(int component) const
{
    if (mOffsetMode == omCustom && component < mUserOffsets.size())
        return mUserOffsets[component];
    return component * mUniformSpacing;
}

void QCPWaterfallGraph::recomputeNormFactors()
{
    if (!mOriginalSource) {
        mCachedNormFactors.clear();
        return;
    }
    int cols = mOriginalSource->columnCount();
    qsizetype n = mOriginalSource->size();
    mCachedNormFactors.resize(cols);
    for (int c = 0; c < cols; ++c) {
        if (!mNormalize) {
            mCachedNormFactors[c] = 1.0;
            continue;
        }
        double maxAbs = 0.0;
        for (qsizetype i = 0; i < n; ++i)
            maxAbs = qMax(maxAbs, qAbs(mOriginalSource->valueAt(c, i)));
        mCachedNormFactors[c] = (maxAbs > 0.0) ? (1.0 / maxAbs) : 1.0;
    }
    mNormDirty = false;
}

void QCPWaterfallGraph::rebuildAdapter()
{
    if (!mOriginalSource)
    {
        // Clearing the source must uninstall the previous adapter too, or the
        // graph keeps rendering the old data (base caches stay populated).
        mAdapter.reset();
        QCPGraph::setDataSource(std::shared_ptr<QCPMultiDataSource>{});
        return;
    }
    if (mNormDirty)
        recomputeNormFactors();

    int cols = mOriginalSource->columnCount();
    QVector<double> offsets(cols);
    for (int c = 0; c < cols; ++c)
        offsets[c] = effectiveOffset(c);

    mAdapter = std::make_shared<QCPWaterfallDataAdapter>(
        mOriginalSource, std::move(offsets), mCachedNormFactors, mGain);
    QCPGraph::setDataSource(mAdapter);
}

void QCPWaterfallGraph::dataChanged()
{
    // In-place mutation of the inner source: norm factors are stale, snapshot
    // a fresh adapter (which also invalidates line/L1/L2 caches). rebuildAdapter()
    // already routes through QCPGraph::setDataSource(), which replaces the
    // displayed data at once (the default) or, with the deferred swap on, stages
    // the adapter. Do NOT also call QCPGraph::dataChanged() here: with the
    // deferred swap on, that sees the fresh adapter we just staged in
    // mPendingSource and — treating it as "a mutation superseded the pending
    // replacement" — re-stages the OLD displayed adapter over it, discarding the
    // rebuild (stale normalization on the eventual commit).
    mNormDirty = true;
    rebuildAdapter();
}

QCPRange QCPWaterfallGraph::getValueRange(bool& foundRange,
                                           QCP::SignDomain inSignDomain,
                                           const QCPRange& inKeyRange) const
{
    foundRange = false;
    if (!mOriginalSource || mOriginalSource->columnCount() == 0)
        return QCPRange();

    if (inKeyRange != QCPRange()) {
        QCPRange merged;
        bool first = true;
        for (int c = 0; c < mOriginalSource->columnCount(); ++c) {
            bool f = false;
            QCPRange r = mAdapter->valueRange(c, f, inSignDomain, inKeyRange);
            if (f) {
                if (first) { merged = r; first = false; }
                else merged.expand(r);
            }
        }
        foundRange = !first;
        return merged;
    }

    int cols = mOriginalSource->columnCount();
    double lo = effectiveOffset(0), hi = lo;
    for (int c = 1; c < cols; ++c) {
        double o = effectiveOffset(c);
        lo = qMin(lo, o);
        hi = qMax(hi, o);
    }

    double margin;
    if (mNormalize) {
        margin = mGain;
    } else {
        double maxAmp = 0.0;
        for (int c = 0; c < cols; ++c) {
            bool f = false;
            QCPRange r = mOriginalSource->valueRange(c, f, QCP::sdBoth);
            if (f) maxAmp = qMax(maxAmp, qMax(qAbs(r.lower), qAbs(r.upper)));
        }
        margin = maxAmp * mGain;
    }

    lo -= margin;
    hi += margin;

    if (inSignDomain == QCP::sdPositive) lo = qMax(lo, 0.0);
    if (inSignDomain == QCP::sdNegative) hi = qMin(hi, 0.0);
    // The domain asked for may hold nothing, as the adapter's own valueRange says: an empty range,
    // not a reversed pair QCPRange would silently normalize into a real one.
    if (!(lo < hi))
        return QCPRange();
    foundRange = true;
    return QCPRange(lo, hi);
}
