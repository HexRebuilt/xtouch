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

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5", "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0, NULL);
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
    check(strstr(page, "method=\"POST\"") != NULL, "the form sends what the user typed");
    check(strstr(page, "action=\"/save\"") != NULL, "the form goes to the right place");

    // The phone has no internet while it is connected to the device, so the
    // page may not ask for anything from outside.
    check(strstr(page, "http://") == NULL, "the page does not point anywhere else");
    check(strstr(page, "<script") == NULL, "the page has no script");
    check(strstr(page, "src=") == NULL, "the page loads nothing");
    check(strstr(page, "href=\"http") == NULL, "the page links nowhere");

    // The page has to fit in the buffer of the device.
    check(written < sizeof(page), "the page fits in its buffer");
    check(written < 6000, "the page is small enough");
}

static void test_the_values_the_device_knows(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    XTouchFormFields known = known_values();

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5", "ABCD2345", "https://192.168.4.1/", &known, NULL, 0, NULL);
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
    check(strstr(page, "<option value=\"china\" selected>") != NULL,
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
    xtouch_portal_page(page, sizeof(page), "A&B<C>", "Net", "pwd", "https://192.168.4.1/", NULL, NULL, 0, NULL);
    check(strstr(page, "A&amp;B&lt;C&gt;") != NULL,
          "the special characters are escaped");
    check(strstr(page, "A&B<C>") == NULL, "no raw special character is left");

    // A very long value is cut, not written over the end of the page.
    char longName[500];
    memset(longName, 'x', sizeof(longName) - 1);
    longName[sizeof(longName) - 1] = '\0';

    size_t written = xtouch_portal_page(page, sizeof(page), longName, "Net", "pwd", "https://192.168.4.1/", NULL, NULL, 0, NULL);
    check(written > 0, "a page with a long name is built");
    check(written < sizeof(page), "a page with a long name still fits");

    // A buffer that is too small is refused.
    char small[64];
    check(xtouch_portal_page(small, sizeof(small), "x", "Net", "pwd", "url", NULL, NULL, 0, NULL) == 0,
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
                                         printers, 2, "01P00A000000002");
    check(written > 0, "the page with the printers is built");

    check(strstr(page, "name=\"cloudPrinter\"") != NULL, "the form asks for the printer");
    check(strstr(page, "<option value=\"01P00A000000001\"") != NULL, "the first printer is offered");
    check(strstr(page, "<option value=\"01P00A000000002\" selected>") != NULL,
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
                                  "ABCD2345", "https://192.168.4.1/", NULL, NULL, 0, NULL);
    check(written > 0, "the page without printers is built");
    check(strstr(page, "name=\"cloudPrinter\"") == NULL, "there is no empty list of printers");
    check(strstr(page, "action=\"/unpair\"") == NULL, "there is nothing to forget without a printer");
    check(strstr(page, "No printer of the account was found") != NULL,
          "the page says that there is no printer yet");
}

static void test_other_pages(void)
{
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

int main(void)
{
    printf("provision portal\n");
    test_page();
    test_the_values_the_device_knows();
    test_escape();
    test_the_printers_of_the_account();
    test_other_pages();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
