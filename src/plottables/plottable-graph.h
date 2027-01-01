#pragma once
#include "../handle-fwd.h"
#include "../coords.h"
#include "../drawable.h"
#include "../misuse.h"
#include "datasource/datasource-ops.h"
#include "datasource/async-pipeline.h"
#include "datasource/graph-resampler.h"
#include "datasource/growable-datasource.h"
#include "datasource/held-rows.h"
#include "datasource/keeper.h"
#include "datasource/row-major-datasource.h"
#include "datasource/soa-datasource.h"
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
class QCPResampledDataSource;


namespace qcp
{
struct NearestRow;
}

namespace qcp::algo
{
struct MarkerCells;
}

namespace qcp::detail
{
template <typename Columns>
inline constexpr bool isVectorOfContainers = false;
template <IndexableNumericRange Column>
inline constexpr bool isVectorOfContainers<std::vector<Column>> = OwnStorage<Column>;

//! Rows that QCPGraph::setData() takes as they are: containers of numbers, with the columns moved
//! in. Not those of doubles only, which the graph can edit where they are.
template <typename Keys, typename Columns>
[[nodiscard]] consteval bool areKept()
{
    using KeyContainer = std::remove_cvref_t<Keys>;
    if constexpr (IndexableNumericRange<KeyContainer> && OwnStorage<KeyContainer>
                  && isVectorOfContainers<Columns>)
        return !(std::same_as<std::ranges::range_value_t<KeyContainer>, double>
                 && std::same_as<std::ranges::range_value_t<std::ranges::range_value_t<Columns>>,
                                 double>);
    else
        return false;
}

template <typename Keys, typename Columns>
concept keepTheirType = areKept<Keys, Columns>();

//! For an edit that a feed's channel runs, an append of \a rows or a removal (0): whether it must
//! wait for a worker's copy, because \a graph would have to move or copy too many rows. Then the
//! channel is held, and the call runs again later.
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
    Q_PROPERTY(double baseline READ baseline WRITE setBaseline NOTIFY baselineChanged)
    /// \endcond
public:
    template <typename T>
    using OpsFor = QCPGraphOps<T>;

    explicit QCPGraph(QCP::Capabilities required = QCP::capStraightSegments);
    //! The rows of setData(): add<QCPGraph>(keys, values) needs no setData() call.
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPGraph(K&& keys, V&& values, bool alreadySorted = false) : QCPGraph()
    {
        setData(std::forward<K>(keys), std::forward<V>(values), alreadySorted);
    }
    template <QCPNumberRange K, QCPColumns C>
    QCPGraph(K&& keys, C&& columns, bool alreadySorted = false) : QCPGraph()
    {
        setData(std::forward<K>(keys), std::forward<C>(columns), alreadySorted);
    }
    ~QCPGraph() override;

    // Data source
    void setDataSource(std::unique_ptr<QCPDataSource> source);
    virtual void setDataSource(std::shared_ptr<QCPDataSource> source);
    [[nodiscard]] QCPDataSourceOps<QCPGraph, QCPDataSource> dataSource() const;
    //! The rows this line draws on screen: its L2 bins when it has some, its own data otherwise.
    //! Rows appended, or removed at the front, are in the bins at once, except for a very big block:
    //! that one, and the rows after it, wait for a job. After any other edit those are the bins from
    //! before it, until the new ones are ready; without such bins, the raw rows.
    [[nodiscard]] QCPDataSourceOps<QCPGraph, const QCPDataSource> drawnDataSource() const;
    //! The source an edit applies to: the staged one while a deferred swap waits, else the displayed one.
    [[nodiscard]] QCPDataSourceOps<QCPGraph, const QCPDataSource> editedDataSource() const;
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

    // The data calls take any ranges of numbers: a std::vector, a QVector, a span, a view, a braced
    // list. The keys must be finite, and every column needs one value per key: other rows are
    // refused with a misuse, and the graph keeps the rows it has. setData() copies what it is
    // given; a std::vector that is moved in is taken as it is. It sorts the rows by key unless \a
    // alreadySorted.

