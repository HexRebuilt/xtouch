// Native test for the page of the provisioning portal.
//
// The portal is the only way a device without a network gets on one, so the
// page has to be complete, small enough and free of anything the phone
// cannot load while it is connected to the device.
//
// The page is a set of sections and not a walk through a wizard: the user
// goes to the section he wants, and the way back of the browser walks from
// one section to the one before it.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include "xtouch/provision_portal.hpp"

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

// The values the device knows, so the form can show them.
static XTouchFormFields known_values(void)
{
    XTouchFormFields fields;
    memset(&fields, 0, sizeof(fields));

    strcpy(fields.ssid, "MyNet");
    strcpy(fields.host, "192.168.1.10");
    strcpy(fields.accessCode, "12345678");
    strcpy(fields.serial, "01S00C342600288");
    strcpy(fields.model, "P1P");
    strcpy(fields.otaUrl, "https://example.org/xtouch/ota.json");
    strcpy(fields.cloudRegion, "china");
    strcpy(fields.cloudEmail, "user@example.org");

    return fields;
}

static void test_page(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5", "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0, NULL, NULL, 0, NULL);
    check(written > 0, "the page is built");
    if (written == 0)
    {
        return;
    }

    check(strstr(page, "<!DOCTYPE html>") != NULL, "the page is a page");
    check(strstr(page, "name=\"viewport\"") != NULL, "the page fits a phone");
    check(strstr(page, "XTouch-E4F5") != NULL, "the name of the network is on the page");
    check(strstr(page, "ABCD2345") != NULL, "the password is on the page");
    check(strstr(page, "https://192.168.4.1/") != NULL, "the address of the portal is on the page");

    // The form has to ask for everything the device needs.
    check(strstr(page, "name=\"ssid\"") != NULL, "the form asks for the network");
    check(strstr(page, "name=\"pwd\"") != NULL, "the form asks for the password");
    check(strstr(page, "name=\"host\"") != NULL, "the form asks for the printer");
    check(strstr(page, "name=\"accessCode\"") != NULL, "the form asks for the access code");
    check(strstr(page, "name=\"serial\"") != NULL, "the form asks for the serial number");
    check(strstr(page, "name=\"model\"") != NULL, "the form asks for the model");
    check(strstr(page, "name=\"otaUrl\"") != NULL, "the form asks for the place of the updates");
    check(strstr(page, "name=\"cloudRegion\"") != NULL, "the form asks for the region of the account");
    check(strstr(page, "name=\"cloudEmail\"") != NULL, "the form asks for the account");
    check(strstr(page, "name=\"cloudPassword\"") != NULL, "the form asks for the password of the account");
    check(strstr(page, "name=\"dataSource\"") != NULL, "the form asks for the source of the status");
    check(strstr(page, "name=\"bambuddyUrl\"") != NULL, "the form asks for the address of BambuBuddy");
    check(strstr(page, "name=\"brokerHost\"") != NULL, "the form asks for the broker");
    check(strstr(page, "name=\"statusTopic\"") != NULL, "the form asks for the topic of the status");
    check(strstr(page, "method=\"POST\"") != NULL, "the form sends what the user typed");
    check(strstr(page, "action=\"/save\"") != NULL, "the form goes to the right place");

    // The page is a set of sections and not a wizard: every section is a
    // link in the menu, so the user goes to the one he wants.
    check(strstr(page, "<nav class=\"menu\">") != NULL, "the page has a menu of sections");
    check(strstr(page, "<ol class=\"steps\">") == NULL, "the page is not a walk through a wizard");

    const char *sections[] = {"network", "printer", "status", "filament", "updates"};
    const char *names[] = {"Network", "Printer", "Status", "Filament", "Updates"};

    for (size_t i = 0; i < sizeof(sections) / sizeof(sections[0]); i++)
    {
        char expected[128];

        snprintf(expected, sizeof(expected), "id=\"%s\"", sections[i]);
        check(strstr(page, expected) != NULL, "the section is on the page");

        snprintf(expected, sizeof(expected), "href=\"#%s\"", sections[i]);
        check(strstr(page, expected) != NULL, "the section is a link in the menu");

        snprintf(expected, sizeof(expected), ">%s</a>", names[i]);
        check(strstr(page, expected) != NULL, "the link has the name of the section");
    }

    // The section that is open is in the address of the browser, so the way
    // back of the browser walks from one section to the one before it.
    check(strstr(page, "location.hash") != NULL, "the page reads the section from the address");
    check(strstr(page, "hashchange") != NULL, "the page follows the way back of the browser");
    check(strstr(page, "show(wanted())") != NULL, "the page opens the section of the address");

    // The button that saves is always within reach.
    check(strstr(page, "id=\"save\"") != NULL, "the page has a save button");
    check(strstr(page, "id=\"next\"") != NULL, "the page has a next button");
    check(strstr(page, "id=\"back\"") != NULL, "the page has a back button");

    // The light of the chamber belongs to the settings of the device and not
    // to the page of the setup: the bulb is on the screen of the device.
    check(strstr(page, "The light of the chamber") == NULL,
          "the page of the setup does not have the light of the chamber");
    check(strstr(page, "name=\"light\"") == NULL,
          "the page of the setup does not ask for the light of the chamber");
    check(strstr(page, "formaction=\"/light\"") == NULL,
          "the page of the setup has no way to the light of the chamber");

    // The filament of a slot is chosen in the page of the setup and not on a
    // page of its own.
    check(strstr(page, "id=\"filamentSlots\"") != NULL, "the page has the list of the slots");
    check(strstr(page, "id=\"filamentChoices\"") != NULL, "the page has the list of the choices");
    check(strstr(page, "/ams/list") != NULL, "the page asks the device for the choices");
    check(strstr(page, "id=\"refreshMaterials\"") != NULL, "the page can fetch the spools now");
    check(strstr(page, "/materials") != NULL, "the page asks the device for the spools");

    // The note says what came back, so the user is not left looking at a
    // note that says the device is still being asked.
    check(strstr(page, "function filamentName(") != NULL, "the page knows the name of a list");
    check(strstr(page, "filamentSay(list.length+") != NULL, "the note says how many choices came back");

    // The list of the slots is asked for again when the user comes back to
    // the section of the filament.
    check(strstr(page, "else{filamentAsked=false;}") != NULL,
          "the list of the slots is asked for again when the user comes back");

    // The screen of the device is not a part of the setup: it has a page of
    // its own. It is not in the menu of the sections either - in the menu it
    // looked like a step of the setup that could not be reached - but the
    // page still has the way to it.
    check(strstr(page, "menuItem\" href=\"/mirror\"") == NULL,
          "the menu of the sections holds no picture of the device");
    check(strstr(page, "href=\"/mirror\"") != NULL, "the page has the way to the screen");
    check(strstr(page, "<canvas id=\"screen\"") == NULL, "the page of the setup has no canvas");
    check(strstr(page, "fetch('/screen'") == NULL, "the page of the setup does not watch the screen");

    // The page must not fetch anything by itself: the phone has no internet
    // while it is on the network of the device.
    check(strstr(page, "src=") == NULL, "the page loads nothing");
    check(strstr(page, "href=\"http") == NULL, "the page links nowhere");
    check(strstr(page, "<link") == NULL, "the page has no outside style");
    check(strstr(page, "<img") == NULL, "the page has no outside picture");

    // The script of the page is inside the page: the phone has no internet.
    check(strstr(page, "<script>") != NULL, "the page has a script of its own");
    check(strstr(page, "<script src") == NULL, "the script is not loaded from outside");

    // The reader of the pictures is the one thing that comes from outside,
    // and it is only fetched when the user asks for it.
    check(strstr(page, "readPhoto") != NULL, "the page can read a picture");
    check(strstr(page, "import(lib)") != NULL, "the reader is fetched when it is needed");
    check(strstr(page, "id=\"photo\"") != NULL, "the page asks for a picture");
    check(strstr(page, "id=\"photoResult\"") != NULL, "the page says what the reader found");
    check(strstr(page, "accept=\"image") != NULL, "the page asks for a picture and nothing else");

    // The reader is only fetched when the button is pushed: the reader must
    // not be fetched when the page is opened.
    const char *button = strstr(page, "go.onclick");
    const char *reader = strstr(page, "import(lib)");
    check(button != NULL && reader != NULL && button < reader,
          "the reader is fetched after the button is pushed, not when the page opens");
    check(strstr(page, "The phone needs internet") != NULL,
          "the page says that the reader needs internet");

    // The page has to fit in the buffer of the device.
    check(written < sizeof(page), "the page fits in its buffer");
    check(written < XTOUCH_PORTAL_PAGE_MAX, "the page is small enough");
}

