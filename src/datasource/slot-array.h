#pragma once
#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace qcp::algo {

//! An array whose front entries are erased without moving the others. resize() adds zeros behind.
//! Behind its entries it may run out of space: they then move to the front of the block if enough
//! entries were erased there, and to a larger block otherwise. So an entry moves a few times at most,
//! however long the stream of them.
template <typename T>
class SlotArray
{
public:
    SlotArray() = default;
    SlotArray(const SlotArray&) = default;
    SlotArray& operator=(const SlotArray&) = default;
    // A moved-from array is empty: its start must not stay behind its entries.
    SlotArray(SlotArray&& other) noexcept
        : mEntries(std::move(other.mEntries)), mFirst(std::exchange(other.mFirst, 0))
    {
    }
    SlotArray& operator=(SlotArray&& other) noexcept
    {
        mEntries = std::move(other.mEntries);
        mFirst = std::exchange(other.mFirst, 0);
        return *this;
    }

    [[nodiscard]] std::size_t size() const { return mEntries.size() - mFirst; }
    [[nodiscard]] bool empty() const { return size() == 0; }
    [[nodiscard]] T* data() { return mEntries.data() + mFirst; }
    [[nodiscard]] const T* data() const { return mEntries.data() + mFirst; }
    [[nodiscard]] T* begin() { return data(); }
    [[nodiscard]] const T* begin() const { return data(); }
    [[nodiscard]] T* end() { return mEntries.data() + mEntries.size(); }
    [[nodiscard]] const T* end() const { return mEntries.data() + mEntries.size(); }
    [[nodiscard]] T& operator[](std::size_t i) { return data()[i]; }
    [[nodiscard]] const T& operator[](std::size_t i) const { return data()[i]; }
    [[nodiscard]] const T& front() const { return *begin(); }
    [[nodiscard]] const T& back() const { return mEntries.back(); }

    //! Room for \a count entries: adding entries within it moves none.
    void reserve(std::size_t count)
    {
        if (count > roomFromStart())
            moveToBlockOf(count);
    }

    void resize(std::size_t count)
    {
        if (count > roomFromStart())
            makeRoom(count);
        mEntries.resize(mFirst + count);
    }

    //! \a count must not exceed size().
    void eraseFront(std::size_t count) { mFirst += count; }

    [[nodiscard]] bool operator==(const SlotArray& other) const
    {
        return std::ranges::equal(*this, other);
    }

private:
    [[nodiscard]] std::size_t roomFromStart() const { return mEntries.capacity() - mFirst; }

    void makeRoom(std::size_t count)
    {
        if (count <= mEntries.capacity() && mFirst >= size() / 4)
        {
            mEntries.erase(mEntries.begin(), mEntries.begin() + static_cast<std::ptrdiff_t>(mFirst));
            mFirst = 0;
        }
        else
            moveToBlockOf(std::max(count, 2 * size()));
    }

    void moveToBlockOf(std::size_t room)
    {
        std::vector<T> block;
        block.reserve(room);
        block.insert(block.end(), begin(), end());
        mEntries = std::move(block);
        mFirst = 0;
    }

    std::vector<T> mEntries;
    std::size_t mFirst = 0;
};

} // namespace qcp::algo
