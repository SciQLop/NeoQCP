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

#ifndef QCP_PLOTTABLE_H
#define QCP_PLOTTABLE_H

#include "../handle-fwd.h"
#include <QTimer>
#include <functional>
#include <memory>
#include <optional>
#include <source_location>

#include "../coordinate-system.h"
#include "../drawable.h"
#include "axis/axis.h"
#include "axis/range.h"
#include "fit-options.h"
#include "global.h"
#include "handle-ops.h"
#include "layer.h"
#include "scatterstyle.h"
#include "selection.h"
#include "vector2d.h"

class QCPPainter;
class QCPPlottable;
class QCPSelectionDecoratorOps;
class QCPPlottableGroup;
class QCPPlottableInterface1D;
class QCPPlottableInterface1DOps;
class QKeyEvent;
class QCPLegend;
class QCPAxisRect;
class QCPCoordinateSystem;
class QCPPipelineScheduler;
class QCPDataFeed;

namespace qcp::detail
{
class FeedChannel;
//! Queues \a call for the plottable \a feed names (see post() in data-feed.h). The calling thread
//! never reads that plottable: it may be gone already.
QCP_LIB_DECL void postToPlottable(const QCPDataFeed& feed, std::function<void(QCPPlottable&)> call,
                                  const std::source_location& where);

//! The two rows around a followed key, and how far the key lies between them: 0 on a row.
struct FollowedRows
{
    qsizetype previous = 0;
    qsizetype next = 0;
    double fraction = 0.0;
};

//! The rows of \a data around \a key, and the fraction between them, for a tracer. Behind the
//! ends, or without \a interpolating, both name the nearest row. None when \a data has no rows.
[[nodiscard]] QCP_LIB_DECL std::optional<FollowedRows> followedRows(
    const QCPPlottableInterface1D& data, double key, bool interpolating);
} // namespace qcp::detail

class QCP_LIB_DECL QCPSelectionDecorator
{
    Q_GADGET

public:
    QCPSelectionDecorator();
    virtual ~QCPSelectionDecorator();

    // getters:
    [[nodiscard]] QPen pen() const { return mPen; }

    [[nodiscard]] QBrush brush() const { return mBrush; }

    [[nodiscard]] QCPScatterStyle scatterStyle() const { return mScatterStyle; }

    [[nodiscard]] QCPScatterStyle::ScatterProperties usedScatterProperties() const
    {
        return mUsedScatterProperties;
    }

    //! True once one of the setters was called, even when it was given the default value back.
    [[nodiscard]] bool isStyled() const { return mStyled; }

    // setters:
    void setPen(const QPen& pen);
    void setBrush(const QBrush& brush);
    void setScatterStyle(const QCPScatterStyle& scatterStyle,
                         QCPScatterStyle::ScatterProperties usedProperties
                         = QCPScatterStyle::spPen);
    void setUsedScatterProperties(const QCPScatterStyle::ScatterProperties& properties);

    // non-virtual methods:
    [[nodiscard]] QCPScatterStyle getFinalScatterStyle(const QCPScatterStyle& unselectedStyle) const;

    // introduced virtual methods:
    virtual void copyFrom(const QCPSelectionDecorator* other);
    virtual void drawDecoration(QCPPainter* painter, QCPDataSelection selection);

protected:
    // property members:
    QPen mPen;
    QBrush mBrush;
    QCPScatterStyle mScatterStyle;
    QCPScatterStyle::ScatterProperties mUsedScatterProperties;
    // non-property members:
    QCPPlottable* mPlottable;
    bool mStyled = false;

    // introduced virtual methods:
    [[nodiscard]] virtual bool registerWithPlottable(QCPPlottable* plottable);

private:
    Q_DISABLE_COPY(QCPSelectionDecorator)
    friend class QCPPlottable;
};
Q_DECLARE_METATYPE(QCPSelectionDecorator*)

class QCP_LIB_DECL QCPPlottable : public QCPLayerable, public QCPDrawable
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(bool antialiasedFill READ antialiasedFill WRITE setAntialiasedFill NOTIFY
                   antialiasedFillChanged)
    Q_PROPERTY(bool antialiasedScatters READ antialiasedScatters WRITE setAntialiasedScatters NOTIFY
                   antialiasedScattersChanged)
    Q_PROPERTY(QPen pen READ pen WRITE setPen NOTIFY penChanged)
    Q_PROPERTY(QBrush brush READ brush WRITE setBrush NOTIFY brushChanged)
    Q_PROPERTY(QCPAxis* keyAxis READ keyAxis WRITE setKeyAxisRaw NOTIFY keyAxisChanged)
    Q_PROPERTY(QCPAxis* valueAxis READ valueAxis WRITE setValueAxisRaw NOTIFY valueAxisChanged)
    Q_PROPERTY(
        QCP::SelectionType selectable READ selectable WRITE setSelectable NOTIFY selectableChanged)
    Q_PROPERTY(QCPDataSelection selection READ selection WRITE setSelection NOTIFY selectionChanged)
    Q_PROPERTY(QCPSelectionDecorator* selectionDecorator READ selectionDecoratorRaw WRITE
                   setSelectionDecoratorRaw NOTIFY selectionDecoratorChanged)
    Q_PROPERTY(QCPCoordinateSystem* system READ system WRITE setSystemRaw NOTIFY systemChanged)
    Q_PROPERTY(bool wantsLegend READ wantsLegend WRITE setWantsLegend NOTIFY wantsLegendChanged)
    /// \endcond

