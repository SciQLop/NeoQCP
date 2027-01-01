#include "contour-extractor.h"
#include <Profiling.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <datasource/async-pipeline.h>
#include <datasource/datasource-2d.h>
#include <limits>
#include <span>
#include <utility>

namespace QCPContourExtractor
{

namespace
{
using qcp::algo2d::AxisSpace;

constexpr double kNone = std::numeric_limits<double>::quiet_NaN();

// -- The view --

// A step is a power of two and its groups start at a multiple of it: the joined cells stay the same
// ones while the view moves, so the lines do not flicker.
qsizetype stepFor(qsizetype visible, int pixels)
{
    const auto shown = std::size_t(std::max(1, pixels));
    return qsizetype(std::bit_ceil((std::size_t(std::max<qsizetype>(visible, 1)) + shown - 1) / shown));
}

// The window moves by whole chunks the size of the view and reaches half a view beyond it.
Cells cellsFor(qsizetype count, qsizetype visibleBegin, qsizetype visibleEnd, int pixels)
{
    const qsizetype visible = std::max<qsizetype>(1, visibleEnd - visibleBegin);
    const qsizetype step = stepFor(visible, pixels);
    if (count / step <= 4 * qsizetype(std::max(1, pixels)))
        return { 0, count, step };
    const qsizetype chunk = qsizetype(std::bit_ceil(std::size_t(std::max(visible, step))));
    const qsizetype begin = std::max<qsizetype>(0, visibleBegin - chunk / 2) / chunk * chunk;
    const qsizetype end = (visibleEnd + chunk / 2 + chunk - 1) / chunk * chunk;
    return { std::min(begin, count), std::min(end, count), step };
}

AxisSpan spanFor(const QCPScale& scale, const QCPRange& visible)
{
    const AxisSpace space = qcp::algo2d::axisSpace(scale, visible);
    return { scale, space, space == AxisSpace::Log && visible.upper < 0 ? -1.0 : 1.0 };
}

// The rows a visible part of the axis lies on or between. They may come in any order.
// simplify: reads every row, on the GUI thread, each time the view moves. A million rows take some
// milliseconds; for more, learn once per source whether the rows are sorted, and search them.
std::pair<qsizetype, qsizetype> visibleRows(const QCPDataSource2D& source, qsizetype column,
                                            const QCPRange& visible)
{
    qsizetype first = source.ySize(), end = 0;
    for (qsizetype j = 0; j + 1 < source.ySize(); ++j)
    {
        const double a = source.yAt(column, j), b = source.yAt(column, j + 1);
        if (std::min(a, b) > visible.upper || std::max(a, b) < visible.lower)
            continue;
        first = std::min(first, j);
        end = j + 2;
    }
    return { std::min(first, end), end };
}

// -- The cells --

double toSpace(const AxisSpan& axis, double value)
{
    switch (axis.space)
    {
        case AxisSpace::Linear: return value;
        case AxisSpace::Log: return value * axis.sign > 0 ? axis.scale.toScale(value) : kNone;
        case AxisSpace::Scale: break;
    }
    return axis.scale.toScale(value);
}

double fromSpace(const AxisSpan& axis, double position)
{
    switch (axis.space)
    {
        case AxisSpace::Linear: return position;
        case AxisSpace::Log: return axis.sign * axis.scale.fromScale(position);
        case AxisSpace::Scale: break;
    }
    return axis.scale.fromScale(position);
}

struct Mean
{
    double sum = 0;
    int count = 0;
    void add(double value)
    {
        if (!std::isfinite(value))
            return;
        sum += value;
        ++count;
    }
    [[nodiscard]] double value() const { return count > 0 ? sum / count : kNone; }
};

using Groups = std::vector<std::pair<qsizetype, qsizetype>>;

Groups groupsOf(const Cells& cells)
{
    Groups groups;
    for (qsizetype begin = cells.begin; begin < cells.end;)
    {
        const qsizetype end = std::min((begin / cells.step + 1) * cells.step, cells.end);
        groups.emplace_back(begin, end);
        begin = end;
    }
    return groups;
}

//! Whether nothing was recorded between column \a i and the next one.
bool gapAfter(const QCPDataSource2D& source, qsizetype i, const AxisSpan& keys, double threshold)
{
    if (threshold <= 0 || source.xSize() < 3 || i + 1 >= source.xSize())
        return false;
    const qcp::algo2d::ColumnStep step { i > 0 ? source.xAt(i - 1) : kNone, source.xAt(i),
                                         source.xAt(i + 1),
                                         i + 2 < source.xSize() ? source.xAt(i + 2) : kNone };
    return qcp::algo2d::isGap(step, keys.space, keys.scale, threshold);
}

//! The joined cells, column by column, at places in the space of their axis.
struct Grid
{
    int columns = 0;
    int rows = 0;
    bool rowsDiffer = false; //!< each column has y places of its own
    std::vector<double> x;
    std::vector<double> y;
    std::vector<double> z;
    std::vector<char> gap; //!< after each column

