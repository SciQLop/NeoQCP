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

#include "../data-adapters.h"
#include "../datasource/async-pipeline.h"
#include "../handle-fwd.h"
#include "../handle-ops.h"
#include "../painting/colormap-renderer.h"
#include "plottable-contoured.h"
#include "../datasource/rows-feed.h" // wants the plottable

#include <array>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

class QCPTriangleMapFeed;

//! Triangles of three point indices each.
using QCPTriangleList = std::vector<std::array<int, 3>>;

//! Values at scattered points, and the triangles between them. A worker makes the triangles that are not given.
class QCP_LIB_DECL QCPTriangleData : public QCPContourSource
{
public:
    //! Without \a triangles they are the Delaunay ones.
    QCPTriangleData(std::vector<QPointF> points, std::vector<double> values, QCPTriangleList triangles);

    //! What is wrong with such data, or null.
    [[nodiscard]] static const char* mistakeIn(std::size_t x, std::size_t y, std::size_t z,
                                               const QCPTriangleList& triangles);

    [[nodiscard]] const std::vector<QPointF>& points() const { return mMesh.points; }
    [[nodiscard]] const std::vector<double>& values() const { return mMesh.values; }
    //! Takes long on the first call. Any thread may call it.
    [[nodiscard]] const QCPContourExtractor::Mesh& mesh() const;

    [[nodiscard]] QCPRange valueRange(bool& found) const override;
    [[nodiscard]] QCPContourExtractor::View viewFor(const ViewportParams& viewport) const override;
    [[nodiscard]] QCPContourExtractor::Traced trace(const QVector<double>& levels, const QVector<double>& edges,
                                                    const QCPContourExtractor::View& view,
                                                    const QCPContourExtractor::Options& options) const override;

private:
    mutable QCPContourExtractor::Mesh mMesh;
    mutable std::once_flag mConnected;
};

//! The triangles to draw: three corners each, and the mean of their values.
struct QCP_LIB_DECL QCPTrianglePicture
{
    std::shared_ptr<const std::vector<QPointF>> corners;
    std::vector<double> values;
};

using QCPTrianglePipeline = QCPAsyncPipeline<QCPTriangleData, QCPTrianglePicture>;

/*!
  Values at points that lie anywhere, as triangles between the points. Each triangle has the colour of the mean of
  its three values, and contours may lie over them or fill them. A triangle with a point or value that is not finite
  is left out.
*/
class QCP_LIB_DECL QCPTriangleMap : public QCPContoured
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPTriangleMap)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(bool imageVisible READ imageVisible WRITE setImageVisible NOTIFY imageVisibleChanged)
    /// \endcond
    friend class TestTriangleMap;

public:
    template <typename T>
    using OpsFor = QCPTriangleMapOps<T>;

    QCPTriangleMap();
    ~QCPTriangleMap() override;

    //! One value \a z at each point (\a x, \a y). Without \a triangles they are the Delaunay ones.
    void setData(std::vector<double> x, std::vector<double> y, std::vector<double> z, QCPTriangleList triangles = { });
    template <QCPNumberRange X = qcp::Doubles, QCPNumbersOnly Y = qcp::Doubles, QCPNumbersOnly Z = qcp::Doubles>
    void setData(X&& x, Y&& y, Z&& z, QCPTriangleList triangles = { })
    {
        setData(qcp::toDoubles(std::forward<X>(x)), qcp::toDoubles(std::forward<Y>(y)),
                qcp::toDoubles(std::forward<Z>(z)), std::move(triangles));
    }
    //! What a worker thread sends this map's data through.
    [[nodiscard]] QCPTriangleMapFeed feed();

    //! The triangles drawn, each three indices of points. It makes them when no worker did yet.
    [[nodiscard]] QCPTriangleList triangles() const;

    //! Whether the coloured triangles show; contours show without them.
    [[nodiscard]] bool imageVisible() const { return mImageVisible; }
    void setImageVisible(bool visible);

    [[nodiscard]] QCPRange colorDataBounds(bool& found) const override;
    [[nodiscard]] QCPTrianglePipeline& pipeline() { return mPipeline; }
    [[nodiscard]] const QCPTrianglePipeline& pipeline() const { return mPipeline; }
    [[nodiscard]] const void* dataSourceIdentity() const override { return mData.get(); }

    //! 0 inside a triangle, -1 elsewhere.
    [[nodiscard]] double selectTest(const QPointF& pos, bool onlySelectable,
                                    QVariant* details = nullptr) const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                         const QCPRange& inKeyRange = QCPRange()) const override;
    [[nodiscard]] QVector<double> stickyValues(QCPDrawnSide side) const override { return stickyDataRange(side); }

