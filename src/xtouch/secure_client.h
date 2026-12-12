#ifndef _XLCD_SECURE_CLIENT
#define _XLCD_SECURE_CLIENT

// The secure connection of the device.
//
// The device has one secure connection for everything: the room of a secure
// connection is about twenty kilobytes, and the memory of the chip does not
// have two of them.
//
// The connection is made when the program starts, before the scheduler of
// the system: the memory of the chip is in one piece there, and the room of
// the connection is taken from it. A connection that is made later asks for
// its room from a memory that is full of small pieces, and the asking
// brings the device down: the library of the chip asks for the room with a
// plain "new", and a plain "new" that cannot be satisfied stops the device
// without a word.
//
// Every use of the connection takes the lock of the connection, so that two
// questions are never in it at the same time.

#include <WiFiClientSecure.h>
#include <WiFi.h>
#include <mbedtls/debug.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/x509.h>
#include <string.h>

#include "debug.h"
#include "clock_of_day.h"
#include "tls_frag.h"

// The trace of the connections of TLS.
//
// The connections of TLS are the part of the device that breaks the most
// quietly: the library of the chip says that the handshake failed, and not
// why. The trace says what the device tried, so that the reason of a failure
// can be read instead of guessed.
#ifdef XTOUCH_DEBUG_TLS
#define XTOUCH_TLS_TRACE(...)              \
    do                                     \
    {                                      \
        ConsoleError.printf("[TRACE][TLS] " __VA_ARGS__); \
        ConsoleError.println();            \
    } while (0)
#else
#define XTOUCH_TLS_TRACE(...) \
    do                        \
    {                         \
    } while (0)
#endif

// A connection of TLS whose room is put back in order when it is closed.
//
// The core of the chip empties the room of a connection that was closed: the
// socket of it becomes the number zero, and a later close of the connection
// closes the standard input of the program. The room is made ready again
// here, every time the connection is closed, so that the next use of it finds
// a connection that the core understands.
//
// The room of a connection of TLS is about five kilobytes, and the memory of
// the chip does not have many of them: the connection of the printer is made
// once, when the program starts, and the questions to the internet make a
// connection of their own while the printer is put on hold.
//
// The connection also knows the name that the certificate of the thing must
// have. The core of the chip asks the certificate of the thing for the
// address of the thing, and a certificate that does not have the address in
// it is refused, even when the certificate is good and is signed by the
// certificate that the user gave to the device.
//
// The certificate of a printer carries the serial of the printer in it and
// not the address of the network. The name is therefore learned from the
// certificate itself when the address does not fit: the thing is asked
// without checking the certificate (only a name is taken from the answer)
// and then it is asked again with the certificate of the user and the name
// that the certificate carries. The certificate is always checked in the
// question that counts.
class XtouchSecureClient : public WiFiClientSecure
{
public:
    using WiFiClientSecure::connect;

    // The name that the certificate of the thing must have.
    //
    // The name is a first try: the name of the certificate of the thing is
    // better than any name that the device can guess. A thing whose
    // certificate carries another name is not refused for that: the name is
    // learned from the certificate itself.
    void setVerifyName(const char *name)
    {
        if (name == NULL)
        {
            xtouchVerifyName[0] = '\0';
            return;
        }

        strncpy(xtouchVerifyName, name, sizeof(xtouchVerifyName) - 1);
        xtouchVerifyName[sizeof(xtouchVerifyName) - 1] = '\0';
    }

    // Asks the other side to cut the pieces of the records in smaller ones.
    //
    // The report of a printer is one piece of about nine kilobytes, and the
    // room of the chip for one piece of TLS is eight: the ask is the way
    // out, and only the connection of the printer asks for it. See
    // tls_frag.h for the story of the ask.
    void setSmallPieces(bool on)
    {
        xtouchSmallPieces = on;

        if (sslclient != NULL)
        {
            xtouch_tls_ask_small_pieces(&sslclient->ssl_conf, on ? 1 : 0);

            XTOUCH_TLS_TRACE("the room %p asks for the small pieces: %d",
                              (void *)&sslclient->ssl_conf, (int)on);
        }
    }

