// SPDX-License-Identifier: MIT
// Test platform adapter for ESP-IDF: interrupt context is the esp_timer interrupt,
// and the threads that the tests create are pinned to a core.
#include <cstdio>
#include "test_platform.hpp"
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

namespace
{
esp_timer_handle_t isr_timer;
StaticSemaphore_t done_buffer;
SemaphoreHandle_t done;
void (*volatile isr_fn)(void*);
void* volatile isr_arg;

// tskNO_AFFINITY until the tests start, so the system's own tasks aren't affected
volatile BaseType_t thread_core = tskNO_AFFINITY;

void isr_callback(void*)
{
    isr_fn(isr_arg);

    BaseType_t needs_yield = pdFALSE;
    xSemaphoreGiveFromISR(done, &needs_yield);
    if (needs_yield)
    {
        esp_timer_isr_dispatch_need_yield();
    }
}

BaseType_t pick_core(BaseType_t requested)
{
    return (requested == tskNO_AFFINITY) ? thread_core : requested;
}
} // namespace

// The library creates threads without affinity. The common tests expect the ordering of a
// single core (a new lower priority thread doesn't run until the runner blocks), so they
// are pinned to the runner's core, unless a test selects another one.
extern "C"
{
    TaskHandle_t __real_xTaskCreateStaticPinnedToCore(TaskFunction_t code, const char* name,
                                                      uint32_t depth, void* param, UBaseType_t prio,
                                                      StackType_t* stack, StaticTask_t* tcb,
                                                      BaseType_t core);
    TaskHandle_t __wrap_xTaskCreateStaticPinnedToCore(TaskFunction_t code, const char* name,
                                                      uint32_t depth, void* param, UBaseType_t prio,
                                                      StackType_t* stack, StaticTask_t* tcb,
                                                      BaseType_t core);
    BaseType_t __real_xTaskCreatePinnedToCore(TaskFunction_t code, const char* name, uint32_t depth,
                                              void* param, UBaseType_t prio, TaskHandle_t* created,
                                              BaseType_t core);
    BaseType_t __wrap_xTaskCreatePinnedToCore(TaskFunction_t code, const char* name, uint32_t depth,
                                              void* param, UBaseType_t prio, TaskHandle_t* created,
                                              BaseType_t core);

    TaskHandle_t __wrap_xTaskCreateStaticPinnedToCore(TaskFunction_t code, const char* name,
                                                      uint32_t depth, void* param, UBaseType_t prio,
                                                      StackType_t* stack, StaticTask_t* tcb,
                                                      BaseType_t core)
    {
        return __real_xTaskCreateStaticPinnedToCore(code, name, depth, param, prio, stack, tcb,
                                                    pick_core(core));
    }

    BaseType_t __wrap_xTaskCreatePinnedToCore(TaskFunction_t code, const char* name, uint32_t depth,
                                              void* param, UBaseType_t prio, TaskHandle_t* created,
                                              BaseType_t core)
    {
        return __real_xTaskCreatePinnedToCore(code, name, depth, param, prio, created,
                                              pick_core(core));
    }
}

void test_platform_init()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    done = xSemaphoreCreateBinaryStatic(&done_buffer);

    esp_timer_create_args_t args{};
    args.callback = &isr_callback;
    args.dispatch_method = ESP_TIMER_ISR;
    args.name = "test_isr";
    ESP_ERROR_CHECK(esp_timer_create(&args, &isr_timer));

    // app_main runs on core 0
    thread_core = 0;
}

void test_set_thread_core(int core)
{
    thread_core = (core < 0) ? tskNO_AFFINITY : core;
}

void test_isr_run(void (*fn)(void*), void* arg)
{
    isr_fn = fn;
    isr_arg = arg;
    ESP_ERROR_CHECK(esp_timer_start_once(isr_timer, 10));
    xSemaphoreTake(done, portMAX_DELAY);
}

int test_interrupts_masked()
{
    // the interrupt level of the port's critical sections isn't observable portably
    return -1;
}

void test_exit(int failures)
{
    // tests/esp-idf/run_qemu.py waits for this line
    std::printf("\nFREERTOS_MCPP_TEST_RESULT: %s (%d failures)\n",
                (failures == 0) ? "PASS" : "FAIL", failures);
    std::fflush(stdout);
    for (;;)
    {
        vTaskDelay(portMAX_DELAY);
    }
}
