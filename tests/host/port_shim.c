/* SPDX-License-Identifier: MIT */
/* Additions to the FreeRTOS POSIX port that the library and the tests need. */
#include <stdio.h>
#include <stdlib.h>

#include "FreeRTOS.h"

/* Set while a callback runs in emulated interrupt context. */
volatile BaseType_t test_in_isr = pdFALSE;

BaseType_t xPortIsInsideInterrupt(void)
{
    return test_in_isr;
}

void test_config_assert(const char* file, int line)
{
    fprintf(stderr, "configASSERT failed: %s:%d\n", file, line);
    fflush(stderr);
    _Exit(EXIT_FAILURE);
}

/* The POSIX port's ISR interrupt masking does nothing, as signal handlers run masked.
 * The runtime tests link with --wrap for these, to emulate a mask register they can check. */
volatile UBaseType_t test_interrupt_mask = 0;

UBaseType_t __wrap_xPortSetInterruptMask(void);
void __wrap_vPortClearInterruptMask(UBaseType_t mask);

UBaseType_t __wrap_xPortSetInterruptMask(void)
{
    UBaseType_t previous = test_interrupt_mask;
    test_interrupt_mask = 1;
    return previous;
}

void __wrap_vPortClearInterruptMask(UBaseType_t mask)
{
    test_interrupt_mask = mask;
}
