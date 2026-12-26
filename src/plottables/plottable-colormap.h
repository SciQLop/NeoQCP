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

#pragma once
#include "../handle-fwd.h"
#include "../misuse.h"
#include "plottable-colormapped.h"
#include <axis/axis.h>
#include <datasource/async-pipeline.h>
#include <datasource/cell-span.h>
#include <datasource/colormap-data.h>
#include <datasource/grid-shape.h>
#include <datasource/keeper.h>
#include <datasource/soa-datasource-2d.h>
#include <drawable.h>
#include <painting/colormap-renderer.h>
#include <painting/contour-overlay.h>
#include <atomic>
#include <memory>
#include <ranges>
#include <span>
#include <QPen>

class QCPColorScale;
class QCPColorMapDataOps;
class QCPColorMapFeed;
class QCPDataSource2DOps;
class TestColorMap;
class TestPipeline;

class QCP_LIB_DECL QCPColorMap : public QCPColorMapped
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPColorMap)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(
        double gapThreshold READ gapThreshold WRITE setGapThreshold NOTIFY gapThresholdChanged)
    Q_PROPERTY(QVector<double> contourLevels READ contourLevels WRITE setContourLevels NOTIFY
                   contourLevelsChanged)
    Q_PROPERTY(QPen contourPen READ contourPen WRITE setContourPen NOTIFY contourPenChanged)
    Q_PROPERTY(QVector<QCPContourStyle> contourStyles READ contourStyles WRITE setContourStyles
                   NOTIFY contourStylesChanged)
    Q_PROPERTY(QCPContourLabelFormat contourLabelFormat READ contourLabelFormat WRITE
                   setContourLabelFormat NOTIFY contourLabelFormatChanged)
    Q_PROPERTY(bool contourLabelEnabled READ contourLabelEnabled WRITE setContourLabelEnabled NOTIFY
                   contourLabelEnabledChanged)
    Q_PROPERTY(bool imageVisible READ imageVisible WRITE setImageVisible NOTIFY imageVisibleChanged)
    Q_PROPERTY(
        bool tightBoundary READ tightBoundary WRITE setTightBoundary NOTIFY tightBoundaryChanged)
    Q_PROPERTY(bool interpolate READ interpolate WRITE setInterpolate NOTIFY interpolateChanged)
    /// \endcond
    friend class QCPDataLocator;
    friend class TestColorMap;
    friend class TestContourLabels;
    friend class TestPipeline;

