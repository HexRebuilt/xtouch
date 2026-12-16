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
 *    8 192                 2 x  8 525 = 17 050 bytes for one connection
 *    5 120 / 2 048 (here)  5 453 + 2 381 =  7 834 bytes for one connection
 *
 * The device holds two secure connections at the same time: the page of the
 * setup and the connection with the printer. On top of them, the arithmetic
 * of a key asks for about 29 000 bytes of small pieces while a handshake is
 * going on. With the length of 8 192 the three of them together ask for
 * 72 849 bytes, and the room of TLS is 53 248: the pieces that do not fit
 * go to the memory of the chip, the memory of the chip is in thousands of
 * little pieces afterwards, and the network of the chip cannot copy a
 * message of 1 536 bytes into a piece that small. The reports of the printer
 * stop and the page of the setup never goes out.
 *
 * So the inward and the outward lengths are not the same:
 *
 * - the inward length is 5 120, because the answer of the instance of
 *   BambuBuddy is about 4 100 bytes and the room of the body of the device
 *   is 4 608 bytes. The connection with the printer asks the broker to cut
 *   the records in pieces of 2 048 bytes (see src/xtouch/tls_frag.cpp), so
 *   the reports of the printer, which are about nine kilobytes, come in
 *   pieces of 2 072 bytes that fit in this length with room to spare;
 * - the outward length is 2 048, because the ask of the pieces of 2 048
 *   bytes cannot be bigger than the smaller of the two lengths (the
 *   library of the chip refuses a bigger ask, and it refuses it in
 *   silence). The device never sends more than that in one piece either:
 *   the page of the setup is written in pieces of 1 000 bytes, the reports
 *   of the printer are smaller than 200 bytes, and the certificate of the
 *   page of the setup is about 500 bytes.
 *
 * The outward buffer has to hold the whole of the certificate of the page of
 * the setup, because the certificate is one message of the handshake: 2 048
 * bytes are enough for it, and 512 would not be.
 *
 * The ask of the pieces of 2 048 bytes must be bigger than the biggest
 * message of the handshake of the broker (its certificate is 1 608 bytes),
 * because the library of the chip cannot read a message of the handshake
 * that is split over two records (the error is -28800).
 *
 * See docs/TLS-MEMORY.md for the numbers.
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
 * are apart, because the device reads more than it writes: the answer of the
 * instance of BambuBuddy is about 4 100 bytes, and the device never writes
 * more than two thousand bytes in one piece.
 *
 * The outward length cannot be smaller than the ask of the pieces of the
 * connection with the printer: the library of the chip refuses an ask that is
 * bigger than the smaller of the two lengths (ssl_internal.h, the definition
 * of MBEDTLS_TLS_EXT_ADV_CONTENT_LEN), and it refuses it in silence - the
 * ask is simply not on the wire, the broker sends its records whole, and the
 * room of the connection refuses them.
 */
#undef MBEDTLS_SSL_MAX_CONTENT_LEN
#define MBEDTLS_SSL_MAX_CONTENT_LEN 5120

#undef MBEDTLS_SSL_IN_CONTENT_LEN
#define MBEDTLS_SSL_IN_CONTENT_LEN 5120

#undef MBEDTLS_SSL_OUT_CONTENT_LEN
#define MBEDTLS_SSL_OUT_CONTENT_LEN 2048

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
