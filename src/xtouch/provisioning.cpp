// The provisioning portal of the device.
//
// The device opens an access point of its own when it has no network. The
// name of it and its password are shown on the screen, together with a code
// that joins the network with a phone. The phone opens the portal, which is
// served over HTTPS with a certificate the device made for itself.
//
// The portal runs in its own task, so the screen keeps working while the
// phone is typing.

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <new>
#include <errno.h>
#include <lwip/sockets.h>
#include <mbedtls/net_sockets.h>
#include <sys/socket.h>

#include "xtouch/provisioning.h"
#include "xtouch/provision_net.hpp"
#include "xtouch/provision_cert.hpp"
#include "xtouch/provision_tls.hpp"
#include "xtouch/provision_http.hpp"
#include "xtouch/provision_form.hpp"
#include "xtouch/provision_portal.hpp"
#include "xtouch/provision_ams.hpp"
#include "xtouch/settings_policy.hpp"
#include "xtouch/bambuddy_paths.hpp"
#include "xtouch/materials_source.hpp"
#include "xtouch/certificate.h"
#include "xtouch/certificate_pem.hpp"
#include "xtouch/checks.h"
#include "xtouch/checks_json.hpp"
#include "xtouch/client_lock.h"
#include "xtouch/http.hpp"
#include "xtouch/mirror.h"
#include "xtouch/heap.h"
#include "xtouch/loop_state.h"
#include "xtouch/objects.h"
#include "xtouch/cloud.h"
#include "xtouch/datasource.h"
#include "xtouch/filesystem.h"
#include "xtouch/panic.h"
#include "xtouch/paths.h"
#include "xtouch/secrets.h"
#include "xtouch/secure_client.h"
#include "xtouch/tls_room.hpp"
#include "xtouch/debug.h"

// The non-volatile storage of the provisioning material lives in its own
// namespace: the namespace of the small settings holds the choices of the
// user and is kept over a restart.
#define XTOUCH_PROVISION_NAMESPACE "xtouchap"
#define XTOUCH_PROVISION_KEY_PASSWORD "pwd"
#define XTOUCH_PROVISION_KEY_CERTIFICATE "cert"
#define XTOUCH_PROVISION_KEY_PRIVATE "priv"

// The material the name and the password of the access point are built from.
//
// It is drawn once and kept, so the name and the password on the screen do
// not change from one boot to the next. The version is a part of it: when
// the way the material is used changes, the material is drawn again and the
// certificate of the old name is thrown away with it.
#define XTOUCH_AP_MATERIAL_VERSION 2
#define XTOUCH_PROVISION_KEY_MATERIAL "ap"
#define XTOUCH_AP_MATERIAL_SIZE (1 + XTOUCH_AP_NAME_ENTROPY + XTOUCH_AP_PASSWORD_ENTROPY)

// The port of the portal. HTTPS, because the browser of a phone refuses to
// send a password over a plain connection.
#define XTOUCH_PROVISION_PORT 443

// The stack of the task of the portal.
//
// The task makes the handshake of the browser and writes the page of the
// setup. The handshake of TLS is the deepest thing the task does, and it
// wants more room than the page: four kilobytes were not enough and the
// device said so with a stack that was too small.
//
// The stack does not come out of the memory of the chip: it is kept in the
// memory that is always there. The memory of the chip is in one piece only
// at the start of the device, and every kilobyte of the heap is a kilobyte
// that the connection of the printer cannot have. The room for the stack
// comes from the pool of the screen, which is twice as big as the small
// screen of this device needs.
#define XTOUCH_PROVISION_STACK 12288

// The stack of the task of the portal, in the memory that is always there.
static StaticTask_t provisionTaskControl;
static StackType_t provisionTaskStack[XTOUCH_PROVISION_STACK / sizeof(StackType_t)];

// The stack of the task that looks for the networks around the device.
//
// The stack of this task does not come out of the memory of the chip: it is
// kept in the memory that is always there.
//
// The reason is the memory of the connection of the printer. The handshake
// of TLS wants its memory in one piece, and the piece of the chip is only
// big enough for one handshake at a time. The task of the scan was taking
// four kilobytes out of that piece, and the handshake of the printer was
// then a few hundred bytes short of what it needs. The scan is over in a
// few seconds and the task goes away, but the four kilobytes it took do
// not come back in one piece: the radio of the device has taken its own
// share of the piece by then.
#define XTOUCH_PROVISION_SCAN_STACK 2560

// The largest request the portal reads. The form of the page is small.
#define XTOUCH_PROVISION_REQUEST_MAX 2048

// How long the portal waits for the browser to say something.
//
// The browser is on the network of the user: the handshake takes a couple of
// seconds because the device has to make a lot of maths for it, and a
// browser that went away must not hold the portal for ever.
#define XTOUCH_PROVISION_TIMEOUT 8000

// How long the portal waits for the handshake of the browser.
//
// The handshake of a browser on the network of the user takes a fraction of a
// second. The portal serves one visitor at a time, so a connection that is
// opened and then left alone holds the portal for everybody else. Three
// seconds is more than a browser needs and much less than the portal can
// afford.
//
// The network of the user is not always a good one. A radio that is far from
// the access point, or a network that is busy, needs seconds for every step
// of the handshake, and the page would not open at all. Ten seconds is long
// enough for such a network and still short enough for the portal to serve
// the next visitor.
#define XTOUCH_PROVISION_HANDSHAKE_TIMEOUT 10000

// How long the portal waits for a browser that watches the screen.
//
// The browser of the stream is either there or it is gone, and the stream
// says something every two seconds, so a browser that does not read is found
// out in a moment.
//
// The network of the user may be quiet for a moment — the radio of the
// device has one pipe and the connection of the printer has to get through it
// as well — so the wait is longer than the pause between the pieces. A
// browser that does not take a piece for five seconds is not there any more,
// and the stream is given up: the browser opens it again, and the portal is
// free for the rest of the setup.
#define XTOUCH_PROVISION_STREAM_TIMEOUT 5000

// The time the socket of the browser gets.
//
// The socket is given a time of its own, so a write to a browser that went
// away does not wait for ever.
#define XTOUCH_PROVISION_SOCKET_TIMEOUT 3

// The size of one piece of the page that goes to the browser.
//
// The piece is the size of one segment of the network, and no more.
//
// The network of the device does not ask the memory of the chip for a room of
// the size of the piece that goes out: it asks for a room of the size of a
// whole segment (1536 bytes) whatever the size of the piece is, because the
// core of the chip is built to send one piece per packet
// (LWIP_NETIF_TX_SINGLE_PBUF). A small piece therefore costs exactly as much
// memory as a whole one and carries less: a page of twenty-seven kilobytes
// written in pieces of five hundred bytes asks the memory of the chip for
// fifty-three rooms of 1536 bytes, and the biggest piece of the memory of the
// chip is cut into bits by them. Then even the small hello of a printer
// cannot be sent, because a segment of 1536 bytes does not fit in the memory
// any more.
//
// A piece of 1000 bytes is one record of TLS (the outward length of the room
// of the secure side is a kilobyte, see include/mbedtls/esp_config.h) and one
// segment of the network: 1000 bytes plus the 29 bytes of the record of TLS
// on it is 1029 bytes, which is less than the 1436 bytes of a segment. The
// page asks the memory of the chip for about twenty-eight rooms of 1536
// bytes and no more, and the room of the pieces of the network holds them.
#define XTOUCH_PROVISION_WRITE_PIECE 1000

// How long the portal waits for the socket of the browser to take the bytes.
//
// The socket of the browser holds the bytes until the browser says that it
// has them, and the network of the device keeps very few of them waiting
// for that word. The socket is asked whether it can take the bytes, and the
// answer comes as soon as the browser has the ones that are still on their
// way.
//
// The wait is short: the portal serves one visitor at a time, and a browser
// that does not read must not hold the portal for ever.
#define XTOUCH_PROVISION_SEND_WAIT 20

// How many times the portal asks the socket of the browser for the bytes.
//
// The socket is asked again and again, and the answer comes as soon as the
// browser has the pieces that are still on their way. The tries are few, so
// that the portal does not hold the screen for a browser that went away.
#define XTOUCH_PROVISION_SEND_TRIES 6

// How long the portal waits for the room of the chip.
//
// The try at the printer keeps the room while it makes its handshake. A
// printer that is not there takes seconds, and the browser must not be left
// waiting for ever: it is sent away and it comes back a moment later.
//
// The wait is longer than the handshake of the printer, so a printer that is
// there is waited for and the page is served right after it.
//
// The wait is longer than a test of a section too: a test of the instance of
// BambuBuddy asks a question that takes twenty seconds and more, and the
// browser that is waiting for the answer of the test was asking the page
// every second or so. The browser was sent away in the middle of its
// question, and it said that the page of the setup was broken.
#define XTOUCH_PROVISION_LOCK_WAIT 35000

static XTouchProvisionState provisionState = XTOUCH_PROVISION_IDLE;
static char provisionMessage[96] = "";
static char provisionSsid[XTOUCH_AP_SSID_MAX + 1] = "";
static char provisionPassword[XTOUCH_AP_PASSWORD_MAX + 1] = "";

// The address of the portal and the network the device is on.
//
// The device opens its own network when it has none, so the address of the
// portal is the one of that network. When the device is already on the
// network of the user, the portal is there too, on the address of the
// device: the phone does not have to join the network of the device first.
static char provisionUrl[48] = "";
static char provisionNetwork[XTOUCH_AP_SSID_MAX + 1] = "";
static bool provisionOnNetwork = false;

// The lock of the state of the portal.
//
// The task of the portal writes the address and the name of the network,
// and the screen of the device reads them. The lock keeps the two apart.
static SemaphoreHandle_t provisionStateMutex = NULL;

// Takes the lock of the state of the portal.
static void provision_state_lock(void)
{
    if (provisionStateMutex != NULL)
    {
        xSemaphoreTake(provisionStateMutex, portMAX_DELAY);
    }
}

// Gives the lock of the state of the portal back.
static void provision_state_unlock(void)
{
    if (provisionStateMutex != NULL)
    {
        xSemaphoreGive(provisionStateMutex);
    }
}

static volatile bool provisionRunning = false;
static volatile bool provisionSaved = false;

// True when the device has to start itself again after the settings were
// stored.
//
// The device starts itself again only when the network changed: the device
// has to join the new network, and the only honest way of doing that is to
// start. Every other setting is taken by the device that is running, and a
// device that starts itself again takes the answer of the page away with it.
static volatile bool provisionRestartWanted = false;

// What the device has to do after the settings were stored.
//
// The action is remembered here and is said to the device only when the
// answer of the page is out and the connection with the browser is closed.
#define XTOUCH_PROVISION_SAVE_NONE 0
#define XTOUCH_PROVISION_SAVE_APPLY 1
#define XTOUCH_PROVISION_SAVE_RESTART 2
static volatile int provisionSaveAction = XTOUCH_PROVISION_SAVE_NONE;

// True while the portal is serving a browser.
//
// The printer waits for this to be over: the connection of the printer
// wants two pieces of sixteen kilobytes in one piece each, and the memory
// of the chip does not have them while the page of the setup is open.
static volatile bool provisionServing = false;

// True while the portal holds the room of the chip.
//
// The portal takes the room of the chip when a browser comes, so that the
// questions of the device to the internet wait for the browser to be gone.
// The room is given back as soon as the secure connection is made: the page
// needs nothing more from the memory of the chip. The connection with the
// printer is not tied to this flag: the printer is on hold for the whole
// visit and given back when the browser is gone (see the task of the portal).
static volatile bool provisionRoomHeld = false;

// The filament the portal chose for a slot.
//
// The portal runs in its own task, so it cannot talk to the framework of the
// screen itself. It writes the filament here and says that it is ready; the
// main loop takes it and tells the printer about it.
XTouchAmsFilamentSetting xtouch_provision_filament;
volatile bool xtouch_provision_filament_ready = false;
volatile bool xtouch_provision_filament_sent = false;

// The networks around the device.
//
// The device looks for them in the background, so the page of the portal is
// served without waiting for a scan. The list is kept until the next scan
// finds another one.
static XTouchPortalNetwork provisionNetworks[XTOUCH_PORTAL_NETWORKS_MAX];
static int provisionNetworkCount = 0;

// The lock of the list of the networks: the task that looks for the networks
// writes it while the portal reads it.
static SemaphoreHandle_t provisionNetworksMutex = NULL;

// The scan of the networks.
//
// The device scans when it starts and when the user asks for it. The radio
// cannot receive anything while it is scanning, so a scan that happens all
// the time keeps the page of the portal from opening.
static volatile bool provisionScanWanted = false;
static volatile bool provisionScanRunning = false;

// True while the task of the scan is there.
//
// The task goes away after every scan, so the memory of its stack is free
// again for the connection of the printer.
static volatile bool provisionScanTaskAlive = false;

// True when the printer was tried at, or when there is no printer to try at.
//
// The portal waits for this before it looks for the networks around the
// device: the look takes a piece of the memory of the chip, and the
// connection of the printer wants that piece more than the look does.
static volatile bool provisionPrinterTried = false;

// The number of scans that are done, so a caller can wait for the one it
// asked for.
static volatile uint32_t provisionScanCount = 0;

// How long the device waits for a scan that was asked for.
#define XTOUCH_PROVISION_SCAN_TIMEOUT 8000

// How long the radio listens on every channel of the look around, and
// whether the look asks the networks for their names.
//
// The library of Arduino waits three hundred milliseconds on every channel
// and asks every network for its name by default, and the look took seven
// seconds with it. The user is waiting for the list of the networks.
//
// The look only listens: every access point says its name in its beacons, so
// the look finds them without asking, and the air of the network is not full
// of the questions of the device. The radio listens a quarter of a second on
// every channel, which is long enough for a beacon of a network that is far
// away to come by.
#define XTOUCH_PROVISION_SCAN_DWELL 250
#define XTOUCH_PROVISION_SCAN_PASSIVE true

static TaskHandle_t provisionTask = NULL;

// The screen of the device.
//
// The screen is drawn in pieces and the pieces are copied into a small room,
// so the room needs memory of its own. It is taken when a browser wants to
// watch the screen and given back when that browser is gone: the room of the
// printer is wanted more than the room of the screen is.
//
// How often the portal says something to a browser that watches the screen,
// even when the screen does not change. The write of it is what finds out
// that a browser went away.
#define XTOUCH_PROVISION_SCREEN_PING 2000

// The pause between the pieces of the screen.
//
// The device has to hand the pieces over at the speed of the network and not
// at the speed of the screen: the radio of the device has one pipe, and the
// connection of the printer has to get through it as well.
//
// The pieces of the screen are in runs, so a whole screen is a few kilobytes
// and the pause is short. A screen that arrives in a second is a screen that
// can be watched.
#define XTOUCH_PROVISION_SCREEN_PAUSE 10

// The room where the pieces of the page wait before they go out.
//
// The page of the portal is built in pieces of a few dozen bytes. Every piece
// would be a record of its own on the network, and the network waits for the
// answer of the other end before it lets the next small piece out: a page of
// two hundred pieces takes a quarter of a minute instead of a second.
//
// Two kilobytes are enough to make the page go out in about ten pieces.
#define XTOUCH_PROVISION_PAGE_BUFFER 2048

// Everything the portal needs while it runs.
//
// It lives in the heap and not in the memory of the program, because the
// static memory of the chip is small and the portal is only needed while a
// device is being set up.
//
// The certificate and the key of the device are held only while the secure
// side of the portal is made. After that the portal has them in the shapes
// of mbedTLS, and the text of them is of no use to anybody: it goes back to
// the chip, because the connection of the printer wants every byte that the
// chip can give.
struct XTouchProvisionContext
{
    char *certificate;
    char *privateKey;
    XTouchTlsSession session;
    // The pieces of the page are gathered here before they go out.
    //
    // The page of the portal is built in pieces of a few dozen bytes, and
    // every piece would be a record of its own on the network. The network
    // waits for the answer of the other end before it lets the next piece
    // out, so a page of two hundred pieces takes a quarter of a minute.
    //
    // The buffer is of two kilobytes and it lives in the heap of the chip:
    // the static memory of the chip is small, and the portal is only needed
    // while a device is being set up. When there is no room for it, the
    // pieces go out one by one and the page is slower, but it is still a
    // page.
    char *pageBuffer;
    size_t pageBufferLen;
};

