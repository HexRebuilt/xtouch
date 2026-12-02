#ifndef _XLCD_CLOUD_CORE
#define _XLCD_CLOUD_CORE

// The parts of the Bambu Cloud that need no network.
//
// This file knows where the cloud lives, what its answers look like and how
// they are read. It is free of Arduino and of the network stack, so the
// native test can check it on the host with the very same ArduinoJson the
// firmware uses.
//
// The answers of the cloud, in the words of the cloud itself:
//
//   login     { "accessToken": "<a token>", "loginType": "password" }
//             { "loginType": "verifyCode" }   the account wants a code
//             { "loginType": "tfa" }          the account wants a second factor
//
//   printers  { "devices": [ { "dev_id": "<serial>",
//                              "name": "<the name of the user>",
//                              "dev_model_name": "X1 Carbon",
//                              "dev_product_name": "X1 Carbon",
//                              "dev_access_code": "<the code>",
//                              "online": true } ] }
//
//   filaments { "hits": [ { "filamentId": "GFA00",
//                           "filamentType": "PLA",
//                           "filamentName": "PLA Basic",
//                           "filamentVendor": "Bambu Lab",
//                           "color": "#FFFFFFFF",
//                           "netWeight": 931 } ] }
//
//   presets   { "print": { "filament": { "private": [
//                           { "filament_id": "GFA00",
//                             "filament_type": "PLA",
//                             "filament_vendor": "Bambu Lab",
//                             "name": "PLA Basic @Bambu Lab X1C",
//                             "nozzle_temperature": [190, 240] } ] } } }

#include <ArduinoJson.h>
#include <stddef.h>
#include <string.h>

#include "cloud.h"
#include "materials.h"

// ---------------------------------------------------------------------------
// the places of the cloud

// The region of an account. Everything that is not China is the world.
inline int xtouch_cloud_region(const char *region)
{
    if (region == NULL || region[0] == '\0')
    {
        return XTOUCH_CLOUD_REGION_WORLD;
    }

    static const char *china[] = {"china", "cn", "ch", nullptr};
    for (int i = 0; china[i] != nullptr; i++)
    {
        size_t j = 0;
        while (region[j] != '\0' && china[i][j] != '\0')
        {
            char a = region[j];
            char b = china[i][j];
            if (a >= 'A' && a <= 'Z')
            {
                a = (char)(a - 'A' + 'a');
            }
            if (b >= 'A' && b <= 'Z')
            {
                b = (char)(b - 'A' + 'a');
            }
            if (a != b)
            {
                break;
            }
            j++;
        }

        if (region[j] == '\0' && china[i][j] == '\0')
        {
            return XTOUCH_CLOUD_REGION_CHINA;
        }
    }

    return XTOUCH_CLOUD_REGION_WORLD;
}

// The name of the region, as it is written in the configuration.
inline const char *xtouch_cloud_region_name(int region)
{
    return (region == XTOUCH_CLOUD_REGION_CHINA) ? "china" : "world";
}

inline const char *xtouch_cloud_api_base(int region)
{
    return (region == XTOUCH_CLOUD_REGION_CHINA) ? "https://api.bambulab.cn" : "https://api.bambulab.com";
}

inline const char *xtouch_cloud_mqtt_host(int region)
{
    return (region == XTOUCH_CLOUD_REGION_CHINA) ? "cn.mqtt.bambulab.com" : "us.mqtt.bambulab.com";
}

inline const char *xtouch_cloud_login_url(int region)
{
    return (region == XTOUCH_CLOUD_REGION_CHINA)
               ? "https://api.bambulab.cn/v1/user-service/user/login"
               : "https://api.bambulab.com/v1/user-service/user/login";
}

inline const char *xtouch_cloud_devices_url(int region)
{
    return (region == XTOUCH_CLOUD_REGION_CHINA)
               ? "https://api.bambulab.cn/v1/iot-service/api/user/bind"
               : "https://api.bambulab.com/v1/iot-service/api/user/bind";
}

// The filaments of the user: the spools on the shelf.
inline const char *xtouch_cloud_filaments_url(int region)
{
    return (region == XTOUCH_CLOUD_REGION_CHINA)
               ? "https://api.bambulab.cn/v1/design-user-service/my/filament/v2"
               : "https://api.bambulab.com/v1/design-user-service/my/filament/v2";
}

