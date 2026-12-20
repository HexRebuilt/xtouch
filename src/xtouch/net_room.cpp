// The room of the pieces of the network.
//
// See net_room.hpp for the story of the room.
//
// The room is put in place of the memory of the network of the chip: every
// piece that the network asks for comes from the room when the room has room
// for it, and from the memory of the chip when it does not. The pieces that
// are too big for the room (the two buffers of a record of the network) are
// asked for at the start of the device, when the memory of the chip is still
// in one piece.

#include "net_room.hpp"

// The room of the network.
//
// The room lives in the slow memory of the clock of the chip: four pieces of
// a message of the network. The pieces that the room cannot hold are asked
// for from the room of the pieces of TLS, which is one piece of memory that
// the radio of the chip cannot break, and from the memory of the chip when
// both of them have no room.
//
// The room of the ordinary memory of the chip was tried and was refused: the
// radio of the chip was left with the biggest piece of 11764 bytes, and the
// radio joined the network but no packet of it ever went out.
static XTouchNetRoom xtouchNetRoom;

#if defined(ARDUINO) || defined(ESP_PLATFORM)

#include <Arduino.h>
#include <esp_attr.h>
#include <esp_system.h>
#include <lwip/mem.h>

#include "freertos/FreeRTOS.h"

#include "tls_room.hpp"

// The state of the network when it refuses a message.
//
// The network of the chip says that it is not ready to receive a piece of a
// message, and it does not say why. The state of the piece of the network
// that carries the message says it: the room of the socket, the number of
// pieces that are waiting in it, the window of the other side.
//
// The probe is put in front of the function of the network with the link (the
// link wraps it). It says nothing when the flag of the hunt is not set, and
// the firmware that ships does not set it.
#include <lwip/err.h>
#include <lwip/tcp.h>
#include <lwip/netif.h>
#include <lwip/ip4.h>
#include <lwip/prot/ip4.h>
#include <lwip/prot/tcp.h>

extern "C" err_t __real_tcp_write(struct tcp_pcb *pcb, const void *data, u16_t len,
                                  u8_t apiflags);

extern "C" err_t __wrap_tcp_write(struct tcp_pcb *pcb, const void *data, u16_t len,
                                  u8_t apiflags)
{
    err_t answer = __real_tcp_write(pcb, data, len, apiflags);

#if defined(XTOUCH_DEBUG_NET) || defined(XTOUCH_NET_ROOM_TRACE)
    // The state of the piece of the network that carries the message.
    //
    // - the room of the socket: the bytes that may still be sent
    // - the pieces that are waiting in the room of the socket
    // - the window of the other side: the bytes it is willing to receive
    // - the window of this side: the bytes it is willing to receive, and the
    //   window it has told the other side about
    // - the pieces are gathered or not
    {
        static uint32_t lastSaid = 0;

        if (millis() - lastSaid > 500)
        {
            lastSaid = millis();

            Serial.printf("[XTouch][Net] the network writes %u bytes: %d; "
                          "the room of the socket has %u bytes free, "
                          "%u pieces are waiting, "
                          "the window of the other side is %u bytes, "
                          "the window of this side is %u bytes, "
                          "the window that is told about is %u bytes, "
                          "the size of a piece is %u bytes, "
                          "the pieces are gathered: %d, the state: %d\n",
                          (unsigned)len, (int)answer,
                          (unsigned)pcb->snd_buf, (unsigned)pcb->snd_queuelen,
                          (unsigned)pcb->snd_wnd,
                          (unsigned)pcb->rcv_wnd, (unsigned)pcb->rcv_ann_wnd,
                          (unsigned)pcb->mss,
                          (pcb->flags & TF_NODELAY) ? 0 : 1, (int)pcb->state);
        }
    }
#endif

    return answer;
}

// The lock of the room.
//
// The room is touched by the task of the network of the chip (which is the
// task of the core of the chip) and by the task of the printer, and the two
// can ask for a piece at the same time.
static portMUX_TYPE xtouchNetRoomMux = portMUX_INITIALIZER_UNLOCKED;

#define XTOUCH_NET_ROOM_LOCK() portENTER_CRITICAL(&xtouchNetRoomMux)
#define XTOUCH_NET_ROOM_UNLOCK() portEXIT_CRITICAL(&xtouchNetRoomMux)

// The number of the pieces that every source refused: the room of the
// network, the room of the pieces of TLS and the memory of the chip.
static volatile uint32_t xtouchNetStarved = 0;

uint32_t xtouch_net_room_starved(void)
{
    return xtouchNetStarved;
}

// The memory of the room lives in the slow memory of the clock of the chip.
//
// That memory is not part of the memory of the chip: the radio of the chip
// and the two connections of TLS cannot break it in pieces and cannot take it
// away. There were 7560 bytes of it free in this build, and the room takes
// 6400 of them.
//
// The link says that the room does not fit in the slow memory of the clock of
// the chip when it does not fit: the link stops the build, and a build that
// stops is better than a device whose network is in pieces.
//
// The room is aligned the way the memory of the chip aligns its pieces: the
// network of the chip puts the head of a piece of the network in the piece
// itself, and the head wants an address that is a multiple of four.
static unsigned char xtouchNetRoomMemory[XTOUCH_NET_ROOM_SIZE]
    __attribute__((aligned(8))) RTC_SLOW_ATTR;

// The memory of the network of the chip.
//
// The library of the network asks for its pieces with this function, and gives
// them back with the other one. The link puts the room in front of them.
extern "C" void *__real_mem_malloc(mem_size_t size);
extern "C" void *__real_mem_free(void *mem);

