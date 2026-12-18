// The testing of the sections of the page of the setup.
//
// Every section of the page can be tried on its own: the user asks the
// device to look at what he has written in that section, and the device says
// what it found. The user does not have to store the settings and wait for
// the device to fall over to know that something is not right.
//
// The test is made in the background: the server of BambuBuddy takes twenty
// seconds and more to answer, and the page of the setup must not be stuck
// while it waits.
//
// Nothing of the tests says anything to the printer. The tests open
// connections and read, and that is all: a printer that is printing must not
// be disturbed by a page of the setup.
//
// The words of the result are short. The page of the setup is read by a
// person in a hurry, and a line that says everything says nothing.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bambuddy_paths.hpp"
#include "certificate.h"
#include "checks.h"
#include "checks_json.hpp"
#include "client_lock.h"
#include "datasource.h"
#include "debug.h"
#include "http.hpp"
#include "mqtt_state.h"
#include "paths.h"
#include "printer_identity.h"
#include "printers_list.hpp"
#include "secure_client.h"
#include "types.h"

// The job of a test.
//
// The job lives in the memory of the chip and not in the memory that is
// always there: the memory that is always there has no room to spare.
struct XTouchCheckJob
{
    char section[16];
    XTouchFormFields fields;

    bool ok;
    int lineCount;
    char lines[XTOUCH_CHECK_LINES_MAX][XTOUCH_CHECK_LINE_MAX];
};

// The job that is running, or that has run.
//
// The pointer is the only thing that is always there: the job itself comes
// and goes with the test.
static XTouchCheckJob *xtouchCheckJob = NULL;

// The state of the test.
static volatile int xtouchCheckState = XTOUCH_CHECK_IDLE;

// True while a test is running.
//
// The flag is set before the task of the test is made and is given back at
// the very end of it. A task that says that it is done and only then gives
// the flag back leaves a window in which a new test can be started while the
// old task is still writing its result: the job of the old test is thrown
// away, and the old task writes into memory that is not there any more.
static volatile bool xtouchCheckBusy = false;

// Why the last test did not start.
//
// The page of the setup asks for the result of the test of its own section.
// When the test did not start, the page has to be told that it did not start:
// a page that waits for an answer that will never come is a page that looks
// broken.
static char xtouchCheckProblem[XTOUCH_CHECK_LINE_MAX] = "";

// The section the problem belongs to.
//
// The problem is kept with the name of its section, so that the answer of the
// section that could not be tried is the answer of that section, and not the
// answer of the test that is running.
static char xtouchCheckProblemSection[16] = "";

// The stack of the task.
//
// The test asks the network of the user, and the network of the user needs
// room to answer in.
#define XTOUCH_CHECK_STACK 8192

// How long a connection waits for an answer.
#define XTOUCH_CHECK_CONNECT_MS 4000

// ---------------------------------------------------------------------------
// the words of the result

// Adds a line to the result.
//
// A line that says a problem makes the whole test a failure: the user has to
// know that something is not right.
static void xtouch_check_add(XTouchCheckJob *job, bool good, const char *text)
{
    if (job == NULL || text == NULL)
    {
        return;
    }

    if (job->lineCount < XTOUCH_CHECK_LINES_MAX)
    {
        strncpy(job->lines[job->lineCount], text, XTOUCH_CHECK_LINE_MAX - 1);
        job->lines[job->lineCount][XTOUCH_CHECK_LINE_MAX - 1] = '\0';
        job->lineCount++;
    }

    if (!good)
    {
        job->ok = false;
    }
}

// ---------------------------------------------------------------------------
// the helpers of the tests

// The address of the device on the network of the user.
static void xtouch_check_address(char *out, size_t outLen)
{
    IPAddress ip = WiFi.localIP();

    if (ip == IPAddress(0, 0, 0, 0))
    {
        out[0] = '\0';
        return;
    }

    snprintf(out, outLen, "%s", ip.toString().c_str());
}

// Asks a door of the network of the user whether it is open.
//
// The question opens a connection and closes it again. Nothing is said to the
// door: a printer that is printing must not be disturbed.
static bool xtouch_check_port(const char *host, uint16_t port)
{
    if (host == NULL || host[0] == '\0')
    {
        return false;
    }

    WiFiClient client;
    client.setTimeout(XTOUCH_CHECK_CONNECT_MS);

    bool opened = client.connect(host, port);

    if (opened)
    {
        client.stop();
    }

    return opened;
}

// What came of a question of TLS.
//
// The answers are kept apart, because the page of the setup has to say the
// truth: a thing that refused the certificate and a thing that was not there
// at all are two different things.
enum XTouchCheckTls
{
    // The door was opened.
    XTOUCH_CHECK_TLS_OK = 0,

    // The door was not opened because the certificate was not good for the
    // thing.
    XTOUCH_CHECK_TLS_REFUSED = 1,

    // The door was not opened for any other reason: the thing is not there,
    // or the memory of the chip was not enough for the question.
    XTOUCH_CHECK_TLS_ABSENT = 2,

    // The door was not opened because the memory of the chip was not enough
    // for the question.
    XTOUCH_CHECK_TLS_NO_MEMORY = 3,
};

