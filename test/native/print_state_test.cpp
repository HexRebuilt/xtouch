// The state of the print, in the words of the source.
//
// The screen of the device says what the printer is doing, and the word that
// comes from the source has to be turned into the state of the device. A
// word that is turned into the wrong state puts the screen in a state that
// is not the state of the printer: the screen says that the print is running
// while the printer is finished, or the other way round.
//
// The rule is here so that it can be tried without a device and without a
// printer.

#include <stdio.h>
#include <string.h>

#include "xtouch/print_state.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool condition, const char *what)
{
    checks++;

    if (!condition)
    {
        failures++;
        printf("   NOT TRUE: %s\n", what);
    }
}

static void test_the_words_of_bambuddy(void)
{
    printf("the words that BambuBuddy uses\n");

    check(xtouch_print_state_from_word("RUNNING") == XTOUCH_PRINT_STATE_RUNNING,
          "RUNNING is a print that is running");

    check(xtouch_print_state_from_word("FINISH") == XTOUCH_PRINT_STATE_FINISHED,
          "FINISH is a print that is done");

    check(xtouch_print_state_from_word("FAILED") == XTOUCH_PRINT_STATE_FAILED,
          "FAILED is a print that went wrong");

    check(xtouch_print_state_from_word("PAUSE") == XTOUCH_PRINT_STATE_PAUSED,
          "PAUSE is a print that is held");

    check(xtouch_print_state_from_word("PREPARE") == XTOUCH_PRINT_STATE_PREPARE,
          "PREPARE is a print that is being prepared");
}

static void test_the_other_spellings(void)
{
    printf("the other spellings of the same words\n");

    check(xtouch_print_state_from_word("FINISHED") == XTOUCH_PRINT_STATE_FINISHED,
          "FINISHED is a print that is done");

    check(xtouch_print_state_from_word("PAUSED") == XTOUCH_PRINT_STATE_PAUSED,
          "PAUSED is a print that is held");

    check(xtouch_print_state_from_word("PREPARING") == XTOUCH_PRINT_STATE_PREPARE,
          "PREPARING is a print that is being prepared");

    check(xtouch_print_state_from_word("SLICING") == XTOUCH_PRINT_STATE_PREPARE,
          "SLICING is a print that is being prepared");

    check(xtouch_print_state_from_word("PRINTING") == XTOUCH_PRINT_STATE_RUNNING,
          "PRINTING is a print that is running");
}

static void test_the_edges(void)
{
    printf("the edges of the rule\n");

    check(xtouch_print_state_from_word(NULL) == XTOUCH_PRINT_STATE_IDLE,
          "a word that is not there is a printer that is not printing");

    check(xtouch_print_state_from_word("") == XTOUCH_PRINT_STATE_IDLE,
          "an empty word is a printer that is not printing");

    check(xtouch_print_state_from_word("SOMETHING ELSE") == XTOUCH_PRINT_STATE_IDLE,
          "a word the device does not know is a printer that is not printing");

    check(xtouch_print_state_from_word("running") == XTOUCH_PRINT_STATE_IDLE,
          "the words of the source are in capitals");
}

int main(void)
{
    test_the_words_of_bambuddy();
    test_the_other_spellings();
    test_the_edges();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
