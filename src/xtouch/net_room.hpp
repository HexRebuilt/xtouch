#ifndef _XLCD_NET_ROOM_HPP
#define _XLCD_NET_ROOM_HPP

// The room of the pieces of the network.
//
// The network of the chip copies every message it sends into a piece of
// memory that is as big as a whole piece of the network (1436 bytes), even
// when the message is a short one. The piece is 1536 bytes with its heads:
// 16 bytes for the head of the piece and 80 bytes for the head of the network,
// which the network of the chip keeps in the piece itself.
//
// That is not a choice of the network of the chip: its configuration says
// LWIP_NETIF_TX_SINGLE_PBUF 1, and the network then wants to put a whole
// piece of the network in one piece of memory. The size of the message does
// not matter: the SUBSCRIBE of the MQTT (36 bytes) and the page of the setup
// (541 bytes a piece) both want a piece of 1536 bytes.
//
// The memory of the chip is in small pieces when the printer is connected: the
// radio and the two connections of TLS have taken the big pieces. The network
// then cannot keep the piece of its message, it says that it is not ready,
// the library of TLS keeps the record of the message and asks again and again
// until the time of the socket runs out, and the connection with the printer
// dies. The page of the setup is not written either, for the same reason.
//
// So the pieces of the network come from a room of their own, which lives in
// the slow memory of the clock of the chip. That memory is not part of the
// memory of the chip: the radio cannot break it in pieces, and the two
// connections of TLS cannot take it away.
//
// The network asks for pieces of every size: the piece of a message is 1536
// bytes, and the little pieces of the network (16, 24, 96 bytes) come from
// the same door. The room is therefore a list of free pieces, and not a row
// of boxes of one size: a box of 1600 bytes for a piece of 24 bytes would
// keep the piece of 1536 bytes out of the room.
//
// The rules of the room are here, away from the chip, so that they can be
// tried on the host (test/native/net_room_test.cpp).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// The head of a piece of the room.
//
// Every piece that the room gives has a head of its own in front of it, and
// the head says how big the piece is. The head of eight bytes keeps the piece
// itself on an address that is a multiple of eight.
#define XTOUCH_NET_ROOM_HEAD 8

// The mark of a piece that is out.
//
// The head of a piece that is free says where the next free piece is. The
// head of a piece that is out says this mark instead, so that a piece that
// comes back twice is caught and so that the middle of a piece is not taken
// for the start of a piece.
#define XTOUCH_NET_ROOM_OUT 0xFFFFFFFFu

// The mark of the end of the list of the free pieces.
//
// The mark is not a place in the room: the first piece of the room is at the
// place 0, and the list must be able to say that it ends.
#define XTOUCH_NET_ROOM_NONE 0xFFFFFFFEu

// The smallest piece of the room that is worth keeping.
//
// A piece that is smaller than this is not a piece of its own: it stays in
// the piece it was cut from.
#define XTOUCH_NET_ROOM_SMALLEST 16

// The smallest piece that the room serves.
//
// The network of the chip copies a message into a piece of 1536 bytes. The
// little pieces of the network (the mailbox of a connection, the semaphore of
// a thread) are given back by the system and not by the network: the system
// gives them back with its own `free`, and a piece of the room is not a
// piece of the system. The little pieces therefore come from the memory of
// the chip, and the room keeps the pieces of the messages.
#define XTOUCH_NET_ROOM_MIN_PIECE 1024

// How big the room is.
//
// The room lives in the slow memory of the clock of the chip, and there were
// 7560 bytes of it free in this build. The room takes 6400 of them.
//
// The piece of a message of the network is 1536 bytes, and the little pieces
// of the network are 16, 24 and 96 bytes. The room holds the big piece and
// the little ones at the same time.
#define XTOUCH_NET_ROOM_SIZE 6400

