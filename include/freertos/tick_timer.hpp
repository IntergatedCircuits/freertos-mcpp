// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_TICK_TIMER_HPP
#define FREERTOS_MCPP_TICK_TIMER_HPP

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ratio>
#include <type_traits>
#include "freertos/stdlib.hpp"
#if ESP_PLATFORM
#include <freertos/FreeRTOS.h>
#else
#include <FreeRTOS.h>
#endif

namespace freertos
{
namespace detail
{
constexpr ::TickType_t infinite_delay = portMAX_DELAY;
constexpr ::TickType_t tick_rate_Hz = configTICK_RATE_HZ;
} // namespace detail

/// @brief  A @ref TrivialClock class that wraps the FreeRTOS tick timer.
/// @note   The tick count wraps around (after about 49.7 days with a 32-bit tick at 1 kHz).
///         Deadlines given to the _until APIs are compared with a wrap-safe signed difference,
///         so they must lie within half of the tick range from the current time.
class tick_timer
{
  public:
    using rep = ::TickType_t;
    using period = std::ratio<1, detail::tick_rate_Hz>;
    using duration = std::chrono::duration<rep, period>;
    using time_point = std::chrono::time_point<tick_timer>;
    static constexpr bool is_steady = true;

    /// @brief  Wraps the current OS tick count into a clock time point.
    /// @return The current tick count as time_point
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD static time_point now();
};

/// @brief  Dedicated @ref tick_timer::duration expression that ensures
///         infinite wait time on an operation
constexpr tick_timer::duration forever{detail::infinite_delay};

/// @deprecated Renamed to @ref forever, as some C libraries' @c <math.h> declares
///             an @c infinity() function, which makes it ambiguous after
///             @c using @c namespace @c freertos.
[[deprecated("renamed to forever")]] constexpr tick_timer::duration infinity = forever;

namespace detail
{
/// @brief  The longest finite wait time, in ticks.
constexpr tick_timer::rep max_finite_ticks = detail::infinite_delay - 1;

/// @brief  Converts a positive duration to ticks, rounding up and saturating
///         at @ref max_finite_ticks. Selected when the duration's unit is not longer
///         than a tick, so the conversion divides and cannot overflow.
template <class Rep, class Period>
constexpr tick_timer::rep ceil_ticks(const std::chrono::duration<Rep, Period>& rel_time,
                                     std::false_type /*coarser_than_tick*/)
{
    auto ticks = std::chrono::duration_cast<tick_timer::duration>(rel_time);
    if (ticks < rel_time)
    {
        ticks = ticks + tick_timer::duration(1);
    }
    return (ticks.count() > max_finite_ticks) ? max_finite_ticks : ticks.count();
}

/// @brief  Converts a positive duration to ticks, rounding up and saturating
///         at @ref max_finite_ticks. Selected when the duration's unit is longer than a tick,
///         so the limit is checked in the duration's own unit before multiplying.
template <class Rep, class Period>
constexpr tick_timer::rep ceil_ticks(const std::chrono::duration<Rep, Period>& rel_time,
                                     std::true_type /*coarser_than_tick*/)
{
    using wide_rep = typename std::common_type<Rep, tick_timer::rep>::type;
    using wide_duration = std::chrono::duration<wide_rep, Period>;
    const auto limit =
        std::chrono::duration_cast<wide_duration>(tick_timer::duration(max_finite_ticks));
    if (static_cast<wide_rep>(rel_time.count()) > limit.count())
    {
        return max_finite_ticks;
    }
    auto ticks = std::chrono::duration_cast<tick_timer::duration>(rel_time);
    if (ticks < rel_time)
    {
        ticks = ticks + tick_timer::duration(1);
    }
    return (ticks.count() > max_finite_ticks) ? max_finite_ticks : ticks.count();
}
} // namespace detail

/// @brief  Converts a duration to the underlying tick count.
///         The result is rounded up, so a wait lasts at least the given duration,
///         and it is saturated below @ref forever, so a finite duration never
///         turns into an infinite wait. Negative durations convert to 0.
/// @param  rel_time: time duration
/// @return Tick count
template <class Rep, class Period>
MCPP_NODISCARD constexpr tick_timer::rep to_ticks(const std::chrono::duration<Rep, Period>& rel_time)
{
    using coarser_than_tick =
        std::integral_constant<bool, std::ratio_greater<Period, tick_timer::period>::value>;
    return (rel_time <= std::chrono::duration<Rep, Period>::zero())
               ? 0
               : detail::ceil_ticks(rel_time, coarser_than_tick());
}

/// @brief  Converts a @ref tick_timer::duration to the underlying tick count.
///         This is the only conversion that yields an infinite wait, for @ref forever.
/// @param  rel_time: time duration in ticks
/// @return Tick count
MCPP_NODISCARD constexpr tick_timer::rep to_ticks(const tick_timer::duration& rel_time)
{
    return rel_time.count();
}

/// @brief  Converts @ref tick_timer::time_point to the underlying tick count.
/// @param  time: time point from the start of the tick_timer
/// @return Tick count
MCPP_NODISCARD constexpr tick_timer::rep to_ticks(const tick_timer::time_point& time)
{
    return to_ticks(time.time_since_epoch());
}

namespace detail
{
/// @brief  Converts a duration to @ref tick_timer::duration, the same way as @ref to_ticks.
template <class Rep, class Period>
constexpr tick_timer::duration to_tick_duration(const std::chrono::duration<Rep, Period>& rel_time)
{
    return tick_timer::duration(to_ticks(rel_time));
}
} // namespace detail

/// @brief  Calculates the remaining time until a deadline.
/// @param  abs_time: the deadline
/// @return The remaining time, or zero if the deadline has passed
template <class Clock, class Duration>
MCPP_NODISCARD inline auto duration_until(const std::chrono::time_point<Clock, Duration>& abs_time)
{
    const auto now = Clock::now();
    using result_type = decltype(abs_time - now);
    return (abs_time > now) ? result_type(abs_time - now) : result_type::zero();
}

/// @brief  Calculates the remaining time until a @ref tick_timer deadline.
///         The tick counter wraps around, so the deadline is compared with a signed
///         difference: it must lie within half of the tick range from the current time.
/// @param  abs_time: the deadline
/// @return The remaining time, or zero if the deadline has passed
template <class Duration>
MCPP_NODISCARD inline tick_timer::duration
duration_until(const std::chrono::time_point<tick_timer, Duration>& abs_time)
{
    using signed_rep = typename std::make_signed<tick_timer::rep>::type;
    using wide_rep = typename std::common_type<typename Duration::rep, tick_timer::rep>::type;
    using wide_ticks = std::chrono::duration<wide_rep, tick_timer::period>;

    // round the deadline up to a tick, then truncate it to the tick counter's width
    auto deadline = std::chrono::duration_cast<wide_ticks>(abs_time.time_since_epoch());
    if (deadline < abs_time.time_since_epoch())
    {
        deadline = deadline + wide_ticks(1);
    }
    const auto diff = static_cast<signed_rep>(
        static_cast<tick_timer::rep>(static_cast<tick_timer::rep>(deadline.count()) -
                                     tick_timer::now().time_since_epoch().count()));
    return (diff > 0) ? tick_timer::duration(static_cast<tick_timer::rep>(diff))
                      : tick_timer::duration::zero();
}
} // namespace freertos

#endif // FREERTOS_MCPP_TICK_TIMER_HPP
