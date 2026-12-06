#ifndef _XLCD_PROVISION_FIELDS
#define _XLCD_PROVISION_FIELDS

// The fields of the form of the provisioning portal.
//
// The fields are plain text of a fixed size, so the page of the portal and
// the reading of the configuration can both use them without Arduino and
// without the network.

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

// The keys of the portal form. They are also the keys of the query string,
// so a configuration can be handed over as a link.
#define XTOUCH_FORM_SSID "ssid"
#define XTOUCH_FORM_PASSWORD "pwd"
#define XTOUCH_FORM_HOST "host"
#define XTOUCH_FORM_ACCESS_CODE "accessCode"
#define XTOUCH_FORM_SERIAL "serial"
#define XTOUCH_FORM_MODEL "model"
#define XTOUCH_FORM_OTA_URL "otaUrl"
#define XTOUCH_FORM_CLOUD_REGION "cloudRegion"
#define XTOUCH_FORM_CLOUD_EMAIL "cloudEmail"
#define XTOUCH_FORM_CLOUD_PASSWORD "cloudPassword"
#define XTOUCH_FORM_CLOUD_PRINTER "cloudPrinter"

// The key of the light of the chamber.
//
// The light is not a setting of the device but a command for the printer, so
// it has a key of its own. The value is "on" or "off".
#define XTOUCH_FORM_LIGHT "light"

// The keys of the source of the status.
//
// They are not part of the printer: they live in the settings of the device,
// next to the source of the status itself. The name of the source is a name
// and not a number, so the page of the portal and the file of the device
// read the same.
#define XTOUCH_FORM_DATA_SOURCE "dataSource"
#define XTOUCH_FORM_BAMBUDDY_URL "bambuddyUrl"
#define XTOUCH_FORM_BAMBUDDY_KEY "bambuddyKey"
#define XTOUCH_FORM_BROKER_HOST "brokerHost"
#define XTOUCH_FORM_BROKER_PORT "brokerPort"
#define XTOUCH_FORM_BROKER_USER "brokerUser"
#define XTOUCH_FORM_BROKER_PASSWORD "brokerPassword"
#define XTOUCH_FORM_TOPIC_PREFIX "topicPrefix"
#define XTOUCH_FORM_REMOTE_SERIAL "remoteSerial"
#define XTOUCH_FORM_STATUS_TOPIC "statusTopic"

// The names of the sources of the status.
#define XTOUCH_SOURCE_PRINTER "printer"
#define XTOUCH_SOURCE_BAMBUDDY_MQTT "bambuddy"
#define XTOUCH_SOURCE_BAMBUDDY_REST "bambuddyRest"
#define XTOUCH_SOURCE_HA_MQTT "ha"
#define XTOUCH_SOURCE_BAMBU_CLOUD "cloud"

// Every field is a buffer of a fixed size, so a value that is too long is cut
// instead of overflowing something. A field that is left empty keeps the
// value the device already knows.
#define XTOUCH_FORM_SSID_MAX 64
#define XTOUCH_FORM_PASSWORD_MAX 64
#define XTOUCH_FORM_HOST_MAX 64
#define XTOUCH_FORM_ACCESS_CODE_MAX 16
#define XTOUCH_FORM_SERIAL_MAX 24
#define XTOUCH_FORM_MODEL_MAX 32
#define XTOUCH_FORM_OTA_URL_MAX 128
#define XTOUCH_FORM_CLOUD_REGION_MAX 8
#define XTOUCH_FORM_CLOUD_EMAIL_MAX 48
#define XTOUCH_FORM_CLOUD_PASSWORD_MAX 48

// The limits of the fields of the source of the status.
#define XTOUCH_FORM_DATA_SOURCE_MAX 16
#define XTOUCH_FORM_BAMBUDDY_URL_MAX 64
#define XTOUCH_FORM_BAMBUDDY_KEY_MAX 64
#define XTOUCH_FORM_BROKER_HOST_MAX 64
#define XTOUCH_FORM_BROKER_PORT_MAX 8
#define XTOUCH_FORM_BROKER_USER_MAX 32
#define XTOUCH_FORM_BROKER_PASSWORD_MAX 64
#define XTOUCH_FORM_TOPIC_PREFIX_MAX 32
#define XTOUCH_FORM_STATUS_TOPIC_MAX 64

typedef struct XTouchFormFieldsStruct
{
    char ssid[XTOUCH_FORM_SSID_MAX];
    char password[XTOUCH_FORM_PASSWORD_MAX];
    char host[XTOUCH_FORM_HOST_MAX];
    char accessCode[XTOUCH_FORM_ACCESS_CODE_MAX];
    char serial[XTOUCH_FORM_SERIAL_MAX];
    char model[XTOUCH_FORM_MODEL_MAX];
    char otaUrl[XTOUCH_FORM_OTA_URL_MAX];
    char cloudRegion[XTOUCH_FORM_CLOUD_REGION_MAX];
    char cloudEmail[XTOUCH_FORM_CLOUD_EMAIL_MAX];
    char cloudPassword[XTOUCH_FORM_CLOUD_PASSWORD_MAX];
    char cloudPrinter[XTOUCH_FORM_SERIAL_MAX];

    // The light of the chamber, as the printer says it is: "on" or "off".
    //
    // The light is not a setting of the device but the light of the printer,
    // so the page of the portal shows the state the printer reported and
    // not the state the page asked for.
    char light[8];

    // The source of the status.
    char dataSource[XTOUCH_FORM_DATA_SOURCE_MAX];
    char bambuddyUrl[XTOUCH_FORM_BAMBUDDY_URL_MAX];
    char bambuddyKey[XTOUCH_FORM_BAMBUDDY_KEY_MAX];
    char brokerHost[XTOUCH_FORM_BROKER_HOST_MAX];
    char brokerPort[XTOUCH_FORM_BROKER_PORT_MAX];
    char brokerUser[XTOUCH_FORM_BROKER_USER_MAX];
    char brokerPassword[XTOUCH_FORM_BROKER_PASSWORD_MAX];
    char topicPrefix[XTOUCH_FORM_TOPIC_PREFIX_MAX];
    char remoteSerial[XTOUCH_FORM_SERIAL_MAX];
    char statusTopic[XTOUCH_FORM_STATUS_TOPIC_MAX];
} XTouchFormFields;

// One printer of the account of the user, as the portal offers it.
//
// The printers are the ones the cloud told the device the last time it
// asked, so the portal can offer them without waiting for the cloud.
#define XTOUCH_PORTAL_PRINTERS_MAX 8
#define XTOUCH_PORTAL_PRINTER_ID_MAX 16
#define XTOUCH_PORTAL_PRINTER_NAME_MAX 24
#define XTOUCH_PORTAL_PRINTER_MODEL_MAX 24

typedef struct XTouchPortalPrinterStruct
{
    char id[XTOUCH_PORTAL_PRINTER_ID_MAX];
    char name[XTOUCH_PORTAL_PRINTER_NAME_MAX];
    char model[XTOUCH_PORTAL_PRINTER_MODEL_MAX];
} XTouchPortalPrinter;

// One network around the device, as the portal offers it.
//
// The user chooses the network out of the list instead of typing its name.
// The strength of the signal is in percent, so the list can be read at a
// glance, and the list says whether the network needs a password.
#define XTOUCH_PORTAL_NETWORKS_MAX 16
#define XTOUCH_PORTAL_NETWORK_NAME_MAX 33

typedef struct XTouchPortalNetworkStruct
{
    char name[XTOUCH_PORTAL_NETWORK_NAME_MAX];
    int signal;
    bool locked;
} XTouchPortalNetwork;

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
