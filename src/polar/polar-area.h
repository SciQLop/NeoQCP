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

#ifndef QCP_POLAR_POLAR_AREA_H
#define QCP_POLAR_POLAR_AREA_H

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../global.h"
#include "../handle-ops.h"
#include "../layoutelements/area.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include <QPointer>
#include <memory>

class QCustomPlot;
class QCPPlottable;
class QCPPolarAxisAngular;
class QCPPolarAxisRadial;
class QCPPolarGrid;
class QCPPolarGraph;
class QCPItemText;
class QCPItemAnnotation;
class QCPItemLine;
class QCPItemTracer;
struct QCPTextStyle;
struct QCPAnnotationOptions;
struct QCPArrowOptions;
struct QCPTracerOptions;

// The defaults live here: the axis and grid headers include this one. Chaining on a returned handle
// needs its class, from angularaxis.h, radialaxis.h or polargrid.h.

/*!
  A polar plot's area: it holds one angular axis, the radial axes and the grid they share, draws the
  plottables of its systems, and drags and zooms them.
*/
class QCP_LIB_DECL QCPPolarArea : public QCPArea
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(double rangeZoomFactor READ rangeZoomFactor WRITE setRangeZoomFactor NOTIFY
                   rangeZoomFactorChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPPolarAreaOps<T>;

    explicit QCPPolarArea(QCustomPlot* parentPlot);
    virtual ~QCPPolarArea() override;

    // getters:
    [[nodiscard]] QCPPolarAxisAngularOps<QCPPolarAxisAngular> angularAxis() const;

    [[nodiscard]] int radialAxisCount() const { return int(mRadialAxes.size()); }

    [[nodiscard]] QCPPolarAxisRadialOps<QCPPolarAxisRadial> radialAxis(int index = 0) const;

    [[nodiscard]] QList<QCPPolarAxisRadialOps<QCPPolarAxisRadial>> radialAxes() const;

    [[nodiscard]] QCPPolarGridOps<QCPPolarGrid> grid() const;

    [[nodiscard]] QPointF center() const { return mCenter; }

    [[nodiscard]] double radius() const { return mRadius; }

    [[nodiscard]] double rangeZoomFactor() const { return mRangeZoomFactor; }

    [[nodiscard]] QRegion exactClipRegion() const;

    // Scans the plot's plottables: out of line, QCustomPlot is incomplete here.
    [[nodiscard]] QList<QCPPolarGraphOps<QCPPolarGraph>> graphs() const;

    // non-property methods:
    //! A text item at \a at, in the area's polar system (a QCP::Data is an angle and a radius),
    //! carrying \a text in \a style; the item is clipped to the disc.
    QCPItemTextOps<QCPItemText, void> text(QCP::Position at, const QString& text,
                                           const QCPTextStyle& style = { });
    //! A text at \a at joined to \a target by a connector, each end in its own space.
    QCPItemOps<QCPItemAnnotation, void> annotation(QCP::Position target, QCP::Position at,
                                                   const QString& text,
                                                   const QCPAnnotationOptions& options = { });
    //! The line from \a from to \a to with an arrow head at \a to, each end in its own space.
    QCPItemLineOps<QCPItemLine, void> arrow(QCP::Position from, QCP::Position to,
                                            const QCPArrowOptions& options = { });
    //! A tracer following \a target at \a key, styled by QCPTracerOptions; the target is a
    //! QCPPolarGraph on this area.
    QCPItemTracerOps<QCPItemTracer, void> tracer(const QCPHandle<QCPPlottable>& target, double key);
    QCPItemTracerOps<QCPItemTracer, void> tracer(const QCPHandle<QCPPlottable>& target, double key,
                                                 const QCPTracerOptions& options);

    QCPPolarAxisRadialOps<QCPPolarAxisRadial> addRadialAxis(
        const QCPHandle<QCPPolarAxisRadial>& axis = {});
    void removeRadialAxis(const QCPHandle<QCPPolarAxisRadial>& axis);
    void rescale(bool onlyVisiblePlottables = true);

    void setRangeZoomFactor(double factor);

    // Out of line: QCustomPlot is incomplete here, and clang checks add<T>'s body at its
    // definition.
    [[nodiscard]] bool plotTakesNewParts() const;

    /*! The handle form of a plottable constructor, defined in construct.h beside the axis rect's:
      the plottable belongs to this area and draws through its system, which its angular axis and
      its first radial axis make. \a args are the plottable's constructor arguments.

      A plottable whose requiredCapabilities() this polar system lacks is refused, because a polar
      system provides none.
    */
    template <class T, typename... Args>
        requires std::derived_from<T, QCPPlottable>
    qcp::HandleFor<T> add(Args&&... args);

    /*! The handle form of readding an object that was taken out of another area: it joins this
      area's system. Mirrors QCustomPlot::add(std::unique_ptr<T>).
    */
    template <class T>
        requires std::derived_from<T, QCPPlottable>
    qcp::HandleFor<T> add(std::unique_ptr<T> plottable);

    //! The handle form of an item constructor: built with the item's own arguments, adopted into
    //! this area, clipped to the disc and bound to its polar system. Defined in construct.h.
    template <typename T, typename... Args>
        requires std::derived_from<T, QCPItem>
    qcp::HandleFor<T> add(Args&&... args);

    // reimplemented virtual methods:
    virtual void updateLayout(UpdatePhase phase) override;
    [[nodiscard]] virtual QList<QCPHandle<QCPAxisBase>> allAxes() const override;
    virtual void parentPlotInitialized(QCustomPlot* parentPlot) override;
    virtual void leaveThePlot() override;

signals:
    void rangeZoomFactorChanged(double rangeZoomFactor);
    //! Announces that \a axis has left this area: the contract is QCustomPlot::plottableRemoved's,
    //! with this area as the sender. A polar area announces its own signal rather than reusing
    //! QCPAxisRect::axisRemoved, so that a slot written for a rect's axis keeps its exact type.
    void radialAxisRemoved(QCPPolarAxisRadial* axis);

protected:
    [[nodiscard]] QList<QCPAxisBase*> allAxesRaw() const override;
    //! The system an added plottable draws in, or null after reporting why the area takes none
    //! now. Only add<T> asks: a caller reads the area's axes.
    [[nodiscard]] QCPCoordinateSystem* systemToAddTo();
public:
    //! The disc as an axis ratio: x a fraction of the angular span, y a fraction of the radius.
    [[nodiscard]] QCPRatioTransform ratioTransform() const override;
    //! The disc, clipped as a smooth path rather than a jagged region.
    [[nodiscard]] QPainterPath clipPath() const override;
    [[nodiscard]] bool clipsToPath() const override { return true; }

protected:
    void drawBackgroundBrush(QCPPainter* painter) override;
    void drawBackgroundPixmap(QCPPainter* painter) override;

    // Dirties every layer a change of the axes' ranges moves: the axes and the grid, then what the
    // graphs and their items draw. Mirrors QCPAxisRect::markAffectedLayersDirty.
    void markAffectedLayersDirty(bool invalidate = false) override;
    void markLayoutAppearanceDirty() override;

    // The angular axis and one of the radials; any other pair is refused as misuse.
    [[nodiscard]] QCPCoordinateSystem* createSystem(QCPAxisBase* key, QCPAxisBase* value) override;

protected:
    //! The axes and the grid: the plot's QObject children, which follow the area in and out of a plot.
    QList<QCPLayerable*> ownedLayerables() const;

    // non-property members:
    QCPPolarAxisAngular* mAngularAxis = nullptr;
    QList<QCPPolarAxisRadial*> mRadialAxes;
    QCPPolarGrid* mGrid = nullptr;
    QPointF mCenter;
    double mRadius = 1;
    double mRangeZoomFactor = 0.85;
    bool mDragging = false;
    QCPRange mDragAngularStart;
    QList<QPair<QPointer<QCPPolarAxisRadial>, QCPRange>> mDragRadialStart;
    QCP::AntialiasedElements mAADragBackup, mNotAADragBackup;

    // reimplemented virtual methods:
    // events:
    virtual void mousePressEvent(QMouseEvent* event, const QVariant& details) override;
    virtual void mouseMoveEvent(QMouseEvent* event, const QPointF& startPos) override;
    virtual void mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos) override;
    virtual void wheelEvent(QWheelEvent* event) override;

