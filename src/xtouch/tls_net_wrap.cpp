// The sockets of the secure side.
//
// The sockets of mbedTLS in the framework of Espressif do not know the
// difference between "there is nothing to read yet" and "the connection is
// broken".
//
// The socket of the connection is not blocking: the framework makes it so
// before the handshake. When the socket has nothing to read, the read says
// that it failed, because the test of the framework asks the socket for the
// error that is waiting for it, and a socket that has nothing to read does
// not keep an error waiting.
//
// Two things follow from that, and both of them were seen on the device:
//
//   - The reading of a quiet socket says that the reading failed. The
//     library of MQTT is told that the connection is broken, the device
//     throws the connection away, and the printer is never heard of.
//
//   - The writing of a socket whose room is full says that the writing
//     failed. The record of TLS stays in the room of the library, and the
//     next writing sends it again: the broker of the printer sees the same
//     record twice, and it closes the connection.
//
// The two functions below are put in front of the ones of the framework (the
// link wraps them) and they say the truth: how many bytes went out, and that
// the socket is simply not ready yet.
//
// The file holds no Arduino thing on purpose: it is compiled and tested on
// the desk as well (test/native/tls_net_test.cpp).

#include <errno.h>
#include <stddef.h>

#include <mbedtls/error.h>
#include <mbedtls/net_sockets.h>

#if defined(ARDUINO)

#include <Arduino.h>
#include <esp_system.h>
#include <lwip/sockets.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/time.h>

// The header of the sockets of the chip and the framework of the chip cannot
// be in the same file: the name of the address that is not there is defined by
// the two, and the framework turns it into something else. The two functions
// of the socket are therefore said here, and that is all that is needed.
//
// The two are the ones that the library of the chip uses as well: the socket
// of the framework is made with "lwip_socket", and the library of the chip
// reads it with "lwip_recv" and writes it with "lwip_send".
extern "C" int lwip_send(int socket, const void *buffer, size_t len, int flags);
extern "C" int lwip_recv(int socket, void *buffer, size_t len, int flags);
extern "C" int lwip_ioctl(int socket, long command, void *argument);

#else

#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>

#endif

// How long the reading waits for the bytes that are asked for.
//
// The socket of the connection is not blocking: the framework of Espressif
// makes it so before the handshake, so that the handshake does not wait for
// the other side. A reading of a socket that has nothing to read yet would
// therefore say "nothing" at once, and the library of TLS would ask again and
// again: the task of the MQTT would take the room of the chip away from the
// rest of the device, and the report of the printer would be read in pieces
// of one byte at a time.
//
// The socket is therefore waited for, the way the library of mbedTLS waits
// for it. The wait is short: the device has other things to do, and the
// report of the printer is not lost, it waits in the socket.
//
// The measure of the device named the wait of two hundred milliseconds as a
// wound on the screen: every read of a quiet socket held the task of the
// screen for two hundred milliseconds, and a round of the loop asked for
// several of them — the section of the printer took five hundred and
// eighty-five milliseconds a round, and the finger waited for the round.
// Twenty-five milliseconds is still a wait, and not a spin: the library of
// TLS asks again, and the socket is asked again, and the screen goes on.
#define XTOUCH_NET_WAIT_MICROSECONDS 25000

// Says what the socket did.
//
// The reason of a refusal of the socket is the only thing that tells a quiet
// socket from a broken one, and the reason is not said out loud by the
// library of the framework.
//
// The word is kept short: the saying happens in the task of the MQTT, whose
// stack is small, and a long word costs more stack than the task has.
#if defined(ARDUINO)
static void xtouch_net_say(const char *tag, int fd, int reason)
{
    Serial.printf("[XTouch][Net] %s %d %d\n", tag, fd, reason);
}

// The trace of the sockets.
//
// The trace says every question that is asked of the socket and every answer
// that the socket gives: the number of the socket, the number of the bytes
// that are asked for, and the number of the bytes that came in. The reason of
// the refusal comes with it.
//
// The trace is a thing of the hunt of a failure and is not wanted in the
// firmware that ships.
#if defined(XTOUCH_DEBUG_NET)
// The number of bytes that went out of each socket.
//
// The number says whether the room of the socket is full: a socket that has
// sent a few hundred bytes is not full, and a refusal is then not about the
// room of the socket.
#define XTOUCH_NET_SOCKETS 16
static uint32_t xtouchNetSent[XTOUCH_NET_SOCKETS] = {0};

static void xtouch_net_trace(const char *tag, int fd, int asked, int got, int reason)
{
    // The trace of a socket that waits is said a few times, and then once
    // every half second.
    //
    // A socket that waits half a minute would say a thousand lines, and the
    // thousand lines would be slower than the wait: the device would be
    // changed by the trace itself.
    static uint32_t said = 0;
    static uint32_t lastSaid = 0;

    uint32_t now = millis();

    if (said < 6 || (int32_t)(now - lastSaid) > 500)
    {
        said++;
        lastSaid = now;

        Serial.printf("[XTouch][Net] %s %d %d %d %d (the socket has sent %u bytes)\n",
                      tag, fd, asked, got, reason,
                      (unsigned)(fd >= 0 ? xtouchNetSent[fd % XTOUCH_NET_SOCKETS] : 0));
    }
}
#else
static void xtouch_net_trace(const char *tag, int fd, int asked, int got, int reason)
{
    (void)tag;
    (void)fd;
    (void)asked;
    (void)got;
    (void)reason;
}
#endif
#else
static void xtouch_net_say(const char *tag, int fd, int reason)
{
    (void)tag;
    (void)fd;
    (void)reason;
}
#endif

