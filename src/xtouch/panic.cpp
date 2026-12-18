// The stopping of the device.
//
// The device must never stop without saying why. The handler of the chip is
// put in place before the device does anything, so a stop that happens in the
// first moments is caught as well.
//
// The handler does not try to mend anything: the memory of the device may be
// in a sorry state when it runs. It says what happened, remembers it in the
// memory that is kept while the device is off, and starts the device again.
//
// The device knows on the next start that it stopped, and the screen says so
// with the code that brings the user to the page of the setup. The device
// does not go on stopping itself: the user sets it right and the device goes
// on with its work.

#include <Arduino.h>
#include <esp_attr.h>
#include <esp_debug_helpers.h>
#include <esp_heap_caps.h>
#include <esp_rom_sys.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdio.h>
#include <string.h>

#include "panic.h"

// The reason of the last start of the device.
//
// The library of the chip keeps it in a function that is weak, so the device
// can ask for it. The header of the library does not say so, and the device
// says it here.
extern "C" esp_reset_reason_t esp_reset_reason_get_hint(void);

// The flag and the words of the stopping.
//
// The memory of the clock is kept while the device is off, so the device
// knows on the next start that it stopped.
static RTC_DATA_ATTR uint32_t xtouchPanicFlag = 0;
static RTC_DATA_ATTR char xtouchPanicText[96] = {0};

// How many times the device has stopped without the user doing anything.
//
// The number is kept while the device is off. A device that stops again and
// again is a device that is broken in a way the user cannot mend from the
// page of the setup, and the device has to say so differently.
static RTC_DATA_ATTR uint32_t xtouchPanicCount = 0;

// Says how much memory the device has left.
//
// The number is said when the device stops: when it stops because it has no
// memory, that is the one thing that has to be seen.
//
// The number is said by the handler of the stop of the library of the C, and
// not here: the walk of the memory of the chip stops the device a second time
// when the memory of the chip is broken, and the reason of the first stop is
// more important than the number of the memory. The handler of the chip says
// the trace of the calls before the device comes here.
extern "C" void xtouch_panic_say_the_trace(void);

static void xtouch_panic_say_memory(void)
{
    esp_rom_printf("[XTouch][Panic] the heap has %d bytes\n",
                   (int)esp_get_free_heap_size());
}

// Keeps what happened, so the device knows it on the next start.
//
// The first thing that is said is the one that is kept: the stop of the chip
// says more than the stop that comes after it, because the stop of the chip
// is the one that has the reason in it.
static void xtouch_panic_record(int reason, const char *words)
{
    if (xtouchPanicFlag == XTOUCH_PANIC_NONE)
    {
        xtouchPanicFlag = (uint32_t)reason;

        snprintf(xtouchPanicText, sizeof(xtouchPanicText), "%s",
                 (words != NULL) ? words : "?");
    }

    xtouchPanicCount++;
}

// The stopping of the device.
//
// The words of the stopping are the only thing that says what went wrong,
// and the screen has no room for the whole of them: what is kept is the
// beginning of the words.
static void xtouch_panic_stop(const char *file, int line, const char *func, const char *words)
{
    xtouch_panic_record(XTOUCH_PANIC_ASSERT, words);

    if (xtouchPanicText[0] == '\0')
    {
        snprintf(xtouchPanicText, sizeof(xtouchPanicText), "%s:%d %s",
                 (file != NULL) ? file : "?", line, (words != NULL) ? words : "?");
    }

    esp_rom_printf("[XTouch][Panic] the device stopped in %s at the line %d: %s\n",
                   (func != NULL) ? func : "?", line, (words != NULL) ? words : "?");

    // The task that died, and how much of its stack was left.
    {
        TaskHandle_t task = xTaskGetCurrentTaskHandle();

        if (task != NULL)
        {
            const char *name = pcTaskGetName(task);

            esp_rom_printf("[XTouch][Panic] the task is %s and it has %d bytes of stack left\n",
                           (name != NULL) ? name : "?",
                           (int)uxTaskGetStackHighWaterMark(task));
        }
    }

    xtouch_panic_say_the_trace();

    xtouch_panic_say_memory();

    // The device starts again. The page of the setup is waiting on the other
    // side of the start, and the user can set the device right there.
    delay(200);
    esp_restart();
}

