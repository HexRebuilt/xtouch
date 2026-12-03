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
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <new>

#include "xtouch/provisioning.h"
#include "xtouch/provision_net.hpp"
#include "xtouch/provision_cert.hpp"
#include "xtouch/provision_tls.hpp"
#include "xtouch/provision_http.hpp"
#include "xtouch/provision_form.hpp"
#include "xtouch/provision_portal.hpp"
#include "xtouch/cloud.h"
#include "xtouch/datasource.h"
#include "xtouch/filesystem.h"
#include "xtouch/paths.h"
#include "xtouch/secrets.h"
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

// The stack of the task of the portal. It has to hold the certificate of the
// device and the session of the connection.
#define XTOUCH_PROVISION_STACK 12288

// The largest request the portal reads. The form of the page is small.
#define XTOUCH_PROVISION_REQUEST_MAX 2048

// How long the portal waits for the browser to say something.
#define XTOUCH_PROVISION_TIMEOUT 8000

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

static volatile bool provisionRunning = false;
static volatile bool provisionSaved = false;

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

// How long the device waits between two looks for the networks.
#define XTOUCH_PROVISION_SCAN_INTERVAL 15000

static TaskHandle_t provisionTask = NULL;

// Everything the portal needs while it runs.
//
// It lives in the heap and not in the memory of the program, because the
// static memory of the chip is small and the portal is only needed while a
// device is being set up.
struct XTouchProvisionContext
{
    char certificate[XTOUCH_CERT_PEM_MAX];
    char privateKey[XTOUCH_CERT_KEY_PEM_MAX];
    char page[XTOUCH_PORTAL_PAGE_MAX];
    XTouchTlsSession session;
};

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
static bool provision_certificate(XTouchProvisionContext *context)
{
    if (context == NULL)
    {
        return false;
    }

    Preferences preferences;

    if (!preferences.begin(XTOUCH_PROVISION_NAMESPACE, false))
    {
        return false;
    }

    size_t certificateLen = preferences.getBytes(XTOUCH_PROVISION_KEY_CERTIFICATE,
                                                 context->certificate, sizeof(context->certificate));
    size_t privateLen = preferences.getBytes(XTOUCH_PROVISION_KEY_PRIVATE,
                                             context->privateKey, sizeof(context->privateKey));
    preferences.end();

    if (certificateLen > 0 && privateLen > 0 &&
        certificateLen < sizeof(context->certificate) && privateLen < sizeof(context->privateKey))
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
                                 context->certificate, sizeof(context->certificate),
                                 context->privateKey, sizeof(context->privateKey)) != 0)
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

