#ifndef _XLCD_MATERIALS_SOURCE_HPP
#define _XLCD_MATERIALS_SOURCE_HPP

// The source that a fetch of the spools of the user uses.
//
// The page of the setup has a field of the address of BambuBuddy and a field
// of its key. The two fields are read on every fetch of the list of the
// spools, and the rule of what to do with them is here, away from the
// network, so that it can be tried without a device.
//
// The rule:
//
//   - the address that is written in the page is the address of the fetch.
//     The user may be trying a new address before he saves the page, and the
//     list of the spools of that address is what he wants to see;
//   - an empty field of the address is the address that the device knows;
//   - the key is a secret and is never shown in the page, so an empty field
//     of the key is **always** the key that the device knows.
//
// What a fetch does **not** do:
//
//   - a fetch does not write the settings of the device. The settings are
//     written by the save of the page and by nothing else. A question that
//     writes the settings is a question that can break a source that works,
//     without the user having asked for it.
//
// The empty key and the empty address are two different things, and the rule
// keeps them apart.

#include <stddef.h>
#include <string.h>

// Puts the address and the key of the fetch into the rooms that are given.
//
// The typed values are the ones of the page and the stored values are the
// ones the device knows. A value that is not written is not a value.
static inline void xtouch_materials_source_for_fetch(const char *typedUrl,
                                                     const char *typedKey,
                                                     const char *storedUrl,
                                                     const char *storedKey,
                                                     char *url, size_t urlSize,
                                                     char *key, size_t keySize)
{
    if (url == NULL || urlSize == 0)
    {
        return;
    }

    if (key == NULL || keySize == 0)
    {
        return;
    }

    const char *chosenUrl = (typedUrl != NULL && typedUrl[0] != '\0') ? typedUrl : storedUrl;
    const char *chosenKey = (typedKey != NULL && typedKey[0] != '\0') ? typedKey : storedKey;

    if (chosenUrl == NULL)
    {
        chosenUrl = "";
    }

    if (chosenKey == NULL)
    {
        chosenKey = "";
    }

    strncpy(url, chosenUrl, urlSize - 1);
    url[urlSize - 1] = '\0';

    strncpy(key, chosenKey, keySize - 1);
    key[keySize - 1] = '\0';
}

#endif
