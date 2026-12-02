// Native test for the secrets of the device.
//
// The passwords of the device do not live in the files of the device: they
// live in the store of the secrets. The test has a store of its own, so it
// can see what the firmware does with the secrets: what leaves the file,
// what stays in the file when the store is broken, and what the device
// finds again at the next boot.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include <map>
#include <string>

#include <ArduinoJson.h>

#include "xtouch/secrets.h"

// The store of the test. It stands in for the NVS of the chip.
static std::map<std::string, std::string> secretStore;
static bool secretStoreBroken = false;

// The key of a secret of the test: the group and the name of it.
static std::string secretKey(const char *group, const char *name)
{
    return std::string(group != NULL ? group : "") + "/" + (name != NULL ? name : "");
}

bool xtouch_secret_store(const char *group, const char *name, const char *value)
{
    if (secretStoreBroken || group == NULL || name == NULL || name[0] == '\0')
    {
        return false;
    }

    if (value == NULL || value[0] == '\0')
    {
        secretStore.erase(secretKey(group, name));
        return true;
    }

    secretStore[secretKey(group, name)] = value;
    return true;
}

bool xtouch_secret_load(const char *group, const char *name, char *out, size_t outLen)
{
    if (secretStoreBroken || group == NULL || out == NULL || outLen == 0)
    {
        return false;
    }

    std::map<std::string, std::string>::const_iterator found = secretStore.find(secretKey(group, name));

    if (found == secretStore.end() || found->second.empty())
    {
        return false;
    }

    strncpy(out, found->second.c_str(), outLen - 1);
    out[outLen - 1] = '\0';
    return true;
}

void xtouch_secret_forget(const char *group, const char *name)
{
    if (group == NULL || name == NULL)
    {
        return;
    }

    secretStore.erase(secretKey(group, name));
}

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

// A configuration with the secrets of the device in it.
static DynamicJsonDocument configuration_with_secrets(void)
{
    DynamicJsonDocument doc(2048);
    doc["ssid"] = "MyNet";
    doc["pwd"] = "the password of the network";
    doc["mqtt"]["host"] = "192.168.1.10";
    doc["mqtt"]["accessCode"] = "12345678";
    doc["mqtt"]["serialNumber"] = "01S00C342600288";
    doc["cloud"]["region"] = "world";
    doc["cloud"]["email"] = "user@example.org";
    doc["cloud"]["password"] = "the password of the account";
    return doc;
}

static void test_the_secrets_leave_the_configuration(void)
{
    secretStore.clear();
    secretStoreBroken = false;

    DynamicJsonDocument doc = configuration_with_secrets();

    check(xtouch_secret_take_from_config(doc) == 3,
          "the three secrets of the configuration leave the document");

    check(!doc.containsKey("pwd"), "the password of the network is not in the document");
    check(!doc["mqtt"].containsKey("accessCode"), "the code of the printer is not in the document");
    check(!doc["cloud"].containsKey("password"), "the password of the account is not in the document");

    // The rest of the configuration stays as it was.
    checkString(doc["ssid"].as<const char *>(), "MyNet", "the network stays in the document");
    checkString(doc["mqtt"]["host"].as<const char *>(), "192.168.1.10", "the printer stays in the document");
    checkString(doc["cloud"]["email"].as<const char *>(), "user@example.org", "the account stays in the document");

    // The secrets are in the store now.
    char value[64];
    check(xtouch_secret_load(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_WIFI_PASSWORD, value, sizeof(value)), "the store knows the password of the network");
    checkString(value, "the password of the network", "the password of the network is kept");
    check(xtouch_secret_load(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_ACCESS_CODE, value, sizeof(value)), "the store knows the code of the printer");
    checkString(value, "12345678", "the code of the printer is kept");
    check(xtouch_secret_load(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_CLOUD_PASSWORD, value, sizeof(value)), "the store knows the password of the account");
    checkString(value, "the password of the account", "the password of the account is kept");
}

