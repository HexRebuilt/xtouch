#ifndef _XLCD_STATUS_PUBLISH
#define _XLCD_STATUS_PUBLISH

// What the screen of the device is told about the printer.
//
// The screen does not look at the state of the printer by itself: it waits to
// be told. Every source of the status fills the model of the printer and has
// to say so, or the screen keeps showing the numbers it was built with and
// the user thinks the printer has stopped reporting.
//
// The sources of the status fill the model from their own task, and the
// screen is drawn by the task of the user. The source therefore leaves a word
// here, and the task of the user tells the screen when it comes round again:
// the framework of the screen belongs to that task alone.
//
// The printer's own MQTT tells the screen itself, message by message, the way
// it always did. The other sources (the API of BambuBuddy, the broker of the
// user) fill the model in one go and leave the word here.

// Says that the state of the printer has changed.
//
// It is said from the task of the source, and it says nothing to the screen.
void xtouch_status_changed(void);

// Takes the word of the change, if there is one.
//
// It is asked from the task of the user, and it is the only place where the
// screen is told. The word is taken, so the screen is told once and not
// twice.
bool xtouch_status_take_the_change(void);

// Tells the screen what the state of the printer is.
//
// The values are the ones of the model of the printer, so every source tells
// the screen the same way and the screen is the same whichever source is in
// use.
void xtouch_status_publish(void);

#endif
