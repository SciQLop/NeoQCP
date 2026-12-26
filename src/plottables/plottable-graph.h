#pragma once
#include "../handle-fwd.h"
#include "../drawable.h"
#include "../misuse.h"
#include "datasource/multi-datasource.h"
#include "datasource/async-pipeline.h"
#include "datasource/graph-resampler.h"
#include "datasource/growable-multi-datasource.h"
#include "datasource/keeper.h"
#include "datasource/row-major-multi-datasource.h"
#include "datasource/soa-multi-datasource.h"
#include "graph-errorbars.h"
#include "graph-fill.h"
#include "plottable-color-mapper.h"
#include "plottable-draw-utils.h"
#include "plottable-line.h"
#include "plottable.h"
#include "plottable1d.h"
#include <QPointer>
#include <QTimer>
#include <QVector>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <type_traits>
#include <vector>

class QCPFillBetween;
class QCPGraph;
class QCPGraphFeed;
class QCPPlottableRhiLayer;
class QCPResampledMultiDataSource;

template <typename Part>
class QCPMultiDataSourceOps;

namespace qcp::detail
{
//! For an append of \a rows that a feed's channel runs: whether it must wait for a worker's copy, because
//! \a graph would have to move too many rows. Then the channel is held, and the call runs again later.
[[nodiscard]] QCP_LIB_DECL bool waitForRoom(QCPGraph& graph, qsizetype rows);

//! For the bindings, whose graphs often view arrays of the caller: an edit needs rows that the graph owns.
//! Before an edit that a feed's channel runs, an append of \a rows or a removal (0). Whether it must wait
//! until a worker has copied the viewed rows and the graph has taken the copy over: then the channel is
//! held, and the call runs again later. False for rows so few that ownRowsNow() copies them at once.
[[nodiscard]] QCP_LIB_DECL bool waitForOwnRows(QCPGraph& graph, qsizetype rows);
//! The same without a wait: the copy is made here. False, and nothing changes, when there is none: the
//! viewed keys are not sorted or not finite any more, or there is no memory. True for a graph that
//! needs no copy, or refuses edits.
[[nodiscard]] QCP_LIB_DECL bool ownRowsNow(QCPGraph& graph, qsizetype rows);
} // namespace qcp::detail

class QCP_LIB_DECL QCPGraph : public QCPLine, public QCPPlottableInterface1D
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPGraph)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(bool adaptiveSampling READ adaptiveSampling WRITE setAdaptiveSampling NOTIFY
                   adaptiveSamplingChanged)
    Q_PROPERTY(bool deferredDataSwap READ deferredDataSwap WRITE setDeferredDataSwap NOTIFY
                   deferredDataSwapChanged)
    Q_PROPERTY(
        double gapThreshold READ gapThreshold WRITE setGapThreshold NOTIFY gapThresholdChanged)
    /// \endcond
