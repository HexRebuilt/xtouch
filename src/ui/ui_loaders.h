
#ifndef _V3CONTROLCOMP_UI_LOADERS_H
#define _V3CONTROLCOMP_UI_LOADERS_H
#ifdef __cplusplus
extern "C"
{
#endif
#include "ui.h"
#include "ui_msgs.h"

    void fillScreenData(int screen);
    void loadScreen(int screen);
    void initTopLayer();

    // True while the intro screen is still on the device.
    //
    // The intro screen is taken away when the device comes up, and the text
    // of a screen that is not there any more is a crash. Everything that
    // wants to say something on that screen asks this first.
    bool introScreenIsAlive(void);

    // Sets the text of the caption of the intro screen.
    //
    // It does nothing when the intro screen is gone, so it is safe to call
    // at any time.
    void introCaptionSet(const char *text);

    // Sets the text of the caption of the intro screen, with a text that
    // carries a number.
    void introCaptionSetFmt(const char *format, ...);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif