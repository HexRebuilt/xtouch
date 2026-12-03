#ifndef _XLCD_NET
#define _XLCD_NET

#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Update.h>
#include <MD5Builder.h>
#include "bbl-certs.h"

// All firmware/OTA traffic is pinned to the xperiments.in certificate. This is
// the only host the OTA endpoints point at.
static void xtouch_net_begin_pinned(HTTPClient &http, WiFiClientSecure &client, const char *url, String &normalizedUrl)
{
    client.setCACert(xperiments_in);

    // The device does not wait for ever.
    //
    // A place that does not answer must not hold the device up: the page of
    // the setup has to be there and the screen has to keep running. Ten
    // seconds is long enough for a place that is there.
    client.setHandshakeTimeout(5);

    normalizedUrl = url;
    normalizedUrl.replace("http://", "https://");
    http.begin(client, normalizedUrl);
    http.setTimeout(10000);
}

// Fetch a small text resource (e.g. ota.json) into a String.
bool xtouch_net_get_string(const char *url, String &out)
{
    WiFiClientSecure client;
    HTTPClient http;
    String normalized;

    xtouch_net_begin_pinned(http, client, url, normalized);
    int httpCode = http.GET();
    bool ok = (httpCode == HTTP_CODE_OK);
    if (ok)
    {
        out = http.getString();
    }
    http.end();
    return ok;
}

// Stream a firmware image straight into the OTA partition and verify its MD5.
// Returns 0 on success, negative on failure. No file is written to LittleFS,
// because the 128 KB data partition cannot hold a ~1.5 MB image.
int xtouch_net_install_firmware(const char *url, const char *md5, void (*onProgress)(int) = NULL)
{
    WiFiClientSecure client;
    HTTPClient http;
    String normalized;

    xtouch_net_begin_pinned(http, client, url, normalized);
    int httpCode = http.GET();
    if (httpCode != HTTP_CODE_OK)
    {
        http.end();
        return -1;
    }

    int totalSize = http.getSize();
    size_t expected = (totalSize > 0) ? (size_t)totalSize : 0;

    if (!Update.begin(totalSize > 0 ? totalSize : UPDATE_SIZE_UNKNOWN, U_FLASH))
    {
        http.end();
        return -2;
    }

    if (md5 != NULL && strlen(md5) > 0)
    {
        Update.setMD5(md5);
    }

    Stream *stream = &http.getStream();
    uint8_t buffer[1024];
    size_t written = 0;
    int lastProgress = -1;

    while (true)
    {
        size_t available = stream->available();
        if (available == 0)
        {
            if (!http.connected())
            {
                break;
            }
            delay(2);
            continue;
        }

        int toRead = (int)((available < sizeof(buffer)) ? available : sizeof(buffer));
        int bytesRead = stream->readBytes(buffer, toRead);
        if (bytesRead <= 0)
        {
            break;
        }

        if (Update.write(buffer, bytesRead) != (size_t)bytesRead)
        {
            Update.abort();
            http.end();
            return -3;
        }

        written += bytesRead;

        if (onProgress != NULL && expected > 0)
        {
            int progress = (int)((written * 100) / expected);
            if (progress != lastProgress)
            {
                onProgress(progress);
                lastProgress = progress;
            }
        }
    }

    bool sizeOk = (expected == 0) || (written == expected);
    bool endOk = Update.end(true);
    http.end();

    if (!sizeOk || !endOk || !Update.isFinished())
    {
        return -4;
    }

    return 0;
}

#endif
