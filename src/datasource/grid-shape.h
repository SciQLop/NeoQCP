#pragma once
#include "../global.h"
#include <optional>

namespace qcp::algo2d
{
//! How many cells an array grid holds along each axis, and whether its axes are cell edges.
struct GridShape
{
    qsizetype columns = 0;
    qsizetype rows = 0;
    bool xEdges = false;
    bool yEdges = false;
};

enum class GridShapeStatus
{
    Empty,
    Ok,
    SingleCentre,
    Ambiguous,
    Mismatch
};

struct GridShapeResult
{
    GridShapeStatus status = GridShapeStatus::Mismatch;
    GridShape shape;
};

//! The cell shape x, y and z describe: an axis with n values lists the centres of n cells, and
//! one with n + 1 values their edges. A single centre along an axis is accepted, with a warning
//! that names the edges: it has no width to draw with.
[[nodiscard]] inline GridShapeResult gridShape(qsizetype xCount, qsizetype yCount, qsizetype zCount)
{
    if (xCount == 0 && yCount == 0 && zCount == 0)
        return { GridShapeStatus::Empty, {} };
    if (xCount <= 0 || yCount <= 0 || zCount <= 0)
        return { GridShapeStatus::Mismatch, {} };
    if (xCount == yCount && xCount >= 2 && zCount % xCount == 0
        && zCount / xCount == xCount - 1)
        return { GridShapeStatus::Ambiguous, {} };
    bool singleCentre = false;
    GridShape singleCentreShape;
    for (const bool xEdges : { false, true })
    {
        const qsizetype columns = xCount - (xEdges ? 1 : 0);
        if (columns <= 0 || (xEdges && xCount < 2))
            continue;
        for (const bool yEdges : { false, true })
        {
            if (yEdges && yCount < 2)
                continue;
            const qsizetype rows = yCount - (yEdges ? 1 : 0);
            if (rows <= 0 || columns * rows != zCount)
                continue;
            if ((columns == 1 && !xEdges) || (rows == 1 && !yEdges))
            {
                if (!singleCentre)
                    singleCentreShape = { columns, rows, xEdges, yEdges };
                singleCentre = true;
                continue;
            }
            return { GridShapeStatus::Ok, { columns, rows, xEdges, yEdges } };
        }
    }
    return { singleCentre ? GridShapeStatus::SingleCentre : GridShapeStatus::Mismatch,
             singleCentre ? singleCentreShape : GridShape {} };
}

inline constexpr const char* kSingleCentreGridMessage
    = "a single centre has no cell width: give the cell edges instead, n + 1 numbers for n cells";
inline constexpr const char* kAmbiguousGridMessage
    = "x and y have the same number of values and z fits either axis giving cell edges: pass z "
      "as a 2-D array in Python (shape (x.size(), y.size() - 1) or (x.size() - 1, y.size())), "
      "or as the columns form in C++ (one column per x value, or one fewer when x gives edges)";
} // namespace qcp::algo2d
