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

    // The pieces of two kilobytes.
    //
    // The ask is the size of the records that the other side is allowed to
    // send. The other side has to honour it, or the records come in pieces
    // that are too big for the room of the connection. The broker of the
    // printer does honour it: with the ask of two kilobytes it cuts its
    // reports of nine kilobytes into pieces of 2 072 bytes, and without the
    // ask it sends them whole (9 528 bytes), which do not fit in the room.
    //
    // The ask has to answer to two rules, and both of them were measured on
    // the chip and on the broker:
    //
    // 1. The ask cannot be bigger than the smaller of the inward and the
    //    outward length of the room (ssl_internal.h, the definition of
    //    MBEDTLS_TLS_EXT_ADV_CONTENT_LEN). The library refuses a bigger ask,
    //    and it refuses it in silence: the ask is not on the wire, the
    //    broker sends its records whole, and the room refuses them with
    //    -28 928. The outward length is 2 048 bytes here, so the ask of two
    //    kilobytes is the biggest that can be asked for.
    //
    // 2. The ask has to be BIGGER than the biggest message of the handshake
    //    of the other side. This is not a matter of taste: the library of the
    //    chip cannot read a message of the handshake that is split over two
    //    records ("TLS handshake fragmentation not supported", the error
    //    -28 800), and the other side splits the message when it is bigger
    //    than the ask. The certificate of the broker of the printer is 1 608
    //    bytes of the handshake, so an ask of a kilobyte splits it in two
    //    and the handshake dies with it.
    //
    // The two rules leave one value: two kilobytes.
    int ret = mbedtls_ssl_conf_max_frag_len((mbedtls_ssl_config *)room,
                                             MBEDTLS_SSL_MAX_FRAG_LEN_2048);

    XTOUCH_FRAG_TRACE("the ask of the pieces of 2048 in the room %p: %d, the room says %d",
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