public:
    //! A plottable is one of the parts the plot hands out.
    [[nodiscard]] bool isAPlotPart() const override { return true; }
    // The handle QCustomPlot::add<T>() returns for a T that declares no Handle (see QCPPlottableOps).
    template <typename T>
    using OpsFor = QCPPlottableOps<T>;

    //! Constructs a plottable with no axes and no area: it is placed, and bound to a frame, when it
    //! is added to a rect (QCPAxisRect::add<T>()) or to a plot (QCustomPlot::add<T>()).
    explicit QCPPlottable(QCP::Capabilities required = QCP::capRectangular | QCP::capStraightKey);
    virtual ~QCPPlottable() override;

    //! Whether \a system can host a plottable that needs \a required; reports the one misuse when it
    //! cannot. The four 2.x capabilities promise the axis pair, which only a cartesian system has.
    [[nodiscard]] static bool systemAdmits(const QCPCoordinateSystem* system,
                                           QCP::Capabilities required);

    // getters:
    [[nodiscard]] QString name() const { return mName; }

    //! The text the legend shows for this plottable: the name, unless a family shows a key there.
    [[nodiscard]] virtual QString legendText() const { return mName; }

    [[nodiscard]] bool antialiasedFill() const { return mAntialiasedFill; }

    [[nodiscard]] bool antialiasedScatters() const { return mAntialiasedScatters; }

    [[nodiscard]] QPen pen() const { return mPen; }

    [[nodiscard]] QBrush brush() const { return mBrush; }

    //! The place this plottable holds in its area's colour cycle: what cycleColor() starts from.
    //! -1 while it belongs to no area; a plottable that left keeps the index it had.
    [[nodiscard]] int cycleIndex() const { return mCycleIndex; }

    //! The colour the cycle gives this plottable's \a component: the plot's theme cycle from
    //! cycleIndex(), or the default cycle without a plot. A theme change recolours what was drawn
    //! in it.
    [[nodiscard]] QColor cycleColor(int component = 0) const;

    //! How many colours of the cycle this plottable takes: one, or one per component for a line
    //! that draws several columns, or none for a plottable whose colour is its own (a colour map, a
    //! statistical box).
    [[nodiscard]] virtual int cycleSlots() const { return 1; }

    //! The columns an item can follow; 0: none. A line plottable answers one or more, its rows
    //! sorted by a key.
    [[nodiscard]] virtual int followedColumns() const { return 0; }
    //! The point at \a key of \a column, between two rows with \a interpolating, else that of the
    //! nearest row. Empty when the plottable cannot give a point at that key.
    [[nodiscard]] virtual std::optional<QCP::Data> followedPoint(double key, int column,
                                                                 bool interpolating) const;

    //! The frame it is drawn through. The cartesian projections below answer from it: they are null
    //! in any other system.
    [[nodiscard]] QCPHandle<QCPCoordinateSystem> system() const { return mSystem; }

    //! The area whose systems it draws in: null while it has no system.
    // Out of line: a handle of the forward-declared QCPArea needs its complete type.
    [[nodiscard]] QCPHandle<QCPArea> area() const;

    [[nodiscard]] qcp::HandleFor<QCPAxis> keyAxis() const
    {
        return qcp::makeHandle<qcp::HandleFor<QCPAxis>>(mKeyAxis);
    }

    [[nodiscard]] qcp::HandleFor<QCPAxis> valueAxis() const
    {
        return qcp::makeHandle<qcp::HandleFor<QCPAxis>>(mValueAxis);
    }

    //! The system's own key axis, whatever its kind: the projection above on a cartesian system,
    //! the axis a rescale reads on any other. Null without a system.
    [[nodiscard]] QCPHandle<QCPAxisBase> keyAxisBase() const
    {
        return QCPHandle<QCPAxisBase>(mSystem ? mSystem->keyAxis().get() : nullptr);
    }

    //! The system's own value axis, whatever its kind. Null without a system.
    [[nodiscard]] QCPHandle<QCPAxisBase> valueAxisBase() const
    {
        return QCPHandle<QCPAxisBase>(mSystem ? mSystem->valueAxis().get() : nullptr);
    }

    //! Whether a plot's lists hold this plottable (it is not inert).
    [[nodiscard]] bool isRegistered() const { return mRegisteredPlot != nullptr; }

    [[nodiscard]] QCP::SelectionType selectable() const { return mSelectable; }

    [[nodiscard]] bool selected() const { return !mSelection.isEmpty(); }

    [[nodiscard]] QCPDataSelection selection() const { return mSelection; }

    //! The decorator that draws a selection, as a part of this plottable: its setters chain,
    //! and each of them reports one misuse and changes nothing once the plottable is gone.
    [[nodiscard]] QCPSelectionDecoratorOps selectionDecorator() const;

    // setters:
    void setName(const QString& name);
    void setAntialiasedFill(bool enabled);
    void setAntialiasedScatters(bool enabled);
    //! A pen given here is the plottable's own: the cycle leaves its colour alone from now on.
    virtual void setPen(const QPen& pen);
    virtual void setBrush(const QBrush& brush);
    //! Joins \a area's cycle: takes its next index for this plottable and one per component, then
    //! draws in those colours. Called when the plottable is added.
    void joinCycle(QCPArea* area);
    void setKeyAxis(const QCPHandle<QCPAxis>& axis);
    void setValueAxis(const QCPHandle<QCPAxis>& axis);
    //! The primitive the axis setters resolve to: joins \a system, or detaches with an empty one.
    void setSystem(const QCPHandle<QCPCoordinateSystem>& system);
    Q_SLOT void setSelectable(QCP::SelectionType selectable);
    Q_SLOT void setSelection(QCPDataSelection selection);
    void setSelectionDecorator(std::unique_ptr<QCPSelectionDecorator> decorator);

