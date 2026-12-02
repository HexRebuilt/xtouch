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

// Writes the status source and its credentials to the settings file.
void xtouch_datasource_save_config(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
