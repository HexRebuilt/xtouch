// The certificate of the user.
//
// The file of the device holds the certificate of the user, and the
// connections of TLS of the device take it from there when they are made for
// a thing of the user.
//
// The text of the certificate is kept in the memory of the chip while the
// device is on: the library of the chip keeps the address of the text and
// reads it when the handshake starts, and the text of the device may be
// gone by then.
//
// The text is not copied by the library of the chip: the library is given
// the text of the device and keeps the address of it. The text of the
// device therefore stays where it is until it is changed, and every
// connection that is made asks for it again.

#include <Arduino.h>
#include <LittleFS.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#include <stdlib.h>
#include <string.h>

#include "certificate.h"
#include "certificate_pem.hpp"
#include "debug.h"
#include "filesystem.h"
#include "paths.h"

#include "bbl-certs.h"

#include <mbedtls/x509.h>

// The lock of the text of the certificate.
//
// The text is read by the tasks that make a handshake, and it is changed by
// the task of the page of the setup. The lock is a lock of the processor and
// not a lock of a task: it is very short, and it is taken for the change of
// the address of the text and for nothing else.
static portMUX_TYPE xtouchCertificateMux = portMUX_INITIALIZER_UNLOCKED;

// True when the device has a certificate of the user.
//
// The core of the chip cannot be asked whether a file is there: it opens
// the place of the file as if the file were a folder, and it says that the
// file is there when it is not. The device therefore looks at the folder of
// the certificate and asks for the names that are in it.
//
// The answer is kept: the file of the certificate does not change by
// itself, and the folder is looked at once and not on every connection.
static bool xtouchCertificatePresent = false;
static bool xtouchCertificateKnown = false;

// The text of the certificate, as the device has it.
//
// The address of the text never changes while it is there: the library of
// the chip keeps the address of it, and a connection that is made while the
// text is changing would read a text that is not there.
static char *xtouchCertificateText = NULL;
static size_t xtouchCertificateLength = 0;
static bool xtouchCertificateLoaded = false;

// The things that refused a certificate, and the things that took one.
//
// The tables are [thing][certificate]: a certificate is refused by one thing
// and taken by another. The certificate of the user is good for the printer
// and for nothing else, and the certificate of the house of certificates is
// good for the places of the internet.
static bool xtouchCertRefused[4][3] = {{false, false, false}};
static bool xtouchCertTaken[4][3] = {{false, false, false}};

// The number of things and the number of certificates in the tables.
#define XTOUCH_CERT_THINGS 4
#define XTOUCH_CERT_SLOTS 3

// True when the device has a certificate of the user.
bool xtouch_certificate_present(void)
{
    if (xtouchCertificateKnown)
    {
        return xtouchCertificatePresent;
    }

    xtouchCertificateKnown = true;
    xtouchCertificatePresent = false;

    // The folder of the certificate and the name of the file in it.
    char folder[64];
    const char *name = strrchr(xtouch_paths_certificate, '/');

    if (name == NULL || name[1] == '\0')
    {
        return false;
    }

    size_t length = (size_t)(name - xtouch_paths_certificate);

    if (length == 0 || length >= sizeof(folder))
    {
        return false;
    }

    memcpy(folder, xtouch_paths_certificate, length);
    folder[length] = '\0';

    File directory = LittleFS.open(folder);

    if (!directory)
    {
        return false;
    }

    for (;;)
    {
        File entry = directory.openNextFile();

        if (!entry)
        {
            break;
        }

        bool same = strcmp(entry.name(), name + 1) == 0;

        entry.close();

        if (same)
        {
            xtouchCertificatePresent = true;
            break;
        }
    }

    directory.close();

    if (!xtouchCertificatePresent)
    {
        return false;
    }

    // The name in the folder is not enough.
    //
    // The device has been seen with a certificate of the user in the folder
    // and a certificate of the user that cannot be read: the folder of the
    // device says that the file is there, and the file cannot be opened. The
    // device said "the device has a certificate of the user" and then went
    // on without checking the printer.
    //
    // The file is opened here, and the answer of the device is the answer of
    // the file: a certificate that cannot be read is not a certificate.
    File file = xtouch_filesystem_open_read(LittleFS, xtouch_paths_certificate);

    if (!file)
    {
        ConsoleError.println(F("[XTouch][Cert] The certificate of the user is in the folder, "
                               "but it cannot be read; the device goes on without it"));

        xtouchCertificatePresent = false;

        return false;
    }

    size_t size = file.size();
    file.close();

    if (size == 0 || size > XTOUCH_CERTIFICATE_MAX)
    {
        ConsoleError.printf("[XTouch][Cert] The certificate of the user is %d bytes; "
                            "the device goes on without it\n",
                            (int)size);

        xtouchCertificatePresent = false;

        return false;
    }

    return true;
}

