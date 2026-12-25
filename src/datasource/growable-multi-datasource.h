#pragma once
#include "multi-datasource.h"
#include "algorithms.h"
#include "inner-pool.h"
#include "row-buffer.h"
#include "../misuse.h"
#include <QVector>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <memory>
#include <span>
#include <type_traits>
#include <vector>

//! The source a graph owns: keys and N value columns in double, growable in place.
//!
//! setData() on double inputs builds one; addData() appends to it. Keys stay sorted: an append
//! whose keys fall below the last one is merged in order, and a block appended with
//! alreadySorted = false is sorted first. Keys must be finite and every column must have one value
//! per key: both are refused with a misuse before anything is sorted or indexed.
//!
//! The source is a view, a first row and a count, of a buffer that never moves. A snapshot() is
//! another view of it: free, and good for a worker while this source is edited. Rows are appended
//! behind the ones a snapshot sees, and removed at the front by moving the first row. Any other
//! edit takes a new buffer when the present one is shared. Edits and snapshot() are for one thread.
class QCPGrowableMultiDataSource final : public QCPMultiDataSource
{
public:
    //! What the last edit did to the rows. The flag \a other means neither of the counts: rows were
    //! inserted, or removed elsewhere than at the front by removeBefore().
    struct RowsEdit
    {
        qsizetype removedFront = 0;
        qsizetype added = 0;
        bool other = false;
    };

    //! A copy of a source's rows with room for more. A worker makes it, while the source goes on.
    class RoomCopy
    {
    public:
        //! Copies the rows; on any thread. When it throws, or when viewed keys are not finite or not
        //! sorted, there is no copy: takeSource() gives none, and adopt() refuses it.
        void make();

        //! A source of its own that starts with the copied rows. Null without a copy, or when it was
        //! taken already: rows that two can see are copied again by the first removal.
        [[nodiscard]] std::shared_ptr<QCPGrowableMultiDataSource> takeSource();

        //! Else somebody may change the copied rows in place, and may have done so before the copy.
        [[nodiscard]] bool isOfASnapshot() const { return mGrowable != nullptr; }

    private:
        friend class QCPGrowableMultiDataSource;
        RoomCopy(std::shared_ptr<const QCPMultiDataSource> rows, qsizetype capacity, bool areViewed)
                : mRows(std::move(rows))
                , mGrowable(dynamic_cast<const QCPGrowableMultiDataSource*>(mRows.get()))
                , mCapacity(capacity)
                , mAreViewed(areViewed)
        {
        }

        void copyColumns(qcp::RowBuffer& buffer) const;
        void copyColumn(qcp::RowBuffer& buffer, int bufferColumn) const;

        std::shared_ptr<const QCPMultiDataSource> mRows;
        const QCPGrowableMultiDataSource* mGrowable; // mRows, or null for another kind of source
        qsizetype mCapacity;
        bool mAreViewed; // rows that were never checked, or that their owner may have changed since
        std::shared_ptr<qcp::RowBuffer> mBuffer;
    };

    QCPGrowableMultiDataSource() = default;

    //! Takes any numeric ranges; the ones that are std::vector<double> are moved, others copied.
    //! The keys are sorted unless alreadySorted.
    template <IndexableNumericRange KC, IndexableNumericRange VC>
    explicit QCPGrowableMultiDataSource(KC&& keys, std::vector<VC>&& valueColumns,
                                       bool alreadySorted = false)
    {
        std::vector<double> newKeys = toDoubles(std::forward<KC>(keys));
        std::vector<std::vector<double>> newColumns;
        newColumns.reserve(valueColumns.size() + 1); // the keys join them below
        for (auto& column : valueColumns)
            newColumns.push_back(toDoubles(std::move(column)));
        if (!validShape(newKeys, newColumns))
        {
            // A constructor has nothing to keep: the refused data is dropped.
            rejectShape(
                "keys and value columns must have one value per key, and keys must be finite");
            return;
        }
        if (!alreadySorted)
            sortBlocks(newKeys, newColumns);
        mCount = static_cast<qsizetype>(newKeys.size());
        newColumns.insert(newColumns.begin(), std::move(newKeys));
        mBuffer = std::make_shared<qcp::RowBuffer>(std::move(newColumns));
    }

