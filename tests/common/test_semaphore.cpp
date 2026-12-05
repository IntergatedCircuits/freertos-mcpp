// SPDX-License-Identifier: MIT
#include <initializer_list>
#include "freertos/semaphore.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

using namespace freertos;
using namespace std::chrono;

namespace
{
void test_binary_semaphore()
{
    binary_semaphore empty;
    TEST_ASSERT_EQUAL(0, empty.get_count());
    TEST_ASSERT_FALSE(empty.try_acquire());

    binary_semaphore full(1);
    TEST_ASSERT_EQUAL(1, full.get_count());
    // A6: release() reports that the count is already at its maximum
    TEST_ASSERT_FALSE(full.release());
    TEST_ASSERT_TRUE(full.try_acquire());
    TEST_ASSERT_TRUE(full.release());
    TEST_ASSERT_EQUAL(1, full.get_count());
}

void test_counting_semaphore()
{
#if (configUSE_COUNTING_SEMAPHORES == 1)
    counting_semaphore<3> sem(1);
    TEST_ASSERT_EQUAL(3, sem.max());
    TEST_ASSERT_EQUAL(1, sem.get_count());
    TEST_ASSERT_TRUE(sem.release(2));
    TEST_ASSERT_EQUAL(3, sem.get_count());
    TEST_ASSERT_FALSE(sem.release());
    for (int i = 0; i < 3; ++i)
    {
        TEST_ASSERT_TRUE(sem.try_acquire());
    }
    TEST_ASSERT_FALSE(sem.try_acquire_for(milliseconds(2)));
#else
    TEST_IGNORE_MESSAGE("needs configUSE_COUNTING_SEMAPHORES");
#endif
}

void wait_for_release(binary_semaphore* sem)
{
    sem->acquire();
    this_thread::terminate();
}

void test_isr_release_wakes_waiter()
{
    binary_semaphore sem;
    static_thread<TEST_STACK_SIZE> t(&wait_for_release, &sem, thread::priority(2), "waiter");
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_EQUAL_INT(int(thread::state::blocked), int(t.get_state()));

    bool released = false;
    bool acquired = true;
    auto fn = [&]()
    {
        acquired = sem.try_acquire();
        released = sem.release();
    };
    test_isr_run(fn);
    TEST_ASSERT_FALSE(acquired);
    TEST_ASSERT_TRUE(released);
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_EQUAL_INT(int(ENDED), int(t.get_state()));
}
struct waiter
{
    semaphore* sem;
    tick_timer::rep timeout;
    bool until;
    bool acquired = false;
    bool done = false;
    tick_timer::rep elapsed = 0;

    waiter(semaphore& s, tick_timer::rep t, bool u = false) : sem(&s), timeout(t), until(u) {}
};

void timed_acquire(waiter* w)
{
    const auto start = tick_timer::now();
    if (w->until)
    {
        w->acquired = w->sem->try_acquire_until(start + tick_timer::duration(w->timeout));
    }
    else
    {
        w->acquired = w->sem->try_acquire_for(tick_timer::duration(w->timeout));
    }
    w->elapsed = (tick_timer::now() - start).count();
    w->done = true;
    this_thread::terminate();
}

// each waiter times out on its own deadline
void test_timeouts_with_several_waiters()
{
    binary_semaphore sem;
    waiter w1(sem, 5);
    waiter w2(sem, 10, true);
    waiter w3(sem, 15);
    static_thread<TEST_STACK_SIZE> t1(&timed_acquire, &w1, thread::priority(2), "w1");
    static_thread<TEST_STACK_SIZE> t2(&timed_acquire, &w2, thread::priority(2), "w2");
    static_thread<TEST_STACK_SIZE> t3(&timed_acquire, &w3, thread::priority(2), "w3");

    TEST_ASSERT_TRUE(test_wait_for([&]() { return w1.done && w2.done && w3.done; },
                                   milliseconds(100)));
    for (const waiter* w : {&w1, &w2, &w3})
    {
        TEST_ASSERT_FALSE(w->acquired);
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(w->timeout, w->elapsed);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(w->timeout + TEST_TICK_SLACK, w->elapsed);
    }
    TEST_ASSERT_EQUAL(0, sem.get_count());
}

// a release wakes the highest-priority waiter, the others keep waiting
void test_release_wakes_highest_priority_waiter()
{
    binary_semaphore sem;
    waiter w1(sem, 50);
    waiter w2(sem, 50, true);
    waiter w3(sem, 50);
    static_thread<TEST_STACK_SIZE> t1(&timed_acquire, &w1, thread::priority(1), "w1");
    static_thread<TEST_STACK_SIZE> t2(&timed_acquire, &w2, thread::priority(3), "w2");
    static_thread<TEST_STACK_SIZE> t3(&timed_acquire, &w3, thread::priority(2), "w3");
    this_thread::sleep_for(milliseconds(2));

    TEST_ASSERT_TRUE(sem.release());
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_TRUE(w2.done && w2.acquired);
    TEST_ASSERT_FALSE(w1.done || w3.done);

    TEST_ASSERT_TRUE(sem.release());
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_TRUE(w3.done && w3.acquired);
    TEST_ASSERT_FALSE(w1.done);

    // the last one times out
    TEST_ASSERT_TRUE(test_wait_for([&]() { return w1.done; }, milliseconds(100)));
    TEST_ASSERT_FALSE(w1.acquired);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(50, w1.elapsed);
}

#if (configUSE_COUNTING_SEMAPHORES == 1)

// release(n) wakes n waiters at once
void test_release_n_wakes_several_waiters()
{
    counting_semaphore<4> sem;
    waiter w1(sem, 100);
    waiter w2(sem, 100, true);
    waiter w3(sem, 100);
    static_thread<TEST_STACK_SIZE> t1(&timed_acquire, &w1, thread::priority(2), "w1");
    static_thread<TEST_STACK_SIZE> t2(&timed_acquire, &w2, thread::priority(2), "w2");
    static_thread<TEST_STACK_SIZE> t3(&timed_acquire, &w3, thread::priority(3), "w3");
    this_thread::sleep_for(milliseconds(2));

    // the highest priority first, then the equal ones in the order they started waiting
    TEST_ASSERT_TRUE(sem.release(2));
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_TRUE(w3.done && w3.acquired);
    TEST_ASSERT_TRUE(w1.done && w1.acquired);
    TEST_ASSERT_FALSE(w2.done);
    TEST_ASSERT_EQUAL(0, sem.get_count());

    // more than the waiters: the rest is kept
    TEST_ASSERT_TRUE(sem.release(3));
    this_thread::sleep_for(milliseconds(2));
    TEST_ASSERT_TRUE(w2.done && w2.acquired);
    TEST_ASSERT_EQUAL(2, sem.get_count());
}

#endif // (configUSE_COUNTING_SEMAPHORES == 1)
} // namespace

TEST_GROUP(semaphore)
{
    RUN_TEST(test_binary_semaphore);
    RUN_TEST(test_counting_semaphore);
    RUN_TEST(test_isr_release_wakes_waiter);
    RUN_TEST(test_timeouts_with_several_waiters);
    RUN_TEST(test_release_wakes_highest_priority_waiter);
#if (configUSE_COUNTING_SEMAPHORES == 1)
    RUN_TEST(test_release_n_wakes_several_waiters);
#endif
}
