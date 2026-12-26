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

#include "area.h"
#include "layoutelement-axisrect.h"
#include "layoutelement-colorscale.h"
#include "../core.h"
#include "../axis/axis.h"
#include "../coordinate-system.h"
#include "../misuse.h"
#include "../painting/painter.h"
#include "../plottables/plottable.h"
#include "../signal-delivery.h"

#include <utility>

/*! \fn void QCPArea::backgroundChanged(const QPixmap& background)

  This signal is emitted when the background pixmap changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPArea::backgroundScaledChanged(bool backgroundScaled)

  This signal is emitted when \ref backgroundScaled changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPArea::backgroundScaledModeChanged(Qt::AspectRatioMode backgroundScaledMode)

  This signal is emitted when \ref backgroundScaledMode changes, after the plot delivers its
  deferred signals.
*/

QCPArea::QCPArea(QCustomPlot* parentPlot)
        : QCPLayoutElement(parentPlot)
        , mColorScaleHost(std::make_unique<QCPColorScaleHost>(*this))
        , mBackgroundBrush(Qt::NoBrush)
        , mBackgroundScaled(true)
        , mBackgroundScaledMode(Qt::KeepAspectRatioByExpanding)
        , mInsetLayout(new QCPLayoutInset)
{
    mInsetLayout->initializeParentPlot(mParentPlot);
    mInsetLayout->setParentLayerable(this);
    mInsetLayout->setParent(this);
}

QCPColorScaleOps<QCPColorScale> QCPArea::ownedColorScale()
{
    if (QCPColorScale* const scale = mColorScaleHost->ensure())
        return qcp::makeHandle<QCPColorScaleOps<QCPColorScale>>(scale);
    return { };
}

//! Frees the plottables of \a system: a plottable must not outlive the frame it is drawn in, so it
//! leaves the system before the system goes (it then draws nothing and no click hits it). Static, so
//! a caller may run it after a slot deleted the area (see dropSystemsUsing).
void QCPArea::detachSystemPlottables(QCPCoordinateSystem* system)
{
    // Dropping a system tells the plottable so, and a hook may delete another plottable of the same
    // system: the pass walks a guarded snapshot and skips the ones a hook took.
    for (const QPointer<QCPPlottable>& plottable : qcp::guarded(system->plottablesRaw()))
        if (plottable)
            plottable->dropSystem();
}

QCPArea::~QCPArea()
{
    beginTeardown(this);
    // The systems go while the area still exists: an axis leaving later would report to a
    // half-destroyed area.
    for (const QPointer<QCPCoordinateSystem>& system : std::exchange(mSystems, { }))
    {
        if (system)
            detachSystemPlottables(system);
        delete system;
    }
    destroyInsetLayout();
}

/*!
  Returns the coordinate system of \a key and \a value: the one this area already made for that
  pair, or a new one, which the area owns.

  An empty or dead handle is refused as misuse, and so is a pair that is not two axes of this area,
  or a pair a cartesian area cannot map (two axes of one orientation). Every refusal answers empty.
*/
QCPHandle<QCPCoordinateSystem> QCPArea::system(const QCPHandle<QCPAxisBase>& key,
                                               const QCPHandle<QCPAxisBase>& value)
{
    QCPAxisBase* const keyTarget
        = key.read("no key axis given", "the key axis handle is dead").live();
    if (!keyTarget)
        return { };
    QCPAxisBase* const valueTarget
        = value.read("no value axis given", "the value axis handle is dead").live();
    if (!valueTarget)
        return { };
    return QCPHandle<QCPCoordinateSystem>(systemRaw(keyTarget, valueTarget));
}

