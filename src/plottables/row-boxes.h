#pragma once
#include "nearest-row.h"
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <vector>

namespace qcp {

//! The rows of a curve in blocks, each with the box of its points in axis coordinates. A click looks only at
//! the blocks near it.
class RowBoxes
{
public:
    static constexpr qsizetype kBlockSize = 64;

    //! \a pointAt gives the (key, value) of a row.
    template <typename PointAt>
    RowBoxes(qsizetype rowCount, const PointAt& pointAt) : mRowCount(rowCount)
    {
        mBoxes.reserve(static_cast<std::size_t>((rowCount + kBlockSize - 1) / kBlockSize));
        for (qsizetype begin = 0; begin < rowCount; begin += kBlockSize)
        {
            // The first point of the next block too: the line between them belongs to this one.
            const qsizetype end = std::min(begin + kBlockSize + 1, rowCount);
            Box box;
            for (qsizetype row = begin; row < end; ++row)
                box.add(pointAt(row));
            mBoxes.push_back(box);
        }
    }

    //! Calls \a search(begin, end, found) for the rows of each block that can hold a nearer row than
    //! \a found, the nearest block first. \a toPixel maps (key, value) to pixels, each axis on its own.
    template <typename ToPixel, typename Search>
    [[nodiscard]] NearestRow nearest(const QPointF& click, const ToPixel& toPixel,
                                     const Search& search) const
    {
        std::vector<double> distances(mBoxes.size());
        std::ranges::transform(mBoxes, distances.begin(), [&](const Box& box)
                               { return box.distanceSqr(click, toPixel); });
        NearestRow found;
        const auto searchBlock = [&](std::size_t block)
        {
            const qsizetype begin = static_cast<qsizetype>(block) * kBlockSize;
            search(begin, std::min(begin + kBlockSize, mRowCount), found);
        };
        const auto nearestBlock = static_cast<std::size_t>(
            std::ranges::min_element(distances) - distances.begin());
        if (nearestBlock < distances.size())
            searchBlock(nearestBlock);
        for (std::size_t block = 0; block < distances.size(); ++block)
            if (block != nearestBlock && distances[block] < found.rowSqr)
                searchBlock(block);
        return found;
    }

private:
    struct Box
    {
        double left = NearestRow::kNone, right = -NearestRow::kNone;
        double bottom = NearestRow::kNone, top = -NearestRow::kNone;

        void add(const QPointF& point)
        {
            if (!std::isfinite(point.x()) || !std::isfinite(point.y()))
                return;
            left = std::min(left, point.x());
            right = std::max(right, point.x());
            bottom = std::min(bottom, point.y());
            top = std::max(top, point.y());
        }

        //! kNone for a box without a point. Zero, so that its rows are looked at, when a corner has no pixel.
        template <typename ToPixel>
        [[nodiscard]] double distanceSqr(const QPointF& click, const ToPixel& toPixel) const
        {
            if (left > right)
                return NearestRow::kNone;
            const QPointF a = toPixel(left, bottom), b = toPixel(right, top);
            const double x = std::max({ std::min(a.x(), b.x()) - click.x(), 0.0,
                                        click.x() - std::max(a.x(), b.x()) });
            const double y = std::max({ std::min(a.y(), b.y()) - click.y(), 0.0,
                                        click.y() - std::max(a.y(), b.y()) });
            const double distance = x * x + y * y;
            return std::isfinite(distance) ? distance : 0.0;
        }
    };

    qsizetype mRowCount;
    std::vector<Box> mBoxes;
};

} // namespace qcp
