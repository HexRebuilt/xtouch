// Native test for the Bambu Cloud.
//
// The cloud is the part of the firmware that is hardest to check on the
// device: a wrong field of the answer of the cloud means a device that is
// paired with nothing, or a slot that is given the wrong filament. The
// reading of the answers is therefore compiled for the host and fed with the
// answers the cloud really gives.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include <ArduinoJson.h>

#include "xtouch/cloud.h"
#include "xtouch/cloud_core.hpp"
#include "xtouch/materials.h"

static int checks = 0;
static int failures = 0;

static void check(bool condition, const char *what)
{
    checks++;

    if (!condition)
    {
        failures++;
        printf("  FAIL  %s\n", what);
    }
}

static void checkText(const char *value, const char *expected, const char *what)
{
    checks++;

    if (value == NULL || strcmp(value, expected) != 0)
    {
        failures++;
        printf("  FAIL  %s (got \"%s\", wanted \"%s\")\n", what,
               value != NULL ? value : "(null)", expected);
    }
}

// ---------------------------------------------------------------------------
// the places of the cloud

static void test_the_region()
{
    printf("the places of the cloud\n");

    check(xtouch_cloud_region(NULL) == XTOUCH_CLOUD_REGION_WORLD, "no region is the world");
    check(xtouch_cloud_region("") == XTOUCH_CLOUD_REGION_WORLD, "an empty region is the world");
    check(xtouch_cloud_region("world") == XTOUCH_CLOUD_REGION_WORLD, "the world is the world");
    check(xtouch_cloud_region("China") == XTOUCH_CLOUD_REGION_CHINA, "China is China");
    check(xtouch_cloud_region("china") == XTOUCH_CLOUD_REGION_CHINA, "china is China");
    check(xtouch_cloud_region("CN") == XTOUCH_CLOUD_REGION_CHINA, "CN is China");
    check(xtouch_cloud_region("Chinatown") == XTOUCH_CLOUD_REGION_WORLD,
          "a place that starts with China is not China");

    checkText(xtouch_cloud_api_base(XTOUCH_CLOUD_REGION_WORLD), "https://api.bambulab.com",
              "the address of the world");
    checkText(xtouch_cloud_api_base(XTOUCH_CLOUD_REGION_CHINA), "https://api.bambulab.cn",
              "the address of China");
    checkText(xtouch_cloud_mqtt_host(XTOUCH_CLOUD_REGION_WORLD), "us.mqtt.bambulab.com",
              "the place of the messages of the world");
    checkText(xtouch_cloud_mqtt_host(XTOUCH_CLOUD_REGION_CHINA), "cn.mqtt.bambulab.com",
              "the place of the messages of China");

    check(strstr(xtouch_cloud_login_url(XTOUCH_CLOUD_REGION_WORLD), "/v1/user-service/user/login") != NULL,
          "the place of the login");
    check(strstr(xtouch_cloud_devices_url(XTOUCH_CLOUD_REGION_WORLD), "/v1/iot-service/api/user/bind") != NULL,
          "the place of the printers");
    check(strstr(xtouch_cloud_filaments_url(XTOUCH_CLOUD_REGION_WORLD), "my/filament") != NULL,
          "the place of the filaments");
    check(strstr(xtouch_cloud_presets_url(XTOUCH_CLOUD_REGION_WORLD), "slicer/setting") != NULL,
          "the place of the presets");

    check(strstr(xtouch_cloud_login_url(XTOUCH_CLOUD_REGION_CHINA), "bambulab.cn") != NULL,
          "the login of China is in China");
    check(strstr(xtouch_cloud_devices_url(XTOUCH_CLOUD_REGION_CHINA), "bambulab.cn") != NULL,
          "the printers of China are in China");
}

// ---------------------------------------------------------------------------
// the token of the account

