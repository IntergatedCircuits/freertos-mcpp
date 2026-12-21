// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_EVENT_GROUP_HPP
#define FREERTOS_MCPP_EVENT_GROUP_HPP

#include "freertos/tick_timer.hpp"
#if ESP_PLATFORM
#include <freertos/event_groups.h>
#else
#include <event_groups.h>
#endif

namespace freertos
{
/// @brief  Thin type wrapper for condition flag value type.
class events final
{
  public:
    using value_type = ::EventBits_t;

    constexpr explicit events() : value_(0) {}
    constexpr explicit events(value_type value) : value_(value) {}
    MCPP_NODISCARD constexpr value_type value() const { return value_; }

    /// @brief  True if any flag is set.
    constexpr explicit operator bool() const { return value_ != 0; }

    MCPP_NODISCARD constexpr events operator&(events other) const
    {
        return events(value_ & other.value_);
    }
    MCPP_NODISCARD constexpr events operator|(events other) const
    {
        return events(value_ | other.value_);
    }
    MCPP_NODISCARD constexpr events operator^(events other) const
    {
        return events(value_ ^ other.value_);
    }
    /// @brief  The complement within the user flags (see @ref max).
    MCPP_NODISCARD constexpr events operator~() const { return events(~value_ & max().value_); }
    events& operator&=(events other)
    {
        value_ &= other.value_;
        return *this;
    }
    events& operator|=(events other)
    {
        value_ |= other.value_;
        return *this;
    }
    events& operator^=(events other)
    {
        value_ ^= other.value_;
        return *this;
    }

    friend constexpr bool operator==(events a, events b) { return a.value_ == b.value_; }
    friend constexpr bool operator!=(events a, events b) { return a.value_ != b.value_; }

    static constexpr events max()
    {
        // the highest byte is reserved for OS flags
        return events((value_type(1) << ((sizeof(value_type) - 1) * 8)) - 1);
    }
    static constexpr events min() { return events(); }

    /// @brief  The value returned by blocking function calls when the wait time expired
    ///         without any relevant flags being set.
    static constexpr events timeout() { return events(); }

  private:
    value_type value_;
};

/// @brief  This class is a lightweight condition variable, allows threads to block
///         until a combination of flags has been set. The key difference to @ref condition_variable
///         is that here the waiting side chooses the wait strategy:
///          1. whether to wait for a combination of flags (all) or one of many (any)
///          2. whether to consume the flag when receiving it (default) or not (shared)
class event_group final : private ::StaticEventGroup_t
{
  public:
    // kernel objects are neither copyable nor movable
    event_group(const event_group&) = delete;
    event_group& operator=(const event_group&) = delete;
    event_group(event_group&&) = delete;
    event_group& operator=(event_group&&) = delete;

    /// @brief  Constructs a event_group statically.
    /// @remark Thread context callable
    event_group();

    /// @brief  Destroys the event_group, including freeing its dynamically allocated memory.
    /// @remark Thread context callable
    ~event_group();

    /// @brief  Reads the current flags status.
    /// @return The currently active flags
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD events get() const;

    /// @brief  Sets the provided flags in the condition.
    /// @param  flags: the flags to activate
    /// @return true if the flags are set, or in ISR context, if the request is queued;
    ///         false if the timer service queue is full
    /// @note   In ISR context, the operation is deferred to the timer service thread,
    ///         so it takes effect asynchronously (requires configUSE_TIMERS).
    /// @remark Thread and ISR context callable
    bool set(events flags);

    /// @brief  Removes the provided flags from the condition.
    /// @param  flags: the flags to deactivate
    /// @return true if the flags are cleared, or in ISR context, if the request is queued;
    ///         false if the timer service queue is full
    /// @note   In ISR context, the operation is deferred to the timer service thread,
    ///         so it takes effect asynchronously (requires configUSE_TIMERS).
    /// @remark Thread and ISR context callable
    bool clear(events flags);