    [[nodiscard]] std::size_t at(int i, int j) const
    {
        return std::size_t(i) * std::size_t(rows) + std::size_t(j);
    }
    [[nodiscard]] QPointF place(int i, int j) const
    {
        return { x[std::size_t(i)], y[rowsDiffer ? at(i, j) : std::size_t(j)] };
    }
};

// A group of columns never goes over a gap: it ends there, and another starts.
Groups columnGroups(const QCPDataSource2D& source, const View& view, double threshold,
                    std::vector<char>& gaps)
{
    Groups groups;
    for (const auto& [begin, end] : groupsOf(view.columns))
    {
        qsizetype from = begin;
        for (qsizetype i = begin; i < end; ++i)
        {
            const bool gap = gapAfter(source, i, view.keys, threshold);
            if (!gap && i + 1 < end)
                continue;
            groups.emplace_back(from, i + 1);
            gaps.push_back(gap);
            from = i + 1;
        }
    }
    return groups;
}

double meanOf(const QCPDataSource2D& source, std::pair<qsizetype, qsizetype> columns,
              std::pair<qsizetype, qsizetype> rows, const QCPScale& dataScale)
{
    if (columns.second - columns.first == 1 && rows.second - rows.first == 1)
        return source.zAt(columns.first, rows.first);
    // As the picture does: a log scale has no place for a value at or below zero, unless there is
    // nothing else.
    Mean shown, refused;
    for (qsizetype i = columns.first; i < columns.second; ++i)
        for (qsizetype j = rows.first; j < rows.second; ++j)
        {
            const double value = source.zAt(i, j);
            if (dataScale.isLog() && value <= 0)
                refused.add(value);
            else
                shown.add(dataScale.toScale(value));
        }
    return shown.count > 0 ? dataScale.fromScale(shown.value()) : refused.value();
}

Grid gridOf(const QCPDataSource2D& source, const View& view, const Options& options)
{
    Grid grid;
    const Groups columns = columnGroups(source, view, options.gapThreshold, grid.gap);
    const Groups rows = groupsOf(view.rows);
    grid.columns = int(columns.size());
    grid.rows = int(rows.size());
    grid.rowsDiffer = source.yIs2D();
    if (grid.columns < 2 || grid.rows < 2)
        return grid;

    const auto appendRowPlaces = [&](qsizetype column)
    {
        for (const auto& [begin, end] : rows)
        {
            Mean place;
            for (qsizetype j = begin; j < end; ++j)
                place.add(toSpace(view.values, source.yAt(column, j)));
            grid.y.push_back(place.value());
        }
    };
    if (!grid.rowsDiffer)
        appendRowPlaces(columns.front().first);
    grid.z.reserve(columns.size() * rows.size());
    for (const auto& group : columns)
    {
        Mean place;
        for (qsizetype i = group.first; i < group.second; ++i)
            place.add(toSpace(view.keys, source.xAt(i)));
        grid.x.push_back(place.value());
        // simplify: the y places of a group's middle column, when columns differ in them. The mean
        // of each row over the group would follow a steep drift more closely.
        if (grid.rowsDiffer)
            appendRowPlaces((group.first + group.second) / 2);
        for (const auto& row : rows)
            grid.z.push_back(meanOf(source, group, row, options.dataScale));
    }
    // A cell without a place has no value to draw either.
    for (int i = 0; i < grid.columns; ++i)
        for (int j = 0; j < grid.rows; ++j)
        {
            const QPointF place = grid.place(i, j);
            if (!std::isfinite(place.x()) || !std::isfinite(place.y()))
                grid.z[grid.at(i, j)] = kNone;
        }
    return grid;
}

// -- The lines --

//! Where a line crosses the border between two cells. Two cells share a border, so a crossing has
//! two neighbours at most.
struct Crossing
{
    QPointF place;
    std::array<int, 2> next { -1, -1 };
};

//! A corner of a square or of a triangle.
struct Corner
{
    QPointF place;
    double z = 0;
};

//! Where the edge between two corners reaches \a level.
QPointF crossingOf(const Corner& from, const Corner& to, double level)
{
    // Half of each: the difference of two huge values of opposite sign is no finite number.
    const double t = (level / 2 - from.z / 2) / (to.z / 2 - from.z / 2);
    return { from.place.x() + t * (to.place.x() - from.place.x()),
             from.place.y() + t * (to.place.y() - from.place.y()) };
}

//! The crossings of one level, and which of them a line joins.
class Lines
{
public:
    explicit Lines(double level) : mValue(level) { }