    // Makes the connection.
    //
    // The address of the thing and the name that its certificate must have
    // are two different things: the address is where the thing is, and the
    // name is what its certificate says. The core of the chip uses one string
    // for the two, and the certificate of a printer is refused for an
    // address that is not in it. The two are kept apart here.
    //
    // The name of the certificate of the thing is asked for *before* the
    // certificate of the user is put on the connection. The order matters:
    // a thing that is asked with a name that is not its own refuses the
    // connection in the middle of the handshake of TLS, and some things do
    // not serve the next connection for a long time after that. The name is
    // therefore learned from a question that cannot fail - the question is
    // made without the certificate of the user, and only the name is taken
    // from the answer - and the certificate of the user is put on the
    // connection that counts.
    int connect(const char *host, uint16_t port) override
    {
        xtouchRefused = false;
        xtouchRoomOk = false;

        XTOUCH_TLS_TRACE("the connection to %s:%d is asked for", host, (int)port);

#ifdef XTOUCH_DEBUG_TLS
        if (sslclient != NULL)
        {
            XTOUCH_TLS_TRACE("before the question: socket %d, connected %d, state %d, conf %d, door %d",
                              (int)sslclient->socket, (int)_connected,
                              (int)sslclient->ssl_ctx.state,
                              sslclient->ssl_ctx.conf != NULL ? 1 : 0,
                              sslclient->ssl_ctx.f_recv != NULL ? 1 : 0);
        }
#endif

        // The certificate of the user is on the connection: the name of the
        // certificate of the thing matters, and the name is learned when it
        // is not known yet.
        //
        // The name is only learned when the caller knows a name that is not
        // the address of the thing: a server of the internet has the address
        // of the server in its certificate, and a question that cannot fail
        // is a waste of the memory of the chip.
        if (_CA_cert != NULL && xtouchVerifyName[0] != '\0' && xtouchLearnedName[0] == '\0')
        {
            learnName(host, port);
        }

        // The name that the certificate of the thing must have.
        //
        // The name that was learned the last time is the best one: the thing
        // has already said what it is called. The name that the user gave
        // (the serial of the printer) is the second best.
        const char *name = xtouchLearnedName[0] != '\0' ? xtouchLearnedName : xtouchVerifyName;

        if (name[0] != '\0')
        {
            if (connectNamed(host, port, name))
            {
                xtouchRoomOk = true;
                listenToTheRoom();
                sayTheRoom(host, port);

                return 1;
            }
        }
        else
        {
            // The connection is made the way the core of the chip does it:
            // the certificate is asked for the name of the address.
            if (WiFiClientSecure::connect(host, port))
            {
                xtouchRoomOk = true;
                listenToTheRoom();
                sayTheRoom(host, port);

                return 1;
            }
        }

        // Only a certificate that could not be trusted is worth another
        // question. A thing that is not there at all says nothing about the
        // name of its certificate.
        char reason[128] = "";
        int firstError = lastError(reason, sizeof(reason));

        XTOUCH_TLS_TRACE("the connection to %s:%d did not open: %d", host, (int)port, firstError);

        if (firstError != MBEDTLS_ERR_X509_CERT_VERIFY_FAILED)
        {
            return 0;
        }

        // The name is only asked for when the certificate of the user is on
        // the connection: without it the name of the certificate is of no
        // matter, and the question would be a waste of the memory of the
        // chip.
        if (_CA_cert == NULL)
        {
            return 0;
        }

        // The certificate was refused. Was it refused for its name, or for
        // the certificate that signed it?
        //
        // A certificate whose name is not the name that was asked for is good
        // and only says the wrong thing: the name is asked for again, and
        // the connection is made again with it. A certificate that is not
        // good for the thing is a refusal, and the caller has to know it.
        if (xtouchNameIsWrong && xtouchLearnedName[0] == '\0')
        {
            // The name was not learned before: it is asked for now.
            if (!learnName(host, port))
            {
                // The thing did not say what it is called. The first answer is
                // the one that counts: the caller has to know that the
                // certificate was refused.
                _lastError = firstError;

                xtouchRefused = true;

                return 0;
            }

            if (connectNamed(host, port, xtouchLearnedName))
            {
                return 1;
            }
        }

        // The name is known and the certificate is still refused: the
        // certificate of the user is not for this thing.
        xtouchRefused = true;

        return 0;
    }