public:
    template <typename T>
    using OpsFor = QCPGraphOps<T>;

    explicit QCPGraph(QCP::Capabilities required = QCP::capStraightSegments);
    //! One data point per (key, value) pair, sorted by key: add<QCPGraph>(keys, values) needs no
    //! setData() call.
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPGraph(const K& keys, const V& values, bool alreadySorted = false) : QCPGraph()
    {
        setData(qcp::toDoubles(keys), qcp::toDoubles(values), alreadySorted);
    }
    //! One component per value column, the 2D form: add<QCPGraph>(keys, columns) needs no setData()
    //! call.
    template <QCPNumberRange K, QCPColumns C>
    QCPGraph(const K& keys, const C& columns, bool alreadySorted = false) : QCPGraph()
    {
        setData(keys, columns, alreadySorted);
    }
    //! Value columns of any numeric type: the constructor form of the multi-column setData().
    template <IndexableNumericRange KC, IndexableNumericRange VC>
    QCPGraph(KC&& keys, std::vector<VC>&& valueColumns, bool alreadySorted = false) : QCPGraph()
    {
        setData(std::forward<KC>(keys), std::forward<std::vector<VC>>(valueColumns), alreadySorted);
    }
    ~QCPGraph() override;

    // Data source
    void setDataSource(std::unique_ptr<QCPMultiDataSource> source);
    virtual void setDataSource(std::shared_ptr<QCPMultiDataSource> source);
    [[nodiscard]] QCPMultiDataSourceOps<QCPMultiDataSource> dataSource() const;
    //! The rows this line draws on screen: its L2 bins when it has some, its own data otherwise.
    //! Rows appended, or removed at the front, are in the bins at once, except for a very big block:
    //! that one, and the rows after it, wait for a job. After any other edit those are the bins from
    //! before it, until the new ones are ready; without such bins, the raw rows.
    [[nodiscard]] QCPMultiDataSourceOps<const QCPMultiDataSource> drawnDataSource() const;
    //! The source an edit applies to: the staged one while a deferred swap waits, else the displayed one.
    [[nodiscard]] QCPMultiDataSourceOps<const QCPMultiDataSource> editedDataSource() const;
    //! A content change: drops a fill whose partner lost its component, then marks the layer.
    void update() override;

    [[nodiscard]] QCPGraphPipeline& pipeline() { return mPipeline; }
    [[nodiscard]] const QCPGraphPipeline& pipeline() const { return mPipeline; }

    [[nodiscard]] bool hasRenderedRange() const { return mCore.hasRecording(); }

    [[nodiscard]] bool canProduceContent() const override;
    [[nodiscard]] bool hasPendingData() const override { return mPendingSource != nullptr; }
    [[nodiscard]] bool commitPendingData() override;
    //! Whether a new source waits for the plot's debounced swap instead of replacing the
    //! displayed one at once. Off (default): setDataSource() applies before it returns.
    [[nodiscard]] bool deferredDataSwap() const { return mDeferredDataSwap; }
    void setDeferredDataSwap(bool enabled);

    // Convenience: owning. Double inputs build the growable source addData() appends to; other
    // value types keep the SoA source, whose data the graph does not own.
    template <IndexableNumericRange KC, IndexableNumericRange VC>
    void setData(KC&& keys, std::vector<VC>&& valueColumns, bool alreadySorted = false)
    {
        using KD = std::decay_t<KC>;
        using VD = std::decay_t<VC>;
        if constexpr (std::is_same_v<std::ranges::range_value_t<KD>, double>
                      && std::is_same_v<std::ranges::range_value_t<VD>, double>)
        {
            // I4/C1: the growable source refuses a shape or a non-finite key before it sorts or
            // indexes anything. A refused source is empty: installing it would clear the graph.
            const auto keyCount = std::ranges::size(keys);
            const auto columnCount = valueColumns.size();
            auto source = std::make_shared<QCPGrowableMultiDataSource>(
                std::forward<KC>(keys), std::forward<std::vector<VC>>(valueColumns),
                alreadySorted);
            if (source->size() != static_cast<qsizetype>(keyCount)
                || source->columnCount() != static_cast<qsizetype>(columnCount))
                return;
            setOwnedSource(std::move(source));
        }
        else
        {
            setDataSource(std::make_shared<QCPSoAMultiDataSource<KD, VD>>(
                std::forward<KC>(keys), std::forward<std::vector<VC>>(valueColumns)));
        }
    }

    //! One component per value column of any QCPColumns, each column read once into the graph's
    //! own storage: the 2D form of the data calls.
    template <QCPNumberRange K, QCPColumns C>
    void setData(const K& keys, const C& columns, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(keys), qcp::detail::toColumnsOfDoubles(columns), alreadySorted);
    }

    //! One-column data from any QCPNumberRange, a span or a view say: read once into the graph's
    //! own storage, the container overloads below without the container.
    template <QCPNumberRange K, QCPNumbersOnly V>
    void setData(const K& keys, const V& values, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(keys), qcp::toDoubles(values), alreadySorted);
    }
    //! One-column data: keys and values as QVectors (2.x's spelling).
    void setData(const QVector<double>& keys, const QVector<double>& values,
                 bool alreadySorted = false);
    //! One-column data: keys and values as std::vectors. They are moved into the source.
    void setData(std::vector<double> keys, std::vector<double> values,
                 bool alreadySorted = false);
    //! One-column data from braced lists, `setData({1, 2}, {3, 4})`: 2.x's QVector call, which
    //! the two container overloads above would make ambiguous.
    void setData(std::initializer_list<double> keys, std::initializer_list<double> values,
                 bool alreadySorted = false)
    {
        setData(std::vector<double>(keys), std::vector<double>(values), alreadySorted);
    }

    //! Appends rows to the source this graph owns. A view, a shared source, a waterfall adapter
    //! or a source the graph does not own is a misuse and nothing changes. The rows are there when it
    //! returns: a big graph without room for them copies its rows at once. A feed waits instead.
    void addData(const QVector<double>& keys, const QVector<double>& values,
                 bool alreadySorted = false);
    //! Appends one point to a one-column graph; a multi-column graph refuses it.
    void addData(double key, double value);
    //! Appends one row per component. A column-count mismatch is a misuse.
    void addData(const QVector<double>& keys, std::vector<QVector<double>> columns,
                 bool alreadySorted = false);
    //! Appends one row of \a values, one per component.
    void addData(double key, std::span<const double> values);
    //! Removes the rows whose key is below \a key (2.x's removeDataBefore: a rolling window).
    //! Same rules as addData(): only the source the graph owns; a view, a shared source or a
    //! waterfall is a misuse and nothing changes. A graph without data has nothing to remove.
    void removeDataBefore(double key);
    //! Removes the rows whose key is above \a key.
    void removeDataAfter(double key);
    //! Removes the rows whose key lies in [\a fromKey, \a toKey], both bounds included: twice the same key
    //! removes the rows at that key.
    void removeData(double fromKey, double toKey);

    // Convenience: non-owning spans (column-major / Fortran-order)
    template <typename K, typename V>
    void viewData(std::span<const K> keys, std::vector<std::span<const V>> valueColumns,
                  qcp::Keeper keeper)
    {
        setDataSource(std::make_shared<
            QCPSoAMultiDataSource<std::span<const K>, std::span<const V>>>(
            keys, std::move(valueColumns), std::move(keeper)));
    }

    // Convenience: non-owning row-major (C-order) 2D array.
    // stride is in elements (not bytes).
    template <typename K, typename V>
    void viewRowMajorData(std::span<const K> keys, const V* values,
                           qsizetype columns, qsizetype stride, qcp::Keeper keeper)
    {
        if (columns < 0 || stride < 0)
        {
            qcp::reportMisuse(Q_FUNC_INFO,
                              "viewRowMajorData: columns and stride must not be negative");
            return;
        }
        setDataSource(std::make_shared<QCPRowMajorMultiDataSource<K, V>>(
            keys, values, static_cast<qsizetype>(keys.size()), columns, stride,
            std::move(keeper)));
    }

    //! What a worker thread sends this graph's data through (see QCPGraphFeed). Called on the
    //! plot's thread. It is not connected when the graph is already removed.
    [[nodiscard]] QCPGraphFeed feed();

    struct Fill {
        int owner = -1;
        double target = 0; // the constant the fill reaches
        QBrush brush;      // Qt::NoBrush = owner pen colour at alpha 64
    };
    //! Fills between a column and a constant. An unknown column is reported as misuse.
    void setComponentFill(int owner, double value, const QBrush& brush = Qt::NoBrush);
    void setComponentFillBrush(int owner, const QBrush& brush);
    void clearComponentFill(int owner);
    [[nodiscard]] std::optional<Fill> componentFill(int owner) const;
    //! Whether a decoration may name \a column: any column >= 0 before the first data, the
    //! data's columns after.
    [[nodiscard]] bool isValidColumn(int column) const;
    //! The fill's own brush; for the default brush, the owner's pen colour at alpha 64.
    [[nodiscard]] QBrush effectiveFillBrush(const Fill& fill) const;
    //! The fill brush of a selected or unselected run; a selected run takes the user's decorator
    //! brush, or else the selected pen's colour at the fill's alpha.
    [[nodiscard]] QBrush fillRunBrush(const Fill& fill, bool selected) const;
    //! The step shape of \a owner's line, which shapes both edges of a fill that line owns.
    [[nodiscard]] static qcp::fill::Step ownerStep(const QCPGraphComponent& owner);

    struct ErrorBars {
        int value = -1, lower = -1, upper = -1;
        std::optional<QPen> pen;      // none = the value component's pen
        double capWidthPx = 6;        // full cap width
    };
    //! Bars from `lower` to `upper` at each row of `value`; a band when rows are too dense.
    //! One per value column: setting again replaces it. Takes the bounds out of the legend;
    //! clearing puts back those no other bars use. An unknown or repeated column is reported as
    //! misuse.
    void setComponentErrorBars(int value, int lower, int upper, double capWidthPx = 6,
                               std::optional<QPen> pen = std::nullopt);
    void clearComponentErrorBars(int value);
    [[nodiscard]] std::optional<ErrorBars> componentErrorBars(int value) const;

    // Per-component value access (for tracers/tooltips)
    [[nodiscard]] double componentValueAt(int column, qsizetype index) const;

    //! The name a component carries until it is named: "Component <index>". A one-component
    //! graph's legend row shows the graph's name while its component still has it.
    [[nodiscard]] static QString defaultComponentName(int index);

    void setColorValues(std::shared_ptr<const std::vector<double>> values);
    void setColorValues(std::vector<double> values);
    void setColorScale(const QCPHandle<QCPColorScale>& colorScale) override;

    [[nodiscard]] bool adaptiveSampling() const { return mAdaptiveSampling; }
    void setAdaptiveSampling(bool enabled);
    // Gap detection on the lines (see QCPMultiDataSource::setGapThreshold); 0 turns it off.
    [[nodiscard]] double gapThreshold() const { return mGapThreshold; }
    void setGapThreshold(double threshold);

    // Per-component selection
    [[nodiscard]] QCPDataSelection componentSelection(int index) const;
    void setComponentSelection(int index, QCPDataSelection sel);

    // QCPPlottableInterface1D
    [[nodiscard]] qsizetype dataCount() const override;
    [[nodiscard]] double dataMainKey(qsizetype index) const override;
    [[nodiscard]] double dataSortKey(qsizetype index) const override;
    [[nodiscard]] double dataMainValue(qsizetype index) const override;
    [[nodiscard]] QCPRange dataValueRange(qsizetype index) const override;
    [[nodiscard]] QPointF dataPixelPosition(qsizetype index) const override;
    [[nodiscard]] bool sortKeyIsMainKey() const override { return true; }
    [[nodiscard]] QCPDataSelection selectTestRect(const QRectF& rect, bool onlySelectable) const override;
    [[nodiscard]] qsizetype findBegin(double sortKey, bool expandedRange = true) const override;
    [[nodiscard]] qsizetype findEnd(double sortKey, bool expandedRange = true) const override;

    // QCPPlottable
    [[nodiscard]] double selectTest(const QPointF& pos, bool onlySelectable,
                      QVariant* details = nullptr) const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange,
                         QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange,
                           QCP::SignDomain inSignDomain = QCP::sdBoth,
                           const QCPRange& inKeyRange = QCPRange()) const override;
    //! An impulse graph's stems stand on its baseline: the fit pushes no margin past it.
    [[nodiscard]] QVector<double> stickyValues(QCPDrawnSide side) const override;

    //! Draws one component's legend line: its pen, or, when the graph is coloured, the pen
    //! with a gradient brush along `line` sampled from the colour mapper.
    void drawComponentLegendIcon(QCPPainter* painter, int component, const QLineF& line) const;
    //! The row of a graph without data (no component yet): the pen line, marker and brush its
    //! first column will take, as 2.x drew an empty graph.
    void drawEmptyLegendIcon(QCPPainter* painter, const QLineF& line) const;