    [[nodiscard]] double value() const { return mValue; }

    int add(const Corner& from, const Corner& to)
    {
        mCrossings.push_back({ crossingOf(from, to, mValue) });
        return int(mCrossings.size()) - 1;
    }

    void join(int a, int b)
    {
        const auto link = [this](int from, int to)
        {
            auto& next = mCrossings[std::size_t(from)].next;
            next[next[0] < 0 ? 0 : 1] = to; // an edge of three triangles keeps two
        };
        link(a, b);
        link(b, a);
    }

    //! In data units: the open lines, each from one of its ends, then the closed ones.
    [[nodiscard]] std::vector<QPointF> lines(const View& view) const
    {
        std::vector<QPointF> points;
        points.reserve(mCrossings.size() + mCrossings.size() / 8);
        std::vector<char> taken(mCrossings.size(), false);
        for (const bool closed : { false, true })
            for (int start = 0; start < int(mCrossings.size()); ++start)
                if (!taken[std::size_t(start)] && (closed || mCrossings[std::size_t(start)].next[1] < 0))
                    appendLine(points, taken, start, closed, view);
        return points;
    }

private:
    // A line through a cell centre crosses several borders in one place: that point counts once.
    void appendLine(std::vector<QPointF>& points, std::vector<char>& taken, int start,
                    bool closed, const View& view) const
    {
        const std::size_t before = points.size();
        if (!points.empty())
            points.emplace_back(kNone, kNone);
        const std::size_t first = points.size();
        const auto append = [&](int crossing)
        {
            const QPointF& at = mCrossings[std::size_t(crossing)].place;
            const QPointF point(fromSpace(view.keys, at.x()), fromSpace(view.values, at.y()));
            if (points.size() == first || points.back().x() != point.x() || points.back().y() != point.y())
                points.push_back(point);
        };
        for (int at = start; at >= 0;)
        {
            taken[std::size_t(at)] = true;
            append(at);
            const auto& next = mCrossings[std::size_t(at)].next;
            at = -1;
            for (const int candidate : next)
                if (candidate >= 0 && !taken[std::size_t(candidate)])
                    at = candidate;
        }
        if (closed)
            append(start);
        if (points.size() - first < 2)
            points.resize(before);
    }

