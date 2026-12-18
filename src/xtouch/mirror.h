#ifndef _XLCD_MIRROR
#define _XLCD_MIRROR

// The screen of the device, piece by piece, for the browser of the portal.
//
// The device draws its screen in pieces: the framework of the screen hands
// every piece to the panel. The copy of every piece is kept in a small room
// while a browser watches, and the portal sends the pieces to the browser as
// they come. The browser puts the pieces together in a canvas of the size of
// the screen, so the browser shows the screen of the device as it is - the
// same size, with the same letters.
//
// The room lives in the memory of the chip only while somebody is looking at
// it: the portal asks for it when a browser asks for the screen and gives it
// back when the browser is gone.
//
// The module is plain C and knows nothing about the screen, so the host test
// can walk over it.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The size of the screen the pieces are a copy of.
//
// The framework of the screen works in this size: the device is turned, so
// the screen is wider than it is high.
#define XTOUCH_MIRROR_SCREEN_WIDTH 320
#define XTOUCH_MIRROR_SCREEN_HEIGHT 240

// The number of pixels of one piece.
//
// The framework of the screen draws in pieces that fit in the buffer of the
// drawing, and that buffer holds this many pixels.
#define XTOUCH_MIRROR_TILE_PIXELS 2048

// The colours of the pixels of a piece.
//
// The colours are the ones of the screen itself: red in the highest five
// bits, green in the six in the middle and blue in the lowest five.
#define XTOUCH_MIRROR_TILE_BYTES (XTOUCH_MIRROR_TILE_PIXELS * 2)

// The head of a message.
//
// The head says what the message is, where the piece is on the screen, how
// big it is and how many bytes of colours it carries. The bytes are
// little-endian, so the browser reads them as they are.
//
//   byte 0   the kind of the message
//   byte 1   the flags of the piece
//   bytes 2-3   where the piece is on the screen, from the left
//   bytes 4-5   where the piece is on the screen, from the top
//   bytes 6-7   how wide the piece is
//   bytes 8-9   how high the piece is
//   bytes 10-11 how many bytes of colours the piece carries
#define XTOUCH_MIRROR_HEAD 12

// The kinds of message.
#define XTOUCH_MIRROR_CLEAR 1
#define XTOUCH_MIRROR_PIECE 2
#define XTOUCH_MIRROR_PING 3

// The flags of a piece.
//
// The colours of a piece are either the colours themselves, two bytes for
// every pixel, or the colours in runs: the length of the run and its colour.
// The screen of the device is mostly flat, so the runs are much shorter than
// the colours, and the radio of the device has a lot less to carry.
//
// The radio of the device has one pipe and the connection of the printer has
// to get through it as well. A whole screen of raw colours is a quarter of a
// megabyte, and the browser that cannot be fed at that speed gets a picture
// with holes in it. The runs bring a screen down to a few kilobytes.
#define XTOUCH_MIRROR_RUNS 1

// The size of one run: the length of the run and its colour.
//
// The length of a run is one byte, so a run is at most 255 pixels long, and
// a longer row of the same colour is made of more runs.
#define XTOUCH_MIRROR_RUN_BYTES 3

// The number of pieces the room holds.
//
// One piece is enough: the screen is copied to the browser in bands, and a
// band is drawn only when the room is free. The room is asked for when a
// browser comes, so the memory of the chip is free for the printer the rest
// of the time.
//
// The room of one piece is four kilobytes, and the memory of the chip is
// needed in one piece by the handshake of TLS: every kilobyte that the room
// of the browser holds is a kilobyte that the handshake of the printer may
// not find.
#define XTOUCH_MIRROR_SLOTS 1

// The lines of the screen that the framework of the screen draws in one go.
//
// The buffer of the drawing holds this many lines of the screen, so one
// piece of the screen is this high. The picture of the browser is made of
// pieces like this one.
#define XTOUCH_MIRROR_BAND_LINES 6

