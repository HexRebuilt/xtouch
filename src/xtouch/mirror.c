// The screen of the device, piece by piece, for the browser of the portal.
//
// The device draws its screen in pieces: the framework of the screen hands
// every piece to the panel. The copy of every piece goes into a small room
// while a browser watches, and the portal sends the pieces to the browser as
// they come.
//
// The room is a ring of a few places. The task of the user interface fills a
// place that is free, and the task of the portal takes a place that is full
// and gives it back when the piece went to the browser. The two tasks never
// touch the same place.
//
// The module is plain C and knows nothing about the screen, so the host test
// can walk over it.

#include "mirror.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The trace of the room of the pieces.
//
// The room is plain C and knows nothing about the chip, so the trace is a
// call that the program of the chip gives to it. The call may be nothing, and
// then the room says nothing.
static XTouchMirrorTraceCallback mirrorTrace = NULL;

void xtouch_mirror_set_trace(XTouchMirrorTraceCallback callback)
{
    mirrorTrace = callback;
}

// Says what happened, when somebody wants to know.
static void mirror_trace(const char *format, ...)
{
    if (mirrorTrace == NULL)
    {
        return;
    }

    char text[192];

    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);

    mirrorTrace(text);
}

// The room of the pieces.
static uint8_t *mirrorRoom = NULL;

// True while a browser watches the screen.
static volatile bool mirrorWatching = false;

// True while a piece is being copied into the room.
//
// The one who takes the room away waits for this, so the last piece does not
// land in the room after it was given to somebody else.
static volatile bool mirrorBusy = false;

// The number of pieces that were dropped because the room was full.
static volatile uint32_t mirrorDropped = 0;

// The number of pieces that were taken out of the room.
//
// The screen watches this number to know that the portal is not taking the
// pieces: a browser that is slow must not hold the screen of the device.
static volatile uint32_t mirrorTaken = 0;

// The state of every place of the ring.
//
// A place that is full waits for the portal, and a place that is busy belongs
// to the portal until it gives it back.
static volatile bool placeFull[XTOUCH_MIRROR_SLOTS];
static volatile bool placeBusy[XTOUCH_MIRROR_SLOTS];

// The band of the screen that is to be drawn.
//
// The band is one piece of the screen: six lines of it.
static volatile int mirrorBand = 0;

// True while the band is being drawn.
//
// The flag is set when the band is asked for and taken away when the band is
// said to be drawn. The pieces of the screen that the device draws for
// itself are not copied: only the piece of the band is wanted.
static volatile bool mirrorBandDrawing = false;

// True when the piece of the band went into the room.
static volatile bool mirrorPieceWent = false;


// Keeps the two tasks of the room apart.
//
// The place is marked as full only after the piece is in it, and the piece is
// taken out of it only after the place is marked as busy.
static void mirror_barrier(void)
{
#if defined(__GNUC__) || defined(__clang__)
    __sync_synchronize();
#endif
}

// The place of the ring a piece goes into, or -1 when there is none.
static int mirror_free_place(void)
{
    for (int i = 0; i < XTOUCH_MIRROR_SLOTS; i++)
    {
        if (!placeFull[i] && !placeBusy[i])
        {
            return i;
        }
    }

    return -1;
}

bool xtouch_mirror_begin(void)
{
    if (mirrorRoom != NULL)
    {
        // Somebody is already watching. The portal serves one browser at a
        // time, so this should not happen.
        return false;
    }

    mirrorRoom = (uint8_t *)malloc((size_t)XTOUCH_MIRROR_SLOTS * XTOUCH_MIRROR_SLOT_BYTES);

    if (mirrorRoom == NULL)
    {
        return false;
    }

    memset(mirrorRoom, 0, (size_t)XTOUCH_MIRROR_SLOTS * XTOUCH_MIRROR_SLOT_BYTES);

    for (int i = 0; i < XTOUCH_MIRROR_SLOTS; i++)
    {
        placeFull[i] = false;
        placeBusy[i] = false;
    }

    mirrorDropped = 0;
    mirrorTaken = 0;
    mirrorBand = 0;
    mirrorBandDrawing = false;
    mirrorPieceWent = false;
    mirrorWatching = true;

    mirror_trace("a browser watches the screen");

    return true;
}

void xtouch_mirror_end(void)
{
    mirrorWatching = false;

    // The last piece may still be on its way from the task of the user
    // interface to the room.
    while (mirrorBusy)
    {
        // Nothing to do but wait a moment.
    }

    free(mirrorRoom);
    mirrorRoom = NULL;

    for (int i = 0; i < XTOUCH_MIRROR_SLOTS; i++)
    {
        placeFull[i] = false;
        placeBusy[i] = false;
    }
}

