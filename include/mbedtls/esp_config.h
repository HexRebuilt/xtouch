/**
 * The configuration of mbedTLS for the device.
 *
 * This file stands in the place of the configuration of Espressif: the program
 * is built with the name "mbedtls/esp_config.h", and the folder of this file
 * comes before the folder of the framework in the search, so this is the file
 * that is read.
 *
 * The configuration of Espressif is the base: it is the one the parts of the
 * framework that were built before (the update of the program, the sign in of
 * the cloud) were built with, and the layout of the structures of mbedTLS must
 * not change. That is why this file only changes what does not touch the
 * layout of the structures.
 *
 * The one thing that changes is the length of the content of a record of TLS.
 * It decides the size of the two buffers that every secure connection holds:
 *
 *   16 384 (the default)   2 x 16 717 = 33 434 bytes for one connection
 *   14 336 / 1 024 (here)  14 669 + 1 357 = 16 026 bytes for one connection
 *   10 240 / 2 048         10 573 + 2 381 = 12 954 bytes for one connection
 *
 * The inward length is the size of the report of the printer.
 *
 * The report of a printer is one piece, and the broker of the printer sends
 * it in ONE record of TLS: it was measured against the broker itself (9 528
 * bytes for a report of 9 504). The library of the chip refuses a record
 * whose body is bigger than the inward length (the error is -28 928), so the
 * inward length has to hold the whole report, with room for the report of a
 * printer that has more material in it.
 *
 * The report grew with the material of the printer: one AMS unit is a report
 * of about nine and a half kilobytes; a second unit was measured at 12 586 to
 * 12 591 bytes (21 records, all of them refused at the old inward length of
 * 10 240, and the connection with the printer died on every one of them);
 * and the report grew again as the material was filled in: **13 761 bytes**
 * (the records of the measure: 13 761, 13 762, 13 763). The inward length is
 * therefore **14 336**: the report of the printer as it stands, with five
 * hundred and seventy-five bytes to spare.
 *
 * The wall above that is the room of the chip, and not the report: the two
 * buffers of a connection are pieces of the room of 49 152 bytes, and the
 * room does not hold two connections with bigger buffers (see below). A
 * printer of three AMS units (a report of about fifteen and a half
 * kilobytes) needs the room to be re-thought, and that is a work of its own.
 *
 * The ask of the small pieces is NOT made any more, and that is the whole
 * story of the bug this length fixes. The ask was made because the report
 * did not fit in the inward length of 5 120, and the broker was asked to
 * cut its records in pieces of 2 048 bytes. The broker does not cut them:
 * it CUTS THE REPORT. It writes the report in one record and keeps only
 * 2 048 bytes of it, and the rest of the report never comes. The device
 * waited for the rest of the report for ten seconds on every message (the
 * reader of MQTT waits for the bytes that the header promises), the
 * screen of the device was frozen for those ten seconds, and the state of
 * the printer was never read: the message was cut short and the reader said
 * "IncompleteInput (2014 bytes)".
 *
 * So the inward length is big enough for the whole report, and the broker
 * is not asked anything: it sends the report whole, and the device reads
 * it whole.
 *
 * The outward length is 1 024, because the device never sends more than that
 * in one piece: the page of the setup is written in pieces of 1 000 bytes and
 * the library splits a bigger write into records of 1 024 by itself, the
 * commands of the printer are smaller than 500 bytes, and the biggest thing
 * the device sends whole is the handshake of the page of the setup: the
 * ServerHello, the certificate of the page (ECDSA P-256, 341 bytes in DER),
 * the ServerKeyExchange and the ServerHelloDone — about 600 bytes together.
 * 512 was measured not to be enough for that handshake; 1 024 has room.
 *
 * The room of the chip holds the pieces of these buffers: 49 152 bytes.
 * One connection asks for 16 026 bytes of them (the inward buffer of 14 669
 * and the outward buffer of 1 357), plus the room of its handshake and the
 * arithmetic of a key on top of it. The measure of the chip with these
 * buffers: the connection of the printer holds **23 608 bytes, its peak is
 * 30 472, and nothing is refused**. The page of the setup holds about
 * 19 853 bytes and does not let them go once it is made.
 *
 * The worst moment at the same time — the page of the setup held and the
 * handshake of the printer at its peak — is about **50 325 bytes**, which is
 * about 1 170 more than the room has. Those pieces fall back to the memory
 * of the chip, and the library of TLS goes on working: the fallback is a
 * rule of the room (docs/TLS-MEMORY.md), and the moment is rare — it comes
 * only when the printer makes its connection again after a browser has been
 * on the page. The two connections never make their handshake at the same
 * time: the printer is put on hold while a browser is on the page of the
 * setup.
 */

