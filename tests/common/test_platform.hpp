// SPDX-License-Identifier: MIT
// The interface that each runtime test platform (host, ESP-IDF) implements.
#ifndef FREERTOS_MCPP_TEST_PLATFORM_HPP
#define FREERTOS_MCPP_TEST_PLATFORM_HPP

#include "freertos/thread.hpp"

/// @brief  Stack size for the threads that tests create.
#ifndef TEST_STACK_SIZE_BYTES
#define TEST_STACK_SIZE_BYTES 4096
#endif
constexpr std::size_t TEST_STACK_SIZE = TEST_STACK_SIZE_BYTES;

/// @brief  Stack size of the test runner thread. The tests allocate thread objects
///         (with their stacks) on the runner's stack.
#ifndef TEST_RUNNER_STACK_SIZE_BYTES
#define TEST_RUNNER_STACK_SIZE_BYTES (8 * TEST_STACK_SIZE_BYTES)
#endif
constexpr std::size_t TEST_RUNNER_STACK_SIZE = TEST_RUNNER_STACK_SIZE_BYTES;

/// @brief  Priority of the test runner thread. The (emulated) ISR context is at the top
///         priority, one priority level is left between them for tests, and the timer
///         service thread is below the runner.
constexpr freertos::thread::priority TEST_RUNNER_PRIORITY{configMAX_PRIORITIES - 3};

/// @brief  The state of a static_thread that has ended by itself: it stays suspended
///         until its object is destroyed, which only the exit condition can tell apart.
#ifdef configTHREAD_EXIT_CONDITION_INDEX
constexpr freertos::thread::state ENDED = freertos::thread::state::terminated;
#else
constexpr freertos::thread::state ENDED = freertos::thread::state::suspended;
#endif

/// @brief  Whether threads can end by returning from their function, through
///         configTASK_RETURN_ADDRESS. ESP-IDF's ports don't use it; the host's POSIX port
///         doesn't either, and tests/host/task_return_shim.c adds it.
#if defined(configTASK_RETURN_ADDRESS) && !ESP_PLATFORM
#define TEST_THREAD_RETURN 1
#else
#define TEST_THREAD_RETURN 0
#endif

/// @brief  Tolerance for upper bounds on timing, in ticks (lower bounds are exact).
constexpr freertos::tick_timer::rep TEST_TICK_SLACK = 20;

/// @brief  Sets up the console and clocks, before the scheduler starts.
void test_platform_init();

/// @brief  Selects the core that the threads created from now on run on (SMP only).
///         The tests run with every thread on the runner's core, so the thread ordering
///         is the same as on a single core; @ref TEST_ANY_CORE lets the kernel choose.
constexpr int TEST_ANY_CORE = -1;
void test_set_thread_core(int core);

/// @brief  Runs a function in (real or emulated) interrupt context, and waits for it to return.
///         Call it from the test runner thread only.
void test_isr_run(void (*fn)(void*), void* arg);

template <typename F>
void test_isr_run(F& fn)
{
    test_isr_run([](void* f) { (*static_cast<F*>(f))(); }, &fn);
}

/// @brief  Reports whether interrupts are currently masked, as far as the
///         kernel's ISR masking API is concerned.
/// @return 1 if masked, 0 if not, -1 if the platform can't tell
int test_interrupts_masked();

/// @brief  Reports the result and terminates the run.
///         On host, it ends the scheduler, and main() returns @ref test_result().
[[noreturn]] void test_exit(int failures);

/// @brief  The result that main() returns after the scheduler has ended (host only).
/// @return EXIT_SUCCESS if all tests passed, EXIT_FAILURE otherwise
int test_result();

/// @brief  Lets the idle task clean up the dynamic threads that have ended by themselves.
///         (Static threads don't need it: their objects delete them.)
inline void test_reap_threads()
{
    freertos::this_thread::sleep_for(freertos::tick_timer::duration(5));
}

/// @brief  Waits until a condition holds, polling every tick.
/// @return true if it held within the timeout
template <typename Pred>
bool test_wait_for(Pred pred, freertos::tick_timer::duration timeout)
{
    const auto deadline = freertos::tick_timer::now() + timeout;
    while (!pred())
    {
        if (freertos::duration_until(deadline) == freertos::tick_timer::duration::zero())
        {
            return pred();
        }
        freertos::this_thread::sleep_for(freertos::tick_timer::duration(1));
    }
    return true;
}

#endif // FREERTOS_MCPP_TEST_PLATFORM_HPP
