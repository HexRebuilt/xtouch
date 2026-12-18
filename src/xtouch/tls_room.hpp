#ifndef _XLCD_TLS_ROOM_HPP
#define _XLCD_TLS_ROOM_HPP

// The room of the small pieces of mbedTLS.
//
// The library of TLS asks for its pieces in the middle of a handshake, and the
// memory of the chip is in bits by then: the connection of the printer and the
// network of the user leave the memory in pieces that are too small for the
// arithmetic of a key.
//
// The page of the setup died with "BIGNUM - Memory allocation failed" because
// of it. The handshake of the browser needs a piece of 576 bytes in one piece,
// and the biggest piece of the memory of the chip was 1392 bytes at that
// moment. The same would have happened to the connection of the printer when
// it comes back, and the printer would never be heard of again.
//
// So the small pieces of the library are taken from a room of its own, which
// is one piece of memory that is never in bits. The pieces that are too big
// for the room (the two buffers of a connection) still go to the memory of the
// chip: they are asked for at the start of the device, when the memory of the
// chip is still whole.
//
// The room is asked for at the very start of the device, before the radio is
// asked for the network, because the radio is what breaks the memory of the
// chip in pieces.
//
// The rules of the room are here, away from the chip, so that they can be
// tried on the host (test/native/tls_room_test.cpp).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// The header of a piece of the room.
//
// The header is eight bytes long, so that the piece itself starts on a
// boundary of eight bytes: the numbers of mbedTLS want four, and the
// certificates want eight.
#define XTOUCH_TLS_ROOM_HEADER 8

// The smallest piece of the room that is worth keeping as a piece of its own.
#define XTOUCH_TLS_ROOM_SMALLEST 16

// The header of a piece, as it is kept in the memory of the room.
typedef struct
{
    // The size of the piece.
    uint32_t size;

    // 1 when the piece is out, 0 when it is free.
    uint32_t used;
} XTouchTlsRoomBlock;

// The room itself.
//
// The room is a piece of memory with the pieces of mbedTLS in it. The pieces
// are given out one at a time, and a piece that is given back is joined with
// the free piece that is next to it, so that the room does not fill itself
// with holes.
typedef struct
{
    // The memory of the room.
    unsigned char *memory;

    // The size of the memory of the room.
    size_t size;

    // The bytes of the pieces that are out.
    size_t used;

    // The number of the pieces that are out.
    size_t pieces;

    // The number of the pieces that the room could not serve and that went to
    // the memory of the chip.
    size_t beyond;

    // The number of the times the room had no room for a piece.
    size_t refused;

    // The most bytes that were out of the room at the same time.
    size_t peak;
} XTouchTlsRoom;

// The piece that comes after a piece.
//
// The pieces of the room lie one after the other, and the header of a piece
// says how long it is. NULL is the answer when the piece is the last one.
static inline unsigned char *xtouch_tls_room_next(const XTouchTlsRoom *room, unsigned char *block)
{
    if (room == NULL || room->memory == NULL || block == NULL)
    {
        return NULL;
    }

    XTouchTlsRoomBlock header;
    memcpy(&header, block, sizeof(header));

    unsigned char *next = block + XTOUCH_TLS_ROOM_HEADER + header.size;

    if (next + XTOUCH_TLS_ROOM_HEADER > room->memory + room->size)
    {
        return NULL;
    }

    return next;
}

// Starts a room in a piece of memory.
//
// The memory of the room has to be there from the start of the program: it is
// the static memory of the chip, and it is never in bits.
static inline void xtouch_tls_room_start(XTouchTlsRoom *room, unsigned char *memory, size_t size)
{
    if (room == NULL)
    {
        return;
    }

    memset(room, 0, sizeof(*room));

    if (memory == NULL || size <= XTOUCH_TLS_ROOM_HEADER)
    {
        return;
    }

    room->memory = memory;
    room->size = size;

    // The first piece of the room holds all of it.
    XTouchTlsRoomBlock header;
    header.size = (uint32_t)(size - XTOUCH_TLS_ROOM_HEADER);
    header.used = 0;
    memcpy(memory, &header, sizeof(header));
}

