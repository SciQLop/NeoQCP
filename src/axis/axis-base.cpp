#include "axis-base.h"
#include "axistickerlog.h"
#include "axistickersymlog.h"

#include <QHashFunctions>

#include <optional>
#include "../coordinate-system.h"
#include "../core.h"
#include "../drawable.h"
#include "../layoutelements/area.h"
#include "../plottables/plottable.h"
#include "../Profiling.hpp"
#include "../misuse.h"
#include "../signal-delivery.h"
#include <QMouseEvent>
#include <algorithm>
#include <cmath>
#include <utility>

/*! \fn void QCPAxisBase::rangeReversedChanged(bool rangeReversed)

  This signal is emitted when \ref rangeReversed changes, by \ref setRangeReversed or by the
  source of a link, after the plot delivers its deferred signals.
*/

/*! \fn void QCPAxisBase::tickerChanged(const QSharedPointer<QCPAxisTicker>& ticker)

  This signal is emitted when \ref setTicker installs another ticker, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCPAxisBase::rangeDraggableChanged(bool rangeDraggable)

  This signal is emitted when \ref rangeDraggable changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxisBase::rangeZoomableChanged(bool rangeZoomable)

  This signal is emitted when \ref rangeZoomable changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPAxisBase::autoscaleChanged(bool autoscale)

  This signal is emitted when \ref autoscale changes, by \ref setAutoscale, by the source of a link,
  or by the first range set on an axis that still followed its data, after the plot delivers its
  deferred signals.
*/

namespace
{
// The range scaled by \a factor around \a center, in \a scale's own space. A log scale needs the
// center to lie in the range's sign domain, and reports it back with false.
bool scaledRange(const QCPScale& scale, const QCPRange& range, double factor, double center,
                 QCPRange& scaled)
{
    if (scale.isLinear())
    {
        scaled.lower = (range.lower - center) * factor + center;
        scaled.upper = (range.upper - center) * factor + center;
    }
    else if (scale.isLog())
    {
        if (!((range.upper < 0 && center < 0) || (range.upper > 0 && center > 0)))
            return false;
        scaled.lower = qPow(range.lower / center, factor) * center;
        scaled.upper = qPow(range.upper / center, factor) * center;
    }
    else // symlog: a scale-space scaling about the center, on either side of the band
        scaled = scale.scaled(range, factor, center);
    return true;
}
}

QCPAxisBase::QCPAxisBase(QCPArea* area, Qt::Orientation orientation)
        : QCPLayerable(area ? area->parentPlot() : nullptr, QString(), area)
        , mArea(area)
        , mRange(0, 0)
        , mRangeReversed(false)
        , mOrientation(orientation)
        , mSelectableParts(spAxis | spTickLabels | spAxisLabel)
        , mSelectedParts(spNone)
        , mTicker(new QCPAxisTicker)
{
}

QCPAxisBase::~QCPAxisBase()
{
    beginTeardown(this);
    // The followers' systems report the lost link from inside detachLinks, while this axis is still
    // a QObject a slot can name: asking for its removal there is not a mistake.
    detachLinks();
}

/*! \internal
  Drops every link, this axis's own and the ones following it, so neither end outlives the other.
  A subclass calls it while its own parts still exist; the destructor's call then finds nothing.
*/
void QCPAxisBase::detachLinks()
{
    // A linked axis leaves its source's list: a dead link must not keep the source busy.
    if (mLink)
    {
        if (QCPAxisBase* source = mLink->source)
            source->mLinkedAxes.removeAll(this);
        mLink.reset();
    }
    // A link cannot outlive its source: its axes keep their range and become plain.
    if (!mLinkedAxes.isEmpty())
    {
        const QList<QPointer<QCPAxisBase>> users = mLinkedAxes;
        mLinkedAxes.clear();
        // Their systems' changed() is deferred past the loop: a slot may delete one of them.
        std::optional<QCPEmissionScope> scope;
        if (defersEmissions())
            scope.emplace();
        for (const QPointer<QCPAxisBase>& user : users)
            if (user)
            {
                user->mLink.reset();
                user->mLinked = false;
                user->notifyMappingChanged(); // what it maps through changed
                user->markAppearanceDirty(); // its pixels come from the axis no more
            }
    }
}

/*!
  Sets the scale this axis shows its range with to \a scale. A logarithmic scale has no pixel for a
  non-positive coordinate, so the range is sanitized: only the part on one side of zero survives.

  The scale also installs the ticker that suits it (\ref QCPAxisTicker, QCPAxisTickerLog,
  QCPAxisTickerSymlog), on every call, so a ticker set before the scale is replaced. A ticker set
  after it stays. A scale equal to the current one leaves the range alone and emits no
  \ref scaleChanged, but still installs its ticker. A scale the axis refuses changes nothing, its
  ticker included: see \ref scaleWillChange.

  An axis linked with no functions shows its source's values, so it shares the source's scale: a
  different \a scale set on it goes to the source, which hands it back to every such follower. An
  axis linked through functions keeps its own scale: it takes its range from its source, so a scale
  change only picks its ticks and never writes a sanitized range back into the source.

  \see QCPScale, setRange, setTicker
*/
void QCPAxisBase::setScale(const QCPScale& scale)
{
    // An identity follower shows its source's values: the scale belongs to the source, which
    // hands it back to every identity follower.
    if (isIdentityFollower() && scale != mScale)
    {
        mLink->source->setScale(scale);
        return;
    }
    applyScale(scale);
}

