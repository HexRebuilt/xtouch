// The connection of the device to the places of the internet.
//
// The story of the connection is in internet_client.h.

#include <Arduino.h>
#include <new>
#include <stdio.h>
#include <string.h>

#include "certificate.h"
#include "clock_of_day.h"
#include "debug.h"
#include "http_exchange.hpp"
#include "internet_client.h"
#include "secure_client.h"

// The connection of the questions to the internet.
//
// The room of the connection is about twenty kilobytes, and it is taken once:
// the questions of the device are made every ten seconds, and a connection
// that is made and given back every ten seconds leaves the memory of the chip
// in pieces. The pieces of the memory of the chip are what the handshake of TLS
// asks for.
//
// The connection is made when it is needed and not at the start of the
// program: the room of a connection of TLS that is taken at the start is taken
// from a memory that is in one piece, and the room of one that is taken later
// is taken from a memory that is full of small pieces. The room that is asked
// for is five kilobytes, and five kilobytes in one piece are found even in a
// memory that is in pieces.
//
// The CLIENT of the connection, on the other hand, is made when it is needed.
//
// The client of the core of the chip holds the room of the connection of TLS
// inside it, and that room is two thousand two hundred bytes in one piece.
// The memory of the chip is in pieces when the question is made, and the room
// is asked for from the room of the pieces of TLS when the memory of the chip
// cannot serve it (see room_allocator.cpp). The room of the pieces of TLS is
// one piece of memory that the radio of the chip cannot break, and the room
// of the client comes from there.
//
// The client is made with a `new` that is caught: a client that cannot be
// made is a question that is not asked, and the device says so. It is never
// a device that stops itself.
static XtouchSecureClient *xtouchInternetClient = NULL;

// True when the connection is open.
static bool xtouchInternetOpen = false;

// The certificate that is on the open connection.
//
// The certificate of a connection cannot be changed while it is open, so the
// slot is kept here: a question that asks for another certificate gets a
// connection of its own.
static int xtouchInternetSlot = -1;

// True when the last question was refused because of the certificate of the
// thing.
static bool xtouchInternetRefused = false;

// The room of the body of the answer.
//
// The room is taken when the device starts, while the memory of the chip is
// still in one piece. See internet_client.h for the story of the room.
static String xtouchInternetBody;

// Takes the room of the body of the answer.
//
// The room of the answer is a String, and a String that grows asks the
// memory of the chip for a bigger room every time it grows. After the
// handshake of TLS the memory of the chip is in pieces, and a room of two
// kilobytes is not found any more: the answer of the server is then cut
// short. The room is therefore taken here, while the memory of the chip is
// still in one piece, and the answer of the server goes into it whole.
bool xtouch_internet_body_room_take(void)
{
    xtouchInternetBody = "";

    if (!xtouchInternetBody.reserve(XTOUCH_INTERNET_BODY_ROOM))
    {
        ConsoleError.println(F("[XTouch][Net] The memory of the chip did not give the room of the answer"));

        return false;
    }

    xtouchInternetBody = "";

    return true;
}

// The room of the body of the answer.
String &xtouch_internet_body(void)
{
    return xtouchInternetBody;
}

// The source of the bytes of an answer.
//
// The core of the chip says that the answer is over with a number that is
// negative, and the number is the size of the room: a number that is bigger
// than the room means that the connection broke.
class XTouchClientSource : public XTouchHttpSource
{public:
    Client *client;

    // The secure connection, when there is one: it knows the reason of a
    // failure that the plain connection does not know.
    XtouchSecureClient *secure;

    // How long the reading waits for the bytes of the answer.
    unsigned long waitMs;

