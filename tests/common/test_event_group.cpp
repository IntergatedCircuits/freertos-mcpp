// SPDX-License-Identifier: MIT
#include "freertos/event_group.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

using namespace freertos;
using namespace std::chrono;

namespace
{
const events flag_a{1 << 0};
const events flag_b{1 << 1};
const events flag_ab = flag_a | flag_b;

// R9: a timed out wait_all returned the partially set flags
void test_wait_all_timeout_returns_zero()
{
    event_group eg;
    eg.set(flag_a);

    TEST_ASSERT_EQUAL(0, eg.wait_all_for(flag_ab, milliseconds(5)).value());
    TEST_ASSERT_EQUAL(0, eg.shared_wait_all_for(flag_ab, milliseconds(5)).value());
    // a failed wait doesn't consume the flags
    TEST_ASSERT_EQUAL(flag_a.value(), eg.get().value());

    eg.set(flag_b);
    TEST_ASSERT_EQUAL(flag_ab.value(), eg.wait_all_for(flag_ab, milliseconds(5)).value());
    TEST_ASSERT_EQUAL(0, eg.get().value());
}

void test_wait_any()
{
    event_group eg;
    TEST_ASSERT_EQUAL(0, eg.wait_any_for(flag_ab, milliseconds(5)).value());
    eg.set(flag_b);
    TEST_ASSERT_EQUAL(flag_b.value(), eg.shared_wait_any_for(flag_ab, milliseconds(5)).value());
    TEST_ASSERT_EQUAL(flag_b.value(), eg.wait_any_for(flag_ab, milliseconds(5)).value());
    TEST_ASSERT_EQUAL(0, eg.get().value());
}

// R10: set() and clear() from an ISR report whether the deferred request was queued
void test_set_and_clear_from_isr()
{
#if (configUSE_TIMERS == 1)
    event_group eg;
    bool set = false;
    auto set_fn = [&]()
    {
        set = eg.set(flag_a);
    };
    test_isr_run(set_fn);
    TEST_ASSERT_TRUE(set);
    // the timer service thread applies it
    TEST_ASSERT_EQUAL(flag_a.value(), eg.shared_wait_any_for(flag_a, milliseconds(100)).value());

    bool cleared = false;
    auto clear_fn = [&]()
    {
        cleared = eg.clear(flag_a);
    };
    test_isr_run(clear_fn);
    TEST_ASSERT_TRUE(cleared);
    this_thread::sleep_for(milliseconds(5));
    TEST_ASSERT_EQUAL(0, eg.get().value());
#else
    TEST_IGNORE_MESSAGE("needs configUSE_TIMERS");
#endif
}

void test_events_max_excludes_os_byte()
{
    constexpr auto bits = sizeof(events::value_type) * 8;
    TEST_ASSERT_TRUE(events::max().value() == (events::value_type(1) << (bits - 8)) - 1);
}
} // namespace

TEST_GROUP(event_group)
{
    RUN_TEST(test_wait_all_timeout_returns_zero);
    RUN_TEST(test_wait_any);
    RUN_TEST(test_set_and_clear_from_isr);
    RUN_TEST(test_events_max_excludes_os_byte);
}
