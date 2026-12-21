// SPDX-License-Identifier: MIT
#include "freertos/queue.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <initializer_list>
#include <unity.h>

using namespace freertos;
using namespace std::chrono;

namespace
{
struct fill_state
{
    bool empty;
    bool full;
    queue::size_type size;
};

template <class Q>
fill_state observe(const Q& q)
{
    return {q.empty(), q.full(), q.size()};
}

template <class Q>
fill_state observe_in_isr(const Q& q)
{
    fill_state state{};
    auto fn = [&]()
    {
        state = observe(q);
    };
    test_isr_run(fn);
    return state;
}

/// @brief  Runs a function, and measures how long it took, in ticks.
template <typename F>
tick_timer::rep elapsed_ticks(F fn)
{
    const auto start = tick_timer::now();
    fn();
    return (tick_timer::now() - start).count();
}

// R1: full() and empty() were swapped in thread context
void test_full_and_empty()
{
    message_queue_instance<int, 2> q;

    for (auto state : {observe(q), observe_in_isr(q)})
    {
        TEST_ASSERT_TRUE(state.empty);
        TEST_ASSERT_FALSE(state.full);
        TEST_ASSERT_EQUAL(0, state.size);
    }

    TEST_ASSERT_TRUE(q.try_push(1));
    for (auto state : {observe(q), observe_in_isr(q)})
    {
        TEST_ASSERT_FALSE(state.empty);
        TEST_ASSERT_FALSE(state.full);
        TEST_ASSERT_EQUAL(1, state.size);
    }

    TEST_ASSERT_TRUE(q.try_push(2));
    for (auto state : {observe(q), observe_in_isr(q)})
    {
        TEST_ASSERT_FALSE(state.empty);
        TEST_ASSERT_TRUE(state.full);
        TEST_ASSERT_EQUAL(2, state.size);
    }
    TEST_ASSERT_EQUAL(0, q.free_space());
}

void test_order_and_isr_access()
{
    message_queue_instance<int, 3> q;
    TEST_ASSERT_TRUE(q.try_push(2));
    TEST_ASSERT_TRUE(q.try_push_front(1));

    bool pushed = false;
    bool pushed_to_full = true;
    bool pushed_front_to_full = true;
    bool peeked_ok = false;
    int peeked = 0;
    auto fn = [&]()
    {
        pushed = q.try_push(3);
        pushed_to_full = q.try_push(4);
        pushed_front_to_full = q.try_push_front(0);
        peeked_ok = q.try_peek(peeked);
    };
    test_isr_run(fn);
    TEST_ASSERT_TRUE(pushed);
    TEST_ASSERT_FALSE(pushed_to_full);
    TEST_ASSERT_FALSE(pushed_front_to_full);
    TEST_ASSERT_TRUE(peeked_ok);
    TEST_ASSERT_EQUAL(1, peeked);

    for (int expected : {1, 2, 3})
    {
        int value = 0;
        TEST_ASSERT_TRUE(q.try_pop(value));
        TEST_ASSERT_EQUAL(expected, value);
    }
    int value = 0;
    TEST_ASSERT_FALSE(q.try_pop(value));
    TEST_ASSERT_FALSE(q.try_peek(value));

    // popping in ISR context
    TEST_ASSERT_TRUE(q.try_push(5));
    bool popped = false;
    bool popped_empty = true;
    auto pop_fn = [&]()
    {
        popped = q.try_pop(value);
        popped_empty = q.try_pop(value);
    };
    test_isr_run(pop_fn);
    TEST_ASSERT_TRUE(popped);
    TEST_ASSERT_FALSE(popped_empty);
    TEST_ASSERT_EQUAL(5, value);
}

// push_front() and its variants put the value before the others
void test_push_front_order()
{
    message_queue_instance<int, 5> q;
    q.push(3);
    q.push_front(2);
    TEST_ASSERT_TRUE(q.try_push_front(1));
    TEST_ASSERT_TRUE(q.try_push_front_for(0, tick_timer::duration(1)));
    TEST_ASSERT_TRUE(q.try_push_front_until(-1, tick_timer::now() + milliseconds(1)));
    TEST_ASSERT_TRUE(q.full());

    for (int expected : {-1, 0, 1, 2, 3})
    {
        TEST_ASSERT_EQUAL(expected, q.pop());
    }
    TEST_ASSERT_TRUE(q.empty());
}

// R25: replace() is a mailbox operation
void test_mailbox_replace()
{
    message_queue_instance<int, 1> mailbox;
    mailbox.replace(1);
    mailbox.replace(2);
    auto fn = [&]()
    {
        mailbox.replace(3);
    };
    test_isr_run(fn);
    TEST_ASSERT_EQUAL(1, mailbox.size());
    int value = 0;
    TEST_ASSERT_TRUE(mailbox.try_pop(value));
    TEST_ASSERT_EQUAL(3, value);
}

void test_capacity_and_clear()
{
    message_queue_instance<int, 4> q;
    message_queue<int>& base = q;
    static_assert(message_queue_instance<int, 4>::max_size() == 4, "compile-time capacity");
    TEST_ASSERT_EQUAL(4, base.max_size());
    TEST_ASSERT_EQUAL(4, base.free_space());

    queue::size_type max_size_in_isr = 0;
    auto fn = [&]()
    {
        max_size_in_isr = base.max_size();
    };
    test_isr_run(fn);
    TEST_ASSERT_EQUAL(4, max_size_in_isr);

    q.push(1);
    q.push(2);
    q.push(3);
    TEST_ASSERT_EQUAL(1, base.free_space());
    TEST_ASSERT_EQUAL(3, base.size());
    TEST_ASSERT_EQUAL(4, base.max_size());

    base.clear();
    TEST_ASSERT_TRUE(base.empty());
    TEST_ASSERT_EQUAL(0, base.size());
    TEST_ASSERT_EQUAL(4, base.free_space());
    TEST_ASSERT_EQUAL(4, base.max_size());
    int value = 0;
    TEST_ASSERT_FALSE(base.try_pop(value));
}

struct transfer
{
    message_queue<int>* q;
    int count;
    int value = 0;
    bool done = false;

