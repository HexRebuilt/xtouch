#ifndef _XLCD_PANIC
#define _XLCD_PANIC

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

// The reasons the device may stop.
enum XTouchPanicReason
{
    // The device did not stop.
    XTOUCH_PANIC_NONE = 0,

    // A thing that has to be true was not.
    XTOUCH_PANIC_ASSERT = 1,

    // Something else.
    XTOUCH_PANIC_OTHER = 2,
};

// Puts the handler of the stopping in place.
//
// The call is made by a constructor of the program, because the device can
// stop before the first line of the setup is run: the scheduler of the
// system is the first thing that can go wrong.
void xtouch_panic_install(void);

// True when the device stopped the last time it ran.
bool xtouch_panic_happened(void);

// The reason the device stopped the last time it ran.
int xtouch_panic_reason(void);

// The words of the stopping, as the device was told them.
//
// The words are cut to the room they have: the screen of the device has no
// room for a whole story.
const char *xtouch_panic_text(void);

// Forgets that the device stopped.
//
// The device forgets it when the user has set it right: the page of the
// setup says so when the settings are good.
void xtouch_panic_forget(void);

// How many times the device has stopped without the user doing anything.
//
// The number is kept while the device is off, and it goes back to zero when
// the user stores the settings: the device has been set right.
int xtouch_panic_count(void);

#endif
