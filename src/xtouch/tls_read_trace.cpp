// The reason why a record of TLS was refused.
//
// See tls_read_trace.h for the story of the ask.
//
// The writing is traced as well, and for the same reason: the core of the
// chip asks the room of the connection to write, and the library of TLS says
// "not yet" when the socket is not ready. The core of the chip asks again
// and again, and the writing waits for the time of the socket to run out
// before it gives up. Nothing says how long the writing waited or why it
// waited, and the device looks broken while it waits.

#include <Arduino.h>

#include <mbedtls/ssl.h>
#include <mbedtls/error.h>

#include "debug.h"
#include "tls_read_trace.h"

#if defined(XTOUCH_TLS_WRAP)

// The rooms that are named.
//
// The list is small: the device has two secure connections that are worth
// naming, the one with the printer and the one with the instance of
// BambuBuddy. The list is read by the wrap below and written by the code that
// makes the connection, and both are made in the task of the user, so a word
// that is half written is not read.
static void *xtouchTlsNamedRooms[XTOUCH_TLS_NAMED_ROOMS] = {NULL, NULL, NULL, NULL};
static const char *xtouchTlsRoomNames[XTOUCH_TLS_NAMED_ROOMS] = {NULL, NULL, NULL, NULL};

extern "C" void xtouch_tls_name_the_room(void *room, const char *name)
{
    if (room == NULL)
    {
        return;
    }

    for (int i = 0; i < XTOUCH_TLS_NAMED_ROOMS; i++)
    {
        if (xtouchTlsNamedRooms[i] == room)
        {
            xtouchTlsRoomNames[i] = name;

            return;
        }
    }

    if (name == NULL)
    {
        return;
    }

    for (int i = 0; i < XTOUCH_TLS_NAMED_ROOMS; i++)
    {
        if (xtouchTlsNamedRooms[i] == NULL)
        {
            xtouchTlsNamedRooms[i] = room;
            xtouchTlsRoomNames[i] = name;

            return;
        }
    }
}

extern "C" const char *xtouch_tls_name_of_the_room(void *room)
{
    if (room == NULL)
    {
        return NULL;
    }

    for (int i = 0; i < XTOUCH_TLS_NAMED_ROOMS; i++)
    {
        if (xtouchTlsNamedRooms[i] == room)
        {
            return xtouchTlsRoomNames[i];
        }
    }

    return NULL;
}

// The reading of the library of the chip.
//
// The core of the chip asks the room of the connection how much there is to
// read, and the question goes through this function. The function says what
// was wrong when the question fails: the library says that a record is not
// good, and the record itself is still in the room at that moment.
extern "C" int __real_mbedtls_ssl_read(mbedtls_ssl_context *ssl, unsigned char *buf, size_t len);

extern "C" int __wrap_mbedtls_ssl_read(mbedtls_ssl_context *ssl, unsigned char *buf, size_t len)
{
    int ret = __real_mbedtls_ssl_read(ssl, buf, len);

    // A room that wants to read or to write is not a failure: the handshake
    // of TLS is made in many pieces, and the pieces that are not ready yet
    // are not a refusal.
    if (ret >= 0 || ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE ||
        ssl == NULL)
    {
        return ret;
    }

    char text[96] = "";
    mbedtls_strerror(ret, text, sizeof(text));

    const char *name = xtouch_tls_name_of_the_room(ssl);

    // The socket of the connection: the core of the chip gives the address of
    // the socket to the library, so the library can be asked for it.
    int socket = -1;

    if (ssl->p_bio != NULL)
    {
        socket = *(int *)ssl->p_bio;
    }

    // The head of the record that is in the room: the type of the record and
    // the length that it says are what the library looked at.
    unsigned type = 0;
    unsigned length = 0;

    if (ssl->in_hdr != NULL)
    {
        type = ssl->in_hdr[0];
        length = ((unsigned)ssl->in_hdr[3] << 8) | ssl->in_hdr[4];
    }

    ConsoleError.printf("[XTouch][TLS] the record of the connection with the %s was refused on the socket %d: "
                        "%d (%s); the state of the room is %d, the type of the record is %u, its length is %u, "
                        "and %u of %u bytes were read\n",
                        name != NULL ? name : "thing", socket, ret, text,
                        (int)ssl->state, type, length,
                        (unsigned)ssl->in_left, (unsigned)ssl->in_msglen);

    return ret;
}

// The writing of the library of the chip.
//
// The writing is asked for by the core of the chip, and the library of TLS
// says "not yet" when the socket is not ready for it. The core of the chip
// then asks again and again, and the writing waits for the time of the socket
// to run out: a writing that waits thirty seconds is a connection that is
// gone, and the device has to know that it is the writing that waits.
//
// The link puts this function in front of the writing of the library of the
// chip.
extern "C" int __real_mbedtls_ssl_write(mbedtls_ssl_context *ssl, const unsigned char *buf, size_t len);

extern "C" int __wrap_mbedtls_ssl_write(mbedtls_ssl_context *ssl, const unsigned char *buf, size_t len)
{
    uint32_t start = millis();

    int ret = __real_mbedtls_ssl_write(ssl, buf, len);

    uint32_t spent = millis() - start;

#ifdef XTOUCH_TLS_ROOM_TRACE
    // A writing that is not ready is not a failure: the socket was not ready
    // for it. The number of the times it happened says whether the device
    // waited a moment or waited half a minute.
    if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE)
    {
        static uint32_t wanted = 0;
        static uint32_t said = 0;
        static uint32_t lastSaid = 0;

        wanted++;

        if (said < 4 || (int32_t)(millis() - lastSaid) > 1000)
        {
            said++;
            lastSaid = millis();

            const char *name = xtouch_tls_name_of_the_room(ssl);
            char text[96] = "";
            mbedtls_strerror(ret, text, sizeof(text));

            ConsoleError.printf("[XTouch][TLS] the writing of the connection with the %s is not ready: "
                                "%d (%s), %u bytes asked, %u ms spent, %u times\n",
                                name != NULL ? name : "thing", ret, text,
                                (unsigned)len, (unsigned)spent, (unsigned)wanted);
        }
    }
    else if (spent > 100)
    {
        // A writing that took a long time and went through: the socket was
        // slow, and the device was waiting for it.
        const char *name = xtouch_tls_name_of_the_room(ssl);

        ConsoleError.printf("[XTouch][TLS] the writing of the connection with the %s took %u ms for %u bytes: %d\n",
                            name != NULL ? name : "thing", (unsigned)spent, (unsigned)len, ret);
    }
#endif

    return ret;
}

#endif