    [[nodiscard]] int columnCount() const override { return mBuffer->columnCount() - 1; }
    [[nodiscard]] qsizetype size() const override { return mCount; }

    [[nodiscard]] double keyAt(qsizetype i) const override
    {
        Q_ASSERT(i >= 0 && i < size());
        return rawKeyData()[i];
    }

    [[nodiscard]] double valueAt(int column, qsizetype i) const override
    {
        Q_ASSERT(column >= 0 && column < columnCount());
        Q_ASSERT(i >= 0 && i < size());
        return valueRows(column)[i];
    }

    [[nodiscard]] QCPRange keyRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const override
    {
        return qcp::algo::keyRangeSorted(keys(), found, sd);
    }

    [[nodiscard]] QCPRange valueRange(int column, bool& found, QCP::SignDomain sd = QCP::sdBoth,
                        const QCPRange& inKeyRange = QCPRange()) const override
    {
        Q_ASSERT(column >= 0 && column < columnCount());
        return qcp::algo::valueRange(keys(), values(column), found, sd, inKeyRange);
    }

    [[nodiscard]] qsizetype findBegin(double sortKey, bool expandedRange = true) const override
    {
        return qcp::algo::findBegin(keys(), sortKey, expandedRange);
    }

    [[nodiscard]] qsizetype findEnd(double sortKey, bool expandedRange = true) const override
    {
        return qcp::algo::findEnd(keys(), sortKey, expandedRange);
    }

    [[nodiscard]] std::vector<QPointF> linesInData(int column, qsizetype begin, qsizetype end,
                                     double pixelsPerKey,
                                     std::vector<qsizetype>* sourceIndices = nullptr,
                                     const QCPScale& keyScale = QCPScale(),
                                     bool cacheGaps = true) const override
    {
        Q_ASSERT(column >= 0 && column < columnCount());
        if (cacheGaps)
        {
            ensureGapCache(begin, end, keyScale);
            return qcp::algo::linesInData(keys(), values(column), begin, end, pixelsPerKey,
                                          sourceIndices, gapThreshold(), &mGapCache.gaps, keyScale);
        }
        // Per-call gaps: this is the branch a worker job may still be reading the rows for, so it
        // never writes the shared cache.
        const auto gaps = qcp::algo::detectKeyGaps(keys(), begin, end, gapThreshold(), keyScale);
        return qcp::algo::linesInData(keys(), values(column), begin, end,
                                      pixelsPerKey, sourceIndices, gapThreshold(), &gaps, keyScale);
    }

    [[nodiscard]] qcp::algo::GapVector gapsBefore(qsizetype begin, qsizetype end, bool cacheGaps = true,
                                    const QCPScale& keyScale = QCPScale()) const override
    {
        if (!cacheGaps)
            return qcp::algo::detectKeyGaps(keys(), begin, end, gapThreshold(), keyScale);
        ensureGapCache(begin, end, keyScale);
        return mGapCache.gaps;
    }

    //! Good until the next edit, or until the event loop runs: a graph may then give the rows room.
    [[nodiscard]] const double* rawKeyData() const override { return rowsOf(0); }

    //! Good as long as rawKeyData().
    [[nodiscard]] QCPRawColumn rawColumn(int column) const override
    {
        if (column >= 0 && column < columnCount())
            return QCPRawColumn::of(valueRows(column));
        return {};
    }

    //! Appends rows. The column count must match an existing source (an empty one takes any).
    //! A block appended with alreadySorted = false is sorted first; keys below the last one merge
    //! in order. False and no change when the shape does not match or a key is not finite.
    [[nodiscard]] bool append(const QVector<double>& keys, std::vector<QVector<double>> columns,
                bool alreadySorted = false)
    {
        if (keys.isEmpty())
        {
            mLastEdit = {};
            return true;
        }
        if ((columnCount() > 0 || size() > 0)
            && static_cast<int>(columns.size()) != columnCount())
        {
            rejectShape("the value column count does not match the source's");
            return false;
        }
        for (const auto& column : columns)
            if (column.size() != keys.size())
            {
                rejectShape("keys and a value column have different sizes");
                return false;
            }
        if (!std::all_of(keys.begin(), keys.end(), [](double key) { return std::isfinite(key); }))
        {
            rejectShape("keys must be finite");
            return false;
        }

        if (alreadySorted || std::is_sorted(keys.begin(), keys.end()))
        {
            addRows(keys, [&](int c) { return columns[static_cast<std::size_t>(c)].constData(); },
                    static_cast<int>(columns.size()), OnEqualKeys::OldFirst);
            return true;
        }
        std::vector<double> sortedKeys(keys.begin(), keys.end());
        std::vector<std::vector<double>> sortedColumns;
        sortedColumns.reserve(columns.size());
        for (const auto& column : columns)
            sortedColumns.emplace_back(column.begin(), column.end());
        sortBlocks(sortedKeys, sortedColumns);
        addRows(sortedKeys, [&](int c) { return sortedColumns[static_cast<std::size_t>(c)].data(); },
                static_cast<int>(sortedColumns.size()), OnEqualKeys::OldFirst);
        return true;
    }

