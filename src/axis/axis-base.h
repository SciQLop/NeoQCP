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

#ifndef QCP_AXIS_AXISBASE_H
#define QCP_AXIS_AXISBASE_H

#include "../fit-options.h"
#include "../global.h"
#include "../layer.h"
#include "axisticker.h"
#include "range.h"
#include "scale.h"
#include <QList>
#include <QPointer>
#include <QSharedPointer>
#include <functional>
#include <memory>
#include <optional>

class QCPPlottable;
class QCPArea;
class QCPAxisBase;
struct QCPAxisLink;

namespace qcp::detail
{
struct Internals;
// Where a range that reaches the axis came from:
enum class RangeOrigin
{
    //! The program asked for it, through one of the public setters. If the axis cannot show
    //! it, the refusal is reported and autoscale stops.
    Asked,
    //! The mouse, the wheel or a gesture. If the axis cannot show it, the refusal is silent and autoscale stops.
    //! QCustomPlot::resetView() goes back to before the first of them.
    Derived,
    //! A fit the plottable or the graph ran. As Derived, but it is the program that asked.
    Fitted,
    //! The replot's fit. If the axis cannot show it, the refusal is silent and the axis
    //! keeps following.
    Followed
};

// The entries the paths that derive a range (the mouse, the wheel, a gesture, a fit) take instead
// of the public setters: a refusal there stays silent. Defined in axis-base.cpp.
QCP_LIB_DECL void commitRange(QCPAxisBase& axis, const QCPRange& range, RangeOrigin origin);
QCP_LIB_DECL void scaleRange(QCPAxisBase& axis, double factor, double center);
} // namespace qcp::detail

//! The mapping a link applies to the source axis' coordinates.
using QCPAxisFunction = std::function<double(double)>;

/*! \brief The range model, the ticks and the selectable parts an axis of any kind shares.

  A cartesian axis, the angular axis of a polar plot and its radial axes all show a range, pick tick
  positions with a ticker, carry selectable parts and may follow another axis through a link. That
  is what this class holds; each subclass adds the geometry of its own kind (a side of an axis rect,
  a circle, a spoke) and its own label formatting.

  The one place a range is written is applyRange, reached through commitRange: a range change
  dirties the layers that depend on the axis, refreshes the axes linked to it, then emits \ref
  rangeChanged. A subclass hooks its own dirty marking in by overriding rangeDidChange.
*/
class QCP_LIB_DECL QCPAxisBase : public QCPLayerable
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCPScale scale READ scale WRITE setScale NOTIFY scaleChanged)
    Q_PROPERTY(QCPRange range READ range WRITE setRange NOTIFY rangeChanged)
    Q_PROPERTY(
        bool rangeReversed READ rangeReversed WRITE setRangeReversed NOTIFY rangeReversedChanged)
    Q_PROPERTY(
        QSharedPointer<QCPAxisTicker> ticker READ ticker WRITE setTicker NOTIFY tickerChanged)
    Q_PROPERTY(SelectableParts selectedParts READ selectedParts WRITE setSelectedParts NOTIFY
                   selectionChanged)
    Q_PROPERTY(SelectableParts selectableParts READ selectableParts WRITE setSelectableParts NOTIFY
                   selectableChanged)
    Q_PROPERTY(bool rangeDraggable READ rangeDraggable WRITE setRangeDraggable NOTIFY
                   rangeDraggableChanged)
    Q_PROPERTY(
        bool rangeZoomable READ rangeZoomable WRITE setRangeZoomable NOTIFY rangeZoomableChanged)
    Q_PROPERTY(
        double rescaleMargin READ rescaleMargin WRITE setRescaleMargin NOTIFY
            rescaleMarginChanged)
    Q_PROPERTY(bool autoscale READ autoscale WRITE setAutoscale NOTIFY autoscaleChanged)
    /// \endcond

protected:
    // Re-declared pure virtuals (semantics unchanged, same access as QCPLayerable's): the Python
    // bindings stub them via type-system removals, which can only match declarations in this
    // class's own scope.
    virtual void applyDefaultAntialiasingHint(QCPPainter* painter) const override = 0;
    virtual void draw(QCPPainter* painter) override = 0;

