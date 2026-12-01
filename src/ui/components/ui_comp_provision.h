#ifndef _UI_COMP_PROVISION_H
#define _UI_COMP_PROVISION_H

#include "../ui.h"

#ifdef __cplusplus
extern "C" {
#endif

    // The screen of the provisioning portal.
    //
    // It shows the name and the password of the access point of the device,
    // a code that joins the network with a phone and the address of the
    // portal. It opens over whatever screen is showing, because the device
    // has to be able to reach it from anywhere.
    //
    // When the portal was opened by the user, the screen can be closed again
    // with the button in the corner. When the device has no network at all,
    // there is nothing to go back to and the button is left out.
    void ui_provision_open(bool closable);

    // Takes the screen away.
    void ui_provision_close(void);

    // Brings the screen up to date with the state of the portal. It is safe
    // to call it when the screen is not showing.
    void ui_provision_update(void);

    // True while the screen is showing.
    bool ui_provision_is_open(void);

    // The room the code of the network needs for the given text.
    //
    // The screen measures the room that is left before it draws the code,
    // because the framework falls over when it cannot make the object. The
    // room grows with the text, because a longer text needs a code with
    // more squares.
    //
    // It is public so the test on the host can check it against the
    // library that draws the code.
    size_t ui_provision_code_room(size_t payloadLen);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
