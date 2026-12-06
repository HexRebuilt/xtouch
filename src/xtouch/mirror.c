// The shadow of the screen of the device.
//
// The screen of the device is drawn in pieces: the framework of the screen
// hands every piece to the panel. The shadow keeps a copy of every piece,
// smaller than the screen itself, so the portal can show what the device
// shows.
//
// The shadow is plain C and knows nothing about the screen, so the host test
// can walk over it.

#include "mirror.h"

#include <stddef.h>

// The memory the shadow lives in.
static uint16_t *mirrorBuffer = NULL;

// True while a piece of the screen is being copied into the shadow.
static volatile bool mirrorBusy = false;

// True when the screen has to be drawn again, so the shadow is filled from
// the top.
//
// The flag is set by the task of the portal and read by the task of the user
// interface. It is a flag and not a counter: one request is enough, and two
// requests at the same time are the same request.
static volatile bool mirrorCaptureWanted = false;

// True when the screen has been drawn again.
static volatile bool mirrorCaptured = false;

void xtouch_mirror_attach(uint16_t *buffer)
{
    mirrorBuffer = buffer;
}

void xtouch_mirror_detach(void)
{
    mirrorBuffer = NULL;
}

bool xtouch_mirror_ready(void)
{
    return mirrorBuffer != NULL;
}

bool xtouch_mirror_busy(void)
{
    return mirrorBusy;
}

// The place of a pixel of the screen in the shadow.
//
// A pixel outside of the screen has no place: -1.
static int mirror_cell_x(int screenX)
{
    if (screenX < 0)
    {
        return -1;
    }

    return (screenX * XTOUCH_MIRROR_WIDTH) / XTOUCH_MIRROR_SCREEN_WIDTH;
}

static int mirror_cell_y(int screenY)
{
    if (screenY < 0)
    {
        return -1;
    }

    return (screenY * XTOUCH_MIRROR_HEIGHT) / XTOUCH_MIRROR_SCREEN_HEIGHT;
}

void xtouch_mirror_paint(int x, int y, int width, int height, const uint16_t *pixels)
{
    if (mirrorBuffer == NULL || pixels == NULL)
    {
        return;
    }

    if (width <= 0 || height <= 0)
    {
        return;
    }

    mirrorBusy = true;

    // The shadow is smaller than the screen, so every piece of the screen
    // is put in the place of the shadow that belongs to it.
    //
    // Every cell of the shadow keeps the first pixel of the screen that
    // falls in it, so the shadow is the same picture whichever way the
    // screen was drawn.
    //
    // A piece of the screen can lie outside of the shadow - the screen is a
    // little wider than the shadow when the piece starts in the middle of
    // it - so every pixel is checked before it is written.
    for (int row = 0; row < height; row++)
    {
        int screenY = y + row;
        int shadowY = mirror_cell_y(screenY);

        if (shadowY < 0 || shadowY >= XTOUCH_MIRROR_HEIGHT)
        {
            continue;
        }

        // The first row of the piece that falls in this row of the shadow.
        bool firstRow = (row == 0) || (mirror_cell_y(screenY - 1) != shadowY);

        const uint16_t *source = pixels + (size_t)row * (size_t)width;
        uint16_t *target = mirrorBuffer + (size_t)shadowY * XTOUCH_MIRROR_WIDTH;

        for (int column = 0; column < width; column++)
        {
            int screenX = x + column;
            int shadowX = mirror_cell_x(screenX);

            if (shadowX < 0 || shadowX >= XTOUCH_MIRROR_WIDTH)
            {
                continue;
            }

            // The first column of the piece that falls in this column of
            // the shadow.
            bool firstColumn = (column == 0) || (mirror_cell_x(screenX - 1) != shadowX);

            if (!firstRow || !firstColumn)
            {
                continue;
            }

            target[shadowX] = source[column];
        }
    }

    mirrorBusy = false;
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
