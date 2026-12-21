// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_QUEUE_HPP
#define FREERTOS_MCPP_QUEUE_HPP

#include "freertos/tick_timer.hpp"
#include <type_traits>
#if (__cplusplus >= 201703L) && defined(__has_include)
#if __has_include(<optional>)
#include <optional>
#endif
#endif

struct QueueDefinition;

namespace freertos
{
/// @brief  The common base class of all queues and derivatives; it can only be used through them.
class queue : protected ::StaticQueue_t
{
  public:
    // kernel objects are neither copyable nor movable
    queue(const queue&) = delete;
    queue& operator=(const queue&) = delete;
    queue(queue&&) = delete;
    queue& operator=(queue&&) = delete;

    using size_type = ::UBaseType_t;

    /// @brief  The current occupied size of the queue.
    /// @return The number of elements in the queue
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD size_type size() const;

    /// @brief  The current free size of the queue.
    /// @return The number of free spaces in the queue
    /// @remark Thread context callable
    MCPP_NODISCARD size_type free_space() const;

    /// @brief  The maximum number of elements the queue can hold.
    /// @return The capacity of the queue
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD size_type max_size() const;

    /// @brief  Determines if the queue is currently full.
    /// @return True if the queue is full, false otherwise
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD bool full() const;

    /// @brief  Determines if the queue is currently empty.
    /// @return True if the queue is empty, false otherwise
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD bool empty() const;

    /// @brief  Flushes the queue, resetting it to its initial empty state.
    /// @remark Thread context callable
    void clear();

  protected:
    /// @brief  Destroys the queue, including freeing its dynamically allocated memory.
    /// @remark Thread context callable
    ~queue();

    ::QueueDefinition* handle() const
    {
        return reinterpret_cast<::QueueDefinition*>(const_cast<queue*>(this));
    }

    bool push_front(void* data, tick_timer::duration waittime);
    bool push_back(void* data, tick_timer::duration waittime);
    void replace(void* data);
    bool peek_front(void* data, tick_timer::duration waittime) const;
    bool pop_front(void* data, tick_timer::duration waittime);

    // empty constructor is used by semaphores, since the underlying API create calls differ
    queue() {}

    // used to create message_queue_instance
    queue(size_type size, size_type elem_size, unsigned char* elem_buffer);
};

/// @brief  The typed interface of @ref message_queue_instance, independent of its capacity:
///         use it for references and parameters. It can't be created or destroyed
///         on its own.
/// @tparam T: the element type, copied bytewise, so it must be trivially copyable
template <typename T>
class message_queue : public queue
{
  public:
    using value_type = T;

    static_assert(std::is_trivially_copyable<value_type>::value,
                  "the queue copies elements bytewise, so they must be trivially copyable");

    /// @brief  Size of the elements stored in the queue.
    MCPP_NODISCARD static constexpr size_type elem_size() { return sizeof(value_type); }

    /// @brief  Pushes a new value to the back of the queue, waiting indefinitely
    ///         for the queue to have free space.
    /// @param  value: the new value to copy
    /// @remark Thread context callable
    void push(const value_type& value)
    {
        while (!queue::push_back(data(value), forever))
        {
        }
    }

    /// @brief  Tries to push a new value to the back of the queue, without waiting.
    /// @param  value: the new value to copy
    /// @return true if successful, false if the queue is full
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD bool try_push(const value_type& value)
    {
        return queue::push_back(data(value), tick_timer::duration(0));
    }

    /// @brief  Tries to push a new value to the back of the queue within the given time duration.
    /// @param  value: the new value to copy
    /// @param  rel_time: duration to wait for the queue to have free space
    /// @return true if successful, false if the queue stayed full
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD bool try_push_for(const value_type& value,
                                     const std::chrono::duration<Rep, Period>& rel_time)
    {
        return queue::push_back(data(value), detail::to_tick_duration(rel_time));
    }