/*! \internal

  The lookup without a handle: an item position asks per position (K8).
*/
QCPCoordinateSystem* QCPArea::systemRaw(QCPAxisBase* key, QCPAxisBase* value)
{
    pruneSystems();
    if (!key || !value)
    {
        qcp::reportMisuse(Q_FUNC_INFO, "a coordinate system needs two axes");
        return { };
    }
    if (key == value)
    {
        qcp::reportMisuse(Q_FUNC_INFO, "a coordinate system needs two different axes");
        return { };
    }
    // The systems the area already made answer first: a position or a plottable resolving its pair
    // again is the common case, and the axes' own list is not needed for it.
    for (const QPointer<QCPCoordinateSystem>& existing : std::as_const(mSystems))
        if (existing && existing->mKeyAxis == key && existing->mValueAxis == value)
            return existing;
    // A dying area still answers for the systems it already has, above: a slot its teardown runs
    // may ask for one again. It makes no new one, and it reports nothing -- and neither does a pair
    // holding a dying axis, which its area may already have unlisted: asking allAxes() below would
    // reach the subclass's own, so the answer comes before it. The axes go with the area, so the
    // pair is refused quietly rather than told it does not belong.
    if (qcp::detail::eitherDying(this, key) || qcp::detail::eitherDying(this, value))
        return nullptr;
    const QList<QCPAxisBase*> axes = allAxesRaw();
    if (!axes.contains(key) || !axes.contains(value))
    {
        qcp::reportMisuse(Q_FUNC_INFO, "both axes of a coordinate system must belong to the area");
        return nullptr;
    }
    QCPCoordinateSystem* made = createSystem(key, value);
    if (!made)
        return nullptr;
    mSystems.append(made);
    // The layers are marked where the change happens: an axis marks the area's when its mapping
    // moves, a plottable marks its own when its content does. Marking them all from here would
    // dirty every dependent layer (a legend row, say) on a mere layout pass, which only schedules
    // replots of frames that say exactly what they said before.
    return made;
}

/*!
  Returns the systems this area owns, in creation order.
*/
QList<QCPHandle<QCPCoordinateSystem>> QCPArea::systems() const
{
    QList<QCPHandle<QCPCoordinateSystem>> result;
    for (QCPCoordinateSystem* system : systemsRaw())
        result << QCPHandle<QCPCoordinateSystem>(system);
    return result;
}

/*! \internal

  The systems raw: QCPAxisBase::plottables walks them per axis (K8).
*/
QList<QCPCoordinateSystem*> QCPArea::systemsRaw() const
{
    pruneSystems();
    QList<QCPCoordinateSystem*> result;
    for (const QPointer<QCPCoordinateSystem>& system : std::as_const(mSystems))
        result << system;
    return result;
}

/*! \internal

  A mapping change without a range setter of its own: a link, a direction, a polar angle. The
  systems that map through the axis are stale from now on.
*/
void QCPArea::axisMappingChanged(QCPAxisBase* axis)
{
    if (!axis)
        return;
    const QList<QPointer<QCPCoordinateSystem>> systems = mSystems; // a slot may delete one
    for (const QPointer<QCPCoordinateSystem>& system : systems)
        if (system && system->usesAxis(axis))
            system->bumpRevision();
}

/*! \internal

  \a axis is leaving the area and still exists: the systems that used it are deleted now, so nothing
  maps through an axis that is about to dangle.
*/
void QCPArea::dropSystemsUsing(const QCPAxisBase* axis)
{
    if (!axis)
        return;
    // This area survives its plot when the plot is deleted from a slot of one of the parts going
    // away: the area was unparented first, so nothing else forgot the plot for it.
    forgetGonePlot();
    // The plottables of a dying system signal it: a slot runs once every system is gone.
    const QCPEmissionScope scope;
    // Collect, then remove in place: emptying the list first would put a system that a slot creates
    // during the detach in front of the ones that were already there.
    QList<QPointer<QCPCoordinateSystem>> dying;
    for (const QPointer<QCPCoordinateSystem>& system : std::as_const(mSystems))
        if (system && system->usesAxis(axis))
            dying << system;
    for (const QPointer<QCPCoordinateSystem>& system : std::as_const(dying))
        mSystems.removeOne(system);
    pruneSystems();
    // Nothing below reads this area: deleting a system reaches a slot, and that slot may delete the
    // plot, which deletes this area while its own method runs (see QCPLayerable::forgetGonePlot).
    for (const QPointer<QCPCoordinateSystem>& system : std::as_const(dying))
    {
        if (!system)
            continue;
        detachSystemPlottables(system);
        delete system;
    }
}