static void test_base64url()
{
    printf("the reading of the token\n");

    char out[64];

    check(xtouch_cloud_base64url_decode("SGVsbG8sIHdvcmxkIQ==", 20, out, sizeof(out)) == 13,
          "the length of the text that is read");
    checkText(out, "Hello, world!", "the text that is read");

    // The letters of the internet are two other letters in base64url.
    check(xtouch_cloud_base64url_decode("-__-", 4, out, sizeof(out)) == 3, "three bytes are read");
    check((unsigned char)out[0] == 0xFB && (unsigned char)out[1] == 0xFF &&
              (unsigned char)out[2] == 0xFE,
          "the letters of the internet are read as themselves");

    check(xtouch_cloud_base64url_decode("----", 4, out, sizeof(out)) == 3, "four letters are three bytes");
    check((unsigned char)out[0] == 0xFB && (unsigned char)out[1] == 0xEF &&
              (unsigned char)out[2] == 0xBE,
          "the bytes of the internet are read");

    // A space and a line break in the middle of the text are not letters.
    check(xtouch_cloud_base64url_decode("SGVs\nbG8", 8, out, sizeof(out)) == 5,
          "a line break is skipped");
    checkText(out, "Hello", "the text without the line break");

    check(xtouch_cloud_base64url_decode("not base64!", 11, out, sizeof(out)) == -1,
          "text that is not base64 is refused");
    check(xtouch_cloud_base64url_decode("SGVsbG8", 7, out, 4) == -1,
          "text that does not fit is refused");
    check(xtouch_cloud_base64url_decode(NULL, 0, out, sizeof(out)) == -1,
          "no text at all is refused");
}

static void test_the_name_of_the_user()
{
    printf("the name of the user\n");

    const char *token = "eyJhbGciOiJSUzI1NiIsInR5cCI6IkpXVCJ9."
                        "eyJ1c2VybmFtZSI6InVfMTIzNDU2NyIsImF1ZCI6ImJibCJ9."
                        "SIGNATURE";

    char name[64];
    check(xtouch_cloud_username_from_token(token, name, sizeof(name)), "the name is found");
    checkText(name, "u_1234567", "the name of the user");

    check(!xtouch_cloud_username_from_token("no points here", name, sizeof(name)),
          "a token that is not a token has no name");
    check(!xtouch_cloud_username_from_token("one.two", name, sizeof(name)),
          "a token of two parts has no name");
    check(!xtouch_cloud_username_from_token("one.two.three.four", name, sizeof(name)),
          "a token of four parts has no name");

    // A token whose name cannot be read.
    const char *broken = "eyJhbGciOiJSUzI1NiJ9.bm90IGpzb24.SIGNATURE";
    check(!xtouch_cloud_username_from_token(broken, name, sizeof(name)),
          "a token with a broken part has no name");
}

// ---------------------------------------------------------------------------
// the answers of the cloud

static void test_the_answer_of_the_login()
{
    printf("the answer of the login\n");

    char token[XTOUCH_CLOUD_TOKEN_MAX];

    const char *good = "{\"accessToken\":\"abc.def.ghi\",\"loginType\":\"password\"}";
    check(xtouch_cloud_parse_login(good, strlen(good), token, sizeof(token)) == XTOUCH_CLOUD_ERROR_NONE,
          "a good answer gives no error");
    checkText(token, "abc.def.ghi", "the token is read");

    const char *code = "{\"loginType\":\"verifyCode\"}";
    check(xtouch_cloud_parse_login(code, strlen(code), token, sizeof(token)) == XTOUCH_CLOUD_ERROR_CODE_NEEDED,
          "an account that wants a code says so");

    const char *tfa = "{\"loginType\":\"tfa\"}";
    check(xtouch_cloud_parse_login(tfa, strlen(tfa), token, sizeof(token)) == XTOUCH_CLOUD_ERROR_TFA_NEEDED,
          "an account that wants a second factor says so");

    const char *wrong = "{\"message\":\"Incorrect password\",\"code\":400}";
    check(xtouch_cloud_parse_login(wrong, strlen(wrong), token, sizeof(token)) ==
              XTOUCH_CLOUD_ERROR_WRONG_PASSWORD,
          "a wrong password says so");

    check(xtouch_cloud_parse_login("not json", 8, token, sizeof(token)) == XTOUCH_CLOUD_ERROR_REFUSED,
          "an answer that is not an answer is refused");
    check(xtouch_cloud_parse_login(NULL, 0, token, sizeof(token)) == XTOUCH_CLOUD_ERROR_REFUSED,
          "no answer at all is refused");
    check(token[0] == '\0', "the token is empty when the answer is bad");
}

