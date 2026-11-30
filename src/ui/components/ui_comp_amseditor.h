#ifndef _UI_COMP_AMSEDITOR_H
#define _UI_COMP_AMSEDITOR_H

#include "../ui.h"

#ifdef __cplusplus
extern "C" {
#endif

    // AMS slot browser and per-slot filament editor. Opens as an overlay on
    // top of the current screen and is dismissed with the close button.
    void ui_amsEditor_open(void);
    void ui_amsEditor_close(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
