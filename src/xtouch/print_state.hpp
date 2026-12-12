#ifndef _XLCD_PRINT_STATE
#define _XLCD_PRINT_STATE

// The state of the print, in the words of the source.
//
// The printer says what it is doing in its own words, and the device has its
// own words for it. The rule that turns one into the other is here, away
// from the source, so it can be tried without a device and without a
// printer.
//
// A word that the rule does not know is not a failure: the printer is
// treated as one that is not printing, which is what a printer that is not
// printing looks like. The other spellings of the same words are accepted as
// well, because a word the device does not know must not put the screen in a
// state that is not the state of the printer.

#include <string.h>

// The states of the print of the device.
//
// The names are the ones of the device, not the ones of the source.
enum XTouchPrintState
{
    XTOUCH_PRINT_STATE_IDLE = 0,
    XTOUCH_PRINT_STATE_RUNNING = 1,
    XTOUCH_PRINT_STATE_PAUSED = 2,
    XTOUCH_PRINT_STATE_FINISHED = 3,
    XTOUCH_PRINT_STATE_PREPARE = 4,
    XTOUCH_PRINT_STATE_FAILED = 5,
};

// Turns the word of the source into the state of the device.
//
// The word of BambuBuddy has been seen as "RUNNING", "FINISH" and "FAILED".
// The other spellings of the same words are the ones of the printer itself
// and of the other sources of the status.
static inline int xtouch_print_state_from_word(const char *word)
{
    if (word == NULL)
    {
        return XTOUCH_PRINT_STATE_IDLE;
    }

    if (strcmp(word, "RUNNING") == 0 || strcmp(word, "PRINTING") == 0)
    {
        return XTOUCH_PRINT_STATE_RUNNING;
    }

    if (strcmp(word, "PAUSE") == 0 || strcmp(word, "PAUSED") == 0)
    {
        return XTOUCH_PRINT_STATE_PAUSED;
    }

    if (strcmp(word, "PREPARE") == 0 || strcmp(word, "PREPARING") == 0 ||
        strcmp(word, "SLICING") == 0)
    {
        return XTOUCH_PRINT_STATE_PREPARE;
    }

    if (strcmp(word, "FINISH") == 0 || strcmp(word, "FINISHED") == 0 ||
        strcmp(word, "COMPLETED") == 0 || strcmp(word, "DONE") == 0)
    {
        return XTOUCH_PRINT_STATE_FINISHED;
    }

    if (strcmp(word, "FAILED") == 0 || strcmp(word, "FAIL") == 0 ||
        strcmp(word, "ERROR") == 0)
    {
        return XTOUCH_PRINT_STATE_FAILED;
    }

    return XTOUCH_PRINT_STATE_IDLE;
}

#endif