    // Reads the bytes of the answer, and waits for them.
    //
    // The door that the core of the chip opens is not a door that waits: it
    // is opened without waiting, and a question that is asked before the
    // answer of the server is there finds nothing at all. The answer of a
    // server of the internet comes a few milliseconds after the question, so
    // a reader that asks once and gives up hears nothing, ever.
    //
    // The reading therefore waits, and it asks again and again until the
    // bytes come, the door breaks, or the time of the question is over.
    int readBytes(char *buffer, size_t size) override
    {
        uint32_t start = millis();
        int tried = 0;

        for (;;)
        {
            int read = client->read((uint8_t *)buffer, size);

            if (read > 0)
            {
                return read;
            }

            tried++;

            // The door broke: the core of the chip closed it.
            bool alive = client->connected();

            if (!alive)
            {
                sayTheFailure(read, "the door is broken");

                return -1;
            }

            if ((uint32_t)(millis() - start) >= waitMs)
            {
                sayTheFailure(read, "the time of the question is over");

                return -1;
            }

            delay(1);
        }
    }

private:
    // Says why the answer of the server did not come.
    //
    // The message is said once, when the reading gives up: the reading asks
    // again and again while it waits, and a message for every question would
    // fill the log with the same words.
    void sayTheFailure(int read, const char *why)
    {
        char reason[128] = "";

        if (secure != NULL)
        {
            secure->lastError(reason, sizeof(reason));
        }

        ConsoleError.printf("[XTouch][Net] The answer did not come: %d, %s (%s)\n",
                            read, why, reason);
    }
};
// The place where the body of the answer goes.
class XTouchStringSink : public XTouchHttpSink
{
public:
    String *out;

    // The room of the answer.
    //
    // The room is a number of its own: the capacity of a String is not to be
    // asked for from the outside, and the room of the answer is known anyway.
    size_t room;

    bool put(const char *data, size_t length) override
    {
        // The room of the answer is full.
        //
        // The answer of the server is longer than the room of the device, and
        // the device says so instead of reading half of an answer: a piece of
        // an answer looks like an answer and says something that is not true.
        if (out->length() + length > room)
        {
            return false;
        }

        out->concat(data, length);

        return true;
    }
};

// The pieces of an address.
//
// The address of a thing is made of three pieces: the name of the server, the
// door, and the place of the thing on the server.
struct XTouchInternetAddress
{
    char host[128];
    uint16_t port;
    const char *path;
    bool secure;
};

// Takes an address apart.
//
// Returns false when the address is not a whole address.
static bool xtouch_internet_split(const char *url, XTouchInternetAddress &address)
{
    if (url == NULL || url[0] == '\0')
    {
        return false;
    }

    const char *start = url;

    if (strncmp(url, "https://", 8) == 0)
    {
        start = url + 8;
        address.secure = true;
        address.port = 443;
    }
    else if (strncmp(url, "http://", 7) == 0)
    {
        start = url + 7;
        address.secure = false;
        address.port = 80;
    }
    else
    {
        return false;
    }

    size_t length = 0;

    while (start[length] != '\0' && start[length] != '/' && start[length] != ':' &&
           length < sizeof(address.host) - 1)
    {
        address.host[length] = start[length];
        length++;
    }

    // The name of the server does not fit: the address is not used, because a
    // name that is cut short is the name of another server.
    if (start[length] != '\0' && start[length] != '/' && start[length] != ':')
    {
        return false;
    }

    address.host[length] = '\0';

    if (length == 0)
    {
        return false;
    }

    if (start[length] == ':')
    {
        int door = 0;
        length++;

        while (start[length] >= '0' && start[length] <= '9')
        {
            door = (door * 10) + (start[length] - '0');
            length++;
        }

        if (door <= 0 || door > 65535)
        {
            return false;
        }

        address.port = (uint16_t)door;
    }

    address.path = (start[length] == '/') ? start + length : "/";

    return true;
}