    double mValue;
    std::vector<Crossing> mCrossings;
};

//! Lines on a grid. It remembers the crossings on the borders of the last column and row, which the next
//! cells share: no search, and each crossing is found once.
class Level : public Lines
{
public:
    Level(double value, int rows) : Lines(value), mKeyBorders(std::size_t(rows))
    {
        mValueBorders.fill(std::vector<Known>(std::size_t(rows)));
    }

    //! Between (i, j) and (i + 1, j).
    int alongKey(const Grid& grid, int i, int j)
    {
        return known(mKeyBorders[std::size_t(j)], i, [&] { return add(grid, i, j, i + 1, j); });
    }

    //! Between (i, j) and (i, j + 1).
    int alongValue(const Grid& grid, int i, int j)
    {
        return known(mValueBorders[std::size_t(i & 1)][std::size_t(j)], i,
                     [&] { return add(grid, i, j, i, j + 1); });
    }

    int add(const Grid& grid, int i0, int j0, int i1, int j1)
    {
        return Lines::add({ grid.place(i0, j0), grid.z[grid.at(i0, j0)] },
                          { grid.place(i1, j1), grid.z[grid.at(i1, j1)] });
    }

private:
    struct Known
    {
        int column = -1;
        int crossing = -1;
    };

    static int known(Known& border, int column, const auto& make)
    {
        if (border.column != column)
            border = { column, make() };
        return border.crossing;
    }

    std::vector<Known> mKeyBorders;
    std::array<std::vector<Known>, 2> mValueBorders;
};

//! Four neighbouring cells. Corner k and corner k + 1 share border k.
struct Square
{
    const Grid& grid;
    int i, j;
    std::array<double, 4> z;

    [[nodiscard]] static std::pair<int, int> corner(int k)
    {
        constexpr std::array<std::pair<int, int>, 4> corners { { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } } };
        return corners[std::size_t(k & 3)];
    }
    [[nodiscard]] double value(int k) const { return z[std::size_t(k & 3)]; }

    int crossing(Level& level, int border) const
    {
        switch (border & 3)
        {
            case 0: return level.alongKey(grid, i, j);
            case 1: return level.alongValue(grid, i + 1, j);
            case 2: return level.alongKey(grid, i, j + 1);
            default: return level.alongValue(grid, i, j);
        }
    }

    // Two opposite corners above and two below: the mean of the four tells which pair is joined
    // through the middle. The line goes round each corner of the other pair.
    void trace(Level& level) const
    {
        const auto isAbove = [&](int k) { return value(k) > level.value(); };
        std::array<int, 4> crossed {};
        int count = 0;
        for (int k = 0; k < 4; ++k)
            if (isAbove(k) != isAbove(k + 1))
                crossed[std::size_t(count++)] = k;
        if (count == 2)
            level.join(crossing(level, crossed[0]), crossing(level, crossed[1]));
        if (count != 4)
            return;
        const double middle = z[0] / 4 + z[1] / 4 + z[2] / 4 + z[3] / 4;
        const int alone = isAbove(0) == (middle > level.value()) ? 1 : 0;
        level.join(crossing(level, alone + 3), crossing(level, alone));
        level.join(crossing(level, alone + 1), crossing(level, alone + 2));
    }

    //! Through the triangle the other corners make. Nothing else shares its long side.
    void traceWithout(int missing, Level& level) const
    {
        const auto isAbove = [&](int k) { return value(k) > level.value(); };
        std::array<int, 2> ends {};
        int count = 0;
        for (const int k : { missing + 1, missing + 2 })
            if (isAbove(k) != isAbove(k + 1))
                ends[std::size_t(count++)] = crossing(level, k);
        if (count == 0)
            return;
        if (count == 1)
        {
            const auto from = corner(missing + 3), to = corner(missing + 1);
            ends[1] = level.add(grid, i + from.first, j + from.second, i + to.first, j + to.second);
        }
        level.join(ends[0], ends[1]);
    }
};

// -- The areas --

//! The part of a polygon of cells that lies in one band, as convex pieces.
class Band
{
public:
    Band(double lower, double upper) : mLower(lower), mUpper(upper) { }

