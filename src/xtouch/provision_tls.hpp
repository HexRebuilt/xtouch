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

// The number that says the session is in use.
//
// A session that was never used has no number in it, so a caller that
// forgot to clear it cannot make the module read the memory of a
// certificate that is not there.
#define XTOUCH_TLS_MAGIC 0x584C5448

struct XTouchTlsSession
{
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    mbedtls_x509_crt certificate;
    mbedtls_pk_context key;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context random;
    XTouchTlsTransport transport;
    // The server side of the portal: the certificate of the device, its
    // key, the random and the settings of TLS. It is made once and kept
    // for the life of the portal.
    bool serverReady;
    // The connection of one browser: it is made when a browser comes and
    // given back when the browser is gone.
    bool connected;
    // The context of the connection is made for the first browser and
    // used again for every browser after that.
    bool contextReady;
    uint32_t magic;
};

// True when the session holds something that has to be given back.
static bool xtouch_tls_live(XTouchTlsSession *session)
{
    return (session != NULL && session->magic == XTOUCH_TLS_MAGIC);
}

// Gives the connection of the browser back. The server side of the portal
// stays, so the next browser does not have to wait for the certificate
// again.
static void xtouch_tls_disconnect(XTouchTlsSession *session);

// Frees everything the session holds.
static void xtouch_tls_end(XTouchTlsSession *session);

// Makes the context of the connection.
//
// The context holds the two pieces of 8525 bytes of the handshake. They are
// wanted in one piece each, and the memory of the chip is only in one piece
// at the start of the device: the network of the user breaks it into bits.
//
// The context is made at the start of the device, while the memory of the
// chip is still in one piece, and it is kept for as long as the portal lives.
// Every browser after that uses it again, and the room it takes is never
// given back.
//
// Returns 0 on success and a negative mbedTLS error code otherwise.
static int xtouch_tls_open(XTouchTlsSession *session)
{
    if (!xtouch_tls_live(session) || !session->serverReady)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    if (session->contextReady)
    {
        return 0;
    }

    int ret = mbedtls_ssl_setup(&session->ssl, &session->config);

    session->contextReady = (ret == 0);

    return ret;
}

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

// Prepares the server side of a session.
//
// The server side holds the certificate of the device, its key, the random
// and the settings of TLS. It is made once for the life of the portal:
// reading the key out of the memory of the chip and doing the maths of it
// is a lot of work for a small chip, and a browser that comes would have
// to wait for it every time.
//
// Returns 0 on success and a negative mbedTLS error code otherwise.
static int xtouch_tls_server(XTouchTlsSession *session,
                             const char *certPem,
                             const char *keyPem)
{
    if (session == NULL || certPem == NULL || keyPem == NULL)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    // The memory of an old session goes back to the chip before the new
    // one is made. Without this every browser would leave the memory of
    // the certificate and the key behind, and the portal would run out of
    // memory after a few visitors.
    xtouch_tls_end(session);

    memset(session, 0, sizeof(*session));
    session->magic = XTOUCH_TLS_MAGIC;

    mbedtls_ssl_init(&session->ssl);
    mbedtls_ssl_config_init(&session->config);
    mbedtls_x509_crt_init(&session->certificate);
    mbedtls_pk_init(&session->key);
    mbedtls_entropy_init(&session->entropy);
    mbedtls_ctr_drbg_init(&session->random);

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
        mbedtls_ssl_set_bio(&session->ssl, session, xtouch_tls_bio_write, xtouch_tls_bio_read, NULL);
        session->serverReady = true;
    }
    else
    {
        mbedtls_ctr_drbg_free(&session->random);
        mbedtls_entropy_free(&session->entropy);
        mbedtls_pk_free(&session->key);
        mbedtls_x509_crt_free(&session->certificate);
        mbedtls_ssl_config_free(&session->config);
        mbedtls_ssl_free(&session->ssl);
        memset(session, 0, sizeof(*session));
    }

    return ret;
}

// Starts the connection of one browser over a transport.
//
// The context of the connection was made at the start of the device, while
// the memory of the chip was still in one piece. It is reset here for the
// browser that comes: everything of the last handshake is thrown away, but
// the memory of the context stays.
//
// Returns 0 on success and a negative mbedTLS error code otherwise.
static int xtouch_tls_connect(XTouchTlsSession *session, XTouchTlsTransport transport)
{
    if (!xtouch_tls_live(session) || !session->serverReady)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    session->transport = transport;

    // The context is made the first time and used again after that.
    bool wasReady = session->contextReady;

    int ret = xtouch_tls_open(session);

    if (ret == 0 && wasReady)
    {
        // The context is reset for the new browser. Everything of the last
        // handshake is thrown away; the memory of the context stays.
        ret = mbedtls_ssl_session_reset(&session->ssl);
    }

    if (ret == 0)
    {
        mbedtls_ssl_set_bio(&session->ssl, session, xtouch_tls_bio_write, xtouch_tls_bio_read, NULL);
        session->connected = true;
    }

    return ret;
}

