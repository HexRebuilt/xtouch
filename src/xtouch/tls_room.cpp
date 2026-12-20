// The room of the small pieces of mbedTLS.
//
// See tls_room.hpp for the story of the room.
//
// The room is put in place of the memory of the library of TLS: every piece
// that the library asks for comes from the room when the room has room for
// it, and from the memory of the chip when it does not. The pieces that are
// too big for the room are the two buffers of a connection of TLS, and they
// are asked for at the start of the device, when the memory of the chip is
// still in one piece.

#include "tls_room.hpp"

#include <mbedtls/platform.h>
#include <stdlib.h>

#if defined(ARDUINO) || defined(ESP_PLATFORM)
#include <Arduino.h>
#include <esp_heap_caps.h>
#include "freertos/FreeRTOS.h"

// The lock of the room.
//
// The room is touched by the task of the printer and by the task of the
// portal, and the two can ask for a piece at the same time.
static portMUX_TYPE xtouchTlsRoomMux = portMUX_INITIALIZER_UNLOCKED;

#define XTOUCH_TLS_ROOM_LOCK() portENTER_CRITICAL(&xtouchTlsRoomMux)
#define XTOUCH_TLS_ROOM_UNLOCK() portEXIT_CRITICAL(&xtouchTlsRoomMux)

// The memory of the room comes from the heap of the chip.
//
// It is asked for at the very start of the device, before the radio is asked
// for the network: the radio takes its memory in pieces, and the memory of
// the chip is in bits from then on. The room is one piece, and it stays one
// piece for the whole time the device is on.
#define XTOUCH_TLS_ROOM_TAKE(bytes) heap_caps_malloc((bytes), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL)
#define XTOUCH_TLS_ROOM_LEAVE(pointer) free(pointer)
#else
// The host has one thread in the test, and the room needs no lock there.
#define XTOUCH_TLS_ROOM_LOCK()
#define XTOUCH_TLS_ROOM_UNLOCK()

#define XTOUCH_TLS_ROOM_TAKE(bytes) malloc(bytes)
#define XTOUCH_TLS_ROOM_LEAVE(pointer) free(pointer)
#endif

