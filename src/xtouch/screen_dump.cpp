// The screen of the device, written to the serial port.
//
// The device shows its screen on a panel of 320 by 240 pixels, and the only
// way to look at that panel is to be in front of it. This module writes the
// pieces of the screen to the serial port, so that the machine that is beside
// the device can put the pieces together into a picture.
//
// The module is only in the build of the test: the line of the serial port is
// the task of the network of the chip, and a picture of the screen is a lot of
// writing for the radio.

#include "xtouch/screen_dump.h"

#include "xtouch/debug.h"

#include <Arduino.h>

#include <stdio.h>
#include <string.h>

// The number of characters of one line of the writing.
//
// A line holds a whole number of runs, so that the machine that reads the
// line can put them together without knowing where they end.
#define XTOUCH_SCREEN_DUMP_LINE 480

static bool xtouchScreenDumpArmed = false;

// Writes the line that is full and starts a new one.
static void xtouch_screen_dump_flush_line(char *line, int *at)
{
    line[*at] = '\0';

    ConsoleInfo.printf("[SCREEN] %s\n", line);

    *at = 0;
}

// Puts one run of the same colour into the line.
//
// The run is the length of the run and its colour: two characters for the
// length and four for the colour.
static void xtouch_screen_dump_put_run(char *line, int *at, int count, uint16_t colour)
{
    if (count <= 0)
    {
        return;
    }

    int written = snprintf(line + *at,
                           XTOUCH_SCREEN_DUMP_LINE - *at,
                           "%02x%04x",
                           count & 0xff,
                           colour);

    if (written < 0 || written >= XTOUCH_SCREEN_DUMP_LINE - *at)
    {
        // The run does not fit: the line is written out and the run is put
        // into the new line. A run is six characters, so the line always has
        // room for one.
        xtouch_screen_dump_flush_line(line, at);

        written = snprintf(line + *at,
                           XTOUCH_SCREEN_DUMP_LINE - *at,
                           "%02x%04x",
                           count & 0xff,
                           colour);
    }

    *at += written;

    if (*at >= XTOUCH_SCREEN_DUMP_LINE - 8)
    {
        xtouch_screen_dump_flush_line(line, at);
    }
}

void xtouch_screen_dump_arm(void)
{
    xtouchScreenDumpArmed = true;

    ConsoleInfo.println(F("[SCREEN] the screen is written to the serial port"));
}

void xtouch_screen_dump_disarm(void)
{
    xtouchScreenDumpArmed = false;
}

bool xtouch_screen_dump_is_armed(void)
{
    return xtouchScreenDumpArmed;
}

void xtouch_screen_dump_piece(int x, int y, int width, int height, const uint16_t *pixels)
{
    if (!xtouchScreenDumpArmed || pixels == NULL || width <= 0 || height <= 0)
    {
        return;
    }

    ConsoleInfo.printf("[SCREEN] %d %d %d %d\n", x, y, width, height);

    // The line of the runs is on the stack of the task of the screen: the
    // memory of the program must not move, or the radio of the chip breaks
    // the memory of the chip in another way.
    char line[XTOUCH_SCREEN_DUMP_LINE];
    int at = 0;

    int total = width * height;
    int count = 0;
    uint16_t colour = pixels[0];

    for (int i = 0; i < total; i++)
    {
        uint16_t current = pixels[i];

        if (current != colour)
        {
            xtouch_screen_dump_put_run(line, &at, count, colour);

            colour = current;
            count = 0;
        }

        count++;

        if (count == 255)
        {
            // The length of a run is one character: a longer row of the same
            // colour is made of more runs.
            xtouch_screen_dump_put_run(line, &at, count, colour);

            count = 0;
        }
    }

    xtouch_screen_dump_put_run(line, &at, count, colour);

    if (at > 0)
    {
        xtouch_screen_dump_flush_line(line, &at);
    }

    ConsoleInfo.println(F("[SCREEN] end"));
}