/*! \internal

  setScale without the identity-link redirection: the source hands its new scale to its identity
  followers through it.
*/
void QCPAxisBase::applyScale(const QCPScale& scale)
{
    std::optional<QCPEmissionScope> scope;
    if (defersEmissions())
        scope.emplace();
    const bool changes = mScale != scale;
    if (changes && !scaleWillChange(scale))
        return;
    setTicker(defaultTicker(scale));
    if (!changes)
        return;
    mScale = scale;
    mScaleKind = scale.kind();
    // Both steps run link functions (this axis' own, or its followers'), which may delete it.
    const QPointer<QCPAxisBase> alive(this);
    if (scale.isLog())
    {
        if (mLink)
            refreshFromLink();
        else
            applyRange(mRange.sanitizedForLogScale()); // a scale change is not a range answer
    }
    if (!alive)
        return;
    scaleDidChange();
    if (!alive)
        return;
    // Taken before the signal: with no scope open a slot runs now and may delete this axis, so
    // nothing of it is read after the emit. (A source with followers always defers: they count in
    // defersEmissions, so its followers get the scale before any slot runs.)
    const QList<QPointer<QCPAxisBase>> users = mLinkedAxes;
    qcpEmitCurrent(this, mParentPlot, &QCPAxisBase::scaleChanged, [this] { return mScale; });
    for (const QPointer<QCPAxisBase>& user : users)
        if (user && user->isIdentityFollower() && user->mScale != scale)
            user->applyScale(scale);
}

/*! \internal

  Returns the ticker \a scale brings: the plain one for a linear scale, QCPAxisTickerLog with the
  scale's base, QCPAxisTickerSymlog for a symlog scale. A subclass whose geometry only knows one
  scale overrides it, so that setScale never puts a ticker the geometry cannot show.
*/
QSharedPointer<QCPAxisTicker> QCPAxisBase::defaultTicker(const QCPScale& scale)
{
    if (scale.isSymlog())
        return QSharedPointer<QCPAxisTickerSymlog>::create(scale);
    if (scale.isLog())
    {
        const auto ticker = QSharedPointer<QCPAxisTickerLog>::create();
        ticker->setLogBase(scale.base());
        return ticker;
    }
    return QSharedPointer<QCPAxisTicker>::create();
}

/*! \internal

  A scale change moves what the subclass draws and what it caches: the cartesian axis drops its
  margin and its item trees. The base only knows the axis itself.
*/
void QCPAxisBase::scaleDidChange()
{
    notifyMappingChanged();
    markAppearanceDirty();
    // The axes following this one map through it, so their pixels moved even where their range did
    // not.
    const QList<QPointer<QCPAxisBase>> users = mLinkedAxes; // a slot may drop one
    for (const QPointer<QCPAxisBase>& user : users)
        if (user)
        {
            user->markAppearanceDirty();
            user->refreshFromLink(); // last: its link function may delete the follower
        }
}

/*! \internal

  Dirties what a look change moves: the axis alone by default, whatever else the subclass draws
  with it needs the subclass' own override.
*/
void QCPAxisBase::markAppearanceDirty()
{
    update();
}

/*! \internal

  The checks a subclass adds before it takes a link. The base accepts every source it is handed.
*/
/*! \internal

  Whether anything listens to what a mapping change tells: a rangeChanged slot, a linked axis, or a
  system of the area. With none of them, deferring only costs a queue entry per range set.
*/
bool QCPAxisBase::defersEmissions() const
{
    return mRangeListeners > 0 || !mLinkedAxes.isEmpty() || (mArea && mArea->systemsListen());
}

void QCPAxisBase::connectNotify(const QMetaMethod& signal)
{
    if (signal == QMetaMethod::fromSignal(&QCPAxisBase::rangeChanged))
        ++mRangeListeners;
    QCPLayerable::connectNotify(signal);
}

void QCPAxisBase::disconnectNotify(const QMetaMethod& signal)
{
    if (signal == QMetaMethod::fromSignal(&QCPAxisBase::rangeChanged))
        --mRangeListeners;
    QCPLayerable::disconnectNotify(signal);
}

bool QCPAxisBase::checkLinkSource([[maybe_unused]] const QCPAxisBase* source) const
{
    return true;
}

/*!
  Sets the range of this axis to \a range. Every range setter ends in \ref commitRange: on a linked
  axis the range is written back to the source through the link's inverse function instead.
*/
void QCPAxisBase::setRange(const QCPRange& range)
{
    commitRange(range, RangeOrigin::Asked);
}

/*!
  \overload

  Sets the lower and upper bound of the axis range. Swapped bounds are put in order, with a warning:
  the direction of an axis is \ref setRangeReversed. The range is sanitized to what the scale type
  can show.
*/
void QCPAxisBase::setRange(double lower, double upper)
{
    if (lower > upper)
        qWarning("setRange(%g, %g): the bounds are swapped. For a reversed axis, call setRangeReversed(true)",
                 lower, upper);
    commitRange(QCPRange(lower, upper), RangeOrigin::Asked);
}

/*!
  \overload

  Sets the range of this axis such that its size is \a size and its lower or upper bound (depending
  on \a alignment) or its center (for Qt::AlignCenter) is at \a position.
*/
void QCPAxisBase::setRange(double position, double size, Qt::AlignmentFlag alignment)
{
    if (alignment == Qt::AlignLeft)
        setRange(position, position + size);
    else if (alignment == Qt::AlignRight)
        setRange(position - size, position);
    else // alignment == Qt::AlignCenter
        setRange(position - size / 2.0, position + size / 2.0);
}

