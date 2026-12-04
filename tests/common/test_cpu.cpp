// SPDX-License-Identifier: MIT
#include "freertos/cpu.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

using namespace freertos;

namespace
{
void test_is_in_isr()
{
    TEST_ASSERT_FALSE(this_cpu::is_in_isr());
    bool in_isr = false;
    auto fn = [&in_isr]()
    {
        in_isr = this_cpu::is_in_isr();
    };
    test_isr_run(fn);
    TEST_ASSERT_TRUE(in_isr);
}

// R12: locking the same critical_section twice in an ISR left interrupts masked
void test_critical_section_nests_in_isr()
{
    if (test_interrupts_masked() < 0)
    {
        TEST_IGNORE_MESSAGE("the platform can't observe interrupt masking");
    }
    cpu::critical_section cs;
    int masked[4] = {-1, -1, -1, -1};
    auto fn = [&]()
    {
        cs.lock();
        masked[0] = test_interrupts_masked();
        {
            lock_guard<cpu::critical_section> inner(cs);
            masked[1] = test_interrupts_masked();
        }
        masked[2] = test_interrupts_masked();
        cs.unlock();
        masked[3] = test_interrupts_masked();
    };
    test_isr_run(fn);
    TEST_ASSERT_EQUAL(1, masked[0]);
    TEST_ASSERT_EQUAL(1, masked[1]);
    TEST_ASSERT_EQUAL(1, masked[2]);
    TEST_ASSERT_EQUAL(0, masked[3]);
}

void test_critical_section_nests_in_thread()
{
    cpu::critical_section cs;
    {
        lock_guard<cpu::critical_section> outer(cs);
        lock_guard<cpu::critical_section> inner(cs);
    }
    // the scheduler still runs
    const auto start = tick_timer::now();
    this_thread::sleep_for(tick_timer::duration(2));
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(2, (tick_timer::now() - start).count());
}
} // namespace

TEST_GROUP(cpu)
{
    RUN_TEST(test_is_in_isr);
    RUN_TEST(test_critical_section_nests_in_isr);
    RUN_TEST(test_critical_section_nests_in_thread);
}
