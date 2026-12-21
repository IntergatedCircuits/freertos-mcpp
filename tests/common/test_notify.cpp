// SPDX-License-Identifier: MIT
#include "freertos/thread.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

using namespace freertos;
using namespace std::chrono;

#if (configUSE_TASK_NOTIFICATIONS == 1)

namespace
{
using notify_value = thread::notify_value;

/// @brief  Clears the notification value and state of each index of the runner.
void reset_notifications()
{
    for (thread::notifier::index_type i = 0; i < configTASK_NOTIFICATION_ARRAY_ENTRIES; ++i)
    {
#if (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)
        thread::notifier n(*thread::get_current(), i);
#else
        thread::notifier n;
#endif
        (void)n.reset_value();
        (void)n.cancel_signal();
    }
}

struct waiter
{
    notify_value value = 0;
    notify_value value_after = 0;
    tick_timer::rep elapsed = 0;
    bool received = false;
    bool done = false;
};

void wait_signal_100ms(waiter* w)
{
    const auto start = tick_timer::now();
    w->received = this_thread::wait_signal_for(milliseconds(100));
    w->elapsed = (tick_timer::now() - start).count();
    w->value = thread::notifier().get_value();
    w->done = true;
    this_thread::terminate();
}

// signal() wakes the waiter without changing the value
void test_signal()
{
    reset_notifications();
    waiter w;
    static_thread<TEST_STACK_SIZE> t(&wait_signal_100ms, &w, thread::priority(2), "waiter");
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_EQUAL_INT(int(thread::state::blocked), int(t.get_state()));

    thread::notifier n(t);
    n.set_flags(0x40u);
    TEST_ASSERT_TRUE(test_wait_for([&]() { return w.done; }, milliseconds(100)));
    TEST_ASSERT_TRUE(w.received);
    TEST_ASSERT_EQUAL_UINT32(0x40, w.value);

    // a signal doesn't change the value, and reports it
    thread::notifier self;
    self.set_value(0x1234);
    (void)self.cancel_signal();
    notify_value previous = 0;
    self.signal(&previous);
    TEST_ASSERT_EQUAL_UINT32(0x1234, previous);
    TEST_ASSERT_EQUAL_UINT32(0x1234, self.get_value());
    TEST_ASSERT_TRUE(this_thread::wait_signal_for(tick_timer::duration(0)));
    TEST_ASSERT_FALSE(this_thread::wait_signal_for(tick_timer::duration(0)));
    reset_notifications();
}

void test_cancel_signal()
{
    reset_notifications();
    thread::notifier n;
    TEST_ASSERT_FALSE(n.cancel_signal());
    n.signal();
    TEST_ASSERT_TRUE(n.cancel_signal());
    TEST_ASSERT_FALSE(n.cancel_signal());
    TEST_ASSERT_FALSE(this_thread::wait_signal_for(tick_timer::duration(0)));

    // cancelling keeps the value
    n.set_value(7);
    TEST_ASSERT_TRUE(n.cancel_signal());
    TEST_ASSERT_EQUAL_UINT32(7, n.get_value());
    reset_notifications();
}

void test_flags()
{
    reset_notifications();
    thread::notifier n;
    notify_value previous = 99;
    n.set_flags(0x5u, &previous);
    TEST_ASSERT_EQUAL_UINT32(0, previous);
    n.set_flags(0x12u, &previous);
    TEST_ASSERT_EQUAL_UINT32(0x5, previous);
    TEST_ASSERT_EQUAL_UINT32(0x17, n.get_value());
    TEST_ASSERT_EQUAL_UINT32(0x17, n.clear_flags(0x11u));
    TEST_ASSERT_EQUAL_UINT32(0x06, n.get_value());
    // clearing flags doesn't clear the pending notification
    notify_value value = 0;
    TEST_ASSERT_TRUE(this_thread::wait_notification_for(tick_timer::duration(0), &value));
    TEST_ASSERT_EQUAL_UINT32(0x06, value);
    reset_notifications();
}

void test_set_value()
{
    reset_notifications();
    thread::notifier n;
    notify_value previous = 99;
    TEST_ASSERT_TRUE(n.try_set_value(1, &previous));
    TEST_ASSERT_EQUAL_UINT32(0, previous);
    // pending: not overwritten
    TEST_ASSERT_FALSE(n.try_set_value(2, &previous));
    TEST_ASSERT_EQUAL_UINT32(1, previous);
    TEST_ASSERT_EQUAL_UINT32(1, n.get_value());
    // overwritten even when pending
    n.set_value(3, &previous);
    TEST_ASSERT_EQUAL_UINT32(1, previous);
    TEST_ASSERT_EQUAL_UINT32(3, n.get_value());

    // once received, try_set_value() succeeds again
    notify_value value = 0;
    TEST_ASSERT_TRUE(this_thread::wait_notification_for(tick_timer::duration(0), &value));
    TEST_ASSERT_EQUAL_UINT32(3, value);
    TEST_ASSERT_TRUE(n.try_set_value(4));
    TEST_ASSERT_EQUAL_UINT32(4, n.get_value());
    reset_notifications();
}

// the clear-before mask applies only when no notification is pending,
// the clear-after mask only when one was received
void test_wait_clear_masks()
{
    reset_notifications();
    thread::notifier n;
    notify_value value = 0;

    // pending: the clear-before mask doesn't apply
    n.set_value(0xff);
    TEST_ASSERT_TRUE(this_thread::wait_notification_for(milliseconds(5), &value, 0x0f, 0x30));
    TEST_ASSERT_EQUAL_UINT32(0xff, value);
    TEST_ASSERT_EQUAL_UINT32(0xcf, n.get_value());

    // not pending, and nothing arrives: only the clear-before mask applies
    const auto start = tick_timer::now();
    TEST_ASSERT_FALSE(this_thread::wait_notification_for(milliseconds(5), &value, 0x0f, 0xc0));
    const auto elapsed = (tick_timer::now() - start).count();
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(5, elapsed);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(5 + TEST_TICK_SLACK, elapsed);
    TEST_ASSERT_EQUAL_UINT32(0xc0, n.get_value());
    reset_notifications();
}

struct sender
{
    thread* target;
    notify_value flags;
};

void send_flags(sender* s)
{
    thread::notifier(*s->target).set_flags(s->flags);
    this_thread::terminate();
}

void test_wait_clear_masks_while_waiting()
{
    reset_notifications();
    thread::notifier n;
    n.set_value(0xff);
    (void)n.cancel_signal();

    // the sender runs once the runner blocks
    sender s{thread::get_current(), 0x100};
    static_thread<TEST_STACK_SIZE> t(&send_flags, &s, thread::priority(2), "sender");
    notify_value value = 0;
    TEST_ASSERT_TRUE(this_thread::wait_notification_for(milliseconds(50), &value, 0x0f, 0x1c0));
    TEST_ASSERT_EQUAL_UINT32(0x1f0, value);
    TEST_ASSERT_EQUAL_UINT32(0x030, n.get_value());
    reset_notifications();
}

void test_wait_until()
{
    reset_notifications();
    notify_value value = 99;
    const auto start = tick_timer::now();
    TEST_ASSERT_FALSE(this_thread::wait_notification_until(start + milliseconds(10), &value));
    const auto elapsed = (tick_timer::now() - start).count();
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(10, elapsed);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(10 + TEST_TICK_SLACK, elapsed);
    TEST_ASSERT_FALSE(this_thread::wait_signal_until(tick_timer::now() + milliseconds(2)));

    sender s{thread::get_current(), 0x8};
    static_thread<TEST_STACK_SIZE> t(&send_flags, &s, thread::priority(2), "sender");
    TEST_ASSERT_TRUE(this_thread::wait_notification_until(tick_timer::now() + milliseconds(50),
                                                          &value, 0, ~notify_value(0)));
    TEST_ASSERT_EQUAL_UINT32(0x8, value);
    TEST_ASSERT_EQUAL_UINT32(0, thread::notifier().get_value());
    reset_notifications();
}

// acquire_single takes one count, otherwise the whole value is taken
void test_acquire()
{
    reset_notifications();
    thread::notifier n;
    for (int i = 0; i < 3; ++i)
    {
        n.increment();
    }
    TEST_ASSERT_EQUAL_UINT32(3, this_thread::try_acquire_notification_for(milliseconds(0), true));
    TEST_ASSERT_EQUAL_UINT32(2, n.get_value());
    TEST_ASSERT_EQUAL_UINT32(2, this_thread::try_acquire_notification_for(milliseconds(0), true));
    n.increment();
    TEST_ASSERT_EQUAL_UINT32(2, this_thread::try_acquire_notification_for(milliseconds(0)));
    TEST_ASSERT_EQUAL_UINT32(0, n.get_value());

    // a zero count times out
    const auto start = tick_timer::now();
    TEST_ASSERT_EQUAL_UINT32(
        0, this_thread::try_acquire_notification_until(start + milliseconds(5), true));
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(5, (tick_timer::now() - start).count());
    reset_notifications();
}

void acquire_one(waiter* w)
{
    w->value = this_thread::try_acquire_notification_for(milliseconds(100), true);
    w->value_after = thread::notifier().get_value();
    w->done = true;
    this_thread::terminate();
}

// every sending operation from ISR, each waking the waiter
void test_from_isr()
{
    reset_notifications();
    waiter w;
    static_thread<TEST_STACK_SIZE> t(&acquire_one, &w, thread::priority(2), "waiter");
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_EQUAL_INT(int(thread::state::blocked), int(t.get_state()));

    thread::notifier n(t);
    notify_value previous = 99;
    bool set = false;
    auto fn = [&]()
    {
        n.increment(&previous);
        n.increment();
        n.set_flags(0x10u);
        n.signal();
        set = n.try_set_value(5);
    };
    test_isr_run(fn);
    TEST_ASSERT_EQUAL_UINT32(0, previous);
    TEST_ASSERT_FALSE(set);
    TEST_ASSERT_TRUE(test_wait_for([&]() { return w.done; }, milliseconds(100)));
    TEST_ASSERT_EQUAL_UINT32(0x12, w.value);
    TEST_ASSERT_EQUAL_UINT32(0x11, w.value_after);

    // set_value() and try_set_value() from ISR, on a thread that doesn't wait
    auto fn2 = [&]()
    {
        n.set_value(0x20, &previous);
        set = n.try_set_value(0x30);
    };
    test_isr_run(fn2);
    TEST_ASSERT_EQUAL_UINT32(0x11, previous);
    TEST_ASSERT_FALSE(set);
    TEST_ASSERT_EQUAL_UINT32(0x20, n.get_value());
    TEST_ASSERT_TRUE(n.cancel_signal());
    auto fn3 = [&]()
    {
        set = n.try_set_value(0x30);
    };
    test_isr_run(fn3);
    TEST_ASSERT_TRUE(set);
    TEST_ASSERT_EQUAL_UINT32(0x30, n.get_value());
}

#if (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)

constexpr thread::notifier::index_type LAST_INDEX = configTASK_NOTIFICATION_ARRAY_ENTRIES - 1;

// the indexes are independent of each other
void test_index()
{
    reset_notifications();
    thread::notifier n0(*thread::get_current(), 0);
    thread::notifier n1(*thread::get_current(), 1);
    n1.set_value(7);
    n1.increment();
    TEST_ASSERT_EQUAL_UINT32(0, n0.get_value());
    TEST_ASSERT_FALSE(this_thread::wait_signal_for(tick_timer::duration(0)));
    TEST_ASSERT_FALSE(this_thread::wait_signal_for(LAST_INDEX, tick_timer::duration(0)));

    notify_value value = 0;
    TEST_ASSERT_TRUE(this_thread::wait_notification_for(1, milliseconds(0), &value, 0, 0xf));
    TEST_ASSERT_EQUAL_UINT32(8, value);
    TEST_ASSERT_EQUAL_UINT32(0, n1.get_value());

    n1.increment();
    n1.increment();
    TEST_ASSERT_EQUAL_UINT32(2,
                             this_thread::try_acquire_notification_for(1, milliseconds(0), true));
    TEST_ASSERT_EQUAL_UINT32(1, this_thread::try_acquire_notification_for(1, milliseconds(0)));
    TEST_ASSERT_EQUAL_UINT32(0, n1.get_value());
    reset_notifications();
}

struct index_waiter
{
    bool received = false;
    bool done = false;
};

void wait_last_index(index_waiter* w)
{
    w->received = this_thread::wait_signal_for(LAST_INDEX, milliseconds(100));
    w->done = true;
    this_thread::terminate();
}

void test_index_wakes_only_its_waiter()
{
    index_waiter w;
    static_thread<TEST_STACK_SIZE> t(&wait_last_index, &w, thread::priority(2), "waiter");
    this_thread::sleep_for(milliseconds(2));

    // another index doesn't wake it
    thread::notifier(t, 0).signal();
    this_thread::sleep_for(milliseconds(5));
    TEST_ASSERT_FALSE(w.done);
    TEST_ASSERT_EQUAL_INT(int(thread::state::blocked), int(t.get_state()));

    auto fn = [&]()
    {
        thread::notifier(t, LAST_INDEX).signal();
    };
    test_isr_run(fn);
    TEST_ASSERT_TRUE(test_wait_for([&]() { return w.done; }, milliseconds(100)));
    TEST_ASSERT_TRUE(w.received);
}

#endif // (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)
} // namespace

TEST_GROUP(notify)
{
    RUN_TEST(test_signal);
    RUN_TEST(test_cancel_signal);
    RUN_TEST(test_flags);
    RUN_TEST(test_set_value);
    RUN_TEST(test_wait_clear_masks);
    RUN_TEST(test_wait_clear_masks_while_waiting);
    RUN_TEST(test_wait_until);
    RUN_TEST(test_acquire);
    RUN_TEST(test_from_isr);
#if (configTASK_NOTIFICATION_ARRAY_ENTRIES > 1)
    RUN_TEST(test_index);
    RUN_TEST(test_index_wakes_only_its_waiter);
#endif
}

#endif // (configUSE_TASK_NOTIFICATIONS == 1)