extern "C" void *__wrap_mem_malloc(mem_size_t size)
{
    void *answer = NULL;

    XTOUCH_NET_ROOM_LOCK();
    answer = xtouch_net_room_take(&xtouchNetRoom, (size_t)size);
    XTOUCH_NET_ROOM_UNLOCK();

    if (answer == NULL && (size_t)size >= XTOUCH_NET_ROOM_MIN_PIECE)
    {
        // The slow memory of the clock of the chip had no room: the room of
        // the pieces of TLS is asked for it.
        //
        // That room is one piece of memory that was taken before the radio
        // was asked for the network, so the radio of the chip cannot break it
        // in pieces and cannot take it away. The memory of the chip is in
        // bits when the printer is connected, and the network of the chip
        // wants a piece of 1536 bytes for every message it sends: the piece
        // has to come from a room, and the room of the pieces of TLS is the
        // only one that is still in one piece at that moment.
        answer = xtouch_tls_room_take_piece((size_t)size);
    }

    if (answer == NULL)
    {
        // The room had no room for the piece: the memory of the chip is asked
        // for it, the way it was asked for before the room was there.
        answer = __real_mem_malloc(size);

        if (answer == NULL)
        {
            // Every source refused the piece: the room, the room of TLS and
            // the memory of the chip. The network of the chip goes on without
            // the piece, and a message that wants it is dropped. The number
            // of the refusals is kept: it is the number that says whether the
            // device starves of pieces, and the watch of the deaf link says
            // it out loud.
            xtouchNetStarved++;
        }

#if defined(XTOUCH_DEBUG_NET) || defined(XTOUCH_NET_ROOM_TRACE)
        {
            static uint32_t lastSaid = 0;

            if (millis() - lastSaid > 500)
            {
                lastSaid = millis();
                Serial.printf("[XTouch][Net room] the room had no room for a piece of %u bytes; "
                              "%u pieces are out, %u refused, %u too small, %u too big; "
                              "the chip has %d bytes free, %d in one piece\n",
                              (unsigned)size,
                              (unsigned)xtouchNetRoom.pieces,
                              (unsigned)xtouchNetRoom.refused,
                              (unsigned)xtouchNetRoom.small,
                              (unsigned)xtouchNetRoom.beyond,
                              (int)ESP.getFreeHeap(),
                              (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
            }
        }
#endif
    }

    return answer;
}

extern "C" void __wrap_mem_free(void *mem)
{
    if (mem == NULL)
    {
        __real_mem_free(mem);

        return;
    }

    bool inside = false;
    bool ours = false;

    XTOUCH_NET_ROOM_LOCK();
    inside = xtouch_net_room_inside(&xtouchNetRoom, mem);

    if (inside)
    {
        ours = xtouch_net_room_give(&xtouchNetRoom, mem);
    }
    XTOUCH_NET_ROOM_UNLOCK();

    if (inside)
    {
        // The piece is in the room of the network, and the room does not know
        // it: it is a piece that was given back twice, or the middle of a
        // piece. The memory of the chip never had it, and it must not be
        // asked to give it back: the piece is left alone.
        if (!ours)
        {
#if defined(XTOUCH_DEBUG_NET)
            Serial.printf("[XTouch][Net room] a piece that the room does not know goes back\n");
#endif
        }

        return;
    }

    // The piece may be a piece of the room of the pieces of TLS: the network
    // takes its big pieces from there when the slow memory of the clock of
    // the chip has no room.
    if (xtouch_tls_room_give_piece(mem))
    {
        return;
    }

    // The piece is not a piece of the room: it came from the memory of the
    // chip, and it goes back there.
    __real_mem_free(mem);
}

extern "C" void xtouch_net_room_start_room(void)
{
    // The slow memory of the clock of the chip keeps what it had when the
    // device went to sleep: the pieces that were out then are not out now.
    XTOUCH_NET_ROOM_LOCK();
    xtouch_net_room_start(&xtouchNetRoom, xtouchNetRoomMemory, sizeof(xtouchNetRoomMemory));
    XTOUCH_NET_ROOM_UNLOCK();

    Serial.printf("[XTouch][Net room] the room of the network is %u bytes; "
                  "the chip has %d bytes free, %d in one piece\n",
                  (unsigned)sizeof(xtouchNetRoomMemory),
                  (int)ESP.getFreeHeap(),
                  (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
}

extern "C" const XTouchNetRoom *xtouch_net_room_state(void)
{
    return &xtouchNetRoom;
}

extern "C" void xtouch_net_room_report(void)
{
    const XTouchNetRoom *room = &xtouchNetRoom;

    Serial.printf("[XTouch][Net room] %u of %u bytes are out, "
                  "%u pieces, the peak %u bytes, "
                  "%u refused, %u too small, %u too big for the room; "
                  "the chip has %d bytes free, %d in one piece\n",
                  (unsigned)room->used, (unsigned)room->size,
                  (unsigned)room->pieces, (unsigned)room->peak,
                  (unsigned)room->refused, (unsigned)room->small,
                  (unsigned)room->beyond,
                  (int)ESP.getFreeHeap(),
                  (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
}

#else

// The host has one thread in the test, and the room needs no lock there.
extern "C" void xtouch_net_room_start_room(void)
{
    xtouch_net_room_start(&xtouchNetRoom, nullptr, 0);
}

extern "C" const XTouchNetRoom *xtouch_net_room_state(void)
{
    return &xtouchNetRoom;
}

extern "C" void xtouch_net_room_report(void)
{
}

#endif
