// SPDX-License-Identifier: MIT
// Runtime test entry: the test runner is a thread, started by the library's scheduler wrapper.
#include "freertos/scheduler.hpp"
#include "test_platform.hpp"
#include "test_runner.hpp"
#include <unity.h>

freertos::scheduler::state test_scheduler_state_at_init;

namespace
{
std::size_t thread_count_at_start;

void runner(void*)
{
    // the threads that ended during startup (e.g. ESP-IDF's main task) mustn't count as
    // left behind by the first test
    test_reap_threads();

    UNITY_BEGIN();
    for (const test_group* group = test_group::first(); group != nullptr; group = group->next())
    {
        group->run();
    }
    test_exit(UNITY_END());
}
} // namespace

extern "C" void setUp(void)
{
    thread_count_at_start = freertos::scheduler::get_threads_count();
}

extern "C" void tearDown(void)
{
    // let the idle task clean up deleted threads
    freertos::this_thread::sleep_for(freertos::tick_timer::duration(5));
    TEST_ASSERT_EQUAL_MESSAGE(thread_count_at_start, freertos::scheduler::get_threads_count(),
                              "the test left threads behind");
}

namespace
{
void start_runner()
{
    test_platform_init();
    test_scheduler_state_at_init = freertos::scheduler::get_state();

    static freertos::static_thread<TEST_RUNNER_STACK_SIZE> runner_thread(
        &runner, nullptr, TEST_RUNNER_PRIORITY, "runner");
}
} // namespace

#if ESP_PLATFORM

// the scheduler is already running
extern "C" void app_main(void)
{
    start_runner();
}

#else

int main()
{
    start_runner();
    freertos::scheduler::start();
    return test_result();
}

#endif