// Reads the text of the certificate from the file of the device.
//
// The text is kept in the memory of the chip while the device is on. The
// memory of the chip is wanted by other things, and a certificate that is
// read again for every connection would ask for a piece of memory every
// time: the piece of the certificate is asked for once and is kept.
//
// The text is read ONCE. The text that is there is never given back here:
// the library of the chip keeps the address of it, and a connection that is
// made while the text is given back would read a text that is not there.
// The text is given back by the page of the setup, and that page holds the
// lock of the connection while it does it.
static void xtouch_certificate_load(void)
{
    // Only one task reads the file: the one that finds the flag not set.
    bool wanted = false;

    portENTER_CRITICAL(&xtouchCertificateMux);

    if (!xtouchCertificateLoaded)
    {
        xtouchCertificateLoaded = true;
        wanted = true;
    }

    portEXIT_CRITICAL(&xtouchCertificateMux);

    if (!wanted)
    {
        return;
    }

    File file = xtouch_filesystem_open_read(LittleFS, xtouch_paths_certificate);

    if (!file)
    {
        return;
    }

    size_t size = file.size();

    if (size == 0 || size > XTOUCH_CERTIFICATE_MAX)
    {
        file.close();
        return;
    }

    char *text = (char *)malloc(size + 1);

    if (text == NULL)
    {
        file.close();
        return;
    }

    size_t got = file.readBytes(text, size);
    file.close();

    if (got != size)
    {
        free(text);
        return;
    }

    text[got] = '\0';

    // The text takes the place of the one that was there, if there was one.
    // There is never one: the text is read once, and the page of the setup
    // puts the text of the new certificate in the memory of the chip herself.
    // The check is here all the same: two tasks that read the file at the
    // same time must not leave one of the texts in the air.
    bool won = false;

    portENTER_CRITICAL(&xtouchCertificateMux);

    if (xtouchCertificateText == NULL)
    {
        xtouchCertificateText = text;
        xtouchCertificateLength = got;
        won = true;
    }

    portEXIT_CRITICAL(&xtouchCertificateMux);

    if (!won)
    {
        free(text);
    }
}

// Writes the certificate of the user into the file of the device.
//
// The file is cut before it is written: a certificate that is shorter than the
// one before it must not keep the tail of it.
//
// The file is read back after it is written, and the answer of the device is
// the answer of the file: the device has been seen with a certificate of the
// user in the folder and a certificate of the user that cannot be read, and
// the device said that it had a certificate of the user.
//
// A file that cannot be written is cut away and written again: the device has
// been seen with a broken entry of the file of the certificate, and the entry
// that is broken does not let the file be written over it.
static bool xtouch_certificate_write_to_the_file(const char *pem, size_t length)
{
    for (int attempt = 0; attempt < 2; attempt++)
    {
        File file = LittleFS.open(xtouch_paths_certificate, FILE_WRITE, false);

        if (file)
        {
            size_t written = file.write((const uint8_t *)pem, length);
            file.close();

            if (written == length)
            {
                // The file is read back: a file that was written and that
                // cannot be read is not a certificate.
                File back = xtouch_filesystem_open_read(LittleFS, xtouch_paths_certificate);

                if (back)
                {
                    size_t size = back.size();

                    char *text = (size > 0 && size <= XTOUCH_CERTIFICATE_MAX)
                                     ? (char *)malloc(size + 1)
                                     : NULL;

                    size_t got = 0;

                    if (text != NULL)
                    {
                        got = back.readBytes(text, size);
                        text[got] = '\0';
                    }

                    back.close();

                    bool same = (text != NULL) && (got == length) && memcmp(text, pem, length) == 0;

                    if (text != NULL)
                    {
                        free(text);
                    }

                    if (same)
                    {
                        return true;
                    }

                    ConsoleError.println(F("[XTouch][Cert] The certificate of the user was written, "
                                           "but the file does not hold it"));
                }
                else
                {
                    ConsoleError.println(F("[XTouch][Cert] The certificate of the user was written, "
                                           "but the file cannot be read"));
                }
            }
            else
            {
                ConsoleError.println(F("[XTouch][Cert] The certificate of the user was not written whole"));
            }
        }
        else
        {
            ConsoleError.println(F("[XTouch][Cert] The certificate of the user could not be written"));
        }

        // The broken entry is cut away, and the file is written again.
        xtouch_filesystem_deleteFile(LittleFS, xtouch_paths_certificate);
    }

    return false;
}

