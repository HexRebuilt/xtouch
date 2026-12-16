/**
 * The configuration of the cipher of the archive that is built again for the
 * device.
 *
 * The configuration of the program is include/mbedtls/esp_config.h, and this
 * file stands in the place of it for the four files of the cipher (aes.c,
 * gcm.c, cipher.c and cipher_wrap.c) when the archive is built
 * (tools/mbedtls/build.sh).
 *
 * The one thing that changes is the cipher of AES and of GCM: the cipher of
 * the hardware of the chip is taken out, and the cipher of the software of
 * mbedTLS is used instead.
 *
 * The reason is measured, not guessed: the records of TLS that the device sent
 * were taken from the wire, and the hardware of the chip left the body of the
 * record in the clear. The broker of the printer refused the connection, and
 * the device never heard of the printer. The cipher of the software is
 * slower, but it is right, and the bodies of the records of the device are
 * small.
 *
 * The change touches the shape of the room of the cipher of AES (34 bytes
 * with the hook of the hardware, 280 bytes with the software), and the room
 * of the cipher of GCM. That is why this change is only here, and not in the
 * configuration of the program:
 *
 *   - the room of the numbers of the chip (mbedtls_ctr_drbg_context) holds
 *     the room of the cipher of AES by value, and the room of the connection
 *     of the framework (sslclient_context) holds that room of the numbers. If
 *     the program and the framework did not agree on the shape of that room,
 *     the core of the chip would empty the times of the connection every time
 *     the connection was closed, and the handshake of the printer would fail
 *     on its first question;
 *   - the libraries of the framework and of Espressif were built before with
 *     the cipher of the hardware, and they keep the shape they were built
 *     with.
 *
 * The two ciphers do not fight: the hook of the hardware of the chip has the
 * names of Espressif (esp_aes_*), and the cipher of the software keeps the
 * names of mbedTLS (mbedtls_aes_*). The numbers of the chip keep the cipher
 * of the hardware (they are fast and they are few), and the records of TLS
 * keep the cipher of the software (they must be right).
 *
 * See docs/TLS-MEMORY.md.
 */

#ifndef XTOUCH_MBEDTLS_SOFTWARE_CIPHER_H
#define XTOUCH_MBEDTLS_SOFTWARE_CIPHER_H

/* The configuration of the device: the length of the record, and the rest. */
#include "mbedtls/esp_config.h"

/*
 * The cipher of the chip is taken out of the way.
 *
 * The cipher of the software of mbedTLS is used for the records of TLS. The
 * names of the functions of the hardware of the chip (esp_aes_*) are not the
 * names of the cipher of the software (mbedtls_aes_*), so the two can live in
 * the same program.
 */
#undef MBEDTLS_AES_ALT
#undef MBEDTLS_GCM_ALT

#endif /* XTOUCH_MBEDTLS_SOFTWARE_CIPHER_H */