#ifdef QCP_SHIBOKEN_GENERATOR // what a row plottable names of QCPPlottable1D, its base's alias there (plottable1d.h)
    struct Rows { struct const_iterator; };
    template <typename... Arguments>
    void setData(Arguments&&...);
    template <typename... Arguments>
    void addData(Arguments&&...);
#endif

    // introduced virtual methods:
    //! The recording: append what this plottable draws to \a context. Pure: a subclass that
    //! forgot it would otherwise compile and draw nothing; one that draws nothing says so.
    void draw(QCPDrawContext& context) const override = 0;

    //! The flags a system must offer for this plottable to join it. Decided once, at construction:
    //! a class passes its own mask to the constructor instead of overriding this.
    [[nodiscard]] QCP::Capabilities requiredCapabilities() const { return mRequiredCapabilities; }

    //! The layer the plot puts this plottable on when it joins with the default current layer
    //! ("main"): "main", or "maps" for a plottable that fills the area (a colour map), so the lines
    //! added before it stay over it. A current layer the user chose, or a layer set on the
    //! plottable, wins.
    [[nodiscard]] virtual QString defaultLayerName() const { return QStringLiteral("main"); }

    //! What the recording occupies in data coordinates.
    [[nodiscard]] std::optional<QCPDataBox> drawnDataRange() const override;
    //! The pixel distance from \a at to the recording, or none when it missed.
    [[nodiscard]] std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;

    //! The legend icon: the recording fitted to \a icon's rect, unless the class records its own.
    void drawLegendIcon(QCPDrawContext& icon) const override { draw(icon); }

    //! How many times a setter or a data change bumped the content: a reader that cached something
    //! drawn from this plottable tells that it moved without knowing what changed.
    [[nodiscard]] quint64 contentGeneration() const { return mCore.generation(); }

    //! The click path: a click outside the axis rect misses, and a hit hands selectEvent a data
    //! selection covering the whole recording.
    [[nodiscard]] double selectTest(const QPointF& pos, bool onlySelectable,
                      QVariant* details = nullptr) const override;

    //! The 1D data interface, as a part of this plottable: its reads answer a default once
    //! the plottable is gone, and an empty handle means the plottable has no 1D data.
    [[nodiscard]] QCPPlottableInterface1DOps interface1D();

    //! The pixels a pan may shift this plottable's layer by instead of repainting it.
    [[nodiscard]] virtual QPointF stallPixelOffset() const;

    //! The setter rule: a new content generation, then the layer mark the base needs.
    //!
    //! A pan or a zoom never reaches it, so a range change still reuses the recording.
    void update() override;

    // Overlays, tracers and error bars whose drawing follows this plottable's data. A dependent
    // registers when it attaches and unregisters when it detaches; a content change then marks each
    // live one dirty, so a dependent on another layer than this plottable's is repainted too.
    void addDependent(const QCPHandle<QCPLayerable>& dependent);
    void removeDependent(const QCPHandle<QCPLayerable>& dependent);
    //! The plot's scheduler for a plottable that runs a pipeline: null while it is outside a plot
    //! (QCustomPlot::take binds it, QCustomPlot::add(std::unique_ptr) rebinds it).
    void setPipelineScheduler(const QCPHandle<QCPPipelineScheduler>& scheduler);

    // Layers whose content follows this plottable (an overlay drawn above it, say). The axis
    // rect marks them dirty with the plottable's own layer whenever its range changes.
    [[nodiscard]] virtual QList<QCPHandle<QCPLayer>> dependentLayers() const { return {}; }

    // Returns false when draw() would bail out early (e.g. async pipeline
    // hasn't delivered data yet).  Used by setupPaintBuffers to preserve
    // stale buffer content instead of clearing to transparent, while the
    // plottable is busy.
    [[nodiscard]] virtual bool canProduceContent() const { return true; }

    [[nodiscard]] virtual QCPRange getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth) const;
    [[nodiscard]] virtual QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                   const QCPRange& inKeyRange = QCPRange()) const;

    //! The values of this plottable that take no margin on \a side: a fit keeps them on the axis (a
    //! colour map's edges, a bar's baseline). Empty for a curve or a scatter, which has no side its
    //! fit has to touch.
    [[nodiscard]] virtual QVector<double> stickyValues(QCPDrawnSide side) const;

    // non-property methods:
    void coordsToPixels(double key, double value, double& x, double& y) const;
    [[nodiscard]] QPointF coordsToPixels(double key, double value) const;
    void pixelsToCoords(double x, double y, double& key, double& value) const;
    void pixelsToCoords(const QPointF& pixelPos, double& key, double& value) const;
    void rescaleAxes(const QCPFitOptions& options = { }) const;
    void rescaleKeyAxis(const QCPFitOptions& options = { }) const;
    void rescaleValueAxis(const QCPValueFitOptions& options = { }) const;
    void addToLegend(const QCPHandle<QCPLegend>& legend);
    void addToLegend();
    void removeFromLegend(const QCPHandle<QCPLegend>& legend) const;
    void removeFromLegend() const;

    // A grouped plottable has no legend row of its own: its group has one (QCPPlottableGroup).
    //! The group whose members include it; out of line, where QCPPlottableGroup is complete.
    [[nodiscard]] QCPPlottableGroupOps<QCPPlottableGroup> group() const;
    // False keeps the plottable out of the legend, also after it leaves a group.
    [[nodiscard]] bool wantsLegend() const { return mWantsLegend; }
    void setWantsLegend(bool wants);

    // busy indicator
    [[nodiscard]] bool busy() const;
    [[nodiscard]] bool visuallyBusy() const { return mVisuallyBusy; }
    void setBusy(bool busy);

    // Deferred data: a replacement source staged while the displayed one keeps
    // rendering (see QCustomPlot::requestDataSwap). Pending data is busy data.
    // commitPendingData() returns true only when it actually committed a
    // replacement, so QCustomPlot::commitPendingData() can skip the replot
    // when every plottable's pending source was superseded (no-op commit).
    [[nodiscard]] virtual bool hasPendingData() const { return false; }
    [[nodiscard]] virtual bool commitPendingData() { return false; }

    //! An export has laid the plot out and paints next, without an event loop: compute here what a
    //! job would bring too late. True when the plot has to be laid out again for what it changed.
    [[nodiscard]] virtual bool prepareExport() { return false; }

    // per-plottable overrides (std::optional -- nullopt falls through to theme)
    void setBusyIndicatorSymbol(const QString& symbol);
    void resetBusyIndicatorSymbol();
    void setBusyFadeAlpha(qreal alpha);
    void resetBusyFadeAlpha();
    void setBusyShowDelay(std::chrono::milliseconds delay);
    void resetBusyShowDelay();
    void setBusyHideDelay(std::chrono::milliseconds delay);
    void resetBusyHideDelay();

    // effective values (per-plottable override or theme fallback)
    [[nodiscard]] QString effectiveBusyIndicatorSymbol() const;
    [[nodiscard]] qreal effectiveBusyFadeAlpha() const;
    [[nodiscard]] std::chrono::milliseconds effectiveBusyShowDelay() const;
    [[nodiscard]] std::chrono::milliseconds effectiveBusyHideDelay() const;