// The portal that is prepared.
//
// The secure side of the portal is made before the network of the user is
// up, while the memory of the chip is still in one piece. The task of the
// portal uses this one.
static XTouchProvisionContext *provisionContext = NULL;

// Sets the state of the portal and the reason it stopped.
static void provision_set_state(XTouchProvisionState state, const char *message)
{
    provisionState = state;

    if (message == NULL)
    {
        provisionMessage[0] = '\0';
        return;
    }

    strncpy(provisionMessage, message, sizeof(provisionMessage) - 1);
    provisionMessage[sizeof(provisionMessage) - 1] = '\0';
}

// The material the name and the password of the access point are built from.
//
// It is drawn once and kept afterwards, so the name and the password on the
// screen do not change from one boot to the next. When the material is drawn
// again, the certificate of the old name is thrown away: it was made for
// that name.
static bool provision_ap_material(unsigned char *material, size_t materialLen)
{
    if (material == NULL || materialLen != XTOUCH_AP_NAME_ENTROPY + XTOUCH_AP_PASSWORD_ENTROPY)
    {
        return false;
    }

    Preferences preferences;

    if (!preferences.begin(XTOUCH_PROVISION_NAMESPACE, false))
    {
        ConsoleError.println(F("[XTouch][Provision] The storage is not available"));
        return false;
    }

    unsigned char stored[XTOUCH_AP_MATERIAL_SIZE];
    size_t got = preferences.getBytes(XTOUCH_PROVISION_KEY_MATERIAL, stored, sizeof(stored));
    preferences.end();

    ConsoleInfo.printf("[XTouch][Provision] The material of the access point: %d bytes, version %d\n",
                       (int)got, got > 0 ? (int)stored[0] : -1);

    if (got == sizeof(stored) && stored[0] == XTOUCH_AP_MATERIAL_VERSION)
    {
        memcpy(material, stored + 1, materialLen);
        return true;
    }

    // The first time, or the way the material is used has changed.
    esp_fill_random(material, materialLen);

    unsigned char blob[XTOUCH_AP_MATERIAL_SIZE];
    blob[0] = XTOUCH_AP_MATERIAL_VERSION;
    memcpy(blob + 1, material, materialLen);

    if (!preferences.begin(XTOUCH_PROVISION_NAMESPACE, false))
    {
        return false;
    }

    size_t written = preferences.putBytes(XTOUCH_PROVISION_KEY_MATERIAL, blob, sizeof(blob));

    // The certificate was made for the name of the old material, so it goes
    // away with it.
    preferences.remove(XTOUCH_PROVISION_KEY_CERTIFICATE);
    preferences.remove(XTOUCH_PROVISION_KEY_PRIVATE);

    preferences.end();

    return written == sizeof(blob);
}

// The certificate of the device and its private key, as PEM. They are made
// the first time they are needed and kept afterwards, so the browser of the
// phone only has to accept the certificate once.
//
// The text of the certificate and the key is taken from the chip only while
// it is needed. The secure side of the portal keeps them in the shapes of
// mbedTLS, so the text goes back to the chip as soon as that is done.
static bool provision_certificate(XTouchProvisionContext *context)
{
    if (context == NULL)
    {
        return false;
    }

    context->certificate = new (std::nothrow) char[XTOUCH_CERT_PEM_MAX];
    context->privateKey = new (std::nothrow) char[XTOUCH_CERT_KEY_PEM_MAX];

    if (context->certificate == NULL || context->privateKey == NULL)
    {
        delete[] context->certificate;
        delete[] context->privateKey;

        context->certificate = NULL;
        context->privateKey = NULL;

        ConsoleError.println(F("[XTouch][Provision] There is not enough memory for the certificate"));

        return false;
    }

    Preferences preferences;

    if (!preferences.begin(XTOUCH_PROVISION_NAMESPACE, false))
    {
        return false;
    }

    size_t certificateLen = preferences.getBytes(XTOUCH_PROVISION_KEY_CERTIFICATE,
                                                 context->certificate, XTOUCH_CERT_PEM_MAX);
    size_t privateLen = preferences.getBytes(XTOUCH_PROVISION_KEY_PRIVATE,
                                             context->privateKey, XTOUCH_CERT_KEY_PEM_MAX);
    preferences.end();

    if (certificateLen > 0 && privateLen > 0 &&
        certificateLen < XTOUCH_CERT_PEM_MAX && privateLen < XTOUCH_CERT_KEY_PEM_MAX)
    {
        context->certificate[certificateLen] = '\0';
        context->privateKey[privateLen] = '\0';
        return true;
    }

    // The first time: make a new pair.
    unsigned char privateKey[XTOUCH_SEC1_KEY_BYTES];

    if (xtouch_cert_generate_key(privateKey, sizeof(privateKey)) != 0)
    {
        ConsoleError.println(F("[XTouch][Provision] The key could not be made"));
        return false;
    }

    if (xtouch_cert_self_signed(provisionSsid, XTOUCH_AP_IP, privateKey, sizeof(privateKey),
                                 context->certificate, XTOUCH_CERT_PEM_MAX,
                                 context->privateKey, XTOUCH_CERT_KEY_PEM_MAX) != 0)
    {
        ConsoleError.println(F("[XTouch][Provision] The certificate could not be made"));
        return false;
    }

    if (!preferences.begin(XTOUCH_PROVISION_NAMESPACE, false))
    {
        return false;
    }

    size_t storedCertificate = preferences.putBytes(XTOUCH_PROVISION_KEY_CERTIFICATE,
                                                    context->certificate, strlen(context->certificate));
    size_t storedPrivate = preferences.putBytes(XTOUCH_PROVISION_KEY_PRIVATE,
                                                context->privateKey, strlen(context->privateKey));
    preferences.end();

    return storedCertificate == strlen(context->certificate) && storedPrivate == strlen(context->privateKey);
}

// Gives the text of the certificate and the key back to the chip.
//
// The secure side of the portal has them in the shapes of mbedTLS now, so
// the text is of no use to anybody. The connection of the printer wants
// every byte that the chip can give, and the memory of the chip is only in
// one piece at the start of the device.
static void provision_free_certificate_text(XTouchProvisionContext *context)
{
    if (context == NULL)
    {
        return;
    }

    delete[] context->certificate;
    delete[] context->privateKey;

    context->certificate = NULL;
    context->privateKey = NULL;
}

// Reads the request of the browser up to the end of its header.
//
// The body of the request is not part of the result: the caller reads it
// with the reader that suits the route. The certificate of the maker is
// bigger than the room of a request, so it cannot be read into the buffer of
// the request.
//
// Returns false when the browser says nothing for too long or when the
// header does not fit.
static bool provision_read_headers(XTouchTlsSession *session, char *buffer, size_t bufferLen,
                                   size_t *outLen, XTouchHttpRequest &request)
{
    size_t used = 0;
    uint32_t deadline = millis() + XTOUCH_PROVISION_TIMEOUT;

    while ((int32_t)(millis() - deadline) < 0)
    {
        XTouchHttpParse parse = xtouch_http_parse(buffer, used, request);

        if (parse == XTOUCH_HTTP_READY)
        {
            *outLen = used;
            return true;
        }

        if (parse == XTOUCH_HTTP_INVALID)
        {
            return false;
        }

        int got = xtouch_tls_read(session, (unsigned char *)buffer + used, bufferLen - 1 - used);

        if (got == MBEDTLS_ERR_SSL_WANT_READ || got == MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            delay(5);
            continue;
        }

        if (got <= 0)
        {
            return false;
        }

        used += (size_t)got;

        if (used >= bufferLen - 1)
        {
            return false;
        }
    }

    return false;
}

// Reads the body of the request into the buffer of the request.
//
// The bytes that are already in the buffer are the first ones of the body:
// the header of the request and the body of it often arrive in one piece.
//
// The body has a time of its own, like the header. A browser that stops in
// the middle of its body leaves the portal waiting for the rest of it, and
// the portal holds the room of the connection of the printer while it waits:
// the device then looks broken to everybody, and nobody can open the page any
// more. The wait is given up after the same time as the wait for the header.
//
// Returns false when the body does not fit, when the browser goes away
// before it is whole, or when the body does not come in time.
static bool provision_read_body(XTouchTlsSession *session, char *buffer, size_t bufferLen,
                                size_t used, const XTouchHttpRequest &request)
{
    if (request.headerLen + request.bodyLen > bufferLen)
    {
        return false;
    }

    size_t have = (used > request.headerLen) ? (used - request.headerLen) : 0;

    if (have > request.bodyLen)
    {
        have = request.bodyLen;
    }

    uint32_t deadline = millis() + XTOUCH_PROVISION_TIMEOUT;

    while (have < request.bodyLen)
    {
        if ((int32_t)(millis() - deadline) >= 0)
        {
            ConsoleError.println(F("[XTouch][Provision] The body of the request did not come in time"));
            return false;
        }

        int got = xtouch_tls_read(session, (unsigned char *)buffer + used, bufferLen - 1 - used);

        if (got == MBEDTLS_ERR_SSL_WANT_READ || got == MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            delay(5);
            continue;
        }

        if (got <= 0)
        {
            return false;
        }

        used += (size_t)got;
        have += (size_t)got;
    }

    return true;
}

// Writes bytes to the browser.
//
// The time is up when the browser does not read: the connection is given up
// then. Without this the portal waits for a browser that went away, and
// nobody can open the page any more.
//
// The time is given by the caller: the page of the setup may take a while on
// a weak network, and the stream of the screen may not — the browser of the
// stream is either there or it is gone.
static bool provision_write_bytes_within(XTouchTlsSession *session, const unsigned char *data,
                                          size_t len, uint32_t timeout)
{
    uint32_t deadline = millis() + timeout;
    size_t written = 0;

    while (written < len)
    {
        if ((int32_t)(millis() - deadline) >= 0)
        {
            return false;
        }

        // The page goes out in pieces of a size that the memory of the chip
        // can hold. A piece that is big asks the network of the device for a
        // room of its own size, and the memory of the chip is often in small
        // pieces when the printer is talking.
        size_t ask = len - written;

        if (ask > XTOUCH_PROVISION_WRITE_PIECE)
        {
            ask = XTOUCH_PROVISION_WRITE_PIECE;
        }

        int step = xtouch_tls_write(session, data + written, ask);

#ifdef XTOUCH_PROVISION_TRACE
        ConsoleError.printf("[TRACE] the write of the portal: at %u ms, %d bytes asked, the step is %d\n",
                            (unsigned)millis(), (int)(len - written), step);
#endif

        if (step == MBEDTLS_ERR_SSL_WANT_READ || step == MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            delay(5);
            continue;
        }

        if (step <= 0)
        {
            return false;
        }

        written += (size_t)step;
    }

    return true;
}

// Writes bytes to the browser with the time of the page of the setup.
static bool provision_write_bytes(XTouchTlsSession *session, const unsigned char *data, size_t len)
{
    return provision_write_bytes_within(session, data, len, XTOUCH_PROVISION_TIMEOUT);
}

// Sends a response to the browser. The header and the body are written one
// after the other, so the body does not have to be copied into a buffer of
// its own.
static bool provision_write_response(XTouchTlsSession *session, int code,
                                     const char *contentType, const char *body, size_t bodyLen)
{
    XTouchHttpResponse response;
    response.code = code;
    response.contentType = contentType;
    response.body = body;
    response.bodyLen = bodyLen;
    response.close = true;

    char header[256];
    size_t headerLen = xtouch_http_write_header(header, sizeof(header), response);

    if (headerLen == 0)
    {
        return false;
    }

    if (!provision_write_bytes(session, (const unsigned char *)header, headerLen))
    {
        return false;
    }

    return provision_write_bytes(session, (const unsigned char *)body, bodyLen);
}

// Sends the screen of the device to the browser as a stream of pieces.
//
// The pieces follow each other as long as the browser is watching. The
// portal serves one browser at a time, so the stream takes the portal for
// itself while it lasts. The browser closes the stream when the user walks
// away from it.
//
// Every piece carries the place of it on the screen and the colours of its
// pixels, so the browser puts the pieces together and shows the screen of
// the device as it is.
static void provision_stream_screen(XTouchTlsSession *session)
{
    if (!xtouch_mirror_begin())
    {
        provision_write_response(session, 500, "text/plain",
                                 "The screen of the device cannot be shown.", 38);
        return;
    }

    ConsoleInfo.println(F("[XTouch][Provision] The browser is watching the screen"));

    char header[160];
    size_t headerLen = xtouch_http_write_stream_header(header, sizeof(header),
                                                        "application/octet-stream");

    bool alive = headerLen > 0 &&
                 provision_write_bytes_within(session, (const unsigned char *)header, headerLen,
                                              XTOUCH_PROVISION_STREAM_TIMEOUT);

    // The browser clears its canvas: the screen is drawn again from the top,
    // so the canvas is filled with the pieces of that drawing.
    uint8_t message[XTOUCH_MIRROR_HEAD];

    xtouch_mirror_clear(message);

    alive = alive && provision_write_bytes_within(session, message, sizeof(message),
                                                   XTOUCH_PROVISION_STREAM_TIMEOUT);

    // The stream waits for the first piece of that drawing, but not for ever:
    // a screen that does not come is a screen of nothing, and the stream is
    // better than no stream.
    uint32_t firstDeadline = millis() + 3000;

    uint32_t lastPing = millis();

    bool sentSomething = false;

    while (alive)
    {
        size_t length = 0;
        const uint8_t *piece = xtouch_mirror_take(&length);

        if (piece != NULL)
        {
            uint32_t started = millis();

            alive = provision_write_bytes_within(session, piece, length,
                                                 XTOUCH_PROVISION_STREAM_TIMEOUT);

#ifdef XTOUCH_PROVISION_TRACE
            ConsoleError.printf("[TRACE] the piece of the screen: %u bytes, written: %d, in %u ms, dropped: %u\n",
                                (unsigned)length, alive ? 1 : 0,
                                (unsigned)(millis() - started),
                                (unsigned)xtouch_mirror_drops());
#endif

            xtouch_mirror_give_back(piece);

            sentSomething = true;
            lastPing = millis();

            // The device hands the pieces over at the speed of the network.
            // The radio of the device has one pipe and the connection of the
            // printer has to get through it as well.
            vTaskDelay(XTOUCH_PROVISION_SCREEN_PAUSE / portTICK_PERIOD_MS);
            continue;
        }

        // The browser is told that the device is still there. The write of it
        // is what finds out that a browser went away.
        if ((int32_t)(millis() - lastPing) >= XTOUCH_PROVISION_SCREEN_PING)
        {
            lastPing = millis();

            xtouch_mirror_ping(message);

            alive = provision_write_bytes_within(session, message, sizeof(message),
                                                 XTOUCH_PROVISION_STREAM_TIMEOUT);
            continue;
        }

        // The screen of the device never came: there is nothing to show.
        if (!sentSomething && (int32_t)(millis() - firstDeadline) >= 0)
        {
            break;
        }

        vTaskDelay(20 / portTICK_PERIOD_MS);
    }

    xtouch_mirror_end();

    ConsoleInfo.println(F("[XTouch][Provision] The browser stopped watching the screen"));
}

// The values the device knows, so the page of the portal can show them and
// the user only has to type what he wants to change.
//
// The passwords are never shown: an empty field keeps the password the
// device knows.
static void provision_current_fields(XTouchFormFields &fields)
{
    memset(&fields, 0, sizeof(fields));

    // The page shows what the device is doing now.
    //
    // The device runs on the settings that are in its memory, and the page
    // used to show the file of the settings. The two can be apart: the device
    // changed the source of the status without writing the file, and the page
    // showed a source that the device was not using. The user pressed SAVE,
    // and the page wrote the source that was shown over the source that was
    // working - and the status of the printer stopped coming.
    //
    // The page shows the memory of the device now, and the save writes the
    // memory and the file together, so the two cannot be apart any more.
    //
    // The name of the network is the one thing that is not in the memory: it
    // is in the file of the configuration, and the page offers the networks
    // that the radio found.
    if (xtouch_filesystem_exist(LittleFS, xtouch_paths_config))
    {
        DynamicJsonDocument document = xtouch_filesystem_readJson(LittleFS, xtouch_paths_config);

        xtouch_form_read_config(document, fields);
    }

    // The page shows the device that is running.
    //
    // The device runs on the settings that are in its memory, and the page is
    // built from them and not from the files: a page that shows an old file
    // is a page that lies.
    xtouch_form_from_config(fields, xTouchConfig);
}

