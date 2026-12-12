#ifndef _XLCD_PROVISION_HTTP
#define _XLCD_PROVISION_HTTP

// The HTTP side of the provisioning portal: understanding what the browser
// sends and answering with a response the browser accepts.
//
// The module is free of Arduino, of the network stack and of mbedTLS, so the
// native test can check it on the host.

#include <stddef.h>
#include <stdio.h>
#include <string.h>

enum XTouchHttpMethod
{
    XTOUCH_HTTP_UNKNOWN = 0,
    XTOUCH_HTTP_GET,
    XTOUCH_HTTP_POST,
};

enum XTouchHttpParse
{
    // The request is not complete yet: read more and try again.
    XTOUCH_HTTP_INCOMPLETE = 0,
    // The header is complete. The body, if there is one, may still be on its
    // way: the request says how many bytes it has to be.
    XTOUCH_HTTP_READY,
    // The request cannot be served.
    XTOUCH_HTTP_INVALID,
};

struct XTouchHttpRequest
{
    XTouchHttpMethod method;
    char path[80];
    // The part of the address behind the question mark, without the mark.
    // It is empty when the address has no question mark.
    char query[96];
    // Number of bytes up to and including the empty line that ends the
    // header. The body starts there.
    size_t headerLen;
    // Number of body bytes the request carries.
    size_t bodyLen;
};

struct XTouchHttpResponse
{
    int code;
    const char *contentType;
    const char *body;
    size_t bodyLen;
    bool close;
};

static bool xtouch_http_is_space(char c)
{
    return c == ' ' || c == '\t';
}

static bool xtouch_http_is_digit(char c)
{
    return c >= '0' && c <= '9';
}

// Finds the header of a line, ignoring the case of the name.
static bool xtouch_http_header_is(const char *line, size_t lineLen, const char *name)
{
    size_t nameLen = strlen(name);

    if (lineLen < nameLen)
    {
        return false;
    }

    for (size_t i = 0; i < nameLen; i++)
    {
        char a = line[i];
        char b = name[i];

        if (a >= 'a' && a <= 'z')
        {
            a = (char)(a - 'a' + 'A');
        }
        if (b >= 'a' && b <= 'z')
        {
            b = (char)(b - 'a' + 'A');
        }

        if (a != b)
        {
            return false;
        }
    }

    return true;
}

// True when the browser asks whether it may send the body.
//
// A browser that sends a body of more than a kilobyte asks first: it does
// not want to send a certificate of four kilobytes to a device that is not
// there. The device has to answer "100 Continue", or the browser waits a
// whole second and sends the body anyway - and a browser that is answered
// with something else than what it asked for gives up on the whole request
// and the answer of the device is never read.
//
// The headers are the bytes of the request up to the empty line.
static bool xtouch_http_wants_continue(const char *raw, size_t headerLen)
{
    if (raw == NULL || headerLen == 0)
    {
        return false;
    }

    // The first line is the request line; the headers begin behind it.
    const char *line = (const char *)memchr(raw, '\n', headerLen);

    if (line == NULL)
    {
        return false;
    }

    line++;

    while ((size_t)(line - raw) + 1 < headerLen)
    {
        const char *next = (const char *)memchr(line, '\n', headerLen - (size_t)(line - raw));

        if (next == NULL)
        {
            return false;
        }

        size_t lineLen = (size_t)(next - line);

        // The line ends with a carriage return.
        if (lineLen > 0 && line[lineLen - 1] == '\r')
        {
            lineLen--;
        }

        // The empty line is the end of the headers.
        if (lineLen == 0)
        {
            return false;
        }

        if (xtouch_http_header_is(line, lineLen, "Expect:"))
        {
            size_t valueStart = strlen("Expect:");

            while (valueStart < lineLen && xtouch_http_is_space(line[valueStart]))
            {
                valueStart++;
            }

            static const char wanted[] = "100-continue";
            size_t wantedLen = sizeof(wanted) - 1;

            if (lineLen - valueStart >= wantedLen)
            {
                bool same = true;

                for (size_t i = 0; i < wantedLen; i++)
                {
                    char a = line[valueStart + i];
                    char b = wanted[i];

                    if (a >= 'a' && a <= 'z')
                    {
                        a = (char)(a - 'a' + 'A');
                    }
                    if (b >= 'a' && b <= 'z')
                    {
                        b = (char)(b - 'a' + 'A');
                    }

                    if (a != b)
                    {
                        same = false;
                        break;
                    }
                }

                if (same)
                {
                    return true;
                }
            }
        }

        line = next + 1;
    }

    return false;
}

