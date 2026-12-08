// The clock of the harness.
//
// The tests that depend on the time must behave the same every run, so the
// clock starts at a fixed moment and only moves when the test asks for it.

#include "Arduino.h"

#include <time.h>

static unsigned long harnessClock = 1000;

extern "C" {

unsigned long millis(void)
{
    return harnessClock;
}

void delay(unsigned long milliseconds)
{
    harnessClock += milliseconds;
}

// Moves the clock of the harness forward.
void harness_advance(unsigned long milliseconds)
{
    harnessClock += milliseconds;
}

} /*extern "C"*/

// The number as text, the way the framework of the device writes it.
void itoa(int value, char *result, int base)
{
    char buffer[34];
    int length = 0;
    int number = value;
    bool negative = number < 0 && base == 10;

    if (negative)
    {
        number = -number;
    }

    do
    {
        int digit = number % base;

        buffer[length++] = (char)(digit < 10 ? '0' + digit : 'A' + digit - 10);
        number /= base;
    } while (number > 0 && length < (int)sizeof(buffer) - 1);

    int at = 0;

    if (negative && at < base - 1)
    {
        result[at++] = '-';
    }

    while (length > 0 && at < base - 1)
    {
        result[at++] = buffer[--length];
    }

    result[at] = '\0';
}
