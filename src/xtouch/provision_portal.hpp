#ifndef _XLCD_PROVISION_PORTAL
#define _XLCD_PROVISION_PORTAL

// The page of the provisioning portal.
//
// The phone that opens the portal may have no internet, so the page brings
// everything it needs with it: no outside font, no outside script, no
// outside picture. The one thing that comes from outside is the reader of
// the pictures, and only when the user asks for it.
//
// The page is a wizard: the user goes from one step to the next. A browser
// that does not run scripts shows every step at once, so the page still
// works there.
//
// The page is written straight into the buffer of the caller, piece by
// piece. A page that does not fit in the buffer is said so, instead of
// writing over the end of it.
//
// The module is free of Arduino, of the network stack and of mbedTLS, so the
// native test can check it on the host.

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "provision_fields.h"
#include "version_number.hpp"

// The names of the sections that can be tried.
//
// The names come from the module of the tests, so the page and the device
// always talk about the same sections.
#include "checks.h"

// The largest page that is built in a buffer.
//
// The page of the portal is written to the browser as it is built: the memory
// of the chip is small, and a page of a few kilobytes does not fit beside the
// connection of the browser. This buffer is therefore the buffer of the
// tests, which walk over the page and look at what is in it.
//
// The list of the networks around the device and the scripts of the page
// take a good part of it.
//
// The page of the wizard is 16 851 bytes in the worst case. The buffer has
// room to grow, so a field can be added without the page being cut short.
#define XTOUCH_PORTAL_PAGE_MAX (32 * 1024)

// The list of the printers of the account. It is a part of the page, so it
// has a room of its own.
#define XTOUCH_PORTAL_OPTIONS_MAX 1024

// The list of the networks around the device. It is a part of the page too.
#define XTOUCH_PORTAL_NETWORK_OPTIONS_MAX 1024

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

// ---------------------------------------------------------------------------
// the page that is built piece by piece

// A page that is being built.
//
// The page can go two ways: into a buffer of the caller - the tests do that
// - or straight to the browser. The second way costs no memory of the chip:
// the page is written as it is built, and the memory of the chip is left for
// the things that cannot be done without it.
//
// The page of the portal is eighteen kilobytes and more, and the memory of
// the chip is in small pieces when a browser is there. A page that is built
// in a piece of memory of its own does not fit beside the connection of the
// browser, so the page is written as it is built.
typedef struct XTouchPortalPageStruct
{
    char *out;
    size_t size;
    size_t len;
    bool full;
    // Where the page goes when it is not built in a buffer.
    bool (*write)(void *context, const char *data, size_t length);
    void *context;
} XTouchPortalPage;

// Starts a page that is built in a buffer.
static void xtouch_portal_begin(XTouchPortalPage *page, char *out, size_t outLen)
{
    if (page == NULL)
    {
        return;
    }

    page->out = out;
    page->size = outLen;
    page->len = 0;
    page->full = (out == NULL || outLen == 0);
    page->write = NULL;
    page->context = NULL;

    if (!page->full)
    {
        out[0] = '\0';
    }
}

// Starts a page that is written as it is built.
//
// The page does not need a piece of memory of its own: every piece of it
// goes to the browser as soon as it is written.
static void xtouch_portal_begin_to(XTouchPortalPage *page,
                                   bool (*write)(void *context, const char *data, size_t length),
                                   void *context)
{
    if (page == NULL)
    {
        return;
    }

    page->out = NULL;
    page->size = 0;
    page->len = 0;
    page->full = (write == NULL);
    page->write = write;
    page->context = context;
}

// Writes a piece of the page.
static void xtouch_portal_add(XTouchPortalPage *page, const char *text)
{
    if (page == NULL || text == NULL || page->full)
    {
        return;
    }

    if (page->write != NULL)
    {
        // The page goes to the browser as it is built.
        size_t length = strlen(text);

        if (length > 0 && !page->write(page->context, text, length))
        {
            page->full = true;
        }

        return;
    }

    size_t room = page->size - page->len;

    if (room == 0)
    {
        page->full = true;
        return;
    }

    int written = snprintf(page->out + page->len, room, "%s", text);

    if (written < 0 || (size_t)written >= room)
    {
        page->full = true;
        page->len = page->size - 1;
        return;
    }

    page->len += (size_t)written;
}

// Writes a piece of the page that is built out of parts.
static void xtouch_portal_addf(XTouchPortalPage *page, const char *format, ...)
{
    if (page == NULL || format == NULL || page->full)
    {
        return;
    }

    va_list arguments;
    va_start(arguments, format);

    va_list copy;
    va_copy(copy, arguments);
    int needed = vsnprintf(NULL, 0, format, copy);
    va_end(copy);

    if (needed < 0)
    {
        va_end(arguments);
        page->full = true;
        return;
    }

    // The piece is small most of the time. A piece that does not fit in the
    // small room gets a room of its own from the heap.
    char small[256];
    char *text = small;
    char *big = NULL;

    if ((size_t)needed >= sizeof(small))
    {
        big = (char *)malloc((size_t)needed + 1);

        if (big == NULL)
        {
            va_end(arguments);
            page->full = true;
            return;
        }

        text = big;
    }

    vsnprintf(text, (size_t)needed + 1, format, arguments);
    va_end(arguments);

    xtouch_portal_add(page, text);

    if (big != NULL)
    {
        free(big);
    }
}

// Writes one character of the page.
static void xtouch_portal_add_char(XTouchPortalPage *page, char c)
{
    if (page == NULL || page->full)
    {
        return;
    }

    if (page->write != NULL)
    {
        if (!page->write(page->context, &c, 1))
        {
            page->full = true;
        }

        return;
    }

    if (page->len + 1 >= page->size)
    {
        page->full = true;
        return;
    }

    page->out[page->len++] = c;
    page->out[page->len] = '\0';
}

// Writes a value of the page, with the characters that would break the page
// turned into what they mean.
static void xtouch_portal_add_escaped(XTouchPortalPage *page, const char *value)
{
    if (page == NULL || page->full)
    {
        return;
    }

    // The value is escaped in a piece of memory of its own, so the page
    // does not get a piece for every character of it.
    char text[256];
    size_t length = 0;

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

        size_t added = (replacement != NULL) ? strlen(replacement) : 1;

        if (length + added >= sizeof(text))
        {
            text[length] = '\0';
            xtouch_portal_add(page, text);
            length = 0;

            if (added >= sizeof(text))
            {
                // A replacement that does not fit is written as it is.
                xtouch_portal_add(page, replacement);
                continue;
            }
        }

        if (replacement != NULL)
        {
            memcpy(text + length, replacement, added);
            length += added;
        }
        else
        {
            text[length++] = *p;
        }
    }

    if (length > 0)
    {
        text[length] = '\0';
        xtouch_portal_add(page, text);
    }
}

// ---------------------------------------------------------------------------
// the pieces of the page

// Writes a text as a text of JSON.
//
// The text of JSON is put in quotes, and the characters that have a meaning
// of their own are turned into what they mean: a quote, a backslash and the
// characters that are not there. The names of the filaments and of the
// networks come from the outside, so they have to be safe to put in a page.
static void xtouch_portal_add_json(XTouchPortalPage *page, const char *value)
{
    if (page == NULL || page->full)
    {
        return;
    }

    xtouch_portal_add(page, "\"");

    for (const char *p = (value != NULL) ? value : ""; *p != '\0'; p++)
    {
        unsigned char character = (unsigned char)*p;

        if (character == '"' || character == '\\')
        {
            char escaped[3] = {'\\', (char)character, '\0'};
            xtouch_portal_add(page, escaped);
        }
        else if (character < 0x20)
        {
            char escaped[8];
            snprintf(escaped, sizeof(escaped), "\\u%04x", character);
            xtouch_portal_add(page, escaped);
        }
        else
        {
            xtouch_portal_add_char(page, (char)character);
        }
    }

    xtouch_portal_add(page, "\"");
}

// The answer of the device with a number of things in it.
//
// The browser of the page of the setup asks for an answer it can read as
// data: the number of the spools that were fetched, for instance.
static void xtouch_portal_json_count_to(bool (*write)(void *context, const char *data, size_t length),
                                        void *context, bool ok, int count)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    xtouch_portal_add(&page, "{\"ok\":");
    xtouch_portal_add(&page, ok ? "true" : "false");
    xtouch_portal_add(&page, ",\"count\":");
    xtouch_portal_addf(&page, "%d", count);
    xtouch_portal_add(&page, "}");
}

// The answer of the device when something went wrong.
static void xtouch_portal_json_error_to(bool (*write)(void *context, const char *data, size_t length),
                                        void *context, const char *message)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    xtouch_portal_add(&page, "{\"ok\":false,\"error\":");
    xtouch_portal_add_json(&page, message != NULL ? message : "Something went wrong.");
    xtouch_portal_add(&page, "}");
}

// The answer of the device with a message in it.
//
// The message says what happened, in the words of the user: the browser puts
// it in the page as it is.
static void xtouch_portal_json_message_to(bool (*write)(void *context, const char *data, size_t length),
                                          void *context, bool ok, const char *message)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    xtouch_portal_add(&page, "{\"ok\":");
    xtouch_portal_add(&page, ok ? "true" : "false");
    xtouch_portal_add(&page, ",\"message\":");
    xtouch_portal_add_json(&page, message != NULL ? message : "");
    xtouch_portal_add(&page, "}");
}