// Writes the configuration the firmware reads at boot. The part of the
// printer that the form leaves empty is kept, so a device that is set up
// again does not forget its printer.
//
// The fields are not taken as a constant reference: the document has to
// copy the texts of the fields, and ArduinoJson only copies a text that is
// given as a "char *".
//
// When networkChanged is given, it says whether the network of the device
// changed: a device that changes its network has to join the new one, and
// the only honest way of doing that is to start again. Everything else can
// be taken by the device that is running.
static bool provision_save_config(XTouchFormFields &fields, bool *networkChanged)
{
    DynamicJsonDocument document(2048);

    File file = LittleFS.open(xtouch_paths_config);

    if (file)
    {
        DeserializationError error = deserializeJson(document, file);
        file.close();

        if (error)
        {
            ConsoleError.println(F("[XTouch][Provision] The old configuration is damaged"));
            return false;
        }
    }

    if (networkChanged != NULL)
    {
        const char *oldSsid = document[XTOUCH_FORM_SSID].as<const char *>();
        const char *oldPassword = document[XTOUCH_FORM_PASSWORD].as<const char *>();

        *networkChanged = xtouch_settings_network_changed(oldSsid, oldPassword,
                                                          fields.ssid, fields.password);

#ifdef XTOUCH_DEBUG_FORCE_RESTART
        // The build of the test always starts the device again, so that the
        // wait before the start can be seen on a device that stays on its
        // network. The build of the device that is shipped does not have
        // this.
        *networkChanged = true;
#endif
    }

    xtouch_form_build_config(fields, document);

    // The secrets go into the store of the secrets and leave the file: a
    // file of the filesystem can be read by a program that gets hold of
    // the flash of the device. A secret that cannot be stored stays in the
    // document, so a device with a broken store still reaches its printer.
    xtouch_secret_take_from_config(document);

    file = LittleFS.open(xtouch_paths_config, FILE_WRITE);

    if (!file)
    {
        ConsoleError.println(F("[XTouch][Provision] The configuration could not be written"));
        return false;
    }

    size_t written = serializeJson(document, file);
    file.close();

    if (written == 0)
    {
        ConsoleError.println(F("[XTouch][Provision] The configuration could not be written"));
        return false;
    }

    ConsoleInfo.println(F("[XTouch][Provision] The configuration was written"));
    return true;
}

// Writes the settings of the device: the source of the status comes from
// them.
//
// The settings that the form leaves empty are kept, so a device that is set
// up again does not forget the source it was using. A secret that is left
// empty keeps the secret the device knows as well.
static bool provision_save_settings(XTouchFormFields &fields)
{
    DynamicJsonDocument document(2048);

    File file = LittleFS.open(xtouch_paths_settings);

    if (file)
    {
        DeserializationError error = deserializeJson(document, file);
        file.close();

        if (error)
        {
            ConsoleError.println(F("[XTouch][Provision] The old settings are damaged"));
            return false;
        }
    }

    xtouch_form_build_settings(fields, document);

    // The secrets go into the store of the secrets and leave the file: a
    // file of the filesystem can be read by a program that gets hold of
    // the flash of the device. An empty field keeps the secret the device
    // knows: the field of the page is empty because the secret is not shown
    // in the page, and an empty field is not a wish to forget the secret.
    //
    // The secret is only taken away when the user asks for it with the
    // button of the store of the secrets.
    if (fields.bambuddyKey[0] != '\0')
    {
        xtouch_secret_put_in_settings(document, XTOUCH_SECRET_BAMBU_KEY, fields.bambuddyKey);
    }

    if (fields.brokerPassword[0] != '\0')
    {
        xtouch_secret_put_in_settings(document, XTOUCH_SECRET_BROKER_PASSWORD, fields.brokerPassword);
    }

    file = LittleFS.open(xtouch_paths_settings, FILE_WRITE);

    if (!file)
    {
        ConsoleError.println(F("[XTouch][Provision] The settings could not be written"));
        return false;
    }

    size_t written = serializeJson(document, file);
    file.close();

    if (written == 0)
    {
        ConsoleError.println(F("[XTouch][Provision] The settings could not be written"));
        return false;
    }

    ConsoleInfo.println(F("[XTouch][Provision] The settings were written"));
    return true;
}

// Reads from the socket of the browser.
static int provision_client_read(void *context, unsigned char *buffer, size_t length);

// Writes to the socket of the browser.
static int provision_client_write(void *context, const unsigned char *buffer, size_t length);

// Fills the list of the printers of the account, as the portal offers them.
//
// The printers are the ones the cloud told the device the last time it
// asked, so the portal can offer them without waiting for the cloud.
//
// Returns the number of printers found.
static int provision_portal_printers(XTouchPortalPrinter *printers, int max)
{
    if (printers == NULL || max <= 0)
    {
        return 0;
    }

    XTouchCloudDevice devices[XTOUCH_CLOUD_DEVICE_MAX];
    int deviceCount = xtouch_cloud_cached_devices(devices, XTOUCH_CLOUD_DEVICE_MAX);

    int printerCount = 0;

    for (int i = 0; i < deviceCount && printerCount < max; i++)
    {
        strncpy(printers[printerCount].id, devices[i].id, sizeof(printers[printerCount].id) - 1);
        strncpy(printers[printerCount].name, devices[i].name, sizeof(printers[printerCount].name) - 1);
        strncpy(printers[printerCount].model, devices[i].model, sizeof(printers[printerCount].model) - 1);
        printers[printerCount].id[sizeof(printers[printerCount].id) - 1] = '\0';
        printers[printerCount].name[sizeof(printers[printerCount].name) - 1] = '\0';
        printers[printerCount].model[sizeof(printers[printerCount].model) - 1] = '\0';
        printerCount++;
    }

    return printerCount;
}

// Puts the networks the scan found into the list of the portal.
//
// The same name can be on more than one access point: only the strongest one
// is kept, so the list has no duplicates. The network of the device itself
// is left out: the user does not want to join it.
//
// The scan is done with the library of Arduino and it waits for the result.
// The library keeps the state of the scan and the list of the networks, and
// that state is thrown away when the network of the device changes. When
// the scan is left to itself in the background, the list is often empty.
// Waiting for the result is the way that works.
//
// The scan runs in the task of the networks, so the page of the portal is
// served while the device is looking around.
//
// Returns the number of networks in the list.
static int provision_networks_collect(void)
{
    // The state of an earlier scan is thrown away first: a scan that was
    // left half done would stop the new one from starting.
    WiFi.scanDelete();

#ifdef XTOUCH_PROVISION_TRACE
    uint32_t scanStarted = millis();

    ConsoleError.printf("[TRACE] the look for the networks starts at %u ms, the radio: %d, %d dBm\n",
                        (unsigned)scanStarted, (int)WiFi.status(), (int)WiFi.RSSI());
#endif

    int found = WiFi.scanNetworks(false, true, XTOUCH_PROVISION_SCAN_PASSIVE, XTOUCH_PROVISION_SCAN_DWELL);

#ifdef XTOUCH_PROVISION_TRACE
    ConsoleError.printf("[TRACE] the look for the networks is over at %u ms, it took %d ms, %d networks, the radio: %d, %d dBm\n",
                        (unsigned)millis(), (int)(millis() - scanStarted), (int)found,
                        (int)WiFi.status(), (int)WiFi.RSSI());
#endif

    if (found <= 0)
    {
        ConsoleError.println(F("[XTouch][Provision] The networks could not be looked for"));
        return provisionNetworkCount;
    }

    XTouchPortalNetwork found_networks[XTOUCH_PORTAL_NETWORKS_MAX];

    memset(found_networks, 0, sizeof(found_networks));

    int count = 0;

    for (int i = 0; i < found && count < XTOUCH_PORTAL_NETWORKS_MAX; i++)
    {
        String name = WiFi.SSID(i);

        // A network without a name is a hidden one: the user cannot choose
        // it out of a list.
        if (name.length() == 0 || name.length() >= (int)sizeof(found_networks[count].name))
        {
            continue;
        }

        if (name == String(provisionSsid))
        {
            // The network of the device itself.
            continue;
        }

        int signal = WiFi.RSSI(i);
        int percent = 0;

        if (signal > -30)
        {
            percent = 100;
        }
        else if (signal > -100)
        {
            percent = (signal + 100) * 100 / 70;
        }

        bool known = false;

        for (int j = 0; j < count; j++)
        {
            if (name == String(found_networks[j].name))
            {
                known = true;

                // The stronger one of the two is the one that is kept.
                if (percent > found_networks[j].signal)
                {
                    found_networks[j].signal = percent;
                }
                break;
            }
        }

        if (known)
        {
            continue;
        }

        strncpy(found_networks[count].name, name.c_str(), sizeof(found_networks[count].name) - 1);
        found_networks[count].name[sizeof(found_networks[count].name) - 1] = '\0';
        found_networks[count].signal = percent;
        found_networks[count].locked = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
        count++;
    }

    // The strongest network comes first: it is the one the device has the
    // best chance of reaching.
    for (int i = 1; i < count; i++)
    {
        XTouchPortalNetwork current = found_networks[i];
        int j = i - 1;

        while (j >= 0 && found_networks[j].signal < current.signal)
        {
            found_networks[j + 1] = found_networks[j];
            j--;
        }

        found_networks[j + 1] = current;
    }

    // The list is changed in one go, so the page of the portal never shows
    // half of a list.
    if (provisionNetworksMutex != NULL)
    {
        xSemaphoreTake(provisionNetworksMutex, portMAX_DELAY);
    }

    memcpy(provisionNetworks, found_networks, sizeof(provisionNetworks));
    provisionNetworkCount = count;

    if (provisionNetworksMutex != NULL)
    {
        xSemaphoreGive(provisionNetworksMutex);
    }

    // The names of the networks are broadcast in the clear, so they can be
    // written down. The list is only useful when it is not empty.
    if (count > 0)
    {
        ConsoleInfo.printf("[XTouch][Provision] %d networks around the device\n", count);

        for (int i = 0; i < count; i++)
        {
            ConsoleInfo.printf("  %s (%d%%)\n", provisionNetworks[i].name, provisionNetworks[i].signal);
        }
    }

    return count;
}

// The task that looks for the networks around the device.
//
// The scan takes a few seconds: the radio has to be on every channel of the
// band, and it cannot receive anything while it is there. A device that
// scans every few seconds is deaf every few seconds, and the page of the
// portal does not open when the phone tries in the wrong moment.
//
// So the device scans when it starts and when the user asks for it. The
// list of the networks does not change from one minute to the next, and the
// user can ask for a new one with the button on the page.
// The task that looks for the networks around the device.
//
// The task does one scan and then goes away. The stack of the task is a
// piece of the memory of the chip, and the connection of the printer wants
// that piece more than the task does: the printer speaks TLS, and a
// connection of TLS cannot be made out of small pieces of memory.
static void provision_networks_task(void *parameter)
{
    (void)parameter;

    if (provisionRunning)
    {
        provisionScanRunning = true;

        provision_networks_collect();

        provisionScanRunning = false;
        provisionScanCount++;
    }

    // The task is gone, so the stack of the task goes back to the chip and
    // the flag that says the task is there goes down with it.
    provisionScanTaskAlive = false;

    vTaskDelete(NULL);
}

// Makes the task that looks for the networks around the device.
//
// The task is made for the scan and goes away after it, so the memory of
// the chip is free again for the connection of the printer.
static void provision_scan_start(void)
{
    if (provisionScanTaskAlive)
    {
        // A task is already there. It does the scan that was asked for.
        return;
    }

    provisionScanTaskAlive = true;

    // The stack of the task is in the memory that is always there, and not
    // in the memory of the chip: the connection of the printer wants the
    // memory of the chip in one piece, and the scan cannot have a share of
    // it. See XTOUCH_PROVISION_SCAN_STACK.
    static StaticTask_t scanControl;
    static StackType_t scanStack[XTOUCH_PROVISION_SCAN_STACK / sizeof(StackType_t)];

    TaskHandle_t scanTask = xTaskCreateStatic(provision_networks_task, "provision_networks",
                                               XTOUCH_PROVISION_SCAN_STACK, NULL, 1,
                                               scanStack, &scanControl);

    if (scanTask == NULL)
    {
        provisionScanTaskAlive = false;

        ConsoleError.println(F("[XTouch][Provision] The networks cannot be looked for"));
    }
}

// Says that the printer was tried at, or that there is no printer to try at.
//
// The portal waits for this before it looks for the networks around the
// device.
void xtouch_provision_printer_tried(void)
{
    provisionPrinterTried = true;
}

// Waits until the printer was tried at, or until the time is over.
//
// The wait is short: a printer that does not answer must not hold the
// networks of the page back for ever.
void xtouch_provision_wait_for_printer(uint32_t timeoutMs)
{
    uint32_t deadline = millis() + timeoutMs;

    while (!provisionPrinterTried && (int32_t)(millis() - deadline) < 0)
    {
        vTaskDelay(20 / portTICK_PERIOD_MS);
    }
}

// Waits for the list of the networks to be ready.
//
// The page is served with the list that is there. When the user asks for a
// new list, the page waits for the scan that was asked for, so the list on
// the page is the new one.
static void provision_scan_wait(void)
{
    uint32_t deadline = millis() + (XTOUCH_PROVISION_SCAN_TIMEOUT + 2000);

    while (provisionScanRunning && (int32_t)(millis() - deadline) < 0)
    {
        vTaskDelay(50 / portTICK_PERIOD_MS);
    }
}

// Asks for the networks around the device to be looked for, and waits for
// the list that comes with it.
static void provision_scan_ask(void)
{
    uint32_t count = provisionScanCount;

    provision_scan_start();

    uint32_t deadline = millis() + (XTOUCH_PROVISION_SCAN_TIMEOUT + 2000);

    while (provisionScanCount == count && (int32_t)(millis() - deadline) < 0)
    {
        vTaskDelay(50 / portTICK_PERIOD_MS);
    }
}

// Waits for the first look for the networks, so the page has a list of them
// when it is opened.
static void provision_scan_wait_first(void)
{
    uint32_t deadline = millis() + (XTOUCH_PROVISION_SCAN_TIMEOUT + 2000);

    while (provisionScanCount == 0 && (int32_t)(millis() - deadline) < 0)
    {
        vTaskDelay(50 / portTICK_PERIOD_MS);
    }
}

// Serves one request of the browser.
//
// The page of the portal and the shadow of the screen share one piece of
// memory, and that piece is only taken while a browser is being served.
//
// The printer talks to the device over a connection of its own, and that
// connection wants the memory of the chip in one piece. A portal that holds
// its page all the time leaves the printer with a heap of small pieces, and
// the printer cannot make its reader out of small pieces. The page is
// therefore given back as soon as the browser is gone.
static void provision_serve_request(XTouchProvisionContext *context, WiFiClient &client);

// Sends the pieces of the page that wait in the buffer.
static bool provision_page_flush(XTouchProvisionContext *provision);

// Gives the room of the chip back.
//
// The room of the chip belongs to the printer and to the questions of the
// device to the internet. The portal takes it for the handshake of a browser,
// because the handshake is the moment when the library of TLS asks for its
// pieces and the memory of the chip is in small pieces then.
//
// The room is given back as soon as the connection is made. The page of the
// portal needs nothing more from the memory of the chip: its socket is the
// only thing it uses from now on. The questions of the device to the internet
// can take the room again while the page is still open.
//
// The connection with the printer is a different matter, and it is not given
// back here. The printer is on hold for the whole visit (see the hold in the
// task of the portal): an open connection of the printer and the handshake of
// a browser do not fit in the memory of the chip at the same time, so the
// printer is closed while a browser is here and made again when it is gone.
// The room of the chip and the connection of the printer are two different
// things, and they are given back at two different moments.
static void provision_room_give(void)
{
    if (!provisionRoomHeld)
    {
        return;
    }

    provisionRoomHeld = false;
    xtouch_client_lock_give();
}