// The page of the screen of the device.
//
// The screen is a picture and not a part of the setup, so it has a page of
// its own with the canvas and the stream of the pieces.
static void test_the_page_of_the_screen(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    size_t written = xtouch_portal_mirror_page(page, sizeof(page), "XTouch-E4F5");
    check(written > 0, "the page of the screen is built");
    if (written == 0)
    {
        return;
    }

    check(strstr(page, "<canvas id=\"screen\"") != NULL, "the page has a canvas for the screen");
    check(strstr(page, "fetch('/screen'") != NULL, "the canvas is filled from the device");
    check(strstr(page, "width=\"320\"") != NULL, "the canvas is as wide as the screen of the device");
    check(strstr(page, "height=\"240\"") != NULL, "the canvas is as high as the screen of the device");
    check(strstr(page, "href=\"/\"") != NULL, "the page offers a way back to the setup");

    // The page of the screen is self-contained as well.
    check(strstr(page, "src=") == NULL, "the page of the screen loads nothing");
    check(strstr(page, "href=\"http") == NULL, "the page of the screen links nowhere");
}

// The source of the status is a choice, not a number: the user picks the
// place the status comes from and the page offers every source there is.
//
// Only the fields of the source that is chosen are shown: a page with the
// fields of every source at once says nothing about what the device needs.
static void test_the_sources_of_the_status(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    XTouchFormFields fields;
    memset(&fields, 0, sizeof(fields));

    strcpy(fields.dataSource, XTOUCH_SOURCE_HA_MQTT);

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                         "ABCD2345", "https://192.168.4.1/", &fields,
                                         NULL, 0, NULL, NULL, 0, NULL);
    check(written > 0, "the page with the source of the status is built");

    // Every source is offered, every one on its own line with the mark
    // that picks it.
    check(strstr(page, "name=\"dataSource\" value=\"printer\"") != NULL, "the printer itself is a source");
    check(strstr(page, "name=\"dataSource\" value=\"bambuddy\"") != NULL, "BambuBuddy over MQTT is a source");
    check(strstr(page, "name=\"dataSource\" value=\"bambuddyRest\"") != NULL, "BambuBuddy over its web address is a source");
    check(strstr(page, "name=\"dataSource\" value=\"ha\"") != NULL, "Home Assistant is a source");
    check(strstr(page, "name=\"dataSource\" value=\"cloud\"") != NULL, "the Bambu Cloud is a source");

    // The source the device knows is the one that is chosen.
    check(strstr(page, "name=\"dataSource\" value=\"ha\" checked") != NULL,
          "the source of the device is chosen in the list");

    // The fields of the sources are on the page.
    check(strstr(page, "name=\"bambuddyUrl\"") != NULL, "the address of BambuBuddy is asked for");
    check(strstr(page, "name=\"bambuddyKey\"") != NULL, "the key of BambuBuddy is asked for");
    check(strstr(page, "name=\"brokerHost\"") != NULL, "the broker is asked for");
    check(strstr(page, "name=\"brokerPort\"") != NULL, "the port of the broker is asked for");
    check(strstr(page, "name=\"brokerUser\"") != NULL, "the user of the broker is asked for");
    check(strstr(page, "name=\"brokerPassword\"") != NULL, "the password of the broker is asked for");
    check(strstr(page, "name=\"topicPrefix\"") != NULL, "the topic of the messages is asked for");
    check(strstr(page, "name=\"remoteSerial\"") != NULL, "the serial of the other printer is asked for");
    check(strstr(page, "name=\"statusTopic\"") != NULL, "the topic of the status is asked for");

    // Every field of a source says which source it belongs to, so the page
    // can show the fields of the chosen source and the others not.
    check(strstr(page, "data-for=\"bambuddy ha\"") != NULL,
          "the fields of the broker say which sources they belong to");
    check(strstr(page, "data-for=\"ha\"") != NULL,
          "the fields of the topic of the status say which source they belong to");
    check(strstr(page, "data-for=\"cloud\"") != NULL,
          "the fields of the account say which source they belong to");
    check(strstr(page, "data-for=\"printer\"") != NULL,
          "the printer is the source that needs nothing else");
    check(strstr(page, "querySelectorAll('[data-for]')") != NULL,
          "the script of the page shows the fields of the chosen source");

    // The key of BambuBuddy and the password of the broker are never shown.
    check(strstr(page, "value=\"the secret\"") == NULL, "no secret of the source is shown");
}

