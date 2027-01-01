#pragma once
#include <QPointF>
#include <QSize>
#include <QVector>
#include <axis/range.h>
#include <axis/scale.h>
#include <datasource/cell-span.h>
#include <array>
#include <memory>
#include <vector>

class QCPDataSource2D;
struct ViewportParams;

//! Traces contour lines through the cell centres of a 2D source, as matplotlib does.
namespace QCPContourExtractor
{

//! The lines of one level in data units: pieces parted by a NaN point. A closed piece ends on its
//! first point.
struct QCP_LIB_DECL ContourLine
{
    double level = 0;
    std::shared_ptr<const std::vector<QPointF>> points;
};

//! What lies above \a lower and not above \a upper: triangles in data units, three points each. Two
//! that share an edge share its points.
struct QCP_LIB_DECL ContourArea
{
    double lower = 0;
    double upper = 0;
    std::shared_ptr<const std::vector<QPointF>> corners;
};

//! Which columns (or rows) are traced. Each \a step of them count as one cell with their mean value.
struct Cells
{
    qsizetype begin = 0;
    qsizetype end = 0;
    qsizetype step = 1;
    bool operator==(const Cells&) const = default;
};

//! The space in which a line crosses between two cells of one axis.
struct AxisSpan
{
    QCPScale scale = {};
    qcp::algo2d::AxisSpace space = qcp::algo2d::AxisSpace::Linear;
    double sign = 1; //!< of the values a log axis shows
    bool operator==(const AxisSpan&) const = default;
};

//! What is traced of a source, and how. Equal views give equal lines.
struct View
{
    Cells columns;
    Cells rows;
    AxisSpan keys = {};
    AxisSpan values = {};
    bool operator==(const View&) const = default;
};

//! Triangles over points that lie anywhere.
struct QCP_LIB_DECL Mesh
{
    std::vector<QPointF> points; //!< in data units
    std::vector<double> values;  //!< of each point
    std::vector<std::array<int, 3>> triangles;

    //! Numbers the edges. Call it when the triangles are there.
    void connect();
    std::vector<std::array<int, 3>> edges = { }; //!< of each triangle: edge k goes from corner k to the next
    int edgeCount = 0;
};

struct Options
{
    QCPScale dataScale = {};  //!< the space the values of joined cells are averaged in
    double gapThreshold = 0;  //!< no line crosses such a gap between two columns; 0 for none
    bool operator==(const Options&) const = default;
};

//! Every cell of \a source, with linear axes.
[[nodiscard]] QCP_LIB_DECL View wholeView(const QCPDataSource2D& source);

/*!
  The view to trace for what two axes show. Cells are joined only when there are more of them than
  pixels. A view covers the whole source, or some way beyond the visible part when that is much
  larger, so a small pan gives an equal view.
*/
[[nodiscard]] QCP_LIB_DECL View viewFor(const QCPDataSource2D& source, const ViewportParams& viewport);

//! The lines of each of \a levels that crosses the cells of \a view, from the lowest to the highest.
//! Where one corner of four is not finite, the lines go through the triangle of the others.
[[nodiscard]] QCP_LIB_DECL std::vector<ContourLine> extract(const QCPDataSource2D& source,
                                                            const QVector<double>& levels,
                                                            const View& view,
                                                            const Options& options = {});

struct Traced
{
    std::vector<ContourLine> lines;
    std::vector<ContourArea> areas;
};

/*!
  The lines of \a levels and the areas between each of \a edges and the next, from the same cells: a
  line runs along the border of two areas. The edges rise, and the outer ones may be infinite.
*/
[[nodiscard]] QCP_LIB_DECL Traced trace(const QCPDataSource2D& source, const QVector<double>& levels,
                                        const QVector<double>& edges, const View& view,
                                        const Options& options = {});

//! The same for a \a mesh that is connected. The view tells the spaces of its axes.
[[nodiscard]] QCP_LIB_DECL Traced trace(const Mesh& mesh, const QVector<double>& levels,
                                        const QVector<double>& edges, const View& view);

//! All of a mesh, for what two axes show.
[[nodiscard]] QCP_LIB_DECL View viewOfMesh(const ViewportParams& viewport);

/*!
  Round levels for values from \a lower to \a upper, in at most \a count + 1 steps: matplotlib's. The
  outer two lie at or beyond the values.
*/
[[nodiscard]] QCP_LIB_DECL QVector<double> roundLevels(double lower, double upper, int count);

} // namespace QCPContourExtractor
