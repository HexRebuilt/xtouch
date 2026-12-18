// The order of the certificates.
//
// The order says which certificate goes on a connection, and in which order
// the device tries them.
//
// The certificate of the user is used INSTEAD OF the default where it is the
// right one: for the printer, that is the certificate that signs it. Where it
// is not the right one, the default is used and the certificate of the user
// is not even tried: the instance of BambuBuddy is a place of the internet,
// and a handshake that is bound to fail costs the memory of the chip and buys
// nothing.
//
// A certificate that the thing has already refused is not tried again.

#include <cstdio>
#include <cstring>

#include "xtouch/certificate_policy.hpp"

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

// The order for a thing, as a list of letters: U is the certificate of the
// user, P is the certificate of the house of certificates, and N is no
// certificate at all.
static void order_of(int use, bool userPresent, bool publicRefused, bool userRefused,
                     char *out, size_t outLen)
{
    XTouchCertificateSlot tries[XTOUCH_CERTIFICATE_TRIES_MAX];

    int count = xtouch_certificate_order(use, userPresent, publicRefused, userRefused, tries);

    out[0] = '\0';

    for (int i = 0; i < count && (size_t)i + 1 < outLen; i++)
    {
        char letter = '?';

        if (tries[i] == XTOUCH_CERTIFICATE_SLOT_USER)
        {
            letter = 'U';
        }
        else if (tries[i] == XTOUCH_CERTIFICATE_SLOT_PUBLIC)
        {
            letter = 'P';
        }
        else if (tries[i] == XTOUCH_CERTIFICATE_SLOT_NONE)
        {
            letter = 'N';
        }

        out[i] = letter;
    }
}

static void check_order(int use, bool userPresent, bool publicRefused, bool userRefused,
                        const char *expected, const char *what)
{
    char order[8] = "";

    order_of(use, userPresent, publicRefused, userRefused, order, sizeof(order));

    check(strcmp(order, expected) == 0, what);

    if (strcmp(order, expected) != 0)
    {
        printf("    the order is \"%s\", the order that was wanted is \"%s\"\n", order, expected);
    }
}

static void test_defaults(void)
{
    check(xtouch_certificate_default_slot(XTOUCH_CERTIFICATE_PRINTER) ==
              XTOUCH_CERTIFICATE_SLOT_USER,
          "the default of the printer is the certificate of the user");
    check(xtouch_certificate_default_slot(XTOUCH_CERTIFICATE_BAMBUDDY) ==
              XTOUCH_CERTIFICATE_SLOT_PUBLIC,
          "the default of the instance of BambuBuddy is the certificate of the house");
    check(xtouch_certificate_default_slot(XTOUCH_CERTIFICATE_PUBLIC) ==
              XTOUCH_CERTIFICATE_SLOT_PUBLIC,
          "the default of a place of the internet is the certificate of the house");
    check(xtouch_certificate_default_slot(XTOUCH_CERTIFICATE_NONE) ==
              XTOUCH_CERTIFICATE_SLOT_NONE,
          "no thing has no certificate");
}

static void test_printer(void)
{
    // The printer is signed by the certificate of the user: that certificate
    // is the right one, and it is used instead of the default.
    //
    // There is no other try: a printer whose certificate the device cannot
    // check is a printer the device does not talk to.
    check_order(XTOUCH_CERTIFICATE_PRINTER, true, false, false, "U",
                "the printer is asked with the certificate of the user");
    check_order(XTOUCH_CERTIFICATE_PRINTER, false, false, false, "",
                "a device without a certificate does not ask the printer at all");
    check_order(XTOUCH_CERTIFICATE_PRINTER, true, false, true, "",
                "a printer that refused the certificate is not asked with it again");
}

static void test_bambuddy(void)
{
    // The instance of BambuBuddy is a place of the internet: the certificate
    // of the house comes first, and the certificate of the user is only tried
    // when the house does not work.
    //
    // The certificate of the user is not tried when the house of certificates
    // did not fail but had no room: a handshake that is bound to fail costs
    // the memory of the chip and buys nothing.
    check_order(XTOUCH_CERTIFICATE_BAMBUDDY, true, false, false, "P",
                "the instance is asked with the certificate of the house first");
    check_order(XTOUCH_CERTIFICATE_BAMBUDDY, false, false, false, "P",
                "an instance without a certificate of the user is asked with the house");
    check_order(XTOUCH_CERTIFICATE_BAMBUDDY, true, true, false, "U",
                "an instance that refused the house is asked with the certificate of the user");
    check_order(XTOUCH_CERTIFICATE_BAMBUDDY, true, true, true, "",
                "an instance that refused both certificates is not asked at all");
}

static void test_public(void)
{
    check_order(XTOUCH_CERTIFICATE_PUBLIC, true, false, false, "P",
                "a place of the internet is asked with the certificate of the house");
    check_order(XTOUCH_CERTIFICATE_PUBLIC, true, true, false, "",
                "a place of the internet that refused the house is not asked at all");
}

// The rule of the firmware that ships.
//
// A connection that is not checked is a connection that anybody may read and
// anybody may write to. The firmware that ships does not make such a
// connection: the order of the certificates never holds the slot of "no
// certificate at all".
//
// The rule is a rule of the build, and the build of the test bench is allowed
// to break it: the test bench has to be able to talk to a thing that has no
// certificate. The check below says which of the two worlds the test is in,
// so that the test tells the truth in both.
static void test_no_unchecked_connection(void)
{
#if XTOUCH_UNCHECKED_TLS_IS_ALLOWED
    check(true, "the build of the test bench may talk without checking");
#else
    XTouchCertificateSlot tries[XTOUCH_CERTIFICATE_TRIES_MAX];

    int uses[] = {
        XTOUCH_CERTIFICATE_PRINTER,
        XTOUCH_CERTIFICATE_BAMBUDDY,
        XTOUCH_CERTIFICATE_PUBLIC,
    };

    bool users[] = { true, false };
    bool refusals[] = { true, false };

    for (int use = 0; use < 3; use++)
    {
        for (int user = 0; user < 2; user++)
        {
            for (int publicRefused = 0; publicRefused < 2; publicRefused++)
            {
                for (int userRefused = 0; userRefused < 2; userRefused++)
                {
                    int count = xtouch_certificate_order(uses[use], users[user],
                                                        refusals[publicRefused],
                                                        refusals[userRefused], tries);

                    for (int i = 0; i < count; i++)
                    {
                        check(tries[i] != XTOUCH_CERTIFICATE_SLOT_NONE,
                              "the firmware that ships never asks without a certificate");
                    }
                }
            }
        }
    }
#endif
}

static void test_room(void)
{
    check(XTOUCH_CERTIFICATE_TRIES_MAX >= 3,
          "the room of the tries holds the house, the user and nothing");
}

int main(void)
{
    printf("the order of the certificates\n");

    test_defaults();
    test_printer();
    test_bambuddy();
    test_public();
    test_no_unchecked_connection();
    test_room();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
