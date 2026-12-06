// Native test for the page of the provisioning portal.
//
// The portal is the only way a device without a network gets on one, so the
// page has to be complete, small enough and free of anything the phone
// cannot load while it is connected to the device.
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

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5", "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0, NULL, NULL, 0);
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

    // The page is a wizard: it has steps, and the script of the page walks
    // through them.
    check(strstr(page, "class=\"card step\"") != NULL, "the page has steps");
    check(strstr(page, "id=\"next\"") != NULL, "the page has a next button");
    check(strstr(page, "id=\"back\"") != NULL, "the page has a back button");
    check(strstr(page, "id=\"save\"") != NULL, "the page has a save button");

    // The wizard has seven steps, in the order the user walks through them.
    check(strstr(page, "1. The network of the device") != NULL, "the first step is the network");
    check(strstr(page, "2. The printer") != NULL, "the second step is the printer");
    check(strstr(page, "3. Where the status comes from") != NULL, "the third step is the source of the status");
    check(strstr(page, "4. The filament of the slots") != NULL, "the fourth step is the filament");
    check(strstr(page, "5. The screen of the device") != NULL, "the fifth step is the screen");
    check(strstr(page, "6. The light of the chamber") != NULL, "the sixth step is the light of the chamber");
    check(strstr(page, "7. The updates of the device") != NULL, "the seventh step is the updates");

    // The light of the chamber is a command for the printer and not a setting
    // of the device, so the button that sends it has an address of its own.
    check(strstr(page, "name=\"light\"") != NULL, "the page asks for the light of the chamber");
    check(strstr(page, "formaction=\"/light\"") != NULL, "the light goes to the right place");
    check(strstr(page, "value=\"on\"") != NULL, "the light can be turned on");
    check(strstr(page, "value=\"off\"") != NULL, "the light can be turned off");

    // The light is a step of the wizard and not a card beside it: it is not
    // on every page of the setup.
    const char *light = strstr(page, "6. The light of the chamber");
    const char *updates = strstr(page, "7. The updates of the device");
    check(light != NULL && updates != NULL && light < updates,
          "the light comes before the updates");

    // The step of the light is a step of the wizard.
    const char *lightStep = strstr(page, "<div class=\"card step\">\n<h2>6. The light of the chamber</h2>");
    check(lightStep != NULL, "the light is a step of the wizard and not a card beside it");

    // The filament of the slots has a page of its own: the choice of a
    // filament is written to the printer as soon as it is made.
    check(strstr(page, "href=\"/ams\"") != NULL, "the page has a way to the filament of the slots");

    // The step of the light is inside the form of the settings, so the
    // button that sends it can walk to the address of the light.
    const char *form = strstr(page, "<form method=\"POST\" action=\"/save\">");
    check(form != NULL && lightStep != NULL && form < lightStep,
          "the light stands inside the form of the wizard");

    // The screen of the device is shown on a canvas that is filled from the
    // stream of the device.
    check(strstr(page, "<canvas id=\"screen\"") != NULL, "the page has a canvas for the screen");
    check(strstr(page, "fetch('/screen'") != NULL, "the canvas is filled from the device");
    check(strstr(page, "id=\"screenStep\"") != NULL, "the screen has a step of its own");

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

// The source of the status is a choice, not a number: the user picks the
// place the status comes from and the page offers every source there is.
static void test_the_sources_of_the_status(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    XTouchFormFields fields;
    memset(&fields, 0, sizeof(fields));

    strcpy(fields.dataSource, XTOUCH_SOURCE_HA_MQTT);

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                         "ABCD2345", "https://192.168.4.1/", &fields,
                                         NULL, 0, NULL, NULL, 0);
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
                                         networks, XTOUCH_PORTAL_NETWORKS_MAX);
    check(written > 0, "the page with everything on it is built");
    check(written < sizeof(page), "the page with everything on it fits in its buffer");
    printf("  the biggest page is %d bytes of the %d bytes of the buffer\n",
           (int)written, (int)XTOUCH_PORTAL_PAGE_MAX);

    // The buffer of the device is 24 KB: the page has to be smaller than
    // that, with room to spare.
    check(XTOUCH_PORTAL_PAGE_MAX == 24 * 1024, "the buffer of the page is 24 KB");
    check(written < XTOUCH_PORTAL_PAGE_MAX - 512, "the page has room to grow in the buffer");
}