private:
    Q_DISABLE_COPY_MOVE(QCPPolarArea)

    // The polar graphs raw: rescale() walks them, and graphs() wraps them once.
    QList<QCPPolarGraph*> graphsRaw() const;

    // The teardown path: the destructor unlists the axes it is about to delete.
    bool removeRadialAxisRaw(QCPPolarAxisRadial* axis);
    //! The destructor's own free of one axis: only removeRadialAxisRaw's teardown branch reaches it.
    void freeRadialAxisOnTeardown(QCPPolarAxisRadial* axis);
    //! Takes the axis out without freeing it: retired, out of the list, its systems gone, out of
    //! the area. removeRadialAxis() retires the result.
    [[nodiscard]] std::unique_ptr<QCPPolarAxisRadial> takeRadialAxis(QCPPolarAxisRadial* axis);
    //! Gives the plot the antialiasing a drag forced off; called on leaving and from the destructor.
    void restoreGestureAntialiasing();

    friend class QCustomPlot;
    friend class QCPPolarAxisAngular;
    friend class QCPPolarAxisRadial;
    friend class QCPPolarGrid;
    friend class QCPPolarGraph;
};

// The handle of a polar area: created in the layout by QCustomPlot::add<QCPPolarArea>(row, column).
template <typename T, typename Self>
class QCPPolarAreaOps : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPPolarAreaOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPPolarAreaOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    Ret setBackground(const QBrush& brush)
    {
        return this->apply([&](T& o) { o.setBackground(brush); });
    }

    Ret setBackground(const QPixmap& pixmap)
    {
        return this->apply([&](T& o) { o.setBackground(pixmap); });
    }

    // The handle form of a plottable constructor: the plottable belongs to this area and draws
    // through its system. args are the plottable's constructor arguments, as the area's add.
    template <class Graph, typename... Args>
        requires std::derived_from<Graph, QCPPlottable>
    qcp::HandleFor<Graph> add(Args&&... args)
    {
        QCPPolarArea* const area
            = this->read("no polar area given", "the polar area handle is dead").live();
        if (!area)
            return qcp::HandleFor<Graph> { };
        return area->template add<Graph>(std::forward<Args>(args)...);
    }

    // The handle form of readding an object taken out of another area, as the area's own add.
    template <class Graph>
        requires std::derived_from<Graph, QCPPlottable>
    qcp::HandleFor<Graph> add(std::unique_ptr<Graph> plottable)
    {
        QCPPolarArea* const area
            = this->read("no polar area given", "the polar area handle is dead").live();
        if (!area)
            return qcp::HandleFor<Graph> { };
        return area->template add<Graph>(std::move(plottable));
    }
};

// The handle is complete with only this header included: plot.add<QCPPolarArea>() is usable without
// polargraph.h (the graph's own handle only needs it when a graph is added).
static_assert(
    requires(qcp::HandleFor<QCPPolarArea> handle) { handle.setVisible(true); },
    "the polar area handle must be complete in this header");

#endif // QCP_POLAR_POLAR_AREA_H