bool xtouch_mirror_watching(void)
{
    return mirrorWatching && mirrorRoom != NULL;
}

bool xtouch_mirror_has_room(void)
{
    if (!xtouch_mirror_watching())
    {
        return false;
    }

    return mirror_free_place() >= 0;
}

// The number of bytes the runs of the colours of a piece would take.
//
// The screen of the device is mostly flat: a row of the same colour is one
// run, and a run is three bytes — the length of the run and its colour.
//
// The size is worked out first, so the piece can be put into the room in
// runs only when the runs are shorter than the colours themselves. A piece
// that is all letters — a piece of text — is shorter in the colours.
static size_t mirror_runs_size(const uint16_t *pixels, size_t count)
{
    size_t runs = 0;
    size_t at = 0;

    while (at < count)
    {
        uint16_t colour = pixels[at];
        size_t run = 1;

        while (at + run < count && pixels[at + run] == colour && run < 255)
        {
            run++;
        }

        runs++;
        at += run;
    }

    return runs * (size_t)XTOUCH_MIRROR_RUN_BYTES;
}

// The runs of the colours of a piece.
//
// The runs are in the order of the pixels of the piece: from the left of the
// first row to the right, and then the row below.
static size_t mirror_runs_write(uint8_t *out, const uint16_t *pixels, size_t count)
{
    size_t at = 0;
    size_t written = 0;

    while (at < count)
    {
        uint16_t colour = pixels[at];
        size_t run = 1;

        while (at + run < count && pixels[at + run] == colour && run < 255)
        {
            run++;
        }

        out[written++] = (uint8_t)run;
        out[written++] = (uint8_t)(colour & 0xFF);
        out[written++] = (uint8_t)((colour >> 8) & 0xFF);

        at += run;
    }

    return written;
}

bool xtouch_mirror_push(int x, int y, int width, int height, const uint16_t *pixels)
{
    if (!xtouch_mirror_watching() || pixels == NULL)
    {
        // Nobody is watching: the screen goes on drawing itself.
        return true;
    }

    if (width <= 0 || height <= 0)
    {
        return true;
    }

    // Only the piece of the band that is being drawn is wanted.
    //
    // The device draws its screen for itself many times a minute, and those
    // pieces are not copied: the picture of the browser comes from the bands,
    // and the bands cover the whole screen.
    if (!mirrorBandDrawing || mirrorPieceWent)
    {
        return true;
    }

    // The piece has to touch the band.
    //
    // The area of the screen that the framework of the screen draws may be
    // bigger than the band when something else was drawn at the same time,
    // and the piece may then be a little above or below the band. What
    // matters is that the piece holds the lines of the band, so the browser
    // gets the lines that were asked for.
    //
    // A piece that does not touch the band at all belongs to another part
    // of the screen: it goes nowhere, and the band is drawn again later.
    int bandY = mirrorBand * XTOUCH_MIRROR_BAND_LINES;
    int bandLast = bandY + XTOUCH_MIRROR_BAND_LINES - 1;

    if ((y + height - 1) < bandY || y > bandLast)
    {
        mirror_trace("the piece %d,%d %dx%d does not touch the band %d",
                            x, y, width, height, mirrorBand);
        return true;
    }

    size_t count = (size_t)width * (size_t)height;

    if (count > XTOUCH_MIRROR_TILE_PIXELS)
    {
        // A piece that does not fit in the room cannot be sent.
        mirrorDropped++;
        mirror_trace("the piece %d,%d %dx%d is too big: %u pixels",
                            x, y, width, height, (unsigned)count);
        return false;
    }

    int place = mirror_free_place();

    if (place < 0)
    {
        mirrorDropped++;
        mirror_trace("the piece %d,%d %dx%d has no room", x, y, width, height);
        return false;
    }

    mirrorBusy = true;

    uint8_t *message = mirrorRoom + (size_t)place * XTOUCH_MIRROR_SLOT_BYTES;

    message[0] = XTOUCH_MIRROR_PIECE;
    message[1] = 0;
    message[2] = (uint8_t)(x & 0xFF);
    message[3] = (uint8_t)((x >> 8) & 0xFF);
    message[4] = (uint8_t)(y & 0xFF);
    message[5] = (uint8_t)((y >> 8) & 0xFF);
    message[6] = (uint8_t)(width & 0xFF);
    message[7] = (uint8_t)((width >> 8) & 0xFF);
    message[8] = (uint8_t)(height & 0xFF);
    message[9] = (uint8_t)((height >> 8) & 0xFF);
    message[10] = 0;
    message[11] = 0;

    uint8_t *payload = message + XTOUCH_MIRROR_HEAD;
    size_t colours = count * 2;
    size_t runs = mirror_runs_size(pixels, count);
    size_t payloadLen;

    if (runs < colours)
    {
        // The runs are shorter: the radio of the device has less to carry.
        payloadLen = mirror_runs_write(payload, pixels, count);
        message[1] = XTOUCH_MIRROR_RUNS;
    }
    else
    {
        memcpy(payload, pixels, colours);
        payloadLen = colours;
    }

    message[10] = (uint8_t)(payloadLen & 0xFF);
    message[11] = (uint8_t)((payloadLen >> 8) & 0xFF);

    mirror_barrier();

    placeFull[place] = true;

    mirrorBusy = false;

    // The piece of the band is in the room: the band is done.
    mirrorPieceWent = true;

    mirror_trace("the piece %d,%d %dx%d is in the room", x, y, width, height);

    return true;
}

