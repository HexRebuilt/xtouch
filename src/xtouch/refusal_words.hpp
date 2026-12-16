#ifndef _XLCD_REFUSAL_WORDS_HPP
#define _XLCD_REFUSAL_WORDS_HPP

// The words of a refusal of the instance of BambuBuddy.
//
// The number of the refusal is turned into words, because a number is
// nothing that a user can do anything about. The words say what the instance
// refused and why, and the name of the command says which command it was.
//
// The file is free of the chip: it can be tried on the machine of the
// developer (test/native/refusal_words_test.cpp).

#include <stdio.h>

// The room of the words of a refusal.
#define XTOUCH_REFUSAL_WORDS_MAX 96

// Writes the words of a refusal into a room.
//
// The name of the command is the first thing in the words: a refusal that
// does not name the command is a refusal the user cannot do anything about.
//
// Returns the words.
inline const char *xtouch_refusal_words(char *out, size_t outLen, int status, const char *name)
{
    if (out == NULL || outLen == 0)
    {
        return "";
    }

    const char *reason = "";

    if (status == 401 || status == 403)
    {
        reason = "THE INSTANCE DOES NOT ACCEPT THE KEY.";
    }
    else if (status == 404)
    {
        reason = "THE ADDRESS IS NOT AN ADDRESS OF THE INSTANCE.";
    }
    else if (status == 405)
    {
        reason = "THE INSTANCE DOES NOT TAKE THIS COMMAND AT THIS PLACE.";
    }
    else if (status == 422)
    {
        reason = "THE INSTANCE DOES NOT KNOW THIS PLACE.";
    }
    else if (status == 0)
    {
        reason = "THE INSTANCE DID NOT ANSWER.";
    }
    else if (status >= 500)
    {
        // The instance is in trouble: it is not the command that is wrong.
        reason = "THE INSTANCE IS IN TROUBLE.";
    }
    else
    {
        reason = "THE INSTANCE REFUSED THE COMMAND.";
    }

    snprintf(out, outLen, "%s: %s",
             (name != NULL && name[0] != '\0') ? name : "the command", reason);

    return out;
}

#endif