// Prepares a session with the certificate and the key of the device.
//
// The session and the connection are made in one go. It is what a caller
// that serves one browser wants.
//
// Returns 0 on success and a negative mbedTLS error code otherwise.
static int xtouch_tls_begin(XTouchTlsSession *session,
                             const char *certPem,
                             const char *keyPem,
                             XTouchTlsTransport transport)
{
    int ret = xtouch_tls_server(session, certPem, keyPem);

    if (ret == 0)
    {
        ret = xtouch_tls_connect(session, transport);
    }

    return ret;
}

// Performs the handshake. Returns 0 when the connection is established,
// MBEDTLS_ERR_SSL_WANT_READ or MBEDTLS_ERR_SSL_WANT_WRITE when the caller
// has to come back later and another negative number on an error.
static int xtouch_tls_handshake(XTouchTlsSession *session)
{
    if (!xtouch_tls_live(session) || !session->connected)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    return mbedtls_ssl_handshake(&session->ssl);
}

// Reads application data. Returns the number of bytes read, 0 when the
// connection is closed and a negative number on an error.
static int xtouch_tls_read(XTouchTlsSession *session, unsigned char *buffer, size_t length)
{
    if (!xtouch_tls_live(session) || !session->connected)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    return mbedtls_ssl_read(&session->ssl, buffer, length);
}

// Writes application data. Returns the number of bytes written and a
// negative number on an error.
static int xtouch_tls_write(XTouchTlsSession *session, const unsigned char *buffer, size_t length)
{
    if (!xtouch_tls_live(session) || !session->connected)
    {
        return MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
    }

    return mbedtls_ssl_write(&session->ssl, buffer, length);
}

// The name of the cipher suite that was agreed on, or an empty string.
static const char *xtouch_tls_cipher(XTouchTlsSession *session)
{
    if (!xtouch_tls_live(session) || !session->connected)
    {
        return "";
    }

    const char *name = mbedtls_ssl_get_ciphersuite(&session->ssl);

    return (name != NULL) ? name : "";
}

// The version of TLS that was agreed on, or an empty string.
static const char *xtouch_tls_version(XTouchTlsSession *session)
{
    if (!xtouch_tls_live(session) || !session->connected)
    {
        return "";
    }

    const char *name = mbedtls_ssl_get_version(&session->ssl);

    return (name != NULL) ? name : "";
}

// Gives the connection of the browser back. The server side of the portal
// stays, so the next browser does not have to wait for the certificate
// again and does not need the memory of a new handshake.
//
// The room of the connection goes back as well.
//
// The room of the connection is about twenty kilobytes, and the room of the
// chip is only big enough for one connection of TLS and the arithmetic of a
// key at the same time. The connection of the printer is worth more than the
// page of the setup: a printer that comes back has to find its two pieces of
// eight kilobytes in one piece each, and the memory of the chip is in bits
// by then.
//
// So the page of the setup gives its room back every time a browser goes
// away, and takes it again when the next browser comes. The price is a
// handshake of TLS for every visitor, and the page of the setup is said to
// be slow already because of the arithmetic of the key.
static void xtouch_tls_disconnect(XTouchTlsSession *session)
{
    if (!xtouch_tls_live(session) || !session->connected)
    {
        return;
    }

    mbedtls_ssl_close_notify(&session->ssl);

    session->connected = false;

    // The two pieces of eight kilobytes and the pieces of the handshake go
    // back to the room of the chip: the printer needs them more than the
    // page of the setup does.
    //
    // The free of the context leaves it empty, and the next browser finds it
    // ready: mbedtls_ssl_setup() makes it again, and the pieces it wants are
    // in the room of the chip.
    mbedtls_ssl_free(&session->ssl);

    session->contextReady = false;
}

// Frees everything the session holds.
static void xtouch_tls_end(XTouchTlsSession *session)
{
    if (!xtouch_tls_live(session))
    {
        return;
    }

    xtouch_tls_disconnect(session);

    mbedtls_ssl_free(&session->ssl);
    mbedtls_ssl_config_free(&session->config);
    mbedtls_x509_crt_free(&session->certificate);
    mbedtls_pk_free(&session->key);
    mbedtls_ctr_drbg_free(&session->random);
    mbedtls_entropy_free(&session->entropy);

    memset(session, 0, sizeof(*session));
}

#endif