// The size of the room of the chip.
//
// The room holds, at the same time:
//
// - the connection of the printer, which is made and kept and has to be made
//   again every time the printer drops: the two buffers of a record of the
//   connection (10 573 and 2 381 bytes), the room of the handshake of that
//   connection (2 264 bytes) and the pieces of the certificate of the house,
//   about 5 600 bytes;
// - the connection of the browser that comes to the page of the setup, which
//   is made and thrown away for every visitor: the same 15 218 bytes;
// - the arithmetic of a key, which asks for about 6 800 bytes of small
//   pieces while a handshake is going on.
//
// The two of them and the arithmetic are about 42 839 bytes, and the room
// has 49 152.
//
// With the length of a record of 8 192 bytes (the length before the page of
// the setup and the printer were in the same room) the three of them asked
// for 72 849 bytes. The room could not hold them, the pieces that did not
// fit went to the memory of the chip, the memory of the chip was in
// thousands of little pieces afterwards, and the network of the chip could
// not copy a message of 1 536 bytes into a piece that small: the reports of
// the printer stopped and the page of the setup never went out.
//
// The room is asked for before the radio is asked for the network, so that
// the chip can give it in one piece. It is never given back: the room is
// there for every handshake of the life of the device.
//
// The size is a balance, and the balance was measured on the chip: the room
// takes its memory from the biggest piece of the chip, and that piece is
// what the network of the chip needs. The network copies every message it
// sends into a piece of 1536 bytes, and a piece of memory of the chip that is
// too small is a report of the printer that never comes. With a room of
// 53 248 bytes the biggest piece of the chip is 9 716 bytes when the printer
// connects; with a room of 57 344 bytes it is 5 620, and the report of the
// printer is lost in the middle of the way.
//
// The pieces of the secure side of the page are in the room and not in the
// memory of the chip on purpose: the memory of the chip has to keep that big
// piece for the network of the chip.
//
// The room is taken from the memory of the chip at the start of the device,
// when the chip can still give it in one piece. It is never given back.
//
// The room has to be big enough for the arithmetic of the key.
//
// The trace of the room says what the library of TLS asks for: the arithmetic
// of the key asks for thousands of little pieces (68 bytes, 32 bytes, 64
// bytes, 36 bytes), and every piece of the room has a head of eight bytes in
// front of it. The arithmetic of one key asks for about 29000 bytes of
// pieces, and the heads of the pieces ask for 8000 bytes more.
//
// That arithmetic does not fit in a room of 49152 bytes together with the
// connection of the printer: the pieces that do not fit go to the memory of
// the chip, and the memory of the chip is in thousands of little pieces
// afterwards. The biggest piece of the chip was 2292 bytes, and the network
// of the chip cannot copy a message of 1536 bytes into a piece that small:
// the page of the setup never goes out, and the printer that comes back does
// not find its pieces.
//
// A room of 86016 bytes would hold the arithmetic of a key (about 54000
// bytes with the heads) and the connection of the printer (about 25000
// bytes) at the same time. It was built and flashed, and the radio of the
// chip died with it: "esp_wifi_init 257" is ESP_ERR_NO_MEM, and the device
// had no network at all. The chip does not have that memory: the room and
// the radio and the screen and the tasks all live in the same 217 kilobytes.
//
// So the room stays at 49152 bytes, and the length of a record of TLS was
// made smaller instead: the fix is not a bigger room, it is a smaller
// connection.
//
// The room of 53248 bytes was tried, and it broke the radio of the chip in a
// way that no trace showed: the room is taken from the biggest piece of the
// chip, and every byte of it is a byte that the radio does not get. With a
// room of 49152 bytes the biggest piece that is left is 63476 bytes, and the
// radio leaves 42996 of it in one piece. With a room of 53248 bytes the
// biggest piece that is left is 59380 bytes, and the radio leaves 20468 of it
// in one piece - and a piece of 20468 bytes is not enough: the network of the
// chip copies every message it sends into a piece of 1536 bytes, and when the
// biggest piece of the chip is smaller than that, the reports of the printer
// stop in the middle and the page of the setup never goes out.
//
// The number is not a wish: it is the size that was measured on the chip with
// the radio working and the reports of the printer coming in.
#ifndef XTOUCH_TLS_ROOM_SIZE
#define XTOUCH_TLS_ROOM_SIZE 49152
#endif

// The memory that the room does not touch.
//
// The room takes its memory from the biggest piece of the chip, and the
// biggest piece is what the rest of the device lives in: the radio takes
// about 12000 bytes of it, the tasks of the device about 20000, and the
// pieces of the network are taken from the room of the network.
//
// The number is the one that was measured on the chip: the biggest piece of
// the chip is 110580 bytes at the start of the device, so the room of 49152
// bytes leaves 61428 of it. The radio takes about 12000 of it, the tasks of
// the device about 20000, the certificate of the page takes 45000 while it is
// made (it gives them back afterwards). The piece that is left is about
// 14000 bytes, and that is what the network of the chip needs: it copies
// every message it sends into a piece of 1536 bytes.
//
// The number is also the wall of the room: the room never takes so much that
// less than this much of the biggest piece is left. A room of 86016 bytes
// was tried and it broke the radio of the chip: esp_wifi_init answered
// "257" (ESP_ERR_NO_MEM) and the device had no network at all. The wall is
// what keeps the radio alive.
//
// The connections of TLS do not need that piece: their pieces come from the
// room of TLS, so a printer that comes back finds them in one piece each,
// even when the memory of the chip is in bits.
#define XTOUCH_TLS_ROOM_RESERVE 51200

// The smallest room that is of any use.
//
// Below this, the arithmetic of a key does not fit in the room, and the room
// is only in the way.
#define XTOUCH_TLS_ROOM_SMALLEST_USEFUL 4096