// Serves one browser with the secure connection that is already made.
static void provision_serve_browser(XTouchProvisionContext *context, WiFiClient &client)
{
    XTouchTlsTransport transport;
    transport.read = provision_client_read;
    transport.write = provision_client_write;
    transport.context = &client;

    // The context of the connection is made here, when the browser comes.
    //
    // The certificate of the device and its key were read out of the memory
    // of the chip when the portal was prepared; only the two pieces of
    // sixteen kilobytes of the handshake are new.
    int started = xtouch_tls_connect(&context->session, transport);

    xtouch_heap_trace("the browser is asked for");

    if (started != 0)
    {
        ConsoleError.printf("[XTouch][Provision] The secure connection could not be started: %d\n", started);
        return;
    }

    uint32_t deadline = millis() + XTOUCH_PROVISION_HANDSHAKE_TIMEOUT;
    int result = 0;

    while ((int32_t)(millis() - deadline) < 0)
    {
        uint32_t before = millis();

        result = xtouch_tls_handshake(&context->session);

#ifdef XTOUCH_PROVISION_TRACE
        ConsoleError.printf("[TRACE] the handshake of the browser: %d, %d bytes to read, %u ms\n",
                            result, (int)context->session.ssl.in_left,
                            (unsigned)(millis() - before));
#endif

        if (result == 0)
        {
            break;
        }

        if (result != MBEDTLS_ERR_SSL_WANT_READ && result != MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            ConsoleError.printf("[XTouch][Provision] The secure connection failed: %d\n", result);
            xtouch_tls_disconnect(&context->session);
            return;
        }

        delay(5);
    }

    if (result != 0)
    {
        ConsoleError.println(F("[XTouch][Provision] The secure connection was not made in time"));
        xtouch_tls_room_report("the browser");
        xtouch_tls_disconnect(&context->session);
        return;
    }

    ConsoleInfo.println(F("[XTouch][Provision] The browser is there"));

    // The room of the chip is given back.
    //
    // The secure connection is made, and the page needs nothing more from the
    // memory of the chip. The room goes back so that the questions of the
    // device to the internet do not wait for the whole visit.
    //
    // The printer does not take the room back here: the printer is on hold for
    // the whole visit (an open connection of the printer and the handshake of
    // the browser do not fit in the memory of the chip at the same time), and
    // it is made again when the browser is gone. See the hold and the resume
    // in the task of the portal.
    provision_room_give();

    // What the room of the chip did during the handshake of the browser.
    //
    // The handshake is the moment when the library of TLS asks for its pieces,
    // and the memory of the chip is in bits then. The room of the chip is
    // there for that, and this is the number that says whether it was enough.
    xtouch_tls_room_report("the browser");

#ifdef XTOUCH_PROVISION_TRACE
    // How much of the stack of the task was left after the handshake.
    //
    // The handshake of TLS is the deepest thing this task does, and the
    // number says whether the stack is big enough; a number of zero means it
    // was not.
    ConsoleError.printf("[TRACE] the stack of the task of the portal after the handshake: %u bytes free\n",
                        (unsigned)uxTaskGetStackHighWaterMark(provisionTask));
#endif

    provision_serve_request(context, client);

#ifdef XTOUCH_PROVISION_TRACE
    ConsoleError.printf("[TRACE] the stack of the task of the portal after the page: %u bytes free\n",
                        (unsigned)uxTaskGetStackHighWaterMark(provisionTask));
#endif
}

// Serves one browser.
static void provision_serve(XTouchProvisionContext *context, WiFiClient &client)
{
    // The socket gets a time of its own.
    //
    // A browser that goes away in the middle of the page leaves a socket
    // that is not read any more. Without a time on the socket, the write of
    // the page waits for it for ever and the portal is closed for everybody.
    client.setTimeout(XTOUCH_PROVISION_SOCKET_TIMEOUT);

    // The socket does not wait for the answer of the other end before it lets
    // the next small piece out.
    //
    // The page of the portal goes out in pieces, and the network holds a small
    // piece back until the answer of the other end comes. The answer of a
    // phone may take a whole breath, and the page would take a quarter of a
    // minute to arrive. The pieces are gathered in a buffer of their own, so
    // they are not small — but the socket may as well send them at once.
    //
    // There is a second reason, and it is the important one: when the socket
    // waits, the network of the device asks the memory of the chip for a room
    // of the size of a whole packet, and the memory of the chip is often in
    // small pieces when the printer is talking. A piece that does not fit in
    // the memory is not sent at all, and the portal never answers.
    client.setNoDelay(true);

#ifdef XTOUCH_PROVISION_TRACE
    {
        int nodelay = -1;
        socklen_t nodelayLength = sizeof(nodelay);

        getsockopt(client.fd(), IPPROTO_TCP, TCP_NODELAY, &nodelay, &nodelayLength);
        ConsoleError.printf("[TRACE] the socket of the browser: %d, nodelay is %d\n",
                            client.fd(), nodelay);
    }
#endif

    // The printer is on hold while the page is open.
    //
    // The connection of the printer and the handshake of the browser do not
    // fit in the memory of the chip at the same time: an open connection of
    // the printer leaves the biggest piece of the memory of the chip at 2292
    // bytes, and the handshake of a browser needs a great deal more in one
    // piece. The printer was therefore closed when the browser came (see the
    // hold in the task of the portal), and it is made again when the browser
    // is gone.
    //
    // This flag says the same thing to the watch of the printer from the
    // other side: while the page is being served, the watch does not make a
    // try at the printer, because the try would want the room of the chip
    // that the browser is using. The printer is quiet on purpose, and the
    // page is served in the memory that the quiet leaves.
    provisionServing = true;

    provision_serve_browser(context, client);

    provisionServing = false;

    xtouch_heap_trace("the page is done");
}

// Sends the pieces of the page that wait in the buffer.
static bool provision_page_flush(XTouchProvisionContext *provision)
{
    if (provision == NULL || provision->pageBuffer == NULL || provision->pageBufferLen == 0)
    {
        return true;
    }

    size_t length = provision->pageBufferLen;
    provision->pageBufferLen = 0;

    return provision_write_bytes(&provision->session, (const unsigned char *)provision->pageBuffer, length);
}

// Writes a piece of the page to the browser.
//
// The page is written as it is built: the memory of the chip is small, and
// the page of the portal does not fit beside the connection of the browser.
//
// The pieces are gathered in a buffer of their own, so the page goes out in a
// few big pieces instead of two hundred small ones. The network of the user
// waits for the answer of the other end before it lets the next small piece
// out, and a page of small pieces takes a quarter of a minute.
static bool provision_page_write(void *context, const char *data, size_t length)
{
    XTouchProvisionContext *provision = (XTouchProvisionContext *)context;

    if (provision == NULL || data == NULL)
    {
        return false;
    }

    if (provision->pageBuffer == NULL)
    {
        // There is no room for the buffer: the pieces go out one by one.
        return provision_write_bytes(&provision->session, (const unsigned char *)data, length);
    }

    size_t at = 0;

    while (at < length)
    {
        size_t room = XTOUCH_PROVISION_PAGE_BUFFER - provision->pageBufferLen;
        size_t take = length - at;

        if (take > room)
        {
            take = room;
        }

        memcpy(provision->pageBuffer + provision->pageBufferLen, data + at, take);
        provision->pageBufferLen += take;
        at += take;

        if (provision->pageBufferLen == XTOUCH_PROVISION_PAGE_BUFFER)
        {
            if (!provision_page_flush(provision))
            {
                return false;
            }
        }
    }

    return true;
}

// Starts a page for the browser.
//
// The page has no length of its own: the body of the answer ends when the
// connection is closed, which is the way the stream of the screen of the
// device works as well.
//
// The pieces of the page that wait in the buffer go out first, so the header
// of the page is really the first thing the browser gets.
static bool provision_write_page(XTouchProvisionContext *provision, const char *contentType)
{
    if (!provision_page_flush(provision))
    {
        return false;
    }

    char header[256];
    size_t headerLen = xtouch_http_write_stream_header(header, sizeof(header), contentType);

    if (headerLen == 0)
    {
        return false;
    }

    return provision_write_bytes(&provision->session, (const unsigned char *)header, headerLen);
}

// Starts a page for the browser that has a code of its own.
//
// It is the same page as the one above, with the code of the answer: a page
// that says that something went wrong is a page with the code 400, and the
// browser has to be told that.
static bool provision_write_page_code(XTouchProvisionContext *provision, int code, const char *contentType)
{
    if (!provision_page_flush(provision))
    {
        return false;
    }

    char header[256];
    size_t headerLen = xtouch_http_write_stream_header_code(header, sizeof(header), code, contentType);

    if (headerLen == 0)
    {
        return false;
    }

    return provision_write_bytes(&provision->session, (const unsigned char *)header, headerLen);
}

// Writes the page that says something went wrong.
//
// The page is written as it is made: the style of the portal does not fit in
// the small buffer of a page that is built in one piece.
static void provision_write_error_page(XTouchProvisionContext *provision, int code, const char *message)
{
    provision_write_page_code(provision, code, "text/html; charset=utf-8");
    xtouch_ams_page_error_to(provision_page_write, provision, message);
    provision_page_flush(provision);
}

// Gives the certificate of the user to the device.
//
// The body of the request is the certificate itself, in the text form. The
// body is bigger than the room of a request, so it is read into the memory of
// the chip and given to the file of the device from there.
//
// A body that is not a certificate is refused, and the certificate the
// device had is kept: the user can try again with another file.
static void provision_certificate_upload(XTouchProvisionContext *context, const char *buffer,
                                         size_t used, const XTouchHttpRequest &request)
{
    if (request.bodyLen > XTOUCH_CERTIFICATE_MAX)
    {
        provision_write_page_code(context, 400, "application/json");
        xtouch_portal_json_error_to(provision_page_write, context,
                                    "The certificate is too big for the device.");
        return;
    }

    // The room of the certificate is the room of the body and not more.
    //
    // The memory of the chip is wanted by the connection of the browser and
    // by the questions of the device at the same time, and four kilobytes
    // that are not needed are four kilobytes that are missing somewhere
    // else.
    char *pem = (char *)malloc(request.bodyLen + 1);

    if (pem == NULL)
    {
        provision_write_page_code(context, 500, "application/json");
        xtouch_portal_json_error_to(provision_page_write, context,
                                    "There was no room for the certificate.");
        return;
    }

    // The bytes of the body that are already in the buffer of the request.
    size_t length = 0;
    size_t have = (used > request.headerLen) ? (used - request.headerLen) : 0;

    if (have > request.bodyLen)
    {
        have = request.bodyLen;
    }

    memcpy(pem, buffer + request.headerLen, have);
    length = have;

    // The rest of the body.
    while (length < request.bodyLen)
    {
        size_t want = request.bodyLen - length;

        int got = xtouch_tls_read(&context->session, (unsigned char *)pem + length, want);

        if (got == MBEDTLS_ERR_SSL_WANT_READ || got == MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            delay(5);
            continue;
        }

        if (got <= 0)
        {
            break;
        }

        length += (size_t)got;
    }

    pem[length] = '\0';

    if (length != request.bodyLen)
    {
        free(pem);

        provision_write_page_code(context, 400, "application/json");
        xtouch_portal_json_error_to(provision_page_write, context,
                                    "The certificate did not arrive whole.");
        return;
    }

    if (!xtouch_certificate_pem_valid(pem, length))
    {
        free(pem);

        provision_write_page_code(context, 400, "application/json");
        xtouch_portal_json_error_to(provision_page_write, context,
                                    "That is not a certificate. The file is a text file "
                                    "that begins with -----BEGIN CERTIFICATE-----.");
        return;
    }

    bool stored = xtouch_certificate_store(pem, length);

    free(pem);

    xtouch_heap_trace("the certificate of the user is stored");

    if (!stored)
    {
        provision_write_page_code(context, 500, "application/json");
        xtouch_portal_json_error_to(provision_page_write, context,
                                    "The certificate could not be written.");
        return;
    }

    // The certificate is tried on the printer of the user, so the user knows
    // right away whether it is the certificate of his own BambuBuddy.
    //
    // The question is made in the background. The handshake of TLS wants
    // twenty kilobytes of the memory of the chip, and the page of the setup
    // is there with its own connection: a third connection of TLS does not
    // fit in the memory of the chip, and the connection of the browser dies
    // when it does not.
    // The certificate is not tried here.
    //
    // A handshake of TLS wants twenty kilobytes of the memory of the chip in
    // one piece, and the page of the setup holds a connection of its own
    // while it answers. The question is made by the test of the printer
    // section, which is made in the background and has the room it needs.
    // The device itself asks the printer with the certificate when it makes
    // its own connection.
    provision_write_page_code(context, 200, "application/json");
    xtouch_portal_json_message_to(provision_page_write, context, true,
                                  "The certificate is with the device. The device uses it for your "
                                  "printer from now on. The test of the printer section says "
                                  "whether the printer takes it.");
}

// The user forgets the certificate of the user.
//
// The device goes back to taking every certificate for the right one.
static void provision_certificate_remove(XTouchProvisionContext *context)
{
    xtouch_certificate_forget();

    provision_write_page_code(context, 200, "application/json");
    xtouch_portal_json_message_to(provision_page_write, context, true,
                                  "The certificate is forgotten. The device takes every certificate "
                                  "for the right one.");
}

// Serves the request of the browser.
//
// The page of the portal is written to the browser as it is built, so it does
// not need a piece of memory of its own. The shadow of the screen lives in
// the room of the portal.
// Reads the fields of the form out of the body of a request.
//
// The fields of the form are the same everywhere the form is used: the page
// stores them, and the page tests them. The reading of the fields is here
// and not in the places that use them, so the two cannot go apart.
static void provision_read_form_fields(const char *body, size_t bodyLen, XTouchFormFields &fields)
{
    // The name of the network is read here as well: every route that asks
    // the device about the form has to see the whole form. The route of the
    // save read it by itself, and the route of the test did not: the test of
    // the network said that the network had no name while the page showed
    // one.
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_SSID, fields.ssid, sizeof(fields.ssid));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_PASSWORD, fields.password, sizeof(fields.password));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_HOST, fields.host, sizeof(fields.host));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_ACCESS_CODE, fields.accessCode, sizeof(fields.accessCode));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_SERIAL, fields.serial, sizeof(fields.serial));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_MODEL, fields.model, sizeof(fields.model));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_OTA_URL, fields.otaUrl, sizeof(fields.otaUrl));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_CLOUD_REGION, fields.cloudRegion, sizeof(fields.cloudRegion));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_CLOUD_EMAIL, fields.cloudEmail, sizeof(fields.cloudEmail));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_CLOUD_PASSWORD, fields.cloudPassword, sizeof(fields.cloudPassword));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_CLOUD_PRINTER, fields.cloudPrinter, sizeof(fields.cloudPrinter));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_DATA_SOURCE, fields.dataSource, sizeof(fields.dataSource));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_BAMBUDDY_URL, fields.bambuddyUrl, sizeof(fields.bambuddyUrl));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_BAMBUDDY_KEY, fields.bambuddyKey, sizeof(fields.bambuddyKey));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_BROKER_HOST, fields.brokerHost, sizeof(fields.brokerHost));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_BROKER_PORT, fields.brokerPort, sizeof(fields.brokerPort));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_BROKER_USER, fields.brokerUser, sizeof(fields.brokerUser));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_BROKER_PASSWORD, fields.brokerPassword, sizeof(fields.brokerPassword));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_TOPIC_PREFIX, fields.topicPrefix, sizeof(fields.topicPrefix));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_REMOTE_SERIAL, fields.remoteSerial, sizeof(fields.remoteSerial));
    xtouch_form_get(body, bodyLen, XTOUCH_FORM_STATUS_TOPIC, fields.statusTopic, sizeof(fields.statusTopic));
}

