#ifndef QCP_DATA_ADAPTERS_H
#define QCP_DATA_ADAPTERS_H

#include <concepts>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace qcp::detail
{
// The fallback of the qcp_numbers call. A C variadic function converts worse than anything a user
// writes, so any hook wins over it; a deleted hook is still the best match, and the call then fails
// to compile, which is how a type opts out. Nothing ever calls it: it is only named, unevaluated.
struct NoHook
{
};

NoHook qcp_numbers(...);

template <typename T>
concept numbersCall = requires { qcp_numbers(std::declval<T>()); };

template <typename T>
concept numbersHook
    = numbersCall<T> && !std::same_as<decltype(qcp_numbers(std::declval<T>())), NoHook>;

template <typename T>
concept numberSource
    = std::ranges::input_range<T> && std::convertible_to<std::ranges::range_value_t<T>, double>;

// A contiguous range of doubles is read where it is: no copy, the caller keeps its storage.
template <typename T>
concept contiguousDoubles = std::ranges::contiguous_range<T>
    && std::same_as<std::remove_cv_t<std::ranges::range_value_t<T>>, double>;

//! A range the adaptor has to own is moved into it, which is what the owning view over it requires;
//! an lvalue reference is the caller's storage and is read where it is, so it need not be movable.
//! An rvalue reference is about to expire: it is owned like a value.
template <typename T>
concept movableIfOwned = std::is_lvalue_reference_v<T> || std::movable<std::remove_cvref_t<T>>;

//! A const operand the adaptor owns is copied before it is read: a view over it would outlive it,
//! and views::all refuses a const rvalue outright. A reference is the caller's storage, read where
//! it is, so its constness costs nothing.
template <typename T>
concept ownedCopyable = std::is_reference_v<T> || !std::is_const_v<std::remove_reference_t<T>>
    || std::constructible_from<std::remove_cvref_t<T>, T>;

//! The const operand the adaptor owns: it is copied into a non-const local, as the hook branch
//! does with a const hook result.
template <typename T>
constexpr bool constOwned = !std::is_reference_v<T> && std::is_const_v<std::remove_reference_t<T>>;

template <typename T>
constexpr auto adaptNumbers(T&& numbers)
{
    if constexpr (contiguousDoubles<T>
                  && (std::is_lvalue_reference_v<T> || std::ranges::borrowed_range<T>))
        return std::span<const double>(numbers);
    else
        return std::views::all(std::forward<T>(numbers));
}

template <typename T>
using hookResult = decltype(qcp_numbers(std::declval<T>()));

template <typename T>
concept numbersHookAdaptable = numbersHook<T> && movableIfOwned<hookResult<T>>
    && numberSource<std::remove_cvref_t<hookResult<T>>>;

template <typename T>
concept numbersPlainAdaptable = numbersCall<T> && !numbersHook<T> && movableIfOwned<T>
    && ownedCopyable<T> && numberSource<T>;

struct Numbers
{
    //! Never a span of a container the call would destroy: an rvalue non-borrowed range is owned.
    template <typename T>
        requires numbersHookAdaptable<T> || numbersPlainAdaptable<T>
    constexpr auto operator()(T&& numbers) const
    {
        if constexpr (numbersHook<T>)
        {
            // An lvalue reference is the caller's storage and is read where it is. Anything else is the
            // hook's own object: it is moved into the range returned here (never a span), and a
            // const value is decayed first, since the adaptor owns what it reads.
            if constexpr (std::is_lvalue_reference_v<hookResult<T>>)
                return adaptNumbers(qcp_numbers(std::forward<T>(numbers)));
            else
            {
                std::remove_cvref_t<hookResult<T>> hooked
                    = qcp_numbers(std::forward<T>(numbers));
                return adaptNumbers(std::move(hooked));
            }
        }
        else if constexpr (constOwned<T>)
        {
            std::remove_cvref_t<T> owned = std::forward<T>(numbers);
            return adaptNumbers(std::move(owned));
        }
        else
            return adaptNumbers(std::forward<T>(numbers));
    }
};
} // namespace qcp::detail

namespace qcp
{
/*!
  The numbers of \a numbers, the one place the data-taking calls read their arguments through.

  ADL finds a user's `qcp_numbers(const T&)` first: it returns anything a range can be made of, and
  the returned range is what the calls read (a span of a contiguous buffer, say). Without a hook,
  an input range whose elements convert to double is adapted itself: a `std::span<const double>`
  when the storage is already doubles and can be shared, `std::views::all` otherwise, and an
  owning view when the range is an rvalue the call would otherwise leave dangling.

  A `void qcp_numbers(const T&) = delete` refuses a type: QCPNumberRange is then false for it.
*/
inline constexpr detail::Numbers numbers;
} // namespace qcp