// The connection of the questions.
//
// The connection is made once and kept: the handshake of TLS is made once and
// not once a minute, and the room of the chip stays the same. See
// internet_client.h for the story of the connection.
//
// Returns NULL when the connection could not be opened.
static XtouchSecureClient *xtouch_internet_open(const XTouchInternetAddress &address,
                                                 XTouchCertificateSlot slot,
                                                 int seconds = 20)
{
    // The certificate of a connection cannot be changed while it is open.
    if (xtouchInternetOpen && xtouchInternetSlot != (int)slot)
    {
        xtouch_internet_close();
    }

    // The connection is open: it is used as it is.
    //
    // The device does not ask the connection whether it is still there: the
    // core of the chip asks the other side of the connection whether it has
    // something to say, and that question waits for the other side to speak.
    // A connection that the server has closed is found out when the question
    // does not come back, and the question is then made again.
    if (xtouchInternetOpen && xtouchInternetClient != NULL)
    {
        return xtouchInternetClient;
    }

    if (xtouchInternetClient == NULL)
    {
        // The client is made with a question that is caught.
        //
        // The room of the connection of TLS is inside the client, and the
        // room is two thousand two hundred bytes in one piece. The memory of
        // the chip is in pieces when the question is made, and the room of
        // the pieces of TLS serves it when the memory of the chip cannot
        // (see room_allocator.cpp). When even that room has no room, the
        // library throws, and the throw is caught here: the question is not
        // asked and the device goes on. The device that stops itself is the
        // device that the user cannot reach, and the page of the setup is
        // where the user goes when something is wrong.
        XtouchSecureClient *client = NULL;

        try
        {
            client = new (std::nothrow) XtouchSecureClient();
        }
        catch (...)
        {
            client = NULL;
        }

        if (client == NULL)
        {
            ConsoleError.println(F("[XTouch][Net] The device did not have the room for the connection"));
            return NULL;
        }

        xtouchInternetClient = client;
    }

    // The certificate goes on the connection before the handshake: the
    // certificate of a connection cannot be put on it afterwards.
    xtouch_certificate_apply_slot(*xtouchInternetClient, slot);

    xtouchInternetRefused = false;

    xtouchInternetClient->setTimeout(seconds);
    xtouchInternetClient->setHandshakeTimeout(seconds);

    if (!xtouchInternetClient->connect(address.host, address.port))
    {
        // A thing that refused the certificate is remembered: it is asked
        // without it from then on.
        xtouchInternetRefused = xtouchInternetClient->certificateRefused();

        char reason[128] = "";

        if (xtouchInternetClient->nameNotFound())
        {
            // The name of the server was not found.
            //
            // The core of the chip says nothing about it and keeps the number
            // of the last failure of the library of TLS. The device said once
            // that the certificate wanted its data to be aligned, when the
            // truth was that the name of the server was not found.
            snprintf(reason, sizeof(reason), "the name of the server was not found");
        }
        else
        {
            xtouchInternetClient->lastError(reason, sizeof(reason));
        }

        ConsoleError.printf("[XTouch][Net] The connection to %s:%d did not open: %s\n",
                            address.host, (int)address.port, reason);

        xtouchInternetOpen = false;
        xtouchInternetSlot = -1;

        return NULL;
    }

    xtouchInternetOpen = true;
    xtouchInternetSlot = (int)slot;

    return xtouchInternetClient;
}

// Opens the connection with a thing of the internet, without asking anything.
//
// See internet_client.h for the story: the handshake of TLS wants the memory
// of the chip in one piece, and the memory of the chip is in one piece only
// at the start of the device.
//
// Returns true when the connection is open.
bool xtouch_internet_warm_up(const char *url, XTouchCertificateSlot slot, int seconds)
{
    XTouchInternetAddress address;

    if (!xtouch_internet_split(url, address))
    {
        return false;
    }

    // The plain door has no handshake and no room: there is nothing to open.
    if (!address.secure)
    {
        return false;
    }

    return xtouch_internet_open(address, slot, seconds) != NULL;
}

// The room of the question.
//
// The question is written in pieces: a room of a kilobyte on the stack of the
// task of the question is a room that the task may not have, and the task of
// the question is the task of BambuBuddy, whose stack is eight kilobytes and
// is already deep in the handshake of TLS.
#define XTOUCH_INTERNET_PIECE_ROOM 320

// Writes the question.
//
// The library of TLS writes a piece at a time, and a question that is written
// in one piece only would be cut.
static bool xtouch_internet_write(Client &client, const char *data, size_t length)
{
    size_t done = 0;

    while (done < length)
    {
        size_t written = client.write((const uint8_t *)(data + done), length - done);

        if (written == 0)
        {
            return false;
        }

        done += written;
    }

    return true;
}

// Writes a piece of the question.
//
// Returns false when the piece did not go out.
static bool xtouch_internet_write_piece(Client &client, const char *piece, int length)
{
    if (length <= 0)
    {
        return true;
    }

    return xtouch_internet_write(client, piece, (size_t)length);
}

