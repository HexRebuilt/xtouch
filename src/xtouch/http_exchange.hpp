#ifndef _XLCD_HTTP_EXCHANGE_HPP
#define _XLCD_HTTP_EXCHANGE_HPP

// The reading of the answer of a question of HTTP.
//
// The library of the core of the chip asks the connection whether it has
// something to say every time it wants to know if the connection is open, and
// that question waits for the other side to speak. A question of the device
// that ends with that wait takes thirty seconds of nothing at the end of every
// answer, and the thirty seconds are made with the lock of the connection to
// the printer in the hand: the page of the setup waits for it, and the screen
// of the device waits for it.
//
// The reading here asks for the bytes of the answer and nothing else. The
// connection is asked only when a byte is really wanted, and the connection is
// left open at the end: the next question of the device goes out on the same
// door, and the handshake of TLS is made once and not once a minute.
//
// The part here knows nothing of the chip: it takes the bytes from a source
// and gives the body of the answer to a sink. The native test can therefore
// give it the answer of a server as a piece of text (test/native/
// http_exchange_test.cpp).

#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

// The answer of a question.
struct XTouchHttpAnswer
{
    // The number that the server answered: 200 for a good answer, 404 for a
    // thing that is not there, 301 for a move. Zero when the answer never
    // came.
    int status;

    // The number of bytes of the body of the answer.
    int length;

    // True when the whole body came.
    bool complete;

    // True when the body came in pieces, the way a server that does not know
    // the length of the answer sends it.
    bool chunked;

    // True when the server lets the connection stay open for the next
    // question.
    bool keepAlive;

    // The place of a move, when the server answered with one.
    char location[256];

    // The first line of the answer.
    //
    // The line is kept so that a server that answers with something that is
    // not an answer of HTTP can be read and not only guessed at.
    char firstLine[128];

    // The time of the day of the server.
    //
    // The date is like "Fri, 11 Dec 2026 16:56:45 GMT". The device reads it
    // to learn the time of the day: a chip that does not know the time of the
    // day refuses every certificate of the world, because every certificate
    // of the world is a certificate of the future for it.
    char date[48];
};

// The source of the bytes of an answer.
//
// The answer of a server comes in pieces: the source gives what it has, and
// zero says that the other side has said everything it had to say.
class XTouchHttpSource
{
public:
    virtual ~XTouchHttpSource()
    {
    }

    // Reads bytes into the buffer.
    //
    // Returns the number of bytes read. Zero says that the answer is over,
    // and a negative number says that the connection broke.
    virtual int readBytes(char *buffer, size_t size) = 0;
};

// The place where the body of the answer goes.
class XTouchHttpSink
{
public:
    virtual ~XTouchHttpSink()
    {
    }

    // Takes a piece of the body.
    //
    // Returns false when the piece does not fit any more.
    virtual bool put(const char *data, size_t length) = 0;
};

// The reader of the answer.
//
// The reader keeps the piece of the answer that came with the last line of
// the headers: the body often begins in the same piece as the end of the
// headers, and those bytes must not be lost.
struct XTouchHttpReader
{
    XTouchHttpSource *source;

    char pending[256];
    int pendingLength;
    int pendingOffset;

    bool broken;
};

// The room of a line of the answer.
#define XTOUCH_HTTP_LINE_ROOM 256

// Begins the reading of an answer.
static inline void xtouch_http_reader_begin(XTouchHttpReader &reader, XTouchHttpSource &source)
{
    reader.source = &source;
    reader.pendingLength = 0;
    reader.pendingOffset = 0;
    reader.broken = false;
}

// Makes sure that there is a byte in the waiting room.
//
// Returns false when the connection broke.
static inline bool xtouch_http_reader_fill(XTouchHttpReader &reader)
{
    if (reader.pendingOffset < reader.pendingLength)
    {
        return true;
    }

    int read = reader.source->readBytes(reader.pending, sizeof(reader.pending));

    if (read <= 0)
    {
        reader.broken = true;
        reader.pendingLength = 0;
        reader.pendingOffset = 0;

        return false;
    }

    reader.pendingLength = read;
    reader.pendingOffset = 0;

    return true;
}

