#ifndef _XLCD_SETTINGS_APPLY
#define _XLCD_SETTINGS_APPLY

// Takes the settings that the page of the setup has just stored and gives
// them to the device that is running.
//
// The device does not start itself again: the browser that stored the
// settings is still there, and a device that starts itself again takes the
// answer of the page away with it. The browser sees the connection closed in
// the middle of the answer, and it says that the page of the setup is
// broken. The settings of the device are read again from the files that were
// just written, and the connections are asked again with what they say: the
// printer, the code of the printer and the source of the status.
//
// The device starts itself again only when the network changed: the device
// has to join the new network, and the only honest way of doing that is to
// start. That case is not here: it belongs to the loop of the device, which
// waits for the browser to have the answer of the page first.
//
// This file is included by the file that starts the device, and by nothing
// else: the connections of the device live in that file.

#include "xtouch/config.h"
#include "xtouch/settings.h"
#include "xtouch/datasource.h"
#include "xtouch/http.hpp"

static void xtouch_settings_apply_now(void)
{
    ConsoleInfo.println(F("[XTouch] The settings were stored; the device takes them now"));

    // The configuration and the settings are read again from the files that
    // were just written. The device that is running now knows the printer,
    // the code of the printer and the source of the status that the user has
    // just chosen.
    xtouch_load_config();
    xtouch_settings_loadSettings();

    // The connection with the printer is made again with the new address.
    xtouch_mqtt_apply_settings();

    // The connection with the instance of BambuBuddy is NOT touched.
    //
    // The device takes these settings only when the place of the status did
    // not change: the source of the status and the address of the instance
    // are the same as they were. The connection that is open is therefore the
    // right one, and it is kept: a connection that is made while the device
    // is running asks for its room from a memory that is in pieces, and the
    // handshake of TLS wants twenty kilobytes in one piece. That is why the
    // device starts itself again when the place of the status changes — the
    // connection is made at the start of the device, when the memory of the
    // chip is still whole.
    //
    // The task of the API of BambuBuddy asks again by itself: it reads the
    // address and the key of the instance every time it asks.

    // The source of the status is asked again with the new address.
    xtouch_datasource_apply_settings();
}

#endif