// Asks a thing whether it takes a certificate.
//
// The question is the handshake of TLS and nothing else: the door is opened
// and closed again, and no word of the thing is asked for.
//
// The question has a connection of its own: the connection of the printer is
// not touched by a test of the page of the setup. The lock of the connection
// keeps the questions out of each other, because the room of a connection of
// TLS is wanted by one thing at a time.
//
// The certificates are tried in the order of the policy, and the certificate
// that opened the door is given back: the caller has to say which
// certificate the thing took, and not only that the door opened.
//
// The name is the name that the certificate of the thing must have: the
// serial of the printer for a printer, and nothing for a server of the
// internet, whose certificate has the name of the server in it.
static XTouchCheckTls xtouch_check_tls(const char *host, uint16_t port, XTouchCertificateUse use,
                                        const char *name = NULL,
                                        XTouchCertificateSlot *slotOut = NULL)
{
    if (host == NULL || host[0] == '\0')
    {
        return XTOUCH_CHECK_TLS_ABSENT;
    }

    xtouch_client_lock_wait();

    XTouchCertificateSlot slots[XTOUCH_CERTIFICATE_TRIES_MAX];
    int count = xtouch_certificate_tries(use, slots);

    XTouchCheckTls answer = XTOUCH_CHECK_TLS_ABSENT;
    bool refused = false;
    bool noMemory = false;

    for (int attempt = 0; attempt < count; attempt++)
    {
        try
        {
            // The client of the check holds the room of the connection of TLS
            // inside it, and that room is two thousand two hundred bytes in
            // one piece. The memory of the chip is in pieces when the test is
            // made: the room comes from the room of the pieces of TLS when
            // the memory of the chip cannot serve it (see
            // room_allocator.cpp), and the question that asks for it is
            // caught, so that the test says that there was no room instead of
            // the device stopping itself.
            XtouchSecureClient client;

            // The core of the chip wants the time in seconds here, and the
            // time of the check is four seconds.
            client.setTimeout(XTOUCH_CHECK_CONNECT_MS / 1000);
            client.setHandshakeTimeout(XTOUCH_CHECK_CONNECT_MS / 1000);

            client.setVerifyName(name);

            xtouch_certificate_apply_slot(client, slots[attempt]);

            bool opened = client.connect(host, port);

            if (opened)
            {
                // The thing took the certificate: the page of the setup says
                // so.
                xtouch_certificate_set_taken(use, slots[attempt], true);
                xtouch_certificate_set_refused(use, slots[attempt], false);

                if (slotOut != NULL)
                {
                    *slotOut = slots[attempt];
                }

                answer = XTOUCH_CHECK_TLS_OK;
            }
            else
            {
                char reason[128] = "";
                int code = client.lastError(reason, sizeof(reason));

                if (code == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED)
                {
                    // The thing refused the certificate.
                    xtouch_certificate_note_handshake(use, slots[attempt], code);

                    refused = true;
                }
                else if (strstr(reason, "Memory allocation") != NULL)
                {
                    // The chip did not have the room for the question. The
                    // thing may be there and the certificate may be good: the
                    // device says that it did not have the room, and not that
                    // the thing refused it.
                    noMemory = true;
                }
            }

            client.stop();
        }
        catch (...)
        {
            // The client could not be made: the chip did not have the room
            // for the question. The thing may be there and the certificate
            // may be good: the device says that it did not have the room,
            // and not that the thing refused it.
            noMemory = true;
        }

        if (answer == XTOUCH_CHECK_TLS_OK)
        {
            break;
        }
    }

    xtouch_client_lock_give();

    if (answer == XTOUCH_CHECK_TLS_OK)
    {
        return answer;
    }

    if (noMemory)
    {
        return XTOUCH_CHECK_TLS_NO_MEMORY;
    }

    if (refused)
    {
        return XTOUCH_CHECK_TLS_REFUSED;
    }

    return XTOUCH_CHECK_TLS_ABSENT;
}

// The key of BambuBuddy that the question uses.
//
// The page of the setup does not show the key of the user, and the field of
// the page is empty when the user did not write it again: the key that the
// device knows is then the key of the question.
static const char *xtouch_check_key(const XTouchFormFields *fields)
{
    if (fields != NULL && fields->bambuddyKey[0] != '\0')
    {
        return fields->bambuddyKey;
    }

    return xTouchConfig.xTouchBambuddyApiKey;
}

// The address of BambuBuddy that the question uses.
//
// The page of the setup shows the address that the device knows, and the
// field is empty only when the device knows none. An empty field is the
// address that the device knows, in every case: a test that says "there is
// no address of BambuBuddy" when the device has one is a test that lies.
static const char *xtouch_check_url(const XTouchFormFields *fields)
{
    if (fields != NULL && fields->bambuddyUrl[0] != '\0')
    {
        return fields->bambuddyUrl;
    }

    return xTouchConfig.xTouchBambuddyUrl;
}

// Says what the number of the answer of BambuBuddy means.
//
// A number on its own is a number that the user cannot use. The common
// answers have a name: 401 and 403 are a key that is not taken, 404 is an
// address that is not an address of BambuBuddy, and 500 and more is an
// instance that is in trouble.
static void xtouch_check_say_status(XTouchCheckJob *job, int status)
{
    char line[XTOUCH_CHECK_LINE_MAX];

    if (status == 404)
    {
        xtouch_check_add(job, false,
                         "BambuBuddy answered 404: the address is not an address of BambuBuddy. "
                         "The address of the instance is wrong.");
        return;
    }

    if (status >= 500)
    {
        snprintf(line, sizeof(line),
                 "BambuBuddy answered with the number %d: the instance is in trouble.", status);
        xtouch_check_add(job, false, line);
        return;
    }

    snprintf(line, sizeof(line), "BambuBuddy answered with the number %d.", status);
    xtouch_check_add(job, false, line);
}