// Takes a piece of the room.
//
// The piece is empty, the way the memory of the C library gives it. NULL is
// the answer when the room has no room for the piece: the caller asks the
// memory of the chip then.
//
// The piece starts on a boundary of eight bytes, and the piece that comes
// after it too. The numbers of mbedTLS are words of four bytes, and the
// library asks for pieces of twenty-one and twelve bytes: a piece that starts
// in the middle of a word makes the arithmetic of a key read the numbers of
// mbedTLS at an address that is not a word, and the chip of the device does
// not like it. The room keeps the boundary by making the size of every piece
// a multiple of eight: the few bytes that are lost are the bytes that the
// pieces of the arithmetic of a key would have wasted anyway.
static inline void *xtouch_tls_room_take(XTouchTlsRoom *room, size_t bytes)
{
    if (room == NULL || room->memory == NULL || bytes == 0)
    {
        return NULL;
    }

    // The piece is made of whole words of eight bytes.
    size_t wanted = ((bytes + 7u) / 8u) * 8u;

    if (wanted < bytes)
    {
        // The number went over the end of the numbers.
        return NULL;
    }

    unsigned char *block = room->memory;

    while (block != NULL)
    {
        XTouchTlsRoomBlock header;
        memcpy(&header, block, sizeof(header));

        if (header.used == 0 && (size_t)header.size >= wanted)
        {
            // What is left of the piece is the piece that comes after it: the
            // header of that piece is part of what is left.
            size_t left = (size_t)header.size - wanted;

            if (left >= XTOUCH_TLS_ROOM_HEADER + XTOUCH_TLS_ROOM_SMALLEST)
            {
                // What is left of the piece becomes a piece of its own.
                XTouchTlsRoomBlock rest;
                rest.size = (uint32_t)(left - XTOUCH_TLS_ROOM_HEADER);
                rest.used = 0;
                memcpy(block + wanted + XTOUCH_TLS_ROOM_HEADER, &rest, sizeof(rest));

                header.size = (uint32_t)wanted;
            }

            header.used = 1;
            memcpy(block, &header, sizeof(header));

            room->used += header.size;
            room->pieces++;

            if (room->used > room->peak)
            {
                room->peak = room->used;
            }

            memset(block + XTOUCH_TLS_ROOM_HEADER, 0, bytes);

            return block + XTOUCH_TLS_ROOM_HEADER;
        }

        block = xtouch_tls_room_next(room, block);
    }

    room->refused++;

    return NULL;
}

// Gives a piece of the room back.
//
// The piece is joined with the free pieces that are next to it, so that the
// room does not fill itself with holes that nobody can use.
static inline void xtouch_tls_room_give(XTouchTlsRoom *room, void *piece)
{
    if (room == NULL || room->memory == NULL || piece == NULL)
    {
        return;
    }

    unsigned char *block = (unsigned char *)piece - XTOUCH_TLS_ROOM_HEADER;

    if (block < room->memory || block >= room->memory + room->size)
    {
        return;
    }

    XTouchTlsRoomBlock header;
    memcpy(&header, block, sizeof(header));

    if (header.used == 0)
    {
        return;
    }

    header.used = 0;
    memcpy(block, &header, sizeof(header));

    room->used -= header.size;
    room->pieces--;

    // The piece is joined with the piece that comes after it, when that one
    // is free.
    unsigned char *next = xtouch_tls_room_next(room, block);

    if (next != NULL)
    {
        XTouchTlsRoomBlock nextHeader;
        memcpy(&nextHeader, next, sizeof(nextHeader));

        if (nextHeader.used == 0)
        {
            header.size += (uint32_t)(XTOUCH_TLS_ROOM_HEADER + nextHeader.size);
            memcpy(block, &header, sizeof(header));
        }
    }

    // The piece is joined with the piece that comes before it, when that one
    // is free.
    unsigned char *previous = NULL;
    unsigned char *walk = room->memory;

    while (walk != NULL && walk != block)
    {
        previous = walk;
        walk = xtouch_tls_room_next(room, walk);
    }

    if (previous != NULL)
    {
        XTouchTlsRoomBlock previousHeader;
        memcpy(&previousHeader, previous, sizeof(previousHeader));

        if (previousHeader.used == 0)
        {
            previousHeader.size += (uint32_t)(XTOUCH_TLS_ROOM_HEADER + header.size);
            memcpy(previous, &previousHeader, sizeof(previousHeader));
        }
    }
}