// The presets of the user: the filaments the user made a profile of.
inline const char *xtouch_cloud_presets_url(int region)
{
    return (region == XTOUCH_CLOUD_REGION_CHINA)
               ? "https://api.bambulab.cn/v1/iot-service/api/slicer/setting?version=1.10.0.89&public=false"
               : "https://api.bambulab.com/v1/iot-service/api/slicer/setting?version=1.10.0.89&public=false";
}

// ---------------------------------------------------------------------------
// small helpers

// A copy that cannot overflow.
inline void xtouch_cloud_copy(char *destination, size_t size, const char *source)
{
    if (destination == NULL || size == 0)
    {
        return;
    }

    if (source == NULL)
    {
        destination[0] = '\0';
        return;
    }

    strncpy(destination, source, size - 1);
    destination[size - 1] = '\0';
}

// The value of a piece of text of a document, or an empty text.
inline const char *xtouch_cloud_text(JsonVariant value)
{
    const char *text = value.as<const char *>();
    return (text != nullptr) ? text : "";
}

// ---------------------------------------------------------------------------
// the token of the account

// The name of the user is in the second part of the token (the parts are
// separated by points). That part is written in base64url, which is the
// base64 of the internet with two other letters and without the padding.
//
// Decodes base64url into dst. Returns the number of bytes written, or -1
// when the text is not base64url or does not fit.
inline int xtouch_cloud_base64url_decode(const char *src, size_t srcLen, char *dst, size_t dstLen)
{
    if (src == NULL || dst == NULL || dstLen == 0)
    {
        return -1;
    }

    uint32_t bits = 0;
    int bitCount = 0;
    size_t written = 0;

    for (size_t i = 0; i < srcLen; i++)
    {
        char c = src[i];

        if (c == '=')
        {
            break;
        }

        int value;
        if (c >= 'A' && c <= 'Z')
        {
            value = c - 'A';
        }
        else if (c >= 'a' && c <= 'z')
        {
            value = c - 'a' + 26;
        }
        else if (c >= '0' && c <= '9')
        {
            value = c - '0' + 52;
        }
        else if (c == '-')
        {
            value = 62;
        }
        else if (c == '_')
        {
            value = 63;
        }
        else
        {
            // A space or a line break in the middle of the text.
            if (c == ' ' || c == '\n' || c == '\r' || c == '\t')
            {
                continue;
            }
            return -1;
        }

        bits = (bits << 6) | (uint32_t)value;
        bitCount += 6;

        if (bitCount >= 8)
        {
            bitCount -= 8;
            if (written + 1 >= dstLen)
            {
                return -1;
            }
            dst[written++] = (char)((bits >> bitCount) & 0xFF);
        }
    }

    if (written + 1 > dstLen)
    {
        return -1;
    }
    dst[written] = '\0';

    return (int)written;
}

// Reads the name of the user out of the token. Returns false when the token
// is not a token of three parts or when it has no name in it.
inline bool xtouch_cloud_username_from_token(const char *token, char *out, size_t outLen)
{
    if (token == NULL || out == NULL || outLen == 0)
    {
        return false;
    }

    out[0] = '\0';

    const char *first = strchr(token, '.');
    if (first == nullptr)
    {
        return false;
    }

    const char *second = strchr(first + 1, '.');
    if (second == nullptr)
    {
        return false;
    }

    size_t payloadLen = (size_t)(second - (first + 1));
    if (payloadLen == 0)
    {
        return false;
    }

    // The name is a short text, but the payload of the token carries more.
    char payload[512];
    if (xtouch_cloud_base64url_decode(first + 1, payloadLen, payload, sizeof(payload)) < 0)
    {
        return false;
    }

    DynamicJsonDocument doc(1024);
    if (deserializeJson(doc, payload) != DeserializationError::Ok)
    {
        return false;
    }

    const char *username = xtouch_cloud_text(doc["username"]);
    if (username[0] == '\0')
    {
        return false;
    }

    xtouch_cloud_copy(out, outLen, username);
    return true;
}

// ---------------------------------------------------------------------------
// the answers of the cloud