static void test_a_broken_store_keeps_the_secrets_in_the_file(void)
{
    secretStore.clear();
    secretStoreBroken = true;

    DynamicJsonDocument doc = configuration_with_secrets();

    check(xtouch_secret_take_from_config(doc) == 0,
          "no secret leaves the document when the store is broken");

    // The device has to reach its printer, so the secrets stay in the file.
    checkString(doc["pwd"].as<const char *>(), "the password of the network",
                "the password of the network stays in the document");
    checkString(doc["mqtt"]["accessCode"].as<const char *>(), "12345678",
                "the code of the printer stays in the document");
    checkString(doc["cloud"]["password"].as<const char *>(), "the password of the account",
                "the password of the account stays in the document");

    secretStoreBroken = false;
}

static void test_an_older_device_moves_its_secrets(void)
{
    secretStore.clear();
    secretStoreBroken = false;

    // The device was set up with an older firmware: its secrets are in the
    // file and the store does not know them.
    DynamicJsonDocument doc = configuration_with_secrets();

    check(xtouch_secret_migrate_config(doc) == 3,
          "the secrets of an older device move to the store");

    check(!doc.containsKey("pwd"), "the password of the network leaves the document");
    check(!doc["mqtt"].containsKey("accessCode"), "the code of the printer leaves the document");
    check(!doc["cloud"].containsKey("password"), "the password of the account leaves the document");

    char value[64];
    check(xtouch_secret_load(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_WIFI_PASSWORD, value, sizeof(value)), "the store knows the password of the network");
    checkString(value, "the password of the network", "the password of the network is kept");
}

static void test_the_store_is_the_newer_of_the_two(void)
{
    secretStore.clear();
    secretStoreBroken = false;

    // The store knows a password of its own: the file carries an older one.
    secretStore[secretKey(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_WIFI_PASSWORD)] = "the newer password";

    DynamicJsonDocument doc(1024);
    doc["pwd"] = "the older password";

    check(xtouch_secret_migrate_config(doc) == 1, "the older password leaves the document");
    check(!doc.containsKey("pwd"), "the older password is not in the document any more");

    char value[64];
    check(xtouch_secret_load(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_WIFI_PASSWORD, value, sizeof(value)), "the store knows the password");
    checkString(value, "the newer password", "the newer password of the store is kept");
}

static void test_the_device_finds_its_secrets_again(void)
{
    secretStore.clear();
    secretStoreBroken = false;

    DynamicJsonDocument doc = configuration_with_secrets();
    xtouch_secret_take_from_config(doc);

    // The file of the device has no secrets in it any more: this is the
    // document the device reads at the next boot.
    DynamicJsonDocument empty(1024);
    empty["ssid"] = "MyNet";

    XTouchFormFields fields;
    memset(&fields, 0, sizeof(fields));

    xtouch_secret_give_to_fields(fields);

    checkString(fields.password, "the password of the network", "the device finds the password of the network");
    checkString(fields.accessCode, "12345678", "the device finds the code of the printer");
    checkString(fields.cloudPassword, "the password of the account", "the device finds the password of the account");

    // The parts of the firmware that read the document find them as well.
    xtouch_secret_give_to_document(empty);
    checkString(empty["pwd"].as<const char *>(), "the password of the network",
                "the document of the configuration carries the password of the network");
    checkString(empty["mqtt"]["accessCode"].as<const char *>(), "12345678",
                "the document of the configuration carries the code of the printer");
    checkString(empty["cloud"]["password"].as<const char *>(), "the password of the account",
                "the document of the configuration carries the password of the account");
}