// The page of the portal has to fit in the buffer of the device, also when
// everything is on it: many networks, long names, printers of the account and
// every field of every source.
static void test_the_size_of_the_page(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    XTouchFormFields fields;
    memset(&fields, 0, sizeof(fields));

    strcpy(fields.ssid, "A network with a very long name that goes on and on");
    strcpy(fields.host, "192.168.1.10");
    strcpy(fields.accessCode, "12345678");
    strcpy(fields.serial, "01S00C342600288");
    strcpy(fields.model, "X1C");
    strcpy(fields.otaUrl, "https://example.org/xtouch/ota.json");
    strcpy(fields.cloudRegion, "china");
    strcpy(fields.cloudEmail, "user@example.org");
    strcpy(fields.dataSource, XTOUCH_SOURCE_BAMBU_CLOUD);
    strcpy(fields.bambuddyUrl, "http://bambuddy.local:8000");
    strcpy(fields.brokerHost, "192.168.1.20");
    strcpy(fields.brokerPort, "1883");
    strcpy(fields.brokerUser, "user");
    strcpy(fields.topicPrefix, "xtouch");
    strcpy(fields.remoteSerial, "01S00C342600288");
    strcpy(fields.statusTopic, "homeassistant/printer/status");

    XTouchPortalNetwork networks[XTOUCH_PORTAL_NETWORKS_MAX];
    memset(networks, 0, sizeof(networks));

    for (int i = 0; i < XTOUCH_PORTAL_NETWORKS_MAX; i++)
    {
        snprintf(networks[i].name, sizeof(networks[i].name), "A network with a long name %d", i);
        networks[i].signal = 100 - i;
        networks[i].locked = true;
    }

    XTouchPortalPrinter printers[XTOUCH_PORTAL_PRINTERS_MAX];
    memset(printers, 0, sizeof(printers));

    for (int i = 0; i < XTOUCH_PORTAL_PRINTERS_MAX; i++)
    {
        snprintf(printers[i].id, sizeof(printers[i].id), "01P00A00000000%d", i);
        snprintf(printers[i].name, sizeof(printers[i].name), "A long name %d", i);
        snprintf(printers[i].model, sizeof(printers[i].model), "C1%d", i);
    }

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                         "ABCD2345", "https://192.168.4.1/", &fields,
                                         printers, XTOUCH_PORTAL_PRINTERS_MAX, "01P00A000000001",
                                         networks, XTOUCH_PORTAL_NETWORKS_MAX, NULL);
    check(written > 0, "the page with everything on it is built");
    check(written < sizeof(page), "the page with everything on it fits in its buffer");
    printf("  the biggest page is %d bytes of the %d bytes of the buffer\n",
           (int)written, (int)XTOUCH_PORTAL_PAGE_MAX);

    // The buffer of the device has room to grow.
    check(written < XTOUCH_PORTAL_PAGE_MAX - 512, "the page has room to grow in the buffer");
}