// The head of the page: the title, the look and the way the phone shows it.
static void xtouch_portal_head(XTouchPortalPage *page, const char *title)
{
    xtouch_portal_add(page,
                      "<!DOCTYPE html>\n"
                      "<html lang=\"en\">\n"
                      "<head>\n"
                      "<meta charset=\"utf-8\">\n"
                      "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
                      "<title>");
    xtouch_portal_add_escaped(page, title != NULL && title[0] != '\0' ? title : "xTouch setup");
    xtouch_portal_add(page,
                      "</title>\n"
                      "<style>\n"
                      "*{box-sizing:border-box}\n"
                      "body{margin:0;padding:18px;background:#f5f5f7;color:#1d1d1f;"
                      "font:16px/1.5 -apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif}\n"
                      "main{max-width:540px;margin:0 auto}\n"
                      "h1{font-size:25px;margin:0 0 4px}\n"
                      "h2{font-size:17px;margin:0 0 12px}\n"
                      "h3{font-size:15px;margin:18px 0 6px;color:#6e6e73}\n"
                      "p{margin:0 0 12px}\n"
                      ".card{background:#fff;border-radius:14px;padding:16px;margin-bottom:14px;"
                      "box-shadow:0 1px 3px rgba(0,0,0,.08)}\n"
                      "label{display:block;margin-bottom:12px;font-size:14px;color:#6e6e73}\n"
                      "input,select{width:100%;margin-top:5px;padding:12px;font-size:16px;"
                      "border:1px solid #d2d2d7;border-radius:10px;background:#fff;color:#1d1d1f}\n"
                      "input:focus,select:focus{outline:2px solid #0071e3}\n"
                      ".field{display:block;margin-bottom:12px;font-size:14px;color:#6e6e73}\n"
                      ".caption{display:block;margin-bottom:0}\n"
                      // The choices are a list and not a closed box: every
                      // choice stands on its own line with the mark that
                      // picks it.
                      ".choices{margin-top:6px;border:1px solid #d2d2d7;border-radius:10px;"
                      "background:#fff;overflow:hidden}\n"
                      ".choice{display:flex;align-items:center;gap:10px;padding:11px 12px;"
                      "font-size:16px;color:#1d1d1f;border-bottom:1px solid #f0f0f5;cursor:pointer}\n"
                      ".choice:last-child{border-bottom:0}\n"
                      ".choice input{width:20px;height:20px;margin:0;padding:0;flex:0 0 auto;"
                      "accent-color:#0071e3}\n"
                      ".choice span{flex:1 1 auto}\n"
                      ".choice .signal{flex:0 0 auto;color:#86868b;font-size:14px}\n"
                      "button{width:100%;padding:14px;font-size:17px;font-weight:600;color:#fff;"
                      "background:#0071e3;border:0;border-radius:12px}\n"
                      "button.secondary{color:#0071e3;background:#fff;border:1px solid #d2d2d7}\n"
                      "code{font-family:Menlo,Consolas,monospace;background:#f0f0f5;"
                      "padding:2px 6px;border-radius:6px}\n"
                      ".note{font-size:14px;color:#6e6e73}\n"
                      "canvas#screen{width:100%;max-width:320px;height:auto;display:block;"
                      "margin:12px 0;background:#000;border-radius:12px;"
                      "border:1px solid rgba(0,0,0,.12);image-rendering:pixelated}\n"
                      "a.again{display:inline-block;font-size:14px;color:#0071e3;"
                      "text-decoration:none;padding:8px 0}\n"
                      // The menu of the sections: every section is a link, so
                      // the user walks to the one he wants and not through the
                      // ones before it.
                      ".menu{display:flex;gap:6px;padding:0;margin:14px 0;overflow-x:auto}\n"
                      ".menuItem{flex:0 0 auto;padding:9px 14px;font-size:14px;font-weight:600;"
                      "color:#0071e3;background:#fff;border:1px solid #d2d2d7;"
                      "border-radius:999px;text-decoration:none;white-space:nowrap}\n"
                      ".menuItem.on{color:#fff;background:#0071e3;border-color:#0071e3}\n"
                      // The fields of the source of the status. Only the
                      // fields of the chosen source are shown.
                      ".sourceFields{margin:0 0 12px}\n"
                      // The mark of a colour: a square of its own, so a white
                      // filament is not a white bar on a white card.
                      ".swatch{flex:0 0 auto;display:inline-block;width:26px;height:26px;"
                      "border-radius:8px;border:1px solid rgba(0,0,0,.18);margin-right:10px}\n"
                      ".colours{display:grid;grid-template-columns:repeat(2,1fr);gap:8px}\n"
                      ".colours .choice{margin:0;border:1px solid #f0f0f5;border-radius:10px;"
                      "padding:9px 10px}\n"
                      ".actions{display:flex;gap:10px}\n"
                      ".actions button{width:50%}\n"
                      "#save{width:100%;margin-top:10px}\n"
                      // The test of a section: the button is small and the
                      // words of the result come under it.
                      ".test{margin-top:14px;padding-top:12px;border-top:1px solid #f0f0f5}\n"
                      ".test button{width:auto;padding:10px 16px;font-size:15px}\n"
                      ".testResult{margin:10px 0 0}\n"
                      ".testResult.good{color:#1d7a3c}\n"
                      ".testResult.bad{color:#b3261e}\n"
                      "</style>\n"
                      "</head>\n"
                      "<body>\n"
                      "<main>\n");
}

// The menu of the sections.
//
// Every section is a link and not a mark of a wizard, so the user goes to
// the section he wants without walking through the ones before it.
//
// The link of a section carries the name of the section in the address of the
// browser. The way back of the browser therefore walks from one section to
// the one before it, instead of leaving the page and starting over.
//
// The last entry of the menu is not a section of the setup: the screen of the
// device has a page of its own, because it is a picture and not a part of
// the setup.
//
// The menu holds the sections of the setup and nothing else. The screen of
// the device has a link at the foot of the page instead: in the menu it
// looked like a step of the setup that could not be reached, and it is not
// one.
static void xtouch_portal_menu(XTouchPortalPage *page)
{
    xtouch_portal_add(page,
                      "<nav class=\"menu\">\n"
                      "<a class=\"menuItem\" href=\"#network\">Network</a>\n"
                      "<a class=\"menuItem\" href=\"#printer\">Printer</a>\n"
                      "<a class=\"menuItem\" href=\"#status\">Status</a>\n"
                      "<a class=\"menuItem\" href=\"#filament\">Filament</a>\n"
                      "<a class=\"menuItem\" href=\"#updates\">Updates</a>\n"
                      "</nav>\n");
}

// The buttons that walk through the sections.
//
// The button that saves is always there: the user does not have to walk to
// the last section to store what he has typed. The button that saves is the
// one that matters, and it is the one that is always within reach.
static void xtouch_portal_actions(XTouchPortalPage *page)
{
    xtouch_portal_add(page,
                      "<div class=\"actions\">\n"
                      "<button type=\"button\" class=\"secondary\" id=\"back\">Back</button>\n"
                      "<button type=\"button\" id=\"next\">Next</button>\n"
                      "</div>\n"
                      "<button type=\"submit\" id=\"save\">Save and restart</button>\n");
}

// A field of the form.
//
// The field may belong to one source of the status and to no other. The
// script of the page then shows only the fields of the source that is
// chosen, so the page says what the device needs and not what it could use.
static void xtouch_portal_field(XTouchPortalPage *page, const char *label,
                                const char *id, const char *name, const char *value,
                                const char *type, const char *hint, const char *forSource)
{
    if (forSource != NULL && forSource[0] != '\0')
    {
        xtouch_portal_add(page, "<label data-for=\"");
        xtouch_portal_add_escaped(page, forSource);
        xtouch_portal_add(page, "\">");
    }
    else
    {
        xtouch_portal_add(page, "<label>");
    }

    xtouch_portal_addf(page, "%s<input id=\"%s\" name=\"%s\" type=\"%s\" value=\"",
                       label, id, name, type);
    xtouch_portal_add_escaped(page, value);
    xtouch_portal_add(page, "\" autocapitalize=\"none\" autocorrect=\"off\" spellcheck=\"false\">");

    if (hint != NULL && hint[0] != '\0')
    {
        xtouch_portal_addf(page, "<span class=\"note\">%s</span>", hint);
    }

    xtouch_portal_add(page, "</label>\n");
}

// The field of the name of the network.
//
// The name of the network has an id of its own: the list of the networks
// puts the name of the chosen network into it.
static void xtouch_portal_ssid_field(XTouchPortalPage *page, const char *value)
{
    xtouch_portal_add(page, "<label>Network name<input id=\"ssid\" name=\"ssid\" value=\"");
    xtouch_portal_add_escaped(page, value);
    xtouch_portal_add(page, "\" autocapitalize=\"none\" autocorrect=\"off\" spellcheck=\"false\" required></label>\n");
}

