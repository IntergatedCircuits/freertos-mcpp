// SPDX-License-Identifier: MIT
#include "freertos/semaphore.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

using namespace freertos;
using namespace std::chrono;

namespace
{
std::uint32_t ticks_since(tick_timer::time_point start)
{
    // unsigned subtraction is wrap-safe
    return static_cast<std::uint32_t>((tick_timer::now() - start).count());
}

tick_timer::time_point tick_aligned_now()
{
    this_thread::sleep_for(tick_timer::duration(1));
    return tick_timer::now();
}

// R3: sub-tick durations used to truncate to 0 ticks
void test_sleep_for_rounds_up()
{
    auto start = tick_aligned_now();
    this_thread::sleep_for(microseconds(500));
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(1, ticks_since(start));

    binary_semaphore sem;
    start = tick_aligned_now();
    TEST_ASSERT_FALSE(sem.try_acquire_for(microseconds(1500)));
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(2, ticks_since(start));
}

// R2: a past deadline used to wrap to a (nearly) infinite wait
void test_past_deadline_returns_immediately()
{
    auto start = tick_aligned_now();
    this_thread::sleep_until(start - tick_timer::duration(10));
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(1, ticks_since(start));

    binary_semaphore sem;
    start = tick_aligned_now();
    TEST_ASSERT_FALSE(sem.try_acquire_until(start - milliseconds(10)));
    TEST_ASSERT_FALSE(sem.try_acquire_until(steady_clock::now() - milliseconds(10)));
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(1, ticks_since(start));
}

void test_future_deadline_waits()
{
    binary_semaphore sem;
    auto start = tick_aligned_now();
    TEST_ASSERT_FALSE(sem.try_acquire_until(start + milliseconds(20)));
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(20, ticks_since(start));
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(20 + TEST_TICK_SLACK, ticks_since(start));
}

// A1(b): deadlines are compared with a signed difference, so they survive the tick wrap
void test_deadline_across_tick_wrap()
{
    const auto now = tick_timer::now();
    const auto deadline = now + seconds(120);
#ifdef TEST_TICKS_BEFORE_WRAP
    // the configuration starts the tick count close to wrapping
    TEST_ASSERT_TRUE_MESSAGE(deadline < now, "the deadline should wrap the tick counter");
#endif
    const auto remaining = duration_until(deadline).count();
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(120000 - TEST_TICK_SLACK, remaining);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(120000, remaining);

    TEST_ASSERT_EQUAL_UINT32(0, duration_until(now - tick_timer::duration(1)).count());
    TEST_ASSERT_EQUAL_UINT32(0, duration_until(now - seconds(120)).count());
}

void test_now_in_isr()
{
    tick_timer::time_point in_isr;
    auto fn = [&in_isr]()
    {
        in_isr = tick_timer::now();
    };
    const auto before = tick_timer::now();
    test_isr_run(fn);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(1, static_cast<std::uint32_t>((in_isr - before).count()));
}
} // namespace

TEST_GROUP(tick_timer)
{
    RUN_TEST(test_sleep_for_rounds_up);
    RUN_TEST(test_past_deadline_returns_immediately);
    RUN_TEST(test_future_deadline_waits);
    RUN_TEST(test_deadline_across_tick_wrap);
    RUN_TEST(test_now_in_isr);
}