static void test_the_values_the_device_knows(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    XTouchFormFields known = known_values();

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5", "ABCD2345", "https://192.168.4.1/", &known, NULL, 0, NULL, NULL, 0, NULL);
    check(written > 0, "the page with the values of the device is built");

    // The values the device knows are already in the form, so the user only
    // has to type what he wants to change.
    check(strstr(page, "value=\"MyNet\"") != NULL, "the network of the device is in the form");
    check(strstr(page, "value=\"192.168.1.10\"") != NULL, "the printer of the device is in the form");
    check(strstr(page, "value=\"12345678\"") != NULL, "the access code of the device is in the form");
    check(strstr(page, "value=\"01S00C342600288\"") != NULL, "the serial of the device is in the form");
    check(strstr(page, "value=\"P1P\"") != NULL, "the model of the device is in the form");
    check(strstr(page, "value=\"user@example.org\"") != NULL, "the account of the device is in the form");

    // The region is chosen in a list, so the region of the device is the
    // one that is chosen.
    check(strstr(page, "name=\"cloudRegion\" value=\"china\" checked") != NULL,
          "the region of the device is chosen in the list");

    // The password of the account is never shown. An empty field keeps the
    // password the device knows.
    check(strstr(page, "value=\"the secret\"") == NULL, "no password of the account is shown");
    check(strstr(page, "type=\"password\"") != NULL, "the passwords are hidden");
}

