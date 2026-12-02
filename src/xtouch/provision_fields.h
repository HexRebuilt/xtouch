#ifndef _XLCD_PROVISION_FIELDS
#define _XLCD_PROVISION_FIELDS

// The fields of the form of the provisioning portal.
//
// The fields are plain text of a fixed size, so the page of the portal and
// the reading of the configuration can both use them without Arduino and
// without the network.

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

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
