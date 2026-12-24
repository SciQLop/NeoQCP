#pragma once
#include <QtGlobal>
#include <algorithm>
#include <cstddef>
#include <functional>
#include <span>
#include <utility>
#include <vector>

namespace qcp
{
//! The memory of a graph's rows: one fixed block per column, the keys in column 0. A block never
//! moves or grows, so a reader with a pointer and a count of its own goes on, on any thread, while
//! rows are written behind the ones it counts.
//!
//! The number of written rows changes with every append: only the thread that edits the rows asks
//! for it. Rows that a reader may count must not be erased, moved or overwritten.
class RowBuffer
{
public:
    //! Takes the columns as they are, uncopied: there is no room behind their rows.
    explicit RowBuffer(std::vector<std::vector<double>> columns)
            : mColumns(std::move(columns)), mCapacity(written())
    {
        findStarts();
    }

    RowBuffer(int columnCount, qsizetype capacity)
            : mColumns(static_cast<std::size_t>(columnCount)), mCapacity(capacity)
    {
        for (auto& column : mColumns)
            column.reserve(static_cast<std::size_t>(capacity));
        findStarts();
    }
    Q_DISABLE_COPY_MOVE(RowBuffer)

    [[nodiscard]] int columnCount() const { return static_cast<int>(mStarts.size()); }
    [[nodiscard]] qsizetype capacity() const { return mCapacity; }
    [[nodiscard]] const double* column(int i) const { return mStarts[static_cast<std::size_t>(i)]; }
    [[nodiscard]] double* column(int i) { return mStarts[static_cast<std::size_t>(i)]; }

    [[nodiscard]] qsizetype written() const
    {
        return static_cast<qsizetype>(mColumns.front().size());
    }
    [[nodiscard]] qsizetype room() const { return mCapacity - written(); }

    //! Writes \a rows behind the last one of a column. They must fit, and every column takes as many.
    void append(int column, std::span<const double> rows)
    {
        auto& block = mColumns[static_cast<std::size_t>(column)];
        Q_ASSERT(static_cast<qsizetype>(block.size() + rows.size()) <= mCapacity);
        if (!arePartOf(block, rows))
        {
            block.insert(block.end(), rows.begin(), rows.end());
            return;
        }
        // A vector must not insert rows of its own.
        const std::size_t end = block.size();
        block.resize(end + rows.size());
        std::ranges::copy(rows, block.data() + end);
    }

    void erase(qsizetype begin, qsizetype end)
    {
        for (auto& block : mColumns)
            block.erase(block.begin() + begin, block.begin() + end);
    }

    //! Sets the number of written rows; new ones are zeros. At most capacity().
    void resize(qsizetype rows)
    {
        Q_ASSERT(rows <= mCapacity);
        for (auto& block : mColumns)
            block.resize(static_cast<std::size_t>(rows));
    }

private:
    [[nodiscard]] static bool arePartOf(const std::vector<double>& block, std::span<const double> rows)
    {
        return std::less_equal<>()(block.data(), rows.data())
            && std::less<>()(rows.data(), block.data() + block.size());
    }

    void findStarts()
    {
        mStarts.reserve(mColumns.size());
        for (auto& block : mColumns)
            mStarts.push_back(block.data());
    }

    std::vector<std::vector<double>> mColumns;
    std::vector<double*> mStarts; // what readers use: a vector must not be asked while it is written
    qsizetype mCapacity;
};
} // namespace qcp
