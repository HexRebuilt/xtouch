// The filament commands that the page of the setup kept.
//
// The place of the device is written by the task of the main loop (the
// command of the page that could not go out while the printer was put on
// hold) and it is read by the task of the try (the flush at the connection
// that is made after the browser is gone) and by the watch of the main loop.
//
// The copy is made under a lock of the chip, the way the pair of the instance
// is kept (instance_pair.cpp): the row is small and the lock is short, and a
// reader that took the row while a command was put into it could take half of
// one command and half of another.

#include <freertos/FreeRTOS.h>

#include "debug.h"
#include "pending_filament.hpp"

static portMUX_TYPE xtouchPendingFilamentMux = portMUX_INITIALIZER_UNLOCKED;

// The row is zero at the birth of the program: no command waits.
static XTouchPendingFilaments xtouchPendingFilaments;

extern "C" void xtouch_pending_filament_put(const XTouchAmsFilamentSetting *setting)
{
    if (setting == NULL)
    {
        return;
    }

    bool dropped = false;

    portENTER_CRITICAL(&xtouchPendingFilamentMux);
    dropped = xtouch_pending_filaments_put(&xtouchPendingFilaments, setting);
    portEXIT_CRITICAL(&xtouchPendingFilamentMux);

    if (dropped)
    {
        // The row was full: the oldest command fell out. The device says so,
        // away from the lock: a word on the wire inside a lock of the chip is
        // a long time for the whole device.
        ConsoleError.println(F("[XTouch][Kept] The row of the kept commands was full; "
                               "the oldest command fell out"));
    }
}

extern "C" bool xtouch_pending_filament_take(XTouchAmsFilamentSetting *out)
{
    bool taken;

    portENTER_CRITICAL(&xtouchPendingFilamentMux);
    taken = xtouch_pending_filaments_take(&xtouchPendingFilaments, out);
    portEXIT_CRITICAL(&xtouchPendingFilamentMux);

    return taken;
}

extern "C" size_t xtouch_pending_filament_count(void)
{
    size_t count;

    portENTER_CRITICAL(&xtouchPendingFilamentMux);
    count = xtouch_pending_filaments_count(&xtouchPendingFilaments);
    portEXIT_CRITICAL(&xtouchPendingFilamentMux);

    return count;
}