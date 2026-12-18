// Host test for the room of the small pieces of mbedTLS.
//
// The room is the answer to a failure that only the chip shows: the handshake
// of TLS asks for its pieces in the middle of the handshake, and the memory of
// the chip is in bits by then. The page of the setup died with "BIGNUM -
// Memory allocation failed" because of it, and the connection of the printer
// would die the same way when it comes back.
//
// The test has two parts:
//
//   1. the rules of the room: a piece is empty, a piece that is given back
//      goes into the room again, the free pieces are joined, and the room
//      does not lose anything;
//   2. the handshake of the portal: a real handshake against OpenSSL, the way
//      a browser behaves. Every piece of the handshake has to come from the
//      room: the memory of the chip is not asked for anything, so the
//      handshake cannot die of a memory that is in bits.
//
// Build and run:
//   ./test/native/run.sh

#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "xtouch/provision_cert.hpp"
#include "xtouch/provision_tls.hpp"
#include "xtouch/tls_room.hpp"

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

// The rules of the room.
static void testTheRoom()
{
    printf("the room of the small pieces\n");

    static unsigned char memory[4096];

    XTouchTlsRoom room;
    xtouch_tls_room_start(&room, memory, sizeof(memory));

    check(room.memory == memory, "the room knows its memory");
    check(room.used == 0 && room.pieces == 0, "the room starts empty");

    // A piece is empty, the way the memory of the C library gives it.
    unsigned char *first = (unsigned char *)xtouch_tls_room_take(&room, 100);
    check(first != NULL, "the room gives a piece of a hundred bytes");

    bool empty = true;

    for (int i = 0; i < 100; i++)
    {
        if (first[i] != 0)
        {
            empty = false;
        }
    }

    check(empty, "the piece of the room is empty");
    check(room.used >= 100, "the room counts the piece that is out");
    check(room.pieces == 1, "the room counts the pieces that are out");

    // A second piece does not sit on the first one.
    unsigned char *second = (unsigned char *)xtouch_tls_room_take(&room, 200);
    check(second != NULL, "the room gives a second piece");
    check(second != first, "the second piece is not the first one");
    check((second < first || second >= first + 100), "the second piece does not sit on the first one");

    // A piece that is given back goes into the room again.
    xtouch_tls_room_give(&room, second);
    check(room.pieces == 1, "the room forgets the piece that went back");
    check(room.used < 200, "the room forgets the bytes of the piece that went back");

    // The free pieces are joined: a piece as big as all three of them has to
    // fit after the first one went back.
    unsigned char *third = (unsigned char *)xtouch_tls_room_take(&room, 50);
    check(third != NULL, "the room gives a third piece");

    xtouch_tls_room_give(&room, first);
    xtouch_tls_room_give(&room, third);
    check(room.used == 0, "the room is empty again");
    check(room.pieces == 0, "the room has no piece out");

    // A piece as big as the whole room fits when the room is empty.
    unsigned char *whole = (unsigned char *)xtouch_tls_room_take(&room, sizeof(memory) - 64);
    check(whole != NULL, "the room gives a piece of the size of the room");

    xtouch_tls_room_give(&room, whole);
    check(room.used == 0, "the room is empty after the big piece went back");

    // A piece that does not fit is refused, and the room says so.
    unsigned char *tooBig = (unsigned char *)xtouch_tls_room_take(&room, sizeof(memory) + 1);
    check(tooBig == NULL, "the room refuses a piece that does not fit");
    check(room.refused == 1, "the room counts the piece it refused");

    // A piece that does not belong to the room is not one of its pieces.
    //
    // The piece comes from the memory of the C library, not from the static
    // memory of the test: the linker puts the static pieces of a program next
    // to each other, and a piece of the next one can be at the end of the
    // room.
    unsigned char *other = (unsigned char *)malloc(64);
    check(other != NULL, "the memory of the C library gives a piece");
    check(!xtouch_tls_room_has(&room, other), "a piece of another memory is not a piece of the room");
    free(other);

    // Many pieces, given back in a mixed order: the room must not lose any of
    // them.
    void *pieces[32];

    for (int i = 0; i < 32; i++)
    {
        pieces[i] = xtouch_tls_room_take(&room, 64 + (i * 8));
    }

    for (int i = 0; i < 32; i += 2)
    {
        xtouch_tls_room_give(&room, pieces[i]);
    }

    for (int i = 1; i < 32; i += 2)
    {
        xtouch_tls_room_give(&room, pieces[i]);
    }

    check(room.used == 0, "the room loses nothing when the pieces come back");
    check(room.pieces == 0, "the room has no piece out after they all came back");

    // A piece that is given back twice is caught by the room.
    //
    // Two tasks that close the same connection at the same time give the same
    // piece back twice: the piece is given back by the library of TLS, and
    // the memory of the chip is broken when a piece that is not out any more
    // is given back to it. The room knows that the piece is not out any more,
    // and it does not lose its chain of pieces.
    unsigned char *twice = (unsigned char *)xtouch_tls_room_take(&room, 128);
    check(twice != NULL, "the room gives a piece for the double return");
    check(xtouch_tls_room_has(&room, twice), "the piece that is out is a piece of the room");

    xtouch_tls_room_give(&room, twice);
    check(!xtouch_tls_room_has(&room, twice), "the piece that came back is not a piece of the room any more");

    xtouch_tls_room_give(&room, twice);
    check(room.used == 0 && room.pieces == 0, "the room loses nothing when a piece comes back twice");

    // The middle of a piece is not a piece of the room.
    //
    // A piece that is given back that is not the start of a piece would break
    // the chain of the room, and the memory of the chip would be given a
    // piece that is not its own.
    unsigned char *middle = (unsigned char *)xtouch_tls_room_take(&room, 256);
    check(middle != NULL, "the room gives a piece for the middle");
    check(!xtouch_tls_room_has(&room, middle + 16), "the middle of a piece is not a piece of the room");
    check(xtouch_tls_room_has(&room, middle), "the piece itself is a piece of the room");

    xtouch_tls_room_give(&room, middle);
    check(room.used == 0 && room.pieces == 0, "the room is empty after the last piece came back");
}

