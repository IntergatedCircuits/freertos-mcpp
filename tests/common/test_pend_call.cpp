// SPDX-License-Identifier: MIT
#include "freertos/pend_call.hpp"
#include "freertos/semaphore.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>
#if ESP_PLATFORM
#include <freertos/timers.h>
#else
#include <timers.h>
#endif

using namespace freertos;
using namespace std::chrono;

#if (configUSE_TIMERS == 1)

namespace
{
// the free-function calls have no object, so they record into this
struct record
{
    binary_semaphore done;
    thread* ran_on = nullptr;
    void* ptr = nullptr;
    std::uint32_t value = 0;
    int signed_value = 0;
    unsigned calls = 0;

    void ran()
    {
        ran_on = thread::get_current();
        ++calls;
        done.release();
    }
} * current_record;

void check_ran_in_timer_service(const record& r)
{
    TEST_ASSERT_NOT_NULL(r.ran_on);
    TEST_ASSERT_TRUE(r.ran_on != thread::get_current());
#if (INCLUDE_xTimerGetTimerDaemonTaskHandle == 1)
    TEST_ASSERT_EQUAL_PTR(xTimerGetTimerDaemonTaskHandle(), r.ran_on);
#endif
}

void call_0()
{
    current_record->ran();
}

void call_1(std::uint32_t value)
{
    current_record->value = value;
    current_record->ran();
}

void call_1_typed(int value)
{
    current_record->signed_value = value;
    current_record->ran();
}

void call_2(void* ptr, std::uint32_t value)
{
    auto* r = static_cast<record*>(ptr);
    r->ptr = ptr;
    r->value = value;
    r->ran();
}

void call_2_typed(record* r, int value)
{
    r->ptr = r;
    r->signed_value = value;
    r->ran();
}

void test_no_argument()
{
    record r;
    current_record = &r;
    TEST_ASSERT_TRUE(pend_call(&call_0));
    TEST_ASSERT_TRUE(r.done.try_acquire_for(milliseconds(100)));
    check_ran_in_timer_service(r);

    // with a wait time, and from ISR
    TEST_ASSERT_TRUE(pend_call(&call_0, milliseconds(10)));
    TEST_ASSERT_TRUE(r.done.try_acquire_for(milliseconds(100)));
    bool pended = false;
    auto fn = [&]()
    {
        pended = pend_call(&call_0);
    };
    test_isr_run(fn);
    TEST_ASSERT_TRUE(pended);
    TEST_ASSERT_TRUE(r.done.try_acquire_for(milliseconds(100)));
    TEST_ASSERT_EQUAL(3, r.calls);
    check_ran_in_timer_service(r);
}

void test_one_argument()
{
    record r;
    current_record = &r;
    TEST_ASSERT_TRUE(pend_call(&call_1, std::uint32_t(0xdeadbeef)));
    TEST_ASSERT_TRUE(r.done.try_acquire_for(milliseconds(100)));
    TEST_ASSERT_EQUAL_HEX32(0xdeadbeef, r.value);
    check_ran_in_timer_service(r);

    r.ran_on = nullptr;
    TEST_ASSERT_TRUE(pend_call(&call_1_typed, -5, milliseconds(10)));
    TEST_ASSERT_TRUE(r.done.try_acquire_for(milliseconds(100)));
    TEST_ASSERT_EQUAL_INT(-5, r.signed_value);
    check_ran_in_timer_service(r);

    bool pended = false;
    auto fn = [&]()
    {
        pended = pend_call(&call_1_typed, 7);
    };
    test_isr_run(fn);
    TEST_ASSERT_TRUE(pended);
    TEST_ASSERT_TRUE(r.done.try_acquire_for(milliseconds(100)));
    TEST_ASSERT_EQUAL_INT(7, r.signed_value);
}

void test_two_arguments()
{
    record r;
    TEST_ASSERT_TRUE(pend_call(&call_2, static_cast<void*>(&r), std::uint32_t(42)));
    TEST_ASSERT_TRUE(r.done.try_acquire_for(milliseconds(100)));
    TEST_ASSERT_EQUAL_PTR(&r, r.ptr);
    TEST_ASSERT_EQUAL_UINT32(42, r.value);
    check_ran_in_timer_service(r);

    r.ran_on = nullptr;
    r.ptr = nullptr;
    TEST_ASSERT_TRUE(pend_call(&call_2_typed, &r, -42, milliseconds(10)));
    TEST_ASSERT_TRUE(r.done.try_acquire_for(milliseconds(100)));
    TEST_ASSERT_EQUAL_PTR(&r, r.ptr);
    TEST_ASSERT_EQUAL_INT(-42, r.signed_value);
    check_ran_in_timer_service(r);

    bool pended = false;
    auto fn = [&]()
    {
        pended = pend_call(&call_2_typed, &r, 9);
    };
    test_isr_run(fn);
    TEST_ASSERT_TRUE(pended);
    TEST_ASSERT_TRUE(r.done.try_acquire_for(milliseconds(100)));
    TEST_ASSERT_EQUAL_INT(9, r.signed_value);
}

struct blocker
{
    binary_semaphore entered;
    binary_semaphore go;
};

void block_timer_service(blocker* b, int)
{
    b->entered.release();
    b->go.acquire();
}

// with the timer service thread blocked, the queue fills up
void test_full_queue()
{
    blocker b;
    TEST_ASSERT_TRUE(pend_call(&block_timer_service, &b, 0));
    TEST_ASSERT_TRUE(b.entered.try_acquire_for(milliseconds(100)));

    record r;
    current_record = &r;
    unsigned accepted = 0;
    while (pend_call(&call_0))
    {
        ++accepted;
        TEST_ASSERT_LESS_THAN_UINT(1000, accepted);
    }
    TEST_ASSERT_GREATER_THAN_UINT(0, accepted);

    // waiting for room times out, and an ISR is refused as well
    const auto start = tick_timer::now();
    TEST_ASSERT_FALSE(pend_call(&call_0, milliseconds(5)));
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(5, (tick_timer::now() - start).count());
    bool pended = true;
    auto fn = [&]()
    {
        pended = pend_call(&call_0);
    };
    test_isr_run(fn);
    TEST_ASSERT_FALSE(pended);

    // the accepted calls all run once the service continues
    b.go.release();
    TEST_ASSERT_TRUE(test_wait_for([&]() { return r.calls == accepted; }, milliseconds(100)));
    this_thread::sleep_for(milliseconds(5));
    TEST_ASSERT_EQUAL(accepted, r.calls);
    TEST_ASSERT_TRUE(pend_call(&call_0));
    TEST_ASSERT_TRUE(test_wait_for([&]() { return r.calls == accepted + 1; }, milliseconds(100)));
}
} // namespace

TEST_GROUP(pend_call)
{
    RUN_TEST(test_no_argument);
    RUN_TEST(test_one_argument);
    RUN_TEST(test_two_arguments);
    RUN_TEST(test_full_queue);
}

#endif // (configUSE_TIMERS == 1)