// True when the address is somewhere in the room.
//
// The answer says nothing about the piece: it says only that the address is
// in the memory of the room, and not in the memory of the chip.
static inline bool xtouch_tls_room_inside(const XTouchTlsRoom *room, const void *piece)
{
    if (room == NULL || room->memory == NULL || piece == NULL)
    {
        return false;
    }

    const unsigned char *where = (const unsigned char *)piece;

    return where > room->memory && where < room->memory + room->size;
}

// True when the piece is the start of a piece that is out of the room.
//
// A piece that does not belong to the room was taken from the memory of the
// chip, and it goes back there.
//
// A piece that is inside the room but is not the start of a piece of the room
// is a piece that the room never gave out. It is not given back to the room:
// the room would lose the chain of its pieces. It is not given back to the
// memory of the chip either: the memory of the chip does not know it, and
// giving it back would break the memory of the chip. The caller keeps such a
// piece: a piece that is lost is better than a memory of the chip that is
// broken.
//
// The chain of the room is walked to find the piece: a range alone is not
// enough, because a piece that is given out twice looks like a piece that is
// in the middle of another one.
static inline bool xtouch_tls_room_has(const XTouchTlsRoom *room, const void *piece)
{
    if (!xtouch_tls_room_inside(room, piece))
    {
        return false;
    }

    const unsigned char *where = (const unsigned char *)piece;
    unsigned char *block = room->memory;

    while (block != NULL)
    {
        XTouchTlsRoomBlock header;
        memcpy(&header, block, sizeof(header));

        if (block + XTOUCH_TLS_ROOM_HEADER == where && header.used == 1)
        {
            return true;
        }

        block = xtouch_tls_room_next(room, block);
    }

    return false;
}

// The size of a piece that is out of the room.
//
// The answer is zero when the piece is not a piece of the room, or when it is
// a piece of the room that has already been given back.
static inline size_t xtouch_tls_room_size_of_piece(const XTouchTlsRoom *room, const void *piece)
{
    if (!xtouch_tls_room_inside(room, piece))
    {
        return 0;
    }

    const unsigned char *where = (const unsigned char *)piece;
    unsigned char *block = room->memory;

    while (block != NULL)
    {
        XTouchTlsRoomBlock header;
        memcpy(&header, block, sizeof(header));

        if (block + XTOUCH_TLS_ROOM_HEADER == where && header.used == 1)
        {
            return (size_t)header.size;
        }

        block = xtouch_tls_room_next(room, block);
    }

    return 0;
}

// The sizes of the pieces that are out of the room, the biggest first.
//
// The room says how much it has out, but not what it has out. The sizes are
// what say what the room is being used for: a piece of 8525 bytes is a
// buffer of a record of a connection, and a hundred pieces of 68 bytes are
// the arithmetic of a key.
//
// The answer is the number of the sizes that were written.
static inline size_t xtouch_tls_room_used_sizes(const XTouchTlsRoom *room, size_t *sizes, size_t howMany)
{
    if (room == NULL || room->memory == NULL || sizes == NULL || howMany == 0)
    {
        return 0;
    }

    size_t found = 0;
    unsigned char *block = room->memory;

    while (block != NULL)
    {
        XTouchTlsRoomBlock header;
        memcpy(&header, block, sizeof(header));

        if (header.used == 1)
        {
            // The piece is put in its place: the biggest first.
            size_t place = 0;

            while (place < found && sizes[place] >= (size_t)header.size)
            {
                place++;
            }

            if (found < howMany)
            {
                for (size_t i = found; i > place; i--)
                {
                    sizes[i] = sizes[i - 1];
                }

                sizes[place] = (size_t)header.size;
                found++;

                block = xtouch_tls_room_next(room, block);
                continue;
            }

            if (place < howMany && (size_t)header.size > sizes[howMany - 1])
            {
                // The table is full: the smallest piece falls out of it.
                for (size_t i = howMany - 1; i > place; i--)
                {
                    sizes[i] = sizes[i - 1];
                }

                sizes[place] = (size_t)header.size;
            }
        }

        block = xtouch_tls_room_next(room, block);
    }

    return found;
}