// Reads the request out of the bytes that arrived so far. The body is not
// part of the result: the caller has to read `bodyLen` bytes after
// `headerLen` before it can serve the request.
XTouchHttpParse xtouch_http_parse(const char *raw, size_t rawLen, XTouchHttpRequest &request)
{
    if (raw == NULL)
    {
        return XTOUCH_HTTP_INVALID;
    }

    request.method = XTOUCH_HTTP_UNKNOWN;
    request.path[0] = '\0';
    request.query[0] = '\0';
    request.headerLen = 0;
    request.bodyLen = 0;

    // The header ends with an empty line.
    size_t headerEnd = 0;
    bool found = false;

    for (size_t i = 0; i + 1 < rawLen; i++)
    {
        if (raw[i] == '\r' && raw[i + 1] == '\n')
        {
            if (i + 3 < rawLen && raw[i + 2] == '\r' && raw[i + 3] == '\n')
            {
                headerEnd = i + 4;
                found = true;
                break;
            }
        }
    }

    if (!found)
    {
        // A request line without any line ending at all cannot become one.
        if (rawLen > 0 && memchr(raw, '\n', rawLen) == NULL)
        {
            return XTOUCH_HTTP_INCOMPLETE;
        }

        return XTOUCH_HTTP_INCOMPLETE;
    }

    request.headerLen = headerEnd;

    // The request line: method, path, version.
    const char *lineEnd = (const char *)memchr(raw, '\r', headerEnd);
    size_t lineLen = (size_t)(lineEnd - raw);

    size_t firstSpace = 0;
    while (firstSpace < lineLen && !xtouch_http_is_space(raw[firstSpace]))
    {
        firstSpace++;
    }

    size_t secondSpace = firstSpace;
    while (secondSpace < lineLen && xtouch_http_is_space(raw[secondSpace]))
    {
        secondSpace++;
    }

    size_t pathEnd = secondSpace;
    while (pathEnd < lineLen && !xtouch_http_is_space(raw[pathEnd]))
    {
        pathEnd++;
    }

    size_t versionStart = pathEnd;
    while (versionStart < lineLen && xtouch_http_is_space(raw[versionStart]))
    {
        versionStart++;
    }

    if (firstSpace == 0 || secondSpace == firstSpace || versionStart == secondSpace)
    {
        return XTOUCH_HTTP_INVALID;
    }

    size_t methodLen = firstSpace;
    size_t pathLen = pathEnd - secondSpace;

    if (pathLen >= sizeof(request.path))
    {
        return XTOUCH_HTTP_INVALID;
    }

    // The path ends at the query string.
    for (size_t i = 0; i < pathLen; i++)
    {
        if (raw[secondSpace + i] == '?')
        {
            pathLen = i;
            break;
        }
    }

    memcpy(request.path, raw + secondSpace, pathLen);
    request.path[pathLen] = '\0';

    // The query string is what stands behind the question mark. It is kept
    // as it is: the caller reads the values it wants out of it.
    size_t queryStart = secondSpace + pathLen;
    size_t lineLength = (size_t)(lineEnd - raw);

    if (queryStart < lineLength && raw[queryStart] == '?')
    {
        // The query begins behind the question mark and ends at the space
        // that stands between it and the version of the protocol.
        size_t queryBegin = queryStart + 1;
        size_t queryLen = 0;

        while (queryBegin + queryLen < lineLength &&
               !xtouch_http_is_space(raw[queryBegin + queryLen]))
        {
            queryLen++;
        }

        if (queryLen >= sizeof(request.query))
        {
            queryLen = sizeof(request.query) - 1;
        }

        memcpy(request.query, raw + queryBegin, queryLen);
        request.query[queryLen] = '\0';
    }

    if (methodLen == 3 && strncmp(raw, "GET", 3) == 0)
    {
        request.method = XTOUCH_HTTP_GET;
    }
    else if (methodLen == 4 && strncmp(raw, "POST", 4) == 0)
    {
        request.method = XTOUCH_HTTP_POST;
    }
    else
    {
        return XTOUCH_HTTP_INVALID;
    }

    // The version has to be HTTP/1.x.
    if (versionStart >= lineLen || strncmp(raw + versionStart, "HTTP/1.", 7) != 0)
    {
        return XTOUCH_HTTP_INVALID;
    }

    // The header lines tell how long the body is.
    size_t lineStart = lineLen + 2;

    while (lineStart + 1 < headerEnd)
    {
        size_t nextEnd = lineStart;
        while (nextEnd + 1 < headerEnd && !(raw[nextEnd] == '\r' && raw[nextEnd + 1] == '\n'))
        {
            nextEnd++;
        }

        size_t currentLen = nextEnd - lineStart;

        if (currentLen > 0 && xtouch_http_header_is(raw + lineStart, currentLen, "Content-Length:"))
        {
            size_t valueStart = lineStart + strlen("Content-Length:");
            while (valueStart < nextEnd && xtouch_http_is_space(raw[valueStart]))
            {
                valueStart++;
            }

            size_t length = 0;
            bool digits = false;

            while (valueStart < nextEnd && xtouch_http_is_digit(raw[valueStart]))
            {
                digits = true;
                length = length * 10 + (size_t)(raw[valueStart] - '0');
                valueStart++;
            }

            if (!digits)
            {
                return XTOUCH_HTTP_INVALID;
            }

            request.bodyLen = length;
        }

        lineStart = nextEnd + 2;
    }

    return XTOUCH_HTTP_READY;
}