public:
    template <typename T>
    using OpsFor = QCPColorMapOps<T>;

    QCPColorMap();
    ~QCPColorMap() override;
    //! A map that shows a copy of \a cells, as setData() takes them.
    explicit QCPColorMap(const QCPColorMapData& cells);
    //! One point per index of \a x, \a y and \a z, as setData() takes them.
    template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
    QCPColorMap(XC&& x, YC&& y, ZC&& z) : QCPColorMap()
    {
        setData(std::forward<XC>(x), std::forward<YC>(y), std::forward<ZC>(z));
    }

    //! The cells to fill one by one: give them a size first, and a range (0 to 5 on both axes by
    //! default). The map shows them as soon as there are some. An empty grid when it shows arrays.
    [[nodiscard]] QCPColorMapDataOps data() const;
    //! Shows a copy of \a cells, which costs nothing: the two share their numbers until one is edited.
    void setData(const QCPColorMapData& cells);

    // Data source management
    void setDataSource(std::unique_ptr<QCPDataSource2D> source);
    void setDataSource(std::shared_ptr<QCPDataSource2D> source);
    [[nodiscard]] QCPDataSource2DOps dataSource() const;

    //! What a worker thread sends this map's data through (see QCPColorMapFeed). Called on the
    //! plot's thread. It is not connected when the map is already removed.
    [[nodiscard]] QCPColorMapFeed feed();

    // Owning setData
    template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
    void setData(XC&& x, YC&& y, ZC&& z)
    {
        const qcp::algo2d::GridShapeResult shape = qcp::algo2d::gridShape(
            static_cast<qsizetype>(std::ranges::size(x)), static_cast<qsizetype>(std::ranges::size(y)),
            static_cast<qsizetype>(std::ranges::size(z)));
        if (shape.status == qcp::algo2d::GridShapeStatus::SingleCentre)
            qcp::reportWarning(Q_FUNC_INFO, qcp::algo2d::kSingleCentreGridMessage);
        if (shape.status == qcp::algo2d::GridShapeStatus::Ambiguous)
        {
            qcp::reportMisuse(Q_FUNC_INFO, qcp::algo2d::kAmbiguousGridMessage);
            return;
        }
        if (shape.status == qcp::algo2d::GridShapeStatus::Mismatch)
        {
            qcp::reportMisuse(Q_FUNC_INFO,
                              "z needs one value per grid point: x.size() * y.size() values, or one "
                              "per cell when an axis gives cell edges");
            return;
        }
        setDataSource(std::make_shared<QCPSoADataSource2D<
            std::decay_t<XC>, std::decay_t<YC>, std::decay_t<ZC>>>(
            std::forward<XC>(x), std::forward<YC>(y), std::forward<ZC>(z), shape.shape.xEdges,
            shape.shape.yEdges));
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
        const qcp::algo2d::GridShapeResult shape = qcp::algo2d::gridShape(nx, ny, nz);
        if (shape.status == qcp::algo2d::GridShapeStatus::SingleCentre)
            qcp::reportWarning(Q_FUNC_INFO, qcp::algo2d::kSingleCentreGridMessage);
        if (shape.status == qcp::algo2d::GridShapeStatus::Ambiguous)
        {
            qcp::reportMisuse(Q_FUNC_INFO, qcp::algo2d::kAmbiguousGridMessage);
            return;
        }
        if (shape.status == qcp::algo2d::GridShapeStatus::Mismatch)
        {
            qcp::reportMisuse(Q_FUNC_INFO,
                              "viewData: z needs one value per grid point: x.size() * y.size() "
                              "values, or one per cell when an axis gives cell edges");
            return;
        }
        setDataSource(std::make_shared<QCPSoADataSource2D<
            std::span<const X>, std::span<const Y>, std::span<const Z>>>(
            std::span<const X>{x, static_cast<std::size_t>(nx)},
            std::span<const Y>{y, static_cast<std::size_t>(ny)},
            std::span<const Z>{z, static_cast<std::size_t>(nz)}, shape.shape.xEdges,
            shape.shape.yEdges, std::move(keeper)));
    }
    template <typename X, typename Y, typename Z>
    void viewData(std::span<const X> x, std::span<const Y> y, std::span<const Z> z,
                  qcp::Keeper keeper)
    {
        const qcp::algo2d::GridShapeResult shape = qcp::algo2d::gridShape(
            static_cast<qsizetype>(x.size()), static_cast<qsizetype>(y.size()),
            static_cast<qsizetype>(z.size()));
        if (shape.status == qcp::algo2d::GridShapeStatus::SingleCentre)
            qcp::reportWarning(Q_FUNC_INFO, qcp::algo2d::kSingleCentreGridMessage);
        if (shape.status == qcp::algo2d::GridShapeStatus::Ambiguous)
        {
            qcp::reportMisuse(Q_FUNC_INFO, qcp::algo2d::kAmbiguousGridMessage);
            return;
        }
        if (shape.status == qcp::algo2d::GridShapeStatus::Mismatch)
        {
            qcp::reportMisuse(Q_FUNC_INFO,
                              "viewData: z needs one value per grid point: x.size() * y.size() "
                              "values, or one per cell when an axis gives cell edges");
            return;
        }
        setDataSource(std::make_shared<QCPSoADataSource2D<
            std::span<const X>, std::span<const Y>, std::span<const Z>>>(
            x, y, z, shape.shape.xEdges, shape.shape.yEdges, std::move(keeper)));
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

    //! Whether the colour picture is drawn: false leaves only the contour overlay on the grid.
    void setImageVisible(bool visible);
    [[nodiscard]] bool imageVisible() const { return mImageVisible; }

    using QCPColorMapped::colorDataBounds;
    [[nodiscard]] QCPRange colorDataBounds(bool& found) const override;
    //! Fits the data range to the values shown, or to all of them with \a recalc. While the picture is
    //! of older data, or cells were edited since, it fits all of them too.
    void rescaleDataRange(bool recalc = false) override;
    //! The range rescaleDataRange() takes. \a found is false when there is none.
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

    //! Per-level pens and label texts; a level not listed uses contourPen() and the formatted level.
    void setContourStyles(const QVector<QCPContourStyle>& styles);
    [[nodiscard]] QVector<QCPContourStyle> contourStyles() const { return mContours.styles(); }

    //! How labels write levels: printf-style format letter and precision.
    void setContourLabelFormat(const QCPContourLabelFormat& format);
    [[nodiscard]] QCPContourLabelFormat contourLabelFormat() const { return mContours.labelFormat(); }

    //! Writes each contour's label on it, along the line, in the contour pen's colour.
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
    void imageVisibleChanged(bool visible);
    void contourLevelsChanged(const QVector<double>& contourLevels);
    void contourPenChanged(const QPen& contourPen);
    void contourStylesChanged();
    void contourLabelFormatChanged();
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
    void takeEdits() override;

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
    void changeResampling(Value& setting, Value value, void (QCPColorMap::*changed)(Value));
    [[nodiscard]] qcp::algo2d::CellLayout cellLayout() const;
    //! The cell drawn at \a pos, or within a pixel of it.
    [[nodiscard]] std::optional<qcp::algo2d::CellIndex> cellAt(const QPointF& pos) const;

    void showSource(std::shared_ptr<QCPDataSource2D> source);
    //! What the map shows, or will show at the next replot when cells were edited.
    [[nodiscard]] std::shared_ptr<const QCPDataSource2D> latestSource() const;
    [[nodiscard]] bool hasEditsToShow() const;

    QCPColorMapData mCells;
    bool mShowsCells = false; //!< and not arrays or a source the user gave
    std::shared_ptr<QCPDataSource2D> mDataSource;
    // Captured by value in the pipeline transform (re-baked by the setters and setDataScale)
    // so background jobs never reference this object's memory.
    double mGapThreshold = 1.5;
    bool mTightBoundary = false;
    bool mInterpolate = false;
    bool mImageVisible = true;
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

// The fluent handle of a colour map; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPColorMapOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPColorMapOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPColorMapOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    // Same arguments as QCPColorMap::setData: x and y axes ranges and z, three numeric ranges.
    template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
    Ret setData(XC&& x, YC&& y, ZC&& z)
    {
        return this->apply(
            [&](T& p) { p.setData(std::forward<XC>(x), std::forward<YC>(y), std::forward<ZC>(z)); });
    }
    // The map keeps its own copy.
    Ret setData(const QCPColorMapData& cells)
    {
        return this->apply([&](T& p) { p.setData(cells); });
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
    Ret setImageVisible(bool visible)
    {
        return this->apply([&](T& p) { p.setImageVisible(visible); });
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
    Ret setContourStyles(const QVector<QCPContourStyle>& styles)
    {
        return this->apply([&](T& p) { p.setContourStyles(styles); });
    }
    Ret setContourLabelFormat(const QCPContourLabelFormat& format)
    {
        return this->apply([&](T& p) { p.setContourLabelFormat(format); });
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
class QCPDataSource2DOps : public QCPPartHandle<QCPColorMap, QCPDataSource2D>
{
public:
    using Base = QCPPartHandle<QCPColorMap, QCPDataSource2D>;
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

//! The cells of a colour map, as a part handle of the map that holds them.
class QCPColorMapDataOps : public QCPPartHandle<QCPColorMap, QCPColorMapData>
{
public:
    using Base = QCPPartHandle<QCPColorMap, QCPColorMapData>;
    using Base::Base;

    [[nodiscard]] int keySize() const
    {
        return this->read(0, [](const QCPColorMapData& data) { return data.keySize(); });
    }

    [[nodiscard]] int valueSize() const
    {
        return this->read(0, [](const QCPColorMapData& data) { return data.valueSize(); });
    }

    [[nodiscard]] QCPRange keyRange() const
    {
        return this->read(QCPRange(), [](const QCPColorMapData& data) { return data.keyRange(); });
    }

    [[nodiscard]] QCPRange valueRange() const
    {
        return this->read(QCPRange(), [](const QCPColorMapData& data) { return data.valueRange(); });
    }

    [[nodiscard]] QCPRange dataBounds() const
    {
        return this->read(QCPRange(), [](const QCPColorMapData& data) { return data.dataBounds(); });
    }

    [[nodiscard]] double data(QCP::Data at) const
    {
        return this->read(0.0, [&](const QCPColorMapData& data) { return data.data(at); });
    }

    [[nodiscard]] double cell(QCP::CellIndex cell) const
    {
        return this->read(0.0, [&](const QCPColorMapData& data) { return data.cell(cell); });
    }

    [[nodiscard]] unsigned char alpha(QCP::CellIndex cell) const
    {
        return this->read(static_cast<unsigned char>(0),
                          [&](const QCPColorMapData& data) { return data.alpha(cell); });
    }

    [[nodiscard]] bool isEmpty() const
    {
        return this->read(true, [](const QCPColorMapData& data) { return data.isEmpty(); });
    }

    [[nodiscard]] QCP::CellIndex coordToCell(QCP::Data at) const
    {
        return this->read(QCP::CellIndex { }, [&](const QCPColorMapData& data)
                          { return data.coordToCell(at); });
    }

    [[nodiscard]] QCP::Data cellToCoord(QCP::CellIndex cell) const
    {
        return this->read(QCP::Data { }, [&](const QCPColorMapData& data)
                          { return data.cellToCoord(cell); });
    }

    QCPColorMapDataOps& setSize(QCP::GridSize size)
    {
        this->change([&](QCPColorMapData& data) { data.setSize(size); });
        return *this;
    }

    QCPColorMapDataOps& setKeySize(int keySize)
    {
        this->change([&](QCPColorMapData& data) { data.setKeySize(keySize); });
        return *this;
    }

    QCPColorMapDataOps& setValueSize(int valueSize)
    {
        this->change([&](QCPColorMapData& data) { data.setValueSize(valueSize); });
        return *this;
    }

    QCPColorMapDataOps& setRange(const QCP::Extent& range)
    {
        this->change([&](QCPColorMapData& data) { data.setRange(range); });
        return *this;
    }

    QCPColorMapDataOps& setKeyRange(const QCPRange& keyRange)
    {
        this->change([&](QCPColorMapData& data) { data.setKeyRange(keyRange); });
        return *this;
    }

    QCPColorMapDataOps& setValueRange(const QCPRange& valueRange)
    {
        this->change([&](QCPColorMapData& data) { data.setValueRange(valueRange); });
        return *this;
    }

    QCPColorMapDataOps& setData(QCP::Data at, double z)
    {
        this->change([&](QCPColorMapData& data) { data.setData(at, z); });
        return *this;
    }

    QCPColorMapDataOps& setCell(QCP::CellIndex cell, double z)
    {
        this->change([&](QCPColorMapData& data) { data.setCell(cell, z); });
        return *this;
    }

    QCPColorMapDataOps& setAlpha(QCP::CellIndex cell, unsigned char alpha)
    {
        this->change([&](QCPColorMapData& data) { data.setAlpha(cell, alpha); });
        return *this;
    }

    QCPColorMapDataOps& fillAlpha(unsigned char alpha)
    {
        this->change([&](QCPColorMapData& data) { data.fillAlpha(alpha); });
        return *this;
    }

    QCPColorMapDataOps& clearAlpha()
    {
        this->change([](QCPColorMapData& data) { data.clearAlpha(); });
        return *this;
    }

    QCPColorMapDataOps& recalculateDataBounds()
    {
        this->change([](QCPColorMapData& data) { data.recalculateDataBounds(); });
        return *this;
    }

    QCPColorMapDataOps& clear()
    {
        this->change([](QCPColorMapData& data) { data.clear(); });
        return *this;
    }

    QCPColorMapDataOps& fill(double z)
    {
        this->change([&](QCPColorMapData& data) { data.fill(z); });
        return *this;
    }
};