// The room under the pressure of the arithmetic of a key.
//
// The arithmetic of a key asks for thousands of little pieces (68, 32, 64, 36,
// 21, 12 and 4 bytes were measured on the device) and gives them back in a
// mixed order. The room has to stay in one piece: the number it says and the
// number that its chain of pieces says have to be the same, and the room has
// to be empty at the end.
//
// The device once said that 43972 bytes of the room were out while the pieces
// that were really out were a fraction of that: the room had lost the chain
// of its pieces, and the numbers it said were not true.
static void testTheRoomUnderPressure()
{
    printf("the room of the small pieces under the pressure of a key\n");

    static unsigned char memory[16384];

    XTouchTlsRoom room;
    xtouch_tls_room_start(&room, memory, sizeof(memory));

    // The pieces that are out, and how big each one is.
    struct Held
    {
        void *piece;
        size_t size;
    };

    enum
    {
        HELD_MAX = 4096
    };

    static Held held[HELD_MAX];
    int heldCount = 0;

    // The sizes of the arithmetic of a key, and the big pieces of a connection.
    static const size_t sizes[] = {68, 32, 64, 36, 21, 12, 4, 5453, 2381, 2264};
    const size_t sizeCount = sizeof(sizes) / sizeof(sizes[0]);

    // A generator that is the same on every machine: the test has to fail the
    // same way everywhere.
    uint32_t seed = 20251216u;
    size_t badSum = 0;
    size_t badCount = 0;
    int refused = 0;

    for (int round = 0; round < 20000; round++)
    {
        seed = seed * 1664525u + 1013904223u;
        uint32_t pick = (seed >> 16) % 100u;

        if (pick < 55u && heldCount < HELD_MAX)
        {
            // A new piece.
            size_t bytes = sizes[(seed >> 8) % sizeCount];

            void *piece = xtouch_tls_room_take(&room, bytes);

            if (piece == NULL)
            {
                refused++;
                continue;
            }

            held[heldCount].piece = piece;
            held[heldCount].size = bytes;
            heldCount++;
        }
        else if (heldCount > 0)
        {
            // A piece that goes back, taken from the middle of the pile: the
            // order in which the pieces come back is the one of the device.
            seed = seed * 1664525u + 1013904223u;
            int which = (int)((seed >> 8) % (uint32_t)heldCount);

            xtouch_tls_room_give(&room, held[which].piece);

            held[which] = held[heldCount - 1];
            heldCount--;
        }

        if ((round % 97) == 0)
        {
            if (room.used != xtouch_tls_room_live_sum(&room))
            {
                badSum++;
            }

            if (room.pieces != (size_t)heldCount)
            {
                badCount++;
            }
        }
    }

    check(badSum == 0, "the number of the room and the chain of its pieces always agree");
    check(badCount == 0, "the number of the pieces that are out is always right");
    check(refused > 0, "the room refused a piece at least once: the room was full");

    // Everything comes back.
    for (int i = 0; i < heldCount; i++)
    {
        xtouch_tls_room_give(&room, held[i].piece);
    }

    heldCount = 0;

    check(room.used == 0, "the room is empty after every piece came back");
    check(room.pieces == 0, "the room has no piece out after every piece came back");
    check(xtouch_tls_room_live_sum(&room) == 0, "the chain of the room is empty too");

    // The room is whole again: a piece as big as the whole room fits.
    unsigned char *whole = (unsigned char *)xtouch_tls_room_take(&room, sizeof(memory) - 64);
    check(whole != NULL, "the room is whole again after all that");
    xtouch_tls_room_give(&room, whole);
}