signals:
    void adaptiveSamplingChanged(bool adaptiveSampling);
    void deferredDataSwapChanged(bool deferredDataSwap);
    void gapThresholdChanged(double gapThreshold);

protected:
    QCPPlottableInterface1D* doInterface1D() override { return this; }
    //! Colour values on a non-cartesian area that is not an axis rect need an explicit colour
    //! scale: the setter refuses them and setSystem refuses to join such a frame without one (A9).
    void doSetSystemRaw(QCPCoordinateSystem* system) override;
    void doAddToLegend(QCPLegend* legend) override;
    void doRemoveFromLegend(QCPLegend* legend) const override;
    //! Records the lines and the markers: the pixels come from the replay.
    void draw(QCPDrawContext& context) const override;
    //! The data point under \a at: today's selectTest, without the gates around it.
    [[nodiscard]] std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;

    //! The lines, markers, fills or error bars changed: a counting bump, not a rebuild. On the
    //! data-space branch the system's revision is part of it (B4): the frame reads its key window
    //! and its baseline.
    [[nodiscard]] quint64 dependencyRevision() const override;

    //! Without a finished resample an export resamples on the spot: the two recordings differ.
    bool resolvesForTheExport() const override { return true; }

    using QCPLine::drawLegendIcon;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    void systemDidChange() override;
    void didLeavePlot() override;
    //! Stops the viewport debounce and turns a resample still in flight into a no-op.
    void retireParts() override;

    //! B5: the graph draws through its system's transform when that system is not cartesian.
    [[nodiscard]] bool drawsInDataSpace() const;
    //! The key scale the frame draws in: the system's own key axis, whatever its kind.
    [[nodiscard]] QCPScale shownKeyScale() const;
    void drawInDataSpace(QCPDrawContext& context) const;
    [[nodiscard]] std::optional<double> nearestMappedPoint(const QPointF& pos,
                                                           QVariant* details) const;
    //! Value 0, or on a log value axis the range bound nearer zero (the 4j baseline).
    [[nodiscard]] double dataSpaceBaseline() const;
    //! The value the stems of an impulse graph stand on, when that is a fixed value: nullopt when no
    //! visible component draws impulses, and on a log value axis, where the baseline is the range
    //! bound the stem reaches rather than a data value.
    [[nodiscard]] std::optional<double> impulseBaseline() const;
    //! A fill edge: the value itself, or on a log axis the bound on its side of zero.
    [[nodiscard]] double dataSpaceFillValue(double value) const;
    //! Whether the system's area is an axis rect, whose colour scale colour values can join.
    [[nodiscard]] bool areaIsAxisRect() const;
    //! Whether colour values are set on a frame that has no explicit colour scale to map them.
    [[nodiscard]] bool colourNeedsAScale() const;

    void selectEvent(QMouseEvent* event, bool additive, const QVariant& details,
                     bool* selectionStateChanged) override;
    //! Each component's hit rows from a click's or a rect's \a details.
    [[nodiscard]] QVector<QCPDataSelection> componentHits(const QVariant& details) const;
    //! stDataRange / stMultipleDataRanges: each component takes its hit, toggled when \a additive.
    void selectComponentRows(const QVector<QCPDataSelection>& hits, bool additive,
                             bool* selectionStateChanged);
    void deselectEvent(bool* selectionStateChanged) override;
    //! 2.x's rows are shared by the columns: the graph's selection selects them on each component.
    [[nodiscard]] bool assignSelection(const QCPDataSelection& selection) override;

    // The displayed rows. A subclass may ask for them every frame, so the pointer stays raw.
    [[nodiscard]] const QCPMultiDataSource* dataSourceRaw() const { return mDataSource.get(); }
    // An export draws the edited rows where the screen still shows the bins from before the edit.
    [[nodiscard]] std::shared_ptr<const QCPMultiDataSource> drawnSource(bool exporting) const;

    friend class QCPFillBetween;
    friend bool qcp::detail::waitForRoom(QCPGraph& graph, qsizetype rows);
    friend bool qcp::detail::waitForOwnRows(QCPGraph& graph, qsizetype rows);
    friend bool qcp::detail::ownRowsNow(QCPGraph& graph, qsizetype rows);
    friend class TestMultiGraph;
    friend class TestPipeline;
    friend class TestDataSwap;
    friend class TestColorByScalar;
    friend class TestRepaint;

