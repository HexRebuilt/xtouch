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

#include <stdlib.h>
#include <string.h>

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

// The screen has to be drawn again, so the browser gets the whole screen.
static volatile bool mirrorCaptureWanted = false;

// The screen has been drawn again.
static volatile bool mirrorCaptured = false;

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
    mirrorCaptured = false;
    mirrorCaptureWanted = false;
    mirrorWatching = true;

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

    size_t count = (size_t)width * (size_t)height;

    if (count > XTOUCH_MIRROR_TILE_PIXELS)
    {
        // A piece that does not fit in the room cannot be sent.
        mirrorDropped++;
        return false;
    }

    int place = mirror_free_place();

    if (place < 0)
    {
        mirrorDropped++;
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

    return true;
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

void xtouch_mirror_want_capture(void)
{
    mirrorCaptured = false;
    mirrorCaptureWanted = true;
}

bool xtouch_mirror_capture_wanted(void)
{
    return mirrorCaptureWanted;
}

void xtouch_mirror_capture_done(void)
{
    mirrorCaptureWanted = false;
    mirrorCaptured = true;
}

bool xtouch_mirror_captured(void)
{
    return mirrorCaptured;
}