static const char *xtouch_http_reason(int code)
{
    switch (code)
    {
    case 200:
        return "OK";
    case 204:
        return "No Content";
    case 400:
        return "Bad Request";
    case 403:
        return "Forbidden";
    case 404:
        return "Not Found";
    case 405:
        return "Method Not Allowed";
    case 500:
        return "Internal Server Error";
    default:
        return "OK";
    }
}

// Writes the header of a complete HTTP/1.1 response. The body is not part
// of it: a caller that already has the body in a buffer of its own can send
// the two parts one after the other.
//
// Returns the number of bytes written, or 0 when the buffer is too small.
size_t xtouch_http_write_header(char *out, size_t outLen, const XTouchHttpResponse &response)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    char header[256];
    const char *contentType = (response.contentType != NULL) ? response.contentType : "text/plain";

    int headerLen = snprintf(header, sizeof(header),
                              "HTTP/1.1 %d %s\r\n"
                              "Content-Type: %s\r\n"
                              "Content-Length: %u\r\n"
                              "Connection: %s\r\n"
                              "\r\n",
                              response.code,
                              xtouch_http_reason(response.code),
                              contentType,
                              (unsigned int)response.bodyLen,
                              response.close ? "close" : "keep-alive");

    if (headerLen <= 0 || (size_t)headerLen >= sizeof(header))
    {
        return 0;
    }

    if ((size_t)headerLen > outLen)
    {
        return 0;
    }

    memcpy(out, header, (size_t)headerLen);

    return (size_t)headerLen;
}

// Writes the header of a page that is streamed and that has a code of its
// own.
//
// The body of such a page ends when the connection is closed. It is used for
// the pages that are built and written as they are made: the memory of the
// chip is small, and a page of a few kilobytes does not fit beside the
// connection of the browser.
//
// Returns the number of bytes written, or 0 when the buffer is too small.
size_t xtouch_http_write_stream_header_code(char *out, size_t outLen, int code,
                                            const char *contentType)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    char header[256];
    const char *type = (contentType != NULL) ? contentType : "application/octet-stream";
    int headerLen = snprintf(header, sizeof(header),
                              "HTTP/1.1 %d %s\r\n"
                              "Content-Type: %s\r\n"
                              "Cache-Control: no-store\r\n"
                              "Connection: close\r\n"
                              "\r\n",
                              code,
                              xtouch_http_reason(code),
                              type);

    if (headerLen <= 0 || (size_t)headerLen >= sizeof(header))
    {
        return 0;
    }

    if ((size_t)headerLen > outLen)
    {
        return 0;
    }

    memcpy(out, header, (size_t)headerLen);

    return (size_t)headerLen;
}

// Writes the header of a response whose body has no length.
//
// The body of such a response ends when the connection is closed. It is used
// for the stream of the screen of the device: the pictures follow each other
// as long as the browser is watching, and there is no telling how many there
// will be.
//
// Returns the number of bytes written, or 0 when the buffer is too small.
size_t xtouch_http_write_stream_header(char *out, size_t outLen, const char *contentType)
{
    return xtouch_http_write_stream_header_code(out, outLen, 200, contentType);
}

// Writes a complete HTTP/1.1 response. Returns the number of bytes written,
// or 0 when the buffer is too small: a half response would only confuse the
// browser.
size_t xtouch_http_write_response(char *out, size_t outLen, const XTouchHttpResponse &response)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    size_t headerLen = xtouch_http_write_header(out, outLen, response);

    if (headerLen == 0)
    {
        return 0;
    }

    size_t total = headerLen + response.bodyLen;

    if (total > outLen)
    {
        return 0;
    }

    if (response.bodyLen > 0 && response.body != NULL)
    {
        memcpy(out + headerLen, response.body, response.bodyLen);
    }

    return total;
}

#endif
