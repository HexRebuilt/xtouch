// Host test for the TLS session of the provisioning portal.
//
// The portal has to serve HTTPS. This test runs a real handshake: the
// firmware side of the test is the same code the device runs, and the other
// side is OpenSSL, the way a browser would behave.
//
// Build and run:
//   ./test/native/run.sh

#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "xtouch/provision_cert.hpp"
#include "xtouch/provision_tls.hpp"

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition)
    {
        failures++;
        printf("  FAIL  %s\n", what);
    }
}

// The transport over a socket.
static int socketRead(void *context, unsigned char *buffer, size_t length)
{
    int socket = *(int *)context;
    ssize_t got = recv(socket, buffer, length, 0);

    if (got > 0)
    {
        return (int)got;
    }

    if (got == 0)
    {
        // The peer closed the connection.
        return 0;
    }

    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
    {
        return MBEDTLS_ERR_SSL_WANT_READ;
    }

    return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

static int socketWrite(void *context, const unsigned char *buffer, size_t length)
{
    int socket = *(int *)context;
    ssize_t sent = send(socket, buffer, length, 0);

    if (sent >= 0)
    {
        return (int)sent;
    }

    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
    {
        return MBEDTLS_ERR_SSL_WANT_WRITE;
    }

    return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

// The answer of the little server the test runs.
static const char *serverResponse = "HTTP/1.1 200 OK\r\n"
                                    "Content-Type: text/plain\r\n"
                                    "Content-Length: 5\r\n"
                                    "Connection: close\r\n"
                                    "\r\n"
                                    "hello";

// Answers one request of a browser and gives the connection back.
//
// The portal serves one browser after the other with the same server side:
// the certificate and the key of the device are read out of the memory of
// the chip once. The browser that comes second has to be served as well,
// and the memory of the session has to stay the same.
static void serveOne(XTouchTlsSession *session, int client)
{
    struct timeval timeout;
    timeout.tv_sec = 10;
    timeout.tv_usec = 0;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

    XTouchTlsTransport transport;
    transport.read = socketRead;
    transport.write = socketWrite;
    transport.context = &client;

    int ret = xtouch_tls_connect(session, transport);

    if (ret != 0)
    {
        fprintf(stderr, "the connection could not be started: %d\n", ret);
        _exit(11);
    }

    // The handshake needs a few rounds, so it is repeated as long as the
    // transport has nothing to offer.
    for (int attempt = 0; attempt < 100; attempt++)
    {
        ret = xtouch_tls_handshake(session);
        if (ret == 0)
        {
            break;
        }
        if (ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            fprintf(stderr, "the handshake failed: %d\n", ret);
            _exit(12);
        }
    }

    if (ret != 0)
    {
        _exit(13);
    }

    unsigned char request[1024];
    int got = xtouch_tls_read(session, request, sizeof(request) - 1);

    if (got <= 0)
    {
        fprintf(stderr, "the request was not read: %d\n", got);
        _exit(14);
    }

    request[got] = '\0';

    if (strstr((const char *)request, "GET / HTTP/1.1") == NULL)
    {
        fprintf(stderr, "the request was not the one that was sent: %s\n", request);
        _exit(15);
    }

    // What was agreed on is written out, so the parent can look at it.
    FILE *info = fopen("test/native/out-tls-info.txt", "w");
    if (info != NULL)
    {
        fprintf(info, "%s\n%s\n", xtouch_tls_version(session), xtouch_tls_cipher(session));
        fclose(info);
    }

    size_t length = strlen(serverResponse);
    size_t written = 0;

    while (written < length)
    {
        int step = xtouch_tls_write(session, (const unsigned char *)serverResponse + written, length - written);
        if (step <= 0)
        {
            _exit(16);
        }
        written += (size_t)step;
    }

    // The connection is given back, but the server side of the portal
    // stays for the next browser.
    xtouch_tls_disconnect(session);

    // The room of the connection stays as well.
    //
    // The device takes that room at the start, while the memory of the chip
    // is still in one piece, and every browser after that uses it again. A
    // portal that gave the room back could not open its page again, because
    // the memory of the chip is in bits by then.
    FILE *state = fopen("test/native/out-tls-state.txt", "a");

    if (state != NULL)
    {
        fprintf(state, "serverReady=%d contextReady=%d\n",
                session->serverReady ? 1 : 0,
                session->contextReady ? 1 : 0);
        fclose(state);
    }
}

// Runs the server in a child process. It answers two requests and stops.
static void runServer(const char *certPem, const char *keyPem, int listener)
{
    XTouchTlsSession session;
    memset(&session, 0, sizeof(session));

    int ret = xtouch_tls_server(&session, certPem, keyPem);

    if (ret != 0)
    {
        fprintf(stderr, "the session could not be prepared: %d\n", ret);
        _exit(11);
    }

    // The room of the connection is taken before the first browser comes,
    // the way the device does it: the memory of the chip is in one piece
    // only at the start.
    ret = xtouch_tls_open(&session);

    if (ret != 0)
    {
        fprintf(stderr, "the room of the connection could not be taken: %d\n", ret);
        _exit(12);
    }

    for (int round = 0; round < 2; round++)
    {
        int client = accept(listener, NULL, NULL);

        if (client < 0)
        {
            _exit(10);
        }

        serveOne(&session, client);
        close(client);
    }

    xtouch_tls_end(&session);
    _exit(0);
}

static void writeFile(const char *path, const char *content)
{
    FILE *file = fopen(path, "w");
    if (file == NULL)
    {
        return;
    }
    fwrite(content, 1, strlen(content), file);
    fclose(file);
}

static char *readFile(const char *path)
{
    static char buffer[8192];
    FILE *file = fopen(path, "r");
    if (file == NULL)
    {
        return NULL;
    }
    size_t got = fread(buffer, 1, sizeof(buffer) - 1, file);
    buffer[got] = '\0';
    fclose(file);
    return buffer;
}

int main(void)
{
    printf("provision tls\n");

    unsigned char key[XTOUCH_SEC1_KEY_BYTES];
    if (xtouch_cert_generate_key(key, sizeof(key)) != 0)
    {
        printf("  FAIL  a key is generated\n");
        return 1;
    }

    char certPem[XTOUCH_CERT_PEM_MAX];
    char keyPem[XTOUCH_CERT_KEY_PEM_MAX];

    if (xtouch_cert_self_signed("xtouch-test", "127.0.0.1", key, sizeof(key),
                                 certPem, sizeof(certPem), keyPem, sizeof(keyPem)) != 0)
    {
        printf("  FAIL  a certificate is built\n");
        return 1;
    }

    writeFile("test/native/out-tls-cert.pem", certPem);
    writeFile("test/native/out-tls-key.pem", keyPem);

    // The listener the server waits on.
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0)
    {
        printf("  FAIL  a socket is opened\n");
        return 1;
    }

    int reuse = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;

    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) != 0)
    {
        printf("  FAIL  the socket is bound\n");
        return 1;
    }

    socklen_t addressLen = sizeof(address);
    getsockname(listener, (struct sockaddr *)&address, &addressLen);
    int port = ntohs(address.sin_port);

    if (listen(listener, 1) != 0)
    {
        printf("  FAIL  the socket listens\n");
        return 1;
    }

    pid_t child = fork();

    if (child == 0)
    {
        runServer(certPem, keyPem, listener);
        _exit(0);
    }

    if (child < 0)
    {
        printf("  FAIL  the server starts\n");
        return 1;
    }

    remove("test/native/out-tls-state.txt");

    // The request the browser sends.
    writeFile("test/native/out-request.txt",
              "GET / HTTP/1.1\r\n"
              "Host: 127.0.0.1\r\n"
              "User-Agent: openssl\r\n"
              "\r\n");

    char command[512];
    int status = 0;

    // Two browsers come to the portal.
    //
    // The portal serves one browser after the other with the same server
    // side, so the second one has to be served as well. Before, the
    // session was made again for every browser and the memory of the old
    // one was left behind: the portal ran out of memory after a few
    // visitors and the page stopped opening.
    for (int round = 1; round <= 2; round++)
    {
        snprintf(command, sizeof(command),
                 "openssl s_client -quiet -connect 127.0.0.1:%d "
                 "-CAfile test/native/out-tls-cert.pem -verify_return_error "
                 "< test/native/out-request.txt > test/native/out-response-%d.txt "
                 "2> test/native/out-sclient.txt",
                 port, round);

        status = system(command);

        check(WEXITSTATUS(status) == 0, "OpenSSL accepted the certificate of the device");

        char responsePath[64];
        snprintf(responsePath, sizeof(responsePath), "test/native/out-response-%d.txt", round);

        const char *response = readFile(responsePath);
        check(response != NULL && strstr(response, "HTTP/1.1 200 OK") != NULL,
              "the response reaches the browser");
        check(response != NULL && strstr(response, "hello") != NULL,
              "the body of the response reaches the browser");
    }

    int serverStatus = 0;
    waitpid(child, &serverStatus, 0);

    check(WIFEXITED(serverStatus) && WEXITSTATUS(serverStatus) == 0,
          "the server answered both browsers without an error");

    // The room of the connection stays when the browser is gone, and the
    // server side of the portal stays: the next browser is served without
    // the long wait of the key and without asking the chip for room that is
    // not there any more.
    const char *state = readFile("test/native/out-tls-state.txt");
    check(state != NULL && strstr(state, "serverReady=1 contextReady=1") != NULL,
          "the room of the connection stays and the server side stays");

    // OpenSSL has to accept the certificate of the device.
    const char *clientLog = readFile("test/native/out-sclient.txt");
    check(clientLog != NULL && strstr(clientLog, "verify return:1") != NULL,
          "the certificate was verified");

    const char *info = readFile("test/native/out-tls-info.txt");
    check(info != NULL && strstr(info, "TLSv1.2") != NULL, "the connection speaks TLS 1.2");
    check(info != NULL && strstr(info, "ECDHE-ECDSA") != NULL, "the connection uses a cipher with forward secrecy");

    close(listener);

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
