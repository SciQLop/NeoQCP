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

#include "plottable-polarcolormap.h"

#include "../coordinate-system.h"
#include "../core.h"
#include "../datasource/inner-pool.h"
#include "../misuse.h"
#include "../painting/draw-context.h"
#include "../polar/angularaxis.h"
#include "../polar/polar-area.h"
#include "../polar/radialaxis.h"

#include <QPointer>
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace
{
struct AxisIndex
{
    qsizetype count = 0;
    std::vector<double> bounds;
    bool periodic = false;
    double period = 0;

    [[nodiscard]] bool lookup(double value, qsizetype& index) const
    {
        if (count <= 0 || bounds.size() < 2)
            return false;
        if (periodic)
        {
            if (!(period > 0.0))
                return false;
            double offset = std::fmod(value - bounds.front(), period);
            if (offset < 0.0)
                offset += period;
            const double wrapped = bounds.front() + offset;
            const auto it = std::upper_bound(bounds.begin(), bounds.end(), wrapped);
            qsizetype found = static_cast<qsizetype>(it - bounds.begin()) - 1;
            found = std::clamp<qsizetype>(found, 0, count - 1);
            index = found;
            return true;
        }
        if (value < bounds.front() || value > bounds.back())
            return false;
        const auto it = std::upper_bound(bounds.begin(), bounds.end(), value);
        qsizetype found = static_cast<qsizetype>(it - bounds.begin()) - 1;
        found = std::clamp<qsizetype>(found, 0, count - 1);
        index = found;
        return true;
    }
};

AxisIndex angularIndex(const QCPDataSource2D& source, double turn)
{
    AxisIndex index;
    const qsizetype count = source.xSize();
    if (count <= 0 || !(turn > 0.0))
        return index;
    index.count = count;
    if (count == 1)
    {
        const double centre = source.xAt(0);
        index.periodic = true;
        index.period = turn;
        index.bounds = { centre - turn * 0.5, centre + turn * 0.5 };
        return index;
    }
    std::vector<double> centres(static_cast<std::size_t>(count));
    for (qsizetype i = 0; i < count; ++i)
        centres[std::size_t(i)] = source.xAt(i);
    const double firstGap = centres[1] - centres[0];
    const double lastGap = centres[std::size_t(count - 1)] - centres[std::size_t(count - 2)];
    const double lower = centres.front() - firstGap * 0.5;
    const double upper = centres.back() + lastGap * 0.5;
    index.periodic = upper - lower >= turn - 1e-9 * std::max(1.0, std::abs(turn));
    index.bounds.reserve(static_cast<std::size_t>(count + 1));
    if (index.periodic)
    {
        index.period = turn;
        const double first = (centres.back() + (centres.front() - turn)) * 0.5;
        index.bounds.push_back(first);
        for (qsizetype i = 1; i < count; ++i)
            index.bounds.push_back((centres[std::size_t(i - 1)] + centres[std::size_t(i)]) * 0.5);
        index.bounds.push_back(first + turn);
        return index;
    }
    index.bounds.push_back(lower);
    for (qsizetype i = 1; i < count; ++i)
        index.bounds.push_back((centres[std::size_t(i - 1)] + centres[std::size_t(i)]) * 0.5);
    index.bounds.push_back(upper);
    return index;
}

AxisIndex radialIndex(const QCPDataSource2D& source, const QCPRange& radialRange)
{
    AxisIndex index;
    const qsizetype count = source.ySize();
    if (count <= 0)
        return index;
    index.count = count;
    if (count == 1)
    {
        if (QCPRange::validRange(radialRange))
            index.bounds = { radialRange.lower, radialRange.upper };
        else
        {
            const double centre = source.yAt(0, 0);
            index.bounds = { centre - 0.5, centre + 0.5 };
        }
        return index;
    }
    std::vector<double> centres(static_cast<std::size_t>(count));
    for (qsizetype j = 0; j < count; ++j)
        centres[std::size_t(j)] = source.yAt(0, j);
    const double firstGap = centres[1] - centres[0];
    const double lastGap = centres.back() - centres[std::size_t(count - 2)];
    index.bounds.reserve(static_cast<std::size_t>(count + 1));
    index.bounds.push_back(centres.front() - firstGap * 0.5);
    for (qsizetype j = 1; j < count; ++j)
        index.bounds.push_back((centres[std::size_t(j - 1)] + centres[std::size_t(j)]) * 0.5);
    index.bounds.push_back(centres.back() + lastGap * 0.5);
    return index;
}
} // namespace