    //! Appends one row of \a values (one per column).
    [[nodiscard]] bool append(double key, std::span<const double> values)
    {
        if (!std::isfinite(key))
        {
            rejectShape("keys must be finite");
            return false;
        }
        if (columnCount() == 0 && (size() > 0 || values.empty()))
            return false;
        if (columnCount() > 0 && static_cast<int>(values.size()) != columnCount())
            return false;
        addRows(std::span<const double>(&key, 1), [&](int c) { return values.data() + c; },
                static_cast<int>(values.size()), OnEqualKeys::NewFirst);
        return true;
    }

    //! Removes the rows whose key is below \a key (2.x's removeBefore). False when none is.
    [[nodiscard]] bool removeBefore(double key)
    {
        const qsizetype removed = lowerIndex(key);
        if (removed == 0)
            return false;
        mFirst += removed;
        mCount -= removed;
        mFirstRowNumber += removed;
        edited({ .removedFront = removed });
        return true;
    }

    //! Removes the rows whose key is above \a key (2.x's removeAfter). False when none is.
    [[nodiscard]] bool removeAfter(double key)
    {
        return eraseRows(upperIndex(key), size());
    }

    //! Removes the rows with \a from <= key <= \a to (2.x's remove: nothing when \a from >= \a to).
    //! False when none is.
    [[nodiscard]] bool removeBetween(double from, double to)
    {
        if (!(from < to))
            return false;
        return eraseRows(lowerIndex(from), upperIndex(to));
    }

    [[nodiscard]] const RowsEdit& lastEdit() const { return mLastEdit; }

    //! How many rows removeBefore() has removed since the source was made: the number, counted from
    //! its first row ever, of the row that is now the first.
    [[nodiscard]] qint64 firstRowNumber() const { return mFirstRowNumber; }

    //! The rows as they are now, for a job on another thread: no edit of this source changes them.
    //! Free. It carries the gap threshold: the job may run before the graph sets it again.
    [[nodiscard]] std::shared_ptr<const QCPGrowableMultiDataSource> snapshot() const
    {
        auto view = std::make_shared<QCPGrowableMultiDataSource>();
        view->mBuffer = mBuffer;
        view->mFirst = mFirst;
        view->mCount = mCount;
        view->mFirstRowNumber = mFirstRowNumber;
        view->setGapThreshold(gapThreshold());
        return view;
    }

    //! How many rows can be appended before the rows must move.
    [[nodiscard]] qsizetype room() const
    {
        return mFirst + mCount == mBuffer->written() ? mBuffer->room() : 0;
    }

    //! Whether the room is running out and the rows are too many to be moved by an append.
    [[nodiscard]] bool needsRoomAhead() const
    {
        return !movesOnTheSpot(mCount, columnCount()) && room() < mBuffer->capacity() / 8;
    }

    //! Whether an append of \a added rows would move the present ones, and they are too many for that.
    [[nodiscard]] bool needsRoomFirst(qsizetype added) const
    {
        return !movesOnTheSpot(mCount, columnCount()) && room() < added;
    }

    //! The copy that makes room for more rows: make() it on a worker, then adopt() it. The rows that
    //! this source can still take meanwhile fit in it, and \a waiting rows behind them.
    [[nodiscard]] RoomCopy roomCopy(qsizetype waiting = 0) const
    {
        const qsizetype rows = mCount + waiting;
        return RoomCopy(snapshot(), rows + rows / 4 + room(), false);
    }