/*! \internal

  A deformation of the frame has two audiences: the axes linked through it and the systems. When
  neither listens, the deferral only costs a queue entry per range set of a drag or a pan.
*/
bool QCPArea::systemsListen() const
{
    for (const QPointer<QCPCoordinateSystem>& system : std::as_const(mSystems))
        if (system && system->listens())
            return true;
    return false;
}

/*!
  Returns how axis ratios become pixels in this area. The base area has no axis ratio: a subclass
  that maps one (a cartesian area) overrides this. An invalid transform answers the same pixels as
  no ratio at all, which is what an item measured in axis ratios needs to know.
*/
QCPRatioTransform QCPArea::ratioTransform() const
{
    return QCPRatioTransform();
}

//! Returns the shape an item clipped to this area is kept inside: the area's rect.
QPainterPath QCPArea::clipPath() const
{
    QPainterPath path;
    path.addRect(rect());
    return path;
}

//! Returns whether clipPath() is a shape of its own rather than the area's rect.
bool QCPArea::clipsToPath() const
{
    return false;
}

namespace qcp::detail
{
/*!
  Returns the system of \a keyAxis and \a valueAxis when they are the two axes of one area, in their
  map roles.

  Quietly answers null otherwise: a missing axis, one axis given twice, two axes of one orientation,
  or axes of two areas. The pair is refused by QCPArea::system() with a misuse report; this helper
  exists for the callers that must keep asking whether a pair is usable (a position's setAxes, a
  plottable resolving its axes).
*/
QCPCoordinateSystem* systemOfAxes(QCPAxis* keyAxis, QCPAxis* valueAxis)
{
    if (!keyAxis || !valueAxis || keyAxis == valueAxis)
        return nullptr;
    if (keyAxis->orientation() == valueAxis->orientation())
        return nullptr;
    // The rect raw: this runs per position per item (K8) and per plottable's axes.
    QCPAxisRect* area = keyAxis->axisRectRaw();
    if (!area || area != valueAxis->axisRectRaw())
        return nullptr;
    return area->systemRaw(keyAxis, valueAxis);
}
} // namespace qcp::detail

/*! \internal

  An area that joins a plot brings its axes with it: an axis made for another plot keeps painters
  that read the plot they were made in (its pixel ratio, its hints, its locale), and a taken area
  may join another one.
*/
void QCPArea::parentPlotInitialized(QCustomPlot* parentPlot)
{
    QCPLayoutElement::parentPlotInitialized(parentPlot);
    initializeAxes(parentPlot);
}

/*! \internal

  Gives every axis of this area the plot it joined, when it has none yet.
*/
void QCPArea::initializeAxes(QCustomPlot* parentPlot)
{
    for (QCPAxisBase* axis : allAxesRaw())
        if (!axis->parentPlot())
            axis->initializeParentPlot(parentPlot);
}

/*! \internal

  A system its owner deleted directly is still a hole in the list: it goes here, where the list is
  read, so a re-entrant pass never walks over a null and the surviving systems keep their order.
*/
void QCPArea::pruneSystems() const
{
    mSystems.removeIf([](const QPointer<QCPCoordinateSystem>& system) { return system.isNull(); });
}

void QCPArea::destroyInsetLayout()
{
    delete mInsetLayout;
    mInsetLayout = nullptr;
}