// The list of the networks around the device, with a search above it.
//
// The device does not look around all the time: the radio cannot receive
// anything while it is looking, and the page would not open in the wrong
// moment. The user asks for a new list with the link under it.
//
// The networks are a list of choices and not a closed box: every network
// stands on its own line with the mark that picks it, so the user sees
// what there is without opening anything.
static void xtouch_portal_networks(XTouchPortalPage *page,
                                   const XTouchPortalNetwork *networks, int networkCount)
{
    xtouch_portal_add(page,
                      "<div class=\"field\">\n"
                      "<span class=\"caption\">Networks around the device</span>\n"
                      "<input id=\"wifiSearch\" type=\"search\" placeholder=\"Search for a network\" "
                      "autocapitalize=\"none\" autocorrect=\"off\" spellcheck=\"false\">\n"
                      "<div class=\"choices\" id=\"wifiList\">\n");

    if (networks == NULL || networkCount <= 0)
    {
        xtouch_portal_add(page,
                          "<p class=\"note\">No network was found around the device yet. The name of "
                          "the network can be typed in the field above, and the link under the list "
                          "looks for the networks around the device.</p>\n");
    }
    else
    {
        for (int i = 0; i < networkCount && i < XTOUCH_PORTAL_NETWORKS_MAX; i++)
        {
            xtouch_portal_add(page, "<label class=\"choice\"><input type=\"radio\" value=\"");
            xtouch_portal_add_escaped(page, networks[i].name);
            xtouch_portal_add(page, "\"><span>");
            xtouch_portal_add_escaped(page, networks[i].name);
            xtouch_portal_addf(page, "</span><span class=\"signal\">%d%%</span></label>\n", networks[i].signal);
        }

        xtouch_portal_add(page,
                          "<p class=\"note\">Choosing a network puts its name in the field above. A "
                          "network that is not in the list can be typed there.</p>\n");
    }

    xtouch_portal_add(page, "</div>\n</div>\n");
    xtouch_portal_add(page, "<p><a class=\"again\" href=\"/scan\">Look for the networks around the device</a></p>\n");
}

// A note that belongs to the sources of the status that are given.
//
// The text of the note is put on the page as it is: it is written by the
// firmware and not by the user.
static void xtouch_portal_source_note(XTouchPortalPage *page, const char *forSource, const char *text)
{
    if (page == NULL || text == NULL)
    {
        return;
    }

    xtouch_portal_add(page, "<p class=\"note\" data-for=\"");
    xtouch_portal_add_escaped(page, forSource);
    xtouch_portal_add(page, "\">");
    xtouch_portal_add(page, text);
    xtouch_portal_add(page, "</p>\n");
}

// The printers of the account of the user.
static void xtouch_portal_printers(XTouchPortalPage *page,
                                   const XTouchPortalPrinter *printers, int printerCount,
                                   const char *pairedId)
{
    if (printers == NULL || printerCount <= 0)
    {
        xtouch_portal_add(page,
                          "<p class=\"note\" data-for=\"");
        xtouch_portal_add(page, XTOUCH_SOURCE_BAMBU_CLOUD);
        xtouch_portal_add(page,
                          "\">No printer of the account was found yet. The device asks "
                          "the cloud for the printers of the account when it starts.</p>\n");
        return;
    }

    xtouch_portal_add(page, "<div class=\"field\" data-for=\"");
    xtouch_portal_add(page, XTOUCH_SOURCE_BAMBU_CLOUD);
    xtouch_portal_add(page, "\">\n"
                            "<span class=\"caption\">The printer of the account</span>\n"
                            "<div class=\"choices\">\n");

    for (int i = 0; i < printerCount && i < XTOUCH_PORTAL_PRINTERS_MAX; i++)
    {
        bool selected = (pairedId != NULL && pairedId[0] != '\0' &&
                         strcmp(printers[i].id, pairedId) == 0);

        xtouch_portal_add(page, "<label class=\"choice\"><input type=\"radio\" name=\"");
        xtouch_portal_add(page, XTOUCH_FORM_CLOUD_PRINTER);
        xtouch_portal_add(page, "\" value=\"");
        xtouch_portal_add_escaped(page, printers[i].id);
        xtouch_portal_add(page, "\"");

        if (selected)
        {
            xtouch_portal_add(page, " checked");
        }

        xtouch_portal_add(page, "><span>");
        xtouch_portal_add_escaped(page, printers[i].name);
        xtouch_portal_add(page, " (");
        xtouch_portal_add_escaped(page, printers[i].model);
        xtouch_portal_add(page, ")</span></label>\n");
    }

    xtouch_portal_add(page, "</div>\n</div>\n");
    xtouch_portal_add(page,
                      "<p class=\"note\" data-for=\"");
    xtouch_portal_add(page, XTOUCH_SOURCE_BAMBU_CLOUD);
    xtouch_portal_add(page,
                      "\">The device watches this printer. The filaments of the account "
                      "are offered in the material picker of the device.</p>\n");
}

// The certificate of the user.
//
// The things of the user prove who they are with a certificate: the printer
// of Bambu with a certificate of Bambu, and the printer that BambuBuddy
// fronts with the certificate of that BambuBuddy.
//
// The certificates of BambuLab are in the device already. The certificate
// here is the one of the user: the certificate of his own BambuBuddy - the
// one that BambuBuddy gives to the slicer, the same one for every printer
// that BambuBuddy fronts. The device then checks the certificate of the
// thing against it instead of taking every certificate for the right one.
//
// The file is read by the browser and sent to the device as it is. The
// certificate never goes through the internet: it goes from the file of the
// user to the device on the network of the user.
static void xtouch_portal_certificate(XTouchPortalPage *page, const char *state)
{
    xtouch_portal_add(page,
                      "<h3>The certificate of your BambuBuddy</h3>\n"
                      "<p class=\"note\">Your BambuBuddy proves who it is with a certificate. Give the "
                      "device the certificate of your own BambuBuddy - the <code>ca.pem</code> that "
                      "BambuBuddy gives to the slicer, the same one for every printer that BambuBuddy "
                      "fronts - and the device checks the certificate of the printer against it instead "
                      "of taking every certificate for the right one.</p>\n"
                      "<p class=\"note\">Your certificate is used <em>instead of</em> the default for "
                      "the things of the user: the printer and your BambuBuddy. The certificates of "
                      "BambuLab are in the device already, and they are the default of the cloud.</p>\n"
                      "<input type=\"file\" id=\"certFile\" accept=\".pem,.crt,.cer,.txt\">\n"
                      "<button type=\"button\" class=\"secondary\" id=\"certUpload\">Give the "
                      "certificate to the device</button>\n"
                      "<button type=\"button\" class=\"secondary\" id=\"certForget\">Forget the "
                      "certificate</button>\n"
                      "<p class=\"note\" id=\"certState\">");

    if (state != NULL && state[0] != '\0')
    {
        xtouch_portal_add_escaped(page, state);
    }
    else
    {
        xtouch_portal_add(page, "The device has no certificate: it takes every "
                                "certificate for the right one.");
    }

    xtouch_portal_add(page, "</p>\n");
}

// The way out of the cloud: the user forgets the printer of the account.
//
// The button is a part of the form of the setup, but it goes to the page
// that forgets the printer: the form of the setup is not sent there.
static void xtouch_portal_unlink(XTouchPortalPage *page, const char *pairedId,
                                 const XTouchPortalPrinter *printers, int printerCount)
{
    if (pairedId == NULL || pairedId[0] == '\0')
    {
        return;
    }

    const char *name = "";

    for (int i = 0; i < printerCount && i < XTOUCH_PORTAL_PRINTERS_MAX; i++)
    {
        if (strcmp(printers[i].id, pairedId) == 0)
        {
            name = printers[i].name;
            break;
        }
    }

    xtouch_portal_add(page, "<div class=\"field\" data-for=\"");
    xtouch_portal_add(page, XTOUCH_SOURCE_BAMBU_CLOUD);
    xtouch_portal_add(page, "\">\n");
    xtouch_portal_add(page, "<p class=\"note\">The device watches <b>");
    xtouch_portal_add_escaped(page, name);
    xtouch_portal_add(page,
                      "</b>. Forget it when the printer is not wanted any more; the device goes back "
                      "to the printer on the network.</p>\n"
                      "<button type=\"submit\" formaction=\"/unpair\" class=\"secondary\">Forget the "
                      "printer</button>\n"
                      "</div>\n");
}

