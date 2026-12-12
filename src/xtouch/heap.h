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

// Says every time that the chip cannot give a piece of its memory.
//
// The chip says nothing when an asking cannot be answered, and the one who
// asks does not always say it either: the library of the chip says that the
// handshake of TLS failed, and not how much memory it wanted. This is the
// door through which the failed asks come out.
//
// It is only for the builds that look for the reason of a failure.
#ifdef XTOUCH_DEBUG_HEAP

static void xtouch_heap_failed_allocation(size_t size, uint32_t caps, const char *functionName)
{
    ConsoleError.printf("[TRACE] the chip could not give %u bytes (the caps are %u, %s): "
                        "%d bytes free, %d in one piece\n",
                        (unsigned)size,
                        (unsigned)caps,
                        functionName != NULL ? functionName : "?",
                        (int)ESP.getFreeHeap(),
                        (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
}

// Opens the door of the failed asks.
//
// Returns true when the door is open.
static inline bool xtouch_heap_watch_failed_allocations(void)
{
    return heap_caps_register_failed_alloc_callback(xtouch_heap_failed_allocation) == ESP_OK;
}

#else

static inline bool xtouch_heap_watch_failed_allocations(void)
{
    return false;
}

#endif

// Tells what is left of the memory of the chip.
//
// The time is in the line as well: the start of the device is the part where
// the user waits, and the numbers say where the seconds went.
//
// The room that can hold a byte is told on its own, because it is much
// smaller than the room of the chip as a whole and it is the one that runs
// out first: the room of the chip as a whole is about a hundred kilobytes,
// the room that can hold a byte is about forty, and the first task of the
// system takes a third of it before the device is awake.
static inline void xtouch_heap_trace(const char *when)
{
#ifdef XTOUCH_HEAP_TRACE
    ConsoleError.printf("[TRACE] %s at %u ms: %d bytes free, %d in one piece, %d bytes that hold a byte, %d in one piece\n", when,
                        (unsigned)millis(),
                        (int)ESP.getFreeHeap(),
                        (int)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                        (int)heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
                        (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
#else
    (void)when;
#endif
}

#endif