static void test_escape(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    // A name with characters that have a meaning in a page must not break
    // the page.
    xtouch_portal_page(page, sizeof(page), "A&B<C>", "Net", "pwd", "https://192.168.4.1/", NULL, NULL, 0, NULL, NULL, 0, NULL);
    check(strstr(page, "A&" "amp;B&" "lt;C&" "gt;") != NULL,
          "the special characters are escaped");
    check(strstr(page, "A&B<C>") == NULL, "no raw special character is left");

    // A very long value is cut, not written over the end of the page.
    char longName[500];
    memset(longName, 'x', sizeof(longName) - 1);
    longName[sizeof(longName) - 1] = '\0';

    size_t written = xtouch_portal_page(page, sizeof(page), longName, "Net", "pwd", "https://192.168.4.1/", NULL, NULL, 0, NULL, NULL, 0, NULL);
    check(written > 0, "a page with a long name is built");
    check(written < sizeof(page), "a page with a long name still fits");

    // A buffer that is too small is refused.
    char small[64];
    check(xtouch_portal_page(small, sizeof(small), "x", "Net", "pwd", "url", NULL, NULL, 0, NULL, NULL, 0, NULL) == 0,
          "a page that does not fit is refused");
}

// The printers of the account are offered in a list, so the user chooses the
// printer the device watches without typing anything.
static void test_the_printers_of_the_account(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    XTouchPortalPrinter printers[2];
    memset(printers, 0, sizeof(printers));

    strcpy(printers[0].id, "01P00A000000001");
    strcpy(printers[0].name, "Prusa & Co");
    strcpy(printers[0].model, "C12");

    strcpy(printers[1].id, "01P00A000000002");
    strcpy(printers[1].name, "Second");
    strcpy(printers[1].model, "C11");

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                         "ABCD2345", "https://192.168.4.1/", NULL,
                                         printers, 2, "01P00A000000002", NULL, 0, NULL);
    check(written > 0, "the page with the printers is built");

    check(strstr(page, "name=\"cloudPrinter\"") != NULL, "the form asks for the printer");
    check(strstr(page, "name=\"cloudPrinter\" value=\"01P00A000000001\"") != NULL, "the first printer is offered");
    check(strstr(page, "name=\"cloudPrinter\" value=\"01P00A000000002\" checked") != NULL,
          "the printer the device watches is chosen");

    // The way out of the cloud: the user can forget the printer.
    check(strstr(page, "formaction=\"/unpair\"") != NULL, "the page offers to forget the printer");
    check(strstr(page, "Forget the printer") != NULL, "the button of the forgetting is on the page");

    // The name of a printer is put in the page, so it has to be escaped.
    check(strstr(page, "Prusa &" "amp; Co") != NULL, "the name of the printer is escaped");
    check(strstr(page, "Prusa & Co") == NULL, "no raw special character is left in the name");

    // Without a printer of the account the page says so, and the form has
    // no empty list in it.
    written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                  "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0, NULL, NULL, 0, NULL);
    check(written > 0, "the page without printers is built");
    check(strstr(page, "name=\"cloudPrinter\"") == NULL, "there is no empty list of printers");
    check(strstr(page, "formaction=\"/unpair\"") == NULL, "there is nothing to forget without a printer");
    check(strstr(page, "No printer of the account was found") != NULL,
          "the page says that there is no printer yet");
}

