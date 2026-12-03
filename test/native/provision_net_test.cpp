// Native test for the names of the access point and the code that joins it.
//
// A device without a network opens an access point. The name and the
// password of it are shown on the screen, and the code that joins it is
// shown as a code. All of that has to be right before the user can reach the
// portal.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include "xtouch/provision_net.hpp"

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

static void test_name(void)
{
    char out[64];

    unsigned char entropy[XTOUCH_AP_NAME_ENTROPY] = {0x01, 0x23, 0x45, 0x67};

    check(xtouch_ap_name(entropy, sizeof(entropy), out, sizeof(out)) ==
              strlen(XTOUCH_AP_PREFIX) + XTOUCH_AP_NAME_LEN,
          "the name has the expected length");
    check(strncmp(out, XTOUCH_AP_PREFIX, strlen(XTOUCH_AP_PREFIX)) == 0,
          "the name starts with the prefix, so it is found in the list of the networks");
    check(strlen(out) == strlen(XTOUCH_AP_PREFIX) + XTOUCH_AP_NAME_LEN, "the name is as long as it should be");

    // The same material always gives the same name, so it does not change
    // from one boot to the next.
    char again[64];
    xtouch_ap_name(entropy, sizeof(entropy), again, sizeof(again));
    checkString(again, out, "the name does not change");

    // Different material gives a different name.
    unsigned char otherEntropy[XTOUCH_AP_NAME_ENTROPY] = {0x01, 0x23, 0x45, 0x68};
    char other[64];
    xtouch_ap_name(otherEntropy, sizeof(otherEntropy), other, sizeof(other));
    check(strcmp(out, other) != 0, "two devices get two names");

    // The name is not the address of the chip: it is drawn, so it cannot be
    // guessed from the outside.
    check(strstr(out, "A0B1C2D3E4F5") == NULL, "the name does not carry the address of the chip");

    // The characters are ones that can be read from the screen.
    bool onlyKnown = true;
    for (const char *p = out + strlen(XTOUCH_AP_PREFIX); *p != '\0'; p++)
    {
        if (strchr(xtouch_ap_alphabet, *p) == NULL)
        {
            onlyKnown = false;
            break;
        }
    }
    check(onlyKnown, "the name only uses characters that can be read");

    // A name that does not fit is refused.
    char small[8];
    check(xtouch_ap_name(entropy, sizeof(entropy), small, sizeof(small)) == 0,
          "a name that does not fit is refused");

    // Without enough random material there is no name.
    check(xtouch_ap_name(entropy, sizeof(entropy) - 1, out, sizeof(out)) == 0,
          "too little random material is refused");
    check(xtouch_ap_name(NULL, sizeof(entropy), out, sizeof(out)) == 0,
          "no random material at all is refused");

    // The name fits in what an access point accepts.
    check(strlen(out) == 0 || strlen(out) <= XTOUCH_AP_SSID_MAX, "the name is not too long for an access point");
}

