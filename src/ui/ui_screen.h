#ifndef _UI_SCREEN_H
#define _UI_SCREEN_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"

// The screens of the device.
//
// The device has one pool of memory for the screen, and a screen of the 2.8
// inch takes a good part of it. A new screen is therefore built in the place
// of the old one: the old one is thrown away first, and the new one is
// built in the memory it left.
//
// Throwing a screen away has two traps in it, and both of them take the
// device down when they are ignored:
//
//   The framework cannot draw without a screen. The screen that is showing
//   cannot be thrown away while it is showing, so an empty screen has to
//   take its place first.
//
//   The framework keeps a note of the screen it is going to load, and it
//   walks over that note the next time a screen is loaded. A note that
//   points at the memory of a screen that is not there any more is a note
//   that points at nothing.

// An empty screen takes the place of the screen that is showing.
//
// The empty screen is given back, so the caller can throw it away when the
// next screen is on the screen. Nothing is given back when there is no room
// for the empty screen: the screen that is showing stays, because a screen
// that is not what the user asked for is better than a device that falls
// over.
lv_obj_t *ui_screen_empty_takes_the_place(void);

// Throws a screen away.
//
// The screen has to be off the screen already: the framework cannot do
// without a screen.
void ui_screen_throw_away(lv_obj_t *screen);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