// Asks BambuBuddy about the printers of the account.
//
// The answer of BambuBuddy is slow, and the test is made in the background,
// so the test can wait for it.
//
// The number of the first printer is given back: the test of the source of
// the status asks the status of that printer, and not only the list of the
// printers.
static bool xtouch_check_bambuddy_printers(XTouchCheckJob *job, int *printerId)
{
    const char *url = xtouch_check_url(&job->fields);

    if (url[0] == '\0')
    {
        xtouch_check_add(job, false, "There is no web address of BambuBuddy.");
        return false;
    }

    char path[256];

    if (!xtouch_bambuddy_printers_path(path, sizeof(path), url))
    {
        xtouch_check_add(job, false, "The address of BambuBuddy is not a whole address.");
        return false;
    }

    String &body = xtouch_internet_body();
    int status = 0;

    if (!xtouch_http_bambuddy_get(path, xtouch_check_key(&job->fields), body, status))
    {
        if (status == 401 || status == 403)
        {
            xtouch_check_add(job, false, "BambuBuddy does not accept the key.");
        }
        else if (status > 0)
        {
            char line[XTOUCH_CHECK_LINE_MAX];
            snprintf(line, sizeof(line), "BambuBuddy answered with the number %d.", status);
            xtouch_check_add(job, false, line);
        }
        else
        {
            xtouch_check_add(job, false, "BambuBuddy did not answer.");
        }

        return false;
    }

    if (printerId != NULL)
    {
        *printerId = 0;
    }

    // The list of the printers is read to find the printer of the device.
    //
    // The answer carries every field of every printer of the account, and
    // the room of the chip does not hold that: the filter keeps the number
    // and the serial of every printer and nothing else.
    StaticJsonDocument<XTOUCH_PRINTERS_FILTER_ROOM> filter;
    StaticJsonDocument<XTOUCH_PRINTERS_LIST_ROOM> reader;

    XtouchPrinterEntry list[XTOUCH_PRINTERS_LIST_MAX];

    int count = xtouch_printers_read(reader, filter, body.c_str(), body.length(),
                                      list, XTOUCH_PRINTERS_LIST_MAX);

    if (count < 0)
    {
        xtouch_check_add(job, false, "BambuBuddy answered with a list of printers that could not be read.");
        return false;
    }

    if (count == 0)
    {
        // The caller says that there is no printer: there is nothing to take
        // the status from.
        return true;
    }

    // The printer of the device is the printer that the serial names.
    //
    // The serial of the printer as the source names it comes first, and the
    // serial of the printer the device was set up with is the second one.
    // This is the rule of the device itself, so the page and the device
    // always look at the same printer.
    const char *wanted = job->fields.remoteSerial[0] != '\0'
                             ? job->fields.remoteSerial
                             : job->fields.serial;

    int place = xtouch_printers_find(list, count, wanted);

    if (place < 0)
    {
        char line[XTOUCH_CHECK_LINE_MAX];

        snprintf(line, sizeof(line),
                 "BambuBuddy does not hold the printer of the device (serial %s).", wanted);
        xtouch_check_add(job, false, line);
        return false;
    }

    if (printerId != NULL)
    {
        *printerId = list[place].id;
    }

    char line[XTOUCH_CHECK_LINE_MAX];

    snprintf(line, sizeof(line), "BambuBuddy holds %d printer%s.",
             count, count == 1 ? "" : "s");
    xtouch_check_add(job, true, line);

    return true;
}

// Asks BambuBuddy about the spools of the user.
//
// The number of the spools is given back: the user wants to know that the
// list is not empty, and the device says how many there are.
static bool xtouch_check_bambuddy_spools(XTouchCheckJob *job, int *count)
{
    const char *url = xtouch_check_url(&job->fields);

    if (url[0] == '\0')
    {
        xtouch_check_add(job, false, "There is no web address of BambuBuddy.");
        return false;
    }

    char path[256];

    if (!xtouch_bambuddy_spools_path(path, sizeof(path), url))
    {
        xtouch_check_add(job, false, "The address of BambuBuddy is not a whole address.");
        return false;
    }

    String &body = xtouch_internet_body();
    int status = 0;

    if (!xtouch_http_bambuddy_get(path, xtouch_check_key(&job->fields), body, status))
    {
        if (status == 401 || status == 403)
        {
            xtouch_check_add(job, false, "BambuBuddy does not accept the key.");
        }
        else if (status > 0)
        {
            xtouch_check_say_status(job, status);
        }
        else
        {
            xtouch_check_add(job, false, "BambuBuddy did not answer.");
        }

        return false;
    }

    int spools = 0;

    DynamicJsonDocument doc(2048);

    if (deserializeJson(doc, body) == DeserializationError::Ok)
    {
        JsonArray list = doc.as<JsonArray>();

        if (list.size() > 0)
        {
            spools = (int)list.size();
        }
        else
        {
            JsonVariant spoolsList = doc["spools"];

            if (spoolsList.is<JsonArray>())
            {
                spools = (int)spoolsList.as<JsonArray>().size();
            }
        }
    }

    if (count != NULL)
    {
        *count = spools;
    }

    return true;
}

