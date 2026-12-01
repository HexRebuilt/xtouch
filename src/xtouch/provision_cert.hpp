#ifndef _XLCD_PROVISION_CERT
#define _XLCD_PROVISION_CERT

// The certificate the provisioning portal serves.
//
// Every device gets its own self-signed certificate, generated the first time
// it needs one and then kept in the non-volatile storage. A browser that does
// not know the device has to accept the certificate once, but the traffic
// after that is encrypted.
//
// The module only uses mbedTLS and the standard library, so the host test can
// build it against the very same mbedTLS the firmware uses and check the
// result with OpenSSL.

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <mbedtls/asn1.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecp.h>
#include <mbedtls/entropy.h>
#include <mbedtls/md.h>
#include <mbedtls/oid.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>

#include "xtouch/provision_sec1.hpp"

// A self-signed P-256 certificate with a subject alternative name is about
// 500 bytes of DER and 720 of PEM. The buffers are generous on purpose: a
// certificate that does not fit is a portal that cannot be reached.
#define XTOUCH_CERT_PEM_MAX 1200
#define XTOUCH_CERT_KEY_PEM_MAX 400

// The address of the access point the portal is reachable at.
#ifndef XTOUCH_AP_IP
#define XTOUCH_AP_IP "192.168.4.1"
#endif

// Generates a P-256 private key and writes the raw private scalar into
// `privateKey`, which has to hold XTOUCH_SEC1_KEY_BYTES bytes.
// Returns 0 on success and a negative mbedTLS error code otherwise.
static int xtouch_cert_generate_key(unsigned char *privateKey, size_t privateKeyLen)
{
    if (privateKey == NULL || privateKeyLen < XTOUCH_SEC1_KEY_BYTES)
    {
        return MBEDTLS_ERR_ECP_BUFFER_TOO_SMALL;
    }

    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_ecp_keypair key;

    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_ecp_keypair_init(&key);

    int ret = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy,
                                    (const unsigned char *)"xtouch provisioning", 19);

    if (ret == 0)
    {
        ret = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, &key,
                                  mbedtls_ctr_drbg_random, &drbg);
    }

    if (ret == 0)
    {
        // The exported key is the private scalar in big endian form. mbedTLS
        // writes it without leading zeroes when the scalar is short, so the
        // result is moved to the end of the buffer to keep its size.
        unsigned char raw[XTOUCH_SEC1_KEY_BYTES];
        size_t rawLen = 0;

        ret = mbedtls_ecp_write_key(&key, raw, sizeof(raw));
        rawLen = (ret == 0) ? sizeof(raw) : 0;

        if (ret == 0)
        {
            // The scalar is written right aligned, so the buffer is cleared
            // and the value is copied to its end.
            memset(privateKey, 0, XTOUCH_SEC1_KEY_BYTES);
            memcpy(privateKey + (XTOUCH_SEC1_KEY_BYTES - rawLen), raw, rawLen);
        }
    }

    mbedtls_ecp_keypair_free(&key);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);

    return ret;
}

// Builds the subject alternative name of a certificate that is only valid for
// the address of the access point.
//
//   GeneralNames ::= SEQUENCE OF GeneralName
//   GeneralName  ::= ... iPAddress [7] IMPLICIT OCTET STRING
//
// Returns the number of bytes written, or 0 when the address does not fit.
static size_t xtouch_cert_ip_san(const char *ip, unsigned char *out, size_t outLen)
{
    if (ip == NULL || out == NULL)
    {
        return 0;
    }

    // The address has to be four dotted numbers.
    unsigned char address[4];
    size_t part = 0;
    size_t value = 0;
    size_t digits = 0;

    for (const char *p = ip;; p++)
    {
        if (*p >= '0' && *p <= '9')
        {
            value = value * 10 + (size_t)(*p - '0');
            digits++;
            if (digits > 3 || value > 255)
            {
                return 0;
            }
            continue;
        }

        if (digits == 0 || part >= 4)
        {
            return 0;
        }

        address[part++] = (unsigned char)value;

        if (*p == '\0')
        {
            break;
        }

        if (*p != '.' || part == 4)
        {
            return 0;
        }

        value = 0;
        digits = 0;
    }

    if (part != 4)
    {
        return 0;
    }

    // One GeneralName: [7] with the four bytes of the address.
    size_t total = 2 + 4 + 2;

    if (outLen < total)
    {
        return 0;
    }

    size_t i = 0;
    out[i++] = 0x30; // SEQUENCE
    out[i++] = 0x06; // one entry, six bytes
    out[i++] = 0x87; // [7] iPAddress
    out[i++] = 0x04; // four bytes
    memcpy(out + i, address, 4);
    i += 4;

    return i;
}

