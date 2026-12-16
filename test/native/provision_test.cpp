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

// The fields of a form that is filled in.
static XTouchFormFields filled_fields(void)
{
    XTouchFormFields fields;
    memset(&fields, 0, sizeof(fields));

    strcpy(fields.ssid, "MyNet");
    strcpy(fields.password, "secret");
    strcpy(fields.host, "192.168.1.10");
    strcpy(fields.accessCode, "12345678");
    strcpy(fields.serial, "01S00C342600288");
    strcpy(fields.model, "P1P");
    strcpy(fields.otaUrl, "https://example.org/xtouch/ota.json");
    strcpy(fields.cloudRegion, "china");
    strcpy(fields.cloudEmail, "user@example.org");
    strcpy(fields.cloudPassword, "the secret");

    return fields;
}

static void test_build_config(void)
{
    DynamicJsonDocument doc(2048);
    XTouchFormFields fields = filled_fields();
    xtouch_form_build_config(fields, doc);

    checkString(doc["ssid"].as<const char *>(), "MyNet", "the network is in the document");
    checkString(doc["pwd"].as<const char *>(), "secret", "the password is in the document");
    checkString(doc["mqtt"]["host"].as<const char *>(), "192.168.1.10", "the printer host is in the document");
    checkString(doc["mqtt"]["accessCode"].as<const char *>(), "12345678", "the access code is in the document");
    checkString(doc["mqtt"]["serialNumber"].as<const char *>(), "01S00C342600288", "the serial number is in the document");
    checkString(doc["mqtt"]["printerModel"].as<const char *>(), "P1P", "the printer model is in the document");
    check(doc["timeout"].as<int>() > 0, "the document carries a connection timeout");
    checkString(doc["otaUrl"].as<const char *>(), "https://example.org/xtouch/ota.json",
                "the place of the updates is in the document");
    checkString(doc["cloud"]["region"].as<const char *>(), "china", "the region is in the document");
    checkString(doc["cloud"]["email"].as<const char *>(), "user@example.org", "the account is in the document");
    checkString(doc["cloud"]["password"].as<const char *>(), "the secret", "the password of the account is in the document");

    // Without a place of its own the device keeps the place it knows, so
    // the document does not carry an empty one.
    DynamicJsonDocument plain(1024);
    XTouchFormFields empty = filled_fields();
    empty.otaUrl[0] = '\0';
    empty.host[0] = '\0';
    empty.accessCode[0] = '\0';
    empty.serial[0] = '\0';
    empty.model[0] = '\0';
    empty.cloudRegion[0] = '\0';
    empty.cloudEmail[0] = '\0';
    empty.cloudPassword[0] = '\0';
    xtouch_form_build_config(empty, plain);

    check(!plain.containsKey("otaUrl"),
          "an empty place of the updates is left out of the document");
    check(!plain.containsKey("cloud"),
          "an empty account of the cloud is left out of the document");
    check(!plain["mqtt"].containsKey("host"),
          "an empty printer is left out of the document");

    // An empty password keeps the password the device knows, so the user
    // does not have to type it again to change something else.
    DynamicJsonDocument kept(1024);
    kept["pwd"] = "the old password";
    XTouchFormFields noPassword = filled_fields();
    noPassword.password[0] = '\0';
    xtouch_form_build_config(noPassword, kept);
    checkString(kept["pwd"].as<const char *>(), "the old password",
                "an empty password keeps the password the device knows");

    // The save of the page of the setup must not throw anything away.
    //
    // The device reads its configuration, changes the fields the user gave
    // and writes it back. Everything the user did not touch has to be as it
    // was: the serial of the printer, the name of it and the account of the
    // cloud are not in the form of the page, so a save that throws them away
    // makes the device forget the printer it was watching.
    DynamicJsonDocument saved(2048);
    saved["ssid"] = "MyNet";
    saved["mqtt"]["host"] = "192.168.1.10";
    saved["mqtt"]["accessCode"] = "12345678";
    saved["mqtt"]["serialNumber"] = "01S00C342600288";
    saved["mqtt"]["printerModel"] = "P1P";
    saved["mqtt"]["printerName"] = "Hex P1S";
    saved["cloud"]["region"] = "china";
    saved["cloud"]["email"] = "user@example.org";

    XTouchFormFields change = filled_fields();
    strcpy(change.host, "192.168.1.20");
    xtouch_form_build_config(change, saved);

    checkString(saved["mqtt"]["host"].as<const char *>(), "192.168.1.20",
                "the new address of the printer is in the document");
    checkString(saved["mqtt"]["serialNumber"].as<const char *>(), "01S00C342600288",
                "the serial of the printer survives a save");
    checkString(saved["mqtt"]["printerModel"].as<const char *>(), "P1P",
                "the model of the printer survives a save");
    checkString(saved["mqtt"]["printerName"].as<const char *>(), "Hex P1S",
                "the name of the printer survives a save");
    checkString(saved["mqtt"]["accessCode"].as<const char *>(), "12345678",
                "the code of the printer survives a save");
    checkString(saved["cloud"]["region"].as<const char *>(), "china",
                "the region of the cloud survives a save");
    checkString(saved["cloud"]["email"].as<const char *>(), "user@example.org",
                "the account of the cloud survives a save");
}