// ---------------------------------------------------------------------------
// the tests of the sections

// The network of the device.
static void xtouch_check_network(XTouchCheckJob *job)
{
    if (job->fields.ssid[0] == '\0')
    {
        xtouch_check_add(job, false, "There is no name of the network.");
    }
    else
    {
        String current = WiFi.SSID();

        if (current.length() > 0 && strcmp(current.c_str(), job->fields.ssid) == 0)
        {
            xtouch_check_add(job, true, "The device is on this network.");
        }
        else
        {
            xtouch_check_add(job, true, "The device will join this network when the settings are stored.");
        }
    }

    char address[32];
    xtouch_check_address(address, sizeof(address));

    if (address[0] == '\0')
    {
        xtouch_check_add(job, false, "The device has no address: it is not on a network.");
    }
    else
    {
        char line[XTOUCH_CHECK_LINE_MAX];
        snprintf(line, sizeof(line), "The device has the address %s.", address);
        xtouch_check_add(job, true, line);
    }

    int32_t rssi = WiFi.RSSI();

    if (rssi != 0)
    {
        char line[XTOUCH_CHECK_LINE_MAX];
        snprintf(line, sizeof(line), "The signal of the network is %d dBm.", (int)rssi);
        xtouch_check_add(job, true, line);
    }
}

// What the device knows about the connection with the printer.
//
// The device is the one that talks to the printer, and it is the only one
// that can say whether the printer took it. A door that opens is not a
// connection that carries the status: a printer whose door is open and whose
// code is wrong shows nothing on the screen of the device.
//
// The test does not open a second connection to the printer: the bridge of
// BambuBuddy serves one program at a time, and a test that takes the place
// of the device takes the status away from the screen of the device.
static void xtouch_check_connection(XTouchCheckJob *job, const char *host)
{
    char line[XTOUCH_CHECK_LINE_MAX];

    // The device talks to the printer that is in the settings. A test about
    // another printer cannot say anything about the connection of the
    // device.
    if (xtouchMqttPrinterHost[0] != '\0' && strcmp(xtouchMqttPrinterHost, host) != 0)
    {
        xtouch_check_add(job, true, "The device is not talking to this printer yet: the settings "
                                    "are not stored.");
        return;
    }

    if (xtouchMqttTalking)
    {
        xtouch_check_add(job, true, "The device is talking to the printer.");
        return;
    }

    // The printer is not asked at all when the status comes from the
    // instance of BambuBuddy.
    //
    // The device talks to the printer over MQTT only when the status comes
    // from the printer. When the status comes from the instance, the printer
    // is reached through the API of the instance, and the answer of a
    // connection that was never made says nothing about the printer.
    if (xtouch_datasource_uses_bambuddy_rest())
    {
        xtouch_check_add(job, true, "The device does not talk to the printer: the status comes from "
                                    "the instance of BambuBuddy.");
        return;
    }

    snprintf(line, sizeof(line), "The device is not talking to the printer: %s.",
             xtouch_mqtt_printer_words(xtouchMqttAnswer));
    xtouch_check_add(job, false, line);
}

