#pragma once
#include "../handle-fwd.h"
#include "plottable.h"
#include "plottable1d.h"
#include "intervals-algo.h"
#include "../datasource/rows-feed.h"
#include "lane-layout.h"
#include <QKeyEvent>
#include <QPointer>
#include <optional>

struct QCPIntervalEdit
{
    qint64 id;
    double start, stop;
    int lane;
};
Q_DECLARE_METATYPE(QCPIntervalEdit)

//! Sends intervals to a \ref QCPIntervals from any thread.
class QCP_LIB_DECL QCPIntervalsFeed : public QCPDataFeed
{
public:
    QCPIntervalsFeed() = default;

    //! Invalid columns throw std::invalid_argument here, on the calling thread. Empty ids are
    //! numbered when the call reaches the plot; a clash with a row already there is misuse there.
    void setData(qcp::intervals::Columns columns) const;
    void addData(qcp::intervals::Columns columns) const;
    void removeDataBefore(double key) const;
    void removeDataAfter(double key) const;
    void removeData(double from, double to) const;
    void clearData() const;

private:
    friend class QCPIntervals;
    QCPIntervalsFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, QCPPlottable* plottable)
            : QCPDataFeed(std::move(channel), plottable)
    {
    }
};

class QCP_LIB_DECL QCPIntervals : public QCPPlottable, public QCPPlottableInterface1D
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPIntervals)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(StackMode stackMode READ stackMode WRITE setStackMode NOTIFY stackModeChanged)
    Q_PROPERTY(
        bool forbidOverlap READ forbidOverlap WRITE setForbidOverlap NOTIFY forbidOverlapChanged)
    Q_PROPERTY(Style style READ style WRITE setStyle NOTIFY styleChanged)
    Q_PROPERTY(QVector<qsizetype> selectedRows READ selectedRows WRITE setSelectedRows NOTIFY
                   selectedRowsChanged)
    Q_PROPERTY(bool editable READ editable WRITE setEditable NOTIFY editableChanged)
    Q_PROPERTY(EditModes editModes READ editModes WRITE setEditModes NOTIFY editModesChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPIntervalsOps<T>;

    //! The layout is made with add<QCPLaneLayout>() and shared by the intervals that take its handle.
    QCPIntervals(QCPHandle<QCPLaneLayout> layout = {},
                 QCP::Capabilities required = QCP::capRectangular | QCP::capStraightKey
                     | QCP::capLanes);
    //! The columns, as setData() takes them: one bar per row.
    QCPIntervals(qcp::intervals::Columns columns, QCPHandle<QCPLaneLayout> layout = {});
    ~QCPIntervals() override;

    void setData(qcp::intervals::Columns columns);
    //! Appends rows; throws std::invalid_argument like setData. An id already present in the
    //! timeline is misuse, reported and ignored. Leaves the rows as they were on either.
    void addData(qcp::intervals::Columns columns);
    //! Removes the rows whose start is below \a key.
    void removeDataBefore(double key);
    //! Removes the rows whose start is above \a key.
    void removeDataAfter(double key);
    //! Removes the rows whose start lies in [\a from, \a to], both bounds included.
    void removeData(double from, double to);
    void clearData();
    //! What a worker thread sends data through (see QCPIntervalsFeed). Called on the plot's thread. It is
    //! not connected when the plottable is already removed.
    [[nodiscard]] QCPIntervalsFeed feed();
    [[nodiscard]] const qcp::intervals::Columns& columns() const { return mColumns; }
    [[nodiscard]] qsizetype rowCount() const { return mColumns.start.size(); }
    [[nodiscard]] QCPHandle<QCPLaneLayout> laneLayout() const
    {
        return QCPHandle<QCPLaneLayout>(mLayout);
    }

    void setCategoryColors(const QVector<QColor>& colors);
    //! Names of the category indices, for the legend.
    void setCategoryNames(const QStringList& names);
    //! (name, colour) of each category the data uses: setCategoryOrder() first, then first seen.
    [[nodiscard]] std::vector<std::pair<QString, QColor>> legendEntries() const;
    [[nodiscard]] QColor categoryColor(int category) const;
    //! How many times the bars were recorded: the recording is their only cache.
    [[nodiscard]] quint64 buildCount() const { return mCore.recordingCount(); }
    //! The overlay the labels and lane names go on: one layer above the bars' own.
    [[nodiscard]] QCPHandle<QCPLayer> labelLayer() const;
    [[nodiscard]] QList<QCPHandle<QCPLayer>> dependentLayers() const override;
    //! The recording's key beyond its own setters: the wave shading is inked in the key axis's tick
    //! label colour, which a theme or setTickLabelColor changes without touching the plottable.
    [[nodiscard]] quint64 dependencyRevision() const override;

    enum class HitPart { None, Empty, Body, LeftEdge, RightEdge };
    Q_ENUM(HitPart)

    struct Hit
    {
        qsizetype row = -1;
        int lane = -1;
        HitPart part = HitPart::None;
    };

    enum class EditMode
    {
        Move = 0x01,
        Resize = 0x02,
        ChangeLane = 0x04,
        Create = 0x08,
        Delete = 0x10
    };
    Q_ENUM(EditMode)
    Q_DECLARE_FLAGS(EditModes, EditMode)
    Q_FLAG(EditModes)

    enum class SnapMode { None, Edges, Step, Times };
    Q_ENUM(SnapMode)
    //! Style::Bars: plain coloured bars. Style::Wave: a logic-analyzer look, with angled
    //! bus-value ends, an idle line through each lane and every other lane shaded.
    enum class Style { Bars, Wave };
    Q_ENUM(Style)
    //! How a lane's intervals are split into sub-rows. StackMode::None: one row, overlaps
    //! drawn over each other. StackMode::Time: overlapping intervals go into the first
    //! free sub-row. StackMode::Category: one fixed sub-row per category, ordered by
    //! setCategoryOrder() then first seen.
    enum class StackMode { None, Time, Category };
    Q_ENUM(StackMode)
    void setStackMode(StackMode mode);
    [[nodiscard]] StackMode stackMode() const { return mStack; }
    //! Category indices to stack first, in this order (StackMode::Category).
    void setCategoryOrder(std::vector<int> order);
    [[nodiscard]] const std::vector<int>& categoryOrder() const { return mCategoryOrder; }
    //! Move, resize, create and nudges stop at the neighbouring block's edge in the same row
    //! (same lane; same lane and category with StackMode::Category), so an edit never overlaps one.
    void setForbidOverlap(bool forbid);
    [[nodiscard]] bool forbidOverlap() const { return mForbid; }
    //! Each sub-row's name and box when stacking by category, for drawing and tests.
    [[nodiscard]] const std::vector<std::pair<QRectF, QString>>& rowNames() const { return mRowNames; }

    void setStyle(Style style);
    [[nodiscard]] Style style() const { return mStyle; }

    using QCPPlottable::hitTest; // the base's recording hit test stays reachable
    [[nodiscard]] Hit hitTest(const QPointF& pos) const;
    [[nodiscard]] QVector<qsizetype> selectedRows() const;
    [[nodiscard]] QVector<qint64> selectedIds() const;
    void setSelectedRows(const QVector<qsizetype>& rows);
    [[nodiscard]] QVector<qsizetype> rowsWithIds(const QVector<qint64>& ids) const;
    [[nodiscard]] std::optional<QPointF> pixelOf(double key, int lane) const;

    void setEditable(bool editable);
    [[nodiscard]] bool editable() const { return mEditable; }
    void setEditModes(EditModes modes);
    [[nodiscard]] EditModes editModes() const { return mEditModes; }
    void setSnap(SnapMode mode, double step = 0);
    [[nodiscard]] SnapMode snapMode() const { return mSnap; }
    [[nodiscard]] double snapStep() const { return mSnapStep; }
    //! Snap dragged edges to these keys only (e.g. orbit events); sets the SnapMode::Times mode.
    void setSnapTimes(std::vector<double> times);
    [[nodiscard]] const std::vector<double>& snapTimes() const { return mSnapTimes; }

    //! What a press at \a pos would do: start a rubber band with Shift held, else, when editable,
    //! move a bar, resize it, or create one.
    [[nodiscard]] std::optional<Qt::CursorShape>
    hoverCursor(const QPointF& pos, Qt::KeyboardModifiers modifiers) const override;
    [[nodiscard]] bool gestureActive() const { return mGesture.has_value(); }

    //! Takes the keys its plot offers through \ref QCustomPlot::keyPress: Escape cancels a drag,
    //! the arrows nudge and Delete asks for a deletion, each when the edit modes allow it.
    void handleKeyPress(QKeyEvent* event);

    //! A change that remakes the bars repaints the labels too: they live on a layer of their own.
    void update() override;

    [[nodiscard]] double selectTest(const QPointF& pos, bool onlySelectable,
                      QVariant* details = nullptr) const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange,
                         QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                           const QCPRange& inKeyRange = QCPRange()) const override;

    // QCPPlottableInterface1D
    [[nodiscard]] qsizetype dataCount() const override { return rowCount(); }
    [[nodiscard]] virtual double dataMainKey(qsizetype index) const override { return mColumns.start[index]; }
    [[nodiscard]] virtual double dataSortKey(qsizetype index) const override { return mColumns.start[index]; }
    [[nodiscard]] virtual double dataMainValue(qsizetype index) const override { return mColumns.lane[index]; }
    [[nodiscard]] virtual QCPRange dataValueRange(qsizetype index) const override
    {
        return QCPRange(mColumns.lane[index], mColumns.lane[index]);
    }
    [[nodiscard]] QPointF dataPixelPosition(qsizetype index) const override
    {
        return pixelOf(mColumns.start[index], mColumns.lane[index]).value_or(QPointF());
    }
    [[nodiscard]] bool sortKeyIsMainKey() const override { return false; }
    [[nodiscard]] QCPDataSelection selectTestRect(const QRectF& rect, bool onlySelectable) const override;
    [[nodiscard]] qsizetype findBegin(double sortKey, bool expandedRange = true) const override;
    [[nodiscard]] qsizetype findEnd(double sortKey, bool expandedRange = true) const override;