protected:
    std::shared_ptr<QCPMultiDataSource> mDataSource;
    QVector<Fill> mFills;
    QVector<ErrorBars> mErrorBars;
    mutable QVector<QCPDataSelection> mLastRectSelections; // per-component selections from selectTestRect
    bool mAdaptiveSampling = true;
    double mGapThreshold = qcp::algo::kDefaultGapThreshold;
    QCPGraphPipeline mPipeline;
    std::shared_ptr<qcp::algo::RowSummary> mL1Cache;
    // draw() is const: what it resolves for this frame is mutable state, not cached pixels.
    mutable std::shared_ptr<QCPMultiDataSource> mL2Result;
    mutable std::optional<ViewportParams> mBinnedView; // what mL2Result was made for from mL1Cache
    //! What a frame draws: the rows, or bins of them made for the view.
    struct DrawnRows
    {
        std::shared_ptr<QCPMultiDataSource> source; //!< null when there is nothing to draw yet
        bool numbered = true; //!< it knows the row of each of its values
        bool someInView = true; //!< else bins of the rows around the view at most
    };
    //! What exports draw from, kept for the next one until the rows or mL1Cache change.
    struct ExportedRows
    {
        //! Made when mL1Cache is missing, or lacks rows or the row numbers the colours need. Null when
        //! there is none to make.
        std::optional<std::shared_ptr<qcp::algo::RowSummary>> summary;
        std::optional<ViewportParams> view; //!< what bins was made for
        DrawnRows bins; //!< without a source when the view holds few rows
    };
    mutable ExportedRows mExport;
    bool mNeedsResampling = false; // there are more rows than a line should draw
    bool mHasNoSummary = false; // the raw rows are drawn: there is none to come, or not yet
    [[nodiscard]] bool drawsBins() const { return mNeedsResampling && !mHasNoSummary; }
    //! Whether the cartesian pipeline is bypassed (the data-space branch): a system change clears
    //! the bins only when the branch itself changes, not on an axis change within cartesian.
    bool mPipelineBypassed = false;
    //! The data the recording was made from changed: the adapter records it again.
    mutable quint64 mRevision = 0;
    // Runs out when the range stops changing: a pan moves the lines, and draws them again then.
    QTimer mViewportDebounce;

    // Read by the L1 transform on the pipeline thread: build origin tables only for coloured
    // graphs.
    std::shared_ptr<std::atomic<bool>> mWantOrigin = std::make_shared<std::atomic<bool>>(false);
    // The space the L1 transform closure measures gaps in (see qcp::algo::gapSpaceOf). An axis with
    // another one needs a new closure and a new summary.
    QCPScale mL1GapSpace;
    mutable bool mL2HasOrigin = false;
    mutable bool mL2HasRowsInView = false; // else mL2Result holds the rows around the view at most
    // The lines this object draws from changed: bump the revision, paint the layer again.
    void linesChanged();
    // The shared line base's hooks: every drawing change also drops the cached lines.
    void lineChanged() override;
    void componentVisibilityToggled() override;
    void applyBrushToComponent(int index, const QBrush& brush) override;
    [[nodiscard]] std::optional<qsizetype> colorValueCount() const override;
    [[nodiscard]] bool hasPendingDataSource() const override;
    void colorValuesStarted() override;
    // Source indices aligned with the line-style-transformed points of a component.
    [[nodiscard]] static QVector<qsizetype> lineIndices(LineStyle style,
                                                        const QVector<qsizetype>& dataIdx);
    // The nearest data point of any visible component: what selectTest and hitTest both answer.
    [[nodiscard]] std::optional<double> nearestDataPoint(const QPointF& pos, QVariant* details) const;
    void requestOrigin();
    // Same-size-keeps/other-size-clears colour rule, shared by applySourceNow(),
    // commitPendingData() and dataChanged(): each installs or mutates mDataSource and
    // must apply it identically. Resets mWantOrigin when the graph ends up uncoloured.
    void applyColorSizeRule(qsizetype newSize);

    // Replacement data staged while the displayed source keeps rendering; the
    // plot commits it through commitPendingData() (see QCustomPlot::requestDataSwap).
    bool mDeferredDataSwap = false;
    std::shared_ptr<QCPMultiDataSource> mPendingSource;
    //! The source the graph owns: the growable one that setData() or addData() built, or the copy it took
    //! over of rows it viewed. Null after every other source setter (a view, a shared/unique source, a
    //! waterfall adapter), until such a take-over.
    std::shared_ptr<QCPGrowableMultiDataSource> mOwnedSource;
    //! Set once the job of the staged source has landed, null when it gave no summary.
    std::optional<std::shared_ptr<qcp::algo::RowSummary>> mPendingL1;
    bool mPendingReady = false;
    uint64_t mPendingGeneration = 0;
    // Generation floor below which a pipeline result is from a source that's
    // no longer displayed (superseded and already committed/applied) — set
    // whenever a source is installed, so a late result can't repopulate
    // mL1Cache/mL2Result for a source it was never computed for.
    uint64_t mAcceptedGeneration = 0;
    //! That floor, once the pipeline has its new source. Without a transform the source starts no job and
    //! bumps no generation: a job that still runs for the earlier one has the current generation.
    [[nodiscard]] uint64_t firstGenerationToAccept() const
    {
        return mPipeline.currentGeneration() + (mPipeline.hasTransform() ? 0 : 1);
    }

    //! Installs the source setData() built and records that the graph owns it.
    virtual void setOwnedSource(std::shared_ptr<QCPGrowableMultiDataSource> source);
    //! The one path a new source takes: applied now or staged for the deferred swap.
    void installSource(std::shared_ptr<QCPMultiDataSource> source);
    //! The growable source addData() or a removal may write, or null when the graph has no data
    //! yet (a new source starts) or a misuse has already been reported.
    [[nodiscard]] std::shared_ptr<QCPGrowableMultiDataSource> ownedSourceForAppend() const;
    //! Whether addData() may write to a source this graph owns. A waterfall's source is its
    //! adapter, never owned: it refuses every addData, including the first.
    [[nodiscard]] virtual bool acceptsAppend() const { return true; }
    //! After an edit, of the staged source when there is one, else of the displayed one: the
    //! summary follows an append or a removal at the front, any other edit needs a new one.
    void ownedSourceChanged();
    //! Applies an append or a removal to the owned source (the pending one when a swap is staged),
    //! in place: a pipeline job reads a snapshot. False, and nothing changes, when \a edit changed
    //! nothing.
    [[nodiscard]] bool editOwnedSource(const std::function<bool(QCPGrowableMultiDataSource&)>& edit);
    //! Starts to copy the owned rows on a worker, to a buffer with more room, unless such a copy
    //! runs already. The graph goes on with the rows it has. \a waiting rows wait for the room.
    void startRoomCopy(qsizetype waiting = 0);
    //! The copy is ready, or it failed: the owned source moves to it if it still has the rows that
    //! were copied, or the graph takes it over if it still views them.
    void roomCopyEnded(std::shared_ptr<QCPGrowableMultiDataSource::RoomCopy> copy);
    bool mRoomCopyRuns = false;
    //! The last copy failed. A feed's edit then copies the rows itself, as a direct one: a wait for
    //! another copy might never end.
    bool mRoomCopyFailed = false;
    //! See qcp::detail::waitForRoom().
    [[nodiscard]] bool waitForRoom(qsizetype rows);
    //! The rows, their room or the source changed: the feed call that waits runs again, and sees whether
    //! it still has to wait.
    void endWaitForRoom();
    bool mFeedWaitsForRoom = false;
    //! removeDataBefore/After/removeData: addData()'s ownership rules, then the edit.
    void removeOwnedRows(const std::function<bool(QCPGrowableMultiDataSource&)>& remove);
    virtual void dataChanged();
    void applySourceNow(std::shared_ptr<QCPMultiDataSource> source);
    void stagePendingSource(std::shared_ptr<QCPMultiDataSource> source);
    void markPendingReady();
    void onL1Ready(uint64_t generation);
    void syncComponentCount(const QCPMultiDataSource* source);
    [[nodiscard]] QCPGraphComponent firstComponentStyle() const;
    [[nodiscard]] std::optional<QBrush> emptyGraphFillBrush() const;
    void drawLegendGlyph(QCPPainter* painter, const QCPGraphComponent& comp,
                         const std::optional<QBrush>& fill, const QLineF& line) const;
    void recordLegendSegment(QCPDrawContext& icon, const QCPGraphComponent& comp,
                             const std::optional<QBrush>& fill, double x0) const;
    void dropDecorationsBeyond(int columnCount);
    void hideErrorBound(int column);
    void releaseErrorBounds(const ErrorBars& removed);
    void setFill(Fill fill);
    [[nodiscard]] bool isErrorBound(int column) const;
    void decorationsChanged();
    [[nodiscard]] bool fillDrawable(const Fill& fill, int columnCount) const;
    [[nodiscard]] std::vector<qcp::fill::StripPoint> fillRows(const Fill& fill,
                                                              const QCPMultiDataSource& ds,
                                                              qsizetype begin,
                                                              qsizetype end) const;
    [[nodiscard]] std::vector<qcp::fill::StripPoint>
    shapeFillRows(QCPDrawContext& context, const Fill& fill,
                  std::vector<qcp::fill::StripPoint> rows) const;
    //! Whether \a row of \a ds is in \a column's selection; a resampled row by its key.
    [[nodiscard]] bool rowIsSelected(int column, const QCPMultiDataSource& ds,
                                     qsizetype row) const;
    //! Whether \a key lies between the first and last keys of a range of \a column's selection.
    [[nodiscard]] bool keyIsSelected(int column, double key) const;
    //! One flag per vertex of \a line: by its row in the data (\a rows), or by its key when \a ds is
    //! resampled. A break follows the vertex before.
    [[nodiscard]] std::vector<char> selectedVertices(int column,
                                                     const QCPMultiDataSource& ds,
                                                     const std::vector<QPointF>& line,
                                                     const std::vector<qsizetype>& rows) const;
    //! Records one component: its line in runs of equally selected rows, then its markers.
    //! \a rows holds the row of the graph's data each vertex came from when asked for, else
    //! nothing; -1 for a break, or when resampled bins kept no origins. Never a row of the bins.
    void recordComponent(QCPDrawContext& context, int column, std::vector<QPointF> line,
                         const std::vector<qsizetype>& rows, const QCPMultiDataSource& ds,
                         bool coloured, double impulseBaseline) const;
    //! The pixels of one unit of the key's scale space, or 0 when every row has a vertex of its own.
    [[nodiscard]] double thinnedPixelsPerScale(const QCPDrawContext& context, const QCPMultiDataSource& ds) const;
    //! The selected rows in view that the line does not show as selected: one row has no segment, and some
    //! have no vertex.
    [[nodiscard]] std::vector<qcp::algo::IndexRange> loneSelectedRows(
        const QCPDrawContext& context, int column, const QCPMultiDataSource& ds,
        const std::vector<QPointF>& line, const std::vector<qsizetype>& rows,
        const std::vector<char>& selected) const;
    void recordLoneRows(QCPDrawContext& context, int column, const std::vector<qcp::algo::IndexRange>& lone,
                        bool coloured, double impulseBaseline, double pixelsPerScale) const;
    //! Records \a line in \a style with \a pen; \a dataIdx, when not empty, colours it.
    void recordLine(QCPDrawContext& context, LineStyle style, std::vector<QPointF> line,
                    const QVector<qsizetype>& dataIdx, QPen pen,
                    double impulseBaseline) const;
    //! The markers of \a line, the selected ones (\a selected per vertex, or \a allSelected when
    //! empty) in the selected style.
    void recordMarkers(QCPDrawContext& context, const QCPGraphComponent& comp,
                       const std::vector<QPointF>& line, const std::vector<qsizetype>& rows,
                       bool indexed, const std::vector<char>& selected, bool allSelected) const;
    //! Whether the user styled or replaced the selection decorator: then it draws the selection,
    //! not the components' selected pens.
    [[nodiscard]] bool decoratorIsTheUsers() const;
    [[nodiscard]] QPen selectedLinePen(const QCPGraphComponent& comp) const;
    [[nodiscard]] QCPScatterStyle selectedMarkerStyle(const QCPGraphComponent& comp) const;
    //! A decorator subclass's own decoration (the bracket), after the lines.
    void recordSelectionDecoration(QCPDrawContext& context) const;
    void recordFills(QCPDrawContext& context, const QCPMultiDataSource& ds, qsizetype begin,
                     qsizetype end) const;
    [[nodiscard]] bool errorBarsDrawable(const ErrorBars& spec, int columnCount) const;
    [[nodiscard]] QPen errorBarPen(const ErrorBars& spec) const;
    [[nodiscard]] std::vector<qcp::errorbars::Bar>
    errorBarRows(const ErrorBars& spec, const QCPMultiDataSource& ds, qsizetype begin,
                 qsizetype end) const;
    [[nodiscard]] bool errorBarsFitInView(std::span<const qcp::errorbars::Bar> bars,
                                          double minSpacingPx) const;
    [[nodiscard]] std::vector<qcp::fill::StripPoint>
    errorBandRows(const ErrorBars& spec, const QCPMultiDataSource& ds, qsizetype begin,
                  qsizetype end) const;
    void recordErrorBars(QCPDrawContext& context, const QCPMultiDataSource& ds,
                         bool rawRows, qsizetype begin, qsizetype end) const;
    [[nodiscard]] DrawnRows drawnRows(bool exporting) const;
    [[nodiscard]] DrawnRows exportedRows() const;
    [[nodiscard]] std::shared_ptr<qcp::algo::RowSummary> summaryOfTheShownRows() const;
    [[nodiscard]] std::shared_ptr<qcp::algo::RowSummary> summaryForExport() const;
    //! Without a source when the view holds so few rows that they are drawn themselves.
    [[nodiscard]] DrawnRows binsOf(const qcp::algo::RowSummary& summary, const ViewportParams& view) const;
    void setSummary(std::shared_ptr<qcp::algo::RowSummary> summary);
    //! What the bins depend on: the shown keys, the key scale and the length of the key axis.
    [[nodiscard]] ViewportParams viewToBin() const;
    [[nodiscard]] bool binsFitTheView() const;
    void fitBinsToTheView() const;
    void onViewportChanged();
    void redrawMovedLines();
    void onKeyScaleChanged();
    void restartL1Cache();
    void bakeL1Transform(const QCPMultiDataSource& src);
    [[nodiscard]] bool measuresGapsLikeTheL1() const;
    void followAxes();
    QList<QMetaObject::Connection> mAxisLinks;
    bool pipelineBusy() const override { return mPipeline.isBusy(); }
    void doSetPipelineScheduler(QCPPipelineScheduler* scheduler) override
    {
        if (scheduler)
            mPipeline.setScheduler(scheduler);
        else
            mPipeline.deferJobs(); // outside a plot the transforms wait, they never block
    }

    void updateBaseSelection();
    [[nodiscard]] bool isDataRow(qsizetype index) const;

