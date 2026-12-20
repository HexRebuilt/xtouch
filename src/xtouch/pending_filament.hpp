#ifndef _XLCD_PENDING_FILAMENT_HPP
#define _XLCD_PENDING_FILAMENT_HPP

// The filament commands that the page of the setup kept.
//
// The chip holds one secure connection at a time: while a browser is on the
// page of the setup, the printer is put on hold, and a command of the page
// cannot reach the printer. A command that could not go out is not lost: it
// is kept here and it goes out when the printer is reached again.
//
// The queue is a small row, and the commands come out in the order they were
// given. A command of a slot that already waits replaces it: the user chose
// the new filament for that slot, and the old choice is not worth sending.
// When the row is full, the oldest command falls out: the newest choice is
// the one the user wants the most.
//
// The rules are here, away from the lock, so that they can be tried on the
// host (test/native/pending_filament_test.cpp). The place of the device is
// in pending_filament.cpp, under a lock of the chip.

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "types.h"

// The number of the commands that can wait. The device has four AMS units
// with four slots each and one external spool; six places cover a whole
// visit of the page of the setup with room to spare.
#define XTOUCH_PENDING_FILAMENT_MAX 6

// The row of the kept commands.
typedef struct
{
    // The commands that wait, the oldest first.
    XTouchAmsFilamentSetting entries[XTOUCH_PENDING_FILAMENT_MAX];

    // The number of the commands that wait.
    size_t count;
} XTouchPendingFilaments;

// True when two settings are for the same slot.
static inline bool xtouch_pending_filament_same_slot(const XTouchAmsFilamentSetting *a,
                                                     const XTouchAmsFilamentSetting *b)
{
    return a != NULL && b != NULL &&
           a->ams_id == b->ams_id && a->slot_id == b->slot_id;
}

// Puts a command into the row.
//
// A command of a slot that already waits replaces it, and the place of the
// row does not change. When the row is full and the slot is new, the oldest
// command falls out.
//
// The answer is true when a command fell out of the row: the device says so,
// because a command that the user chose and that never goes out is a thing
// the user has to know of.
static inline bool xtouch_pending_filaments_put(XTouchPendingFilaments *kept,
                                                const XTouchAmsFilamentSetting *setting)
{
    if (kept == NULL || setting == NULL)
    {
        return false;
    }

    for (size_t i = 0; i < kept->count; i++)
    {
        if (xtouch_pending_filament_same_slot(&kept->entries[i], setting))
        {
            // The slot already waits: the new choice takes the old one.
            kept->entries[i] = *setting;
            return false;
        }
    }

    if (kept->count < XTOUCH_PENDING_FILAMENT_MAX)
    {
        kept->entries[kept->count] = *setting;
        kept->count++;
        return false;
    }

    // The row is full: the oldest command falls out and the new one takes
    // the end of the row.
    for (size_t i = 1; i < kept->count; i++)
    {
        kept->entries[i - 1] = kept->entries[i];
    }

    kept->entries[kept->count - 1] = *setting;
    return true;
}

// Takes the command that waited longest out of the row.
//
// The answer is false when the row is empty.
static inline bool xtouch_pending_filaments_take(XTouchPendingFilaments *kept,
                                                 XTouchAmsFilamentSetting *out)
{
    if (kept == NULL || kept->count == 0)
    {
        return false;
    }

    if (out != NULL)
    {
        *out = kept->entries[0];
    }

    for (size_t i = 1; i < kept->count; i++)
    {
        kept->entries[i - 1] = kept->entries[i];
    }

    kept->count--;

    return true;
}

// The number of the commands that wait.
static inline size_t xtouch_pending_filaments_count(const XTouchPendingFilaments *kept)
{
    return kept != NULL ? kept->count : 0;
}

#ifdef __cplusplus
extern "C"
{
#endif

    // Puts a filament command into the place of the device.
    //
    // The place is written by the task of the main loop (the command of the
    // page that could not go out) and it is read by the task of the try (the
    // flush at the connection that is made after the browser is gone).
    void xtouch_pending_filament_put(const XTouchAmsFilamentSetting *setting);

    // Takes a kept filament command out of the place of the device.
    //
    // The answer is false when no command waits.
    bool xtouch_pending_filament_take(XTouchAmsFilamentSetting *out);

    // The number of the filament commands that wait.
    size_t xtouch_pending_filament_count(void);

#ifdef __cplusplus
}
#endif

#endif