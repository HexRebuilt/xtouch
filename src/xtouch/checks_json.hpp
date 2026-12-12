#ifndef _XLCD_CHECKS_JSON
#define _XLCD_CHECKS_JSON

// The answer of the device about a test of a section.
//
// The answer is data, so the page of the portal can read it without reading
// it with its eyes. A browser without scripts reads the same answer as a
// page, so nothing of the device is hidden from a browser that cannot run
// the scripts of the page.
//
// The building of the answer is here and not in the module of the tests, so
// it can be tried without a device and without a network.

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

// The states of a test.
#define XTOUCH_CHECK_IDLE 0
#define XTOUCH_CHECK_RUNNING 1
#define XTOUCH_CHECK_DONE 2

// The number of lines of an answer.
#define XTOUCH_CHECK_LINES_MAX 8

// The room of one line.
#define XTOUCH_CHECK_LINE_MAX 96

// Writes the answer of a test into a text.
//
// The answer is small: the state, whether the test found a problem, and the
// words of the result. The words are put in the answer as they are, and the
// quotation marks and the slashes of the words are made safe.
//
// The number of bytes that are needed is returned, the way the library of the
// device counts: a number that is not smaller than the room that was given
// means that the answer did not fit.
inline size_t xtouch_check_json(char *out, size_t outLen, int state, bool ok,
                                const char *const *lines, int count)
{
    const char *stateWord = "idle";

    if (state == XTOUCH_CHECK_RUNNING)
    {
        stateWord = "running";
    }
    else if (state == XTOUCH_CHECK_DONE)
    {
        stateWord = "done";
    }

    size_t used = 0;

    // The helper of the counting: the answer is written into the room that
    // was given, and the number of bytes that are needed is counted in every
    // case, so the caller knows whether the answer fitted.
    #define XTOUCH_CHECK_JSON_ADD(text)                       \
        do {                                                   \
            const char *add = (text);                          \
            size_t addLen = strlen(add);                       \
            if (out != NULL && used + addLen < outLen)         \
            {                                                  \
                memcpy(out + used, add, addLen);               \
            }                                                  \
            used += addLen;                                    \
        } while (0)

    XTOUCH_CHECK_JSON_ADD("{\"state\":\"");
    XTOUCH_CHECK_JSON_ADD(stateWord);
    XTOUCH_CHECK_JSON_ADD("\",\"ok\":");
    XTOUCH_CHECK_JSON_ADD(ok ? "true" : "false");
    XTOUCH_CHECK_JSON_ADD(",\"lines\":[");

    for (int i = 0; i < count && i < XTOUCH_CHECK_LINES_MAX; i++)
    {
        if (lines[i] == NULL)
        {
            continue;
        }

        if (i > 0)
        {
            XTOUCH_CHECK_JSON_ADD(",");
        }

        XTOUCH_CHECK_JSON_ADD("\"");

        for (const char *p = lines[i]; *p != '\0'; p++)
        {
            char safe[2] = {*p, '\0'};

            if (*p == '"' || *p == '\\')
            {
                safe[0] = '\\';
                safe[1] = *p;
                XTOUCH_CHECK_JSON_ADD(safe);
            }
            else if ((unsigned char)*p < 0x20)
            {
                // A word that has a control in it is said with a space: the
                // answer is read by a browser, and a browser does not want
                // control characters in the middle of a word.
                XTOUCH_CHECK_JSON_ADD(" ");
            }
            else
            {
                XTOUCH_CHECK_JSON_ADD(safe);
            }
        }

        XTOUCH_CHECK_JSON_ADD("\"");
    }

    XTOUCH_CHECK_JSON_ADD("]}");

    #undef XTOUCH_CHECK_JSON_ADD

    if (out != NULL && outLen > 0)
    {
        out[used < outLen ? used : outLen - 1] = '\0';
    }

    return used;
}

#endif
