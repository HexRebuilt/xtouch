#ifndef _XLCD_PATHS
#define _XLCD_PATHS

// The paths are file scope constants. They are static so the header can
// be included from more than one translation unit without duplicate symbols.
static const char *xtouch_paths_eeprom = "/eeprom.bin";
static const char *xtouch_paths_root = "/xtouch";
static const char *xtouch_paths_config = "/xtouch.json";

static const char *xtouch_paths_settings = "/xtouch/settings.json";
static const char *xtouch_paths_touch = "/xtouch/touch.json";
static const char *xtouch_paths_materials = "/xtouch/materials.json";

// The printer the device is paired with in the Bambu Cloud.
static const char *xtouch_paths_pair = "/xtouch/pair.json";

// The certificate of the user, as the user gave it in the page of the setup.
//
// It is the certificate that signs the certificate of the instance of
// BambuBuddy of the user, or the certificate of the printer that BambuBuddy
// fronts, so the device can tell the thing from anybody else on the network.
//
// The certificates of BambuLab are in the chip already (bbl-certs.h): this
// one is the one of the user.
static const char *xtouch_paths_certificate = "/xtouch/certificate.pem";

// The printers of the account of the user, as the cloud told them the last
// time the device asked.
static const char *xtouch_paths_printers = "/xtouch/printers.json";

static const char *xtouch_paths_firmware_ota_json = "/xtouch/ota.json";

// The place where the device looks for the update of itself.
//
// The address can be given by the build, so the device and the page that
// flashes it are served from the same place. Without one the device uses
// the place this repository publishes on.
#ifndef XTOUCH_OTA_URL
#define XTOUCH_OTA_URL "https://hexrebuilt.github.io/xtouch/xtouch28-ota/ota/ota.json"
#endif

static const char *xtouch_paths_firmware_ota_file = XTOUCH_OTA_URL;
static const char *xtouch_paths_firmware_ota_fw = "/firmware.bin";

#endif