signals:
    void imageVisibleChanged(bool imageVisible);

protected:
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    void colorMappingChanged() override;
    bool pipelineBusy() const override { return mPipeline.isBusy() || QCPContoured::pipelineBusy(); }
    void retireParts() override;
    void doSetPipelineScheduler(QCPPipelineScheduler* scheduler) override
    {
        setSchedulerOf(mPipeline, scheduler);
        QCPContoured::doSetPipelineScheduler(scheduler);
    }
    [[nodiscard]] bool canProduceContent() const override;
    void systemDidChange() override { mContours.followAxes(keyAxisRaw(), valueAxisRaw()); }
    void didLeavePlot() override { mContours.followAxes(nullptr, nullptr); }

private:
    [[nodiscard]] bool prepareExport() override;
    void announceData();

    std::shared_ptr<const QCPTriangleData> mData;
    QCPTrianglePipeline mPipeline;
    uint64_t mDataGeneration = 0;
    bool mDataAnnounced = false;
    bool mImageVisible = true;
    QCPColormapRenderer mRenderer;
};

class QCP_LIB_DECL QCPTriangleMapFeed : public QCPDataFeed
{
public:
    QCPTriangleMapFeed() = default;

    //! As QCPTriangleMap::setData().
    template <QCPNumberRange X = qcp::Doubles, QCPNumbersOnly Y = qcp::Doubles, QCPNumbersOnly Z = qcp::Doubles>
    void setData(X&& x, Y&& y, Z&& z, QCPTriangleList triangles = { }) const
    {
        qcp::detail::post<QCPTriangleMap>(
            *this,
            [x = qcp::toDoubles(std::forward<X>(x)), y = qcp::toDoubles(std::forward<Y>(y)),
             z = qcp::toDoubles(std::forward<Z>(z)), triangles = std::move(triangles)](QCPTriangleMap& map) mutable
            { map.setData(std::move(x), std::move(y), std::move(z), std::move(triangles)); },
            std::source_location::current());
    }

private:
    friend class QCPTriangleMap;
    QCPTriangleMapFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, QCPTriangleMap* map);
};

template <typename T, typename Self>
class QCPTriangleMapOps : public QCPContouredOps<T, qcp::OpsRet<Self, QCPTriangleMapOps<T>>>
{
    using Base = QCPContouredOps<T, qcp::OpsRet<Self, QCPTriangleMapOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    template <QCPNumberRange X = qcp::Doubles, QCPNumbersOnly Y = qcp::Doubles, QCPNumbersOnly Z = qcp::Doubles>
    Ret setData(X&& x, Y&& y, Z&& z, QCPTriangleList triangles = { })
    {
        return this->apply([&](T& p) { p.setData(std::forward<X>(x), std::forward<Y>(y), std::forward<Z>(z),
                                                 std::move(triangles)); });
    }
    Ret setImageVisible(bool visible)
    {
        return this->apply([&](T& p) { p.setImageVisible(visible); });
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
    //! The scale the map follows; an empty or dead handle detaches it.
    Ret setColorScale(const QCPHandle<QCPColorScale>& scale)
    {
        return this->apply([&](T& p) { p.setColorScale(scale); });
    }
};
