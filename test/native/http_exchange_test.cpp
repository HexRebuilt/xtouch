// The reading of the answer of a question of HTTP.
//
// The device asks the places of the internet every ten seconds, and the
// answer of the server comes in pieces. The reading here is what makes the
// pieces into the body of the answer, and the native test gives it the
// answers of a server as pieces of text.

#include <cstdio>
#include <cstring>
#include <string>

#include "xtouch/http_exchange.hpp"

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

// A source that gives the bytes of a text, in pieces of the size that is
// asked for.
class TextSource : public XTouchHttpSource
{
public:
    TextSource(const char *text, size_t piece)
        : text(text), piece(piece), done(false)
    {
    }

    int readBytes(char *buffer, size_t size) override
    {
        if (done || text[0] == '\0')
        {
            return 0;
        }

        size_t wanted = size < piece ? size : piece;
        size_t length = strlen(text);

        if (wanted > length)
        {
            wanted = length;
        }

        memcpy(buffer, text, wanted);

        text += wanted;
        done = (text[0] == '\0');

        return (int)wanted;
    }

private:
    const char *text;
    size_t piece;
    bool done;
};

// A sink that keeps the body of the answer.
class TextSink : public XTouchHttpSink
{
public:
    std::string body;

    bool put(const char *data, size_t length) override
    {
        body.append(data, length);

        return true;
    }
};

static void test_a_simple_answer(void)
{
    TextSource source("HTTP/1.1 200 OK\r\n"
                      "Content-Type: application/json\r\n"
                      "Content-Length: 14\r\n"
                      "\r\n"
                      "{\"state\":\"OK\"}",
                      7);

    TextSink sink;
    XTouchHttpAnswer answer;

    check(xtouch_http_read_answer(source, sink, answer), "the answer is read");
    check(answer.status == 200, "the number of the answer is 200");
    check(answer.length == 14, "the length of the body is 14");
    check(answer.complete, "the whole body came");
    check(!answer.chunked, "the body did not come in pieces");
    check(answer.keepAlive, "the server lets the connection stay");
    check(sink.body == "{\"state\":\"OK\"}", "the body is the body of the answer");
}

static void test_the_answer_in_pieces(void)
{
    // The body comes in the same piece as the end of the headers: those bytes
    // must not be lost.
    TextSource source("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello", 64);

    TextSink sink;
    XTouchHttpAnswer answer;

    check(xtouch_http_read_answer(source, sink, answer), "the answer is read");
    check(answer.status == 200, "the number of the answer is 200");
    check(answer.length == 5, "the length of the body is 5");
    check(sink.body == "hello", "the body is whole");
}

static void test_a_body_in_pieces(void)
{
    TextSource source("HTTP/1.1 200 OK\r\n"
                      "Transfer-Encoding: chunked\r\n"
                      "\r\n"
                      "5\r\nhello\r\n"
                      "6\r\n world\r\n"
                      "0\r\n"
                      "\r\n",
                      9);

    TextSink sink;
    XTouchHttpAnswer answer;

    check(xtouch_http_read_answer(source, sink, answer), "the answer is read");
    check(answer.status == 200, "the number of the answer is 200");
    check(answer.chunked, "the body came in pieces");
    check(answer.length == 11, "the length of the body is 11");
    check(answer.complete, "the whole body came");
    check(sink.body == "hello world", "the body is whole");
}

static void test_an_answer_that_says_no(void)
{
    TextSource source("HTTP/1.1 401 Unauthorized\r\n"
                      "Content-Length: 31\r\n"
                      "\r\n"
                      "{\"detail\":\"Authentication req",
                      11);

    TextSink sink;
    XTouchHttpAnswer answer;

    check(xtouch_http_read_answer(source, sink, answer), "the answer is read");
    check(answer.status == 401, "the number of the answer is 401");
    check(answer.length == 29, "the length of the body that came is 29");
    check(!answer.complete, "the body did not come whole");
}

static void test_a_move(void)
{
    TextSource source("HTTP/1.1 307 Temporary Redirect\r\n"
                      "Location: /api/v1/printers/\r\n"
                      "Content-Length: 0\r\n"
                      "\r\n",
                      16);

    TextSink sink;
    XTouchHttpAnswer answer;

    check(xtouch_http_read_answer(source, sink, answer), "the answer is read");
    check(answer.status == 307, "the number of the answer is 307");
    check(strcmp(answer.location, "/api/v1/printers/") == 0,
          "the place of the move is read");
}