// The number of the socket.
static int xtouch_net_socket(void *ctx)
{
    if (ctx == NULL)
    {
        return -1;
    }

    return *(const int *)ctx;
}

// Waits for the socket to have something to say.
//
// The socket of the connection is not blocking: the framework of Espressif
// makes it so before the handshake. The reading of a socket that has nothing
// to read yet says "nothing" at once, and the library of TLS asks again and
// again: the task of the MQTT takes the room of the chip away from the rest
// of the device.
//
// The socket is therefore waited for, the way the library of mbedTLS waits
// for it. The wait is short, so that the device is not held up by a printer
// that has nothing to say.
static bool xtouch_net_wait_to_read(int fd)
{
    fd_set readers;
    struct timeval wait;

    FD_ZERO(&readers);
    FD_SET(fd, &readers);

    wait.tv_sec = 0;
    wait.tv_usec = XTOUCH_NET_WAIT_MICROSECONDS;

    int ready = select(fd + 1, &readers, NULL, NULL, &wait);

    return ready > 0;
}

// The number of bytes that are waiting in the socket.
//
// The question is the one of the network itself: "how much is there to read
// in this socket". The answer tells a quiet socket from a socket whose bytes
// the device is not reading: the first one waits for the other side, and the
// second one is a broken device.
#if defined(ARDUINO)
static int xtouch_net_bytes_waiting(int fd)
{
    int count = 0;

    if (lwip_ioctl(fd, FIONREAD, &count) != 0)
    {
        return -1;
    }

    return count;
}

// The trace of the reading of the socket.
//
// The trace says how many bytes were asked for, how many came, and how many
// are still waiting in the socket. The last number is the one that tells a
// printer that is quiet from a device that does not read.
static void xtouch_net_say_the_reading(int fd, int asked, int got)
{
    static uint32_t said = 0;
    static uint32_t lastSaid = 0;

    uint32_t now = millis();

    if (said < 8 || (int32_t)(now - lastSaid) > 1000)
    {
        said++;
        lastSaid = now;

        Serial.printf("[XTouch][Net] the socket %d was asked for %d bytes and gave %d; "
                      "%d bytes are waiting in it\n",
                      fd, asked, got, xtouch_net_bytes_waiting(fd));
    }
}
#endif

extern "C" int __wrap_mbedtls_net_send(void *ctx, const unsigned char *buf, size_t len);
extern "C" int __wrap_mbedtls_net_recv(void *ctx, unsigned char *buf, size_t len);

// Asks the socket and the memory of the chip why they said "not now".
//
// The network of the chip says that it is not ready to receive a piece of a
// message when it cannot keep the piece in its room. There are two rooms in
// the way: the room of the socket (the bytes that are not yet given back by
// the other side) and the memory of the chip (the piece that the network
// copies the message into).
//
// The room of the socket is read with the question of the size of the room:
// the network of the chip answers with the number of bytes that are still
// free in it. The memory of the chip is asked for a piece of the size that
// the network of the chip would ask for, and the piece is given back at
// once: the answer says whether the memory of the chip could keep it.
static void xtouch_net_probe(int fd, int asked)
{
#if defined(XTOUCH_DEBUG_NET)
    // The piece that the network of the chip would ask for: the message, the
    // room of the chip, and the head of the piece.
    size_t piece = (size_t)asked + 64;

    void *room = malloc(piece);
    bool fits = (room != NULL);

    if (room != NULL)
    {
        free(room);
    }

    // The piece that the network of the chip asks for when the pieces of the
    // messages are gathered: the whole size of a piece of the network.
    void *big = malloc(1660);
    bool bigFits = (big != NULL);

    if (big != NULL)
    {
        free(big);
    }

    Serial.printf("[XTouch][Net] the socket %d is full: it asks for %d bytes, "
                  "a piece of %u bytes %s in the memory of the chip, "
                  "a piece of 1660 bytes %s, "
                  "the biggest piece of the chip is %u bytes, "
                  "%u bytes are free\n",
                  fd, asked, (unsigned)piece,
                  fits ? "fits" : "DOES NOT fit",
                  bigFits ? "fits" : "DOES NOT fit",
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT),
                  (unsigned)esp_get_free_heap_size());
#endif
}

