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
            && !mU.yIs2D() && !mV.yIs2D() && xSpan() > 0.0 && ySpan() > 0.0;
    }
    [[nodiscard]] const std::vector<double>& xs() const { return mXs; }
    [[nodiscard]] const std::vector<double>& ys() const { return mYs; }
    [[nodiscard]] double xSpan() const
    {
        return mXs.size() >= 2 ? mXs.back() - mXs.front() : 0.0;
    }
    [[nodiscard]] double ySpan() const
    {
        return mYs.size() >= 2 ? mYs.back() - mYs.front() : 0.0;
    }
    [[nodiscard]] qsizetype nx() const { return mNx; }
    [[nodiscard]] qsizetype ny() const { return mNy; }

    [[nodiscard]] double cellSize() const
    {
        double smallest = std::numeric_limits<double>::infinity();
        for (qsizetype i = 0; i + 1 < mNx; ++i)
            if (const double step = mXs[std::size_t(i + 1)] - mXs[std::size_t(i)]; step > 0)
                smallest = std::min(smallest, step);
        for (qsizetype j = 0; j + 1 < mNy; ++j)
            if (const double step = mYs[std::size_t(j + 1)] - mYs[std::size_t(j)]; step > 0)
                smallest = std::min(smallest, step);
        return std::isfinite(smallest) ? smallest : 1.0;
    }

    [[nodiscard]] bool cellOf(double x, double y, qsizetype& ix, qsizetype& iy) const
    {
        if (!(x >= mXs.front() && x <= mXs.back() && y >= mYs.front() && y <= mYs.back()))
            return false;
        ix = indexOf(mXs, x);
        iy = indexOf(mYs, y);
        return ix >= 0 && iy >= 0;
    }

    [[nodiscard]] bool sample(double x, double y, double& fu, double& fv) const
    {
        if (!usable() || x < mXs.front() || x > mXs.back() || y < mYs.front() || y > mYs.back())
            return false;
        const qsizetype ix = indexOf(mXs, x);
        const qsizetype iy = indexOf(mYs, y);
        if (ix < 0 || iy < 0)
            return false;
        const double x0 = mXs[std::size_t(ix)], x1 = mXs[std::size_t(ix + 1)];
        const double y0 = mYs[std::size_t(iy)], y1 = mYs[std::size_t(iy + 1)];
        const double tx = x1 > x0 ? (x - x0) / (x1 - x0) : 0.0;
        const double ty = y1 > y0 ? (y - y0) / (y1 - y0) : 0.0;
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

    [[nodiscard]] bool direction(double x, double y, double& dx, double& dy) const
    {
        double u = 0, v = 0;
        if (!sample(x, y, u, v))
            return false;
        const double length = std::hypot(u, v);
        if (!(length > kTiny))
            return false;
        dx = u / length;
        dy = v / length;
        return true;
    }

private:
    [[nodiscard]] static qsizetype indexOf(const std::vector<double>& grid, double value)
    {
        const auto upper = std::upper_bound(grid.begin(), grid.end(), value);
        if (upper == grid.begin())
            return 0;
        const qsizetype index = qsizetype(upper - grid.begin()) - 1;
        return std::clamp<qsizetype>(index, 0, qsizetype(grid.size()) - 2);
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
    QCP_CHECK_OR_RETURN(u->xSize() == v->xSize() && u->ySize() == v->ySize()
                            && u->yIs2D() == v->yIs2D(),
                        "u and v need the same grid");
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
    mHeadLength = 0.0;
    if (!mU || !mV)
        return;
    const GridField field(*mU, *mV);
    if (!field.usable() || !(field.xSpan() > 0.0) || !(field.ySpan() > 0.0))
        return;
    const int seedCount = std::max(1, int(std::lround(mDensity * kSeedsPerDensity)));
    const double xMin = field.xs().front(), xMax = field.xs().back();
    const double yMin = field.ys().front(), yMax = field.ys().back();
    const double spacingX = field.xSpan() / seedCount;
    const double spacingY = field.ySpan() / seedCount;
    const double cell = std::min(spacingX, spacingY);
    if (!(cell > 0.0))
        return;
    const double step = cell / 5.0;
    mHeadLength = cell;
    std::vector<int> owners(static_cast<std::size_t>(seedCount * seedCount), -1);
    auto cellIndex = [&](double x, double y) -> qsizetype
    {
        if (x < xMin || x > xMax || y < yMin || y > yMax)
            return -1;
        const qsizetype ix = std::clamp<qsizetype>(
            qsizetype(std::floor((x - xMin) / spacingX)), 0, seedCount - 1);
        const qsizetype iy = std::clamp<qsizetype>(
            qsizetype(std::floor((y - yMin) / spacingY)), 0, seedCount - 1);
        return ix * seedCount + iy;
    };
    const qsizetype maxSteps
        = std::clamp<qsizetype>(qsizetype(8.0 * std::max(field.xSpan(), field.ySpan()) / step), 10,
                                20000);
    int nextLine = 0;
    for (int sx = 0; sx < seedCount; ++sx)
        for (int sy = 0; sy < seedCount; ++sy)
        {
            const double x0 = xMin + (double(sx) + 0.5) * spacingX;
            const double y0 = yMin + (double(sy) + 0.5) * spacingY;
            const qsizetype firstCell = cellIndex(x0, y0);
            if (firstCell < 0 || owners[std::size_t(firstCell)] >= 0)
                continue;
            double k1x = 0, k1y = 0;
            if (!field.direction(x0, y0, k1x, k1y))
                continue;
            const int lineId = nextLine++;
            std::vector<QPointF> line;
            line.emplace_back(x0, y0);
            owners[std::size_t(firstCell)] = lineId;
            double x = x0, y = y0;
            for (qsizetype stepIndex = 0; stepIndex < maxSteps; ++stepIndex)
            {
                if (!field.direction(x, y, k1x, k1y))
                    break;
                double k2x = 0, k2y = 0, k3x = 0, k3y = 0, k4x = 0, k4y = 0;
                if (!field.direction(x + 0.5 * step * k1x, y + 0.5 * step * k1y, k2x, k2y))
                    break;
                if (!field.direction(x + 0.5 * step * k2x, y + 0.5 * step * k2y, k3x, k3y))
                    break;
                if (!field.direction(x + step * k3x, y + step * k3y, k4x, k4y))
                    break;
                const double nxPos = x + step / 6.0 * (k1x + 2.0 * k2x + 2.0 * k3x + k4x);
                const double nyPos = y + step / 6.0 * (k1y + 2.0 * k2y + 2.0 * k3y + k4y);
                const qsizetype cellId = cellIndex(nxPos, nyPos);
                if (cellId < 0)
                    break;
                if (owners[std::size_t(cellId)] >= 0 && owners[std::size_t(cellId)] != lineId)
                    break;
                owners[std::size_t(cellId)] = lineId;
                x = nxPos;
                y = nyPos;
                line.emplace_back(x, y);
            }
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
    const std::vector<std::vector<QPointF>>& lines = this->lines();
    if (lines.empty())
        return;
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
                const QPointF dir = (line[i] - line[i - 1]) / length;
                const QPointF perp(-dir.y(), dir.x());
                const double head = std::max(mHeadLength, 1e-12);
                const QPointF tip = mid + dir * (head * 0.5);
                const QPointF base = mid - dir * (head * 0.5);
                context.line(QCP::Data { tip.x(), tip.y() },
                             QCP::Data { base.x() + perp.x() * head * 0.6,
                                         base.y() + perp.y() * head * 0.6 },
                             mPen);
                context.line(QCP::Data { tip.x(), tip.y() },
                             QCP::Data { base.x() - perp.x() * head * 0.6,
                                         base.y() - perp.y() * head * 0.6 },
                             mPen);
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
