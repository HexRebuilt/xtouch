#ifndef _XLCD_PROVISION_SEC1
#define _XLCD_PROVISION_SEC1

// The two encodings the provisioning portal needs before it can serve a
// certificate: the SEC1 structure of an EC private key and the PEM block
// that carries DER.
//
// The module is free of Arduino, of the network stack and of mbedTLS, so the
// native test can check it on the host.

#include <stddef.h>
#include <string.h>

// The private key of a P-256 key is 32 bytes.
#define XTOUCH_SEC1_KEY_BYTES 32

// The label of the PEM block that carries an EC private key.
#define XTOUCH_PEM_LABEL_EC_KEY "EC PRIVATE KEY"

// The base64 alphabet of RFC 4648.
static const char xtouch_base64_alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// Encodes `len` bytes as base64 into `out`, which has to hold
// 4 * ((len + 2) / 3) bytes. Returns the number of bytes written.
size_t xtouch_base64_encode(const unsigned char *in, size_t len, char *out, size_t outLen)
{
    if (in == NULL || out == NULL)
    {
        return 0;
    }

    size_t needed = 4 * ((len + 2) / 3);

    if (outLen < needed)
    {
        return 0;
    }

    size_t written = 0;

    for (size_t i = 0; i < len; i += 3)
    {
        unsigned int value = (unsigned int)in[i] << 16;

        if (i + 1 < len)
        {
            value |= (unsigned int)in[i + 1] << 8;
        }
        if (i + 2 < len)
        {
            value |= (unsigned int)in[i + 2];
        }

        out[written++] = xtouch_base64_alphabet[(value >> 18) & 0x3F];
        out[written++] = xtouch_base64_alphabet[(value >> 12) & 0x3F];
        out[written++] = (i + 1 < len) ? xtouch_base64_alphabet[(value >> 6) & 0x3F] : '=';
        out[written++] = (i + 2 < len) ? xtouch_base64_alphabet[value & 0x3F] : '=';
    }

    return written;
}

// The named curve of NIST P-256 (also known as prime256v1 or secp256r1):
// 1.2.840.10045.3.1.7, already in DER form.
static const unsigned char xtouch_sec1_p256_oid[] = {0x06, 0x08, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x03, 0x01, 0x07};

// The size of the ECParameters element: the [0] wrapper plus the OID.
#define XTOUCH_SEC1_PARAMS_BYTES (2 + sizeof(xtouch_sec1_p256_oid))

// Builds the SEC1 (RFC 5915) structure of an EC private key:
//
//   ECPrivateKey ::= SEQUENCE {
//        version       INTEGER { ecPrivkeyVer1(1) },
//        privateKey    OCTET STRING,
//        parameters    [0] ECParameters {{ NamedCurve }} OPTIONAL,
//        publicKey     [1] BIT STRING OPTIONAL
//   }
//
// The parameters name the curve P-256. They are not optional here: mbedTLS
// reads a PEM key into an empty key context, so without the curve it would
// have nothing to compute the public key with.
//
// The public key is left out on purpose: mbedTLS computes it from the
// private key, so a key that only carries what is needed cannot carry a
// public key that does not belong to it.
//
// Returns the number of bytes written, or 0 when the key does not fit the
// structure or the buffer.
size_t xtouch_sec1_der(const unsigned char *privateKey, size_t privateKeyLen, unsigned char *out, size_t outLen)
{
    if (privateKey == NULL || out == NULL)
    {
        return 0;
    }

    // The length of the content has to fit in one byte, which every curve
    // mbedTLS supports here does.
    if (privateKeyLen == 0 || privateKeyLen > 127)
    {
        return 0;
    }

    size_t contentLen = 3 + 2 + privateKeyLen + XTOUCH_SEC1_PARAMS_BYTES;
    size_t total = 2 + contentLen;

    if (outLen < total)
    {
        return 0;
    }

    size_t i = 0;

    out[i++] = 0x30; // SEQUENCE
    out[i++] = (unsigned char)contentLen;
    out[i++] = 0x02; // INTEGER
    out[i++] = 0x01;
    out[i++] = 0x01; // version 1
    out[i++] = 0x04; // OCTET STRING
    out[i++] = (unsigned char)privateKeyLen;

    memcpy(out + i, privateKey, privateKeyLen);
    i += privateKeyLen;

    // The named curve, wrapped in the [0] context tag.
    out[i++] = 0xA0; // [0] constructed
    out[i++] = (unsigned char)sizeof(xtouch_sec1_p256_oid);
    memcpy(out + i, xtouch_sec1_p256_oid, sizeof(xtouch_sec1_p256_oid));
    i += sizeof(xtouch_sec1_p256_oid);

    return i;
}

// The size of the PEM block that carries `derLen` bytes, including the
// header, the footer and the line breaks.
size_t xtouch_pem_size(const char *label, size_t derLen)
{
    if (label == NULL)
    {
        return 0;
    }

    size_t labelLen = strlen(label);
    size_t base64Len = 4 * ((derLen + 2) / 3);
    size_t lines = (base64Len + 63) / 64;

    // "-----BEGIN <label>-----\n" and "-----END <label>-----\n"
    size_t header = strlen("-----BEGIN ") + labelLen + strlen("-----\n");
    size_t footer = strlen("-----END ") + labelLen + strlen("-----\n");

    return header + base64Len + lines + footer;
}

// Wraps DER in a PEM block. The block ends with a newline, like every PEM
// file. Returns the number of bytes written, or 0 when the buffer is too
// small.
size_t xtouch_pem_encode(const char *label, const unsigned char *der, size_t derLen, char *out, size_t outLen)
{
    if (label == NULL || der == NULL || out == NULL)
    {
        return 0;
    }

    size_t needed = xtouch_pem_size(label, derLen);

    if (needed == 0 || outLen < needed)
    {
        return 0;
    }

    size_t written = 0;

    const char *begin = "-----BEGIN ";
    const char *end = "-----END ";
    const char *dash = "-----\n";

    memcpy(out + written, begin, strlen(begin));
    written += strlen(begin);
    memcpy(out + written, label, strlen(label));
    written += strlen(label);
    memcpy(out + written, dash, strlen(dash));
    written += strlen(dash);

    // The base64 in lines of 64 characters. The only DER this carries is the
    // 39 bytes of a P-256 private key, so the buffer is small on purpose.
    size_t base64Len = 4 * ((derLen + 2) / 3);
    char base64[256 + 1];

    if (base64Len > sizeof(base64) - 1)
    {
        return 0;
    }

    size_t encoded = xtouch_base64_encode(der, derLen, base64, sizeof(base64));

    if (encoded != base64Len)
    {
        return 0;
    }

    for (size_t i = 0; i < encoded; i++)
    {
        out[written++] = base64[i];

        if ((i + 1) % 64 == 0 || i + 1 == encoded)
        {
            out[written++] = '\n';
        }
    }

    memcpy(out + written, end, strlen(end));
    written += strlen(end);
    memcpy(out + written, label, strlen(label));
    written += strlen(label);
    memcpy(out + written, dash, strlen(dash));
    written += strlen(dash);

    return written;
}

#endif
