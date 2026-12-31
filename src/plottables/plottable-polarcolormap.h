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

#pragma once

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../axis/scale.h"
#include "../coords.h"
#include "../data-adapters.h"
#include "../datasource/async-pipeline.h"
#include "../datasource/colormap-data.h"
#include "../datasource/datasource-2d.h"
#include "../datasource/keeper.h"
#include "../datasource/soa-datasource-2d.h"
#include "../global.h"
#include "../handle-ops.h"
#include "../painting/colormap-renderer.h"
#include "plottable-colormapped.h"
#include "../datasource/rows-feed.h"

#include <QString>
#include <memory>
#include <optional>
#include <span>

class QCPPolarArea;
class QCPPolarColorMap;
class QCPPolarColorMapFeed;

/*!
  How a polar area's colorMap() colours the map it makes: its gradient and data scale, whether it
  takes the area's colour bar, the range there, and its name.
*/
struct QCP_LIB_DECL QCPPolarColorMapOptions
{
    QCPColorGradient gradient = QCPColorGradient::gpViridis;
    QCPScale dataScale = QCPScale::linear();
    bool colorBar = true;
    std::optional<QCPRange> dataRange = std::nullopt;
    QString name = { };
};

/*!
  A colour map in a polar area: a QCPColorMapped over a two-dimensional source whose first
  coordinate is an angle and second a radius. As for QCPColorMap, the source's angle columns and
  radius rows are finite and sorted ascending; angles may start anywhere and wrap over the axis
  turn, and a y-per-angle source may place each angle's radii at their own sorted values. The
  polar area's colorMap() shortcut sorts unsorted or descending angles and radii. Each device pixel
  of the disc's box is looked up through the inverse polar transform, giving the source cell that
  colours it; a NaN cell is transparent. Angles wrap, so a cell centred on the seam is whole and a
  map covering the full turn has no gap.
*/
class QCP_LIB_DECL QCPPolarColorMap : public QCPColorMapped
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPPolarColorMap)

public:
    template <typename T>
    using OpsFor = QCPPolarColorMapOps<T>;

    QCPPolarColorMap();
    template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
    QCPPolarColorMap(XC&& x, YC&& y, ZC&& z) : QCPPolarColorMap()
    {
        setData(std::forward<XC>(x), std::forward<YC>(y), std::forward<ZC>(z));
    }
    ~QCPPolarColorMap() override;

    void setDataSource(std::unique_ptr<QCPDataSource2D> source);
    void setDataSource(std::shared_ptr<QCPDataSource2D> source);
    [[nodiscard]] std::shared_ptr<QCPDataSource2D> dataSource() const { return mDataSource; }

    [[nodiscard]] QCPPolarColorMapFeed feed();

    template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
    void setData(XC&& x, YC&& y, ZC&& z)
    {
        setDataSource(std::make_shared<QCPSoADataSource2D<
            std::decay_t<XC>, std::decay_t<YC>, std::decay_t<ZC>>>(
            std::forward<XC>(x), std::forward<YC>(y), std::forward<ZC>(z)));
    }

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

    [[nodiscard]] QCPRange colorDataBounds(bool& found) const override;
    [[nodiscard]] QCPColormapPipeline& pipeline() { return mPipeline; }
    [[nodiscard]] const QCPColormapPipeline& pipeline() const { return mPipeline; }
    [[nodiscard]] const void* dataSourceIdentity() const override { return mDataSource.get(); }
    [[nodiscard]] bool resolvesForTheExport() const override { return true; }
    [[nodiscard]] std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;

    [[nodiscard]] QCPRange getKeyRange(bool& foundRange,
                                       QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange,
                                         QCP::SignDomain inSignDomain = QCP::sdBoth,
                                         const QCPRange& inKeyRange = QCPRange()) const override;
    [[nodiscard]] QVector<double> stickyValues(QCPDrawnSide side) const override
    {
        return stickyDataRange(side);
    }
    //! On the "maps" layer by default: a line added before the map stays over it.
    [[nodiscard]] QString defaultLayerName() const override { return QStringLiteral("maps"); }

protected:
    void draw(QCPDrawContext& context) const override;
    [[nodiscard]] int cycleSlots() const override { return 0; }
    void drawLegendIcon(QCPDrawContext& icon) const override;
    void colorMappingChanged() override;
    bool pipelineBusy() const override { return mPipeline.isBusy(); }
    void retireParts() override;
    void doSetPipelineScheduler(QCPPipelineScheduler* scheduler) override
    {
        if (scheduler)
            mPipeline.setScheduler(scheduler);
        else
            mPipeline.deferJobs();
    }
    [[nodiscard]] bool canProduceContent() const override;

private:
    friend class TestPolarColorMap;

    struct RenderKey
    {
        QCPTransform frame;
        double left = 0;
        double top = 0;
        double right = 0;
        double bottom = 0;
        int width = 0;
        int height = 0;
        double pixelRatio = 1.0;
        double turn = 0;
        QCPRange radialRange;
        QCPScale radialScale;
        bool operator==(const RenderKey&) const = default;
    };

    static std::shared_ptr<QCPColorMapData> buildGrid(const QCPDataSource2D& source,
                                                      const RenderKey& key);
    void installTransform(const RenderKey& key);
    void recordImage(QCPDrawContext& context, const QCPColorMapData& grid,
                     QCPColormapRenderer& renderer, const RenderKey& box) const;

    std::shared_ptr<QCPDataSource2D> mDataSource;
    QCPColormapPipeline mPipeline;
    uint64_t mDataGeneration = 0;
    bool mDataAnnounced = false;
    QCPColormapRenderer mRenderer;
    std::optional<RenderKey> mInstalledKey;
    std::optional<RenderKey> mRequestedKey;
    std::optional<RenderKey> mResultKey;
    uint64_t mRequestedGeneration = 0;
};

class QCP_LIB_DECL QCPPolarColorMapFeed : public QCPDataFeed
{
public:
    QCPPolarColorMapFeed() = default;

    template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
    void setData(XC&& angles, YC&& radii, ZC&& z) const
    {
        qcp::detail::post<QCPPolarColorMap>(
            *this,
            [angles = qcp::detail::owned(std::forward<XC>(angles)),
             radii = qcp::detail::owned(std::forward<YC>(radii)),
             z = qcp::detail::owned(std::forward<ZC>(z))](QCPPolarColorMap& map) mutable
            { map.setData(std::move(angles), std::move(radii), std::move(z)); },
            std::source_location::current());
    }

    void setDataSource(std::shared_ptr<QCPDataSource2D> source) const;

private:
    friend class QCPPolarColorMap;
    QCPPolarColorMapFeed(std::shared_ptr<qcp::detail::FeedChannel> channel,
                         QCPPolarColorMap* map);
};

template <typename T, typename Self>
class QCPPolarColorMapOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPPolarColorMapOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPPolarColorMapOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
    Ret setData(XC&& x, YC&& y, ZC&& z)
    {
        return this->apply(
            [&](T& p) { p.setData(std::forward<XC>(x), std::forward<YC>(y), std::forward<ZC>(z)); });
    }
    Ret setDataSource(std::shared_ptr<QCPDataSource2D> source)
    {
        return this->apply([&](T& p) { p.setDataSource(std::move(source)); });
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
    Ret setColorScale(const QCPHandle<QCPColorScale>& scale)
    {
        return this->apply([&](T& p) { p.setColorScale(scale); });
    }
};