// Reads the answer of the login. On success the token is written and
// XTOUCH_CLOUD_ERROR_NONE is returned; otherwise the reason is returned.
inline XTouchCloudError xtouch_cloud_parse_login(const char *json, size_t len, char *token, size_t tokenLen)
{
    if (token != NULL && tokenLen > 0)
    {
        token[0] = '\0';
    }

    if (json == NULL || len == 0)
    {
        return XTOUCH_CLOUD_ERROR_REFUSED;
    }

    DynamicJsonDocument doc(4096);
    if (deserializeJson(doc, json) != DeserializationError::Ok)
    {
        return XTOUCH_CLOUD_ERROR_REFUSED;
    }

    const char *accessToken = xtouch_cloud_text(doc["accessToken"]);
    if (accessToken[0] != '\0')
    {
        if (token != NULL)
        {
            xtouch_cloud_copy(token, tokenLen, accessToken);
        }
        return XTOUCH_CLOUD_ERROR_NONE;
    }

    const char *loginType = xtouch_cloud_text(doc["loginType"]);

    if (strcmp(loginType, "verifyCode") == 0)
    {
        return XTOUCH_CLOUD_ERROR_CODE_NEEDED;
    }
    if (strcmp(loginType, "tfa") == 0)
    {
        return XTOUCH_CLOUD_ERROR_TFA_NEEDED;
    }

    // The cloud tells in the message what was wrong.
    const char *message = xtouch_cloud_text(doc["message"]);
    if (strstr(message, "password") != nullptr)
    {
        return XTOUCH_CLOUD_ERROR_WRONG_PASSWORD;
    }

    return XTOUCH_CLOUD_ERROR_REFUSED;
}

// The model of the printer, as the firmware knows it.
//
// The cloud gives the model in two ways: the code of the printer ("C12") and
// the name of the product ("X1 Carbon"). The firmware knows the codes, so
// the name of the product is translated into the code it stands for.
inline const char *xtouch_cloud_printer_model(const char *model)
{
    if (model == NULL || model[0] == '\0')
    {
        return "";
    }

    // The comparison does not care about the case: the cloud is not always
    // of one mind about it.
    char lower[32];
    xtouch_cloud_copy(lower, sizeof(lower), model);

    for (size_t i = 0; lower[i] != '\0'; i++)
    {
        if (lower[i] >= 'A' && lower[i] <= 'Z')
        {
            lower[i] = (char)(lower[i] - 'A' + 'a');
        }
    }

    if (strcmp(lower, "c11") == 0)
    {
        return "C11"; // P1P
    }
    if (strcmp(lower, "c12") == 0)
    {
        return "C12"; // P1S
    }
    if (strcmp(lower, "n1") == 0)
    {
        return "N1"; // A1 mini
    }
    if (strcmp(lower, "n2s") == 0 || strcmp(lower, "n2") == 0)
    {
        return "N2S"; // A1
    }
    if (strcmp(lower, "bl-p001") == 0 || strcmp(lower, "x1c") == 0 ||
        strcmp(lower, "x1 carbon") == 0 || strcmp(lower, "3dprinter-x1-carbon") == 0)
    {
        return "3DPrinter-X1-Carbon";
    }
    if (strcmp(lower, "bl-p002") == 0 || strcmp(lower, "x1") == 0 ||
        strcmp(lower, "3dprinter-x1") == 0)
    {
        return "3DPrinter-X1";
    }

    // A model the firmware does not know is kept as it is: it is better to
    // show the truth than to show nothing.
    return model;
}

// Reads the printers of the account. Returns the number of printers found.
inline int xtouch_cloud_parse_devices(const char *json, size_t len, XTouchCloudDevice *out, int max)
{
    if (json == NULL || len == 0 || out == NULL || max <= 0)
    {
        return 0;
    }

    DynamicJsonDocument doc(4096);
    if (deserializeJson(doc, json) != DeserializationError::Ok)
    {
        return 0;
    }

    JsonArray devices = doc["devices"].as<JsonArray>();
    if (devices.isNull())
    {
        return 0;
    }

    int count = 0;

    for (JsonObject device : devices)
    {
        if (count >= max)
        {
            break;
        }

        const char *id = xtouch_cloud_text(device["dev_id"]);
        if (id[0] == '\0')
        {
            // A printer without a serial cannot be talked to.
            continue;
        }

        XTouchCloudDevice *entry = &out[count];
        memset(entry, 0, sizeof(*entry));

        xtouch_cloud_copy(entry->id, sizeof(entry->id), id);
        xtouch_cloud_copy(entry->name, sizeof(entry->name), xtouch_cloud_text(device["name"]));

        // The model of the printer is in two places; the first one is the
        // name the cloud knows, the second one the name of the product.
        const char *model = xtouch_cloud_text(device["dev_model_name"]);
        if (model[0] == '\0')
        {
            model = xtouch_cloud_text(device["dev_product_name"]);
        }
        xtouch_cloud_copy(entry->model, sizeof(entry->model), xtouch_cloud_printer_model(model));

        xtouch_cloud_copy(entry->accessCode, sizeof(entry->accessCode),
                          xtouch_cloud_text(device["dev_access_code"]));

        entry->online = device["online"] | false;

        count++;
    }

    return count;
}

