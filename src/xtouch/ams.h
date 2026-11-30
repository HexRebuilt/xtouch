#ifndef _XLCD_AMS
#define _XLCD_AMS

#ifdef __cplusplus
extern "C"
{
#endif

#include <Arduino.h>
#include "xtouch/bbl/bbl-errors.h"
#include <pgmspace.h>
    // The tray that feeds the print. The numbering is the one Bambu Studio
    // uses: a regular AMS numbers its slots "ams_id * 4 + slot" (0-15), an
    // AMS-HT its own unit id (128 and up), the external spool 254, or 255 for
    // the second one of a dual-nozzle printer.
    extern void xtouch_ams_parse_tray_now(int tray_now);
    extern void xtouch_ams_parse_status(int ams_status);
    extern bool xtouch_has_ams();
    extern bool xtouch_can_load_filament();
    extern bool xtouch_can_unload_filament();

#ifdef __cplusplus
}
#endif

#endif