// The scripts of the page.
//
// The page is a set of sections that the user walks in and out of, the list
// of the networks can be searched and the printer can be read from a
// picture. The reader of the pictures is the one thing that comes from
// outside, and it is only fetched when the user asks for it: the phone may
// have no internet while it is on the network of the device.
static void xtouch_portal_scripts(XTouchPortalPage *page)
{
    xtouch_portal_add(page,
                      "<script>\n"
                      "(function(){\n"
                      // The sections of the page.
                      //
                      // Every section is a link in the menu, and the address
                      // of the browser says which one is open. The way back of
                      // the browser therefore walks from one section to the
                      // one before it, instead of leaving the page and
                      // starting the walk over.
                      "var sections=document.querySelectorAll('.step');\n"
                      "var items=document.querySelectorAll('.menuItem');\n"
                      "var next=document.getElementById('next');\n"
                      "var back=document.getElementById('back');\n"
                      "var save=document.getElementById('save');\n"
                      "if(!sections.length){return;}\n"
                      "function wanted(){\n"
                      "var hash=(location.hash||'').replace('#','');\n"
                      "if(hash){\n"
                      "for(var q=0;q<sections.length;q++){\n"
                      "if(sections[q].id===hash){return hash;}\n"
                      "}\n"
                      "}\n"
                      "return sections[0].id;\n"
                      "}\n"
                      "function indexOf(id){\n"
                      "for(var q=0;q<sections.length;q++){\n"
                      "if(sections[q].id===id){return q;}\n"
                      "}\n"
                      "return 0;\n"
                      "}\n"
                      "function show(id){\n"
                      "var index=indexOf(id);\n"
                      "for(var k=0;k<sections.length;k++){\n"
                      "sections[k].style.display=(k===index)?'':'none';\n"
                      "}\n"
                      "for(var m=0;m<items.length;m++){\n"
                      "var link=items[m].getAttribute('href')||'';\n"
                      "items[m].className=(link==='#'+sections[index].id)?'menuItem on':'menuItem';\n"
                      "}\n"
                      // The button that saves is always there: the user does
                      // not have to walk to the last section to store what he
                      // has typed.
                      "if(back){back.style.display=(index===0)?'none':'';}\n"
                      "if(next){next.style.display=(index===sections.length-1)?'none':'';}\n"
                      "if(save){save.style.display='';}\n"
                      "window.scrollTo(0,0);\n"
                      // The list of the slots is asked for when the section of
                      // the filament is opened, and not before: the device
                      // has no reason to work for a section nobody looks at.
                      // The list is asked for again when the user comes back
                      // to the section, because the slots of the printer may
                      // have changed in the meantime.
                      "if(sections[index].id==='filament'){filamentSlotsLoad();}\n"
                      "else{filamentAsked=false;}\n"
                      "return index;\n"
                      "}\n"
                      "window.addEventListener('hashchange',function(){show(wanted());});\n"
                      "if(next){next.onclick=function(){\n"
                      "var i=indexOf(wanted())+1;\n"
                      "if(i<sections.length){location.hash=sections[i].id;}\n"
                      "};}\n"
                      "if(back){back.onclick=function(){\n"
                      "var i=indexOf(wanted())-1;\n"
                      "if(i>=0){location.hash=sections[i].id;}\n"
                      "};}\n"
                      // The source of the status.
                      //
                      // Only the fields of the source that is chosen are
                      // shown: a page with the fields of every source at
                      // once is a page that says nothing about what the
                      // device needs.
                      "var sourceInputs=document.querySelectorAll('input[name=\"dataSource\"]');\n"
                      "var tagged=document.querySelectorAll('[data-for]');\n"
                      "function sourceName(){\n"
                      "for(var i=0;i<sourceInputs.length;i++){\n"
                      "if(sourceInputs[i].checked){return sourceInputs[i].value;}\n"
                      "}\n"
                      "return 'printer';\n"
                      "}\n"
                      "function showSource(){\n"
                      "var chosen=sourceName();\n"
                      "for(var i=0;i<tagged.length;i++){\n"
                      "var list=(tagged[i].getAttribute('data-for')||'').split(' ');\n"
                      "tagged[i].style.display=(list.indexOf(chosen)>=0)?'':'none';\n"
                      "}\n"
                      "}\n"
                      "for(var i=0;i<sourceInputs.length;i++){\n"
                      "sourceInputs[i].onchange=showSource;\n"
                      "}\n"
                      "showSource();\n"
                      // The filament of the slots.
                      //
                      // The device has the list of the slots and the
                      // catalogue of the materials. The browser asks for one
                      // level at a time: the slots, then the kinds of
                      // material, then the profiles of the kind and then the
                      // colours of the profile. The page of the device stays
                      // small, and the choice is made in the page the user is
                      // already in.
                      "var filamentSlots=document.getElementById('filamentSlots');\n"
                      "var filamentChoices=document.getElementById('filamentChoices');\n"
                      "var filamentNote=document.getElementById('filamentNote');\n"
                      "var filamentUnit=-1,filamentSlot=-1,filamentAsked=false;\n"
                      "function filamentSay(text){if(filamentNote){filamentNote.textContent=text;}}\n"
                      // The name of a list of choices, in the words of the user.
                      "function filamentName(list){\n"
                      "if(!list||!list.length){return 'choices';}\n"
                      "var level=list[0].level;\n"
                      "if(level==='slot'){return 'slots';}\n"
                      "if(level==='kind'){return 'kinds of material';}\n"
                      "if(level==='own'){return 'spools of your own';}\n"
                      "if(level==='profile'){return 'profiles';}\n"
                      "if(level==='filament'){return 'colours';}\n"
                      "return 'choices';\n"
                      "}\n"
                      // The sentence for a list that came back empty.
                      //
                      // The list of the slots of the printer is empty when the
                      // device has not heard of the printer yet, and the list
                      // of the spools of the user is empty when the account
                      // of BambuBuddy holds no spools. The two are not the
                      // same fault, and the user is told which one it is.
                      "function filamentEmpty(data){\n"
                      "var level=(data&&data.level)?data.level:'';\n"
                      "if(level==='own'){return 'The account of BambuBuddy holds no spools of its own. "
                      "The filaments of the printer are in the slots above.';}\n"
                      "if(level==='slot'){return 'The device does not know the slots of the printer yet. "
                      "The status of the printer has to come first.';}\n"
                      "return 'There is nothing to choose here.';\n"
                      "}\n"
                      // The names of the filaments come from the outside, so
                      // they are put in the page as text and not as marks.
                      "function esc(text){return String(text).replace(/&/g,'&amp;').replace(/</g,'&lt;')"
                      ".replace(/>/g,'&gt;').replace(/\"/g,'&quot;');}\n"
                      "function filamentDraw(data,box){\n"
                      "if(!box||!data){return;}\n"
                      "var list=data.choices||[];\n"
                      "var html='';\n"
                      "for(var i=0;i<list.length;i++){\n"
                      "var c=list[i];\n"
                      "var mark=c.colour?'<span class=\"swatch\" style=\"background:'+esc(c.colour)+'\"></span>':'';\n"
                      "var signal=c.signal?'<span class=\"signal\">'+esc(c.signal)+'</span>':'';\n"
                      "html+='<label class=\"choice\"><input type=\"radio\" name=\"filamentPick\">'+mark+"
                      "'<span>'+esc(c.label)+'</span>'+signal+'</label>';\n"
                      "}\n"
                      "box.innerHTML=html;\n"
                      // The note says what came back, so the user is not left
                      // looking at a note that says the device is still being
                      // asked.
                      //
                      // An empty list is said plainly, with the reason. A
                      // list of nothing that says "choose one" is a page
                      // that lies: there is nothing to choose.
                      "if(!list.length){\n"
                      "filamentSay(filamentEmpty(data));\n"
                      "return;\n"
                      "}\n"
                      "filamentSay(list.length+' '+filamentName(list)+' - choose one.');\n"
                      "var rows=box.querySelectorAll('.choice');\n"
                      "for(var r=0;r<rows.length;r++){\n"
                      "(function(row,choice){\n"
                      "row.onclick=function(){row.querySelector('input').checked=true;filamentChosen(choice);};\n"
                      "})(rows[r],list[r]);\n"
                      "}\n"
                      "}\n"
                      "function filamentAsk(url,then){\n"
                      "filamentSay('The device is being asked...');\n"
                      "fetch(url,{cache:'no-store'}).then(function(answer){\n"
                      "return answer.text();\n"
                      "}).then(function(text){\n"
                      "var data=null;\n"
                      "try{data=JSON.parse(text);}catch(e){data=null;}\n"
                      "if(!data){filamentSay('The device did not answer.');return;}\n"
                      "then(data);\n"
                      "}).catch(function(){\n"
                      "filamentSay('The device could not be reached.');\n"
                      "});\n"
                      "}\n"
                      "function filamentChosen(choice){\n"
                      "if(choice.level==='slot'){\n"
                      "filamentUnit=choice.unit;\n"
                      "filamentSlot=choice.slot;\n"
                      "filamentAsk('/ams/list?unit='+filamentUnit+'&slot='+filamentSlot,function(data){\n"
                      "filamentDraw(data,filamentChoices);\n"
                      "});\n"
                      "return;\n"
                      "}\n"
                      "if(choice.level==='kind'){\n"
                      "filamentAsk('/ams/list?unit='+filamentUnit+'&slot='+filamentSlot+'&kind='+encodeURIComponent(choice.value),function(data){\n"
                      "filamentDraw(data,filamentChoices);\n"
                      "});\n"
                      "return;\n"
                      "}\n"
                      // The spools of the user: they are the spools that are
                      // on the shelf, and they come from BambuBuddy.
                      "if(choice.level==='own'){\n"
                      "filamentAsk('/ams/list?unit='+filamentUnit+'&slot='+filamentSlot+'&own=1',function(data){\n"
                      "filamentDraw(data,filamentChoices);\n"
                      "});\n"
                      "return;\n"
                      "}\n"
                      "if(choice.level==='profile'){\n"
                      "filamentAsk('/ams/list?unit='+filamentUnit+'&slot='+filamentSlot+'&kind='+encodeURIComponent(choice.kind)+'&profile='+encodeURIComponent(choice.value),function(data){\n"
                      "filamentDraw(data,filamentChoices);\n"
                      "});\n"
                      "return;\n"
                      "}\n"
                      // A filament is chosen: it goes to the printer.
                      "var body='unit='+filamentUnit+'&slot='+filamentSlot+'&filament='+encodeURIComponent(choice.value)+'&from='+encodeURIComponent(choice.from||'catalogue')+'&action=apply&format=json';\n"
                      "filamentSay('The filament is written to the printer...');\n"
                      "fetch('/ams',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body}).then(function(answer){\n"
                      "return answer.text();\n"
                      "}).then(function(text){\n"
                      "var data=null;\n"
                      "try{data=JSON.parse(text);}catch(e){data=null;}\n"
                      "if(data&&data.kept){filamentSay('The filament is kept; the printer will get it as soon as it is reached again.');}\n"
                      "else if(data&&data.ok){filamentSay('The filament is in the slot.');}\n"
                      "else{filamentSay('The filament was not written.');}\n"
                      "}).catch(function(){\n"
                      "filamentSay('The device could not be reached.');\n"
                      "});\n"
                      "}\n"
                      "function filamentSlotsLoad(){\n"
                      "if(filamentAsked||!filamentSlots){return;}\n"
                      "filamentAsked=true;\n"
                      "filamentAsk('/ams/list',function(data){\n"
                      "filamentDraw(data,filamentSlots);\n"
                      "});\n"
                      "}\n"
                      // The spools of the user.
                      //
                      // The address and the key of BambuBuddy are the source
                      // of the spools of the user, so they are fetched from
                      // there without waiting for the setup to be stored.
                      "var refresh=document.getElementById('refreshMaterials');\n"
                      "var materialsNote=document.getElementById('materialsNote');\n"
                      "if(refresh&&materialsNote){\n"
                      "refresh.onclick=function(){\n"
                      "var address=document.getElementById('bambuddyUrl');\n"
                      "var key=document.getElementById('bambuddyKey');\n"
                      "var body='bambuddyUrl='+encodeURIComponent(address?address.value:'')+'&bambuddyKey='+encodeURIComponent(key?key.value:'');\n"
                      "materialsNote.textContent='The device is asking BambuBuddy...';\n"
                      "fetch('/materials',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body}).then(function(answer){\n"
                      "return answer.text();\n"
                      "}).then(function(text){\n"
                      "var data=null;\n"
                      "try{data=JSON.parse(text);}catch(e){data=null;}\n"
                      "if(data&&data.ok){\n"
                      // The account of BambuBuddy may hold no spools at all.
                      // The user is told that plainly, with the reason, and
                      // not with a number that looks like a fault.
                      "if(data.count){materialsNote.textContent=data.count+' spools were added.';}\n"
                      "else{materialsNote.textContent='The account of BambuBuddy holds no spools of its own. "
                      "The filaments of the printer are in the slots above.';}\n"
                      "}\n"
                      "else{materialsNote.textContent=(data&&data.error)?data.error:'The spools could not be fetched.';}\n"
                      "}).catch(function(){\n"
                      "materialsNote.textContent='The device could not be reached.';\n"
                      "});\n"
                      "};\n"
                      "}\n"
                      "show(wanted());\n"
                      // The search in the list of the networks.
                      "var s=document.getElementById('wifiSearch');\n"
                      "var l=document.getElementById('wifiList');\n"
                      "var f=document.getElementById('ssid');\n"
                      "if(s&&l&&f){\n"
                      "var rows=l.querySelectorAll('.choice');\n"
                      "s.oninput=function(){\n"
                      "var q=s.value.toLowerCase();\n"
                      "for(var i=0;i<rows.length;i++){\n"
                      "var name=rows[i].querySelector('input').value.toLowerCase();\n"
                      "rows[i].style.display=(name.indexOf(q)<0)?'none':'';\n"
                      "}\n"
                      "};\n"
                      "for(var i=0;i<rows.length;i++){\n"
                      "(function(row){\n"
                      "var pick=row.querySelector('input');\n"
                      "row.onclick=function(){pick.checked=true;f.value=pick.value;};\n"
                      "})(rows[i]);\n"
                      "}\n"
                      "}\n"
                      // The printer read from a picture.
                      "var pick=document.getElementById('photo');\n"
                      "var go=document.getElementById('readPhoto');\n"
                      "var say=document.getElementById('photoResult');\n"
                      "if(pick&&go&&say){\n"
                      "function put(id,value){var e=document.getElementById(id);if(e&&value){e.value=value;}}\n"
                      "function read(text){\n"
                      "var t=text.replace(/\\s+/g,' ');\n"
                      "var ip=t.match(/(?:\\d{1,3}\\.){3}\\d{1,3}/);\n"
                      "if(ip){put('host',ip[0]);}\n"
                      "var sn=t.match(/0[13][0-9A-Z][0-9A-Z]{10,16}/i);\n"
                      "if(sn){put('serial',sn[0].toUpperCase());}\n"
                      "var md=t.match(/\\b(X1C|X1E|X1|P1S|P1P|A1 ?mini)\\b/i);\n"
                      "if(md){put('model',md[1].toUpperCase());}\n"
                      "var words=t.split(' ');\n"
                      "var code=null;\n"
                      "for(var i=0;i<words.length;i++){\n"
                      "if(/code/i.test(words[i])&&words[i+1]&&/^[A-Za-z0-9]{8}$/.test(words[i+1])){code=words[i+1];break;}\n"
                      "}\n"
                      "if(!code){\n"
                      "var all= t.match(/\\b[A-Za-z0-9]{8}\\b/g)||[];\n"
                      "for(var j=0;j<all.length;j++){\n"
                      "if(/[0-9]/.test(all[j])&&/[A-Za-z]/.test(all[j])){code=all[j];break;}\n"
                      "}\n"
                      "}\n"
                      "if(code){put('accessCode',code);}\n"
                      "}\n"
                      "go.onclick=function(){\n"
                      "var file=pick.files&&pick.files[0];\n"
                      "if(!file){say.textContent='Choose a picture of the printer first.';return;}\n"
                      "say.textContent='Reading the picture...';\n"
                      "var lib='https://cdn.jsdelivr.net/npm/tesseract.js@5.1.0/dist/tesseract.esm.min.js';\n"
                      "import(lib).then(function(m){\n"
                      "return m.createWorker('eng',1,{\n"
                      "workerPath:'https://cdn.jsdelivr.net/npm/tesseract.js@5.1.0/dist/worker.min.js',\n"
                      "corePath:'https://cdn.jsdelivr.net/npm/tesseract.js-core@5.1.0',\n"
                      "langPath:'https://cdn.jsdelivr.net/npm/@tesseract.js-data/eng@1.0.0/4.0.0_best_int'\n"
                      "});\n"
                      "}).then(function(w){\n"
                      "return w.recognize(file).then(function(r){\n"
                      "w.terminate();\n"
                      "read(r.data.text);\n"
                      "say.textContent='The picture was read. Check the values before you save them.';\n"
                      "});\n"
                      "}).catch(function(){\n"
                      "say.textContent='The picture could not be read. The phone needs internet for the "
                      "reader. The values can be typed by hand.';\n"
                      "});\n"
                      "};\n"
                      "}\n"
                      // The certificate of the user.
                      //
                      // The browser reads the file and sends it to the device
                      // as it is. The certificate goes from the file of the
                      // user to the device on the network of the user, and it
                      // never goes through the internet.
                      "var certFile=document.getElementById('certFile');\n"
                      "var certUpload=document.getElementById('certUpload');\n"
                      "var certForget=document.getElementById('certForget');\n"
                      "var certState=document.getElementById('certState');\n"
                      "function certSay(text){if(certState){certState.textContent=text;}}\n"
                      "function certAnswer(answer){\n"
                      "return answer.text().then(function(text){\n"
                      "try{var data=JSON.parse(text);}catch(e){data=null;}\n"
                      "if(data&&data.ok){certSay(data.message||'The certificate is with the device.');}\n"
                      "else{certSay((data&&data.error)?data.error:'The certificate was not taken.');}\n"
                      "});\n"
                      "}\n"
                      "if(certUpload&&certFile){\n"
                      "certUpload.onclick=function(){\n"
                      "var file=certFile.files&&certFile.files[0];\n"
                      "if(!file){certSay('Choose the file of the certificate first.');return;}\n"
                      "certSay('The certificate is being read...');\n"
                      "var reader=new FileReader();\n"
                      "reader.onload=function(){\n"
                      "certSay('The certificate is being given to the device...');\n"
                      "fetch('/certificate',{method:'POST',body:reader.result,cache:'no-store'})\n"
                      ".then(certAnswer)\n"
                      ".catch(function(){certSay('The device could not be reached.');});\n"
                      "};\n"
                      "reader.onerror=function(){certSay('The file could not be read.');};\n"
                      "reader.readAsText(file);\n"
                      "};\n"
                      "}\n"
                      "if(certForget){\n"
                      "certForget.onclick=function(){\n"
                      "certSay('The certificate is being forgotten...');\n"
                      "fetch('/certificate/remove',{method:'POST',cache:'no-store'})\n"
                      ".then(certAnswer)\n"
                      ".catch(function(){certSay('The device could not be reached.');});\n"
                      "};\n"
                      "}\n"
                      // The test of a section.
                      //
                      // The test is about what is on the page, not about what
                      // the device has stored: the user wants to know whether
                      // the settings he is looking at are good.
                      //
                      // The server of BambuBuddy takes twenty seconds and
                      // more to answer, so the page asks and then waits, and
                      // the words of the result come under the button.
                      "var testButtons=document.querySelectorAll('.testButton');\n"
                      "for(var t=0;t<testButtons.length;t++){\n"
                      "(function(button){\n"
                      "var section=button.getAttribute('data-section');\n"
                      "var say=document.querySelector('.testResult[data-section=\"'+section+'\"]');\n"
                      "var form=document.getElementById('setup');\n"
                      "if(!say||!form){return;}\n"
                      "function body(){\n"
                      "var data=new FormData(form);\n"
                      "var parts=[];\n"
                      "data.forEach(function(value,key){\n"
                      "if(typeof value==='string'){\n"
                      "parts.push(encodeURIComponent(key)+'='+encodeURIComponent(value));\n"
                      "}\n"
                      "});\n"
                      "parts.push('section='+encodeURIComponent(section));\n"
                      "return parts.join('&');\n"
                      "}\n"
                      "function waiting(){\n"
                      "say.textContent='The device is trying...';\n"
                      "say.className='note testResult';\n"
                      "}\n"
                      "function show(answer){\n"
                      "if(!answer||answer.state==='running'||answer.state==='idle'){\n"
                      "waiting();\n"
                      "setTimeout(ask,1200);\n"
                      "return;\n"
                      "}\n"
                      "var words=(answer.lines&&answer.lines.length)?answer.lines.join(' '):"
                      "'The device found no problem.';\n"
                      "say.textContent=(answer.ok?'Everything is well. ':'There is a problem. ')+words;\n"
                      "say.className='note testResult '+(answer.ok?'good':'bad');\n"
                      "}\n"
                      "function ask(){\n"
                      "fetch('/test?section='+encodeURIComponent(section),{cache:'no-store'})\n"
                      ".then(function(r){return r.json();}).then(show)\n"
                      ".catch(function(){\n"
                      "say.textContent='The device did not answer.';\n"
                      "say.className='note testResult bad';\n"
                      "});\n"
                      "}\n"
                      "button.onclick=function(){\n"
                      "waiting();\n"
                      "fetch('/test',{method:'POST',body:body(),cache:'no-store',"
                      "headers:{'Content-Type':'application/x-www-form-urlencoded'}})\n"
                      ".then(function(r){return r.json();}).then(show)\n"
                      ".catch(function(){\n"
                      "say.textContent='The device did not answer.';\n"
                      "say.className='note testResult bad';\n"
                      "});\n"
                      "};\n"
                      "})(testButtons[t]);\n"
                      "}\n"
                      "})();\n"
                      "</script>\n"
                      "</body>\n"
                      "</html>\n");
}