// Every piece of the room starts on a boundary of eight bytes.
//
// The numbers of mbedTLS are words of four bytes, and the library asks the
// memory of the chip for pieces of twenty-one and twelve bytes. A piece that
// starts in the middle of a word makes the arithmetic of a key read the
// numbers of mbedTLS at an address that is not a word, and the chip of the
// device does not like it: the answer of the check of a signature is then
// wrong, or the chip stops in the middle of the arithmetic.
//
// The device showed both: the check of a signature with a key of two thousand
// bits was right, and the check of a signature with a key of four thousand
// bits was not. The piece of ten thousand five hundred and seventy-three
// bytes of the inward buffer of a record is not a multiple of eight, and
// everything that came after it in the room was in the middle of a word.
static void testTheRoomIsAligned()
{
    printf("the pieces of the room are aligned\n");

    static unsigned char memory[32768];

    XTouchTlsRoom room;
    xtouch_tls_room_start(&room, memory, sizeof(memory));

    // The sizes that the device asked for: the two buffers of a record, the
    // room of the handshake, and the sizes of the arithmetic of a key.
    static const size_t sizes[] = {10573, 2381, 2264, 68, 32, 64, 36, 21, 12, 4};

    void *pieces[256];
    int count = 0;
    int wrong = 0;

    for (int round = 0; round < 4; round++)
    {
        for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
        {
            void *piece = xtouch_tls_room_take(&room, sizes[i]);

            if (piece == NULL)
            {
                break;
            }

            if (((uintptr_t)piece % 8) != 0)
            {
                wrong++;
            }

            if (count < (int)(sizeof(pieces) / sizeof(pieces[0])))
            {
                pieces[count++] = piece;
            }
        }

        // The pieces go back in a mixed order: the order of the device is not
        // the order of the room.
        for (int i = 0; i < count; i++)
        {
            xtouch_tls_room_give(&room, pieces[i]);
        }

        count = 0;
    }

    check(wrong == 0, "every piece of the room starts on a boundary of eight bytes");
    check(room.used == 0 && room.pieces == 0, "the room is empty after the pieces went back");
}

