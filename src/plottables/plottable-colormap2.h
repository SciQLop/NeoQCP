#pragma once
#include "../handle-fwd.h"
#include "../misuse.h"
#include "plottable-colormapped.h"
#include <axis/axis.h>
#include <datasource/async-pipeline.h>
#include <datasource/cell-span.h>
#include <datasource/keeper.h>
#include <datasource/soa-datasource-2d.h>
#include <drawable.h>
#include <painting/colormap-renderer.h>
#include <painting/contour-overlay.h>
#include <atomic>
#include <memory>
#include <span>
#include <QPen>

class QCPColorScale;
class QCPColorMapData;
class QCPDataSource2DOps;
class TestColorMap;
class TestPipeline;

class QCP_LIB_DECL QCPColorMap2 : public QCPColorMapped
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPColorMap2)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(
        double gapThreshold READ gapThreshold WRITE setGapThreshold NOTIFY gapThresholdChanged)
    Q_PROPERTY(QVector<double> contourLevels READ contourLevels WRITE setContourLevels NOTIFY
                   contourLevelsChanged)
    Q_PROPERTY(QPen contourPen READ contourPen WRITE setContourPen NOTIFY contourPenChanged)
    Q_PROPERTY(bool contourLabelEnabled READ contourLabelEnabled WRITE setContourLabelEnabled NOTIFY
                   contourLabelEnabledChanged)
    Q_PROPERTY(
        bool tightBoundary READ tightBoundary WRITE setTightBoundary NOTIFY tightBoundaryChanged)
    Q_PROPERTY(bool interpolate READ interpolate WRITE setInterpolate NOTIFY interpolateChanged)
    /// \endcond
    friend class QCPDataLocator;
    friend class TestColorMap;
    friend class TestPipeline;

public:
    template <typename T>
    using OpsFor = QCPColorMap2Ops<T>;

    QCPColorMap2();
    ~QCPColorMap2() override;
    //! One point per index of \a x, \a y and \a z, as setData() takes them.
    template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
    QCPColorMap2(XC&& x, YC&& y, ZC&& z) : QCPColorMap2()
    {
        setData(std::forward<XC>(x), std::forward<YC>(y), std::forward<ZC>(z));
    }

    // Data source management
    void setDataSource(std::unique_ptr<QCPDataSource2D> source);
    void setDataSource(std::shared_ptr<QCPDataSource2D> source);
    [[nodiscard]] QCPDataSource2DOps dataSource() const;

    // Owning setData
    template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
    void setData(XC&& x, YC&& y, ZC&& z)
    {
        setDataSource(std::make_shared<QCPSoADataSource2D<
            std::decay_t<XC>, std::decay_t<YC>, std::decay_t<ZC>>>(
            std::forward<XC>(x), std::forward<YC>(y), std::forward<ZC>(z)));
    }

    // Non-owning views
    template <typename X, typename Y, typename Z>
    void viewData(const X* x, qsizetype nx, const Y* y, qsizetype ny, const Z* z, qsizetype nz,
                  qcp::Keeper keeper)
    {
        if (nx < 0 || ny < 0 || nz < 0)
        {
            qcp::reportMisuse(Q_FUNC_INFO, "viewData: sizes must not be negative");
            return;
        }
        setDataSource(std::make_shared<QCPSoADataSource2D<
            std::span<const X>, std::span<const Y>, std::span<const Z>>>(
            std::span<const X>{x, static_cast<std::size_t>(nx)},
            std::span<const Y>{y, static_cast<std::size_t>(ny)},
            std::span<const Z>{z, static_cast<std::size_t>(nz)}, std::move(keeper)));
    }
    template <typename X, typename Y, typename Z>
    void viewData(std::span<const X> x, std::span<const Y> y, std::span<const Z> z,
                  qcp::Keeper keeper)
    {
        setDataSource(std::make_shared<QCPSoADataSource2D<
            std::span<const X>, std::span<const Y>, std::span<const Z>>>(
            x, y, z, std::move(keeper)));
    }

    // Properties
    void setGapThreshold(double threshold);
    [[nodiscard]] double gapThreshold() const { return mGapThreshold; }

    //! Ends the picture at the centres of the outer cells, which are drawn whole otherwise.
    void setTightBoundary(bool enabled);
    [[nodiscard]] bool tightBoundary() const { return mTightBoundary; }

    //! Blends the colours between the centres of the cells, which are drawn sharp otherwise.
    void setInterpolate(bool enabled);
    [[nodiscard]] bool interpolate() const { return mInterpolate; }

    using QCPColorMapped::colorDataBounds;
    [[nodiscard]] QCPRange colorDataBounds(bool& found) const override;
    //! The resampled view's range, or all the data's when \a recalc.
    void rescaleDataRange(bool recalc = false) override;
    //! The range of the colour values: of the resampled view, or of all data with \a recalc
    //! (or before the first resample). \a found is false when there is none.
    [[nodiscard]] QCPRange colorDataBounds(bool& found, bool recalc) const;

    [[nodiscard]] QCPColormapPipeline& pipeline() { return mPipeline; }
    [[nodiscard]] const QCPColormapPipeline& pipeline() const { return mPipeline; }

    [[nodiscard]] bool hasRenderedRange() const { return mCore.recordedCommandCount() > 0; }

    //! The recording is the data: a new source makes it stale, a pan does not.
    [[nodiscard]] const void* dataSourceIdentity() const override { return mDataSource.get(); }
    //! An export resolves a pending resample synchronously, so the two recordings differ.
    [[nodiscard]] bool resolvesForTheExport() const override { return true; }

    // Contour overlay
    void setContourLevels(const QVector<double>& levels);
    [[nodiscard]] QVector<double> contourLevels() const { return mContours.levels(); }

    void setContourPen(const QPen& pen);
    [[nodiscard]] QPen contourPen() const { return mContours.pen(); }

    //! Writes each contour's level on it, along the line, in the contour pen's colour.
    void setContourLabelEnabled(bool enabled);
    [[nodiscard]] bool contourLabelEnabled() const { return mContours.labelsEnabled(); }

    void setAutoContourLevels(int count);
    [[nodiscard]] int autoContourLevelCount() const { return mContours.autoLevelCount(); }

    // Exposed for tests: the levels the last rebuild marched (explicit
    // levels filtered to finite values, or resolved auto levels).
    [[nodiscard]] QVector<double> lastContourLevels() const { return mContours.lastLevels(); }

    using ContourLabel = QCPContourOverlay::Label;
    static constexpr double kContourLabelSpacing = QCPContourOverlay::kLabelSpacing;
    static constexpr double kContourLabelClearance = QCPContourOverlay::kLabelClearance;
    // Exposed for tests: the labels the last draw placed.
    [[nodiscard]] const QVector<ContourLabel>& lastContourLabels() const { return mContours.lastLabels(); }

    using QCPColorMapped::drawLegendIcon;
    //! A hit anywhere on the cells takes the whole map.
    [[nodiscard]] std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;