    /// @brief  Tries to push a new value to the back of the queue until the given deadline.
    /// @param  value: the new value to copy
    /// @param  abs_time: deadline to wait until the queue has free space
    /// @return true if successful, false if the queue stayed full
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD bool try_push_until(const value_type& value,
                                       const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return try_push_for(value, duration_until(abs_time));
    }

    /// @brief  Pushes a new value to the front of the queue, waiting indefinitely
    ///         for the queue to have free space.
    /// @param  value: the new value to copy
    /// @remark Thread context callable
    void push_front(const value_type& value)
    {
        while (!queue::push_front(data(value), forever))
        {
        }
    }

    /// @brief  Tries to push a new value to the front of the queue, without waiting.
    /// @param  value: the new value to copy
    /// @return true if successful, false if the queue is full
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD bool try_push_front(const value_type& value)
    {
        return queue::push_front(data(value), tick_timer::duration(0));
    }

    /// @brief  Tries to push a new value to the front of the queue within the given time duration.
    /// @param  value: the new value to copy
    /// @param  rel_time: duration to wait for the queue to have free space
    /// @return true if successful, false if the queue stayed full
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD bool try_push_front_for(const value_type& value,
                                           const std::chrono::duration<Rep, Period>& rel_time)
    {
        return queue::push_front(data(value), detail::to_tick_duration(rel_time));
    }

    /// @brief  Tries to push a new value to the front of the queue until the given deadline.
    /// @param  value: the new value to copy
    /// @param  abs_time: deadline to wait until the queue has free space
    /// @return true if successful, false if the queue stayed full
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD bool
    try_push_front_until(const value_type& value,
                         const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return try_push_front_for(value, duration_until(abs_time));
    }

    /// @brief  Removes the front value of the queue, waiting indefinitely
    ///         for the queue to have an element.
    /// @return The removed value
    /// @remark Thread context callable
    value_type pop()
    {
        static_assert(std::is_default_constructible<value_type>::value,
                      "pop() needs a default constructible element type, use try_pop(T&)");
        value_type value;
        while (!queue::pop_front(&value, forever))
        {
        }
        return value;
    }

    /// @brief  Tries to remove the front value of the queue, without waiting.
    /// @param  value: the destination to copy the removed value to
    /// @return true if successful, false if the queue is empty
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD bool try_pop(value_type& value)
    {
        return queue::pop_front(&value, tick_timer::duration(0));
    }

    /// @brief  Tries to remove the front value of the queue within the given time duration.
    /// @param  value: the destination to copy the removed value to
    /// @param  rel_time: duration to wait for the queue to have an element
    /// @return true if successful, false if the queue stayed empty
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD bool try_pop_for(value_type& value,
                                    const std::chrono::duration<Rep, Period>& rel_time)
    {
        return queue::pop_front(&value, detail::to_tick_duration(rel_time));
    }

    /// @brief  Tries to remove the front value of the queue until the given deadline.
    /// @param  value: the destination to copy the removed value to
    /// @param  abs_time: deadline to wait until the queue has an element
    /// @return true if successful, false if the queue stayed empty
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD bool try_pop_until(value_type& value,
                                      const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return try_pop_for(value, duration_until(abs_time));
    }

    /// @brief  Tries to copy the front value of the queue without removing it, without waiting.
    /// @param  value: the destination to copy the front value to
    /// @return true if successful, false if the queue is empty
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD bool try_peek(value_type& value) const
    {
        return queue::peek_front(&value, tick_timer::duration(0));
    }

    /// @brief  Tries to copy the front value of the queue without removing it,
    ///         within the given time duration.
    /// @param  value: the destination to copy the front value to
    /// @param  rel_time: duration to wait for the queue to have an element
    /// @return true if successful, false if the queue stayed empty
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD bool try_peek_for(value_type& value,
                                     const std::chrono::duration<Rep, Period>& rel_time) const
    {
        return queue::peek_front(&value, detail::to_tick_duration(rel_time));
    }

