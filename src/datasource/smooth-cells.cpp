#include "smooth-cells.h"
#include "cell-span.h"
#include "datasource-2d.h"
#include "inner-pool.h"
#include "resample.h"
#include <Profiling.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

namespace qcp::algo2d {

namespace {

//! Where a coordinate lies on its axis, NaN for one that has no place there.
double positionIn(AxisSpace space, const QCPScale& scale, double value, double sign)
{
    if (space == AxisSpace::Linear)
        return value;
    if (space == AxisSpace::Log)
    {
        if (!std::isfinite(value) || value * sign <= 0.0)
            return kNoNeighbour;
        return value < 0 ? -scale.toScale(value) : scale.toScale(value);
    }
    return scale.toScale(value);
}

//! Several source cells taken together: the alpha-weighted sum of their values, and of the alphas.
struct Blend
{
    double value = 0, weight = 0;

    [[nodiscard]] bool isMissing() const { return std::isnan(value); }
    [[nodiscard]] Blend times(double share) const { return { value * share, weight * share }; }
    void add(const Blend& other)
    {
        value += other.value;
        weight += other.weight;
    }
};

constexpr Blend kMissing { kNoNeighbour, 0 };

//! The source centres an output cell is made of: all in [first, last], or a point between the two.
struct Sources
{
    qsizetype first, last;
    double beyondFirst = 0; //!< the way from the first to the last, from 0 to 1
    bool isMean = false;
    //! For a cubic: the distance between the two over the distance from the neighbour before the first to the last,
    //! and from the first to the neighbour behind the last. None without such a neighbour.
    std::optional<double> before {}, behind {};
};

//! \a positionOf gives the ascending positions of the centres [begin, end).
template <typename PositionOf>
std::optional<Sources> sourcesOf(const PositionOf& positionOf, qsizetype begin, qsizetype end,
                                 double lower, double centre, double upper, bool cubic)
{
    const auto firstFrom = [&](double position)
    {
        qsizetype low = begin, high = end;
        while (low < high)
        {
            const qsizetype middle = low + (high - low) / 2;
            if (positionOf(middle) < position)
                low = middle + 1;
            else
                high = middle;
        }
        return low;
    };
    if (begin >= end)
        return std::nullopt;
    const qsizetype first = firstFrom(lower), behind = firstFrom(upper);
    if (behind - first >= 2)
        return Sources { first, behind - 1, 0, true };
    const qsizetype right = firstFrom(centre);
    if (right == begin || right == end)
    {
        const qsizetype outer = right == begin ? begin : end - 1;
        return Sources { outer, outer };
    }
    const double from = positionOf(right - 1), to = positionOf(right);
    Sources sources { right - 1, right, (centre - from) / (to - from) };
    if (cubic && right - 2 >= begin)
        sources.before = (to - from) / (to - positionOf(right - 2));
    if (cubic && right + 1 < end)
        sources.behind = (to - from) / (positionOf(right + 1) - from);
    return sources;
}

template <typename BlendOf>
Blend blendOf(const Sources& sources, const BlendOf& cell)
{
    if (sources.isMean)
    {
        Blend sum;
        qsizetype count = 0;
        for (qsizetype i = sources.first; i <= sources.last; ++i)
            if (const Blend one = cell(i); !one.isMissing())
            {
                sum.add(one);
                ++count;
            }
        return count ? sum.times(1.0 / static_cast<double>(count)) : kMissing;
    }
    if (sources.beyondFirst <= 0)
        return cell(sources.first);
    if (sources.beyondFirst >= 1)
        return cell(sources.last);
    const Blend first = cell(sources.first), last = cell(sources.last);
    const double s = sources.beyondFirst;
    Blend mixed = first.times(1 - s);
    mixed.add(last.times(s));
    if (!sources.before && !sources.behind)
        return mixed;
    // The cubic of Hermite, as what it adds to the straight line: nothing when both slopes are the line's.
    const auto addBend = [&](std::optional<double> nearer, qsizetype neighbour, double side, double share)
    {
        if (!nearer)
            return;
        const Blend other = cell(neighbour);
        if (other.isMissing() || mixed.isMissing())
            return;
        // The slope at a centre is that from one neighbour to the other.
        const Blend& across = side > 0 ? last : first;
        mixed.add(across.times(side * *nearer * share));
        mixed.add(other.times(-side * *nearer * share));
        mixed.add(last.times(-share));
        mixed.add(first.times(share));
    };
    addBend(sources.before, sources.first - 1, 1, s * (1 - s) * (1 - s));
    addBend(sources.behind, sources.last + 1, -1, -s * s * (1 - s));
    return mixed;
}

//! The rows of the source as one output column sees them.
struct RowsHere
{
    std::vector<double> positions; //!< ascending
    std::vector<Blend> blends;
};

class Smoother
{
public:
    Smoother(const QCPDataSource2D& source, qsizetype xBegin, qsizetype xEnd, const OutputAxis& columns,
             const OutputAxis& rows, const ResampleOptions& options, double* cells, unsigned char* alpha)
            : mSource(source)
            , mOptions(options)
            , mKeys { options.xScale, QCPRange(columns.centres.front(), columns.centres.back()) }
            , mXSpace(axisSpace(options.xScale, mKeys.visible))
            , mYSpace(axisSpace(options.yScale,
                                QCPRange(rows.centres.front(), rows.centres.back())))
            , mXSign(columns.centres.front() < 0 ? -1.0 : 1.0)
            , mYSign(rows.centres.front() < 0 ? -1.0 : 1.0)
            , mBegin(std::max(qsizetype { 0 }, xBegin - 1))
            , mEnd(std::min(source.xSize(), xEnd + 1))
            , mColumns(columns)
            , mWidth(static_cast<qsizetype>(columns.centres.size()))
            , mCells(cells)
            , mAlpha(alpha)
    {
        while (mBegin < mEnd && std::isnan(columnPosition(mBegin)))
            ++mBegin;
        const auto shown = [this](double value) { return positionIn(mYSpace, mOptions.yScale, value, mYSign); };
        std::ranges::transform(rows.centres, std::back_inserter(mRowCentres), shown);
        std::ranges::transform(rows.edges, std::back_inserter(mRowEdges), shown);
        // The first border of a log axis may be below what it can show.
        if (std::isnan(mRowEdges.front()))
            mRowEdges.front() = -std::numeric_limits<double>::infinity();
    }