    // True when the last question was refused because of the certificate of
    // the thing.
    //
    // A certificate whose name is not the name that was asked for is not a
    // refusal: the certificate is good, and the device asks again with the
    // name that it carries. The caller must not give up on the certificate
    // of the user because of a name.
    bool certificateRefused() const
    {
        return xtouchRefused;
    }

    // The number of bytes that are ready to be read.
    //
    // The trace says when the room of the connection is not ready: a room
    // without a door cannot read anything, and the library of the chip says
    // only that the parameters are bad.
    //
    // A negative answer means that the room is broken: the core of the chip
    // empties it and closes the socket when the reading fails. Nothing may
    // be written into a room that is broken: the library of TLS walks an
    // empty room as if it were full, and the device stops with a panic that
    // says nothing about the reason. The room is therefore marked as broken
    // here, and the write below refuses to go into it.
    int available() override
    {
#ifdef XTOUCH_DEBUG_TLS
        if (sslclient != NULL && _connected &&
            (sslclient->ssl_ctx.conf == NULL || sslclient->ssl_ctx.f_recv == NULL ||
             sslclient->ssl_ctx.state != MBEDTLS_SSL_HANDSHAKE_OVER))
        {
            XTOUCH_TLS_TRACE("the room is not ready: socket %d, state %d, conf %d, door %d",
                              (int)sslclient->socket, (int)sslclient->ssl_ctx.state,
                              sslclient->ssl_ctx.conf != NULL ? 1 : 0,
                              sslclient->ssl_ctx.f_recv != NULL ? 1 : 0);
        }
#endif
        int ready = WiFiClientSecure::available();

        if (ready < 0)
        {
            // The room is broken: the core of the chip has emptied it.
            xtouchRoomOk = false;

            XTOUCH_TLS_TRACE("the room of the connection is broken: %d", ready);
        }

        return ready;
    }

    // Writes to the connection.
    //
    // The core of the chip asks the room of the connection to write even
    // when the room is not ready any more: a room that has been emptied by a
    // failed reading is walked as if it were full, and the device stops with
    // a panic that says nothing about the reason.
    //
    // The write is therefore refused when the room is not ready. The caller
    // is told that nothing went out, and it makes the connection again.
    size_t write(const uint8_t *buffer, size_t size) override
    {
        if (!roomIsReady())
        {
            XTOUCH_TLS_TRACE("the write of %d bytes is refused: the room is not ready", (int)size);

            return 0;
        }

        size_t written = WiFiClientSecure::write(buffer, size);

        if (written == 0 && size > 0)
        {
            // The room gave nothing back: it is broken now.
            xtouchRoomOk = false;

            XTOUCH_TLS_TRACE("the write of %d bytes did not go out", (int)size);
        }

        return written;
    }

