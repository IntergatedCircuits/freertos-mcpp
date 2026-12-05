// SPDX-License-Identifier: MIT
#ifndef FREERTOS_MCPP_QUEUE_HPP
#define FREERTOS_MCPP_QUEUE_HPP

#include "freertos/tick_timer.hpp"
#include <type_traits>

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
    /// @return The number of available spaces in the queue
    /// @remark Thread context callable
    MCPP_NODISCARD size_type available() const;

    /// @brief  Determines if the queue is currently full.
    /// @return True if the queue is full, false otherwise
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD bool full() const;

    /// @brief  Determines if the queue is currently empty.
    /// @return True if the queue is empty, false otherwise
    /// @remark Thread and ISR context callable
    MCPP_NODISCARD bool empty() const;

    /// @brief  Flushes the queue, resetting it to it's initial empty state.
    /// @remark Thread context callable
    void reset();

  protected:
    /// @brief  Destroys the queue, including freeing its dynamically allocated memory.
    /// @remark Thread context callable
    ~queue();

    inline ::QueueDefinition* handle() const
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

    // used to create message_queue
    queue(size_type size, size_type elem_size, unsigned char* elem_buffer);
};

template <typename T>
class imessage_queue : public queue
{
  public:
    using value_type = T;

    static_assert(std::is_trivially_copyable<value_type>::value,
                  "the queue copies elements bytewise, so they must be trivially copyable");

    /// @brief  Size of the elements stored in the queue.
    MCPP_NODISCARD static constexpr size_type elem_size() { return sizeof(value_type); }

    /// @brief  Pushes a new value to the front of the queue.
    /// @param  value: the new value to copy
    /// @param  waittime: duration to wait for the queue to have available space
    /// @return true if successful, false if the queue is full
    /// @remark Thread and ISR context callable (ISR only with no waittime)
    MCPP_NODISCARD bool push_front(const value_type& value,
                    tick_timer::duration waittime = tick_timer::duration(0))
    {
        return queue::push_front(reinterpret_cast<void*>(const_cast<value_type*>(&value)),
                                 waittime);
    }

    /// @brief  Pushes a new value to the back of the queue.
    /// @param  value: the new value to copy
    /// @param  waittime: duration to wait for the queue to have available space
    /// @return true if successful, false if the queue is full
    /// @remark Thread and ISR context callable (ISR only with no waittime)
    MCPP_NODISCARD bool push_back(const value_type& value, tick_timer::duration waittime = tick_timer::duration(0))
    {
        return queue::push_back(reinterpret_cast<void*>(const_cast<value_type*>(&value)), waittime);
    }

    /// @brief  Copies the front value of the queue without consuming it.
    /// @param  value: the destination pointer to copy to
    /// @param  waittime: duration to wait for the queue to have an available element
    /// @return true if successful, false if the queue is empty
    /// @remark Thread and ISR context callable (ISR only with no waittime)
    MCPP_NODISCARD bool peek_front(value_type* value,
                    tick_timer::duration waittime = tick_timer::duration(0)) const
    {
        return queue::peek_front(reinterpret_cast<void*>(value), waittime);
    }

    /// @brief  Copies the front value of the queue and removes it from the queue.
    /// @param  value: the destination pointer to copy to
    /// @param  waittime: duration to wait for the queue to have an available element
    /// @return true if successful, false if the queue is empty
    /// @remark Thread and ISR context callable (ISR only with no waittime)
    MCPP_NODISCARD bool pop_front(value_type* value, tick_timer::duration waittime = tick_timer::duration(0))
    {
        return queue::pop_front(reinterpret_cast<void*>(value), waittime);
    }

  protected:
    imessage_queue(size_type size, size_type elem_size, unsigned char* elem_buffer)
        : queue(size, elem_size, elem_buffer)
    {}
};

/// @brief  A thread/ISR-safe queue of messages: it stores bytewise copies (via memcpy)
///         of the pushed elements, which therefore must be trivially copyable.
template <typename T, const queue::size_type MAX_SIZE>
class message_queue : public imessage_queue<T>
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
        queue::replace(reinterpret_cast<void*>(const_cast<value_type*>(&value)));
    }

    /// @brief  Constructs a message queue statically.
    message_queue() : imessage_queue<value_type>(max_size(), sizeof(value_type), elem_buffer_) {}

  private:
    unsigned char elem_buffer_[max_size() * sizeof(value_type)];
};

/// @deprecated Renamed to @ref imessage_queue.
template <typename T>
using ishallow_copy_queue [[deprecated("renamed to imessage_queue")]] = imessage_queue<T>;

/// @deprecated Renamed to @ref message_queue.
template <typename T, const queue::size_type MAX_SIZE>
using shallow_copy_queue [[deprecated("renamed to message_queue")]] = message_queue<T, MAX_SIZE>;
} // namespace freertos

#endif // FREERTOS_MCPP_QUEUE_HPP
