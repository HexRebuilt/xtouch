// Native test for the sockets of the secure side.
//
// The sockets of mbedTLS in the framework of Espressif do not know the
// difference between "there is nothing to read yet" and "the connection is
// broken". The link puts two functions in front of the ones of the framework,
// and those two functions say the truth: how many bytes went out, and that
// the socket is simply not ready yet.
//
// The test is made on the desk, with the sockets of the desk: the two
// functions of the chip are the two functions of the desk with another name.
//
// Build and run:
//   g++ -std=c++14 -O1 -Wall -I../../src tls_net_test.cpp ../../src/xtouch/tls_net_wrap.cpp -o tls_net_test

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <mbedtls/error.h>
#include <mbedtls/net_sockets.h>

static int checks = 0;
static int failures = 0;

static void check(bool condition, const char *what)
{
    checks++;

    if (!condition)
    {
        failures++;
        printf("  FAIL  %s\n", what);
    }
}

static void checkInt(int actual, int expected, const char *what)
{
    checks++;

    if (actual != expected)
    {
        failures++;
        printf("  FAIL  %s (expected %d, got %d)\n", what, expected, actual);
    }
}

// The two functions of the sockets of the chip.
//
// The test uses the sockets of the desk, and the two functions of the chip
// are the two functions of the desk with another name.
extern "C" int lwip_send(int socket, const void *buffer, size_t len, int flags)
{
    return (int)send(socket, buffer, len, flags);
}

extern "C" int lwip_recv(int socket, void *buffer, size_t len, int flags)
{
    return (int)recv(socket, buffer, len, flags);
}

// The functions that the link puts in front of the ones of the framework.
extern "C" int __wrap_mbedtls_net_send(void *ctx, const unsigned char *buf, size_t len);
extern "C" int __wrap_mbedtls_net_recv(void *ctx, unsigned char *buf, size_t len);

int main()
{
    // Two sockets that talk to each other.
    int pair[2] = {-1, -1};

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0)
    {
        printf("  FAIL  the pair of sockets could not be made\n");
        return 1;
    }

    int one = pair[0];
    int two = pair[1];

    // The writing says how many bytes went out.
    const unsigned char body[5] = {1, 2, 3, 4, 5};

    checkInt(__wrap_mbedtls_net_send(&one, body, sizeof(body)), (int)sizeof(body),
             "the writing says how many bytes went out");

    unsigned char got[8] = {0};

    checkInt(__wrap_mbedtls_net_recv(&two, got, sizeof(got)), 5,
             "the reading says how many bytes came in");
    check(memcmp(got, body, sizeof(body)) == 0, "the bytes that came in are the bytes that went out");

    // A socket that has nothing to read yet is not a broken socket.
    fcntl(two, F_SETFL, fcntl(two, F_GETFL, 0) | O_NONBLOCK);

    checkInt(__wrap_mbedtls_net_recv(&two, got, sizeof(got)), MBEDTLS_ERR_SSL_WANT_READ,
             "a quiet socket says that it is not ready yet");

    // The writing of a socket whose room is full is not an error either.
    //
    // The room of the socket of the chip is small, and a record of TLS that
    // does not fit is sent again later. The library of TLS has to be told
    // that it must come back, and not that the writing failed.
    fcntl(one, F_SETFL, fcntl(one, F_GETFL, 0) | O_NONBLOCK);

    int big = 1 << 20;
    unsigned char *room = (unsigned char *)malloc((size_t)big);

    if (room == NULL)
    {
        printf("  FAIL  the room of the test could not be made\n");
        return 1;
    }

    memset(room, 'x', (size_t)big);

    int filled = 0;

    for (int i = 0; i < 64; i++)
    {
        int ret = __wrap_mbedtls_net_send(&one, room, (size_t)big);

        if (ret == MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            // The room of the socket is full: the library is told to come
            // back later.
            filled++;
            break;
        }

        if (ret <= 0)
        {
            break;
        }
    }

    check(filled > 0, "a socket whose room is full says that it is not ready yet");

    free(room);

    // A socket that the other side closed is a broken socket.
    close(two);

    checkInt(__wrap_mbedtls_net_recv(&one, got, sizeof(got)), MBEDTLS_ERR_NET_CONN_RESET,
             "a closed socket says that the connection is over");

    // A room that is not a socket is not a socket.
    checkInt(__wrap_mbedtls_net_send(NULL, body, sizeof(body)), MBEDTLS_ERR_NET_INVALID_CONTEXT,
             "a room that is not there is refused");

    checkInt(__wrap_mbedtls_net_recv(NULL, got, sizeof(got)), MBEDTLS_ERR_NET_INVALID_CONTEXT,
             "a room that is not there is refused");

    // Nothing to read is nothing to read, and not an error.
    checkInt(__wrap_mbedtls_net_recv(&one, got, 0), MBEDTLS_ERR_SSL_WANT_READ,
             "a reading of no bytes is not ready yet");

    close(one);

    printf("  the sockets of the secure side: %d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