// The room of the network is in the slow memory of the clock of the chip, and
// it is small: it holds four pieces of a message of the network.
//
// The room of the ordinary memory of the chip is NOT the answer, and the
// device has paid for the lesson: a second room of 16384 bytes was taken from
// the memory of the chip after the radio was up, and the radio was left with
// the biggest piece of 11764 bytes. The radio then joined the network (it
// said so) but no packet of it ever went out: the TCP question to the
// printer timed out, the page of the setup was not answered, and the device
// was not reachable at all.
//
// The radio of the chip wants the biggest piece of the memory of the chip,
// and the biggest piece is what the room of the TLS has already taken. The
// pieces of the network therefore come from the room of the slow memory of
// the clock of the chip, and from the room of the TLS when it has room: both
// of them are taken before the radio is asked for the network, so the radio
// sees the same memory of the chip as before.

// The head of a piece of the room.
//
// The head lives in the memory of the room, in front of the piece.
typedef struct
{
    // The size of the piece that follows the head.
    uint32_t size;

    // The place of the next free piece, counted from the start of the room.
    // The mark of a piece that is out is here instead.
    uint32_t next;
} XTouchNetRoomHead;

// The room of the pieces of the network.
//
// The room is a piece of memory with the pieces of the network in it. The
// pieces are given out one at a time, and a piece that is given back is free
// for the next one that asks.
typedef struct
{
    // The memory of the room.
    unsigned char *memory;

    // The size of the memory of the room.
    size_t size;

    // The place of the first free piece, counted from the start of the room.
    size_t head;

    // The number of the bytes that are in use, with their heads.
    size_t used;

    // The number of the pieces that are out.
    size_t pieces;

    // The most bytes that were in use at the same time.
    size_t peak;

    // The number of the times the room had no room for a piece.
    size_t refused;

    // The number of the times the room was asked for a piece that is bigger
    // than the whole room.
    size_t beyond;

    // The number of the times the room was asked for a piece that is too
    // small for the room to keep.
    size_t small;
} XTouchNetRoom;

// The head of the piece at a place of the room.
static inline XTouchNetRoomHead *xtouch_net_room_head(const XTouchNetRoom *room, size_t place)
{
    return (XTouchNetRoomHead *)(void *)(room->memory + place);
}

// The piece that follows a head.
static inline void *xtouch_net_room_piece(const XTouchNetRoom *room, size_t place)
{
    return room->memory + place + XTOUCH_NET_ROOM_HEAD;
}

// Starts a room in a piece of memory.
static inline void xtouch_net_room_start(XTouchNetRoom *room, unsigned char *memory, size_t size)
{
    if (room == NULL)
    {
        return;
    }

    memset(room, 0, sizeof(*room));

    if (memory == NULL || size <= XTOUCH_NET_ROOM_HEAD)
    {
        return;
    }

    room->memory = memory;
    room->size = size;

    // The whole memory of the room is one free piece at the start.
    XTouchNetRoomHead *head = xtouch_net_room_head(room, 0);
    head->size = (uint32_t)(size - XTOUCH_NET_ROOM_HEAD);
    head->next = XTOUCH_NET_ROOM_NONE;

    room->head = 0;
}

// True when the address is somewhere in the room.
//
// The answer says nothing about the piece: it says only that the address is
// in the memory of the room, and not in the memory of the chip.
static inline bool xtouch_net_room_inside(const XTouchNetRoom *room, const void *piece)
{
    if (room == NULL || room->memory == NULL || piece == NULL)
    {
        return false;
    }

    const unsigned char *where = (const unsigned char *)piece;

    return where > room->memory && where < room->memory + room->size;
}

// The place of the head of the piece that holds the address.
//
// The answer is the place of the head of the piece when the address is the
// start of a piece that is out, and the end of the room when it is not.
static inline size_t xtouch_net_room_place(const XTouchNetRoom *room, const void *piece)
{
    if (!xtouch_net_room_inside(room, piece))
    {
        return room == NULL ? 0 : room->size;
    }

    const unsigned char *where = (const unsigned char *)piece;

    if (where < room->memory + XTOUCH_NET_ROOM_HEAD)
    {
        return room->size;
    }

    return (size_t)(where - room->memory) - XTOUCH_NET_ROOM_HEAD;
}