// The script that draws the screen of the device.
//
// The device sends the pieces of its screen as it draws them. Every piece
// says where it is on the screen and holds the colours of its pixels, and
// the browser puts the pieces together in a canvas of the size of the screen
// of the device.
//
// The script is on a page of its own: the screen of the device is not a part
// of the setup, and the page of the setup stays small without it.
static void xtouch_portal_mirror_script(XTouchPortalPage *page)
{
    xtouch_portal_add(page,
                      "<script>\n"
                      "(function(){\n"
                      "var canvas=document.getElementById('screen');\n"
                      "var painting=canvas&&canvas.getContext?canvas.getContext('2d'):null;\n"
                      "if(!painting){return;}\n"
                      "var stream=null;\n"
                      // The head of a piece: the kind of the message, the place
                      // of the piece on the screen, its size and the flags that
                      // say how the colours of the piece are carried.
                      "var head=new Uint8Array(12),headLen=0,state=0;\n"
                      "var pixels=null,pixelLen=0,tileX=0,tileY=0,tileW=0,tileH=0,tileRuns=false;\n"
                      "function put(){\n"
                      "if(!pixels){return;}\n"
                      "var image=painting.createImageData(tileW,tileH);\n"
                      "var total=tileW*tileH;\n"
                      "if(tileRuns){\n"
                      // The colours come in runs: the length of the run and its
                      // colour. The screen of the device is mostly flat, so
                      // this is a lot shorter than the colours themselves.
                      "var at=0,out=0;\n"
                      "while(at+3<=pixels.length&&out<total){\n"
                      "var run=pixels[at];at++;\n"
                      "var c=pixels[at]|(pixels[at+1]<<8);at+=2;\n"
                      "var r=((c>>11)&31)<<3,g=((c>>5)&63)<<2,b=(c&31)<<3;\n"
                      "for(var i=0;i<run&&out<total;i++,out++){\n"
                      "image.data[out*4]=r;image.data[out*4+1]=g;image.data[out*4+2]=b;image.data[out*4+3]=255;\n"
                      "}\n"
                      "}\n"
                      "}else{\n"
                      "var words=new Uint16Array(pixels.buffer,0,pixels.length>>1);\n"
                      "for(var i=0;i<words.length;i++){\n"
                      "var c=words[i];\n"
                      "image.data[i*4]=((c>>11)&31)<<3;\n"
                      "image.data[i*4+1]=((c>>5)&63)<<2;\n"
                      "image.data[i*4+2]=(c&31)<<3;\n"
                      "image.data[i*4+3]=255;\n"
                      "}\n"
                      "}\n"
                      "painting.putImageData(image,tileX,tileY);\n"
                      "}\n"
                      "function read(reader){\n"
                      "return reader.read().then(function(part){\n"
                      "if(part.done){return;}\n"
                      "var chunk=new Uint8Array(part.value);\n"
                      "var at=0;\n"
                      "while(at<chunk.length){\n"
                      "if(state===0){\n"
                      "var take=Math.min(12-headLen,chunk.length-at);\n"
                      "head.set(chunk.subarray(at,at+take),headLen);\n"
                      "headLen+=take;at+=take;\n"
                      "if(headLen<12){break;}\n"
                      "var kind=head[0];\n"
                      "tileX=head[2]|(head[3]<<8);tileY=head[4]|(head[5]<<8);\n"
                      "tileW=head[6]|(head[7]<<8);tileH=head[8]|(head[9]<<8);\n"
                      "var payload=head[10]|(head[11]<<8);\n"
                      "tileRuns=(head[1]&1)!==0;\n"
                      "headLen=0;\n"
                      // The browser empties its canvas: the device is going to
                      // draw the whole screen again.
                      "if(kind===1){painting.clearRect(0,0,320,240);continue;}\n"
                      // The device says that it is still there.
                      "if(kind!==2){continue;}\n"
                      "if(tileW<1||tileH<1){continue;}\n"
                      "pixels=new Uint8Array(payload);pixelLen=0;\n"
                      "state=1;\n"
                      "continue;\n"
                      "}\n"
                      "var take=Math.min(pixels.length-pixelLen,chunk.length-at);\n"
                      "pixels.set(chunk.subarray(at,at+take),pixelLen);\n"
                      "pixelLen+=take;at+=take;\n"
                      "if(pixelLen===pixels.length){put();pixels=null;state=0;}\n"
                      "}\n"
                      "return read(reader);\n"
                      "});\n"
                      "}\n"
                      "function watch(){\n"
                      "if(stream||!painting){return;}\n"
                      "var holder=new AbortController();\n"
                      "stream=holder;\n"
                      "fetch('/screen',{signal:holder.signal,cache:'no-store'}).then(function(r){\n"
                      "return r.body.getReader();\n"
                      "}).then(read).catch(function(){\n"
                      "}).then(function(){\n"
                      "stream=null;\n"
                      "again();\n"
                      "}).catch(function(){\n"
                      "});\n"
                      "}\n"
                      // The stream ends when the device closes it or when the
                      // browser goes away. When the page is still there, the
                      // stream is opened again: the picture of the device stays
                      // alive.
                      "function again(){\n"
                      "if(!stream){setTimeout(function(){if(!stream){watch();}},2000);}\n"
                      "}\n"
                      "watch();\n"
                      "})();\n"
                      "</script>\n");
}

