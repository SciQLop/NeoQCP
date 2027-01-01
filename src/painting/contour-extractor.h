#pragma once
#include <QPointF>
#include <QVector>
#include <cstddef>
#include <vector>

class QCPAbstractDataSource2D;
struct ViewportParams;

//! Traces contour lines through the cell centres of a 2D source, as matplotlib does.
namespace QCPContourExtractor
{

//! One connected line: its points in ContourLine::points, and the box they fill.
struct ContourPiece
{
    std::size_t begin = 0;
    std::size_t end = 0;
    QPointF lowest;
    QPointF highest;
};

//! The lines of one level, in data units. A closed piece ends on its first point.
struct ContourLine
{
    double level = 0;
    std::vector<QPointF> points;
    std::vector<ContourPiece> pieces;
};

//! Which columns (or rows) are traced. Each \a step of them count as one cell with their mean value.
//! On a log axis, where they get closer and closer, those within one \a width of the axis do instead.
struct Cells
{
    int begin = 0;
    int end = 0;
    int step = 1;
    double width = 0;
    bool operator==(const Cells&) const = default;
};

//! What is traced of a source, for which axis scales. Equal views give equal lines.
struct View
{
    Cells columns;
    Cells rows;
    bool keyLog = false;
    bool valueLog = false;
    bool operator==(const View&) const = default;
};

struct Options
{
    bool dataLog = false;    //!< the values of joined cells are averaged as their logarithm
    double gapThreshold = 0; //!< no line crosses such a gap between two columns; 0 for none
    bool operator==(const Options&) const = default;
};

//! Every cell of \a source.
[[nodiscard]] View wholeView(const QCPAbstractDataSource2D& source, bool keyLog = false, bool valueLog = false);

/*!
  The view to trace for what two axes show. Cells are joined only when there are more of them than
  pixels. A view covers the whole source, or some way beyond the visible part when that is much
  larger, so a small pan gives an equal view.
*/
[[nodiscard]] View viewFor(const QCPAbstractDataSource2D& source, const ViewportParams& viewport);

//! The lines of each of \a levels that crosses the cells of \a view, from the lowest level up.
//! Where one corner of four is not finite, the lines go through the triangle of the others.
[[nodiscard]] std::vector<ContourLine> extract(const QCPAbstractDataSource2D& source,
                                               const QVector<double>& levels, const View& view,
                                               const Options& options = {});

} // namespace QCPContourExtractor
