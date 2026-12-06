#ifndef _XLCD_POOL
#define _XLCD_POOL

// The memory of the screen.
//
// The framework of the screen has one pool of memory. Everything that is on
// the screen at the same time has to fit in it: the panels that live on the
// top layer for as long as the device is on, the screen the user is looking
// at and the screen of the portal.
//
// The pool is a piece of the static memory of the firmware, and the static
// memory of the firmware and the heap of the chip share one piece of RAM.
// The numbers of the pool are therefore worth writing down: they are the
// only way to know what fits, and a device that does not say anything about
// its memory can only be guessed at.

#include <lvgl.h>
#include <stdint.h>
#include <stdio.h>

// How much of the pool of the screen is taken.
static inline void xtouch_pool_trace(const char *when)
{
#ifdef XTOUCH_HEAP_TRACE
    lv_mem_monitor_t monitor;

    lv_mem_monitor(&monitor);

    // The trace goes to the console of the device with the ordinary
    // printing, because the files of the user interface are built as C and
    // the object of the serial port of the framework is not there in C.
    printf("[TRACE] the pool of the screen (%s): %d bytes, %d used, %d free\n",
           when,
           (int)monitor.total_size,
           (int)(monitor.total_size - monitor.free_size),
           (int)monitor.free_size);
#else
    (void)when;
#endif
}

// The room that is left in the pool of the screen.
static inline uint32_t xtouch_pool_free(void)
{
    lv_mem_monitor_t monitor;

    lv_mem_monitor(&monitor);

    return monitor.free_size;
}

#endif