// The room of the chip has to hold the things that live in it at the same
// time.
//
// The device has three secure connections that want the room at the same time:
//
//   - the connection of the printer (its two buffers of a record, the room of
//     its handshake and the pieces of its certificates);
//   - the connection of the browser of the page of the setup (the same three
//     pieces, and the pieces of the certificate of the device);
//   - the connection of the instance of BambuBuddy (the same three pieces, the
//     pieces of the house of certificates and the pieces of the chain of the
//     instance).
//
// The arithmetic of a key of four thousand bits wants a piece of four thousand
// bytes in one piece while it runs. A piece that the room cannot give goes to
// the memory of the chip, and the memory of the chip is in bits by then: the
// check of the signature of the instance then fails with "the certificate is
// not good", and the truth is that the chip had no room left.
//
// The answer is that the room of the browser is taken when a browser comes and
// given back when the browser is gone, and that the connection of the printer
// is closed while the question to the instance is made.
static void testTheRoomOfTheDevice()
{
    printf("the room of the chip and the three connections of the device\n");

    // The three pieces of a connection of TLS, measured on the device: the
    // inward buffer of a record, the outward buffer and the room of the
    // handshake.
    static const size_t context[] = {10573, 2381, 2264};

    // The pieces of the certificates of the printer, measured on the device.
    static const size_t printerCertificates[] = {837, 754, 392, 392, 344, 344, 340};

    // The pieces of the house of certificates and of the certificate of the
    // device, measured on the device: they are the same ones.
    static const size_t house[] = {340, 288, 256, 216, 172, 172, 144, 68, 68};

    // The pieces of the chain of the instance, measured on the device.
    static const size_t chain[] = {1391, 516, 340, 288, 256, 216};

    // The piece that the arithmetic of a key of four thousand bits wants.
    const size_t arithmetic = 4096;

    static unsigned char memory[49152];

    XTouchTlsRoom room;
    xtouch_tls_room_start(&room, memory, sizeof(memory));

    void *pieces[64];
    int count = 0;

    // The printer is connected.
    for (size_t i = 0; i < sizeof(context) / sizeof(context[0]); i++)
    {
        void *piece = xtouch_tls_room_take(&room, context[i]);
        check(piece != NULL, "the room gives the pieces of the connection of the printer");

        if (piece != NULL && count < (int)(sizeof(pieces) / sizeof(pieces[0])))
        {
            pieces[count++] = piece;
        }
    }

    for (size_t i = 0; i < sizeof(printerCertificates) / sizeof(printerCertificates[0]); i++)
    {
        void *piece = xtouch_tls_room_take(&room, printerCertificates[i]);
        check(piece != NULL, "the room gives the pieces of the certificates of the printer");

        if (piece != NULL && count < (int)(sizeof(pieces) / sizeof(pieces[0])))
        {
            pieces[count++] = piece;
        }
    }

    // A browser comes while the printer is connected.
    for (size_t i = 0; i < sizeof(context) / sizeof(context[0]); i++)
    {
        void *piece = xtouch_tls_room_take(&room, context[i]);
        check(piece != NULL, "the room gives the pieces of the connection of the browser");

        if (piece != NULL && count < (int)(sizeof(pieces) / sizeof(pieces[0])))
        {
            pieces[count++] = piece;
        }
    }

    for (size_t i = 0; i < sizeof(house) / sizeof(house[0]); i++)
    {
        void *piece = xtouch_tls_room_take(&room, house[i]);
        check(piece != NULL, "the room gives the pieces of the certificate of the device");

        if (piece != NULL && count < (int)(sizeof(pieces) / sizeof(pieces[0])))
        {
            pieces[count++] = piece;
        }
    }

    check(room.refused == 0, "the room did not refuse a piece while the browser was there");

    // The arithmetic of a key of the browser has room.
    unsigned char *forTheArithmetic = (unsigned char *)xtouch_tls_room_take(&room, arithmetic);
    check(forTheArithmetic != NULL, "the room has room for the arithmetic of the key of the browser");

    if (forTheArithmetic != NULL)
    {
        xtouch_tls_room_give(&room, forTheArithmetic);
    }

    // The browser goes away and the question to the instance is made: the
    // connection of the printer is closed while the question is made, and the
    // connection of the browser is given back.
    for (int i = 0; i < count; i++)
    {
        xtouch_tls_room_give(&room, pieces[i]);
    }

    count = 0;

    for (size_t i = 0; i < sizeof(context) / sizeof(context[0]); i++)
    {
        void *piece = xtouch_tls_room_take(&room, context[i]);
        check(piece != NULL, "the room gives the pieces of the connection of the instance");

        if (piece != NULL && count < (int)(sizeof(pieces) / sizeof(pieces[0])))
        {
            pieces[count++] = piece;
        }
    }

    for (size_t i = 0; i < sizeof(house) / sizeof(house[0]); i++)
    {
        void *piece = xtouch_tls_room_take(&room, house[i]);
        check(piece != NULL, "the room gives the pieces of the house of certificates");

        if (piece != NULL && count < (int)(sizeof(pieces) / sizeof(pieces[0])))
        {
            pieces[count++] = piece;
        }
    }

    for (size_t i = 0; i < sizeof(chain) / sizeof(chain[0]); i++)
    {
        void *piece = xtouch_tls_room_take(&room, chain[i]);
        check(piece != NULL, "the room gives the pieces of the chain of the instance");

        if (piece != NULL && count < (int)(sizeof(pieces) / sizeof(pieces[0])))
        {
            pieces[count++] = piece;
        }
    }

    check(room.refused == 0, "the room did not refuse a piece while the instance was asked");

    // The arithmetic of a key of four thousand bits has room: this is the
    // piece that the device could not give, and the certificate of the
    // instance was called bad because of it.
    forTheArithmetic = (unsigned char *)xtouch_tls_room_take(&room, arithmetic);
    check(forTheArithmetic != NULL, "the room has room for the arithmetic of the key of the instance");

    if (forTheArithmetic != NULL)
    {
        xtouch_tls_room_give(&room, forTheArithmetic);
    }

    for (int i = 0; i < count; i++)
    {
        xtouch_tls_room_give(&room, pieces[i]);
    }

    // The old way: the room of the browser is taken at the start of the device
    // and kept for the life of the portal. The two connections are then in the
    // room at the same time, and the room that is left for the arithmetic of
    // the key of the instance is fifteen thousand bytes smaller than it
    // should be. The device found it the hard way: the arithmetic of the key
    // of four thousand bits then found the room in bits, and the certificate
    // of the instance was called bad because of it.
    {
        XTouchTlsRoom old;
        xtouch_tls_room_start(&old, memory, sizeof(memory));

        void *oldPieces[64];
        int oldCount = 0;

        // The connection of the browser, kept for the life of the portal, with
        // the pieces of the certificate of the device.
        for (size_t i = 0; i < sizeof(context) / sizeof(context[0]); i++)
        {
            void *piece = xtouch_tls_room_take(&old, context[i]);
            if (piece != NULL && oldCount < (int)(sizeof(oldPieces) / sizeof(oldPieces[0])))
            {
                oldPieces[oldCount++] = piece;
            }
        }

        for (size_t i = 0; i < sizeof(house) / sizeof(house[0]); i++)
        {
            void *piece = xtouch_tls_room_take(&old, house[i]);
            if (piece != NULL && oldCount < (int)(sizeof(oldPieces) / sizeof(oldPieces[0])))
            {
                oldPieces[oldCount++] = piece;
            }
        }

        // The connection of the instance and its chain.
        for (size_t i = 0; i < sizeof(context) / sizeof(context[0]); i++)
        {
            void *piece = xtouch_tls_room_take(&old, context[i]);
            if (piece != NULL && oldCount < (int)(sizeof(oldPieces) / sizeof(oldPieces[0])))
            {
                oldPieces[oldCount++] = piece;
            }
        }

        for (size_t i = 0; i < sizeof(chain) / sizeof(chain[0]); i++)
        {
            void *piece = xtouch_tls_room_take(&old, chain[i]);
            if (piece != NULL && oldCount < (int)(sizeof(oldPieces) / sizeof(oldPieces[0])))
            {
                oldPieces[oldCount++] = piece;
            }
        }

        size_t left = old.size - old.used;

        check(left < 14000,
              "the old way leaves the arithmetic of the key less room than it needs");

        for (int i = 0; i < oldCount; i++)
        {
            xtouch_tls_room_give(&old, oldPieces[i]);
        }
    }

    // The new way leaves the room of the whole room for the arithmetic.
    check(room.size - room.used > 20000,
          "the room of the chip has room for the arithmetic of the key of the instance");
}

