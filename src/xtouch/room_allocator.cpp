// The memory of the program when the memory of the chip is in pieces.
//
// A `new` that cannot find its room throws, and a throw that nobody catches
// stops the device: the library of the C++ calls abort(), and the device
// restarts itself. The device found it the hard way.
//
// The plate of the objects asked the instance of BambuBuddy for the list of
// the printers, and the client of the connection of TLS was made at that
// moment. The client holds the room of the connection of TLS inside it, and
// that room is two thousand two hundred bytes in one piece. The memory of the
// chip was in pieces by then, and the two thousand two hundred bytes were not
// found in one piece: the library threw, nobody caught it, and the device
// stopped itself. The page of the setup was gone for as long as the device
// took to come back, and the user saw a device that blinks and a page that
// does not come.
//
// The clients are therefore made before the program starts now, the same way
// the client of the printer is made. This file is the net under that: a `new`
// that the memory of the chip cannot serve is served from the room of the
// pieces of TLS, which is one piece of memory that is never in bits.
//
// The room of the pieces of TLS is wanted by the library of TLS as well. The
// two of them share the room: the pieces are given out one at a time, and the
// piece that is given back goes into the room again.
//
// The pieces of the program are small. A piece that is bigger than the limit
// below is not served from the room: the room has to keep the room of the
// connection of the printer and the room of the browser of the user, and a
// piece of the program that takes their room is a piece of the program that
// makes the printer and the page of the setup fail.

#include <new>
#include <stddef.h>
#include <stdlib.h>

#include "tls_room.hpp"

// The biggest piece of the program that is served from the room.
//
// The room of the connection of the printer is twenty thousand bytes, the room
// of the browser of the user is twenty-five thousand, and the two of them
// together are forty-five thousand of the forty-nine thousand of the room.
// The piece of the program is therefore small: it has to fit in what is left.
#define XTOUCH_PROGRAM_ROOM_MAX 4096

// The piece of the program.
//
// The memory of the chip is asked for first: it is the memory of the chip,
// and a piece of it is a piece of it. The room is asked for when the memory
// of the chip has nothing left, and the room is one piece of memory that the
// radio of the chip cannot break.
//
// The answer is NULL when neither of them has the piece.
static void *xtouch_program_piece(size_t bytes)
{
    if (bytes == 0)
    {
        return NULL;
    }

    void *piece = malloc(bytes);

    if (piece != NULL)
    {
        return piece;
    }

    if (bytes > XTOUCH_PROGRAM_ROOM_MAX)
    {
        return NULL;
    }

    return xtouch_tls_room_take_piece(bytes);
}

// The piece of the program, given back.
//
// The piece that came from the room goes back into the room, and the piece
// that came from the memory of the chip goes back there. The room says
// whether the piece was one of its own.
static void xtouch_program_piece_back(void *piece)
{
    if (piece == NULL)
    {
        return;
    }

    if (xtouch_tls_room_give_piece(piece))
    {
        // The piece was a piece of the room, and it is in the room again.
        return;
    }

    free(piece);
}

// The new of the program.
//
// The answer is a piece of the memory of the chip, or a piece of the room.
// There is no answer when neither of them has the piece, and the library of
// the C++ is told so with the exception that it expects.
void *operator new(size_t bytes)
{
    void *piece = xtouch_program_piece(bytes);

    if (piece == NULL)
    {
        throw std::bad_alloc();
    }

    return piece;
}

// The new of an array of the program.
void *operator new[](size_t bytes)
{
    void *piece = xtouch_program_piece(bytes);

    if (piece == NULL)
    {
        throw std::bad_alloc();
    }

    return piece;
}

// The new of the program that does not throw.
//
// The answer is NULL when there is no room, and the caller is told so without
// the device stopping itself.
void *operator new(size_t bytes, const std::nothrow_t &) noexcept
{
    return xtouch_program_piece(bytes);
}

// The new of an array of the program that does not throw.
void *operator new[](size_t bytes, const std::nothrow_t &) noexcept
{
    return xtouch_program_piece(bytes);
}

// The piece of the program, given back.
void operator delete(void *piece) noexcept
{
    xtouch_program_piece_back(piece);
}

// The piece of the array of the program, given back.
void operator delete[](void *piece) noexcept
{
    xtouch_program_piece_back(piece);
}

// The piece of the program, given back with its size.
//
// The size is not needed: the room knows the size of its own pieces, and the
// memory of the chip does not have to be told.
void operator delete(void *piece, size_t) noexcept
{
    xtouch_program_piece_back(piece);
}

// The piece of the array of the program, given back with its size.
void operator delete[](void *piece, size_t) noexcept
{
    xtouch_program_piece_back(piece);
}

// The piece of the program, given back after a new that did not throw.
void operator delete(void *piece, const std::nothrow_t &) noexcept
{
    xtouch_program_piece_back(piece);
}

// The piece of the array of the program, given back after a new that did not
// throw.
void operator delete[](void *piece, const std::nothrow_t &) noexcept
{
    xtouch_program_piece_back(piece);
}