signals:
    void penChanged(const QPen& pen);
    void selectionChanged();
    void selectableChanged();
    void busyChanged(bool busy);
    void visuallyBusyChanged(bool visuallyBusy);
    void nameChanged(const QString& name);
    void antialiasedFillChanged(bool antialiasedFill);
    void antialiasedScattersChanged(bool antialiasedScatters);
    void brushChanged(const QBrush& brush);
    void keyAxisChanged(QCPAxis* keyAxis);
    void valueAxisChanged(QCPAxis* valueAxis);
    void selectionDecoratorChanged(QCPSelectionDecorator* selectionDecorator);
    void systemChanged(QCPCoordinateSystem* system);
    void wantsLegendChanged(bool wantsLegend);
    //! New data reached the model: one per source install or deferred swap.
    void dataCommitted();

protected:
    //! The keys within the selection tolerance of \a pos: a click further than that from a row misses it.
    //! Asks for a key axis.
    [[nodiscard]] QCPRange keysAround(const QPointF& pos) const;
    //! The key range of \a rows, widened by half \a width on each side (bars, candles, boxes).
    template <typename Rows>
    [[nodiscard]] static QCPRange keyRangeWithWidth(const Rows& rows, double width,
                                                    bool& foundRange, QCP::SignDomain inSignDomain)
    {
        QCPRange range = rows.keyRange(foundRange, inSignDomain);
        if (foundRange)
        {
            if (inSignDomain != QCP::sdPositive || range.lower - width * 0.5 > 0)
                range.lower -= width * 0.5;
            if (inSignDomain != QCP::sdNegative || range.upper + width * 0.5 < 0)
                range.upper += width * 0.5;
        }
        return range;
    }
    //! Sends dataCommitted() through the plot's emission scope.
    void emitDataCommitted();
    //! The frame the handle setter hands over: the system this plottable joins, or null to detach.
    void setSystemRaw(QCPCoordinateSystem* system);
    //! What a family does with the frame, once the base class answered for both ends going away.
    virtual void doSetSystemRaw(QCPCoordinateSystem* system);
    //! Gives the fresh selection decorator a brush of its own without marking it styled.
    void setDefaultSelectedBrush(const QBrush& brush);
    //! What the scheduler handle setter hands over; a plottable without a pipeline ignores it.
    virtual void doSetPipelineScheduler(QCPPipelineScheduler* scheduler) { Q_UNUSED(scheduler) }
    //! Stops the busy debounce, which would otherwise fire on a retired plottable and ask for a
    //! repaint of one that has left the plot (QCPTeardown::retireParts). A family with a pipeline
    //! or a timer of its own overrides this and calls it.
    void retireParts() override;

    //! The channel every feed of this plottable shares, made on first use. Once the plottable is
    //! going away it is closed, and null when no feed was ever made.
    [[nodiscard]] std::shared_ptr<qcp::detail::FeedChannel> feedChannel();
    //! Disconnects every feed of this plottable, for good.
    void closeFeed();
    //! The legend row, per family: a graph adds a group row, intervals their own.
    virtual void doAddToLegend(QCPLegend* legend);
    virtual void doRemoveFromLegend(QCPLegend* legend) const;

    // The axis rect raw, for the per-draw, per-lane and per-bar paths: the public
    // QCPAxis::axisRect() hands out a handle. Defined in plottable.cpp, where QCPAxisRect is
    // complete.
    [[nodiscard]] static QCPAxisRect* axisRectOf(const QCPAxis* axis);

    //! The 2.x axis pair raw, for the per-point and per-bar paths: the cartesian system's
    //! projection, the unresolved pair while there is no system, null in any other system.
    [[nodiscard]] QCPAxis* keyAxisRaw() const { return mKeyAxis.get(); }
    [[nodiscard]] QCPAxis* valueAxisRaw() const { return mValueAxis.get(); }
    //! The legend its row belongs in: the one of its axis rect (QCPAxisRect::addLegend), or the plot's.
    [[nodiscard]] QCPLegend* homeLegend() const;
    //! The frame raw, for the per-object view builder.
    [[nodiscard]] QCPCoordinateSystem* systemRaw() const { return mSystem.get(); }

    //! The 1D data interface raw: the per-data paths read it once instead of building a
    //! handle per point. The public interface1D() wraps it.
    [[nodiscard]] virtual QCPPlottableInterface1D* doInterface1D() { return nullptr; }

    //! The layers whose content follows this plottable, raw: the axis rect marks them with the
    //! plottable's own layer. The default converts dependentLayers(), so a subclass that answers it
    //! is still honoured.
    [[nodiscard]] virtual QList<QCPLayer*> dependentLayersRaw() const;

    //! Called after setSystem, once the plottable has joined (or left) the plot's lists: the hook
    //! through which a subclass wires itself to the frame it is drawn in. Not called by the
    //! constructor, which places the object nowhere.
    virtual void systemDidChange() { }
    //! Called when a plot takes this plottable out, which clears the frame without systemDidChange:
    //! a subclass drops what it connected to that plot.
    virtual void didLeavePlot() { }
    //! Called before setSystem adopts \a next: a plottable that ties itself to others (a stack, a
    //! group) unties itself unless \a next keeps it in the same area, while the old system is still
    //! the one it is drawn in.
    virtual void systemWillChange(QCPCoordinateSystem*) {}
    //! stickyValues() for a plottable whose whole data range is sticky on \a side: its two ends,
    //! or empty when it has none.
    [[nodiscard]] QVector<double> stickyDataRange(QCPDrawnSide side) const;
    //! Takes \a count colours from the area's cycle when the plottable grows a component: the
    //! counter only moves forward, so a removed component's colour is not handed out again.
    void reserveCycleSlots(int count);
    // The cycle offset a column that arrives now takes: the area's next index, so a plottable added
    // between this one and its data never shares its colour.
    [[nodiscard]] int takeCycleOffset();
    //! What a plottable with columns of its own renumbers when it joins an area: their offsets.
    virtual void cycleJoined() { }
    //! Re-reads the cycle after a theme change: the components (and the pen, when it is the
    //! cycle's) take their colours again. An explicit pen or brush is left alone.
    virtual void cycleColorsChanged() {}

    //! Stores the selection setSelection() was given, already fitted to the selectable type.
    //! Returns whether anything changed. A plottable whose selection lives in parts (a graph's
    //! components) hands it to them.
    [[nodiscard]] virtual bool assignSelection(const QCPDataSelection& selection);

    // property members:
    QString mName;
    bool mAntialiasedFill, mAntialiasedScatters;
    QPen mPen;
    QBrush mBrush;
    QCPHandle<QCPCoordinateSystem> mSystem;
    //! What a frame must offer for this plottable to join it: set by the constructor it was built
    //! with, never afterwards.
    QCP::Capabilities mRequiredCapabilities;
    QCP::SelectionType mSelectable;
    QCPDataSelection mSelection;
    QCPSelectionDecorator* mSelectionDecorator;

    // reimplemented virtual methods:
    [[nodiscard]] virtual QRect clipRect() const override;
    //! Replays the recording. Final: a plottable draws through draw(QCPDrawContext&).
    void draw(QCPPainter* painter) final;
    [[nodiscard]] virtual QCP::Interaction selectionCategory() const override;
    void applyDefaultAntialiasingHint(QCPPainter* painter) const override;
    // events:
    virtual void selectEvent(QMouseEvent* event, bool additive, const QVariant& details,
                             bool* selectionStateChanged) override;
    virtual void deselectEvent(bool* selectionStateChanged) override;

    // introduced virtual methods:
    //! Replays the icon recording. Final, so that a 2.x override fails to compile instead of being
    //! hidden: a plottable draws its icon through drawLegendIcon(QCPDrawContext&).
    virtual void drawLegendIcon(QCPPainter* painter, const QRectF& rect) const final;
    //! Every legend of the plot, wherever it sits in the layout.
    [[nodiscard]] QList<QCPLegend*> legendsRaw() const;
    //! The legend rows that show this plottable draw again: what they show changed.
    void markLegendRows() const;
    //! Whether the legend icon is drawn with antialiasing. A candle icon looks better without.
    [[nodiscard]] virtual bool legendIconAntialiased() const { return true; }

    //! What the core reads from this plottable this frame.
    [[nodiscard]] QCPDrawnView view() const;

    //! The recording, its keys and its caches.
    mutable QCPDrawnCore mCore;

    //! Marks every live dependent dirty, and forgets the ones that died without unregistering.
    void markDependentsDirty();
    void updateMovedDependents();

    // busy indicator
    virtual bool pipelineBusy() const { return false; }
    void updateEffectiveBusy();

    //! Called before each replot, after the beforeReplot slots, and before each export: a plottable
    //! whose data is edited piece by piece takes all the edits in at once here.
    virtual void takeEdits() { }

    // non-virtual methods:
    bool legendAllowed() const { return mWantsLegend && !mGroup; }

    //! Virtual: a plottable whose other properties read the selection signals them too.
    virtual void emitSelectionChanged();
    //! False, and one misuse the first time, while the key or value axis is gone.
    [[nodiscard]] bool drawableAxes() const;
    void dropSystem();
    void leavePlotOnDestruction();