/*! \internal

  Runs the margin pass, then hands the area's rect to the inset layout and updates it: an area
  draws its inset elements inside itself, so its subclass need not know about the inset layout.
*/
void QCPArea::updateLayout(UpdatePhase phase)
{
    QCPLayoutElement::updateLayout(phase);

    if (phase == upLayout)
    {
        // The geometry is part of the mapping: a system's pixels all move when the area does, and
        // a pass that changes nothing must leave every recording good.
        if (mSystemsRect != rect())
        {
            mSystemsRect = rect();
            const QList<QPointer<QCPCoordinateSystem>> systems = mSystems;
            for (const QPointer<QCPCoordinateSystem>& system : systems)
                if (system)
                    system->bumpRevision();
        }
        mInsetLayout->setOuterRect(rect());
    }

    mInsetLayout->updateLayout(phase);
}

/* inherits documentation from base class */
QList<QCPHandle<QCPLayoutElement>> QCPArea::elements(bool recursive) const
{
    QList<QCPHandle<QCPLayoutElement>> result;
    if (mInsetLayout)
    {
        result << QCPHandle<QCPLayoutElement>(mInsetLayout);
        if (recursive)
            result << mInsetLayout->elements(recursive);
    }
    return result;
}

/* inherits documentation from base class */
void QCPArea::applyDefaultAntialiasingHint(QCPPainter* painter) const
{
    painter->setAntialiasing(false);
}

/* inherits documentation from base class */
void QCPArea::draw(QCPPainter* painter)
{
    drawBackground(painter);
}

/*!
  Sets \a pm as the area background pixmap. The area background pixmap will be drawn inside the
  area.

  For cases where the provided pixmap doesn't have the same size as the area, scaling can be
  enabled with \ref setBackgroundScaled and the scaling mode (i.e. whether and how the aspect ratio
  is preserved) can be set with \ref setBackgroundScaledMode. To set all these options in one call,
  consider using the overloaded version of this function.

  Below the pixmap, the area may be optionally filled with a brush, if specified with \ref
  setBackground(const QBrush &brush).

  \see setBackgroundScaled, setBackgroundScaledMode, setBackground(const QBrush &brush)
*/
void QCPArea::setBackground(const QPixmap& pm)
{
    // A null pixmap clears the pixmap, it does not pick a background: the brush the theme gave the
    // area stays, and the next theme change still reaches it.
    if (!pm.isNull())
        mBackgroundSetByUser = true;
    if (pm.cacheKey() == mBackgroundPixmap.cacheKey())
        return;
    mBackgroundPixmap = pm;
    mScaledBackgroundPixmap = QPixmap();
    update();
    qcpEmit(this, mParentPlot, &QCPArea::backgroundChanged, mBackgroundPixmap);
}

/*! \overload

  Sets \a brush as the background brush. The area background will be filled with this brush.

  The brush will be drawn before (under) any background pixmap, which may be specified with \ref
  setBackground(const QPixmap &pm).

  To disable drawing of a background brush, set \a brush to Qt::NoBrush.

  \see setBackground(const QPixmap &pm)
*/
void QCPArea::setBackground(const QBrush& brush)
{
    // The user named one: a theme does not overwrite it any more, even when the colour is the
    // theme's own.
    mBackgroundSetByUser = true;
    if (brush == mBackgroundBrush)
        return;
    mBackgroundBrush = brush;
    update();
}

/*! \internal

  Sets the brush a theme gives the area. It does not count as the user's choice, so the next theme
  change still reaches the area.
*/
void QCPArea::setThemedBackground(const QBrush& brush)
{
    if (brush == mBackgroundBrush)
        return;
    mBackgroundBrush = brush;
    update();
}

/*! \overload

  Allows setting the background pixmap of the area, whether it shall be scaled and how it shall be
  scaled in one call.

  \see setBackground(const QPixmap &pm), setBackgroundScaled, setBackgroundScaledMode
*/
void QCPArea::setBackground(const QPixmap& pm, bool scaled, Qt::AspectRatioMode mode)
{
    if (pm.cacheKey() == mBackgroundPixmap.cacheKey() && scaled == mBackgroundScaled
        && mode == mBackgroundScaledMode)
        return;
    // Three properties at once: their signals wait for the scope, a slot may delete the area.
    const QCPEmissionScope scope;
    mScaledBackgroundPixmap = QPixmap(); // a new mode alone must rescale too
    setBackground(pm);
    setBackgroundScaled(scaled);
    setBackgroundScaledMode(mode);
}

