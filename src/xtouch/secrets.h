#ifndef _XLCD_SECRETS
#define _XLCD_SECRETS

// The secrets of the device.
//
// The passwords of the device are not written in the files of the device:
// they live in the store of the secrets. A file of the filesystem can be
// read by a program that gets hold of the flash of the device; the store
// of the device is the NVS of the chip, which is not that easy to read.
// The NVS itself is not encrypted without the encryption of the flash, so
// this is a step and not a wall.
//
// A secret that cannot be stored stays in the file it came from: a device
// with a broken store still has to reach its printer.
//
// The module has two halves:
//
//   secrets.h     this file: the names of the secrets and what happens to
//                 them
//   secrets.cpp   the store of the device: the NVS of the chip
//
// The first half is free of Arduino, so the native test can check it on
// the host.

#include <ArduinoJson.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "provision_fields.h"

// The groups of the store.
//
// The secrets of the device live in the group of the device and the codes
// of the printers live in the group of the printers: the serial of a
// printer is as long as the store takes, so it has no room for a mark of
// its own.
#define XTOUCH_SECRET_GROUP_DEVICE "device"
#define XTOUCH_SECRET_GROUP_PRINTERS "printers"

// The names of the secrets.
//
// The name of a secret is the key it has in the store of the secrets. The
// NVS of the chip takes a key of at most 15 characters.
#define XTOUCH_SECRET_WIFI_PASSWORD "wifiPassword"
#define XTOUCH_SECRET_ACCESS_CODE "accessCode"
#define XTOUCH_SECRET_CLOUD_PASSWORD "cloudPassword"
#define XTOUCH_SECRET_BAMBU_KEY "bambuddyKey"
#define XTOUCH_SECRET_BROKER_PASSWORD "brokerPassword"

// The limits of the store.
#define XTOUCH_SECRET_NAME_MAX 15
#define XTOUCH_SECRET_VALUE_MAX 64

// The store of the secrets.
//
// The store is filled by the platform: the device fills it with the NVS of
// the chip, the test fills it with a place of its own.
//
// An empty value means that the secret is not there: the store forgets it.
bool xtouch_secret_store(const char *group, const char *name, const char *value);

// Reads a secret of the store. Returns false when the store does not know
// the secret.
bool xtouch_secret_load(const char *group, const char *name, char *out, size_t outLen);

// Forgets a secret of the store.
void xtouch_secret_forget(const char *group, const char *name);

// Copies a value into a field, without letting it overflow.
inline void xtouch_secret_copy(char *destination, size_t size, const char *value)
{
    if (destination == NULL || size == 0)
    {
        return;
    }

    if (value == NULL)
    {
        destination[0] = '\0';
        return;
    }

    strncpy(destination, value, size - 1);
    destination[size - 1] = '\0';
}

// The name of the secret of a printer.
//
// The serial of the printer is the name of the secret, so the code of
// every printer of the account has a place of its own. A serial that is
// too long is cut: the name of the secret has to fit in what the store
// takes.
inline void xtouch_secret_printer_name(const char *printerId, char *out, size_t outLen)
{
    if (out == NULL || outLen == 0)
    {
        return;
    }

    out[0] = '\0';

    if (printerId == NULL)
    {
        return;
    }

    size_t room = outLen - 1;

    if (room > XTOUCH_SECRET_NAME_MAX)
    {
        room = XTOUCH_SECRET_NAME_MAX;
    }

    strncpy(out, printerId, room);
    out[room] = '\0';
}

// Puts the code of a printer into the store.
inline bool xtouch_printer_secret_store(const char *printerId, const char *value)
{
    char name[XTOUCH_SECRET_NAME_MAX + 1];
    xtouch_secret_printer_name(printerId, name, sizeof(name));

    return xtouch_secret_store(XTOUCH_SECRET_GROUP_PRINTERS, name, value);
}

// Reads the code of a printer from the store.
inline bool xtouch_printer_secret_load(const char *printerId, char *out, size_t outLen)
{
    char name[XTOUCH_SECRET_NAME_MAX + 1];
    xtouch_secret_printer_name(printerId, name, sizeof(name));

    return xtouch_secret_load(XTOUCH_SECRET_GROUP_PRINTERS, name, out, outLen);
}

