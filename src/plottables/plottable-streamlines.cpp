#include "plottable-streamlines.h"

#include "../axis/axis.h"
#include "../core.h"
#include "../painting/draw-context.h"
#include "../selection.h"
#include "../signal-delivery.h"
#include "../teardown.h"

#include <QHashFunctions>
#include <algorithm>
#include <cmath>
#include <limits>
#include <span>

namespace
{
constexpr double kTiny = 1e-12;
constexpr int kSeedsPerDensity = 30;

class GridField
{
public:
    GridField(const QCPDataSource2D& u, const QCPDataSource2D& v)
            : mU(u), mV(v), mNx(u.xSize()), mNy(u.ySize()),
              mRawU(u.rawZ()), mRawV(v.rawZ())
    {
        mXs.resize(static_cast<std::size_t>(std::max<qsizetype>(0, mNx)));
        mYs.resize(static_cast<std::size_t>(std::max<qsizetype>(0, mNy)));
        for (qsizetype i = 0; i < mNx; ++i)
            mXs[static_cast<std::size_t>(i)] = u.xAt(i);
        if (mNx > 0)
            for (qsizetype j = 0; j < mNy; ++j)
                mYs[static_cast<std::size_t>(j)] = u.yAt(0, j);
    }

    [[nodiscard]] bool usable() const
    {
        return mNx >= 2 && mNy >= 2 && mV.xSize() == mNx && mV.ySize() == mNy
            && !mU.yIs2D() && !mV.yIs2D() && xExtent() > 0.0 && yExtent() > 0.0
            && std::isfinite(xExtent()) && std::isfinite(yExtent())
            && monotonic(mXs) && monotonic(mYs);
    }
    [[nodiscard]] const std::vector<double>& xs() const { return mXs; }
    [[nodiscard]] const std::vector<double>& ys() const { return mYs; }
    [[nodiscard]] double xExtent() const
    {
        return mXs.size() >= 2 ? std::abs(mXs.back() - mXs.front()) : 0.0;
    }
    [[nodiscard]] double yExtent() const
    {
        return mYs.size() >= 2 ? std::abs(mYs.back() - mYs.front()) : 0.0;
    }
    [[nodiscard]] double xMin() const
    {
        return mXs.size() >= 2 ? std::min(mXs.front(), mXs.back()) : 0.0;
    }
    [[nodiscard]] double yMin() const
    {
        return mYs.size() >= 2 ? std::min(mYs.front(), mYs.back()) : 0.0;
    }
    [[nodiscard]] double xMax() const { return xMin() + xExtent(); }
    [[nodiscard]] double yMax() const { return yMin() + yExtent(); }

    [[nodiscard]] bool sample(double x, double y, double& fu, double& fv) const
    {
        if (!usable() || x < xMin() || x > xMax() || y < yMin() || y > yMax())
            return false;
        const qsizetype ix = indexOf(mXs, x);
        const qsizetype iy = indexOf(mYs, y);
        if (ix < 0 || iy < 0)
            return false;
        const double x0 = mXs[std::size_t(ix)], x1 = mXs[std::size_t(ix + 1)];
        const double y0 = mYs[std::size_t(iy)], y1 = mYs[std::size_t(iy + 1)];
        const double tx = x1 != x0 ? (x - x0) / (x1 - x0) : 0.0;
        const double ty = y1 != y0 ? (y - y0) / (y1 - y0) : 0.0;
        const double u00 = value(mRawU, mU, ix, iy), u10 = value(mRawU, mU, ix + 1, iy);
        const double u01 = value(mRawU, mU, ix, iy + 1), u11 = value(mRawU, mU, ix + 1, iy + 1);
        const double v00 = value(mRawV, mV, ix, iy), v10 = value(mRawV, mV, ix + 1, iy);
        const double v01 = value(mRawV, mV, ix, iy + 1), v11 = value(mRawV, mV, ix + 1, iy + 1);
        if (!std::isfinite(u00) || !std::isfinite(u10) || !std::isfinite(u01)
            || !std::isfinite(u11) || !std::isfinite(v00) || !std::isfinite(v10)
            || !std::isfinite(v01) || !std::isfinite(v11))
            return false;
        const double bottomU = u00 + (u10 - u00) * tx;
        const double topU = u01 + (u11 - u01) * tx;
        const double bottomV = v00 + (v10 - v00) * tx;
        const double topV = v01 + (v11 - v01) * tx;
        fu = bottomU + (topU - bottomU) * ty;
        fv = bottomV + (topV - bottomV) * ty;
        return std::isfinite(fu) && std::isfinite(fv);
    }

