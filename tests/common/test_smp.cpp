// SPDX-License-Identifier: MIT
// Multi-core cases: threads on the runner's core (0) and on another core (1).
#include <cstring>
#include <new>
#include "freertos/cpu.hpp"
#include "freertos/scheduler.hpp"
#include "freertos/semaphore.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

#if (configNUMBER_OF_CORES > 1)

using namespace freertos;
using namespace std::chrono;

namespace
{
constexpr int OTHER_CORE = 1;
constexpr unsigned INCREMENTS = 20000;
constexpr unsigned char FILL = 0xa5;

/// @brief  Creates the threads of a scope on the other core.
struct on_other_core
{
    on_other_core() { test_set_thread_core(OTHER_CORE); }
    ~on_other_core() { test_set_thread_core(0); }
};

struct contention
{
    cpu::critical_section cs;
    volatile bool go = false;
    volatile unsigned counter = 0;
    volatile bool inside = false;
    volatile bool overlapped = false;
    binary_semaphore done;
};

void increment(contention& c)
{
    for (unsigned i = 0; i < INCREMENTS; ++i)
    {
        lock_guard<cpu::critical_section> lock(c.cs);
        if (c.inside)
        {
            c.overlapped = true;
        }
        c.inside = true;
        // a non-atomic read-modify-write, which only the lock protects
        const unsigned value = c.counter;
        c.counter = value + 1;
        c.inside = false;
    }
}

void increment_on_other_core(contention* c)
{
    while (!c->go)
    {
    }
    increment(*c);
    c->done.release();
    this_thread::terminate();
}

// R13: the ESP-IDF critical_section excludes the other core (spinlock),
// and nests (the lock_guard inside thread code that is already locked)
void test_critical_section_excludes_other_core()
{
    contention c;
    {
        on_other_core pin;
        static_thread<TEST_STACK_SIZE> t(&increment_on_other_core, &c, thread::priority(2),
                                         "contend");
        c.go = true;
        increment(c);
        TEST_ASSERT_TRUE(c.done.try_acquire_for(seconds(10)));
    }
    TEST_ASSERT_FALSE(c.overlapped);
    TEST_ASSERT_EQUAL_UINT32(2 * INCREMENTS, c.counter);
}

struct spinner
{
    volatile bool running = false;
    volatile unsigned long spins = 0;
};

void spin(spinner* s)
{
    s->running = true;
    for (;;)
    {
        s->spins = s->spins + 1;
    }
}

// R30: destroying the object of a thread that is running on another core waits until
// the thread is off its core, then deletes it right away, without the idle task
void test_destroy_thread_running_on_other_core()
{
    using thread_type = static_thread<TEST_STACK_SIZE>;
    alignas(thread_type) static unsigned char storage[sizeof(thread_type)];

    const auto count = scheduler::get_threads_count();
    for (int i = 0; i < 10; ++i)
    {
        spinner s;
        thread_type* t;
        {
            on_other_core pin;
            t = ::new (storage) thread_type(&spin, &s, thread::priority(2), "spin");
        }
        TEST_ASSERT_TRUE(test_wait_for([&]() { return s.running; }, milliseconds(100)));
        TEST_ASSERT_EQUAL_INT(int(thread::state::running), int(t->get_state()));

        t->~thread_type();
        TEST_ASSERT_EQUAL(count, scheduler::get_threads_count());
        const unsigned long spins = s.spins;
        std::memset(storage, FILL, sizeof(storage));
        this_thread::sleep_for(milliseconds(5));
        TEST_ASSERT_EQUAL_UINT32(spins, s.spins);
        for (auto b : storage)
        {
            TEST_ASSERT_EQUAL_HEX8(FILL, b);
        }
    }
}

#ifdef configTHREAD_EXIT_CONDITION_INDEX

void end_right_away(binary_semaphore* started)
{
    started->release();
    this_thread::terminate();
}

// R30: the thread signals its exit before it suspends itself, so join() may return
// while the thread still runs on the other core; destroying the object right after
// must wait for that
void test_join_and_destroy_across_cores()
{
    using thread_type = static_thread<TEST_STACK_SIZE>;
    alignas(thread_type) static unsigned char storage[sizeof(thread_type)];

    const auto count = scheduler::get_threads_count();
    for (int i = 0; i < 50; ++i)
    {
        binary_semaphore started;
        thread_type* t;
        {
            on_other_core pin;
            t = ::new (storage) thread_type(&end_right_away, &started, thread::priority(2), "end");
        }
        t->join();
        TEST_ASSERT_TRUE(started.try_acquire());
        t->~thread_type();
        TEST_ASSERT_EQUAL(count, scheduler::get_threads_count());
        std::memset(storage, FILL, sizeof(storage));
    }
    this_thread::sleep_for(milliseconds(5));
    for (auto b : storage)
    {
        TEST_ASSERT_EQUAL_HEX8(FILL, b);
    }
}

#endif // configTHREAD_EXIT_CONDITION_INDEX
} // namespace

TEST_GROUP(smp)
{
    RUN_TEST(test_critical_section_excludes_other_core);
    RUN_TEST(test_destroy_thread_running_on_other_core);
#ifdef configTHREAD_EXIT_CONDITION_INDEX
    RUN_TEST(test_join_and_destroy_across_cores);
#endif
}

#endif // (configNUMBER_OF_CORES > 1)