/*!
  Sets the lower bound of the axis range. The upper bound is not changed.
  \see setRange
*/
void QCPAxisBase::setRangeLower(double lower)
{
    commitRange(QCPRange(lower, mRange.upper), RangeOrigin::Asked);
}

/*!
  Sets the upper bound of the axis range. The lower bound is not changed.
  \see setRange
*/
void QCPAxisBase::setRangeUpper(double upper)
{
    commitRange(QCPRange(mRange.lower, upper), RangeOrigin::Asked);
}

/*!
  Sets whether the axis range direction is displayed reversed.

  A linked axis cannot reverse itself: the direction follows the source's.
*/
void QCPAxisBase::setRangeReversed(bool reversed)
{
    if (reversed == mRangeReversed)
        return; // a no-op asks for the direction the axis already shows, link or not
    QCP_CHECK_OR_RETURN(!mLink, "a linked axis follows its source's direction", );
    mRangeReversed = reversed;
    // The systems' revision bumps now; their changed() waits for this scope, as their slots may
    // delete this axis and the linked axes are still to be told.
    std::optional<QCPEmissionScope> scope;
    if (defersEmissions())
        scope.emplace();
    notifyMappingChanged();
    markAppearanceDirty();
    // No signal carries a reversal, so the linked axes are told here.
    if (!refreshLinkedAxes())
        return;
    qcpEmit(this, mParentPlot, &QCPAxisBase::rangeReversedChanged, rangeReversed());
}

/*!
  Sets whether a drag in the area also moves this axis, when the area allows range dragging.
*/
void QCPAxisBase::setRangeDraggable(bool draggable)
{
    if (draggable == mRangeDraggable)
        return;
    mRangeDraggable = draggable;
    qcpEmit(this, mParentPlot, &QCPAxisBase::rangeDraggableChanged, rangeDraggable());
}

/*!
  Sets whether the mouse wheel zooms this axis, when the area allows range zooming.
*/
void QCPAxisBase::setRangeZoomable(bool zoomable)
{
    if (zoomable == mRangeZoomable)
        return;
    mRangeZoomable = zoomable;
    qcpEmit(this, mParentPlot, &QCPAxisBase::rangeZoomableChanged, rangeZoomable());
}

/*!
  Whether this axis fits its range to the data drawn against it on every replot, and so when the
  data changes. A new 3.0 axis follows its data: a plot filled after its construction shows what it
  holds without a call to \ref rescale or QCustomPlot::rescaleAxes.

  The fit is the one \ref rescale makes, margin included, and it happens once per replot, after the
  beforeReplot signal and before the layout, and only when the data drawn against the axis moved
  since the last fit. A range set by the code or by the mouse (a drag, a wheel zoom, a rubber band)
  is an answer and stops the fit, even when it names the range the axis already shows; \ref rescale,
  QCustomPlot::rescaleAxes and the plottable rescale functions fit now and leave the flag. An axis
  that follows a link shows its source's range, so \ref autoscale asks the source, and a range
  arriving through the link never stops the fit of the follower.
*/
bool QCPAxisBase::autoscale() const
{
    // A follower shows its source's range: the axis that owns the range answers.
    return doMoveTarget()->mAutoscale;
}

/*!
  Sets whether this axis fits its range to its data (see \ref autoscale). Turning it back on does not
  fit at once: the next replot does, along with the next data change.
*/
void QCPAxisBase::setAutoscale(bool enabled)
{
    doMoveTarget()->applyAutoscale(enabled);
}

void QCPAxisBase::goHome()
{
    const std::optional<Home> home = std::exchange(mHome, std::nullopt);
    if (!home)
        return;
    const QCPEmissionScope scope;
    commitRange(home->range, RangeOrigin::Followed);
    applyAutoscale(home->autoscale);
}

/*! \internal

  setAutoscale without the link redirection: the source hands its answer to every axis following it,
  since a follower cannot follow the data on its own.
*/
void QCPAxisBase::applyAutoscale(bool enabled)
{
    if (enabled == mAutoscale)
        return;
    mAutoscale = enabled;
    // Coming back to the data asks for a fit at the next replot, whatever ran before.
    if (enabled)
        mFitRequested = true;
    // Taken before the signal: with no scope open a slot runs now and may delete this axis.
    const QList<QPointer<QCPAxisBase>> users = mLinkedAxes;
    qcpEmit(this, mParentPlot, &QCPAxisBase::autoscaleChanged, mAutoscale);
    for (const QPointer<QCPAxisBase>& user : users)
        if (user && user->mAutoscale != enabled)
            user->applyAutoscale(enabled);
}

/*!
  Sets the ticker that generates the tick positions and tick labels of this axis.
*/
void QCPAxisBase::setTicker(QSharedPointer<QCPAxisTicker> ticker)
{
    if (!ticker)
    {
        qcp::reportMisuse(Q_FUNC_INFO, "an axis needs a ticker");
        return;
    }
    // No need to invalidate a margin cache here: the tick labels are compared per replot.
    changeWith(mTicker, ticker, &QCPAxisBase::tickerChanged,
               [this] { markAppearanceDirty(); });
}

/*!
  Sets which parts of this axis are selectable by the user.
*/
void QCPAxisBase::setSelectableParts(const QCPAxisBase::SelectableParts& selectableParts)
{
    if (mSelectableParts == selectableParts)
        return;
    mSelectableParts = selectableParts;
    qcpEmit(this, mParentPlot, &QCPAxisBase::selectableChanged);
}

