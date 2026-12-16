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

#include "provision_fields.h"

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

// Did the place of the status change?
//
// The status of the printer comes from a connection of its own: the
// connection with the instance of Bambuddy, the connection with the printer
// itself, or the connection with a broker of messages. A change of the
// source, or of the address of the instance, wants a connection that is not
// there yet.
//
// A connection that is made while the device is running asks for its room
// from a memory that is in pieces: the handshake of TLS wants twenty
// kilobytes in one piece, and the memory of the chip does not have them
// after the page of the setup has been served. The device therefore starts
// itself again when the place of the status changes: the connection is made
// at the start of the device, when the memory of the chip is still whole,
// and the source of the status is the one that is wanted.
//
// An empty field keeps what the device knows. The field of the source is
// empty when the browser did not send it — and a browser that sends a page
// without its radio must not turn the device into another source: the
// device went on with the source it had.
static inline bool xtouch_settings_status_place_changed(const char *oldSource,
                                                         const char *oldUrl,
                                                         const char *newSource,
                                                         const char *newUrl)
{
    const char *source = (newSource != NULL && newSource[0] != '\0')
                             ? newSource
                             : ((oldSource != NULL) ? oldSource : "");

    const char *url = (newUrl != NULL && newUrl[0] != '\0')
                          ? newUrl
                          : ((oldUrl != NULL) ? oldUrl : "");

    // The device does not know where the status comes from: it starts again
    // and finds out.
    if (source[0] == '\0' || oldSource == NULL || oldSource[0] == '\0')
    {
        return true;
    }

    // Another source is another place, and another connection.
    if (strcmp(source, oldSource) != 0)
    {
        return true;
    }

    // The address of the instance matters only when the instance is the place
    // of the status.
    if (strcmp(source, XTOUCH_SOURCE_BAMBUDDY_MQTT) == 0 ||
        strcmp(source, XTOUCH_SOURCE_BAMBUDDY_REST) == 0)
    {
        const char *before = (oldUrl != NULL) ? oldUrl : "";

        return strcmp(url, before) != 0;
    }

    return false;
}

#endif