// The stop of the device, seen from the outside.
//
// The handler of the chip is called when the device stops. The link puts
// this one in front of it, so the device can remember what happened before
// the chip writes the reason of the stop in the log and starts the device
// again.
//
// The handler of the chip is called for the stop of the exception of the
// chip and for the stop of the library of the system: the assertion of the
// scheduler of the system goes this way, and not through the stop of the
// library of the C.
//
// The words of the stop of the chip are the ones of the chip itself: the
// device keeps a short word of its own, because the screen has no room for
// the whole of the reason.
extern "C" void __real_esp_panic_handler(void *info);
extern "C" void __wrap_esp_panic_handler(void *info)
{
    xtouch_panic_record(XTOUCH_PANIC_OTHER, "the chip stopped the device");

    esp_rom_printf("[XTouch][Panic] the chip stopped the device\n");

    // The task that died, and how much of its stack was left.
    //
    // The numbers are the ones that say what happened: a task whose stack is
    // empty has gone too deep, and a task whose stack is whole has died for
    // another reason. The name of the task says which one it was.
    {
        TaskHandle_t task = xTaskGetCurrentTaskHandle();

        if (task != NULL)
        {
            const char *name = pcTaskGetName(task);

            esp_rom_printf("[XTouch][Panic] the task is %s and it has %d bytes of stack left\n",
                            (name != NULL) ? name : "?",
                            (int)uxTaskGetStackHighWaterMark(task));
        }
    }

    // The handler of the chip writes the reason of the stop in the log, says
    // the trace of the calls that led to it, and starts the device again.
    //
    // The memory of the device is said by the handler of the stop of the
    // library of the C, which the handler of the chip reaches at its end: the
    // walk of the memory of a memory that is broken stops the device a second
    // time, and the trace of the calls is more important than the number of
    // the memory.
    __real_esp_panic_handler(info);
}

// The device was told to stop.
//
// The library of the chip calls this when it cannot go on: the library of
// the C calls it when a thing that has to be true is not true, and the
// library of the chip calls it when it gives up.
//
// The device says what it knows about its memory and starts again. The words
// of the stop are in the log of the device: the library of the C has already
// said them.
extern "C" void abort(void)
{
    xtouch_panic_stop("abort", 0, "abort", "the device was told to stop");
}

// The trace of the calls that led to the stop.
//
// The stop of the library of the C does not say who called it: the library
// only says that it cannot go on. The trace is what says it, and it is the
// only thing that tells the difference between a stop of the library and a
// stop of the chip.
//
// The trace is said with the printer of the chip itself: the memory of the
// device may be in a sorry state, and the ordinary printer may not be able to
// write anything.
extern "C" void xtouch_panic_say_the_trace(void)
{
    esp_rom_printf("[XTouch][Panic] the trace of the calls:\n");

    esp_backtrace_print(24);
}

// The memory of the device, said before the constructors of the program run.
//
// The constructors of the program run before the scheduler of the system
// starts, and the scheduler is the first thing that can go wrong. The number
// is said here so the reason of a stop that happens there is known.
__attribute__((constructor(65535))) static void xtouch_panic_constructor(void)
{
    esp_rom_printf("[XTouch][Trace] the heap before the constructors: %d bytes, the biggest piece is %d\n",
                   (int)esp_get_free_heap_size(),
                   (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
}

// Puts the handler of the stopping in place.
//
// The handler is in place from the first moment of the program: the call of
// the constructor is the one that matters, and this one is the one that a
// reader of the setup finds.
void xtouch_panic_install(void)
{
    // Nothing to do: the handler of the library of the chip is replaced by
    // the one of this file when the program is linked.
}

// True when the device stopped the last time it ran.
bool xtouch_panic_happened(void)
{
    if (xtouchPanicFlag != XTOUCH_PANIC_NONE)
    {
        return true;
    }

    // The device was stopped by something that is not an assertion: the
    // reason of the last start says so.
    return esp_reset_reason_get_hint() == ESP_RST_PANIC;
}

// The reason the device stopped the last time it ran.
int xtouch_panic_reason(void)
{
    if (xtouchPanicFlag != XTOUCH_PANIC_NONE)
    {
        return (int)xtouchPanicFlag;
    }

    return XTOUCH_PANIC_OTHER;
}

// The words of the stopping, as the device was told them.
const char *xtouch_panic_text(void)
{
    return xtouchPanicText;
}

// Forgets that the device stopped.
void xtouch_panic_forget(void)
{
    xtouchPanicFlag = XTOUCH_PANIC_NONE;
    xtouchPanicText[0] = '\0';
    xtouchPanicCount = 0;
}

// How many times the device has stopped without the user doing anything.
//
// The number is said when the device starts: a device that stops again and
// again is a device that is broken in a way the page of the setup cannot
// mend, and the user has to know that.
int xtouch_panic_count(void)
{
    return (int)xtouchPanicCount;
}
