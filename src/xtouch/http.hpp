#ifndef _XLCD_HTTP
#define _XLCD_HTTP

// Small HTTP helper shared by the remote data sources (Bambuddy REST, the
// Bambu Cloud catalogue, the provisioning portal).

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>

#include "bambuddy_paths.hpp"
#include "certificate.h"
#include "client_lock.h"
#include "clock_of_day.h"
#include "datasource.h"
#include "heap.h"
#include "internet_client.h"
#include "secure_client.h"

// The room of the answer of a question.
//
// The answer of BambuBuddy carries the list of the filaments of the user,
// and that list is long. The room is here and not in the heap of the chip:
// the heap is full of pieces that are small, and a question that asks for a
// big piece finds nothing.
#define XTOUCH_HTTP_BODY_ROOM 4096

// How long a question waits for the room of the chip.
//
// The page of the setup wants the same room as the question, and the page
// must always come. A short wait means that a question is put off while the
// page is being served, instead of the page waiting for the question.
//
// The wait is long enough for a page to be written: the page of the setup
// goes out in pieces, and a page takes a couple of seconds. A question that
// is put off because a page was being written would say that BambuBuddy did
// not answer while the instance was answering very well.
#define XTOUCH_HTTP_LOCK_WAIT 10000

// True when the address is a secure one.
inline bool xtouch_url_is_secure(const char *url)
{
    return url != NULL && strncmp(url, "https://", 8) == 0;
}

// Asks the server for the time of the day.
//
// The clock of the chip decides whether a certificate is good, and a chip
// whose clock says the first of January of 1970 refuses every certificate of
// the world: the device would then say that the certificate of the user is
// not good, when the certificate of the user is good and the clock of the
// chip is not.
//
// The question carries nothing of the user: the connection is not checked,
// and the key of the user does not go over a connection that anybody may
// read. The answer of the server carries the time of the day in its
// headers, and the clock of the chip is set from it.
inline void xtouch_http_ask_the_time(const char *url, int timeoutMs)
{
    String &out = xtouch_internet_body();
    int status = -1;

    ConsoleInfo.println(F("[XTouch][Net] The device asks the server for the time of the day"));

    xtouch_internet_ask(url, NULL, "GET", NULL, 0, out, status, timeoutMs,
                        XTOUCH_CERTIFICATE_SLOT_NONE);

    // The connection was not checked: the question that counts is made again
    // with the certificate.
    xtouch_internet_close();
}

// Opens the connection with a thing of the internet, with the certificate of
// the policy, without asking anything.
//
// The connection is opened before the questions begin: the handshake of TLS
// wants its room from the memory of the chip, and the memory of the chip is
// in one piece only at the start of the device. See internet_client.h.
//
// The connection that is not checked is never opened here: the questions that
// follow open one themselves when the policy says so.
//
// Returns true when the connection is open.
inline bool xtouch_http_warm_up(const char *url,
                                XTouchCertificateUse use = XTOUCH_CERTIFICATE_PUBLIC,
                                int seconds = 8)
{
    if (url == NULL || url[0] == '\0')
    {
        return false;
    }

    // The room of the connection of the printer is wanted here, as it is
    // wanted for a question.
    if (!xtouch_client_lock_wait_for(XTOUCH_HTTP_LOCK_WAIT))
    {
        return false;
    }

    XTouchCertificateSlot tries[XTOUCH_CERTIFICATE_TRIES_MAX];

    int count = xtouch_certificate_tries(use, tries);

    bool open = false;

    for (int i = 0; i < count && !open; i++)
    {
        if (tries[i] == XTOUCH_CERTIFICATE_SLOT_NONE)
        {
            continue;
        }

        open = xtouch_internet_warm_up(url, tries[i], seconds);
    }

    xtouch_client_lock_give();

    return open;
}