// The printer.
//
// The section is about the printer and about nothing else: the instance of
// BambuBuddy has a section of its own, and the words of the two sections do
// not get in each other's way.
static void xtouch_check_printer(XTouchCheckJob *job)
{
    const char *host = job->fields.host;

    if (host[0] == '\0')
    {
        xtouch_check_add(job, false, "There is no address of the printer.");
        return;
    }

    char line[XTOUCH_CHECK_LINE_MAX];

    // The door of the printer.
    //
    // The question opens the door and closes it again. Nothing is said to the
    // printer: a printer that is printing must not be disturbed.
    bool doorOpen = xtouch_check_port(host, 8883);

    if (doorOpen)
    {
        snprintf(line, sizeof(line), "The door of %s:8883 is open.", host);
        xtouch_check_add(job, true, line);
    }
    else
    {
        snprintf(line, sizeof(line), "The door of %s:8883 is closed.", host);
        xtouch_check_add(job, false, line);
    }

    if (job->fields.accessCode[0] == '\0')
    {
        xtouch_check_add(job, false, "There is no access code of the printer.");
    }
    else if (strlen(job->fields.accessCode) != 8)
    {
        xtouch_check_add(job, false, "The access code must have eight characters.");
    }
    else
    {
        xtouch_check_add(job, true, "The access code has eight characters.");
    }

    if (job->fields.serial[0] == '\0')
    {
        xtouch_check_add(job, false, "There is no serial number of the printer.");
    }
    else
    {
        snprintf(line, sizeof(line), "The serial of the printer is %s.", job->fields.serial);
        xtouch_check_add(job, true, line);
    }

    // The printer at that address.
    //
    // The instance of BambuBuddy knows the printers of the account: the real
    // ones and the virtual ones that front them for the slicer. The address
    // and the serial of the device must belong to the same printer: the broker
    // of a printer refuses the client that carries the serial of another
    // printer, and the device has nothing to say about it.
    //
    // The question is made only when the user gave the address of the
    // instance: without it, the device cannot ask anybody.
    if (job->fields.bambuddyUrl[0] != '\0')
    {
        int verdict = XTOUCH_PRINTER_NOT_KNOWN;
        char words[XTOUCH_CHECK_LINE_MAX];

        if (xtouch_printer_identity_ask(job->fields.bambuddyUrl, host, job->fields.serial,
                                        &verdict, words, sizeof(words)))
        {
            xtouch_check_add(job, verdict != XTOUCH_PRINTER_OTHER, words);
        }
    }

    // The certificate of the user.
    //
    // The certificate is the one of the BambuBuddy of the user: the printer
    // of Bambu proves who it is with a certificate of Bambu, and a printer
    // that BambuBuddy fronts proves who it is with a certificate of that
    // BambuBuddy. Both are tried, and the user is told which one takes it.
    if (!xtouch_certificate_present())
    {
        xtouch_check_add(job, true, "The device has no certificate: it takes every certificate "
                                    "for the right one.");
    }
    else if (!doorOpen)
    {
        // The certificate was not tried: the door was closed. Saying that
        // the printer did not take the certificate would be a lie.
        xtouch_check_add(job, false, "The certificate of the user was not tried: the door of the "
                                     "printer is closed.");
    }
    else
    {
        XTouchCertificateSlot slot = XTOUCH_CERTIFICATE_SLOT_NONE;

        if (xtouch_certificate_taken(XTOUCH_CERTIFICATE_PRINTER, XTOUCH_CERTIFICATE_SLOT_USER))
        {
            // The device has already asked the printer with the certificate of
            // the user, and the printer took it. The connection of the device
            // with the printer is the question of the certificate.
            xtouch_check_add(job, true, "The printer took your certificate.");
        }
        else if (xtouch_certificate_refused(XTOUCH_CERTIFICATE_PRINTER, XTOUCH_CERTIFICATE_SLOT_USER))
        {
            xtouch_check_add(job, true, "The printer does not take your certificate: "
                                        "the device goes on without checking it.");
        }
        else if (xtouch_internet_is_open())
        {
            // The question is not made: there is no room for it.
            //
            // The question of the certificate of the printer wants a secure
            // connection of its own, and the room of that connection is about
            // twenty kilobytes in one piece. The device holds one secure
            // connection at a time, and the one it holds now is the
            // connection with the instance of BambuBuddy.
            //
            // The device does not need the certificate of the printer while
            // the status comes from the instance: the printer is not asked
            // over MQTT at all.
            xtouch_check_add(job, true, "The certificate of the printer was not tried: the device "
                                        "is talking to the instance of BambuBuddy, and the memory of "
                                        "the chip does not have room for two secure connections at "
                                        "the same time. The device does not need the certificate of "
                                        "the printer while the status comes from the instance.");
        }
        else
        {
            // The room of the connection with the printer is wanted here.
            //
            // The connection with the printer is put on hold while the
            // question is made, and it is made again after it: the room of a
            // secure connection is about twenty kilobytes, and the memory of
            // the chip does not have two of them.
            //
            // The lock of the connection is taken here and not for the whole
            // test: the question of the door of the printer is made without
            // it, and that question can take a long time when the printer is
            // away.
            xtouch_client_lock_wait();

            xtouch_client_lock_hold_printer();

            switch (xtouch_check_tls(host, 8883, XTOUCH_CERTIFICATE_PRINTER, job->fields.serial, &slot))
            {
                case XTOUCH_CHECK_TLS_OK:
                    if (slot == XTOUCH_CERTIFICATE_SLOT_USER)
                    {
                        xtouch_check_add(job, true, "The printer took your certificate.");
                    }
                    else
                    {
                        xtouch_check_add(job, true, "The printer does not take your certificate: "
                                                    "the device goes on without checking it.");
                    }
                    break;

                case XTOUCH_CHECK_TLS_REFUSED:
                    xtouch_check_add(job, true, "The printer does not take your certificate: "
                                                "the device goes on without checking it.");
                    break;

                case XTOUCH_CHECK_TLS_NO_MEMORY:
                    xtouch_check_add(job, false, "The device did not have the memory for the question "
                                                 "of the certificate of the printer.");
                    break;

                default:
                    xtouch_check_add(job, false, "The printer did not answer the question of the "
                                                 "certificate: the certificate was not tried.");
                    break;
            }

            xtouch_client_lock_resume_printer();

            xtouch_client_lock_give();
        }
    }

    // The connection of the device.
    xtouch_check_connection(job, host);
}

// True when the status comes from the API of BambuBuddy.
//
// The user gave the address of the instance and the key of its API, and no
// broker to talk to: the key is the way into the instance and the broker is
// the other way. Asking a broker that is not there is a question to nothing.
//
// The rule is the rule of the device itself, with the fields of the page and
// not the fields that the device has: the test is about what the user wrote.
static bool xtouch_check_uses_rest(const XTouchFormFields *fields)
{
    if (fields == NULL || fields->bambuddyUrl[0] == '\0')
    {
        return false;
    }

    if (strcmp(fields->dataSource, XTOUCH_SOURCE_BAMBUDDY_REST) == 0)
    {
        return true;
    }

    return strcmp(fields->dataSource, XTOUCH_SOURCE_BAMBUDDY_MQTT) == 0 &&
           fields->brokerHost[0] == '\0';
}

