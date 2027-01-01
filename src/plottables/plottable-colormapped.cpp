#include "plottable-colormapped.h"
#include <QPointer>
#include <core.h>
#include <layoutelements/area.h>
#include <layoutelements/layoutelement-colorscale.h>
#include <misuse.h>
#include <painting/colormap-renderer.h>

QCPColorMapped::QCPColorMapped(bool transparentNan, QCP::Capabilities required)
        : QCPPlottable(required)
        , mGradient(QCPColorGradient::gpCold)
{
    if (transparentNan)
        mGradient.setNanHandling(QCPColorGradient::nhTransparent);
}

QCPColorMapped::~QCPColorMapped()
{
    beginTeardown(this);
    const QPointer<QCPColorScale> scale(mColorScale);
    // A scale that is going away is not written to: the read is the quiet one, like every other
    // teardown step, and the guarded pointer below still tells whether to report the change.
    if (QCPColorScale* const attached = mColorScale.read(nullptr, nullptr).live())
        attached->mUsers.removeOne(this);
    if (scale)
        scale->usersChanged();
}

void QCPColorMapped::applyColorMapping(QCPColormapRenderer& renderer)
{
    renderer.setDataScale(dataScale());
    renderer.setDataRange(dataRange());
    renderer.setGradient(gradient());
    update();
}

void QCPColorMapped::setDataRange(const QCPRange& dataRange)
{
    if (!QCPRange::validRange(dataRange))
    {
        qcp::reportMisuse(Q_FUNC_INFO,
                          qcp::invalidRangeMessage(dataRange, "the colour map").constData());
        return;
    }
    mDataRangeChosen = true;
    if (!mColorScale)
    {
        applyDataRange(dataRange);
        return;
    }
    // The plottable's own signal comes first, as it did when the two were wired together; a slot
    // may delete this plottable, and then the scale never hears of the change.
    const QPointer<QCPColorMapped> alive(this);
    applyDataRange(dataRange);
    if (alive && mColorScale)
        mColorScale->setDataRange(mDataRange);
}

void QCPColorMapped::setDataScale(const QCPScale& scale)
{
    mDataScaleChosen = true;
    if (!mColorScale)
    {
        applyDataScale(scale);
        return;
    }
    const QPointer<QCPColorMapped> alive(this);
    applyDataScale(scale);
    if (alive && mColorScale)
        mColorScale->setDataScale(mDataScale);
}

void QCPColorMapped::setGradient(const QCPColorGradient& gradient)
{
    mGradientChosen = true;
    if (!mColorScale)
    {
        applyGradient(gradient);
        return;
    }
    const QPointer<QCPColorMapped> alive(this);
    applyGradient(gradient);
    if (alive && mColorScale)
        mColorScale->setGradient(mGradient);
}

void QCPColorMapped::setColorScale(const QCPHandle<QCPColorScale>& colorScale)
{
    const auto read = colorScale.read(nullptr, "the colour scale handle is dead");
    if (read.refused())
        return;
    QCPColorScale* const scale = read.live();
    // A plottable whose destructor started is leaving every raw list: taking a scale then would
    // keep a choice on an object that is about to be freed.
    if (qcp::detail::goingAway(this))
        return;
    mScaleChoice = scale ? ScaleChoice::User : ScaleChoice::None;
    attachColorScale(scale);
}

void QCPColorMapped::leaveRectScale()
{
    if (mScaleChoice == ScaleChoice::Rect)
        attachColorScale(nullptr);
}

void QCPColorMapped::scaleUseChanged()
{
    if (mColorScale)
        mColorScale->usersChanged();
}

void QCPColorMapped::colorBandsChanged()
{
    if (mColorScale)
        mColorScale->followBands();
}

bool QCPColorMapped::hasUserColorScale() const
{
    return mScaleChoice == ScaleChoice::User && namedColorScale();
}

void QCPColorMapped::attachColorScale(QCPColorScale* colorScale, bool keepsChosenValues)
{
    if (mColorScale.names(colorScale))
        return;
    update();
    const QPointer<QCPColorScale> previous(mColorScale);
    if (QCPColorScale* const held = namedColorScale())
        held->mUsers.removeOne(this);
    mColorScale = colorScale;
    if (previous)
        previous->usersChanged(); // a scale nobody uses takes no room
    if (!colorScale)
    {
        qcpEmit(this, mParentPlot, &QCPColorMapped::colorScaleChanged);
        return;
    }
    colorScale->mUsers.append(this);
    colorScale->usersChanged();

    // Each setter signals, and a slot may delete this plottable or the scale.
    const QPointer<QCPColorMapped> alive(this);
    const QPointer<QCPColorScale> live(colorScale);
    // A gradient or range the caller chose before the join is not the scale's to overwrite.
    if (!keepsChosenValues || !mGradientChosen)
        applyGradient(colorScale->gradient());
    if (alive && live && (!keepsChosenValues || !mDataRangeChosen))
        applyDataRange(colorScale->dataRange());
    if (alive && live && (!keepsChosenValues || !mDataScaleChosen))
        applyDataScale(colorScale->dataScale());
    if (!alive || !live)
        return;
    qcpEmit(this, mParentPlot, &QCPColorMapped::colorScaleChanged);
}