public:
    //! An axis is one of the parts the plot hands out.
    [[nodiscard]] bool isAPlotPart() const override { return true; }
    /*!
      Defines the selectable parts of an axis.
      \see setSelectableParts, setSelectedParts
    */
    enum SelectablePart
    {
        spNone = 0 ///< None of the selectable parts
        ,
        spAxis = 0x001 ///< The axis backbone and tick marks
        ,
        spTickLabels = 0x002 ///< Tick labels (numbers) of this axis (as a whole, not individually)
        ,
        spAxisLabel = 0x004 ///< The axis label
    };
    Q_ENUM(SelectablePart)
    Q_DECLARE_FLAGS(SelectableParts, SelectablePart)
    Q_FLAG(SelectableParts)

    // The area the axis is drawn in, which is also its layerable parent, and the direction a
    // cartesian axis maps its range along (the polar axes leave it horizontal and unused).
    explicit QCPAxisBase(QCPArea* area, Qt::Orientation orientation = Qt::Horizontal);
    virtual ~QCPAxisBase() override;

    // getters:
    [[nodiscard]] const QCPScale& scale() const { return mScale; }

    [[nodiscard]] QCPRange range() const { return mRange; }

    [[nodiscard]] bool rangeReversed() const { return mRangeReversed; }

    //! Whether a drag in the area moves this axis, when the area allows range dragging.
    [[nodiscard]] bool rangeDraggable() const { return mRangeDraggable; }

    //! Whether a wheel zoom in the area scales this axis, when the area allows range zooming.
    [[nodiscard]] bool rangeZoomable() const { return mRangeZoomable; }

    //! The fraction of a fitted span left blank on each side by rescale(), 0.05 by default.
    [[nodiscard]] double rescaleMargin() const { return mRescaleMargin; }

    //! Whether this axis fits its range to its data on every replot, true in a new 3.0 axis.
    [[nodiscard]] bool autoscale() const;

    [[nodiscard]] QSharedPointer<QCPAxisTicker> ticker() const { return mTicker; }

    [[nodiscard]] QVector<double> tickVector() const { return mTickVector; }

    [[nodiscard]] QVector<double> subTickVector() const { return mSubTickVector; }

    [[nodiscard]] QVector<QString> tickVectorLabels() const { return mTickVectorLabels; }

    [[nodiscard]] SelectableParts selectedParts() const { return mSelectedParts; }

    [[nodiscard]] SelectableParts selectableParts() const { return mSelectableParts; }

    [[nodiscard]] bool selected() const { return mSelectedParts != spNone; }

    [[nodiscard]] QCP::SelectionType selectable() const
    {
        return mSelectableParts != spNone ? QCP::stWhole : QCP::stNone;
    }

    // Where a range that reaches commitRange() came from:
    using RangeOrigin = qcp::detail::RangeOrigin;

    // setters:
    Q_SLOT void setScale(const QCPScale& scale);
    Q_SLOT void setRange(const QCPRange& range);
    void setRange(double lower, double upper);
    void setRange(double position, double size, Qt::AlignmentFlag alignment);
    void setRangeLower(double lower);
    void setRangeUpper(double upper);
    void setRangeReversed(bool reversed);
    void setRescaleMargin(double fraction);
    void setAutoscale(bool enabled);
    void setRangeDraggable(bool draggable);
    void setRangeZoomable(bool zoomable);
    void setTicker(QSharedPointer<QCPAxisTicker> ticker);
    Q_SLOT void setSelectableParts(const QCPAxisBase::SelectableParts& selectableParts);
    Q_SLOT void setSelectedParts(const QCPAxisBase::SelectableParts& selectedParts);

    // reimplemented virtual methods:
    [[nodiscard]] virtual double selectTest(const QPointF& pos, bool onlySelectable,
                              QVariant* details = nullptr) const override;
    [[nodiscard]] virtual QCP::Interaction selectionCategory() const override;

    // non-property methods:
    Q_INVOKABLE void moveRange(double diff);
    Q_INVOKABLE void scaleRange(double factor);
    void scaleRange(double factor, double center);

    // Changes the range so what the plottables of the systems using this axis draw is visible:
    // their data ranges, in this axis' own dimension, widened by rescaleMargin() on each side.
    // Axes sharing a range through identity links fit the union of all their data, set on the
    // source once, so the margin is the source's.
    Q_INVOKABLE void rescale(const QCPRescaleOptions& options = { });
    //! The margin of the axis that receives a fit through this one: an identity follower's source,
    //! this axis otherwise.
    [[nodiscard]] double receivingMargin() const;
    //! Whether this axis follows a source through a link with no functions: the two show the same
    //! range in the same units.
    [[nodiscard]] bool isIdentityFollower() const;
    //! The axes following this one through links with no functions.
    [[nodiscard]] QList<QCPHandle<QCPAxisBase>> identityFollowers() const;
    //! Every axis following this one, through functions or not.
    [[nodiscard]] QList<QCPHandle<QCPAxisBase>> linkedFollowers() const;
    //! The plottables of every system that maps through this axis, in the plot's own order.
    [[nodiscard]] virtual QList<QCPPlottableOps<QCPPlottable>> plottables() const;

    // A link makes this axis follow source: its range is forward(source's range), and a range set
    // here is written back through the inverse. Only cartesian axes may take part.
    void linkTo(const QCPHandle<QCPAxisBase>& source, QCPAxisFunction forward = { },
                QCPAxisFunction inverse = { });
    Q_INVOKABLE void unlink();
    [[nodiscard]] QCPHandle<QCPAxisBase> linkSource() const;

    [[nodiscard]] std::shared_ptr<const QCPAxisLink> link() const { return mLink; }

    [[nodiscard]] QCPHandle<QCPAxisBase> moveTarget() const;

    // The area this axis is drawn in.
    [[nodiscard]] QCPHandle<QCPArea> area() const;

    // The part of this axis at pos, spNone where there is none. Public as in 2.x, where hover
    // cursors and context menus call it directly.
    [[nodiscard]] virtual SelectablePart getPartAt(const QPointF& pos) const = 0;

