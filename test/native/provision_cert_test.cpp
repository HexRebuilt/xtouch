// Host test for the certificate of the provisioning portal.
//
// The portal serves a certificate the device makes itself. A certificate that
// looks right but cannot be parsed by a browser is worth nothing, so this
// test builds one, reads it back with mbedTLS and hands it to OpenSSL.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>

#include "xtouch/provision_cert.hpp"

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

// Writes a file so an external tool can look at it.
static void writeFile(const char *path, const char *content)
{
    FILE *file = fopen(path, "w");
    if (file == NULL)
    {
        return;
    }
    fwrite(content, 1, strlen(content), file);
    fclose(file);
}

// The object identifier of the common name, in the form mbedTLS keeps it:
// the content of the object identifier, without its tag and length.
static const unsigned char cnOid[] = {0x55, 0x04, 0x03};

// Flattens the name of a certificate into "CN=name,O=organisation".
static void flattenName(const mbedtls_x509_name *name, char *out, size_t outLen)
{
    out[0] = '\0';

    for (const mbedtls_x509_name *cur = name; cur != NULL; cur = cur->next)
    {
        char oid[32];
        char value[128];

        size_t oidLen = (cur->oid.len < sizeof(oid) - 1) ? cur->oid.len : sizeof(oid) - 1;
        memcpy(oid, cur->oid.p, oidLen);
        oid[oidLen] = '\0';

        size_t valueLen = (cur->val.len < sizeof(value) - 1) ? cur->val.len : sizeof(value) - 1;
        memcpy(value, cur->val.p, valueLen);
        value[valueLen] = '\0';

        size_t used = strlen(out);

        if (used + strlen(oid) + strlen(value) + 2 >= outLen)
        {
            return;
        }

        if (used > 0)
        {
            out[used++] = ',';
            out[used] = '\0';
        }

        // Only the common name is of interest here, and it has a readable
        // name. Everything else keeps its raw form.
        if (oidLen == sizeof(cnOid) && memcmp(oid, cnOid, oidLen) == 0)
        {
            strcat(out, "CN");
        }
        else
        {
            strcat(out, oid);
        }

        strcat(out, "=");
        strcat(out, value);
    }
}

static void test_key_generation(void)
{
    unsigned char first[XTOUCH_SEC1_KEY_BYTES];
    unsigned char second[XTOUCH_SEC1_KEY_BYTES];

    check(xtouch_cert_generate_key(first, sizeof(first)) == 0, "a key is generated");
    check(xtouch_cert_generate_key(second, sizeof(second)) == 0, "another key is generated");

    check(memcmp(first, second, sizeof(first)) != 0, "two keys are not the same");

    // A key is never all zeroes: that would be the value the curve forbids.
    bool allZero = true;
    for (size_t i = 0; i < sizeof(first); i++)
    {
        if (first[i] != 0)
        {
            allZero = false;
            break;
        }
    }
    check(!allZero, "the key is not zero");

    // A buffer that is too small is refused instead of being filled.
    unsigned char small[16];
    check(xtouch_cert_generate_key(small, sizeof(small)) != 0, "a buffer that is too small is refused");
}