    //! The copy that makes a source of its own of \a rows, which no edit may change meanwhile, with room for
    //! \a waiting rows and more.
    [[nodiscard]] static RoomCopy roomCopyOf(std::shared_ptr<const QCPMultiDataSource> rows,
                                             qsizetype waiting)
    {
        const qsizetype capacity = capacityFor(rows->size() + waiting, rows->columnCount());
        return RoomCopy(std::move(rows), capacity, true);
    }

    //! Whether \a copy is of the buffer the rows are in now.
    [[nodiscard]] bool isCopiedBy(const RoomCopy& copy) const
    {
        return copy.mGrowable && copy.mGrowable->mBuffer == mBuffer;
    }

    //! Moves to the buffer of \a copy, with the rows added since behind the copied ones. False, and
    //! nothing changes, when the rows are not in the buffer that was copied any more, or when the
    //! copy was not made.
    [[nodiscard]] bool adopt(RoomCopy& copy)
    {
        if (!copy.mBuffer || !isCopiedBy(copy))
            return false;
        const auto& copied = *copy.mGrowable;
        const qsizetype copiedEnd = copied.mFirst + copied.mCount;
        const qsizetype addedSince = mFirst + mCount - copiedEnd;
        for (int c = 0; c < mBuffer->columnCount(); ++c)
            copy.mBuffer->append(c, { mBuffer->column(c) + copiedEnd,
                                      static_cast<std::size_t>(addedSince) });
        mBuffer = std::move(copy.mBuffer);
        mFirst -= copied.mFirst;
        return true;
    }

private:
    friend class QCPGraph; // for movesOnTheSpot()
    friend class TestMultiGraph;

    enum class OnEqualKeys { OldFirst, NewFirst };

    //! Whether so few values are moved by the edit that finds no room, not ahead by a worker.
    [[nodiscard]] static bool movesOnTheSpot(qsizetype rows, int columns)
    {
        constexpr qsizetype mostValues = 250'000; // about 10 ms
        return rows < mostValues / std::max(columns, 1);
    }

    //! A few rows get twice their number, so that a growing source moves them rarely.
    [[nodiscard]] static qsizetype capacityFor(qsizetype rows, int columns)
    {
        return rows + (movesOnTheSpot(rows, columns) ? rows : rows / 4);
    }

    //! Column 0 of the buffer holds the keys.
    [[nodiscard]] const double* rowsOf(int bufferColumn) const
    {
        return mBuffer->column(bufferColumn) + mFirst;
    }
    [[nodiscard]] const double* valueRows(int column) const { return rowsOf(column + 1); }
    [[nodiscard]] std::span<const double> keys() const
    {
        return { rowsOf(0), static_cast<std::size_t>(mCount) };
    }
    [[nodiscard]] std::span<const double> values(int column) const
    {
        return { valueRows(column), static_cast<std::size_t>(mCount) };
    }

    [[nodiscard]] qsizetype lowerIndex(double key) const
    {
        return std::ranges::lower_bound(keys(), key) - keys().begin();
    }

    [[nodiscard]] qsizetype upperIndex(double key) const
    {
        return std::ranges::upper_bound(keys(), key) - keys().begin();
    }

    //! Whether a snapshot sees the rows. Only this thread makes one, so false stays false.
    [[nodiscard]] bool rowsAreShared() const
    {
        if (mBuffer.use_count() > 1)
            return true;
        // use_count() orders nothing by itself: the last reads of a job that has just let its
        // snapshot go must come before the writes of an edit in place.
        std::atomic_thread_fence(std::memory_order_acquire);
        return false;
    }

    [[nodiscard]] std::shared_ptr<qcp::RowBuffer> copyRows(qsizetype begin, qsizetype end,
                                                           qsizetype capacity) const
    {
        auto copy = std::make_shared<qcp::RowBuffer>(mBuffer->columnCount(), capacity);
        appendRowsTo(*copy, begin, end);
        return copy;
    }

    void appendRowsTo(qcp::RowBuffer& buffer, qsizetype begin, qsizetype end) const
    {
        for (int c = 0; c < mBuffer->columnCount(); ++c)
            buffer.append(c, { rowsOf(c) + begin, static_cast<std::size_t>(end - begin) });
    }

