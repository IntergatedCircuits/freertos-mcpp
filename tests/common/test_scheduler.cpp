// SPDX-License-Identifier: MIT
#include <mutex>
#include "freertos/scheduler.hpp"
#include "freertos/semaphore.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

using namespace freertos;
using namespace std::chrono;

namespace
{
void test_state()
{
#if ESP_PLATFORM
    // ESP-IDF starts the scheduler before app_main()
    TEST_ASSERT_EQUAL_INT(int(scheduler::state::running), int(test_scheduler_state_at_init));
#else
    TEST_ASSERT_EQUAL_INT(int(scheduler::state::uninitialized), int(test_scheduler_state_at_init));
#endif
    TEST_ASSERT_EQUAL_INT(int(scheduler::state::running), int(scheduler::get_state()));
}

void end_now(bool* ran)
{
    *ran = true;
    this_thread::terminate();
}

void test_threads_count()
{
    const auto count = scheduler::get_threads_count();
    bool ran1 = false;
    bool ran2 = false;
    {
        static_thread<TEST_STACK_SIZE> t1(&end_now, &ran1, thread::priority(2), "t1");
        TEST_ASSERT_EQUAL(count + 1, scheduler::get_threads_count());
        {
            static_thread<TEST_STACK_SIZE> t2(&end_now, &ran2, thread::priority(2), "t2");
            TEST_ASSERT_EQUAL(count + 2, scheduler::get_threads_count());
            TEST_ASSERT_TRUE(test_wait_for([&]() { return ran1 && ran2; }, milliseconds(100)));
            // a static_thread that ended stays in the kernel until its object is destroyed
            TEST_ASSERT_EQUAL(count + 2, scheduler::get_threads_count());
        }
        TEST_ASSERT_EQUAL(count + 1, scheduler::get_threads_count());
    }
    TEST_ASSERT_EQUAL(count, scheduler::get_threads_count());
}

void busy_wait()
{
    // C++20 deprecates ++ on volatile objects, and using the value of an assignment to one
    for (volatile unsigned i = 0; i < 100000;)
    {
        i = i + 1;
    }
}

struct waker
{
    binary_semaphore sem;
    bool ran = false;
};

void acquire_then_end(waker* w)
{
    w->sem.acquire();
    w->ran = true;
    this_thread::terminate();
}

// a higher-priority thread made ready doesn't run until the scheduler is resumed
// (the values are only checked after resuming: a failed check doesn't return)
// The thread is woken from a semaphore, which defers it to the pending ready list:
// ESP-IDF's SMP kernel doesn't switch on resuming to a thread that was created, or
// notified, while the scheduler was suspended, only at the next tick.
void test_critical_section_suspends_switching()
{
    waker w;
    static_thread<TEST_STACK_SIZE> t(&acquire_then_end, &w,
                                     thread::priority(TEST_RUNNER_PRIORITY + 1), "high");
    TEST_ASSERT_EQUAL_INT(int(thread::state::blocked), int(t.get_state()));

    scheduler::critical_section cs;
    cs.lock();
    (void)w.sem.release();
    busy_wait();
    const bool ran_while_locked = w.ran;
    cs.unlock();
    // resuming switches to it right away
    const bool ran_after_unlock = w.ran;

    TEST_ASSERT_FALSE(ran_while_locked);
    TEST_ASSERT_TRUE(ran_after_unlock);
    TEST_ASSERT_EQUAL_INT(int(ENDED), int(t.get_state()));
}

// critical_section is Lockable
void test_critical_section_lock_guard()
{
    scheduler::critical_section cs;
    scheduler::state locked;
    {
        std::lock_guard<scheduler::critical_section> lock(cs);
        locked = scheduler::get_state();
    }
    TEST_ASSERT_EQUAL_INT(int(scheduler::state::suspended), int(locked));
    TEST_ASSERT_EQUAL_INT(int(scheduler::state::running), int(scheduler::get_state()));
}
} // namespace

TEST_GROUP(scheduler)
{
    RUN_TEST(test_state);
    RUN_TEST(test_threads_count);
    RUN_TEST(test_critical_section_suspends_switching);
    RUN_TEST(test_critical_section_lock_guard);
}
