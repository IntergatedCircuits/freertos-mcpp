// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_PEND_CALL_HPP
#define FREERTOS_MCPP_PEND_CALL_HPP

#include "freertos/stdlib.hpp"
#include "freertos/tick_timer.hpp"

namespace freertos
{
#if (configUSE_TIMERS == 1)

using pend_function_2 = void (*)(void*, std::uint32_t);

namespace detail
{
/// @brief  Pending call entry point that calls a member function on the object
///         passed as the first argument, with the second argument.
template <class T, typename A, void (T::*F)(A)>
void pend_member_entry_1(void* obj, std::uint32_t arg)
{
    (static_cast<T*>(obj)->*F)(bit_cast<A>(arg));
}

/// @brief  Pending call entry point that calls a member function on the object
///         passed as the first argument.
template <class T, void (T::*F)()>
void pend_member_entry_0(void* obj, std::uint32_t)
{
    (static_cast<T*>(obj)->*F)();
}
} // namespace detail

/// @brief  Schedules a single function call to be executed in the timer service thread.
/// @param  func:      the function to execute in the timer service thread context
/// @param  arg1:      opaque parameter to pass to the function
/// @param  arg2:      opaque parameter to pass to the function
/// @param  waittime:  duration to wait for the timer queue to accept this request
/// @return true if the request is accepted, false if the timer queue is full
MCPP_NODISCARD bool pend_call(pend_function_2 func, void* arg1, std::uint32_t arg2,
                              tick_timer::duration waittime = tick_timer::duration(0));

template <typename T1, typename T2>
MCPP_NODISCARD inline
    typename std::enable_if<sizeof(T1) == sizeof(void*) && sizeof(T2) == sizeof(std::uint32_t),
                            bool>::type
    pend_call(void (*func)(T1, T2), T1 arg1, T2 arg2,
              tick_timer::duration waittime = tick_timer::duration(0))
{
    const auto pend_caller =
        static_cast<bool (*)(pend_function_2, void*, std::uint32_t, tick_timer::duration)>(
            &pend_call);
    return pend_caller(bit_cast<pend_function_2>(func), bit_cast<void*>(arg1),
                       bit_cast<std::uint32_t>(arg2), waittime);
}

/// @brief  Schedules a single member function call to be executed in the timer service thread.
/// @param  obj:       the object whose member function is called
/// @param  (unnamed): the member function, e.g. @c member<&T::f> (C++17) or
///                    @c member_function<decltype(&T::f), &T::f>{} (C++14)
/// @param  arg:       parameter to pass to the member function
/// @param  waittime:  duration to wait for the timer queue to accept this request
/// @return true if the request is accepted, false if the timer queue is full
template <class T, typename A, void (T::*F)(A)>
MCPP_NODISCARD inline typename std::enable_if<sizeof(A) == sizeof(std::uint32_t), bool>::type
pend_call(typename detail::non_deduced<T>::type& obj, member_function<void (T::*)(A), F>,
          typename detail::non_deduced<A>::type arg,
          tick_timer::duration waittime = tick_timer::duration(0))
{
    const auto pend_caller =
        static_cast<bool (*)(pend_function_2, void*, std::uint32_t, tick_timer::duration)>(
            &pend_call);
    return pend_caller(&detail::pend_member_entry_1<T, A, F>, static_cast<void*>(&obj),
                       bit_cast<std::uint32_t>(arg), waittime);
}

using pend_function_1 = void (*)(std::uint32_t);

/// @brief  Schedules a single function call to be executed in the timer service thread.
/// @param  func:      the function to execute in the timer service thread context
/// @param  arg1:      opaque parameter to pass to the function
/// @param  waittime:  duration to wait for the timer queue to accept this request
/// @return true if the request is accepted, false if the timer queue is full
MCPP_NODISCARD bool pend_call(pend_function_1 func, std::uint32_t arg1,
                              tick_timer::duration waittime = tick_timer::duration(0));

template <typename T1>
MCPP_NODISCARD inline typename std::enable_if<sizeof(T1) == sizeof(std::uint32_t), bool>::type
pend_call(void (*func)(T1), T1 arg1, tick_timer::duration waittime = tick_timer::duration(0))
{
    const auto pend_caller =
        static_cast<bool (*)(pend_function_1, std::uint32_t, tick_timer::duration)>(&pend_call);
    return pend_caller(bit_cast<pend_function_1>(func), bit_cast<std::uint32_t>(arg1), waittime);
}

/// @brief  Schedules a single member function call to be executed in the timer service thread.
/// @param  obj:       the object whose member function is called
/// @param  (unnamed): the member function, e.g. @c member<&T::f> (C++17) or
///                    @c member_function<decltype(&T::f), &T::f>{} (C++14)
/// @param  waittime:  duration to wait for the timer queue to accept this request
/// @return true if the request is accepted, false if the timer queue is full
template <class T, void (T::*F)()>
MCPP_NODISCARD inline bool pend_call(typename detail::non_deduced<T>::type& obj,
                                     member_function<void (T::*)(), F>,
                                     tick_timer::duration waittime = tick_timer::duration(0))
{
    const auto pend_caller =
        static_cast<bool (*)(pend_function_2, void*, std::uint32_t, tick_timer::duration)>(
            &pend_call);
    return pend_caller(&detail::pend_member_entry_0<T, F>, static_cast<void*>(&obj), 0, waittime);
}

using pend_function_0 = void (*)();

/// @brief  Schedules a single function call to be executed in the timer service thread.
/// @param  func:      the function to execute in the timer service thread context
/// @param  waittime:  duration to wait for the timer queue to accept this request
/// @return true if the request is accepted, false if the timer queue is full
MCPP_NODISCARD bool pend_call(pend_function_0 func,
                              tick_timer::duration waittime = tick_timer::duration(0));

#endif // (configUSE_TIMERS == 1)
} // namespace freertos

#endif // FREERTOS_MCPP_PEND_CALL_HPP
