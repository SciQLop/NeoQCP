/***************************************************************************
**                                                                        **
**  NeoQCP                                                                **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
****************************************************************************/

#ifndef QCP_COORDINATE_SYSTEM_H
#define QCP_COORDINATE_SYSTEM_H

#include "coords.h"
#include "global.h"
#include "handle-fwd.h"
#include "handle.h"
#include "teardown.h"

#include <QList>
#include <QObject>
#include <QPainterPath>
#include <QRect>

class QCPPlottable;
class QCPArea;
class QCPAxis;
class QCPAxisBase;
class QCPAxisRect;
// The properties name the area and axis types: the moc output needs them complete.
Q_MOC_INCLUDE("layoutelements/area.h")
Q_MOC_INCLUDE("axis/axis-base.h")

struct QCPKeyWindow;
struct QCPDrawnView;

namespace qcp
{
/*! The revision a system is born with, or moved to by a change: one process-wide counter, so a
  system that reuses the address of a deleted one can never answer with its revision. */
[[nodiscard]] QCP_LIB_DECL quint64 nextSystemRevision();
} // namespace qcp

/*! \file coordinate-system.h

  A coordinate system is one frame of an area: the pair of axes that maps data to pixels there, and
  everything a drawing path asks about that mapping. The area owns its systems, one per axis pair,
  and hands the same one back for the same pair.
*/

/*! \brief The mapping of one axis pair: the frame plottables of that pair are drawn through.

  A system snapshots nothing: it answers with the current frame, and its \ref revision tells a
  recording whether the answer changed since it recorded. Every mapping change of either axis
  (range, scale, direction, link) and every geometry change of the area bumps the revision and emits
  \ref changed through the plot's delivery.

  The area creates systems (QCPArea::system) and owns them; a system is never created any other way.
*/
class QCP_LIB_DECL QCPCoordinateSystem : public QObject, public QCPTeardown
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCPArea* area READ area CONSTANT)
    Q_PROPERTY(QCPAxisBase* keyAxis READ keyAxis CONSTANT)
    Q_PROPERTY(QCPAxisBase* valueAxis READ valueAxis CONSTANT)
    Q_PROPERTY(QCP::Capabilities capabilities READ capabilities CONSTANT)
    Q_PROPERTY(quint64 revision READ revision NOTIFY changed)
    /// \endcond

public:
    ~QCPCoordinateSystem() override;

    //! The area whose geometry this system maps in.
    [[nodiscard]] QCPHandle<QCPArea> area() const;

    //! The axis the system's first data coordinate grows along.
    [[nodiscard]] QCPHandle<QCPAxisBase> keyAxis() const;

    //! The axis the system's second data coordinate grows along.
    [[nodiscard]] QCPHandle<QCPAxisBase> valueAxis() const;

    //! Whether \a axis is one of the two this system maps through.
    [[nodiscard]] bool usesAxis(const QCPAxisBase* axis) const;

    //! The plot the area this system maps in belongs to, for the report beginTeardown makes.
    [[nodiscard]] QCustomPlot* teardownPlot() const override;

    //! The frame to map data with and to map pixels back; taken once per paint, not per point.
    [[nodiscard]] virtual QCPTransform transform() const = 0;
    //! The pixels this system draws in: the buffers, the damage and the GPU scissor use it.
    [[nodiscard]] virtual QRect clipRect() const = 0;
    //! The painter's clip: the rect by default, a shape where the system has one.
    [[nodiscard]] virtual QPainterPath clipPath() const;
    /*!
      Whether \ref clipPath() says more than \ref clipRect(). The painter clips through the path
      where it does; the GPU keeps the bounding rect as its scissor, so only the painter content
      follows the shape.
    */
    [[nodiscard]] virtual bool clipsToPath() const;
    //! Whether \a pixel can hit what this system draws; true while the frame is unusable, so a
    //! stale recording never swallows a click.
    [[nodiscard]] virtual bool contains(QPointF pixel) const;
    //! The frame a legend icon replays a recording through.
    [[nodiscard]] virtual QCPTransform iconTransform(const QCPDataBox& box, const QRectF& rect) const;
    //! The key range a recording stays good for, and the resolution it was recorded at.
    [[nodiscard]] virtual QCPKeyWindow keyWindow() const;
    //! The kind of frame this system maps, without building it. The 2.x projections serve a
    //! cartesian frame; another kind resolves through its transform. The item index asks this once
    //! per item, so a subclass answers it from its own data.
    [[nodiscard]] virtual QCPTransform::Kind kind() const { return QCPTransform::Kind::Custom; }
    //! What can be drawn through this system; see QCP::Capability.
    [[nodiscard]] virtual QCP::Capabilities capabilities() const = 0;

    //! Bumped by every mapping change; a recording compares it before it replays.
    [[nodiscard]] quint64 revision() const { return mRevision; }

    /*! Whether anything is connected to \ref changed(). The revision always moves; the signal is
        only queued when it has a listener, because every axis setter of a drag or a pan passes
        through \ref bumpRevision. */
    [[nodiscard]] bool listens() const { return mChangedListeners > 0; }

    //! The plottables drawn through this system, in plot order.
    [[nodiscard]] QList<QCPPlottableOps<QCPPlottable>> plottables() const;