static void provision_serve_request(XTouchProvisionContext *context, WiFiClient &client)
{
    char request[XTOUCH_PROVISION_REQUEST_MAX];
    size_t requestLen = 0;
    XTouchHttpRequest parsed;

    if (!provision_read_headers(&context->session, request, sizeof(request), &requestLen, parsed))
    {
        xtouch_tls_disconnect(&context->session);
        return;
    }

    // The browser asks whether it may send the body.
    //
    // A browser that sends a certificate of more than a kilobyte asks first.
    // The device has to answer, or the browser waits a whole second and
    // sends the body anyway - and a browser that is answered with something
    // else than what it asked for gives up on the whole request, and the
    // answer of the device is never read.
    if (parsed.method == XTOUCH_HTTP_POST &&
        xtouch_http_wants_continue(request, parsed.headerLen))
    {
        static const char goOn[] = "HTTP/1.1 100 Continue\r\n\r\n";

        if (!provision_write_bytes(&context->session, (const unsigned char *)goOn,
                                   sizeof(goOn) - 1))
        {
            xtouch_tls_disconnect(&context->session);
            return;
        }
    }

    // The certificate of the maker has a body of its own.
    //
    // The body of the request is the certificate itself, and it is bigger
    // than the room of a request: it is read into the memory of the chip and
    // not into the buffer of the request.
    if (parsed.method == XTOUCH_HTTP_POST && strcmp(parsed.path, "/certificate") == 0)
    {
        provision_certificate_upload(context, request, requestLen, parsed);

        // The last pieces of the answer go out now, and the connection is
        // closed in a proper way.
        //
        // A connection that is closed without the answer in it is a
        // connection that the browser sees as a broken one: the answer is
        // lost, and the browser says that nothing came.
        provision_page_flush(context);
        xtouch_tls_disconnect(&context->session);
        return;
    }

    if (parsed.method == XTOUCH_HTTP_POST && strcmp(parsed.path, "/certificate/remove") == 0)
    {
        provision_certificate_remove(context);
        provision_page_flush(context);
        xtouch_tls_disconnect(&context->session);
        return;
    }

    if (!provision_read_body(&context->session, request, sizeof(request), requestLen, parsed))
    {
        xtouch_tls_disconnect(&context->session);
        return;
    }

    const char *body = request + parsed.headerLen;
    size_t bodyLen = parsed.bodyLen;

    if (parsed.method == XTOUCH_HTTP_GET && strcmp(parsed.path, "/screen") == 0)
    {
        // The screen of the device, as a stream of pieces.
        //
        // The pieces follow each other as long as the browser is watching.
        // Every piece says where it is on the screen and holds the colours of
        // its pixels: red in the highest five bits, green in the six in the
        // middle and blue in the lowest five.
        //
        // The room of the pieces is taken here and not with the browser: it is
        // a room of eight kilobytes, and the browser that only looks at the
        // page does not need it. The printer gave its room up for the
        // browser, so there is room for it.
        provision_stream_screen(&context->session);
    }
    else if (parsed.method == XTOUCH_HTTP_GET && strcmp(parsed.path, "/mirror") == 0)
    {
        // The screen of the device has a page of its own.
        //
        // The screen is a picture and not a part of the setup, so it does
        // not sit in a section of the setup: the page of the setup stays
        // small without it, and the picture gets the whole page.
        if (!provision_write_page(context, "text/html; charset=utf-8"))
        {
            ConsoleError.println(F("[XTouch][Provision] The page could not be written"));
        }
        else
        {
            xtouch_portal_mirror_page_to(provision_page_write, context, provisionSsid);
        }
    }
    else if (parsed.method == XTOUCH_HTTP_GET &&
        (strcmp(parsed.path, "/") == 0 || strcmp(parsed.path, "/scan") == 0))
    {
        if (strcmp(parsed.path, "/scan") == 0)
        {
            // The user asks for the networks around the device to be looked
            // for again. The radio cannot receive anything while it is
            // looking, so the page waits for the list.
            provision_scan_ask();
        }
        else if (!xtouch_provision_on_network())
        {
            // The device has no network of its own, so the radio is not
            // carrying anything and the look around costs the page nothing
            // but the seconds it takes. The page waits for the list, because
            // the user needs the list to give the device a network.
            provision_scan_wait_first();
        }
        else
        {
            // The device is on the network of the user and the radio carries
            // the connection of the printer. The page does not wait for a
            // look around: the look takes the radio for itself for a few
            // seconds, and the user is waiting for the page.
            //
            // The list of the networks is there when the device looked around
            // before, and the user can ask for a new one with the link under
            // the list.
        }

        XTouchFormFields current;
        provision_current_fields(current);

        // The printers of the account, as the cloud told them the last time
        // the device asked.
        XTouchPortalPrinter printers[XTOUCH_PORTAL_PRINTERS_MAX];
        int printerCount = provision_portal_printers(printers, XTOUCH_PORTAL_PRINTERS_MAX);

        // The password of the network of the device is only of use when the
        // phone has to join that network first. When the device is on the
        // network of the user, the phone is most likely on it too, and the
        // password is not shown at all.
        const char *password = xtouch_provision_on_network() ? "" : provisionPassword;

        // The address of the portal and the name of the network the device
        // is on.
        char url[48] = "";
        char network[XTOUCH_AP_SSID_MAX + 1] = "";

        xtouch_provision_url(url, sizeof(url));
        xtouch_provision_network(network, sizeof(network));

        // The list of the networks is read while the lock is held, so the
        // page never shows half of a list.
        if (provisionNetworksMutex != NULL)
        {
            xSemaphoreTake(provisionNetworksMutex, portMAX_DELAY);
        }

        // The list of the networks is copied while the lock is held, so the
        // page never shows half of a list. The page itself is written to the
        // browser as it is built: the memory of the chip is small, and the
        // page of eighteen kilobytes does not fit beside the connection of
        // the browser.
        XTouchPortalNetwork networks[XTOUCH_PORTAL_NETWORKS_MAX];
        int networkCount = provisionNetworkCount;

        memcpy(networks, provisionNetworks, sizeof(networks));

        if (provisionNetworksMutex != NULL)
        {
            xSemaphoreGive(provisionNetworksMutex);
        }

        // The certificate of the user, as the device has it.
        //
        // The page says what the device has, so the user knows whether he
        // has to give a certificate at all. The certificate itself is not
        // shown: it is a long text of letters and numbers that says nothing
        // to the eye of the user, and it is not a secret either.
        char certificateState[192] = "";

        if (xtouch_certificate_present())
        {
            snprintf(certificateState, sizeof(certificateState),
                     "Your certificate is with the device.");

            if (xtouch_certificate_refused(XTOUCH_CERTIFICATE_PRINTER,
                                           XTOUCH_CERTIFICATE_SLOT_USER))
            {
                // The printer did not accept the certificate. The device does
                // not talk to a printer whose certificate it cannot check, so
                // the printer is away: the user has to know, and the user has
                // to know that the certificate is the reason.
                size_t used = strlen(certificateState);

                snprintf(certificateState + used, sizeof(certificateState) - used,
                         " The printer did not take it: the device does not talk to the "
                         "printer until it has a certificate it trusts.");
            }
            else if (xtouch_certificate_taken(XTOUCH_CERTIFICATE_PRINTER,
                                              XTOUCH_CERTIFICATE_SLOT_USER))
            {
                size_t used = strlen(certificateState);

                snprintf(certificateState + used, sizeof(certificateState) - used,
                         " The printer took it.");
            }
            else
            {
                // The device has the certificate but has not asked the
                // printer yet. The user has to know that the certificate is
                // there and not used: the test of the printer section asks
                // the printer.
                size_t used = strlen(certificateState);

                snprintf(certificateState + used, sizeof(certificateState) - used,
                         " The printer has not been asked yet: the test of the printer "
                         "section asks it.");
            }
        }
        else
        {
            snprintf(certificateState, sizeof(certificateState),
                     "The device has no certificate: it does not talk to the printer "
                     "until it has one it trusts. Give it the certificate of your "
                     "printer below.");
        }

        bool pageWritten = provision_write_page(context, "text/html; charset=utf-8") &&
                           xtouch_portal_page_to(provision_page_write, context,
                                                 provisionSsid, network, password,
                                                 url, &current,
                                                 printers, printerCount, xtouch_cloud_paired_id(),
                                                 networks, networkCount, certificateState);

        if (!pageWritten)
        {
            ConsoleError.println(F("[XTouch][Provision] The page could not be written"));
        }
    }
    else if (parsed.method == XTOUCH_HTTP_GET && strcmp(parsed.path, "/ams/list") == 0)
    {
        // The choices of the filament, one level at a time, as the browser
        // reads them.
        //
        // The browser asks for the slots, then for the kinds of material,
        // then for the profiles of a kind and then for the colours of a
        // profile. The page of the device stays small, and the choice is
        // made in the page the user is already in.
        char unitText[16] = "";
        char slotText[16] = "";
        char kindText[16] = "";
        char profileText[16] = "";
        char ownText[16] = "";

        size_t queryLen = strlen(parsed.query);

        bool haveUnit = xtouch_form_get(parsed.query, queryLen, XTOUCH_AMS_FORM_UNIT,
                                        unitText, sizeof(unitText));
        xtouch_form_get(parsed.query, queryLen, XTOUCH_AMS_FORM_SLOT, slotText, sizeof(slotText));
        xtouch_form_get(parsed.query, queryLen, XTOUCH_AMS_FORM_KIND, kindText, sizeof(kindText));
        xtouch_form_get(parsed.query, queryLen, XTOUCH_AMS_FORM_PROFILE, profileText, sizeof(profileText));
        xtouch_form_get(parsed.query, queryLen, XTOUCH_AMS_FORM_OWN, ownText, sizeof(ownText));

        int unit = haveUnit ? atoi(unitText) : 0;
        int slot = atoi(slotText);
        int kind = atoi(kindText);
        int profile = atoi(profileText);

        // A slot that does not exist is not shown.
        bool badSlot = haveUnit && (slot < 0 || slot >= XTOUCH_AMS_MAX_TRAYS ||
                                    unit < XTOUCH_AMS_EXTERNAL_UNIT || unit >= XTOUCH_AMS_MAX_UNITS);

        if (badSlot)
        {
            provision_write_page_code(context, 400, "application/json");
            xtouch_portal_json_error_to(provision_page_write, context, "That slot does not exist.");
        }
        else
        {
            int level = XTOUCH_AMS_LEVEL_SLOTS;

            if (ownText[0] == '1')
            {
                // The spools of the user.
                level = XTOUCH_AMS_LEVEL_OWN;
            }
            else if (haveUnit)
            {
                // The kind of the material comes first. When it is given,
                // the profiles of it are shown, and when the profile is
                // given too, the colours of it are shown.
                if (kindText[0] != '\0' && kind >= 0 && kind < xtouch_catalogue_type_count())
                {
                    if (profileText[0] != '\0' && profile >= 0 &&
                        profile < xtouch_catalogue_profile_count())
                    {
                        level = XTOUCH_AMS_LEVEL_COLOUR;
                    }
                    else
                    {
                        level = XTOUCH_AMS_LEVEL_PROFILE;
                    }
                }
                else
                {
                    level = XTOUCH_AMS_LEVEL_KIND;
                }
            }

            if (!provision_write_page(context, "application/json"))
            {
                ConsoleError.println(F("[XTouch][Provision] The answer could not be written"));
            }
            else
            {
                xtouch_ams_json_level_to(provision_page_write, context,
                                         unit, slot, level, kind, profile);
            }
        }
    }
    else if (parsed.method == XTOUCH_HTTP_GET && strcmp(parsed.path, "/ams") == 0)
    {
        // The filament of the slots. The page walks the same way the device
        // does: the kind of the material, then the profile of it, then the
        // colour of it.
        char unitText[16] = "";
        char slotText[16] = "";
        char kindText[16] = "";
        char profileText[16] = "";

        size_t queryLen = strlen(parsed.query);

        bool haveUnit = xtouch_form_get(parsed.query, queryLen, XTOUCH_AMS_FORM_UNIT,
                                        unitText, sizeof(unitText));
        xtouch_form_get(parsed.query, queryLen, XTOUCH_AMS_FORM_SLOT, slotText, sizeof(slotText));
        xtouch_form_get(parsed.query, queryLen, XTOUCH_AMS_FORM_KIND, kindText, sizeof(kindText));
        xtouch_form_get(parsed.query, queryLen, XTOUCH_AMS_FORM_PROFILE, profileText, sizeof(profileText));

        if (!haveUnit)
        {
            // The list of the slots of the printer.
            provision_write_page(context, "text/html; charset=utf-8");
            xtouch_ams_page_slots_to(provision_page_write, context);
        }
        else
        {
            int unit = atoi(unitText);
            int slot = atoi(slotText);
            int kind = atoi(kindText);
            int profile = atoi(profileText);

            // A slot that does not exist is not shown.
            if (slot < 0 || slot >= XTOUCH_AMS_MAX_TRAYS ||
                unit < XTOUCH_AMS_EXTERNAL_UNIT || unit >= XTOUCH_AMS_MAX_UNITS)
            {
                provision_write_error_page(context, 400, "That slot does not exist.");
            }
            else
            {
                // The kind of the material comes first. When it is given,
                // the profiles of it are shown, and when the profile is
                // given too, the colours of it are shown.
                int step = XTOUCH_AMS_STEP_KIND;

                if (kindText[0] != '\0' && kind >= 0 && kind < xtouch_catalogue_type_count())
                {
                    step = XTOUCH_AMS_STEP_PROFILE;

                    if (profileText[0] != '\0' && profile >= 0 &&
                        profile < xtouch_catalogue_profile_count())
                    {
                        step = XTOUCH_AMS_STEP_COLOUR;
                    }
                }

                provision_write_page(context, "text/html; charset=utf-8");
                xtouch_ams_page_picker_to(provision_page_write, context,
                                          unit, slot, step, kind, profile);
            }
        }
    }
    else if (parsed.method == XTOUCH_HTTP_POST && strcmp(parsed.path, "/ams") == 0)
    {
        // The user chose a filament for a slot.
        char unitText[16] = "";
        char slotText[16] = "";
        char kindText[16] = "";
        char profileText[16] = "";
        char filamentText[16] = "";
        char actionText[24] = "";
        char fromText[24] = "";
        char formatText[16] = "";

        bool haveUnit = xtouch_form_get(body, bodyLen, XTOUCH_AMS_FORM_UNIT,
                                        unitText, sizeof(unitText));
        xtouch_form_get(body, bodyLen, XTOUCH_AMS_FORM_SLOT, slotText, sizeof(slotText));
        xtouch_form_get(body, bodyLen, XTOUCH_AMS_FORM_KIND, kindText, sizeof(kindText));
        xtouch_form_get(body, bodyLen, XTOUCH_AMS_FORM_PROFILE, profileText, sizeof(profileText));
        xtouch_form_get(body, bodyLen, XTOUCH_AMS_FORM_FILAMENT, filamentText, sizeof(filamentText));
        xtouch_form_get(body, bodyLen, XTOUCH_AMS_FORM_ACTION, actionText, sizeof(actionText));
        xtouch_form_get(body, bodyLen, XTOUCH_AMS_FORM_FROM, fromText, sizeof(fromText));
        xtouch_form_get(body, bodyLen, XTOUCH_FORM_FORMAT, formatText, sizeof(formatText));

        // The browser of the page of the setup asks for an answer it can
        // read; the browser of a page without scripts wants a page.
        bool asJson = strcmp(formatText, XTOUCH_FORMAT_JSON) == 0;

        int unit = haveUnit ? atoi(unitText) : 0;
        int slot = atoi(slotText);
        int kind = atoi(kindText);
        int profile = atoi(profileText);

        if (!haveUnit || slot < 0 || slot >= XTOUCH_AMS_MAX_TRAYS ||
            unit < XTOUCH_AMS_EXTERNAL_UNIT || unit >= XTOUCH_AMS_MAX_UNITS)
        {
            provision_write_error_page(context, 400, "That slot does not exist.");
        }
        else if (strcmp(actionText, XTOUCH_AMS_ACTION_PROFILES) == 0)
        {
            // The profiles of the kind of material.
            if (kind < 0 || kind >= xtouch_catalogue_type_count())
            {
                provision_write_error_page(context, 400, "That kind of material does not exist.");
            }
            else
            {
                provision_write_page(context, "text/html; charset=utf-8");
                xtouch_ams_page_picker_to(provision_page_write, context,
                                          unit, slot, XTOUCH_AMS_STEP_PROFILE, kind, profile);
            }
        }
        else if (strcmp(actionText, XTOUCH_AMS_ACTION_COLOURS) == 0)
        {
            // The colours of the profile.
            if (kind < 0 || kind >= xtouch_catalogue_type_count() ||
                profile < 0 || profile >= xtouch_catalogue_profile_count())
            {
                provision_write_error_page(context, 400, "That profile does not exist.");
            }
            else
            {
                provision_write_page(context, "text/html; charset=utf-8");
                xtouch_ams_page_picker_to(provision_page_write, context,
                                          unit, slot, XTOUCH_AMS_STEP_COLOUR, kind, profile);
            }
        }
        else if (strcmp(actionText, XTOUCH_AMS_ACTION_APPLY) == 0)
        {
            // The filament goes into the slot of the printer.
            //
            // The filament comes either from the catalogue of the device or
            // from the spools of the user, and the browser says which one
            // it is: the spools of the user are in the memory of the
            // device, and the catalogue lives in its flash.
            int index = atoi(filamentText);

            XTouchMaterial material;
            char name[XTOUCH_MATERIAL_NAME_MAX];
            name[0] = '\0';

            bool known = false;

            if (index >= 0 && strcmp(fromText, XTOUCH_AMS_FROM_STORE) == 0)
            {
                const XTouchMaterial *stored = xtouch_materials_get(index);

                if (stored != NULL)
                {
                    material = *stored;
                    strncpy(name, material.name, sizeof(name) - 1);
                    name[sizeof(name) - 1] = '\0';
                    known = true;
                }
            }
            else if (index >= 0)
            {
                known = xtouch_catalogue_get(index, &material) &&
                        xtouch_catalogue_name(index, name, sizeof(name));
            }

            if (!known)
            {
                if (asJson)
                {
                    provision_write_page_code(context, 400, "application/json");
                    xtouch_portal_json_error_to(provision_page_write, context,
                                             "That filament does not exist.");
                }
                else
                {
                    provision_write_error_page(context, 400, "That filament does not exist.");
                }
            }
            else
            {
                int amsId = xtouch_ams_unit_id(unit);
                int slotId = (unit == XTOUCH_AMS_EXTERNAL_UNIT) ? 0 : slot;

                // The command goes to the printer through the main loop: the
                // portal runs in its own task and cannot talk to the
                // framework of the screen itself.
                xtouch_provision_filament.ams_id = amsId;
                xtouch_provision_filament.slot_id = slotId;
                xtouch_provision_filament.nozzle_temp_min = material.temp_min;
                xtouch_provision_filament.nozzle_temp_max = material.temp_max;

                strncpy(xtouch_provision_filament.tray_info_idx, material.id,
                        sizeof(xtouch_provision_filament.tray_info_idx) - 1);
                xtouch_provision_filament.tray_info_idx[sizeof(xtouch_provision_filament.tray_info_idx) - 1] = '\0';

                strncpy(xtouch_provision_filament.tray_type, material.type,
                        sizeof(xtouch_provision_filament.tray_type) - 1);
                xtouch_provision_filament.tray_type[sizeof(xtouch_provision_filament.tray_type) - 1] = '\0';

                strncpy(xtouch_provision_filament.tray_color, material.color,
                        sizeof(xtouch_provision_filament.tray_color) - 1);
                xtouch_provision_filament.tray_color[sizeof(xtouch_provision_filament.tray_color) - 1] = '\0';

                strncpy(xtouch_provision_filament.tray_id_name, name,
                        sizeof(xtouch_provision_filament.tray_id_name) - 1);
                xtouch_provision_filament.tray_id_name[sizeof(xtouch_provision_filament.tray_id_name) - 1] = '\0';

                xtouch_provision_filament.setting_id[0] = '\0';

                // The answer of the device is waited for: the command goes
                // out from the main loop, and the main loop says whether it
                // went to the printer or was kept for it. The answer is
                // written before the flag is given back, so the answer that
                // is read here is the answer of this command.
                xtouch_provision_filament_sent = false;
                xtouch_provision_filament_ready = true;

                uint32_t deadline = millis() + 2000;

                while (xtouch_provision_filament_ready && (int32_t)(millis() - deadline) < 0)
                {
                    vTaskDelay(10 / portTICK_PERIOD_MS);
                }

                bool taken = !xtouch_provision_filament_ready;
                bool sent = taken && xtouch_provision_filament_sent;

                if (!taken)
                {
                    ConsoleError.println(F("[XTouch][Provision] The device did not take the filament"));
                }
                else if (sent)
                {
                    ConsoleInfo.printf("[XTouch][Provision] The filament %s went into the slot %d of the unit %d\n",
                                        name, slotId, amsId);
                }
                else
                {
                    ConsoleInfo.printf("[XTouch][Provision] The filament %s is kept for the slot %d of the unit %d\n",
                                        name, slotId, amsId);
                }

                // The page is written as it is made: the style of the portal
                // does not fit in the small buffer of a page that is built in
                // one piece.
                //
                // There are three answers, and the page says which one is
                // true: the command went to the printer, the command is kept
                // for the printer (the printer is put on hold while this page
                // is open), or the device did not take the command at all. A
                // page that says "written" when nothing was written is a lie,
                // and the user has to know.
                if (asJson)
                {
                    provision_write_page(context, "application/json");
                    xtouch_ams_json_done_to(provision_page_write, context, taken, sent, name);
                }
                else if (!taken)
                {
                    provision_write_error_page(context, 500, "The device did not take the filament.");
                }
                else if (!sent)
                {
                    provision_write_page(context, "text/html; charset=utf-8");
                    xtouch_ams_page_kept_to(provision_page_write, context, name);
                }
                else
                {
                    provision_write_page(context, "text/html; charset=utf-8");
                    xtouch_ams_page_done_to(provision_page_write, context, name);
                }
            }
        }
        else
        {
            if (asJson)
            {
                provision_write_page_code(context, 400, "application/json");
                xtouch_portal_json_error_to(provision_page_write, context, "Nothing was chosen.");
            }
            else
            {
                provision_write_error_page(context, 400, "Nothing was chosen.");
            }
        }
    }
    else if (parsed.method == XTOUCH_HTTP_POST && strcmp(parsed.path, "/materials") == 0)
    {
        // The user asks for the spools of the user.
        //
        // The address and the key of BambuBuddy are the source of the spools,
        // so the fetch uses them. The key that is not typed is the key the
        // device knows: the key is a secret and is not shown in the page.
        //
        // A fetch does not write the settings of the device. The settings are
        // written by the save of the page and by nothing else: a button that
        // asks for a list must not be able to replace a source that works.
        char url[XTOUCH_FORM_BAMBUDDY_URL_MAX] = "";
        char key[XTOUCH_FORM_BAMBUDDY_KEY_MAX] = "";

        xtouch_form_get(body, bodyLen, XTOUCH_FORM_BAMBUDDY_URL, url, sizeof(url));
        xtouch_form_get(body, bodyLen, XTOUCH_FORM_BAMBUDDY_KEY, key, sizeof(key));

        // The address that is not written is the address the device knows as
        // well: the page asks for the spools of the instance that is already
        // written down, and it does not ask the user to write the same
        // address twice.
        xtouch_materials_source_for_fetch(url, key,
                                          xTouchConfig.xTouchBambuddyUrl,
                                          xTouchConfig.xTouchBambuddyApiKey,
                                          url, sizeof(url),
                                          key, sizeof(key));

        if (url[0] == '\0')
        {
            provision_write_page_code(context, 400, "application/json");
            xtouch_portal_json_error_to(provision_page_write, context,
                                        "The address of BambuBuddy is missing.");
        }
        else
        {
            int count = xtouch_materials_fetch_spools(url, key);

            if (count < 0)
            {
                provision_write_page_code(context, 502, "application/json");
                xtouch_portal_json_error_to(provision_page_write, context,
                                            "BambuBuddy did not answer.");
            }
            else
            {
                ConsoleInfo.printf("[XTouch][Provision] %d spools were fetched from BambuBuddy\n", count);
                provision_write_page(context, "application/json");
                xtouch_portal_json_count_to(provision_page_write, context, true, count);
            }
        }
    }
    else if (parsed.method == XTOUCH_HTTP_POST && strcmp(parsed.path, "/test") == 0)
    {
        // The test of a section of the page.
        //
        // The fields are the ones the user has written: the test is about
        // what is on the page, not about what the device has stored. The
        // test runs in the background, because the server of BambuBuddy takes
        // twenty seconds and more to answer.
        XTouchFormFields fields;
        memset(&fields, 0, sizeof(fields));

        char section[32];
        section[0] = '\0';

        xtouch_form_get(body, bodyLen, "section", section, sizeof(section));
        provision_read_form_fields(body, bodyLen, fields);

        if (!xtouch_check_section_known(section))
        {
            char answer[256];
            size_t answerLen = xtouch_check_json(answer, sizeof(answer), XTOUCH_CHECK_IDLE,
                                                 false, NULL, 0);
            provision_write_response(&context->session, 400, "application/json", answer, answerLen);
        }
        else if (!xtouch_check_start(section, fields))
        {
            // The test did not start.
            //
            // The page is told that it did not start, and why: a page that
            // waits for an answer that will never come is a page that looks
            // broken, and the user has no way of knowing that the device
            // simply could not make the test.
            const char *problem = xtouch_check_problem();

            const char *lines[1];
            lines[0] = (problem != NULL && problem[0] != '\0')
                           ? problem
                           : "The test did not start.";

            char answer[256];
            size_t answerLen = xtouch_check_json(answer, sizeof(answer), XTOUCH_CHECK_DONE,
                                                 false, lines, 1);
            provision_write_response(&context->session, 202, "application/json", answer, answerLen);
        }
        else
        {
            char answer[256];
            size_t answerLen = xtouch_check_json(answer, sizeof(answer), XTOUCH_CHECK_RUNNING,
                                                 true, NULL, 0);
            provision_write_response(&context->session, 202, "application/json", answer, answerLen);
        }
    }
    else if (parsed.method == XTOUCH_HTTP_GET && strcmp(parsed.path, "/test") == 0)
    {
        // The answer of the test that is running, or that has run.
        //
        // The section is in the question: the device has one test at a time,
        // and the result of the test of another section is not the result of
        // this one.
        //
        // The words of the result are put in the answer as they are, and the
        // browser reads them as data.
        char section[32];
        section[0] = '\0';

        size_t queryLen = strlen(parsed.query);
        xtouch_form_get(parsed.query, queryLen, "section", section, sizeof(section));

        if (!xtouch_check_section_known(section))
        {
            char answer[256];
            size_t answerLen = xtouch_check_json(answer, sizeof(answer), XTOUCH_CHECK_IDLE,
                                                 false, NULL, 0);
            provision_write_response(&context->session, 400, "application/json", answer, answerLen);
            return;
        }

        int count = xtouch_check_count(section);
        const char *lines[XTOUCH_CHECK_LINES_MAX];

        for (int i = 0; i < count && i < XTOUCH_CHECK_LINES_MAX; i++)
        {
            lines[i] = xtouch_check_line(section, i);
        }

        char answer[1024];
        size_t answerLen = xtouch_check_json(answer, sizeof(answer), xtouch_check_state(section),
                                             xtouch_check_ok(section), lines, count);

        if (answerLen >= sizeof(answer))
        {
            answerLen = sizeof(answer) - 1;
        }

        provision_write_response(&context->session, 200, "application/json", answer, answerLen);
    }
    else if (parsed.method == XTOUCH_HTTP_POST && strcmp(parsed.path, "/save") == 0)
    {
        XTouchFormFields fields;
        memset(&fields, 0, sizeof(fields));

        provision_read_form_fields(body, bodyLen, fields);

        if (fields.ssid[0] == '\0')
        {
            char page[2048];
            size_t pageLen = xtouch_portal_error(page, sizeof(page),
                                                 "The name of the network is missing.");
            provision_write_response(&context->session, 400, "text/html; charset=utf-8",
                                     page, pageLen);
        }
        else
        {
            // Did the network of the device change?
            //
            // A device that changes its network has to join the new one, and
            // the only honest way of doing that is to start again. Every
            // other setting is taken by the device that is running, and the
            // device does not start itself again: the browser that stored
            // the settings is still there, and a device that starts itself
            // again takes the answer of the page away with it.
            bool networkChanged = false;

            // Did the place of the status change?
            //
            // The status comes from a connection of its own, and a connection
            // that is made while the device is running asks for its room from
            // a memory that is in pieces. The device starts itself again when
            // the source of the status or the address of the instance
            // changes: the connection is made at the start of the device,
            // when the memory of the chip is still whole.
            //
            // The old place is the one the device is running with — the
            // memory of the chip, not a file that may be old.
            bool placeChanged = xtouch_settings_status_place_changed(
                xtouch_form_source_name(xTouchConfig.xTouchDataSource),
                xTouchConfig.xTouchBambuddyUrl,
                fields.dataSource,
                fields.bambuddyUrl);

            if (!provision_save_config(fields, &networkChanged) || !provision_save_settings(fields))
            {
                char page[2048];
                size_t pageLen = xtouch_portal_error(page, sizeof(page),
                                                     "The settings could not be stored.");
                provision_write_response(&context->session, 500, "text/html; charset=utf-8",
                                         page, pageLen);
            }
            else
            {
                // The printer the user chose out of the account is the printer
                // the device watches from now on.
                if (fields.cloudPrinter[0] != '\0')
                {
                    XTouchCloudDevice printer;
                    if (xtouch_cloud_find_device(fields.cloudPrinter, &printer))
                    {
                        xtouch_cloud_pair(&printer);

                        // The printer of the account is only reachable through
                        // the broker of the cloud, unless the user gave its
                        // address on the network of the user.
                        if (fields.host[0] == '\0')
                        {
                            xTouchConfig.xTouchDataSource = XTOUCH_DATASOURCE_BAMBU_CLOUD;
                        }

                        xtouch_datasource_save_config();
                        ConsoleInfo.printf("[XTouch][Provision] Paired with %s\n", printer.name);
                    }
                    else
                    {
                        ConsoleError.println(F("[XTouch][Provision] The chosen printer is not in the account"));
                    }
                }

                char page[2048];
                size_t pageLen = xtouch_portal_done(page, sizeof(page), provisionSsid,
                                                    networkChanged || placeChanged,
                                                    networkChanged
                                                        ? "to join the new network"
                                                        : "to make the connection with the new source of the status");
                provision_write_response(&context->session, 200, "text/html; charset=utf-8",
                                         page, pageLen);

                // What the device has to do is remembered here and is said to
                // the device at the end of the request: the answer of the page
                // must be out and the connection with the browser must be
                // closed before the device does anything about it.
                provisionSaveAction = (networkChanged || placeChanged)
                                          ? XTOUCH_PROVISION_SAVE_RESTART
                                          : XTOUCH_PROVISION_SAVE_APPLY;

                // The device forgets that it stopped, if it stopped: the user has
                // been to the page of the setup and has set the device right. The
                // device starts again with the new settings and does not go on
                // saying that it stopped.
                xtouch_panic_forget();
            }
        }
    }
    else if (parsed.method == XTOUCH_HTTP_POST && strcmp(parsed.path, "/unpair") == 0)
    {
        // The user forgets the printer of the account. The account stays, so
        // the user can pair again later, but the device goes back to the
        // printer on the network.
        xtouch_cloud_unpair();

        xTouchConfig.xTouchDataSource = XTOUCH_DATASOURCE_PRINTER;
        xtouch_datasource_save_config();

        ConsoleInfo.println(F("[XTouch][Provision] The printer of the account was forgotten"));

        // The page is shown again, so the user sees that the printer is
        // gone and can choose another one.
        XTouchFormFields current;
        provision_current_fields(current);

        XTouchPortalPrinter printers[XTOUCH_PORTAL_PRINTERS_MAX];
        int printerCount = provision_portal_printers(printers, XTOUCH_PORTAL_PRINTERS_MAX);

        char page[2048];
        size_t pageLen = xtouch_portal_page(page, sizeof(page),
                                            provisionSsid, provisionSsid, provisionPassword,
                                            XTOUCH_PORTAL_URL, &current,
                                            printers, printerCount, xtouch_cloud_paired_id(),
                                            provisionNetworks, provisionNetworkCount, NULL);
        provision_write_response(&context->session, 200, "text/html; charset=utf-8",
                                 page, pageLen);
    }
    else
    {
        provision_write_response(&context->session, 404, "text/plain", "Not found", 9);
    }

    // The last pieces of the page go out now, so the browser gets the whole
    // page and not only the part that filled the buffer.
    //
    // This has to happen before the connection is closed: the pieces that
    // wait in the buffer are written to the connection, and a closed
    // connection takes nothing.
    provision_page_flush(context);

    xtouch_tls_disconnect(&context->session);

    // The device is told what it has to do only now.
    //
    // The answer of the page is out and the connection with the browser is
    // closed. A device that starts itself again while the browser is still
    // reading the answer takes the answer away: the browser sees the
    // connection closed in the middle and says that the page is broken.
    if (provisionSaveAction != XTOUCH_PROVISION_SAVE_NONE)
    {
        provisionRestartWanted = (provisionSaveAction == XTOUCH_PROVISION_SAVE_RESTART);
        provisionSaveAction = XTOUCH_PROVISION_SAVE_NONE;

        provisionSaved = true;
        provision_set_state(XTOUCH_PROVISION_SAVED, "The settings were stored.");
    }

    // The room of the connection stays.
    //
    // The buffers of the handshake are the biggest thing the portal holds,
    // and they were taken while the memory of the chip was still in one
    // piece. The next browser uses them again, so the page still opens
    // without the long wait of the key and without asking the chip for room
    // that is not there any more.
}