signals:
    void rangeChanged(const QCPRange& newRange, const QCPRange& oldRange);
    void scaleChanged(const QCPScale& scale);
    void selectionChanged();
    void selectableChanged();
    void rangeReversedChanged(bool rangeReversed);
    void tickerChanged(const QSharedPointer<QCPAxisTicker>& ticker);
    void rangeDraggableChanged(bool rangeDraggable);
    void rangeZoomableChanged(bool rangeZoomable);
    void rescaleMarginChanged(double rescaleMargin);
    void autoscaleChanged(bool autoscale);

protected:
    // The hot members sit together, first among this class's: a coordToPixel call reads where the
    // axis draws, its range and direction, the link flag and the scale kind. For a cartesian axis
    // the area is its rect, whose geometry turns the fraction into a pixel, so both live here
    // rather than in QCPAxis; the polar area answers for the polar axes. GCC 16 puts mArea at
    // +0x40, mRange at +0x48, mRangeReversed at +0x58, mLinked at +0x59, mScaleKind at +0x5c and
    // mOrientation at +0x60: 36 bytes, one cache line of the four a call used to touch.
    QCPArea* mArea;
    QCPRange mRange;
    bool mRangeReversed;
    // Set by a link: the flag is what the hot mapping path reads, the shared_ptr lives further
    // down.
    bool mLinked = false;
    bool mRangeDraggable = true;
    bool mRangeZoomable = true;
    // The one byte a mapping needs: setScale is the only writer of it and of mScale, so the two
    // never disagree. The parameters themselves sit outside this block, where nothing hot reads
    // them.
    QCPScale::Kind mScaleKind = QCPScale::Kind::Linear;
    Qt::Orientation mOrientation;

    // The scale in full, parameters included.
    QCPScale mScale;

    // property members:
    SelectableParts mSelectableParts, mSelectedParts;
    //! rescaleMargin(): the fraction of a fitted span left blank on each side.
    double mRescaleMargin = 0.05;
    //! autoscale(): whether the replot fits the range to the data, set off by the first range set.
    bool mAutoscale = true;
    //! What the axis showed before the mouse moved it: where resetView() goes back to.
    struct Home
    {
        QCPRange range;
        bool autoscale = false;
    };
    std::optional<Home> mHome;
    //! \internal Undoes what the mouse did since the program last set or fitted the range.
    void goHome();

    // non-property members:
    QSharedPointer<QCPAxisTicker> mTicker;
    QVector<double> mTickVector;
    QVector<QString> mTickVectorLabels;
    QVector<double> mSubTickVector;
    //! How many connections listen to rangeChanged: asked on every range set of a drag or a pan.
    int mRangeListeners = 0;
    std::shared_ptr<const QCPAxisLink> mLink;
    QList<QPointer<QCPAxisBase>> mLinkedAxes;
    // The last fit's stamp, whether one ran, and whether setAutoscale(true) asked for one: the three
    // that keep a replot from walking data nothing moved.
    quint64 mFitStamp = 0;
    bool mFitted = false;
    bool mFitRequested = true;
    int mFitCount = 0; // how many replots have fitted this axis

    // reimplemented virtual methods:
    virtual void selectEvent(QMouseEvent* event, bool additive, const QVariant& details,
                             bool* selectionStateChanged) override;
    virtual void deselectEvent(bool* selectionStateChanged) override;

    // Every range setter ends here, after the range was stored: a subclass marks the layers that
    // draw the axis dirty, then calls the base implementation, which refreshes the linked axes and
    // emits rangeChanged.
    virtual void rangeDidChange(const QCPRange& oldRange);

    // The hooks around the scale change: a cartesian axis drops its cached margin and item trees
    // before, and redraws itself and the axes it drives after.
    //! Asked before the scale changes: false refuses it, for a subclass whose geometry only knows
    //! one scale.
    virtual bool scaleWillChange([[maybe_unused]] const QCPScale& scale) { return true; }

    // The ticker a scale brings: \ref setScale installs it on every call. A subclass whose geometry
    // only knows one scale (the polar angular axis) returns its own ticker for it.
    [[nodiscard]] virtual QSharedPointer<QCPAxisTicker> defaultTicker(const QCPScale& scale);

    virtual void scaleDidChange();
    // setScale without the identity-link redirection: the source applies it to its followers.
    void applyScale(const QCPScale& scale);
    // setRescaleMargin without the identity-link redirection, as applyScale does for the scale.
    void applyRescaleMargin(double fraction);
    // setAutoscale without the link redirection: a source hands its answer to every follower.
    void applyAutoscale(bool enabled);
    // The raw getters the handle ones call: a subclass narrows them to its own axis type.
    [[nodiscard]] virtual QCPAxisBase* doLinkSource() const;
    [[nodiscard]] virtual QCPAxisBase* doMoveTarget() const;
    // What the fit depends on besides the range: the scale, the margin, and every plottable of this
    // axis and of its identity followers, by revision and visibility. A replot whose stamp is the
    // same as the last fit's does not walk the data.
    [[nodiscard]] quint64 fitStamp() const;
    //! Whether a fit already ran on the data the axis shows now.
    [[nodiscard]] bool fitIsCurrent() const
    {
        return mFitted && !mFitRequested && mFitStamp == fitStamp();
    }
    // Records the stamp of the fit that just ran, so the next replot may skip it.
    void markFitCurrent();
    // Dirties what a look change moves. The default dirties the axis alone; a cartesian axis also
    // dirties the rect's layers.
    virtual void markAppearanceDirty();
    // The checks a subclass adds before it lets a link be made. The default accepts.
    [[nodiscard]] virtual bool checkLinkSource(const QCPAxisBase* source) const;

    //! Whether anything listens to what a mapping change tells: the linked axes or a system.
    [[nodiscard]] bool defersEmissions() const;
    void connectNotify(const QMetaMethod& signal) override;
    void disconnectNotify(const QMetaMethod& signal) override;

    // Drops every link, this axis's own and the ones following it. Idempotent: a subclass calls it
    // while it still exists, the destructor as a fallback.
    void detachLinks();

    // The plottables raw: rescale() walks them per axis, so it reads this one.
    [[nodiscard]] QList<QCPPlottable*> plottablesRaw() const;

    // The fit rescale() runs, leaving the flag alone: the replot asks for it too, and that is no
    // answer to "which range".
    void fitData(bool onlyVisiblePlottables, double margin);
    // The tail of rescale(): stores the fitted \a range widened by \a margin and clamped to the
    // \a sticky values of the fit, or, when it is not usable (a constant plottable has a zero-size
    // range), recentres the current range on it.
    void rescaleTo(const QCPRange& range, bool haveRange, double margin,
                   const QVector<double>& sticky);
    // This axis' own data range under signDomain, from its plottables; false when it has none. The
    // drawn data ranges here; a cartesian axis uses its plottables' key and value ranges, and the
    // angular axis has none (it keeps its full turn). \a sticky collects the values of the fitted
    // plottables that take no margin on this side.
    [[nodiscard]] virtual bool ownDataRange(bool onlyVisiblePlottables, QCP::SignDomain signDomain,
                              QCPRange& range, QVector<double>& sticky) const;

    // Takes the source's range, its direction included, through the link's forward function.
    void refreshFromLink();
    [[nodiscard]] bool refreshLinkedAxes();