// Reads the whole request of the browser. Returns false when the browser
// says nothing for too long or when the request does not fit.
static bool provision_read_request(XTouchTlsSession *session, char *buffer, size_t bufferLen, size_t *outLen)
{
    size_t used = 0;
    uint32_t deadline = millis() + XTOUCH_PROVISION_TIMEOUT;

    while ((int32_t)(millis() - deadline) < 0)
    {
        XTouchHttpRequest request;
        XTouchHttpParse parse = xtouch_http_parse(buffer, used, request);

        if (parse == XTOUCH_HTTP_READY)
        {
            if (request.headerLen + request.bodyLen > bufferLen)
            {
                return false;
            }

            if (used >= request.headerLen + request.bodyLen)
            {
                *outLen = request.headerLen + request.bodyLen;
                return true;
            }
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

    uint32_t deadline = millis() + XTOUCH_PROVISION_TIMEOUT;
    size_t written = 0;

    while (written < headerLen)
    {
        int step = xtouch_tls_write(session, (const unsigned char *)header + written, headerLen - written);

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

    written = 0;

    while (written < bodyLen)
    {
        int step = xtouch_tls_write(session, (const unsigned char *)body + written, bodyLen - written);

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

// The values the device knows, so the page of the portal can show them and
// the user only has to type what he wants to change.
//
// The passwords are never shown: an empty field keeps the password the
// device knows.
static void provision_current_fields(XTouchFormFields &fields)
{
    memset(&fields, 0, sizeof(fields));

    // The settings of the device: the source of the status comes from them.
    DynamicJsonDocument settings = xtouch_filesystem_readJson(LittleFS, xtouch_paths_settings, false, 2048);

    xtouch_form_read_settings(settings, fields);

    if (!xtouch_filesystem_exist(LittleFS, xtouch_paths_config))
    {
        return;
    }

    DynamicJsonDocument document = xtouch_filesystem_readJson(LittleFS, xtouch_paths_config);

    xtouch_form_read_config(document, fields);

    // The secrets are not in the file: they are in the store of the
    // secrets, so the page of the portal knows them.
    xtouch_secret_give_to_fields(fields);

    // The passwords stay out of the page. An empty field keeps the password
    // the device knows.
    fields.password[0] = '\0';
    fields.cloudPassword[0] = '\0';
    fields.bambuddyKey[0] = '\0';
    fields.brokerPassword[0] = '\0';
}

// Writes the configuration the firmware reads at boot. The part of the
// printer that the form leaves empty is kept, so a device that is set up
// again does not forget its printer.
//
// The fields are not taken as a constant reference: the document has to
// copy the texts of the fields, and ArduinoJson only copies a text that is
// given as a "char *".
static bool provision_save_config(XTouchFormFields &fields)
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
    // knows.
    if (fields.bambuddyKey[0] != '\0')
    {
        xtouch_secret_put_in_settings(document, XTOUCH_SECRET_BAMBU_KEY, fields.bambuddyKey);
    }
    else
    {
        document.remove(XTOUCH_SECRET_BAMBU_KEY);
    }

    if (fields.brokerPassword[0] != '\0')
    {
        xtouch_secret_put_in_settings(document, XTOUCH_SECRET_BROKER_PASSWORD, fields.brokerPassword);
    }
    else
    {
        document.remove(XTOUCH_SECRET_BROKER_PASSWORD);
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

    int found = WiFi.scanNetworks(false, true);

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
// band. The task keeps the portal free, so the page of the portal is served
// while the device is looking around.
static void provision_networks_task(void *parameter)
{
    (void)parameter;

    while (provisionRunning)
    {
        // The first scan is done right away: the page of the portal should
        // offer the networks as soon as it is opened.
        provision_networks_collect();

        if (!provisionRunning)
        {
            break;
        }

        vTaskDelay(XTOUCH_PROVISION_SCAN_INTERVAL / portTICK_PERIOD_MS);
    }

    vTaskDelete(NULL);
}

// Serves one request of the browser.
static void provision_serve(XTouchProvisionContext *context, WiFiClient &client)
{
    XTouchTlsTransport transport;
    transport.read = provision_client_read;
    transport.write = provision_client_write;
    transport.context = &client;

    if (xtouch_tls_begin(&context->session, context->certificate, context->privateKey, transport) != 0)
    {
        ConsoleError.println(F("[XTouch][Provision] The secure connection could not be prepared"));
        return;
    }

    uint32_t deadline = millis() + XTOUCH_PROVISION_TIMEOUT;
    int result = 0;

    while ((int32_t)(millis() - deadline) < 0)
    {
        result = xtouch_tls_handshake(&context->session);

        if (result == 0)
        {
            break;
        }

        if (result != MBEDTLS_ERR_SSL_WANT_READ && result != MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            ConsoleError.println(F("[XTouch][Provision] The secure connection failed"));
            xtouch_tls_end(&context->session);
            return;
        }

        delay(5);
    }

    if (result != 0)
    {
        xtouch_tls_end(&context->session);
        return;
    }

    char request[XTOUCH_PROVISION_REQUEST_MAX];
    size_t requestLen = 0;

    if (!provision_read_request(&context->session, request, sizeof(request), &requestLen))
    {
        xtouch_tls_end(&context->session);
        return;
    }

    XTouchHttpRequest parsed;
    XTouchHttpParse parse = xtouch_http_parse(request, requestLen, parsed);

    if (parse != XTOUCH_HTTP_READY)
    {
        provision_write_response(&context->session, 400, "text/plain", "Bad request", 11);
        xtouch_tls_end(&context->session);
        return;
    }

    const char *body = request + parsed.headerLen;
    size_t bodyLen = parsed.bodyLen;

    if (parsed.method == XTOUCH_HTTP_GET && strcmp(parsed.path, "/") == 0)
    {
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
        const char *password = provisionOnNetwork ? "" : provisionPassword;

        // The list of the networks is read while the lock is held, so the
        // page never shows half of a list.
        if (provisionNetworksMutex != NULL)
        {
            xSemaphoreTake(provisionNetworksMutex, portMAX_DELAY);
        }

        size_t pageLen = xtouch_portal_page(context->page, sizeof(context->page),
                                            provisionSsid, xtouch_provision_network(), password,
                                            xtouch_provision_url(), &current,
                                            printers, printerCount, xtouch_cloud_paired_id(),
                                            provisionNetworks, provisionNetworkCount);

        if (provisionNetworksMutex != NULL)
        {
            xSemaphoreGive(provisionNetworksMutex);
        }

        provision_write_response(&context->session, 200, "text/html; charset=utf-8",
                                 context->page, pageLen);
    }
    else if (parsed.method == XTOUCH_HTTP_POST && strcmp(parsed.path, "/save") == 0)
    {
        XTouchFormFields fields;
        memset(&fields, 0, sizeof(fields));

        bool haveSsid = xtouch_form_get(body, bodyLen, XTOUCH_FORM_SSID, fields.ssid, sizeof(fields.ssid));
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

        if (!haveSsid || fields.ssid[0] == '\0')
        {
            size_t pageLen = xtouch_portal_error(context->page, sizeof(context->page),
                                                 "The name of the network is missing.");
            provision_write_response(&context->session, 400, "text/html; charset=utf-8",
                                     context->page, pageLen);
        }
        else if (!provision_save_config(fields) || !provision_save_settings(fields))
        {
            size_t pageLen = xtouch_portal_error(context->page, sizeof(context->page),
                                                 "The settings could not be stored.");
            provision_write_response(&context->session, 500, "text/html; charset=utf-8",
                                     context->page, pageLen);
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

            size_t pageLen = xtouch_portal_done(context->page, sizeof(context->page), provisionSsid);
            provision_write_response(&context->session, 200, "text/html; charset=utf-8",
                                     context->page, pageLen);
            provisionSaved = true;
            provision_set_state(XTOUCH_PROVISION_SAVED, "The settings were stored.");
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

        size_t pageLen = xtouch_portal_page(context->page, sizeof(context->page),
                                            provisionSsid, provisionSsid, provisionPassword,
                                            XTOUCH_PORTAL_URL, &current,
                                            printers, printerCount, xtouch_cloud_paired_id(),
                                            provisionNetworks, provisionNetworkCount);
        provision_write_response(&context->session, 200, "text/html; charset=utf-8",
                                 context->page, pageLen);
    }
    else
    {
        provision_write_response(&context->session, 404, "text/plain", "Not found", 9);
    }

    xtouch_tls_end(&context->session);
}

// Reads from the socket of the browser.
static int provision_client_read(void *context, unsigned char *buffer, size_t length)
{
    WiFiClient *client = (WiFiClient *)context;

    if (client->available() == 0)
    {
        return MBEDTLS_ERR_SSL_WANT_READ;
    }

    int got = client->read(buffer, length);

    if (got < 0)
    {
        return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }

    return got;
}

// Writes to the socket of the browser.
static int provision_client_write(void *context, const unsigned char *buffer, size_t length)
{
    WiFiClient *client = (WiFiClient *)context;
    size_t sent = client->write(buffer, length);

    if (sent == 0)
    {
        return MBEDTLS_ERR_SSL_WANT_WRITE;
    }

    return (int)sent;
}

// The task of the portal.
static void provision_task(void *parameter)
{
    (void)parameter;

    XTouchProvisionContext *context = new (std::nothrow) XTouchProvisionContext();

    if (context == NULL)
    {
        ConsoleError.println(F("[XTouch][Provision] There is not enough memory for the portal"));
        provision_set_state(XTOUCH_PROVISION_FAILED, "There is not enough memory for the portal.");
        vTaskDelete(NULL);
        return;
    }

    // The page of the portal is the biggest thing the portal holds, so the
    // room that is left is worth knowing about.
    ConsoleInfo.printf("[XTouch][Provision] The portal has %d bytes of memory left\n",
                       (int)ESP.getFreeHeap());

    // The certificate is made before the access point is opened, so a phone
    // that connects right away finds a portal that answers.
    if (!provision_certificate(context))
    {
        delete context;
        provision_set_state(XTOUCH_PROVISION_FAILED, "The certificate could not be made.");
        vTaskDelete(NULL);
        return;
    }

    // The access point is opened next to the network when there is one, so
    // the printer keeps talking to the device while it is being set up.
    wifi_mode_t mode = WIFI_AP;

    if (WiFi.getMode() & WIFI_MODE_STA)
    {
        mode = WIFI_AP_STA;
    }

    WiFi.mode(mode);

    if (!WiFi.softAP(provisionSsid, provisionPassword))
    {
        delete context;
        provision_set_state(XTOUCH_PROVISION_FAILED, "The access point could not be opened.");
        vTaskDelete(NULL);
        return;
    }

    WiFiServer *server = new (std::nothrow) WiFiServer(XTOUCH_PROVISION_PORT);

    if (server == NULL)
    {
        WiFi.softAPdisconnect(true);
        delete context;
        provision_set_state(XTOUCH_PROVISION_FAILED, "There is not enough memory for the portal.");
        vTaskDelete(NULL);
        return;
    }

    server->begin();

    // The address of the portal and the network the device is on.
    //
    // The device is on the network of the user when it was set up already.
    // The portal is then on the address of the device there, and the phone
    // does not have to join the network of the device first.
    provisionOnNetwork = (WiFi.status() == WL_CONNECTED);

    if (provisionOnNetwork)
    {
        String address = WiFi.localIP().toString();
        snprintf(provisionUrl, sizeof(provisionUrl), "https://%s/", address.c_str());

        String network = WiFi.SSID();
        snprintf(provisionNetwork, sizeof(provisionNetwork), "%s", network.c_str());
    }
    else
    {
        provisionUrl[0] = '\0';
        snprintf(provisionNetwork, sizeof(provisionNetwork), "%s", provisionSsid);
    }

    provisionRunning = true;
    provision_set_state(XTOUCH_PROVISION_RUNNING, NULL);

    ConsoleInfo.print(F("[XTouch][Provision] The portal is ready at "));
    ConsoleInfo.println(xtouch_provision_url());

    if (provisionOnNetwork)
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

    // The networks around the device are looked for while the portal waits,
    // so the page can offer them without a delay.
    if (xTaskCreate(provision_networks_task, "provision_networks", 4096, NULL, 1, NULL) != pdPASS)
    {
        ConsoleError.println(F("[XTouch][Provision] The networks cannot be looked for"));
    }

    while (provisionRunning)
    {
        WiFiClient client = server->available();

        if (!client)
        {
            vTaskDelay(20 / portTICK_PERIOD_MS);
            continue;
        }

        provision_serve(context, client);
        client.stop();
    }

    server->stop();
    delete server;

    WiFi.softAPdisconnect(true);
    delete context;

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

const char *xtouch_provision_url(void)
{
    if (provisionUrl[0] != '\0')
    {
        return provisionUrl;
    }

    // The device has no network of the user: the portal is on the network of
    // the device itself.
    return XTOUCH_PORTAL_URL;
}

const char *xtouch_provision_network(void)
{
    if (provisionNetwork[0] != '\0')
    {
        return provisionNetwork;
    }

    return provisionSsid;
}

bool xtouch_provision_on_network(void)
{
    return provisionOnNetwork;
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

    if (provisionTask != NULL)
    {
        // A task of an earlier run is still winding down.
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }

    BaseType_t created = xTaskCreatePinnedToCore(provision_task, "provision",
                                                  XTOUCH_PROVISION_STACK, NULL, 1,
                                                  &provisionTask, 0);

    if (created != pdPASS)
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

const char *xtouch_provision_message(void)
{
    return provisionMessage;
}

bool xtouch_provision_saved(void)
{
    return provisionSaved;
}

void xtouch_provision_reset(void)
{
    provisionSaved = false;
}