    //! Replaces the rows: one component, with a value per key.
    void setData(std::vector<double> keys, std::vector<double> values, bool alreadySorted = false);

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void setData(K&& keys, V&& values, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(std::forward<K>(keys)), qcp::toDoubles(std::forward<V>(values)),
                alreadySorted);
    }

    //! Replaces the rows: one component per column. Columns of another number type than double that
    //! are moved in, as a std::vector of containers, keep their type. The first edit of such rows
    //! copies them once, to doubles; the edits after it do not.
    template <QCPNumberRange K = qcp::Doubles, QCPColumns C>
    void setData(K&& keys, C&& columns, bool alreadySorted = false)
    {
        if constexpr (qcp::detail::keepTheirType<K, C>)
            keepRows(std::remove_cvref_t<K>(std::forward<K>(keys)), std::move(columns),
                     alreadySorted);
        else
            setRows(qcp::toDoubles(std::forward<K>(keys)),
                    qcp::detail::toColumnsOfDoubles(std::forward<C>(columns)), alreadySorted);
    }

    //! Adds rows, each where its key belongs, to a graph that has rows of its own or none: those of
    //! viewData() or setDataSource(), and a waterfall's, are a misuse to edit and nothing changes.
    //! The rows are there when it returns: a big graph without room for them copies its rows at
    //! once. A feed waits instead.
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void addData(const K& keys, const V& values, bool alreadySorted = false)
    {
        const auto newValues = qcp::detail::doublesOf(values);
        addRows(qcp::detail::doublesOf(keys), { newValues }, alreadySorted);
    }
    //! The same with one column per component.
    template <QCPNumberRange K = qcp::Doubles, QCPColumns C>
    void addData(const K& keys, const C& columns, bool alreadySorted = false)
    {
        const auto newColumns = qcp::detail::columnsOfDoubles(columns);
        addRows(qcp::detail::doublesOf(keys), qcp::detail::spansOf(newColumns), alreadySorted);
    }
    //! Adds one point to a graph with one component.
    void addData(double key, double value);
    //! Adds one row: a value per component.
    void addData(double key, std::span<const double> values);
    //! Removes the rows whose key is below \a key (2.x's removeDataBefore: a rolling window).
    //! Same rules as addData(): only rows of the graph's own; others are a misuse and nothing
    //! changes. A graph without data has nothing to remove.
    void removeDataBefore(double key);
    //! Removes the rows whose key is above \a key.
    void removeDataAfter(double key);
    //! Removes the rows whose key lies in [\a fromKey, \a toKey], both bounds included: twice the same key
    //! removes the rows at that key.
    void removeData(double fromKey, double toKey);

    //! Shows the caller's own arrays, without a copy: the keys, in order, then the values, or one
    //! array per component. They must stay still until \a keeper is let go.
    template <qcp::detail::ViewableArray K, qcp::detail::ViewableArray V>
    void viewData(K&& keys, V&& values, qcp::Keeper keeper)
    {
        viewData(keys, std::vector { qcp::detail::viewOf(values) }, std::move(keeper));
    }

    template <qcp::detail::ViewableArray K, qcp::detail::ViewableColumns C>
    void viewData(K&& keys, C&& columns, qcp::Keeper keeper)
    {
        auto views = qcp::detail::viewsOf(columns);
        using Source
            = QCPSoADataSource<qcp::detail::ViewOf<K>, typename decltype(views)::value_type>;
        setDataSource(std::make_shared<Source>(qcp::detail::viewOf(keys), std::move(views),
                                               std::move(keeper)));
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
        setDataSource(std::make_shared<QCPRowMajorDataSource<K, V>>(
            keys, values, static_cast<qsizetype>(keys.size()), columns, stride,
            std::move(keeper)));
    }

    //! What a worker thread sends this graph's data through (see QCPGraphFeed). Called on the
    //! plot's thread. It is not connected when the graph is already removed.
    [[nodiscard]] QCPGraphFeed feed();

    struct Fill {
        int owner = -1;
        double target = 0; // the constant the fill reaches
        QBrush brush { };  // Qt::NoBrush = owner pen colour at alpha 64
    };
    //! Fills between a column and a constant. An unknown column is reported as misuse.
    void setComponentFill(const Fill& fill);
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
    [[nodiscard]] static qcp::fill::Step ownerStep(const QCPLineComponent& owner);

    struct ErrorBars {
        int value = -1, lower = -1, upper = -1;
        std::optional<QPen> pen { };  // none = the value component's pen
        QCP::PixelLength capWidth = QCP::PixelLength { 6 }; // full cap width
    };
    //! Bars from `lower` to `upper` at each row of `value`; a band when rows are too dense.
    //! One per value column: setting again replaces it. Takes the bounds out of the legend;
    //! clearing puts back those no other bars use. An unknown or repeated column is reported as
    //! misuse.
    void setComponentErrorBars(const ErrorBars& bars);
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
    // Gap detection on the lines (see QCPDataSource::setGapThreshold); 0 turns it off.
    [[nodiscard]] double gapThreshold() const { return mGapThreshold; }

    //! The value the stems of \ref lsImpulse stand on, 0 at first. On a log axis, which cannot show it when it is
    //! zero or of the other sign, they stand on the bound of the axis nearer zero.
    [[nodiscard]] double baseline() const { return mBaseline; }
    void setBaseline(double value);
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
    [[nodiscard]] int followedColumns() const override;
    [[nodiscard]] std::optional<QCP::Data> followedPoint(double key, int column,
                                                         bool interpolating) const override;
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
    void baselineChanged(double baseline);

