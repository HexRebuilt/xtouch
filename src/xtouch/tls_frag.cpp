// The ask of the small pieces of TLS.
//
// See tls_frag.h for the story of the ask.

#include <mbedtls/ssl.h>

#include "tls_frag.h"

// The trace is only wanted when the build asks for it, and the file of the
// trace needs the library of the chip: the test of the ask is built for the
// host, and the host has no Arduino.
#ifdef XTOUCH_DEBUG_TLS
#include "debug.h"
#endif

// The trace of the ask.
//
// The ask is put in the room of the library in the middle of a handshake, and
// there is no other way to know that it is there than to say so.
#ifdef XTOUCH_DEBUG_TLS
#define XTOUCH_FRAG_TRACE(...)                                  \
    do                                                          \
    {                                                           \
        ConsoleError.printf("[TRACE][FRAG] " __VA_ARGS__);     \
        ConsoleError.println();                                 \
    } while (0)
#else
#define XTOUCH_FRAG_TRACE(...) \
    do                        \
    {                         \
    } while (0)
#endif

// The rooms that asked for the small pieces.
//
// The number is small: the connection of the printer and the connection of
// the bridge of BambuBuddy that stands in its place. A room is put in the
// list when the connection is made ready, and it is taken out when the
// connection is thrown away.
//
// The list is read by the wrap below, which is called by the library of TLS
// in the middle of a handshake, and written by the code that makes the
// connection ready. A room is put in the list before the first handshake and
// it is not taken out in the middle of one, so a word that is half written
// is not read.
#define XTOUCH_TLS_SMALL_ROOMS 4

static void *xtouchTlsSmallRooms[XTOUCH_TLS_SMALL_ROOMS] = {NULL, NULL, NULL, NULL};

extern "C" void xtouch_tls_ask_small_pieces(void *room, int on)
{
    if (room == NULL)
    {
        return;
    }

    for (int i = 0; i < XTOUCH_TLS_SMALL_ROOMS; i++)
    {
        if (xtouchTlsSmallRooms[i] == room)
        {
            if (!on)
            {
                xtouchTlsSmallRooms[i] = NULL;
            }

            return;
        }
    }

    if (!on)
    {
        return;
    }

    for (int i = 0; i < XTOUCH_TLS_SMALL_ROOMS; i++)
    {
        if (xtouchTlsSmallRooms[i] == NULL)
        {
            xtouchTlsSmallRooms[i] = room;

            return;
        }
    }
}

extern "C" int xtouch_tls_wants_small_pieces(void *room)
{
    if (room == NULL)
    {
        return 0;
    }

    for (int i = 0; i < XTOUCH_TLS_SMALL_ROOMS; i++)
    {
        if (xtouchTlsSmallRooms[i] == room)
        {
            return 1;
        }
    }

    return 0;
}

extern "C" int xtouch_tls_must_ask(void *room, int endpoint)
{
    if (endpoint != MBEDTLS_SSL_IS_CLIENT)
    {
        // The page of the setup is a server, and a server does not ask.
        return 0;
    }

    return xtouch_tls_wants_small_pieces(room);
}

extern "C" int xtouch_tls_put_small_pieces(void *room)
{
    if (room == NULL)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    // The pieces of four kilobytes fit in the room of eight kilobytes of the
    // chip, with the room of the answer of the MQTT in it.
    int ret = mbedtls_ssl_conf_max_frag_len((mbedtls_ssl_config *)room,
                                             MBEDTLS_SSL_MAX_FRAG_LEN_4096);

    XTOUCH_FRAG_TRACE("the ask of the pieces of 4096 in the room %p: %d, the room says %d",
                      room, ret, (int)((mbedtls_ssl_config *)room)->mfl_code);

    return ret;
}

// The wrap of the room of TLS.
//
// The library of the chip fills the room of a connection and starts the
// handshake in the same breath: there is no place where the device could say
// "cut the pieces in smaller ones". The link puts this function in front of
// the one of the library, and the ask is put on the room of the connection
// of the printer.
//
// The other connections of the device are left alone: the page of the setup
// is a server, and the places of the internet do not answer the ask.
//
// The wrap is a thing of the program of the chip: the linker of the chip
// knows how to put a function in front of another one, and the linker of the
// host does not. The test of the ask therefore asks the room of the library
// itself, and the program of the chip is the one that is wired.
#if defined(XTOUCH_TLS_WRAP)
extern "C" int __real_mbedtls_ssl_config_defaults(mbedtls_ssl_config *conf, int endpoint,
                                                  int transport, int preset);

extern "C" int __wrap_mbedtls_ssl_config_defaults(mbedtls_ssl_config *conf, int endpoint,
                                                   int transport, int preset)
{
    int ret = __real_mbedtls_ssl_config_defaults(conf, endpoint, transport, preset);

    XTOUCH_FRAG_TRACE("the room %p is filled for the endpoint %d, the room wants %d",
                      conf, endpoint, xtouch_tls_wants_small_pieces(conf));

    if (ret == 0 && xtouch_tls_must_ask(conf, endpoint))
    {
        xtouch_tls_put_small_pieces(conf);
    }

    return ret;
}
#endif
