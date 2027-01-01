#pragma once
#include <QtGlobal>
#include <vector>

class QCPDataSource2D;

namespace qcp::algo2d {

struct ResampleOptions;

//! The cells of an output grid along one axis: their centres and the borders between them.
struct OutputAxis
{
    std::vector<double> centres, edges;
};

//! Replaces the values of an output grid, resampled without smoothing, by smooth ones.
//!
//! Along each axis, first over the columns and then over the rows, an output cell that holds two or
//! more centres of the source takes their mean. Any other lies between two centres and takes a value
//! interpolated between them, in the spaces of the axis and of the values: linearly, or with a cubic through
//! the neighbours beyond the two as well (Catmull and Rom, for centres at any distance). Beyond the outer
//! centres the outer value holds. The value stays as it was where one of the source cells it is made
//! of has none, and across a gap. Alphas weigh the values and are averaged like them.
//!
//! \a cells and \a alpha, which may be null, are stored row by row.
void smoothCells(const QCPDataSource2D& source, qsizetype xBegin, qsizetype xEnd,
                 const OutputAxis& columns, const OutputAxis& rows, const ResampleOptions& options,
                 double* cells, unsigned char* alpha);

} // namespace qcp::algo2d
