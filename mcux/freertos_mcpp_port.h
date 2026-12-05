/**
 * @file      freertos_mcpp_port.h
 * @brief     C preinclude for MCUXpresso SDK builds with a generated FreeRTOSConfig_Gen.h:
 *            declares the library functions that the generated FreeRTOS settings name
 *            (configTASK_RETURN_ADDRESS, portCONFIGURE_TIMER_FOR_RUN_TIME_STATS and
 *            portGET_RUN_TIME_COUNTER_VALUE), so that the kernel port can refer to them.
 */
#ifndef FREERTOS_MCPP_PORT_H_
#define FREERTOS_MCPP_PORT_H_

#if !defined(__ASSEMBLER__) && !defined(__IAR_SYSTEMS_ASM__) && !defined(__cplusplus)
#include <stdint.h>

void vTaskExitHandler(void);
void ConfigureTimerForRunTimeStats(void);
uint32_t GetRuntimeCounterValueFromISR(void);
#endif

#endif /* FREERTOS_MCPP_PORT_H_ */