    void smoothColumns(int from, int to) const
    {
        RowsHere rows;
        for (int i = from; i < to; ++i)
            if (const auto sources = columnsOf(i))
            {
                readRows(*sources, rows);
                writeColumn(i, rows);
            }
    }

private:
    [[nodiscard]] double columnPosition(qsizetype i) const
    {
        return positionIn(mXSpace, mOptions.xScale, mSource.xAt(i), mXSign);
    }

    //! None beside or in a gap, where nothing is smoothed.
    [[nodiscard]] std::optional<Sources> columnsOf(int i) const
    {
        const auto at = static_cast<std::size_t>(i);
        const auto shown = [this](double value)
        { return positionIn(mXSpace, mOptions.xScale, value, mXSign); };
        const double lower = shown(mColumns.edges[at]);
        auto sources = sourcesOf([this](qsizetype column) { return columnPosition(column); }, mBegin,
                                       mEnd, std::isnan(lower) ? -std::numeric_limits<double>::infinity() : lower,
                                       shown(mColumns.centres[at]), shown(mColumns.edges[at + 1]), isCubic());
        const bool isBetweenTwo = sources && !sources->isMean && sources->first != sources->last;
        if (isBetweenTwo && !joinsNext(mSource, sources->first, mKeys, mOptions.gapThreshold))
            return std::nullopt;
        // What is across a gap bends nothing.
        if (sources && sources->before && !joinsNext(mSource, sources->first - 1, mKeys, mOptions.gapThreshold))
            sources->before.reset();
        if (sources && sources->behind && !joinsNext(mSource, sources->last, mKeys, mOptions.gapThreshold))
            sources->behind.reset();
        return sources;
    }

    [[nodiscard]] bool isCubic() const { return mOptions.interpolation == QCP::Interpolation::Cubic; }

