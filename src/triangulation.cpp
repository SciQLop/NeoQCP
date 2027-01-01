#include "triangulation.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>

// Bowyer-Watson: each new point takes the place of the triangles whose circle it lies in. The hull is closed with
// triangles to a point at infinity, so a point outside needs no case of its own. The tests are exact (Shewchuk,
// "Adaptive Precision Floating-Point Arithmetic and Fast Robust Geometric Predicates"): a grid has four corners on
// each circle, where rounded ones contradict each other.
namespace
{
//! A sum of doubles that stands for its exact value, from the smallest to the largest.
using Exact = std::vector<double>;

void addTo(Exact& sum, double value)
{
    std::size_t kept = 0;
    for (const double part : sum)
    {
        const double total = value + part, back = total - value;
        const double rest = (value - (total - back)) + (part - back);
        if (rest != 0)
            sum[kept++] = rest;
        value = total;
    }
    sum.resize(kept);
    if (value != 0)
        sum.push_back(value);
}

Exact difference(double a, double b)
{
    Exact result;
    addTo(result, a);
    addTo(result, -b);
    return result;
}

//! Adds \a sign times a times b to \a sum.
void addProduct(Exact& sum, const Exact& a, const Exact& b, double sign = 1)
{
    for (const double x : a)
        for (const double y : b)
        {
            const double product = sign * x * y;
            addTo(sum, std::fma(sign * x, y, -product));
            addTo(sum, product);
        }
}

int signOf(double value)
{
    return (value > 0) - (value < 0);
}

int signOf(const Exact& value)
{
    return value.empty() ? 0 : signOf(value.back());
}

constexpr double kRounding = std::numeric_limits<double>::epsilon() / 2;

//! 1 when a, b, c turn from x to y, -1 when they turn back, 0 on one line.
int turn(const QPointF& a, const QPointF& b, const QPointF& c)
{
    const double left = (a.x() - c.x()) * (b.y() - c.y()), right = (a.y() - c.y()) * (b.x() - c.x());
    const double rounded = left - right;
    if (std::abs(rounded) > (3 + 16 * kRounding) * kRounding * (std::abs(left) + std::abs(right)))
        return signOf(rounded);
    Exact exact;
    addProduct(exact, difference(a.x(), c.x()), difference(b.y(), c.y()));
    addProduct(exact, difference(a.y(), c.y()), difference(b.x(), c.x()), -1);
    return signOf(exact);
}

//! Whether \a d lies inside the circle through a, b, c, which turn from x to y.
bool isInCircle(const QPointF& a, const QPointF& b, const QPointF& c, const QPointF& d)
{
    const std::array corners { &a, &b, &c };
    double rounded = 0, size = 0;
    for (std::size_t k = 0; k < 3; ++k)
    {
        const QPointF p = *corners[k] - d, q = *corners[(k + 1) % 3] - d, r = *corners[(k + 2) % 3] - d;
        const double lift = p.x() * p.x() + p.y() * p.y();
        rounded += lift * (q.x() * r.y() - q.y() * r.x());
        size += lift * (std::abs(q.x() * r.y()) + std::abs(q.y() * r.x()));
    }
    if (std::abs(rounded) > (10 + 96 * kRounding) * kRounding * size)
        return rounded > 0;
    std::array<Exact, 3> x, y;
    for (std::size_t k = 0; k < 3; ++k)
    {
        x[k] = difference(corners[k]->x(), d.x());
        y[k] = difference(corners[k]->y(), d.y());
    }
    Exact exact;
    for (std::size_t k = 0; k < 3; ++k)
    {
        const std::size_t q = (k + 1) % 3, r = (k + 2) % 3;
        Exact lift, cross;
        addProduct(lift, x[k], x[k]);
        addProduct(lift, y[k], y[k]);
        addProduct(cross, x[q], y[r]);
        addProduct(cross, y[q], x[r], -1);
        addProduct(exact, lift, cross);
    }
    return signOf(exact) > 0;
}

constexpr int kInfinity = -1;

struct Triangle
{
    std::array<int, 3> corner; //!< kInfinity is always the last one
    std::array<int, 3> beside; //!< beyond the edge from corner k to the next
    int visit = -1;
};

class Mesh
{
public:
    explicit Mesh(std::span<const QPointF> points) : mPoints(points) { }