// Writes the certificate of the user.
//
// The file is cut before it is written: a certificate that is shorter than the
// one before it must not keep the tail of it.
bool xtouch_certificate_store(const char *pem, size_t length)
{
    if (!xtouch_certificate_pem_valid(pem, length))
    {
        return false;
    }

    if (length > XTOUCH_CERTIFICATE_MAX)
    {
        return false;
    }

    // The folder of the file is made here and the file is asked for without
    // the making of the folder.
    //
    // The core of the chip makes the folder of a file when the file is asked
    // for and is not there yet, but the call that makes the folder fails
    // when the folder is already there: the file is then never made, and the
    // certificate is never stored. The folder is therefore made here,
    // and the file is asked for in the way that lets the core make the file
    // itself.
    xtouch_filesystem_make_folder(LittleFS, xtouch_paths_certificate);

    if (!xtouch_certificate_write_to_the_file(pem, length))
    {
        return false;
    }


    ConsoleInfo.printf("[XTouch][Cert] The certificate of the user is stored (%d bytes)\n", (int)length);

    // The device knows that it has a certificate now: the folder is not
    // looked at again.
    xtouchCertificatePresent = true;
    xtouchCertificateKnown = true;

    // The text of the certificate goes into the memory of the chip, so that
    // the connections that are made do not have to read the file again.
    //
    // The memory may not be there: the certificate is in the file either
    // way, and it is read from there when a connection needs it.
    char *text = (char *)malloc(length + 1);

    char *old = NULL;

    if (text != NULL)
    {
        memcpy(text, pem, length);
        text[length] = '\0';

        portENTER_CRITICAL(&xtouchCertificateMux);

        old = xtouchCertificateText;
        xtouchCertificateText = text;
        xtouchCertificateLength = length;
        xtouchCertificateLoaded = true;

        portEXIT_CRITICAL(&xtouchCertificateMux);
    }
    else
    {
        // There was no room for the text of the certificate. The file has
        // the new certificate, and the text is read from the file when a
        // connection needs it. The old text is given back, so the two are
        // not two different certificates.
        portENTER_CRITICAL(&xtouchCertificateMux);

        old = xtouchCertificateText;
        xtouchCertificateText = NULL;
        xtouchCertificateLength = 0;
        xtouchCertificateLoaded = false;

        portEXIT_CRITICAL(&xtouchCertificateMux);
    }

    // The old text is given back here.
    //
    // The page of the setup holds the lock of the connection while it writes
    // the certificate, and every handshake is made under that same lock: the
    // text is therefore not read by anybody at this moment.
    if (old != NULL)
    {
        free(old);
    }

    // The certificate is new: the things that refused the old one have not
    // refused this one.
    xtouchCertRefused[XTOUCH_CERTIFICATE_PRINTER][XTOUCH_CERTIFICATE_SLOT_USER] = false;
    xtouchCertRefused[XTOUCH_CERTIFICATE_BAMBUDDY][XTOUCH_CERTIFICATE_SLOT_USER] = false;
    xtouchCertTaken[XTOUCH_CERTIFICATE_PRINTER][XTOUCH_CERTIFICATE_SLOT_USER] = false;
    xtouchCertTaken[XTOUCH_CERTIFICATE_BAMBUDDY][XTOUCH_CERTIFICATE_SLOT_USER] = false;

    return true;
}

