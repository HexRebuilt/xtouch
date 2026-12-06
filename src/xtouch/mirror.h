#ifndef _XLCD_MIRROR
#define _XLCD_MIRROR

// The shadow of the screen of the device.
//
// The device draws its screen in pieces. Every piece that goes to the panel
// is copied into a shadow that is smaller than the screen, so the browser of
// the portal can show what the screen shows.
//
// The shadow lives in the memory of the chip only while somebody is looking
// at it: the portal gives it a piece of memory when a browser asks for the
// screen and takes it back when the browser is gone.
//
// The module is plain C and knows nothing about the screen, so the host test
// can walk over it.

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The size of the shadow.
//
// The screen is 320 by 240. The shadow is three tenths of it in both
// directions, so it keeps the shape of the screen and stays small enough to
// be sent to a phone over the network of the user.
//
// The shadow is the same size as the picture of the page of the portal, so
// the browser does not have to make the picture bigger before it shows it.
//
// The shadow lives in the memory of the chip only while somebody is looking
// at it: the portal gives it a piece of memory when a browser asks for the
// screen and takes it back when the browser is gone.
#define XTOUCH_MIRROR_WIDTH 96
#define XTOUCH_MIRROR_HEIGHT 72
#define XTOUCH_MIRROR_PIXELS (XTOUCH_MIRROR_WIDTH * XTOUCH_MIRROR_HEIGHT)
#define XTOUCH_MIRROR_BYTES (XTOUCH_MIRROR_PIXELS * 2)

// The size of the screen the shadow is a copy of.
//
// The framework of the screen works in this size: the device is turned, so
// the screen is wider than it is high.
#define XTOUCH_MIRROR_SCREEN_WIDTH 320
#define XTOUCH_MIRROR_SCREEN_HEIGHT 240

// Points the shadow at the memory it lives in.
//
// The memory belongs to the one who gave it: the shadow does not free it.
// A NULL pointer turns the shadow off, and the screen goes on drawing
// without keeping a copy of itself.
void xtouch_mirror_attach(uint16_t *buffer);

// Takes the shadow away. The memory is not freed here.
void xtouch_mirror_detach(void);

// True when the shadow is there.
bool xtouch_mirror_ready(void);

// True while a piece of the screen is being copied into the shadow.
//
// The one who takes the shadow away waits for this, so the last piece does
// not land in the memory of the shadow after it was given to somebody else.
bool xtouch_mirror_busy(void);

// Copies a piece of the screen into the shadow.
//
// The piece is the one the framework of the screen has drawn: where it is on
// the screen and the colours of its pixels. The colours are the ones of the
// screen itself: red in the highest five bits, green in the six in the
// middle and blue in the lowest five.
void xtouch_mirror_paint(int x, int y, int width, int height, const uint16_t *pixels);

// Asks the screen to be drawn again, so the shadow is filled from the top.
//
// The screen is drawn by the task of the user interface and not by the task
// of the portal, so the portal can only ask. The task of the user interface
// answers with xtouch_mirror_capture_done.
void xtouch_mirror_want_capture(void);

// True when the screen has to be drawn again.
bool xtouch_mirror_capture_wanted(void);

// Says that the screen has been drawn again.
void xtouch_mirror_capture_done(void);

// True when the screen has been drawn again after the last request.
//
// The portal waits for it before it sends the first picture, so the browser
// does not see a black screen.
bool xtouch_mirror_captured(void);

#ifdef __cplusplus
}
#endif

#endif