/*!
  Sets which parts of this axis are currently selected.
*/
void QCPAxisBase::setSelectedParts(const QCPAxisBase::SelectableParts& selectedParts)
{
    if (mSelectedParts == selectedParts)
        return;
    mSelectedParts = selectedParts;
    markAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPAxisBase::selectionChanged);
}

/*!
  Moves the range by \a diff: an offset in data coordinates on a linear scale, an offset in the
  scale's own space (\ref QCPScale::toScale units) on a symlog scale, and a factor on a logarithmic
  scale. A factor that is not finite or not greater than 0 is refused.
*/
void QCPAxisBase::moveRange(double diff)
{
    QCPRange moved = mRange;
    if (mScaleKind == QCPScale::Kind::Linear)
    {
        moved.lower += diff;
        moved.upper += diff;
    }
    else if (mScaleKind == QCPScale::Kind::Log)
    {
        QCP_CHECK_OR_RETURN(std::isfinite(diff) && diff > 0,
                            "a log axis moves by a finite factor greater than 0");
        moved.lower *= diff;
        moved.upper *= diff;
    }
    else // symlog: the offset is in scale space
        moved = mScale.shifted(mRange, diff);
    commitRange(moved, RangeOrigin::Asked);
}

/*!
  Scales the range by \a factor around the center of the current range.
*/
void QCPAxisBase::scaleRange(double factor)
{
    scaleRange(factor, range().center());
}

/*! \overload

  Scales the range by \a factor around the coordinate \a center. On a logarithmic scale the center
  must lie in the same sign domain as the range; a symlog scale takes any center.
*/
void QCPAxisBase::scaleRange(double factor, double center)
{
    scaleRange(factor, center, RangeOrigin::Asked);
}

void QCPAxisBase::scaleRange(double factor, double center, RangeOrigin origin)
{
    PROFILE_HERE_N("QCPAxisBase::scaleRange");
    QCPRange scaled = mRange;
    if (!scaledRange(mScale, mRange, factor, center, scaled))
    {
        qDebug() << Q_FUNC_INFO
                 << "Center of scaling operation doesn't lie in same logarithmic sign domain "
                    "as range:"
                 << center;
        return;
    }
    commitRange(scaled, origin);
}

/*!
  Returns the plottables of every system that maps through this axis, in the plot's own order.
*/
QList<QCPPlottableOps<QCPPlottable>> QCPAxisBase::plottables() const
{
    QList<QCPPlottableOps<QCPPlottable>> result;
    for (QCPPlottable* plottable : plottablesRaw())
        result << QCPPlottableOps<QCPPlottable>(plottable);
    return result;
}

/*! \internal

  The plottables raw, in the plot's order: rescale() walks them per axis, and QCPAxisRect's passes
  read this one. One name, one order: a cartesian axis used to hide this with a list of
  its own.
*/
QList<QCPPlottable*> QCPAxisBase::plottablesRaw() const
{
    QList<QCPPlottable*> result;
    if (!mArea)
        return result;
    QCustomPlot* plot = mArea->parentPlot().get();
    if (!plot)
        return result;
    for (QCPPlottable* plottable : plot->plottablesRaw())
        if (QCPCoordinateSystem* system = plottable->systemRaw(); system && system->usesAxis(this))
            result.append(plottable);
    return result;
}

/*!
  Sets the fraction of a fitted span left blank on each side by \ref rescale and by the plottable
  rescale functions, as matplotlib's \c axes.xmargin and \c axes.ymargin: five percent on each side
  by default, so a marker or a lollipop disc sitting on an extreme value is not cut in half.

  The fraction is of the span in the axis' own scale (see QCPScale::widened): a fraction of the data
  span on a linear axis, of the decades on a log axis, of the transformed units on a symlog axis. A
  fit of constant data has a zero span: it recentres the current range and takes no margin.

  A negative or non-finite \a fraction is misuse: the margin is unchanged.

  \see rescale, QCustomPlot::rescaleAxes
*/
void QCPAxisBase::setRescaleMargin(double fraction)
{
    QCP_CHECK_OR_RETURN(qcp::validRescaleMargin(fraction),
                        "a rescale margin is a fraction: finite and not negative", );
    // An identity follower shows its source's values, so every fit through either axis reads the
    // same margin: it belongs to the source (as the scale does), which hands it to each follower.
    if (isIdentityFollower() && fraction != mLink->source->mRescaleMargin)
    {
        mLink->source->setRescaleMargin(fraction);
        return;
    }
    applyRescaleMargin(fraction);
}

/*! \internal

  setRescaleMargin without the identity-link redirection: the source hands its new margin to its
  identity followers through it.
*/
void QCPAxisBase::applyRescaleMargin(double fraction)
{
    if (fraction == mRescaleMargin)
        return;
    mRescaleMargin = fraction;
    // Taken before the signal: with no scope open a slot runs now and may delete this axis, so
    // nothing of it is read after the emit.
    const QList<QPointer<QCPAxisBase>> users = mLinkedAxes;
    qcpEmit(this, mParentPlot, &QCPAxisBase::rescaleMarginChanged, rescaleMargin());
    for (const QPointer<QCPAxisBase>& user : users)
        if (user && user->isIdentityFollower())
            user->applyRescaleMargin(fraction);
}

