#pragma once
#include "../datasource/datasource.h"
#include "../datasource/row-summary.h"
#include "../vector2d.h"
#include "plottable-line.h"
#include <QPointF>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace qcp {

//! What a click finds in one column: its nearest row, and how far its line and its rows are, in
//! squared pixels.
struct NearestRow
{
    static constexpr double kNone = (std::numeric_limits<double>::max)();

    qsizetype row = -1;
    double rowSqr = kNone;
    double lineSqr = kNone;

    void addRow(double distanceSqr, qsizetype index)
    {
        if (distanceSqr < rowSqr) // false for a NaN: a row without a place is no candidate
        {
            rowSqr = distanceSqr;
            row = index;
        }
    }

    void addLine(double distanceSqr)
    {
        if (distanceSqr < lineSqr)
            lineSqr = distanceSqr;
    }

    [[nodiscard]] double distanceSqr() const { return std::min(rowSqr, lineSqr); }
};

//! The corners between two points of a line, at most two.
struct Corners
{
    std::array<QPointF, 2> points;
    std::size_t count = 0;

    [[nodiscard]] const QPointF* begin() const { return points.data(); }
    [[nodiscard]] const QPointF* end() const { return points.data() + count; }
};

//! The corners a line of \a style makes on its way from one row to the next. The keys of the points
//! are along x; a centre step turns at \a middleKey.
[[nodiscard]] inline Corners cornersBetween(QCPLine::LineStyle style, const QPointF& from,
                                            const QPointF& to, double middleKey)
{
    switch (style)
    {
        case QCPLine::lsStepLeft: // the value of the row on the left, up to the next key
            return { { QPointF(to.x(), from.y()) }, 1 };
        case QCPLine::lsStepRight:
            return { { QPointF(from.x(), to.y()) }, 1 };
        case QCPLine::lsStepCenter:
            return { { QPointF(middleKey, from.y()), QPointF(middleKey, to.y()) }, 2 };
        case QCPLine::lsNone:
        case QCPLine::lsLine:
        case QCPLine::lsImpulse:
            break;
    }
    return {};
}

//! Whether a line of \a style runs from one row to the next.
[[nodiscard]] inline bool joinsRows(QCPLine::LineStyle style)
{
    return style != QCPLine::lsNone && style != QCPLine::lsImpulse;
}

//! Finds the row nearest to a click among the rows around its key. \a ToPixel maps (key, value) to
//! pixels, each axis on its own.
template <typename ToPixel>
class NearestRowSearch
{
public:
    struct Line
    {
        int column = 0;
        QCPLine::LineStyle style = QCPLine::lsLine;
        double impulseBaseline = 0;
    };

    //! \a rows are the ones to look at, \a start one of them, near the key of the click. \a summary may
    //! be null; it describes all the rows of \a source.
    NearestRowSearch(const QPointF& click, const QCPDataSource& source, algo::IndexRange rows,
                     qsizetype start, const algo::RowSummary* summary, bool keyIsVertical,
                     ToPixel toPixel)
            : mClick(click), mSource(source), mRows(rows), mStart(start), mSummary(summary),
              mKeyIsVertical(keyIsVertical), mToPixel(std::move(toPixel))
    {
    }

    [[nodiscard]] NearestRow in(const Line& line) const
    {
        NearestRow found;
        if (!mSummary)
        {
            search(line, mRows, found);
            return found;
        }
        // From the click outwards: a near row found early spares the slots behind it.
        const qsizetype first = slotOf(mRows.begin), last = slotOf(mRows.end - 1);
        const qsizetype middle = std::clamp(slotOf(mStart), first, last);
        for (qsizetype step = 0; middle + step <= last || middle - step >= first; ++step)
        {
            if (middle + step <= last)
                searchSlot(line, middle + step, found);
            if (step > 0 && middle - step >= first)
                searchSlot(line, middle - step, found);
        }
        return found;
    }

private:
    [[nodiscard]] qsizetype slotOf(qsizetype row) const
    {
        return static_cast<qsizetype>((mSummary->firstRow + row) / mSummary->slotSize
                                      - mSummary->firstRow / mSummary->slotSize);
    }