static void test_the_printers()
{
    printf("the printers of the account\n");

    const char *answer =
        "{\"message\":\"success\",\"devices\":["
        "{\"dev_id\":\"01P00A123456789\",\"name\":\"The Black One\",\"online\":true,"
        "\"dev_model_name\":\"C12\",\"dev_product_name\":\"X1 Carbon\",\"dev_access_code\":\"12345678\"},"
        "{\"dev_id\":\"01P00B987654321\",\"name\":\"The White One\",\"online\":false,"
        "\"dev_product_name\":\"P1S\"}]}";

    XTouchCloudDevice devices[XTOUCH_CLOUD_DEVICE_MAX];
    memset(devices, 0, sizeof(devices));

    int count = xtouch_cloud_parse_devices(answer, strlen(answer), devices, XTOUCH_CLOUD_DEVICE_MAX);
    check(count == 2, "two printers are found");

    if (count == 2)
    {
        checkText(devices[0].id, "01P00A123456789", "the serial of the first printer");
        checkText(devices[0].name, "The Black One", "the name of the first printer");
        checkText(devices[0].model, "C12", "the model of the first printer");
        checkText(devices[0].accessCode, "12345678", "the code of the first printer");
        check(devices[0].online, "the first printer is online");

        checkText(devices[1].id, "01P00B987654321", "the serial of the second printer");
        checkText(devices[1].model, "P1S", "the model of the second printer falls back to the product");
        check(!devices[1].online, "the second printer is not online");
        checkText(devices[1].accessCode, "", "a printer without a code has none");
    }

    // A printer without a serial cannot be talked to.
    const char *broken =
        "{\"devices\":[{\"name\":\"Nameless\"},"
        "{\"dev_id\":\"01P00A123456789\",\"name\":\"Good One\"}]}";
    count = xtouch_cloud_parse_devices(broken, strlen(broken), devices, XTOUCH_CLOUD_DEVICE_MAX);
    check(count == 1, "a printer without a serial is left out");

    // More printers than the device can hold.
    const char *many =
        "{\"devices\":["
        "{\"dev_id\":\"1\"},{\"dev_id\":\"2\"},{\"dev_id\":\"3\"},{\"dev_id\":\"4\"},"
        "{\"dev_id\":\"5\"},{\"dev_id\":\"6\"},{\"dev_id\":\"7\"},{\"dev_id\":\"8\"},"
        "{\"dev_id\":\"9\"}]}";
    count = xtouch_cloud_parse_devices(many, strlen(many), devices, 4);
    check(count == 4, "the device holds as many printers as it was given");

    count = xtouch_cloud_parse_devices("{}", 2, devices, XTOUCH_CLOUD_DEVICE_MAX);
    check(count == 0, "an answer without printers has none");

    count = xtouch_cloud_parse_devices(NULL, 0, devices, XTOUCH_CLOUD_DEVICE_MAX);
    check(count == 0, "no answer at all has no printers");
}

// ---------------------------------------------------------------------------
// the filaments of the account