/*!
  Changes the range so what the plottables of the systems using this axis draw is visible, in this
  axis' dimension (each axis kind collects its own range: see ownDataRange). The fitted range is
  widened by rescaleMargin() on each side, in this axis' scale. Axes linked with no functions show
  one range, so they fit the union of all their data, set once on the source, as matplotlib's shared
  axes do; the margin is then the source's. \ref QCPAxisRect::setFrame
  makes such links. A constant plottable leaves a zero-size range, which
  recentres the current range instead (see rescaleTo).

  Only the plottables whose visibility is set to true are used, as the fit every replot makes
  does; \a options.onlyVisible false includes the hidden ones. \a options.margin replaces the
  receiving axis' rescaleMargin() for this call and leaves the property alone.

  A fit asked for from code is an answer to "which range", as setRange is: the axis stops
  following its data, so a fit that differs from the replot's (a window, another margin, the hidden
  plottables) is not undone by the next replot. The replot's own fit leaves the flag alone.

  \see QCPPlottable::rescaleAxes, QCustomPlot::rescaleAxes, setAutoscale
*/
void QCPAxisBase::rescale(const QCPRescaleOptions& options)
{
    const double margin = options.margin.value_or(receivingMargin());
    QCP_CHECK_OR_RETURN(qcp::validRescaleMargin(margin),
                        "a rescale margin is a fraction: finite and not negative", );
    doMoveTarget()->mHome.reset();
    fitData(options.onlyVisible, margin);
    applyAutoscale(false);
}

/*!
  The margin of the axis that receives a fit through this one: an identity follower writes its range
  back to its source (setRange forwards), so the margin is the source's.
*/
double QCPAxisBase::receivingMargin() const
{
    const QCPAxisBase* source = isIdentityFollower() ? doLinkSource() : nullptr;
    return source ? source->mRescaleMargin : mRescaleMargin;
}

/*! \internal

  The fit rescale() asks for, without its answer: \ref fitAutoscalingAxes runs the same fit on
  every replot and must leave the axis following its data.
*/
void QCPAxisBase::fitData(bool onlyVisiblePlottables, double margin)
{
    QCPAxisBase* target = isIdentityFollower() ? mLink->source.data() : this;
    const QCP::SignDomain signDomain = target->mScale.isLog()
        ? (target->mRange.upper < 0 ? QCP::sdNegative : QCP::sdPositive)
        : QCP::sdBoth;
    QCPRange unionRange;
    QVector<double> sticky;
    bool haveRange = false;
    const auto include = [&](const QCPAxisBase* axis)
    {
        if (const auto placed = axis->area();
            placed && mParentPlot && placed->rect().isEmpty() && !axis->plottables().isEmpty())
            mParentPlot->layOutFirst();
        QCPRange range;
        if (!axis->ownDataRange(onlyVisiblePlottables, signDomain, range, sticky))
            return;
        if (haveRange)
            unionRange.expand(range);
        else
            unionRange = range;
        haveRange = true;
    };
    include(target);
    for (const QPointer<QCPAxisBase>& user : target->mLinkedAxes)
        if (user && user->isIdentityFollower())
            include(user.data());
    target->rescaleTo(unionRange, haveRange, margin, sticky);
}

QList<QCPHandle<QCPAxisBase>> QCPAxisBase::identityFollowers() const
{
    QList<QCPHandle<QCPAxisBase>> result;
    for (const QPointer<QCPAxisBase>& user : mLinkedAxes)
        if (user && user->isIdentityFollower())
            result.append(QCPHandle<QCPAxisBase>(user.data()));
    return result;
}

QList<QCPHandle<QCPAxisBase>> QCPAxisBase::linkedFollowers() const
{
    QList<QCPHandle<QCPAxisBase>> result;
    for (const QPointer<QCPAxisBase>& user : mLinkedAxes)
        if (user)
            result.append(QCPHandle<QCPAxisBase>(user.data()));
    return result;
}

bool QCPAxisBase::isIdentityFollower() const
{
    return mLink && mLink->identity && mLink->source;
}

/*! \internal

  The drawn data ranges of the plottables of every system that maps through this axis, in this axis'
  own dimension.
*/
bool QCPAxisBase::ownDataRange(bool onlyVisiblePlottables, QCP::SignDomain signDomain,
                               QCPRange& range, QVector<double>& sticky) const
{
    bool haveRange = false;
    // Through the virtual list: a user axis that drops a plottable must be honoured.
    for (const QCPHandle<QCPPlottable>& plottable : plottables())
    {
        QCPPlottable* const livePlottable = plottable.read(nullptr, nullptr).live();
        if (!livePlottable)
            continue;
        if (onlyVisiblePlottables && !livePlottable->realVisibility())
            continue;
        const QCPCoordinateSystem* system = livePlottable->systemRaw();
        if (!system)
            continue;
        const QCPDrawnSide side =
            system->keyAxis().get() == this ? QCPDrawnSide::Key : QCPDrawnSide::Value;
        bool foundRange = false;
        const QCPRange found
            = qcpDrawnRange(livePlottable->drawnDataRange(), side, foundRange, signDomain);
        if (!foundRange)
            continue;
        if (haveRange)
            range.expand(found);
        else
            range = found;
        haveRange = true;
        sticky += plottable->stickyValues(side);
    }
    return haveRange;
}

/*! \internal

  The tail of rescale(): stores the fitted \a range, widened by \a margin on each side and clamped
  to the \a sticky values of the fit (see qcp::fittedRange). A range that is not usable (the
  plottables are constant in this dimension) recentres the current range on it instead, in the
  axis' own scale.
*/
void QCPAxisBase::rescaleTo(const QCPRange& range, bool haveRange, double margin,
                            const QVector<double>& sticky)
{
    if (!haveRange)
        return;
    commitRange(qcp::fittedRange(mScale, range, mRange, margin, false, sticky),
                RangeOrigin::Followed);
}