    [[nodiscard]] QPointF pixelOf(const Line& line, qsizetype row) const
    {
        return mToPixel(mSource.keyAt(row), mSource.valueAt(line.column, row));
    }

    void searchSlot(const Line& line, qsizetype slot, NearestRow& found) const
    {
        const algo::IndexRange rows = mSummary->rowsOf(slot);
        if (slotDistanceSqr(line, slot, rows) < found.rowSqr)
            search(line, { std::max(rows.begin, mRows.begin), std::min(rows.end, mRows.end) }, found);
    }

    //! The distance to the box around the rows of a slot and the line that leaves it. Zero, so that
    //! the rows are looked at, when the slot has no such box.
    [[nodiscard]] double slotDistanceSqr(const Line& line, qsizetype slot, algo::IndexRange rows) const
    {
        const auto at = static_cast<std::size_t>(slot);
        const auto& column = mSummary->columns[static_cast<std::size_t>(line.column)];
        const double firstKey = mSummary->firstKeys[at], lastKey = mSummary->lastKeys[at];
        Box box;
        if (!box.add(mToPixel(firstKey, column.minima[at])) || !box.add(mToPixel(lastKey, column.maxima[at])))
            return 0;
        if (line.style == QCPLine::lsImpulse)
            box.add(mToPixel(firstKey, line.impulseBaseline));
        if (rows.end < mSource.size())
            box.add(pixelOf(line, rows.end)); // no place: the line stops before it
        return box.distanceSqr(mClick);
    }

    void search(const Line& line, algo::IndexRange rows, NearestRow& found) const
    {
        if (rows.begin >= rows.end)
            return;
        QPointF pixel = pixelOf(line, rows.begin);
        for (qsizetype row = rows.begin; row < rows.end; ++row)
        {
            found.addRow(QCPVector2D(pixel - mClick).lengthSquared(), row);
            if (line.style == QCPLine::lsImpulse)
                addStroke(pixel, mToPixel(mSource.keyAt(row), line.impulseBaseline), found);
            if (row + 1 >= mRows.end)
                return;
            const QPointF next = pixelOf(line, row + 1);
            addStep(line.style, pixel, next, found);
            pixel = next;
        }
    }

    //! The line from one row to the next, as its style draws it.
    void addStep(QCPLine::LineStyle style, const QPointF& from, const QPointF& to,
                 NearestRow& found) const
    {
        if (!joinsRows(style))
            return;
        const QPointF first = keyAlongX(from), last = keyAlongX(to);
        QPointF previous = from;
        for (const QPointF& corner : cornersBetween(style, first, last, (first.x() + last.x()) / 2))
        {
            addStroke(previous, keyAlongX(corner), found);
            previous = keyAlongX(corner);
        }
        addStroke(previous, to, found);
    }

    //! Swaps the two coordinates of a pixel when the keys run along y; and back.
    [[nodiscard]] QPointF keyAlongX(const QPointF& pixel) const
    {
        return mKeyIsVertical ? pixel.transposed() : pixel;
    }

    void addStroke(const QPointF& from, const QPointF& to, NearestRow& found) const
    {
        found.addLine(QCPVector2D(mClick).distanceSquaredToLine(from, to));
    }

    //! The box around some pixels.
    struct Box
    {
        double left = NearestRow::kNone, right = -NearestRow::kNone;
        double top = NearestRow::kNone, bottom = -NearestRow::kNone;

        //! False for a point without a place, which changes nothing.
        bool add(const QPointF& point)
        {
            if (!std::isfinite(point.x()) || !std::isfinite(point.y()))
                return false;
            left = std::min(left, point.x());
            right = std::max(right, point.x());
            top = std::min(top, point.y());
            bottom = std::max(bottom, point.y());
            return true;
        }

        [[nodiscard]] double distanceSqr(const QPointF& to) const
        {
            const double x = std::max({ left - to.x(), 0.0, to.x() - right });
            const double y = std::max({ top - to.y(), 0.0, to.y() - bottom });
            return x * x + y * y;
        }
    };

    QPointF mClick;
    const QCPDataSource& mSource;
    algo::IndexRange mRows;
    qsizetype mStart;
    const algo::RowSummary* mSummary;
    bool mKeyIsVertical;
    ToPixel mToPixel;
};

} // namespace qcp