// Takes a piece of the room.
//
// NULL is the answer when the room has no room for the piece: the caller asks
// the memory of the chip then.
//
// The piece that is given is the start of a piece of the room: the head of the
// piece is in front of it, and the head says how big the piece is, so that
// the piece can come back later.
static inline void *xtouch_net_room_take(XTouchNetRoom *room, size_t bytes)
{
    if (room == NULL || room->memory == NULL || bytes == 0)
    {
        return NULL;
    }

    // The piece is given on an address that is a multiple of eight.
    size_t wanted = (bytes + 7u) & ~(size_t)7u;

    if (wanted < XTOUCH_NET_ROOM_MIN_PIECE)
    {
        // The piece is too small for the room to keep: the memory of the chip
        // is asked for it.
        room->small++;

        return NULL;
    }

    if (wanted > room->size)
    {
        // The piece is bigger than the whole room: the memory of the chip is
        // the only place where it can come from.
        room->beyond++;

        return NULL;
    }

    // The walk through the free pieces: the first piece that is big enough
    // wins.
    size_t before = room->size;
    size_t here = room->head;

    while (here < room->size)
    {
        XTouchNetRoomHead *head = xtouch_net_room_head(room, here);

        if (head->size >= wanted)
        {
            break;
        }

        before = here;
        here = head->next;
    }

    if (here >= room->size)
    {
        // No free piece is big enough.
        room->refused++;

        return NULL;
    }

    XTouchNetRoomHead *head = xtouch_net_room_head(room, here);

    // The piece leaves the list of the free pieces.
    if (before == room->size)
    {
        room->head = head->next;
    }
    else
    {
        xtouch_net_room_head(room, before)->next = head->next;
    }

    // What is left of the piece is a free piece of its own, when it is worth
    // keeping.
    size_t left = head->size - wanted;
    size_t taken = wanted;

    if (left >= XTOUCH_NET_ROOM_HEAD + XTOUCH_NET_ROOM_SMALLEST)
    {
        XTouchNetRoomHead *rest = xtouch_net_room_head(room, here + XTOUCH_NET_ROOM_HEAD + wanted);
        rest->size = (uint32_t)(left - XTOUCH_NET_ROOM_HEAD);
        rest->next = head->next;

        // The rest of the piece takes the place of the piece in the list.
        if (before == room->size)
        {
            room->head = (size_t)(here + XTOUCH_NET_ROOM_HEAD + wanted);
        }
        else
        {
            xtouch_net_room_head(room, before)->next = (uint32_t)(here + XTOUCH_NET_ROOM_HEAD + wanted);
        }

        head->size = (uint32_t)wanted;
    }
    else
    {
        // What is left is too small to be a piece of its own: the whole piece
        // is given.
        taken = head->size;
    }

    // The head of the piece says that the piece is out.
    head->next = XTOUCH_NET_ROOM_OUT;

    room->pieces++;
    room->used += taken + XTOUCH_NET_ROOM_HEAD;

    if (room->used > room->peak)
    {
        room->peak = room->used;
    }

    return xtouch_net_room_piece(room, here);
}

