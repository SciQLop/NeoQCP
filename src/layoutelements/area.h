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

#ifndef QCP_LAYOUTELEMENTS_AREA_H
#define QCP_LAYOUTELEMENTS_AREA_H

#include "../coords.h"
#include "../global.h"
#include "../handle-fwd.h"
#include "../layout.h"
#include <QPainterPath>
#include <memory>

class QCPPainter;
class QCustomPlot;
class QCPAxis;
class QCPAxisBase;
class QCPColorScale;
class QCPColorScaleHost;
class QCPCoordinateSystem;

namespace qcp::detail
{
// The system of keyAxis and valueAxis when they are the two axes of one area, in their map roles.
// The library's own lookups ask it (a position's setAxes, a plottable resolving its axes), so it is
// not part of the public API. Null, quietly, for a missing axis, one axis twice, two axes of one
// orientation, or axes of two areas: a caller that must say why uses QCPArea::system() instead.
QCP_LIB_DECL QCPCoordinateSystem* systemOfAxes(QCPAxis* keyAxis, QCPAxis* valueAxis);
} // namespace qcp::detail

/*!
  The parts every area of a plot has: a background, and an inset layout for the elements that sit in
  the area.
*/
class QCP_LIB_DECL QCPArea : public QCPLayoutElement
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCPLayoutInset* insetLayout READ insetLayout CONSTANT)
    Q_PROPERTY(QPixmap background READ background WRITE setBackground NOTIFY backgroundChanged)
    Q_PROPERTY(bool backgroundScaled READ backgroundScaled WRITE setBackgroundScaled NOTIFY
                   backgroundScaledChanged)
    Q_PROPERTY(Qt::AspectRatioMode backgroundScaledMode READ backgroundScaledMode WRITE
                   setBackgroundScaledMode NOTIFY backgroundScaledModeChanged)
    /// \endcond

public:
    explicit QCPArea(QCustomPlot* parentPlot);
    virtual ~QCPArea() override;

    // getters:
    [[nodiscard]] QPixmap background() const { return mBackgroundPixmap; }

    [[nodiscard]] QBrush backgroundBrush() const { return mBackgroundBrush; }

    //! Whether the user named the background (brush or pixmap) itself, so a theme leaves it alone.
    [[nodiscard]] bool backgroundSetByUser() const { return mBackgroundSetByUser; }

    [[nodiscard]] bool backgroundScaled() const { return mBackgroundScaled; }

    Qt::AspectRatioMode backgroundScaledMode() const { return mBackgroundScaledMode; }

    [[nodiscard]] QCPHandle<QCPLayoutInset> insetLayout() const { return QCPHandle<QCPLayoutInset>(mInsetLayout); }

    //! The colour scale this area owns and places in its margin, created on first call. Empty for an
    //! area that places none: only axis rects and polar areas do.
    [[nodiscard]] QCPColorScaleOps<QCPColorScale> ownedColorScale();

    //! The shared owner of the area's colour scale: creation, room, placement and users.
    [[nodiscard]] QCPColorScaleHost* colorScaleHost() const { return mColorScaleHost.get(); }

    //! The index the next plottable added here takes in the theme's colour cycle.
    [[nodiscard]] int nextCycleIndex() const { return mNextCycleIndex; }

    //! Moves the cycle past \a count colours: a plottable that leaves does not give its own
    //! back, so the ones added after it keep theirs.
    void advanceCycleIndices(int count)
    {
        // why: same reference-returning qMax pattern as at(); changed defensively, no miscompile
        // shown here.
        mNextCycleIndex += count > 0 ? count : 0;
    }

    // setters:
    void setBackground(const QPixmap& pm);
    void setBackground(const QPixmap& pm, bool scaled,
                       Qt::AspectRatioMode mode = Qt::KeepAspectRatioByExpanding);
    void setBackground(const QBrush& brush);
    void setBackgroundScaled(bool scaled);
    //! \internal The background a theme (or the plot's own) gives an area: not the user's choice,
    //! so a later theme still reaches it. Public because QCustomPlot paints insets with it, not
    //! because a user should call it: use setBackground() for a background of your own.
    void setThemedBackground(const QBrush& brush);
    void setBackgroundScaledMode(Qt::AspectRatioMode mode);

    // reimplemented virtual methods:
    virtual void updateLayout(UpdatePhase phase) override;
    [[nodiscard]] virtual QList<QCPHandle<QCPLayoutElement>> elements(bool recursive) const override;

    //! The axes of the area, as the base type the range model lives in.
    [[nodiscard]] virtual QList<QCPHandle<QCPAxisBase>> allAxes() const = 0;

    //! Marks (or invalidates) the layers of everything this area draws: its axes, its grids and the
    //! plottables of its systems.
    virtual void markAffectedLayersDirty(bool invalidate = false) = 0;

    // The system of \a key and \a value: the one the area already made for that ordered pair, or a
    // new one. A dead or empty handle is misuse; so is a pair that is not two axes of this area (or,
    // for a cartesian area, two axes of one orientation), and the answer is empty.
    [[nodiscard]] QCPHandle<QCPCoordinateSystem> system(const QCPHandle<QCPAxisBase>& key,
                                          const QCPHandle<QCPAxisBase>& value);
    //! The systems the area owns, in creation order.
    [[nodiscard]] QList<QCPHandle<QCPCoordinateSystem>> systems() const;
    //! Whether any of those systems has a listener on its changed() signal.
    [[nodiscard]] bool systemsListen() const;

    //! How axis ratios become pixels in this area. A cartesian area maps them inside its rect; an
    //! area without an axis ratio answers an invalid transform.
    [[nodiscard]] virtual QCPRatioTransform ratioTransform() const;
    //! The shape an item clipped to this area is kept inside: the area's rect by default.
    [[nodiscard]] virtual QPainterPath clipPath() const;
    //! Whether clipPath() is a shape of its own rather than the area's rect.
    [[nodiscard]] virtual bool clipsToPath() const;

    // Called by an axis whose mapping moved without a range setter (a link, a direction, an angle):
    // the systems that use it are stale from now on.
    void axisMappingChanged(QCPAxisBase* axis);
    // Called while an axis that is leaving the area still exists: the systems that used it are
    // dropped, before their axes dangle. Named apart from the removed-axis signals, so a call on an
    // axis cannot silently pick the signal and leave the systems behind.
    void dropSystemsUsing(const QCPAxisBase* axis);

