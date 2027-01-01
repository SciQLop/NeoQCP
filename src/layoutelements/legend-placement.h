#pragma once
#include "../global.h"
#include <QRectF>
#include <vector>

class QCPAxisRect;
class QCPLayoutElement;

namespace qcp::detail
{
//! What a plottable draws, in pixels: its points, and what joins them.
struct DrawnPoints
{
    enum class Joined
    {
        No,
        InALine,
        InPairs //!< from the first to the second, from the third to the fourth: a bar, a box
    };
    std::vector<QPointF> points;
    Joined joined = Joined::No;
};

//! What the visible plottables of \a rect draw, a colour map aside: it is everywhere.
[[nodiscard]] QCP_LIB_DECL std::vector<DrawnPoints> drawnPoints(const QCPAxisRect& rect);
//! How many points \a box covers, one more for each line that passes: as matplotlib's loc="best" counts.
[[nodiscard]] QCP_LIB_DECL int coveredBy(const QRectF& box, const std::vector<DrawnPoints>& drawn);
//! The side or corner of \a area where \a size covers least. \a current when no other covers less.
[[nodiscard]] QCP_LIB_DECL Qt::Alignment leastCovering(const QRect& area, const QSize& size, Qt::Alignment current,
                                                       const std::vector<DrawnPoints>& drawn);
} // namespace qcp::detail