// Gives a piece of the room back.
//
// The answer says whether the piece was a piece of the room. A piece that was
// given back twice is refused: the piece is then a sign of a teardown that
// happens twice at the same time, and the room is the one place where such a
// thing can be caught without breaking anything.
//
// The piece that comes back is put back in the list of the free pieces, and
// it is joined with the piece that is next to it and with the piece that is
// before it when they touch it.
static inline bool xtouch_net_room_give(XTouchNetRoom *room, void *piece)
{
    if (room == NULL || room->memory == NULL || piece == NULL)
    {
        return false;
    }

    const unsigned char *where = (const unsigned char *)piece;

    if (where <= room->memory || where >= room->memory + room->size)
    {
        return false;
    }

    size_t place = (size_t)(where - room->memory) - XTOUCH_NET_ROOM_HEAD;

    if (place + XTOUCH_NET_ROOM_HEAD + 1 > room->size)
    {
        return false;
    }

    XTouchNetRoomHead *head = xtouch_net_room_head(room, place);

    // The head of the piece says that the piece is out. A head that says
    // otherwise belongs to a free piece: the address is the middle of a piece
    // of the room, and not the start of one.
    if (head->next != XTOUCH_NET_ROOM_OUT)
    {
        return false;
    }

    // The size of the piece that comes back. The number of the bytes that
    // leave the room is this one, and not the size of the piece that is made
    // when the piece is joined with the piece that is next to it: the piece
    // that is next to it was free, and the bytes of a free piece are not
    // counted as used.
    size_t size = head->size;

    // The place of the piece in the list of the free pieces: the list is
    // kept in the order of the memory, so that the pieces that touch can be
    // joined.
    size_t before = room->size;
    size_t after = room->size;
    size_t next = XTOUCH_NET_ROOM_NONE;
    size_t here = room->head;

    while (here < room->size && here < place)
    {
        before = here;
        here = xtouch_net_room_head(room, here)->next;
    }

    if (here < room->size)
    {
        // The piece that comes back goes before the piece that is here.
        after = here;
        next = here;
    }

    // The piece that comes back is joined with the piece that is before it
    // when the two touch.
    size_t merged = head->size;

    if (before < room->size)
    {
        XTouchNetRoomHead *previous = xtouch_net_room_head(room, before);

        if (before + XTOUCH_NET_ROOM_HEAD + previous->size == place)
        {
            previous->size += (uint32_t)(XTOUCH_NET_ROOM_HEAD + size);
            place = before;
            merged = previous->size;
        }
    }

    // The piece that comes back is joined with the piece that is after it
    // when the two touch.
    if (after < room->size)
    {
        XTouchNetRoomHead *following = xtouch_net_room_head(room, after);

        if (place + XTOUCH_NET_ROOM_HEAD + merged == after)
        {
            merged += XTOUCH_NET_ROOM_HEAD + following->size;
            next = following->next;
        }
    }

    // The piece is put back in the list.
    XTouchNetRoomHead *block = xtouch_net_room_head(room, place);
    block->size = (uint32_t)merged;
    block->next = (uint32_t)next;

    // When the piece was joined with the piece that was before it, the piece
    // that is put back is that piece, and it is already in the list.
    if (before < room->size && before != place)
    {
        xtouch_net_room_head(room, before)->next = (uint32_t)place;
    }
    else if (before >= room->size)
    {
        room->head = place;
    }

    room->pieces--;
    room->used -= size + XTOUCH_NET_ROOM_HEAD;

    return true;
}

#ifdef __cplusplus
extern "C"
{
#endif

// Puts the room of the network in place of the memory of the network.
//
// The room is started at the start of the device: the memory of the clock of
// the chip keeps what it had when the device went to sleep, and the pieces
// that were out then are not out now.
void xtouch_net_room_start_room(void);

// The state of the room of the network.
const XTouchNetRoom *xtouch_net_room_state(void);

// Says what the room of the network did.
//
// The numbers are said out loud, because the room is the answer to a failure
// that nothing else shows: the memory of the chip is in bits, and the network
// of the chip wants its piece of 1536 bytes in one piece.
void xtouch_net_room_report(void);

// The number of the pieces that every source refused: the room of the
// network, the room of the pieces of TLS and the memory of the chip. The
// watch of the deaf link says it out loud: a number that grows while the
// device is deaf is the device starving of pieces for its network.
uint32_t xtouch_net_room_starved(void);

#ifdef __cplusplus
}
#endif

#endif
