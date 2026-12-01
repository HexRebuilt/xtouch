#ifndef _XLCD_PROVISION_PORTAL
#define _XLCD_PROVISION_PORTAL

// The page of the provisioning portal.
//
// The phone that opens the portal has no internet, so the page brings
// everything it needs with it: no outside font, no outside script, no
// outside picture.
//
// The module is free of Arduino, of the network stack and of mbedTLS, so the
// native test can check it on the host.

#include <stddef.h>
#include <stdio.h>
#include <string.h>

// The largest page that is built. The page is a few kilobytes; the buffer
// only has to be big enough for it.
#define XTOUCH_PORTAL_PAGE_MAX 4096

// Writes a value into a page, without letting it break the page.
static size_t xtouch_portal_escape(const char *value, char *out, size_t outLen)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    size_t written = 0;

    for (const char *p = (value != NULL) ? value : ""; *p != '\0'; p++)
    {
        const char *replacement = NULL;

        switch (*p)
        {
        case '&':
            replacement = "&" "amp;";
            break;
        case '<':
            replacement = "&" "lt;";
            break;
        case '>':
            replacement = "&" "gt;";
            break;
        case '"':
            replacement = "&" "quot;";
            break;
        case '\'':
            replacement = "&" "#39;";
            break;
        default:
            break;
        }

        if (replacement != NULL)
        {
            size_t length = strlen(replacement);

            if (written + length >= outLen)
            {
                break;
            }

            memcpy(out + written, replacement, length);
            written += length;
        }
        else
        {
            if (written + 1 >= outLen)
            {
                break;
            }

            out[written++] = *p;
        }
    }

    out[written] = '\0';

    return written;
}

// The page that asks for the network and the printer.
static size_t xtouch_portal_page(char *out, size_t outLen,
                                 const char *deviceName,
                                 const char *ssid,
                                 const char *password,
                                 const char *url)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    char name[64];
    char network[64];
    char secret[64];
    char address[64];

    xtouch_portal_escape(deviceName, name, sizeof(name));
    xtouch_portal_escape(ssid, network, sizeof(network));
    xtouch_portal_escape(password, secret, sizeof(secret));
    xtouch_portal_escape(url, address, sizeof(address));

    int written = snprintf(out, outLen,
                           "<!DOCTYPE html>\n"
                           "<html lang=\"en\">\n"
                           "<head>\n"
                           "<meta charset=\"utf-8\">\n"
                           "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
                           "<title>xTouch setup</title>\n"
                           "<style>\n"
                           "*{box-sizing:border-box}\n"
                           "body{margin:0;padding:20px;background:#f5f5f7;color:#1d1d1f;"
                           "font:16px/1.5 -apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif}\n"
                           "main{max-width:520px;margin:0 auto}\n"
                           "h1{font-size:26px;margin:0 0 6px}\n"
                           "h2{font-size:18px;margin:26px 0 10px;color:#6e6e73}\n"
                           "p{margin:0 0 14px}\n"
                           ".card{background:#fff;border-radius:14px;padding:18px;margin-bottom:16px;"
                           "box-shadow:0 1px 3px rgba(0,0,0,.08)}\n"
                           "label{display:block;margin-bottom:12px;font-size:14px;color:#6e6e73}\n"
                           "input{width:100%%;margin-top:5px;padding:12px;font-size:16px;border:1px solid #d2d2d7;"
                           "border-radius:10px;background:#fff;color:#1d1d1f}\n"
                           "input:focus{outline:2px solid #0071e3;outline-offset:1px}\n"
                           "button{width:100%%;padding:14px;font-size:17px;font-weight:600;color:#fff;"
                           "background:#0071e3;border:0;border-radius:12px}\n"
                           "button:active{background:#006edb}\n"
                           "code{font-family:'SF Mono',Menlo,Consolas,monospace;background:#f0f0f5;"
                           "padding:2px 6px;border-radius:6px}\n"
                           ".note{font-size:14px;color:#6e6e73}\n"
                           "</style>\n"
                           "</head>\n"
                           "<body>\n"
                           "<main>\n"
                           "<h1>xTouch setup</h1>\n"
                           "<p class=\"note\">Device %s</p>\n"
                           "<div class=\"card\">\n"
                           "<p><b>1.</b> Join the network <code>%s</code> with the password <code>%s</code>.</p>\n"
                           "<p><b>2.</b> Open <code>%s</code> in the browser.</p>\n"
                           "<p class=\"note\">The certificate of the device is new, so the browser asks "
                           "whether to trust it. That is expected.</p>\n"
                           "</div>\n"
                           "<div class=\"card\">\n"
                           "<h2>3. The network of the device</h2>\n"
                           "<form method=\"POST\" action=\"/save\">\n"
                           "<label>Network name<input name=\"ssid\" autocapitalize=\"none\" "
                           "autocorrect=\"off\" spellcheck=\"false\" required></label>\n"
                           "<label>Network password<input name=\"pwd\" type=\"password\" "
                           "autocapitalize=\"none\" autocorrect=\"off\" spellcheck=\"false\"></label>\n"
                           "<h2>The printer (optional)</h2>\n"
                           "<label>Address of the printer<input name=\"host\" autocapitalize=\"none\" "
                           "autocorrect=\"off\" spellcheck=\"false\" placeholder=\"192.168.1.10\"></label>\n"
                           "<label>Access code<input name=\"accessCode\" autocapitalize=\"none\" "
                           "autocorrect=\"off\" spellcheck=\"false\"></label>\n"
                           "<label>Serial number<input name=\"serial\" autocapitalize=\"none\" "
                           "autocorrect=\"off\" spellcheck=\"false\"></label>\n"
                           "<label>Model<input name=\"model\" autocapitalize=\"none\" autocorrect=\"off\" "
                           "spellcheck=\"false\" placeholder=\"P1P\"></label>\n"
                           "<h2>The updates of the device (optional)</h2>\n"
                           "<label>Where the device looks for its updates<input name=\"otaUrl\" "
                           "autocapitalize=\"none\" autocorrect=\"off\" spellcheck=\"false\" "
                           "placeholder=\"https://example.org/xtouch/ota.json\"></label>\n"
                           "<p class=\"note\">The address of the page that flashes the device. Leave it "
                           "empty to keep the address the device knows.</p>\n"
                           "<button type=\"submit\">Save and restart</button>\n"
                           "</form>\n"
                           "</div>\n"
                           "</main>\n"
                           "</body>\n"
                           "</html>\n",
                           name, network, secret, address);

    if (written <= 0 || (size_t)written >= outLen)
    {
        return 0;
    }

    return (size_t)written;
}