// True when the browser has gone away.
//
// The network stack of the device cannot tell an empty socket from a closed
// one: both of them have nothing to read. The socket itself can: a read
// that gives zero bytes while there is nothing to read is the end of the
// connection.
//
// Without this the portal waits for a browser that went away, and nobody
// can open the page any more.
static bool provision_client_gone(WiFiClient *client)
{
    int fd = client->fd();

    if (fd < 0)
    {
        return true;
    }

    uint8_t dummy;
    int got = recv(fd, &dummy, 1, MSG_DONTWAIT | MSG_PEEK);

    return (got == 0);
}

// Reads from the socket of the browser.
//
// The socket itself is read, and not the room of the client of the network.
//
// The room of the client wants a piece of the memory of the chip for its own
// buffer of fourteen hundred bytes, and the memory of the chip is in small
// pieces when the printer is talking. The piece does not fit, the room says
// that it has failed, and the room of the client then closes the socket
// itself: the browser sees a connection that is broken and gives up, and the
// device says that the browser went away.
//
// The socket answers with the bytes that are there, and says that there are
// none when the browser has not said anything yet.
static int provision_client_read(void *context, unsigned char *buffer, size_t length)
{
    WiFiClient *client = (WiFiClient *)context;
    int socket = client->fd();

    if (socket < 0)
    {
        return MBEDTLS_ERR_NET_RECV_FAILED;
    }

    int got = recv(socket, buffer, length, MSG_DONTWAIT);

#ifdef XTOUCH_PROVISION_TRACE
    ConsoleError.printf("[TRACE] the read of the browser: %d bytes were asked, %d came, errno is %d\n",
                        (int)length, got, errno);
#endif

    if (got > 0)
    {
        return got;
    }

    if (got == 0)
    {
        // The browser closed the connection: the answer of the device has
        // nowhere to go.
        ConsoleError.println(F("[XTouch][Provision] The browser closed the connection"));
        return MBEDTLS_ERR_NET_RECV_FAILED;
    }

    if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
    {
        ConsoleError.printf("[XTouch][Provision] The browser could not be read: %d\n", errno);
        return MBEDTLS_ERR_NET_RECV_FAILED;
    }

    if (provision_client_gone(client))
    {
        ConsoleError.println(F("[XTouch][Provision] The browser went away before the page was open"));
        return MBEDTLS_ERR_NET_RECV_FAILED;
    }

    return MBEDTLS_ERR_SSL_WANT_READ;
}