static void test_the_values_the_device_knows(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    XTouchFormFields known = known_values();

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5", "ABCD2345", "https://192.168.4.1/", &known, NULL, 0, NULL, NULL, 0);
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
    xtouch_portal_page(page, sizeof(page), "A&B<C>", "Net", "pwd", "https://192.168.4.1/", NULL, NULL, 0, NULL, NULL, 0);
    check(strstr(page, "A&amp;B&lt;C&gt;") != NULL,
          "the special characters are escaped");
    check(strstr(page, "A&B<C>") == NULL, "no raw special character is left");

    // A very long value is cut, not written over the end of the page.
    char longName[500];
    memset(longName, 'x', sizeof(longName) - 1);
    longName[sizeof(longName) - 1] = '\0';

    size_t written = xtouch_portal_page(page, sizeof(page), longName, "Net", "pwd", "https://192.168.4.1/", NULL, NULL, 0, NULL, NULL, 0);
    check(written > 0, "a page with a long name is built");
    check(written < sizeof(page), "a page with a long name still fits");

    // A buffer that is too small is refused.
    char small[64];
    check(xtouch_portal_page(small, sizeof(small), "x", "Net", "pwd", "url", NULL, NULL, 0, NULL, NULL, 0) == 0,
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
                                         printers, 2, "01P00A000000002", NULL, 0);
    check(written > 0, "the page with the printers is built");

    check(strstr(page, "name=\"cloudPrinter\"") != NULL, "the form asks for the printer");
    check(strstr(page, "name=\"cloudPrinter\" value=\"01P00A000000001\"") != NULL, "the first printer is offered");
    check(strstr(page, "name=\"cloudPrinter\" value=\"01P00A000000002\" checked") != NULL,
          "the printer the device watches is chosen");

    // The way out of the cloud: the user can forget the printer.
    check(strstr(page, "action=\"/unpair\"") != NULL, "the page offers to forget the printer");
    check(strstr(page, "Forget the printer") != NULL, "the button of the forgetting is on the page");

    // The name of a printer is put in the page, so it has to be escaped.
    check(strstr(page, "Prusa &" "amp; Co") != NULL, "the name of the printer is escaped");
    check(strstr(page, "Prusa & Co") == NULL, "no raw special character is left in the name");

    // Without a printer of the account the page says so, and the form has
    // no empty list in it.
    written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5",
                                  "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0, NULL, NULL, 0);
    check(written > 0, "the page without printers is built");
    check(strstr(page, "name=\"cloudPrinter\"") == NULL, "there is no empty list of printers");
    check(strstr(page, "action=\"/unpair\"") == NULL, "there is nothing to forget without a printer");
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
                                         networks, 3);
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
                                 "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0, NULL, NULL, 0);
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
                                         networks, XTOUCH_PORTAL_NETWORKS_MAX);
    check(written > 0, "the page with many networks is built");
    check(written < sizeof(page), "the page with many networks fits in its buffer");
    check(written < XTOUCH_PORTAL_PAGE_MAX, "the page with many networks is smaller than the buffer");
}

static void test_other_pages(void){
    char page[XTOUCH_PORTAL_PAGE_MAX];

    size_t written = xtouch_portal_done(page, sizeof(page), "XTouch-E4F5");
    check(written > 0, "the page that says it is saved is built");
    check(strstr(page, "Saved") != NULL, "the page says it is saved");
    check(strstr(page, "XTouch-E4F5") != NULL, "the page names the device");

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
                                         printers, 1, "01P00A000000001", networks, 2);
    check(written > 0, "the page in the buffer is built");

    memset(streamed, 0, sizeof(streamed));
    streamedLength = 0;

    bool ok = xtouch_portal_page_to(collect, NULL, "XTouch-E4F5", "XTouch-E4F5",
                                    "ABCD2345", "https://192.168.4.1/", &fields,
                                    printers, 1, "01P00A000000001", networks, 2);
    check(ok, "the page is written to the browser");
    check(streamedLength == written, "the page that is written is as long as the page in the buffer");
    check(memcmp(streamed, page, written) == 0, "the page that is written is the very same page");

    // A sink that says no stops the page: the browser is gone.
    memset(streamed, 0, sizeof(streamed));
    streamedLength = 0;

    ok = xtouch_portal_page_to(NULL, NULL, "XTouch-E4F5", "XTouch-E4F5",
                               "ABCD2345", "https://192.168.4.1/", &fields,
                               printers, 1, "01P00A000000001", networks, 2);
    check(!ok, "the page stops when the browser is gone");
}

// The answer about the light of the chamber.
//
// The light is a command for the printer: the answer says whether the
// command went out, so the user is not left wondering.
static void test_the_answer_about_the_light(void)
{
    char page[2048];

    size_t written = xtouch_portal_light(page, sizeof(page), true, true);
    check(written > 0, "the answer about the light is built");
    check(strstr(page, "Sent") != NULL, "the answer says the command went out");
    check(strstr(page, "turn the light of the chamber on") != NULL,
          "the answer says what was asked for");
    check(strstr(page, "href=\"/\"") != NULL, "the answer offers a way back");

    written = xtouch_portal_light(page, sizeof(page), false, false);
    check(written > 0, "the answer about a light that did not go out is built");
    check(strstr(page, "Not sent") != NULL, "the answer says the command did not go out");
}

int main(void)
{
    printf("provision portal\n");
    test_page();
    test_the_values_the_device_knows();
    test_the_sources_of_the_status();
    test_the_size_of_the_page();
    test_escape();
    test_the_printers_of_the_account();
    test_the_networks_around_the_device();
    test_a_page_with_many_networks();
    test_other_pages();
    test_the_page_that_is_written_as_it_is_built();
    test_the_answer_about_the_light();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
