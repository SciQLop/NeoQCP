#pragma once
#include "misuse.h"
#include <QVector>
#include <array>
#include <cstddef>
#include <deque>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace qcp
{
struct Unowned
{
    explicit constexpr Unowned() = default;
};
inline constexpr Unowned unowned{};

class QCP_LIB_DECL Keeper
{
public:
    Keeper(Unowned) noexcept;

    template <class T>
    Keeper(std::shared_ptr<T> owner)
    {
        QCP_CHECK(owner != nullptr,
                  "a keeper needs an owner: pass qcp::unowned for a buffer that outlives the plot");
        mOwner = std::move(owner);
    }

    [[nodiscard]] std::shared_ptr<const void> owner() const;

    template <class... T>
        requires (sizeof...(T) >= 1)
    friend Keeper keep(std::shared_ptr<T>... owners);

private:
    std::shared_ptr<const void> mOwner;
};

template <class... T>
    requires (sizeof...(T) >= 1)
[[nodiscard]] Keeper keep(std::shared_ptr<T>... owners)
{
    std::vector<std::shared_ptr<const void>> held;
    held.reserve(sizeof...(T));
    auto hold = [&held](auto owner)
    {
        QCP_CHECK(owner != nullptr,
                  "a keeper needs an owner: pass qcp::unowned for a buffer that outlives the plot");
        if (owner)
            held.emplace_back(std::move(owner));
    };
    (hold(std::move(owners)), ...);

    Keeper keeper(unowned);
    if (!held.empty())
        keeper.mOwner = std::make_shared<std::vector<std::shared_ptr<const void>>>(std::move(held));
    return keeper;
}

template <class C>
inline constexpr bool owns_storage = false;

template <class T, class Allocator>
inline constexpr bool owns_storage<std::vector<T, Allocator>> = true;

template <class T>
inline constexpr bool owns_storage<QVector<T>> = true;

template <class T, class Allocator>
inline constexpr bool owns_storage<std::deque<T, Allocator>> = true;

template <class T, std::size_t N>
inline constexpr bool owns_storage<std::array<T, N>> = true;

template <class... C>
concept OwnStorage = (owns_storage<std::remove_cvref_t<C>> && ...);
} // namespace qcp