// The page that shows the screen of the device.
//
// The device draws its screen in pieces. Every piece is sent to the browser
// as it is drawn, and the browser puts the pieces together, so the phone
// shows what the device shows, in the size of the screen of the device.
//
// The page has a canvas of the size of the screen of the device and little
// else: the picture is the whole point of the page.
static size_t xtouch_portal_mirror_into(XTouchPortalPage *page, const char *deviceName)
{
    xtouch_portal_head(page, "xTouch screen");

    xtouch_portal_add(page, "<h1>The screen of the device</h1>\n");
    xtouch_portal_add(page, "<p class=\"note\">Device ");
    xtouch_portal_add_escaped(page, deviceName);
    xtouch_portal_add(page, "</p>\n");
    xtouch_portal_add(page, "<canvas id=\"screen\" width=\"320\" height=\"240\"></canvas>\n");
    xtouch_portal_add(page,
                      "<p class=\"note\">This is a picture of the screen: the page cannot touch the "
                      "device. The light of the chamber is in the settings of the device.</p>\n"
                      "<p class=\"note\">The portal serves one visitor at a time, so the page of the "
                      "setup waits while the screen is watched. The screen of the device keeps working "
                      "all the time.</p>\n"
                      "<p><a class=\"again\" href=\"/\">Back to the setup</a></p>\n");

    xtouch_portal_mirror_script(page);

    xtouch_portal_add(page, "</main>\n</body>\n</html>\n");

    return page->len;
}

// The page of the screen of the device, built in a buffer.
static size_t xtouch_portal_mirror_page(char *out, size_t outLen, const char *deviceName)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    XTouchPortalPage page;
    xtouch_portal_begin(&page, out, outLen);

    size_t length = xtouch_portal_mirror_into(&page, deviceName);

    if (page.full)
    {
        out[0] = '\0';
        return 0;
    }

    return length;
}

// The page of the screen of the device, written to the browser as it is built.
static bool xtouch_portal_mirror_page_to(bool (*write)(void *context, const char *data, size_t length),
                                         void *context,
                                         const char *deviceName)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    xtouch_portal_mirror_into(&page, deviceName);

    return !page.full;
}

// ---------------------------------------------------------------------------
// the page

// The button that tries a section.
//
// The button is there so the user can see whether the settings of a section
// are good before he stores them: a device that is set wrong is a device that
// does not work, and the user deserves to know before the device goes on
// with the wrong settings.
//
// The words of the result come under the button. The test needs the scripts
// of the page, so a browser without scripts is told so.
static void xtouch_portal_test_button(XTouchPortalPage *page, const char *section)
{
    xtouch_portal_add(page, "<div class=\"test\">\n");
    xtouch_portal_add(page, "<button type=\"button\" class=\"secondary testButton\" data-section=\"");
    xtouch_portal_add_escaped(page, section);
    xtouch_portal_add(page, "\">Try this section</button>\n");
    xtouch_portal_add(page, "<p class=\"note testResult\" data-section=\"");
    xtouch_portal_add_escaped(page, section);
    xtouch_portal_add(page, "\"></p>\n");
    xtouch_portal_add(page, "<noscript><p class=\"note\">The test of a section needs the scripts of "
                            "the page.</p></noscript>\n");
    xtouch_portal_add(page, "</div>\n");
}

