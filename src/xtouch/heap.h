#ifndef _XLCD_HEAP
#define _XLCD_HEAP

// The memory of the chip.
//
// The memory of the device is small and everything that asks for it takes a
// piece: the network of the user, the tasks, the reader of the message of
// the printer and the two connections of TLS. A connection of TLS wants two
// pieces of sixteen kilobytes in one piece each, so the order of the asking
// matters more than the amount.
//
// The numbers are worth writing down: they are the only way to know what
// fits, and a device that does not say anything about its memory can only
// be guessed at.

#include <Arduino.h>
#include <esp_heap_caps.h>

#include "xtouch/debug.h"

// The room that is left in the pool of the screen.
static inline void xtouch_heap_check(const char *when)
{
#ifdef XTOUCH_HEAP_TRACE
    ConsoleError.printf("[TRACE] the memory of the chip is checked (%s)\n", when);
    heap_caps_check_integrity_all(false);
#else
    (void)when;
#endif
}

// Tells what is left of the memory of the chip.
//
// The time is in the line as well: the start of the device is the part where
// the user waits, and the numbers say where the seconds went.
static inline void xtouch_heap_trace(const char *when)
{
#ifdef XTOUCH_HEAP_TRACE
    ConsoleError.printf("[TRACE] %s at %u ms: %d bytes free, %d in one piece\n", when,
                        (unsigned)millis(),
                        (int)ESP.getFreeHeap(),
                        (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
#else
    (void)when;
#endif
}

#endif