    transfer(message_queue<int>& queue, int n) : q(&queue), count(n) {}
};

void produce(transfer* t)
{
    for (int i = 0; i < t->count; ++i)
    {
        t->q->push(i);
    }
    t->done = true;
    this_thread::terminate();
}

void consume(transfer* t)
{
    t->value = t->q->pop();
    t->done = true;
    this_thread::terminate();
}

// push() waits for space, and pop() waits for an element, through the base interface
void test_blocking_push_and_pop()
{
    message_queue_instance<int, 2> q;

    transfer producer(q, 5);
    static_thread<TEST_STACK_SIZE> t1(&produce, &producer, thread::priority(2), "producer");
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_EQUAL_INT(int(thread::state::blocked), int(t1.get_state()));
    TEST_ASSERT_TRUE(q.full());
    TEST_ASSERT_FALSE(producer.done);

    for (int expected = 0; expected < producer.count; ++expected)
    {
        TEST_ASSERT_EQUAL(expected, q.pop());
    }
    TEST_ASSERT_TRUE(test_wait_for([&]() { return producer.done; }, milliseconds(100)));
    TEST_ASSERT_TRUE(q.empty());

    transfer consumer(q, 1);
    static_thread<TEST_STACK_SIZE> t2(&consume, &consumer, thread::priority(2), "consumer");
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_EQUAL_INT(int(thread::state::blocked), int(t2.get_state()));
    TEST_ASSERT_FALSE(consumer.done);

    q.push(42);
    TEST_ASSERT_TRUE(test_wait_for([&]() { return consumer.done; }, milliseconds(100)));
    TEST_ASSERT_EQUAL(42, consumer.value);
    TEST_ASSERT_TRUE(q.empty());
}

// the timed variants wait for their whole duration
void test_timeouts()
{
    constexpr tick_timer::rep timeout = 5;
    message_queue_instance<int, 1> q;
    int value = 0;

    auto check_timeout = [](tick_timer::rep elapsed)
    {
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(timeout, elapsed);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(timeout + TEST_TICK_SLACK, elapsed);
    };

    // empty
    check_timeout(elapsed_ticks(
        [&]() { TEST_ASSERT_FALSE(q.try_pop_for(value, tick_timer::duration(timeout))); }));
    check_timeout(
        elapsed_ticks([&]() { TEST_ASSERT_FALSE(q.try_peek_for(value, milliseconds(timeout))); }));
    check_timeout(elapsed_ticks(
        [&]()
        {
            TEST_ASSERT_FALSE(
                q.try_pop_until(value, tick_timer::now() + tick_timer::duration(timeout)));
        }));

    // full
    TEST_ASSERT_TRUE(q.try_push(1));
    check_timeout(elapsed_ticks(
        [&]() { TEST_ASSERT_FALSE(q.try_push_for(2, tick_timer::duration(timeout))); }));
    check_timeout(elapsed_ticks(
        [&]() { TEST_ASSERT_FALSE(q.try_push_front_for(2, milliseconds(timeout))); }));
    check_timeout(elapsed_ticks(
        [&]()
        {
            TEST_ASSERT_FALSE(
                q.try_push_until(2, tick_timer::now() + tick_timer::duration(timeout)));
        }));

    // the timed variants succeed at once when they can
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(
        1, elapsed_ticks(
               [&]()
               {
                   TEST_ASSERT_TRUE(q.try_peek_for(value, milliseconds(50)));
                   TEST_ASSERT_TRUE(q.try_pop_for(value, milliseconds(50)));
                   TEST_ASSERT_TRUE(q.try_push_for(3, milliseconds(50)));
               }));
    TEST_ASSERT_EQUAL(1, value);
    TEST_ASSERT_TRUE(q.try_pop(value));
    TEST_ASSERT_EQUAL(3, value);
}

// a deadline in the past means no waiting
void test_until_past_deadline()
{
    message_queue_instance<int, 1> q;
    int value = 0;
    const auto past_ticks = tick_timer::now() - tick_timer::duration(1);
    const auto past_steady = steady_clock::now() - milliseconds(1);

    TEST_ASSERT_LESS_OR_EQUAL_UINT32(
        1, elapsed_ticks(
               [&]()
               {
                   TEST_ASSERT_FALSE(q.try_pop_until(value, past_ticks));
                   TEST_ASSERT_FALSE(q.try_peek_until(value, past_steady));
                   TEST_ASSERT_TRUE(q.try_push_until(1, past_ticks));
                   TEST_ASSERT_FALSE(q.try_push_until(2, past_steady));
                   TEST_ASSERT_FALSE(q.try_push_front_until(2, past_ticks));
                   TEST_ASSERT_TRUE(q.try_peek_until(value, past_ticks));
                   TEST_ASSERT_EQUAL(1, value);
                   value = 0;
                   TEST_ASSERT_TRUE(q.try_pop_until(value, past_steady));
                   TEST_ASSERT_EQUAL(1, value);
               }));
}

void test_optional_overloads()
{
#ifdef __cpp_lib_optional
    message_queue_instance<int, 2> q;
    message_queue<int>& base = q;
    const auto past = tick_timer::now() - tick_timer::duration(1);

    TEST_ASSERT_FALSE(base.try_pop().has_value());
    TEST_ASSERT_FALSE(base.try_peek().has_value());
    TEST_ASSERT_FALSE(base.try_pop_until(past).has_value());
    TEST_ASSERT_FALSE(base.try_peek_until(past).has_value());
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(
        2,
        elapsed_ticks(
            [&]() { TEST_ASSERT_FALSE(base.try_pop_for(tick_timer::duration(2)).has_value()); }));
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(
        2, elapsed_ticks([&]()
                         { TEST_ASSERT_FALSE(base.try_peek_for(milliseconds(2)).has_value()); }));

    base.push(7);
    base.push(8);
    auto peeked = base.try_peek();
    TEST_ASSERT_TRUE(peeked.has_value());
    TEST_ASSERT_EQUAL(7, *peeked);
    peeked = base.try_peek_for(milliseconds(1));
    TEST_ASSERT_TRUE(peeked.has_value());
    TEST_ASSERT_EQUAL(7, *peeked);
    peeked = base.try_peek_until(past);
    TEST_ASSERT_TRUE(peeked.has_value());
    TEST_ASSERT_EQUAL(7, *peeked);
    TEST_ASSERT_EQUAL(2, base.size());

    auto popped = base.try_pop_for(milliseconds(1));
    TEST_ASSERT_TRUE(popped.has_value());
    TEST_ASSERT_EQUAL(7, *popped);
    popped = base.try_pop_until(past);
    TEST_ASSERT_TRUE(popped.has_value());
    TEST_ASSERT_EQUAL(8, *popped);

    // in ISR context
    base.push(9);
    std::optional<int> popped_in_isr;
    std::optional<int> popped_empty_in_isr{0};
    auto fn = [&]()
    {
        popped_in_isr = base.try_pop();
        popped_empty_in_isr = base.try_pop();
    };
    test_isr_run(fn);
    TEST_ASSERT_TRUE(popped_in_isr.has_value());
    TEST_ASSERT_EQUAL(9, *popped_in_isr);
    TEST_ASSERT_FALSE(popped_empty_in_isr.has_value());
#else
    TEST_IGNORE_MESSAGE("needs std::optional (C++17)");
#endif
}
} // namespace

TEST_GROUP(queue)
{
    RUN_TEST(test_full_and_empty);
    RUN_TEST(test_order_and_isr_access);
    RUN_TEST(test_push_front_order);
    RUN_TEST(test_mailbox_replace);
    RUN_TEST(test_capacity_and_clear);
    RUN_TEST(test_blocking_push_and_pop);
    RUN_TEST(test_timeouts);
    RUN_TEST(test_until_past_deadline);
    RUN_TEST(test_optional_overloads);
}