private:
    // An edit of rows that the graph views, in an array of the caller. It needs a copy with room, which
    // the graph then takes over: the same rows, so all that was made of them stays.
    [[nodiscard]] const std::shared_ptr<QCPMultiDataSource>& editedSource() const
    {
        return mPendingSource ? mPendingSource : mDataSource;
    }
    //! Whether an edit would find rows, but none that the graph owns. Not for a graph that refuses edits.
    [[nodiscard]] bool viewsItsRows() const;
    [[nodiscard]] bool waitForOwnRows(qsizetype rows); // see qcp::detail::waitForOwnRows()
    [[nodiscard]] bool ownRowsNow(qsizetype rows); // see qcp::detail::ownRowsNow()
    //! False, and nothing changes, when \a copy was not made.
    [[nodiscard]] bool takeOver(QCPGrowableMultiDataSource::RoomCopy& copy);
    void makeOnAWorker(QCPGrowableMultiDataSource::RoomCopy toMake);
    void holdFeed();
    //! The copy that runs is of the rows the graph views, and these are still the ones an edit applies to.
    bool mCopyIsOfTheViewedRows = false;
    //! The caller may have changed the viewed values since a job read them. The first job that has read the
    //! graph's own ones for sure has this generation; 0 once a job of it, or a later one, has landed.
    uint64_t mFirstJobOnOwnRows = 0;
    void replaceOldSummary();
    void replaceOldSummaryLater();
    void dropOldSummary(qcp::algo::RowSummary* made);
    //! The present summary of the source an edit applies to, or null.
    [[nodiscard]] std::shared_ptr<qcp::algo::RowSummary> editedSummary() const;

    // A stream: rows appended to the owned source, or removed at its front. The summary is brought up
    // to date with the source, whatever a job has missed: its row numbers say which rows it knows.
    // Jobs asked for the same rows, streamed since or not, have at least the accepted generation.
    void shownRowsStreamed();
    void stagedRowsStreamed();
    void followShownRows(std::shared_ptr<qcp::algo::RowSummary> summary);
    void followStagedRows(std::shared_ptr<qcp::algo::RowSummary> summary);
    void shownJobEnded(std::shared_ptr<qcp::algo::RowSummary> made, bool isTheNewest);
    void stagedJobEnded(std::shared_ptr<qcp::algo::RowSummary> made);
    //! A job without a summary is worth another try then, and only then.
    [[nodiscard]] bool rowsCameSinceTheLandingJob() const;
    //! A summary that knows no row yet, for the source an edit applies to.
    [[nodiscard]] std::shared_ptr<qcp::algo::RowSummary> summaryToFill() const;
    void requestSummary(uint64_t acceptedGeneration);
    [[nodiscard]] bool jobIsOnItsWay(uint64_t acceptedGeneration) const;
    //! Whether the summary has every displayed row as it is now, with its number when the colours need it.
    [[nodiscard]] bool summaryIsComplete() const;
    //! Whether the last frame, or the last read of drawnDataSource(), took the raw rows. False once
    //! something else is drawn, before a frame has done so.
    mutable bool mRawRowsOnScreen = false;
    [[nodiscard]] bool drawsRawRows() const;
    void summariseTheRawRows();
    void dropSummary(bool rawRowsWereShown);
    void waitForSummary();
    void useNoSummary();
    void shownRowsChanged();
};