// Makes the question of the device to the internet.
//
// The question opens a connection, asks and closes the connection again.
//
// The lock of the connection to the printer is taken while the question is
// made. The handshake of TLS wants two pieces of sixteen kilobytes in one
// piece each, and the memory of the chip does not have them twice: a
// question to the internet that is made at the same time as the handshake
// of the printer leaves one of the two without the room it needs.
//
// The connection with the printer is put on hold while the question is made.
// The room of that connection is about twenty kilobytes, and the room of the
// question is about the same: the two of them do not fit in the memory of
// the chip at the same time, and the one that comes second is told that
// there is no room for it. The connection with the printer is made again
// after the question.
//
// The certificate of the user is used when the question is for a thing of
// the user: the question is then made to the server the way the user asked
// for it. A question for a place of the internet takes every certificate
// for the right one.
//
// Returns true when the server answered with the number 200. The number of
// the answer is given back in the status, and the body of the answer in the
// out.
inline bool xtouch_http_ask(const char *url, const char *apiKey, const char *method,
                             const char *body, size_t bodyLength, String &out, int &status,
                             int timeoutMs, XTouchCertificateUse use = XTOUCH_CERTIFICATE_PUBLIC,
                             XTouchCertificateSlot slot = XTOUCH_CERTIFICATE_SLOT_NONE)
{
    if (url == NULL || url[0] == '\0')
    {
        status = -1;
        return false;
    }

    // The room of the chip is wanted for the whole question.
    //
    // The wait has a time of its own: the page of the setup wants the same
    // room, and a browser that waits for ever for a page thinks that the
    // device is broken. When the room is taken, the question is put off and
    // made again later: a question that is late is better than a page that
    // does not come.
    if (!xtouch_client_lock_wait_for(XTOUCH_HTTP_LOCK_WAIT))
    {
        status = -1;
        return false;
    }

    xtouch_heap_trace("the question to the internet starts");

    // The room of the connection of the printer is wanted here.
    //
    // The connection is put on hold before the room of the question is
    // asked for, and it is given back after the room of the question is
    // given back to the chip.
    xtouch_client_lock_hold_printer();

    // The clock of the chip first.
    //
    // The certificate of a thing is good when the time of the day of the chip
    // is inside the time that the certificate is good for, and the clock of
    // the chip says the first of January of 1970 when nobody set it. The
    // device asks the server for the time of the day before it asks the
    // server for anything else.
    //
    // The question is made when the clock of the chip is not trusted, and not
    // only when it is not there: the memory of the chip keeps the time of the
    // day, and the time that was kept may be months old. A clock of June in
    // a world of December refuses every certificate that was made in the
    // meantime.
    if (xtouch_clock_wants_the_time() && xtouch_url_is_secure(url))
    {
        xtouch_http_ask_the_time(url, timeoutMs);
    }

    bool ok = false;

    {
        // The connection of the questions to the internet.
        //
        // The connection is one and the same for all the questions, and it is
        // kept open between them: the handshake of TLS is made once and not
        // once a minute, and the room of the chip stays the same. See
        // internet_client.h for the story of the connection.
        //
        // The certificate is put on the connection by the helper: the
        // certificate of the user for the things of the user, and the
        // certificate of the house of certificates for the places of the
        // internet. The certificate of the user is not good for everybody.
        //
        // The key of the user only goes over a connection that is checked.
        //
        // The key of BambuBuddy is the key of the account of the user: it
        // must not go over a connection that anybody may read. A connection
        // that is not checked is made without the key, and the server answers
        // that it does not know the user.
        const char *key = apiKey;

        if (key != NULL && key[0] != '\0' && !xtouch_certificate_checked_slot(use, slot))
        {
            key = NULL;
        }

        ok = xtouch_internet_ask(url, key, method, body, bodyLength, out, status, timeoutMs, slot);

        if (!ok && status <= 0 && slot != XTOUCH_CERTIFICATE_SLOT_NONE)
        {
            // The thing may have refused the certificate. The device then
            // asks it without the certificate, and the page of
            // the setup says that the certificate is not used for that
            // thing.
            //
            // A certificate whose name is not the name that was asked for is
            // not a refusal: the device has already asked again with the
            // name that the certificate carries.
            //
            // A clock that does not know the time of the day is not a
            // refusal either: every certificate of the world is a
            // certificate of the future for a chip whose clock says the
            // first of January of 1970. The device does not remember that
            // the thing refused the certificate, because the thing did not
            // refuse anything.
            //
            // A clock that is old is not a refusal either: a certificate
            // that was made after the clock of the chip is a certificate of
            // the future for it. Only a clock that the network or a server
            // gave may say that a certificate was refused.
            if (xtouch_internet_refused() && xtouch_clock_is_trusted())
            {
                xtouch_certificate_note_handshake(use, slot, MBEDTLS_ERR_X509_CERT_VERIFY_FAILED);
            }
        }
    }

    xtouch_heap_trace("the question to the internet is done");

    // The room of the connection to the internet goes back to the chip.
    //
    // The connection is kept open only when the status comes from the
    // instance: that connection is asked again and again, and a handshake of
    // TLS for every question would be too slow for a small chip.
    //
    // When the status comes from somewhere else, the connection of the
    // instance is made for the question and given back after it. The room of
    // the chip is too small for the connection of the printer, the connection
    // of the instance and the connection of the browser of the page of the
    // setup at the same time, and the arithmetic of a key of four thousand
    // bits wants four kilobytes in one piece while it runs.
    if (!xtouch_datasource_uses_bambuddy_rest())
    {
        xtouch_internet_close();
    }

    // The connection with the printer is made again. It is made in the
    // background, so the question of the next one does not wait for it.
    xtouch_client_lock_resume_printer();

    // The room of the handshake is given back before the question is
    // asked again: the second try must not find the room of the first
    // one still taken.
    xtouch_client_lock_give();

    return ok;
}

// The certificates of a question, in the order they are tried.
//
// The order is the one of the policy: the certificate of the user for the
// things of the user, the certificate of the house of certificates for the
// places of the internet, and then no certificate at all. A certificate that
// the thing has already refused is not tried again.
inline int xtouch_http_certificate_tries(XTouchCertificateUse use, XTouchCertificateSlot *tries)
{
    return xtouch_certificate_tries(use, tries);
}

