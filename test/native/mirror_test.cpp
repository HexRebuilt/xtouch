// Native test for the screen of the device that the portal sends to the
// browser.
//
// The device draws its screen in pieces. Every piece has to carry the place
// of it on the screen and the colours of its pixels, and the browser has to
// be able to put the pieces together.
//
// The screen is copied to the browser band by band: the framework of the
// screen draws the whole screen in one burst, and the browser cannot read a
// burst at the speed it comes. A band is one piece of the screen, and a band
// is drawn only when the room of the pieces is free.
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

// The head of a message, read the way the browser reads it.
static uint16_t head_value(const uint8_t *message, int offset)
{
    return (uint16_t)(message[offset] | (message[offset + 1] << 8));
}

// A piece that covers the band that is being drawn.
//
// The piece is six lines high, like the bands of the screen.
static void make_a_band(uint16_t *piece, int band, int width)
{
    int y0 = band * XTOUCH_MIRROR_BAND_LINES;

    for (int y = 0; y < XTOUCH_MIRROR_BAND_LINES; y++)
    {
        for (int x = 0; x < width; x++)
        {
            piece[y * width + x] = colour(x + 11, y0 + y + 7);
        }
    }
}

// A piece of the screen lands in the room with the place of it and the
// colours of its pixels.
static void test_a_piece_of_the_screen(void)
{
    uint16_t piece[XTOUCH_MIRROR_BAND_LINES * 10];

    check(xtouch_mirror_begin(), "the room of the pieces is made");
    check(xtouch_mirror_watching(), "the screen is watched");
    check(xtouch_mirror_has_room(), "there is room for a piece");

    int band = xtouch_mirror_next_band();

    check(band == 0, "the first band of the screen is the one that is drawn");

    make_a_band(piece, band, 10);

    check(xtouch_mirror_push(11, band, 10, XTOUCH_MIRROR_BAND_LINES, piece),
          "the piece goes into the room");

    size_t length = 0;
    const uint8_t *message = xtouch_mirror_take(&length);

    check(message != NULL, "the piece comes out of the room");
    check(length == XTOUCH_MIRROR_HEAD + 10 * XTOUCH_MIRROR_BAND_LINES * 2,
          "the piece is as long as it should be");
    check(message[0] == XTOUCH_MIRROR_PIECE, "the message says that it is a piece");
    check((message[1] & XTOUCH_MIRROR_RUNS) == 0,
          "the piece of many colours carries the colours themselves");
    check(head_value(message, 2) == 11, "the piece says where it is on the screen");
    check(head_value(message, 4) == band, "the piece says where it is on the screen");
    check(head_value(message, 6) == 10, "the piece says how wide it is");
    check(head_value(message, 8) == XTOUCH_MIRROR_BAND_LINES, "the piece says how high it is");
    check(head_value(message, 10) == 10 * XTOUCH_MIRROR_BAND_LINES * 2,
          "the piece says how many bytes of colours it has");
    check(xtouch_mirror_taken() == 1, "the room says that one piece was taken");

    const uint16_t *colours = (const uint16_t *)(message + XTOUCH_MIRROR_HEAD);

    bool right = true;

    for (int y = 0; y < XTOUCH_MIRROR_BAND_LINES && right; y++)
    {
        for (int x = 0; x < 10; x++)
        {
            if (colours[y * 10 + x] != colour(x + 11, band * XTOUCH_MIRROR_BAND_LINES + y + 7))
            {
                right = false;
                break;
            }
        }
    }

    check(right, "the colours of the piece are the colours of the screen");

    xtouch_mirror_give_back(message);

    check(xtouch_mirror_has_room(), "the room is free again after the piece went out");

    xtouch_mirror_end();

    check(!xtouch_mirror_watching(), "the screen is not watched any more");
}

