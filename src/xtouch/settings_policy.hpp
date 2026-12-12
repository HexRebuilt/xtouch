#ifndef _XLCD_SETTINGS_POLICY
#define _XLCD_SETTINGS_POLICY

// The rules of the settings of the device.
//
// The rule of this file is the one that decides what the device does with
// the settings that the page of the setup has just stored: it takes them as
// they are, or it starts itself again to join another network.
//
// The rule is here, and not in the page, because it is a rule and not a
// page: it can be read, and it can be tried, without a browser and without
// a device.

#include <stdbool.h>
#include <string.h>

// Did the network of the device change?
//
// A device that changes its network has to join the new one, and the only
// honest way of doing that is to start again: the radio, the address of the
// device and the page of the setup all move with the network. Every other
// setting is taken by the device that is running, and a device that starts
// itself again takes the answer of the page away with it.
//
// An empty password keeps the password the device knows, so it is not a
// change of the network: the field of the password is empty because the
// password is not shown in the page, and an empty field is not a wish to
// change it.
static inline bool xtouch_settings_network_changed(const char *oldSsid,
                                                    const char *oldPassword,
                                                    const char *newSsid,
                                                    const char *newPassword)
{
    // A device without a network keeps the network it has. The page of the
    // setup refuses a name that is empty, so this case does not come to the
    // rule in the life of the device.
    if (newSsid == NULL || newSsid[0] == '\0')
    {
        return false;
    }

    // A device that had no network has to join one: the radio is in the
    // mode of the access point of the device, and it has to go back to the
    // mode of a station.
    if (oldSsid == NULL || oldSsid[0] == '\0')
    {
        return true;
    }

    // Another name of the network is another network.
    if (strcmp(oldSsid, newSsid) != 0)
    {
        return true;
    }

    // A password that is typed and is not the one the device knows is a
    // change of the network.
    if (newPassword != NULL && newPassword[0] != '\0')
    {
        if (oldPassword == NULL || strcmp(oldPassword, newPassword) != 0)
        {
            return true;
        }
    }

    return false;
}

#endif