private:
    Q_DISABLE_COPY_MOVE(QCPPlottable)

    //! The Q_PROPERTY spellings: the meta-object hands a pointer, the setter takes a handle.
    void setKeyAxisRaw(QCPAxis* axis) { setKeyAxis(QCPHandle<QCPAxis>(axis)); }
    void setValueAxisRaw(QCPAxis* axis) { setValueAxis(QCPHandle<QCPAxis>(axis)); }

    //! The installed decorator, null when none is: what the property answers, the handle being a
    //! part handle and a property unable to hold one.
    [[nodiscard]] QCPSelectionDecorator* selectionDecoratorRaw() const { return mSelectionDecorator; }
    //! The property's spelling: the decorator it hands over becomes the plottable's.
    void setSelectionDecoratorRaw(QCPSelectionDecorator* decorator)
    {
        setSelectionDecorator(std::unique_ptr<QCPSelectionDecorator>(decorator));
    }

    // The bars group reads the projection raw, once per bar; a layer does so per plottable.
    friend class QCPBarsGroup;
    friend class QCPLayer;
    // The areas select and mark their systems' plottables without a handle per plottable per pass.
    friend class QCPAxisRect;
    friend class QCPPolarArea;
    friend class QCPCoordinateSystem;

    QCPPlottableGroup* mGroup = nullptr; // set and cleared by the group
    QPointer<QCustomPlot> mRegisteredPlot; // the plot whose lists hold this one; null when inert
    // The 2.x axis pair, cached so that no per-point path casts the system's axes. With a cartesian
    // system it is that system's projection; with no system it is the unresolved pair (a half-set
    // pair keeps the axis it was given); null in any other system. Written only by the
    // constructors, setSystem, resolveAxes and forgetSystem. setSystem(nullptr) clears it only when
    // it drops a system: on a plottable that has none it returns early, and a half-set pair stays.
    QCPHandle<QCPAxis> mKeyAxis, mValueAxis;
    bool mWantsLegend = true;
    int mCycleIndex = -1; // set by joinCycle
    int mCycleSlots = 1; // how many colours it took: the area's counter moved that far
    bool mRowOnLeave = false; // while grouped: get a legend row back on leaving
    //! Something new to draw is on its way.
    [[nodiscard]] bool awaitsContent() const { return mExternalBusy || pipelineBusy() || hasPendingData(); }
    bool mExternalBusy = false;
    bool mVisuallyBusy = false;
    bool mEffectiveBusy = false;
    mutable bool mReportedLostAxis = false; // one misuse per loss, not one per replot
    QTimer mBusyDebounceTimer;
    std::shared_ptr<qcp::detail::FeedChannel> mFeedChannel;
    QList<QPointer<QCPLayerable>> mDependents;

    std::optional<QString> mBusyIndicatorSymbol;
    std::optional<qreal> mBusyFadeAlpha;
    std::optional<std::chrono::milliseconds> mBusyShowDelay;
    std::optional<std::chrono::milliseconds> mBusyHideDelay;

    void onDebounceTimeout();
    //! Puts the cycle's colour on mPen and on the components (through cycleColorsChanged()), then
    //! repaints.
    void applyCycleColors();
    //! The axis setters' shared body: the system of that pair, or an inert plottable.
    void resolveAxes(QCPAxis* key, QCPAxis* value);
    void axesMoved(const QCPAxis* key, const QCPAxis* value);
    //! A plot that takes this plottable back clears its frame without the setSystem side effects.
    void forgetSystem()
    {
        mSystem = nullptr;
        mKeyAxis = nullptr;
        mValueAxis = nullptr;
    }

    //! Takes its row, and its group's, from \a before to the legend it belongs in now.
    void moveRow(QCPLegend* before);
    QPointer<QCPLegend> mRowLegend; // where its row went last: a dying plottable can ask its axis rect no more

    friend class QCustomPlot;
    friend class QCPSelectionDecorator;
    friend class QCPArea; // its pen and brush are part of what a plottable draws
    friend class QCPLayer; // draw() skips a plottable without drawableAxes()
    friend class QCPAxis;
    friend class QCPAxisBase; // its raw plottable list is the plot's, in the plot's order
    friend class QCPErrorBars; // its per-point paths read the interface raw
    friend class QCPPlottableLegendItem;
    friend class QCPPlottableGroup;
    friend class QCPPlottableGroupLegendItem;
    friend QCP_LIB_DECL QCPDrawnView qcpDrawnViewOf(const QCPPlottable& plottable, QRect clip);
};

