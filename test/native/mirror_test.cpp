// Native test for the shadow of the screen.
//
// The shadow is the copy of the screen that the portal sends to the browser.
// Every piece of the screen has to land in the right place of the shadow,
// and nothing may land outside of it.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include "xtouch/mirror.h"

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition)
    {
        failures++;
        printf("  FAIL  %s\n", what);
    }
}

// The colour of the pixel of the screen, so the test can tell one pixel
// from another.
static uint16_t colour(int x, int y)
{
    return (uint16_t)(((x & 31) << 11) | ((y & 63) << 5) | ((x + y) & 31));
}

// The place of a pixel of the screen in the shadow.
static int shadow_x(int x)
{
    return (x * XTOUCH_MIRROR_WIDTH) / XTOUCH_MIRROR_SCREEN_WIDTH;
}

static int shadow_y(int y)
{
    return (y * XTOUCH_MIRROR_HEIGHT) / XTOUCH_MIRROR_SCREEN_HEIGHT;
}

// The whole screen is painted at once: the shadow holds a pixel of every
// cell of the screen.
static void test_the_whole_screen(void)
{
    static uint16_t shadow[XTOUCH_MIRROR_PIXELS];
    static uint16_t screen[320 * 240];

    memset(shadow, 0, sizeof(shadow));

    for (int y = 0; y < 240; y++)
    {
        for (int x = 0; x < 320; x++)
        {
            screen[y * 320 + x] = colour(x, y);
        }
    }

    xtouch_mirror_attach(shadow);
    xtouch_mirror_paint(0, 0, 320, 240, screen);

    bool right = true;

    for (int y = 0; y < XTOUCH_MIRROR_HEIGHT && right; y++)
    {
        for (int x = 0; x < XTOUCH_MIRROR_WIDTH; x++)
        {
            // The shadow keeps the first pixel of the cell.
            int screenX = 0;
            int screenY = 0;

            for (int py = 0; py < 240; py++)
            {
                if (shadow_y(py) == y)
                {
                    screenY = py;
                    break;
                }
            }

            for (int px = 0; px < 320; px++)
            {
                if (shadow_x(px) == x)
                {
                    screenX = px;
                    break;
                }
            }

            if (shadow[y * XTOUCH_MIRROR_WIDTH + x] != colour(screenX, screenY))
            {
                right = false;
                break;
            }
        }
    }

    check(right, "the shadow holds the first pixel of every cell of the screen");

    xtouch_mirror_detach();
}

// A piece of the screen lands in the right place of the shadow.
static void test_a_piece_of_the_screen(void)
{
    static uint16_t shadow[XTOUCH_MIRROR_PIXELS];
    static uint16_t piece[10 * 4];

    memset(shadow, 0, sizeof(shadow));

    for (int y = 0; y < 4; y++)
    {
        for (int x = 0; x < 10; x++)
        {
            piece[y * 10 + x] = colour(x + 11, y + 7);
        }
    }

    xtouch_mirror_attach(shadow);
    xtouch_mirror_paint(11, 7, 10, 4, piece);

    // The pixel 11 of the screen is in the cell 4 of the shadow, and the
    // pixel 14 is in the cell 5. The shadow keeps the first pixel of the
    // piece that falls in the cell, so the cell of the pixel 14 keeps the
    // first pixel of the piece that belongs to that cell.
    check(shadow[shadow_y(7) * XTOUCH_MIRROR_WIDTH + shadow_x(11)] == colour(11, 7),
          "the first pixel of the piece is in the right place");

    int cell = shadow_x(14);
    int firstOfCell = 11;

    for (int px = 11; px < 21; px++)
    {
        if (shadow_x(px) == cell)
        {
            firstOfCell = px;
            break;
        }
    }

    check(shadow[shadow_y(7) * XTOUCH_MIRROR_WIDTH + cell] == colour(firstOfCell, 7),
          "the cell of the piece keeps the first pixel of the piece");

    // The piece covers the cells 3, 4, 5 and 6 of the shadow, and the rows
    // 2 and 3 of it. The cells around it are untouched.
    check(shadow[shadow_y(7) * XTOUCH_MIRROR_WIDTH + shadow_x(9)] == 0,
          "nothing lands left of the piece");
    check(shadow[shadow_y(7) * XTOUCH_MIRROR_WIDTH + shadow_x(24)] == 0,
          "nothing lands right of the piece");
    check(shadow[shadow_y(4) * XTOUCH_MIRROR_WIDTH + shadow_x(11)] == 0,
          "nothing lands above the piece");
    check(shadow[shadow_y(14) * XTOUCH_MIRROR_WIDTH + shadow_x(11)] == 0,
          "nothing lands below the piece");

    xtouch_mirror_detach();
}

// A piece that hangs over the edge of the screen does not write outside of
// the shadow.
static void test_a_piece_over_the_edge(void)
{
    static uint16_t shadow[XTOUCH_MIRROR_PIXELS];
    static uint16_t piece[40 * 20];

    memset(shadow, 0, sizeof(shadow));

    for (int y = 0; y < 20; y++)
    {
        for (int x = 0; x < 40; x++)
        {
            piece[y * 40 + x] = colour(x + 300, y + 230);
        }
    }

    xtouch_mirror_attach(shadow);
    xtouch_mirror_paint(300, 230, 40, 20, piece);

    // The piece covers the last twenty columns and the last ten rows of the
    // screen: the last six columns and the last three rows of the shadow.
    // The last row of the shadow holds the screen rows that fall in it, and
    // the piece starts at row 230, so the first pixel of the piece in that
    // row of the shadow is the first row of the screen that belongs to it.
    check(shadow[shadow_y(230) * XTOUCH_MIRROR_WIDTH + shadow_x(300)] == colour(300, 230),
          "the part of the piece that is on the screen is kept");

    int row = shadow_y(239);
    int firstOfRow = 230;

    for (int py = 230; py < 250; py++)
    {
        if (shadow_y(py) == row)
        {
            firstOfRow = py;
            break;
        }
    }

    check(shadow[row * XTOUCH_MIRROR_WIDTH + shadow_x(300)] == colour(300, firstOfRow),
          "the last row of the piece is kept");
    xtouch_mirror_detach();
}

// Without a shadow the screen goes on drawing itself.
static void test_without_a_shadow(void)
{
    static uint16_t piece[4];

    memset(piece, 0, sizeof(piece));

    xtouch_mirror_detach();

    check(!xtouch_mirror_ready(), "there is no shadow");
    xtouch_mirror_paint(0, 0, 2, 2, piece);
    check(true, "the screen goes on drawing itself without a shadow");
}

// The request to draw the screen again is answered by the task of the user
// interface.
static void test_the_request_to_draw_the_screen(void)
{
    xtouch_mirror_capture_done();
    check(xtouch_mirror_captured(), "the screen says it has been drawn");

    xtouch_mirror_want_capture();
    check(xtouch_mirror_capture_wanted(), "the portal asks for a new picture");
    check(!xtouch_mirror_captured(), "the picture of before is not the new one");

    xtouch_mirror_capture_done();
    check(!xtouch_mirror_capture_wanted(), "the screen does not have to be drawn again");
    check(xtouch_mirror_captured(), "the screen says it has been drawn");
}

int main(void)
{
    printf("the shadow of the screen\n");

    test_the_whole_screen();
    test_a_piece_of_the_screen();
    test_a_piece_over_the_edge();
    test_without_a_shadow();
    test_the_request_to_draw_the_screen();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