// Forgets the code of a printer.
inline void xtouch_printer_secret_forget(const char *printerId)
{
    char name[XTOUCH_SECRET_NAME_MAX + 1];
    xtouch_secret_printer_name(printerId, name, sizeof(name));

    xtouch_secret_forget(XTOUCH_SECRET_GROUP_PRINTERS, name);
}

// Whether the store knows a secret.
inline bool xtouch_secret_known(const char *group, const char *name)
{
    char value[XTOUCH_SECRET_VALUE_MAX];

    return xtouch_secret_load(group, name, value, sizeof(value));
}

// Puts a secret of the store into a field.
//
// The secret the store does not know keeps the value the field has: the
// file of the device may still carry a secret of a device that could not
// write to its store.
inline bool xtouch_secret_into(const char *group, const char *name, char *destination, size_t size)
{
    char value[XTOUCH_SECRET_VALUE_MAX];

    if (!xtouch_secret_load(group, name, value, sizeof(value)))
    {
        return false;
    }

    xtouch_secret_copy(destination, size, value);
    return true;
}

// ---------------------------------------------------------------------------
// the configuration of the device

// Takes the secrets out of the document of the configuration and puts them
// in the store.
//
// The value of the document is the newest one: it is written to the store.
// A secret that cannot be stored stays in the document, so a device that
// cannot write to its store still reaches its printer.
//
// Returns the number of secrets that left the document.
inline int xtouch_secret_take_from_config(DynamicJsonDocument &doc)
{
    int taken = 0;

    // The password of the network.
    const char *password = doc["pwd"].as<const char *>();

    if (password != NULL && password[0] != '\0' &&
        xtouch_secret_store(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_WIFI_PASSWORD, password))
    {
        doc.remove("pwd");
        taken++;
    }

    // The code of the printer.
    JsonObject mqtt = doc["mqtt"].as<JsonObject>();
    const char *accessCode = mqtt["accessCode"].as<const char *>();

    if (accessCode != NULL && accessCode[0] != '\0' &&
        xtouch_secret_store(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_ACCESS_CODE, accessCode))
    {
        mqtt.remove("accessCode");
        taken++;
    }

    // The password of the account of the cloud.
    JsonObject cloud = doc["cloud"].as<JsonObject>();
    const char *cloudPassword = cloud["password"].as<const char *>();

    if (cloudPassword != NULL && cloudPassword[0] != '\0' &&
        xtouch_secret_store(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_CLOUD_PASSWORD, cloudPassword))
    {
        cloud.remove("password");
        taken++;
    }

    return taken;
}

// Takes the secrets out of the document of the configuration, but only the
// ones the store does not know yet.
//
// The store is the newest of the two: a device that was set up with an
// older firmware has its secrets in the file of the configuration, and
// they move to the store here.
//
// Returns the number of secrets that left the document.
inline int xtouch_secret_migrate_config(DynamicJsonDocument &doc)
{
    int taken = 0;

    const char *password = doc["pwd"].as<const char *>();

    if (password != NULL && password[0] != '\0' &&
        (xtouch_secret_known(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_WIFI_PASSWORD) ||
         xtouch_secret_store(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_WIFI_PASSWORD, password)))
    {
        doc.remove("pwd");
        taken++;
    }

    JsonObject mqtt = doc["mqtt"].as<JsonObject>();
    const char *accessCode = mqtt["accessCode"].as<const char *>();

    if (accessCode != NULL && accessCode[0] != '\0' &&
        (xtouch_secret_known(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_ACCESS_CODE) ||
         xtouch_secret_store(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_ACCESS_CODE, accessCode)))
    {
        mqtt.remove("accessCode");
        taken++;
    }

    JsonObject cloud = doc["cloud"].as<JsonObject>();
    const char *cloudPassword = cloud["password"].as<const char *>();

    if (cloudPassword != NULL && cloudPassword[0] != '\0' &&
        (xtouch_secret_known(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_CLOUD_PASSWORD) ||
         xtouch_secret_store(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_CLOUD_PASSWORD, cloudPassword)))
    {
        cloud.remove("password");
        taken++;
    }

    return taken;
}

