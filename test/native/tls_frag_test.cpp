// The ask of the small pieces of TLS.
//
// The report of a printer is one piece of about nine kilobytes, and the room
// of the chip for one piece of TLS is eight: the report does not fit in it
// and the connection dies with it. The device asks the printer to cut the
// pieces, and the ask is put on the room of the connection of the printer
// only: the places of the internet do not answer the ask, and the ask is of
// no use to them.
//
// The test reads the room of the library after the ask, so the ask is not
// only counted: the room is filled here, and the test reads what the library
// was told.

#include <mbedtls/ssl.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "xtouch/tls_frag.h"

static int checks = 0;
static int failures = 0;

static void check(bool good, const char *what)
{
    checks++;

    if (!good)
    {
        failures++;
        printf("   NOT GOOD: %s\n", what);
    }
}

int main()
{
    printf("The ask of the small pieces of TLS\n");

    mbedtls_ssl_config printer;
    mbedtls_ssl_config other;
    mbedtls_ssl_config server;

    mbedtls_ssl_config_init(&printer);
    mbedtls_ssl_config_init(&other);
    mbedtls_ssl_config_init(&server);

    // A room that did not ask for the small pieces does not want them.
    check(xtouch_tls_wants_small_pieces(&printer) == 0,
          "a room that did not ask does not want the small pieces");
    check(xtouch_tls_must_ask(&printer, MBEDTLS_SSL_IS_CLIENT) == 0,
          "a room that did not ask must not ask");

    // The room of the printer asks for them.
    xtouch_tls_ask_small_pieces(&printer, 1);

    check(xtouch_tls_wants_small_pieces(&printer) == 1,
          "the room of the printer wants the small pieces");
    check(xtouch_tls_wants_small_pieces(&other) == 0,
          "the room of the places of the internet does not want the small pieces");
    check(xtouch_tls_must_ask(&printer, MBEDTLS_SSL_IS_CLIENT) == 1,
          "the room of the printer must ask");
    check(xtouch_tls_must_ask(&printer, MBEDTLS_SSL_IS_SERVER) == 0,
          "a server does not ask for the small pieces");
    check(xtouch_tls_must_ask(&other, MBEDTLS_SSL_IS_CLIENT) == 0,
          "the room of the places of the internet must not ask");

    // The ask lands in the room of the library.
    check(mbedtls_ssl_config_defaults(&printer, MBEDTLS_SSL_IS_CLIENT,
                                      MBEDTLS_SSL_TRANSPORT_STREAM,
                                      MBEDTLS_SSL_PRESET_DEFAULT) == 0,
          "the room of the printer is filled");
    check(printer.mfl_code == MBEDTLS_SSL_MAX_FRAG_LEN_NONE,
          "the room of the library does not ask by itself");

    check(xtouch_tls_put_small_pieces(&printer) == 0, "the ask is put in the room");

    // The ask is of two kilobytes, and the two rules that make it so are
    // these:
    //
    // - the ask cannot be bigger than the smaller of the inward and the
    //   outward length of the room, and the outward length is 2048 bytes
    //   here: the library refuses a bigger ask, and it refuses it in
    //   silence, and the records of the broker then do not fit in the room.
    //
    // - the ask has to be bigger than the biggest message of the handshake of
    //   the other side, and the certificate of the broker of the printer is
    //   1608 bytes: an ask of a kilobyte splits that certificate in two, and
    //   the library cannot read a handshake that is split over two records.
    check(printer.mfl_code == MBEDTLS_SSL_MAX_FRAG_LEN_2048,
          "the room of the library asks for the pieces of 2048");

    // The room of the places of the internet is left alone.
    check(mbedtls_ssl_config_defaults(&other, MBEDTLS_SSL_IS_CLIENT,
                                      MBEDTLS_SSL_TRANSPORT_STREAM,
                                      MBEDTLS_SSL_PRESET_DEFAULT) == 0,
          "the other room is filled");
    check(other.mfl_code == MBEDTLS_SSL_MAX_FRAG_LEN_NONE,
          "the other room does not ask for the small pieces");

    // The ask can be taken away.
    xtouch_tls_ask_small_pieces(&printer, 0);
    check(xtouch_tls_wants_small_pieces(&printer) == 0,
          "the room of the printer does not want the small pieces any more");
    check(xtouch_tls_must_ask(&printer, MBEDTLS_SSL_IS_CLIENT) == 0,
          "the room of the printer must not ask any more");

    mbedtls_ssl_config_free(&printer);
    mbedtls_ssl_config_free(&other);
    mbedtls_ssl_config_free(&server);

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
