// SPDX-License-Identifier: MIT
#include "freertos/condition_variable.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

using namespace freertos;
using namespace std::chrono;

#if (configUSE_MUTEXES == 1)

namespace
{
constexpr std::size_t WAITERS = 3;

struct fixture
{
    mutex m;
    condition_variable_any cv;
    unsigned waiting = 0;
    unsigned woken = 0;
    unsigned timed_out = 0;
    thread* first_woken = nullptr;
    tick_timer::duration wait_time = milliseconds(500);

    unsigned done() const { return woken + timed_out; }
};

void waiter(fixture* f)
{
    {
        unique_lock<mutex> lock(f->m);
        f->waiting++;
        const auto status = f->cv.wait_for(lock, f->wait_time);
        f->waiting--;
        if (status == cv_status::no_timeout)
        {
            if (f->woken++ == 0)
            {
                f->first_woken = thread::get_current();
            }
        }
        else
        {
            f->timed_out++;
        }
    }
    this_thread::terminate();
}

struct waiter_thread
{
    explicit waiter_thread(fixture& f, thread::priority prio = thread::priority(2))
        : thread_(&waiter, &f, prio, "waiter")
    {}

    static_thread<TEST_STACK_SIZE> thread_;
};

bool all_waiting(const fixture& f, unsigned count)
{
    return test_wait_for([&]() { return f.waiting == count; }, milliseconds(100));
}

bool all_done(const fixture& f, unsigned count)
{
    return test_wait_for([&]() { return f.done() == count; }, milliseconds(1000));
}

// R7: notify_all() used to wake only some of the waiters
void test_notify_all_wakes_every_waiter()
{
    fixture f;
    waiter_thread w1(f), w2(f), w3(f);
    TEST_ASSERT_TRUE(all_waiting(f, WAITERS));

    f.cv.notify_all();
    TEST_ASSERT_TRUE(all_done(f, WAITERS));
    TEST_ASSERT_EQUAL(WAITERS, f.woken);
    test_reap_threads();
}

// R7: a notify_all() right after a notify_one() was lost
void test_notify_one_then_all()
{
    fixture f;
    waiter_thread w1(f), w2(f), w3(f);
    TEST_ASSERT_TRUE(all_waiting(f, WAITERS));

    f.cv.notify_one();
    f.cv.notify_all();
    TEST_ASSERT_TRUE(all_done(f, WAITERS));
    TEST_ASSERT_EQUAL(WAITERS, f.woken);
    test_reap_threads();
}

void test_notify_one_wakes_one()
{
    fixture f;
    waiter_thread w1(f), w2(f);
    TEST_ASSERT_TRUE(all_waiting(f, 2));

    f.cv.notify_one();
    TEST_ASSERT_TRUE(all_done(f, 1));
    this_thread::sleep_for(milliseconds(20));
    TEST_ASSERT_EQUAL(1, f.woken);
    TEST_ASSERT_EQUAL(1, f.waiting);

    f.cv.notify_one();
    TEST_ASSERT_TRUE(all_done(f, 2));
    TEST_ASSERT_EQUAL(2, f.woken);
    test_reap_threads();
}

void test_notify_one_wakes_highest_priority()
{
    fixture f;
    waiter_thread low(f, thread::priority(2));
    TEST_ASSERT_TRUE(all_waiting(f, 1));
    waiter_thread high(f, thread::priority(3));
    TEST_ASSERT_TRUE(all_waiting(f, 2));

    f.cv.notify_one();
    TEST_ASSERT_TRUE(all_done(f, 1));
    TEST_ASSERT_EQUAL_PTR(static_cast<thread*>(&high.thread_), f.first_woken);

    f.cv.notify_one();
    TEST_ASSERT_TRUE(all_done(f, 2));
    test_reap_threads();
}

// a notification only affects the threads that are waiting at the time
void test_notify_without_waiters_is_lost()
{
    fixture f;
    f.wait_time = milliseconds(20);
    f.cv.notify_all();
    f.cv.notify_one();

    waiter_thread w(f);
    TEST_ASSERT_TRUE(all_done(f, 1));
    TEST_ASSERT_EQUAL(1, f.timed_out);
    test_reap_threads();
}

void test_notify_from_isr()
{
    fixture f;
    waiter_thread w1(f), w2(f);
    TEST_ASSERT_TRUE(all_waiting(f, 2));

    auto fn = [&f]()
    {
        f.cv.notify_all();
    };
    test_isr_run(fn);
    TEST_ASSERT_TRUE(all_done(f, 2));
    TEST_ASSERT_EQUAL(2, f.woken);
    test_reap_threads();
}

void test_wait_for_timeout()
{
    mutex m;
    condition_variable_any cv;
    unique_lock<mutex> lock(m);

    this_thread::sleep_for(tick_timer::duration(1));
    const auto start = tick_timer::now();
    TEST_ASSERT_TRUE(cv.wait_for(lock, milliseconds(10)) == cv_status::timeout);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(10, (tick_timer::now() - start).count());
    TEST_ASSERT_TRUE(lock.owns_lock());

    TEST_ASSERT_FALSE(cv.wait_for(lock, milliseconds(5), []() { return false; }));
    TEST_ASSERT_TRUE(cv.wait_for(lock, forever, []() { return true; }));
}
} // namespace

TEST_GROUP(condition_variable)
{
    RUN_TEST(test_notify_all_wakes_every_waiter);
    RUN_TEST(test_notify_one_then_all);
    RUN_TEST(test_notify_one_wakes_one);
    RUN_TEST(test_notify_one_wakes_highest_priority);
    RUN_TEST(test_notify_without_waiters_is_lost);
    RUN_TEST(test_notify_from_isr);
    RUN_TEST(test_wait_for_timeout);
}

#endif // (configUSE_MUTEXES == 1)
