// Native test for the HTTP side of the provisioning portal.
//
// The portal has to understand what a browser sends and answer with a
// response a browser accepts. Both are checked here on the host.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include "xtouch/provision_http.hpp"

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

static void checkString(const char *actual, const char *expected, const char *what)
{
    checks++;
    if (actual == NULL || strcmp(actual, expected) != 0)
    {
        failures++;
        printf("  FAIL  %s (got \"%s\", expected \"%s\")\n", what, actual ? actual : "(null)", expected);
    }
}

static void test_get_request(void)
{
    const char *raw = "GET / HTTP/1.1\r\n"
                      "Host: 192.168.4.1\r\n"
                      "User-Agent: Mozilla/5.0\r\n"
                      "\r\n";

    XTouchHttpRequest request;
    check(xtouch_http_parse(raw, strlen(raw), request) == XTOUCH_HTTP_READY, "a complete GET is ready");
    check(request.method == XTOUCH_HTTP_GET, "the method is GET");
    checkString(request.path, "/", "the path is read");
    check(request.bodyLen == 0, "a GET has no body");
    check(request.headerLen == strlen(raw), "the header length covers the whole request");
}

static void test_get_with_query(void)
{
    const char *raw = "GET /save?ssid=Net&pwd=Secret HTTP/1.1\r\n"
                      "Host: 192.168.4.1\r\n"
                      "\r\n";

    XTouchHttpRequest request;
    check(xtouch_http_parse(raw, strlen(raw), request) == XTOUCH_HTTP_READY, "a GET with a query is ready");
    checkString(request.path, "/save", "the query is not part of the path");
    checkString(request.query, "ssid=Net&pwd=Secret", "the query is read");
}

static void test_get_without_query(void)
{
    const char *raw = "GET /ams HTTP/1.1\r\n"
                      "Host: 192.168.4.1\r\n"
                      "\r\n";

    XTouchHttpRequest request;
    check(xtouch_http_parse(raw, strlen(raw), request) == XTOUCH_HTTP_READY, "a GET without a query is ready");
    checkString(request.path, "/ams", "the path is read");
    checkString(request.query, "", "there is no query");
}

static void test_post_request(void)
{
    const char *raw = "POST /save HTTP/1.1\r\n"
                      "Host: 192.168.4.1\r\n"
                      "Content-Type: application/x-www-form-urlencoded\r\n"
                      "Content-Length: 14\r\n"
                      "\r\n"
                      "ssid=Net&pwd=x";

    XTouchHttpRequest request;
    check(xtouch_http_parse(raw, strlen(raw), request) == XTOUCH_HTTP_READY, "a POST is ready");
    check(request.method == XTOUCH_HTTP_POST, "the method is POST");
    checkString(request.path, "/save", "the path is read");
    check(request.bodyLen == 14, "the body length comes from the header");
    check(request.headerLen == strlen(raw) - 14, "the header ends before the body");
    checkString(raw + request.headerLen, "ssid=Net&pwd=x", "the body follows the header");
}

static void test_incomplete_request(void)
{
    const char *partial = "GET / HTTP/1.1\r\n"
                          "Host: 192.168.4.1\r\n";

    XTouchHttpRequest request;
    check(xtouch_http_parse(partial, strlen(partial), request) == XTOUCH_HTTP_INCOMPLETE,
          "a request without its empty line is incomplete");

    // The header is complete but the body has not arrived yet: the parser
    // says how many bytes are still missing.
    const char *headers = "POST /save HTTP/1.1\r\n"
                          "Content-Length: 20\r\n"
                          "\r\n"
                          "ssid=Net";
    check(xtouch_http_parse(headers, strlen(headers), request) == XTOUCH_HTTP_READY,
          "the header of a POST is ready before its body");
    check(request.bodyLen == 20, "the parser asks for the whole body");
}

static void test_invalid_request(void)
{
    XTouchHttpRequest request;

    check(xtouch_http_parse("NONSENSE\r\n\r\n", strlen("NONSENSE\r\n\r\n"), request) == XTOUCH_HTTP_INVALID, "a broken request line is invalid");
    check(xtouch_http_parse("PUT / HTTP/1.1\r\n\r\n", strlen("PUT / HTTP/1.1\r\n\r\n"), request) == XTOUCH_HTTP_INVALID, "an unknown method is invalid");
    check(xtouch_http_parse("GET /\r\n\r\n", strlen("GET /\r\n\r\n"), request) == XTOUCH_HTTP_INVALID, "a request without a version is invalid");
}

