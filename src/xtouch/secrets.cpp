// The store of the secrets of the device.
//
// The secrets live in the NVS of the chip: a file of the filesystem can be
// read by a program that gets hold of the flash of the device, the NVS is
// not that easy to read. The NVS itself is not encrypted without the
// encryption of the flash, so this is a step and not a wall.
//
// A secret that cannot be stored is not stored: the caller keeps it in the
// file it came from, so a device with a broken store still reaches its
// printer.

#include <Arduino.h>
#include <Preferences.h>
#include <string.h>

#include "debug.h"
#include "secrets.h"

bool xtouch_secret_store(const char *group, const char *name, const char *value)
{
    if (group == NULL || group[0] == '\0' || name == NULL || name[0] == '\0')
    {
        return false;
    }

    // The NVS of the chip takes a name of at most 15 characters.
    if (strlen(group) > XTOUCH_SECRET_NAME_MAX || strlen(name) > XTOUCH_SECRET_NAME_MAX)
    {
        ConsoleError.println(F("[XTouch][Secrets] The name of a secret is too long"));
        return false;
    }

    if (value == NULL || value[0] == '\0')
    {
        // An empty value means that the secret is not there any more.
        xtouch_secret_forget(group, name);
        return true;
    }

    Preferences preferences;

    if (!preferences.begin(group, false))
    {
        ConsoleError.println(F("[XTouch][Secrets] The storage is not available"));
        return false;
    }

    size_t written = preferences.putString(name, value);
    preferences.end();

    if (written != strlen(value))
    {
        ConsoleError.println(F("[XTouch][Secrets] A secret could not be stored"));
        return false;
    }

    return true;
}

bool xtouch_secret_load(const char *group, const char *name, char *out, size_t outLen)
{
    if (group == NULL || group[0] == '\0' || name == NULL || name[0] == '\0' ||
        out == NULL || outLen == 0)
    {
        return false;
    }

    out[0] = '\0';

    Preferences preferences;

    if (!preferences.begin(group, true))
    {
        return false;
    }

    // The store is asked whether it knows the secret first: the library
    // complains in the log about every secret that is not there, and a
    // secret that is not there is the normal case for a device that was
    // never set up.
    String value = preferences.isKey(name) ? preferences.getString(name, "") : String("");
    preferences.end();

    if (value.length() == 0)
    {
        return false;
    }

    strncpy(out, value.c_str(), outLen - 1);
    out[outLen - 1] = '\0';

    return true;
}

void xtouch_secret_forget(const char *group, const char *name)
{
    if (group == NULL || group[0] == '\0' || name == NULL || name[0] == '\0')
    {
        return;
    }

    Preferences preferences;

    if (!preferences.begin(group, false))
    {
        return;
    }

    preferences.remove(name);
    preferences.end();
}