// Forgets the certificate of the user.
//
// The device goes back to taking every certificate for the right one.
void xtouch_certificate_forget(void)
{
    xtouch_filesystem_deleteFile(LittleFS, xtouch_paths_certificate);

    // The text of the certificate is given back: the connections that are
    // made from now on ask for the certificate again, and they find none.
    //
    // The page of the setup holds the lock of the connection while it gives
    // the text back, and every handshake is made under that same lock: the
    // text is therefore not read by anybody at this moment.
    char *old = NULL;

    portENTER_CRITICAL(&xtouchCertificateMux);

    old = xtouchCertificateText;
    xtouchCertificateText = NULL;
    xtouchCertificateLength = 0;
    xtouchCertificateLoaded = true;

    portEXIT_CRITICAL(&xtouchCertificateMux);

    if (old != NULL)
    {
        free(old);
    }

    // The device knows that it has no certificate now.
    xtouchCertificatePresent = false;
    xtouchCertificateKnown = true;

    xtouchCertRefused[XTOUCH_CERTIFICATE_PRINTER][XTOUCH_CERTIFICATE_SLOT_USER] = false;
    xtouchCertRefused[XTOUCH_CERTIFICATE_BAMBUDDY][XTOUCH_CERTIFICATE_SLOT_USER] = false;
    xtouchCertTaken[XTOUCH_CERTIFICATE_PRINTER][XTOUCH_CERTIFICATE_SLOT_USER] = false;
    xtouchCertTaken[XTOUCH_CERTIFICATE_BAMBUDDY][XTOUCH_CERTIFICATE_SLOT_USER] = false;

    ConsoleInfo.println(F("[XTouch][Cert] The certificate of the user is forgotten"));
}

// Puts the certificate of the user on a connection of TLS.
//
// The connection is used for the thing that the use names. A thing that
// refused the certificate is asked without it: the device keeps working, and
// the page of the setup says that the certificate is not used.
void xtouch_certificate_apply(WiFiClientSecure &client, XTouchCertificateUse use)
{
    xtouch_certificate_apply_slot(client, xtouch_certificate_default_slot(use));
}

// Puts one certificate on a connection of TLS.
//
// The slot says which certificate: the one of the house of certificates that
// everybody knows, the one of the user, or none at all.
//
// The certificate of the house is in the flash of the chip and costs nothing
// in the memory of the chip. The certificate of the user is in the memory of
// the chip while the device is on, and the library of the chip keeps the
// address of it: the text of the device stays where it is.
void xtouch_certificate_apply_slot(WiFiClientSecure &client, XTouchCertificateSlot slot)
{
    if (slot == XTOUCH_CERTIFICATE_SLOT_PUBLIC)
    {
        client.setCACert(xperiments_in);

        return;
    }

    if (slot == XTOUCH_CERTIFICATE_SLOT_USER)
    {
        if (!xtouch_certificate_present())
        {
            // There is no certificate to check the thing with.
            //
            // The connection is refused: the device does not talk to a thing
            // whose certificate it cannot check. See the rule in
            // certificate_policy.hpp.
            //
            // The certificate is taken away from the connection, so that a
            // connection that was unchecked before is not unchecked now.
            client.setCACert(NULL);

            return;
        }

        xtouch_certificate_load();

        char *text = NULL;
        size_t length = 0;

        portENTER_CRITICAL(&xtouchCertificateMux);

        text = xtouchCertificateText;
        length = xtouchCertificateLength;

        portEXIT_CRITICAL(&xtouchCertificateMux);

        if (text == NULL || length == 0)
        {
            // The text of the certificate is gone: the connection is refused
            // for the same reason.
            client.setCACert(NULL);

            return;
        }

        // The library of the chip keeps the address of the text and reads it
        // when the handshake starts. The text of the device stays where it
        // is.
        client.setCACert(text);

        return;
    }

    // No certificate at all: the connection is not checked.
    //
    // This is the way of the test bench and not the way of the firmware that
    // ships: the firmware that ships never asks for this certificate (see
    // the rule in certificate_policy.hpp).
    client.setInsecure();
}

// True when the connection to this thing is checked.
//
// The connection is checked when a certificate is on it and the thing has
// not refused it. A connection that is not checked must not carry a secret:
// the key of BambuBuddy is the key of the account of the user, and it must
// not go over a connection that anybody may read.
bool xtouch_certificate_checked(XTouchCertificateUse use)
{
    return xtouch_certificate_checked_slot(use, xtouch_certificate_default_slot(use));
}

// True when this certificate on a connection to this thing is checked.
bool xtouch_certificate_checked_slot(XTouchCertificateUse use, XTouchCertificateSlot slot)
{
    if (slot == XTOUCH_CERTIFICATE_SLOT_NONE)
    {
        return false;
    }

    if (xtouch_certificate_refused(use, slot))
    {
        return false;
    }

    if (slot == XTOUCH_CERTIFICATE_SLOT_USER)
    {
        if (!xtouch_certificate_present())
        {
            return false;
        }

        xtouch_certificate_load();

        bool there = false;

        portENTER_CRITICAL(&xtouchCertificateMux);

        there = xtouchCertificateText != NULL && xtouchCertificateLength > 0;

        portEXIT_CRITICAL(&xtouchCertificateMux);

        return there;
    }

    // The certificate of the house of certificates is always there.
    return true;
}