// Reads a line of the answer.
//
// The line does not carry the bar at the end of it.
//
// A line that is longer than the room is cut, and the rest of it is thrown
// away. A long header - the rules of the content of a page of a browser are
// such a header - is not a reason to throw the whole answer away: the
// headers that the reader is interested in are short.
//
// Returns false when the connection broke.
static inline bool xtouch_http_read_line(XTouchHttpReader &reader, char *line, size_t lineRoom)
{
    size_t used = 0;

    for (;;)
    {
        if (!xtouch_http_reader_fill(reader))
        {
            return false;
        }

        char letter = reader.pending[reader.pendingOffset++];

        if (letter == '\n')
        {
            // The bar at the end of the line is not part of the line.
            if (used > 0 && line[used - 1] == '\r')
            {
                used--;
            }

            line[used] = '\0';

            return true;
        }

        if (used + 1 < lineRoom)
        {
            line[used++] = letter;
        }
    }
}

// The number of the answer, out of the first line.
//
// The first line is like "HTTP/1.1 200 OK". Returns zero when the line is not
// a line of an answer.
static inline int xtouch_http_status_of(const char *line)
{
    // The name of the answer, then the number.
    const char *space = strchr(line, ' ');

    if (space == NULL)
    {
        return 0;
    }

    int status = 0;

    for (const char *letter = space + 1; *letter >= '0' && *letter <= '9'; letter++)
    {
        status = (status * 10) + (*letter - '0');
    }

    return status;
}

// True when the name of the header is the one that is asked for.
//
// The names of the headers do not care about the case: a server may write
// "Content-Length" or "content-length".
static inline bool xtouch_http_header_is(const char *line, const char *name)
{
    size_t length = strlen(name);

    if (strncmp(line, name, length) != 0)
    {
        return false;
    }

    return line[length] == ':';
}

// The value of a header, without the spaces around it.
static inline void xtouch_http_header_value(const char *line, char *out, size_t outRoom)
{
    const char *colon = strchr(line, ':');

    if (colon == NULL)
    {
        out[0] = '\0';

        return;
    }

    colon++;

    while (*colon == ' ' || *colon == '\t')
    {
        colon++;
    }

    size_t used = 0;

    while (*colon != '\0' && used + 1 < outRoom)
    {
        out[used++] = *colon++;
    }

    out[used] = '\0';
}

// The body of the answer, when it comes in pieces.
//
// The size of a piece is written in the first line of the piece, in the
// counting of sixteen. A size of zero says that the body is over.
static inline bool xtouch_http_read_chunked(XTouchHttpReader &reader, XTouchHttpSink &sink,
                                            int &length)
{
    char line[XTOUCH_HTTP_LINE_ROOM];

    for (;;)
    {
        if (!xtouch_http_read_line(reader, line, sizeof(line)))
        {
            return false;
        }

        // The size may carry something after it: the extensions of the piece.
        char *end = NULL;
        long size = strtol(line, &end, 16);

        if (size < 0)
        {
            return false;
        }

        if (size == 0)
        {
            // The last piece is followed by the empty line that ends the
            // answer.
            xtouch_http_read_line(reader, line, sizeof(line));

            return true;
        }

        // The piece itself.
        size_t wanted = (size_t)size;
        size_t done = 0;

        while (done < wanted)
        {
            if (!xtouch_http_reader_fill(reader))
            {
                return false;
            }

            size_t available = (size_t)(reader.pendingLength - reader.pendingOffset);

            if (available > wanted - done)
            {
                available = wanted - done;
            }

            if (!sink.put(reader.pending + reader.pendingOffset, available))
            {
                return false;
            }

            reader.pendingOffset += (int)available;
            done += available;
            length += (int)available;
        }

        // The bar at the end of the piece.
        if (!xtouch_http_read_line(reader, line, sizeof(line)))
        {
            return false;
        }
    }
}

