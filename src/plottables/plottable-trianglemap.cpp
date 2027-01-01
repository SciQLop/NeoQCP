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

#include "plottable-trianglemap.h"
#include "../axis/axis.h"
#include "../core.h"
#include "../painting/draw-context.h"
#include "../triangulation.h"

#include <QPointer>
#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>

namespace
{
QCPRange rangeOf(auto&& numbers, bool& found)
{
    double lower = std::numeric_limits<double>::infinity(), upper = -lower;
    for (const double number : numbers)
        if (std::isfinite(number))
        {
            lower = std::min(lower, number);
            upper = std::max(upper, number);
        }
    found = lower <= upper;
    return found ? QCPRange(lower, upper) : QCPRange();
}

bool isFinite(const QPointF& point)
{
    return std::isfinite(point.x()) && std::isfinite(point.y());
}

bool isInDomain(double coordinate, QCP::SignDomain domain)
{
    return domain == QCP::sdBoth || (domain == QCP::sdPositive ? coordinate > 0 : coordinate < 0);
}

std::shared_ptr<QCPTrianglePicture> pictureOf(const QCPTriangleData& data)
{
    const QCPContourExtractor::Mesh& mesh = data.mesh();
    auto picture = std::make_shared<QCPTrianglePicture>();
    std::vector<QPointF> corners;
    corners.reserve(3 * mesh.triangles.size());
    for (const std::array<int, 3>& triangle : mesh.triangles)
    {
        double mean = 0;
        for (const int corner : triangle)
            mean += mesh.values[std::size_t(corner)] / 3;
        if (!std::isfinite(mean)
            || !std::ranges::all_of(triangle, [&](int corner) { return isFinite(mesh.points[std::size_t(corner)]); }))
            continue;
        picture->values.push_back(mean);
        for (const int corner : triangle)
            corners.push_back(mesh.points[std::size_t(corner)]);
    }
    picture->corners = std::make_shared<const std::vector<QPointF>>(std::move(corners));
    return picture;
}
} // namespace

QCPTriangleData::QCPTriangleData(std::vector<QPointF> points, std::vector<double> values, QCPTriangleList triangles)
{
    mMesh.points = std::move(points);
    mMesh.values = std::move(values);
    mMesh.triangles = std::move(triangles);
}

const char* QCPTriangleData::mistakeIn(std::size_t x, std::size_t y, std::size_t z, const QCPTriangleList& triangles)
{
    if (x != y || x != z)
        return "a triangle map needs one x, y and z for each point";
    const auto isPoint = [&](int index) { return index >= 0 && std::size_t(index) < x; };
    const bool known = std::ranges::all_of(triangles, [&](const auto& t) { return std::ranges::all_of(t, isPoint); });
    return known ? nullptr : "the corners of the triangles are indices of the points";
}

const QCPContourExtractor::Mesh& QCPTriangleData::mesh() const
{
    std::call_once(mConnected, [this]
    {
        if (mMesh.triangles.empty())
            mMesh.triangles = qcpDelaunay(mMesh.points);
        mMesh.connect();
    });
    return mMesh;
}

QCPRange QCPTriangleData::valueRange(bool& found) const
{
    return rangeOf(mMesh.values, found);
}

QCPContourExtractor::View QCPTriangleData::viewFor(const ViewportParams& viewport) const
{
    return QCPContourExtractor::viewOfMesh(viewport);
}

QCPContourExtractor::Traced QCPTriangleData::trace(const QVector<double>& levels, const QVector<double>& edges,
                                                   const QCPContourExtractor::View& view,
                                                   const QCPContourExtractor::Options&) const
{
    return QCPContourExtractor::trace(mesh(), levels, edges, view);
}

/*! \fn void QCPTriangleMap::imageVisibleChanged(bool imageVisible)

  This signal is emitted when \ref imageVisible changes, after the plot delivers its deferred signals.
*/

QCPTriangleMap::QCPTriangleMap() : QCPContoured(true), mPipeline(nullptr, this), mRenderer(this)
{
    colorMappingChanged();
    mPipeline.setTransform(TransformKind::ViewportIndependent,
                           [](const QCPTriangleData& data, const ViewportParams&, std::any&) { return pictureOf(data); });
    connect(&mPipeline, &QCPTrianglePipeline::finished, this, [this](uint64_t generation)
    {
        const QCPEmissionScope scope; // a slot may delete the map
        update();
        if (generation >= mDataGeneration)
            announceData();
    });
    connect(&mPipeline, &QCPTrianglePipeline::busyChanged, this, [this](bool) { updateEffectiveBusy(); });
}

QCPTriangleMap::~QCPTriangleMap()
{
    beginTeardown(this);
    closeFeed();
    beginPartsFreed<QCPTriangleMap>();
    mPipeline.retire();
    mData.reset();
    freeContours();
}

void QCPTriangleMap::retireParts()
{
    mPipeline.retire();
    QCPContoured::retireParts();
}

void QCPTriangleMap::announceData()
{
    if (!std::exchange(mDataAnnounced, true))
        emitDataCommitted();
}

QCPTriangleMapFeed QCPTriangleMap::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, QCPTriangleMapFeed());
    return QCPTriangleMapFeed(feedChannel(), this);
}