/*!
  Any range of numbers goes in: the keys, values and column arguments of the data-taking calls are
  constrained by this concept, not written once per container type. A std::vector, a QVector, a
  std::array and a view such as std::views::iota all pass; a range whose elements do not convert to
  double (QStringList, say) does not. A user type passes through its \ref qcp::numbers hook.

  The data-taking calls read a const range once, from begin to end: no random access, no second
  pass, so a non-common view passes and a range with only non-const iteration does not. A
  std::vector<double> that is moved into a call is taken as it is, not copied.
*/
template <typename R>
concept QCPNumberRange = requires(const std::remove_reference_t<R>& r) { qcp::numbers(r); };

namespace qcp::detail
{
// The fallback of the qcp_columns call, exactly as qcp_numbers': an ellipsis loses to any user
// hook, so any hook wins, and a deleted hook is still the best match: its call is ill-formed.
NoHook qcp_columns(...);

template <typename T>
concept columnsCall = requires { qcp_columns(std::declval<T>()); };

template <typename T>
concept columnsHook
    = columnsCall<T> && !std::same_as<decltype(qcp_columns(std::declval<T>())), NoHook>;

//! A range of columns: every element, as the reading loop takes it, is itself a QCPNumberRange.
//! The loop hands the element to a const reference, so a column is judged through one.
template <typename T>
concept columnSource = std::ranges::input_range<T>
    && QCPNumberRange<std::remove_cvref_t<std::ranges::range_reference_t<T>>>;

template <typename T>
using columnsHookResult = decltype(qcp_columns(std::declval<T>()));

//! The columns as the adaptor reads them: a hook's reference is read where it is (its const
//! included), a hook's own object is moved into the adaptor and read there, a plain operand as
//! given.
template <typename T>
using columnsAsRead = std::conditional_t<std::is_lvalue_reference_v<T>, T, std::remove_cvref_t<T>&>;

template <typename T>
concept columnsHookAdaptable = columnsHook<T> && movableIfOwned<columnsHookResult<T>>
    && columnSource<columnsAsRead<columnsHookResult<T>>>;

template <typename T>
concept columnsPlainAdaptable = columnsCall<T> && !columnsHook<T> && movableIfOwned<T>
    && ownedCopyable<T> && columnSource<columnsAsRead<T>>;

struct Columns
{
    //! The columns are a view of the caller's data: the call that reads them copies them once.
    template <typename T>
        requires columnsHookAdaptable<T> || columnsPlainAdaptable<T>
    constexpr auto operator()(T&& columns) const
    {
        if constexpr (columnsHook<T>)
        {
            // An lvalue reference is the caller's storage and is viewed where it is. Anything else is the
            // hook's own object: it is moved into the view returned here, never referenced.
            if constexpr (std::is_lvalue_reference_v<columnsHookResult<T>>)
                return std::views::all(qcp_columns(std::forward<T>(columns)));
            else
            {
                std::remove_cvref_t<columnsHookResult<T>> hooked
                    = qcp_columns(std::forward<T>(columns));
                return std::views::all(std::move(hooked));
            }
        }
        else if constexpr (constOwned<T>)
        {
            std::remove_cvref_t<T> owned = std::forward<T>(columns);
            return std::views::all(std::move(owned));
        }
        else
            return std::views::all(std::forward<T>(columns));
    }
};
} // namespace qcp::detail

namespace qcp
{
/*!
  The columns of \a columns: the multi-column data calls read their value columns through this,
  the 2D counterpart of \ref qcp::numbers.

  ADL finds a user's `qcp_columns(const T&)` first: it returns a range whose elements are each a
  range of numbers, one per column, and that range is what the calls read. Without a hook, a range
  whose elements are QCPNumberRange is adapted itself. The result is a view: a hook's own object is
  moved into it, and the call that reads the columns copies them once into its own storage.

  A `void qcp_columns(const T&) = delete` refuses a type: QCPColumns is then false for it.
*/
inline constexpr detail::Columns columns;
} // namespace qcp

/*!
  A 2D container whose elements are each a range of numbers: a std::vector<std::vector<double>>,
  say, or a user type through its \ref qcp::columns hook. One element is one value column.

  A range of numbers (std::vector<double>) is not columns: its elements are numbers, not ranges. A
  type whose \ref qcp::columns hook does not return columns is not either, and the diagnosis is the
  call's constraint rather than a message.
*/
template <typename M>
concept QCPColumns = requires(const std::remove_reference_t<M>& m) { qcp::columns(m); };

