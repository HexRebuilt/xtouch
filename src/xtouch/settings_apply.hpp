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

    // The connection with the instance of BambuBuddy is opened while the
    // memory of the chip is as whole as it is going to be.
    //
    // The handshake of TLS wants its room in one piece, and the arithmetic of
    // the key of four thousand and ninety-six bits of the certificate of the
    // instance wants four pieces of a kilobyte in one piece each. The device
    // that has just served a page of the setup has its memory in pieces, and
    // a handshake made then fails with a certificate that is "not trusted"
    // when the truth is that the chip had no room left.
    //
    // The connection that is opened here is kept, and the questions that
    // follow use it.
    if (xtouch_datasource_uses_bambuddy_rest())
    {
        xtouch_http_warm_up(xTouchConfig.xTouchBambuddyUrl, XTOUCH_CERTIFICATE_BAMBUDDY);
    }

    // The source of the status is asked again with the new address.
    xtouch_datasource_apply_settings();
}

#endif