// The page that asks for the network, the printer, the source of the status
// and the account of the cloud.
//
// The values the device knows are already in the form, so the user only has
// to type what he wants to change. The passwords are never shown: an empty
// field keeps the password the device knows.
//
// The printers of the account of the user are offered in a list, so the user
// chooses the printer the device watches without typing anything.
//
// The network the device is on and the address of the portal are shown at
// the top, so the user knows where to go.
static size_t xtouch_portal_page_into(XTouchPortalPage *page,
                                       const char *deviceName,
                                       const char *network,
                                       const char *password,
                                       const char *url,
                                       const XTouchFormFields *current,
                                       const XTouchPortalPrinter *printers,
                                       int printerCount,
                                       const char *pairedId,
                                       const XTouchPortalNetwork *networks,
                                       int networkCount,
                                       const char *certificateState)
{

    // The values of the form. A device without a configuration has none of
    // them, and the form is then empty.
    XTouchFormFields fields;

    memset(&fields, 0, sizeof(fields));

    if (current != NULL)
    {
        fields = *current;
    }

    xtouch_portal_head(page, deviceName);

    // The way into the portal.
    xtouch_portal_add(page, "<p class=\"note\">Device ");
    xtouch_portal_add_escaped(page, deviceName);
    xtouch_portal_add(page, "</p>\n");

    // The way in is only told when the phone has to join the network of the
    // device first.
    //
    // When the device is on the network of the user, the phone is most
    // likely on it too, and the page does not have to tell anybody what to
    // do: the address is on the screen of the device and the phone opens
    // it. Instructions that the user does not need are only noise.
    if (password != NULL && password[0] != '\0')
    {
        xtouch_portal_add(page, "<div class=\"card\">\n");
        xtouch_portal_add(page, "<p><b>1.</b> Join the network <code>");
        xtouch_portal_add_escaped(page, network);
        xtouch_portal_add(page, "</code> with the password <code>");
        xtouch_portal_add_escaped(page, password);
        xtouch_portal_add(page, "</code>.</p>\n");
        xtouch_portal_add(page, "<p><b>2.</b> Open <code>");
        xtouch_portal_add_escaped(page, url);
        xtouch_portal_add(page, "</code> in the browser.</p>\n");
        xtouch_portal_add(page,
                          "<p class=\"note\">The certificate of the device is new, so the browser asks "
                          "whether to trust it. That is expected.</p>\n"
                          "</div>\n");
    }

    // The menu of the sections.
    //
    // Every section is a link, so the user goes to the section he wants
    // without walking through the ones before it, and the way back of the
    // browser walks from one section to the one before it.
    xtouch_portal_menu(page);

    xtouch_portal_add(page, "<form method=\"POST\" action=\"/save\" id=\"setup\">\n");

    // The network of the device.
    xtouch_portal_add(page, "<section class=\"card step\" id=\"network\">\n<h2>The network of the device</h2>\n");
    xtouch_portal_ssid_field(page, fields.ssid);
    xtouch_portal_networks(page, networks, networkCount);
    xtouch_portal_field(page, "Network password", "pwd", XTOUCH_FORM_PASSWORD, "",
                        "password", "Leave it empty to keep the password the device knows.", NULL);
    xtouch_portal_test_button(page, XTOUCH_CHECK_NETWORK);
    xtouch_portal_add(page, "</section>\n");

    // The printer.
    xtouch_portal_add(page, "<section class=\"card step\" id=\"printer\">\n<h2>The printer</h2>\n");
    xtouch_portal_field(page, "Address of the printer", "host", XTOUCH_FORM_HOST, fields.host,
                        "text", "The address of the printer on the network of the user.", NULL);
    xtouch_portal_field(page, "Access code", "accessCode", XTOUCH_FORM_ACCESS_CODE, fields.accessCode,
                        "text", "The eight characters on the back of the printer.", NULL);
    xtouch_portal_field(page, "Serial number", "serial", XTOUCH_FORM_SERIAL, fields.serial,
                        "text", "On the label of the printer.", NULL);
    xtouch_portal_field(page, "Model", "model", XTOUCH_FORM_MODEL, fields.model,
                        "text", "For instance P1P.", NULL);

    // The certificate of the maker.
    //
    // The certificate belongs to the printer and not to the form of the
    // setup: it is a file of its own, and it is sent on its own.
    xtouch_portal_certificate(page, certificateState);

    // The reader of the pictures.
    xtouch_portal_add(page,
                      "<h3>Read the printer from a picture</h3>\n"
                      "<p class=\"note\">Make a picture of the screen of the printer or of the label on "
                      "its back. The phone reads the picture itself; the picture never goes to the "
                      "device. The reader is fetched from the internet, so it only works when the "
                      "phone has internet.</p>\n"
                      "<input type=\"file\" id=\"photo\" accept=\"image/*\" capture=\"environment\">\n"
                      "<button type=\"button\" class=\"secondary\" id=\"readPhoto\">Read the picture</button>\n"
                      "<p class=\"note\" id=\"photoResult\"></p>\n");
    xtouch_portal_test_button(page, XTOUCH_CHECK_PRINTER);
    xtouch_portal_add(page, "</section>\n");

    // Where the status comes from.
    xtouch_portal_add(page, "<section class=\"card step\" id=\"status\">\n<h2>Where the status comes from</h2>\n");

    xtouch_portal_add(page, "<div class=\"field\">\n"
                              "<span class=\"caption\">Source of the status</span>\n"
                              "<div class=\"choices\">\n");

    struct
    {
        const char *value;
        const char *label;
    } sources[] = {
        {XTOUCH_SOURCE_PRINTER, "The printer itself"},
        {XTOUCH_SOURCE_BAMBUDDY_MQTT, "BambuBuddy over MQTT"},
        {XTOUCH_SOURCE_BAMBUDDY_REST, "BambuBuddy over its web address"},
        {XTOUCH_SOURCE_HA_MQTT, "Home Assistant over MQTT"},
        {XTOUCH_SOURCE_BAMBU_CLOUD, "The Bambu Cloud"},
    };

    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++)
    {
        xtouch_portal_add(page, "<label class=\"choice\"><input type=\"radio\" name=\"");
        xtouch_portal_add(page, XTOUCH_FORM_DATA_SOURCE);
        xtouch_portal_add(page, "\" value=\"");
        xtouch_portal_add(page, sources[i].value);
        xtouch_portal_add(page, "\"");

        if (strcmp(fields.dataSource, sources[i].value) == 0 ||
            (fields.dataSource[0] == '\0' && strcmp(sources[i].value, XTOUCH_SOURCE_PRINTER) == 0))
        {
            xtouch_portal_add(page, " checked");
        }

        xtouch_portal_add(page, "><span>");
        xtouch_portal_add(page, sources[i].label);
        xtouch_portal_add(page, "</span></label>\n");
    }

    xtouch_portal_add(page, "</div>\n</div>\n");

    // What every source needs, said in a sentence.
    xtouch_portal_source_note(page, XTOUCH_SOURCE_PRINTER,
                              "The device reads the status of the printer itself. Nothing else is needed.");
    xtouch_portal_source_note(page, XTOUCH_SOURCE_BAMBUDDY_MQTT,
                              "The device reads the status of the printer from the broker of BambuBuddy.");
    xtouch_portal_source_note(page, XTOUCH_SOURCE_BAMBUDDY_REST,
                              "The device asks BambuBuddy for the status of the printer over its web "
                              "address. The address and the key of BambuBuddy are in the section "
                              "<a href=\"#filament\">Filament</a>.");
    xtouch_portal_source_note(page, XTOUCH_SOURCE_HA_MQTT,
                              "The device reads the status of the printer from the broker of the user, "
                              "the way Home Assistant publishes it.");
    xtouch_portal_source_note(page, XTOUCH_SOURCE_BAMBU_CLOUD,
                              "The device reads the status of the printer from the Bambu Cloud. The "
                              "device asks for the account by itself.");

    // The fields of the sources. A field belongs to the sources that are
    // given and to no other, so the page shows what the chosen source
    // needs.
    xtouch_portal_field(page, "Broker of the messages", "brokerHost", XTOUCH_FORM_BROKER_HOST,
                        fields.brokerHost, "text", "The address of the broker of the user.",
                        XTOUCH_SOURCE_BAMBUDDY_MQTT " " XTOUCH_SOURCE_HA_MQTT);
    xtouch_portal_field(page, "Port of the broker", "brokerPort", XTOUCH_FORM_BROKER_PORT,
                        fields.brokerPort, "text", "1883 is the usual port.",
                        XTOUCH_SOURCE_BAMBUDDY_MQTT " " XTOUCH_SOURCE_HA_MQTT);
    xtouch_portal_field(page, "User of the broker", "brokerUser", XTOUCH_FORM_BROKER_USER,
                        fields.brokerUser, "text", NULL,
                        XTOUCH_SOURCE_BAMBUDDY_MQTT " " XTOUCH_SOURCE_HA_MQTT);
    xtouch_portal_field(page, "Password of the broker", "brokerPassword", XTOUCH_FORM_BROKER_PASSWORD,
                        "", "password", "Leave it empty to keep the password the device knows.",
                        XTOUCH_SOURCE_BAMBUDDY_MQTT " " XTOUCH_SOURCE_HA_MQTT);
    xtouch_portal_field(page, "Prefix of the topics", "topicPrefix", XTOUCH_FORM_TOPIC_PREFIX,
                        fields.topicPrefix, "text", NULL,
                        XTOUCH_SOURCE_BAMBUDDY_MQTT " " XTOUCH_SOURCE_HA_MQTT);
    xtouch_portal_field(page, "Serial of the source", "remoteSerial", XTOUCH_FORM_REMOTE_SERIAL,
                        fields.remoteSerial, "text", "The serial of the printer the source talks about.",
                        XTOUCH_SOURCE_BAMBUDDY_MQTT " " XTOUCH_SOURCE_BAMBUDDY_REST " " XTOUCH_SOURCE_HA_MQTT);
    xtouch_portal_field(page, "Topic of the status", "statusTopic", XTOUCH_FORM_STATUS_TOPIC,
                        fields.statusTopic, "text", NULL, XTOUCH_SOURCE_HA_MQTT);

    // The account of the cloud.
    xtouch_portal_add(page,
                      "<h3>The account of the Bambu Cloud</h3>\n"
                      "<p class=\"note\">With an account the device finds the printers of the account "
                      "and the filaments of the account. The device asks for the account by itself.</p>\n");

    xtouch_portal_add(page, "<div class=\"field\" data-for=\"");
    xtouch_portal_add(page, XTOUCH_SOURCE_BAMBU_CLOUD);
    xtouch_portal_add(page, "\">\n"
                              "<span class=\"caption\">Region</span>\n"
                              "<div class=\"choices\">\n"
                              "<label class=\"choice\"><input type=\"radio\" name=\"");
    xtouch_portal_add(page, XTOUCH_FORM_CLOUD_REGION);
    xtouch_portal_add(page, "\" value=\"world\"");
    xtouch_portal_add(page, strcmp(fields.cloudRegion, "china") == 0 ? "" : " checked");
    xtouch_portal_add(page, "><span>World</span></label>\n"
                              "<label class=\"choice\"><input type=\"radio\" name=\"");
    xtouch_portal_add(page, XTOUCH_FORM_CLOUD_REGION);
    xtouch_portal_add(page, "\" value=\"china\"");
    xtouch_portal_add(page, strcmp(fields.cloudRegion, "china") == 0 ? " checked" : "");
    xtouch_portal_add(page, "><span>China</span></label>\n"
                              "</div>\n</div>\n");

    xtouch_portal_field(page, "Email of the account", "cloudEmail", XTOUCH_FORM_CLOUD_EMAIL,
                        fields.cloudEmail, "text", NULL, XTOUCH_SOURCE_BAMBU_CLOUD);
    xtouch_portal_field(page, "Password of the account", "cloudPassword", XTOUCH_FORM_CLOUD_PASSWORD,
                        "", "password", "Leave it empty to keep the password the device knows.",
                        XTOUCH_SOURCE_BAMBU_CLOUD);

    xtouch_portal_printers(page, printers, printerCount, pairedId);

    // The way out of the cloud.
    xtouch_portal_unlink(page, pairedId, printers, printerCount);

    xtouch_portal_test_button(page, XTOUCH_CHECK_STATUS);
    xtouch_portal_add(page, "</section>\n");

    // The filaments.
    xtouch_portal_add(page, "<section class=\"card step\" id=\"filament\">\n<h2>The filaments</h2>\n");

    xtouch_portal_add(page,
                      "<p class=\"note\">The list of the device is always there: every kind of "
                      "material with its colours. The spools of the user come from BambuBuddy, and "
                      "the address and the key of BambuBuddy are here.</p>\n");

    xtouch_portal_field(page, "Address of BambuBuddy", "bambuddyUrl", XTOUCH_FORM_BAMBUDDY_URL,
                        fields.bambuddyUrl, "text", "For instance http://bambuddy.local:8000", NULL);
    xtouch_portal_field(page, "Key of BambuBuddy", "bambuddyKey", XTOUCH_FORM_BAMBUDDY_KEY,
                        "", "password", "Leave it empty to keep the key the device knows.", NULL);

    xtouch_portal_add(page,
                      "<button type=\"button\" class=\"secondary\" id=\"refreshMaterials\">Fetch the "
                      "spools now</button>\n"
                      "<p class=\"note\" id=\"materialsNote\"></p>\n");

    xtouch_portal_add(page,
                      "<h3>The filament of a slot</h3>\n"
                      "<p class=\"note\">The filament of a slot is written to the printer as soon as "
                      "it is chosen. The device has the same choice on its own screen.</p>\n"
                      "<div class=\"choices\" id=\"filamentSlots\"></div>\n"
                      "<div class=\"choices\" id=\"filamentChoices\"></div>\n"
                      "<p class=\"note\" id=\"filamentNote\"></p>\n"
                      // The choice is made in this page and not on a page of
                      // its own. A browser without scripts cannot walk the
                      // list, so it gets the old page: it is the way out for
                      // the few browsers that do not run scripts, and it is
                      // hidden from the browsers that do.
                      "<noscript><p class=\"note\">This browser does not run scripts, so the "
                      "filament of a slot is chosen on a page of its own.</p>\n"
                      "<p><a class=\"again\" href=\"/ams\">Choose the filament of a slot</a></p>\n"
                      "</noscript>\n");

    xtouch_portal_test_button(page, XTOUCH_CHECK_FILAMENT);
    xtouch_portal_add(page, "</section>\n");

    // The updates of the device.
    xtouch_portal_add(page, "<section class=\"card step\" id=\"updates\">\n<h2>The updates of the device</h2>\n");
    xtouch_portal_field(page, "Where the device looks for its updates", "otaUrl", XTOUCH_FORM_OTA_URL,
                        fields.otaUrl, "text", "Leave it empty to keep the address the device knows.", NULL);
    xtouch_portal_add(page,
                      "<p class=\"note\">The address of the page that flashes the device.</p>\n");
    xtouch_portal_test_button(page, XTOUCH_CHECK_UPDATES);
    xtouch_portal_add(page, "</section>\n");

    xtouch_portal_actions(page);
    xtouch_portal_add(page, "</form>\n");

    // The screen of the device is a picture of it and not a part of the
    // setup, so it is not in the menu of the sections. It has a link here,
    // at the foot of the page, where it does not look like a step of the
    // setup that could not be reached.
    xtouch_portal_add(page,
                      "<p class=\"note\">The screen of the device is <a class=\"again\" href=\"/mirror\">"
                      "here</a>. It is a picture of the device, not a part of the setup.</p>\n");

    // The version of the software of the device.
    //
    // The device shows it in the settings of its own screen, but the page is
    // where the user asks what the device is running, and a page that cannot
    // answer that sends the user to a screen of three inches.
    xtouch_portal_add(page,
                      "<p class=\"note\">The software of the device is <b>XTOUCH ");
    xtouch_portal_add(page, XTOUCH_FIRMWARE_VERSION);
    xtouch_portal_add(page, "</b>.</p>\n");

    xtouch_portal_scripts(page);

    return page->len;
}