    [[nodiscard]] double lower() const { return mLower; }
    [[nodiscard]] double upper() const { return mUpper; }
    [[nodiscard]] bool holds(double z) const { return z > mLower && !(z > mUpper); }

    //! Three corners, or four in order round a square. \a isFirst tells which end of the edge from
    //! corner k comes first in the grid: both squares beside an edge then find the same crossing.
    void cut(std::span<const Corner> corners, auto isFirst, auto add)
    {
        mRing.clear();
        mEdges.clear();
        const int count = int(corners.size());
        for (int k = 0; k < count; ++k)
        {
            mEdges.push_back(mRing.size());
            const Corner& from = corners[std::size_t(k)];
            const Corner& to = corners[std::size_t((k + 1) % count)];
            if (holds(from.z))
                mRing.push_back(from.place);
            const bool rises = to.z > from.z;
            for (const double level : { rises ? mLower : mUpper, rises ? mUpper : mLower })
                if ((from.z > level) != (to.z > level))
                    mRing.push_back(isFirst(k) ? crossingOf(from, to, level) : crossingOf(to, from, level));
        }
        mEdges.push_back(mRing.size());
        const int alone = count == 4 ? firstOfTwoPieces(corners) : -1;
        if (alone < 0)
        {
            add(std::span<const QPointF>(mRing));
            return;
        }
        for (const int corner : { alone, alone + 2 })
        {
            mPiece.clear();
            for (const int edge : { (corner + 3) % 4, corner })
                mPiece.insert(mPiece.end(), mRing.begin() + std::ptrdiff_t(mEdges[std::size_t(edge)]),
                              mRing.begin() + std::ptrdiff_t(mEdges[std::size_t(edge) + 1]));
            add(std::span<const QPointF>(mPiece));
        }
    }

private:
    // Two opposite corners above a level and two below, as for the lines: the mean of the four tells
    // which pair is joined through the middle. Around the other pair the band is in two pieces.
    [[nodiscard]] int firstOfTwoPieces(std::span<const Corner> corners) const
    {
        const double middle = corners[0].z / 4 + corners[1].z / 4 + corners[2].z / 4 + corners[3].z / 4;
        for (const double level : { mLower, mUpper })
        {
            const auto isAbove = [&](int k) { return corners[std::size_t(k)].z > level; };
            if (isAbove(0) != isAbove(2) || isAbove(1) != isAbove(3) || isAbove(0) == isAbove(1))
                continue;
            const bool joined = middle > level;
            const bool piecesAreAbove = level == mLower;
            if (joined != piecesAreAbove)
                return isAbove(0) == piecesAreAbove ? 0 : 1;
        }
        return -1;
    }

    double mLower, mUpper;
    std::vector<QPointF> mRing;
    std::vector<std::size_t> mEdges; //!< where in the ring each edge starts
    std::vector<QPointF> mPiece;
};

//! One list of triangles per band.
class Areas
{
public:
    Areas(const View& view, const QVector<double>& edges) : mView(view)
    {
        for (qsizetype i = 0; i + 1 < edges.size(); ++i)
            mBands.emplace_back(edges[i], edges[i + 1]);
        mCorners.resize(mBands.size());
    }

    //! Three corners, or four in order round a square, with finite values. \a ids number them: two cells
    //! that share an edge know it by the same two.
    void add(std::span<const Corner> corners, std::span<const int> ids)
    {
        const auto [lowest, highest] = std::ranges::minmax(corners, {}, &Corner::z);
        for (std::size_t b = 0; b < mBands.size(); ++b)
            if (highest.z > mBands[b].lower() && !(lowest.z > mBands[b].upper()))
                mBands[b].cut(corners, [&](int k) { return ids[std::size_t(k)] < ids[std::size_t(k + 1) % ids.size()]; },
                              [&](std::span<const QPointF> piece) { addFan(b, piece); });
    }

