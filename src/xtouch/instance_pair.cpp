// The address of the instance of BambuBuddy and its key.
//
// The pair is here, and not in the settings of the device, because the
// settings are read by everybody and the pair is read by the task of the
// instance alone.
//
// The copy is made under a lock: the task of the user writes the pair when
// the page of the setup saves, and the task of the instance is asking the
// instance at the same time. Without the lock a reader can take the address
// of one instance and the key of another one.

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "instance_pair.hpp"

static portMUX_TYPE xtouchInstanceMux = portMUX_INITIALIZER_UNLOCKED;

static XTouchInstancePair xtouchInstancePair = {{0}, {0}};

extern "C" void xtouch_instance_pair_set(const char *url, const char *key)
{
    XTouchInstancePair pair;

    xtouch_instance_pair_fill(&pair, url, key);

    portENTER_CRITICAL(&xtouchInstanceMux);
    xtouchInstancePair = pair;
    portEXIT_CRITICAL(&xtouchInstanceMux);
}

extern "C" void xtouch_instance_pair_get(char *url, size_t urlLen, char *key, size_t keyLen)
{
    XTouchInstancePair pair;

    portENTER_CRITICAL(&xtouchInstanceMux);
    pair = xtouchInstancePair;
    portEXIT_CRITICAL(&xtouchInstanceMux);

    xtouch_instance_pair_take(&pair, url, urlLen, key, keyLen);
}

extern "C" bool xtouch_instance_pair_known(void)
{
    bool known;

    portENTER_CRITICAL(&xtouchInstanceMux);
    known = xtouch_instance_pair_usable(&xtouchInstancePair);
    portEXIT_CRITICAL(&xtouchInstanceMux);

    return known;
}