namespace qcp::ops
{
// Checked setters behind the handles: each refuses a bad value with one misuse and keeps the old.
QCP_LIB_DECL void setAxes(QCPPlottable& plottable, const QCPHandle<QCPAxis>& keyAxis,
                          const QCPHandle<QCPAxis>& valueAxis);
QCP_LIB_DECL void setAxes(QCPPlottable& plottable, QCPAxis::AxisType keyType,
                          QCPAxis::AxisType valueType);
QCP_LIB_DECL void setAxisRect(QCPPlottable& plottable, const QCPHandle<QCPAxisRect>& rect);
} // namespace qcp::ops

/*!
  The fluent handle of a plottable: what QCustomPlot::add<T>() returns. On a dead handle each
  setter reports one misuse and changes nothing. Otherwise it marks the plottable dirty (one repaint
  per event-loop turn, however long the chain). Either way it returns the handle by value, so a
  chain never holds a reference to a temporary.

  Contract for a plottable subclass T:
  - give T a constructor that takes what add<T>() is called with, its data or nothing: add<T>()
    builds T without axes and then joins it to the axes of the plot or rect;
  - declare a nested \c Handle only to add setters:
    \code
    class Handle : public QCPGraphOps<MyGraph, Handle>
    {
    public:
        Handle setTag(int t) { return apply([t](MyGraph& g) { g.setTag(t); }); }
    };
    \endcode
    Without one, add<T>() returns T::OpsFor<T>, the handle of the nearest base family. A subclass
    meant to be subclassed again writes its setters once as a template taking (T, Self) and
    declares \c OpsFor, like QCPGraphOps and QCPGraph do;
  - Self is the complete, most-derived handle type (checked at compile time), and a Handle is
    default-constructible: add<T>() builds it so;
  - a plottable setter exposed through ops emits its signals as its last statement. apply()
    re-checks the object after the setter returns, but cannot protect the setter's own body from
    a slot that deletes the object.
*/
template <typename T, typename Self>
class QCPPlottableOps : public QCPLayerableOps<T, qcp::OpsRet<Self, QCPPlottableOps<T>>>
{
    using Base = QCPLayerableOps<T, qcp::OpsRet<Self, QCPPlottableOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setName(const QString& name)
    {
        return this->apply([&](T& p) { p.setName(name); });
    }
    Ret setPen(const QPen& pen)
    {
        return this->apply([&](T& p) { p.setPen(pen); });
    }
    Ret setBrush(const QBrush& brush)
    {
        return this->apply([&](T& p) { p.setBrush(brush); });
    }
    //! Chains \ref QCPPlottable::setSelectable.
    //! Chains \ref QCPLine::setPenWidth, on a plottable that draws lines.
    Ret setPenWidth(QCP::PixelLength width)
        requires requires(T& p, QCP::PixelLength w) { p.setPenWidth(w); }
    {
        return this->apply([&](T& p) { p.setPenWidth(width); });
    }
    Ret setSelectable(QCP::SelectionType selectable)
    {
        return this->apply([&](T& p) { p.setSelectable(selectable); });
    }
    // By role, on the plottable's current axis rect: survives the axes being replaced.
    Ret setAxes(QCPAxis::AxisType keyType, QCPAxis::AxisType valueType)
    {
        return this->apply([&](T& p) { qcp::ops::setAxes(p, keyType, valueType); });
    }
    // Moves to the rect's bottom and left axes.
    Ret setAxisRect(const QCPHandle<QCPAxisRect>& rect)
    {
        return this->apply([&](T& p) { qcp::ops::setAxisRect(p, rect); });
    }
    // Escape hatch while raw axis getters exist; goes away with them.
    Ret setAxes(const QCPHandle<QCPAxis>& keyAxis, const QCPHandle<QCPAxis>& valueAxis)
    {
        return this->apply([&](T& p) { qcp::ops::setAxes(p, keyAxis, valueAxis); });
    }
    Ret setAntialiasedFill(bool enabled)
    {
        return this->apply([&](T& o) { o.setAntialiasedFill(enabled); });
    }
    Ret setAntialiasedScatters(bool enabled)
    {
        return this->apply([&](T& o) { o.setAntialiasedScatters(enabled); });
    }
    Ret setKeyAxis(const QCPHandle<QCPAxis>& axis)
    {
        return this->apply([&](T& o) { o.setKeyAxis(axis); });
    }
    Ret setValueAxis(const QCPHandle<QCPAxis>& axis)
    {
        return this->apply([&](T& o) { o.setValueAxis(axis); });
    }
    Ret setSystem(const QCPHandle<QCPCoordinateSystem>& system)
    {
        return this->apply([&](T& o) { o.setSystem(system); });
    }
    Ret setSelection(QCPDataSelection selection)
    {
        return this->apply([&](T& o) { o.setSelection(selection); });
    }
    Ret setWantsLegend(bool wants)
    {
        return this->apply([&](T& o) { o.setWantsLegend(wants); });
    }
    Ret rescaleAxes(const QCPFitOptions& options = { })
    {
        return this->apply([&](T& p) { p.rescaleAxes(options); });
    }
    Ret rescaleKeyAxis(const QCPFitOptions& options = { })
    {
        return this->apply([&](T& p) { p.rescaleKeyAxis(options); });
    }
    Ret rescaleValueAxis(const QCPValueFitOptions& options = { })
    {
        return this->apply([&](T& p) { p.rescaleValueAxis(options); });
    }
    //! Chains \ref QCPColorMapped::rescaleDataRange, on a plottable that maps values to colours.
    Ret rescaleDataRange()
        requires requires(T& p) { p.rescaleDataRange(); }
    {
        return this->apply([&](T& p) { p.rescaleDataRange(); });
    }
    // The data calls of a plottable that has them, with the arguments of its own.
    template <typename... Arguments>
    Ret addData(Arguments&&... arguments)
        requires requires(T& p) { p.addData(std::forward<Arguments>(arguments)...); }
    {
        return this->apply([&](T& p) { p.addData(std::forward<Arguments>(arguments)...); });
    }
    template <typename... Arguments>
    Ret viewData(Arguments&&... arguments)
        requires requires(T& p) { p.viewData(std::forward<Arguments>(arguments)...); }
    {
        return this->apply([&](T& p) { p.viewData(std::forward<Arguments>(arguments)...); });
    }
    Ret removeDataBefore(double sortKey)
        requires requires(T& p) { p.removeDataBefore(sortKey); }
    {
        return this->apply([&](T& p) { p.removeDataBefore(sortKey); });
    }
    Ret removeDataAfter(double sortKey)
        requires requires(T& p) { p.removeDataAfter(sortKey); }
    {
        return this->apply([&](T& p) { p.removeDataAfter(sortKey); });
    }
    Ret removeData(double from, double to)
        requires requires(T& p) { p.removeData(from, to); }
    {
        return this->apply([&](T& p) { p.removeData(from, to); });
    }
    Ret setBusy(bool busy)
    {
        return this->apply([&](T& o) { o.setBusy(busy); });
    }
    Ret setBusyIndicatorSymbol(const QString& symbol)
    {
        return this->apply([&](T& o) { o.setBusyIndicatorSymbol(symbol); });
    }
    Ret setBusyFadeAlpha(qreal alpha)
    {
        return this->apply([&](T& o) { o.setBusyFadeAlpha(alpha); });
    }
    Ret setBusyShowDelay(std::chrono::milliseconds delay)
    {
        return this->apply([&](T& o) { o.setBusyShowDelay(delay); });
    }
    Ret setBusyHideDelay(std::chrono::milliseconds delay)
    {
        return this->apply([&](T& o) { o.setBusyHideDelay(delay); });
    }
};