    //! The band that holds all from \a lowest to \a highest, or -1.
    [[nodiscard]] int bandOf(double lowest, double highest) const
    {
        const auto band = std::ranges::find_if(mBands, [&](const Band& b) { return b.holds(lowest) && b.holds(highest); });
        return band == mBands.end() ? -1 : int(band - mBands.begin());
    }

    void addFan(std::size_t band, std::span<const QPointF> piece)
    {
        const auto inData = [this](const QPointF& at)
        { return QPointF(fromSpace(mView.keys, at.x()), fromSpace(mView.values, at.y())); };
        for (std::size_t k = 1; k + 1 < piece.size(); ++k)
            for (const std::size_t corner : { std::size_t(0), k, k + 1 })
                mCorners[band].push_back(inData(piece[corner]));
    }

    [[nodiscard]] std::vector<ContourArea> take()
    {
        std::vector<ContourArea> areas;
        for (std::size_t b = 0; b < mBands.size(); ++b)
            if (!mCorners[b].empty())
                areas.push_back({ mBands[b].lower(), mBands[b].upper(),
                                  std::make_shared<std::vector<QPointF>>(std::move(mCorners[b])) });
        return areas;
    }

private:
    const View& mView;
    std::vector<Band> mBands;
    std::vector<std::vector<QPointF>> mCorners;
};

//! Areas on a grid: squares one above the other that lie in one band whole are one rectangle.
class GridAreas : public Areas
{
public:
    GridAreas(const Grid& grid, const View& view, const QVector<double>& edges) : Areas(view, edges), mGrid(grid) { }

    void addSquare(int i, int j)
    {
        std::array<Corner, 4> corners;
        std::array<int, 4> ids {};
        std::size_t count = 0;
        for (int k = 0; k < 4; ++k)
        {
            const auto [di, dj] = Square::corner(k);
            const std::size_t at = mGrid.at(i + di, j + dj);
            if (!std::isfinite(mGrid.z[at]))
                continue;
            ids[count] = int(at);
            corners[count++] = { mGrid.place(i + di, j + dj), mGrid.z[at] };
        }
        if (count < 3)
            return;
        const auto known = std::span(corners).first(count);
        const auto [lowest, highest] = std::ranges::minmax(known, {}, &Corner::z);
        const int band = count == 4 && !mGrid.rowsDiffer ? bandOf(lowest.z, highest.z) : -1;
        if (band < 0)
            add(known, std::span(ids).first(count));
        else
            extendRun(band, i, j);
    }

    void endRun()
    {
        if (mRunBand < 0)
            return;
        const QPointF a = mGrid.place(mRunColumn, mRunFrom), b = mGrid.place(mRunColumn + 1, mRunTo);
        addFan(std::size_t(mRunBand), std::array { a, QPointF(b.x(), a.y()), b, QPointF(a.x(), b.y()) });
        mRunBand = -1;
    }

private:
    void extendRun(int band, int i, int j)
    {
        if (mRunBand != band || mRunColumn != i || mRunTo != j)
        {
            endRun();
            mRunBand = band;
            mRunColumn = i;
            mRunFrom = j;
        }
        mRunTo = j + 1;
    }

    const Grid& mGrid;
    int mRunBand = -1, mRunColumn = -1, mRunFrom = -1, mRunTo = -1;
};

// Most squares are crossed by no level: their lowest and highest corner tell it at once.
void traceSquare(const Square& square, std::vector<Level>& levels)
{
    int finite = 0, missing = -1;
    double lowest = std::numeric_limits<double>::infinity(), highest = -lowest;
    for (int k = 0; k < 4; ++k)
    {
        const double value = square.value(k);
        if (!std::isfinite(value))
        {
            missing = k;
            continue;
        }
        ++finite;
        lowest = std::min(lowest, value);
        highest = std::max(highest, value);
    }
    if (finite < 3)
        return;
    for (auto level = std::ranges::lower_bound(levels, lowest, {}, &Level::value);
         level != levels.end() && level->value() < highest; ++level)
    {
        if (missing < 0)
            square.trace(*level);
        else
            square.traceWithout(missing, *level);
    }
}

//! The finite ones, rising.
std::vector<double> distinct(const QVector<double>& levels)
{
    std::vector<double> result;
    std::ranges::copy_if(levels, std::back_inserter(result), [](double level) { return std::isfinite(level); });
    std::ranges::sort(result);
    const auto repeated = std::ranges::unique(result);
    result.erase(repeated.begin(), repeated.end());
    return result;
}

void keepLines(Traced& result, const Lines& level, const View& view)
{
    auto points = std::make_shared<std::vector<QPointF>>(level.lines(view));
    if (!points->empty())
        result.lines.push_back({ level.value(), std::move(points) });
}

} // namespace

