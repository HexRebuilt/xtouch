#ifndef _UI_COMP_AMSEDITOR_H
#define _UI_COMP_AMSEDITOR_H

#include "../ui.h"

#ifdef __cplusplus
extern "C" {
#endif

    // AMS slot browser and per-slot filament editor. Opens as an overlay on
    // top of the current screen and is dismissed with the close button.
    void ui_amsEditor_open(void);

    // Opens the editor on the slot that is given.
    //
    // The unit is the number of the AMS unit, counted from zero. The
    // external spool is the unit -1. The tray is the number of the slot in
    // the unit.
    void ui_amsEditor_open_slot(int unit, int tray);

    void ui_amsEditor_close(void);

    // The number of the objects the editor refused to make, because the
    // memory of the screen had no room for them. Every refusal is a hole in
    // the screen. The harness reads it, and the log of the device says it.
    uint32_t ui_amsEditor_refusals(void);

    // Gives the number of the refusals back, so a new opening starts at zero.
    void ui_amsEditor_forget_refusals(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