    void start(int a, int b, int c)
    {
        if (turn(at(a), at(b), at(c)) < 0)
            std::swap(b, c);
        mTriangles = { { { a, b, c }, { 1, 2, 3 } },
                       { { b, a, kInfinity }, { 0, 3, 2 } },
                       { { c, b, kInfinity }, { 0, 1, 3 } },
                       { { a, c, kInfinity }, { 0, 2, 1 } } };
    }

    void insert(int point)
    {
        const int first = find(at(point));
        mHole.clear();
        mBorder.clear();
        mTriangles[std::size_t(first)].visit = point;
        mHole.push_back(first);
        for (std::size_t i = 0; i < mHole.size(); ++i)
        {
            const Triangle triangle = mTriangles[std::size_t(mHole[i])];
            for (std::size_t k = 0; k < 3; ++k)
            {
                Triangle& next = mTriangles[std::size_t(triangle.beside[k])];
                if (next.visit == point)
                    continue;
                if (isDisturbed(next, at(point)))
                {
                    next.visit = point;
                    mHole.push_back(triangle.beside[k]);
                }
                else
                    mBorder.push_back({ triangle.corner[k], triangle.corner[(k + 1) % 3], triangle.beside[k] });
            }
        }
        fill(point);
    }

    [[nodiscard]] std::vector<std::array<int, 3>> triangles() const
    {
        std::vector<std::array<int, 3>> result;
        result.reserve(mTriangles.size());
        for (const Triangle& triangle : mTriangles)
            if (triangle.corner[2] != kInfinity)
                result.push_back(triangle.corner);
        return result;
    }

private:
    struct Edge
    {
        int from, to, beyond;
    };

    [[nodiscard]] const QPointF& at(int point) const { return mPoints[std::size_t(point)]; }

    [[nodiscard]] bool isDisturbed(const Triangle& triangle, const QPointF& by) const
    {
        const QPointF& a = at(triangle.corner[0]);
        const QPointF& b = at(triangle.corner[1]);
        if (triangle.corner[2] != kInfinity)
            return isInCircle(a, b, at(triangle.corner[2]), by);
        const int side = turn(a, b, by);
        return side > 0 || (side == 0 && isBetween(a, by, b));
    }

    //! For three points on one line.
    static bool isBetween(const QPointF& a, const QPointF& p, const QPointF& b)
    {
        return a.x() != b.x() ? std::min(a.x(), b.x()) < p.x() && p.x() < std::max(a.x(), b.x())
                              : std::min(a.y(), b.y()) < p.y() && p.y() < std::max(a.y(), b.y());
    }

    //! Walks from the last triangle made to the one around \a place, or to one of the hull that sees it.
    [[nodiscard]] int find(const QPointF& place) const
    {
        int now = mLast;
        if (mTriangles[std::size_t(now)].corner[2] == kInfinity)
            now = mTriangles[std::size_t(now)].beside[0];
        for (bool found = false; !found;)
        {
            const Triangle& triangle = mTriangles[std::size_t(now)];
            if (triangle.corner[2] == kInfinity)
                return now;
            found = true;
            for (std::size_t k = 0; k < 3 && found; ++k)
                if (turn(at(triangle.corner[k]), at(triangle.corner[(k + 1) % 3]), place) < 0)
                {
                    now = triangle.beside[k];
                    found = false;
                }
        }
        return now;
    }

    //! A fan from \a point to the border of the hole, in the places of the triangles it held and two more.
    void fill(int point)
    {
        // Round the hole in order: each edge starts where another ends.
        for (std::size_t i = 0; i + 1 < mBorder.size(); ++i)
            for (std::size_t j = i + 1; j < mBorder.size(); ++j)
                if (mBorder[j].from == mBorder[i].to)
                {
                    std::swap(mBorder[i + 1], mBorder[j]);
                    break;
                }
        while (mHole.size() < mBorder.size())
        {
            mHole.push_back(int(mTriangles.size()));
            mTriangles.emplace_back();
        }
        const std::size_t count = mBorder.size();
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto [from, to, beyond] = mBorder[i];
            const int self = mHole[i], after = mHole[(i + 1) % count], before = mHole[(i + count - 1) % count];
            Triangle& triangle = mTriangles[std::size_t(self)];
            triangle = { { from, to, point }, { beyond, after, before } };
            while (triangle.corner[0] == kInfinity || triangle.corner[1] == kInfinity)
            {
                std::ranges::rotate(triangle.corner, triangle.corner.begin() + 1);
                std::ranges::rotate(triangle.beside, triangle.beside.begin() + 1);
            }
            Triangle& outer = mTriangles[std::size_t(beyond)];
            for (std::size_t k = 0; k < 3; ++k)
                if (outer.corner[k] == to && outer.corner[(k + 1) % 3] == from)
                    outer.beside[k] = self;
            mLast = self;
        }
    }