View wholeView(const QCPDataSource2D& source)
{
    return { { 0, source.xSize() }, { 0, source.ySize() } };
}

View viewFor(const QCPDataSource2D& source, const ViewportParams& viewport)
{
    const qsizetype columns = source.xSize();
    const qsizetype rows = source.ySize();
    View view { { 0, columns }, { 0, rows }, spanFor(viewport.keyScale, viewport.keyRange),
                spanFor(viewport.valueScale, viewport.valueRange) };
    if (columns < 2 || rows < 2)
        return view;
    const qsizetype from = source.findXBegin(viewport.keyRange.lower);
    const qsizetype to = std::max(from, source.findXEnd(viewport.keyRange.upper));
    view.columns = cellsFor(columns, from, to, viewport.plotWidthPx);
    const auto [low, high] = visibleRows(source, std::min((from + to) / 2, columns - 1), viewport.valueRange);
    view.rows = cellsFor(rows, low, high, viewport.plotHeightPx);
    if (source.yIs2D()) // the rows one column shows are not those of another
        view.rows = { 0, rows, view.rows.step };
    return view;
}

std::vector<ContourLine> extract(const QCPDataSource2D& source, const QVector<double>& levels,
                                 const View& view, const Options& options)
{
    return trace(source, levels, {}, view, options).lines;
}

Traced trace(const QCPDataSource2D& source, const QVector<double>& levels, const QVector<double>& edges,
             const View& view, const Options& options)
{
    PROFILE_HERE_N("QCPContourExtractor::trace");
    Traced result;
    const Grid grid = gridOf(source, view, options);
    if (grid.columns < 2 || grid.rows < 2)
        return result;

    std::vector<Level> sorted;
    for (const double level : distinct(levels))
        sorted.emplace_back(level, grid.rows);
    GridAreas areas(grid, view, edges);

    for (int i = 0; i + 1 < grid.columns; ++i)
    {
        if (grid.gap[std::size_t(i)])
            continue;
        const double* here = &grid.z[grid.at(i, 0)];
        const double* beside = here + grid.rows;
        for (int j = 0; j + 1 < grid.rows; ++j)
        {
            traceSquare({ grid, i, j, { here[j], beside[j], beside[j + 1], here[j + 1] } }, sorted);
            areas.addSquare(i, j);
        }
    }
    areas.endRun();
    result.areas = areas.take();

    for (const Level& level : sorted)
        keepLines(result, level, view);
    return result;
}

void Mesh::connect()
{
    struct Side
    {
        int from, to;
        std::size_t triangle, k;
    };
    std::vector<Side> sides;
    sides.reserve(3 * triangles.size());
    for (std::size_t t = 0; t < triangles.size(); ++t)
        for (std::size_t k = 0; k < 3; ++k)
        {
            const auto [from, to] = std::minmax({ triangles[t][k], triangles[t][(k + 1) % 3] });
            sides.push_back({ from, to, t, k });
        }
    const auto ends = [](const Side& side) { return std::pair(side.from, side.to); };
    std::ranges::sort(sides, {}, ends);
    edges.assign(triangles.size(), {});
    edgeCount = 0;
    for (std::size_t i = 0; i < sides.size(); ++i)
    {
        edgeCount += i == 0 || ends(sides[i - 1]) != ends(sides[i]);
        edges[sides[i].triangle][sides[i].k] = edgeCount - 1;
    }
}

