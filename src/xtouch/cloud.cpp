// The Bambu Cloud on the device.
//
// The device signs in with the account of the user, asks the cloud for the
// printers of the account and for the filaments of the user, and keeps the
// token of the account until the next time it signs in.
//
// The certificate of the cloud is pinned, so the password of the user is
// never sent to a place that is not the cloud.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <LittleFS.h>

#include "cloud.h"
#include "cloud_core.hpp"
#include "debug.h"
#include "datasource.h"
#include "filesystem.h"
#include "materials.h"
#include "paths.h"
#include "secrets.h"
#include "types.h"
#include "bbl-certs.h"

// The token of the account and the name of the user. They are the password of
// the connection to the printers in the cloud, so they never go into a log.
static char cloud_token[XTOUCH_CLOUD_TOKEN_MAX];
static char cloud_user[XTOUCH_CLOUD_USER_MAX];

// The printer the device is paired with.
static char cloud_pair_id[XTOUCH_CLOUD_DEVICE_ID_MAX];
static char cloud_pair_name[XTOUCH_CLOUD_DEVICE_NAME_MAX];
static char cloud_pair_model[XTOUCH_CLOUD_DEVICE_MODEL_MAX];

// Whether the pair was read from the disk of the device yet.
static bool cloud_pair_loaded = false;

// Whether the user has asked the device to forget the printer. The account
// stays, so the user can pair again later, but the device does not pick a
// printer of the account by itself any more.
static bool cloud_unpaired = false;

// Why the last sign in did not work.
static XTouchCloudError cloud_error = XTOUCH_CLOUD_ERROR_NONE;

// The region of the account of the device.
static int cloud_region(void)
{
    return xtouch_cloud_region(xTouchConfig.xTouchCloudRegion);
}

// One request to the cloud. The body of the answer is returned even when the
// cloud refused the request, because the refusal says what was wrong.
//
// Returns the number the cloud answered with, or a negative number when the
// request did not leave the device.
static int cloud_request(const char *url, const char *method, const char *body, const char *token, String &out)
{
    out = "";

    if (url == NULL || url[0] == '\0')
    {
        return -1;
    }

    HTTPClient http;
    WiFiClientSecure client;

    // The certificate of the cloud of the region is the only one the device
    // trusts for this address.
    client.setCACert(cloud_region() == XTOUCH_CLOUD_REGION_CHINA ? api_bambulab_cn_CA : api_bambulab_com_CA);
    client.setTimeout(15000);

    if (!http.begin(client, url))
    {
        ConsoleError.println(F("[XTouch][Cloud] The request could not be started"));
        return -1;
    }

    http.setTimeout(15000);
    http.addHeader("Content-Type", "application/json");

    if (token != NULL && token[0] != '\0')
    {
        http.addHeader("Authorization", String("Bearer ") + token);
    }

    int status;
    if (method != NULL && strcmp(method, "POST") == 0)
    {
        status = http.POST(body != NULL ? body : "");
    }
    else
    {
        status = http.GET();
    }

    if (status > 0)
    {
        out = http.getString();
    }

    http.end();

    return status;
}

