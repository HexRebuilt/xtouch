#ifndef _XLCD_DATASOURCE
#define _XLCD_DATASOURCE

// Status sources.
//
// The device always talks to the printer directly for commands (its own MQTT
// connection, user bblp). Where the *status* comes from is a separate choice:
//
//   PRINTER        the printer's own push_status (LAN mode)
//   BAMBUddY_MQTT  a Bambuddy instance publishing to the user's MQTT broker
//   BAMBUddY_REST  a Bambuddy instance polled over its REST API
//   HA_MQTT        a Home Assistant MQTT feed
//   BAMBU_CLOUD    the cloud of Bambu, through the account of the user
//
// The Bambuddy payload carries the same fields as the printer's push_status
// (temperatures, speeds, print state and the full AMS inventory), so one
// mapper serves both. The cloud publishes the very same payload, so the
// cloud is read with the same reader as well.

#include "types.h"

#ifdef __cplusplus
extern "C"
{
#endif

static inline int xtouch_datasource_mode(void)
{
    return xTouchConfig.xTouchDataSource;
}

// True when the status does not come from the printer's own MQTT. The printer
// connection then only carries commands.
static inline bool xtouch_datasource_is_external(void)
{
    return xtouch_datasource_mode() != XTOUCH_DATASOURCE_PRINTER;
}

// True when the status comes from the REST API of BambuBuddy.
//
// The user gave the address of the instance and the key of its API, and no
// broker to talk to: the key is the way into the instance and the broker is
// the other way. Asking a broker that is not there is a question to nothing.
//
// The commands go through the same API, and the connection with the printer
// is not made at all. The memory of the chip holds the page of the setup and
// one secure connection: the secure connection of the printer and the secure
// connection of the API do not fit in the room that is left, and the one that
// comes second is told that there is no room for it.
static inline bool xtouch_datasource_uses_bambuddy_rest(void)
{
    if (xTouchConfig.xTouchBambuddyUrl[0] == '\0')
    {
        return false;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBUDDY_REST)
    {
        return true;
    }

    return xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBUDDY_MQTT &&
           xTouchConfig.xTouchBrokerHost[0] == '\0';
}

// Writes the status source and its credentials to the settings file.
void xtouch_datasource_save_config(void);

// Sends a command to the printer through the API of BambuBuddy.
//
// The declaration is here and the body is in the file of the source: the
// file of the source is only in the file that starts the device, and the
// command is asked from the file of the device.
//
// The call that says what happened is made in the task of the source, so it
// may not touch the screen.
//
// Returns true when the command was left in the queue.
extern bool xtouch_datasource_command_send(const char *request, void (*done)(bool));

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