    /// @brief  Tries to copy the front value of the queue without removing it,
    ///         until the given deadline.
    /// @param  value: the destination to copy the front value to
    /// @param  abs_time: deadline to wait until the queue has an element
    /// @return true if successful, false if the queue stayed empty
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD bool
    try_peek_until(value_type& value,
                   const std::chrono::time_point<Clock, Duration>& abs_time) const
    {
        return try_peek_for(value, duration_until(abs_time));
    }

#ifdef __cpp_lib_optional

    /// @brief  Tries to remove the front value of the queue, without waiting.
    /// @return The removed value, or no value if the queue is empty
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD std::optional<value_type> try_pop()
    {
        value_type value;
        return try_pop(value) ? std::optional<value_type>(value) : std::nullopt;
    }

    /// @brief  Tries to remove the front value of the queue within the given time duration.
    /// @param  rel_time: duration to wait for the queue to have an element
    /// @return The removed value, or no value if the queue stayed empty
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD std::optional<value_type>
    try_pop_for(const std::chrono::duration<Rep, Period>& rel_time)
    {
        value_type value;
        return try_pop_for(value, rel_time) ? std::optional<value_type>(value) : std::nullopt;
    }

    /// @brief  Tries to remove the front value of the queue until the given deadline.
    /// @param  abs_time: deadline to wait until the queue has an element
    /// @return The removed value, or no value if the queue stayed empty
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD std::optional<value_type>
    try_pop_until(const std::chrono::time_point<Clock, Duration>& abs_time)
    {
        return try_pop_for(duration_until(abs_time));
    }

    /// @brief  Tries to copy the front value of the queue without removing it, without waiting.
    /// @return The front value, or no value if the queue is empty
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD std::optional<value_type> try_peek() const
    {
        value_type value;
        return try_peek(value) ? std::optional<value_type>(value) : std::nullopt;
    }

    /// @brief  Tries to copy the front value of the queue without removing it,
    ///         within the given time duration.
    /// @param  rel_time: duration to wait for the queue to have an element
    /// @return The front value, or no value if the queue stayed empty
    /// @remark Thread context callable
    template <class Rep, class Period>
    MCPP_NODISCARD std::optional<value_type>
    try_peek_for(const std::chrono::duration<Rep, Period>& rel_time) const
    {
        value_type value;
        return try_peek_for(value, rel_time) ? std::optional<value_type>(value) : std::nullopt;
    }

    /// @brief  Tries to copy the front value of the queue without removing it,
    ///         until the given deadline.
    /// @param  abs_time: deadline to wait until the queue has an element
    /// @return The front value, or no value if the queue stayed empty
    /// @remark Thread context callable
    template <class Clock, class Duration>
    MCPP_NODISCARD std::optional<value_type>
    try_peek_until(const std::chrono::time_point<Clock, Duration>& abs_time) const
    {
        return try_peek_for(duration_until(abs_time));
    }

#endif // __cpp_lib_optional

    /// @deprecated Use @ref try_push_front, @ref try_push_front_for or @ref push_front.
    ///         The single-argument push_front() now waits indefinitely.
    /// @brief  Pushes a new value to the front of the queue.
    /// @param  value: the new value to copy
    /// @param  waittime: duration to wait for the queue to have free space
    /// @return true if successful, false if the queue is full
    /// @remark Thread and ISR context callable (ISR only with no wait time)
    [[deprecated("use try_push_front_for")]] MCPP_NODISCARD bool
    push_front(const value_type& value, tick_timer::duration waittime)
    {
        return queue::push_front(data(value), waittime);
    }

    /// @deprecated Use @ref try_push, @ref try_push_for or @ref push.
    /// @brief  Pushes a new value to the back of the queue.
    /// @param  value: the new value to copy
    /// @param  waittime: duration to wait for the queue to have free space
    /// @return true if successful, false if the queue is full
    /// @remark Thread and ISR context callable (ISR only with no wait time)
    [[deprecated("use try_push or try_push_for")]] MCPP_NODISCARD bool
    push_back(const value_type& value, tick_timer::duration waittime = tick_timer::duration(0))
    {
        return queue::push_back(data(value), waittime);
    }

