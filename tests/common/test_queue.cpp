// SPDX-License-Identifier: MIT
#include "freertos/queue.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <initializer_list>
#include <unity.h>

using namespace freertos;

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

// R1: full() and empty() were swapped in thread context
void test_full_and_empty()
{
    shallow_copy_queue<int, 2> q;

    for (auto state : {observe(q), observe_in_isr(q)})
    {
        TEST_ASSERT_TRUE(state.empty);
        TEST_ASSERT_FALSE(state.full);
        TEST_ASSERT_EQUAL(0, state.size);
    }

    TEST_ASSERT_TRUE(q.push_back(1));
    for (auto state : {observe(q), observe_in_isr(q)})
    {
        TEST_ASSERT_FALSE(state.empty);
        TEST_ASSERT_FALSE(state.full);
        TEST_ASSERT_EQUAL(1, state.size);
    }

    TEST_ASSERT_TRUE(q.push_back(2));
    for (auto state : {observe(q), observe_in_isr(q)})
    {
        TEST_ASSERT_FALSE(state.empty);
        TEST_ASSERT_TRUE(state.full);
        TEST_ASSERT_EQUAL(2, state.size);
    }
    TEST_ASSERT_EQUAL(0, q.available());
}

void test_order_and_isr_access()
{
    shallow_copy_queue<int, 3> q;
    TEST_ASSERT_TRUE(q.push_back(2));
    TEST_ASSERT_TRUE(q.push_front(1));

    bool pushed = false;
    bool pushed_to_full = true;
    int peeked = 0;
    auto fn = [&]()
    {
        pushed = q.push_back(3);
        pushed_to_full = q.push_back(4);
        (void)q.peek_front(&peeked);
    };
    test_isr_run(fn);
    TEST_ASSERT_TRUE(pushed);
    TEST_ASSERT_FALSE(pushed_to_full);
    TEST_ASSERT_EQUAL(1, peeked);

    for (int expected : {1, 2, 3})
    {
        int value = 0;
        TEST_ASSERT_TRUE(q.pop_front(&value));
        TEST_ASSERT_EQUAL(expected, value);
    }
    int value = 0;
    TEST_ASSERT_FALSE(q.pop_front(&value, tick_timer::duration(2)));
}

// R25: replace() is a mailbox operation
void test_mailbox_replace()
{
    shallow_copy_queue<int, 1> mailbox;
    mailbox.replace(1);
    mailbox.replace(2);
    auto fn = [&]()
    {
        mailbox.replace(3);
    };
    test_isr_run(fn);
    TEST_ASSERT_EQUAL(1, mailbox.size());
    int value = 0;
    TEST_ASSERT_TRUE(mailbox.pop_front(&value));
    TEST_ASSERT_EQUAL(3, value);
}
} // namespace

TEST_GROUP(queue)
{
    RUN_TEST(test_full_and_empty);
    RUN_TEST(test_order_and_isr_access);
    RUN_TEST(test_mailbox_replace);
}
