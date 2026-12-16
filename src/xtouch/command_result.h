#ifndef _XLCD_COMMAND_RESULT
#define _XLCD_COMMAND_RESULT

// What the screen of the device is told about a command that did not go out.
//
// The command goes out in the task of the instance, and the screen is drawn by
// the task of the user. The task of the instance leaves the words of the
// refusal here, and the task of the user takes them in its loop and says them
// on the screen: the framework of the screen belongs to that task alone.
//
// A command that did not go out is a command the printer never heard of. A
// button that changes when nothing happened is a lie, and the user has to
// know.
//
// The words stay until a command goes out: the user pressed a button, nothing
// happened, and the device has to keep saying so until it can do the thing
// the user asked for.

#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

// The room of the words of a refusal.
#define XTOUCH_COMMAND_REFUSAL_MAX 96

    // Leaves the words of a refusal.
    //
    // It is said from the task of the instance, and it says nothing to the
    // screen.
    void xtouch_command_result_refused(const char *words);

    // Takes the words of the refusal that is standing, if there is one.
    //
    // It is asked from the task of the user, and it is the only place where
    // the screen is told. The words are not taken: they stay until a command
    // goes out.
    //
    // Returns true when there were words.
    bool xtouch_command_result_words(char *out, size_t outLen);

    // Forgets the refusal.
    //
    // A command went out: the device can do the thing the user asked for, and
    // the words of the last refusal are not true any more.
    void xtouch_command_result_forget(void);

#ifdef __cplusplus
}
#endif

#endif
