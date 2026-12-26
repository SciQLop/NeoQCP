#pragma once
#include "../handle-fwd.h"
#include "plottable.h"
#include <data-adapters.h>
#include <datasource/async-pipeline.h>
#include <datasource/held-rows.h>
#include <datasource/histogram-binner-1d.h>
#include <datasource/rows-feed.h>
#include <drawable.h>
#include <QColor>
#include <QPen>
#include <QList>
#include <memory>
#include <optional>
#include <vector>

//! A 1-D histogram of every value column of a multi data source, with shared bin edges.
//! Binning runs in the background; pre-binned data (setBinned) bypasses the pipeline.
//! Bins follow the key axis scale, also on an axis given later with setKeyAxis: a scale
//! change forgets the edges and bins again.

class QCPHistogram1DOps;

class QCP_LIB_DECL QCPHistogram : public QCPPlottable
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPHistogram)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(int bins READ bins WRITE setBins NOTIFY binsChanged)
    Q_PROPERTY(QCP::HistogramNormalization normalization READ normalization WRITE setNormalization
                   NOTIFY normalizationChanged)
    Q_PROPERTY(Style style READ style WRITE setStyle NOTIFY styleChanged)
    Q_PROPERTY(QList<QColor> columnColors READ columnColors WRITE setColumnColors NOTIFY
                   columnColorsChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPHistogramOps<T>;

    enum Style { sBars, sStep };
    Q_ENUM(Style)

    QCPHistogram();
    ~QCPHistogram() override;

    //! What a worker thread sends data through (see QCPRowsFeed). Called on the plot's thread. It is not
    //! connected when the plottable is already removed.
    [[nodiscard]] QCPRowsFeed<QCPHistogram> feed();

    // The values to count. A NaN is counted nowhere. The new bars come in the background; then
    // histogramReady() and dataCommitted() are sent. Calls that come faster than the bars share one
    // dataCommitted(): it says that the bars show all the values given so far.
    //! One histogram per column; the columns have the same size.
    void setData(std::vector<std::vector<double>> columns);
    void setData(const QVector<double>& values);
    template <QCPNumbersOnly V>
    void setData(const V& values)
    {
        std::vector<std::vector<double>> column;
        column.push_back(qcp::toDoubles(values));
        setData(std::move(column));
    }
    template <QCPColumns C>
    void setData(const C& columns)
    {
        setData(qcp::detail::toColumnsOfDoubles(columns));
    }

    //! More values, of a histogram that has its own: values given by setDataSource() or viewData() can be
    //! replaced, not edited.
    void addData(double value);
    void addData(const QVector<double>& values);
    //! More values for each column.
    void addData(std::vector<QVector<double>> columns);
    template <QCPNumbersOnly V>
    void addData(const V& values)
    {
        addData(qcp::detail::toContainer<QVector<double>>(values));
    }
    template <QCPColumns C>
    void addData(const C& columns)
    {
        std::vector<QVector<double>> copies;
        for (const std::vector<double>& column : qcp::detail::toColumnsOfDoubles(columns))
            copies.emplace_back(column.begin(), column.end());
        addData(std::move(copies));
    }
    //! Forgets the oldest \a count values of each column.
    void removeFirst(qsizetype count);

    //! Counts the caller's own array, or one array per column, without a copy. They must stay still until
    //! the \a keeper is let go.
    template <typename V>
        requires qcp::detail::ViewableArray<V>
    void viewData(V&& values, qcp::Keeper keeper)
    {
        viewData(std::vector { qcp::detail::viewOf(values) }, std::move(keeper));
    }
    template <typename V>
    void viewData(std::vector<std::span<const V>> columns, qcp::Keeper keeper)
    {
        if (mRows.viewColumns(std::move(columns), std::move(keeper)))
            countRows();
    }

    void setDataSource(std::shared_ptr<QCPMultiDataSource> source);
    //! Bars with the given edges; heights[c] has edges.size() - 1 entries for every column.
    void setBinned(std::vector<double> edges, std::vector<std::vector<double>> heights);
    void setBins(int bins);
    //! nullopt = automatic edges, fixed on the first data and only widened afterwards.
    void setFixedRange(std::optional<QCPRange> range);
    void setNormalization(QCP::HistogramNormalization norm);
    void setStyle(Style style);
    void setColumnColors(const QList<QColor>& colors);
    //! Forget the automatic edges: the next data sets them again.
    void resetEdges();

    [[nodiscard]] int bins() const { return mBins; }
    [[nodiscard]] std::optional<QCPRange> fixedRange() const { return mFixedRange; }
    [[nodiscard]] QCP::HistogramNormalization normalization() const { return mNormalization; }
    [[nodiscard]] Style style() const { return mStyle; }
    [[nodiscard]] QList<QColor> columnColors() const { return mColors; }
    //! The drawn result, or nullptr when there is nothing to draw.
    [[nodiscard]] QCPHistogram1DOps histogram() const;
    [[nodiscard]] QCPHistogram1DPipeline& pipeline() { return mPipeline; }

    [[nodiscard]] QCPRange getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                           const QCPRange& inKeyRange = QCPRange()) const override;
    //! The bin heights stand on zero: the fit takes its margin above them, never below.
    [[nodiscard]] QVector<double> stickyValues(QCPDrawnSide side) const override
    {
        return side == QCPDrawnSide::Value ? QVector<double>{0.0} : QVector<double>{};
    }
    [[nodiscard]] double selectTest(const QPointF& pos, bool onlySelectable, QVariant* details = nullptr) const override;