    /// @brief  Blocks the current thread until any of the provided flags is raised.
    ///         When a flag unblocks the thread, it will be cleared.
    /// @param  flags: selection of flags to wait on
    /// @param  rel_time: duration to wait for the activation
    /// @return the raised flag(s) that caused the activation, or 0 if timed out
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD events wait_any_for(events flags,
                                       const std::chrono::duration<Rep, Period>& rel_time)
    {
        return wait(flags, detail::to_tick_duration(rel_time), true, false);
    }

    /// @brief  Blocks the current thread until any of the provided flags is raised.
    ///         When a flag unblocks the thread, it will be cleared.
    /// @param  flags: selection of flags to wait on
    /// @param  abs_time: deadline to wait for the activation
    /// @return the raised flag(s) that caused the activation, or 0 if timed out
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD events wait_any_until(events flags,
                                         const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return wait_any_for(flags, duration_until(abs_time));
    }

    /// @brief  Blocks the current thread until all of the provided flags are raised.
    ///         When the thread is unblocked, the required flags will be cleared.
    /// @param  flags: combination of flags to wait on
    /// @param  rel_time: duration to wait for the activation
    /// @return the raised flag(s) that caused the activation, or 0 if timed out
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD events wait_all_for(events flags,
                                       const std::chrono::duration<Rep, Period>& rel_time)
    {
        return wait(flags, detail::to_tick_duration(rel_time), true, true);
    }

    /// @brief  Blocks the current thread until all of the provided flags are raised.
    ///         When the thread is unblocked, the required flags will be cleared.
    /// @param  flags: combination of flags to wait on
    /// @param  abs_time: deadline to wait for the activation
    /// @return the raised flag(s) that caused the activation, or 0 if timed out
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD events wait_all_until(events flags,
                                         const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return wait_all_for(flags, duration_until(abs_time));
    }

    /// @brief  Blocks the current thread until any of the provided flags is raised.
    ///         Doesn't modify the flags upon activation.
    /// @param  flags: selection of flags to wait on
    /// @param  rel_time: duration to wait for the activation
    /// @return the raised flag(s) that caused the activation, or 0 if timed out
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD events shared_wait_any_for(events flags,
                                              const std::chrono::duration<Rep, Period>& rel_time)
    {
        return wait(flags, detail::to_tick_duration(rel_time), false, false);
    }

    /// @brief  Blocks the current thread until any of the provided flags is raised.
    ///         Doesn't modify the flags upon activation.
    /// @param  flags: selection of flags to wait on
    /// @param  abs_time: deadline to wait for the activation
    /// @return the raised flag(s) that caused the activation, or 0 if timed out
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD events
    shared_wait_any_until(events flags, const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return shared_wait_any_for(flags, duration_until(abs_time));
    }

    /// @brief  Blocks the current thread until all of the provided flags are raised.
    ///         Doesn't modify the flags upon activation.
    /// @param  flags: combination of flags to wait on
    /// @param  rel_time: duration to wait for the activation
    /// @return the raised flag(s) that caused the activation, or 0 if timed out
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD events shared_wait_all_for(events flags,
                                              const std::chrono::duration<Rep, Period>& rel_time)
    {
        return wait(flags, detail::to_tick_duration(rel_time), false, true);
    }

    /// @brief  Blocks the current thread until all of the provided flags are raised.
    ///         Doesn't modify the flags upon activation.
    /// @param  flags: combination of flags to wait on
    /// @param  abs_time: deadline to wait for the activation
    /// @return the raised flag(s) that caused the activation, or 0 if timed out
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD events
    shared_wait_all_until(events flags, const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return shared_wait_all_for(flags, duration_until(abs_time));
    }

  protected:
    ::EventGroupDef_t* handle() const
    {
        return reinterpret_cast<::EventGroupDef_t*>(const_cast<event_group*>(this));
    }

    events wait(events flags, const tick_timer::duration& rel_time, bool exclusive, bool match_all);
};
} // namespace freertos

#endif // FREERTOS_MCPP_EVENT_GROUP_HPP