public Q_SLOTS:
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                           const QCPRange& inKeyRange = QCPRange()) const override;
    //! An image's four edges are sticky: a fit of the map alone leaves no blank band around it.
    [[nodiscard]] QVector<double> stickyValues(QCPDrawnSide side) const override
    {
        return stickyDataRange(side);
    }

signals:
    void gapThresholdChanged(double gapThreshold);
    void tightBoundaryChanged(bool tightBoundary);
    void interpolateChanged(bool interpolate);
    void contourLevelsChanged(const QVector<double>& contourLevels);
    void contourPenChanged(const QPen& contourPen);
    void contourLabelEnabledChanged(bool contourLabelEnabled);

protected:
    void draw(QCPDrawContext& context) const override;
    //! No colour of its own to take from the cycle: it draws its own palette or its own black.
    [[nodiscard]] int cycleSlots() const override { return 0; }

    void drawLegendIcon(QCPDrawContext& icon) const override;
    void colorMappingChanged() override;
    bool pipelineBusy() const override { return mPipeline.isBusy(); }
    //! Turns a resample still in flight into a no-op once this plottable has left the plot.
    void retireParts() override;
    void doSetPipelineScheduler(QCPPipelineScheduler* scheduler) override
    {
        if (scheduler)
            mPipeline.setScheduler(scheduler);
        else
            mPipeline.deferJobs(); // outside a plot the transforms wait, they never block
    }
    [[nodiscard]] bool canProduceContent() const override;

    void systemDidChange() override;
    void didLeavePlot() override;

private:
    [[nodiscard]] bool needsAnotherImage() const;
    void recordImage(QCPDrawContext& context, const QCPColorMapData& grid, QCPColormapRenderer& renderer,
                     QCPContourOverlay& contours) const;
    //! Made for the export's own size, beside what the screen shows.
    void recordExport(QCPDrawContext& context);
    void installResampleTransform();
    void resampleAgain();
    template <typename Value>
    void changeResampling(Value& setting, Value value, void (QCPColorMap2::*changed)(Value));
    [[nodiscard]] qcp::algo2d::CellLayout cellLayout() const;
    //! The cell drawn at \a pos, or within a pixel of it.
    [[nodiscard]] std::optional<qcp::algo2d::CellIndex> cellAt(const QPointF& pos) const;

    std::shared_ptr<QCPDataSource2D> mDataSource;
    // Captured by value in the pipeline transform (re-baked by the setters and setDataScale)
    // so background jobs never reference this object's memory.
    double mGapThreshold = 1.5;
    bool mTightBoundary = false;
    bool mInterpolate = false;
    QCPColormapPipeline mPipeline;
    uint64_t mDataGeneration = 0;
    bool mDataAnnounced = false;
    QCPColormapRenderer mRenderer;

    QCPContourOverlay mContours;
    void contoursChanged();

    void onViewportChanged();
    void followAxes();
    QList<QMetaObject::Connection> mAxisLinks;
    //! The afterLayout connection of the plot the map is in: dropped when it moves or is taken.
    QMetaObject::Connection mListensToLayout;
    void queueViewportChange();
    bool mViewportChangeQueued = false;
};

