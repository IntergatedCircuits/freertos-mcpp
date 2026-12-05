// SPDX-License-Identifier: MIT
// Test platform adapter for the FreeRTOS POSIX port.
#include <cstdio>
#include <cstdlib>
#include "test_platform.hpp"
#if ESP_PLATFORM
#error "host only"
#endif
#include <semphr.h>
#include <task.h>

extern "C"
{
    // tests/host/port_shim.c
    extern volatile BaseType_t test_in_isr;
    extern volatile UBaseType_t test_interrupt_mask;
}

namespace
{
// the emulated ISR context: a thread with the unique top priority,
// so the library's portYIELD_FROM_ISR() calls switch back to it
StaticSemaphore_t request_buffer;
StaticSemaphore_t done_buffer;
SemaphoreHandle_t request;
SemaphoreHandle_t done;
void (*volatile isr_fn)(void*);
void* volatile isr_arg;
int exit_status = EXIT_FAILURE;

void isr_thread(void*)
{
    for (;;)
    {
        xSemaphoreTake(request, portMAX_DELAY);

        // block the tick signal, like an interrupt that preempts everything
        portDISABLE_INTERRUPTS();
        test_in_isr = pdTRUE;
        isr_fn(isr_arg);
        test_in_isr = pdFALSE;
        portENABLE_INTERRUPTS();

        xSemaphoreGive(done);
    }
}
} // namespace

void test_platform_init()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    request = xSemaphoreCreateBinaryStatic(&request_buffer);
    done = xSemaphoreCreateBinaryStatic(&done_buffer);
    static freertos::static_thread<TEST_STACK_SIZE> isr(&isr_thread, nullptr,
                                                        freertos::thread::priority::max(), "isr");
}

void test_set_thread_core(int)
{
    // single core
}

void test_isr_run(void (*fn)(void*), void* arg)
{
    isr_fn = fn;
    isr_arg = arg;
    xSemaphoreGive(request);
    xSemaphoreTake(done, portMAX_DELAY);
}

int test_interrupts_masked()
{
    return test_interrupt_mask != 0;
}

void test_exit(int failures)
{
    std::fflush(stdout);
    exit_status = (failures == 0) ? EXIT_SUCCESS : EXIT_FAILURE;

    // scheduler::start() returns to main(); this thread waits to be deleted
    vTaskEndScheduler();
    for (;;)
    {
    }
}

int test_result()
{
    return exit_status;
}