/*! \internal

  What a fit depends on besides the range itself: the scale and margin it widens in, and every
  plottable of this axis and of its identity followers, by identity, by the data it reads and that
  data's revision, by its content generation and its visibility. A replot whose stamp matches the
  last fit's has nothing to walk.

  The content generation covers the plottables that keep no revision of their own (a colour map, a
  histogram) and a container swapped for another one at the same revision: every data change and
  every setter goes through update(), which bumps it.
*/
quint64 QCPAxisBase::fitStamp() const
{
    quint64 stamp = qHashMulti(0, mScale.isLog(), static_cast<int>(mScaleKind), mRescaleMargin);
    const auto addPlottables = [&stamp](const QCPAxisBase* axis)
    {
        for (const QCPHandle<QCPPlottable>& plottable : axis->plottables())
            if (plottable)
                stamp = qHashMulti(stamp, plottable.get(), qcpDependencyKey(plottable.get()),
                                   plottable->contentGeneration());
    };
    addPlottables(this);
    for (const QPointer<QCPAxisBase>& user : mLinkedAxes)
        if (user && user->isIdentityFollower())
            addPlottables(user.data());
    return stamp;
}

/*! \internal

  Remembers the fit that just ran: the next replot skips it until the data, the scale or the margin
  changes, or setAutoscale(true) asks again. Showing or hiding a plottable is not a data change, so
  it leaves the range alone; the fit it takes part in still counts the visible plottables only.
*/
void QCPAxisBase::markFitCurrent()
{
    mFitStamp = fitStamp();
    mFitted = true;
    mFitRequested = false;
    ++mFitCount;
}

/*!
  Links this axis to \a source: its range follows the source's through \a forward and \a inverse.
  They default to the identity, which makes the two axes show the same range.

  A source must be on the same plot; on a cartesian axis it must have the same orientation. What a
  subclass refuses else it reports from checkLinkSource.

  Without functions the link also shares the source's scale (see setScale), and links stay a star:
  linking to an axis that itself follows one without functions links to that one's source, and an
  axis that drives followers without functions hands them to its new source. Through functions,
  the source must not be linked itself and this axis must not already drive a link.

  A link function may unlink or re-link this axis. It must not \c delete this axis or the source.
  The code that called it may still use them. Use QCPAxisRect::removeAxis instead: it frees the axis
  later.
*/
void QCPAxisBase::linkTo(const QCPHandle<QCPAxisBase>& sourceHandle, QCPAxisFunction forward,
                         QCPAxisFunction inverse)
{
    const auto read = sourceHandle.read(nullptr, "the source axis handle is dead");
    if (read.refused())
        return;
    QCPAxisBase* source = read.live();
    QCP_CHECK_OR_RETURN(source, "a link needs a source axis", );
    // A slot a dying axis's detach runs may link a follower to that axis again: this axis going
    // away takes no link either. Quiet, not a misuse report nobody can act on.
    if (qcp::detail::goingAway(this))
        return;
    QCP_CHECK_OR_RETURN(source != this, "an axis cannot be linked to itself", );
    QCP_CHECK_OR_RETURN(mParentPlot && source->mParentPlot == mParentPlot,
                        "the linked axes must belong to the same plot", );
    QCP_CHECK_OR_RETURN(static_cast<bool>(forward) == static_cast<bool>(inverse),
                        "a link needs both its forward and its inverse function", );
    const bool identity = !forward;
    // Identity links stay a star: one to an identity follower goes to its source.
    if (identity && source->isIdentityFollower())
        source = source->mLink->source.data();
    QCP_CHECK_OR_RETURN(source != this, "the source already follows this axis", );
    if (!checkLinkSource(source))
        return;
    QCP_CHECK_OR_RETURN(!source->mLink, "the source axis is linked itself", );
    const QList<QPointer<QCPAxisBase>> followers = mLinkedAxes;
    const bool drivesAMappedLink = std::any_of(followers.cbegin(), followers.cend(),
        [](const QPointer<QCPAxisBase>& user) { return user && !user->isIdentityFollower(); });
    const bool drivesALink = std::any_of(followers.cbegin(), followers.cend(),
        [](const QPointer<QCPAxisBase>& user) { return !user.isNull(); });
    QCP_CHECK_OR_RETURN(!drivesALink || (identity && !drivesAMappedLink),
                        "the axis already drives a link of its own", );
    if (!forward)
    {
        forward = [](double v) { return v; };
        inverse = [](double v) { return v; };
    }
    // Every signal of the link (the re-pointed followers' and this axis' scale and range) waits for
    // the end of the call: a slot may delete this axis or the source.
    const QCPEmissionScope scope;
    if (mLink)
        unlink();
    auto link = std::make_shared<QCPAxisLink>();
    link->source = source;
    link->identity = identity;
    link->forward = std::move(forward);
    link->inverse = std::move(inverse);
    const QCPRange sourceRange = source->mRange;
    const qcp::detail::LinkCall call(this, link);
    const double forwardLower = call.forward(sourceRange.lower);
    if (!call.survived())
        return;
    const double forwardUpper = call.forward(sourceRange.upper);
    if (!call.survived())
        return;
    if (!std::isfinite(forwardLower) || !std::isfinite(forwardUpper))
        qDebug() << Q_FUNC_INFO << "the forward function is not finite at the source's range";
    // The forward function above may have linked this axis itself: that link goes, this one stays.
    if (mLink)
        unlink();
    link->decreasing = forwardUpper < forwardLower;
    mLink = link;
    mHome.reset(); // its range is the source's now
    source->mLinkedAxes.append(this);
    mLinked = true;
    // The identity followers this axis drove follow its new source now: still one star.
    mLinkedAxes.clear();
    for (const QPointer<QCPAxisBase>& user : followers)
        if (user)
        {
            user->mLink.reset();
            user->mLinked = false;
            user->linkTo(QCPHandle<QCPAxisBase>(source));
        }
    if (identity && mScale != source->mScale)
        applyScale(source->mScale); // shares the source's scale; the same scale keeps a ticker
    if (identity && mRescaleMargin != source->mRescaleMargin)
        applyRescaleMargin(source->mRescaleMargin); // a fit through either axis uses one margin
    if (mAutoscale != source->mAutoscale)
        applyAutoscale(source->mAutoscale); // the source owns the range the follower shows
    notifyMappingChanged();
    refreshFromLink();
    if (call.axisAlive())
        markAppearanceDirty();
}