// The tries that a question that carries a key of the user makes.
//
// A question that carries the key of the user is not made without a
// certificate: the key of BambuBuddy is the key of the account of the user,
// and it must not go over a connection that anybody may read.
//
// The last try of the policy is the question without any certificate, and it
// is left out when the question carries a key. The server answers such a
// question with "401 Authentication required", and the page of the setup says
// that BambuBuddy does not take the key: the key was never sent, and the
// answer of the server says nothing about it. The device says the truth
// instead: it could not check the certificate, and it did not ask.
inline int xtouch_http_tries(XTouchCertificateUse use, const char *apiKey,
                             XTouchCertificateSlot *tries)
{
    int count = xtouch_http_certificate_tries(use, tries);

    if (apiKey != NULL && apiKey[0] != '\0')
    {
        while (count > 0 && tries[count - 1] == XTOUCH_CERTIFICATE_SLOT_NONE)
        {
            count--;
        }
    }

    return count;
}

// Performs a GET request and returns the body. Plain HTTP and HTTPS are both
// supported; HTTPS accepts the self-signed certificates a local server may
// present, because the device talks to servers on the user's own network.
//
// The timeout is in milliseconds. A request that is made from the task of
// the user interface holds the screen up for as long as it waits, so the
// callers that are on that task ask for less.
//
// A question that fails because the network was busy at that moment is asked
// one more time: a number below zero says that the answer never came, and
// the network of the user is full of things that come and go.
//
// When the question is for a thing of the user, the certificate of the user
// is used for the first try. The second try is made with the certificate of
// the house of certificates that everybody knows, and the last one without
// any certificate: a thing that does not take any certificate must not stop
// the device from working, and the page of the setup says that the
// certificate is not used.
inline bool xtouch_http_get(const char *url, const char *apiKey, String &out, int &status,
                            int timeoutMs = 8000, XTouchCertificateUse use = XTOUCH_CERTIFICATE_PUBLIC)
{
    if (url == NULL || url[0] == '\0')
    {
        status = -1;
        return false;
    }

    XTouchCertificateSlot tries[XTOUCH_CERTIFICATE_TRIES_MAX];
    int count = xtouch_http_tries(use, apiKey, tries);

    for (int attempt = 0; attempt < count; attempt++)
    {
        bool ok = xtouch_http_ask(url, apiKey, "GET", NULL, 0, out, status, timeoutMs, use,
                                  tries[attempt]);

        if (ok)
        {
            return true;
        }

        // The server answered, and what it said is not what the caller asked
        // for. A second question would get the same answer.
        if (status > 0)
        {
            return false;
        }
    }

    return false;
}

// Performs a POST request and returns the body.
//
// The body is a list of numbers for the commands of BambuBuddy, and the
// answer of the server says whether the command was taken.
//
// The certificates are tried in the same order as the questions that ask for
// something: the certificate of the user, the certificate of the house of
// certificates that everybody knows, and then no certificate at all.
inline bool xtouch_http_post(const char *url, const char *apiKey, const char *body,
                             String &out, int &status, int timeoutMs = 8000,
                             XTouchCertificateUse use = XTOUCH_CERTIFICATE_PUBLIC)
{
    if (url == NULL || url[0] == '\0')
    {
        status = -1;
        return false;
    }

    size_t length = body != NULL ? strlen(body) : 0;

    XTouchCertificateSlot tries[XTOUCH_CERTIFICATE_TRIES_MAX];
    int count = xtouch_http_tries(use, apiKey, tries);

    for (int attempt = 0; attempt < count; attempt++)
    {
        bool ok = xtouch_http_ask(url, apiKey, "POST", body, length, out, status, timeoutMs, use,
                                  tries[attempt]);

        if (ok)
        {
            return true;
        }

        // The server answered, and what it said is not what the caller asked
        // for. A second question would get the same answer.
        if (status > 0)
        {
            return false;
        }
    }

    return false;
}

// Asks the instance of BambuBuddy something.
//
// The instance of BambuBuddy is a thing of the user: the certificate of the
// user is used for it, and the instance is slow, so the question waits
// longer than the other questions.
inline bool xtouch_http_bambuddy_get(const char *url, const char *apiKey, String &out,
                                     int &status, int timeoutMs = XTOUCH_BAMBUDDY_TIMEOUT_MS)
{
    return xtouch_http_get(url, apiKey, out, status, timeoutMs, XTOUCH_CERTIFICATE_BAMBUDDY);
}

// Asks the instance of BambuBuddy to do something.
inline bool xtouch_http_bambuddy_post(const char *url, const char *apiKey, const char *body,
                                      String &out, int &status,
                                      int timeoutMs = XTOUCH_BAMBUDDY_TIMEOUT_MS)
{
    return xtouch_http_post(url, apiKey, body, out, status, timeoutMs, XTOUCH_CERTIFICATE_BAMBUDDY);
}

#endif