    std::span<const QPointF> mPoints;
    std::vector<Triangle> mTriangles;
    std::vector<int> mHole;
    std::vector<Edge> mBorder;
    int mLast = 0;
};

//! The finite points, one for each place, so that neighbours in the list are near each other in the plane too.
std::vector<int> walkThrough(std::span<const QPointF> points)
{
    std::vector<int> order;
    QPointF lowest(std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()), highest = -lowest;
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const QPointF& point = points[i];
        if (!std::isfinite(point.x()) || !std::isfinite(point.y()))
            continue;
        order.push_back(int(i));
        lowest = { std::min(lowest.x(), point.x()), std::min(lowest.y(), point.y()) };
        highest = { std::max(highest.x(), point.x()), std::max(highest.y(), point.y()) };
    }
    const auto placeOf = [&](int i) { return std::pair(points[std::size_t(i)].x(), points[std::size_t(i)].y()); };
    std::ranges::sort(order, {}, [&](int i) { return std::pair(placeOf(i), i); });
    const auto repeated = std::ranges::unique(order, {}, placeOf);
    order.erase(repeated.begin(), repeated.end());

    // Morton's curve: the bits of the two coordinates in turn.
    const auto spread = [](double value, double from, double to)
    {
        const double part = to > from ? (value / 2 - from / 2) / (to / 2 - from / 2) : 0;
        std::uint64_t bits = std::uint64_t(part * 65535);
        bits = (bits | bits << 8) & 0x00ff00ff;
        bits = (bits | bits << 4) & 0x0f0f0f0f;
        bits = (bits | bits << 2) & 0x33333333;
        return (bits | bits << 1) & 0x55555555;
    };
    std::vector<std::pair<std::uint64_t, int>> curve;
    curve.reserve(order.size());
    for (const int i : order)
    {
        const auto [x, y] = placeOf(i);
        curve.emplace_back(spread(x, lowest.x(), highest.x()) | spread(y, lowest.y(), highest.y()) << 1, i);
    }
    std::ranges::sort(curve);
    std::ranges::transform(curve, order.begin(), &std::pair<std::uint64_t, int>::second);
    return order;
}

//! The same points, all divided by one power of two: the products of the tests neither overflow nor vanish.
std::vector<QPointF> scaled(std::span<const QPointF> points)
{
    double largest = 0;
    for (const QPointF& point : points)
        if (std::isfinite(point.x()) && std::isfinite(point.y()))
            largest = std::max({ largest, std::abs(point.x()), std::abs(point.y()) });
    const int exponent = largest > 0 ? std::ilogb(largest) : 0;
    std::vector<QPointF> result(points.size());
    std::ranges::transform(points, result.begin(), [&](const QPointF& point)
                           { return QPointF(std::scalbn(point.x(), -exponent), std::scalbn(point.y(), -exponent)); });
    return result;
}
} // namespace

std::vector<std::array<int, 3>> qcpDelaunay(std::span<const QPointF> original)
{
    const std::vector<QPointF> points = scaled(original);
    std::vector<int> order = walkThrough(points);
    if (order.size() < 3)
        return {};
    const auto at = [&](std::size_t i) { return points[std::size_t(order[i])]; };
    std::size_t third = 2;
    while (third < order.size() && turn(at(0), at(1), at(third)) == 0)
        ++third;
    if (third == order.size())
        return {};
    Mesh mesh(points);
    mesh.start(order[0], order[1], order[third]);
    for (std::size_t i = 2; i < order.size(); ++i)
        if (i != third)
            mesh.insert(order[i]);
    return mesh.triangles();
}
