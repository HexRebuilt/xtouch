// The rule of the network of the device.
//
// The device takes the settings that the page of the setup stored, and it
// goes on working. The one thing that it cannot do without starting itself
// again is changing its network: the radio has to go back to the mode of a
// station and join another access point.
//
// The rule is here so that it can be tried without a device and without a
// browser.

#include <stdio.h>
#include <string.h>

#include "xtouch/settings_policy.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool condition, const char *what)
{
    checks++;

    if (!condition)
    {
        failures++;
        printf("   NOT TRUE: %s\n", what);
    }
}

static void test_the_same_network(void)
{
    printf("the network does not change\n");

    check(!xtouch_settings_network_changed("HexRebuilt-WiFi", "secret",
                                           "HexRebuilt-WiFi", ""),
          "the same name and an empty password is not a change");

    check(!xtouch_settings_network_changed("HexRebuilt-WiFi", "secret",
                                           "HexRebuilt-WiFi", "secret"),
          "the same name and the same password is not a change");
}

static void test_another_network(void)
{
    printf("the network changes\n");

    check(xtouch_settings_network_changed("HexRebuilt-WiFi", "secret",
                                          "Other-WiFi", ""),
          "another name of the network is a change");

    check(xtouch_settings_network_changed("HexRebuilt-WiFi", "secret",
                                          "HexRebuilt-WiFi", "other"),
          "another password of the network is a change");

    check(xtouch_settings_network_changed("HexRebuilt-WiFi", NULL,
                                          "HexRebuilt-WiFi", "other"),
          "a password that the device did not know is a change");

    check(xtouch_settings_network_changed(NULL, NULL, "HexRebuilt-WiFi", ""),
          "a device that had no network has to join one");

    check(xtouch_settings_network_changed("", "", "HexRebuilt-WiFi", ""),
          "a device whose network was empty has to join one");
}

static void test_the_edges(void)
{
    printf("the edges of the rule\n");

    check(!xtouch_settings_network_changed("HexRebuilt-WiFi", "secret",
                                           "", ""),
          "an empty name keeps the network the device has");

    check(!xtouch_settings_network_changed("HexRebuilt-WiFi", "secret",
                                           NULL, ""),
          "a name that is not there keeps the network the device has");

    check(!xtouch_settings_network_changed("HexRebuilt-WiFi", "secret",
                                           "HexRebuilt-WiFi", NULL),
          "a password that is not there keeps the password the device knows");

    check(!xtouch_settings_network_changed("HexRebuilt-WiFi", "",
                                           "HexRebuilt-WiFi", ""),
          "a device without a password and an empty field is not a change");
}

static void test_the_place_of_the_status(void)
{
    printf("the place of the status does not change\n");

    check(!xtouch_settings_status_place_changed(XTOUCH_SOURCE_BAMBUDDY_REST,
                                                 "https://bambuddy.example.org",
                                                 XTOUCH_SOURCE_BAMBUDDY_REST,
                                                 "https://bambuddy.example.org"),
          "the same source and the same instance is not a change");

    check(!xtouch_settings_status_place_changed(XTOUCH_SOURCE_BAMBUDDY_REST,
                                                 "https://bambuddy.example.org",
                                                 "",
                                                 ""),
          "an empty field keeps the source and the instance the device knows");

    check(!xtouch_settings_status_place_changed(XTOUCH_SOURCE_BAMBUDDY_REST,
                                                 "https://bambuddy.example.org",
                                                 NULL,
                                                 NULL),
          "a field that is not there keeps the source and the instance");

    check(!xtouch_settings_status_place_changed(XTOUCH_SOURCE_PRINTER,
                                                 "",
                                                 XTOUCH_SOURCE_PRINTER,
                                                 "https://bambuddy.example.org"),
          "the address of the instance does not matter when the printer is the place");
}

static void test_another_place_of_the_status(void)
{
    printf("the place of the status changes\n");

    check(xtouch_settings_status_place_changed(XTOUCH_SOURCE_BAMBUDDY_REST,
                                                "https://bambuddy.example.org",
                                                XTOUCH_SOURCE_PRINTER,
                                                "https://bambuddy.example.org"),
          "another source is another place");

    check(xtouch_settings_status_place_changed(XTOUCH_SOURCE_BAMBUDDY_REST,
                                                "https://bambuddy.example.org",
                                                XTOUCH_SOURCE_BAMBUDDY_REST,
                                                "https://other.example.org"),
          "another instance is another place");

    check(xtouch_settings_status_place_changed(XTOUCH_SOURCE_PRINTER,
                                                "",
                                                XTOUCH_SOURCE_BAMBUDDY_MQTT,
                                                ""),
          "the instance over messages is another place");

    check(xtouch_settings_status_place_changed(NULL,
                                                NULL,
                                                XTOUCH_SOURCE_PRINTER,
                                                ""),
          "a device that did not know where the status comes from starts again");

    check(xtouch_settings_status_place_changed("",
                                                "",
                                                "",
                                                ""),
          "a device that knows nothing starts again");
}

int main(void)
{
    test_the_same_network();
    test_another_network();
    test_the_edges();
    test_the_place_of_the_status();
    test_another_place_of_the_status();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