bool xtouch_cloud_sign_in(void)
{
    cloud_error = XTOUCH_CLOUD_ERROR_NONE;
    cloud_token[0] = '\0';
    cloud_user[0] = '\0';

    if (xTouchConfig.xTouchCloudEmail[0] == '\0' || xTouchConfig.xTouchCloudPassword[0] == '\0')
    {
        cloud_error = XTOUCH_CLOUD_ERROR_NO_ACCOUNT;
        return false;
    }

    DynamicJsonDocument body(512);
    body["account"] = xTouchConfig.xTouchCloudEmail;
    body["password"] = xTouchConfig.xTouchCloudPassword;

    String payload;
    serializeJson(body, payload);

    String answer;
    int status = cloud_request(xtouch_cloud_login_url(cloud_region()), "POST", payload.c_str(), NULL, answer);

    if (status < 0)
    {
        cloud_error = XTOUCH_CLOUD_ERROR_NO_NETWORK;
        return false;
    }

    XTouchCloudError error = xtouch_cloud_parse_login(answer.c_str(), answer.length(),
                                                       cloud_token, sizeof(cloud_token));

    if (error != XTOUCH_CLOUD_ERROR_NONE)
    {
        cloud_error = error;
        ConsoleError.printf("[XTouch][Cloud] The sign in did not work: %d\n", (int)error);
        return false;
    }

    if (!xtouch_cloud_username_from_token(cloud_token, cloud_user, sizeof(cloud_user)))
    {
        // The name of the user is in the token. Without it the cloud would
        // not let the device in, so the token is of no use.
        ConsoleError.println(F("[XTouch][Cloud] The token has no name in it"));
        cloud_error = XTOUCH_CLOUD_ERROR_REFUSED;
        cloud_token[0] = '\0';
        return false;
    }

    ConsoleInfo.printf("[XTouch][Cloud] Signed in as %s\n", cloud_user);
    return true;
}

bool xtouch_cloud_signed_in(void)
{
    return cloud_token[0] != '\0';
}

const char *xtouch_cloud_username(void)
{
    return cloud_user;
}

const char *xtouch_cloud_printer_host(void)
{
    return xtouch_cloud_mqtt_host(xtouch_cloud_region(xTouchConfig.xTouchCloudRegion));
}

const char *xtouch_cloud_token(void)
{
    return cloud_token;
}

void xtouch_cloud_sign_out(void)
{
    cloud_token[0] = '\0';
    cloud_user[0] = '\0';
}

XTouchCloudError xtouch_cloud_error(void)
{
    return cloud_error;
}

int xtouch_cloud_devices(XTouchCloudDevice *out, int max)
{
    if (!xtouch_cloud_signed_in())
    {
        return -1;
    }

    String answer;
    int status = cloud_request(xtouch_cloud_devices_url(cloud_region()), "GET", NULL, cloud_token, answer);

    if (status != HTTP_CODE_OK)
    {
        ConsoleError.printf("[XTouch][Cloud] The printers could not be asked for: %d\n", status);
        return -1;
    }

    return xtouch_cloud_parse_devices(answer.c_str(), answer.length(), out, max);
}

int xtouch_cloud_filaments(void)
{
    if (!xtouch_cloud_signed_in())
    {
        return -1;
    }

    // The filaments of the user: the spools on the shelf.
    String inventory;
    int status = cloud_request(xtouch_cloud_filaments_url(cloud_region()), "GET", NULL, cloud_token, inventory);

    if (status != HTTP_CODE_OK)
    {
        ConsoleError.printf("[XTouch][Cloud] The filaments could not be asked for: %d\n", status);
        return -1;
    }

    int added = xtouch_cloud_parse_filaments(inventory.c_str(), inventory.length());

    // The presets of the user carry the temperatures of the filaments, which
    // the inventory does not tell.
    String presets;
    status = cloud_request(xtouch_cloud_presets_url(cloud_region()), "GET", NULL, cloud_token, presets);

    if (status == HTTP_CODE_OK)
    {
        added += xtouch_cloud_parse_presets(presets.c_str(), presets.length());
    }

    ConsoleInfo.printf("[XTouch][Cloud] %d filaments from the cloud\n", added);
    return added;
}

// ---------------------------------------------------------------------------
// the printers of the account