// The page that says the settings were saved.
static size_t xtouch_portal_done(char *out, size_t outLen, const char *deviceName)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    char name[64];
    xtouch_portal_escape(deviceName, name, sizeof(name));

    int written = snprintf(out, outLen,
                           "<!DOCTYPE html>\n"
                           "<html lang=\"en\">\n"
                           "<head>\n"
                           "<meta charset=\"utf-8\">\n"
                           "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
                           "<title>xTouch setup</title>\n"
                           "<style>\n"
                           "body{margin:0;padding:24px;background:#f5f5f7;color:#1d1d1f;text-align:center;"
                           "font:16px/1.5 -apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif}\n"
                           "h1{font-size:26px;margin:0 0 10px}\n"
                           "p{color:#6e6e73}\n"
                           "</style>\n"
                           "</head>\n"
                           "<body>\n"
                           "<h1>Saved</h1>\n"
                           "<p>The device %s restarts and joins the network.</p>\n"
                           "<p>It can be closed after a moment. The screen of the device shows when it "
                           "is connected.</p>\n"
                           "</body>\n"
                           "</html>\n",
                           name);

    if (written <= 0 || (size_t)written >= outLen)
    {
        return 0;
    }

    return (size_t)written;
}

// The page that says something went wrong.
static size_t xtouch_portal_error(char *out, size_t outLen, const char *message)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    char text[256];
    xtouch_portal_escape(message, text, sizeof(text));

    int written = snprintf(out, outLen,
                           "<!DOCTYPE html>\n"
                           "<html lang=\"en\">\n"
                           "<head>\n"
                           "<meta charset=\"utf-8\">\n"
                           "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
                           "<title>xTouch setup</title>\n"
                           "<style>\n"
                           "body{margin:0;padding:24px;background:#f5f5f7;color:#1d1d1f;text-align:center;"
                           "font:16px/1.5 -apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif}\n"
                           "h1{font-size:26px;margin:0 0 10px}\n"
                           "p{color:#6e6e73}\n"
                           "</style>\n"
                           "</head>\n"
                           "<body>\n"
                           "<h1>Not saved</h1>\n"
                           "<p>%s</p>\n"
                           "<p><a href=\"/\">Back to the form</a></p>\n"
                           "</body>\n"
                           "</html>\n",
                           text);

    if (written <= 0 || (size_t)written >= outLen)
    {
        return 0;
    }

    return (size_t)written;
}

#endif