void QCPColorMapped::rescaleDataRange()
{
    bool found = false;
    const QCPRange bounds = colorDataBounds(found);
    if (found)
        fitDataRange(bounds);
}

void QCPColorMapped::fitDataRange(const QCPRange& bounds)
{
    const QCPRange range = qcp::detail::showableDataRange(bounds, mDataRange, mDataScale);
    if (QCPRange::validRange(range))
        setDataRange(range);
}

void QCPColorMapped::applyDataRange(const QCPRange& dataRange)
{
    const QCPRange range = mDataScale.sanitized(dataRange);
    if (mDataRange.lower == range.lower && mDataRange.upper == range.upper)
        return;
    mDataRange = range;
    colorMappingChanged();
    qcpEmit(this, mParentPlot, &QCPColorMapped::dataRangeChanged, mDataRange);
}

void QCPColorMapped::applyDataScale(const QCPScale& scale)
{
    if (mDataScale == scale)
        return;
    mDataScale = scale;
    // Handing the scale to a renderer may start a pipeline job whose slot deletes this plottable.
    const QPointer<QCPColorMapped> alive(this);
    colorMappingChanged();
    if (!alive)
        return;
    const QCPEmissionScope scope;
    qcpEmitCurrent(this, mParentPlot, &QCPColorMapped::dataScaleChanged,
                   [this] { return mDataScale; });
    if (mDataScale.isLog())
        applyDataRange(mDataRange);
}

void QCPColorMapped::applyGradient(const QCPColorGradient& gradient)
{
    if (mGradient == gradient)
        return;
    mGradient = gradient;
    colorMappingChanged();
    qcpEmit(this, mParentPlot, &QCPColorMapped::gradientChanged, mGradient);
}

void QCPColorMapped::doSetSystemRaw(QCPCoordinateSystem* system)
{
    // The system's signals wait for the join below: a slot may delete this plottable.
    const QCPEmissionScope scope;
    const bool follows = mScaleChoice == ScaleChoice::Rect && namedColorScale();
    QCPPlottable::doSetSystemRaw(system);
    if (!follows || !system || mSystem != system)
        return;
    // The scale belonged to the area it left: an area with a colour scale gives its own.
    QCPArea* const area = system ? system->area().get() : nullptr;
    if (area && area->colorScaleHost()->allowed())
        followKeyAxisRectScale();
    else
        attachColorScale(nullptr);
}

void QCPColorMapped::detachColorScale()
{
    // The object it names, not the live answer: a scale being destroyed detaches its users, and
    // reads as gone through a handle by then.
    if (!namedColorScale())
        return;
    mColorScale = nullptr;
    qcpEmit(this, mParentPlot, &QCPColorMapped::colorScaleChanged);
}

void QCPColorMapped::followKeyAxisRectScale()
{
    if (mScaleChoice != ScaleChoice::Rect)
        return;
    // A cartesian frame hands out the key axis; a user system on an area still has that area's
    // colour scale to join. An area that owns no scale leaves the caller to pick one.
    QCPArea* area = keyAxisRaw() ? axisRectOf(keyAxisRaw()) : nullptr;
    if (!area && mSystem)
        area = mSystem->area().get();
    if (!area || area->parentPlot().get() != mParentPlot)
        return;
    const bool madeHere = !area->colorScaleHost()->raw();
    const auto scale = area->ownedColorScale();
    QCPColorScale* const liveScale = scale.read(nullptr, nullptr).live();
    if (!liveScale)
        return;
    // A scale this plottable made has no state of its own: it starts as its first user, so this
    // plottable's own defaults (such as transparent NaN) are not silently dropped. A plottable
    // with no range of its own yet leaves the scale's own default range alone.
    // The scale setters and setColorScale() signal, and a slot may delete this plottable.
    const QPointer<QCPColorMapped> alive(this);
    if (madeHere)
    {
        liveScale->setGradient(mGradient);
        if (!alive)
            return;
        if (QCPRange::validRange(mDataRange))
            liveScale->setDataRange(mDataRange);
        if (!alive)
            return;
    }
    attachColorScale(liveScale, true);
    if (!alive)
        return;
    didJoinRectScale();
    colorMappingChanged();
}