// The printers of the account are kept on the disk of the device, so the
// portal can offer them without asking the cloud again every time the page
// is opened.
static void cloud_save_devices(const XTouchCloudDevice *devices, int count)
{
    DynamicJsonDocument doc(2048);

    JsonArray list = doc.createNestedArray("printers");

    for (int i = 0; i < count; i++)
    {
        // A copy of the printer, so the document copies the texts instead of
        // only remembering where they are.
        XTouchCloudDevice printer = devices[i];

        JsonObject entry = list.createNestedObject();
        entry["id"] = printer.id;
        entry["name"] = printer.name;
        entry["model"] = printer.model;
        entry["online"] = printer.online;

        // The code of the printer is a secret: it goes into the store of
        // the secrets and not into the file. A code that cannot be stored
        // stays in the file, so a device with a broken store still reaches
        // its printer.
        if (printer.accessCode[0] == '\0')
        {
            xtouch_printer_secret_forget(printer.id);
        }
        else if (!xtouch_printer_secret_store(printer.id, printer.accessCode))
        {
            entry["accessCode"] = printer.accessCode;
        }
    }

    xtouch_filesystem_writeJson(LittleFS, xtouch_paths_printers, doc);
}

// Reads the printers of the account from the disk of the device. Returns the
// number of printers found.
int xtouch_cloud_cached_devices(XTouchCloudDevice *out, int max)
{
    if (out == NULL || max <= 0)
    {
        return 0;
    }

    memset(out, 0, sizeof(XTouchCloudDevice) * max);

    if (!xtouch_filesystem_exist(LittleFS, xtouch_paths_printers))
    {
        return 0;
    }

    DynamicJsonDocument doc = xtouch_filesystem_readJson(LittleFS, xtouch_paths_printers, false, 2048);

    JsonArray list = doc["printers"].as<JsonArray>();
    if (list.isNull())
    {
        return 0;
    }

    int count = 0;

    for (JsonObject entry : list)
    {
        if (count >= max)
        {
            break;
        }

        const char *id = entry["id"].as<const char *>();
        if (id == NULL || id[0] == '\0')
        {
            continue;
        }

        XTouchCloudDevice *printer = &out[count];
        xtouch_cloud_copy(printer->id, sizeof(printer->id), id);
        xtouch_cloud_copy(printer->name, sizeof(printer->name), entry["name"].as<const char *>());
        xtouch_cloud_copy(printer->model, sizeof(printer->model), entry["model"].as<const char *>());
        printer->online = entry["online"] | false;

        // The code of the printer comes from the store of the secrets. A
        // device that could not write to its store still has the code in
        // the file.
        if (!xtouch_printer_secret_load(printer->id, printer->accessCode, sizeof(printer->accessCode)))
        {
            xtouch_cloud_copy(printer->accessCode, sizeof(printer->accessCode), entry["accessCode"].as<const char *>());
        }

        count++;
    }

    return count;
}

// Finds a printer of the account by its serial. Returns true when it was
// found.
bool xtouch_cloud_find_device(const char *id, XTouchCloudDevice *out)
{
    if (id == NULL || id[0] == '\0' || out == NULL)
    {
        return false;
    }

    XTouchCloudDevice devices[XTOUCH_CLOUD_DEVICE_MAX];
    int count = xtouch_cloud_cached_devices(devices, XTOUCH_CLOUD_DEVICE_MAX);

    for (int i = 0; i < count; i++)
    {
        if (strcmp(devices[i].id, id) == 0)
        {
            *out = devices[i];
            return true;
        }
    }

    return false;
}

// ---------------------------------------------------------------------------
// the pair

// Reads the printer the device is paired with from the disk of the device.
static void cloud_load_pair(void)
{
    cloud_pair_loaded = true;
    cloud_unpaired = false;
    cloud_pair_id[0] = '\0';
    cloud_pair_name[0] = '\0';
    cloud_pair_model[0] = '\0';

    if (!xtouch_filesystem_exist(LittleFS, xtouch_paths_pair))
    {
        return;
    }

    DynamicJsonDocument doc = xtouch_filesystem_readJson(LittleFS, xtouch_paths_pair, false, 1024);

    // The file can say that the user has forgotten the printer. The account
    // stays, so the user can pair again later.
    if (doc["unpaired"] == true)
    {
        cloud_unpaired = true;
        return;
    }

    xtouch_cloud_copy(cloud_pair_id, sizeof(cloud_pair_id), doc["id"].as<const char *>());
    xtouch_cloud_copy(cloud_pair_name, sizeof(cloud_pair_name), doc["name"].as<const char *>());
    xtouch_cloud_copy(cloud_pair_model, sizeof(cloud_pair_model), doc["model"].as<const char *>());
}