// Where the status comes from.
//
// The test is about the source that is chosen: the question is the same one
// that the device asks every ten seconds, and the answer says whether the
// status can come from there. A test that only opens a door would say that
// everything is well while the screen shows nothing.
static void xtouch_check_status(XTouchCheckJob *job)
{
    const char *source = job->fields.dataSource;

    if (source[0] == '\0')
    {
        xtouch_check_add(job, false, "There is no source of the status.");
        return;
    }

    char line[XTOUCH_CHECK_LINE_MAX];

    if (strcmp(source, XTOUCH_SOURCE_PRINTER) == 0)
    {
        // The status comes from the printer itself, over the MQTT of the
        // printer.
        //
        // The question of the test is the connection of the device and not
        // only the door of the printer: a door that opens is not a connection
        // that carries the status, and a test that only opens the door says
        // that everything is well while the screen of the device shows
        // nothing.
        const char *host = job->fields.host;

        if (host[0] == '\0')
        {
            xtouch_check_add(job, false, "There is no address of the printer.");
            return;
        }

        if (job->fields.accessCode[0] == '\0' || strlen(job->fields.accessCode) != 8)
        {
            xtouch_check_add(job, false, "The access code of the printer must have eight "
                                         "characters.");
            return;
        }

        if (job->fields.serial[0] == '\0')
        {
            xtouch_check_add(job, false, "There is no serial number of the printer.");
            return;
        }

        xtouch_check_connection(job, host);

        return;
    }

    if ((strcmp(source, XTOUCH_SOURCE_BAMBUDDY_MQTT) == 0 ||
         strcmp(source, XTOUCH_SOURCE_HA_MQTT) == 0) &&
        !xtouch_check_uses_rest(&job->fields))
    {
        // The status comes from a broker of messages.
        const char *host = job->fields.brokerHost;

        if (host[0] == '\0')
        {
            xtouch_check_add(job, false, "There is no address of the broker of the messages.");
            return;
        }

        int port = atoi(job->fields.brokerPort);
        if (port <= 0 || port > 65535)
        {
            port = 1883;
        }

        if (xtouch_check_port(host, (uint16_t)port))
        {
            snprintf(line, sizeof(line), "The door of the broker at %s:%d is open.", host, port);
            xtouch_check_add(job, true, line);
        }
        else
        {
            snprintf(line, sizeof(line), "The door of the broker at %s:%d is closed.", host, port);
            xtouch_check_add(job, false, line);
        }

        // The connection of the device with the broker.
        //
        // A door that opens is not a connection that carries the status.
        if (xtouchDatasourceTalking)
        {
            xtouch_check_add(job, true, "The device is talking to the broker.");
        }
        else
        {
            snprintf(line, sizeof(line), "The device is not talking to the broker: %s.",
                     xtouch_mqtt_broker_words(xtouchDatasourceAnswer));
            xtouch_check_add(job, false, line);
        }

        return;
    }

    if (strcmp(source, XTOUCH_SOURCE_BAMBUDDY_REST) == 0 ||
        xtouch_check_uses_rest(&job->fields))
    {
        // The status comes from the API of BambuBuddy. The test asks the
        // instance for the status of the printer, and not only for the list
        // of the printers: the list comes even when the printer is away.
        int printerId = 0;

        if (!xtouch_check_bambuddy_printers(job, &printerId))
        {
            return;
        }

        if (printerId <= 0)
        {
            xtouch_check_add(job, false, "BambuBuddy answered with no printer: there is no "
                                         "printer to take the status from.");
            return;
        }

        char path[256];
        char tail[64];

        snprintf(tail, sizeof(tail), "/api/v1/printers/%d/status", printerId);

        if (!xtouch_bambuddy_url(path, sizeof(path), job->fields.bambuddyUrl, tail))
        {
            xtouch_check_add(job, false, "The address of BambuBuddy is not a whole address.");
            return;
        }

        String &body = xtouch_internet_body();
        int status = 0;

        if (!xtouch_http_bambuddy_get(path, xtouch_check_key(&job->fields), body, status))
        {
            if (status == 401 || status == 403)
            {
                xtouch_check_add(job, false, "BambuBuddy does not accept the key.");
            }
            else if (status > 0)
            {
                snprintf(line, sizeof(line), "BambuBuddy answered with the number %d.", status);
                xtouch_check_add(job, false, line);
            }
            else
            {
                xtouch_check_add(job, false, "BambuBuddy did not answer the status.");
            }

            return;
        }

        xtouch_check_add(job, true, "BambuBuddy answered with the status of the printer: "
                                    "the status can come from it.");

        return;
    }

    if (strcmp(source, XTOUCH_SOURCE_BAMBU_CLOUD) == 0)
    {
        if (job->fields.cloudEmail[0] == '\0')
        {
            xtouch_check_add(job, false, "There is no account of the cloud.");
            return;
        }

        snprintf(line, sizeof(line), "The account %s is in the settings.", job->fields.cloudEmail);
        xtouch_check_add(job, true, line);

        return;
    }

    snprintf(line, sizeof(line), "The source of the status %s is not known.", source);
    xtouch_check_add(job, false, line);
}

