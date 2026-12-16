// The room of the pieces of the network.
//
// The network of the chip copies every message it sends into a piece of
// memory of 1536 bytes, and the memory of the chip is in bits when the
// printer is connected. The room of the network keeps the pieces of the
// network out of the memory of the chip.
//
// The test says that the room gives the piece of a message, that it keeps
// only the pieces of the messages (the little pieces of the network are given
// back by the system and not by the network), that it gives back only the
// pieces it gave, and that a piece that is given back twice is caught. A
// piece that is given back twice is the sign of a teardown that happens twice
// at the same time, and the room is the one place where such a thing can be
// caught without breaking anything.

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "xtouch/net_room.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool true_about_the_room, const char *what)
{
    checks++;

    if (!true_about_the_room)
    {
        failures++;
        std::printf("FAILED: %s\n", what);
    }
}

// The memory that the room uses. It stands for the slow memory of the clock
// of the chip.
static unsigned char memory[XTOUCH_NET_ROOM_SIZE];

int main()
{
    XTouchNetRoom room;

    // The room is empty before it is started.
    xtouch_net_room_start(&room, nullptr, 0);
    check(room.memory == nullptr, "the room has no memory before it is started");
    check(room.pieces == 0, "the room has no pieces out before it is started");
    check(xtouch_net_room_take(&room, 1536) == nullptr,
          "the room gives nothing when it has no memory");

    // The room is started.
    xtouch_net_room_start(&room, memory, sizeof(memory));
    check(room.memory == memory, "the room keeps the memory it was given");
    check(room.size == sizeof(memory), "the room keeps the size it was given");

    // The little pieces of the network are given back by the system and not
    // by the network: they come from the memory of the chip.
    check(xtouch_net_room_take(&room, 16) == nullptr,
          "the room refuses a little piece");
    check(room.small == 1, "the room counts the little pieces it refused");
    check(xtouch_net_room_take(&room, 96) == nullptr,
          "the room refuses another little piece");
    check(room.small == 2, "the room counts every little piece it refused");

    // A piece that is too big for the room is not given: the memory of the
    // chip is asked for it.
    check(xtouch_net_room_take(&room, sizeof(memory) + 1) == nullptr,
          "the room refuses a piece that is too big for it");
    check(room.beyond == 1, "the room counts the pieces that are too big for it");

    // The piece of the network is 1536 bytes, and the room gives it.
    void *first = xtouch_net_room_take(&room, 1536);
    check(first != nullptr, "the room gives the piece of the network");
    check(first == memory + XTOUCH_NET_ROOM_HEAD, "the first piece of the room is the first of its memory");
    check(room.pieces == 1, "the room says that one piece is out");
    check(room.used == 1536 + XTOUCH_NET_ROOM_HEAD, "the room says how much is out");

    // The room holds the pieces of the messages that are on their way.
    void *second = xtouch_net_room_take(&room, 1536);
    void *third = xtouch_net_room_take(&room, 1536);
    void *fourth = xtouch_net_room_take(&room, 1536);
    check(second != nullptr, "the room gives a second piece");
    check(third != nullptr, "the room gives a third piece");
    check(fourth != nullptr, "the room gives a fourth piece");
    check(room.pieces == 4, "the room says that four pieces are out");
    check((unsigned char *)second != (unsigned char *)first, "every piece has its own place");
    check((unsigned char *)third != (unsigned char *)second, "every piece has its own place");
    check((unsigned char *)fourth != (unsigned char *)third, "every piece has its own place");

    // The room is full: the piece goes to the memory of the chip.
    check(xtouch_net_room_take(&room, 1536) == nullptr,
          "the room refuses a piece when it is full");
    check(room.refused == 1, "the room counts the pieces it refused");

    // A piece that is given back is free for the next one that asks.
    check(xtouch_net_room_give(&room, second), "the room takes back its own piece");
    check(room.pieces == 3, "the room says that one piece is back");
    void *again = xtouch_net_room_take(&room, 1536);
    check(again == second, "the room gives the piece that came back");

    // A piece that is given back twice is caught.
    check(xtouch_net_room_give(&room, second), "the room takes back its piece");
    check(!xtouch_net_room_give(&room, second),
          "the room refuses a piece that comes back twice");
    check(room.pieces == 3, "the room does not lose a piece when a piece comes back twice");

    // The middle of a piece is not a piece of the room.
    check(!xtouch_net_room_give(&room, (unsigned char *)first + 4),
          "the room refuses the middle of a piece");
    check(!xtouch_net_room_give(&room, (unsigned char *)first + XTOUCH_NET_ROOM_HEAD + 8),
          "the room refuses the middle of a piece");
    check(!xtouch_net_room_give(&room, memory + sizeof(memory)),
          "the room refuses a piece that is past its memory");
    check(!xtouch_net_room_give(&room, nullptr), "the room refuses nothing at all");
    check(xtouch_net_room_inside(&room, (unsigned char *)first + 4),
          "the room knows that the middle of a piece is in its memory");
    check(!xtouch_net_room_inside(&room, memory), "the room does not count the place of the room itself");
    check(!xtouch_net_room_inside(&room, nullptr), "nothing is in the memory of the room");

    // The room gives its memory back when every piece is back: the whole
    // room is one free piece again.
    check(xtouch_net_room_give(&room, first), "the room takes back the big piece");
    void *last = xtouch_net_room_take(&room, 1536);
    check(last != nullptr, "the room gives a piece again");
    check(xtouch_net_room_give(&room, last), "the room takes back that piece");
    check(xtouch_net_room_give(&room, third), "the room takes back the third piece");
    check(xtouch_net_room_give(&room, fourth), "the room takes back the last piece");
    check(room.pieces == 0, "the room has no piece out");
    check(room.used == 0, "the room has nothing out");

    // With the whole room free, the biggest piece of the network fits.
    void *whole = xtouch_net_room_take(&room, 1536);
    check(whole != nullptr, "the room gives the piece of the network again");
    check(xtouch_net_room_give(&room, whole), "the room takes the piece of the network back");

    // The room keeps its memory: the pieces that come back and go out again
    // do not eat the room.
    for (int round = 0; round < 100; round++)
    {
        void *piece = xtouch_net_room_take(&room, 1536);

        if (piece == nullptr)
        {
            check(false, "the room still gives the piece of the network after many rounds");
            break;
        }

        check(xtouch_net_room_give(&room, piece), "the room takes the piece back");
    }

    check(room.used == 0, "the room has nothing out after many rounds");
    check(room.peak <= sizeof(memory), "the room never uses more than it has");

    std::printf("the room of the network: %d checks, %d failures\n", checks, failures);

    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
