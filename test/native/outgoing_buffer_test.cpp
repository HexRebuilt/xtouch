// The packet of MQTT goes out in one piece.
//
// The library of MQTT writes a packet in three pieces: the head, the length,
// and the rest. Every piece is a write of its own, and every write is a
// record of TLS of its own.
//
// The bridge of BambuBuddy that stands in the place of the printer reads one
// record and wants a whole packet of MQTT in it. When the packet comes in
// pieces, the bridge closes the connection, and the device is left with a
// printer that is not there.
//
// The test says that the three pieces of a packet go out in one piece, in the
// order they were written, and that a packet that is too big for the room is
// not lost.

#include <stdio.h>
#include <string.h>

#include "../../src/xtouch/outgoing_buffer.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool condition, const char *what)
{
    checks++;

    if (!condition)
    {
        failures++;
        printf("  FAILED: %s\n", what);
    }
}

// The transport of the test: it keeps the pieces that were written, so that
// the test can say how many there were and how long each one was.
struct FakeTransport
{
    static const int MAX_PIECES = 16;
    static const size_t MAX_PIECE = 512;

    uint8_t pieces[MAX_PIECES][MAX_PIECE];
    size_t lengths[MAX_PIECES];
    int count;

    FakeTransport() : count(0)
    {
    }

    size_t write(const uint8_t *bytes, size_t size)
    {
        if (count < MAX_PIECES && size <= MAX_PIECE)
        {
            memcpy(pieces[count], bytes, size);
            lengths[count] = size;
            count++;
        }

        return size;
    }

    void clear()
    {
        count = 0;
    }
};

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    // The three pieces of a packet of the CONNECT of MQTT.
    const uint8_t head = 0x10;
    const uint8_t length = 0x2e;
    const uint8_t body[46] = {
        0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04, 0xc2, 0x00, 0x0a,
        0x00, 0x0f, 'X', 'T', 'O', 'U', 'C', 'H', '-', 'C',
        'L', 'I', 'E', 'N', 'T', '-', '0', '1', '2', '3',
        0x00, 0x04, 'b', 'b', 'l', 'p', 0x00, 0x08, '3', '7',
        '2', '6', '2', '1', '8', '9'};

    // The three pieces go out in one piece.
    {
        XtouchOutgoingBuffer room;
        FakeTransport transport;

        XtouchOutgoingWrite(room, transport, &head, 1);
        XtouchOutgoingWrite(room, transport, &length, 1);
        XtouchOutgoingWrite(room, transport, body, sizeof(body));

        check(room.length() == 48, "the three pieces wait in the room");
        check(transport.count == 0, "nothing goes out before the room is emptied");

        XtouchOutgoingFlush(room, transport);

        check(transport.count == 1, "the packet goes out in one piece");
        check(transport.lengths[0] == 48, "the piece is the whole packet");
        check(room.length() == 0, "the room is empty afterwards");

        bool same = transport.pieces[0][0] == head &&
                    transport.pieces[0][1] == length &&
                    memcmp(transport.pieces[0] + 2, body, sizeof(body)) == 0;
        check(same, "the piece holds the bytes in the order they were written");
    }

    // The packet that is written in one piece goes out in one piece too.
    {
        XtouchOutgoingBuffer room;
        FakeTransport transport;

        XtouchOutgoingWrite(room, transport, body, sizeof(body));
        XtouchOutgoingFlush(room, transport);

        check(transport.count == 1, "the packet goes out in one piece");
        check(transport.lengths[0] == sizeof(body), "the piece is the whole packet");
    }

    // A room that is emptied when nothing waits sends nothing.
    {
        XtouchOutgoingBuffer room;
        FakeTransport transport;

        XtouchOutgoingFlush(room, transport);

        check(transport.count == 0, "an empty room sends nothing");
    }

    // A body that is too long for the room goes out in a piece of its own,
    // and the head that waits with it goes out first.
    //
    // The bridge of BambuBuddy reads the head of the packet and its length
    // in one go: a packet whose head is in one piece of TLS and whose length
    // is in another one is a packet the bridge throws away.
    {
        XtouchOutgoingBuffer room;
        FakeTransport transport;
        uint8_t big[XTOUCH_OUTGOING_MAX + 100];

        for (size_t i = 0; i < sizeof(big); i++)
        {
            big[i] = (uint8_t)(i & 0xff);
        }

        XtouchOutgoingWrite(room, transport, &head, 1);
        XtouchOutgoingWrite(room, transport, &length, 1);
        XtouchOutgoingWrite(room, transport, big, sizeof(big));

        check(transport.count == 2, "the head went out first and the body second");
        check(transport.lengths[0] == 2, "the head and the length went out together");
        check(transport.pieces[0][0] == head, "the first piece holds the head");
        check(transport.pieces[0][1] == length, "the first piece holds the length");
        check(transport.lengths[1] == sizeof(big), "the body went out in a piece of its own");
        check(room.length() == 0, "the room is empty afterwards");

        bool same = memcmp(transport.pieces[1], big, sizeof(big)) == 0;
        check(same, "not one byte of the body was lost");
    }

    // The bytes of two packets that wait one after the other keep their
    // order: the library of MQTT asks whether there is something to read
    // between the two packets.
    {
        XtouchOutgoingBuffer room;
        FakeTransport transport;

        XtouchOutgoingWrite(room, transport, &head, 1);
        XtouchOutgoingFlush(room, transport);
        XtouchOutgoingWrite(room, transport, &length, 1);
        XtouchOutgoingFlush(room, transport);

        check(transport.count == 2, "the two packets went out one after the other");
        check(transport.pieces[0][0] == head, "the first piece is the head");
        check(transport.pieces[1][0] == length, "the second piece is the length");
    }

    printf("the outgoing buffer: %d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
