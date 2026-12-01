// The Arduino parts the user interface needs, for the host.
//
// The harness runs the very same user interface code the device runs, so
// only the few things the user interface asks of the framework have to be
// answered here.

#ifndef _XLCD_HOST_ARDUINO_H
#define _XLCD_HOST_ARDUINO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

    // The clock of the harness. It starts at a fixed moment, so the tests
    // that depend on the time behave the same every run.
    unsigned long millis(void);

    // Waits for a while. On the host it only gives the processor away, so
    // the tests do not take long.
    void delay(unsigned long milliseconds);

    // The number as text, the way the framework of the device writes it.
    void itoa(int value, char *result, int base);

#ifdef __cplusplus
}
#endif

// The macro of the framework that marks a string that stays in the flash.
#define F(text) (text)

#endif