protected:
    QCPPlottableInterface1D* doInterface1D() override { return this; }
    //! Colour values on a non-cartesian area that is not an axis rect need an explicit colour
    //! scale: the setter refuses them and setSystem refuses to join such a frame without one.
    void doSetSystemRaw(QCPCoordinateSystem* system) override;
    [[nodiscard]] QString componentDefaultName(int index) const override;
    void doAddToLegend(QCPLegend* legend) override;
    void doRemoveFromLegend(QCPLegend* legend) const override;
    //! Records the lines and the markers: the pixels come from the replay.
    void draw(QCPDrawContext& context) const override;
    //! The data point under \a at: today's selectTest, without the gates around it.
    [[nodiscard]] std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;

    //! The lines, markers, fills or error bars changed: a counting bump, not a rebuild. On the
    //! data-space branch the system's revision is part of it: the frame reads its key window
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

    //! The graph draws through its system's transform when that system is not cartesian.
    [[nodiscard]] bool drawsInDataSpace() const;
    //! The key scale the frame draws in: the system's own key axis, whatever its kind.
    [[nodiscard]] QCPScale shownKeyScale() const;
    void drawInDataSpace(QCPDrawContext& context) const;
    [[nodiscard]] std::optional<double> nearestMappedPoint(const QPointF& pos,
                                                           QVariant* details) const;
    [[nodiscard]] qcp::NearestRow nearestOnMappedLine(int column, const QPointF& pos) const;
    //! Value 0, or on a log value axis the range bound nearer zero.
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
    [[nodiscard]] const QCPDataSource* dataSourceRaw() const { return mDataSource.get(); }
    // An export draws the edited rows where the screen still shows the bins from before the edit.
    //! Bins go \a beside view widths past each side of the view.
    [[nodiscard]] std::shared_ptr<const QCPDataSource> drawnSource(bool exporting, double beside) const;

    friend class QCPFillBetween;
    friend bool qcp::detail::waitForRoom(QCPGraph& graph, qsizetype rows);
    friend bool qcp::detail::waitForOwnRows(QCPGraph& graph, qsizetype rows);
    friend bool qcp::detail::ownRowsNow(QCPGraph& graph, qsizetype rows);
    friend class TestGraph;
    friend class TestPipeline;
    friend class TestDataSwap;
    friend class TestColorByScalar;
    friend class TestRepaint;