Q_SIGNALS:
    void intervalsEdited(const QVector<QCPIntervalEdit>& edits);
    //! \a category is the category of the row it was drawn in (stacking by category), else -1.
    void intervalCreated(double start, double stop, int lane, int category);
    void deleteRequested(const QVector<qint64>& ids);

signals:
    void stackModeChanged(QCPIntervals::StackMode stackMode);
    void forbidOverlapChanged(bool forbidOverlap);
    void styleChanged(QCPIntervals::Style style);
    void selectedRowsChanged(const QVector<qsizetype>& selectedRows);
    void editableChanged(bool editable);
    void editModesChanged(QCPIntervals::EditModes editModes);

protected:
    QCPPlottableInterface1D* doInterface1D() override { return this; }
    void doAddToLegend(QCPLegend* legend) override;
    void doRemoveFromLegend(QCPLegend* legend) const override;

    //! The label layer, raw: the area marks it dirty with the plottable's own.
    [[nodiscard]] QList<QCPLayer*> dependentLayersRaw() const override;

    void draw(QCPDrawContext& context) const override;
    //! No colour of its own to take from the cycle: it draws its own palette or its own black.
    [[nodiscard]] int cycleSlots() const override { return 0; }

    void drawLegendIcon(QCPDrawContext& icon) const override;
    void emitSelectionChanged() override;
    //! Makes the lane labels' layerable once a plot takes this plottable.
    void systemDidChange() override;
    void didLeavePlot() override;

    //! Listens to the keys of the plot that took this plottable; a move rebinds the listener.
    void parentPlotInitialized(QCustomPlot* parentPlot) override;

    //! Runs the edit \a key stands for on the selected rows; false when it edits nothing here.
    [[nodiscard]] bool takeKey(int key);

    void followArrivalLayout();
    void followLaneLayout();
    void regroupIfLanesWereAdded();
    void updateSubRows();
    [[nodiscard]] int subRowOf(qsizetype row) const { return mSubRow.empty() ? 0 : mSubRow[row]; }
    //! The vertical band of sub-row \a subRow of \a lane (the whole lane when not stacking).
    [[nodiscard]] std::optional<QCPLaneBand> rowBand(int lane, int subRow) const;
    //! The bars to draw now, merged per pixel and in the current lane bands: the geometry both the
    //! recording and the labels are made of.
    [[nodiscard]] std::vector<qcp::intervals::PixelBar> mergedBars() const;
    //! The bars to label: the ones the last recording made, when they still describe this view.
    [[nodiscard]] const std::vector<qcp::intervals::PixelBar>& labelBars();
    void appendLaneBars(std::vector<qcp::intervals::PixelBar>& bars, int lane,
                        const QCPLaneBand& band) const;
    [[nodiscard]] bool sameLabelAsLastBar(const std::vector<qcp::intervals::PixelBar>& bars,
                                          qsizetype row) const;
    void recordBar(QCPDrawContext& context, const qcp::intervals::PixelBar& bar) const;
    void appendLaneBackdrops(QCPDrawContext& context) const;
    [[nodiscard]] QPolygonF barShape(const qcp::intervals::PixelBar& bar) const;
    [[nodiscard]] QColor fillColor(int category) const;
    void appendLabelRect(const qcp::intervals::PixelBar& bar);
    void drawLabels(QCPPainter* painter);
    void drawLaneNames(QCPPainter* painter) const;
    [[nodiscard]] bool drawsLaneNames() const;
    [[nodiscard]] double fillOpacity() const;

    void selectEvent(QMouseEvent* event, bool additive, const QVariant& details,
                     bool* selectionStateChanged) override;
    void deselectEvent(bool* selectionStateChanged) override;
    void mousePressEvent(QMouseEvent* event, const QVariant& details) override;
    void mouseMoveEvent(QMouseEvent* event, const QPointF& startPos) override;
    void mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos) override;

    [[nodiscard]] QRectF barRect(qsizetype row) const;
    [[nodiscard]] bool siblingHasBarAt(const QPointF& pos) const;
    [[nodiscard]] bool pressIsOurs(const Hit& hit, const QPointF& pos) const;
    [[nodiscard]] QVector<qsizetype> rowsInRect(const QRectF& rect) const;
    void drawSelection(QCPPainter* painter) const;

    struct Gesture
    {
        enum Kind { Move, ResizeLeft, ResizeRight, Create } kind;
        QPointF pressPos;
        double pressKey = 0;
        int pressLane = -1;
        std::vector<qcp::intervals::DraggedRow> rows; // the grabbed row first
        std::vector<double> snapCandidates;
        std::vector<qcp::intervals::Edit> preview;
        bool moved = false;
    };

    [[nodiscard]] static qcp::intervals::DragKind dragKind(Gesture::Kind kind);
    [[nodiscard]] std::optional<Gesture::Kind> gestureKindFor(const Hit& hit) const;
    [[nodiscard]] bool startGesture(const Hit& hit, const QPointF& pos);
    void updateGesture(const QPointF& pos);
    void finishGesture();
    [[nodiscard]] std::vector<qcp::intervals::DraggedRow> draggedRowsFor(const Hit& hit, Gesture::Kind kind) const;
    [[nodiscard]] std::vector<double> snapCandidatesExcluding(const std::vector<qcp::intervals::DraggedRow>& rows) const;
    [[nodiscard]] double snappedDelta(double raw) const;
    [[nodiscard]] double snappedToStep(double key) const;
    [[nodiscard]] int laneStepsTo(const QPointF& pos) const;
    [[nodiscard]] double keysPerPixels(double px) const;
    void markLayersDirty();
    //! False, and one misuse the first time, while there is no lane layout (none given, or
    //! deleted): such a timeline draws and edits nothing.
    [[nodiscard]] bool hasLaneLayout() const;
    //! Both axes and the lane layout, each loss reported once: what drawing and editing need.
    [[nodiscard]] bool laidOut() const { return mSystem && hasLaneLayout(); }
    [[nodiscard]] bool changesAnyRow(const std::vector<qcp::intervals::Edit>& edits) const;
    void emitEdits(const std::vector<qcp::intervals::Edit>& edits);
    void drawPreview(QCPPainter* painter) const;
    [[nodiscard]] bool nudge(int keySteps, int laneSteps);
    struct Shift
    {
        double dt;
        int laneSteps;
    };
    [[nodiscard]] Shift withoutOverlaps(const std::vector<qcp::intervals::DraggedRow>& rows,
                                        qcp::intervals::DragKind kind, Shift wanted) const;
    [[nodiscard]] double createWithoutOverlaps(double pressKey, int lane, std::optional<int> category,
                                               double dt) const;
    [[nodiscard]] std::optional<int> categoryRowAt(int lane, double across) const;
    [[nodiscard]] std::vector<qcp::intervals::Span>
    obstaclesIn(int lane, const std::vector<qcp::intervals::DraggedRow>& dragged,
                std::optional<int> category) const;
    [[nodiscard]] std::optional<int> rowCategory(qsizetype row) const;
    void appendRowNames(const QRect& axisRect);

    bool mEditable = false;
    EditModes mEditModes = EditModes(EditMode::Move) | EditMode::Resize;
    SnapMode mSnap = SnapMode::None;
    double mSnapStep = 0;
    std::vector<double> mSnapTimes; // sorted
    std::optional<Gesture> mGesture;

    std::optional<QRectF> mRubberBand;

    QPointer<QCPLaneLayout> mLayout;
    //! The plot whose \ref QCustomPlot::keyPress this plottable listens to: it moves with the plot.
    QPointer<QCustomPlot> mKeyPlot;
    //! The layout whose changed() this plottable listens to, so a new one replaces the old listen.
    QPointer<QCPLaneLayout> mFollowedLayout;
    //! A layout the caller gave: never replaced, wherever the plottable goes.
    bool mCallerLayout = false;
    mutable bool mReportedNoLayout = false; // one misuse per loss, not one per call
    qcp::intervals::Columns mColumns;
    std::vector<qcp::intervals::LaneRows> mLanes;
    QVector<QColor> mCategoryColors;
    QStringList mCategoryNames;
    struct LabelRect
    {
        QRectF rect;
        qsizetype row;
        QString text;
    };
    std::vector<LabelRect> mLabelRects;
    // The bars of the last recording, kept for the label layer so that it does not scan them again
    // in the same frame; the transform they were made for says whether they still describe this
    // view (a pan, a zoom or a resize makes them stale, and the layer scans as before).
    mutable std::vector<qcp::intervals::PixelBar> mRecordedBars;
    mutable QCPTransform mRecordedBarsTransform;
    mutable bool mRecordedBarsValid = false;
    Style mStyle = Style::Bars;
    StackMode mStack = StackMode::None;
    bool mForbid = false;
    QVector<qsizetype> mNotifiedRows; // selectedRows() as last signalled
    std::vector<int> mCategoryOrder;
    std::vector<int> mSubRow; // per row, when stacking
    std::vector<std::vector<int>> mRowCategories; // per lane, the category of each sub-row (StackMode::Category)
    std::vector<std::pair<QRectF, QString>> mRowNames;
    quint64 mSubRowGeneration = 0;

    // The label layer draws what the plottable's recording does not: lane names, the selection and
    // the preview, all above the bars by their own layer. Stacking alone would no longer need it
    // (a layer replays text recorded after a rect over it), so this is public API plus that content.
    class LabelLayer;
    //! The plot's layerable for this plottable's labels: it dies with the plot, so a move makes a
    //! fresh one.
    QPointer<LabelLayer> mLabelLayer;

