// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_STDLIB_HPP
#define FREERTOS_MCPP_STDLIB_HPP

#include <cstring>
#include <mutex>
#include <type_traits>
#if __has_include(<bit>)
#include <bit>
#endif

/// @brief  Marks a query or try function, whose result must be used (C++17 and later).
///         Cast the result to void where it is ignored on purpose.
#if (__cplusplus >= 201703L) && defined(__has_cpp_attribute)
#if __has_cpp_attribute(nodiscard)
#define MCPP_NODISCARD [[nodiscard]]
#endif
#endif
#ifndef MCPP_NODISCARD
#define MCPP_NODISCARD
#endif

namespace freertos
{
template <typename _Mutex>
using lock_guard = std::lock_guard<_Mutex>;

template <typename _Mutex>
using unique_lock = std::unique_lock<_Mutex>;

enum class cv_status
{
    no_timeout,
    timeout
};

template <typename To, typename From>
#ifdef __cpp_lib_bit_cast
constexpr To bit_cast(const From& src)
{
    return std::bit_cast<To>(src);
}
#else
// https://en.cppreference.com/w/cpp/numeric/bit_cast.html
typename std::enable_if<sizeof(To) == sizeof(From) && std::is_trivially_copyable<From>::value &&
                            std::is_trivially_copyable<To>::value,
                        To>::type bit_cast(const From& src) noexcept
{
    static_assert(std::is_trivially_constructible<To>::value,
                  "This implementation additionally requires "
                  "destination type to be trivially constructible");

    To dst;
    std::memcpy(&dst, &src, sizeof(To));
    return dst;
}
#endif

/// @brief  Tag type that binds a member function to a call at compile time,
///         so it can be invoked through a plain function pointer
///         (a thread entry point or a pending call) without converting
///         the pointer-to-member-function.
/// @tparam MemberFunction: the type of the pointer-to-member-function
/// @tparam F: the member function to bind
/// @example (C++14)  member_function<decltype(&foo::run), &foo::run>{}
/// @example (C++17)  member<&foo::run>
template <typename MemberFunction, MemberFunction F>
struct member_function
{};

#if defined(__cpp_nontype_template_parameter_auto) &&                                              \
    (__cpp_nontype_template_parameter_auto >= 201606L)
/// @brief  Shorthand for @ref member_function.
template <auto F>
constexpr member_function<decltype(F), F> member{};
#endif

namespace detail
{
/// @brief  Prevents template argument deduction from a function parameter.
template <typename T>
struct non_deduced
{
    using type = T;
};
} // namespace detail

} // namespace freertos

#endif // FREERTOS_MCPP_STDLIB_HPP