    void stop() override
    {
        // Before the room is emptied: the reason of the failure is read
        // here. The room of the connection is empty after this, and the
        // reason is gone with it.
        rememberWhy();

        // The room is not ready any more: nothing may be written into it
        // until the next connection.
        xtouchRoomOk = false;

#ifdef XTOUCH_DEBUG_TLS
        if (sslclient != NULL)
        {
            XTOUCH_TLS_TRACE("the connection is closed: socket %d, connected %d, state %d, conf %d, door %d",
                              (int)sslclient->socket, (int)_connected,
                              (int)sslclient->ssl_ctx.state,
                              sslclient->ssl_ctx.conf != NULL ? 1 : 0,
                              sslclient->ssl_ctx.f_recv != NULL ? 1 : 0);
        }
#endif

        WiFiClientSecure::stop();

        if (sslclient == NULL)
        {
            return;
        }

        // The times of the connection are kept: the core of the chip gives
        // them back after every close, and the room itself is made ready
        // again.
        unsigned long handshakeTimeout = sslclient->handshake_timeout;
        unsigned long socketTimeout = sslclient->socket_timeout;

        ssl_init(sslclient);

        sslclient->socket = -1;
        sslclient->handshake_timeout = handshakeTimeout;
        sslclient->socket_timeout = socketTimeout;
    }

private:
    // How long the question for the name of the certificate waits.
    //
    // The name is a word and not a proof: a thing that does not answer must
    // not hold the device up for a minute and a half.
    static const unsigned int NAME_PROBE_SECONDS = 5;

    // True when the room of the connection can be written into.
    //
    // The room is ready when the handshake is over and nothing has broken
    // it since. A room that is broken is walked by the library of TLS as if
    // it were full, and the device stops with a panic that says nothing
    // about the reason.
    bool roomIsReady() const
    {
        if (!xtouchRoomOk || sslclient == NULL)
        {
            return false;
        }

        if (sslclient->ssl_ctx.state != MBEDTLS_SSL_HANDSHAKE_OVER)
        {
            return false;
        }

        if (sslclient->ssl_ctx.conf == NULL || sslclient->ssl_ctx.transform_out == NULL)
        {
            return false;
        }

        return true;
    }

    // The ears of the room of the connection.
    //
    // The library of the secure side says that a record is not good and not
    // which part of it is not good: the only thing it says more is the
    // trace of its own messages. The trace is asked for here, after the
    // handshake, so that the reason of a refused record can be read
    // instead of guessed.
    //
    // The messages are big and they slow the reading down, so the trace is
    // asked for only when the build of the device asks for it.
    static void debugCallback(void *context, int level, const char *file, int line, const char *text)
    {
        ConsoleError.printf("[TRACE][TLS] mbedtls %s:%d %s\n",
                            file != NULL ? file : "?", line, text != NULL ? text : "");

        // The number of the record that is being read is said with the
        // refusal of the proof of the record.
        //
        // The proof of a record carries the number of the record: if the
        // two sides do not count the records in the same way, the proof
        // does not match and the record is refused. The number is here
        // while the room is still whole: the core of the chip empties the
        // room as soon as the reading fails.
        if (context != NULL && text != NULL && strstr(text, "auth_decrypt") != NULL)
        {
            mbedtls_ssl_context *room = (mbedtls_ssl_context *)context;

            if (room->in_ctr != NULL)
            {
                ConsoleError.printf("[TRACE][TLS] the counter of the records that come in: "
                                    "%02x%02x%02x%02x%02x%02x%02x%02x\n",
                                    room->in_ctr[0], room->in_ctr[1],
                                    room->in_ctr[2], room->in_ctr[3],
                                    room->in_ctr[4], room->in_ctr[5],
                                    room->in_ctr[6], room->in_ctr[7]);
            }
        }
    }

    void listenToTheRoom()
    {
#ifdef XTOUCH_DEBUG_TLS
        if (sslclient == NULL)
        {
            return;
        }

        // The room of the connection is a pointer to the room of the
        // library: the ears can be put on it after the handshake, and the
        // messages of the reading are said from there on.
        mbedtls_ssl_conf_dbg(&sslclient->ssl_conf, debugCallback, &sslclient->ssl_ctx);
        mbedtls_debug_set_threshold(4);
#endif
    }

