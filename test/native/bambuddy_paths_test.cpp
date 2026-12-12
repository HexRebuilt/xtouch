// The addresses of BambuBuddy that the device asks.
//
// The addresses are the ones of BambuBuddy 1.3, read from the openapi of the
// server itself. An address that does not exist is answered with "422",
// because the server takes the last part of it for the number of a printer,
// and the device cannot tell that from a server that is busy: the spools of
// the user do not come and the objects of the plate are never read.

#include <stdio.h>
#include <string.h>

#include "xtouch/bambuddy_paths.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool ok, const char *what)
{
    checks++;

    if (!ok)
    {
        failures++;
        printf("FAIL: %s\n", what);
    }
}

static void checkText(const char *got, const char *wanted, const char *what)
{
    checks++;

    if (got == NULL || strcmp(got, wanted) != 0)
    {
        failures++;
        printf("FAIL: %s (got \"%s\", wanted \"%s\")\n", what, got ? got : "(null)", wanted);
    }
}

int main()
{
    char path[256];

    // The list of the printers.
    check(xtouch_bambuddy_printers_path(path, sizeof(path), "http://192.168.0.205:8001"),
          "the address of the printers is made");
    checkText(path, "http://192.168.0.205:8001/api/v1/printers/",
              "the list of the printers is at the address with a bar at the end");

    // The spools of the user.
    check(xtouch_bambuddy_spools_path(path, sizeof(path), "https://bambuddy.example"),
          "the address of the spools is made");
    checkText(path, "https://bambuddy.example/api/v1/inventory/spools",
              "the spools are in the inventory of BambuBuddy");

    // The objects of the plate.
    check(xtouch_bambuddy_objects_path(path, sizeof(path), "https://bambuddy.example", 7, false),
          "the address of the objects is made");
    checkText(path, "https://bambuddy.example/api/v1/printers/7/print/objects",
              "the objects of the plate are at the address of the printer");

    check(xtouch_bambuddy_objects_path(path, sizeof(path), "https://bambuddy.example", 7, true),
          "the address of the objects with the reload is made");
    checkText(path, "https://bambuddy.example/api/v1/printers/7/print/objects?reload=true",
              "the reload asks BambuBuddy to read the file of the printer again");

    // The bars at the end of the address of the user are of no use.
    check(xtouch_bambuddy_printers_path(path, sizeof(path), "http://bambuddy.local:8000///"),
          "the address of the printers is made with bars at the end");
    checkText(path, "http://bambuddy.local:8000/api/v1/printers/",
              "the bars at the end of the address of the user are taken away");

    // An address that is not there is not made.
    check(!xtouch_bambuddy_printers_path(path, sizeof(path), ""),
          "there is no address of the printers without an address of the user");
    check(!xtouch_bambuddy_printers_path(path, sizeof(path), NULL),
          "there is no address of the printers without an address of the user");
    check(!xtouch_bambuddy_printers_path(path, 8, "http://bambuddy.local:8000"),
          "an address of the printers that does not fit is refused");
    check(!xtouch_bambuddy_objects_path(path, sizeof(path), NULL, 7, false),
          "there is no address of the objects without an address of the user");
    check(!xtouch_bambuddy_spools_path(path, sizeof(path), ""),
          "there is no address of the spools without an address of the user");

    // The name of the server and the door of the address of the user.
    //
    // The handshake of TLS wants the name and the door, and not the whole of
    // the address.
    char host[128];
    uint16_t port = 0;

    check(xtouch_bambuddy_url_host("https://bambuddy.hexrebuilt.xyz", host, sizeof(host), &port),
          "the name of the server is found");
    checkText(host, "bambuddy.hexrebuilt.xyz", "the name of the server is the name of the address");
    check(port == 443, "the door of the secure web is 443 when the address does not say");

    check(xtouch_bambuddy_url_host("https://bambuddy.local:8443/api/v1", host, sizeof(host), &port),
          "the name of the server is found in an address with a path");
    checkText(host, "bambuddy.local", "the path is not part of the name of the server");
    check(port == 8443, "the door of the address is the door of the address");

    check(xtouch_bambuddy_url_host("http://192.168.0.205:8001", host, sizeof(host), &port),
          "the name of the server is found in an address without a secure web");
    checkText(host, "192.168.0.205", "the name of the server is the address of the machine");
    check(port == 8001, "the door of the address is the door of the address");

    check(!xtouch_bambuddy_url_host("", host, sizeof(host), &port),
          "there is no name of the server without an address");
    check(!xtouch_bambuddy_url_host(NULL, host, sizeof(host), &port),
          "there is no name of the server without an address");
    check(!xtouch_bambuddy_url_host("https://", host, sizeof(host), &port),
          "there is no name of the server in an address without a name");
    check(!xtouch_bambuddy_url_host("https://bambuddy.local", host, 4, &port),
          "a name that does not fit is refused");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