/*!
  The handle of a plottable's selection decorator. The setters chain; each one is a misuse report and
  no change once the plottable is gone, and the reads answer a default there.
*/
class QCPSelectionDecoratorOps : public QCPPartHandle<QCPPlottable, QCPSelectionDecorator>
{
public:
    using Base = QCPPartHandle<QCPPlottable, QCPSelectionDecorator>;
    using Base::Base;

    [[nodiscard]] QPen pen() const
    {
        return this->read(QPen(), [](const QCPSelectionDecorator& d) { return d.pen(); });
    }
    [[nodiscard]] QBrush brush() const
    {
        return this->read(QBrush(),
                          [](const QCPSelectionDecorator& d) { return d.brush(); });
    }
    [[nodiscard]] QCPScatterStyle scatterStyle() const
    {
        return this->read(QCPScatterStyle(),
                          [](const QCPSelectionDecorator& d) { return d.scatterStyle(); });
    }
    [[nodiscard]] QCPScatterStyle::ScatterProperties usedScatterProperties() const
    {
        return this->read(QCPScatterStyle::ScatterProperties(),
                          [](const QCPSelectionDecorator& d) { return d.usedScatterProperties(); });
    }
    [[nodiscard]] QCPScatterStyle finalScatterStyle(const QCPScatterStyle& unselected) const
    {
        return this->read(QCPScatterStyle(), [&](const QCPSelectionDecorator& d)
                          { return d.getFinalScatterStyle(unselected); });
    }
    [[nodiscard]] bool isStyled() const
    {
        return this->read(false,
                          [](const QCPSelectionDecorator& d) { return d.isStyled(); });
    }