// The name of a filament of the cloud, as it is shown in the picker:
// the brand, the material and the name of the filament.
inline void xtouch_cloud_material_name(const char *vendor, const char *type, const char *name,
                                       char *out, size_t outLen)
{
    if (out == NULL || outLen == 0)
    {
        return;
    }

    out[0] = '\0';

    if (vendor != NULL && vendor[0] != '\0' && type != NULL && type[0] != '\0')
    {
        snprintf(out, outLen, "%s %s", vendor, type);
    }
    else if (type != NULL && type[0] != '\0')
    {
        xtouch_cloud_copy(out, outLen, type);
    }

    if (name != NULL && name[0] != '\0')
    {
        size_t used = strlen(out);
        if (used + 2 < outLen)
        {
            snprintf(out + used, outLen - used, " %s", name);
        }
    }
}

// Reads the filaments of the account into the material library. Returns the
// number of filaments added.
inline int xtouch_cloud_parse_filaments(const char *json, size_t len)
{
    if (json == NULL || len == 0)
    {
        return 0;
    }

    DynamicJsonDocument doc(8192);

    DynamicJsonDocument filter(512);
    filter["hits"][0]["filamentId"] = true;
    filter["hits"][0]["filamentType"] = true;
    filter["hits"][0]["filamentName"] = true;
    filter["hits"][0]["filamentVendor"] = true;
    filter["hits"][0]["color"] = true;
    filter["hits"][0]["colors"][0] = true;

    if (deserializeJson(doc, json, DeserializationOption::Filter(filter)) != DeserializationError::Ok)
    {
        return 0;
    }

    JsonArray hits = doc["hits"].as<JsonArray>();
    if (hits.isNull())
    {
        return 0;
    }

    int added = 0;

    for (JsonObject hit : hits)
    {
        const char *type = xtouch_cloud_text(hit["filamentType"]);
        if (type[0] == '\0')
        {
            continue;
        }

        const char *id = xtouch_cloud_text(hit["filamentId"]);

        // The generic preset of the material is the fallback: it is the id
        // the printer understands for a material it has no profile of.
        const XTouchMaterial *generic = xtouch_materials_generic_for_type(type);
        const char *useId = (id[0] != '\0') ? id : (generic != nullptr ? generic->id : "");
        if (useId[0] == '\0')
        {
            continue;
        }

        const char *color = xtouch_cloud_text(hit["color"]);
        if (color[0] == '\0')
        {
            color = xtouch_cloud_text(hit["colors"][0]);
        }

        char normalizedColor[XTOUCH_MATERIAL_COLOR_MAX];
        xtouch_materials_normalize_color(color, normalizedColor, sizeof(normalizedColor));

        char name[XTOUCH_MATERIAL_NAME_MAX];
        xtouch_cloud_material_name(xtouch_cloud_text(hit["filamentVendor"]), type,
                                   xtouch_cloud_text(hit["filamentName"]), name, sizeof(name));

        int tempMin = generic != nullptr ? generic->temp_min : 190;
        int tempMax = generic != nullptr ? generic->temp_max : 240;

        // Every hit is one spool of the user.
        if (xtouch_materials_add(useId, type, name, normalizedColor, tempMin, tempMax, 1,
                                 XTOUCH_MATERIAL_SOURCE_REMOTE) >= 0)
        {
            added++;
        }
    }

    return added;
}

