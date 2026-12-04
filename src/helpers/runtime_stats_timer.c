/**
 * @file      runtime_stats_timer.c
 * @brief     Zero-cost runtime stats timer
 *            The current implementation is specific to ARM Cortex Mx cores,
 *            but the concept is reusable on many targets where the OS timer counter is accessible.
 * @author    Benedek Kupper
 */
#include "FreeRTOS.h"
#include "task.h"

#ifdef portNVIC_INT_CTRL_REG /* Currently working detection of ARM Cortex Mx core */
#if (configGENERATE_RUN_TIME_STATS != 1)
#warning "Ensure that FreeRTOSConfig.h contains: #define configGENERATE_RUN_TIME_STATS 1"
#else
/* FreeRTOSConfig.h must also contain (the preprocessor can't check these):
 * #define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS ConfigureTimerForRunTimeStats
 * #define portGET_RUN_TIME_COUNTER_VALUE GetRuntimeCounterValueFromISR
 */
void ConfigureTimerForRunTimeStats(void);
uint32_t GetRuntimeCounterValueFromISR(void);

/* No generic header is available from ARM to include SysTick, so define it manually */
static struct
{
    volatile uint32_t CTRL;
    volatile uint32_t LOAD;
    volatile uint32_t VAL;
    volatile uint32_t CALIB;
}* const SysTick = (void*) 0xE000E010UL;

/* SCB->ICSR: SysTick exception pending bit */
#define ICSR_PENDSTSET (1UL << 26)

/**
 * @brief This is a tunable value, a tradeoff between resolution and long runtime without overflow.
 */
static const uint32_t TimerResolution = 100;

/**
 * @brief Empty funtion, the SysTick is configured by kernel when the scheduler is started.
 */
void ConfigureTimerForRunTimeStats(void)
{
}

/**
 * @brief Calculates the runtime counter by scaling up the tick timer,
 *        and adding the fractional value of the running timer. The resolution is controlled by
 *        @ref TimerResolution
 * @note  The OS is calling this function from ISR context, so only ISR API use is allowed.
 * @return The current virtual timer counter value.
 */
uint32_t GetRuntimeCounterValueFromISR(void)
{
    const uint32_t reload_value = SysTick->LOAD;
    TickType_t ticks;
    uint32_t elapsed_ticks;
    uint32_t count;

    /* the tick count and the counter must be read in the same tick period */
    do
    {
        ticks = xTaskGetTickCountFromISR();
        elapsed_ticks = (uint32_t)ticks;
        count = SysTick->VAL;
        if ((portNVIC_INT_CTRL_REG & ICSR_PENDSTSET) != 0)
        {
            /* the counter has reloaded, but the tick interrupt hasn't run yet
             * (e.g. it's masked by the caller): read the counter of the new period */
            count = SysTick->VAL;
            elapsed_ticks++;
        }
    }
    while (ticks != xTaskGetTickCountFromISR());

    /* SysTick counts down from LOAD to 0; LOAD is 24 bits wide,
     * so the product fits in 32 bits as long as TimerResolution < 256 */
    return (TimerResolution * elapsed_ticks) +
           (((reload_value - count) * TimerResolution) / (reload_value + 1));
}

#endif /* configGENERATE_RUN_TIME_STATS */
#endif /* portNVIC_INT_CTRL_REG */
