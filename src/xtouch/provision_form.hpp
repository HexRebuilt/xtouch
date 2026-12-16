#ifndef _XLCD_PROVISION_FORM
#define _XLCD_PROVISION_FORM

// The form side of the provisioning portal: decoding what the browser sends
// and building the configuration document the firmware reads at boot.
//
// The module is free of Arduino, of the network stack and of mbedTLS, so the
// native test can check it on the host.

#include <ArduinoJson.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "provision_fields.h"
#include "types.h"

// The keys of the portal form. They are also the keys of the query string,
// so a configuration can be handed over as a link.
// (The keys and the fields themselves are in provision_fields.h, so the page
// of the portal can use them without Arduino.)

static int xtouch_form_hex_value(char c)
{
    if (c >= '0' && c <= '9')
    {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f')
    {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F')
    {
        return c - 'A' + 10;
    }
    return -1;
}

// Decodes an application/x-www-form-urlencoded value: '+' becomes a space
// and the %XX escapes are decoded. The result is always null terminated.
// Returns the length of the decoded value, or 0 when the value does not fit.
inline size_t xtouch_form_url_decode(const char *src, size_t srcLen, char *dst, size_t dstLen)
{
    if (src == NULL || dst == NULL || dstLen == 0)
    {
        return 0;
    }

    size_t written = 0;

    for (size_t i = 0; i < srcLen; i++)
    {
        char c = src[i];

        if (c == '+')
        {
            c = ' ';
        }
        else if (c == '%' && i + 2 < srcLen)
        {
            int high = xtouch_form_hex_value(src[i + 1]);
            int low = xtouch_form_hex_value(src[i + 2]);

            if (high >= 0 && low >= 0)
            {
                c = (char)((high << 4) | low);
                i += 2;
            }
        }

        if (written + 1 >= dstLen)
        {
            // The value does not fit: cut it and say so with the length.
            dst[written] = '\0';
            return written;
        }

        dst[written++] = c;
    }

    dst[written] = '\0';
    return written;
}

// Reads one value out of an urlencoded body. The value is decoded before it
// is copied. Returns false when the key is not in the body or when the value
// does not fit.
inline bool xtouch_form_get(const char *body, size_t bodyLen, const char *key, char *out, size_t outLen)
{
    if (body == NULL || key == NULL || out == NULL || outLen == 0)
    {
        return false;
    }

    size_t keyLen = strlen(key);
    size_t i = 0;

    while (i < bodyLen)
    {
        // Find the end of the current pair.
        size_t pairEnd = i;
        while (pairEnd < bodyLen && body[pairEnd] != '&')
        {
            pairEnd++;
        }

        // The key ends at the first '=' of the pair.
        size_t nameEnd = i;
        while (nameEnd < pairEnd && body[nameEnd] != '=')
        {
            nameEnd++;
        }

        bool matches = (nameEnd - i == keyLen) && (strncmp(body + i, key, keyLen) == 0);

        if (matches)
        {
            if (nameEnd == pairEnd)
            {
                // A key without a value is an empty value.
                out[0] = '\0';
                return true;
            }

            size_t valueLen = pairEnd - nameEnd - 1;

            // The decoded value has to fit, otherwise the caller would work
            // with a network name it never received.
            char decoded[256];
            size_t decodedLen = xtouch_form_url_decode(body + nameEnd + 1, valueLen, decoded, sizeof(decoded));

            if (decodedLen == 0 && valueLen > 0)
            {
                return false;
            }

            if (decodedLen + 1 > outLen)
            {
                return false;
            }

            memcpy(out, decoded, decodedLen + 1);
            return true;
        }

        i = pairEnd + 1;
    }

    return false;
}

// Builds the configuration document the firmware reads at boot. The document
// is the one the configuration media carries, so a device provisioned over
// the air and a device provisioned with a file end up in the same state.
//
// The printer part is optional: without it the device keeps the printer it
// already knows. The same goes for the place where the device looks for its
// updates and for the account of the cloud: without them the device keeps
// what it knows.
//
// The fields are not taken as a constant reference on purpose: ArduinoJson
// copies a text that is given as a "char *" and only remembers the address
// of a text that is given as a "const char *". A document that only
// remembers an address would point at a buffer that is gone by the time the
// document is written.
inline void xtouch_form_build_config(XTouchFormFields &fields,
                               DynamicJsonDocument &doc)
{
    doc[XTOUCH_FORM_SSID] = fields.ssid;
    doc["timeout"] = 15000;

    // An empty password keeps the password the device knows, so the user
    // does not have to type it again to change something else.
    if (fields.password[0] != '\0')
    {
        doc[XTOUCH_FORM_PASSWORD] = fields.password;
    }

    // The object of the printer is kept as it is.
    //
    // The library of the JSON has two ways of reaching an object: one of them
    // makes a new object and throws the old one away, and the other one keeps
    // the object that is there. The first one was used here, and every save
    // of the page of the setup threw the serial of the printer, the name of
    // it and the account of the cloud away: the device forgot the printer it
    // was watching and went back to the screen of the setup.
    JsonObject mqtt = doc["mqtt"].as<JsonObject>();

    if (mqtt.isNull())
    {
        mqtt = doc["mqtt"].to<JsonObject>();
    }

    if (fields.host[0] != '\0')
    {
        mqtt["host"] = fields.host;
    }
    if (fields.accessCode[0] != '\0')
    {
        mqtt["accessCode"] = fields.accessCode;
    }
    if (fields.serial[0] != '\0')
    {
        mqtt["serialNumber"] = fields.serial;
    }
    if (fields.model[0] != '\0')
    {
        mqtt["printerModel"] = fields.model;
    }
    if (fields.otaUrl[0] != '\0')
    {
        doc[XTOUCH_FORM_OTA_URL] = fields.otaUrl;
    }

    if (fields.cloudRegion[0] != '\0' || fields.cloudEmail[0] != '\0' || fields.cloudPassword[0] != '\0')
    {
        // The account of the cloud is kept as it is, for the same reason as
        // the object of the printer.
        JsonObject cloud = doc["cloud"].as<JsonObject>();

        if (cloud.isNull())
        {
            cloud = doc["cloud"].to<JsonObject>();
        }

        if (fields.cloudRegion[0] != '\0')
        {
            cloud["region"] = fields.cloudRegion;
        }
        if (fields.cloudEmail[0] != '\0')
        {
            cloud["email"] = fields.cloudEmail;
        }
        if (fields.cloudPassword[0] != '\0')
        {
            cloud["password"] = fields.cloudPassword;
        }
    }
}

static void xtouch_form_copy(char *dst, size_t dstLen, const char *value)
{
    if (dst == NULL || dstLen == 0)
    {
        return;
    }

    if (value == NULL)
    {
        dst[0] = '\0';
        return;
    }

    strncpy(dst, value, dstLen - 1);
    dst[dstLen - 1] = '\0';
}

// Reads the configuration document into the fields the firmware uses. The
// strings are copied with a limit, so a damaged file cannot overflow them.
// Returns false when the document has no network at all.
inline bool xtouch_form_read_config(const DynamicJsonDocument &doc,
                              XTouchFormFields &fields)
{
    if (!doc.containsKey(XTOUCH_FORM_SSID))
    {
        return false;
    }

    xtouch_form_copy(fields.ssid, sizeof(fields.ssid), doc[XTOUCH_FORM_SSID].as<const char *>());
    xtouch_form_copy(fields.password, sizeof(fields.password), doc[XTOUCH_FORM_PASSWORD].as<const char *>());
    xtouch_form_copy(fields.host, sizeof(fields.host), doc["mqtt"]["host"].as<const char *>());
    xtouch_form_copy(fields.accessCode, sizeof(fields.accessCode), doc["mqtt"]["accessCode"].as<const char *>());
    xtouch_form_copy(fields.serial, sizeof(fields.serial), doc["mqtt"]["serialNumber"].as<const char *>());
    xtouch_form_copy(fields.model, sizeof(fields.model), doc["mqtt"]["printerModel"].as<const char *>());
    xtouch_form_copy(fields.otaUrl, sizeof(fields.otaUrl), doc[XTOUCH_FORM_OTA_URL].as<const char *>());
    xtouch_form_copy(fields.cloudRegion, sizeof(fields.cloudRegion), doc["cloud"]["region"].as<const char *>());
    xtouch_form_copy(fields.cloudEmail, sizeof(fields.cloudEmail), doc["cloud"]["email"].as<const char *>());
    xtouch_form_copy(fields.cloudPassword, sizeof(fields.cloudPassword), doc["cloud"]["password"].as<const char *>());

    return fields.ssid[0] != '\0';
}

// The name of a source of the status.
//
// The name is what the page of the portal and the file of the device carry:
// a number in the file would be read wrong the moment a source is added.
inline const char *xtouch_form_source_name(int source)
{
    switch (source)
    {
    case XTOUCH_DATASOURCE_BAMBUDDY_MQTT:
        return XTOUCH_SOURCE_BAMBUDDY_MQTT;
    case XTOUCH_DATASOURCE_BAMBUDDY_REST:
        return XTOUCH_SOURCE_BAMBUDDY_REST;
    case XTOUCH_DATASOURCE_HA_MQTT:
        return XTOUCH_SOURCE_HA_MQTT;
    case XTOUCH_DATASOURCE_BAMBU_CLOUD:
        return XTOUCH_SOURCE_BAMBU_CLOUD;
    case XTOUCH_DATASOURCE_PRINTER:
    default:
        return XTOUCH_SOURCE_PRINTER;
    }
}

// The number of a source of the status. An unknown name is the printer
// itself: the device then talks to the printer, which is the oldest way and
// the one that needs the least.
inline int xtouch_form_source_number(const char *name)
{
    if (name == NULL)
    {
        return XTOUCH_DATASOURCE_PRINTER;
    }

    if (strcmp(name, XTOUCH_SOURCE_BAMBUDDY_MQTT) == 0)
    {
        return XTOUCH_DATASOURCE_BAMBUDDY_MQTT;
    }
    if (strcmp(name, XTOUCH_SOURCE_BAMBUDDY_REST) == 0)
    {
        return XTOUCH_DATASOURCE_BAMBUDDY_REST;
    }
    if (strcmp(name, XTOUCH_SOURCE_HA_MQTT) == 0)
    {
        return XTOUCH_DATASOURCE_HA_MQTT;
    }
    if (strcmp(name, XTOUCH_SOURCE_BAMBU_CLOUD) == 0)
    {
        return XTOUCH_DATASOURCE_BAMBU_CLOUD;
    }

    return XTOUCH_DATASOURCE_PRINTER;
}

// Puts the settings that the device is running with into the fields of the
// form.
//
// The page of the setup shows the device that is running and not the files of
// the settings: the device runs on the settings that are in its memory, and a
// page that shows an old file is a page that lies. The user pressed SAVE, and
// the page wrote the source that was shown over the source that was working —
// and the status of the printer stopped coming without anybody touching the
// printer.
//
// The secrets are not in the page: they are in the store of the secrets, and
// the field of the page is empty. An empty field keeps the secret the device
// knows: the field is empty because the secret is not shown, and not because
// the user wants to forget the secret.
inline void xtouch_form_from_config(XTouchFormFields &fields, const XTouchConfig &config)
{
    // The printer of the device.
    xtouch_form_copy(fields.host, sizeof(fields.host), config.xTouchHost);
    xtouch_form_copy(fields.accessCode, sizeof(fields.accessCode), config.xTouchAccessCode);
    xtouch_form_copy(fields.serial, sizeof(fields.serial), config.xTouchSerialNumber);
    xtouch_form_copy(fields.model, sizeof(fields.model), config.xTouchPrinterModel);
    xtouch_form_copy(fields.otaUrl, sizeof(fields.otaUrl), config.xTouchOtaUrl);

    // The account of the cloud.
    xtouch_form_copy(fields.cloudRegion, sizeof(fields.cloudRegion), config.xTouchCloudRegion);
    xtouch_form_copy(fields.cloudEmail, sizeof(fields.cloudEmail), config.xTouchCloudEmail);

    // The source of the status and everything it needs.
    xtouch_form_copy(fields.dataSource, sizeof(fields.dataSource),
                      xtouch_form_source_name(config.xTouchDataSource));
    xtouch_form_copy(fields.bambuddyUrl, sizeof(fields.bambuddyUrl), config.xTouchBambuddyUrl);
    xtouch_form_copy(fields.brokerHost, sizeof(fields.brokerHost), config.xTouchBrokerHost);
    snprintf(fields.brokerPort, sizeof(fields.brokerPort), "%d", config.xTouchBrokerPort);
    xtouch_form_copy(fields.brokerUser, sizeof(fields.brokerUser), config.xTouchBrokerUser);
    xtouch_form_copy(fields.topicPrefix, sizeof(fields.topicPrefix), config.xTouchTopicPrefix);
    xtouch_form_copy(fields.remoteSerial, sizeof(fields.remoteSerial), config.xTouchRemoteSerial);
    xtouch_form_copy(fields.statusTopic, sizeof(fields.statusTopic), config.xTouchStatusTopic);

    // The secrets are not in the page: they are in the store of the secrets,
    // and the field of the page is empty. An empty field keeps the secret
    // the device knows: the field is empty because the secret is not shown,
    // and not because the user wants to forget the secret.
    fields.password[0] = '\0';
    fields.cloudPassword[0] = '\0';
    fields.bambuddyKey[0] = '\0';
    fields.brokerPassword[0] = '\0';
}

// Reads the settings of the source of the status into the fields.
//
// The settings live in their own file, next to the settings of the device,
// and not in the configuration of the printer.
inline void xtouch_form_read_settings(const DynamicJsonDocument &doc, XTouchFormFields &fields)
{
    xtouch_form_copy(fields.dataSource, sizeof(fields.dataSource),
                      xtouch_form_source_name(doc[XTOUCH_FORM_DATA_SOURCE].as<int>()));
    xtouch_form_copy(fields.bambuddyUrl, sizeof(fields.bambuddyUrl), doc[XTOUCH_FORM_BAMBUDDY_URL].as<const char *>());
    xtouch_form_copy(fields.bambuddyKey, sizeof(fields.bambuddyKey), doc[XTOUCH_FORM_BAMBUDDY_KEY].as<const char *>());
    xtouch_form_copy(fields.brokerHost, sizeof(fields.brokerHost), doc[XTOUCH_FORM_BROKER_HOST].as<const char *>());
    xtouch_form_copy(fields.brokerUser, sizeof(fields.brokerUser), doc[XTOUCH_FORM_BROKER_USER].as<const char *>());
    xtouch_form_copy(fields.brokerPassword, sizeof(fields.brokerPassword), doc[XTOUCH_FORM_BROKER_PASSWORD].as<const char *>());
    xtouch_form_copy(fields.topicPrefix, sizeof(fields.topicPrefix), doc[XTOUCH_FORM_TOPIC_PREFIX].as<const char *>());
    xtouch_form_copy(fields.remoteSerial, sizeof(fields.remoteSerial), doc[XTOUCH_FORM_REMOTE_SERIAL].as<const char *>());
    xtouch_form_copy(fields.statusTopic, sizeof(fields.statusTopic), doc[XTOUCH_FORM_STATUS_TOPIC].as<const char *>());

    if (doc.containsKey(XTOUCH_FORM_BROKER_PORT))
    {
        snprintf(fields.brokerPort, sizeof(fields.brokerPort), "%d",
                 doc[XTOUCH_FORM_BROKER_PORT].as<int>());
    }
}

// Puts the source of the status into the settings of the device.
//
// The settings that the form leaves empty are kept, so a device that is set
// up again does not forget the source it was using.
inline void xtouch_form_build_settings(XTouchFormFields &fields, DynamicJsonDocument &doc)
{
    // The source of the status is kept when the field is empty.
    //
    // The page shows the source that the device is using now, and a browser
    // sends the radio that is chosen. A browser that sends nothing — a page
    // that was made by an older version of the page, a program that asks the
    // page of the device, a form that was sent without its radio — must not
    // turn the device into another source: an empty field is what the device
    // knows.
    //
    // The source that was written here without this rule was the printer
    // itself, because a name that is not known is the printer: a browser that
    // sent no radio at all turned a device that was reading the status of
    // BambuBuddy into a device that talks to the printer, and the status of
    // the printer stopped coming without anybody asking for it.
    if (fields.dataSource[0] != '\0')
    {
        doc[XTOUCH_FORM_DATA_SOURCE] = xtouch_form_source_number(fields.dataSource);
    }

    if (fields.bambuddyUrl[0] != '\0')
    {
        doc[XTOUCH_FORM_BAMBUDDY_URL] = fields.bambuddyUrl;
    }
    if (fields.brokerHost[0] != '\0')
    {
        doc[XTOUCH_FORM_BROKER_HOST] = fields.brokerHost;
    }
    if (fields.brokerUser[0] != '\0')
    {
        doc[XTOUCH_FORM_BROKER_USER] = fields.brokerUser;
    }
    if (fields.topicPrefix[0] != '\0')
    {
        doc[XTOUCH_FORM_TOPIC_PREFIX] = fields.topicPrefix;
    }
    if (fields.remoteSerial[0] != '\0')
    {
        doc[XTOUCH_FORM_REMOTE_SERIAL] = fields.remoteSerial;
    }
    if (fields.statusTopic[0] != '\0')
    {
        doc[XTOUCH_FORM_STATUS_TOPIC] = fields.statusTopic;
    }
    if (fields.brokerPort[0] != '\0')
    {
        doc[XTOUCH_FORM_BROKER_PORT] = atoi(fields.brokerPort);
    }
}

#endif