    [[nodiscard]] bool direction(double nx, double ny, double& dx, double& dy) const
    {
        double u = 0, v = 0;
        if (!sample(xMin() + nx * xExtent(), yMin() + ny * yExtent(), u, v))
            return false;
        const double du = u / xExtent();
        const double dv = v / yExtent();
        const double length = std::hypot(du, dv);
        if (!(length > kTiny))
            return false;
        dx = du / length;
        dy = dv / length;
        return true;
    }

    [[nodiscard]] QPointF point(double nx, double ny) const
    {
        return { xMin() + nx * xExtent(), yMin() + ny * yExtent() };
    }

private:
    [[nodiscard]] static bool monotonic(const std::vector<double>& grid)
    {
        if (grid.size() < 2 || !std::isfinite(grid.front()) || !std::isfinite(grid.back()))
            return false;
        const bool ascending = grid.back() > grid.front();
        for (std::size_t i = 1; i < grid.size(); ++i)
        {
            if (!std::isfinite(grid[i]))
                return false;
            if (ascending ? !(grid[i] > grid[i - 1]) : !(grid[i] < grid[i - 1]))
                return false;
        }
        return true;
    }

    [[nodiscard]] static qsizetype indexOf(const std::vector<double>& grid, double value)
    {
        if (grid.size() < 2)
            return -1;
        const bool ascending = grid.back() > grid.front();
        const auto it = ascending ? std::upper_bound(grid.begin(), grid.end(), value)
                                  : std::lower_bound(grid.begin(), grid.end(), value,
                                                     std::greater<double>());
        const qsizetype position = qsizetype(it - grid.begin());
        if (position == 0)
            return 0;
        if (position >= qsizetype(grid.size()))
            return qsizetype(grid.size()) - 2;
        return position - 1;
    }

    [[nodiscard]] static double value(const QCPRawColumn& raw, const QCPDataSource2D& source,
                                      qsizetype i, qsizetype j)
    {
        const qsizetype ny = source.ySize();
        const std::size_t index = static_cast<std::size_t>(i * ny + j);
        if (raw && raw.stride == 1)
        {
            if (raw.type == QCPRawColumn::Type::Double)
                return static_cast<const double*>(raw.data)[index];
            if (raw.type == QCPRawColumn::Type::Float)
                return static_cast<const float*>(raw.data)[index];
        }
        return source.zAt(i, j);
    }

    const QCPDataSource2D& mU;
    const QCPDataSource2D& mV;
    qsizetype mNx = 0;
    qsizetype mNy = 0;
    QCPRawColumn mRawU, mRawV;
    std::vector<double> mXs, mYs;
};
} // namespace

QCPStreamlines::QCPStreamlines() : QCPPlottable() { }

QCPStreamlines::~QCPStreamlines()
{
    beginTeardown(this);
}

void QCPStreamlines::setDataSource(std::shared_ptr<const QCPDataSource2D> u,
                                   std::shared_ptr<const QCPDataSource2D> v)
{
    if (!u && !v)
    {
        mU.reset();
        mV.reset();
        mLinesValid = false;
        update();
        emitDataCommitted();
        return;
    }
    QCP_CHECK_OR_RETURN(u && v, "streamlines need both a u and a v field source");
    QCP_CHECK_OR_RETURN(u->xSize() == v->xSize() && u->ySize() == v->ySize(),
                        "u and v need the same grid: their sizes differ");
    QCP_CHECK_OR_RETURN(!u->yIs2D() && !v->yIs2D(),
                        "streamlines need y per row, not y per column");
    QCP_CHECK_OR_RETURN(u->xSize() >= 2 && u->ySize() >= 2,
                        "streamlines need at least two rows and two columns");
    const GridField field(*u, *v);
    QCP_CHECK_OR_RETURN(field.usable(),
                        "the grid needs two distinct finite x values and two distinct finite y values");
    mU = std::move(u);
    mV = std::move(v);
    mLinesValid = false;
    update();
    emitDataCommitted();
}

void QCPStreamlines::setDensity(double density)
{
    const QCPEmissionScope scope;
    QCP_CHECK_OR_RETURN(std::isfinite(density) && density > 0.0,
                        "density must be finite and positive");
    if (mDensity == density)
        return;
    mDensity = density;
    mLinesValid = false;
    update();
    qcpEmit(this, mParentPlot, &QCPStreamlines::densityChanged, mDensity);
}

const std::vector<std::vector<QPointF>>& QCPStreamlines::lines() const
{
    if (!mLinesValid)
        computeLines();
    return mLines;
}

