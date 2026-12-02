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
// namespace: the namespace of the small settings is cleared on every boot.
#define XTOUCH_PROVISION_NAMESPACE "xtouchap"
#define XTOUCH_PROVISION_KEY_PASSWORD "pwd"
#define XTOUCH_PROVISION_KEY_CERTIFICATE "cert"
#define XTOUCH_PROVISION_KEY_PRIVATE "priv"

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

static volatile bool provisionRunning = false;
static volatile bool provisionSaved = false;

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

// The identifier of the device: the address of the chip as twelve
// hexadecimal digits.
static bool provision_device_id(char *out, size_t outLen)
{
    uint8_t mac[6] = {0, 0, 0, 0, 0, 0};

    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK)
    {
        return false;
    }

    int written = snprintf(out, outLen, "%02X%02X%02X%02X%02X%02X",
                            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    return written > 0 && (size_t)written < outLen;
}

// The random material the password of the access point is built from. It is
// drawn once and kept afterwards, so the password on the screen does not
// change from one boot to the next.
static bool provision_password_material(unsigned char *material)
{
    Preferences preferences;

    if (!preferences.begin(XTOUCH_PROVISION_NAMESPACE, false))
    {
        ConsoleError.println(F("[XTouch][Provision] The storage is not available"));
        return false;
    }

    size_t got = preferences.getBytes(XTOUCH_PROVISION_KEY_PASSWORD, material, XTOUCH_AP_PASSWORD_ENTROPY);
    preferences.end();

    if (got == XTOUCH_AP_PASSWORD_ENTROPY)
    {
        return true;
    }

    // The first time: draw new material and keep it.
    esp_fill_random(material, XTOUCH_AP_PASSWORD_ENTROPY);

    if (!preferences.begin(XTOUCH_PROVISION_NAMESPACE, false))
    {
        return false;
    }

    size_t stored = preferences.putBytes(XTOUCH_PROVISION_KEY_PASSWORD, material, XTOUCH_AP_PASSWORD_ENTROPY);
    preferences.end();

    return stored == XTOUCH_AP_PASSWORD_ENTROPY;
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

    if (!xtouch_filesystem_exist(LittleFS, xtouch_paths_config))
    {
        return;
    }

    DynamicJsonDocument document = xtouch_filesystem_readJson(LittleFS, xtouch_paths_config);

    xtouch_form_read_config(document, fields);

    // The secrets are not in the file: they are in the store of the
    // secrets, so the page of the portal knows them.
    xtouch_secret_give_to_fields(fields);

    // The passwords stay out of the page.
    fields.password[0] = '\0';
    fields.cloudPassword[0] = '\0';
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

        size_t pageLen = xtouch_portal_page(context->page, sizeof(context->page),
                                            provisionSsid, provisionSsid, provisionPassword,
                                            XTOUCH_PORTAL_URL, &current,
                                            printers, printerCount, xtouch_cloud_paired_id());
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

        if (!haveSsid || fields.ssid[0] == '\0')
        {
            size_t pageLen = xtouch_portal_error(context->page, sizeof(context->page),
                                                 "The name of the network is missing.");
            provision_write_response(&context->session, 400, "text/html; charset=utf-8",
                                     context->page, pageLen);
        }
        else if (!provision_save_config(fields))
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
                    xTouchConfig.xTouchDataSource = XTOUCH_DATASOURCE_BAMBU_CLOUD;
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
                                            printers, printerCount, xtouch_cloud_paired_id());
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

    provisionRunning = true;
    provision_set_state(XTOUCH_PROVISION_RUNNING, NULL);

    ConsoleInfo.print(F("[XTouch][Provision] The portal is ready at "));
    ConsoleInfo.println(XTOUCH_PORTAL_URL);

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

    char deviceId[16];

    if (!provision_device_id(deviceId, sizeof(deviceId)))
    {
        return false;
    }

    if (xtouch_ap_ssid(deviceId, ssid, ssidLen) == 0)
    {
        return false;
    }

    unsigned char material[XTOUCH_AP_PASSWORD_ENTROPY];

    if (!provision_password_material(material))
    {
        return false;
    }

    if (xtouch_ap_password(material, sizeof(material), password, passwordLen) == 0)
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