// The filaments.
static void xtouch_check_filament(XTouchCheckJob *job)
{
    if (xtouch_check_url(&job->fields)[0] == '\0')
    {
        // The device can do without BambuBuddy: the filaments of the
        // printer are read from the printer itself. The user is told, and
        // the test is not a failure.
        xtouch_check_add(job, true, "There is no web address of BambuBuddy: the filaments are read "
                                    "from the printer itself.");
        return;
    }

    int spools = 0;

    if (!xtouch_check_bambuddy_spools(job, &spools))
    {
        return;
    }

    char line[XTOUCH_CHECK_LINE_MAX];

    if (spools == 0)
    {
        // An account that holds no spools is not a fault: the filaments of
        // the printer are in the slots of the printer.
        xtouch_check_add(job, true, "BambuBuddy answered: the account holds no spools of its own. "
                                    "The filaments of the printer are in the slots of the printer.");
        return;
    }

    snprintf(line, sizeof(line), "BambuBuddy answered with %d spools.", spools);
    xtouch_check_add(job, true, line);
}

// The updates of the device.
static void xtouch_check_updates(XTouchCheckJob *job)
{
    const char *url = job->fields.otaUrl;

    if (url[0] == '\0')
    {
        xtouch_check_add(job, true, "The device does not look for updates: the place of the updates "
                                    "is not given.");
        return;
    }

    String &body = xtouch_internet_body();
    int status = 0;

    if (!xtouch_http_get(url, "", body, status, 10000, XTOUCH_CERTIFICATE_PUBLIC))
    {
        char line[XTOUCH_CHECK_LINE_MAX];

        if (status == 404)
        {
            // The place of the updates answered that it has nothing for the
            // device. That is not a fault: there is no new version there.
            xtouch_check_add(job, true, "The place of the updates has no new version for the device "
                                        "(404).");
        }
        else if (status > 0)
        {
            snprintf(line, sizeof(line), "The place of the updates answered with the number %d.", status);
            xtouch_check_add(job, false, line);
        }
        else
        {
            xtouch_check_add(job, false, "The place of the updates did not answer.");
        }

        return;
    }

    DynamicJsonDocument doc(1024);

    if (deserializeJson(doc, body) != DeserializationError::Ok)
    {
        xtouch_check_add(job, false, "The place of the updates answered with something the device "
                                     "cannot read.");
        return;
    }

    const char *version = doc["version"] | "";

    if (version[0] == '\0')
    {
        xtouch_check_add(job, true, "The place of the updates answered, and it says no version.");
        return;
    }

    char line[XTOUCH_CHECK_LINE_MAX];
    snprintf(line, sizeof(line), "The newest version of the device is %s.", version);
    xtouch_check_add(job, true, line);
}

// ---------------------------------------------------------------------------
// the task of the test

// Makes the test of the section of the job.
//
// The lock of the connection is not held for the whole test.
//
// The lock is there so that two questions are never in the connection at the
// same time: the room of the body of the answer is shared, and the room of
// the handshake of TLS is wanted by one thing at a time. Every question of
// the test holds the lock while it is made, and gives it back between the
// questions.
//
// The lock was held for the whole test, and the page of the setup was sent
// away while the test was running: the page waited for the room of the chip
// for eight seconds, and a question to the instance of BambuBuddy takes
// twenty seconds and more. The browser saw its connection closed in the
// middle of its question and said that the page of the setup was broken.
//
// The question of the door of the printer is made without the lock: it is a
// plain door and it wants no room of the chip, and it can take a long time
// when the printer is away.
static void xtouch_check_run(XTouchCheckJob *job)
{
    if (strcmp(job->section, XTOUCH_CHECK_NETWORK) == 0)
    {
        xtouch_check_network(job);
    }
    else if (strcmp(job->section, XTOUCH_CHECK_PRINTER) == 0)
    {
        xtouch_check_printer(job);
    }
    else if (strcmp(job->section, XTOUCH_CHECK_STATUS) == 0)
    {
        xtouch_check_status(job);
    }
    else if (strcmp(job->section, XTOUCH_CHECK_FILAMENT) == 0)
    {
        xtouch_check_filament(job);
    }
    else if (strcmp(job->section, XTOUCH_CHECK_UPDATES) == 0)
    {
        xtouch_check_updates(job);
    }
    else
    {
        xtouch_check_add(job, false, "This section cannot be tried.");
    }
}

// The task that makes the test.
//
// The test is made here and not in the task of the page, because the server
// of BambuBuddy takes twenty seconds and more to answer.
static void xtouch_check_task(void *parameter)
{
    XTouchCheckJob *job = (XTouchCheckJob *)parameter;

    if (job != NULL)
    {
        xtouch_check_run(job);

        xtouchCheckState = XTOUCH_CHECK_DONE;
    }

    // The flag is given back at the very end: the job of this test is thrown
    // away by the next test, and the next test must not start before this
    // one has stopped writing.
    xtouchCheckBusy = false;

    vTaskDelete(NULL);
}

// ---------------------------------------------------------------------------
// entry points

// True when the name is the name of a section that can be tried.
bool xtouch_check_section_known(const char *section)
{
    if (section == NULL)
    {
        return false;
    }

    return strcmp(section, XTOUCH_CHECK_NETWORK) == 0 ||
           strcmp(section, XTOUCH_CHECK_PRINTER) == 0 ||
           strcmp(section, XTOUCH_CHECK_STATUS) == 0 ||
           strcmp(section, XTOUCH_CHECK_FILAMENT) == 0 ||
           strcmp(section, XTOUCH_CHECK_UPDATES) == 0;
}