    bool eraseRows(qsizetype begin, qsizetype end)
    {
        if (begin >= end)
            return false;
        const qsizetype kept = mCount - (end - begin);
        if (rowsAreShared())
        {
            auto rest = copyRows(0, begin, capacityFor(kept, columnCount()));
            appendRowsTo(*rest, end, mCount);
            mBuffer = std::move(rest);
            mFirst = 0;
        }
        else
            mBuffer->erase(mFirst + begin, mFirst + end);
        mCount = kept;
        edited({ .other = true });
        return true;
    }

    //! Adds a sorted block. \a valuesOf gives the new values of each of the \a columns.
    template <typename ValuesOf>
    void addRows(std::span<const double> newKeys, const ValuesOf& valuesOf, int columns,
                 OnEqualKeys onEqualKeys)
    {
        if (columnCount() != columns) // the first rows of a source without columns
            mBuffer = std::make_shared<qcp::RowBuffer>(columns + 1, 0);
        const auto rowsFor = [&](int bufferColumn)
        { return bufferColumn == 0 ? newKeys.data() : valuesOf(bufferColumn - 1); };

        const auto added = static_cast<qsizetype>(newKeys.size());
        const bool behind = mCount == 0 || newKeys.front() >= keys().back();
        if (behind)
            appendBehind(added, rowsFor);
        else
            insertInOrder(newKeys, rowsFor,
                          newKeys.back() <= keys().front() ? OnEqualKeys::NewFirst : onEqualKeys);
        mCount += added;
        edited(behind ? RowsEdit { .added = added } : RowsEdit { .other = true });
    }

    template <typename RowsFor>
    void appendBehind(qsizetype added, const RowsFor& rowsFor)
    {
        const auto old = mBuffer; // the new rows may be a part of it
        if (room() < added)
        {
            mBuffer = copyRows(0, mCount, capacityFor(mCount + added, columnCount()));
            mFirst = 0;
        }
        for (int c = 0; c < mBuffer->columnCount(); ++c)
            mBuffer->append(c, { rowsFor(c), static_cast<std::size_t>(added) });
    }

    template <typename RowsFor>
    void insertInOrder(std::span<const double> newKeys, const RowsFor& rowsFor,
                       OnEqualKeys onEqualKeys)
    {
        const std::vector<qsizetype> oldRowsBefore = countOldRowsBefore(newKeys, onEqualKeys);
        const auto added = static_cast<qsizetype>(newKeys.size());
        if (room() >= added && !rowsAreShared())
        {
            // Copied first: the new rows may be some of those that are about to move.
            std::vector<double> newRows;
            newRows.reserve(newKeys.size() * static_cast<std::size_t>(mBuffer->columnCount()));
            for (int c = 0; c < mBuffer->columnCount(); ++c)
                newRows.insert(newRows.end(), rowsFor(c), rowsFor(c) + added);
            mBuffer->resize(mFirst + mCount + added);
            for (int c = 0; c < mBuffer->columnCount(); ++c)
                interleaveInPlace(mBuffer->column(c) + mFirst, mCount, newRows.data() + c * added,
                                  oldRowsBefore);
            return;
        }
        auto merged = std::make_shared<qcp::RowBuffer>(mBuffer->columnCount(),
                                                       capacityFor(mCount + added, columnCount()));
        for (int c = 0; c < mBuffer->columnCount(); ++c)
            appendInterleaved(*merged, c, rowsOf(c), mCount, rowsFor(c), oldRowsBefore);
        mBuffer = std::move(merged);
        mFirst = 0;
    }

    //! For each new key, how many of the present rows come before it.
    [[nodiscard]] std::vector<qsizetype> countOldRowsBefore(std::span<const double> newKeys,
                                                            OnEqualKeys onEqualKeys) const
    {
        std::vector<qsizetype> counts;
        counts.reserve(newKeys.size());
        qsizetype count = 0; // never goes down, even for a block wrongly said to be sorted
        for (const double newKey : newKeys)
        {
            count += countWhile(keys().subspan(static_cast<std::size_t>(count)),
                                [&](double key)
                                {
                                    return onEqualKeys == OnEqualKeys::NewFirst ? key < newKey
                                                                                : key <= newKey;
                                });
            counts.push_back(count);
        }
        return counts;
    }