#ifndef XTOUCH_MBEDTLS_CONFIG_H
#define XTOUCH_MBEDTLS_CONFIG_H

/*
 * The configuration of Espressif.
 *
 * The file of the framework is read by its own path, so that this file does
 * not read itself. The folder of the framework is put on the search by the
 * script of the build (tools/mbedtls/platformio_mbedtls.py).
 */
#include "port/include/mbedtls/esp_config.h"

/*
 * The length of the content of a record of TLS.
 *
 * The configuration of Espressif takes it from the file of the settings of the
 * chip; here it is a number of its own. The inward and the outward lengths
 * are apart, because the device reads more than it writes: the report of the
 * printer is about nine and a half kilobytes and it comes in one piece, and
 * the device never writes more than two thousand bytes in one piece.
 *
 * The inward length has to hold the whole of the report of the printer: the
 * broker sends it in one record, and the library of the chip refuses a
 * record that is bigger than this length.
 *
 * The outward length cannot be smaller than the biggest message of the
 * handshake that the device itself sends: the certificate of the page of the
 * setup is one message of the handshake, and the library of the chip cannot
 * read a message of the handshake that is split over two records (the error
 * is -28 800).
 */
#undef MBEDTLS_SSL_MAX_CONTENT_LEN
#define MBEDTLS_SSL_MAX_CONTENT_LEN 14336

#undef MBEDTLS_SSL_IN_CONTENT_LEN
#define MBEDTLS_SSL_IN_CONTENT_LEN 14336

#undef MBEDTLS_SSL_OUT_CONTENT_LEN
#define MBEDTLS_SSL_OUT_CONTENT_LEN 1024

/*
 * The cipher of the chip stays as the configuration of Espressif has it.
 *
 * The records of TLS that the device sent were measured: the hardware of the
 * chip left the body of the record in the clear, so the broker of the printer
 * refused the connection. The cipher of the software is used for the records
 * instead, and it is built into the archive of the device
 * (tools/mbedtls/build.sh) with a configuration of its own
 * (tools/mbedtls/include/mbedtls/software_cipher.h).
 *
 * The shape of the structures of mbedTLS must NOT change here, and this is
 * the reason the cipher of the software is not used in this file:
 *
 *   - the room of the numbers of the chip (mbedtls_ctr_drbg_context) holds
 *     the room of the cipher of AES by value, and the room of the cipher of
 *     the hardware is 34 bytes long while the room of the cipher of the
 *     software is 280 bytes long. The room of the connection of the framework
 *     (sslclient_context) holds that room of the numbers, so the two sides
 *     would not agree on where the times of the connection are, and the core
 *     of the chip would empty them every time the connection is closed;
 *   - the libraries of the framework and of Espressif were built before with
 *     the cipher of the hardware, and they keep the shape they were built
 *     with.
 *
 * The cipher of the software and the cipher of the hardware do not fight:
 * the names of the functions of the hardware are the names of Espressif
 * (esp_aes_*), and the cipher of the software keeps the names of mbedTLS
 * (mbedtls_aes_*). See docs/TLS-MEMORY.md.
 */

/*
 * The trace of the library of the secure side.
 *
 * The messages of mbedTLS are the only way to know why a record was refused:
 * the library says "the record is not good" and not which part of it is not
 * good. They are said only when the build asks for them, because they are
 * big and they slow the handshake down.
 *
 * The secure side is built again for the chip (tools/mbedtls/build.sh), so
 * the build of the archive has to be made with the same flag, or the two
 * would not agree.
 */
#ifdef XTOUCH_DEBUG_TLS
#define MBEDTLS_SSL_DEBUG_ALL
#define MBEDTLS_DEBUG_C
#endif

/*
 * Everything else is left as the configuration of Espressif has it.
 *
 * The cipher of the chip (AES, SHA and GCM) and the source of the random
 * numbers are part of the library of the framework, and they are used as they
 * are. Their shapes are part of the shape of the structures of mbedTLS, so
 * they must not change: the cipher of SHA-256, for instance, keeps a word more
 * than the cipher of the software of mbedTLS, and the parts of the framework
 * that were built before know that word.
 */

#endif /* XTOUCH_MBEDTLS_CONFIG_H */