QCPTriangleMapFeed::QCPTriangleMapFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, QCPTriangleMap* map)
        : QCPDataFeed(std::move(channel), map)
{
}

void QCPTriangleMap::setData(std::vector<double> x, std::vector<double> y, std::vector<double> z,
                             QCPTriangleList triangles)
{
    const char* mistake = QCPTriangleData::mistakeIn(x.size(), y.size(), z.size(), triangles);
    QCP_CHECK_OR_RETURN(!mistake, mistake);
    std::vector<QPointF> points(x.size());
    std::ranges::transform(x, y, points.begin(), [](double key, double value) { return QPointF(key, value); });
    update();
    mData = std::make_shared<const QCPTriangleData>(std::move(points), std::move(z), std::move(triangles));
    mContours.setSource(mData);
    // The pipeline's busyChanged slot may delete this map.
    const QPointer<QCPTriangleMap> alive(this);
    mPipeline.setSource(mData);
    if (!alive)
        return;
    mDataGeneration = mPipeline.currentGeneration();
    mDataAnnounced = false;
    mContours.retrace();
}

QCPTriangleList QCPTriangleMap::triangles() const
{
    return mData ? mData->mesh().triangles : QCPTriangleList();
}

void QCPTriangleMap::setImageVisible(bool visible)
{
    change(mImageVisible, visible, &QCPTriangleMap::imageVisibleChanged);
}

QCPRange QCPTriangleMap::colorDataBounds(bool& found) const
{
    found = false;
    return mData ? mData->valueRange(found) : QCPRange();
}

void QCPTriangleMap::colorMappingChanged()
{
    applyColorMapping(mRenderer);
}

double QCPTriangleMap::selectTest(const QPointF& pos, bool onlySelectable, QVariant*) const
{
    const QCPTrianglePicture* picture = mPipeline.result();
    if ((onlySelectable && !mSelectable) || !keyAxisRaw() || !valueAxisRaw() || !picture)
        return -1;
    const QPointF at(keyAxisRaw()->pixelToCoord(pos.x()), valueAxisRaw()->pixelToCoord(pos.y()));
    const auto side = [&](const QPointF& a, const QPointF& b)
    { return (b.x() - a.x()) * (at.y() - a.y()) - (b.y() - a.y()) * (at.x() - a.x()); };
    const std::vector<QPointF>& corners = *picture->corners;
    for (std::size_t i = 0; i < corners.size(); i += 3)
    {
        const auto [least, most] = std::minmax({ side(corners[i], corners[i + 1]), side(corners[i + 1], corners[i + 2]),
                                                 side(corners[i + 2], corners[i]) });
        if (least >= 0 || most <= 0)
            return 0;
    }
    return -1;
}

QCPRange QCPTriangleMap::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    foundRange = false;
    if (!mData)
        return {};
    return rangeOf(mData->points() | std::views::filter([&](const QPointF& p)
                                                        { return isFinite(p) && isInDomain(p.x(), inSignDomain); })
                       | std::views::transform(&QPointF::x), foundRange);
}

QCPRange QCPTriangleMap::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain, const QCPRange& inKeyRange) const
{
    foundRange = false;
    if (!mData)
        return {};
    const bool restricted = inKeyRange != QCPRange();
    return rangeOf(mData->points() | std::views::filter([&](const QPointF& p)
                                                        { return isFinite(p) && isInDomain(p.y(), inSignDomain)
                                                              && (!restricted || inKeyRange.contains(p.x())); })
                       | std::views::transform(&QPointF::y), foundRange);
}

bool QCPTriangleMap::canProduceContent() const
{
    return keyAxisRaw() && valueAxisRaw() && mData && (mPipeline.result() || mPipeline.isBusy());
}

// An export runs no event loop: a job's triangles would come too late.
bool QCPTriangleMap::prepareExport()
{
    if (!mData || (mPipeline.result() && !mPipeline.isBusy()) || !mPipeline.runSynchronously(ViewportParams { }))
        return false;
    mPipeline.supersedeEarlierJobs();
    const QCPEmissionScope scope;
    update();
    announceData();
    updateEffectiveBusy();
    return true;
}

void QCPTriangleMap::draw(QCPDrawContext& context) const
{
    if (!keyAxisRaw() || !valueAxisRaw() || !mData)
        return;
    const QCPTrianglePicture* picture = mPipeline.result();
    if (picture && !picture->values.empty() && mImageVisible && contourFill() == QCP::ContourFill::None)
    {
        auto colours = std::make_shared<std::vector<QRgb>>(picture->values.size());
        std::ranges::transform(picture->values, colours->begin(),
                               [gradient = gradient(), range = dataRange(), scale = dataScale()](double value) mutable
                               { return qUnpremultiply(gradient.color(value, range, scale)); });
        context.triangles(picture->corners, std::move(colours));
    }
    drawContours(context);
}

void QCPTriangleMap::drawLegendIcon(QCPDrawContext& icon) const
{
    icon.image(QCP::Data { 0, 0 }, QCP::Data { 1, 1 }, const_cast<QCPColormapRenderer&>(mRenderer).gradientImage(32, 18));
}
