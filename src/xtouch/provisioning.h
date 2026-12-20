#ifndef _XLCD_PROVISIONING
#define _XLCD_PROVISIONING

// The provisioning portal of the device.
//
// When the device has no network, it opens an access point of its own. The
// name of it and its password are shown on the screen, together with a code
// that joins the network with a phone. The phone then opens the portal,
// which is served over HTTPS with a certificate of the device itself.
//
// The portal writes the configuration the firmware reads at boot, so a device
// set up over the air and a device set up with a configuration file end up in
// the same state.

#include <stdbool.h>
#include <stddef.h>

#include "types.h"

#ifdef __cplusplus
extern "C"
{
#endif

    typedef enum XTouchProvisionState
    {
        // Nothing is running.
        XTOUCH_PROVISION_IDLE = 0,
        // The portal is being prepared: the certificate is made and the
        // access point is opened.
        XTOUCH_PROVISION_STARTING,
        // The portal answers.
        XTOUCH_PROVISION_RUNNING,
        // The configuration was written. The device restarts.
        XTOUCH_PROVISION_SAVED,
        // Something went wrong and the portal cannot be reached.
        XTOUCH_PROVISION_FAILED,
    } XTouchProvisionState;

    // The name and the password of the access point of the device.
    //
    // Both are filled in and true is returned when the device can tell who
    // it is. The password is drawn once, when the device is set up for the
    // first time, and kept in the non-volatile storage afterwards, so it does
    // not change from one boot to the next.
    bool xtouch_provision_identity(char *ssid, size_t ssidLen, char *password, size_t passwordLen);

    // The name and the password of the access point, as they are now. The
    // text belongs to the module and is valid until the portal is started
    // again.
    const char *xtouch_provision_ssid(void);
    const char *xtouch_provision_password(void);

    // The address of the portal the user has to open.
    //
    // The device is on the network of the user when it was set up already:
    // the portal is then on the address of the device there, and the phone
    // does not have to join the network of the device first. Without a
    // network of the user the address is the one of the network of the
    // device.
    //
    // The address is copied into the buffer of the caller: it is written by
    // the task of the portal and read by the screen of the device, so the
    // reader must not hold a pointer to it.
    bool xtouch_provision_url(char *out, size_t len);

    // The network the device is on, as it is shown to the user.
    //
    // It is the network of the user when the device is on one, and the
    // network of the device itself when it is not.
    //
    // The name is copied into the buffer of the caller, for the same reason
    // as the address.
    bool xtouch_provision_network(char *out, size_t len);

    // Whether the device is on the network of the user.
    bool xtouch_provision_on_network(void);

    // Prepares the secure side of the portal.
    //
    // The connection of the browser wants two pieces of sixteen kilobytes in
    // one piece each, and the memory of the chip is only in one piece at the
    // start of the device: the network of the user breaks it into bits. So
    // this is called before the network is up, and the secure side is kept
    // for as long as the portal lives.
    //
    // It is safe to call it more than once: the second call does nothing.
    bool xtouch_provision_prepare(void);

    // Opens the access point and starts the portal. The state of the portal
    // tells how far it got: XTOUCH_PROVISION_RUNNING means it answers.
    bool xtouch_provision_start(void);

    // Closes the access point and stops the portal.
    void xtouch_provision_stop(void);

    // How far the portal got.
    XTouchProvisionState xtouch_provision_state(void);

    // Why the portal stopped, or an empty string when there is nothing to
    // say. The text belongs to the module and is valid until the next call.
    const char *xtouch_provision_message(void);

    // The state of the task of the portal.
    //
    // It is a way to see what the portal is doing when the page does not
    // open: the state tells whether the task is waiting, running or gone.
    const char *xtouch_provision_task_state(void);

    // True while the portal is serving a browser.
    //
    // The printer waits for this to be over before it makes a *new* try: the
    // handshake of TLS wants room that the page is using at that moment. The
    // connection that is already there is not touched: the page of the setup
    // and the printer talk at the same time.
    bool xtouch_provision_serving(void);

    // Says that the printer was tried at, or that there is no printer to try
    // at.
    //
    // The portal waits for this before it looks for the networks around the
    // device: the look takes a piece of the memory of the chip, and the
    // connection of the printer wants that piece more than the look does.
    void xtouch_provision_printer_tried(void);

    // Waits until the printer was tried at, or until the time is over.
    void xtouch_provision_wait_for_printer(uint32_t timeoutMs);

    // True when the configuration was written and the device has to take it.
    bool xtouch_provision_saved(void);

    // True when the device has to start itself again after the settings were
    // stored.
    //
    // The device starts itself again only when the network changed: the
    // device has to join the new network, and the only honest way of doing
    // that is to start. Every other setting is taken by the device that is
    // running, and a device that starts itself again takes the answer of the
    // page away with it.
    bool xtouch_provision_restart_wanted(void);

    // Forgets that a configuration was written, so the device can try again.
    void xtouch_provision_reset(void);

    // The filament the portal chose for a slot.
    //
    // The portal runs in its own task, so it cannot talk to the framework of
    // the screen itself. It writes the filament here and says that it is
    // ready; the main loop takes it and tells the printer about it.
    extern XTouchAmsFilamentSetting xtouch_provision_filament;
    extern volatile bool xtouch_provision_filament_ready;

    // True when the filament command of the portal went to the printer.
    //
    // The main loop writes the answer before it gives the flag of the ready
    // back: the portal waits for the flag, and it reads the answer after it,
    // so the portal reads the answer of its own command. False says the
    // command was kept for the printer, because the printer could not take
    // it while the page of the setup holds the connection.
    extern volatile bool xtouch_provision_filament_sent;

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