// The networks around the device are offered in a list with a search, so the
// user chooses the network instead of typing its name.
static void test_the_networks_around_the_device(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    XTouchPortalNetwork networks[3];
    memset(networks, 0, sizeof(networks));

    strcpy(networks[0].name, "Home");
    networks[0].signal = 72;
    networks[0].locked = true;

    strcpy(networks[1].name, "Cafe & Co");
    networks[1].signal = 41;
    networks[1].locked = true;

    strcpy(networks[2].name, "Open Guest");
    networks[2].signal = 15;
    networks[2].locked = false;

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                         "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0, NULL,
                                         networks, 3, NULL);
    check(written > 0, "the page with the networks is built");

    // The search and the list.
    check(strstr(page, "id=\"wifiSearch\"") != NULL, "the page has a search");
    check(strstr(page, "id=\"wifiList\"") != NULL, "the page has a list of the networks");
    check(strstr(page, "<div class=\"choices\" id=\"wifiList\">") != NULL, "the list is a list");

    // The networks of the device are in the list, every one on its own line
    // with the mark that picks it.
    check(strstr(page, "type=\"radio\" value=\"Home\"") != NULL,
          "the network is in the list with the strength of its signal");
    check(strstr(page, "<span>Home</span><span class=\"signal\">72%</span>") != NULL,
          "the strength of the signal is shown with the network");
    check(strstr(page, "type=\"radio\" value=\"Open Guest\"") != NULL,
          "the second network is in the list");

    // The name of a network is put in the page, so it has to be escaped.
    check(strstr(page, "Cafe &" "amp; Co") != NULL, "the name of the network is escaped");
    check(strstr(page, "Cafe & Co") == NULL, "no raw special character is left in the name");

    // The search has to be able to find a network, so the script of the page
    // has to know the list.
    check(strstr(page, "wifiSearch") != NULL && strstr(page, "oninput") != NULL,
          "the script of the page searches in the list");

    // The name of the network is still a field of its own, so a network that
    // is not in the list can be typed.
    check(strstr(page, "id=\"ssid\" name=\"ssid\"") != NULL,
          "the name of the network can still be typed");

    // Without a network around the device the page says so, and there is no
    // empty list in it.
    written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                 "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0, NULL, NULL, 0, NULL);
    check(written > 0, "the page without networks is built");
    check(strstr(page, "type=\"radio\" value=\"Home\"") == NULL, "there is no empty list of networks");
    check(strstr(page, "No network was found") != NULL, "the page says that there is no network yet");
}

// The page has to fit in the buffer of the device, also when there are many
// networks around it and their names are long.
static void test_a_page_with_many_networks(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    XTouchPortalNetwork networks[XTOUCH_PORTAL_NETWORKS_MAX];
    memset(networks, 0, sizeof(networks));

    for (int i = 0; i < XTOUCH_PORTAL_NETWORKS_MAX; i++)
    {
        snprintf(networks[i].name, sizeof(networks[i].name), "A network with a long name %d", i);
        networks[i].signal = 100 - i;
        networks[i].locked = true;
    }

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                         "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0, NULL,
                                         networks, XTOUCH_PORTAL_NETWORKS_MAX, NULL);
    check(written > 0, "the page with many networks is built");
    check(written < sizeof(page), "the page with many networks fits in its buffer");
    check(written < XTOUCH_PORTAL_PAGE_MAX, "the page with many networks is smaller than the buffer");
}

static void test_other_pages(void){
    char page[XTOUCH_PORTAL_PAGE_MAX];

    size_t written = xtouch_portal_done(page, sizeof(page), "XTouch-E4F5", false);
    check(written > 0, "the page that says it is saved is built");
    check(strstr(page, "Saved") != NULL, "the page says it is saved");
    check(strstr(page, "XTouch-E4F5") != NULL, "the page names the device");
    check(strstr(page, "goes on working") != NULL,
          "the page says that the device does not stop when the network did not change");
    check(strstr(page, "restarts") == NULL,
          "the page does not say that the device stops when it does not stop");

    written = xtouch_portal_done(page, sizeof(page), "XTouch-E4F5", true);
    check(written > 0, "the page that says it is saved is built for a change of the network");
    check(strstr(page, "starts itself again") != NULL,
          "the page says that the device starts itself again when the network changed");

    written = xtouch_portal_error(page, sizeof(page), "The network name is missing");
    check(written > 0, "the page that says something went wrong is built");
    check(strstr(page, "Not saved") != NULL, "the page says it did not work");
    check(strstr(page, "The network name is missing") != NULL, "the page says why");
    check(strstr(page, "href=\"/\"") != NULL, "the page offers a way back");
}