// Asks a thing over a connection that is open.
//
// The question and the answer are written and read here: the library of the
// core of the chip asks the connection whether it has something to say, and
// that question waits for the other side to speak. A question of the device
// that ends with that wait takes thirty seconds of nothing at the end of every
// answer, and the thirty seconds are made with the lock of the connection to
// the printer in the hand.
static bool xtouch_internet_exchange(Client &client, XtouchSecureClient *secure,
                                     const XTouchInternetAddress &address,
                                     const char *method, const char *apiKey,
                                     const char *body, size_t bodyLength,
                                     String &out, XTouchHttpAnswer &answer, int timeoutMs)
{
    char piece[XTOUCH_INTERNET_PIECE_ROOM];

    client.setTimeout((timeoutMs + 999) / 1000);

    // The line of the question.
    int used = snprintf(piece, sizeof(piece), "%s %s HTTP/1.1\r\n",
                        method != NULL ? method : "GET", address.path);

    if (used <= 0 || (size_t)used >= sizeof(piece))
    {
        ConsoleError.println(F("[XTouch][Net] The question is too long for the room of the device"));
        return false;
    }

    if (!xtouch_internet_write_piece(client, piece, used))
    {
        ConsoleError.println(F("[XTouch][Net] The question did not go out"));

        return false;
    }

    // The headers that are always there.
    used = snprintf(piece, sizeof(piece),
                    "Host: %s\r\n"
                    "User-Agent: XTouch\r\n"
                    "Accept: application/json\r\n"
                    "Connection: keep-alive\r\n",
                    address.host);

    if (used <= 0 || (size_t)used >= sizeof(piece))
    {
        ConsoleError.println(F("[XTouch][Net] The name of the server is too long for the room of the device"));
        return false;
    }

    if (!xtouch_internet_write_piece(client, piece, used))
    {
        ConsoleError.println(F("[XTouch][Net] The question did not go out"));

        return false;
    }

    // The key of the user.
    if (apiKey != NULL && apiKey[0] != '\0')
    {
        used = snprintf(piece, sizeof(piece), "X-API-Key: %s\r\n", apiKey);

        if (used <= 0 || (size_t)used >= sizeof(piece))
        {
            ConsoleError.println(F("[XTouch][Net] The key of the user is too long for the room of the device"));
            return false;
        }

        if (!xtouch_internet_write_piece(client, piece, used))
        {
            ConsoleError.println(F("[XTouch][Net] The question did not go out"));

            return false;
        }
    }

    // The length of the body of the question.
    //
    // A question that carries nothing says so: a server that waits for the
    // end of a body that never comes waits for ever.
    if (bodyLength > 0 || (method != NULL && strcmp(method, "POST") == 0))
    {
        used = snprintf(piece, sizeof(piece), "Content-Length: %u\r\n", (unsigned)bodyLength);

        if (!xtouch_internet_write_piece(client, piece, used))
        {
            ConsoleError.println(F("[XTouch][Net] The question did not go out"));

            return false;
        }
    }

    // The end of the headers.
    if (!xtouch_internet_write_piece(client, "\r\n", 2))
    {
        ConsoleError.println(F("[XTouch][Net] The question did not go out"));

        return false;
    }

    if (body != NULL && bodyLength > 0)
    {
        if (!xtouch_internet_write(client, body, bodyLength))
        {
            ConsoleError.println(F("[XTouch][Net] The body of the question did not go out"));

            return false;
        }
    }

    XTouchClientSource source;
    source.client = &client;
    source.secure = secure;
    source.waitMs = (unsigned long)timeoutMs;

    XTouchStringSink sink;
    sink.out = &out;
    sink.room = XTOUCH_INTERNET_BODY_ROOM;

    bool read = xtouch_http_read_answer(source, sink, answer);

    if (!read)
    {
        ConsoleError.printf("[XTouch][Net] The answer of the server was not understood: "
                            "the first line is \"%s\", the number is %d\n",
                            answer.firstLine, answer.status);
    }

    return read;
}

