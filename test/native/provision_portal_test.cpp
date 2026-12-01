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

static void test_page(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    size_t written = xtouch_portal_page(page, sizeof(page), "XTouch-E4F5", "XTouch-E4F5", "ABCD2345", "https://192.168.4.1/");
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
    check(written < 3000, "the page is small enough");
}

static void test_escape(void)
{
    char page[XTOUCH_PORTAL_PAGE_MAX];

    // A name with characters that have a meaning in a page must not break
    // the page.
    xtouch_portal_page(page, sizeof(page), "A&B<C>", "Net", "pwd", "https://192.168.4.1/");
    check(strstr(page, "A&amp;B&lt;C&gt;") != NULL,
          "the special characters are escaped");
    check(strstr(page, "A&B<C>") == NULL, "no raw special character is left");

    // A very long value is cut, not written over the end of the page.
    char longName[500];
    memset(longName, 'x', sizeof(longName) - 1);
    longName[sizeof(longName) - 1] = '\0';

    size_t written = xtouch_portal_page(page, sizeof(page), longName, "Net", "pwd", "https://192.168.4.1/");
    check(written > 0, "a page with a long name is built");
    check(written < sizeof(page), "a page with a long name still fits");

    // A buffer that is too small is refused.
    char small[64];
    check(xtouch_portal_page(small, sizeof(small), "x", "Net", "pwd", "url") == 0,
          "a page that does not fit is refused");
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
    test_escape();
    test_other_pages();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
