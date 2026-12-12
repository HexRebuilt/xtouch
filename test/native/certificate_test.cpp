// The certificate of the user, in the text form.
//
// The device refuses a file that is not a certificate at the door, so a
// mistake is told about before the handshake fails a long way from it.

#include <cstdio>
#include <cstring>

#include "xtouch/certificate_pem.hpp"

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

static const char *A_CERT =
    "-----BEGIN CERTIFICATE-----\n"
    "MIIB1TCCAX+gAwIBAgIUZq7Zr0h6bqZ0Q0m1k1s0Q0m1k1s0wDQYJKoZIhvcNAQEL\n"
    "BQAwTDEgMB4GA1UEAwwWcHJpbnRlcjAeFw0yMzA4MDMxMzM3NDMaFw0zMzA3MzExMzM3\n"
    "NDMwWjETMBEGA1UECgwKcHJpbnRlcjCCASIwDQYJKoZIhvcNAQEBBQADggEPADCC\n"
    "AQoCggEBAK1Fake==\n"
    "-----END CERTIFICATE-----\n";

static void test_valid(void)
{
    check(xtouch_certificate_pem_valid(A_CERT, strlen(A_CERT)),
          "a certificate is accepted");
    check(!xtouch_certificate_pem_valid(A_CERT, 40),
          "a certificate that is cut short is refused");
    check(!xtouch_certificate_pem_valid("", 0), "nothing is not a certificate");
    check(!xtouch_certificate_pem_valid(NULL, 0), "no text at all is not a certificate");
    check(!xtouch_certificate_pem_valid("hello", 5), "a word is not a certificate");
    check(!xtouch_certificate_pem_valid("-----BEGIN CERTIFICATE-----\nMIIB\n", 30),
          "a certificate without an end is refused");
    check(!xtouch_certificate_pem_valid("-----END CERTIFICATE-----\n", 26),
          "an end without a beginning is refused");
}

static void test_first_line(void)
{
    char line[64] = "";

    check(xtouch_certificate_pem_first_line(A_CERT, strlen(A_CERT), line, sizeof(line)),
          "the first line of a certificate is found");
    check(strncmp(line, "MIIB1TCCAX", 10) == 0, "the first line is the text behind the mark");

    line[0] = 'x';
    check(!xtouch_certificate_pem_first_line("hello", 5, line, sizeof(line)),
          "a word has no first line");
}

static void test_find(void)
{
    check(xtouch_certificate_find(A_CERT, strlen(A_CERT), XTOUCH_CERTIFICATE_BEGIN) != NULL,
          "the beginning of a certificate is found");
    check(xtouch_certificate_find(A_CERT, strlen(A_CERT), XTOUCH_CERTIFICATE_END) != NULL,
          "the end of a certificate is found");
    check(xtouch_certificate_find(A_CERT, strlen(A_CERT), "-----BEGIN KEY-----") == NULL,
          "a mark that is not there is not found");
    check(xtouch_certificate_find(A_CERT, 4, XTOUCH_CERTIFICATE_BEGIN) == NULL,
          "a mark that does not fit is not found");
    check(xtouch_certificate_find(NULL, 10, XTOUCH_CERTIFICATE_BEGIN) == NULL,
          "nothing holds no mark");
}

static void test_room(void)
{
    check(XTOUCH_CERTIFICATE_MAX >= 2048,
          "the room of a certificate holds the certificate of a maker");
}

int main(void)
{
    printf("the certificate of the maker\n");

    test_valid();
    test_first_line();
    test_find();
    test_room();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