// The fluent handle of a 2D colour map; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPColorMap2Ops : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPColorMap2Ops<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPColorMap2Ops<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    // Same arguments as QCPColorMap2::setData: x and y axes ranges and z, three numeric ranges.
    template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
    Ret setData(XC&& x, YC&& y, ZC&& z)
    {
        return this->apply(
            [&](T& p) { p.setData(std::forward<XC>(x), std::forward<YC>(y), std::forward<ZC>(z)); });
    }
    Ret setDataSource(std::unique_ptr<QCPDataSource2D> source)
    {
        return this->apply([&](T& p) { p.setDataSource(std::move(source)); });
    }
    Ret setDataSource(std::shared_ptr<QCPDataSource2D> source)
    {
        return this->apply([&](T& p) { p.setDataSource(std::move(source)); });
    }
    Ret setGapThreshold(double threshold)
    {
        return this->apply([&](T& p) { p.setGapThreshold(threshold); });
    }
    Ret setTightBoundary(bool enabled)
    {
        return this->apply([&](T& p) { p.setTightBoundary(enabled); });
    }
    Ret setInterpolate(bool enabled)
    {
        return this->apply([&](T& p) { p.setInterpolate(enabled); });
    }
    Ret setContourLevels(const QVector<double>& levels)
    {
        return this->apply([&](T& p) { p.setContourLevels(levels); });
    }
    Ret setAutoContourLevels(int count)
    {
        return this->apply([&](T& p) { p.setAutoContourLevels(count); });
    }
    Ret setContourPen(const QPen& pen)
    {
        return this->apply([&](T& p) { p.setContourPen(pen); });
    }
    Ret setContourLabelEnabled(bool enabled)
    {
        return this->apply([&](T& p) { p.setContourLabelEnabled(enabled); });
    }
    Ret setGradient(const QCPColorGradient& gradient)
    {
        return this->apply([&](T& p) { p.setGradient(gradient); });
    }
    Ret setDataRange(const QCPRange& range)
    {
        return this->apply([&](T& p) { p.setDataRange(range); });
    }
    Ret setDataScale(const QCPScale& scale)
    {
        return this->apply([&](T& p) { p.setDataScale(scale); });
    }

    // The scale the map follows; an empty or dead handle detaches it.
    Ret setColorScale(const QCPHandle<QCPColorScale>& scale)
    {
        return this->apply([&](T& p) { p.setColorScale(scale); });
    }
};

//! The grid a colour map draws, as a part handle of the map that holds it.
class QCPDataSource2DOps : public QCPPartHandle<QCPColorMap2, QCPDataSource2D>
{
public:
    using Base = QCPPartHandle<QCPColorMap2, QCPDataSource2D>;
    using Base::Base;

    [[nodiscard]] qsizetype xSize() const
    {
        return this->read(qsizetype{0}, [](const QCPDataSource2D& source) { return source.xSize(); });
    }

    [[nodiscard]] qsizetype ySize() const
    {
        return this->read(qsizetype{0}, [](const QCPDataSource2D& source) { return source.ySize(); });
    }

    [[nodiscard]] bool yIs2D() const
    {
        return this->read(false, [](const QCPDataSource2D& source) { return source.yIs2D(); });
    }

    [[nodiscard]] double xAt(qsizetype i) const
    {
        return this->read(0.0, [&](const QCPDataSource2D& source) { return source.xAt(i); });
    }

    [[nodiscard]] double yAt(qsizetype i, qsizetype j) const
    {
        return this->read(0.0, [&](const QCPDataSource2D& source) { return source.yAt(i, j); });
    }

    [[nodiscard]] double zAt(qsizetype i, qsizetype j) const
    {
        return this->read(0.0, [&](const QCPDataSource2D& source) { return source.zAt(i, j); });
    }

    [[nodiscard]] QCPRange xRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const
    {
        found = false;
        return this->read(QCPRange(), [&](const QCPDataSource2D& source) { return source.xRange(found, sd); });
    }

    [[nodiscard]] QCPRange yRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const
    {
        found = false;
        return this->read(QCPRange(), [&](const QCPDataSource2D& source) { return source.yRange(found, sd); });
    }

    [[nodiscard]] QCPRange zRange(bool& found, qsizetype xBegin = 0,
                                  qsizetype xEnd = -1) const
    {
        found = false;
        return this->read(QCPRange(), [&](const QCPDataSource2D& source) { return source.zRange(found, xBegin, xEnd); });
    }

    [[nodiscard]] qsizetype findXBegin(double sortKey) const
    {
        return this->read(qsizetype{ -1 }, [&](const QCPDataSource2D& source) { return source.findXBegin(sortKey); });
    }

    [[nodiscard]] qsizetype findXEnd(double sortKey) const
    {
        return this->read(qsizetype{ -1 }, [&](const QCPDataSource2D& source) { return source.findXEnd(sortKey); });
    }
};