// Writes the bytes on the socket.
//
// The number of the bytes that went out is given back, and not the number of
// the last piece: the library of TLS counts what went out, and a number that
// is too small makes it send the same bytes again.
extern "C" int __wrap_mbedtls_net_send(void *ctx, const unsigned char *buf, size_t len)
{
    int fd = xtouch_net_socket(ctx);

    if (fd < 0)
    {
        return MBEDTLS_ERR_NET_INVALID_CONTEXT;
    }

    if (buf == NULL)
    {
        return MBEDTLS_ERR_NET_SEND_FAILED;
    }

    size_t sent = 0;

    while (sent < len)
    {
        int ret = (int)lwip_send(fd, buf + sent, len - sent, 0);

        if (ret > 0)
        {
            sent += (size_t)ret;

#if defined(XTOUCH_DEBUG_NET)
            if (fd >= 0)
            {
                xtouchNetSent[fd % XTOUCH_NET_SOCKETS] += (uint32_t)ret;
            }
#endif

            xtouch_net_trace("send", fd, (int)len, (int)sent, 0);
            continue;
        }
        int reason = errno;

        if (ret < 0 && reason == EINTR)
        {
            continue;
        }

        if (sent > 0)
        {
            // Some of the bytes went out and the socket is full now. The
            // library is told how many went out, and it sends the rest the
            // next time.
            xtouch_net_trace("send", fd, (int)len, (int)sent, reason);

            return (int)sent;
        }

        if (ret == 0)
        {
            // The socket took nothing and said nothing.
            xtouch_net_say("send", fd, reason);
            xtouch_net_trace("send", fd, (int)len, 0, reason);

            return MBEDTLS_ERR_NET_SEND_FAILED;
        }

        if (reason == EAGAIN || reason == EWOULDBLOCK)
        {
            // The room of the socket is full. It is not an error: the library
            // of TLS is told to come back later.
            xtouch_net_probe(fd, (int)len);
            xtouch_net_trace("send", fd, (int)len, 0, reason);

            return MBEDTLS_ERR_SSL_WANT_WRITE;
        }

        if (reason == EPIPE || reason == ECONNRESET)
        {
            xtouch_net_trace("send", fd, (int)len, 0, reason);

            return MBEDTLS_ERR_NET_CONN_RESET;
        }

        xtouch_net_say("send", fd, reason);
        xtouch_net_trace("send", fd, (int)len, 0, reason);

        return MBEDTLS_ERR_NET_SEND_FAILED;
    }

    return (int)sent;
}

// Reads the bytes of the socket.
//
// A socket that has nothing to read yet is not a broken socket: the answer
// says that the room should be read again later.
extern "C" int __wrap_mbedtls_net_recv(void *ctx, unsigned char *buf, size_t len)
{
    int fd = xtouch_net_socket(ctx);

    if (fd < 0)
    {
        return MBEDTLS_ERR_NET_INVALID_CONTEXT;
    }

    if (len == 0)
    {
        xtouch_net_trace("recv", fd, 0, 0, 0);

        return MBEDTLS_ERR_SSL_WANT_READ;
    }

    for (;;)
    {
        // The socket is waited for before it is read: a socket that has
        // nothing to read yet is not a broken socket, and the library of TLS
        // must be told that it should come back later.
        if (!xtouch_net_wait_to_read(fd))
        {
#if defined(XTOUCH_NET_ROOM_TRACE)
            xtouch_net_say_the_reading(fd, (int)len, 0);
#endif
            xtouch_net_trace("recv", fd, (int)len, 0, 0);

            return MBEDTLS_ERR_SSL_WANT_READ;
        }

        // The read takes what is there and does not wait.
        //
        // The network of the chip copies the bytes that come in in its own
        // task, and that task is the one that receives them. When the read
        // asks for more bytes than there are and waits for them in that
        // task, the task cannot receive the bytes that are on their way: the
        // connection waits for the other side, and the other side waits for
        // the window of the connection to open. The message then stops in the
        // middle for as long as the time of the socket lasts, and the device
        // reads the rest of the message as if it were the beginning of the
        // next one.
        //
        // The question "is there something to read" was already asked above,
        // with the wait of the network. The read itself therefore does not
        // wait: the task of the network is never held by a read.
        int ret = (int)lwip_recv(fd, buf, len, MSG_DONTWAIT);

        if (ret > 0)
        {
#if defined(XTOUCH_NET_ROOM_TRACE)
            xtouch_net_say_the_reading(fd, (int)len, ret);
#endif
            xtouch_net_trace("recv", fd, (int)len, ret, 0);

            return ret;
        }

        int reason = errno;

        if (ret == 0)
        {
            // The other side closed the connection.
            xtouch_net_trace("recv", fd, (int)len, 0, reason);

            return MBEDTLS_ERR_NET_CONN_RESET;
        }

        if (reason == EINTR)
        {
            continue;
        }

        if (reason == EAGAIN || reason == EWOULDBLOCK)
        {
            // The socket has nothing to read yet.
            xtouch_net_trace("recv", fd, (int)len, 0, reason);

            return MBEDTLS_ERR_SSL_WANT_READ;
        }

        if (reason == EPIPE || reason == ECONNRESET)
        {
            xtouch_net_trace("recv", fd, (int)len, 0, reason);

            return MBEDTLS_ERR_NET_CONN_RESET;
        }

        xtouch_net_say("recv", fd, reason);
        xtouch_net_trace("recv", fd, (int)len, 0, reason);

        return MBEDTLS_ERR_NET_RECV_FAILED;
    }
}