    //! How many of \a sortedKeys, from the first one on, meet \a condition. Searches near the front
    //! first: the next key of a block is rarely far from the one before.
    template <typename Condition>
    [[nodiscard]] static qsizetype countWhile(std::span<const double> sortedKeys,
                                              const Condition& condition)
    {
        std::size_t reach = 1;
        while (reach < sortedKeys.size() && condition(sortedKeys[reach - 1]))
            reach *= 2;
        const auto front = sortedKeys.first(std::min(reach, sortedKeys.size()));
        return std::ranges::partition_point(front, condition) - front.begin();
    }

    //! From the last row down, so that no old row is overwritten before it has moved.
    static void interleaveInPlace(double* rows, qsizetype oldCount, const double* newRows,
                                  const std::vector<qsizetype>& oldRowsBefore)
    {
        qsizetype oldEnd = oldCount;
        for (auto i = static_cast<qsizetype>(oldRowsBefore.size()); i-- > 0;)
        {
            const qsizetype before = oldRowsBefore[static_cast<std::size_t>(i)];
            std::copy_backward(rows + before, rows + oldEnd, rows + oldEnd + i + 1);
            rows[before + i] = newRows[i];
            oldEnd = before;
        }
    }

    static void appendInterleaved(qcp::RowBuffer& buffer, int column, const double* oldRows,
                                  qsizetype oldCount, const double* newRows,
                                  const std::vector<qsizetype>& oldRowsBefore)
    {
        const auto append = [&](const double* rows, qsizetype begin, qsizetype end)
        { buffer.append(column, { rows + begin, static_cast<std::size_t>(end - begin) }); };

        const auto newCount = static_cast<qsizetype>(oldRowsBefore.size());
        qsizetype oldBegin = 0;
        for (qsizetype i = 0; i < newCount;)
        {
            const qsizetype before = oldRowsBefore[static_cast<std::size_t>(i)];
            const qsizetype runBegin = i;
            while (i < newCount && oldRowsBefore[static_cast<std::size_t>(i)] == before)
                ++i;
            append(oldRows, oldBegin, before);
            append(newRows, runBegin, i);
            oldBegin = before;
        }
        append(oldRows, oldBegin, oldCount);
    }

    template <typename Range>
    static std::vector<double> toDoubles(Range&& range)
    {
        if constexpr (std::is_same_v<std::remove_cvref_t<Range>, std::vector<double>>)
            return std::forward<Range>(range);
        else
            return std::vector<double>(std::ranges::begin(range), std::ranges::end(range));
    }

    static void sortBlocks(std::vector<double>& keys, std::vector<std::vector<double>>& columns)
    {
        if (keys.size() < 2 || std::is_sorted(keys.begin(), keys.end()))
            return;
        // The keys lie beside their row numbers: looked up through the numbers, they sort slower.
        struct KeyedRow
        {
            double key;
            std::size_t row;
        };
        std::vector<KeyedRow> order;
        order.reserve(keys.size());
        for (const double key : keys)
            order.push_back({ key, order.size() });
        std::sort(order.begin(), order.end(),
                  [](const KeyedRow& a, const KeyedRow& b) { return a.key < b.key; });
        std::ranges::transform(order, keys.begin(), &KeyedRow::key);
        for (auto& column : columns)
        {
            std::vector<double> sorted;
            sorted.reserve(column.size());
            for (const KeyedRow& from : order)
                sorted.push_back(column[from.row]);
            column = std::move(sorted);
        }
    }

    //! Whether the keys and columns form one row per key, with keys a sort can order.
    [[nodiscard]] static bool validShape(const std::vector<double>& keys,
                                         const std::vector<std::vector<double>>& columns)
    {
        return std::ranges::all_of(keys, [](double key) { return std::isfinite(key); })
            && std::ranges::all_of(columns, [&](const auto& column)
                                   { return column.size() == keys.size(); });
    }

    //! A NaN is on no side of another key: it is found wherever it is.
    [[nodiscard]] static bool areFiniteAndSorted(std::span<const double> keys)
    {
        if (keys.empty())
            return true;
        return std::isfinite(keys.front()) && std::isfinite(keys.back())
            && std::ranges::adjacent_find(keys, [](double a, double b) { return !(a <= b); }) == keys.end();
    }