static void test_certificate(void)
{
    unsigned char key[XTOUCH_SEC1_KEY_BYTES];
    check(xtouch_cert_generate_key(key, sizeof(key)) == 0, "a key is generated");

    char certPem[XTOUCH_CERT_PEM_MAX];
    char keyPem[XTOUCH_CERT_KEY_PEM_MAX];
    memset(certPem, 0, sizeof(certPem));
    memset(keyPem, 0, sizeof(keyPem));

    int ret = xtouch_cert_self_signed("xtouch-test", "192.168.4.1", key, sizeof(key),
                                       certPem, sizeof(certPem), keyPem, sizeof(keyPem));
    check(ret == 0, "a certificate is built");
    if (ret != 0)
    {
        printf("        mbedTLS error %d\n", ret);
        return;
    }

    check(strncmp(certPem, "-----BEGIN CERTIFICATE-----\n", 28) == 0, "the certificate is a PEM block");
    check(strstr(certPem, "-----END CERTIFICATE-----\n") != NULL, "the certificate ends with its footer");
    check(strncmp(keyPem, "-----BEGIN EC PRIVATE KEY-----\n", 30) == 0, "the key is a PEM block");
    check(strstr(keyPem, "-----END EC PRIVATE KEY-----\n") != NULL, "the key ends with its footer");

    // The certificate has to be readable again.
    mbedtls_x509_crt cert;
    mbedtls_x509_crt_init(&cert);
    check(mbedtls_x509_crt_parse(&cert, (const unsigned char *)certPem, strlen(certPem) + 1) == 0,
          "the certificate can be parsed");

    char subject[128];
    char issuer[128];
    flattenName(&cert.subject, subject, sizeof(subject));
    flattenName(&cert.issuer, issuer, sizeof(issuer));

    checkString(subject, "CN=xtouch-test", "the name of the device is in the certificate");
    checkString(issuer, "CN=xtouch-test", "the certificate is signed by itself");
    check(cert.serial.len >= 8 && cert.serial.len <= 9, "the serial number has eight bytes");
    check(cert.valid_from.year >= 2020 && cert.valid_from.year <= 2020, "the certificate starts in 2020");
    check(cert.valid_to.year >= 2049 && cert.valid_to.year <= 2049, "the certificate is valid until 2049");

    // The address of the access point has to be in the certificate, otherwise
    // a browser refuses to open the portal. mbedTLS keeps an address it does
    // not understand in its raw form, so it is read from there.
    check(cert.subject_alt_names.buf.p != NULL, "the certificate names the access point");
    check(cert.subject_alt_names.next == NULL, "the certificate names one address");
    check(cert.subject_alt_names.buf.tag == 0x87, "the name is an address");
    check(cert.subject_alt_names.buf.len == 4, "the address has four bytes");
    if (cert.subject_alt_names.buf.p != NULL && cert.subject_alt_names.buf.len == 4)
    {
        check(cert.subject_alt_names.buf.p[0] == 192 && cert.subject_alt_names.buf.p[1] == 168 &&
                  cert.subject_alt_names.buf.p[2] == 4 && cert.subject_alt_names.buf.p[3] == 1,
              "the address is the one of the access point");
    }

    // The key has to be readable again and has to belong to the certificate.
    mbedtls_pk_context parsedKey;
    mbedtls_pk_init(&parsedKey);
    check(mbedtls_pk_parse_key(&parsedKey, (const unsigned char *)keyPem, strlen(keyPem) + 1, NULL, 0) == 0,
          "the key can be parsed");
    check(mbedtls_pk_can_do(&parsedKey, MBEDTLS_PK_ECDSA), "the key can sign");

    unsigned char certPub[64];
    unsigned char keyPub[64];
    (void)certPub;
    (void)keyPub;

    check(mbedtls_pk_check_pair(&cert.pk, &parsedKey) == 0, "the key belongs to the certificate");

    mbedtls_pk_free(&parsedKey);
    mbedtls_x509_crt_free(&cert);

    // The same material is written out so OpenSSL can have its say.
    writeFile("test/native/out-cert.pem", certPem);
    writeFile("test/native/out-key.pem", keyPem);
}

static void test_certificate_errors(void)
{
    unsigned char key[XTOUCH_SEC1_KEY_BYTES];
    check(xtouch_cert_generate_key(key, sizeof(key)) == 0, "a key is generated");

    char certPem[XTOUCH_CERT_PEM_MAX];
    char keyPem[XTOUCH_CERT_KEY_PEM_MAX];

    // A certificate that does not fit is refused.
    char smallCert[64];
    check(xtouch_cert_self_signed("xtouch-test", "192.168.4.1", key, sizeof(key),
                                   smallCert, sizeof(smallCert), keyPem, sizeof(keyPem)) != 0,
          "a certificate that does not fit is refused");

    // A key that does not fit is refused.
    char smallKey[32];
    check(xtouch_cert_self_signed("xtouch-test", "192.168.4.1", key, sizeof(key),
                                   certPem, sizeof(certPem), smallKey, sizeof(smallKey)) != 0,
          "a key that does not fit is refused");

    // A name that does not fit is refused.
    char longName[300];
    memset(longName, 'x', sizeof(longName) - 1);
    longName[sizeof(longName) - 1] = '\0';
    check(xtouch_cert_self_signed(longName, "192.168.4.1", key, sizeof(key),
                                   certPem, sizeof(certPem), keyPem, sizeof(keyPem)) != 0,
          "a name that does not fit is refused");

    // An address that is not one is refused.
    check(xtouch_cert_self_signed("xtouch-test", "not-an-address", key, sizeof(key),
                                   certPem, sizeof(certPem), keyPem, sizeof(keyPem)) != 0,
          "an address that is not one is refused");
    check(xtouch_cert_self_signed("xtouch-test", "192.168.4.256", key, sizeof(key),
                                   certPem, sizeof(certPem), keyPem, sizeof(keyPem)) != 0,
          "an address with a part that is too large is refused");
    check(xtouch_cert_self_signed("xtouch-test", "192.168.4", key, sizeof(key),
                                   certPem, sizeof(certPem), keyPem, sizeof(keyPem)) != 0,
          "an address with too few parts is refused");
}

int main(void)
{
    printf("provision certificate\n");
    test_key_generation();
    test_certificate();
    test_certificate_errors();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
