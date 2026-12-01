// Native test for the SEC1 and PEM encodings of the provisioning portal.
//
// The portal makes its own certificate, so it has to turn a raw private key
// into something mbedTLS can read. The expected bytes are taken from RFC
// 5915, not from the implementation.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include "xtouch/provision_sec1.hpp"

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

static void checkBytes(const char *actual, size_t actualLen, const char *expected, const char *what)
{
    checks++;
    size_t expectedLen = strlen(expected);
    if (actualLen != expectedLen || memcmp(actual, expected, expectedLen) != 0)
    {
        failures++;
        printf("  FAIL  %s (got \"%.*s\", expected \"%s\")\n", what, (int)actualLen, actual, expected);
    }
}

static void test_base64(void)
{
    char out[64];

    // The examples of RFC 4648.
    check(xtouch_base64_encode((const unsigned char *)"", 0, out, sizeof(out)) == 0, "an empty input is empty");
    check(xtouch_base64_encode((const unsigned char *)"f", 1, out, sizeof(out)) == 4, "one byte is four characters");
    checkBytes(out, 4, "Zg==", "one byte is padded twice");

    check(xtouch_base64_encode((const unsigned char *)"fo", 2, out, sizeof(out)) == 4, "two bytes are four characters");
    checkBytes(out, 4, "Zm8=", "two bytes are padded once");

    check(xtouch_base64_encode((const unsigned char *)"foo", 3, out, sizeof(out)) == 4, "three bytes are four characters");
    checkBytes(out, 4, "Zm9v", "three bytes are not padded");

    check(xtouch_base64_encode((const unsigned char *)"foobar", 6, out, sizeof(out)) == 8, "six bytes are eight characters");
    checkBytes(out, 8, "Zm9vYmFy", "six bytes are encoded");

    // A buffer that is too small is refused instead of being cut.
    char small[4];
    check(xtouch_base64_encode((const unsigned char *)"foobar", 6, small, sizeof(small)) == 0, "a buffer that is too small is refused");
}

static void test_sec1_der(void)
{
    unsigned char key[32];
    for (size_t i = 0; i < sizeof(key); i++)
    {
        key[i] = (unsigned char)i;
    }

    unsigned char der[80];
    size_t written = xtouch_sec1_der(key, sizeof(key), der, sizeof(der));

    check(written == 51, "a P-256 key is 51 bytes of DER");
    if (written != 51)
    {
        return;
    }

    // RFC 5915: SEQUENCE, version 1, the private key as an OCTET STRING.
    check(der[0] == 0x30, "the structure is a sequence");
    check(der[1] == 0x31, "the sequence is 49 bytes long");
    check(der[2] == 0x02 && der[3] == 0x01 && der[4] == 0x01, "the version is the integer 1");
    check(der[5] == 0x04, "the private key is an octet string");
    check(der[6] == 32, "the private key is 32 bytes long");
    check(memcmp(der + 7, key, 32) == 0, "the private key is the one that was given");

    // The curve follows: [0] with the named curve of P-256.
    check(der[39] == 0xA0, "the parameters are a context specific element");
    check(der[40] == 0x0A, "the parameters are ten bytes long");
    static const unsigned char expectedOid[] = {0x06, 0x08, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x03, 0x01, 0x07};
    check(memcmp(der + 41, expectedOid, sizeof(expectedOid)) == 0, "the parameters name the curve P-256");

    // A key that does not fit is refused.
    check(xtouch_sec1_der(key, sizeof(key), der, 10) == 0, "a buffer that is too small is refused");
    check(xtouch_sec1_der(key, 0, der, sizeof(der)) == 0, "a key without bytes is refused");
    check(xtouch_sec1_der(key, 200, der, sizeof(der)) == 0, "a key that does not fit the structure is refused");
}

static void test_pem(void)
{
    unsigned char der[51];
    memset(der, 0xAB, sizeof(der));

    size_t needed = xtouch_pem_size(XTOUCH_PEM_LABEL_EC_KEY, sizeof(der));
    check(needed > 0, "the size of the block is known");

    char out[512];
    size_t written = xtouch_pem_encode(XTOUCH_PEM_LABEL_EC_KEY, der, sizeof(der), out, sizeof(out));

    check(written == needed, "the block is as long as it was announced");
    if (written != needed)
    {
        return;
    }

    check(strncmp(out, "-----BEGIN EC PRIVATE KEY-----\n", 30) == 0, "the block starts with its header");
    check(strstr(out, "-----END EC PRIVATE KEY-----\n") != NULL, "the block ends with its footer");
    check(out[written - 1] == '\n', "the block ends with a newline");

    // The base64 of 51 bytes is 68 characters, so two lines.
    const char *body = out + strlen("-----BEGIN EC PRIVATE KEY-----\n");
    const char *firstBreak = strchr(body, '\n');
    check(firstBreak - body == 64, "the first line carries 64 characters");
    check(strncmp(firstBreak + 1, "q6ur", 4) == 0, "the second line carries the last four characters");
    check(firstBreak[5] == '\n', "the second line ends after them");
    check(strcmp(firstBreak + 6, "-----END EC PRIVATE KEY-----\n") == 0, "the footer follows the base64");

    // A buffer that is too small is refused.
    char small[32];
    check(xtouch_pem_encode(XTOUCH_PEM_LABEL_EC_KEY, der, sizeof(der), small, sizeof(small)) == 0, "a buffer that is too small is refused");
}

int main(void)
{
    printf("provision sec1\n");
    test_base64();
    test_sec1_der();
    test_pem();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