public Q_SLOTS:
    //! Bin again, e.g. after the data changed in place.
    void refreshBinning();

Q_SIGNALS:
    //! Emitted when a re-bin lands, after the data or an axis scale changed.
    void histogramReady();

signals:
    void binsChanged(int bins);
    void normalizationChanged(QCP::HistogramNormalization normalization);
    void styleChanged(QCPHistogram::Style style);
    void columnColorsChanged(const QList<QColor>& columnColors);

protected:
    void draw(QCPDrawContext& context) const override;
    //! One colour of the cycle per column, so the next plottable starts after the last column.
    [[nodiscard]] int cycleSlots() const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    bool pipelineBusy() const override { return mPipeline.isBusy(); }
    //! Turns a binning still in flight into a no-op once this plottable has left the plot.
    void retireParts() override;
    void doSetPipelineScheduler(QCPPipelineScheduler* scheduler) override
    {
        if (scheduler)
            mPipeline.setScheduler(scheduler);
        else
            mPipeline.deferJobs(); // outside a plot the transforms wait, they never block
    }
    [[nodiscard]] bool canProduceContent() const override;
    //! An export bins synchronously, so the screen and export recordings differ.
    [[nodiscard]] bool resolvesForTheExport() const override { return true; }

    void systemDidChange() override { followKeyAxis(); }
    void didLeavePlot() override { disconnect(mKeyScaleLink); }

private:
    void followKeyAxis();
    QMetaObject::Connection mKeyScaleLink;
    qcp::detail::CountedRows mRows;
    //! What the binning reads: the rows as they were at the latest data call. Null without data.
    std::shared_ptr<const QCPMultiDataSource> mDataSource;
    uint64_t mDataGeneration = 0;
    bool mDataAnnounced = true;
    std::shared_ptr<qcp::algo::Histogram1D> mResult;
    std::optional<QCPRange> mFixedRange, mAutoRange;
    int mBins = 64;
    QCP::HistogramNormalization mNormalization = QCP::HistogramNormalization::Count;
    Style mStyle = sBars;
    QList<QColor> mColors;
    QCPHistogram1DPipeline mPipeline;
    // Results of jobs started before the last binning change or setBinned are dropped.
    uint64_t mAcceptedGeneration = 0;
    //! The key scale the binning was made for: a new key axis, or a scaleChanged that was
    //! blocked, leaves it behind, and draw() catches up.
    QCPScale mBinnedKeyScale;
    bool mResetQueued = false;
    //! The key scale a stale-scale reset is in flight for.
    std::optional<QCPScale> mResetForScale;

    [[nodiscard]] QCPScale keyScale() const;
    [[nodiscard]] bool autoEdges() const;
    [[nodiscard]] bool scaleIsStale() const;
    [[nodiscard]] std::shared_ptr<qcp::algo::Histogram1D> pipelineResult() const;
    void installTransform();
    //! False when the data gives no bars to draw.
    [[nodiscard]] bool binForExport();
    void queueResetEdges();
    void resetForTheStaleScale();
    [[nodiscard]] bool coversAutoEdges(const qcp::algo::Histogram1D& h) const;
    void onPipelineFinished(uint64_t generation);
    void storeResult(std::shared_ptr<qcp::algo::Histogram1D> result);
    void takeResult(std::shared_ptr<qcp::algo::Histogram1D> result);
    void clearResult();
    void countRows();
    void announceData();
    void rememberEdges();
    void requestReplot();

    struct ColumnLook { QColor fill; QPen outline; };
    [[nodiscard]] ColumnLook columnLook(int column) const;
    void recordRects(QCPDrawContext& context, int column, const QPen& pen, const QBrush& brush) const;
    void recordBars(QCPDrawContext& context, int column, const ColumnLook& look) const;
    void recordStep(QCPDrawContext& context, int column, const ColumnLook& look) const;
    [[nodiscard]] double baseValue(QCPDrawContext& context) const;
    [[nodiscard]] static bool drawableHeight(double height, bool log);
    [[nodiscard]] static bool absentHeight(double height, bool log);
};