// True when the id is one the printer knows: two letters of the maker, the
// letters of the material and two numbers, like "GFL99".
inline bool xtouch_cloud_is_catalogue_id(const char *id)
{
    if (id == NULL)
    {
        return false;
    }

    size_t length = strlen(id);
    if (length < 5 || length > 6)
    {
        return false;
    }

    if (id[0] != 'G' || id[1] != 'F')
    {
        return false;
    }

    for (size_t i = 0; i < length; i++)
    {
        char c = id[i];
        bool letter = (c >= 'A' && c <= 'Z');
        bool number = (c >= '0' && c <= '9');
        if (!letter && !number)
        {
            return false;
        }
    }

    return true;
}

// Reads the presets of the account into the material library. The presets are
// the filaments the user made a profile of in the slicer; they carry the
// temperatures of the filament, which the inventory does not.
//
// Returns the number of presets added.
inline int xtouch_cloud_parse_presets(const char *json, size_t len)
{
    if (json == NULL || len == 0)
    {
        return 0;
    }

    DynamicJsonDocument doc(8192);

    DynamicJsonDocument filter(512);
    filter["print"]["filament"]["private"][0]["filament_id"] = true;
    filter["print"]["filament"]["private"][0]["filament_type"] = true;
    filter["print"]["filament"]["private"][0]["filament_vendor"] = true;
    filter["print"]["filament"]["private"][0]["name"] = true;
    filter["print"]["filament"]["private"][0]["nozzle_temperature"][0] = true;
    filter["print"]["filament"]["private"][0]["nozzle_temperature"][1] = true;

    if (deserializeJson(doc, json, DeserializationOption::Filter(filter)) != DeserializationError::Ok)
    {
        return 0;
    }

    JsonArray presets = doc["print"]["filament"]["private"].as<JsonArray>();
    if (presets.isNull())
    {
        return 0;
    }

    int added = 0;

    for (JsonObject preset : presets)
    {
        const char *type = xtouch_cloud_text(preset["filament_type"]);
        if (type[0] == '\0')
        {
            continue;
        }

        const char *id = xtouch_cloud_text(preset["filament_id"]);

        const XTouchMaterial *generic = xtouch_materials_generic_for_type(type);

        // A preset of the user carries an id of its own, which the printer
        // does not know. The generic id of the material is used instead, so
        // the slot can be given the material the printer understands.
        const char *useId = id;
        if (!xtouch_cloud_is_catalogue_id(useId))
        {
            useId = (generic != nullptr) ? generic->id : "";
        }
        if (useId[0] == '\0')
        {
            continue;
        }

        // The name of a preset ends with the printer it was made for:
        // "PLA Basic @Bambu Lab X1 Carbon 0.4 nozzle".
        const char *fullName = xtouch_cloud_text(preset["name"]);
        char plainName[64];
        xtouch_cloud_copy(plainName, sizeof(plainName), fullName);
        char *at = strchr(plainName, '@');
        if (at != nullptr)
        {
            *at = '\0';
            while (plainName[0] != '\0' && plainName[strlen(plainName) - 1] == ' ')
            {
                plainName[strlen(plainName) - 1] = '\0';
            }
        }

        char name[XTOUCH_MATERIAL_NAME_MAX];
        xtouch_cloud_material_name(xtouch_cloud_text(preset["filament_vendor"]), type, plainName,
                                   name, sizeof(name));

        int tempMin = generic != nullptr ? generic->temp_min : 190;
        int tempMax = generic != nullptr ? generic->temp_max : 240;

        JsonArray temperatures = preset["nozzle_temperature"].as<JsonArray>();
        if (!temperatures.isNull() && temperatures.size() >= 2)
        {
            int min = temperatures[0] | 0;
            int max = temperatures[1] | 0;
            if (min > 0 && max >= min)
            {
                tempMin = min;
                tempMax = max;
            }
        }

        char color[XTOUCH_MATERIAL_COLOR_MAX];
        xtouch_materials_normalize_color("", color, sizeof(color));

        // A filament that is already in the library keeps its color and its
        // stock; the preset only knows the temperatures.
        if (xtouch_materials_find_index_by_id(useId) >= 0)
        {
            if (xtouch_materials_update_temps(useId, tempMin, tempMax))
            {
                added++;
            }
            continue;
        }

        if (xtouch_materials_add(useId, type, name, color, tempMin, tempMax, 0,
                                 XTOUCH_MATERIAL_SOURCE_REMOTE) >= 0)
        {
            added++;
        }
    }

    return added;
}

#endif