private:
    struct KeptGesture
    {
        Gesture gesture;
        std::vector<qint64> draggedIds;
        std::vector<qint64> previewIds;
    };
    [[nodiscard]] bool verticalKey() const;
    [[nodiscard]] QPointF toLogical(const QPointF& screen) const;
    [[nodiscard]] QPointF fromLogical(const QPointF& logical) const;
    [[nodiscard]] QRectF fromLogical(const QRectF& logical) const;
    [[nodiscard]] double alongCoordinate(const QPointF& screen) const;
    [[nodiscard]] double acrossCoordinate(const QPointF& screen) const;
    [[nodiscard]] QRect laneLayoutRect(const QRect& axisRect) const;
    [[nodiscard]] QRectF logicalAxisRect(const QRect& axisRect) const;
    [[nodiscard]] QRectF logicalBarRect(qsizetype row) const;
    void replaceColumns(qcp::intervals::Columns columns, bool keepGesture);
    [[nodiscard]] std::optional<KeptGesture> saveGestureByIds() const;
    [[nodiscard]] std::optional<Gesture> restoreGesture(const KeptGesture& kept) const;

    friend class TestIntervals;
};
Q_DECLARE_OPERATORS_FOR_FLAGS(QCPIntervals::EditModes)

// The fluent handle of an interval plottable; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPIntervalsOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPIntervalsOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPIntervalsOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    // Moves the columns in. Invalid columns throw std::invalid_argument, as QCPIntervals::setData does;
    // empty ids are numbered.
    Ret setData(qcp::intervals::Columns columns)
    {
        return this->apply([&](T& p) { p.setData(std::move(columns)); });
    }
    Ret setCategoryColors(const QVector<QColor>& colors)
    {
        return this->apply([&](T& o) { o.setCategoryColors(colors); });
    }
    Ret setCategoryNames(const QStringList& names)
    {
        return this->apply([&](T& o) { o.setCategoryNames(names); });
    }
    Ret setStackMode(QCPIntervals::StackMode mode)
    {
        return this->apply([&](T& o) { o.setStackMode(mode); });
    }
    Ret setCategoryOrder(std::vector<int> order)
    {
        return this->apply([&](T& o) { o.setCategoryOrder(std::move(order)); });
    }
    Ret setForbidOverlap(bool forbid)
    {
        return this->apply([&](T& o) { o.setForbidOverlap(forbid); });
    }
    Ret setStyle(QCPIntervals::Style style)
    {
        return this->apply([&](T& o) { o.setStyle(style); });
    }
    Ret setSelectedRows(const QVector<qsizetype>& rows)
    {
        return this->apply([&](T& o) { o.setSelectedRows(rows); });
    }
    Ret setEditable(bool editable)
    {
        return this->apply([&](T& o) { o.setEditable(editable); });
    }
    Ret setEditModes(QCPIntervals::EditModes modes)
    {
        return this->apply([&](T& o) { o.setEditModes(modes); });
    }
    Ret setSnap(QCPIntervals::SnapMode mode, double step = 0)
    {
        return this->apply([&](T& o) { o.setSnap(mode, step); });
    }
    Ret setSnapTimes(std::vector<double> times)
    {
        return this->apply([&](T& o) { o.setSnapTimes(std::move(times)); });
    }
};