/*!
  The one-column value argument of a data form: a \ref QCPNumberRange that is not \ref QCPColumns.

  A type with a \ref qcp::columns hook is columns, never one run of numbers: a number form that took
  it would flatten it row-major and draw truncated data without a word. The two plottables with a
  columns form (QCPGraph, QCPWaterfallGraph) take it there; every other data form keeps it out.
*/
template <typename R>
concept QCPNumbersOnly = QCPNumberRange<R> && !QCPColumns<R>;

namespace qcp
{
namespace detail
{
//! toDoubles() for the calls that hand the numbers to a Qt container: one pass, one allocation.
template <typename Container, QCPNumberRange R>
[[nodiscard]] auto toContainer(const R& r) -> Container
{
    // Not const: a view such as std::views::filter iterates a non-const object only, and the
    // adaptor's copy is this local's.
    auto adapted = qcp::numbers(r);
    Container out;
    if constexpr (std::ranges::sized_range<decltype(adapted)>)
        out.reserve(static_cast<typename Container::size_type>(std::ranges::size(adapted)));
    for (auto&& value : adapted)
        out.push_back(static_cast<double>(value));
    return out;
}
} // namespace detail

//! What a braced list is in a data call that takes any range: \c setData({ 1, 2 }, values).
using Doubles = std::vector<double>;

/*!
  The numbers of a QCPNumberRange as a std::vector<double>, read once: the output reserves its whole
  size up front when the range is sized. A std::vector<double> handed over as an rvalue is moved.
*/
template <QCPNumberRange R>
[[nodiscard]] auto toDoubles(R&& r) -> std::vector<double>
{
    if constexpr (std::same_as<R, std::vector<double>>)
        return std::move(r);
    else
        return detail::toContainer<std::vector<double>>(std::as_const(r));
}

namespace detail
{
//! One std::vector<double> per value column, each column read once. Those of an rvalue are moved.
template <QCPColumns C>
[[nodiscard]] auto toColumnsOfDoubles(C&& columns) -> std::vector<std::vector<double>>
{
    if constexpr (std::same_as<C, std::vector<std::vector<double>>>)
        return std::move(columns);
    else
    {
        auto adapted = qcp::columns(std::as_const(columns));
        std::vector<std::vector<double>> copied;
        if constexpr (std::ranges::sized_range<decltype(adapted)>)
            copied.reserve(static_cast<std::size_t>(std::ranges::size(adapted)));
        for (auto&& column : adapted)
            copied.push_back(toDoubles(std::as_const(column)));
        return copied;
    }
}

//! \a columns in one list. A braced list would copy each.
template <std::same_as<std::vector<double>>... Column>
[[nodiscard]] auto listOf(Column... columns) -> std::vector<std::vector<double>>
{
    std::vector<std::vector<double>> list;
    list.reserve(sizeof...(columns));
    (list.push_back(std::move(columns)), ...);
    return list;
}

//! The numbers of a range as doubles in one block: a span of them where they lie when they are,
//! else a copy.
template <QCPNumberRange R>
[[nodiscard]] auto doublesOf(const R& numbers)
{
    if constexpr (std::same_as<decltype(qcp::numbers(numbers)), std::span<const double>>)
        return qcp::numbers(numbers);
    else
        return toDoubles(numbers);
}

//! Whether each column of \a C is one block of doubles that outlives a call given the columns: not
//! a column made while the columns are read, nor one of an object that a hook made.
template <typename C>
concept viewableAsDoubles = !columnsHook<const C&> && std::ranges::forward_range<const C&>
    && (std::is_lvalue_reference_v<std::ranges::range_reference_t<const C&>>
        || std::ranges::borrowed_range<std::ranges::range_reference_t<const C&>>)
    && requires(const std::ranges::range_value_t<const C&>& column) {
           { qcp::numbers(column) } -> std::same_as<std::span<const double>>;
       };

//! doublesOf() for each column.
template <QCPColumns C>
[[nodiscard]] auto columnsOfDoubles(const C& columns)
{
    if constexpr (viewableAsDoubles<C>)
    {
        std::vector<std::span<const double>> views;
        for (const auto& column : columns)
            views.push_back(qcp::numbers(column));
        return views;
    }
    else
        return toColumnsOfDoubles(columns);
}

//! The columns that columnsOfDoubles() gave, as the sources take them.
template <typename Column>
[[nodiscard]] std::vector<std::span<const double>> spansOf(const std::vector<Column>& columns)
{
    return { columns.begin(), columns.end() };
}
} // namespace detail
} // namespace qcp

#endif // QCP_DATA_ADAPTERS_H