// True when the test that ran was the test of this section.
//
// The page of the setup asks for the result of the test of its own section.
// The device has one test at a time, and the result of another section is
// not the result of this one: a page that asked for the test of the printer
// must not see the result of the test of the filaments.
static bool xtouch_check_is_section(const char *section)
{
    if (xtouchCheckJob == NULL || section == NULL)
    {
        return false;
    }

    return strcmp(xtouchCheckJob->section, section) == 0;
}

// Starts the test of a section.
//
// Returns false when the test did not start. The reason is in
// xtouch_check_problem(), and the page of the setup says it instead of
// waiting for an answer that will never come.
bool xtouch_check_start(const char *section, const XTouchFormFields &fields)
{
    xtouchCheckProblem[0] = '\0';
    xtouchCheckProblemSection[0] = '\0';

    if (!xtouch_check_section_known(section))
    {
        snprintf(xtouchCheckProblem, sizeof(xtouchCheckProblem),
                 "This section cannot be tried.");

        return false;
    }

    if (xtouchCheckBusy)
    {
        // Another test is running. The tests ask the network of the user, and
        // the network does not like being asked many things at once.
        snprintf(xtouchCheckProblem, sizeof(xtouchCheckProblem),
                 "Another test of the device is running.");
        strncpy(xtouchCheckProblemSection, section, sizeof(xtouchCheckProblemSection) - 1);

        return false;
    }

    XTouchCheckJob *job = (XTouchCheckJob *)malloc(sizeof(XTouchCheckJob));

    if (job == NULL)
    {
        ConsoleError.println(F("[XTouch][Check] There is no room for the test"));
        snprintf(xtouchCheckProblem, sizeof(xtouchCheckProblem),
                 "The device did not have the room for the test.");
        strncpy(xtouchCheckProblemSection, section, sizeof(xtouchCheckProblemSection) - 1);

        return false;
    }

    memset(job, 0, sizeof(XTouchCheckJob));
    strncpy(job->section, section, sizeof(job->section) - 1);
    job->fields = fields;
    job->ok = true;

    // The job of the test that ran before is thrown away: the page asks for
    // the result of the test it has started, not the result of another one.
    //
    // The task of the test that ran before has stopped by now: the flag of
    // the busy time is given back at the very end of it.
    if (xtouchCheckJob != NULL)
    {
        free(xtouchCheckJob);
    }

    xtouchCheckJob = job;
    xtouchCheckState = XTOUCH_CHECK_RUNNING;
    xtouchCheckBusy = true;

    if (xTaskCreate(xtouch_check_task, "check", XTOUCH_CHECK_STACK, job, 1, NULL) != pdPASS)
    {
        ConsoleError.println(F("[XTouch][Check] The task of the test could not be made"));
        xtouchCheckBusy = false;
        xtouchCheckState = XTOUCH_CHECK_DONE;
        job->ok = false;
        xtouch_check_add(job, false, "The device could not make the test.");
        snprintf(xtouchCheckProblem, sizeof(xtouchCheckProblem),
                 "The device could not make the test.");
        strncpy(xtouchCheckProblemSection, section, sizeof(xtouchCheckProblemSection) - 1);

        return false;
    }

    return true;
}

// Why the last test did not start.
//
// The words are there until the next test starts. An empty text means that
// the last test started.
const char *xtouch_check_problem(void)
{
    return xtouchCheckProblem;
}

// True when the problem belongs to this section.
//
// The answer of a section that could not be tried is the answer of that
// section: the page of the setup asks for the answer of its own section, and
// the answer of another section is not the answer of this one.
static bool xtouch_check_problem_is(const char *section)
{
    if (section == NULL || xtouchCheckProblem[0] == '\0')
    {
        return false;
    }

    return strcmp(xtouchCheckProblemSection, section) == 0;
}

// The state of the test of this section.
//
// A section that has not been tried is idle: the page waits for the answer
// of the test that is running, and it does not read the answer of another
// section.
int xtouch_check_state(const char *section)
{
    if (section == NULL)
    {
        return XTOUCH_CHECK_IDLE;
    }

    if (xtouch_check_is_section(section))
    {
        return xtouchCheckState;
    }

    // The section could not be tried: the answer of the section is that it
    // could not be tried, and not the answer of the test that is running.
    if (xtouch_check_problem_is(section))
    {
        return XTOUCH_CHECK_DONE;
    }

    return XTOUCH_CHECK_IDLE;
}

// True when the test of this section found no problem.
bool xtouch_check_ok(const char *section)
{
    if (xtouch_check_problem_is(section))
    {
        return false;
    }

    if (xtouchCheckJob == NULL)
    {
        return true;
    }

    if (!xtouch_check_is_section(section))
    {
        return true;
    }

    return xtouchCheckJob->ok;
}

// The words of the result of the test of this section, one line at a time.
int xtouch_check_count(const char *section)
{
    if (xtouch_check_problem_is(section))
    {
        return 1;
    }

    if (!xtouch_check_is_section(section))
    {
        return 0;
    }

    return xtouchCheckJob->lineCount;
}

// The words of the result of the test of this section, one line at a time.
const char *xtouch_check_line(const char *section, int index)
{
    if (xtouch_check_problem_is(section))
    {
        return (index == 0) ? xtouchCheckProblem : NULL;
    }

    if (!xtouch_check_is_section(section))
    {
        return NULL;
    }

    if (index < 0 || index >= xtouchCheckJob->lineCount)
    {
        return NULL;
    }

    return xtouchCheckJob->lines[index];
}
