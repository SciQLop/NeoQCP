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
#include <iterator>
#include <limits>
#include <optional>
#include <span>

namespace
{
constexpr int kLinesPerDensity = 30;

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

    //! Of a usable() field.
    [[nodiscard]] bool sample(double x, double y, double& fu, double& fv) const
    {
        if (x < xMin() || x > xMax() || y < yMin() || y > yMax())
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
        if (!(length > 0.0) || !std::isfinite(length))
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

//! Evenly spaced lines through the unit square of a field, after Jobard and Lefer, "Creating
//! Evenly-Spaced Streamlines of Arbitrary Density" (1997): a line starts one spacing beside another
//! and ends half a spacing from any, itself included.
class EvenLines
{
public:
    EvenLines(const GridField& field, double density)
            : mField(field)
            , mCells(std::max(1, int(std::lround(density * kLinesPerDensity))))
            , mSpacing(1.0 / mCells)
            , mStep(mSpacing / 5.0)
            , mPoints(std::size_t(mCells) * std::size_t(mCells))
    {
    }

    [[nodiscard]] std::vector<std::vector<QPointF>> trace()
    {
        std::vector<std::vector<QPointF>> lines;
        for (int cell = 0; cell < mCells * mCells; ++cell)
        {
            traceFrom(QPointF(cell / mCells + 0.5, cell % mCells + 0.5) * mSpacing, lines);
            for (; mNextBeside < lines.size(); ++mNextBeside)
                traceBeside(mNextBeside, lines);
        }
        return lines;
    }

private:
    static constexpr int kOwnSteps = 8; //!< how many steps of a line may lie near its end

    struct Placed
    {
        QPointF at;
        int line;
        int step; //!< from the line's start, negative against the field
    };

    void traceBeside(std::size_t line, std::vector<std::vector<QPointF>>& lines)
    {
        for (std::size_t i = 1; i < lines[line].size(); i += 2)
        {
            const QPointF at = lines[line][i], along = at - lines[line][i - 1];
            const QPointF beside
                = QPointF(-along.y(), along.x()) * (mSpacing / std::hypot(along.x(), along.y()));
            traceFrom(at + beside, lines);
            traceFrom(at - beside, lines);
        }
    }

    void traceFrom(const QPointF& start, std::vector<std::vector<QPointF>>& lines)
    {
        // A start beside a line lies one spacing from it, give or take the rounding.
        const int line = int(lines.size());
        if (!inside(start) || crowded(start, 0.99 * mSpacing, line, 0))
            return;
        place(start, line, 0);
        const std::vector<QPointF> back = follow(start, -1, line);
        std::vector<QPointF> points(back.rbegin(), back.rend());
        points.push_back(start);
        if (points.size() > kOwnSteps && closes(back.back(), -1, start))
            points.insert(points.begin(), start);
        else
            std::ranges::copy(follow(start, 1, line), std::back_inserter(points));
        if (points.size() > 1)
            lines.push_back(std::move(points));
        else
            pointsAt(start).pop_back();
    }

    std::vector<QPointF> follow(QPointF at, int sign, int line)
    {
        std::vector<QPointF> points;
        const int maxSteps = std::min(200 * mCells, 20000);
        for (int step = 1; step <= maxSteps; ++step)
        {
            const std::optional<QPointF> next = stepFrom(at, sign * mStep);
            if (!next || !inside(*next) || crowded(*next, 0.5 * mSpacing, line, sign * step))
                break;
            at = *next;
            place(at, line, sign * step);
            points.push_back(at);
        }
        return points;
    }

    //! Whether the last steps of a line that came near itself lead back to its start: a closed orbit.
    [[nodiscard]] bool closes(QPointF at, int sign, const QPointF& start) const
    {
        for (int step = 0; step < 5; ++step)
        {
            const std::optional<QPointF> next = stepFrom(at, sign * mStep);
            if (!next)
                return false;
            const QPointF along = *next - at, toStart = start - at;
            const double share = std::clamp(QPointF::dotProduct(toStart, along)
                                                / QPointF::dotProduct(along, along), 0.0, 1.0);
            const QPointF off = toStart - along * share;
            if (std::hypot(off.x(), off.y()) < 0.1 * mSpacing)
                return true;
            at = *next;
        }
        return false;
    }

    //! One Runge-Kutta step of fourth order.
    [[nodiscard]] std::optional<QPointF> stepFrom(const QPointF& at, double length) const
    {
        const auto direction = [&](const QPointF& from) -> std::optional<QPointF>
        {
            double dx = 0, dy = 0;
            if (!mField.direction(from.x(), from.y(), dx, dy))
                return std::nullopt;
            return QPointF(dx, dy);
        };
        const auto a = direction(at);
        const auto b = a ? direction(at + *a * (length / 2)) : a;
        const auto c = b ? direction(at + *b * (length / 2)) : b;
        const auto d = c ? direction(at + *c * length) : c;
        if (!d)
            return std::nullopt;
        return at + (*a + 2 * *b + 2 * *c + *d) * (length / 6);
    }

    //! Whether a point lies nearer than \a distance, which is at most a spacing. The last few steps
    //! of the line itself always do.
    [[nodiscard]] bool crowded(const QPointF& at, double distance, int line, int step) const
    {
        const int column = cellOf(at.x()), row = cellOf(at.y());
        for (int x = std::max(0, column - 1); x <= std::min(mCells - 1, column + 1); ++x)
            for (int y = std::max(0, row - 1); y <= std::min(mCells - 1, row + 1); ++y)
                for (const Placed& other : mPoints[std::size_t(x) * mCells + y])
                    if (std::hypot(other.at.x() - at.x(), other.at.y() - at.y()) < distance
                        && (other.line != line || std::abs(other.step - step) > kOwnSteps))
                        return true;
        return false;
    }

    [[nodiscard]] static bool inside(const QPointF& at)
    {
        return at.x() >= 0.0 && at.x() <= 1.0 && at.y() >= 0.0 && at.y() <= 1.0;
    }
    [[nodiscard]] int cellOf(double at) const { return std::clamp(int(at * mCells), 0, mCells - 1); }
    [[nodiscard]] std::vector<Placed>& pointsAt(const QPointF& at)
    {
        return mPoints[std::size_t(cellOf(at.x())) * mCells + cellOf(at.y())];
    }
    void place(const QPointF& at, int line, int step) { pointsAt(at).push_back({ at, line, step }); }

    const GridField& mField;
    int mCells;
    double mSpacing;
    double mStep;
    std::vector<std::vector<Placed>> mPoints; //!< by square cell, one spacing wide
    std::size_t mNextBeside = 0;
};
} // namespace

QCPStreamlines::QCPStreamlines() : QCPPlottable(), mPipeline(nullptr, this)
{
    installTransform();
    connect(&mPipeline, &QCPAsyncPipelineBase::finished, this, [this] { update(); });
    connect(&mPipeline, &QCPAsyncPipelineBase::busyChanged, this, [this] { updateEffectiveBusy(); });
}

void QCPStreamlines::retireParts()
{
    mPipeline.retire();
    QCPPlottable::retireParts();
}

QCPStreamlines::~QCPStreamlines()
{
    beginTeardown(this);
}

void QCPStreamlines::setDataSource(std::shared_ptr<const QCPDataSource2D> u,
                                   std::shared_ptr<const QCPDataSource2D> v)
{
    const QCPEmissionScope scope;
    if (!u && !v)
    {
        mU.reset();
        mV.reset();
        mPipeline.setSource(nullptr);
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
    mPipeline.setSource(std::make_shared<const Field>(Field { mU, mV }));
    update();
    emitDataCommitted();
}

void QCPStreamlines::setDensity(double density)
{
    const QCPEmissionScope scope;
    QCP_CHECK_OR_RETURN(density > 0.0 && density <= 10.0, "density must be above 0 and at most 10");
    if (mDensity == density)
        return;
    mDensity = density;
    installTransform();
    mPipeline.onDataChanged();
    update();
    qcpEmit(this, mParentPlot, &QCPStreamlines::densityChanged, mDensity);
}

void QCPStreamlines::installTransform()
{
    mPipeline.setTransform(TransformKind::ViewportIndependent,
                           [density = mDensity](const Field& field, const ViewportParams&, std::any&)
                           {
                               return std::make_shared<std::shared_ptr<const Lines>>(
                                   std::make_shared<const Lines>(linesOf(field, density)));
                           });
}

std::shared_ptr<const QCPStreamlines::Lines> QCPStreamlines::currentLines() const
{
    const std::shared_ptr<const Lines>* lines = mPipeline.result();
    return lines ? *lines : nullptr;
}

const std::vector<std::vector<QPointF>>& QCPStreamlines::lines() const
{
    static const Lines none;
    if (mPipeline.resultIsOfOlderData() && mPipeline.runSynchronously(ViewportParams {}))
    {
        mPipeline.supersedeEarlierJobs();
        const_cast<QCPStreamlines*>(this)->update();
    }
    const std::shared_ptr<const Lines>* lines = mPipeline.result();
    return lines ? **lines : none;
}

// An export runs no event loop: the lines of a job would come too late.
bool QCPStreamlines::prepareExport()
{
    (void)lines();
    return false; // they change no layout
}

QCPStreamlines::Lines QCPStreamlines::linesOf(const Field& sources, double density)
{
    Lines lines;
    const GridField field(*sources.u, *sources.v);
    if (!field.usable())
        return lines;
    for (std::vector<QPointF>& line : EvenLines(field, density).trace())
    {
        for (QPointF& point : line)
            point = field.point(point.x(), point.y());
        lines.push_back(std::move(line));
    }
    return lines;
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
    const std::shared_ptr<const Lines> shared = currentLines();
    if (!shared)
        return;
    const QCPAxis* keyAxis = keyAxisRaw();
    const QCPAxis* valueAxis = valueAxisRaw();
    if (!keyAxis || !valueAxis)
        return;
    // The heads are offsets in pixels, which a zoom of either axis turns.
    const QCPRange keys = context.keyWindow().keys;
    const QCPRange values = context.valueWindow();
    const auto shown = [](const QCPRange& window, double at)
    { return !(window.size() > 0.0) || window.contains(at); };
    for (const std::vector<QPointF>& line : *shared)
    {
        // The recording shares the lines, which live as long as either.
        context.polyline(std::shared_ptr<const std::vector<QPointF>>(shared, &line), mPen);
        const std::optional<Middle> middle = middleOf(line);
        if (!middle || !shown(keys, middle->at.x()) || !shown(values, middle->at.y()))
            continue;
        const double ux = middle->direction.x(), uy = middle->direction.y();
        const QCP::PixelOffset tip { ux * 4.0, uy * 4.0 };
        const QCP::PixelOffset left { -tip.dx - uy * 2.0, -tip.dy + ux * 2.0 };
        const QCP::PixelOffset right { -tip.dx + uy * 2.0, -tip.dy - ux * 2.0 };
        const QCP::Data centre { middle->at.x(), middle->at.y() };
        context.line(centre + tip, centre + left, mPen);
        context.line(centre + tip, centre + right, mPen);
    }
}

std::optional<QCPStreamlines::Middle> QCPStreamlines::middleOf(const std::vector<QPointF>& line) const
{
    std::vector<QPointF> pixels;
    pixels.reserve(line.size());
    for (const QPointF& point : line)
        pixels.push_back(coordsToPixels(point.x(), point.y()));
    const auto lengthTo = [&](std::size_t i)
    {
        const double length = std::hypot(pixels[i].x() - pixels[i - 1].x(), pixels[i].y() - pixels[i - 1].y());
        return std::isfinite(length) ? length : 0.0; // a log axis cannot place one of the ends
    };
    double total = 0.0;
    for (std::size_t i = 1; i < pixels.size(); ++i)
        total += lengthTo(i);
    double left = total / 2.0;
    for (std::size_t i = 1; i < pixels.size(); ++i)
    {
        const double length = lengthTo(i);
        if (length > 0.0 && length >= left)
            return Middle { line[i - 1] + (line[i] - line[i - 1]) * (left / length),
                            (pixels[i] - pixels[i - 1]) / length };
        left -= length;
    }
    return std::nullopt;
}

quint64 QCPStreamlines::dependencyRevision() const
{
    const QCPAxis* key = keyAxisRaw();
    const QCPAxis* value = valueAxisRaw();
    return qHashMulti(0, QCPPlottable::dependencyRevision(), key ? key->pixelOrientation() : 0,
                      value ? value->pixelOrientation() : 0);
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
