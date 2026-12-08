#ifndef _UI_COMP_OBJECTSKIP_H
#define _UI_COMP_OBJECTSKIP_H

#include "../ui.h"

#ifdef __cplusplus
extern "C" {
#endif

    // Opens the panel of the objects of the plate.
    //
    // The panel shows the plate of the printer with the objects that are on
    // it, and the user chooses the objects that are to be skipped. It opens
    // as an overlay on top of the current screen and is dismissed with the
    // close button.
    void ui_objectSkip_open(void);

    // Closes the panel.
    void ui_objectSkip_close(void);

    // The object that is under the point that is given.
    //
    // The number of the object is the number it carries on the plate, so the
    // first object of the plate is the number one. The answer is -1 when
    // there is no object under the point.
    int ui_objectSkip_object_at(int x, int y);

    // The plate of the printer, or NULL when the panel is not open.
    lv_obj_t *ui_objectSkip_plate(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
