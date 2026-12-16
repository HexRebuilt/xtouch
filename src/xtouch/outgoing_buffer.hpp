#ifndef _XLCD_OUTGOING_BUFFER
#define _XLCD_OUTGOING_BUFFER

// The bytes that wait to go out.
//
// The library of MQTT writes a packet in three pieces: the head, the length,
// and the rest of the packet. Every piece is a write of its own, and every
// write is a record of TLS of its own.
//
// The bridge of BambuBuddy that stands in the place of the printer does not
// put the pieces back together: it reads one record and wants a whole packet
// of MQTT in it. When the packet comes in pieces, the bridge closes the
// connection, and the device is left with a printer that is not there.
//
// The bytes are therefore kept here, and they go out in one piece.
//
// The room is small on purpose: the biggest packet that the device sends is
// the one of a command, and a command is a short sentence.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// The room of the bytes that wait to go out.
//
// The room holds the head of the packet of MQTT and its length: five bytes
// are enough for both. The room is bigger than that so that the small
// packets of MQTT - the hello and the subscription - go out in one piece.
#define XTOUCH_OUTGOING_MAX 128

class XtouchOutgoingBuffer
{
public:
    XtouchOutgoingBuffer() : _length(0)
    {
    }

    // The number of bytes that are waiting.
    size_t length() const
    {
        return _length;
    }

    // The room that is left.
    size_t room() const
    {
        return XTOUCH_OUTGOING_MAX - _length;
    }

    // The bytes that are waiting.
    const uint8_t *bytes() const
    {
        return _bytes;
    }

    // Puts the bytes in the room.
    //
    // The number of bytes that were taken is given back: when the room is
    // full, the bytes that do not fit stay outside, and the caller sends
    // what is in the room before it tries again.
    size_t add(const uint8_t *bytes, size_t count)
    {
        if (bytes == NULL || count == 0)
        {
            return 0;
        }

        size_t space = room();
        size_t taken = count < space ? count : space;

        if (taken > 0)
        {
            memcpy(_bytes + _length, bytes, taken);
            _length += taken;
        }

        return taken;
    }

    // Throws the bytes away.
    //
    // The bytes are thrown away when the connection they were meant for is
    // gone: sending them to a connection that is not there would only make
    // the device wait for an answer that will never come.
    void clear()
    {
        _length = 0;
    }

private:
    uint8_t _bytes[XTOUCH_OUTGOING_MAX];
    size_t _length;
};

// Sends the bytes that wait, in one piece.
//
// The bytes go out through the transport, and they go out in one write: one
// write is one record of TLS, and one record of TLS holds one whole packet of
// MQTT.
//
// The transport is anything that can take a piece of bytes: the device uses
// the connection of the chip, and the test uses a list of pieces.
template <typename Transport>
void XtouchOutgoingFlush(XtouchOutgoingBuffer &room, Transport &transport)
{
    size_t count = room.length();

    if (count == 0)
    {
        return;
    }

    transport.write(room.bytes(), count);

    room.clear();
}

// Puts the bytes in the room and sends what does not fit.
//
// The bytes wait in the room until the caller says that the packet is whole:
// the library of MQTT asks whether there is something to read right after it
// has written a packet, and that is the moment the packet goes out.
//
// The head of the packet and its length are small, and they are the two
// things that the bridge of BambuBuddy has to have together: the bridge
// reads them in one go, and a packet whose head is in one piece of TLS and
// whose length is in another one is a packet the bridge throws away.
//
// The body of the packet can be long - the command that skips the objects of
// a plate is five hundred bytes - and the bridge is glad to have it in a
// piece of its own. A body that does not fit in the room therefore goes out
// at once, and the head that waits with it goes out first.
//
// The number of bytes that were taken is given back: the room is full, the
// bytes that do not fit are sent at once, and the rest waits for the next
// turn.
template <typename Transport>
size_t XtouchOutgoingWrite(XtouchOutgoingBuffer &room, Transport &transport,
                           const uint8_t *bytes, size_t count)
{
    if (bytes == NULL || count == 0)
    {
        return 0;
    }

    // A body that is too long for the room goes out in a piece of its own.
    //
    // The head that waits with it goes out first, so that the bridge has the
    // head and the length together.
    if (count > XTOUCH_OUTGOING_MAX)
    {
        XtouchOutgoingFlush(room, transport);

        transport.write(bytes, count);

        return count;
    }

    size_t taken = 0;

    while (taken < count)
    {
        size_t added = room.add(bytes + taken, count - taken);

        if (added == 0)
        {
            // The room is full. What is in it goes out now, and the rest
            // waits for the next turn.
            XtouchOutgoingFlush(room, transport);

            added = room.add(bytes + taken, count - taken);

            if (added == 0)
            {
                // The room is of no size at all: the bytes are lost, and the
                // library is told that they went out.
                break;
            }
        }

        taken += added;
    }

    return count;
}

#endif