// Puts the secrets of the store back into the fields of the configuration.
//
// The secrets the store does not know keep the value they have.
inline void xtouch_secret_give_to_fields(XTouchFormFields &fields)
{
    xtouch_secret_into(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_WIFI_PASSWORD,
                       fields.password, sizeof(fields.password));
    xtouch_secret_into(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_ACCESS_CODE,
                       fields.accessCode, sizeof(fields.accessCode));
    xtouch_secret_into(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_CLOUD_PASSWORD,
                       fields.cloudPassword, sizeof(fields.cloudPassword));
}

// Puts the secrets of the store back into the document of the configuration,
// so the parts of the firmware that read the document find them.
//
// The document of the configuration is written to the file before this is
// called: the secrets do not go back to the file of the device.
inline void xtouch_secret_give_to_document(DynamicJsonDocument &doc)
{
    char value[XTOUCH_SECRET_VALUE_MAX];

    if (xtouch_secret_load(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_WIFI_PASSWORD, value, sizeof(value)))
    {
        doc["pwd"] = value;
    }

    if (xtouch_secret_load(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_ACCESS_CODE, value, sizeof(value)))
    {
        doc["mqtt"]["accessCode"] = value;
    }

    if (xtouch_secret_load(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_CLOUD_PASSWORD, value, sizeof(value)))
    {
        doc["cloud"]["password"] = value;
    }
}

// ---------------------------------------------------------------------------
// the settings of the device

// Takes the secrets out of the document of the settings, but only the ones
// the store does not know yet.
//
// The store is the newest of the two: a device that was set up with an
// older firmware has its secrets in the file of the settings, and they
// move to the store here.
//
// Returns the number of secrets that left the document.
inline int xtouch_secret_migrate_settings(DynamicJsonDocument &doc)
{
    int taken = 0;

    const char *key = doc[XTOUCH_SECRET_BAMBU_KEY].as<const char *>();

    if (key != NULL && key[0] != '\0' &&
        (xtouch_secret_known(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_BAMBU_KEY) ||
         xtouch_secret_store(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_BAMBU_KEY, key)))
    {
        doc.remove(XTOUCH_SECRET_BAMBU_KEY);
        taken++;
    }

    const char *password = doc[XTOUCH_SECRET_BROKER_PASSWORD].as<const char *>();

    if (password != NULL && password[0] != '\0' &&
        (xtouch_secret_known(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_BROKER_PASSWORD) ||
         xtouch_secret_store(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_BROKER_PASSWORD, password)))
    {
        doc.remove(XTOUCH_SECRET_BROKER_PASSWORD);
        taken++;
    }

    return taken;
}

// Puts a secret of the settings into the store.
//
// A secret that cannot be stored stays in the document of the settings, so
// a device that cannot write to its store still reaches its source.
inline void xtouch_secret_put_in_settings(DynamicJsonDocument &doc, const char *name, const char *value)
{
    if (value == NULL || value[0] == '\0')
    {
        // The user has taken the secret away: the store forgets it too.
        xtouch_secret_forget(XTOUCH_SECRET_GROUP_DEVICE, name);
        doc.remove(name);
        return;
    }

    if (xtouch_secret_store(XTOUCH_SECRET_GROUP_DEVICE, name, value))
    {
        // The secret is in the store now: it does not have to be in the
        // file as well.
        doc.remove(name);
        return;
    }

    // The store is broken: the secret stays in the file, so the device
    // still reaches its source.
    char copy[XTOUCH_SECRET_VALUE_MAX];
    xtouch_secret_copy(copy, sizeof(copy), value);
    doc[name] = copy;
}

// Puts the secrets of the store back into the places they belong.
inline void xtouch_secret_give_to_settings(char *bambuddyKey, size_t bambuddyKeyLen,
                                           char *brokerPassword, size_t brokerPasswordLen)
{
    xtouch_secret_into(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_BAMBU_KEY, bambuddyKey, bambuddyKeyLen);
    xtouch_secret_into(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_BROKER_PASSWORD, brokerPassword, brokerPasswordLen);
}

#endif
