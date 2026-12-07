// Native test for the screen of the device that the portal sends to the
// browser.
//
// The device draws its screen in pieces. Every piece has to carry the place
// of it on the screen and the colours of its pixels, and the browser has to
// be able to put the pieces together. A piece that does not fit in the room
// of the pieces has to be counted, so the portal knows that the picture of
// the browser has a hole in it.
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

// A piece of the screen lands in the room with the place of it and the
// colours of its pixels.
static void test_a_piece_of_the_screen(void)
{
    uint16_t piece[10 * 4];

    for (int y = 0; y < 4; y++)
    {
        for (int x = 0; x < 10; x++)
        {
            piece[y * 10 + x] = colour(x + 11, y + 7);
        }
    }

    check(xtouch_mirror_begin(), "the room of the pieces is made");
    check(xtouch_mirror_watching(), "the screen is watched");
    check(xtouch_mirror_has_room(), "there is room for a piece");

    check(xtouch_mirror_push(11, 7, 10, 4, piece), "the piece goes into the room");

    size_t length = 0;
    const uint8_t *message = xtouch_mirror_take(&length);

    check(message != NULL, "the piece comes out of the room");
    check(length == XTOUCH_MIRROR_HEAD + 10 * 4 * 2, "the piece is as long as it should be");
    check(message[0] == XTOUCH_MIRROR_PIECE, "the message says that it is a piece");
    check((message[1] & XTOUCH_MIRROR_RUNS) == 0,
          "the piece of many colours carries the colours themselves");
    check(head_value(message, 2) == 11, "the piece says where it is on the screen");
    check(head_value(message, 4) == 7, "the piece says where it is on the screen");
    check(head_value(message, 6) == 10, "the piece says how wide it is");
    check(head_value(message, 8) == 4, "the piece says how high it is");
    check(head_value(message, 10) == 10 * 4 * 2, "the piece says how many bytes of colours it has");
    check(xtouch_mirror_taken() == 1, "the room says that one piece was taken");

    const uint16_t *colours = (const uint16_t *)(message + XTOUCH_MIRROR_HEAD);

    bool right = true;

    for (int y = 0; y < 4 && right; y++)
    {
        for (int x = 0; x < 10; x++)
        {
            if (colours[y * 10 + x] != colour(x + 11, y + 7))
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

    check(xtouch_mirror_push(0, 0, 20, 10, piece), "the piece goes into the room");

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

    check(xtouch_mirror_push(0, 0, 300, 1, piece), "the piece goes into the room");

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
// counted, so the portal can ask for the screen to be drawn again.
static void test_a_piece_that_does_not_fit(void)
{
    uint16_t piece[XTOUCH_MIRROR_TILE_PIXELS + 1];

    check(xtouch_mirror_begin(), "the room of the pieces is made");

    check(xtouch_mirror_taken() == 0, "nothing was taken yet");

    check(!xtouch_mirror_push(0, 0, XTOUCH_MIRROR_TILE_PIXELS + 1, 1, piece),
          "a piece that is too big does not go into the room");
    check(xtouch_mirror_drops() == 1, "the piece that did not fit is counted");

    // The room holds only a few pieces: the pieces that come after it wait
    // for room.
    uint16_t small[4];

    memset(small, 0, sizeof(small));

    for (int i = 0; i < XTOUCH_MIRROR_SLOTS; i++)
    {
        check(xtouch_mirror_push(0, 0, 2, 2, small), "a piece goes into the room");
    }

    check(!xtouch_mirror_has_room(), "the room is full");
    check(!xtouch_mirror_push(0, 0, 2, 2, small), "a piece that does not fit is dropped");
    check(xtouch_mirror_drops() == 2, "the piece that did not fit is counted");

    // The pieces come out one by one, and the room is free again.
    for (int i = 0; i < XTOUCH_MIRROR_SLOTS; i++)
    {
        size_t length = 0;
        const uint8_t *message = xtouch_mirror_take(&length);

        check(message != NULL, "a piece comes out of the room");
        check(length == XTOUCH_MIRROR_HEAD + XTOUCH_MIRROR_RUN_BYTES,
              "the flat piece is only one run long");

        xtouch_mirror_give_back(message);
    }

    check(xtouch_mirror_has_room(), "the room is free again");
    check(xtouch_mirror_taken() == XTOUCH_MIRROR_SLOTS, "the room says how many pieces were taken");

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
    printf("the screen of the device\n");

    test_a_piece_of_the_screen();
    test_a_flat_piece_of_the_screen();
    test_a_long_run();
    test_a_piece_that_does_not_fit();
    test_without_a_room();
    test_the_messages_without_pixels();
    test_the_request_to_draw_the_screen();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