static void test_the_settings(void)
{
    secretStore.clear();
    secretStoreBroken = false;

    DynamicJsonDocument doc(1024);
    doc["backlight"] = 128;

    // The key of Bambuddy goes into the store and not into the file.
    xtouch_secret_put_in_settings(doc, XTOUCH_SECRET_BAMBU_KEY, "the key of Bambuddy");

    check(!doc.containsKey(XTOUCH_SECRET_BAMBU_KEY), "the key of Bambuddy is not in the document");

    char value[64];
    check(xtouch_secret_load(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_BAMBU_KEY, value, sizeof(value)), "the store knows the key of Bambuddy");
    checkString(value, "the key of Bambuddy", "the key of Bambuddy is kept");

    // The device finds it again at the next boot.
    char bambuddyKey[64] = "";
    char brokerPassword[32] = "";
    xtouch_secret_give_to_settings(bambuddyKey, sizeof(bambuddyKey), brokerPassword, sizeof(brokerPassword));
    checkString(bambuddyKey, "the key of Bambuddy", "the device finds the key of Bambuddy");

    // A store that is broken keeps the secret in the file.
    secretStoreBroken = true;
    xtouch_secret_put_in_settings(doc, XTOUCH_SECRET_BAMBU_KEY, "the key of Bambuddy");
    checkString(doc[XTOUCH_SECRET_BAMBU_KEY].as<const char *>(), "the key of Bambuddy",
                "the key of Bambuddy stays in the document when the store is broken");
    secretStoreBroken = false;

    // A secret the user takes away is forgotten by the store as well.
    xtouch_secret_put_in_settings(doc, XTOUCH_SECRET_BAMBU_KEY, "");
    check(!doc.containsKey(XTOUCH_SECRET_BAMBU_KEY), "the key of Bambuddy is not in the document");
    check(!xtouch_secret_load(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_BAMBU_KEY, value, sizeof(value)), "the store forgets the key of Bambuddy");
}

static void test_an_older_device_moves_its_settings(void)
{
    secretStore.clear();
    secretStoreBroken = false;

    DynamicJsonDocument doc(1024);
    doc["bambuddyKey"] = "the key of Bambuddy";
    doc["brokerPassword"] = "the password of the broker";

    check(xtouch_secret_migrate_settings(doc) == 2, "the secrets of the settings move to the store");
    check(!doc.containsKey(XTOUCH_SECRET_BAMBU_KEY), "the key of Bambuddy leaves the document");
    check(!doc.containsKey(XTOUCH_SECRET_BROKER_PASSWORD), "the password of the broker leaves the document");

    char bambuddyKey[64] = "";
    char brokerPassword[32] = "";
    xtouch_secret_give_to_settings(bambuddyKey, sizeof(bambuddyKey), brokerPassword, sizeof(brokerPassword));

    checkString(bambuddyKey, "the key of Bambuddy", "the device finds the key of Bambuddy");
    checkString(brokerPassword, "the password of the broker", "the device finds the password of the broker");
}

static void test_the_name_of_a_printer(void)
{
    char name[XTOUCH_SECRET_NAME_MAX + 1];

    xtouch_secret_printer_name("01S00C342600288", name, sizeof(name));
    checkString(name, "01S00C342600288", "the secret of a printer has the serial of the printer in it");
    check(strlen(name) <= XTOUCH_SECRET_NAME_MAX, "the name of the secret of a printer fits in the store");

    // A serial that is too long is cut: the name has to fit in the store.
    xtouch_secret_printer_name("0123456789ABCDEFGH", name, sizeof(name));
    check(strlen(name) <= XTOUCH_SECRET_NAME_MAX, "a long serial is cut to what the store takes");
}

static void test_the_code_of_a_printer(void)
{
    secretStore.clear();
    secretStoreBroken = false;

    check(xtouch_printer_secret_store("01S00C342600288", "12345678"),
          "the code of a printer goes into the store");

    char code[16];
    check(xtouch_printer_secret_load("01S00C342600288", code, sizeof(code)),
          "the store knows the code of the printer");
    checkString(code, "12345678", "the code of the printer is kept");

    // The code of a printer is in a group of its own, so it cannot be
    // mistaken for one of the secrets of the device.
    check(!xtouch_secret_known(XTOUCH_SECRET_GROUP_DEVICE, "01S00C342600288"),
          "the code of a printer is not a secret of the device");

    // A printer without a code has none in the store.
    xtouch_printer_secret_forget("01S00C342600288");
    check(!xtouch_printer_secret_load("01S00C342600288", code, sizeof(code)),
          "the store forgets the code of a printer");
}

int main(void)
{
    printf("the secrets of the device\n");

    test_the_secrets_leave_the_configuration();
    test_a_broken_store_keeps_the_secrets_in_the_file();
    test_an_older_device_moves_its_secrets();
    test_the_store_is_the_newer_of_the_two();
    test_the_device_finds_its_secrets_again();
    test_the_settings();
    test_an_older_device_moves_its_settings();
    test_the_name_of_a_printer();
    test_the_code_of_a_printer();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