    // Says what the room of the connection is.
    //
    // The library of the chip says that the handshake failed and not what
    // was agreed. The cipher and the size of the pieces are the two things
    // that tell a broken connection from a broken reading, so they are said
    // here, where they can be read.
    void sayTheRoom(const char *host, uint16_t port)    {
        if (sslclient == NULL)
        {
            return;
        }

        XTOUCH_TLS_TRACE("the room to %s:%d is open: %s, %s, the pieces of %u in and %u out",
                          host, (int)port,
                          mbedtls_ssl_get_version(&sslclient->ssl_ctx),
                          mbedtls_ssl_get_ciphersuite(&sslclient->ssl_ctx),
                          (unsigned)mbedtls_ssl_get_input_max_frag_len(&sslclient->ssl_ctx),
                          (unsigned)mbedtls_ssl_get_output_max_frag_len(&sslclient->ssl_ctx));
    }

    // Remembers why the connection was closed.
    //
    // The library of the chip says that the certificate of the thing was not
    // good, but not what was wrong with it. The answer of the library is
    // kept in the room of the connection, and the room is emptied when the
    // connection is closed: the answer is read here, before the room goes.
    //
    // The answer that the device is interested in is the one that says that
    // the name of the certificate is not the name that was asked for: the
    // certificate is good, and only the name is wrong. The name can then be
    // learned from the certificate itself.
    void rememberWhy()
    {
        xtouchNameIsWrong = false;

        if (sslclient == NULL || sslclient->ssl_ctx.session_negotiate == NULL)
        {
            return;
        }

        uint32_t why = sslclient->ssl_ctx.session_negotiate->verify_result;

        XTOUCH_TLS_TRACE("the certificate of the thing was refused with the flags %u",
                          (unsigned)why);

        if (why == MBEDTLS_X509_BADCERT_CN_MISMATCH)
        {
            xtouchNameIsWrong = true;
        }
    }

    // Makes the connection, asking the certificate of the thing for a name.
    //
    // The name is what the certificate must say. The core of the chip asks
    // for the address of the thing, and that is wrong for a printer.
    int connectNamed(const char *host, uint16_t port, const char *name)
    {
        IPAddress address;

        if (!WiFi.hostByName(host, address))
        {
            return 0;
        }

        return connect(address, port, name, _CA_cert, _cert, _private_key);
    }

    // Asks the thing what it is called.
    //
    // The question is made without the certificate of the user, and only the
    // name of the thing is taken from the answer. The certificate itself is
    // asked again, with the certificate of the user, right after: the name
    // is a word and not a proof.
    //
    // The room of a connection of TLS is made ready again before the question:
    // the question needs a socket of its own, and the room of a connection
    // that has failed is not one.
    bool learnName(const char *host, uint16_t port)
    {
        // The certificate of the user is put back on the connection after the
        // question, so it is remembered here.
        const char *ca = _CA_cert;

        // The times of the connection are kept: the question for the name is
        // short, and the connection of the printer is not. The core of the
        // chip waits two minutes and a half for a handshake that does not
        // come, and the task of the printer must not be held up for that.
        unsigned long handshakeBefore = sslclient != NULL ? sslclient->handshake_timeout : 0;
        uint32_t timeoutBefore = _timeout;

        stop();

        setInsecure();

        setHandshakeTimeout(NAME_PROBE_SECONDS);
        setTimeout(NAME_PROBE_SECONDS);

        XTOUCH_TLS_TRACE("the name of %s:%d is asked for", host, (int)port);

        bool opened = WiFiClientSecure::connect(host, port) != 0;

        xtouchLearnedName[0] = '\0';

        if (opened)
        {
            const mbedtls_x509_crt *certificate = getPeerCertificate();

            readName(certificate);

            // The clock of the chip decides whether a certificate is good.
            //
            // The question for the name is made without checking the
            // certificate, and the dates of the certificate are the only
            // proof of the time of the day that the thing can give. The
            // clock is set only when it is not set already: the time of the
            // day of the network is better than the time of the day of a
            // certificate, and the time of the day of an answer is better
            // than both.
            if (certificate != NULL && !xtouch_clock_is_known())
            {
                xtouch_clock_learn_certificate(certificate->valid_from.year,
                                              certificate->valid_from.mon,
                                              certificate->valid_from.day,
                                              certificate->valid_to.year,
                                              certificate->valid_to.mon,
                                              certificate->valid_to.day);
            }
        }

        stop();

        // The times of the connection are given back: the question for the
        // name is short, and the connection of the printer is not.
        if (sslclient != NULL)
        {
            sslclient->handshake_timeout = handshakeBefore;
        }

        _timeout = timeoutBefore;

        if (ca != NULL)
        {
            setCACert(ca);
        }

        XTOUCH_TLS_TRACE("the name of %s:%d is \"%s\"", host, (int)port, xtouchLearnedName);

        return xtouchLearnedName[0] != '\0';
    }