// The fluent handle of a QCPGraph; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPGraphOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPGraphOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPGraphOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    // Same arguments as QCPGraph::setData: the keys and one value column per component.
    template <IndexableNumericRange KC, IndexableNumericRange VC>
    Ret setData(KC&& keys, std::vector<VC>&& valueColumns, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& o) {
                o.setData(std::forward<KC>(keys), std::forward<std::vector<VC>>(valueColumns),
                          alreadySorted);
            });
    }

    template <QCPNumberRange K, QCPColumns C>
    Ret setData(const K& keys, const C& columns, bool alreadySorted = false)
    {
        return this->apply([&](T& o) { o.setData(keys, columns, alreadySorted); });
    }

    Ret setData(const QVector<double>& keys, const QVector<double>& values,
                bool alreadySorted = false)
    {
        return this->apply([&](T& o) { o.setData(keys, values, alreadySorted); });
    }

    //! The range form of QCPGraph::setData(): a span or a view, read once.
    template <QCPNumberRange K, QCPNumbersOnly V>
    Ret setData(const K& keys, const V& values, bool alreadySorted = false)
    {
        return this->apply([&](T& o) { o.setData(keys, values, alreadySorted); });
    }

    Ret setData(std::vector<double> keys, std::vector<double> values, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& o) { o.setData(std::move(keys), std::move(values), alreadySorted); });
    }

    Ret setData(std::initializer_list<double> keys, std::initializer_list<double> values,
                bool alreadySorted = false)
    {
        return this->apply([&](T& o) { o.setData(keys, values, alreadySorted); });
    }

    Ret addData(const QVector<double>& keys, const QVector<double>& values,
                bool alreadySorted = false)
    {
        return this->apply([&](T& o) { o.addData(keys, values, alreadySorted); });
    }

    Ret addData(double key, double value)
    {
        return this->apply([&](T& o) { o.addData(key, value); });
    }

    Ret addData(const QVector<double>& keys, std::vector<QVector<double>> columns,
                bool alreadySorted = false)
    {
        return this->apply([&](T& o)
                           { o.addData(keys, std::move(columns), alreadySorted); });
    }

    Ret addData(double key, std::span<const double> values)
    {
        return this->apply([&](T& o) { o.addData(key, values); });
    }

    Ret removeDataBefore(double key)
    {
        return this->apply([&](T& o) { o.removeDataBefore(key); });
    }

    Ret removeDataAfter(double key)
    {
        return this->apply([&](T& o) { o.removeDataAfter(key); });
    }

    Ret removeData(double fromKey, double toKey)
    {
        return this->apply([&](T& o) { o.removeData(fromKey, toKey); });
    }

    Ret setDataSource(std::shared_ptr<QCPMultiDataSource> source)
    {
        return this->apply([&](T& o) { o.setDataSource(std::move(source)); });
    }

    Ret setDataSource(std::unique_ptr<QCPMultiDataSource> source)
    {
        return this->apply([&](T& o) { o.setDataSource(std::move(source)); });
    }

    Ret setComponentNames(const QStringList& names)
    {
        return this->apply([&](T& o) { o.setComponentNames(names); });
    }

    Ret setComponentColors(const QList<QColor>& colors)
    {
        return this->apply([&](T& o) { o.setComponentColors(colors); });
    }

    Ret setComponentPens(const QList<QPen>& pens)
    {
        return this->apply([&](T& o) { o.setComponentPens(pens); });
    }

    Ret setComponentInLegend(int index, bool inLegend)
    {
        return this->apply([&](T& o) { o.setComponentInLegend(index, inLegend); });
    }

    Ret setColorValues(std::vector<double> values)
    {
        return this->apply([&](T& o) { o.setColorValues(std::move(values)); });
    }

    Ret setColorValues(std::shared_ptr<const std::vector<double>> values)
    {
        return this->apply([&](T& o) { o.setColorValues(std::move(values)); });
    }

    Ret setGradient(const QCPColorGradient& gradient)
    {
        return this->apply([&](T& o) { o.setGradient(gradient); });
    }

    Ret setDataRange(const QCPRange& range)
    {
        return this->apply([&](T& o) { o.setDataRange(range); });
    }

    Ret setDataScale(const QCPScale& scale)
    {
        return this->apply([&](T& o) { o.setDataScale(scale); });
    }

    Ret setScatterSkip(int skip)
    {
        return this->apply([&](T& o) { o.setScatterSkip(skip); });
    }

    Ret setComponentVisible(int index, bool visible)
    {
        return this->apply([&](T& o) { o.setComponentVisible(index, visible); });
    }

    Ret setComponentFillBrush(int owner, const QBrush& brush)
    {
        return this->apply([&](T& o) { o.setComponentFillBrush(owner, brush); });
    }

    Ret setLineStyle(QCPGraph::LineStyle style)
    {
        return this->apply([&](T& o) { o.setLineStyle(style); });
    }

    Ret setComponentLineStyle(int index, QCPGraph::LineStyle style)
    {
        return this->apply([&](T& o) { o.setComponentLineStyle(index, style); });
    }

    Ret setScatterStyle(const QCPScatterStyle& style)
    {
        return this->apply([&](T& o) { o.setScatterStyle(style); });
    }

    Ret setAdaptiveSampling(bool enabled)
    {
        return this->apply([&](T& o) { o.setAdaptiveSampling(enabled); });
    }

    Ret setGapThreshold(double threshold)
    {
        return this->apply([&](T& o) { o.setGapThreshold(threshold); });
    }
};