    /// @deprecated Use @ref try_peek or @ref try_peek_for.
    /// @brief  Copies the front value of the queue without consuming it.
    /// @param  value: the destination pointer to copy to
    /// @param  waittime: duration to wait for the queue to have an available element
    /// @return true if successful, false if the queue is empty
    /// @remark Thread and ISR context callable (ISR only with no wait time)
    [[deprecated("use try_peek or try_peek_for")]] MCPP_NODISCARD bool
    peek_front(value_type* value, tick_timer::duration waittime = tick_timer::duration(0)) const
    {
        return queue::peek_front(value, waittime);
    }

    /// @deprecated Use @ref try_pop, @ref try_pop_for or @ref pop.
    /// @brief  Copies the front value of the queue and removes it from the queue.
    /// @param  value: the destination pointer to copy to
    /// @param  waittime: duration to wait for the queue to have an available element
    /// @return true if successful, false if the queue is empty
    /// @remark Thread and ISR context callable (ISR only with no wait time)
    [[deprecated("use try_pop or try_pop_for")]] MCPP_NODISCARD bool
    pop_front(value_type* value, tick_timer::duration waittime = tick_timer::duration(0))
    {
        return queue::pop_front(value, waittime);
    }

    /// @deprecated Renamed to @ref clear.
    /// @brief  Flushes the queue, resetting it to its initial empty state.
    /// @remark Thread context callable
    [[deprecated("use clear")]] void reset() { clear(); }

    /// @deprecated Renamed to @ref free_space.
    /// @brief  The current free size of the queue.
    /// @return The number of free spaces in the queue
    /// @remark Thread context callable
    [[deprecated("use free_space")]] MCPP_NODISCARD size_type available() const
    {
        return free_space();
    }

  protected:
    message_queue(size_type size, size_type elem_size, unsigned char* elem_buffer)
        : queue(size, elem_size, elem_buffer)
    {}

    // only destroyed through message_queue_instance
    ~message_queue() = default;

  private:
    static void* data(const value_type& value) { return const_cast<value_type*>(&value); }
};

/// @brief  A thread/ISR-safe queue of messages: it stores bytewise copies (via memcpy)
///         of the pushed elements, which therefore must be trivially copyable.
///         It owns the storage of @p MAX_SIZE elements; refer to it through
///         @ref message_queue when the capacity doesn't matter.
/// @tparam T: the element type
/// @tparam MAX_SIZE: the capacity of the queue
template <typename T, const queue::size_type MAX_SIZE>
class message_queue_instance final : public message_queue<T>
{
  public:
    using value_type = T;
    using size_type = queue::size_type;

    /// @brief  Maximum size of the queue.
    MCPP_NODISCARD static constexpr size_type max_size() { return MAX_SIZE; }

    /// @brief  Replaces the current queue element value to a new one,
    ///         or pushes it if the queue is empty.
    ///         Only available for single length queues (mailboxes).
    /// @param  value: the new value to copy
    /// @remark Thread and ISR context callable
    template <const queue::size_type SIZE = MAX_SIZE>
    typename std::enable_if<SIZE == 1>::type replace(const value_type& value)
    {
        queue::replace(const_cast<value_type*>(&value));
    }

    /// @brief  Constructs a message queue statically.
    message_queue_instance()
        : message_queue<value_type>(max_size(), sizeof(value_type), elem_buffer_)
    {}

  private:
    unsigned char elem_buffer_[max_size() * sizeof(value_type)];
};

/// @deprecated Renamed to @ref message_queue.
template <typename T>
using imessage_queue [[deprecated("renamed to message_queue")]] = message_queue<T>;

/// @deprecated Renamed to @ref message_queue.
template <typename T>
using ishallow_copy_queue [[deprecated("renamed to message_queue")]] = message_queue<T>;

/// @deprecated Renamed to @ref message_queue_instance.
template <typename T, const queue::size_type MAX_SIZE>
using shallow_copy_queue [[deprecated("renamed to message_queue_instance")]] =
    message_queue_instance<T, MAX_SIZE>;
} // namespace freertos

#endif // FREERTOS_MCPP_QUEUE_HPP