// The page of the portal is written to the browser as it is built, so the
// page does not need a piece of the memory of the chip.
//
// The page that comes out of the sink has to be the very same page that the
// buffer holds, or the browser sees something else than the test.
static char streamed[XTOUCH_PORTAL_PAGE_MAX];
static size_t streamedLength = 0;

static bool collect(void *context, const char *data, size_t length)
{
    (void)context;

    if (streamedLength + length >= sizeof(streamed))
    {
        return false;
    }

    memcpy(streamed + streamedLength, data, length);
    streamedLength += length;
    streamed[streamedLength] = '\0';

    return true;
}

static void test_the_page_that_is_written_as_it_is_built(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    XTouchFormFields fields = known_values();

    XTouchPortalNetwork networks[2];
    memset(networks, 0, sizeof(networks));
    strcpy(networks[0].name, "Home");
    networks[0].signal = 72;
    strcpy(networks[1].name, "Cafe & Co");
    networks[1].signal = 41;

    XTouchPortalPrinter printers[1];
    memset(printers, 0, sizeof(printers));
    strcpy(printers[0].id, "01P00A000000001");
    strcpy(printers[0].name, "Prusa & Co");
    strcpy(printers[0].model, "C12");

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                         "ABCD2345", "https://192.168.4.1/", &fields,
                                         printers, 1, "01P00A000000001", networks, 2, NULL);
    check(written > 0, "the page in the buffer is built");

    memset(streamed, 0, sizeof(streamed));
    streamedLength = 0;

    bool ok = xtouch_portal_page_to(collect, NULL, "XTouch-E4F5", "XTouch-E4F5",
                                    "ABCD2345", "https://192.168.4.1/", &fields,
                                    printers, 1, "01P00A000000001", networks, 2, NULL);
    check(ok, "the page is written to the browser");
    check(streamedLength == written, "the page that is written is as long as the page in the buffer");
    check(memcmp(streamed, page, written) == 0, "the page that is written is the very same page");

    // A sink that says no stops the page: the browser is gone.
    memset(streamed, 0, sizeof(streamed));
    streamedLength = 0;

    ok = xtouch_portal_page_to(NULL, NULL, "XTouch-E4F5", "XTouch-E4F5",
                               "ABCD2345", "https://192.168.4.1/", &fields,
                               printers, 1, "01P00A000000001", networks, 2, NULL);
    check(!ok, "the page stops when the browser is gone");
}

// Every section of the page can be tried on its own.
//
// The user wants to know whether the settings of a section are good before
// he stores them: a device that is set wrong is a device that does not work,
// and the user deserves to know before the device goes on with the wrong
// settings.
static void test_the_test_of_a_section(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                         "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0,
                                         NULL, NULL, 0, NULL);
    check(written > 0, "the page with the buttons of the test is built");

    const char *sections[] = {
        XTOUCH_CHECK_NETWORK, XTOUCH_CHECK_PRINTER, XTOUCH_CHECK_STATUS,
        XTOUCH_CHECK_FILAMENT, XTOUCH_CHECK_UPDATES};

    for (size_t i = 0; i < sizeof(sections) / sizeof(sections[0]); i++)
    {
        char expected[128];

        snprintf(expected, sizeof(expected),
                 "class=\"secondary testButton\" data-section=\"%s\"", sections[i]);
        check(strstr(page, expected) != NULL, "the section has a button that tries it");

        snprintf(expected, sizeof(expected),
                 "class=\"note testResult\" data-section=\"%s\"", sections[i]);
        check(strstr(page, expected) != NULL, "the section has a place for the answer");
    }

    // The test is made about what is on the page, and not about what the
    // device has stored: the user wants to know whether the settings he is
    // looking at are good.
    check(strstr(page, "id=\"setup\"") != NULL, "the form has a name, so the script can read it");
    check(strstr(page, "new FormData(form)") != NULL, "the test sends what is on the page");
    check(strstr(page, "fetch('/test',{method:'POST'") != NULL, "the test asks the device");
    check(strstr(page, "fetch('/test?section=") != NULL, "the page waits for the answer");
    check(strstr(page, "answer.lines") != NULL, "the page shows the answer of the device");

    // A browser without scripts cannot try a section, and the page has to
    // say so instead of leaving a button that does nothing.
    check(strstr(page, "<noscript><p class=\"note\">The test of a section needs the scripts") != NULL,
          "the page says that the test needs the scripts");
}

