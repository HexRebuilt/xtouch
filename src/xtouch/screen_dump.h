#ifndef _XLCD_SCREEN_DUMP
#define _XLCD_SCREEN_DUMP

// The screen of the device, written to the serial port.
//
// The device shows its screen on a panel of 320 by 240 pixels, and the only
// way to look at that panel is to be in front of it. The portal can show the
// screen of the device to a browser, but the browser has to reach the device
// over the network, and the network of the user is not always there.
//
// The pieces of the screen are therefore written to the serial port as well,
// in the build of the test. The machine that is beside the device reads the
// line of the serial port and puts the pieces together into a picture, so
// that the picture of the screen of the chip can be looked at without the
// network.
//
// This is a tool of the test and it is not in the firmware that ships: the
// line of the serial port is the task of the network of the chip, and a
// picture of the screen is a lot of writing for the radio.

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Opens the writing of the pieces of the screen.
//
// The pieces that are drawn from now on are written to the serial port.
void xtouch_screen_dump_arm(void);

// Closes the writing of the pieces of the screen.
void xtouch_screen_dump_disarm(void);

// True while the pieces of the screen are written to the serial port.
bool xtouch_screen_dump_is_armed(void);

// The piece of the screen that the framework of the screen has drawn.
//
// The piece is written in runs: the length of the run and its colour. The
// screen of the device is mostly flat, so the runs are much shorter than the
// colours, and the line of the serial port carries much less.
void xtouch_screen_dump_piece(int x, int y, int width, int height, const uint16_t *pixels);

#ifdef __cplusplus
}
#endif

#endif
