#ifndef _XLCD_PROVISION_TLS
#define _XLCD_PROVISION_TLS

// The TLS session of the provisioning portal.
//
// The portal speaks HTTPS, so the traffic between the browser and the device
// is encrypted. The session works over a transport that the caller provides,
// which keeps the module free of the network stack of the device and lets
// the host test run a real handshake against OpenSSL.
//
// The module only uses mbedTLS and the standard library.

#include <stddef.h>
#include <string.h>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

// The transport a session reads from and writes to.
struct XTouchTlsTransport
{
    // Reads up to `length` bytes.
    //
    // Returns the number of bytes read, 0 when the peer closed the
    // connection, MBEDTLS_ERR_SSL_WANT_READ when there is nothing to read
    // right now and another negative number on an error.
    int (*read)(void *context, unsigned char *buffer, size_t length);

    // Writes up to `length` bytes. Returns the number of bytes written,
    // MBEDTLS_ERR_SSL_WANT_WRITE when the transport cannot take them right
    // now and another negative number on an error.
    int (*write)(void *context, const unsigned char *buffer, size_t length);

    // The context the two functions above receive.
    void *context;
};

struct XTouchTlsSession
{
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    mbedtls_x509_crt certificate;
    mbedtls_pk_context key;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context random;
    XTouchTlsTransport transport;
    bool ready;
};

static int xtouch_tls_bio_read(void *context, unsigned char *buffer, size_t length)
{
    XTouchTlsSession *session = (XTouchTlsSession *)context;

    if (session->transport.read == NULL)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    return session->transport.read(session->transport.context, buffer, length);
}

static int xtouch_tls_bio_write(void *context, const unsigned char *buffer, size_t length)
{
    XTouchTlsSession *session = (XTouchTlsSession *)context;

    if (session->transport.write == NULL)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    return session->transport.write(session->transport.context, buffer, length);
}

// Prepares a session with the certificate and the key of the device.
// Returns 0 on success and a negative mbedTLS error code otherwise.
static int xtouch_tls_begin(XTouchTlsSession *session,
                             const char *certPem,
                             const char *keyPem,
                             XTouchTlsTransport transport)
{
    if (session == NULL || certPem == NULL || keyPem == NULL)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    memset(session, 0, sizeof(*session));

    mbedtls_ssl_init(&session->ssl);
    mbedtls_ssl_config_init(&session->config);
    mbedtls_x509_crt_init(&session->certificate);
    mbedtls_pk_init(&session->key);
    mbedtls_entropy_init(&session->entropy);
    mbedtls_ctr_drbg_init(&session->random);

    session->transport = transport;

    int ret = mbedtls_ctr_drbg_seed(&session->random, mbedtls_entropy_func, &session->entropy,
                                    (const unsigned char *)"xtouch portal", 12);

    if (ret == 0)
    {
        ret = mbedtls_x509_crt_parse(&session->certificate, (const unsigned char *)certPem,
                                     strlen(certPem) + 1);
    }

    if (ret == 0)
    {
        ret = mbedtls_pk_parse_key(&session->key, (const unsigned char *)keyPem,
                                   strlen(keyPem) + 1, NULL, 0);
    }

    if (ret == 0)
    {
        ret = mbedtls_ssl_config_defaults(&session->config, MBEDTLS_SSL_IS_SERVER,
                                          MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    }

    if (ret == 0)
    {
        ret = mbedtls_ssl_conf_own_cert(&session->config, &session->certificate, &session->key);
    }

    if (ret == 0)
    {
        mbedtls_ssl_conf_rng(&session->config, mbedtls_ctr_drbg_random, &session->random);
        mbedtls_ssl_conf_authmode(&session->config, MBEDTLS_SSL_VERIFY_NONE);

        // A browser of today only speaks TLS 1.2, and the portal has no
        // reason to offer anything older.
        mbedtls_ssl_conf_min_version(&session->config, MBEDTLS_SSL_MAJOR_VERSION_3,
                                      MBEDTLS_SSL_MINOR_VERSION_3);
    }

    if (ret == 0)
    {
        ret = mbedtls_ssl_setup(&session->ssl, &session->config);
    }

    if (ret == 0)
    {
        mbedtls_ssl_set_bio(&session->ssl, session, xtouch_tls_bio_write, xtouch_tls_bio_read, NULL);
        session->ready = true;
    }
    else
    {
        mbedtls_ctr_drbg_free(&session->random);
        mbedtls_entropy_free(&session->entropy);
        mbedtls_pk_free(&session->key);
        mbedtls_x509_crt_free(&session->certificate);
        mbedtls_ssl_config_free(&session->config);
        mbedtls_ssl_free(&session->ssl);
    }

    return ret;
}

// Performs the handshake. Returns 0 when the connection is established,
// MBEDTLS_ERR_SSL_WANT_READ or MBEDTLS_ERR_SSL_WANT_WRITE when the caller
// has to come back later and another negative number on an error.
static int xtouch_tls_handshake(XTouchTlsSession *session)
{
    if (session == NULL || !session->ready)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    return mbedtls_ssl_handshake(&session->ssl);
}

// Reads application data. Returns the number of bytes read, 0 when the
// connection is closed and a negative number on an error.
static int xtouch_tls_read(XTouchTlsSession *session, unsigned char *buffer, size_t length)
{
    if (session == NULL || !session->ready)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    return mbedtls_ssl_read(&session->ssl, buffer, length);
}

// Writes application data. Returns the number of bytes written and a
// negative number on an error.
static int xtouch_tls_write(XTouchTlsSession *session, const unsigned char *buffer, size_t length)
{
    if (session == NULL || !session->ready)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    return mbedtls_ssl_write(&session->ssl, buffer, length);
}

// The name of the cipher suite that was agreed on, or an empty string.
static const char *xtouch_tls_cipher(XTouchTlsSession *session)
{
    if (session == NULL || !session->ready)
    {
        return "";
    }

    const char *name = mbedtls_ssl_get_ciphersuite(&session->ssl);

    return (name != NULL) ? name : "";
}

// The version of TLS that was agreed on, or an empty string.
static const char *xtouch_tls_version(XTouchTlsSession *session)
{
    if (session == NULL || !session->ready)
    {
        return "";
    }

    const char *name = mbedtls_ssl_get_version(&session->ssl);

    return (name != NULL) ? name : "";
}

// Frees everything the session holds.
static void xtouch_tls_end(XTouchTlsSession *session)
{
    if (session == NULL)
    {
        return;
    }

    if (session->ready)
    {
        mbedtls_ssl_close_notify(&session->ssl);
    }

    mbedtls_ssl_free(&session->ssl);
    mbedtls_ssl_config_free(&session->config);
    mbedtls_x509_crt_free(&session->certificate);
    mbedtls_pk_free(&session->key);
    mbedtls_ctr_drbg_free(&session->random);
    mbedtls_entropy_free(&session->entropy);

    memset(session, 0, sizeof(*session));
}

#endif