// The number of bands the screen is made of.
//
// The screen of the device is copied to the browser band by band, and not in
// one go: the framework of the screen draws the whole screen in one burst of
// forty pieces, and the browser cannot read a burst at the speed it comes.
// The screen waits for the browser between the bands instead, so the screen
// of the device is never held up by a browser that does not read.
#define XTOUCH_MIRROR_BANDS (XTOUCH_MIRROR_SCREEN_HEIGHT / XTOUCH_MIRROR_BAND_LINES)

// The room of one piece: the head and the colours of its pixels.
#define XTOUCH_MIRROR_SLOT_BYTES (XTOUCH_MIRROR_HEAD + XTOUCH_MIRROR_TILE_BYTES)

// Makes the room of the pieces and starts watching the screen.
//
// Returns false when there is no room in the memory of the chip, or when
// somebody is already watching.
bool xtouch_mirror_begin(void);

// Gives the room of the pieces back. The screen is not watched any more.
void xtouch_mirror_end(void);

// True while a browser watches the screen.
bool xtouch_mirror_watching(void);

// True when there is room in the room of the pieces for one more piece.
//
// The one who copies a piece waits for this, so the device is not held up for
// long by a browser that does not read.
bool xtouch_mirror_has_room(void);

// The band of the screen that is to be drawn now: the line where it starts.
//
// The screen is copied to the browser band by band. A band is one piece of
// the screen: the framework of the screen draws six lines at a time.
//
// Returns -1 when the band cannot be drawn now. That happens when the room
// of the pieces is not free: the browser has not taken the piece of the
// band before, and the screen waits for it. The screen of the device is
// never held up by a browser that does not read.
int xtouch_mirror_next_band(void);

// Says that the band was drawn.
//
// A band whose piece did not go into the room is drawn again later: the
// picture of the browser must not have a hole in it.
void xtouch_mirror_band_drawn(void);

// The copy of a piece of the screen into the room.
//
// The piece is the one the framework of the screen has drawn: where it is on
// the screen and the colours of its pixels.
//
// Only the piece of the band that is being drawn is wanted. The pieces that
// the device draws for itself are not copied: the picture of the browser
// comes from the bands, and the bands cover the whole screen.
//
// The colours are put into the room in runs when that is shorter than the
// colours themselves, so the radio of the device has less to carry. The
// browser is told which of the two it is by the flags of the piece.
//
// Returns false when the piece does not fit, and the piece is counted as
// dropped. A band whose piece did not go into the room is drawn again.
bool xtouch_mirror_push(int x, int y, int width, int height, const uint16_t *pixels);

// Takes the next piece out of the room.
//
// The piece belongs to the caller until it is given back with
// xtouch_mirror_give_back. The number of bytes of the message is put in the
// length the caller gives.
//
// Returns NULL when there is no piece waiting.
const uint8_t *xtouch_mirror_take(size_t *length);

// Gives the piece back to the room.
void xtouch_mirror_give_back(const uint8_t *message);

// The head of a message that says the browser has to clear its canvas.
//
// The message has no pixels: it is only the head.
void xtouch_mirror_clear(uint8_t *head);

// The head of a message that says the browser is still there.
//
// The message has no pixels either: it is the way the portal finds out that
// a browser went away.
void xtouch_mirror_ping(uint8_t *head);

// The number of pieces that were dropped because the room was full.
uint32_t xtouch_mirror_drops(void);

// The number of pieces that were taken out of the room.
//
// The screen watches this number: when it does not move, the portal is not
// taking the pieces, and the screen must not wait for it. The screen of the
// device is more important than the picture in the browser.
uint32_t xtouch_mirror_taken(void);

// The call that is made when the room of the pieces says something.
//
// The room is plain C and knows nothing about the chip, so the call is given
// to it by the program of the chip. The call may be nothing, and then the
// room says nothing.
typedef void (*XTouchMirrorTraceCallback)(const char *text);

void xtouch_mirror_set_trace(XTouchMirrorTraceCallback callback);

#ifdef __cplusplus
}
#endif

#endif