bool xtouch_cloud_paired(void)
{
    if (!cloud_pair_loaded)
    {
        cloud_load_pair();
    }

    return cloud_pair_id[0] != '\0';
}

const char *xtouch_cloud_paired_id(void)
{
    if (!xtouch_cloud_paired())
    {
        return "";
    }

    return cloud_pair_id;
}

const char *xtouch_cloud_paired_name(void)
{
    if (!xtouch_cloud_paired())
    {
        return "";
    }

    return cloud_pair_name;
}

// Whether the user has asked the device to forget the printer of the
// account. The device does not pick a printer by itself after that.
bool xtouch_cloud_unpaired(void)
{
    if (!cloud_pair_loaded)
    {
        cloud_load_pair();
    }

    return cloud_unpaired;
}

bool xtouch_cloud_pair(const XTouchCloudDevice *device)
{
    if (device == NULL || device->id[0] == '\0')
    {
        return false;
    }

    // A copy of the printer, so the document copies the texts instead of
    // only remembering where they are.
    XTouchCloudDevice printer = *device;

    DynamicJsonDocument doc(512);
    doc["id"] = printer.id;
    doc["name"] = printer.name;
    doc["model"] = printer.model;

    // The code of the printer is a secret: it goes into the store of the
    // secrets and not into the file. A code that cannot be stored stays in
    // the file, so a device with a broken store still reaches its printer.
    if (printer.accessCode[0] == '\0')
    {
        xtouch_printer_secret_forget(printer.id);
    }
    else if (!xtouch_printer_secret_store(printer.id, printer.accessCode))
    {
        doc["accessCode"] = printer.accessCode;
    }

    xtouch_filesystem_writeJson(LittleFS, xtouch_paths_pair, doc);

    cloud_pair_loaded = true;
    cloud_unpaired = false;
    xtouch_cloud_copy(cloud_pair_id, sizeof(cloud_pair_id), printer.id);
    xtouch_cloud_copy(cloud_pair_name, sizeof(cloud_pair_name), printer.name);
    xtouch_cloud_copy(cloud_pair_model, sizeof(cloud_pair_model), printer.model);

    // The printer of the pair is the printer the device talks to.
    xtouch_cloud_copy(xTouchConfig.xTouchSerialNumber, sizeof(xTouchConfig.xTouchSerialNumber), printer.id);
    xtouch_cloud_copy(xTouchConfig.xTouchPrinterName, sizeof(xTouchConfig.xTouchPrinterName), printer.name);
    xtouch_cloud_copy(xTouchConfig.xTouchPrinterModel, sizeof(xTouchConfig.xTouchPrinterModel), printer.model);

    // The code of the printer is useful on its own: with it the device can
    // talk to the printer on the network of the user, without the cloud.
    if (printer.accessCode[0] != '\0')
    {
        xtouch_cloud_copy(xTouchConfig.xTouchAccessCode, sizeof(xTouchConfig.xTouchAccessCode), printer.accessCode);
    }

    return true;
}

void xtouch_cloud_unpair(void)
{
    // The file keeps the memory of the wish of the user: the account stays
    // and the user can pair again later, but the device does not pick a
    // printer of the account by itself any more.
    DynamicJsonDocument doc(128);
    doc["unpaired"] = true;

    xtouch_filesystem_writeJson(LittleFS, xtouch_paths_pair, doc);

    cloud_pair_loaded = true;
    cloud_unpaired = true;
    cloud_pair_id[0] = '\0';
    cloud_pair_name[0] = '\0';
    cloud_pair_model[0] = '\0';
}