// Reads the whole answer of the server.
//
// The headers are read first, and then the body. The body goes into the sink
// in pieces, so that the body may be longer than any room of the chip.
static inline bool xtouch_http_read_answer(XTouchHttpSource &source, XTouchHttpSink &sink,
                                           XTouchHttpAnswer &answer)
{
    XTouchHttpReader reader;

    xtouch_http_reader_begin(reader, source);

    memset(&answer, 0, sizeof(answer));

    answer.status = 0;
    answer.keepAlive = true;

    char line[XTOUCH_HTTP_LINE_ROOM];

    if (!xtouch_http_read_line(reader, line, sizeof(line)))
    {
        return false;
    }

    // The first line is kept: it says what the server answered, even when
    // what it answered is not an answer of HTTP.
    strncpy(answer.firstLine, line, sizeof(answer.firstLine) - 1);
    answer.firstLine[sizeof(answer.firstLine) - 1] = '\0';

    answer.status = xtouch_http_status_of(line);

    if (answer.status == 0)
    {
        return false;
    }

    // The old name of the protocol closes the connection at the end of the
    // answer: the connection of the next question is made again.
    if (strncmp(line, "HTTP/1.0", 8) == 0)
    {
        answer.keepAlive = false;
    }

    // The headers.
    int contentLength = -1;

    for (;;)
    {
        if (!xtouch_http_read_line(reader, line, sizeof(line)))
        {
            return false;
        }

        if (line[0] == '\0')
        {
            break;
        }

        if (xtouch_http_header_is(line, "Content-Length"))
        {
            char value[32];

            xtouch_http_header_value(line, value, sizeof(value));

            contentLength = atoi(value);
        }
        else if (xtouch_http_header_is(line, "Transfer-Encoding"))
        {
            char value[64];

            xtouch_http_header_value(line, value, sizeof(value));

            if (strstr(value, "chunked") != NULL)
            {
                answer.chunked = true;
            }
        }
        else if (xtouch_http_header_is(line, "Connection"))
        {
            char value[32];

            xtouch_http_header_value(line, value, sizeof(value));

            if (strcasecmp(value, "close") == 0)
            {
                answer.keepAlive = false;
            }
        }
        else if (xtouch_http_header_is(line, "Location"))
        {
            xtouch_http_header_value(line, answer.location, sizeof(answer.location));
        }
        else if (xtouch_http_header_is(line, "Date"))
        {
            // The time of the day of the server. The device reads it to set
            // the clock of the chip: a chip without the time of the day
            // refuses every certificate of the world.
            xtouch_http_header_value(line, answer.date, sizeof(answer.date));
        }
    }

    // The body.
    if (answer.chunked)
    {
        answer.length = 0;

        if (!xtouch_http_read_chunked(reader, sink, answer.length))
        {
            answer.complete = false;

            return true;
        }

        answer.complete = true;

        return true;
    }

    if (contentLength < 0)
    {
        // The server did not say how long the body is: the body lasts until
        // the connection is closed.
        answer.length = 0;

        for (;;)
        {
            if (!xtouch_http_reader_fill(reader))
            {
                // The connection closed: the body is over.
                answer.complete = !reader.broken || answer.length > 0;

                return true;
            }

            size_t available = (size_t)(reader.pendingLength - reader.pendingOffset);

            if (!sink.put(reader.pending + reader.pendingOffset, available))
            {
                answer.complete = false;

                return true;
            }

            reader.pendingOffset += (int)available;
            answer.length += (int)available;
        }
    }

    // The body of a known length.
    answer.length = 0;

    while (answer.length < contentLength)
    {
        if (!xtouch_http_reader_fill(reader))
        {
            answer.complete = false;

            return true;
        }

        size_t available = (size_t)(reader.pendingLength - reader.pendingOffset);

        if ((int)available > contentLength - answer.length)
        {
            available = (size_t)(contentLength - answer.length);
        }

        if (!sink.put(reader.pending + reader.pendingOffset, available))
        {
            answer.complete = false;

            return true;
        }

        reader.pendingOffset += (int)available;
        answer.length += (int)available;
    }

    answer.complete = true;

    return true;
}

#endif
