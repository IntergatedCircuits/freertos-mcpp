// SPDX-License-Identifier: MIT
// Compile-time test: uses every public class, method and template overload of the library.
// Library templates are only compiled when they are used, so this file is what makes
// the build check meaningful. Nothing here is ever called.
#include "freertos/condition_variable.hpp"
#include "freertos/cpu.hpp"
#include "freertos/event_group.hpp"
#include "freertos/mutex.hpp"
#include "freertos/pend_call.hpp"
#include "freertos/queue.hpp"
#include "freertos/scheduler.hpp"
#include "freertos/semaphore.hpp"
#include "freertos/stdlib.hpp"
#include "freertos/thread.hpp"
#include "freertos/tick_timer.hpp"
#include "freertos/timed_service.hpp"
#include <type_traits>

namespace instantiate
{
using namespace freertos;

// a period different from the tick timer's, so the std::chrono conversions are instantiated
using other_duration = std::chrono::microseconds;
constexpr other_duration rel_time{1500};

// layout: the wrappers have no hidden members
static_assert(sizeof(thread) == sizeof(::StaticTask_t), "thread layout");

#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)
// a dynamic_thread is always detached: it can't be deleted or joined
template <typename T, typename = void>
struct has_join : std::false_type
{};
template <typename T>
struct has_join<T, decltype(std::declval<T&>().join(), void())> : std::true_type
{};
static_assert(!std::is_destructible<dynamic_thread>::value, "dynamic_thread can't be deleted");
static_assert(!has_join<dynamic_thread>::value, "dynamic_thread can't be joined");
#ifdef configTHREAD_EXIT_CONDITION_INDEX
static_assert(has_join<thread>::value, "the has_join check works");
#endif
#endif
static_assert(sizeof(queue) == sizeof(::StaticQueue_t), "queue layout");
static_assert(sizeof(binary_semaphore) == sizeof(::StaticSemaphore_t), "semaphore layout");
static_assert(sizeof(event_group) == sizeof(::StaticEventGroup_t), "event_group layout");
#if (configUSE_MUTEXES == 1)
static_assert(sizeof(mutex) == sizeof(::StaticSemaphore_t), "mutex layout");
#endif
#if (configUSE_TIMERS == 1)
static_assert(sizeof(timed_service) == sizeof(::StaticTimer_t), "timed_service layout");
#endif

// kernel objects are neither copyable nor movable
static_assert(!std::is_copy_constructible<thread>::value, "thread is copyable");
static_assert(!std::is_move_constructible<thread>::value, "thread is movable");
static_assert(!std::is_copy_constructible<queue>::value, "queue is copyable");
static_assert(!std::is_copy_constructible<binary_semaphore>::value, "semaphore is copyable");
static_assert(!std::is_copy_constructible<condition_variable_any>::value, "cv is copyable");
static_assert(!std::is_move_constructible<condition_variable_any>::value, "cv is movable");
static_assert(!std::is_copy_constructible<event_group>::value, "event_group is copyable");
static_assert(!std::is_move_assignable<event_group>::value, "event_group is movable");
#if (configUSE_TIMERS == 1)
static_assert(!std::is_copy_constructible<timed_service>::value, "timed_service is copyable");
#endif

// queue is only usable through its derived classes
static_assert(!std::is_destructible<queue>::value, "queue is destructible");
static_assert(std::is_destructible<message_queue_instance<int, 2>>::value,
              "queue isn't destructible");
// message_queue is only usable through references to a message_queue_instance
static_assert(!std::is_destructible<message_queue<int>>::value, "message_queue is destructible");
static_assert(!std::is_constructible<message_queue<int>, queue::size_type, queue::size_type,
                                     unsigned char*>::value,
              "message_queue is constructible");
static_assert(std::is_base_of<message_queue<int>, message_queue_instance<int, 2>>::value,
              "message_queue derives from message_queue");
static_assert(message_queue_instance<int, 3>::max_size() == 3, "compile-time max_size()");
static_assert(std::is_same<decltype(std::declval<message_queue<int>&>().pop()), int>::value,
              "pop() returns the value");
static_assert(std::is_same<decltype(std::declval<message_queue<int>&>().push(0)), void>::value,
              "push() returns nothing");
static_assert(
    std::is_same<decltype(std::declval<message_queue<int>&>().push_front(0)), void>::value,
    "the single-argument push_front() waits, and returns nothing");
#ifdef __cpp_lib_optional
static_assert(std::is_same<decltype(std::declval<message_queue<int>&>().try_pop()),
                           std::optional<int>>::value,
              "try_pop() has an optional overload");
static_assert(std::is_same<decltype(std::declval<const message_queue<int>&>().try_peek()),
                           std::optional<int>>::value,
              "try_peek() has an optional overload");
#elif (__cplusplus >= 201703L)
#error "the optional overloads are missing in C++17"
#endif

static_assert(thread::hardware_concurrency() >= 1, "at least one core");
constexpr events combined_events = events(1) | events(2);
static_assert(combined_events.value() == 3u, "events combine");
static_assert(combined_events == events(3), "events compare");
static_assert((~events(1) & events(1)) == events::min(), "events complement");
static_assert(~events::min() == events::max(), "events complement excludes the OS byte");
static_assert(static_cast<bool>(events(1)) && !events::timeout(), "events test");
// A4: the wrapper types don't convert to or from their integers implicitly
static_assert(!std::is_convertible<events::value_type, events>::value, "events from integer");
static_assert(!std::is_convertible<events, events::value_type>::value, "events to integer");
static_assert(!std::is_convertible<thread::priority::value_type, thread::priority>::value,
              "priority from integer");
static_assert(!std::is_convertible<thread::priority, thread::priority::value_type>::value,
              "priority to integer");
static_assert(thread::priority().value() == 1, "default priority");
static_assert(thread::priority::min() < thread::priority(), "priority order");
static_assert((thread::priority::max() - 1) + 1 == thread::priority::max(), "priority offset");
static_assert(std::is_same<decltype(std::declval<binary_semaphore&>().release()), bool>::value,
              "release() reports saturation");

static_assert(tick_timer::is_steady, "tick_timer is a steady clock");

// tick conversions round up, saturate below forever, and clamp negative durations
// (the exact values are only checked with a 1 kHz tick)
constexpr bool tick_1khz = tick_timer::period::num == 1 && tick_timer::period::den == 1000;
static_assert(to_ticks(std::chrono::microseconds(500)) == 1, "sub-tick rounds up");
static_assert(!tick_1khz || to_ticks(std::chrono::microseconds(1500)) == 2, "rounds up");
static_assert(!tick_1khz || to_ticks(std::chrono::microseconds(2000)) == 2, "exact");
static_assert(to_ticks(std::chrono::milliseconds(-5)) == 0, "negative clamps to 0");
static_assert(!tick_1khz || to_ticks(std::chrono::seconds(3)) == 3000, "coarser unit");
static_assert(!tick_1khz || to_ticks(std::chrono::duration<long, std::ratio<1, 3>>(1)) == 334,
              "non-integral");
static_assert(to_ticks(std::chrono::hours::max()) == portMAX_DELAY - 1, "saturates");
static_assert(to_ticks(std::chrono::nanoseconds::max()) < portMAX_DELAY, "finite stays finite");
static_assert(to_ticks(std::chrono::duration<double, std::milli>(0.25)) == 1, "floating point");
static_assert(to_ticks(forever) == portMAX_DELAY, "only forever is infinite");
static_assert(to_ticks(tick_timer::duration(7)) == 7, "ticks pass through");

// replace() is only offered on single-element queues
template <class Q, class = void>
struct has_replace : std::false_type
{};
template <class Q>
struct has_replace<Q, decltype(std::declval<Q&>().replace(std::declval<int>()))> : std::true_type
{};
// the old queue names still work, with a deprecation warning
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
static_assert(std::is_same<shallow_copy_queue<int, 2>, message_queue_instance<int, 2>>::value,
              "alias");
static_assert(std::is_same<ishallow_copy_queue<int>, message_queue<int>>::value, "alias");
static_assert(std::is_same<imessage_queue<int>, message_queue<int>>::value, "alias");
static_assert(to_ticks(infinity) == to_ticks(forever), "the old name of forever still works");
#pragma GCC diagnostic pop

static_assert(has_replace<message_queue_instance<int, 1>>::value, "mailbox has replace()");
static_assert(!has_replace<message_queue_instance<int, 2>>::value, "queue has no replace()");

struct worker
{
    void run() {}
    void on_event(std::uint32_t) {}
    void on_signed(std::int32_t) {}
};
struct derived_worker : worker
{};

void entry(void*) {}
void entry_value(std::uintptr_t) {}
void entry_ptr(int*) {}

enum class flag : thread::notify_value
{
    a = 1,
};

void use_tick_timer()
{
    tick_timer::time_point now = tick_timer::now();
    (void)to_ticks(rel_time);
    (void)to_ticks(now);
    (void)duration_until(now + rel_time);
    (void)duration_until(std::chrono::steady_clock::now() + rel_time);
    (void)forever;
}

void use_cpu()
{
    cpu::critical_section cs;
    lock_guard<cpu::critical_section> lock(cs);
    (void)this_cpu::is_in_isr();
}

void use_scheduler()
{
    (void)scheduler::get_state();
    (void)scheduler::get_threads_count();
    scheduler::critical_section cs;
    lock_guard<scheduler::critical_section> lock(cs);
}

void use_scheduler_start()
{
    scheduler::start();
}

void use_thread()
{
    static int value;
    static worker w;
    static derived_worker dw;

    static_thread<4096> t1(&entry, nullptr);
    static_thread<4096> t2(&entry, nullptr, thread::priority::max(), "t2");
    static_thread<4096> t3(&entry_value, std::uintptr_t(1));
    static_thread<4096> t4(&entry_ptr, &value);
    static_thread<4096> t5(&entry_ptr, value);
    static_thread<4096> t6(w, member_function<decltype(&worker::run), &worker::run>{});
    static_thread<4096> t7(dw,
                           member_function<decltype(&derived_worker::run), &derived_worker::run>{},
                           thread::priority(), "t7");
#if defined(__cpp_nontype_template_parameter_auto) &&                                              \
    (__cpp_nontype_template_parameter_auto >= 201606L)
    static_thread<4096> t8(w, member<&worker::run>);
#endif

#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)
    dynamic_thread* dt = make_thread(&entry, nullptr);
    thread* as_thread = dt;
    (void)as_thread;
    (void)make_thread(&entry, nullptr, 4096, thread::priority::min(), "dyn");
    (void)make_thread(&entry_value, std::uintptr_t(1));
    (void)make_thread(&entry_ptr, &value);
    (void)make_thread(&entry_ptr, value);
    (void)make_thread(w, member_function<decltype(&worker::run), &worker::run>{});
    (void)make_thread(dw, member_function<decltype(&derived_worker::run), &derived_worker::run>{});
#endif

    thread& t = t1;
#ifdef configTHREAD_EXIT_CONDITION_INDEX
    (void)t.joinable();
    t.join();
#endif
    t.suspend();
    t.resume();
    (void)t.get_id();
    (void)t.get_name();
    (void)(t.get_state() == thread::state::blocked);
    (void)thread::get_current();
    (void)thread::hardware_concurrency();
    thread::priority prio = t.get_priority();
    t.set_priority(prio);
    t.set_priority(thread::priority::max());

    this_thread::yield();
    (void)this_thread::get_id();
    this_thread::sleep_for(tick_timer::duration(1));
    this_thread::sleep_for(rel_time);
    this_thread::sleep_until(tick_timer::now() + rel_time);
}

[[noreturn]] void use_this_thread_terminate()
{
    this_thread::terminate();
}

#if (configUSE_TASK_NOTIFICATIONS == 1)

void use_notifications()
{
    static static_thread<4096> t(&entry, nullptr);
    thread::notifier n(t);
    thread::notifier current;

    thread::notify_value previous;
    (void)n.get_value();
    n.signal();
    n.signal(&previous);
    (void)n.cancel_signal();
    n.increment();
    n.increment(&previous);
    n.set_flags(thread::notify_value(1));
    n.set_flags(flag::a);
    n.set_flags(thread::notify_value(1), &previous);
    n.set_flags(flag::a, &previous);
    previous = n.clear_flags(thread::notify_value(1));
    previous = n.clear_flags(flag::a);
    (void)n.try_set_value(1);
    (void)n.try_set_value(1, &previous);
    n.set_value(1);
    n.set_value(1, &previous);
    previous = n.reset_value();
    (void)n.get_thread();
    (void)current;

    thread::notify_value value;
    (void)this_thread::wait_notification_for(tick_timer::duration(1), &value);
    (void)this_thread::wait_notification_for(rel_time, &value, 0, ~0u);
    (void)this_thread::wait_notification_until(tick_timer::now() + rel_time, &value);
    this_thread::wait_notification(&value);
    (void)this_thread::wait_signal_for(tick_timer::duration(1));
    (void)this_thread::wait_signal_for(rel_time);
    (void)this_thread::wait_signal_until(tick_timer::now() + rel_time);
    this_thread::wait_signal();
    (void)this_thread::try_acquire_notification_for(tick_timer::duration(1));
    (void)this_thread::try_acquire_notification_for(rel_time, true);
    (void)this_thread::try_acquire_notification_until(tick_timer::now() + rel_time);
    (void)this_thread::acquire_notification();

#if (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)
    const thread::notifier::index_type index = 1;
    thread::notifier indexed(t, index);
    indexed.signal();

    (void)this_thread::wait_notification_for(index, tick_timer::duration(1), &value);
    (void)this_thread::wait_notification_for(index, rel_time, &value, 0, ~0u);
    (void)this_thread::wait_notification_until(index, tick_timer::now() + rel_time, &value);
    this_thread::wait_notification(index, &value);
    (void)this_thread::wait_signal_for(index, tick_timer::duration(1));
    (void)this_thread::wait_signal_for(index, rel_time);
    (void)this_thread::wait_signal_until(index, tick_timer::now() + rel_time);
    this_thread::wait_signal(index);
    (void)this_thread::try_acquire_notification_for(index, tick_timer::duration(1));
    (void)this_thread::try_acquire_notification_for(index, rel_time, true);
    (void)this_thread::try_acquire_notification_until(index, tick_timer::now() + rel_time);
    (void)this_thread::acquire_notification(index);
#endif
}

#endif // (configUSE_TASK_NOTIFICATIONS == 1)

template <class Queue>
void use_queue_interface(Queue& q)
{
    int value = 0;
    const auto deadline = tick_timer::now() + rel_time;
    const auto other_deadline = std::chrono::steady_clock::now() + rel_time;

    (void)Queue::elem_size();
    (void)q.size();
    (void)q.free_space();
    (void)q.max_size();
    (void)q.full();
    (void)q.empty();
    q.clear();

    q.push(value);
    (void)q.try_push(value);
    (void)q.try_push_for(value, rel_time);
    (void)q.try_push_for(value, tick_timer::duration(1));
    (void)q.try_push_until(value, deadline);
    (void)q.try_push_until(value, other_deadline);

    q.push_front(value);
    (void)q.try_push_front(value);
    (void)q.try_push_front_for(value, rel_time);
    (void)q.try_push_front_for(value, tick_timer::duration(1));
    (void)q.try_push_front_until(value, deadline);
    (void)q.try_push_front_until(value, other_deadline);

    value = q.pop();
    (void)q.try_pop(value);
    (void)q.try_pop_for(value, rel_time);
    (void)q.try_pop_for(value, tick_timer::duration(1));
    (void)q.try_pop_until(value, deadline);
    (void)q.try_pop_until(value, other_deadline);

    const Queue& cq = q;
    (void)cq.try_peek(value);
    (void)cq.try_peek_for(value, rel_time);
    (void)cq.try_peek_for(value, tick_timer::duration(1));
    (void)cq.try_peek_until(value, deadline);
    (void)cq.try_peek_until(value, other_deadline);
    (void)cq.size();
    (void)cq.free_space();
    (void)cq.max_size();
    (void)cq.full();
    (void)cq.empty();

#ifdef __cpp_lib_optional
    (void)q.try_pop();
    (void)q.try_pop_for(rel_time);
    (void)q.try_pop_for(tick_timer::duration(1));
    (void)q.try_pop_until(deadline);
    (void)q.try_pop_until(other_deadline);
    (void)cq.try_peek();
    (void)cq.try_peek_for(rel_time);
    (void)cq.try_peek_for(tick_timer::duration(1));
    (void)cq.try_peek_until(deadline);
    (void)cq.try_peek_until(other_deadline);
#endif

    // the old names still work, with a deprecation warning
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    (void)q.available();
    q.reset();
    (void)q.push_front(value, tick_timer::duration(1));
    (void)q.push_front(value, std::chrono::seconds(1)); // converts to ticks at any rate
    (void)q.push_back(value);
    (void)q.push_back(value, tick_timer::duration(1));
    (void)q.peek_front(&value);
    (void)q.peek_front(&value, tick_timer::duration(1));
    (void)cq.peek_front(&value);
    (void)q.pop_front(&value);
    (void)q.pop_front(&value, tick_timer::duration(1));
#pragma GCC diagnostic pop
}

void use_queue()
{
    message_queue_instance<int, 4> q;
    int value = 0;

    (void)decltype(q)::max_size();
    (void)q.max_size();
    use_queue_interface(q);
    use_queue_interface<message_queue<int>>(q);

    message_queue_instance<int, 1> mailbox;
    mailbox.replace(value);
    use_queue_interface<message_queue<int>>(mailbox);

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    imessage_queue<int>& old_interface = q;
    (void)old_interface.push_back(value);
#pragma GCC diagnostic pop
}

template <class Semaphore>
void use_semaphore(Semaphore& s)
{
    s.acquire();
    (void)s.try_acquire();
    (void)s.try_acquire_for(rel_time);
    (void)s.try_acquire_until(tick_timer::now() + rel_time);
    s.release();
    (void)s.get_count();
    (void)Semaphore::max();
}

void use_semaphores()
{
    binary_semaphore b;
    binary_semaphore b1(1);
    use_semaphore(b);
    use_semaphore(b1);
#if (configUSE_COUNTING_SEMAPHORES == 1)
    counting_semaphore<5> c(2);
    use_semaphore(c);
    c.release(3);
#endif
}

#if (configUSE_MUTEXES == 1)

template <class Mutex>
void use_mutex(Mutex& m)
{
    m.lock();
    (void)m.try_lock();
    (void)m.try_lock_for(rel_time);
    (void)m.try_lock_until(tick_timer::now() + rel_time);
#if (INCLUDE_xSemaphoreGetMutexHolder == 1)
    (void)m.get_locking_thread();
#endif
    m.unlock();

    {
        lock_guard<Mutex> lock(m);
    }
    {
        unique_lock<Mutex> lock(m, std::defer_lock);
        (void)lock.try_lock_for(rel_time);
    }
#if __cplusplus >= 201703L
    {
        std::scoped_lock lock(m);
    }
#endif
}

void use_mutexes()
{
    mutex m;
    timed_mutex tm;
    use_mutex(m);
    use_mutex(tm);
#if (configUSE_RECURSIVE_MUTEXES == 1)
    recursive_mutex rm;
    recursive_timed_mutex rtm;
    use_mutex(rm);
    use_mutex(rtm);
#endif
}

void use_condition_variable()
{
    condition_variable_any cv;
    mutex m;
    unique_lock<mutex> lock(m);
    bool ready = false;
    auto pred = [&ready]()
    {
        return ready;
    };

    cv.notify_one();
    cv.notify_all();
    cv.wait(lock);
    cv.wait(lock, pred);
    (void)(cv.wait_for(lock, rel_time) == cv_status::timeout);
    (void)cv.wait_for(lock, rel_time, pred);
    (void)(cv.wait_until(lock, tick_timer::now() + rel_time) == cv_status::no_timeout);
    (void)cv.wait_until(lock, tick_timer::now() + rel_time, pred);
}

#endif // (configUSE_MUTEXES == 1)

void use_event_group()
{
    event_group eg;
    const events flags(1);

    (void)eg.get();
    bool queued = eg.set(flags);
    queued = eg.clear(flags);
    (void)queued;
    (void)eg.wait_any_for(flags, rel_time);
    (void)eg.wait_any_until(flags, tick_timer::now() + rel_time);
    (void)eg.wait_all_for(flags, rel_time);
    (void)eg.wait_all_until(flags, tick_timer::now() + rel_time);
    (void)eg.shared_wait_any_for(flags, rel_time);
    (void)eg.shared_wait_any_until(flags, tick_timer::now() + rel_time);
    (void)eg.shared_wait_all_for(flags, rel_time);
    (void)eg.shared_wait_all_until(flags, tick_timer::now() + rel_time);

    (void)(events::max() & flags);
    (void)events::min();
    (void)events::timeout();
}

#if (configUSE_TIMERS == 1)

void timer_callback(timed_service*) {}
void pend_2(void*, std::uint32_t) {}
void pend_2_typed(int*, std::int32_t) {}
void pend_1(std::uint32_t) {}
void pend_1_typed(std::int32_t) {}
void pend_0() {}

void use_timed_service()
{
    static int owner;
    timed_service ts(&timer_callback, &owner, tick_timer::duration(10), true);
    timed_service named(&timer_callback, nullptr, tick_timer::duration(10), false, "named");

    (void)ts.is_active();
    (void)ts.start();
    (void)ts.start(tick_timer::duration(1));
    (void)ts.stop();
    (void)ts.reset();
    (void)ts.is_reloading();
    ts.set_reloading(false);
    (void)ts.get_period();
    (void)ts.set_period(tick_timer::duration(20));
    (void)ts.get_owner();
    ts.set_owner(&owner);
    (void)ts.get_trigger_time();
    (void)ts.get_name();
}

void use_pend_call()
{
    static int value;
    static worker w;
    static derived_worker dw;

    (void)pend_call(&pend_2, &value, 1u);
    (void)pend_call(&pend_2, &value, 1u, tick_timer::duration(1));
    (void)pend_call(&pend_2_typed, &value, std::int32_t(-1));
    (void)pend_call(&pend_1, 1u);
    (void)pend_call(&pend_1_typed, std::int32_t(-1), tick_timer::duration(1));
    (void)pend_call(&pend_0);
    (void)pend_call(&pend_0, tick_timer::duration(1));

    (void)pend_call(w, member_function<decltype(&worker::run), &worker::run>{});
    (void)pend_call(w, member_function<decltype(&worker::run), &worker::run>{},
                    tick_timer::duration(1));
    (void)pend_call(dw, member_function<decltype(&derived_worker::run), &derived_worker::run>{});
    (void)pend_call(w, member_function<decltype(&worker::on_event), &worker::on_event>{}, 1u);
    (void)pend_call(w, member_function<decltype(&worker::on_signed), &worker::on_signed>{}, -1,
                    tick_timer::duration(1));
#if defined(__cpp_nontype_template_parameter_auto) &&                                              \
    (__cpp_nontype_template_parameter_auto >= 201606L)
    (void)pend_call(w, member<&worker::run>);
    (void)pend_call(w, member<&worker::on_event>, 1u);
#endif
}

#endif // (configUSE_TIMERS == 1)

} // namespace instantiate

// external linkage keeps every use above in the link check
void freertos_mcpp_instantiate()
{
    using namespace instantiate;
    use_tick_timer();
    use_cpu();
    use_scheduler();
    use_thread();
#if (configUSE_TASK_NOTIFICATIONS == 1)
    use_notifications();
#endif
    use_queue();
    use_semaphores();
#if (configUSE_MUTEXES == 1)
    use_mutexes();
    use_condition_variable();
#endif
    use_event_group();
#if (configUSE_TIMERS == 1)
    use_timed_service();
    use_pend_call();
#endif
    use_this_thread_terminate();
}

void freertos_mcpp_instantiate_start()
{
    instantiate::use_scheduler_start();
}