bool xtouch_internet_ask(const char *url, const char *apiKey, const char *method,
                         const char *body, size_t bodyLength, String &out, int &status,
                         int timeoutMs, XTouchCertificateSlot slot)
{
    out = "";
    status = -1;

    XTouchInternetAddress address;

    if (!xtouch_internet_split(url, address))
    {
        return false;
    }

    // A move of the server is followed once: the address of a thing without a
    // bar at the end is the same address with one, and a move that is not
    // followed is an answer that the caller cannot use.
    //
    // The place of the move lives in the memory of the chip and not on the
    // stack of the task: the stack of the task of the question is eight
    // kilobytes and is deep in the handshake of TLS already.
    String moved;

    moved = url;

    // The question is made again when the connection was open and did not
    // answer: the server closes the connection when it has nothing more to
    // say, and the question that comes after the closing finds a door that is
    // shut. A move of the server is followed as well.
    bool retried = false;
    bool hasMoved = false;

    for (int attempt = 0; attempt < 4; attempt++)
    {
        XTouchHttpAnswer answer;

        memset(&answer, 0, sizeof(answer));

        Client *client = NULL;
        XtouchSecureClient *secure = NULL;
        WiFiClient plainClient;
        bool plain = false;

        if (address.secure)
        {
            secure = xtouch_internet_open(address, slot);

            if (secure == NULL)
            {
                if (xtouchInternetRefused)
                {
                    ConsoleError.println(F("[XTouch][Net] The thing refused the certificate of the user"));
                }

                return false;
            }

            client = secure;
        }
        else
        {
            // The plain door: it is opened for the question and closed with
            // it. The plain places of the internet are rare.
            if (!plainClient.connect(address.host, address.port, timeoutMs))
            {
                return false;
            }

            client = &plainClient;
            plain = true;
        }

        bool ok = xtouch_internet_exchange(*client, secure, address, method, apiKey, body,
                                           bodyLength, out, answer, timeoutMs);

        // The answer of the server carries the time of the day.
        //
        // The clock of the chip decides whether a certificate is good, and a
        // chip whose clock says the first of January of 1970 refuses every
        // certificate of the world. The time of the day of the server is
        // read here, and the answer of a server is read even when the server
        // says no: the date of the answer is there in every answer.
        //
        // The clock of the chip may be plausible and still be old: the memory
        // of the chip keeps the time of the day, and the time that was kept
        // may be months old. A clock that is not trusted is therefore given
        // the time of the day of the server, whatever the clock says now.
        if (!xtouch_clock_is_trusted())
        {
            xtouch_clock_the_server_answered(answer.date);
        }

        if (!ok)
        {
            if (plain)
            {
                plainClient.stop();
            }
            else
            {
                xtouch_internet_close();
            }

            // The connection was open and did not answer: the question is made
            // again on a connection that is made new.
            if (!retried)
            {
                retried = true;
                out = "";
                continue;
            }

            return false;
        }

        status = answer.status;

        // The server answered with a move.
        if ((answer.status == 301 || answer.status == 302 || answer.status == 307 ||
             answer.status == 308) && answer.location[0] != '\0' && !hasMoved)
        {
            // The place of the move.
            if (strncmp(answer.location, "http://", 7) == 0 ||
                strncmp(answer.location, "https://", 8) == 0)
            {
                moved = answer.location;
            }
            else if (answer.location[0] == '/')
            {
                moved = String(address.secure ? "https" : "http");
                moved += "://";
                moved += address.host;
                moved += answer.location;
            }
            else
            {
                // A move that the device cannot follow: the answer is used as
                // it is.
                break;
            }

            if (!xtouch_internet_split(moved.c_str(), address))
            {
                break;
            }

            hasMoved = true;

            if (plain)
            {
                plainClient.stop();
            }
            else
            {
                xtouch_internet_close();
            }

            out = "";

            continue;
        }

        // The connection is closed when the server does not let it stay, and
        // when the answer did not come whole: a connection that is broken is of
        // no use to the question that comes next.
        if (plain || !answer.keepAlive || !answer.complete)
        {
            if (plain)
            {
                plainClient.stop();
            }
            else
            {
                xtouch_internet_close();
            }
        }

        // An answer that did not come whole is not an answer: the server may
        // have said 200 and sent half of the body, and the caller would read
        // a piece of an answer and say that it did not understand it.
        if (!answer.complete)
        {
            ConsoleError.printf("[XTouch][Net] The answer of the server did not come whole: "
                                "%d bytes came\n",
                                answer.length);
        }

        return status == 200 && answer.complete;
    }

    return false;
}

bool xtouch_internet_refused(void)
{
    return xtouchInternetRefused;
}

void xtouch_internet_close(void)
{
    if (xtouchInternetClient != NULL)
    {
        xtouchInternetClient->stop();
    }

    xtouchInternetOpen = false;
    xtouchInternetSlot = -1;
}

bool xtouch_internet_is_open(void)
{
    return xtouchInternetOpen && xtouchInternetClient != NULL;
}
