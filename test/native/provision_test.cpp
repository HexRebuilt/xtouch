// Native test for the provisioning portal's form handling.
//
// The portal is the only way a device without a configuration gets on the
// network, so the decoding of what the browser sends and the configuration
// document it produces are checked here on the host.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include <ArduinoJson.h>

#include "xtouch/provision_form.hpp"

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition)
    {
        failures++;
        printf("  FAIL  %s\n", what);
    }
}

static void checkString(const char *actual, const char *expected, const char *what)
{
    checks++;
    if (actual == NULL || strcmp(actual, expected) != 0)
    {
        failures++;
        printf("  FAIL  %s (got \"%s\", expected \"%s\")\n", what, actual ? actual : "(null)", expected);
    }
}

static void test_url_decode(void)
{
    char out[64];

    check(xtouch_form_url_decode("plain", 5, out, sizeof(out)) == 5, "plain value keeps its length");
    checkString(out, "plain", "plain value is kept");

    check(xtouch_form_url_decode("a+b", 3, out, sizeof(out)) == 3, "'+' becomes a space");
    checkString(out, "a b", "'+' becomes a space");

    check(xtouch_form_url_decode("a%20b", 5, out, sizeof(out)) == 3, "%20 is one character");
    checkString(out, "a b", "%20 is a space");

    check(xtouch_form_url_decode("%41%42", 6, out, sizeof(out)) == 2, "two escapes");
    checkString(out, "AB", "hex escapes are decoded");

    check(xtouch_form_url_decode("a%2", 3, out, sizeof(out)) == 3, "a broken escape is kept");
    checkString(out, "a%2", "a broken escape is kept as it is");

    check(xtouch_form_url_decode("a%zz", 4, out, sizeof(out)) == 4, "an invalid escape is kept");
    checkString(out, "a%zz", "an invalid escape is kept as it is");

    // A value that does not fit is cut, but it stays null terminated.
    check(xtouch_form_url_decode("abcdefgh", 8, out, 4) == 3, "a long value is cut");
    checkString(out, "abc", "a long value is cut and null terminated");
}

static void test_form_get(void)
{
    const char *body = "ssid=MyNet&pwd=secret%21&host=192.168.1.10&accessCode=12345678&serial=01S00C342600288&model=P1P";
    char out[64];

    check(xtouch_form_get(body, strlen(body), "ssid", out, sizeof(out)), "the ssid is found");
    checkString(out, "MyNet", "the ssid is read");

    check(xtouch_form_get(body, strlen(body), "pwd", out, sizeof(out)), "the password is found");
    checkString(out, "secret!", "the password is decoded");

    check(xtouch_form_get(body, strlen(body), "accessCode", out, sizeof(out)), "the access code is found");
    checkString(out, "12345678", "the access code is read");

    check(!xtouch_form_get(body, strlen(body), "missing", out, sizeof(out)), "a missing key is reported");

    // A key must match completely: "ssid" is not found in "ssid2=...".
    const char *prefix = "ssid2=Other&pwd=x";
    check(!xtouch_form_get(prefix, strlen(prefix), "ssid", out, sizeof(out)), "a key is not a prefix of another key");
    check(xtouch_form_get(prefix, strlen(prefix), "ssid2", out, sizeof(out)), "the longer key is found");

    // An empty value is a value.
    const char *empty = "ssid=&pwd=x";
    check(xtouch_form_get(empty, strlen(empty), "ssid", out, sizeof(out)), "an empty value is found");
    checkString(out, "", "an empty value is empty");

    // A value may contain an '='.
    const char *equals = "pwd=a=b=c";
    check(xtouch_form_get(equals, strlen(equals), "pwd", out, sizeof(out)), "a value with '=' is found");
    checkString(out, "a=b=c", "a value with '=' keeps the rest");

    // The first occurrence wins, like every browser and server does.
    const char *twice = "ssid=First&ssid=Second";
    check(xtouch_form_get(twice, strlen(twice), "ssid", out, sizeof(out)), "a repeated key is found");
    checkString(out, "First", "the first occurrence of a key wins");

    // A value that does not fit is refused instead of being cut silently.
    char small[4];
    check(!xtouch_form_get(body, strlen(body), "serial", small, sizeof(small)), "a value that does not fit is refused");
}