View viewOfMesh(const ViewportParams& viewport)
{
    return { {}, {}, spanFor(viewport.keyScale, viewport.keyRange), spanFor(viewport.valueScale, viewport.valueRange) };
}

Traced trace(const Mesh& mesh, const QVector<double>& levels, const QVector<double>& edges, const View& view)
{
    PROFILE_HERE_N("QCPContourExtractor::trace mesh");
    std::vector<Corner> corners(mesh.points.size());
    std::ranges::transform(mesh.points, mesh.values, corners.begin(), [&](const QPointF& point, double value)
                           { return Corner { { toSpace(view.keys, point.x()), toSpace(view.values, point.y()) }, value }; });
    const auto isKnown = [&](int i)
    {
        const auto& [place, z] = corners[std::size_t(i)];
        return std::isfinite(place.x()) && std::isfinite(place.y()) && std::isfinite(z);
    };
    std::vector<std::size_t> known;
    for (std::size_t t = 0; t < mesh.triangles.size(); ++t)
        if (std::ranges::all_of(mesh.triangles[t], isKnown))
            known.push_back(t);

    Traced result;
    std::vector<int> crossings; // on each edge
    for (const double value : distinct(levels))
    {
        Lines level(value);
        crossings.assign(std::size_t(mesh.edgeCount), -1);
        for (const std::size_t t : known)
        {
            std::array<int, 2> ends {};
            std::size_t count = 0;
            for (std::size_t k = 0; k < 3; ++k)
            {
                const auto [from, to] = std::minmax({ mesh.triangles[t][k], mesh.triangles[t][(k + 1) % 3] });
                const Corner& a = corners[std::size_t(from)];
                const Corner& b = corners[std::size_t(to)];
                if ((a.z > value) == (b.z > value))
                    continue;
                int& crossing = crossings[std::size_t(mesh.edges[t][k])];
                if (crossing < 0)
                    crossing = level.add(a, b);
                ends[count++] = crossing;
            }
            if (count == 2)
                level.join(ends[0], ends[1]);
        }
        keepLines(result, level, view);
    }

    Areas areas(view, edges);
    if (edges.size() > 1)
        for (const std::size_t t : known)
        {
            const auto& [a, b, c] = mesh.triangles[t];
            areas.add(std::array { corners[std::size_t(a)], corners[std::size_t(b)], corners[std::size_t(c)] },
                      mesh.triangles[t]);
        }
    result.areas = areas.take();
    return result;
}

// matplotlib's MaxNLocator with its default steps, and the trimming ContourSet does.
QVector<double> roundLevels(double lower, double upper, int count)
{
    const int bins = std::max(1, count + 1);
    const double span = upper - lower, middle = lower / 2 + upper / 2;
    if (!(span > 0) || !std::isfinite(span))
        return {};
    const double offset = std::abs(middle) / span < 100
        ? 0 : std::copysign(std::pow(10.0, std::floor(std::log10(std::abs(middle)))), middle);
    const double scale = std::pow(10.0, std::floor(std::log10(span / bins)));
    const double from = lower - offset, to = upper - offset;
    constexpr std::array steps { 1.0, 1.5, 2.0, 2.5, 3.0, 4.0, 5.0, 6.0, 8.0, 10.0, 15.0 };
    const auto wide = std::ranges::find_if(steps, [&](double step) { return step * scale >= span / bins; });
    const double step = (wide == steps.end() ? steps.back() : *wide) * scale;
    const double origin = std::floor(from / step) * step;
    // A tick that misses an end by rounding only is at that end.
    const double slack = offset == 0
        ? 1e-10 : std::clamp(std::pow(10.0, std::log10(std::abs(offset) / step) - 12), 1e-10, 0.4999);
    const double first = std::floor((from - origin) / step + slack);
    const double last = std::ceil((to - origin) / step - slack);
    QVector<double> levels;
    for (double n = first; n <= last; ++n)
        levels << n * step + origin + offset;
    return levels;
}

} // namespace QCPContourExtractor
