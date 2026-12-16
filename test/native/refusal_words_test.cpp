// The words of a refusal of the instance of BambuBuddy.
//
// The number of the refusal is turned into words, because a number is
// nothing that a user can do anything about. The words say what the instance
// refused and why, and the name of the command says which command it was.
//
// The test says that every number of the refusal has words of its own, that
// the name of the command is in the words, and that the words fit in the room
// of the screen.

#include <stdio.h>
#include <string.h>

#include "../../src/xtouch/refusal_words.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool condition, const char *what)
{
    checks++;

    if (!condition)
    {
        failures++;
        printf("  FAILED: %s\n", what);
    }
}

static const char *words_of(int status, const char *name)
{
    static char words[XTOUCH_REFUSAL_WORDS_MAX];

    return xtouch_refusal_words(words, sizeof(words), status, name);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    // The key is not accepted: the user has to look at the key.
    check(strstr(words_of(401, "the light of the chamber"), "DOES NOT ACCEPT THE KEY") != NULL,
          "the refusal of the key says that the key is not accepted");
    check(strstr(words_of(403, "the light of the chamber"), "DOES NOT ACCEPT THE KEY") != NULL,
          "the refusal of the key says the same thing for 403");

    // The address is not an address of the instance.
    check(strstr(words_of(404, "the skip of the objects"), "NOT AN ADDRESS OF THE INSTANCE") != NULL,
          "the refusal of the address says that the address is wrong");

    // The place does not exist.
    check(strstr(words_of(422, "the filament of the slot"), "DOES NOT KNOW THIS PLACE") != NULL,
          "the refusal of the place says that the place is unknown");

    // The instance did not answer.
    check(strstr(words_of(0, "the loading of the filament"), "DID NOT ANSWER") != NULL,
          "the silence of the instance says that it did not answer");

    // The instance is in trouble: it is not the command that is wrong.
    check(strstr(words_of(500, "the speed of the print"), "IN TROUBLE") != NULL,
          "the trouble of the instance says that the instance is in trouble");
    check(strstr(words_of(503, "the speed of the print"), "IN TROUBLE") != NULL,
          "the trouble of the instance says the same thing for 503");

    // Anything else.
    check(strstr(words_of(418, "the speed of the print"), "REFUSED THE COMMAND") != NULL,
          "a refusal without a name of its own says that the command was refused");

    // The name of the command is in the words: a refusal that does not name
    // the command is a refusal the user cannot do anything about.
    check(strncmp(words_of(403, "the light of the chamber"), "the light of the chamber", 24) == 0,
          "the name of the command is at the beginning of the words");
    check(strncmp(words_of(403, NULL), "the command", 11) == 0,
          "a command without a name is called the command");

    // The words fit in the room of the screen.
    check(strlen(words_of(403, "the taking out of the filament")) < XTOUCH_REFUSAL_WORDS_MAX,
          "the words of a refusal fit in their room");

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