static void test_response(void)
{
    char out[512];
    XTouchHttpResponse response;
    response.code = 200;
    response.contentType = "text/html";
    response.body = "<html>hello</html>";
    response.bodyLen = strlen(response.body);
    response.close = true;

    size_t written = xtouch_http_write_response(out, sizeof(out), response);
    check(written > 0, "a response is written");
    check(strncmp(out, "HTTP/1.1 200 OK\r\n", 17) == 0, "the response starts with the status line");
    check(strstr(out, "Content-Type: text/html\r\n") != NULL, "the response carries the content type");
    check(strstr(out, "Content-Length: 18\r\n") != NULL, "the response carries the content length");
    check(strstr(out, "Connection: close\r\n") != NULL, "the response closes the connection");
    check(strstr(out, "\r\n\r\n<html>hello</html>") != NULL, "the body follows an empty line");

    // A buffer that is too small must not produce half a response.
    char small[32];
    check(xtouch_http_write_response(small, sizeof(small), response) == 0, "a response that does not fit is refused");

    // The reason phrase follows the code.
    XTouchHttpResponse notFound;
    notFound.code = 404;
    notFound.contentType = "text/plain";
    notFound.body = "nope";
    notFound.bodyLen = 4;
    notFound.close = true;
    written = xtouch_http_write_response(out, sizeof(out), notFound);
    check(written > 0, "a 404 is written");
    check(strncmp(out, "HTTP/1.1 404 Not Found\r\n", 24) == 0, "the 404 has its reason phrase");
}

static void test_header_only(void)
{
    char out[512];
    XTouchHttpResponse response;
    response.code = 200;
    response.contentType = "text/html";
    response.body = "<html>hello</html>";
    response.bodyLen = strlen(response.body);
    response.close = true;

    // The header on its own says how long the body is, so the body can be
    // sent without being copied into a buffer of its own.
    size_t headerLen = xtouch_http_write_header(out, sizeof(out), response);
    check(headerLen > 0, "the header is written");
    check(strncmp(out, "HTTP/1.1 200 OK\r\n", 17) == 0, "the header starts with the status line");
    check(strstr(out, "Content-Length: 18\r\n") != NULL, "the header carries the length of the body");
    check(strstr(out, "\r\n\r\n") != NULL, "the header ends with an empty line");
    check(strstr(out, "<html>") == NULL, "the header carries no body");

    // The header has to fit in the buffer of the caller.
    char small[8];
    check(xtouch_http_write_header(small, sizeof(small), response) == 0, "a header that does not fit is refused");
    check(xtouch_http_write_header(NULL, 100, response) == 0, "no buffer at all is refused");

    // The header and the whole response have to agree.
    char whole[512];
    size_t wholeLen = xtouch_http_write_response(whole, sizeof(whole), response);
    check(wholeLen == headerLen + response.bodyLen, "the whole response is the header and the body");
    check(memcmp(whole, out, headerLen) == 0, "the header is the same in both");
}

// The browser asks whether it may send the body.
//
// A browser that sends a certificate of more than a kilobyte asks first. The
// device has to answer "100 Continue", or the browser gives up on the whole
// request and the answer of the device is never read.
static void test_continue(void)
{
    const char *asking = "POST /certificate HTTP/1.1\r\n"
                         "Host: 192.168.0.83\r\n"
                         "Content-Length: 1078\r\n"
                         "Expect: 100-continue\r\n"
                         "\r\n";

    XTouchHttpRequest request;
    check(xtouch_http_parse(asking, strlen(asking), request) == XTOUCH_HTTP_READY,
          "a request that asks for the body is ready");
    check(xtouch_http_wants_continue(asking, request.headerLen),
          "the browser that asks is heard");

    // The name of the header and its value do not care about the case.
    const char *upper = "POST /certificate HTTP/1.1\r\n"
                        "EXPECT: 100-CONTINUE\r\n"
                        "\r\n";
    check(xtouch_http_wants_continue(upper, strlen(upper)),
          "the case of the header does not matter");

    // A request that does not ask is not asked.
    const char *plain = "POST /save HTTP/1.1\r\n"
                        "Content-Length: 4\r\n"
                        "\r\n";
    check(!xtouch_http_wants_continue(plain, strlen(plain)),
          "a request that does not ask is left alone");

    // Another expectation is not the one we know.
    const char *other = "POST /save HTTP/1.1\r\n"
                        "Expect: something-else\r\n"
                        "\r\n";
    check(!xtouch_http_wants_continue(other, strlen(other)),
          "another expectation is not answered");

    // Nothing at all is nothing.
    check(!xtouch_http_wants_continue(NULL, 0), "no request at all asks for nothing");
    check(!xtouch_http_wants_continue(plain, 0), "no header asks for nothing");
}

int main(void)
{
    printf("provision http\n");
    test_get_request();
    test_get_with_query();
    test_get_without_query();
    test_post_request();
    test_incomplete_request();
    test_invalid_request();
    test_response();
    test_header_only();
    test_continue();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