    [[nodiscard]] Blend cellBlend(qsizetype column, qsizetype row) const
    {
        const double value
            = mOptions.zScale.isLinear() ? mSource.zAt(column, row) : shownValue(mSource.zAt(column, row));
        const unsigned char* alphas = mSource.rawAlphaRows();
        const double weight = alphas ? alphas[row * mSource.xSize() + column] : 255;
        return std::isfinite(value) ? Blend { value * weight, weight } : kMissing;
    }

    [[nodiscard]] double shownValue(double z) const
    {
        return mOptions.zScale.isLog() && !(z > 0) ? kNoNeighbour : mOptions.zScale.toScale(z);
    }

    //! A row that drifts from column to column is followed: its position is blended like its values.
    void readRows(const Sources& columns, RowsHere& rows) const
    {
        rows.positions.clear();
        rows.blends.clear();
        for (qsizetype j = 0; j < mSource.ySize(); ++j)
        {
            const auto positionAt = [&](qsizetype column)
            { return Blend { positionIn(mYSpace, mOptions.yScale, mSource.yAt(column, j), mYSign), 1 }; };
            const Blend position
                = mSource.yIs2D() ? blendOf(columns, positionAt) : positionAt(columns.first);
            if (position.isMissing())
                continue;
            rows.positions.push_back(position.value);
            // A cell whose own column gives it no place is in no mean, as the sharp picture leaves it out.
            const auto placedBlend = [&](qsizetype column)
            { return mSource.yIs2D() && positionAt(column).isMissing() ? kMissing : cellBlend(column, j); };
            rows.blends.push_back(blendOf(columns, placedBlend));
        }
        if (rows.positions.size() > 1 && rows.positions.front() > rows.positions.back())
        {
            std::ranges::reverse(rows.positions);
            std::ranges::reverse(rows.blends);
        }
    }

    void writeColumn(int i, const RowsHere& rows) const
    {
        for (std::size_t j = 0; j < mRowCentres.size(); ++j)
        {
            const auto sources = sourcesOf([&](qsizetype row) { return rows.positions[static_cast<std::size_t>(row)]; },
                                           0, static_cast<qsizetype>(rows.positions.size()), mRowEdges[j],
                                           mRowCentres[j], mRowEdges[j + 1], isCubic());
            if (!sources)
                continue;
            const Blend blend = blendOf(*sources, [&](qsizetype row) { return rows.blends[static_cast<std::size_t>(row)]; });
            // Cells no one sees have no value to show either: what was there stays.
            if (blend.isMissing() || !(blend.weight > 0))
                continue;
            const qsizetype index = static_cast<qsizetype>(j) * mWidth + i;
            mCells[index] = mOptions.zScale.fromScale(blend.value / blend.weight);
            if (mAlpha)
                mAlpha[index] = static_cast<unsigned char>(std::lround(std::clamp(blend.weight, 0.0, 255.0)));
        }
    }

    const QCPDataSource2D& mSource;
    const ResampleOptions& mOptions;
    CellAxis mKeys;
    AxisSpace mXSpace, mYSpace;
    double mXSign, mYSign;
    qsizetype mBegin, mEnd;
    const OutputAxis& mColumns;
    qsizetype mWidth;
    double* mCells;
    unsigned char* mAlpha;
    std::vector<double> mRowCentres, mRowEdges; // positions on the axis
};

} // namespace

void smoothCells(const QCPDataSource2D& source, qsizetype xBegin, qsizetype xEnd,
                 const OutputAxis& columns, const OutputAxis& rows, const ResampleOptions& options,
                 double* cells, unsigned char* alpha)
{
    PROFILE_HERE_N("smoothCells");
    const Smoother smoother(source, xBegin, xEnd, columns, rows, options, cells, alpha);
    const int width = static_cast<int>(columns.centres.size());
    const qsizetype work = std::max<qsizetype>(xEnd - xBegin, width)
        * std::max<qsizetype>(source.ySize(), static_cast<qsizetype>(rows.centres.size()));
    const int chunks = options.forceSerial || work < 1'000'000
        ? 1
        : std::min(width, qcp::algo::innerThreadCount());
    qcp::algo::forEachChunk(width, chunks, [&](int from, int to) { smoother.smoothColumns(from, to); });
}

} // namespace qcp::algo2d