static void test_password(void)
{
    char out[64];
    unsigned char entropy[XTOUCH_AP_PASSWORD_ENTROPY] = {0x01, 0x23, 0x45, 0x67, 0x89};

    check(xtouch_ap_password(entropy, sizeof(entropy), out, sizeof(out)) == XTOUCH_AP_PASSWORD_LEN,
          "the password has the expected length");

    // The password has to be long enough for WPA2.
    check(strlen(out) >= XTOUCH_AP_PASSWORD_MIN, "the password is long enough");
    check(strlen(out) <= XTOUCH_AP_PASSWORD_MAX, "the password is not too long");

    // The same material always gives the same password, so it does not
    // change from one boot to the next.
    char again[64];
    xtouch_ap_password(entropy, sizeof(entropy), again, sizeof(again));
    checkString(again, out, "the password does not change");

    // Different material gives a different password.
    unsigned char otherEntropy[XTOUCH_AP_PASSWORD_ENTROPY] = {0x01, 0x23, 0x45, 0x67, 0x8A};
    char other[64];
    xtouch_ap_password(otherEntropy, sizeof(otherEntropy), other, sizeof(other));
    check(strcmp(out, other) != 0, "two devices get two passwords");

    // The characters are ones that can be read from the screen.
    bool onlyKnown = true;
    for (const char *p = out; *p != '\0'; p++)
    {
        if (strchr(xtouch_ap_alphabet, *p) == NULL)
        {
            onlyKnown = false;
            break;
        }
    }
    check(onlyKnown, "the password only uses characters that can be read");

    // Every character of the alphabet is reachable, so the password is not
    // stuck on a few characters.
    bool seen[256];
    memset(seen, 0, sizeof(seen));
    for (int i = 0; i < 4096; i++)
    {
        unsigned char material[XTOUCH_AP_PASSWORD_ENTROPY];
        for (int b = 0; b < XTOUCH_AP_PASSWORD_ENTROPY; b++)
        {
            material[b] = (unsigned char)((i >> (b * 3)) & 0xFF);
        }
        char password[64];
        xtouch_ap_password(material, sizeof(material), password, sizeof(password));
        for (const char *p = password; *p != '\0'; p++)
        {
            seen[(unsigned char)*p] = true;
        }
    }
    int reachable = 0;
    for (const char *p = xtouch_ap_alphabet; *p != '\0'; p++)
    {
        if (seen[(unsigned char)*p])
        {
            reachable++;
        }
    }
    check(reachable == (int)strlen(xtouch_ap_alphabet), "every character of the alphabet can show up");

    // A buffer that is too small is refused.
    char small[4];
    check(xtouch_ap_password(entropy, sizeof(entropy), small, sizeof(small)) == 0,
          "a password that does not fit is refused");

    // Without enough random material there is no password.
    check(xtouch_ap_password(entropy, sizeof(entropy) - 1, out, sizeof(out)) == 0,
          "too little random material is refused");
    check(xtouch_ap_password(NULL, sizeof(entropy), out, sizeof(out)) == 0,
          "no random material at all is refused");
}

static void test_qr(void)
{
    char out[256];

    size_t written = xtouch_wifi_qr("XTouch-C2D3E4F5", "ABCD2345", out, sizeof(out));
    check(written > 0, "the payload is built");
    checkString(out, "WIFI:T:WPA;S:XTouch-C2D3E4F5;P:ABCD2345;;", "the payload has the expected shape");

    // The characters that would end a field are escaped.
    written = xtouch_wifi_qr("My;Net", "pa:ss", out, sizeof(out));
    check(written > 0, "a payload with strange characters is built");
    checkString(out, "WIFI:T:WPA;S:My\\;Net;P:pa\\:ss;;", "the strange characters are escaped");

    // A payload that does not fit is refused.
    char small[8];
    check(xtouch_wifi_qr("XTouch-C2D3E4F5", "ABCD2345", small, sizeof(small)) == 0,
          "a payload that does not fit is refused");

    // The room is counted with the escapes in it. Without that, a name with
    // strange characters is written past the end of the buffer.
    char exact[128];
    char oneShort[128];

    const char *name = "A;B;C;D;E;F;G;H;I;J;K;L;M;N;O;P";
    const char *password = "Q;R;S;T;U;V;W;X;Y;Z;1;2;3;4;5;6";

    // The length of the payload: the fixed text and both fields, with every
    // character that ends a field taking two places.
    size_t needed = strlen("WIFI:T:WPA;S:;P:;;");

    for (const char *p = name; *p != '\0'; p++)
    {
        needed += xtouch_ap_needs_escape(*p) ? 2 : 1;
    }

    for (const char *p = password; *p != '\0'; p++)
    {
        needed += xtouch_ap_needs_escape(*p) ? 2 : 1;
    }

    check(needed < sizeof(exact), "the test fits in its buffer");

    written = xtouch_wifi_qr(name, password, exact, needed + 1);
    check(written == needed, "the payload is exactly as long as it was counted");
    checkString(exact, "WIFI:T:WPA;S:A\\;B\\;C\\;D\\;E\\;F\\;G\\;H\\;I\\;J\\;K\\;L\\;M\\;N\\;O\\;P;"
                       "P:Q\\;R\\;S\\;T\\;U\\;V\\;W\\;X\\;Y\\;Z\\;1\\;2\\;3\\;4\\;5\\;6;;",
                "every strange character is escaped");

    // One byte short is not enough, because of the escapes.
    check(xtouch_wifi_qr(name, password, oneShort, needed) == 0,
          "a payload with strange characters does not fit in a buffer that is too small");
}

int main(void)
{
    printf("provision net\n");
    test_name();
    test_password();
    test_qr();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