    QCPSelectionDecoratorOps setPen(const QPen& pen)
    {
        this->change([&](QCPSelectionDecorator& d) { d.setPen(pen); });
        return *this;
    }
    QCPSelectionDecoratorOps setBrush(const QBrush& brush)
    {
        this->change([&](QCPSelectionDecorator& d) { d.setBrush(brush); });
        return *this;
    }
    QCPSelectionDecoratorOps setScatterStyle(
        const QCPScatterStyle& scatterStyle,
        QCPScatterStyle::ScatterProperties usedProperties = QCPScatterStyle::spPen)
    {
        this->change([&](QCPSelectionDecorator& d) { d.setScatterStyle(scatterStyle, usedProperties); });
        return *this;
    }
    QCPSelectionDecoratorOps setUsedScatterProperties(
        const QCPScatterStyle::ScatterProperties& properties)
    {
        this->change([&](QCPSelectionDecorator& d) { d.setUsedScatterProperties(properties); });
        return *this;
    }
};

namespace qcp
{
//! The data index a hit's \a details name: the start of a selection, or the "dataIndex" of the point
//! map a graph answers with. Nothing for details that name no point.
inline std::optional<qsizetype> hitDataIndex(const QVariant& details)
{
    if (details.metaType() == QMetaType::fromType<QCPDataSelection>())
    {
        const auto selection = details.value<QCPDataSelection>();
        return selection.isEmpty() ? std::nullopt : std::optional(selection.dataRange(0).begin());
    }
    const QVariantMap point = details.toMap();
    if (const auto it = point.constFind(QStringLiteral("dataIndex")); it != point.constEnd())
        return it->toLongLong();
    return std::nullopt;
}

//! The selection a hit's \a details ask for: a plain selection, or the "selection" a part-only hit
//! carries beside its part. Empty when the details name no selection at all.
[[nodiscard]] inline QCPDataSelection hitSelection(const QVariant& details)
{
    if (details.metaType() == QMetaType::fromType<QCPDataSelection>())
        return details.value<QCPDataSelection>();
    return details.toMap().value(QStringLiteral("selection")).value<QCPDataSelection>();
}
} // namespace qcp

#endif // QCP_PLOTTABLE_H