QCPPolarColorMap::QCPPolarColorMap()
    : QCPColorMapped(true, QCP::Capabilities { }), mPipeline(nullptr, this), mRenderer(this)
{
    mRenderer.setGradient(gradient());
    mRenderer.setDataRange(dataRange());
    mRenderer.setDataScale(dataScale());
    connect(&mPipeline, &QCPColormapPipeline::finished, this,
            [this](uint64_t generation)
            {
                if (generation == mRequestedGeneration && mInstalledKey && mRequestedKey)
                    mResultKey = mRequestedKey;
                mRenderer.invalidateMapImage();
                update();
                if (generation >= mDataGeneration && !mDataAnnounced)
                {
                    mDataAnnounced = true;
                    const QCPEmissionScope scope;
                    emitDataCommitted();
                }
            });
    connect(&mPipeline, &QCPColormapPipeline::busyChanged, this,
            [this](bool) { updateEffectiveBusy(); });
    colorMappingChanged();
}

QCPPolarColorMap::~QCPPolarColorMap()
{
    beginTeardown(this);
    closeFeed();
    mPipeline.retire();
    mDataSource.reset();
}

void QCPPolarColorMap::retireParts()
{
    mPipeline.retire();
    QCPPlottable::retireParts();
}

void QCPPolarColorMap::setDataSource(std::unique_ptr<QCPDataSource2D> source)
{
    setDataSource(std::shared_ptr<QCPDataSource2D>(std::move(source)));
}

void QCPPolarColorMap::setDataSource(std::shared_ptr<QCPDataSource2D> source)
{
    update();
    showSource(std::move(source));
}

void QCPPolarColorMap::showSource(std::shared_ptr<QCPDataSource2D> source)
{
    mDataSource = std::move(source);
    mInstalledKey.reset();
    mRequestedKey.reset();
    mResultKey.reset();
    mRequestedGeneration = 0;
    mPipeline.clearTransform();
    if (!mDataSource)
        update();
    const QPointer<QCPPolarColorMap> alive(this);
    mPipeline.setSource(mDataSource);
    if (!alive)
        return;
    mDataGeneration = mPipeline.currentGeneration();
    mDataAnnounced = false;
}

QCPPolarColorMapFeed QCPPolarColorMap::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, QCPPolarColorMapFeed());
    return { feedChannel(), this };
}

QCPRange QCPPolarColorMap::colorDataBounds(bool& found) const
{
    found = false;
    return mDataSource ? mDataSource->zRange(found) : QCPRange();
}

QCPRange QCPPolarColorMap::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    foundRange = false;
    return mDataSource ? mDataSource->xRange(foundRange, inSignDomain) : QCPRange();
}

QCPRange QCPPolarColorMap::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                         const QCPRange& inKeyRange) const
{
    foundRange = false;
    if (!mDataSource)
        return {};
    if (inKeyRange != QCPRange())
    {
        bool found = false;
        const QCPRange keys = mDataSource->xRange(found);
        if (found && (keys.upper < inKeyRange.lower || keys.lower > inKeyRange.upper))
            return {};
    }
    return mDataSource->yRange(foundRange, inSignDomain);
}

std::optional<double> QCPPolarColorMap::hitTest(QCP::Pixels at, QVariant* details) const
{
    if (!system() || !mDataSource)
        return std::nullopt;
    QCPPolarAxisAngular* angular = qobject_cast<QCPPolarAxisAngular*>(system()->keyAxis());
    QCPPolarAxisRadial* radial = qobject_cast<QCPPolarAxisRadial*>(system()->valueAxis());
    if (!angular || !radial)
        return std::nullopt;
    const double turn = angular->range().size();
    const QCPTransform frame = system()->transform();
    if (!(turn > 0.0) || !frame.valid())
        return std::nullopt;
    const QCP::Data data = frame.inverse(QPointF(at.x, at.y));
    qsizetype angleIndex = 0, radiusIndex = 0;
    if (!angularIndex(*mDataSource, turn).lookup(data.x, angleIndex)
        || !radialIndex(*mDataSource, radial->range()).lookup(data.y, radiusIndex))
        return std::nullopt;
    if (details)
        details->setValue(QCPDataSelection(QCPDataRange(0, 1)));
    return (mParentPlot ? mParentPlot->selectionTolerance() : 5.0) * 0.99;
}

void QCPPolarColorMap::colorMappingChanged()
{
    mRenderer.setDataScale(dataScale());
    mRenderer.setDataRange(dataRange());
    mRenderer.setGradient(gradient());
    update();
}