// Builds a self-signed certificate for the given common name and writes both
// the certificate and its private key as PEM.
//
// The certificate is valid from 2020 until 2049: the device has no clock of
// its own until it reaches the network, and a certificate that starts in the
// past is accepted by every browser.
//
// Returns 0 on success and a negative mbedTLS error code otherwise.
static int xtouch_cert_self_signed(const char *commonName,
                                    const char *ip,
                                    const unsigned char *privateKey,
                                    size_t privateKeyLen,
                                    char *certPem,
                                    size_t certPemLen,
                                    char *keyPem,
                                    size_t keyPemLen)
{
    if (commonName == NULL || privateKey == NULL || certPem == NULL || keyPem == NULL)
    {
        return MBEDTLS_ERR_X509_BAD_INPUT_DATA;
    }

    // The private key in the form mbedTLS reads.
    unsigned char keyDer[128];
    size_t keyDerLen = xtouch_sec1_der(privateKey, privateKeyLen, keyDer, sizeof(keyDer));

    if (keyDerLen == 0)
    {
        return MBEDTLS_ERR_PK_KEY_INVALID_FORMAT;
    }

    size_t keyPemLenNeeded = xtouch_pem_size(XTOUCH_PEM_LABEL_EC_KEY, keyDerLen);

    if (keyPemLenNeeded == 0 || keyPemLen < keyPemLenNeeded + 1)
    {
        return MBEDTLS_ERR_ASN1_BUF_TOO_SMALL;
    }

    if (xtouch_pem_encode(XTOUCH_PEM_LABEL_EC_KEY, keyDer, keyDerLen, keyPem, keyPemLen) == 0)
    {
        return MBEDTLS_ERR_ASN1_BUF_TOO_SMALL;
    }

    // mbedTLS reads a PEM key into a key context.
    mbedtls_pk_context key;
    mbedtls_pk_init(&key);

    int ret = mbedtls_pk_parse_key(&key, (const unsigned char *)keyPem,
                                    strlen(keyPem) + 1, NULL, 0);

    if (ret != 0)
    {
        mbedtls_pk_free(&key);
        return ret;
    }

    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_x509write_cert crt;
    mbedtls_mpi serial;

    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_x509write_crt_init(&crt);
    mbedtls_mpi_init(&serial);

    ret = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy,
                                (const unsigned char *)"xtouch certificate", 17);

    // The serial number is random, so two devices never share one.
    unsigned char serialBytes[8];

    if (ret == 0)
    {
        ret = mbedtls_ctr_drbg_random(&drbg, serialBytes, sizeof(serialBytes));
    }

    if (ret == 0)
    {
        // The top bit keeps the number positive.
        serialBytes[0] |= 0x80;
        ret = mbedtls_mpi_read_binary(&serial, serialBytes, sizeof(serialBytes));
    }

    if (ret == 0)
    {
        ret = mbedtls_x509write_crt_set_serial(&crt, &serial);
    }

    if (ret == 0)
    {
        ret = mbedtls_x509write_crt_set_validity(&crt, "20200101000000", "20490101000000");
    }

    // The name of the device. The subject and the issuer are the same,
    // because the device signs its own certificate.
    char subject[128];
    int written = snprintf(subject, sizeof(subject), "CN=%s", commonName);

    if (written <= 0 || (size_t)written >= sizeof(subject))
    {
        ret = MBEDTLS_ERR_X509_BAD_INPUT_DATA;
    }

    if (ret == 0)
    {
        ret = mbedtls_x509write_crt_set_subject_name(&crt, subject);
    }

    if (ret == 0)
    {
        ret = mbedtls_x509write_crt_set_issuer_name(&crt, subject);
    }

    if (ret == 0)
    {
        mbedtls_x509write_crt_set_subject_key(&crt, &key);
        mbedtls_x509write_crt_set_issuer_key(&crt, &key);
        mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
    }

    if (ret == 0)
    {
        ret = mbedtls_x509write_crt_set_basic_constraints(&crt, 0, -1);
    }

    if (ret == 0)
    {
        ret = mbedtls_x509write_crt_set_key_usage(
            &crt, MBEDTLS_X509_KU_DIGITAL_SIGNATURE | MBEDTLS_X509_KU_KEY_ENCIPHERMENT);
    }

    // The browser checks the address it connected to against the certificate,
    // so the address of the access point has to be in it.
    if (ret == 0)
    {
        unsigned char san[32];
        size_t sanLen = xtouch_cert_ip_san((ip != NULL) ? ip : XTOUCH_AP_IP, san, sizeof(san));

        if (sanLen == 0)
        {
            ret = MBEDTLS_ERR_X509_BAD_INPUT_DATA;
        }
        else
        {
            ret = mbedtls_x509write_crt_set_extension(
                &crt, MBEDTLS_OID_SUBJECT_ALT_NAME, strlen(MBEDTLS_OID_SUBJECT_ALT_NAME),
                0, san, sanLen);
        }
    }

    unsigned char pem[XTOUCH_CERT_PEM_MAX];
    size_t pemLen = 0;

    if (ret == 0)
    {
        ret = mbedtls_x509write_crt_pem(&crt, pem, sizeof(pem),
                                        mbedtls_ctr_drbg_random, &drbg);
    }

    if (ret == 0)
    {
        pemLen = strlen((const char *)pem);

        if (pemLen + 1 > certPemLen)
        {
            ret = MBEDTLS_ERR_ASN1_BUF_TOO_SMALL;
        }
        else
        {
            memcpy(certPem, pem, pemLen + 1);
        }
    }

    mbedtls_x509write_crt_free(&crt);
    mbedtls_mpi_free(&serial);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    mbedtls_pk_free(&key);

    return ret;
}

#endif