static void test_the_filaments()
{
    printf("the filaments of the account\n");

    xtouch_materials_init();

    const char *answer =
        "{\"hits\":["
        "{\"id\":1,\"filamentVendor\":\"Bambu Lab\",\"filamentType\":\"PLA\",\"filamentName\":\"PLA Basic\","
        "\"filamentId\":\"GFA00\",\"color\":\"#FFFFFFFF\",\"netWeight\":931},"
        "{\"id\":2,\"filamentVendor\":\"Fillamentum\",\"filamentType\":\"PETG\",\"filamentName\":\"PETG HF\","
        "\"filamentId\":\"GFG96\",\"colors\":[\"#00FF00FF\"],\"netWeight\":1000},"
        "{\"id\":3,\"filamentVendor\":\"No Type\",\"filamentName\":\"Nothing\"}]}";

    int added = xtouch_cloud_parse_filaments(answer, strlen(answer));
    check(added == 2, "the two filaments of the account are added");

    const XTouchMaterial *pla = xtouch_materials_find_by_id("GFA00");
    check(pla != NULL, "the filament of the account is in the library");
    if (pla != NULL)
    {
        checkText(pla->type, "PLA", "the material of the filament");
        checkText(pla->name, "Bambu Lab PLA PLA Basic", "the name of the filament");
        checkText(pla->color, "FFFFFFFF", "the color of the filament");
        check(pla->temp_min == 190 && pla->temp_max == 230,
              "the temperatures of the filament are those of the material");
        check(pla->stock == 1, "one spool of the filament is on the shelf");
        check(pla->source == XTOUCH_MATERIAL_SOURCE_REMOTE, "the filament comes from the cloud");
    }

    const XTouchMaterial *petg = xtouch_materials_find_by_id("GFG96");
    check(petg != NULL, "the second filament of the account is in the library");
    if (petg != NULL)
    {
        checkText(petg->color, "00FF00FF", "the color of the second filament");
    }

    // A filament without a material is of no use.
    check(xtouch_materials_find_by_id("") == NULL, "a filament without a material is not added");

    // A filament of a material the printer does not know falls back to the
    // generic id of the material.
    const char *unknown =
        "{\"hits\":[{\"filamentType\":\"PCTG\",\"filamentName\":\"PCTG\",\"filamentId\":\"\"}]}";
    added = xtouch_cloud_parse_filaments(unknown, strlen(unknown));
    check(added == 1, "a filament without an id is added with the id of the material");
    check(xtouch_materials_find_by_id("GFG97") != NULL,
          "the generic id of the material is used when the cloud gives none");
}

static void test_the_presets()
{
    printf("the presets of the account\n");

    xtouch_materials_init();

    const char *answer =
        "{\"print\":{\"filament\":{\"private\":["
        "{\"setting_id\":\"PFUS46\",\"name\":\"PLA Basic @Bambu Lab X1 Carbon 0.4 nozzle\","
        "\"filament_id\":\"GFA00\",\"filament_type\":\"PLA\",\"filament_vendor\":\"Bambu Lab\","
        "\"nozzle_temperature\":[200,250]},"
        "{\"setting_id\":\"PFUS47\",\"name\":\"My Own PETG @Bambu Lab X1C\","
        "\"filament_id\":\"Pc628b24\",\"filament_type\":\"PETG\",\"filament_vendor\":\"Mine\","
        "\"nozzle_temperature\":[230,260]}]}}}";

    int added = xtouch_cloud_parse_presets(answer, strlen(answer));
    check(added == 2, "the two presets of the account are added");

    const XTouchMaterial *pla = xtouch_materials_find_by_id("GFA00");
    check(pla != NULL, "the preset is in the library");
    if (pla != NULL)
    {
        checkText(pla->name, "Bambu Lab PLA PLA Basic", "the name of the preset has no printer in it");
        check(pla->temp_min == 200 && pla->temp_max == 250,
              "the temperatures of the preset are the ones of the user");
    }

    // A preset of the user carries an id the printer does not know, so the
    // generic id of the material is used.
    const XTouchMaterial *petg = xtouch_materials_find_by_id("GFG99");
    check(petg != NULL, "the preset with an id of its own is added with the id of the material");
    if (petg != NULL)
    {
        check(petg->temp_min == 230 && petg->temp_max == 260,
              "the temperatures of the preset are kept");
    }

    check(xtouch_cloud_is_catalogue_id("GFL99"), "GFL99 is an id of the catalogue");
    check(xtouch_cloud_is_catalogue_id("GFA00"), "GFA00 is an id of the catalogue");
    check(xtouch_cloud_is_catalogue_id("GFSA01"), "GFSA01 is an id of the catalogue");
    check(!xtouch_cloud_is_catalogue_id("Pc628b24"), "the id of a preset of the user is not one");
    check(!xtouch_cloud_is_catalogue_id("gfl99"), "an id in small letters is not one");
    check(!xtouch_cloud_is_catalogue_id(""), "no id is not one");
    check(!xtouch_cloud_is_catalogue_id(NULL), "no id at all is not one");
}

int main()
{
    printf("the Bambu Cloud\n");

    test_the_region();
    test_base64url();
    test_the_name_of_the_user();
    test_the_answer_of_the_login();
    test_the_printers();
    test_the_filaments();
    test_the_presets();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