// Writes to the socket of the browser.
//
// The write waits for the socket to be able to take the bytes.
//
// The network of the device holds a few bytes only until the browser says
// that it has them, and the word comes when the bytes are really gone. A
// write that does not wait is refused most of the time — the network of the
// device keeps only a handful of bytes waiting for the word of the browser —
// and the page of the portal never gets out. The socket is asked instead: it
// answers when it can take the bytes, and the answer comes as soon as the
// browser has the ones that are still on their way.
//
// The piece of the page is made smaller when the memory of the chip is too
// small for it. The network of the device asks the memory for a room of the
// size of the piece, and the memory of the chip is often in small pieces
// when the printer is talking: a piece that does not fit is not sent at all.
static int provision_client_write(void *context, const unsigned char *buffer, size_t length)
{
    WiFiClient *client = (WiFiClient *)context;
    int socket = client->fd();

    if (socket < 0)
    {
        return MBEDTLS_ERR_NET_SEND_FAILED;
    }

    // The piece goes out in the size that is asked for first.
    //
    // The piece is never made smaller: the network of the device copies every
    // piece into a room of the size of a whole segment (1536 bytes), whatever
    // the size of the piece is. A smaller piece costs the same memory as a
    // whole one and carries less, so the page goes out slower and the memory
    // of the chip is used more. When the socket says that it is full, the
    // only thing that helps is to wait for it to have room again.
    for (int try_ = 0; try_ < XTOUCH_PROVISION_SEND_TRIES; try_++)
    {
        // The piece is asked for.
        //
        // The write does not wait for the socket first: the socket says that
        // it can take the bytes and then says that it cannot, and the answer
        // of the socket is about the room of the socket, not about the size
        // of the piece.
        int sent = send(socket, buffer, length, MSG_DONTWAIT | MSG_NOSIGNAL);

#ifdef XTOUCH_PROVISION_TRACE
        ConsoleError.printf("[TRACE] the write to the browser: at %u ms, socket %d, %d bytes asked, %d sent\n",
                            (unsigned)millis(), socket, (int)length, sent);
#endif

        if (sent >= 0)
        {
            return sent;
        }

        // The reason of the failure is not the one of the system: the network
        // of the device keeps its own, and it is asked about it.
        int reason = 0;
        socklen_t reasonLength = sizeof(reason);

        getsockopt(socket, SOL_SOCKET, SO_ERROR, &reason, &reasonLength);

        // Whether the socket waits for the answer of the other end before it
        // lets the next piece out.
        int nodelay = -1;
        socklen_t nodelayLength = sizeof(nodelay);

        getsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &nodelay, &nodelayLength);

#ifdef XTOUCH_PROVISION_TRACE
        ConsoleError.printf("[TRACE] the write to the browser: refused, the reason is %d, errno is %d, nodelay is %d, the piece is %d, the memory of the chip: %d bytes in one piece\n",
                            reason, errno, nodelay, (int)length,
                            (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
#endif

        if (reason != 0 && reason != EAGAIN && reason != EWOULDBLOCK && reason != EINTR)
        {
            // The connection is broken: the browser is gone.
            return MBEDTLS_ERR_NET_SEND_FAILED;
        }

        // The room of the socket is full. The socket is asked whether it can
        // take the bytes now, and the answer comes as soon as the browser has
        // the ones that are still on their way.
        //
        // The sets of the descriptors of the network are the ones of the
        // socket of the browser: the socket of the network of the device and
        // the socket of the system are the same socket here.
        fd_set writable;
        FD_ZERO(&writable);
        FD_SET(socket, &writable);

        struct timeval wait;
        wait.tv_sec = 0;
        wait.tv_usec = (XTOUCH_PROVISION_SEND_WAIT * 1000);

        int ready = select(socket + 1, nullptr, &writable, nullptr, &wait);

        if (ready < 0)
        {
            // The socket of the browser is broken.
            return MBEDTLS_ERR_NET_SEND_FAILED;
        }
    }

    // The socket did not take the bytes in the time that was given to it. The
    // library of TLS is told to come back later; the bytes stay in its room
    // and go out on the next try.
    return MBEDTLS_ERR_SSL_WANT_WRITE;
}

// Works out the network the device is on.
//
// The screen of the setup is drawn as soon as the portal starts, so the
// state of the network has to be known before the task of the portal runs:
// the code on the screen is the address of the page when the device is on
// the network of the user, and the code that joins the network of the
// device when it is not.
//
// The radio already knows, so this does not have to wait for anything.
static void provision_read_network_state(void)
{
    bool onNetwork = (WiFi.status() == WL_CONNECTED);

    char url[48] = "";
    char network[XTOUCH_AP_SSID_MAX + 1] = "";

    if (onNetwork)
    {
        String address = WiFi.localIP().toString();
        snprintf(url, sizeof(url), "https://%s/", address.c_str());

        String name = WiFi.SSID();
        snprintf(network, sizeof(network), "%s", name.c_str());
    }
    else
    {
        snprintf(network, sizeof(network), "%s", provisionSsid);
    }

    provision_state_lock();

    provisionOnNetwork = onNetwork;
    snprintf(provisionUrl, sizeof(provisionUrl), "%s", url);
    snprintf(provisionNetwork, sizeof(provisionNetwork), "%s", network);

    provision_state_unlock();
}

// Gives the memory of the portal back.
static void provision_free_context(XTouchProvisionContext *context)
{
    if (context == NULL)
    {
        return;
    }

    xtouch_tls_end(&context->session);

    if (context->pageBuffer != NULL)
    {
        free(context->pageBuffer);
        context->pageBuffer = NULL;
        context->pageBufferLen = 0;
    }

    provision_free_certificate_text(context);

    if (context == provisionContext)
    {
        provisionContext = NULL;
    }

    delete context;
}

// Prepares the portal.
//
// The secure connection of the browser wants two pieces of sixteen
// kilobytes in one piece each, and the memory of the chip is only in one
// piece at the start of the device: the network of the user breaks it into
// bits, and a connection of TLS cannot be made out of bits. So the secure
// side of the portal is made here, before the network is up.
//
// What is made here is the certificate of the device, its key and the room
// of the connection: the two pieces of sixteen kilobytes of the handshake.
// The room stays for the life of the portal and every browser uses it again
// after that.
//
// Returns true when the portal is ready to serve.
bool xtouch_provision_prepare(void)
{
    if (provisionContext != NULL)
    {
        return true;
    }

    XTouchProvisionContext *context = new (std::nothrow) XTouchProvisionContext();

    if (context == NULL)
    {
        ConsoleError.println(F("[XTouch][Provision] There is not enough memory for the portal"));
        return false;
    }

    // The certificate is made before the access point is opened, so a phone
    // that connects right away finds a portal that answers.
    if (!provision_certificate(context))
    {
        ConsoleError.println(F("[XTouch][Provision] The certificate could not be made."));
        provision_free_context(context);
        return false;
    }

    xtouch_heap_trace("before the secure side of the portal");

    // The secure side of the portal is taken from the room of TLS, and not
    // from the memory of the chip.
    //
    // The room of TLS is for everything that asks the library of TLS for a
    // piece in one piece: the printer that comes back, the browser that comes
    // to the page, and the secure side of the page itself.
    //
    // The pieces of the secure side of the page were measured in the memory of
    // the chip as well, and the memory of the chip went from 63476 bytes in
    // one piece to 1396 bytes in one piece: the network of the chip copies
    // every message it sends into a piece of 1536 bytes, and a piece of
    // memory of the chip that is too small is a report of the printer that
    // never comes.
    xtouch_tls_room_always_serves();

    // The server side of the portal: the certificate of the device, its key,
    // the random and the settings of TLS.
    //
    // It is made here, before the network of the user is up, and it is kept
    // for as long as the portal lives: it is small, and the next browser
    // does not have to wait for the maths of the key again.
    int prepared = xtouch_tls_server(&context->session, context->certificate, context->privateKey);

    if (prepared != 0)
    {
        ConsoleError.printf("[XTouch][Provision] The secure side could not be prepared: %d\n", prepared);
        provision_free_context(context);
        return false;
    }

    xtouch_heap_trace("after the secure side of the portal");

    // The text of the certificate and the key is of no use to anybody now:
    // the secure side of the portal has them in the shapes of mbedTLS. The
    // text goes back to the chip, because the connection of the printer
    // wants every byte that the chip can give.
    provision_free_certificate_text(context);

    xtouch_heap_trace("after the text of the certificate goes back");

    // The room of the connection of the browser is NOT taken here.
    //
    // The room of the chip is the scarce thing of the device, and it holds
    // three secure connections that want it at the same time: the connection
    // of the printer (about eighteen kilobytes with its certificates), the
    // connection of the instance of BambuBuddy (about fifteen) and the
    // connection of the browser of the page of the setup (about fifteen). The
    // arithmetic of a key of four thousand bits wants four kilobytes in one
    // piece while it runs, and the room has forty-nine kilobytes.
    //
    // The device found this the hard way: the room of the browser was taken at
    // the start of the device and was kept for the life of the portal, and the
    // question to the instance of BambuBuddy then found no room for the
    // arithmetic of its key. The answer of the instance was "the certificate is
    // not good", and the truth was that the chip had no room left.
    //
    // So the room of the browser is taken when a browser comes and given back
    // when the browser is gone (xtouch_tls_disconnect). The pieces of the
    // connection come from the room of the chip, so they are in one piece each
    // even when the memory of the chip is in bits.
    //
    // The test of the room of the chip says the same thing: the test reads this
    // file and makes sure that the room of the browser is not taken here.
    xtouch_heap_trace("after the room of the connection is left to the browsers");

    // The room where the pieces of the page wait before they go out.
    //
    // The room is taken here, while the memory of the chip is still in one
    // piece: the page is written while the connection of the printer is being
    // made, and the handshake of the printer wants the memory of the chip in
    // one piece. A room that is taken while the page is written would take a
    // piece of it away.
    context->pageBuffer = (char *)heap_caps_malloc(XTOUCH_PROVISION_PAGE_BUFFER,
                                                    MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    context->pageBufferLen = 0;

    if (context->pageBuffer == NULL)
    {
        ConsoleError.println(F("[XTouch][Provision] There is no room for the buffer of the page"));
    }

    xtouch_heap_trace("after the buffer of the page");

    provisionContext = context;

    return true;
}

// The task of the portal.
static void provision_task(void *parameter)
{
    (void)parameter;

    // The portal is prepared before the network of the user is up, so the
    // secure side of the portal is taken while the memory of the chip is
    // still in one piece. When it is not prepared, it is prepared now: the
    // portal has to answer even when the device was started in another way.
    if (!xtouch_provision_prepare())
    {
        provision_set_state(XTOUCH_PROVISION_FAILED, "There is not enough memory for the portal.");
        vTaskDelete(NULL);
        return;
    }

    XTouchProvisionContext *context = provisionContext;

    xtouch_heap_trace("the task of the portal starts");

    // The page of the portal is the biggest thing the portal holds, so the
    // room that is left is worth knowing about.
    ConsoleInfo.printf("[XTouch][Provision] The portal has %d bytes of memory left, %d in one piece\n",
                       (int)ESP.getFreeHeap(),
                       (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

    // The certificate of the device and its secure side are already there:
    // they were made before the network of the user was up, while the
    // memory of the chip was still in one piece.

    // The server side of the portal is made when the first browser comes.
    //
    // It is not made here: the side of the portal holds the buffers of the
    // handshake, and the printer needs that room more than the portal does.
    // The printer connects first, at the start of the device, and it keeps
    // that connection for as long as it lives. The page of the portal opens
    // a moment later for the browser that comes.

    // The access point of the device is only opened when the device has no
    // network of its own.
    //
    // The radio of the device takes a piece of the memory of the chip, and
    // that piece is wanted more by the connection of the printer: the
    // printer and the page of the setup both speak TLS, and the two of them
    // do not fit in the memory of the chip at the same time.
    //
    // A device that is on the network of the user is reached there: the page
    // of the setup is on the address of the device, and the phone does not
    // have to join a network of its own first.
    bool onNetwork = xtouch_provision_on_network();

    if (!onNetwork)
    {
        wifi_mode_t mode = WIFI_AP;

        if (WiFi.getMode() & WIFI_MODE_STA)
        {
            mode = WIFI_AP_STA;
        }

#ifdef XTOUCH_PROVISION_TRACE
        ConsoleError.printf("[TRACE] before the access point: %d bytes free, %d in one piece\n",
                            (int)ESP.getFreeHeap(),
                            (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
#endif

        WiFi.mode(mode);

        if (!WiFi.softAP(provisionSsid, provisionPassword))
        {
            provision_free_context(context);
            provision_set_state(XTOUCH_PROVISION_FAILED, "The access point could not be opened.");
            vTaskDelete(NULL);
            return;
        }

#ifdef XTOUCH_PROVISION_TRACE
        ConsoleError.printf("[TRACE] after the access point: %d bytes free, %d in one piece\n",
                            (int)ESP.getFreeHeap(),
                            (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
#endif
    }

    WiFiServer *server = new (std::nothrow) WiFiServer(XTOUCH_PROVISION_PORT);

    if (server == NULL)
    {
        WiFi.softAPdisconnect(true);
        provision_free_context(context);
        provision_set_state(XTOUCH_PROVISION_FAILED, "There is not enough memory for the portal.");
        vTaskDelete(NULL);
        return;
    }

    server->begin();

    // The socket of the browser does not wait for the answer of the other end
    // before it lets the next piece out.
    //
    // The network of the device holds a piece back until the browser says
    // that it has it, and the wait of the browser may take a whole breath.
    // The pieces are gathered in a buffer of their own, so they are not small
    // — but the socket may as well send them at once.
    //
    // There is a second reason, and it is the important one: the network of
    // the device asks the memory of the chip for a room of the size of a
    // whole packet when it holds a piece back, and the memory of the chip is
    // often in small pieces when the printer is talking. A piece that does not
    // fit in the memory is not sent at all, and the portal never answers.
    server->setNoDelay(true);

    xtouch_heap_trace("the server of the portal listens");

    // The address of the portal and the network the device is on.
    //
    // The device is on the network of the user when it was set up already.
    // The portal is then on the address of the device there, and the phone
    // does not have to join the network of the device first.
    //
    // The state is worked out again here, because the device can reach the
    // network of the user between the start of the portal and this moment.
    provision_read_network_state();

    provisionRunning = true;
    provision_set_state(XTOUCH_PROVISION_RUNNING, NULL);

    {
        char url[48] = "";
        xtouch_provision_url(url, sizeof(url));

        ConsoleInfo.print(F("[XTouch][Provision] The portal is ready at "));
        ConsoleInfo.println(url);
    }

    if (xtouch_provision_on_network())
    {
        ConsoleInfo.print(F("[XTouch][Provision] The portal is also on the network of the device: "));
        ConsoleInfo.println(XTOUCH_PORTAL_URL);
    }

    // The lock of the list of the networks: the task that looks for the
    // networks writes it while the portal reads it.
    if (provisionNetworksMutex == NULL)
    {
        provisionNetworksMutex = xSemaphoreCreateMutex();
    }

    // The networks around the device are only looked for when the device has
    // no network of its own.
    //
    // The radio cannot carry anything while it is looking around: the look
    // takes the radio away from the connection of the printer and from the
    // page of the setup. When the device is on the network of the user, the
    // look is only made when the user asks for it with the link on the page.
    // When the device has no network, the radio is carrying nothing and the
    // look costs the page nothing but the seconds it takes — and the user
    // needs the list to give the device a network.
    //
    // The task of the scan goes away after the scan, so its memory is free
    // again for the connection of the printer.
    if (!xtouch_provision_on_network())
    {
        provision_scan_start();

        xtouch_heap_trace("the task of the scan is made");
    }

    // The portal serves from the first moment.
    //
    // The user is waiting for the page of the setup, and the page does not
    // open while the portal waits for something else. The connection of the
    // printer and the page of the setup talk at the same time — the room of
    // both was taken at the start of the device, while the memory of the chip
    // was still in one piece.
    while (provisionRunning)
    {
        // The plate of the objects is read here, in the task of the portal.
        //
        // The question needs a stack of twelve kilobytes for the handshake of
        // TLS to the instance of BambuBuddy, and the task of the portal has
        // one: it makes the same handshake for the list of the filaments of
        // the AMS. A task of its own cannot be made: the memory of the chip
        // is in pieces once the radio is up, and the biggest piece of it is
        // then smaller than the stack of the task.
        //
        // The question is made before the portal waits for a browser, so that
        // the panel of the objects does not wait for a browser that is not
        // there. The question of the instance takes up to thirty seconds, and
        // the browser waits for it: the browser of the user is on the network
        // of the user, and the page of the setup is not the thing that the
        // user is doing at that moment.
        {
            bool reload = false;

            if (xtouch_objects_take_the_work(&reload))
            {
                xtouch_objects_read_the_plate(reload);
            }
        }

#ifdef XTOUCH_PROVISION_TRACE
        // The memory of the chip while the portal waits.
        //
        // The task of the portal is awake all the time, so its numbers are
        // the numbers of the chip while the connection of the printer is
        // being made: the handshake of TLS is the deepest thing the device
        // does, and it is the thing that needs the memory in one piece.
        {
            static uint32_t lastHeapTrace = 0;

            if ((int32_t)(millis() - lastHeapTrace) > 300)
            {
                lastHeapTrace = millis();

                ConsoleError.printf("[TRACE] the memory of the chip, from the portal: %d bytes free, %d in one piece, stage=%u, beats=%u, the radio: %d, %d dBm\n",
                                    (int)ESP.getFreeHeap(),
                                    (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
                                    (unsigned)xtouch_loop_stage,
                                    (unsigned)xtouch_loop_beats,
                                    (int)WiFi.status(),
                                    (int)WiFi.RSSI());
            }
        }
#endif

        uint32_t waited = millis();

        // The reason of a refusal of the network is asked for.
        //
        // The core of the chip says nothing when the door of the portal does
        // not open: the door is opened by the core, and the core says nothing
        // about the reason. The number of the last failure of the network is
        // the only thing that is left, and it is asked for before the door is
        // tried, so that the number belongs to the door.
        errno = 0;

        WiFiClient client = server->available();

#ifdef XTOUCH_PROVISION_TRACE
        if ((int32_t)(millis() - waited) > 100)
        {
            ConsoleError.printf("[TRACE] the portal waited %d ms for a browser\n",
                                (int)(millis() - waited));
        }

        if (!client)
        {
            static uint32_t lastAcceptTrace = 0;

            if ((int32_t)(millis() - lastAcceptTrace) > 2000)
            {
                lastAcceptTrace = millis();

                ConsoleError.printf("[TRACE] the portal found no browser: the network says %d, "
                                    "the door is %d\n",
                                    errno, (int)server->hasClient());
            }
        }
#endif

        if (!client)
        {
            // The network of the device can change while the portal waits:
            // the address of the portal and the name of the network have to
            // follow it.
            waited = millis();

            provision_read_network_state();

#ifdef XTOUCH_PROVISION_TRACE
            if ((int32_t)(millis() - waited) > 100)
            {
                ConsoleError.printf("[TRACE] the portal waited %d ms for the state of the network\n",
                                    (int)(millis() - waited));
            }
#endif

            static uint32_t lastBeat = 0;

            if ((int32_t)(millis() - lastBeat) > 0)
            {
                lastBeat = millis() + 10000;
#ifdef XTOUCH_PROVISION_TRACE
                ConsoleInfo.printf("[XTouch][Provision] The portal waits, %d bytes of memory left\n",
                                   (int)ESP.getFreeHeap());
#endif
            }

            vTaskDelay(200 / portTICK_PERIOD_MS);
            continue;
        }

        ConsoleInfo.println(F("[XTouch][Provision] A browser came"));

        xtouch_heap_trace("a browser came");

        // The room of the chip belongs to the browser while it is there.
        //
        // A secure connection wants about twenty kilobytes in one piece,
        // and the memory of the chip does not have two of them: the questions
        // of the device to the internet wait for the browser to be gone. A
        // browser that arrives in the middle of a question finds the memory
        // of the chip in bits, and the page does not come.
        //
        // The connection of the printer is put on hold for the whole visit.
        //
        // The connection of the printer and the handshake of the browser both
        // want the memory of the chip, and the chip does not have it twice:
        // the measured fact is that an open connection of the printer leaves
        // the biggest piece of the memory of the chip at 2292 bytes, and a
        // handshake of a browser needs a great deal more than that in one
        // piece. The first browser of the device came while the printer was
        // not yet connected, and it was served in good time; every browser
        // after the printer connected waited ten seconds and was sent away.
        //
        // So the printer is closed while a browser is here, and it is made
        // again when the browser is gone: only one connection of TLS lives in
        // the room at a time. The hold is counted (see client_lock.cpp), so a
        // question to the internet that is already asking does not fight the
        // browser for the printer.
        //
        // The wait for the room has a time of its own. The try at the printer
        // keeps the room while it makes its handshake, and a printer that is
        // not there takes its whole time: the browser must not be left waiting
        // for ever. When the room does not come in time, the browser is sent
        // away and it comes back a moment later.
        if (!xtouch_client_lock_wait_for(XTOUCH_PROVISION_LOCK_WAIT))
        {
            ConsoleInfo.println(F("[XTouch][Provision] The room of the chip is taken; the browser is sent away"));

            client.stop();

            continue;
        }

        // The room of the chip is the room of the browser now. It is given
        // back as soon as the secure connection is made, so that the questions
        // of the device to the internet do not wait for the whole visit.
        provisionRoomHeld = true;

        // The printer is put on hold: its connection is closed, and the memory
        // of the chip it kept is the browser's own for the handshake. The
        // printer is made again when the browser is gone, below.
        //
        // This is made while the room of the chip is held, and that is safe:
        // the hold takes the lock of the connection with the printer, and the
        // rule of the device is that the room of the chip is always taken
        // before the lock of the connection (see mqtt.h), so the two of them
        // are never waited for in the wrong order.
        xtouch_client_lock_hold_printer();

        provision_serve(context, client);

        // The socket is emptied before it is closed.
        //
        // A socket that is closed with something in it sends a reset to
        // the browser, and the browser sees an error instead of the page
        // it asked for.
        //
        // The socket is emptied with the socket itself and not with the room
        // of the client of the network: the room of the client wants a piece
        // of the memory of the chip for its own buffer, and the memory of the
        // chip is in small pieces when the printer is talking.
        uint8_t scratch[64];

        while (true)
        {
            int got = recv(client.fd(), scratch, sizeof(scratch), MSG_DONTWAIT);

            if (got <= 0)
            {
                break;
            }
        }

        client.stop();

        provision_room_give();

        // The printer is given back: it is made again in the background now
        // that the browser is gone and the memory of the chip is the
        // printer's own. The room of the chip was given back first, so the
        // try at the printer finds the room free and does not wait behind the
        // page.
        xtouch_client_lock_resume_printer();

        xtouch_heap_trace("the browser is gone");

        // The memory of the portal has to stay the same, however many
        // browsers come: a leak here would close the page for good.
        ConsoleInfo.printf("[XTouch][Provision] The browser is gone, %d bytes of memory left\n",
                           (int)ESP.getFreeHeap());
    }

    server->stop();
    delete server;

    WiFi.softAPdisconnect(true);

    // The secure side of the portal goes back to the chip with the rest of
    // it: the portal is gone and nothing needs the room any more.
    provision_free_context(context);

    provision_set_state(XTOUCH_PROVISION_IDLE, NULL);

    vTaskDelete(NULL);
}

bool xtouch_provision_identity(char *ssid, size_t ssidLen, char *password, size_t passwordLen)
{
    if (ssid == NULL || password == NULL || ssidLen == 0 || passwordLen == 0)
    {
        return false;
    }

    unsigned char material[XTOUCH_AP_NAME_ENTROPY + XTOUCH_AP_PASSWORD_ENTROPY];

    if (!provision_ap_material(material, sizeof(material)))
    {
        return false;
    }

    if (xtouch_ap_name(material, XTOUCH_AP_NAME_ENTROPY, ssid, ssidLen) == 0)
    {
        return false;
    }

    // The name of the access point is broadcast in the clear, so it can be
    // written down. The password is a secret and never is.
    ConsoleInfo.print(F("[XTouch][Provision] The access point of the device: "));
    ConsoleInfo.println(ssid);

    if (xtouch_ap_password(material + XTOUCH_AP_NAME_ENTROPY, XTOUCH_AP_PASSWORD_ENTROPY,
                           password, passwordLen) == 0)
    {
        return false;
    }

    return true;
}

const char *xtouch_provision_ssid(void)
{
    return provisionSsid;
}

const char *xtouch_provision_password(void)
{
    return provisionPassword;
}

bool xtouch_provision_url(char *out, size_t len)
{
    if (out == NULL || len == 0)
    {
        return false;
    }

    provision_state_lock();

    if (provisionUrl[0] != '\0')
    {
        snprintf(out, len, "%s", provisionUrl);
    }
    else
    {
        // The device has no network of the user: the portal is on the
        // network of the device itself.
        snprintf(out, len, "%s", XTOUCH_PORTAL_URL);
    }

    provision_state_unlock();

    return true;
}

bool xtouch_provision_network(char *out, size_t len)
{
    if (out == NULL || len == 0)
    {
        return false;
    }

    provision_state_lock();

    if (provisionNetwork[0] != '\0')
    {
        snprintf(out, len, "%s", provisionNetwork);
    }
    else
    {
        snprintf(out, len, "%s", provisionSsid);
    }

    provision_state_unlock();

    return true;
}

bool xtouch_provision_on_network(void)
{
    provision_state_lock();
    bool onNetwork = provisionOnNetwork;
    provision_state_unlock();

    return onNetwork;
}

bool xtouch_provision_start(void)
{    if (provisionState == XTOUCH_PROVISION_RUNNING || provisionState == XTOUCH_PROVISION_STARTING)
    {
        return true;
    }

    if (!xtouch_provision_identity(provisionSsid, sizeof(provisionSsid),
                                    provisionPassword, sizeof(provisionPassword)))
    {
        provision_set_state(XTOUCH_PROVISION_FAILED, "The device could not tell who it is.");
        return false;
    }

    provisionSaved = false;
    provision_set_state(XTOUCH_PROVISION_STARTING, NULL);

    // The lock of the state of the portal is made before the state is
    // written, so the screen of the device can read it from the start.
    if (provisionStateMutex == NULL)
    {
        provisionStateMutex = xSemaphoreCreateMutex();
    }

    // The screen of the setup is drawn right after this, so the network of
    // the device has to be known now. The task of the portal works it out
    // again, but the screen cannot wait for a task.
    provision_read_network_state();

    ConsoleInfo.print(F("[XTouch][Provision] The screen of the setup shows the page "));

    {
        char url[48] = "";
        xtouch_provision_url(url, sizeof(url));
        ConsoleInfo.println(url);
    }

    if (provisionTask != NULL)
    {
        // A task of an earlier run is still winding down.
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }

    TaskHandle_t created = xTaskCreateStaticPinnedToCore(provision_task, "provision",
                                                         XTOUCH_PROVISION_STACK, NULL, 1,
                                                         provisionTaskStack, &provisionTaskControl,
                                                         0);

    if (created == NULL)
    {
        provisionTask = NULL;
        provision_set_state(XTOUCH_PROVISION_FAILED, "The portal could not be started.");
        return false;
    }

    return true;
}

void xtouch_provision_stop(void)
{
    provisionRunning = false;
    WiFi.softAPdisconnect(true);
    provision_set_state(XTOUCH_PROVISION_IDLE, NULL);
}

XTouchProvisionState xtouch_provision_state(void)
{
    return provisionState;
}

// The state of the task of the portal.
//
// It is a way to see what the portal is doing when the page does not
// open: the state tells whether the task is waiting, running or gone.
const char *xtouch_provision_task_state(void)
{
    static const char *state = "the portal is not there";

    if (provisionTask == NULL)
    {
        return state;
    }

    switch (eTaskGetState(provisionTask))
    {
    case eRunning:
        state = "running";
        break;
    case eReady:
        state = "ready";
        break;
    case eBlocked:
        state = "waiting";
        break;
    case eSuspended:
        state = "held";
        break;
    case eDeleted:
        state = "gone";
        break;
    default:
        state = "unknown";
        break;
    }

    return state;
}

const char *xtouch_provision_message(void)
{
    return provisionMessage;
}

bool xtouch_provision_saved(void)
{
    return provisionSaved;
}

// True when the device has to start itself again after the settings were
// stored.
//
// The device starts itself again only when the network changed: the device
// has to join the new network, and the only honest way of doing that is to
// start. Every other setting is taken by the device that is running.
bool xtouch_provision_restart_wanted(void)
{
    return provisionRestartWanted;
}

void xtouch_provision_reset(void)
{
    provisionSaved = false;
    provisionRestartWanted = false;
}

// True while the portal is serving a browser.
//
// The printer waits for this to be over before it makes a *new* try: the
// handshake of TLS wants room that the page is using at that moment. The
// connection that is already there is not touched: the page of the setup and
// the printer talk at the same time.
bool xtouch_provision_serving(void)
{
    return provisionServing;
}