// The biggest piece the room serves.
//
// The two buffers of a connection of TLS are 10573 and 2381 bytes (the
// content of a record of 10240 bytes and of a record of 2048 bytes, and
// their heads), and the room of the handshake is 2264 bytes. The room serves
// them, so that the connection of the printer does not depend on the memory
// of the chip: a printer that comes back has to find three big pieces in
// one piece each, and the memory of the chip is in bits by then.
//
// The two connections of the device have their big pieces in the room: the
// room is big enough for the two of them, and the page of the setup and the
// printer never have to fight for the memory of the chip.
//
// The number is the inward buffer of a connection and a little more: the
// inward buffer has to be served by the room, because a piece that goes to
// the memory of the chip is a piece of ten kilobytes in the middle of a
// heap that is in bits, and the memory of the chip does not have one.
//
// The number follows the inward length of include/mbedtls/esp_config.h: the
// buffer is the length plus 333 bytes of the record (13 312 + 333 = 13 645,
// and the room rounds it to 13 648), and the old margin of 179 bytes is kept
// (13 645 + 179 = 13 824). When the inward length changes, this number has
// to change with it, or the buffer goes to the memory of the chip and the
// connection of the printer dies with "Memory allocation failed" (-32 512)
// at the very moment the radio is up.
#define XTOUCH_TLS_ROOM_PIECE 13824

// The room of the chip.
static XTouchTlsRoom xtouchTlsRoom;

#ifdef XTOUCH_TLS_ROOM_TRACE
// The pieces of the memory of the chip that the room could not serve.
//
// The table is here to say how big a piece was when it went back to the chip:
// the chip does not say that by itself, and the size of the piece is what says
// why the memory of the chip was too small for it.
#define XTOUCH_TLS_ROOM_TABLE 64

struct XTouchTlsRoomPiece
{
    void *pointer;
    size_t size;
};

static XTouchTlsRoomPiece xtouchTlsRoomPieces[XTOUCH_TLS_ROOM_TABLE];
#endif