private:
    Q_DISABLE_COPY_MOVE(QCPAxisBase)

    // The replot's fit: asks whether a fit is current and marks the one it ran.
    friend class QCustomPlot;
    friend struct qcp::detail::Internals;

    // Tells the area its axis maps differently: the systems that use it are stale from now on.
    void notifyMappingChanged();
    // The one place that writes a range: every mutator ends here.
    void applyRange(const QCPRange& range);
    // applyRange, or the inverse function of a link and back through the source. \a origin says
    // where the range came from: an answer (code or the mouse) stops autoscale, a fit does not.
    void commitRange(const QCPRange& range, RangeOrigin origin);
    // The one body of scaleRange: the public setter and the derived paths differ only in origin,
    // and the log-domain refusal is reported once.
    void scaleRange(double factor, double center, RangeOrigin origin);

    // The paths that derive a range: the mouse, the wheel, a gesture, a fit the plottable or the
    // graph ran. They commit and scale it past the public setters, whose origin they do not know.
    friend void qcp::detail::commitRange(QCPAxisBase& axis, const QCPRange& range,
                                         RangeOrigin origin);
    friend void qcp::detail::scaleRange(QCPAxisBase& axis, double factor, double center);
};
Q_DECLARE_OPERATORS_FOR_FLAGS(QCPAxisBase::SelectableParts)