//! Sends data to a \ref QCPHistogram from any thread.
using QCPHistogramFeed = QCPRowsFeed<QCPHistogram>;

// The fluent handle of a QCPHistogram; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPHistogramOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPHistogramOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPHistogramOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    //! The values, or columns of values, as QCPHistogram::setData() takes them.
    template <typename D>
        requires QCPNumberRange<D> || QCPColumns<D>
    Ret setData(const D& data)
    {
        return this->apply([&](T& o) { o.setData(data); });
    }
    Ret setDataSource(std::shared_ptr<QCPMultiDataSource> source)
    {
        return this->apply([&](T& o) { o.setDataSource(std::move(source)); });
    }

    Ret setBins(int bins)
    {
        return this->apply([&](T& o) { o.setBins(bins); });
    }

    Ret setStyle(QCPHistogram::Style style)
    {
        return this->apply([&](T& o) { o.setStyle(style); });
    }
    Ret setBinned(std::vector<double> edges, std::vector<std::vector<double>> heights)
    {
        return this->apply([&](T& p) { p.setBinned(std::move(edges), std::move(heights)); });
    }
    Ret setFixedRange(std::optional<QCPRange> range)
    {
        return this->apply([&](T& p) { p.setFixedRange(std::move(range)); });
    }
    Ret setNormalization(QCP::HistogramNormalization norm)
    {
        return this->apply([&](T& p) { p.setNormalization(norm); });
    }
    Ret setColumnColors(const QList<QColor>& colors)
    {
        return this->apply([&](T& p) { p.setColumnColors(colors); });
    }

};



/*!
  The bins a histogram draws. The counts are copies: a histogram rebuilds its result on the next
  data change, so a reference would not outlive the read.
*/
class QCPHistogram1DOps : public QCPPartHandle<QCPHistogram, const qcp::algo::Histogram1D>
{
public:
    using Base = QCPPartHandle<QCPHistogram, const qcp::algo::Histogram1D>;
    using Base::Base;

    [[nodiscard]] int binCount() const
    {
        return this->read(0, [](const qcp::algo::Histogram1D& result) {
            return static_cast<int>(result.heights.empty() ? 0 : result.heights.front().size());
        });
    }

    [[nodiscard]] std::vector<double> edges() const
    {
        return this->read(std::vector<double> {},
                          [](const qcp::algo::Histogram1D& result) { return result.edges; });
    }

    [[nodiscard]] std::vector<std::vector<double>> heights() const
    {
        return this->read(std::vector<std::vector<double>> {},
                          [](const qcp::algo::Histogram1D& result) { return result.heights; });
    }

    [[nodiscard]] std::vector<int> counted() const
    {
        return this->read(std::vector<int> {},
                          [](const qcp::algo::Histogram1D& result) { return result.counted; });
    }

    [[nodiscard]] QCPScale scale() const
    {
        return this->read(QCPScale {}, [](const qcp::algo::Histogram1D& result) { return result.scale; });
    }
};
