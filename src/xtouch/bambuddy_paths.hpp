#ifndef _XLCD_BAMBUDDY_PATHS_HPP
#define _XLCD_BAMBUDDY_PATHS_HPP

// The addresses of BambuBuddy that the device asks.
//
// They are here, away from the network, so they can be checked on the host
// (test/native/bambuddy_paths_test.cpp). An address that does not exist is
// answered with "422", because the server takes the last part of it for the
// number of a printer - and the device cannot tell that from a server that
// is busy: the spools of the user simply do not come, and the objects of the
// plate are never read.
//
// The addresses are the ones of BambuBuddy 1.3, read from the openapi of the
// server itself:
//
//   GET  /api/v1/printers/                       the printers of the account
//   GET  /api/v1/inventory/spools                the spools of the user
//   GET  /api/v1/printers/<id>/print/objects     the objects of the plate
//
// The list of the printers is at the address **with** a bar at the end: the
// address without it is answered with a move, and the move is followed by
// the helper of the network - but the bar is cheaper and never fails.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The time a question to BambuBuddy may take.
//
// The instance of BambuBuddy that is on the internet is not quick: it asks
// its own printer and waits for the answer, and the answer takes twenty
// seconds and more. A question that gives up after four seconds is a
// question that never reaches the answer, and the device says that BambuBuddy
// did not answer when BambuBuddy did answer.
//
// The questions of BambuBuddy are not made from the task of the user
// interface any more: the screen does not wait for the server.
#define XTOUCH_BAMBUDDY_TIMEOUT_MS 30000

// The address of the user without a bar at the end.
//
// Returns false when there is no address or when it does not fit.
static inline bool xtouch_bambuddy_base(const char *baseUrl, char *out, size_t size)
{
    if (baseUrl == NULL || out == NULL || size == 0)
    {
        return false;
    }

    size_t length = 0;

    while (length < size - 1 && baseUrl[length] != '\0')
    {
        out[length] = baseUrl[length];
        length++;
    }

    out[length] = '\0';

    while (length > 0 && out[length - 1] == '/')
    {
        length--;
        out[length] = '\0';
    }

    return length > 0;
}

// Puts an address in a place.
//
// Returns false when the address does not fit.
static inline bool xtouch_bambuddy_url(char *out, size_t size, const char *baseUrl, const char *tail)
{
    if (out == NULL || size == 0 || tail == NULL)
    {
        return false;
    }

    char base[192];

    if (!xtouch_bambuddy_base(baseUrl, base, sizeof(base)))
    {
        out[0] = '\0';
        return false;
    }

    int written = snprintf(out, size, "%s%s", base, tail);

    if (written <= 0 || (size_t)written >= size)
    {
        out[0] = '\0';
        return false;
    }

    return true;
}

// The list of the printers of the account.
static inline bool xtouch_bambuddy_printers_path(char *out, size_t size, const char *baseUrl)
{
    return xtouch_bambuddy_url(out, size, baseUrl, "/api/v1/printers/");
}

// The spools of the user.
static inline bool xtouch_bambuddy_spools_path(char *out, size_t size, const char *baseUrl)
{
    return xtouch_bambuddy_url(out, size, baseUrl, "/api/v1/inventory/spools");
}

// The objects of the plate of the running print.
//
// The reload asks BambuBuddy to read the file of the printer again, which
// takes a long time: the file is the whole of the sliced print.
static inline bool xtouch_bambuddy_objects_path(char *out, size_t size, const char *baseUrl,
                                                int printerId, bool reload)
{
    char tail[96];

    int written = snprintf(tail, sizeof(tail), "/api/v1/printers/%d/print/objects%s",
                            printerId, reload ? "?reload=true" : "");

    if (written <= 0 || (size_t)written >= sizeof(tail))
    {
        return false;
    }

    return xtouch_bambuddy_url(out, size, baseUrl, tail);
}

// The virtual printers of the instance.
//
// A virtual printer is the printer that BambuBuddy runs for the slicer: it
// lives at an address of its own and has a serial of its own. The device has
// to know it: the serial and the code of the device must belong to the
// printer at the address that the device is set up with.
static inline bool xtouch_bambuddy_virtual_printers_path(char *out, size_t size,
                                                          const char *baseUrl)
{
    return xtouch_bambuddy_url(out, size, baseUrl, "/api/v1/virtual-printers");
}

// The name of the server and the door of a web address.
//
// The address of BambuBuddy is a web address: "https://name:port/path". The
// handshake of TLS wants the name of the server and the number of the door,
// and not the whole of the address.
//
// The door is 443 when the address does not say: that is the door of the
// secure web.
//
// Returns false when there is no address or when the name does not fit.
static inline bool xtouch_bambuddy_url_host(const char *url, char *host, size_t hostSize,
                                            uint16_t *port)
{
    if (url == NULL || host == NULL || hostSize == 0)
    {
        return false;
    }

    const char *start = url;

    if (strncmp(url, "https://", 8) == 0)
    {
        start = url + 8;
    }
    else if (strncmp(url, "http://", 7) == 0)
    {
        start = url + 7;
    }

    size_t length = 0;

    while (start[length] != '\0' && start[length] != '/' && start[length] != ':' &&
           length < hostSize - 1)
    {
        host[length] = start[length];
        length++;
    }

    // The name of the server does not fit: the address is not used, because
    // a name that is cut short is the name of another server.
    if (start[length] != '\0' && start[length] != '/' && start[length] != ':')
    {
        host[0] = '\0';
        return false;
    }

    host[length] = '\0';

    if (length == 0)
    {
        return false;
    }

    uint16_t door = 443;

    if (start[length] == ':')
    {
        int number = atoi(start + length + 1);

        if (number > 0 && number < 65536)
        {
            door = (uint16_t)number;
        }
    }

    if (port != NULL)
    {
        *port = door;
    }

    return true;
}

#endif
