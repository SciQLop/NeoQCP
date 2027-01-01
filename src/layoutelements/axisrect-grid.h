#ifndef QCP_AXISRECT_GRID_H
#define QCP_AXISRECT_GRID_H

#include <utility>
#include <QPen>
#include <QMargins>
#include <QList>
#include <QPointer>

#include <functional>

#include "global.h"
#include "../handle.h"

class QCPAlignmentGroup;
class QCPAxis;
class QCPAxisRect;
class QCPLayoutGrid;

class QCPItem;
class QCPLayoutElement;

/*! \brief The options of QCustomPlot::setAxisRectGrid(): the shares and the per-row/per-column
  stretch factors.

  \c shareX links each column's bottom x axes to the bottom rect's, \c shareY each row's left y
  axes to the leftmost rect's; the followers hide their tick labels.

  A stretch list shorter than the grid leaves the missing entries at 1. A longer one, or a factor
  that is not finite and greater than zero, is misuse and the call changes nothing.

  \see QCustomPlot::setAxisRectGrid
*/
struct QCPAxisRectGridOptions
{
    bool shareX = false;
    bool shareY = false;
    QList<double> rowStretch = { };
    QList<double> columnStretch = { };
};

/*! \internal

  What setBrokenX() and setBrokenY() did to the rects beside the holes, and how to undo it: the cut marks, the sides
  that show no line, the margins made small.
*/
struct QCPBrokenAxisState
{
    struct Side
    {
        QPointer<QCPAxis> axis;
        bool ticks = false, subTicks = false;
        QPen basePen;
    };
    QList<QCPHandle<QCPItem>> marks;
    QList<Side> sides;
    QList<std::pair<QPointer<QCPLayoutElement>, QMargins>> margins;

    //! \a rects ascend: cuts them where they face each other.
    void cut(const QList<QCPHandle<QCPAxisRect>>& rects, Qt::Orientation orientation);
    void undo();
};

/*! \internal

  What QCustomPlot remembers about its axis rect grid between calls: the alignment groups it made
  (one per column for the left/right sides, one per row for the top/bottom ones), the shares the next
  call undoes, and the options last applied.
*/
struct QCPAxisRectGridState
{
    //! One axis the share moved: \a follower was linked to \a originalSource without functions (or
    //! not linked, when it is null) before the grid linked it; \a hidLabels when the grid hid its
    //! tick labels, which unsharing shows again.
    struct Share
    {
        QPointer<QCPAxis> follower;
        QPointer<QCPAxis> originalSource;
        bool hidLabels = false;
        QPointer<QCPAxis> sharedSource; // what the grid linked it to: another link is the user's
    };

    QList<QPointer<QCPAlignmentGroup>> columnGroups;
    QList<QPointer<QCPAlignmentGroup>> rowGroups;
    QList<Share> shares;
    QCPAxisRectGridOptions options;
    int rows = 0;
    int columns = 0;
    //! True while a call walks the layout: a slot that re-enters is refused, not run on half a grid.
    bool running = false;
};

namespace qcp
{
//! Builds the grid of axis rects in \a layout: validates first (one misuse and nothing changes on bad input),
//! drops the rects outside the new grid, fills the missing cells with \a makeRect and aligns every
//! column and row. Keeps the rects already in the kept cells.
void applyAxisRectGrid(QCPLayoutGrid& layout, int rows, int columns,
                       const QCPAxisRectGridOptions& options, QCPAxisRectGridState& state,
                       const std::function<QCPAxisRect*()>& makeRect);
} // namespace qcp

#endif // QCP_AXISRECT_GRID_H
