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

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
