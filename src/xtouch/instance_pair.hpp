#ifndef _XLCD_INSTANCE_PAIR_HPP
#define _XLCD_INSTANCE_PAIR_HPP

// The address of the instance of BambuBuddy and its key.
//
// The two are settings of the device, and the settings are written while the
// device is running: the task of the user writes them when the page of the
// setup saves, and the task of the instance is asking the instance at the
// same time.
//
// A reader that takes the address and the key at two different moments can
// get the address of one instance and the key of another one. The instance
// refuses the key of another instance, and the status stops coming for a
// reason that nobody can see.
//
// The pair is therefore copied in one piece, and the copy is made under a
// lock. The rules of the copy are here, away from the lock, so that they can
// be tried on the host (test/native/instance_pair_test.cpp).

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#ifdef __cplusplus
extern "C"
{
#endif

// The room of the address of the instance.
#define XTOUCH_INSTANCE_URL_MAX 64

// The room of the key of the instance.
#define XTOUCH_INSTANCE_KEY_MAX 64

// The address of the instance and its key.
typedef struct
{
    char url[XTOUCH_INSTANCE_URL_MAX];
    char key[XTOUCH_INSTANCE_KEY_MAX];
} XTouchInstancePair;

#ifdef __cplusplus
}
#endif

// Puts the address and the key into the pair.
//
// An address that does not fit is cut, and the key that is left is cut with
// it: a key that is cut is a key that the instance refuses, and the device
// has to know that before it asks.
static inline void xtouch_instance_pair_fill(XTouchInstancePair *pair,
                                              const char *url, const char *key)
{
    if (pair == NULL)
    {
        return;
    }

    memset(pair, 0, sizeof(*pair));

    if (url != NULL)
    {
        strncpy(pair->url, url, sizeof(pair->url) - 1);
    }

    if (key != NULL)
    {
        strncpy(pair->key, key, sizeof(pair->key) - 1);
    }
}

// Takes the address and the key out of the pair.
//
// The two come out of the same copy, so they always belong to the same
// instance.
static inline void xtouch_instance_pair_take(const XTouchInstancePair *pair,
                                             char *url, size_t urlLen,
                                             char *key, size_t keyLen)
{
    if (pair == NULL)
    {
        return;
    }

    if (url != NULL && urlLen > 0)
    {
        strncpy(url, pair->url, urlLen - 1);
        url[urlLen - 1] = '\0';
    }

    if (key != NULL && keyLen > 0)
    {
        strncpy(key, pair->key, keyLen - 1);
        key[keyLen - 1] = '\0';
    }
}

// True when the device knows the address of the instance.
static inline bool xtouch_instance_pair_usable(const XTouchInstancePair *pair)
{
    return pair != NULL && pair->url[0] != '\0';
}

#ifdef __cplusplus
extern "C"
{
#endif

    // Puts the address and the key of the instance into the place of the
    // device.
    //
    // The pair is put in one piece: a reader that is asking the instance at
    // this moment sees the old pair or the new one, and never a mixture of
    // the two.
    void xtouch_instance_pair_set(const char *url, const char *key);

    // Takes the address and the key of the instance in one piece.
    //
    // The two come out of the same copy. An address that the device does not
    // know comes out empty.
    void xtouch_instance_pair_get(char *url, size_t urlLen, char *key, size_t keyLen);

    // True when the device knows the address of the instance.
    bool xtouch_instance_pair_known(void);

#ifdef __cplusplus
}
#endif

#endif