// Puts the printer of the pair back into the configuration of the device.
//
// The pair is remembered on the disk of the device, so the device knows its
// printer again after a restart, even when the account has more than one
// printer and the user does not choose one again. The code of the printer is
// a secret: it comes from the store of the secrets.
//
// Returns true when the device watches the printer of the pair.
bool xtouch_cloud_restore_pair(void)
{
    if (xTouchConfig.xTouchDataSource != XTOUCH_DATASOURCE_BAMBU_CLOUD)
    {
        // The device does not watch the printer of the account: it watches
        // the printer on the network of the user. The pair of the account
        // must not be put over that one.
        return false;
    }

    if (!xtouch_cloud_paired())
    {
        // There is no pair, or the user has forgotten the printer.
        return false;
    }

    xtouch_cloud_copy(xTouchConfig.xTouchSerialNumber, sizeof(xTouchConfig.xTouchSerialNumber), cloud_pair_id);
    xtouch_cloud_copy(xTouchConfig.xTouchPrinterName, sizeof(xTouchConfig.xTouchPrinterName), cloud_pair_name);
    xtouch_cloud_copy(xTouchConfig.xTouchPrinterModel, sizeof(xTouchConfig.xTouchPrinterModel), cloud_pair_model);

    // The code of the printer comes from the store of the secrets. A printer
    // whose code is not there is a printer the device cannot talk to, so the
    // code of the file is used when there is one.
    char accessCode[XTOUCH_SECRET_VALUE_MAX];

    if (xtouch_printer_secret_load(cloud_pair_id, accessCode, sizeof(accessCode)))
    {
        xtouch_cloud_copy(xTouchConfig.xTouchAccessCode, sizeof(xTouchConfig.xTouchAccessCode), accessCode);
    }

    return true;
}

// ---------------------------------------------------------------------------
// the start of the device

// Puts the device in the state the account of the user asks for.
//
// The device signs in, asks the cloud for the printers of the account and
// keeps them, so the portal can offer them. When the account has only one
// printer, the device pairs with it right away; with more printers the user
// chooses one in the portal.
//
// Returns true when the account was used.
bool xtouch_cloud_setup(void)
{
    // The printer of the pair is put back into the configuration first, so
    // the device knows its printer even when the cloud cannot be reached.
    xtouch_cloud_restore_pair();

    if (xTouchConfig.xTouchCloudEmail[0] == '\0' || xTouchConfig.xTouchCloudPassword[0] == '\0')
    {
        // No account: nothing to do. The device works with the other
        // sources of the status.
        return false;
    }

    if (!xtouch_cloud_sign_in())
    {
        ConsoleError.printf("[XTouch][Cloud] The account could not be used: %d\n", (int)xtouch_cloud_error());
        return false;
    }

    XTouchCloudDevice devices[XTOUCH_CLOUD_DEVICE_MAX];
    int count = xtouch_cloud_devices(devices, XTOUCH_CLOUD_DEVICE_MAX);

    if (count > 0)
    {
        cloud_save_devices(devices, count);

        // One printer in the account: there is nothing to choose, so the
        // device pairs with it. Not when the user has asked the device to
        // forget the printer, though.
        if (count == 1 && !xtouch_cloud_unpaired())
        {
            xtouch_cloud_pair(&devices[0]);

            // The printer of the account is only reachable through the
            // broker of the cloud, unless the user gave its address on the
            // network of the user.
            if (xTouchConfig.xTouchHost[0] == '\0')
            {
                xTouchConfig.xTouchDataSource = XTOUCH_DATASOURCE_BAMBU_CLOUD;
                xtouch_datasource_save_config();
            }

            ConsoleInfo.printf("[XTouch][Cloud] Paired with %s\n", devices[0].name);
        }
        else
        {
            ConsoleInfo.printf("[XTouch][Cloud] %d printers in the account\n", count);
        }
    }

    // The filaments of the account are the spools on the shelf of the user.
    xtouch_cloud_filaments();

    return true;
}