// The screen of the device is mostly flat: a piece of one colour is carried
// in runs, so the radio of the device has a lot less to carry.
static void test_a_flat_piece_of_the_screen(void)
{
    uint16_t piece[20 * 10];

    for (int i = 0; i < 20 * 10; i++)
    {
        piece[i] = colour(3, 4);
    }

    check(xtouch_mirror_begin(), "the room of the pieces is made");

    int band = xtouch_mirror_next_band();

    check(xtouch_mirror_push(0, band, 20, 10, piece), "the piece goes into the room");

    size_t length = 0;
    const uint8_t *message = xtouch_mirror_take(&length);

    check(message != NULL, "the piece comes out of the room");
    check((message[1] & XTOUCH_MIRROR_RUNS) != 0, "the flat piece is carried in runs");
    check(length == XTOUCH_MIRROR_HEAD + XTOUCH_MIRROR_RUN_BYTES,
          "the flat piece is only one run long");
    check(head_value(message, 10) == XTOUCH_MIRROR_RUN_BYTES,
          "the piece says how many bytes of colours it has");

    const uint8_t *runs = message + XTOUCH_MIRROR_HEAD;

    check(runs[0] == 20 * 10, "the run holds every pixel of the piece");
    check((uint16_t)(runs[1] | (runs[2] << 8)) == colour(3, 4), "the run holds the colour");

    xtouch_mirror_give_back(message);

    xtouch_mirror_end();
}

// A row of one colour that is longer than a run can hold is made of more
// runs, so the browser reads every pixel of the piece.
static void test_a_long_run(void)
{
    uint16_t piece[300];

    for (int i = 0; i < 300; i++)
    {
        piece[i] = 0x1234;
    }

    check(xtouch_mirror_begin(), "the room of the pieces is made");

    int band = xtouch_mirror_next_band();

    check(xtouch_mirror_push(0, band, 300, 1, piece), "the piece goes into the room");

    size_t length = 0;
    const uint8_t *message = xtouch_mirror_take(&length);

    check(message != NULL, "the piece comes out of the room");
    check((message[1] & XTOUCH_MIRROR_RUNS) != 0, "the flat piece is carried in runs");
    check(length == XTOUCH_MIRROR_HEAD + 2 * XTOUCH_MIRROR_RUN_BYTES,
          "the long row is made of two runs");

    const uint8_t *runs = message + XTOUCH_MIRROR_HEAD;

    check(runs[0] == 255, "the first run is as long as a run can be");
    check(runs[3] == 45, "the second run holds the rest of the row");

    xtouch_mirror_give_back(message);

    xtouch_mirror_end();
}

// The room of the pieces is small: a piece that does not fit is dropped and
// counted, so the band is drawn again and the picture of the browser has no
// hole in it.
static void test_a_piece_that_does_not_fit(void)
{
    uint16_t piece[XTOUCH_MIRROR_TILE_PIXELS + 1];

    check(xtouch_mirror_begin(), "the room of the pieces is made");

    check(xtouch_mirror_taken() == 0, "nothing was taken yet");

    int band = xtouch_mirror_next_band();

    check(!xtouch_mirror_push(0, band, XTOUCH_MIRROR_TILE_PIXELS + 1, 1, piece),
          "a piece that is too big does not go into the room");
    check(xtouch_mirror_drops() == 1, "the piece that did not fit is counted");

    // The band is drawn again, because its piece did not go into the room.
    xtouch_mirror_band_drawn();

    check(xtouch_mirror_next_band() == band, "the band is drawn again");

    // A piece that fits goes into the room.
    uint16_t small[XTOUCH_MIRROR_BAND_LINES * 2];

    memset(small, 0, sizeof(small));

    check(xtouch_mirror_push(0, band, 2, XTOUCH_MIRROR_BAND_LINES, small),
          "a piece goes into the room");

    xtouch_mirror_band_drawn();

    // The room is full now: the band cannot be drawn until the browser has
    // taken the piece of the band before.
    check(!xtouch_mirror_has_room(), "the room is full");
    check(xtouch_mirror_next_band() == -1, "the band waits for the room to be free");

    size_t length = 0;
    const uint8_t *message = xtouch_mirror_take(&length);

    check(message != NULL, "the piece comes out of the room");
    check(length == XTOUCH_MIRROR_HEAD + XTOUCH_MIRROR_RUN_BYTES,
          "the flat piece is only one run long");

    xtouch_mirror_give_back(message);

    check(xtouch_mirror_has_room(), "the room is free again");
    check(xtouch_mirror_taken() == 1, "the room says how many pieces were taken");

    // The band after the one that went into the room is the next one.
    check(xtouch_mirror_next_band() == band + XTOUCH_MIRROR_BAND_LINES,
          "the band after the one that went into the room is the next one");

    xtouch_mirror_end();
}