// The band of the screen that is to be drawn now: the line where it starts.
//
// The band is one piece of the screen: six lines of it. The bands go one
// after the other, from the top of the screen to the bottom, and then the
// picture starts again from the top: the browser sees the screen of the
// device as it is.
//
// Returns -1 when the band cannot be drawn now. That happens when the room
// of the pieces is not free: the browser has not taken the piece of the band
// before. The screen of the device goes on being drawn, and the band is
// drawn later.
int xtouch_mirror_next_band(void)
{
    if (!xtouch_mirror_watching())
    {
        mirror_trace("the band is not asked for: nobody watches");
        return -1;
    }

    if (mirrorBandDrawing)
    {
        // The band before is still being drawn.
        return -1;
    }

    if (mirror_free_place() < 0)
    {
        // The browser has not taken the piece of the band before.
        mirror_trace("the band is not asked for: the room is not free");
        return -1;
    }

    mirrorBandDrawing = true;
    mirrorPieceWent = false;

    mirror_trace("the band %d is asked for", mirrorBand);

    return mirrorBand * XTOUCH_MIRROR_BAND_LINES;
}

// Says that the band was drawn.
//
// A band whose piece did not go into the room is drawn again later: the
// picture of the browser must not have a hole in it.
void xtouch_mirror_band_drawn(void)
{
    if (!mirrorBandDrawing)
    {
        return;
    }

    if (mirrorPieceWent)
    {
        mirrorBand++;

        if (mirrorBand >= XTOUCH_MIRROR_BANDS)
        {
            // The screen is whole. The picture starts again from the top, so
            // the browser sees the screen of the device and not the screen
            // as it was.
            mirrorBand = 0;
        }
    }

    mirrorBandDrawing = false;
    mirrorPieceWent = false;
}

const uint8_t *xtouch_mirror_take(size_t *length)
{
    if (length == NULL || !xtouch_mirror_watching())
    {
        return NULL;
    }

    for (int i = 0; i < XTOUCH_MIRROR_SLOTS; i++)
    {
        if (placeFull[i] && !placeBusy[i])
        {
            placeBusy[i] = true;
            placeFull[i] = false;
            mirrorTaken++;

            mirror_barrier();

            const uint8_t *message = mirrorRoom + (size_t)i * XTOUCH_MIRROR_SLOT_BYTES;

            // The head says how many bytes of colours the piece carries.
            uint16_t payload = (uint16_t)(message[10] | (message[11] << 8));

            *length = XTOUCH_MIRROR_HEAD + (size_t)payload;

            return message;
        }
    }

    return NULL;
}

void xtouch_mirror_give_back(const uint8_t *message)
{
    if (message == NULL || mirrorRoom == NULL)
    {
        return;
    }

    if (message < mirrorRoom ||
        message >= mirrorRoom + (size_t)XTOUCH_MIRROR_SLOTS * XTOUCH_MIRROR_SLOT_BYTES)
    {
        return;
    }

    size_t offset = (size_t)(message - mirrorRoom);
    int place = (int)(offset / XTOUCH_MIRROR_SLOT_BYTES);

    placeBusy[place] = false;

    mirror_barrier();
}

void xtouch_mirror_clear(uint8_t *head)
{
    if (head == NULL)
    {
        return;
    }

    memset(head, 0, XTOUCH_MIRROR_HEAD);

    head[0] = XTOUCH_MIRROR_CLEAR;
}

void xtouch_mirror_ping(uint8_t *head)
{
    if (head == NULL)
    {
        return;
    }

    memset(head, 0, XTOUCH_MIRROR_HEAD);

    head[0] = XTOUCH_MIRROR_PING;
}

uint32_t xtouch_mirror_drops(void)
{
    return mirrorDropped;
}

uint32_t xtouch_mirror_taken(void)
{
    return mirrorTaken;
}