    static void rejectShape(const char* what) { qcp::reportMisuse(Q_FUNC_INFO, what); }

    void edited(const RowsEdit& edit)
    {
        mLastEdit = edit;
        mGapCache = qcp::algo::GapCache();
    }

    void ensureGapCache(qsizetype begin, qsizetype end, const QCPScale& keyScale) const
    {
        mGapCache.update(keys(), begin, end, gapThreshold(), keyScale);
    }

    std::shared_ptr<qcp::RowBuffer> mBuffer = std::make_shared<qcp::RowBuffer>(1, 0);
    qsizetype mFirst = 0; // the row of the buffer where this view starts
    qsizetype mCount = 0;
    qint64 mFirstRowNumber = 0;
    RowsEdit mLastEdit;
    mutable qcp::algo::GapCache mGapCache;
};

inline void QCPGrowableMultiDataSource::RoomCopy::make()
{
    auto buffer = std::make_shared<qcp::RowBuffer>(mRows->columnCount() + 1, mCapacity);
    copyColumns(*buffer);
    const std::span<const double> keys(buffer->column(0), static_cast<std::size_t>(mRows->size()));
    if (!mAreViewed || areFiniteAndSorted(keys))
        mBuffer = std::move(buffer);
}

inline std::shared_ptr<QCPGrowableMultiDataSource> QCPGrowableMultiDataSource::RoomCopy::takeSource()
{
    if (!mBuffer)
        return {};
    auto own = std::make_shared<QCPGrowableMultiDataSource>();
    own->mBuffer = std::move(mBuffer);
    own->mCount = mRows->size();
    own->mFirstRowNumber = mGrowable ? mGrowable->firstRowNumber() : 0;
    own->setGapThreshold(mRows->gapThreshold());
    return own;
}

//! One thread per column, each writes its own. The plot's thread may wait for the copy, so the copy waits for
//! nobody else's: a column that finds no free thread is copied here.
inline void QCPGrowableMultiDataSource::RoomCopy::copyColumns(qcp::RowBuffer& buffer) const
{
    if (qcp::algo::innerThreadCount() == 1 || movesOnTheSpot(mRows->size(), mRows->columnCount()))
    {
        for (int c = 0; c < buffer.columnCount(); ++c)
            copyColumn(buffer, c);
        return;
    }
    qcp::algo::QCPPoolJoin join;
    for (int c = 1; c < buffer.columnCount(); ++c)
        if (!join.tryStart([this, &buffer, c] { copyColumn(buffer, c); }))
            copyColumn(buffer, c);
    copyColumn(buffer, 0);
    join.wait();
}

//! Column 0 of the buffer holds the keys.
inline void QCPGrowableMultiDataSource::RoomCopy::copyColumn(qcp::RowBuffer& buffer, int bufferColumn) const
{
    const QCPMultiDataSource& rows = *mRows;
    const qsizetype count = rows.size();
    const QCPRawColumn raw = bufferColumn == 0 ? QCPRawColumn::of(rows.rawKeyData())
                                               : rows.rawColumn(bufferColumn - 1);
    if (raw && raw.type == QCPRawColumn::Type::Double && raw.stride == 1)
    {
        buffer.append(bufferColumn, { static_cast<const double*>(raw.data), static_cast<std::size_t>(count) });
        return;
    }
    const auto appendAll = [&](const auto& numberAt)
    {
        std::array<double, 4096> block;
        for (qsizetype begin = 0; begin < count; begin += static_cast<qsizetype>(block.size()))
        {
            const qsizetype size = std::min(count - begin, static_cast<qsizetype>(block.size()));
            for (qsizetype i = 0; i < size; ++i)
                block[static_cast<std::size_t>(i)] = numberAt(begin + i);
            buffer.append(bufferColumn, std::span(block).first(static_cast<std::size_t>(size)));
        }
    };
    if (visitRawColumn(raw, [&](auto values) { appendAll([&](qsizetype i) { return values[i]; }); }))
        return;
    if (bufferColumn == 0)
        appendAll([&](qsizetype i) { return rows.keyAt(i); });
    else
        appendAll([&](qsizetype i) { return rows.valueAt(bufferColumn - 1, i); });
}