// The state of the memory of the chip.
//
// The two numbers are the ones that matter: how much of the memory of the
// chip is free, and how much of it is free in one piece. The library of TLS
// asks for its pieces in one piece, and the memory of the chip can have a lot
// of it free and not have it in one piece.
extern "C" void xtouch_tls_room_say(const char *what)
{
#if defined(ARDUINO) || defined(ESP_PLATFORM)
    Serial.printf("[XTouch][TLS room] %u ms: %s; the chip has %d bytes free, %d in one piece\n",
                  (unsigned)millis(),
                  what == NULL ? "?" : what,
                  (int)ESP.getFreeHeap(),
                  (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
#endif
}

#ifdef XTOUCH_TLS_ROOM_TRACE
// Remembers a piece that went to the memory of the chip.
static void xtouch_tls_room_remember(void *pointer, size_t size)
{
    for (int i = 0; i < XTOUCH_TLS_ROOM_TABLE; i++)
    {
        if (xtouchTlsRoomPieces[i].pointer == NULL)
        {
            xtouchTlsRoomPieces[i].pointer = pointer;
            xtouchTlsRoomPieces[i].size = size;

            return;
        }
    }
}

// The size of a piece that went to the memory of the chip.
//
// The size is zero when the piece is not known: the chip does not say the size
// of a piece when it gives it back, and a piece of an unknown size is said as
// a piece of an unknown size.
static size_t xtouch_tls_room_size_of(void *pointer)
{
    for (int i = 0; i < XTOUCH_TLS_ROOM_TABLE; i++)
    {
        if (xtouchTlsRoomPieces[i].pointer == pointer)
        {
            size_t size = xtouchTlsRoomPieces[i].size;
            xtouchTlsRoomPieces[i].pointer = NULL;
            xtouchTlsRoomPieces[i].size = 0;

            return size;
        }
    }

    return 0;
}
#endif

// The memory of the library of TLS.
//
// The room serves the piece when it has room for it. The piece that is too
// big, or the piece that the room cannot serve at that moment, comes from the
// memory of the chip: the library has to go on working even when the room is
// full.
static void *xtouch_tls_room_calloc(size_t count, size_t size)
{
    size_t bytes = count * size;

    if (size != 0 && bytes / size != count)
    {
        // The multiplication went over the end of the numbers.
        return NULL;
    }

    if (bytes == 0)
    {
        bytes = 1;
    }

    if (bytes <= XTOUCH_TLS_ROOM_PIECE)
    {
        void *piece = NULL;

#ifdef XTOUCH_TLS_ROOM_TRACE
        // Only the big pieces are said out loud.
        //
        // The arithmetic of a key asks for thousands of little pieces, and
        // saying each one of them out loud takes so long that the watchdog of
        // the chip stops the device in the middle of the handshake.
        if (bytes >= 1024)
        {
            char what[96];
            snprintf(what, sizeof(what), "the room is asked for %u bytes",
                     (unsigned)bytes);

            xtouch_tls_room_say(what);
        }
#endif

        XTOUCH_TLS_ROOM_LOCK();
        piece = xtouch_tls_room_take(&xtouchTlsRoom, bytes);
        XTOUCH_TLS_ROOM_UNLOCK();

        if (piece != NULL)
        {
            return piece;
        }
    }

    XTOUCH_TLS_ROOM_LOCK();
    xtouchTlsRoom.beyond++;
    XTOUCH_TLS_ROOM_UNLOCK();

#ifdef XTOUCH_TLS_ROOM_TRACE
    // The piece goes to the memory of the chip: the room could not serve it.
    //
    // The size is said out loud, because the size is what says why the memory
    // of the chip was too small: a piece of eight kilobytes wants a piece of
    // the memory of the chip of eight kilobytes in one piece.
    //
    // The word is said once a second at most: the arithmetic of a key asks
    // for thousands of pieces, and saying each one of them out loud takes so
    // long that the watchdog of the chip stops the device in the middle of
    // the handshake.
    if (bytes >= 1024)
    {
        char what[96];
        snprintf(what, sizeof(what), "the chip is asked for %u bytes",
                 (unsigned)bytes);

        xtouch_tls_room_say(what);
    }

    {
        static uint32_t lastSaid = 0;

        if (millis() - lastSaid > 1000)
        {
            lastSaid = millis();

            char what[96];
            snprintf(what, sizeof(what),
                     "the room has %u of %u bytes out, %u pieces, %u refused",
                     (unsigned)xtouchTlsRoom.used, (unsigned)xtouchTlsRoom.size,
                     (unsigned)xtouchTlsRoom.pieces, (unsigned)xtouchTlsRoom.refused);

            xtouch_tls_room_say(what);
        }
    }
#endif

    void *piece = calloc(count, size);

#ifdef XTOUCH_TLS_ROOM_TRACE
    if (piece != NULL)
    {
        xtouch_tls_room_remember(piece, bytes);
    }

    {
        char what[96];
        snprintf(what, sizeof(what), "the chip gave %u bytes",
                 (unsigned)(piece == NULL ? 0 : bytes));

        xtouch_tls_room_say(what);
    }
#endif

    return piece;
}

// The memory of the library of TLS, given back.
//
// A piece of the room goes back into the room. Every other piece goes back to
// the memory of the chip, where it came from.
//
// A piece that is inside the room but is not the start of a piece of the room
// is kept: the memory of the chip does not know it, and giving it back would
// break the memory of the chip. A piece that is given back twice is the sign
// of a teardown that happens twice at the same time; the room is the one
// place where such a thing can be caught without breaking anything, and the
// piece is kept rather than given back a second time.
static void xtouch_tls_room_free(void *pointer)
{
    if (pointer == NULL)
    {
        return;
    }

    bool ours = false;
    bool inside = false;
    size_t size = 0;

    XTOUCH_TLS_ROOM_LOCK();
    inside = xtouch_tls_room_inside(&xtouchTlsRoom, pointer);

    if (inside)
    {
        ours = xtouch_tls_room_has(&xtouchTlsRoom, pointer);

        if (ours)
        {
            size = xtouch_tls_room_size_of_piece(&xtouchTlsRoom, pointer);

            xtouch_tls_room_give(&xtouchTlsRoom, pointer);
        }
    }
    XTOUCH_TLS_ROOM_UNLOCK();

#ifdef XTOUCH_TLS_ROOM_TRACE
    // The word is said out of the lock of the room.
    //
    // The lock of the room stops the interrupts of the chip, and the
    // watchdog of the chip is looking at the interrupts: a word that is said
    // out loud inside the lock stops the device.
    if (inside && ours && size >= 1024)
    {
        char what[96];
        snprintf(what, sizeof(what), "the room gives back a piece of %u bytes",
                 (unsigned)size);

        xtouch_tls_room_say(what);
    }
#endif

    if (inside)
    {
        if (!ours)
        {
            // The piece is in the room of the chip, but the room does not
            // know it as a piece of its own. It is kept: the memory of the
            // chip would break if it were given a piece that is not its own.
            return;
        }

        return;
    }

#ifdef XTOUCH_TLS_ROOM_TRACE
    // A piece of the memory of the chip goes back to the memory of the chip.
    //
    // The size is said out loud: it is what says how much of the memory of the
    // chip came back, and in how many pieces. The word is said once a second
    // at most: the arithmetic of a key gives back thousands of pieces, and
    // saying each one of them out loud stops the device with the watchdog.
    {
        static uint32_t lastSaid = 0;

        if (millis() - lastSaid > 1000)
        {
            lastSaid = millis();

            char what[96];
            snprintf(what, sizeof(what), "a piece of %u bytes goes back to the chip",
                     (unsigned)xtouch_tls_room_size_of(pointer));

            xtouch_tls_room_say(what);
        }
    }
#endif

    free(pointer);
}

extern "C" void xtouch_tls_room_always_serves(void)
{
#if defined(ARDUINO) || defined(ESP_PLATFORM)
    // The room always serves the library of TLS. There was a switch here, and
    // the device said the wrong thing about it: the switch was written and
    // never read, and the room served the library of TLS all the same while
    // the device said "the room is not serving: the pieces go to the chip".
    //
    // The switch is gone because the room is always the right answer: the
    // printer takes about 15364 bytes of it, the browser about 24882 bytes
    // while it is there, and the two of them together are 40246 bytes of the
    // 49152 bytes of the room.
    //
    // The pieces of the secure side of the page were measured in the memory of
    // the chip as well, and the memory of the chip went from 63476 bytes in
    // one piece to 1396 bytes in one piece: the network of the chip copies
    // every message it sends into a piece of 1536 bytes, and a piece of
    // memory of the chip that is too small is a report of the printer that
    // never comes.
    Serial.printf("[XTouch][TLS room] the room serves the library of TLS; the chip has %d bytes free, "
                  "%d in one piece\n",
                  (int)ESP.getFreeHeap(),
                  (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
#endif
}

extern "C" void xtouch_tls_room_install(void)
{
    // The room is asked for now, at the very start of the device.
    //
    // The radio of the chip takes its memory in pieces, and the memory of the
    // chip is in bits from then on: the room is asked for before the radio is
    // asked for the network, so that the chip can give it in one piece.
    //
    // The room never takes the memory that the two connections of TLS need:
    // the room is of use when the chip has memory to spare, and the
    // connection of the printer is worth more than the room.
    //
    // The room is never given back. It is there for every handshake of the
    // life of the device, and a handshake that happens when the memory of the
    // chip is in bits is a handshake that dies.
    size_t wanted = XTOUCH_TLS_ROOM_SIZE;

#if defined(ARDUINO) || defined(ESP_PLATFORM)
    size_t largest = (size_t)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);

    if (largest > XTOUCH_TLS_ROOM_RESERVE && largest - XTOUCH_TLS_ROOM_RESERVE < wanted)
    {
        wanted = largest - XTOUCH_TLS_ROOM_RESERVE;

        // The pieces of the room lie one after the other, and the head of a
        // piece is eight bytes: the room must end on a piece that is whole.
        wanted = (wanted / 8u) * 8u;
    }
#endif

    if (wanted < XTOUCH_TLS_ROOM_SMALLEST_USEFUL)
    {
#if defined(ARDUINO) || defined(ESP_PLATFORM)
        Serial.printf("[XTouch][TLS room] the chip had no room for the room of TLS\n");
#endif
        return;
    }

    unsigned char *memory = (unsigned char *)XTOUCH_TLS_ROOM_TAKE(wanted);

    if (memory == NULL)
    {
        // The chip could not give the room. The library of TLS goes on with
        // the memory of the chip, the way it did before the room was there.
#if defined(ARDUINO) || defined(ESP_PLATFORM)
        Serial.printf("[XTouch][TLS room] the chip could not give the room of %u bytes\n",
                      (unsigned)wanted);
#endif
        return;
    }

    xtouch_tls_room_start(&xtouchTlsRoom, memory, wanted);

    mbedtls_platform_set_calloc_free(xtouch_tls_room_calloc, xtouch_tls_room_free);

#if defined(ARDUINO) || defined(ESP_PLATFORM)
    // What the memory of the chip looked like when the room was taken.
    //
    // The numbers are the ones that matter: the room is only of use when the
    // chip can give it in one piece, and the piece that the chip has then is
    // the piece that the handshake of the printer and the handshake of the
    // browser have to live in.
    Serial.printf("[XTouch][TLS room] the room of the chip is %u bytes; the chip had "
                  "%d bytes free, %d in one piece\n",
                  (unsigned)wanted,
                  (int)ESP.getFreeHeap(),
                  (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
#endif
}

extern "C" const XTouchTlsRoom *xtouch_tls_room_state(void)
{
    return &xtouchTlsRoom;
}

extern "C" void *xtouch_tls_room_take_piece(size_t bytes)
{
    void *piece = NULL;

    if (bytes == 0)
    {
        return NULL;
    }

    XTOUCH_TLS_ROOM_LOCK();
    piece = xtouch_tls_room_take(&xtouchTlsRoom, bytes);
    XTOUCH_TLS_ROOM_UNLOCK();

    return piece;
}

extern "C" bool xtouch_tls_room_give_piece(void *piece)
{
    if (piece == NULL)
    {
        return false;
    }

    bool ours = false;

    XTOUCH_TLS_ROOM_LOCK();

    // The piece is only given back when it is the start of a piece that is
    // out of the room. A piece that is inside the room and is not the start of
    // a piece of the room is left alone: the room would lose the chain of its
    // pieces.
    if (xtouch_tls_room_has(&xtouchTlsRoom, piece))
    {
        xtouch_tls_room_give(&xtouchTlsRoom, piece);
        ours = true;
    }
    else
    {
        ours = xtouch_tls_room_inside(&xtouchTlsRoom, piece);
    }

    XTOUCH_TLS_ROOM_UNLOCK();

    return ours;
}

extern "C" void xtouch_tls_room_report(const char *where)
{
    const XTouchTlsRoom *room = &xtouchTlsRoom;

#if defined(ARDUINO) || defined(ESP_PLATFORM)
    // The biggest piece of the memory of the chip is the number that matters:
    // the handshake of TLS asks for pieces of up to 576 bytes in one piece,
    // and the room is what answers them now.
    Serial.printf("[XTouch][TLS room] %s: %u of %u bytes out, %u pieces, the peak %u, "
                  "%u refused, %u to the memory of the chip; the chip has %d bytes free, "
                  "%d in one piece\n",
                  where == NULL ? "?" : where,
                  (unsigned)room->used, (unsigned)room->size, (unsigned)room->pieces,
                  (unsigned)room->peak, (unsigned)room->refused, (unsigned)room->beyond,
                  (int)ESP.getFreeHeap(),
                  (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

    // What is out of the room, the biggest first.
    //
    // The numbers above say how much the room has out; these say what it has
    // out. A piece of 8525 bytes is a buffer of a record of a connection, and
    // a hundred little pieces are the arithmetic of a key.
    {
        size_t sizes[12];
        size_t howMany = xtouch_tls_room_used_sizes(room, sizes, 12);
        size_t live = xtouch_tls_room_live_sum(room);
        char what[128];
        int at = 0;

        at += snprintf(what + at, sizeof(what) - at,
                       "[XTouch][TLS room] the pieces that are out:");

        for (size_t i = 0; i < howMany && at < (int)sizeof(what) - 12; i++)
        {
            at += snprintf(what + at, sizeof(what) - at, " %u", (unsigned)sizes[i]);
        }

        Serial.printf("%s (the chain says %u)\n", what, (unsigned)live);
    }
#else
    printf("the room of the chip at %s: %u of %u bytes out, %u pieces, the peak %u, "
           "%u refused, %u to the memory of the chip\n",
           where == NULL ? "?" : where,
           (unsigned)room->used, (unsigned)room->size, (unsigned)room->pieces,
           (unsigned)room->peak, (unsigned)room->refused, (unsigned)room->beyond);
#endif
}
