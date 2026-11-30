#ifndef _XLCD_PATHS
#define _XLCD_PATHS

// The paths are file scope constants. They are static so the header can be
// included from more than one translation unit without duplicate symbols.
static const char *xtouch_paths_eeprom = "/eeprom.bin";
static const char *xtouch_paths_root = "/xtouch";
static const char *xtouch_paths_config = "/xtouch.json";

static const char *xtouch_paths_settings = "/xtouch/settings.json";
static const char *xtouch_paths_touch = "/xtouch/touch.json";
static const char *xtouch_paths_materials = "/xtouch/materials.json";

static const char *xtouch_paths_firmware_ota_json = "/xtouch/ota.json";
static const char *xtouch_paths_firmware_ota_file = "https://xperiments.in/xtouch-bin/ota/ota.json";
static const char *xtouch_paths_firmware_ota_fw = "/firmware.bin";

#endif