void QCPStreamlines::computeLines() const
{
    mLinesValid = true;
    mLines.clear();
    if (!mU || !mV)
        return;
    const GridField field(*mU, *mV);
    if (!field.usable())
        return;
    const int seedCount = std::max(1, int(std::lround(mDensity * kSeedsPerDensity)));
    const double spacing = 1.0 / double(seedCount);
    const double step = spacing / 5.0;
    const qsizetype maxSteps
        = std::clamp<qsizetype>(qsizetype(8.0 / step), 10, 20000);
    std::vector<int> owners(static_cast<std::size_t>(seedCount) * std::size_t(seedCount), -1);
    const auto cellIndex = [&](double nx, double ny) -> qsizetype
    {
        if (nx < 0.0 || nx > 1.0 || ny < 0.0 || ny > 1.0)
            return -1;
        const qsizetype ix = std::clamp<qsizetype>(
            qsizetype(std::floor(nx * seedCount)), 0, seedCount - 1);
        const qsizetype iy = std::clamp<qsizetype>(
            qsizetype(std::floor(ny * seedCount)), 0, seedCount - 1);
        return ix * seedCount + iy;
    };
    int nextLine = 0;
    for (int sx = 0; sx < seedCount; ++sx)
        for (int sy = 0; sy < seedCount; ++sy)
        {
            const double startX = (double(sx) + 0.5) * spacing;
            const double startY = (double(sy) + 0.5) * spacing;
            const qsizetype firstCell = cellIndex(startX, startY);
            if (firstCell < 0 || owners[std::size_t(firstCell)] >= 0)
                continue;
            double k1x = 0, k1y = 0;
            if (!field.direction(startX, startY, k1x, k1y))
                continue;
            const int lineId = nextLine++;
            owners[std::size_t(firstCell)] = lineId;
            const auto integrate = [&](double sign, std::vector<QPointF>& points)
            {
                double nx = startX, ny = startY;
                qsizetype currentCell = firstCell;
                qsizetype previousCell = -1;
                for (qsizetype stepIndex = 0; stepIndex < maxSteps; ++stepIndex)
                {
                    double d1x = 0, d1y = 0, d2x = 0, d2y = 0, d3x = 0, d3y = 0, d4x = 0, d4y = 0;
                    if (!field.direction(nx, ny, d1x, d1y)
                        || !field.direction(nx + sign * 0.5 * step * d1x,
                                            ny + sign * 0.5 * step * d1y, d2x, d2y)
                        || !field.direction(nx + sign * 0.5 * step * d2x,
                                            ny + sign * 0.5 * step * d2y, d3x, d3y)
                        || !field.direction(nx + sign * step * d3x, ny + sign * step * d3y,
                                            d4x, d4y))
                        break;
                    const double nextX = nx
                        + sign * step / 6.0 * (d1x + 2.0 * d2x + 2.0 * d3x + d4x);
                    const double nextY = ny
                        + sign * step / 6.0 * (d1y + 2.0 * d2y + 2.0 * d3y + d4y);
                    const qsizetype cellId = cellIndex(nextX, nextY);
                    if (cellId < 0)
                        break;
                    if (cellId != currentCell && cellId != previousCell
                        && owners[std::size_t(cellId)] >= 0)
                        break;
                    owners[std::size_t(cellId)] = lineId;
                    previousCell = currentCell;
                    currentCell = cellId;
                    nx = nextX;
                    ny = nextY;
                    points.push_back(field.point(nx, ny));
                }
            };
            std::vector<QPointF> backward;
            std::vector<QPointF> forward;
            integrate(-1.0, backward);
            integrate(1.0, forward);
            std::vector<QPointF> line;
            line.reserve(backward.size() + 1 + forward.size());
            for (auto it = backward.rbegin(); it != backward.rend(); ++it)
                line.push_back(*it);
            line.push_back(field.point(startX, startY));
            line.insert(line.end(), forward.begin(), forward.end());
            if (line.size() >= 2)
                mLines.push_back(std::move(line));
        }
}

QCPRange QCPStreamlines::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    if (!mU)
    {
        foundRange = false;
        return QCPRange();
    }
    return mU->xRange(foundRange, inSignDomain);
}

QCPRange QCPStreamlines::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                       const QCPRange& inKeyRange) const
{
    if (!mU)
    {
        foundRange = false;
        return QCPRange();
    }
    QCPRange range = mU->yRange(foundRange, inSignDomain);
    if (foundRange && inKeyRange != QCPRange())
    {
        bool xFound = false;
        const QCPRange xRange = mU->xRange(xFound);
        if (!xFound || xRange.upper < inKeyRange.lower || xRange.lower > inKeyRange.upper)
            foundRange = false;
    }
    return foundRange ? range : QCPRange();
}