/*! \internal

  Takes the source's range, direction included, through the link's forward function.
*/
void QCPAxisBase::refreshFromLink()
{
    if (!mLink)
        return;
    QCPAxisBase* source = mLink->source;
    if (!source)
    {
        mLink.reset();
        mLinked = false;
        markAppearanceDirty();
        return;
    }
    const QCPRange sourceRange = source->mRange;
    const qcp::detail::LinkCall call(this, mLink);
    const double lower = call.forward(sourceRange.lower);
    if (!call.runsThisLink())
        return;
    QCPRange fresh(lower, call.forward(sourceRange.upper));
    if (!call.runsThisLink())
        return;
    fresh.normalize();
    if (!QCPRange::validRange(fresh))
        return;
    // Compared once sanitized: a scale change that only sanitizes must still take effect.
    fresh = mScale.sanitized(fresh);
    const bool reversed = source->mRangeReversed != mLink->decreasing;
    if (fresh.lower == mRange.lower && fresh.upper == mRange.upper && reversed == mRangeReversed)
        return;
    const QCPRange oldRange = mRange;
    mRange = fresh;
    const bool reversalChanged = reversed != mRangeReversed;
    // Both signals wait for the scope: a rangeChanged slot may delete this axis.
    std::optional<QCPEmissionScope> scope;
    if (reversalChanged)
        scope.emplace();
    mRangeReversed = reversed;
    if (reversalChanged)
        markAppearanceDirty();
    rangeDidChange(oldRange);
    if (reversalChanged)
        qcpEmit(this, mParentPlot, &QCPAxisBase::rangeReversedChanged, mRangeReversed);
}

/*! \internal

  Tells every axis linked to this one that the range moved. Returns false when a follower's link
  function deleted this axis: the caller must not touch it any more.
*/
bool QCPAxisBase::refreshLinkedAxes()
{
    const QPointer<QCPAxisBase> alive(this);
    const QList<QPointer<QCPAxisBase>> users = mLinkedAxes;
    for (const QPointer<QCPAxisBase>& user : users)
        if (user)
            user->refreshFromLink();
    return !alive.isNull();
}

/*! \internal

  Every range setter ends here. A range change invalidates every layer that depends on this axis,
  and QCustomPlot::replot only repaints dirty buffers, so the layers are dirtied here, at the
  source. The subclass' override dirties them, then calls this implementation, which refreshes the
  linked axes and emits rangeChanged.
*/
void QCPAxisBase::rangeDidChange(const QCPRange& oldRange)
{
    // The systems' revision bumps now, so no frame is reused; their changed() waits for the end of
    // this call, as its slots may delete this axis, and the layers are still to be dirtied.
    std::optional<QCPEmissionScope> scope;
    if (defersEmissions())
        scope.emplace();
    notifyMappingChanged();
    // Before the signal: a slot that reads a linked axis sees the range it was told about.
    if (!refreshLinkedAxes())
        return;
    qcpEmitIf(
        this, mParentPlot, &QCPAxisBase::rangeChanged,
        [this, range = mRange] { return mRange == range; }, mRange, oldRange);
}

/*! \internal

  Tells the area that this axis maps differently without a range of its own moving: a link, a
  direction, a polar angle. The area bumps the revision of the systems that use the axis.
*/
void QCPAxisBase::notifyMappingChanged()
{
    if (mArea)
        mArea->axisMappingChanged(this);
}

/*! \internal

  The one place that writes a range: every mutator (and every setRange overload) calls commitRange,
  which either applies the range here or writes it back to the source of a link.
*/
void QCPAxisBase::applyRange(const QCPRange& range)
{
    if ((range.lower == mRange.lower && range.upper == mRange.upper)
        || !QCPRange::validRange(range))
        return;
    const QCPRange oldRange = mRange;
    mRange = mScale.sanitized(range);
    rangeDidChange(oldRange);
}

