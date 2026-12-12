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
 *    8 192 (here)          2 x  8 221 = 16 442 bytes for one connection
 *
 * The device holds two secure connections at the same time: the page of the
 * setup and the connection with the printer. The smaller length leaves room
 * for both of them, and for the work of the handshake.
 *
 * The reports of the printer are bigger than 8 192 bytes, and that is all
 * right: the broker of the printer honours the extension of TLS
 * `max_fragment_length` and splits its records into pieces that fit.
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
 * chip; here it is a number of its own.
 */
#undef MBEDTLS_SSL_MAX_CONTENT_LEN
#define MBEDTLS_SSL_MAX_CONTENT_LEN 8192

#undef MBEDTLS_SSL_IN_CONTENT_LEN
#define MBEDTLS_SSL_IN_CONTENT_LEN 8192

#undef MBEDTLS_SSL_OUT_CONTENT_LEN
#define MBEDTLS_SSL_OUT_CONTENT_LEN 8192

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