signals:
    //! The mapping moved: a recording of it is stale.
    void changed();

protected:
    QCPCoordinateSystem(QCPArea* area, QCPAxisBase* keyAxis, QCPAxisBase* valueAxis);

    // The one place the revision moves: subclasses call it when their parameters changed.
    void bumpRevision();
    // What a subclass calls when a parameter of its own moved: layers first, revision last (the
    // changed() emission may delete this system), so use parametersChanged(), not bumpRevision().
    void parametersChanged();
    void connectNotify(const QMetaMethod& signal) override;
    void disconnectNotify(const QMetaMethod& signal) override;

    //! The frame's area raw, for the per-object view builders (K8).
    [[nodiscard]] QCPArea* areaRaw() const { return mArea; }
    //! The two axes raw, for the item index's per-item box (K8).
    [[nodiscard]] QCPAxisBase* keyAxisRaw() const { return mKeyAxis; }
    [[nodiscard]] QCPAxisBase* valueAxisRaw() const { return mValueAxis; }

    QCPArea* mArea;
    QCPAxisBase* mKeyAxis;
    QCPAxisBase* mValueAxis;
    quint64 mRevision = qcp::nextSystemRevision();
    int mChangedListeners = 0;

    // The plottables raw: QCPAxisBase::plottables collects them per axis, so it reads this one (K8).
    [[nodiscard]] QList<QCPPlottable*> plottablesRaw() const;
    friend class QCPAxisBase;

private:
    friend class QCPArea;
    friend class QCPAxisRect; // its mark pass selects the systems by area raw
    friend class QCPPolarArea; // same, for the polar disc
    friend class QCPItem; // its index box reads the axes raw, once per item and rebuild
    friend class QCPItemPosition; // binding a system reads its frame raw, once per position
    friend QCPDrawnView qcpDrawnViewOf(const QCPPlottable& plottable, QRect clip);
    Q_DISABLE_COPY_MOVE(QCPCoordinateSystem)
};

/*! \brief The cartesian system: today's two-axis frame of an axis rect.

  Everything the rect's axes map is drawn through it, exactly as QCPAxis::coordToPixel does; the
  clip is the rect, and the hit area the rect's pixels as the plottable hit test has always read
  them.
*/
class QCP_LIB_DECL QCPCartesianSystem : public QCPCoordinateSystem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPCartesianSystem)

public:
    [[nodiscard]] QCPTransform transform() const override;
    [[nodiscard]] QRect clipRect() const override;
    [[nodiscard]] bool contains(QPointF pixel) const override;
    [[nodiscard]] QCPKeyWindow keyWindow() const override;
    [[nodiscard]] QCPTransform::Kind kind() const override { return QCPTransform::Kind::Cartesian; }
    [[nodiscard]] QCP::Capabilities capabilities() const override;

private:
    friend class QCPAxisRect;
    QCPCartesianSystem(QCPAxisRect* rect, QCPAxis* key, QCPAxis* value);
};

#endif // QCP_COORDINATE_SYSTEM_H