protected:
    std::shared_ptr<QCPDataSource> mDataSource;
    QVector<Fill> mFills;
    QVector<ErrorBars> mErrorBars;
    mutable QVector<QCPDataSelection> mLastRectSelections; // per-component selections from selectTestRect
    bool mAdaptiveSampling = true;
    double mGapThreshold = qcp::algo::kDefaultGapThreshold;
    double mBaseline = 0;
    //! The baseline is a place on the value axis, not the bound of a log one.
    [[nodiscard]] bool showsBaseline() const;
    QCPGraphPipeline mPipeline;
    std::shared_ptr<qcp::algo::RowSummary> mL1Cache;
    // draw() is const: what it resolves for this frame is mutable state, not cached pixels.
    mutable std::shared_ptr<QCPDataSource> mL2Result;
    mutable std::optional<ViewportParams> mBinnedView; // what mL2Result was made for from mL1Cache
    mutable double mBinnedBeside = 0.0;
    //! What a frame draws: the rows, or bins of them made for the view.
    struct DrawnRows
    {
        std::shared_ptr<QCPDataSource> source; //!< null when there is nothing to draw yet
        bool numbered = true; //!< it knows the row of each of its values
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
    std::shared_ptr<QCPDataSource> mPendingSource;
    //! The source the graph owns: the growable one that setData() or addData() built, or the copy it took
    //! over of rows it viewed. Null after every other source setter (a view, a shared/unique source, a
    //! waterfall adapter), until such a take-over.
    std::shared_ptr<QCPGrowableDataSource> mOwnedSource;
    //! The source of keepRows(): the graph's own rows too, but none it can edit where they are.
    std::weak_ptr<const QCPDataSource> mKeptSource;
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
    virtual void setOwnedSource(std::shared_ptr<QCPGrowableDataSource> source);
    //! The one path a new source takes: applied now or staged for the deferred swap.
    void installSource(std::shared_ptr<QCPDataSource> source);
    //! The growable source addData() or a removal may write, or null when the graph has no data
    //! yet (a new source starts) or a misuse has already been reported.
    [[nodiscard]] std::shared_ptr<QCPGrowableDataSource> ownedSourceForAppend() const;
    //! Whether addData() may write to a source this graph owns. A waterfall's source is its
    //! adapter, never owned: it refuses every addData, including the first.
    [[nodiscard]] virtual bool acceptsAppend() const { return true; }
    //! After an edit, of the staged source when there is one, else of the displayed one: the
    //! summary follows an append or a removal at the front, any other edit needs a new one.
    void ownedSourceChanged();
    //! Applies an append or a removal to the owned source (the pending one when a swap is staged),
    //! in place: a pipeline job reads a snapshot. False, and nothing changes, when \a edit changed
    //! nothing.
    [[nodiscard]] bool editOwnedSource(const std::function<bool(QCPGrowableDataSource&)>& edit);
    //! Starts to copy the owned rows on a worker, to a buffer with more room, unless such a copy
    //! runs already. The graph goes on with the rows it has. \a waiting rows wait for the room.
    void startRoomCopy(qsizetype waiting = 0);
    //! The copy is ready, or it failed: the owned source moves to it if it still has the rows that
    //! were copied, or the graph takes it over if it still views them.
    void roomCopyEnded(std::shared_ptr<QCPGrowableDataSource::RoomCopy> copy);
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
    void removeOwnedRows(const std::function<bool(QCPGrowableDataSource&)>& remove);
    virtual void dataChanged();
    void applySourceNow(std::shared_ptr<QCPDataSource> source);
    void stagePendingSource(std::shared_ptr<QCPDataSource> source);
    void markPendingReady();
    void onL1Ready(uint64_t generation);
    void syncComponentCount(const QCPDataSource* source);
    [[nodiscard]] QCPLineComponent firstComponentStyle() const;
    [[nodiscard]] std::optional<QBrush> emptyGraphFillBrush() const;
    void drawLegendGlyph(QCPPainter* painter, const QCPLineComponent& comp,
                         const std::optional<QBrush>& fill, const QLineF& line) const;
    void recordLegendSegment(QCPDrawContext& icon, const QCPLineComponent& comp,
                             const std::optional<QBrush>& fill, double x0) const;
    void dropDecorationsBeyond(int columnCount);
    void hideErrorBound(int column);
    void releaseErrorBounds(const ErrorBars& removed);
    void setFill(Fill fill);
    [[nodiscard]] bool isErrorBound(int column) const;
    void decorationsChanged();
    [[nodiscard]] bool fillDrawable(const Fill& fill, int columnCount) const;
    [[nodiscard]] std::vector<qcp::fill::StripPoint> fillRows(const Fill& fill,
                                                              const QCPDataSource& ds,
                                                              qsizetype begin,
                                                              qsizetype end) const;
    [[nodiscard]] std::vector<qcp::fill::StripPoint>
    shapeFillRows(QCPDrawContext& context, const Fill& fill,
                  std::vector<qcp::fill::StripPoint> rows) const;
    //! Whether \a row of \a ds is in \a column's selection; a resampled row by its key.
    [[nodiscard]] bool rowIsSelected(int column, const QCPDataSource& ds,
                                     qsizetype row) const;
    //! Whether \a key lies between the first and last keys of a range of \a column's selection.
    [[nodiscard]] bool keyIsSelected(int column, double key) const;
    //! One flag per vertex of \a line: by its row in the data (\a rows), or by its key when \a ds is
    //! resampled. A break follows the vertex before.
    [[nodiscard]] std::vector<char> selectedVertices(int column,
                                                     const QCPDataSource& ds,
                                                     const std::vector<QPointF>& line,
                                                     const std::vector<qsizetype>& rows) const;
    //! Records one component: its line in runs of equally selected rows, then its markers.
    //! \a rows holds the row of the graph's data each vertex came from when asked for, else
    //! nothing; -1 for a break, or when resampled bins kept no origins. Never a row of the bins.
    void recordComponent(QCPDrawContext& context, int column, std::vector<QPointF> line,
                         const std::vector<qsizetype>& rows, const QCPDataSource& ds,
                         bool coloured, double impulseBaseline) const;
    //! The pixels of one unit of the key's scale space, or 0 when every row has a vertex of its own.
    [[nodiscard]] double thinnedPixelsPerScale(const QCPDrawContext& context, const QCPDataSource& ds) const;
    //! The selected rows in view that the line does not show as selected: one row has no segment, and some
    //! have no vertex.
    [[nodiscard]] std::vector<qcp::algo::IndexRange> loneSelectedRows(
        const QCPDrawContext& context, int column, const QCPDataSource& ds,
        const std::vector<QPointF>& line, const std::vector<qsizetype>& rows,
        const std::vector<char>& selected) const;
    void recordLoneRows(QCPDrawContext& context, int column, const std::vector<qcp::algo::IndexRange>& lone,
                        bool coloured, double impulseBaseline, double pixelsPerScale) const;
    //! Records \a line in \a style with \a pen; \a dataIdx, when not empty, colours it.
    void recordLine(QCPDrawContext& context, LineStyle style, std::vector<QPointF> line,
                    const QVector<qsizetype>& dataIdx, QPen pen,
                    double impulseBaseline) const;
    //! The markers of \a column's rows, the selected ones in the selected style and over the others.
    void recordMarkers(QCPDrawContext& context, int column, bool coloured) const;
    //! Without a value when each of \a rows gets a marker.
    [[nodiscard]] std::optional<qcp::algo::MarkerCells> markerCells(const QCPDrawContext& context,
                                                                    qcp::algo::IndexRange rows) const;
    [[nodiscard]] qcp::algo::IndexRange rowsInWindow(const QCPDrawContext& context) const;
    [[nodiscard]] bool hasMarkerIn(int column, qcp::algo::IndexRange rows) const;
    //! Whether the user styled or replaced the selection decorator: then it draws the selection,
    //! not the components' selected pens.
    [[nodiscard]] bool decoratorIsTheUsers() const;
    [[nodiscard]] QPen selectedLinePen(const QCPLineComponent& comp) const;
    [[nodiscard]] QCPScatterStyle selectedMarkerStyle(const QCPLineComponent& comp) const;
    //! A decorator subclass's own decoration (the bracket), after the lines.
    void recordSelectionDecoration(QCPDrawContext& context) const;
    void recordFills(QCPDrawContext& context, const QCPDataSource& ds, qsizetype begin,
                     qsizetype end) const;
    [[nodiscard]] bool errorBarsDrawable(const ErrorBars& spec, int columnCount) const;
    [[nodiscard]] QPen errorBarPen(const ErrorBars& spec) const;
    [[nodiscard]] std::vector<qcp::errorbars::Bar>
    errorBarRows(const ErrorBars& spec, const QCPDataSource& ds, qsizetype begin,
                 qsizetype end) const;
    [[nodiscard]] bool errorBarsFitInView(std::span<const qcp::errorbars::Bar> bars,
                                          double minSpacingPx) const;
    [[nodiscard]] std::vector<qcp::fill::StripPoint>
    errorBandRows(const ErrorBars& spec, const QCPDataSource& ds, qsizetype begin,
                  qsizetype end) const;
    void recordErrorBars(QCPDrawContext& context, const QCPDataSource& ds,
                         bool rawRows, qsizetype begin, qsizetype end) const;
    [[nodiscard]] DrawnRows drawnRows(bool exporting, double beside) const;
    [[nodiscard]] DrawnRows exportedRows() const;
    [[nodiscard]] std::shared_ptr<qcp::algo::RowSummary> summaryOfTheShownRows() const;
    [[nodiscard]] std::shared_ptr<qcp::algo::RowSummary> summaryForExport() const;
    //! Without a source when the view holds so few rows that they are drawn themselves.
    [[nodiscard]] DrawnRows binsOf(const qcp::algo::RowSummary& summary, const ViewportParams& view,
                                   double beside) const;
    void setSummary(std::shared_ptr<qcp::algo::RowSummary> summary);
    //! What the bins depend on: the shown keys, the key scale and the length of the key axis.
    [[nodiscard]] ViewportParams viewToBin() const;
    [[nodiscard]] bool binsFitTheView(double beside) const;
    void fitBinsToTheView(double beside) const;
    void onViewportChanged();
    void redrawMovedLines();
    void onKeyScaleChanged();
    void restartL1Cache();
    void bakeL1Transform(const QCPDataSource& src);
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
    [[nodiscard]] const std::shared_ptr<QCPDataSource>& editedSource() const
    {
        return mPendingSource ? mPendingSource : mDataSource;
    }

    [[nodiscard]] bool keepsItsRows() const
    {
        return editedSource() && editedSource() == mKeptSource.lock();
    }

    //! setData() with the doubles it has read.
    void setRows(std::vector<double> keys, std::vector<std::vector<double>> columns,
                 bool alreadySorted);

    //! setData() with containers of other numbers.
    template <typename Keys, typename Column>
    void keepRows(Keys keys, std::vector<Column> columns, bool alreadySorted)
    {
        QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, );
        QCP_CHECK_OR_RETURN(qcp::detail::areRows(keys, columns), QCPGrowableDataSource::badRows);
        if (!alreadySorted)
            qcp::detail::sortRows(keys, columns);
        setKeptSource(
            std::make_shared<QCPSoADataSource<Keys, Column>>(std::move(keys), std::move(columns)));
    }

    void setKeptSource(std::shared_ptr<QCPDataSource> source);
    //! What every addData() does with its rows.
    void addRows(std::span<const double> keys, const std::vector<std::span<const double>>& columns,
                 bool alreadySorted);
    //! Runs \a edit, of \a rows more rows, after the copy of the kept rows it needs.
    void editACopy(qsizetype rows, const std::function<void()>& edit);
    //! Whether an edit would find rows, but none that the graph owns. Not for a graph that refuses edits.
    [[nodiscard]] bool viewsItsRows() const;
    [[nodiscard]] bool waitForOwnRows(qsizetype rows); // see qcp::detail::waitForOwnRows()
    [[nodiscard]] bool ownRowsNow(qsizetype rows); // see qcp::detail::ownRowsNow()
    //! False, and nothing changes, when \a copy was not made.
    [[nodiscard]] bool takeOver(QCPGrowableDataSource::RoomCopy& copy);
    void makeOnAWorker(QCPGrowableDataSource::RoomCopy toMake);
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

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    Ret setData(K&& keys, V&& values, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& o)
            { o.setData(std::forward<K>(keys), std::forward<V>(values), alreadySorted); });
    }

    template <QCPNumberRange K = qcp::Doubles, QCPColumns C>
    Ret setData(K&& keys, C&& columns, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& o)
            { o.setData(std::forward<K>(keys), std::forward<C>(columns), alreadySorted); });
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    Ret addData(const K& keys, const V& values, bool alreadySorted = false)
    {
        return this->apply([&](T& o) { o.addData(keys, values, alreadySorted); });
    }

    template <QCPNumberRange K = qcp::Doubles, QCPColumns C>
    Ret addData(const K& keys, const C& columns, bool alreadySorted = false)
    {
        return this->apply([&](T& o) { o.addData(keys, columns, alreadySorted); });
    }

    Ret addData(double key, double value)
    {
        return this->apply([&](T& o) { o.addData(key, value); });
    }

    Ret addData(double key, std::span<const double> values)
    {
        return this->apply([&](T& o) { o.addData(key, values); });
    }

    Ret setDataSource(std::shared_ptr<QCPDataSource> source)
    {
        return this->apply([&](T& o) { o.setDataSource(std::move(source)); });
    }

    Ret setDataSource(std::unique_ptr<QCPDataSource> source)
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

    Ret setComponentFill(const QCPGraph::Fill& fill)
    {
        return this->apply([&](T& o) { o.setComponentFill(fill); });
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

    Ret setBaseline(double value)
    {
        return this->apply([&](T& o) { o.setBaseline(value); });
    }

    Ret setGapThreshold(double threshold)
    {
        return this->apply([&](T& o) { o.setGapThreshold(threshold); });
    }
    Ret setComponentErrorBars(const QCPGraph::ErrorBars& bars)
    {
        return this->apply([&](T& o) { o.setComponentErrorBars(bars); });
    }
    Ret setColorScale(const QCPHandle<QCPColorScale>& colorScale)
    {
        return this->apply([&](T& o) { o.setColorScale(colorScale); });
    }
};