void QCPPolarColorMap::installTransform(const RenderKey& key)
{
    mPipeline.setTransform(TransformKind::ViewportIndependent,
        [key](const QCPDataSource2D& source, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPColorMapData> { return QCPPolarColorMap::buildGrid(source, key); });
}

std::shared_ptr<QCPColorMapData> QCPPolarColorMap::buildGrid(const QCPDataSource2D& source,
                                                             const RenderKey& key)
{
    if (!key.frame.valid() || key.width <= 0 || key.height <= 0)
        return nullptr;
    const double centreX = (key.left + key.right) * 0.5;
    const double centreY = (key.top + key.bottom) * 0.5;
    const double radius = (key.right - key.left) * 0.5;
    if (!(radius > 0.0))
        return nullptr;
    const AxisIndex angles = angularIndex(source, key.turn);
    const AxisIndex radii = radialIndex(source, key.radialRange);
    if (angles.count <= 0 || radii.count <= 0)
        return nullptr;

    const int width = key.width;
    const int height = key.height;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    QVector<double> cells(qsizetype { width } * height, nan);
    double* const raw = cells.data();
    const int chunks = std::max(1, std::min(height, qcp::algo::innerThreadCount()));
    qcp::algo::forEachChunk(height, chunks,
        [&](int begin, int end)
        {
            for (int v = begin; v < end; ++v)
            {
                const int yTop = height - 1 - v;
                const double y
                    = key.top + (yTop + 0.5) * (key.bottom - key.top) / double(height);
                for (int x = 0; x < width; ++x)
                {
                    const double px = key.left + (x + 0.5) * (key.right - key.left) / double(width);
                    const double dx = px - centreX;
                    const double dy = y - centreY;
                    if (dx * dx + dy * dy > radius * radius)
                        continue;
                    const QCP::Data at = key.frame.inverse(QPointF(px, y));
                    if (!std::isfinite(at.x) || !std::isfinite(at.y))
                        continue;
                    qsizetype angleIndex = 0, radiusIndex = 0;
                    if (!angles.lookup(at.x, angleIndex) || !radii.lookup(at.y, radiusIndex))
                        continue;
                    const double z = source.zAt(angleIndex, radiusIndex);
                    if (!std::isfinite(z))
                        continue;
                    raw[qsizetype(v) * width + x] = z;
                }
            }
        });
    return std::make_shared<QCPColorMapData>(
        QCP::GridSize { width, height },
        QCP::Extent { QCPRange(key.left, key.right), QCPRange(key.top, key.bottom) },
        std::move(cells));
}

void QCPPolarColorMap::recordImage(QCPDrawContext& context, const QCPColorMapData& grid,
                                   QCPColormapRenderer& renderer) const
{
    if (renderer.mapImageInvalidated() || renderer.keyIsVertical())
        renderer.updateMapImage(&grid, false);
    const QImage& image = renderer.mapImage();
    if (image.isNull())
        return;
    const QCPRange xs = grid.keyRange();
    const QCPRange ys = grid.valueRange();
    context.image(QCP::Pixels { xs.lower, ys.lower }, QCP::Pixels { xs.upper, ys.upper }, image,
                  {}, false);
}

void QCPPolarColorMap::draw(QCPDrawContext& context) const
{
    if (!system() || !mDataSource)
        return;
    auto* self = const_cast<QCPPolarColorMap*>(this);
    QCPPolarArea* area = qobject_cast<QCPPolarArea*>(this->area());
    QCPPolarAxisAngular* angular = qobject_cast<QCPPolarAxisAngular*>(system()->keyAxis());
    QCPPolarAxisRadial* radial = qobject_cast<QCPPolarAxisRadial*>(system()->valueAxis());
    if (!area || !angular || !radial)
        return;
    const double radius = area->radius();
    const double turn = angular->range().size();
    if (!(radius > 0.0) || !(turn > 0.0))
        return;
    const QPointF centre = area->center();
    const QCPTransform frame = context.transform();
    RenderKey key;
    key.frame = frame;
    key.left = centre.x() - radius;
    key.top = centre.y() - radius;
    key.right = centre.x() + radius;
    key.bottom = centre.y() + radius;
    key.width = std::max(1, int(std::ceil((key.right - key.left) * 1.0)));
    key.height = std::max(1, int(std::ceil((key.bottom - key.top) * 1.0)));
    key.turn = turn;
    key.radialRange = radial->range();

    if (context.exporting())
    {
        std::shared_ptr<QCPColorMapData> grid;
        if (mResultKey && *mResultKey == key && mPipeline.result() && !mPipeline.isBusy())
            grid = std::make_shared<QCPColorMapData>(*mPipeline.result());
        else
            grid = buildGrid(*mDataSource, key);
        if (!grid || grid->isEmpty())
            return;
        QCPColormapRenderer renderer = mRenderer;
        renderer.updateMapImage(grid.get(), false);
        recordImage(context, *grid, renderer);
        return;
    }

    if (!mResultKey || !(*mResultKey == key))
    {
        if (!mInstalledKey || !(*mInstalledKey == key))
        {
            self->installTransform(key);
            self->mPipeline.onDataChanged();
            self->mRequestedGeneration = self->mPipeline.currentGeneration();
            self->mRequestedKey = key;
            self->mInstalledKey = key;
        }
    }
    if (const QCPColorMapData* grid = mPipeline.result())
        if (!grid->isEmpty())
            recordImage(context, *grid, self->mRenderer);
}

void QCPPolarColorMap::drawLegendIcon(QCPDrawContext& icon) const
{
    icon.image(QCP::Data { 0, 0 }, QCP::Data { 1, 1 },
               const_cast<QCPColormapRenderer&>(mRenderer).gradientImage(32, 18));
}

bool QCPPolarColorMap::canProduceContent() const
{
    return system() && mDataSource && mPipeline.result() != nullptr;
}