// The sum of the pieces that are really out of the room.
//
// The room says how much it has out, and this says how much it really has
// out: the two have to be the same, and when they are not, the room has lost
// a piece of its chain.
static inline size_t xtouch_tls_room_live_sum(const XTouchTlsRoom *room)
{
    if (room == NULL || room->memory == NULL)
    {
        return 0;
    }

    size_t sum = 0;
    unsigned char *block = room->memory;

    while (block != NULL)
    {
        XTouchTlsRoomBlock header;
        memcpy(&header, block, sizeof(header));

        if (header.used == 1)
        {
            sum += (size_t)header.size;
        }

        block = xtouch_tls_room_next(room, block);
    }

    return sum;
}

#ifdef __cplusplus
extern "C"
{
#endif

// Puts the room of the chip in place of the memory of the library of TLS.
//
// It is called at the start of the device, before any connection is made: the
// pieces of the library have to come from the room from the first one.
//
// It says nothing when the chip could not give the room: the library of TLS
// goes on with the memory of the chip, the way it did before.
void xtouch_tls_room_install(void);

// The state of the room of the chip.
//
// The test reads it to know whether the handshake of the browser had to ask
// the memory of the chip for anything.
const XTouchTlsRoom *xtouch_tls_room_state(void);

// Takes a piece of the room of the chip for somebody else.
//
// The room is not only for the library of TLS. The network of the chip copies
// every message it sends into a piece of memory of 1536 bytes, and the
// memory of the chip is in bits when the printer is connected: the network
// then cannot keep the piece of its message, it says that it is not ready,
// and the connection with the printer dies in the middle of a message.
//
// The piece of the network is therefore taken from this room too. The room is
// asked for before the radio is asked for the network, so the radio of the
// chip sees the same memory of the chip as before, and the room has the
// pieces of the network in one piece that the radio cannot break.
//
// The answer is NULL when the room has no room for the piece: the caller asks
// the memory of the chip then, the way it did before the room was there.
void *xtouch_tls_room_take_piece(size_t bytes);

// Gives a piece of the room of the chip back.
//
// The answer says whether the piece was a piece of the room. A piece that was
// not a piece of the room was taken from the memory of the chip, and it goes
// back there: the caller must not give it back twice.
//
// A piece that is inside the room but is not the start of a piece of the room
// is left alone: the room would lose the chain of its pieces, and the memory
// of the chip does not know the piece.
bool xtouch_tls_room_give_piece(void *piece);

// Says what the room of the chip did.
//
// The name says where the room is looked at: "the browser", "the printer".
// The numbers are said out loud, because the room is the answer to a failure
// that nothing else shows: the memory of the chip is in bits, and the library
// of TLS asks for its pieces in the middle of a handshake.
void xtouch_tls_room_report(const char *where);

// Says a word about the memory of the chip.
//
// The word is said with the state of the memory of the chip: how much of it
// is free, and how much of it is free in one piece. The second number is the
// one that matters: a piece of memory of TLS that is asked for in one piece
// needs a piece of memory of the chip that is big enough, and the memory of
// the chip can have a lot of it free and not have it in one piece.
//
// It says nothing when the build of the device does not ask for the trace.
void xtouch_tls_room_say(const char *what);

// The room always serves.
//
// There was a switch here, and the device said the wrong thing about it: the
// switch was written and never read, and the room served the library of TLS
// all the same while the device said "the room is not serving: the pieces go
// to the chip".
//
// The switch is gone because the room is always the right answer:
//
// - the printer takes about 15364 bytes of it (the two buffers of the
//   records, the room of the handshake of the key, and the little pieces of
//   the arithmetic of the key),
//
// - the browser of the page of the setup takes about 24882 bytes of it while
//   it is there, and gives them back when it is gone,
// - and the two of them together are 40246 bytes of the 49152 bytes of the
//   room: the room has room for both, with nothing refused.
//
// The pieces of the secure side of the page were measured in the memory of
// the chip as well, and the memory of the chip went from 63476 bytes in one
// piece to 1396 bytes in one piece: the network of the chip copies every
// message it sends into a piece of 1536 bytes, and a piece of memory of the
// chip that is too small is a report of the printer that never comes.
void xtouch_tls_room_always_serves(void);

#ifdef __cplusplus
}
#endif

#endif