static void test_read_config(void)
{
    DynamicJsonDocument doc(2048);
    XTouchFormFields written = filled_fields();
    xtouch_form_build_config(written, doc);

    XTouchFormFields fields;
    memset(&fields, 0, sizeof(fields));

    check(xtouch_form_read_config(doc, fields), "a complete document is read");
    checkString(fields.ssid, "MyNet", "the network survives the round trip");
    checkString(fields.password, "secret", "the password survives the round trip");
    checkString(fields.host, "192.168.1.10", "the printer host survives the round trip");
    checkString(fields.accessCode, "12345678", "the access code survives the round trip");
    checkString(fields.serial, "01S00C342600288", "the serial number survives the round trip");
    checkString(fields.model, "P1P", "the printer model survives the round trip");
    checkString(fields.otaUrl, "https://example.org/xtouch/ota.json",
                "the place of the updates survives the round trip");
    checkString(fields.cloudRegion, "china", "the region survives the round trip");
    checkString(fields.cloudEmail, "user@example.org", "the account survives the round trip");
    checkString(fields.cloudPassword, "the secret", "the password of the account survives the round trip");

    // A document without a network is not a configuration.
    DynamicJsonDocument empty(512);
    XTouchFormFields nothing;
    memset(&nothing, 0, sizeof(nothing));
    check(!xtouch_form_read_config(empty, nothing),
          "a document without a network is refused");

    // A value that is too long is cut, not copied over the end.
    DynamicJsonDocument longDoc(1024);
    longDoc["ssid"] = "0123456789012345678901234567890123456789012345678901234567890123456789";
    longDoc["pwd"] = "x";
    XTouchFormFields fields2;
    memset(&fields2, 0, sizeof(fields2));
    check(xtouch_form_read_config(longDoc, fields2),
          "a document with a long network is read");
    check(strlen(fields2.ssid) == XTOUCH_FORM_SSID_MAX - 1, "a long network is cut to the size of the field");
    checkString(fields2.ssid, "012345678901234567890123456789012345678901234567890123456789012",
                "the cut network keeps its first characters");
}

// The source of the status is the one thing that a save must not change by
// accident.
//
// The page shows the source that the device is using now, and a browser sends
// the radio that is chosen. A browser that sends nothing — a page that was
// made by an older version of the page, a program that asks the page of the
// device — must not turn the device into another source: an empty field is
// what the device knows.
//
// The source that was written here without this rule was the printer itself,
// because a name that is not known is the printer: a browser that sent no
// radio at all turned a device that was reading the status of BambuBuddy into
// a device that talks to the printer, and the status of the printer stopped
// coming without anybody asking for it.
static void test_build_settings(void)
{
    DynamicJsonDocument doc(1024);
    doc[XTOUCH_FORM_DATA_SOURCE] = XTOUCH_DATASOURCE_BAMBUDDY_REST;

    XTouchFormFields empty;
    memset(&empty, 0, sizeof(empty));

    xtouch_form_build_settings(empty, doc);

    check(doc[XTOUCH_FORM_DATA_SOURCE].as<int>() == XTOUCH_DATASOURCE_BAMBUDDY_REST,
          "an empty source keeps the source the device knows");

    // A source that is chosen is taken.
    XTouchFormFields chosen;
    memset(&chosen, 0, sizeof(chosen));
    strcpy(chosen.dataSource, XTOUCH_SOURCE_HA_MQTT);

    xtouch_form_build_settings(chosen, doc);

    check(doc[XTOUCH_FORM_DATA_SOURCE].as<int>() == XTOUCH_DATASOURCE_HA_MQTT,
          "the source that is chosen is taken");

    // The address of the instance is kept when the field is empty.
    DynamicJsonDocument withUrl(1024);
    withUrl[XTOUCH_FORM_BAMBUDDY_URL] = "https://bambuddy.example.org";

    xtouch_form_build_settings(empty, withUrl);

    checkString(withUrl[XTOUCH_FORM_BAMBUDDY_URL].as<const char *>(),
                "https://bambuddy.example.org",
                "an empty address keeps the address the device knows");
}