/*! \brief The source an axis follows and the functions that connect the two ranges.

  The struct is immutable once the link is made, and the snapshots of QCPTransform share it.
*/
struct QCP_LIB_DECL QCPAxisLink
{
    QPointer<QCPAxisBase> source;
    QCPAxisFunction forward;
    QCPAxisFunction inverse;
    bool decreasing = false;
    // Made with no functions: the follower shows the source's range in the same units.
    bool identity = false;
};

namespace qcp::detail
{
/*! \internal

  Every axis-side call of a link function goes through one. A link function may unlink, re-link or
  delete its own axis or the source: the call keeps the running link alive, and tells the caller
  afterwards what it may still touch. (The snapshots of QCPTransform call the functions on their
  own copy of the link and touch no axis.)
*/
class LinkCall
{
public:
    LinkCall(const QCPAxisBase* axis, std::shared_ptr<const QCPAxisLink> link)
        : mAxis(axis), mLink(std::move(link))
    {
    }
    [[nodiscard]] double forward(double value) const { return mLink->forward(value); }
    [[nodiscard]] double inverse(double value) const { return mLink->inverse(value); }
    [[nodiscard]] bool axisAlive() const { return !mAxis.isNull(); }
    [[nodiscard]] bool sourceAlive() const { return !mLink->source.isNull(); }
    [[nodiscard]] bool survived() const { return axisAlive() && sourceAlive(); }
    [[nodiscard]] bool runsThisLink() const { return survived() && mAxis->link() == mLink; }

private:
    QPointer<const QCPAxisBase> mAxis;
    std::shared_ptr<const QCPAxisLink> mLink;
};
} // namespace qcp::detail


#endif // QCP_AXIS_AXISBASE_H