// The screen is copied band by band, and the bands go from the top of the
// screen to the bottom and then start again from the top.
static void test_the_bands_of_the_screen(void)
{
    uint16_t piece[XTOUCH_MIRROR_BAND_LINES * 4];

    check(xtouch_mirror_begin(), "the room of the pieces is made");

    int band = xtouch_mirror_next_band();

    check(band == 0, "the first band is the top of the screen");

    for (int round = 0; round < XTOUCH_MIRROR_BANDS; round++)
    {
        check(band == round * XTOUCH_MIRROR_BAND_LINES, "the bands go one after the other");

        make_a_band(piece, band / XTOUCH_MIRROR_BAND_LINES, 4);

        check(xtouch_mirror_push(0, band, 4, XTOUCH_MIRROR_BAND_LINES, piece),
              "the piece of the band goes into the room");

        size_t length = 0;
        const uint8_t *message = xtouch_mirror_take(&length);

        check(message != NULL, "the piece of the band comes out of the room");
        check(head_value(message, 4) == band, "the piece is the band that was drawn");

        xtouch_mirror_give_back(message);

        xtouch_mirror_band_drawn();

        band = xtouch_mirror_next_band();
    }

    check(band == 0, "the picture starts again from the top of the screen");

    xtouch_mirror_end();
}

// The pieces that the device draws for itself are not copied: the picture of
// the browser comes from the bands.
static void test_the_pieces_of_the_device_itself(void)
{
    uint16_t piece[4];

    memset(piece, 0, sizeof(piece));

    check(xtouch_mirror_begin(), "the room of the pieces is made");

    // No band is being drawn: the device draws its screen for itself.
    check(xtouch_mirror_push(0, 0, 2, 2, piece), "the piece of the device goes nowhere");
    check(xtouch_mirror_taken() == 0, "the room is empty");
    check(xtouch_mirror_drops() == 0, "the piece of the device is not a drop");

    size_t length = 0;
    check(xtouch_mirror_take(&length) == NULL, "there is no piece to take");

    xtouch_mirror_end();
}

// A piece that is not the band is not copied: the band is drawn again and
// the picture of the browser has no hole in it.
static void test_a_piece_that_is_not_the_band(void)
{
    uint16_t piece[XTOUCH_MIRROR_BAND_LINES * 4];

    check(xtouch_mirror_begin(), "the room of the pieces is made");

    int band = xtouch_mirror_next_band();

    check(band == 0, "the first band is the top of the screen");

    // The piece is from another part of the screen: the framework of the
    // screen drew more than the band.
    make_a_band(piece, 1, 4);

    check(xtouch_mirror_push(0, band + XTOUCH_MIRROR_BAND_LINES, 4,
                              XTOUCH_MIRROR_BAND_LINES, piece),
          "the piece of another part of the screen goes nowhere");

    xtouch_mirror_band_drawn();

    check(xtouch_mirror_next_band() == band, "the band is drawn again");

    xtouch_mirror_end();
}

// Without a room the screen goes on drawing itself.
static void test_without_a_room(void)
{
    uint16_t piece[4];

    memset(piece, 0, sizeof(piece));

    xtouch_mirror_end();

    check(!xtouch_mirror_watching(), "there is no room");
    check(xtouch_mirror_push(0, 0, 2, 2, piece), "the screen goes on drawing itself without a room");
    check(xtouch_mirror_next_band() == -1, "there is no band to draw without a room");

    size_t length = 0;
    check(xtouch_mirror_take(&length) == NULL, "there is no piece to take");
}

// The messages that have no pixels: the browser empties its canvas, and the
// device says that it is still there.
static void test_the_messages_without_pixels(void)
{
    uint8_t head[XTOUCH_MIRROR_HEAD];

    xtouch_mirror_clear(head);

    check(head[0] == XTOUCH_MIRROR_CLEAR, "the message says that the canvas is emptied");

    xtouch_mirror_ping(head);

    check(head[0] == XTOUCH_MIRROR_PING, "the message says that the device is still there");

    for (int i = 0; i < XTOUCH_MIRROR_HEAD; i++)
    {
        check(head[i] == 0 || i == 0, "the rest of the head is empty");
    }
}

int main(void)
{
    printf("the screen of the device\n");

    test_a_piece_of_the_screen();
    test_a_flat_piece_of_the_screen();
    test_a_long_run();
    test_a_piece_that_does_not_fit();
    test_the_bands_of_the_screen();
    test_the_pieces_of_the_device_itself();
    test_a_piece_that_is_not_the_band();
    test_without_a_room();
    test_the_messages_without_pixels();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