// The page says what the device has for the certificate of the user.
//
// The user has to know whether the device has a certificate at all, and
// whether BambuBuddy took it: a certificate that was refused is a
// certificate that does not protect anything.
static void test_the_certificate_of_the_user(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                         "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0,
                                         NULL, NULL, 0,
                                         "The device has your certificate "
                                         "(-----BEGIN CERTIFICATE-----).");
    check(written > 0, "the page with the certificate is built");

    check(strstr(page, "id=\"certUpload\"") != NULL, "the page can give a certificate to the device");
    check(strstr(page, "id=\"certForget\"") != NULL, "the page can make the device forget it");
    check(strstr(page, "id=\"certState\"") != NULL, "the page has a place for the state");
    check(strstr(page, "The device has your certificate") != NULL,
          "the page says what the device has");
    check(strstr(page, "-----BEGIN CERTIFICATE-----") != NULL,
          "the page says which certificate the device has");

    // The certificate is the one of the BambuBuddy of the user: the page has
    // to say so, so the user does not look for the certificate of Bambu.
    check(strstr(page, "The certificate of your BambuBuddy") != NULL,
          "the page says whose certificate it is");
    check(strstr(page, "in the device already") != NULL,
          "the page says that the certificates of Bambu are already in the device");

    // The certificate of the user takes the place of the default for the
    // things of the user, and the default of BambuLab stays where it is.
    check(strstr(page, "instead of") != NULL,
          "the page says that the certificate of the user takes the place of the default");
    check(strstr(page, "the default of the cloud") != NULL,
          "the page says that the certificates of BambuLab are the default of the cloud");

    // The certificate of the user is a file the user has on his own
    // computer: the browser reads it and sends it as it is.
    check(strstr(page, "FileReader") != NULL, "the browser reads the certificate");
    check(strstr(page, "fetch('/certificate'") != NULL, "the certificate goes to the device");
    check(strstr(page, "fetch('/certificate/remove'") != NULL,
          "the device can forget the certificate");
}

// The version of the software of the device.
//
// The user asks what the device is running, and the page is where the user
// asks it. A page without the version sends the user to a screen of three
// inches to read one line.
static void test_the_version_of_the_device(void)
{
    printf("the version of the device\n");

    char page[XTOUCH_PORTAL_PAGE_MAX];
    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                         "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0, NULL, NULL, 0, NULL);

    check(written > 0, "the page with the version is built");
    check(strstr(page, "The software of the device is <b>XTOUCH ") != NULL,
          "the page says which software the device is running");
    check(strstr(page, XTOUCH_FIRMWARE_VERSION) != NULL,
          "the page says the number of the version");
    check(strstr(page, "0.0.0") == NULL || strstr(XTOUCH_FIRMWARE_VERSION, "0.0.0") != NULL,
          "the page does not say that the version is unknown");
}

int main(void)
{
    printf("provision portal\n");
    test_page();
    test_the_page_of_the_screen();
    test_the_values_the_device_knows();
    test_the_sources_of_the_status();
    test_the_size_of_the_page();
    test_escape();
    test_the_printers_of_the_account();
    test_the_networks_around_the_device();
    test_a_page_with_many_networks();
    test_other_pages();
    test_the_page_that_is_written_as_it_is_built();
    test_the_test_of_a_section();
    test_the_certificate_of_the_user();
    test_the_version_of_the_device();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