static void test_a_connection_that_is_closed(void)
{
    TextSource source("HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n", 8);

    TextSink sink;
    XTouchHttpAnswer answer;

    check(xtouch_http_read_answer(source, sink, answer), "the answer is read");
    check(answer.status == 200, "the number of the answer is 200");
    check(!answer.keepAlive, "the server closes the connection");
}

static void test_the_old_name_of_the_protocol(void)
{
    TextSource source("HTTP/1.0 200 OK\r\nContent-Length: 2\r\n\r\nok", 8);

    TextSink sink;
    XTouchHttpAnswer answer;

    check(xtouch_http_read_answer(source, sink, answer), "the answer is read");
    check(answer.status == 200, "the number of the answer is 200");
    check(!answer.keepAlive, "the old name of the protocol closes the connection");
    check(sink.body == "ok", "the body is whole");
}

static void test_an_answer_that_is_not_an_answer(void)
{
    TextSource source("hello, this is not an answer\r\n", 64);

    TextSink sink;
    XTouchHttpAnswer answer;

    check(!xtouch_http_read_answer(source, sink, answer), "the answer is not read");
    check(answer.status == 0, "there is no number in the answer");
}

static void test_the_names_of_the_headers(void)
{
    TextSource source("HTTP/1.1 200 OK\r\n"
                      "content-length: 4\r\n"
                      "CONTENT-TYPE: text/plain\r\n"
                      "\r\n"
                      "body",
                      64);

    TextSink sink;
    XTouchHttpAnswer answer;

    check(xtouch_http_read_answer(source, sink, answer), "the answer is read");
    check(answer.length == 4, "the length of the body is 4, the name of the header does not matter");
    check(sink.body == "body", "the body is whole");
}

static void test_a_long_header(void)
{
    // The answer of BambuBuddy carries a header that is longer than the room
    // of a line of the reader: the rules of the content of a page of a browser
    // are such a header. The header is cut and the rest of it is thrown away,
    // and the answer is still read whole.
    //
    // Before the fix, the reader stopped at the end of the room and took the
    // rest of the header for the body of the answer, and the body of the
    // answer was lost.
    std::string text = "HTTP/1.1 200 OK\r\n";

    for (int i = 0; i < 40; i++)
    {
        text += "Content-Security-Policy: default-src 'self'; script-src 'self' 'unsafe-inline' 'unsafe-eval'; ";
    }

    text += "frame-ancestors 'none'\r\n";
    text += "Content-Length: 14\r\n";
    text += "\r\n";
    text += "{\"state\":\"OK\"}";

    TextSource source(text.c_str(), 13);
    TextSink sink;
    XTouchHttpAnswer answer;

    check(xtouch_http_read_answer(source, sink, answer), "the answer is read");
    check(answer.status == 200, "the number of the answer is 200");
    check(answer.length == 14, "the length of the body is 14");
    check(answer.complete, "the whole body came");
    check(sink.body == "{\"state\":\"OK\"}", "the body is the body of the answer");
}

static void test_a_long_header_in_one_piece(void)
{
    // The same, with the whole answer in one piece: the reader must not lose
    // the body either.
    std::string text = "HTTP/1.1 200 OK\r\n";

    for (int i = 0; i < 60; i++)
    {
        text += "X-A-Header-That-Is-Very-Long: 0123456789012345678901234567890123456789\r\n";
    }

    text += "Content-Length: 2\r\n";
    text += "\r\n";
    text += "ok";

    TextSource source(text.c_str(), 4096);
    TextSink sink;
    XTouchHttpAnswer answer;

    check(xtouch_http_read_answer(source, sink, answer), "the answer is read");
    check(answer.status == 200, "the number of the answer is 200");
    check(answer.length == 2, "the length of the body is 2");
    check(answer.complete, "the whole body came");
    check(sink.body == "ok", "the body is whole");
}

int main(void)
{
    printf("the reading of the answer of a question\n");

    test_a_simple_answer();
    test_the_answer_in_pieces();
    test_a_body_in_pieces();
    test_an_answer_that_says_no();
    test_a_move();
    test_a_connection_that_is_closed();
    test_the_old_name_of_the_protocol();
    test_an_answer_that_is_not_an_answer();
    test_the_names_of_the_headers();
    test_a_long_header();
    test_a_long_header_in_one_piece();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