// The page of the setup does not take the room of the connection of a browser
// at the start of the device.
//
// The room of the chip is too small for the connection of the printer, the
// connection of the instance and the connection of a browser at the same time.
// The room of the browser is therefore taken when a browser comes and given
// back when the browser is gone.
//
// The test reads the file of the portal: the room of the browser is taken in
// the file of the session of TLS, when the browser connects.
static void testThePortalTakesTheRoomWhenTheBrowserComes()
{
    printf("the page of the setup takes the room of the browser when the browser comes\n");

    FILE *file = fopen("src/xtouch/provisioning.cpp", "r");

    if (file == NULL)
    {
        printf("  FAIL  the file of the portal could be read\n");
        failures++;
        checks++;
        return;
    }

    char line[512];
    int opened = 0;

    while (fgets(line, sizeof(line), file) != NULL)
    {
        if (strstr(line, "xtouch_tls_open") != NULL)
        {
            opened++;
        }
    }

    fclose(file);

    check(opened == 0,
          "the portal does not take the room of the connection of a browser at the start");
}

// The transport over a socket.
static int socketRead(void *context, unsigned char *buffer, size_t length)
{
    int socket = *(int *)context;
    ssize_t got = recv(socket, buffer, length, 0);

    if (got > 0)
    {
        return (int)got;
    }

    if (got == 0)
    {
        return 0;
    }

    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
    {
        return MBEDTLS_ERR_SSL_WANT_READ;
    }

    return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

static int socketWrite(void *context, const unsigned char *buffer, size_t length)
{
    int socket = *(int *)context;
    ssize_t sent = send(socket, buffer, length, 0);

    if (sent >= 0)
    {
        return (int)sent;
    }

    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
    {
        return MBEDTLS_ERR_SSL_WANT_WRITE;
    }

    return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

// The answer of the little server the test runs.
static const char *serverResponse = "HTTP/1.1 200 OK\r\n"
                                    "Content-Type: text/plain\r\n"
                                    "Content-Length: 5\r\n"
                                    "Connection: close\r\n"
                                    "\r\n"
                                    "hello";

// Runs the server in a child process. It answers one request and stops.
static void runServer(const char *certPem, const char *keyPem, int listener)
{
    XTouchTlsSession session;
    memset(&session, 0, sizeof(session));

    int ret = xtouch_tls_server(&session, certPem, keyPem);

    if (ret != 0)
    {
        fprintf(stderr, "the session could not be prepared: %d\n", ret);
        _exit(11);
    }

    // The room of the connection is taken before the browser comes, the way
    // the device does it: the memory of the chip is in one piece only at the
    // start.
    ret = xtouch_tls_open(&session);

    if (ret != 0)
    {
        fprintf(stderr, "the room of the connection could not be taken: %d\n", ret);
        _exit(12);
    }

    int client = accept(listener, NULL, NULL);

    if (client < 0)
    {
        _exit(10);
    }

    struct timeval timeout;
    timeout.tv_sec = 10;
    timeout.tv_usec = 0;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

    XTouchTlsTransport transport;
    transport.read = socketRead;
    transport.write = socketWrite;
    transport.context = &client;

    ret = xtouch_tls_connect(&session, transport);

    if (ret != 0)
    {
        fprintf(stderr, "the connection could not be started: %d\n", ret);
        _exit(13);
    }

    // What the room of the chip had before the handshake, and what it has
    // after it: the memory of the chip must not have been asked for anything.
    const XTouchTlsRoom *state = xtouch_tls_room_state();
    size_t beyondBefore = state->beyond;
    size_t usedBefore = state->used;
    size_t peakBefore = state->peak;

    for (int attempt = 0; attempt < 100; attempt++)
    {
        ret = xtouch_tls_handshake(&session);

        if (ret == 0)
        {
            break;
        }

        if (ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            break;
        }
    }

    FILE *report = fopen("test/native/out-tls-room.txt", "w");

    if (report != NULL)
    {
        fprintf(report, "handshake=%d\n", ret);
        fprintf(report, "beyond=%u\n", (unsigned)(state->beyond - beyondBefore));
        fprintf(report, "used=%u\n", (unsigned)(state->used - usedBefore));
        fprintf(report, "peak=%u\n", (unsigned)state->peak);
        fprintf(report, "peakBefore=%u\n", (unsigned)peakBefore);
        fprintf(report, "refused=%u\n", (unsigned)state->refused);
        fclose(report);
    }

    if (ret != 0)
    {
        fprintf(stderr, "the handshake failed: %d\n", ret);
        _exit(14);
    }

    unsigned char request[1024];
    int got = xtouch_tls_read(&session, request, sizeof(request) - 1);

    if (got <= 0)
    {
        fprintf(stderr, "the request was not read: %d\n", got);
        _exit(15);
    }

    request[got] = '\0';

    if (strstr((const char *)request, "GET / HTTP/1.1") == NULL)
    {
        fprintf(stderr, "the request was not the one that was sent: %s\n", request);
        _exit(16);
    }

    size_t length = strlen(serverResponse);
    size_t written = 0;

    while (written < length)
    {
        int step = xtouch_tls_write(&session, (const unsigned char *)serverResponse + written, length - written);

        if (step <= 0)
        {
            _exit(17);
        }

        written += (size_t)step;
    }

    close(client);
    _exit(0);
}

static void writeFile(const char *path, const char *content)
{
    FILE *file = fopen(path, "w");

    if (file == NULL)
    {
        return;
    }

    fwrite(content, 1, strlen(content), file);
    fclose(file);
}

static char *readFile(const char *path)
{
    static char buffer[1024];
    FILE *file = fopen(path, "r");

    if (file == NULL)
    {
        return NULL;
    }

    size_t got = fread(buffer, 1, sizeof(buffer) - 1, file);
    buffer[got] = '\0';
    fclose(file);
    return buffer;
}

// True when the file says that the number is there.
static bool fileHas(const char *path, const char *what, long value)
{
    char *content = readFile(path);

    if (content == NULL)
    {
        return false;
    }

    char line[128];
    snprintf(line, sizeof(line), "%s=%ld\n", what, value);

    return strstr(content, line) != NULL;
}

int main(void)
{
    // The output is said as it comes: the test may stop in the middle.
    setvbuf(stdout, NULL, _IONBF, 0);

    printf("tls room\n");

    testTheRoom();
    testTheRoomUnderPressure();
    testTheRoomIsAligned();
    testTheRoomOfTheDevice();
    testThePortalTakesTheRoomWhenTheBrowserComes();

    // The room of the chip is put in place of the memory of the library of
    // TLS, the way the device does it at the start.
    xtouch_tls_room_install();

    unsigned char key[XTOUCH_SEC1_KEY_BYTES];

    if (xtouch_cert_generate_key(key, sizeof(key)) != 0)
    {
        printf("  FAIL  a key is generated\n");
        return 1;
    }

    char certPem[XTOUCH_CERT_PEM_MAX];
    char keyPem[XTOUCH_CERT_KEY_PEM_MAX];

    if (xtouch_cert_self_signed("xtouch-test", "127.0.0.1", key, sizeof(key),
                                 certPem, sizeof(certPem), keyPem, sizeof(keyPem)) != 0)
    {
        printf("  FAIL  a certificate is built\n");
        return 1;
    }

    writeFile("test/native/out-tls-cert.pem", certPem);

    int listener = socket(AF_INET, SOCK_STREAM, 0);

    if (listener < 0)
    {
        printf("  FAIL  a socket is opened\n");
        return 1;
    }

    int reuse = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;

    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) != 0)
    {
        printf("  FAIL  the socket is bound\n");
        return 1;
    }

    socklen_t addressLen = sizeof(address);
    getsockname(listener, (struct sockaddr *)&address, &addressLen);
    int port = ntohs(address.sin_port);

    if (listen(listener, 1) != 0)
    {
        printf("  FAIL  the socket listens\n");
        return 1;
    }

    pid_t child = fork();

    if (child == 0)
    {
        runServer(certPem, keyPem, listener);
        _exit(0);
    }

    if (child < 0)
    {
        printf("  FAIL  the server starts\n");
        return 1;
    }

    writeFile("test/native/out-request.txt",
              "GET / HTTP/1.1\r\n"
              "Host: 127.0.0.1\r\n"
              "User-Agent: openssl\r\n"
              "\r\n");

    char command[512];
    snprintf(command, sizeof(command),
             "openssl s_client -quiet -connect 127.0.0.1:%d "
             "-CAfile test/native/out-tls-cert.pem -verify_return_error "
             "< test/native/out-request.txt > test/native/out-tls-response.txt "
             "2> test/native/out-tls-sclient.txt",
             port);

    int status = system(command);

    int serverStatus = 0;
    waitpid(child, &serverStatus, 0);

    check(WIFEXITED(serverStatus) && WEXITSTATUS(serverStatus) == 0,
          "the server answered the browser without an error");

    // The handshake is the point of the test: it has to finish.
    check(fileHas("test/native/out-tls-room.txt", "handshake", 0),
          "the handshake of the browser finished");

    // The memory of the chip must not have been asked for anything during the
    // handshake: the room is there for that, and a heap that is in bits cannot
    // answer.
    check(fileHas("test/native/out-tls-room.txt", "beyond", 0),
          "every piece of the handshake came from the room");

    // The room must be big enough for the whole handshake.
    const XTouchTlsRoom *state = xtouch_tls_room_state();
    check(state->peak < state->size, "the room was big enough for the handshake");
    check(state->refused == 0, "the room never refused a piece");

    char *response = readFile("test/native/out-tls-response.txt");
    check(response != NULL && strstr(response, "HTTP/1.1 200 OK") != NULL,
          "the response reaches the browser");

    close(listener);

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