    // Reads the name that a certificate carries.
    //
    // The name is what the certificate must say. The library of the chip
    // looks at the names of the domain of the certificate when it has them,
    // and at the common name when it does not: the name that is learned is
    // therefore a name of the domain when the certificate has one, and the
    // common name when it does not.
    void readName(const mbedtls_x509_crt *certificate)
    {
        // The number of the common name: 2.5.4.3.
        static const unsigned char commonName[] = { 0x55, 0x04, 0x03 };

        // The kind of the other names: the name of a domain is the second.
        const unsigned char domainName = 2;

        if (certificate == NULL)
        {
            return;
        }

        // The common name of the certificate.
        for (const mbedtls_x509_name *name = &certificate->subject; name != NULL; name = name->next)
        {
            if (name->oid.len != sizeof(commonName) ||
                memcmp(name->oid.p, commonName, sizeof(commonName)) != 0)
            {
                continue;
            }

            copyName(name->val.p, name->val.len, xtouchLearnedName);

            break;
        }

        // The names of the domain.
        //
        // The common name is kept when the certificate has it among its
        // names of the domain: that is the name that the certificate is
        // about. A certificate whose common name is not among them is about
        // another name, and that other name is the one that is learned.
        bool learnedAmongDomains = false;
        char other[sizeof(xtouchLearnedName)] = "";
        bool haveOther = false;

        for (const mbedtls_x509_sequence *alt = &certificate->subject_alt_names; alt != NULL;
             alt = alt->next)
        {
            unsigned char kind = (unsigned char)(alt->buf.tag & 0x1F);

            if (kind != domainName)
            {
                continue;
            }

            if (xtouchLearnedName[0] != '\0' &&
                alt->buf.len == strlen(xtouchLearnedName) &&
                memcmp(alt->buf.p, xtouchLearnedName, alt->buf.len) == 0)
            {
                learnedAmongDomains = true;
                break;
            }

            bool isLocalhost = (alt->buf.len == 9 && memcmp(alt->buf.p, "localhost", 9) == 0);

            if (!haveOther && !isLocalhost)
            {
                copyName(alt->buf.p, alt->buf.len, other);

                haveOther = true;
            }
        }

        if (!learnedAmongDomains && haveOther)
        {
            strncpy(xtouchLearnedName, other, sizeof(xtouchLearnedName) - 1);
            xtouchLearnedName[sizeof(xtouchLearnedName) - 1] = '\0';
        }
    }

    // Puts a name in the place of the name that was learned.
    void copyName(const unsigned char *text, size_t length, char *out)
    {
        if (text == NULL || out == NULL)
        {
            return;
        }

        if (length >= sizeof(xtouchLearnedName))
        {
            length = sizeof(xtouchLearnedName) - 1;
        }

        memcpy(out, text, length);
        out[length] = '\0';
    }

    // The name that the certificate of the thing must have.
    char xtouchVerifyName[64] = "";

    // The name that the certificate of the thing carried the last time.
    char xtouchLearnedName[64] = "";

    // True when the last failure was only the name of the certificate.
    bool xtouchNameIsWrong = false;

    // True when the last question was refused because of the certificate of
    // the thing.
    bool xtouchRefused = false;

    // True when the connection asks the other side to cut the pieces of the
    // records in smaller ones.
    bool xtouchSmallPieces = false;

    // True when the room of the connection can be written into.
    bool xtouchRoomOk = false;
};

extern XtouchSecureClient xtouch_wiFiClientSecure;

#endif