signals:
    void backgroundChanged(const QPixmap& background);
    void backgroundScaledChanged(bool backgroundScaled);
    void backgroundScaledModeChanged(Qt::AspectRatioMode backgroundScaledMode);

protected:
    // property members:
    std::unique_ptr<QCPColorScaleHost> mColorScaleHost;
    QBrush mBackgroundBrush;
    bool mBackgroundSetByUser = false;
    QPixmap mBackgroundPixmap;
    QPixmap mScaledBackgroundPixmap;
    bool mBackgroundScaled;
    Qt::AspectRatioMode mBackgroundScaledMode;
    QCPLayoutInset* mInsetLayout;
    // The systems are QObject children of the area; the pointers go null as the last of them is
    // deleted while an axis leaves.
    mutable QList<QPointer<QCPCoordinateSystem>> mSystems;
    // The rect the systems were last told about: a layout pass that leaves the geometry alone
    // keeps every recording good.
    QRect mSystemsRect;
    // The colour the next plottable added here takes: it only moves forward.
    int mNextCycleIndex = 0;

    // reimplemented virtual methods:
    virtual void parentPlotInitialized(QCustomPlot* parentPlot) override;
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    virtual void draw(QCPPainter* painter) override;

    // The constructor of the area's system: a rect makes cartesian systems, a polar area polar
    // ones, and each refuses the pairs it cannot map.
    [[nodiscard]] virtual QCPCoordinateSystem* createSystem(QCPAxisBase* key, QCPAxisBase* value) = 0;

    //! The axes raw, for the area's own system lookup (K8): a subclass that can answer without
    //! building handles overrides it. The default converts allAxes().
    virtual QList<QCPAxisBase*> allAxesRaw() const { return qcp::pointers(allAxes()); }

    // non-property methods:
    //! Draws the background inside the area's shape: the whole rect here, a subclass may narrow it
    //! (a polar area keeps it inside its disc).
    virtual void drawBackground(QCPPainter* painter);
    //! The two parts of the background, so a subclass can give either one its own shape.
    virtual void drawBackgroundBrush(QCPPainter* painter);
    virtual void drawBackgroundPixmap(QCPPainter* painter);
    //! Deletes the inset layout now. A subclass calls it before it drops what its plot still has to
    //! deliver: the elements leaving the layout emit. The destructor calls it if nobody did.
    void destroyInsetLayout();
    //! Gives every axis of this area the plot it joined, when it has none yet.
    void initializeAxes(QCustomPlot* parentPlot);

private:
    //! Drops the plottables of \a system, reading only it: safe once a slot deleted this area.
    static void detachSystemPlottables(QCPCoordinateSystem* system);
    //! Drops the systems a direct `delete` left behind as null pointers.
    void pruneSystems() const;
    // The systems raw: QCPAxisBase::plottables walks them per axis, so it reads this one (K8).
    QList<QCPCoordinateSystem*> systemsRaw() const;
    // The system lookup raw: an item position asks per position, so it skips the handle (K8).
    QCPCoordinateSystem* systemRaw(QCPAxisBase* key, QCPAxisBase* value);
    friend class QCPAxisBase;
    friend QCPCoordinateSystem* qcp::detail::systemOfAxes(QCPAxis*, QCPAxis*);

    Q_DISABLE_COPY_MOVE(QCPArea)
};

#endif // QCP_LAYOUTELEMENTS_AREA_H
