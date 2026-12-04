// SPDX-License-Identifier: MIT
#include <cstring>
#include <new>
#include "freertos/pend_call.hpp"
#include "freertos/semaphore.hpp"
#include "freertos/timed_service.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

using namespace freertos;
using namespace std::chrono;

#if (configUSE_TIMERS == 1)

namespace
{
void count_expiry(timed_service* t)
{
    ++*static_cast<unsigned*>(t->get_owner());
}

// D3: the name argument was ignored
void test_name_and_one_shot()
{
    unsigned count = 0;
    timed_service t(&count_expiry, &count, milliseconds(10), false, "oneshot");
    TEST_ASSERT_EQUAL_STRING("oneshot", t.get_name());
    TEST_ASSERT_FALSE(t.is_active());

    TEST_ASSERT_TRUE(t.start());
    // the timer service thread (below the runner's priority) starts it
    this_thread::sleep_for(milliseconds(5));
    TEST_ASSERT_TRUE(t.is_active());
    TEST_ASSERT_EQUAL(0, count);
    TEST_ASSERT_TRUE(test_wait_for([&]() { return count == 1; }, milliseconds(100)));
    this_thread::sleep_for(milliseconds(20));
    TEST_ASSERT_EQUAL(1, count);
}

void test_reloading_from_isr()
{
    unsigned count = 0;
    timed_service t(&count_expiry, &count, milliseconds(5), true);
    bool started = false;
    auto fn = [&]()
    {
        started = t.start();
    };
    test_isr_run(fn);
    TEST_ASSERT_TRUE(started);
    TEST_ASSERT_TRUE(test_wait_for([&]() { return count >= 3; }, milliseconds(100)));
    TEST_ASSERT_TRUE(t.stop(milliseconds(10)));
}

// R8: the destructor returned before the timer service thread deleted the timer,
// so it kept using the object's memory
void test_destructor_waits_for_deletion()
{
    alignas(timed_service) unsigned char storage[sizeof(timed_service)];
    unsigned count = 0;
    for (int i = 0; i < 3; ++i)
    {
        auto* t = new (storage) timed_service(&count_expiry, &count, milliseconds(50), true);
        TEST_ASSERT_TRUE(t->start());
        t->~timed_service();
        // reuse the memory, as the next object in it would
        std::memset(storage, 0xa5, sizeof(storage));
        this_thread::sleep_for(milliseconds(5));
    }
    this_thread::sleep_for(milliseconds(60));
    TEST_ASSERT_EQUAL(0, count);
}

struct worker
{
    binary_semaphore done;
    thread* ran_on = nullptr;
    std::uint32_t arg = 0;

    void run()
    {
        ran_on = thread::get_current();
        done.release();
    }
    void run_with(std::uint32_t value)
    {
        arg = value;
        run();
    }
};

// R24: member functions are bound at compile time
void test_pend_call_member()
{
    worker w;
    TEST_ASSERT_TRUE(pend_call(w, member_function<decltype(&worker::run), &worker::run>{}));
    TEST_ASSERT_TRUE(w.done.try_acquire_for(milliseconds(100)));
    TEST_ASSERT_NOT_NULL(w.ran_on);
    TEST_ASSERT_TRUE(w.ran_on != thread::get_current());

    bool pended = false;
    auto fn = [&]()
    {
        pended =
            pend_call(w, member_function<decltype(&worker::run_with), &worker::run_with>{}, 42u);
    };
    test_isr_run(fn);
    TEST_ASSERT_TRUE(pended);
    TEST_ASSERT_TRUE(w.done.try_acquire_for(milliseconds(100)));
    TEST_ASSERT_EQUAL_UINT32(42, w.arg);
}

struct runner_object
{
    worker* w;
    void run()
    {
        w->run();
        this_thread::terminate();
    }
};

void test_thread_member_entry()
{
    worker w;
    runner_object obj{&w};
    static_thread<TEST_STACK_SIZE> t(
        obj, member_function<decltype(&runner_object::run), &runner_object::run>{},
        thread::priority(2), "member");
    TEST_ASSERT_TRUE(w.done.try_acquire_for(milliseconds(100)));
    TEST_ASSERT_EQUAL_PTR(static_cast<thread*>(&t), w.ran_on);
    test_reap_threads();
}
} // namespace

TEST_GROUP(timed_service)
{
    RUN_TEST(test_name_and_one_shot);
    RUN_TEST(test_reloading_from_isr);
    RUN_TEST(test_destructor_waits_for_deletion);
    RUN_TEST(test_pend_call_member);
    RUN_TEST(test_thread_member_entry);
}

#endif // (configUSE_TIMERS == 1)