/*!
  The data source a graph draws: its rows, columns and key gaps. The part handle of the graph that
  holds it, so a source read after the graph is gone reports one misuse instead of a crash.
*/
template <typename Part>
class QCPMultiDataSourceOps : public QCPPartHandle<QCPGraph, Part>
{
public:
    using Base = QCPPartHandle<QCPGraph, Part>;
    using Base::Base;

    [[nodiscard]] int columnCount() const
    {
        return this->read(0, [](const Part& source) { return source.columnCount(); });
    }

    [[nodiscard]] qsizetype size() const
    {
        return this->read(qsizetype{0}, [](const Part& source) { return source.size(); });
    }

    [[nodiscard]] bool empty() const
    {
        return this->read(true, [](const Part& source) { return source.empty(); });
    }

    [[nodiscard]] double keyAt(qsizetype i) const
    {
        return this->read(0.0, [&](const Part& source) { return source.keyAt(i); });
    }

    [[nodiscard]] QCPRange keyRange(bool& found,
                                    QCP::SignDomain sd = QCP::sdBoth) const
    {
        found = false;
        return this->read(QCPRange(), [&](const Part& source) { return source.keyRange(found, sd); });
    }

    [[nodiscard]] double valueAt(int column, qsizetype i) const
    {
        return this->read(0.0, [&](const Part& source) { return source.valueAt(column, i); });
    }

    [[nodiscard]] QCPRange valueRange(int column, bool& found, QCP::SignDomain sd = QCP::sdBoth,
                                      const QCPRange& inKeyRange = QCPRange()) const
    {
        found = false;
        return this->read(QCPRange(), [&](const Part& source) {
            return source.valueRange(column, found, sd, inKeyRange);
        });
    }

    [[nodiscard]] qsizetype findBegin(double sortKey, bool expandedRange = true) const
    {
        return this->read(qsizetype{ -1 }, [&](const Part& source) {
            return source.findBegin(sortKey, expandedRange);
        });
    }

    [[nodiscard]] qsizetype findEnd(double sortKey, bool expandedRange = true) const
    {
        return this->read(qsizetype{ -1 }, [&](const Part& source) {
            return source.findEnd(sortKey, expandedRange);
        });
    }

    [[nodiscard]] double gapThreshold() const
    {
        return this->read(0.0, [](const Part& source) { return source.gapThreshold(); });
    }

    QCPMultiDataSourceOps& setGapThreshold(double threshold)
    {
        this->change([&](Part& source) { source.setGapThreshold(threshold); });
        return *this;
    }
};