// The page shows the device that is running.
//
// The page of the setup was built from the **files** of the settings, and the
// device runs on the settings that are in its **memory**. The two can be
// apart, and a page that shows an old file is a page that lies: the user
// pressed SAVE, and the page wrote the source that was shown over the source
// that was working — and the status of the printer stopped coming without
// anybody touching the printer.
//
// The test says that every field of the page is the one the device is using
// now, and that the secrets are not in the page at all.
static void test_the_page_shows_the_device_that_is_running(void)
{
    XTouchConfig config;

    memset(&config, 0, sizeof(config));

    strcpy(config.xTouchHost, "192.168.0.75");
    strcpy(config.xTouchAccessCode, "12345678");
    strcpy(config.xTouchSerialNumber, "01P00A380200138");
    strcpy(config.xTouchPrinterModel, "P1S");
    strcpy(config.xTouchOtaUrl, "https://ota.example.org");
    strcpy(config.xTouchCloudRegion, "world");
    strcpy(config.xTouchCloudEmail, "user@example.org");
    strcpy(config.xTouchCloudPassword, "the-password-of-the-cloud");
    config.xTouchDataSource = XTOUCH_DATASOURCE_BAMBUDDY_REST;
    strcpy(config.xTouchBambuddyUrl, "https://bambuddy.example.org");
    strcpy(config.xTouchBambuddyApiKey, "the-key-of-the-instance");
    strcpy(config.xTouchBrokerHost, "broker.example.org");
    config.xTouchBrokerPort = 8883;
    strcpy(config.xTouchBrokerUser, "the-user");
    strcpy(config.xTouchBrokerPassword, "the-password-of-the-broker");
    strcpy(config.xTouchTopicPrefix, "device/01P00A380200138");
    strcpy(config.xTouchRemoteSerial, "01P00A380200139");
    strcpy(config.xTouchStatusTopic, "home/assistant/status");

    XTouchFormFields fields;

    memset(&fields, 0, sizeof(fields));

    xtouch_form_from_config(fields, config);

    checkString(fields.host, "192.168.0.75", "the page shows the address the device is using");
    checkString(fields.accessCode, "12345678", "the page shows the code the device is using");
    checkString(fields.serial, "01P00A380200138", "the page shows the serial the device is using");
    checkString(fields.model, "P1S", "the page shows the model the device is using");
    checkString(fields.otaUrl, "https://ota.example.org", "the page shows the place of the updates");
    checkString(fields.cloudRegion, "world", "the page shows the region of the account");
    checkString(fields.cloudEmail, "user@example.org", "the page shows the account of the cloud");

    checkString(fields.dataSource, XTOUCH_SOURCE_BAMBUDDY_REST,
                "the page shows the source of the status the device is using");
    checkString(fields.bambuddyUrl, "https://bambuddy.example.org",
                "the page shows the address of the instance the device is using");
    checkString(fields.brokerHost, "broker.example.org",
                "the page shows the broker the device is using");
    checkString(fields.brokerPort, "8883", "the page shows the door of the broker");
    checkString(fields.brokerUser, "the-user", "the page shows the user of the broker");
    checkString(fields.topicPrefix, "device/01P00A380200138",
                "the page shows the prefix of the topics the device is using");
    checkString(fields.remoteSerial, "01P00A380200139",
                "the page shows the serial of the printer as the source names it");
    checkString(fields.statusTopic, "home/assistant/status",
                "the page shows the topic of the status the device is using");

    // The secrets are not in the page: they are in the store of the secrets,
    // and the field of the page is empty. An empty field keeps the secret
    // the device knows.
    check(fields.password[0] == '\0', "the password of the network is not in the page");
    check(fields.cloudPassword[0] == '\0', "the password of the cloud is not in the page");
    check(fields.bambuddyKey[0] == '\0', "the key of the instance is not in the page");
    check(fields.brokerPassword[0] == '\0', "the password of the broker is not in the page");

    // The source of the status is the name of the source and not its number:
    // the page shows the radio of the source that is in use.
    config.xTouchDataSource = XTOUCH_DATASOURCE_HA_MQTT;

    xtouch_form_from_config(fields, config);

    checkString(fields.dataSource, XTOUCH_SOURCE_HA_MQTT,
                "the page shows the source of the status that is in use");
}

int main(void)
{
    test_url_decode();
    test_form_get();
    test_build_config();
    test_read_config();
    test_build_settings();
    test_the_page_shows_the_device_that_is_running();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
