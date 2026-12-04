// SPDX-License-Identifier: MIT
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
    TEST_ASSERT_EQUAL_INT(int(thread::state::terminated), int(t.get_state()));
    test_reap_threads();
}
} // namespace

TEST_GROUP(semaphore)
{
    RUN_TEST(test_binary_semaphore);
    RUN_TEST(test_counting_semaphore);
    RUN_TEST(test_isr_release_wakes_waiter);
}
