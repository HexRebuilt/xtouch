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

#include "provision_fields.h"

// The largest page that is built. The page is a few kilobytes; the buffer
// only has to be big enough for it.
#define XTOUCH_PORTAL_PAGE_MAX 6144

// The list of the printers of the account. It is a part of the page, so it
// has a room of its own.
#define XTOUCH_PORTAL_OPTIONS_MAX 1024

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

// The page that asks for the network, the printer and the account of the
// cloud.
//
// The values the device knows are already in the form, so the user only has
// to type what he wants to change. The passwords are never shown: an empty
// field keeps the password the device knows.
//
// The printers of the account of the user are offered in a list, so the user
// chooses the printer the device watches without typing anything.
static size_t xtouch_portal_page(char *out, size_t outLen,
                                 const char *deviceName,
                                 const char *ssid,
                                 const char *password,
                                 const char *url,
                                 const XTouchFormFields *current,
                                 const XTouchPortalPrinter *printers,
                                 int printerCount,
                                 const char *pairedId)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    char name[64];
    char network[64];
    char secret[64];
    char address[64];

    // The values of the form. A device without a configuration has none of
    // them, and the form is then empty.
    char knownNetwork[XTOUCH_FORM_SSID_MAX];
    char knownHost[XTOUCH_FORM_HOST_MAX];
    char knownAccessCode[XTOUCH_FORM_ACCESS_CODE_MAX];
    char knownSerial[XTOUCH_FORM_SERIAL_MAX];
    char knownModel[XTOUCH_FORM_MODEL_MAX];
    char knownOtaUrl[XTOUCH_FORM_OTA_URL_MAX];
    char knownCloudRegion[XTOUCH_FORM_CLOUD_REGION_MAX];
    char knownCloudEmail[XTOUCH_FORM_CLOUD_EMAIL_MAX];

    knownNetwork[0] = '\0';
    knownHost[0] = '\0';
    knownAccessCode[0] = '\0';
    knownSerial[0] = '\0';
    knownModel[0] = '\0';
    knownOtaUrl[0] = '\0';
    knownCloudRegion[0] = '\0';
    knownCloudEmail[0] = '\0';

    if (current != NULL)
    {
        xtouch_portal_escape(current->ssid, knownNetwork, sizeof(knownNetwork));
        xtouch_portal_escape(current->host, knownHost, sizeof(knownHost));
        xtouch_portal_escape(current->accessCode, knownAccessCode, sizeof(knownAccessCode));
        xtouch_portal_escape(current->serial, knownSerial, sizeof(knownSerial));
        xtouch_portal_escape(current->model, knownModel, sizeof(knownModel));
        xtouch_portal_escape(current->otaUrl, knownOtaUrl, sizeof(knownOtaUrl));
        xtouch_portal_escape(current->cloudRegion, knownCloudRegion, sizeof(knownCloudRegion));
        xtouch_portal_escape(current->cloudEmail, knownCloudEmail, sizeof(knownCloudEmail));
    }

    xtouch_portal_escape(deviceName, name, sizeof(name));
    xtouch_portal_escape(ssid, network, sizeof(network));
    xtouch_portal_escape(password, secret, sizeof(secret));
    xtouch_portal_escape(url, address, sizeof(address));

    // The printers of the account. The one the device watches is the one
    // that is chosen.
    char options[XTOUCH_PORTAL_OPTIONS_MAX];
    size_t optionLen = 0;

    // The name of the printer the device watches, so the page can tell the
    // user which one it is.
    char pairedName[XTOUCH_PORTAL_PRINTER_NAME_MAX];

    options[0] = '\0';
    pairedName[0] = '\0';

    for (int i = 0; i < printerCount && i < XTOUCH_PORTAL_PRINTERS_MAX; i++)
    {
        char printerId[XTOUCH_PORTAL_PRINTER_ID_MAX];
        char printerName[XTOUCH_PORTAL_PRINTER_NAME_MAX];
        char printerModel[XTOUCH_PORTAL_PRINTER_MODEL_MAX];

        xtouch_portal_escape(printers[i].id, printerId, sizeof(printerId));
        xtouch_portal_escape(printers[i].name, printerName, sizeof(printerName));
        xtouch_portal_escape(printers[i].model, printerModel, sizeof(printerModel));

        const char *selected = "";
        if (pairedId != NULL && pairedId[0] != '\0' && strcmp(printers[i].id, pairedId) == 0)
        {
            selected = " selected";
            xtouch_portal_escape(printers[i].name, pairedName, sizeof(pairedName));
        }

        int added = snprintf(options + optionLen, sizeof(options) - optionLen,
                             "<option value=\"%s\"%s>%s (%s)</option>\n",
                             printerId, selected, printerName, printerModel);

        if (added <= 0 || (size_t)added >= sizeof(options) - optionLen)
        {
            // The list does not fit any more: the rest of the printers are
            // left out rather than writing over the end of the list.
            break;
        }

        optionLen += (size_t)added;
    }

    // The list of the printers, with the label that tells what it is.
    char printerChoice[XTOUCH_PORTAL_OPTIONS_MAX + 256];

    if (optionLen > 0)
    {
        snprintf(printerChoice, sizeof(printerChoice),
                 "<label>The printer of the account<select name=\"%s\">\n%s</select></label>\n"
                 "<p class=\"note\">The device watches this printer. The filaments of the account are "
                 "offered in the material picker of the device.</p>\n",
                 XTOUCH_FORM_CLOUD_PRINTER, options);
    }
    else
    {
        snprintf(printerChoice, sizeof(printerChoice),
                 "<p class=\"note\">No printer of the account was found yet. The device asks the cloud "
                 "for the printers of the account when it starts.</p>\n");
    }

    // The way out of the cloud: the user forgets the printer of the account.
    // The account stays, so the user can pair again later.
    char unlinkChoice[512];

    if (pairedId != NULL && pairedId[0] != '\0')
    {
        snprintf(unlinkChoice, sizeof(unlinkChoice),
                 "<div class=\"card\">\n"
                 "<h2>The printer of the account</h2>\n"
                 "<p class=\"note\">The device watches <b>%s</b>. Forget it when the printer is not "
                 "wanted any more; the device goes back to the printer on the network.</p>\n"
                 "<form method=\"POST\" action=\"/unpair\">\n"
                 "<button type=\"submit\" class=\"secondary\">Forget the printer</button>\n"
                 "</form>\n"
                 "</div>\n",
                 pairedName);
    }
    else
    {
        unlinkChoice[0] = '\0';
    }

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
                           "select{width:100%%;margin-top:5px;padding:12px;font-size:16px;border:1px solid #d2d2d7;"
                           "border-radius:10px;background:#fff;color:#1d1d1f}\n"
                           "button{width:100%%;padding:14px;font-size:17px;font-weight:600;color:#fff;"
                           "background:#0071e3;border:0;border-radius:12px}\n"
                           "button:active{background:#006edb}\n"
                           "button.secondary{color:#ff3b30;background:#fff;border:1px solid #d2d2d7}\n"
                           "button.secondary:active{background:#f5f5f7}\n"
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
                           "<label>Network name<input name=\"ssid\" value=\"%s\" autocapitalize=\"none\" "
                           "autocorrect=\"off\" spellcheck=\"false\" required></label>\n"
                           "<label>Network password<input name=\"pwd\" type=\"password\" "
                           "autocapitalize=\"none\" autocorrect=\"off\" spellcheck=\"false\"></label>\n"
                           "<p class=\"note\">Leave the password empty to keep the one the device knows.</p>\n"
                           "<h2>The printer (optional)</h2>\n"
                           "<label>Address of the printer<input name=\"host\" value=\"%s\" autocapitalize=\"none\" "
                           "autocorrect=\"off\" spellcheck=\"false\" placeholder=\"192.168.1.10\"></label>\n"
                           "<label>Access code<input name=\"accessCode\" value=\"%s\" autocapitalize=\"none\" "
                           "autocorrect=\"off\" spellcheck=\"false\"></label>\n"
                           "<label>Serial number<input name=\"serial\" value=\"%s\" autocapitalize=\"none\" "
                           "autocorrect=\"off\" spellcheck=\"false\"></label>\n"
                           "<label>Model<input name=\"model\" value=\"%s\" autocapitalize=\"none\" autocorrect=\"off\" "
                           "spellcheck=\"false\" placeholder=\"P1P\"></label>\n"
                           "<h2>The account of the Bambu Cloud (optional)</h2>\n"
                           "<p class=\"note\">With an account the device finds the printers of the account "
                           "and the filaments of the account. The device asks for the account by itself.</p>\n"
                           "<label>Region<select name=\"cloudRegion\">\n"
                           "<option value=\"world\"%s>World</option>\n"
                           "<option value=\"china\"%s>China</option>\n"
                           "</select></label>\n"
                           "<label>Email of the account<input name=\"cloudEmail\" value=\"%s\" "
                           "autocapitalize=\"none\" autocorrect=\"off\" spellcheck=\"false\"></label>\n"
                           "<label>Password of the account<input name=\"cloudPassword\" type=\"password\" "
                           "autocapitalize=\"none\" autocorrect=\"off\" spellcheck=\"false\"></label>\n"
                           "%s"
                           "<h2>The updates of the device (optional)</h2>\n"
                           "<label>Where the device looks for its updates<input name=\"otaUrl\" value=\"%s\" "
                           "autocapitalize=\"none\" autocorrect=\"off\" spellcheck=\"false\" "
                           "placeholder=\"https://example.org/xtouch/ota.json\"></label>\n"
                           "<p class=\"note\">The address of the page that flashes the device. Leave it "
                           "empty to keep the address the device knows.</p>\n"
                           "<button type=\"submit\">Save and restart</button>\n"
                           "</form>\n"
                           "</div>\n"
                           "%s"
                           "</main>\n"
                           "</body>\n"
                           "</html>\n",
                           name, network, secret, address,
                           knownNetwork, knownHost, knownAccessCode, knownSerial, knownModel,
                           strcmp(knownCloudRegion, "china") == 0 ? "" : " selected",
                           strcmp(knownCloudRegion, "china") == 0 ? " selected" : "",
                           knownCloudEmail, printerChoice, knownOtaUrl, unlinkChoice);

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