/*! \internal

  applyRange, or the inverse function of a link and back through the source.
*/
void QCPAxisBase::commitRange(const QCPRange& range, RangeOrigin origin)
{
    if (!QCPRange::validRange(range))
    {
        // A range the axis cannot show is the data's fault, not the program's: only a range the
        // program asked for is reported, and the axis keeps the range it showed either way.
        if (origin == RangeOrigin::Asked)
            qcp::reportMisuse(Q_FUNC_INFO, qcp::invalidRangeMessage(range, "the axis").constData());
        return;
    }
    // A range the code or the mouse asks for is an answer to "which range": from here on the axis
    // stops following its data, even when it names the range the axis already shows. Only the
    // replot's fit is no answer, and the axis keeps following through it.
    if (origin == RangeOrigin::Derived && !doMoveTarget()->mHome)
        doMoveTarget()->mHome = Home { doMoveTarget()->mRange, doMoveTarget()->mAutoscale };
    else if (origin == RangeOrigin::Asked || origin == RangeOrigin::Fitted)
        doMoveTarget()->mHome.reset();
    if (origin != RangeOrigin::Followed)
        doMoveTarget()->applyAutoscale(false);
    if (!mLink)
    {
        if (mScale.sanitized(range) == mRange)
            return;
        applyRange(range);
        return;
    }
    if (!mLink->inverse || !QCPRange::validRange(range))
        return;
    const QCPRange clean = mScale.sanitized(range);
    if (clean.lower == mRange.lower && clean.upper == mRange.upper)
        return;
    const qcp::detail::LinkCall call(this, mLink);
    const double lower = call.inverse(clean.lower);
    if (!call.runsThisLink())
        return;
    const double upper = call.inverse(clean.upper);
    if (!call.runsThisLink())
        return;
    QCPRange sourceRange(lower, upper);
    sourceRange.normalize();
    if (!(std::isfinite(lower) && std::isfinite(upper) && QCPRange::validRange(sourceRange)))
    {
        qDebug() << Q_FUNC_INFO << "the linked range has no source range under the inverse";
        return;
    }
    QCPAxisBase* source = mLink->source;
    std::optional<QCPEmissionScope> scope;
    if (defersEmissions())
        scope.emplace();
    // Without a scope the source's rangeChanged runs inside this call, and its slot may delete us.
    const QPointer<QCPAxisBase> alive(this);
    source->commitRange(sourceRange, origin);
    if (alive)
        refreshFromLink();
}

namespace qcp::detail
{
// The entries the paths that derive a range (the mouse, the wheel, a gesture, a fit the plottable
// or the graph ran) take instead of the public setters: a refusal there stays silent.
void commitRange(QCPAxisBase& axis, const QCPRange& range, QCPAxisBase::RangeOrigin origin)
{
    axis.commitRange(range, origin);
}

void scaleRange(QCPAxisBase& axis, double factor, double center)
{
    axis.scaleRange(factor, center, QCPAxisBase::RangeOrigin::Derived);
}
}

/*!
  Removes the link, if this axis has one. The axis keeps the range it showed.
*/
void QCPAxisBase::unlink()
{
    if (!mLink)
        return;
    if (QCPAxisBase* source = mLink->source)
        source->mLinkedAxes.removeAll(this);
    mLink.reset();
    mLinked = false;
    std::optional<QCPEmissionScope> scope;
    if (defersEmissions())
        scope.emplace();
    notifyMappingChanged();
    markAppearanceDirty();
}

/*!
  Returns the source this axis follows, or null when it is not linked.
*/
QCPHandle<QCPAxisBase> QCPAxisBase::linkSource() const
{
    return QCPHandle<QCPAxisBase>(doLinkSource());
}

/*!
  Returns the axis a drag on this one moves: the source of its link, or this axis itself.
*/
QCPHandle<QCPAxisBase> QCPAxisBase::moveTarget() const
{
    return QCPHandle<QCPAxisBase>(doMoveTarget());
}

/*!
  Returns the area this axis is drawn in.
*/
QCPHandle<QCPArea> QCPAxisBase::area() const
{
    return QCPHandle<QCPArea>(mArea);
}

/*! \internal
 */
QCPAxisBase* QCPAxisBase::doLinkSource() const
{
    return mLink ? mLink->source.data() : nullptr;
}

/*! \internal
 */
QCPAxisBase* QCPAxisBase::doMoveTarget() const
{
    return mLink && mLink->source ? mLink->source.data() : const_cast<QCPAxisBase*>(this);
}

/*!
  Returns the selection tolerance when the part at \a pos is selectable, -1 otherwise. The part
  found is put into \a details, so a following selectEvent knows what was clicked.
*/
double QCPAxisBase::selectTest(const QPointF& pos, bool onlySelectable, QVariant* details) const
{
    if (!mParentPlot)
        return -1;
    SelectablePart part = getPartAt(pos);
    if ((onlySelectable && !mSelectableParts.testFlag(part)) || part == spNone)
        return -1;
    if (details)
        details->setValue(part);
    return mParentPlot->selectionTolerance().px * 0.99;
}

QCP::Interaction QCPAxisBase::selectionCategory() const
{
    return QCP::iSelectAxes;
}

void QCPAxisBase::selectEvent([[maybe_unused]] QMouseEvent* event, bool additive,
                              const QVariant& details, bool* selectionStateChanged)
{
    SelectablePart part = details.value<SelectablePart>();
    if (mSelectableParts.testFlag(part))
    {
        SelectableParts selBefore = mSelectedParts;
        const QPointer<QCPAxisBase> alive(this);
        setSelectedParts(additive ? mSelectedParts ^ part : part);
        if (selectionStateChanged)
            *selectionStateChanged = !alive || mSelectedParts != selBefore;
    }
}

void QCPAxisBase::deselectEvent(bool* selectionStateChanged)
{
    SelectableParts selBefore = mSelectedParts;
    const QPointer<QCPAxisBase> alive(this);
    setSelectedParts(mSelectedParts & ~mSelectableParts);
    if (selectionStateChanged)
        *selectionStateChanged = !alive || mSelectedParts != selBefore;
}