// Says what came of a handshake.
//
// Only a refusal of the certificate is remembered. A thing that is not there
// at all says nothing about the certificate, and the device must go on using
// it when the thing comes back.
void xtouch_certificate_note_handshake(XTouchCertificateUse use, XTouchCertificateSlot slot,
                                       int errorCode)
{
    if (errorCode == 0)
    {
        return;
    }

    if (errorCode != MBEDTLS_ERR_X509_CERT_VERIFY_FAILED)
    {
        return;
    }

    if (slot == XTOUCH_CERTIFICATE_SLOT_NONE)
    {
        return;
    }

    if (slot == XTOUCH_CERTIFICATE_SLOT_USER && !xtouch_certificate_present())
    {
        return;
    }

    xtouch_certificate_set_refused(use, slot, true);

    if (slot == XTOUCH_CERTIFICATE_SLOT_USER)
    {
        ConsoleInfo.println(F("[XTouch][Cert] The certificate of the user was refused; "
                               "the device does not talk to that thing without a "
                               "certificate it trusts"));
    }
}

// The first line of the certificate the device has.
//
// The page of the portal shows it, so the user can tell which certificate the
// device has without reading the whole of it.
bool xtouch_certificate_first_line(char *out, size_t outLen){
    if (out == NULL || outLen == 0)
    {
        return false;
    }

    out[0] = '\0';

    if (!xtouch_certificate_present())
    {
        return false;
    }

    xtouch_certificate_load();

    char *text = NULL;
    size_t length = 0;

    portENTER_CRITICAL(&xtouchCertificateMux);

    text = xtouchCertificateText;
    length = xtouchCertificateLength;

    portEXIT_CRITICAL(&xtouchCertificateMux);

    if (text == NULL || length == 0)
    {
        return false;
    }

    return xtouch_certificate_pem_first_line(text, length, out, outLen);
}

// True when the thing refused this certificate.
bool xtouch_certificate_refused(XTouchCertificateUse use, XTouchCertificateSlot slot)
{
    if (use < 0 || use >= XTOUCH_CERT_THINGS || slot < 0 || slot >= XTOUCH_CERT_SLOTS)
    {
        return false;
    }

    return xtouchCertRefused[use][slot];
}

// Says that the thing refused this certificate.
void xtouch_certificate_set_refused(XTouchCertificateUse use, XTouchCertificateSlot slot,
                                    bool refused)
{
    if (use < 0 || use >= XTOUCH_CERT_THINGS || slot < 0 || slot >= XTOUCH_CERT_SLOTS)
    {
        return;
    }

    xtouchCertRefused[use][slot] = refused;
}

// True when the device has asked the thing and the thing took this
// certificate.
//
// The page of the setup says so: the user has to know whether the
// certificate protects anything.
bool xtouch_certificate_taken(XTouchCertificateUse use, XTouchCertificateSlot slot)
{
    if (use < 0 || use >= XTOUCH_CERT_THINGS || slot < 0 || slot >= XTOUCH_CERT_SLOTS)
    {
        return false;
    }

    return xtouchCertTaken[use][slot];
}

// Says that the thing took this certificate.
void xtouch_certificate_set_taken(XTouchCertificateUse use, XTouchCertificateSlot slot, bool taken)
{
    if (use < 0 || use >= XTOUCH_CERT_THINGS || slot < 0 || slot >= XTOUCH_CERT_SLOTS)
    {
        return;
    }

    xtouchCertTaken[use][slot] = taken;
}

// The order of the certificates for a thing.
//
// The order skips a certificate that the thing has already refused: the
// thing has said that it does not take it, and a second handshake would cost
// the memory of the chip and buy nothing.
int xtouch_certificate_tries(XTouchCertificateUse use, XTouchCertificateSlot *tries)
{
    bool userPresent = xtouch_certificate_present();

    if (userPresent)
    {
        xtouch_certificate_load();
    }

    return xtouch_certificate_order(use, userPresent,
                                    xtouch_certificate_refused(use, XTOUCH_CERTIFICATE_SLOT_PUBLIC),
                                    xtouch_certificate_refused(use, XTOUCH_CERTIFICATE_SLOT_USER),
                                    tries);
}
