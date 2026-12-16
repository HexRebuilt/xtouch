// What the screen of the device is told about a command that did not go out.
//
// See command_result.h for the story.

#include <freertos/FreeRTOS.h>
#include <stdio.h>
#include <string.h>

#include "command_result.h"

static portMUX_TYPE xtouchCommandMux = portMUX_INITIALIZER_UNLOCKED;

static char xtouchCommandRefusal[XTOUCH_COMMAND_REFUSAL_MAX] = "";

extern "C" void xtouch_command_result_refused(const char *words)
{
    char copy[XTOUCH_COMMAND_REFUSAL_MAX];

    snprintf(copy, sizeof(copy), "%s", words != NULL ? words : "");

    portENTER_CRITICAL(&xtouchCommandMux);
    memcpy(xtouchCommandRefusal, copy, sizeof(xtouchCommandRefusal));
    portEXIT_CRITICAL(&xtouchCommandMux);
}

extern "C" bool xtouch_command_result_words(char *out, size_t outLen)
{
    char copy[XTOUCH_COMMAND_REFUSAL_MAX];

    portENTER_CRITICAL(&xtouchCommandMux);
    memcpy(copy, xtouchCommandRefusal, sizeof(copy));
    portEXIT_CRITICAL(&xtouchCommandMux);

    if (copy[0] == '\0')
    {
        if (out != NULL && outLen > 0)
        {
            out[0] = '\0';
        }

        return false;
    }

    if (out != NULL && outLen > 0)
    {
        strncpy(out, copy, outLen - 1);
        out[outLen - 1] = '\0';
    }

    return true;
}

extern "C" void xtouch_command_result_forget(void)
{
    portENTER_CRITICAL(&xtouchCommandMux);
    xtouchCommandRefusal[0] = '\0';
    portEXIT_CRITICAL(&xtouchCommandMux);
}
