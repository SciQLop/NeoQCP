#include "contour-extractor.h"
#include <Profiling.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <datasource/async-pipeline.h>
#include <datasource/abstract-datasource-2d.h>
#include <datasource/column-gaps.h>
#include <limits>
#include <utility>

namespace QCPContourExtractor
{

namespace
{
constexpr double kNone = std::numeric_limits<double>::quiet_NaN();

// -- The axis --

// Places are interpolated as the axis shows them: between two decades on a log axis.
double toSpace(bool isLog, double value)
{
    if (!isLog)
        return value;
    return value > 0 ? std::log10(value) : kNone;
}

double fromSpace(bool isLog, double position)
{
    return isLog ? std::pow(10.0, position) : position;
}

// -- The view --

// A step is a power of two and its groups start at a multiple of it: the joined cells stay the same
// ones while the view moves, so the lines do not flicker.
int stepFor(int visible, int pixels)
{
    const auto shown = std::size_t(std::max(1, pixels));
    return int(std::bit_ceil((std::size_t(std::max<int>(visible, 1)) + shown - 1) / shown));
}

// No wider than a pixel of the axis, and a power of two: see stepFor().
double widthFor(const QCPRange& visible, int pixels)
{
    const double width = (toSpace(true, visible.upper) - toSpace(true, visible.lower)) / std::max(1, pixels);
    return width > 0 && std::isfinite(width) ? std::exp2(std::floor(std::log2(width))) : 0;
}

// The window moves by whole chunks the size of the view and reaches half a view beyond it.
Cells cellsFor(int count, int visibleBegin, int visibleEnd, int pixels)
{
    const int visible = std::max<int>(1, visibleEnd - visibleBegin);
    const int step = stepFor(visible, pixels);
    if (count / step <= 4 * int(std::max(1, pixels)))
        return { 0, count, step };
    const int chunk = int(std::bit_ceil(std::size_t(std::max(visible, step))));
    const int begin = std::max<int>(0, visibleBegin - chunk / 2) / chunk * chunk;
    const int end = (visibleEnd + chunk / 2 + chunk - 1) / chunk * chunk;
    return { std::min(begin, count), std::min(end, count), step };
}

// The rows a visible part of the axis lies on or between. They may come in any order.
// simplify: reads every row, on the GUI thread, each time the view moves. A million rows take some
// milliseconds; for more, learn once per source whether the rows are sorted, and search them.
std::pair<int, int> visibleRows(const QCPAbstractDataSource2D& source, int column,
                                            const QCPRange& visible)
{
    int first = source.ySize(), end = 0;
    for (int j = 0; j + 1 < source.ySize(); ++j)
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

struct Mean
{
    double mean = 0; // not the sum: huge values would overflow it
    int count = 0;
    void add(double value)
    {
        if (!std::isfinite(value))
            return;
        ++count;
        mean += value / count - mean / count;
    }
    [[nodiscard]] double value() const { return count > 0 ? mean : kNone; }
};

using Groups = std::vector<std::pair<int, int>>;

//! \a placeOf gives the place of a column or row in the log space of its axis.
template <typename PlaceOf>
Groups groupsOf(const Cells& cells, PlaceOf placeOf)
{
    Groups groups;
    if (cells.width > 0)
    {
        double last = kNone;
        for (int i = cells.begin; i < cells.end; ++i)
        {
            const double cell = std::floor(placeOf(i) / cells.width);
            if (cell == last)
                groups.back().second = i + 1;
            else
                groups.emplace_back(i, i + 1);
            last = cell;
        }
        return groups;
    }
    for (int begin = cells.begin; begin < cells.end;)
    {
        const int end = std::min((begin / cells.step + 1) * cells.step, cells.end);
        groups.emplace_back(begin, end);
        begin = end;
    }
    return groups;
}

//! Whether nothing was recorded between column \a i and the next one.
bool gapAfter(const QCPAbstractDataSource2D& source, int i, bool keyLog, double threshold)
{
    if (threshold <= 0 || source.xSize() < 3 || i + 1 >= source.xSize())
        return false;
    const auto place = [&](int column)
    { return column >= 0 && column < source.xSize() ? toSpace(keyLog, source.xAt(column)) : kNone; };
    return qcp::algo2d::isGap(place(i - 1), place(i), place(i + 1), place(i + 2), threshold, keyLog);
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
Groups columnGroups(const QCPAbstractDataSource2D& source, const View& view, double threshold,
                    std::vector<char>& gaps)
{
    Groups groups;
    const auto placeOf = [&](int i) { return toSpace(view.keyLog, source.xAt(i)); };
    for (const auto& [begin, end] : groupsOf(view.columns, placeOf))
    {
        int from = begin;
        for (int i = begin; i < end; ++i)
        {
            const bool gap = gapAfter(source, i, view.keyLog, threshold);
            if (!gap && i + 1 < end)
                continue;
            groups.emplace_back(from, i + 1);
            gaps.push_back(gap);
            from = i + 1;
        }
    }
    return groups;
}

double meanOf(const QCPAbstractDataSource2D& source, std::pair<int, int> columns,
              std::pair<int, int> rows, bool dataLog)
{
    if (columns.second - columns.first == 1 && rows.second - rows.first == 1)
        return source.zAt(columns.first, rows.first);
    // As the picture does: a log scale has no place for a value at or below zero, unless there is
    // nothing else.
    Mean shown, refused;
    for (int i = columns.first; i < columns.second; ++i)
        for (int j = rows.first; j < rows.second; ++j)
        {
            const double value = source.zAt(i, j);
            if (dataLog && value <= 0)
                refused.add(value);
            else
                shown.add(toSpace(dataLog, value));
        }
    return shown.count > 0 ? fromSpace(dataLog, shown.value()) : refused.value();
}

Grid gridOf(const QCPAbstractDataSource2D& source, const View& view, const Options& options)
{
    Grid grid;
    const Groups columns = columnGroups(source, view, options.gapThreshold, grid.gap);
    if (columns.empty())
        return grid;
    // simplify: the rows of the middle column, when columns differ in them, tell which to join.
    const int middle = columns[columns.size() / 2].first;
    const Groups rows = groupsOf(view.rows, [&](int j) { return toSpace(view.valueLog, source.yAt(middle, j)); });
    grid.columns = int(columns.size());
    grid.rows = int(rows.size());
    grid.rowsDiffer = source.yIs2D();
    if (grid.columns < 2 || grid.rows < 2)
        return grid;

    const auto appendRowPlaces = [&](int column)
    {
        for (const auto& [begin, end] : rows)
        {
            Mean place;
            for (int j = begin; j < end; ++j)
                place.add(toSpace(view.valueLog, source.yAt(column, j)));
            grid.y.push_back(place.value());
        }
    };
    if (!grid.rowsDiffer)
        appendRowPlaces(columns.front().first);
    grid.z.reserve(columns.size() * rows.size());
    for (const auto& group : columns)
    {
        Mean place;
        for (int i = group.first; i < group.second; ++i)
            place.add(toSpace(view.keyLog, source.xAt(i)));
        grid.x.push_back(place.value());
        // simplify: the y places of a group's middle column, when columns differ in them. The mean
        // of each row over the group would follow a steep drift more closely.
        if (grid.rowsDiffer)
            appendRowPlaces((group.first + group.second) / 2);
        for (const auto& row : rows)
            grid.z.push_back(meanOf(source, group, row, options.dataLog));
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

//! The crossings of one level. It remembers those on the borders of the last column and row, which
//! the next cells share: no search, and each crossing is found once.
class Level
{
public:
    Level(double value, int rows) : mValue(value), mKeyBorders(std::size_t(rows))
    {
        mValueBorders.fill(std::vector<Known>(std::size_t(rows)));
    }

    [[nodiscard]] double value() const { return mValue; }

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
        const double from = grid.z[grid.at(i0, j0)], to = grid.z[grid.at(i1, j1)];
        // Half of each: the difference of two huge values of opposite sign is no finite number.
        const double t = (mValue / 2 - from / 2) / (to / 2 - from / 2);
        const QPointF a = grid.place(i0, j0), b = grid.place(i1, j1);
        mCrossings.push_back({ QPointF(a.x() + t * (b.x() - a.x()), a.y() + t * (b.y() - a.y())) });
        return int(mCrossings.size()) - 1;
    }

    void join(int a, int b)
    {
        const auto link = [this](int from, int to)
        {
            auto& next = mCrossings[std::size_t(from)].next;
            next[next[0] < 0 ? 0 : 1] = to;
        };
        link(a, b);
        link(b, a);
    }

    //! In data units: the open lines, each from one of its ends, then the closed ones.
    [[nodiscard]] ContourLine line(const View& view) const
    {
        ContourLine line { mValue, {}, {} };
        line.points.reserve(mCrossings.size() + mCrossings.size() / 8);
        std::vector<char> taken(mCrossings.size(), false);
        for (const bool closed : { false, true })
            for (int start = 0; start < int(mCrossings.size()); ++start)
                if (!taken[std::size_t(start)] && (closed || mCrossings[std::size_t(start)].next[1] < 0))
                    appendPiece(line, taken, start, closed, view);
        return line;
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

    // A line through a cell centre crosses several borders in one place: that point counts once.
    void appendPiece(ContourLine& line, std::vector<char>& taken, int start, bool closed,
                     const View& view) const
    {
        std::vector<QPointF>& points = line.points;
        const std::size_t first = points.size();
        const auto append = [&](int crossing)
        {
            const QPointF& at = mCrossings[std::size_t(crossing)].place;
            const QPointF point(fromSpace(view.keyLog, at.x()), fromSpace(view.valueLog, at.y()));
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
            points.resize(first);
        else
            line.pieces.push_back(pieceFrom(points, first));
    }

    static ContourPiece pieceFrom(const std::vector<QPointF>& points, std::size_t begin)
    {
        ContourPiece piece { begin, points.size(), points[begin], points[begin] };
        for (std::size_t i = begin + 1; i < points.size(); ++i)
        {
            piece.lowest = { std::min(piece.lowest.x(), points[i].x()), std::min(piece.lowest.y(), points[i].y()) };
            piece.highest = { std::max(piece.highest.x(), points[i].x()), std::max(piece.highest.y(), points[i].y()) };
        }
        return piece;
    }

    double mValue;
    std::vector<Crossing> mCrossings;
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

} // namespace

View wholeView(const QCPAbstractDataSource2D& source, bool keyLog, bool valueLog)
{
    return { { 0, source.xSize() }, { 0, source.ySize() }, keyLog, valueLog };
}

View viewFor(const QCPAbstractDataSource2D& source, const ViewportParams& viewport)
{
    const int columns = source.xSize();
    const int rows = source.ySize();
    View view = wholeView(source, viewport.keyLogScale, viewport.valueLogScale);
    if (columns < 2 || rows < 2)
        return view;
    const int from = source.findXBegin(viewport.keyRange.lower);
    const int to = std::max(from, source.findXEnd(viewport.keyRange.upper));
    view.columns = cellsFor(columns, from, to, viewport.plotWidthPx);
    const auto [low, high] = visibleRows(source, std::min((from + to) / 2, columns - 1), viewport.valueRange);
    view.rows = cellsFor(rows, low, high, viewport.plotHeightPx);
    if (source.yIs2D()) // the rows one column shows are not those of another
        view.rows = { 0, rows, view.rows.step };
    const auto joinByWidth = [](Cells& cells, const QCPRange& visible, int pixels)
    {
        if (const double width = widthFor(visible, pixels); cells.step > 1 && width > 0)
        {
            cells.step = 1;
            cells.width = width;
        }
    };
    if (view.keyLog)
        joinByWidth(view.columns, viewport.keyRange, viewport.plotWidthPx);
    if (view.valueLog)
        joinByWidth(view.rows, viewport.valueRange, viewport.plotHeightPx);
    return view;
}

std::vector<ContourLine> extract(const QCPAbstractDataSource2D& source, const QVector<double>& levels,
                                 const View& view, const Options& options)
{
    PROFILE_HERE_N("QCPContourExtractor::extract");
    std::vector<ContourLine> lines;
    const Grid grid = gridOf(source, view, options);
    if (grid.columns < 2 || grid.rows < 2)
        return lines;

    std::vector<Level> sorted;
    for (const double level : levels)
        if (std::isfinite(level))
            sorted.emplace_back(level, grid.rows);
    std::ranges::sort(sorted, {}, &Level::value);
    const auto repeated = std::ranges::unique(sorted, {}, &Level::value);
    sorted.erase(repeated.begin(), repeated.end());

    for (int i = 0; i + 1 < grid.columns; ++i)
    {
        if (grid.gap[std::size_t(i)])
            continue;
        const double* here = &grid.z[grid.at(i, 0)];
        const double* beside = here + grid.rows;
        for (int j = 0; j + 1 < grid.rows; ++j)
            traceSquare({ grid, i, j, { here[j], beside[j], beside[j + 1], here[j + 1] } }, sorted);
    }

    for (const Level& level : sorted)
        if (ContourLine line = level.line(view); !line.pieces.empty())
            lines.push_back(std::move(line));
    return lines;
}

} // namespace QCPContourExtractor
