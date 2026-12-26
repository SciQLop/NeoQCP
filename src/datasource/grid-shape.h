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
    Mismatch
};

struct GridShapeResult
{
    GridShapeStatus status = GridShapeStatus::Mismatch;
    GridShape shape;
};

//! The cell shape x, y and z describe: an axis with n values lists the centres of n cells, and
//! one with n + 1 values their edges. A single centre has no width, so it needs its edges.
[[nodiscard]] inline GridShapeResult gridShape(qsizetype xCount, qsizetype yCount, qsizetype zCount)
{
    if (xCount == 0 && yCount == 0 && zCount == 0)
        return { GridShapeStatus::Empty, {} };
    if (xCount <= 0 || yCount <= 0 || zCount <= 0)
        return { GridShapeStatus::Mismatch, {} };
    bool singleCentre = false;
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
                singleCentre = true;
                continue;
            }
            return { GridShapeStatus::Ok, { columns, rows, xEdges, yEdges } };
        }
    }
    return { singleCentre ? GridShapeStatus::SingleCentre : GridShapeStatus::Mismatch, {} };
}

inline constexpr const char* kSingleCentreGridMessage
    = "a single centre has no cell width: give the cell edges instead, n + 1 numbers for n cells";
} // namespace qcp::algo2d