/*!
  Sets whether the background pixmap shall be scaled to fit the area or not. If \a scaled is set to
  true, you may control whether and how the aspect ratio of the original pixmap is preserved with
  \ref setBackgroundScaledMode.

  Note that the scaled version of the original pixmap is buffered, so there is no performance
  penalty on replots. (Except when the area dimensions are changed continuously.)

  \see setBackground, setBackgroundScaledMode
*/
void QCPArea::setBackgroundScaled(bool scaled)
{
    if (scaled == mBackgroundScaled)
        return;
    mBackgroundScaled = scaled;
    update();
    qcpEmit(this, mParentPlot, &QCPArea::backgroundScaledChanged, backgroundScaled());
}

/*!
  If scaling of the background pixmap is enabled (\ref setBackgroundScaled), use this function to
  define whether and how the aspect ratio of the original pixmap passed to \ref setBackground is
  preserved.

  \see setBackground, setBackgroundScaled
*/
void QCPArea::setBackgroundScaledMode(Qt::AspectRatioMode mode)
{
    if (mode == mBackgroundScaledMode)
        return;
    mBackgroundScaledMode = mode;
    update();
    qcpEmit(this, mParentPlot, &QCPArea::backgroundScaledModeChanged, backgroundScaledMode());
}

/*! \internal

  Draws the background of this area. It may consist of a background fill (a QBrush) and a pixmap.

  If a brush was given via \ref setBackground(const QBrush &brush), this function first draws an
  according filling inside the area with the provided \a painter.

  Then, if a pixmap was provided via \ref setBackground, this function buffers the scaled version
  depending on \ref setBackgroundScaled and \ref setBackgroundScaledMode and then draws it inside
  the area with the provided \a painter. The scaled version is buffered in
  mScaledBackgroundPixmap to prevent expensive rescaling at every redraw. It is only updated, when
  the area has changed in a way that requires a rescale of the background pixmap (this is
  dependent on the \ref setBackgroundScaledMode), or when a different background pixmap was set.

  \see setBackground, setBackgroundScaled, setBackgroundScaledMode
*/
void QCPArea::drawBackground(QCPPainter* painter)
{
    if (mBackgroundBrush != Qt::NoBrush)
        drawBackgroundBrush(painter);
    if (!mBackgroundPixmap.isNull())
        drawBackgroundPixmap(painter);
}

/*! \internal
  Fills the area's whole rect with \ref backgroundBrush.
*/
void QCPArea::drawBackgroundBrush(QCPPainter* painter)
{
    painter->fillRect(mRect, mBackgroundBrush);
}

/*! \internal
  Draws \ref background, scaled as \ref backgroundScaled says, over the whole rect.
*/
void QCPArea::drawBackgroundPixmap(QCPPainter* painter)
{
    if (mBackgroundScaled)
    {
        // check whether mScaledBackground needs to be updated:
        QSize scaledSize(mBackgroundPixmap.size());
        scaledSize.scale(mRect.size(), mBackgroundScaledMode);
        if (mScaledBackgroundPixmap.size() != scaledSize)
            mScaledBackgroundPixmap = mBackgroundPixmap.scaled(
                mRect.size(), mBackgroundScaledMode, Qt::SmoothTransformation);
        painter->drawPixmap(mRect.topLeft() + QPoint(0, -1), mScaledBackgroundPixmap,
                            QRect(0, 0, mRect.width(), mRect.height())
                                & mScaledBackgroundPixmap.rect());
    }
    else
    {
        painter->drawPixmap(mRect.topLeft() + QPoint(0, -1), mBackgroundPixmap,
                            QRect(0, 0, mRect.width(), mRect.height()));
    }
}