static void test_build_config(void)
{
    DynamicJsonDocument doc(1024);
    xtouch_form_build_config("MyNet", "secret", "192.168.1.10", "12345678", "01S00C342600288", "P1P",
                            "https://example.org/xtouch/ota.json", doc);

    checkString(doc["ssid"].as<const char *>(), "MyNet", "the network is in the document");
    checkString(doc["pwd"].as<const char *>(), "secret", "the password is in the document");
    checkString(doc["mqtt"]["host"].as<const char *>(), "192.168.1.10", "the printer host is in the document");
    checkString(doc["mqtt"]["accessCode"].as<const char *>(), "12345678", "the access code is in the document");
    checkString(doc["mqtt"]["serialNumber"].as<const char *>(), "01S00C342600288", "the serial number is in the document");
    checkString(doc["mqtt"]["printerModel"].as<const char *>(), "P1P", "the printer model is in the document");
    check(doc["timeout"].as<int>() > 0, "the document carries a connection timeout");
    checkString(doc["otaUrl"].as<const char *>(), "https://example.org/xtouch/ota.json",
                "the place of the updates is in the document");

    // Without a place of its own the device keeps the place it knows, so
    // the document does not carry an empty one.
    DynamicJsonDocument plain(1024);
    xtouch_form_build_config("MyNet", "secret", NULL, NULL, NULL, NULL, "", plain);

    check(!plain.containsKey("otaUrl"),
          "an empty place of the updates is left out of the document");
}

static void test_read_config(void)
{
    DynamicJsonDocument doc(1024);
    xtouch_form_build_config("MyNet", "secret", "192.168.1.10", "12345678", "01S00C342600288", "P1P",
                            "https://example.org/xtouch/ota.json", doc);

    char ssid[32], password[32], host[32], accessCode[16], serial[32], model[32], otaUrl[64];
    memset(ssid, 0, sizeof(ssid));
    memset(password, 0, sizeof(password));
    memset(host, 0, sizeof(host));
    memset(accessCode, 0, sizeof(accessCode));
    memset(serial, 0, sizeof(serial));
    memset(model, 0, sizeof(model));
    memset(otaUrl, 0, sizeof(otaUrl));

    check(xtouch_form_read_config(doc, ssid, sizeof(ssid), password, sizeof(password), host, sizeof(host),
                                  accessCode, sizeof(accessCode), serial, sizeof(serial), model, sizeof(model),
                                  otaUrl, sizeof(otaUrl)),
          "a complete document is read");
    checkString(ssid, "MyNet", "the network survives the round trip");
    checkString(password, "secret", "the password survives the round trip");
    checkString(host, "192.168.1.10", "the printer host survives the round trip");
    checkString(accessCode, "12345678", "the access code survives the round trip");
    checkString(serial, "01S00C342600288", "the serial number survives the round trip");
    checkString(model, "P1P", "the printer model survives the round trip");
    checkString(otaUrl, "https://example.org/xtouch/ota.json",
                "the place of the updates survives the round trip");

    // A document without a network is not a configuration.
    DynamicJsonDocument empty(512);
    check(!xtouch_form_read_config(empty, ssid, sizeof(ssid), password, sizeof(password), host, sizeof(host),
                                   accessCode, sizeof(accessCode), serial, sizeof(serial), model, sizeof(model),
                                  otaUrl, sizeof(otaUrl)),
          "a document without a network is refused");

    // A value that is too long is cut, not copied over the end.
    DynamicJsonDocument longDoc(1024);
    longDoc["ssid"] = "0123456789012345678901234567890123456789";
    longDoc["pwd"] = "x";
    char smallSsid[8];
    char smallPassword[8];
    memset(smallSsid, 0, sizeof(smallSsid));
    memset(smallPassword, 0, sizeof(smallPassword));
    check(xtouch_form_read_config(longDoc, smallSsid, sizeof(smallSsid), smallPassword, sizeof(smallPassword), host,
                                  sizeof(host), accessCode, sizeof(accessCode), serial, sizeof(serial), model, sizeof(model),
                                  otaUrl, sizeof(otaUrl)),
          "a document with a long network is read");
    check(strlen(smallSsid) == sizeof(smallSsid) - 1, "a long network is cut to the size of the field");
    checkString(smallSsid, "0123456", "the cut network keeps its first characters");
}

int main(void)
{
    printf("provision form\n");
    test_url_decode();
    test_form_get();
    test_build_config();
    test_read_config();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
