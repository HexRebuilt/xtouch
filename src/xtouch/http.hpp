#ifndef _XLCD_HTTP
#define _XLCD_HTTP

// Small HTTP helper shared by the remote data sources (Bambuddy REST, the
// Bambu Cloud catalogue, the provisioning portal).

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>

// Performs a GET request and returns the body. Plain HTTP and HTTPS are both
// supported; HTTPS accepts the self-signed certificates a local server may
// present, because the device talks to servers on the user's own network.
inline bool xtouch_http_get(const char *url, const char *apiKey, String &out, int &status)
{
    if (url == NULL || url[0] == '\0')
    {
        status = -1;
        return false;
    }

    HTTPClient http;
    WiFiClient plainClient;
    WiFiClientSecure secureClient;

    if (strncmp(url, "https://", 8) == 0)
    {
        secureClient.setInsecure();
        http.begin(secureClient, url);
    }
    else
    {
        http.begin(plainClient, url);
    }

    if (apiKey != NULL && apiKey[0] != '\0')
    {
        http.addHeader("X-API-Key", apiKey);
    }
    http.setTimeout(8000);

    status = http.GET();
    bool ok = (status == HTTP_CODE_OK);
    if (ok)
    {
        out = http.getString();
    }
    http.end();

    return ok;
}

#endif