// The page of the portal, built in a buffer.
//
// The tests of the device build the page in a buffer, so they can walk over
// it and look at what is in it.
static size_t xtouch_portal_page(char *out, size_t outLen,
                                 const char *deviceName,
                                 const char *network,
                                 const char *password,
                                 const char *url,
                                 const XTouchFormFields *current,
                                 const XTouchPortalPrinter *printers,
                                 int printerCount,
                                 const char *pairedId,
                                 const XTouchPortalNetwork *networks,
                                 int networkCount,
                                 const char *certificateState)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    XTouchPortalPage page;
    xtouch_portal_begin(&page, out, outLen);

    size_t length = xtouch_portal_page_into(&page,
                                             deviceName, network, password, url,
                                             current, printers, printerCount,
                                             pairedId, networks, networkCount,
                                             certificateState);

    if (page.full)
    {
        // The page does not fit in the buffer of the device.
        out[0] = '\0';
        return 0;
    }

    return length;
}

// The page of the portal, written to the browser as it is built.
//
// The page does not take a piece of the memory of the chip: every piece of
// it goes to the browser as soon as it is written. The memory of the chip
// is small, and the printer needs it more than the page does.
static bool xtouch_portal_page_to(bool (*write)(void *context, const char *data, size_t length),
                                  void *context,
                                  const char *deviceName,
                                  const char *network,
                                  const char *password,
                                  const char *url,
                                  const XTouchFormFields *current,
                                  const XTouchPortalPrinter *printers,
                                  int printerCount,
                                  const char *pairedId,
                                  const XTouchPortalNetwork *networks,
                                  int networkCount,
                                  const char *certificateState)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    xtouch_portal_page_into(&page,
                             deviceName, network, password, url,
                             current, printers, printerCount,
                             pairedId, networks, networkCount,
                             certificateState);

    return !page.full;
}

// The page that says the settings were saved.
//
// The page says what the device is going to do, because the two ways are
// very different for the user: a device that takes the settings as they are
// goes on working and the browser may stay on the page, and a device that
// has to join another network starts itself again in a moment and the page
// is of no use any more.
//
// A page that says "the device restarts" when the device does not restart
// teaches the user that the page of the setup is broken: the device stays
// there, the browser stays there, and nobody knows what to do.
static size_t xtouch_portal_done(char *out, size_t outLen, const char *deviceName, bool willRestart,
                                 const char *why = NULL)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    char name[64];
    xtouch_portal_escape(deviceName, name, sizeof(name));

    // The two ways are very different for the user, so the page says which
    // one it is.
    char what[320];

    if (willRestart)
    {
        // The reason of the start is said: the user waits for the device to
        // come back, and he wants to know what it is doing in the meantime.
        const char *reason = (why != NULL && why[0] != '\0') ? why : "to join the new network";

        snprintf(what, sizeof(what),
                 "<p>The device %s starts itself again in a few seconds %s.</p>\n"
                 "<p>The page can be closed. The screen of the device shows when it is connected.</p>\n",
                 name, reason);
    }
    else
    {
        snprintf(what, sizeof(what),
                 "<p>The device %s has taken the new settings and goes on working.</p>\n"
                 "<p>The printer and the source of the status are asked again now. "
                 "The page may be closed.</p>\n",
                 name);
    }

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
                           "%s"
                           "</body>\n"
                           "</html>\n",
                           what);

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