void QCPStreamlines::draw(QCPDrawContext& context) const
{
    if (!mU || !mV)
        return;
    const QCPAxis* keyAxis = keyAxisRaw();
    const QCPAxis* valueAxis = valueAxisRaw();
    if (!keyAxis || !valueAxis)
        return;
    const std::vector<std::vector<QPointF>>& lines = this->lines();
    if (lines.empty())
        return;
    const double keyPixels = qcpKeyPixelsPerUnit(keyAxis);
    const double valuePixels = qcpKeyPixelsPerUnit(valueAxis);
    const double keySign = double(keyAxis->pixelOrientation());
    const double valueSign = double(valueAxis->pixelOrientation());
    const bool keyHorizontal = keyAxis->orientation() == Qt::Horizontal;
    const bool valueHorizontal = valueAxis->orientation() == Qt::Horizontal;
    for (const std::vector<QPointF>& line : lines)
    {
        auto points = std::make_shared<const std::vector<QPointF>>(line);
        context.polyline(points, mPen);
        double total = 0.0;
        for (std::size_t i = 1; i < line.size(); ++i)
            total += QLineF(line[i - 1], line[i]).length();
        const double half = total / 2.0;
        double walked = 0.0;
        for (std::size_t i = 1; i < line.size(); ++i)
        {
            const QLineF segment(line[i - 1], line[i]);
            const double length = segment.length();
            if (length <= 0.0)
                continue;
            if (walked + length >= half)
            {
                const double t = (half - walked) / length;
                const QPointF mid = line[i - 1] + (line[i] - line[i - 1]) * t;
                double sx = 0.0, sy = 0.0;
                const double dxData = line[i].x() - line[i - 1].x();
                const double dyData = line[i].y() - line[i - 1].y();
                if (keyHorizontal)
                    sx += dxData * keyPixels * keySign;
                else
                    sy += dxData * keyPixels * keySign;
                if (valueHorizontal)
                    sx += dyData * valuePixels * valueSign;
                else
                    sy += dyData * valuePixels * valueSign;
                const double pixelLength = std::hypot(sx, sy);
                if (pixelLength > 0.0)
                {
                    const double ux = sx / pixelLength, uy = sy / pixelLength;
                    const QCP::PixelOffset tip { ux * 4.0, uy * 4.0 };
                    const QCP::PixelOffset base { -ux * 4.0, -uy * 4.0 };
                    const QCP::PixelOffset left { base.dx - uy * 2.0, base.dy + ux * 2.0 };
                    const QCP::PixelOffset right { base.dx + uy * 2.0, base.dy - ux * 2.0 };
                    const QCP::Data centre { mid.x(), mid.y() };
                    context.line(centre + tip, centre + left, mPen);
                    context.line(centre + tip, centre + right, mPen);
                }
                break;
            }
            walked += length;
        }
    }
}

void QCPStreamlines::drawLegendIcon(QCPDrawContext& icon) const
{
    const QCP::Position points[] = {
        QCP::AxisRatio { 0.1, 0.55 }, QCP::AxisRatio { 0.35, 0.3 },
        QCP::AxisRatio { 0.6, 0.7 }, QCP::AxisRatio { 0.88, 0.45 },
    };
    icon.polyline(std::span<const QCP::Position>(points, 4), mPen);
    const QCP::Position head[] = { QCP::AxisRatio { 0.88, 0.45 }, QCP::AxisRatio { 0.68, 0.35 },
                                   QCP::AxisRatio { 0.66, 0.62 } };
    icon.line(head[0], head[1], mPen);
    icon.line(head[0], head[2], mPen);
}

#include "../datasource/soa-datasource-2d.h"

template <QCPNumberRange X, QCPNumberRange Y, QCPNumbersOnly U, QCPNumbersOnly V>
void QCPStreamlines::setData(const X& x, const Y& y, const U& u, const V& v)
{
    std::vector<double> xs = qcp::toDoubles(x);
    std::vector<double> ys = qcp::toDoubles(y);
    std::vector<double> us = qcp::toDoubles(u);
    std::vector<double> vs = qcp::toDoubles(v);
    if (xs.empty() || ys.empty() || us.size() != xs.size() * ys.size()
        || vs.size() != xs.size() * ys.size())
    {
        qcp::reportMisuse(Q_FUNC_INFO, "u and v need one value per grid point: x.size() * y.size()");
        return;
    }
    auto uSource = std::make_shared<QCPSoADataSource2D<std::vector<double>, std::vector<double>,
                                                       std::vector<double>>>(
        xs, ys, us);
    auto vSource = std::make_shared<QCPSoADataSource2D<std::vector<double>, std::vector<double>,
                                                       std::vector<double>>>(
        xs, ys, vs);
    setDataSource(std::move(uSource), std::move(vSource));
}
