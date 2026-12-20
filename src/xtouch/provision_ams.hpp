#ifndef _XLCD_PROVISION_AMS
#define _XLCD_PROVISION_AMS

// The page of the portal that holds the filament of the slots.
//
// The device has the same choice on its own screen: the kind of the
// material, then the profile of it, then the colour of it. The page of the
// portal walks the same way, one level per page, so that every page stays
// small enough for the buffer of the device.
//
// The choices are lists of marks and not closed boxes, the same way the
// wizard of the portal does it: the user sees what there is without opening
// anything.
//
// The module is free of Arduino, of the network stack and of mbedTLS, so the
// native test can check it on the host.

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "types.h"
#include "ams_inventory.hpp"
#include "materials.h"
#include "materials_catalogue.h"

// The levels of the choice of a filament.
//
// The user starts at the kinds of material, chooses the profile of the kind
// and then the colour of the profile.
#define XTOUCH_AMS_STEP_KIND 0
#define XTOUCH_AMS_STEP_PROFILE 1
#define XTOUCH_AMS_STEP_COLOUR 2

// The unit of the external spool. Every other unit is counted from zero.
#define XTOUCH_AMS_EXTERNAL_UNIT (-1)

// The names of the fields of the form of the choice.
#define XTOUCH_AMS_FORM_UNIT "unit"
#define XTOUCH_AMS_FORM_SLOT "slot"
#define XTOUCH_AMS_FORM_KIND "kind"
#define XTOUCH_AMS_FORM_PROFILE "profile"
#define XTOUCH_AMS_FORM_FILAMENT "filament"
#define XTOUCH_AMS_FORM_ACTION "action"
#define XTOUCH_AMS_FORM_OWN "own"
#define XTOUCH_AMS_FORM_FROM "from"

// What the form asks the portal to do.
#define XTOUCH_AMS_ACTION_PROFILES "profiles"
#define XTOUCH_AMS_ACTION_COLOURS "colours"
#define XTOUCH_AMS_ACTION_APPLY "apply"

// Where the filament of the choice comes from.
#define XTOUCH_AMS_FROM_CATALOGUE "catalogue"
#define XTOUCH_AMS_FROM_STORE "store"

// How many units the printer has.
//
// The printer says how many it has. When it does not say anything - the
// printer is asleep, or the status comes from somewhere else than the
// printer itself - the count that was seen last is used, and when there is
// no such count either, one unit is assumed: a printer that has no AMS at
// all still has a place for an external spool.
static int xtouch_ams_unit_count(void)
{
    if (bambuStatus.ams_unit_count > 0)
    {
        return bambuStatus.ams_unit_count;
    }

    if (xTouchConfig.xTouchAmsUnits > 0)
    {
        return xTouchConfig.xTouchAmsUnits;
    }

    return 1;
}

// The tray of a slot, or NULL when the printer does not know it.
static const XTouchAmsTray *xtouch_ams_tray(int unit, int slot)
{
    if (unit == XTOUCH_AMS_EXTERNAL_UNIT)
    {
        if (bambuStatus.vt_tray_count > 0)
        {
            return &bambuStatus.vt_tray[0];
        }
        return NULL;
    }

    if (unit < 0 || unit >= bambuStatus.ams_unit_count)
    {
        return NULL;
    }

    if (slot < 0 || slot >= XTOUCH_AMS_MAX_TRAYS)
    {
        return NULL;
    }

    return &bambuStatus.ams_units[unit].trays[slot];
}

// The unit id the printer knows a unit by.
//
// The printer numbers its own units; the external spool has the reserved id
// 255.
static int xtouch_ams_unit_id(int unit)
{
    if (unit == XTOUCH_AMS_EXTERNAL_UNIT)
    {
        return XTOUCH_AMS_EXTERNAL_MAIN_ID;
    }

    if (unit >= 0 && unit < bambuStatus.ams_unit_count)
    {
        int id = bambuStatus.ams_units[unit].id;
        if (id >= 0)
        {
            return id;
        }
    }

    return unit;
}

// The name of a slot, the way the user says it: "AMS 1 slot 2" or "the
// external spool".
static void xtouch_ams_slot_name(int unit, int slot, char *out, size_t outLen)
{
    if (unit == XTOUCH_AMS_EXTERNAL_UNIT)
    {
        snprintf(out, outLen, "The external spool");
        return;
    }

    snprintf(out, outLen, "AMS %d, slot %d", unit + 1, slot + 1);
}

// The colour of a filament as the browser shows it: "#RRGGBB".
static void xtouch_ams_colour(const char *colour, char *out, size_t outLen)
{
    if (out == NULL || outLen == 0)
    {
        return;
    }

    if (colour == NULL || colour[0] == '\0')
    {
        snprintf(out, outLen, "#dddddd");
        return;
    }

    char rgb[7];
    strncpy(rgb, colour, 6);
    rgb[6] = '\0';

    snprintf(out, outLen, "#%s", rgb);
}

// The number of a colour.
//
// The printer writes the colour as "RRGGBBAA". The number of it is the
// colour without the transparency, which has nothing to do with the name of
// the colour.
static uint32_t xtouch_ams_colour_number(const char *colour)
{
    if (colour == NULL || colour[0] == '\0')
    {
        return 0;
    }

    uint32_t number = 0;

    for (int i = 0; i < 6 && colour[i] != '\0'; i++)
    {
        char character = colour[i];
        uint32_t digit;

        if (character >= '0' && character <= '9')
        {
            digit = (uint32_t)(character - '0');
        }
        else if (character >= 'a' && character <= 'f')
        {
            digit = (uint32_t)(character - 'a' + 10);
        }
        else if (character >= 'A' && character <= 'F')
        {
            digit = (uint32_t)(character - 'A' + 10);
        }
        else
        {
            break;
        }

        number = (number << 4) | digit;
    }

    return number;
}

// The distance between two colours.
//
// The distance is the sum of the squares of the differences of the three
// parts of the colours. It is not a distance that the eye knows, but it
// says that a colour is nearer to one colour than to another, which is all
// that is needed to name it.
static uint32_t xtouch_ams_colour_distance(uint32_t a, uint32_t b)
{
    int red = (int)((a >> 16) & 0xff) - (int)((b >> 16) & 0xff);
    int green = (int)((a >> 8) & 0xff) - (int)((b >> 8) & 0xff);
    int blue = (int)(a & 0xff) - (int)(b & 0xff);

    return (uint32_t)(red * red + green * green + blue * blue);
}

// The name of the colour of a filament.
//
// The printer knows the filament by its id, and the catalogue knows the name
// of the colour of every filament it has: the name of the colour of the
// filament of the slot is the name the catalogue gives it.
//
// A filament that the catalogue does not know - a filament of the user, or
// one of a brand that is not in the list - still has a colour. The colour
// that is nearest to it in the catalogue then carries the name, because a
// number of colours says nothing to the user.
static void xtouch_ams_colour_name(const char *colour, const char *id,
                                   char *out, size_t outLen)
{
    if (out == NULL || outLen == 0)
    {
        return;
    }

    out[0] = '\0';

    if (colour == NULL || colour[0] == '\0')
    {
        return;
    }

    uint32_t wanted = xtouch_ams_colour_number(colour);

    int count = xtouch_catalogue_count();

    // The filament of the slot is known by its id and by its colour: the
    // catalogue has the name of the colour of every filament it has.
    //
    // The id alone is not enough: every colour of a filament has the same
    // id, so the id of the filament with the colour of the slot is the one
    // that is looked for.
    if (id != NULL && id[0] != '\0')
    {
        for (int i = 0; i < count; i++)
        {
            XTouchMaterial material;

            if (!xtouch_catalogue_get(i, &material))
            {
                continue;
            }

            const char *name = xtouch_catalogue_colour_name(i);

            // The filament without a colour of its own is the filament of
            // every colour: it has no name of a colour to give.
            if (name == NULL || strcmp(name, "ANY COLOUR") == 0)
            {
                continue;
            }

            if (strcmp(material.id, id) == 0 &&
                xtouch_ams_colour_number(material.color) == wanted)
            {
                snprintf(out, outLen, "%s", name);
                return;
            }
        }
    }

    // The filament is not in the catalogue: the colour that is nearest to it
    // carries the name.
    //
    // The filament without a colour of its own is left out: it is the
    // filament of every colour, and its name would be the name of no
    // colour at all.
    int nearest = -1;
    uint32_t nearestDistance = 0xffffffff;

    for (int i = 0; i < count; i++)
    {
        XTouchMaterial material;

        if (!xtouch_catalogue_get(i, &material))
        {
            continue;
        }

        const char *name = xtouch_catalogue_colour_name(i);

        if (name == NULL || strcmp(name, "ANY COLOUR") == 0)
        {
            continue;
        }

        uint32_t distance = xtouch_ams_colour_distance(wanted, xtouch_ams_colour_number(material.color));

        if (distance < nearestDistance)
        {
            nearestDistance = distance;
            nearest = i;
        }
    }

    if (nearest >= 0)
    {
        snprintf(out, outLen, "%s", xtouch_catalogue_colour_name(nearest));
    }
}

// Adds one piece of information to the description of a slot.
static void xtouch_ams_slot_append(char *out, size_t outLen, const char *text)
{
    if (out == NULL || outLen == 0 || text == NULL || text[0] == '\0')
    {
        return;
    }

    size_t used = strlen(out);
    if (used >= outLen - 1)
    {
        return;
    }

    int written = snprintf(out + used, outLen - used, " | %s", text);
    if (written < 0 || (size_t)written >= outLen - used)
    {
        out[outLen - 1] = '\0';
    }
}

// What a slot holds, the way the user says it.
//
// The name of the colour comes first: it is what the user sees when he
// looks at the spool, and the square of the colour alone does not tell him
// which of two white spools is which. The exact colour, the brand/profile,
// the temperature range and the occupancy follow it, so the page carries
// every piece of information the status gave for the slot.
static void xtouch_ams_slot_content(const XTouchAmsTray *tray, char *out, size_t outLen)
{
    if (out == NULL || outLen == 0)
    {
        return;
    }

    out[0] = '\0';

    if (tray == NULL)
    {
        snprintf(out, outLen, "empty");
        return;
    }

    bool occupancyKnown = xtouch_ams_field_known(tray, XTOUCH_AMS_FIELD_EXISTS);
    bool occupied = occupancyKnown && tray->exist;
    bool typeInSummary = false;

    if (!occupancyKnown)
    {
        snprintf(out, outLen, "occupancy unknown");
    }
    else if (!occupied)
    {
        snprintf(out, outLen, "empty");
    }
    else
    {
        char colour[48];
        xtouch_ams_colour_name(tray->tray_color, tray->tray_info_idx, colour, sizeof(colour));

        if (tray->tray_type[0] != '\0')
        {
            typeInSummary = true;
            if (colour[0] != '\0')
            {
                snprintf(out, outLen, "%s %s", colour, tray->tray_type);
            }
            else
            {
                snprintf(out, outLen, "%s", tray->tray_type);
            }
        }
        else if (colour[0] != '\0')
        {
            snprintf(out, outLen, "%s spool", colour);
        }
        else
        {
            snprintf(out, outLen, "spool");
        }

        xtouch_ams_slot_append(out, outLen, "OCCUPIED");
    }

    if (!typeInSummary)
    {
        if (tray->tray_type[0] != '\0')
        {
            xtouch_ams_slot_append(out, outLen, tray->tray_type);
        }
        else
        {
            xtouch_ams_slot_append(out, outLen, "TYPE UNKNOWN");
        }
    }

    if (tray->tray_color[0] != '\0')
    {
        xtouch_ams_slot_append(out, outLen, tray->tray_color);
    }
    else
    {
        xtouch_ams_slot_append(out, outLen, "COLOR UNKNOWN");
    }

    const char *profile = xtouch_ams_profile_name(tray);
    if (profile != NULL)
    {
        xtouch_ams_slot_append(out, outLen, profile);
    }
    else
    {
        xtouch_ams_slot_append(out, outLen, "PROFILE UNKNOWN");
    }

    if (tray->nozzle_temp_min > 0 && tray->nozzle_temp_max > 0)
    {
        char temperatures[32];
        snprintf(temperatures, sizeof(temperatures), "%d-%d C",
                 tray->nozzle_temp_min, tray->nozzle_temp_max);
        xtouch_ams_slot_append(out, outLen, temperatures);
    }
    else
    {
        xtouch_ams_slot_append(out, outLen, "TEMP UNKNOWN");
    }
}

// ---------------------------------------------------------------------------
// the page of the choice
//
// The page is written straight into the buffer of the caller, the same way
// the page of the wizard is.

#include "provision_portal.hpp"

// The head of the page of the choice.
//
// It has the look of the page of the wizard and the marks of the colours.
static void xtouch_ams_head(XTouchPortalPage *page, const char *title)
{
    xtouch_portal_head(page, title);

    // The marks of the colours are a list of names with a square of colour
    // next to them.
    //
    // The square is a mark of its own and not a text that happens to have a
    // colour: it keeps the size it has and stands next to the name. The
    // rule of the text of a choice would otherwise pull it over the whole
    // line, and a white filament would be a white bar on a white card.
    xtouch_portal_add(page,
                      "<style>\n"
                      ".choice .swatch{flex:0 0 auto;display:inline-block;width:26px;height:26px;"
                      "border-radius:8px;border:1px solid rgba(0,0,0,.18);vertical-align:middle;"
                      "margin-right:10px}\n"
                      ".colours{display:grid;grid-template-columns:repeat(2,1fr);gap:8px}\n"
                      ".colours .choice{margin:0;border:1px solid #f0f0f5;border-radius:10px;"
                      "padding:9px 10px}\n"
                      "</style>\n");
}

// The way back to the list of the slots.
static void xtouch_ams_back_to_slots(XTouchPortalPage *page)
{
    xtouch_portal_add(page, "<p><a class=\"again\" href=\"/ams\">All the slots</a></p>\n");
}

// The list of the slots of the printer.
//
// Every slot of every unit is on the page with the filament that is in it,
// and a link that opens the choice of that slot.
static size_t xtouch_ams_page_slots_into(XTouchPortalPage *page)
{

    xtouch_ams_head(page, "xTouch filament");

    xtouch_portal_add(page,
                      "<h1>The filament of the slots</h1>\n"
                      "<p class=\"note\">The filament of a slot is written to the printer as soon as "
                      "it is chosen.</p>\n"
                      "<div class=\"card\">\n"
                      "<div class=\"choices\">\n");

    int unitCount = xtouch_ams_unit_count();

    for (int unit = 0; unit < unitCount; unit++)
    {
        for (int slot = 0; slot < XTOUCH_AMS_MAX_TRAYS; slot++)
        {
            const XTouchAmsTray *tray = xtouch_ams_tray(unit, slot);

            char name[48];
            xtouch_ams_slot_name(unit, slot, name, sizeof(name));

            char swatch[16];
            xtouch_ams_colour(tray != NULL ? tray->tray_color : "", swatch, sizeof(swatch));

            xtouch_portal_add(page, "<a class=\"choice\" href=\"/ams?unit=");
            xtouch_portal_addf(page, "%d&slot=%d\">", unit, slot);
            xtouch_portal_add(page, "<span class=\"swatch\" style=\"background:");
            xtouch_portal_add(page, swatch);
            xtouch_portal_add(page, "\"></span><span>");
            xtouch_portal_add_escaped(page, name);
            xtouch_portal_add(page, "</span><span class=\"signal\">");

            char content[192];
            xtouch_ams_slot_content(tray, content, sizeof(content));
            xtouch_portal_add_escaped(page, content);

            xtouch_portal_add(page, "</span></a>\n");
        }
    }

    // The external spool is always there.
    {
        const XTouchAmsTray *tray = xtouch_ams_tray(XTOUCH_AMS_EXTERNAL_UNIT, 0);

        char swatch[16];
        xtouch_ams_colour(tray != NULL ? tray->tray_color : "", swatch, sizeof(swatch));

        xtouch_portal_add(page, "<a class=\"choice\" href=\"/ams?unit=-1&slot=0\">");
        xtouch_portal_add(page, "<span class=\"swatch\" style=\"background:");
        xtouch_portal_add(page, swatch);
        xtouch_portal_add(page, "\"></span><span>The external spool</span><span class=\"signal\">");

        char content[192];
        xtouch_ams_slot_content(tray, content, sizeof(content));
        xtouch_portal_add_escaped(page, content);

        xtouch_portal_add(page, "</span></a>\n");
    }

    xtouch_portal_add(page, "</div>\n</div>\n");
    xtouch_portal_add(page, "<p><a class=\"again\" href=\"/\">Back to the setup</a></p>\n");
    xtouch_portal_add(page, "</main>\n</body>\n</html>\n");

    return page->len;
}

// The list of the slots, built in a buffer.
static size_t xtouch_ams_page_slots(char *out, size_t outLen)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    XTouchPortalPage page;
    xtouch_portal_begin(&page, out, outLen);

    size_t length = xtouch_ams_page_slots_into(&page);

    if (page.full)
    {
        out[0] = '\0';
        return 0;
    }

    return length;
}

// The list of the slots, written to the browser as it is built.
static bool xtouch_ams_page_slots_to(bool (*write)(void *context, const char *data, size_t length),
                                     void *context)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    xtouch_ams_page_slots_into(&page);

    return !page.full;
}

// The choice of the filament of one slot.
//
// The step tells where the user is: the kinds of material, the profiles of
// the kind or the colours of the profile.
static size_t xtouch_ams_page_picker_into(XTouchPortalPage *page,
                                          int unit, int slot, int step,
                                          int kind, int profile)
{

    char slotName[48];
    xtouch_ams_slot_name(unit, slot, slotName, sizeof(slotName));

    xtouch_ams_head(page, "xTouch filament");

    xtouch_portal_add(page, "<h1>The filament of a slot</h1>\n");
    xtouch_portal_add(page, "<p class=\"note\">");
    xtouch_portal_add_escaped(page, slotName);
    xtouch_portal_add(page, "</p>\n");

    xtouch_portal_add(page, "<form method=\"POST\" action=\"/ams\">\n");
    xtouch_portal_addf(page, "<input type=\"hidden\" name=\"%s\" value=\"%d\">\n",
                       XTOUCH_AMS_FORM_UNIT, unit);
    xtouch_portal_addf(page, "<input type=\"hidden\" name=\"%s\" value=\"%d\">\n",
                       XTOUCH_AMS_FORM_SLOT, slot);

    if (step == XTOUCH_AMS_STEP_KIND)
    {
        // The kinds of material. The spools of the user come first: they
        // are the spools that are on the shelf.
        xtouch_portal_add(page,
                          "<div class=\"card\">\n"
                          "<h2>The kind of material</h2>\n"
                          "<div class=\"choices\">\n");

        int ownCount = xtouch_materials_count();

        if (ownCount > 0)
        {
            xtouch_portal_add(page, "<label class=\"choice\"><input type=\"radio\" name=\"");
            xtouch_portal_add(page, XTOUCH_AMS_FORM_KIND);
            xtouch_portal_add(page, "\" value=\"-1\"><span>My spools</span></label>\n");
        }

        for (int i = 0; i < xtouch_catalogue_type_count(); i++)
        {
            xtouch_portal_add(page, "<label class=\"choice\"><input type=\"radio\" name=\"");
            xtouch_portal_add(page, XTOUCH_AMS_FORM_KIND);
            xtouch_portal_addf(page, "\" value=\"%d\"", i);

            if (i == kind)
            {
                xtouch_portal_add(page, " checked");
            }

            xtouch_portal_add(page, "><span>");
            xtouch_portal_add_escaped(page, xtouch_catalogue_type_name(i));
            xtouch_portal_add(page, "</span></label>\n");
        }

        xtouch_portal_add(page, "</div>\n</div>\n");

        xtouch_portal_addf(page, "<input type=\"hidden\" name=\"%s\" value=\"%s\">\n",
                           XTOUCH_AMS_FORM_ACTION, XTOUCH_AMS_ACTION_PROFILES);
        xtouch_portal_add(page, "<button type=\"submit\">Show the profiles</button>\n");
    }
    else if (step == XTOUCH_AMS_STEP_PROFILE)
    {
        // The profiles of the kind of material.
        xtouch_portal_addf(page, "<input type=\"hidden\" name=\"%s\" value=\"%d\">\n",
                           XTOUCH_AMS_FORM_KIND, kind);

        xtouch_portal_add(page,
                          "<div class=\"card\">\n"
                          "<h2>The profile of the material</h2>\n"
                          "<div class=\"choices\">\n");

        int count = xtouch_catalogue_type_profile_count(kind);

        for (int i = 0; i < count; i++)
        {
            int index = xtouch_catalogue_type_profile(kind, i);
            if (index < 0)
            {
                continue;
            }

            xtouch_portal_add(page, "<label class=\"choice\"><input type=\"radio\" name=\"");
            xtouch_portal_add(page, XTOUCH_AMS_FORM_PROFILE);
            xtouch_portal_addf(page, "\" value=\"%d\"", index);

            if (index == profile)
            {
                xtouch_portal_add(page, " checked");
            }

            xtouch_portal_add(page, "><span>");
            xtouch_portal_add_escaped(page, xtouch_catalogue_profile_name(index));
            xtouch_portal_addf(page, "</span><span class=\"signal\">%d colours</span></label>\n",
                               xtouch_catalogue_profile_size(index));
        }

        xtouch_portal_add(page, "</div>\n</div>\n");

        xtouch_portal_addf(page, "<input type=\"hidden\" name=\"%s\" value=\"%s\">\n",
                           XTOUCH_AMS_FORM_ACTION, XTOUCH_AMS_ACTION_COLOURS);
        xtouch_portal_add(page, "<button type=\"submit\">Show the colours</button>\n");
    }
    else
    {
        // The colours of the profile.
        xtouch_portal_addf(page, "<input type=\"hidden\" name=\"%s\" value=\"%d\">\n",
                           XTOUCH_AMS_FORM_KIND, kind);
        xtouch_portal_addf(page, "<input type=\"hidden\" name=\"%s\" value=\"%d\">\n",
                           XTOUCH_AMS_FORM_PROFILE, profile);

        int first = xtouch_catalogue_profile_first(profile);
        int size = xtouch_catalogue_profile_size(profile);

        xtouch_portal_add(page,
                          "<div class=\"card\">\n"
                          "<h2>The colour of the material</h2>\n"
                          "<div class=\"choices colours\">\n");

        for (int i = 0; i < size; i++)
        {
            int index = first + i;

            XTouchMaterial material;
            if (!xtouch_catalogue_get(index, &material))
            {
                continue;
            }

            char swatch[16];
            xtouch_ams_colour(material.color, swatch, sizeof(swatch));

            xtouch_portal_add(page, "<label class=\"choice\"><input type=\"radio\" name=\"");
            xtouch_portal_add(page, XTOUCH_AMS_FORM_FILAMENT);
            xtouch_portal_addf(page, "\" value=\"%d\">", index);
            xtouch_portal_add(page, "<span class=\"swatch\" style=\"background:");
            xtouch_portal_add(page, swatch);
            xtouch_portal_add(page, "\"></span><span>");
            xtouch_portal_add_escaped(page, xtouch_catalogue_colour_name(index));
            xtouch_portal_add(page, "</span></label>\n");
        }

        xtouch_portal_add(page, "</div>\n</div>\n");

        xtouch_portal_addf(page, "<input type=\"hidden\" name=\"%s\" value=\"%s\">\n",
                           XTOUCH_AMS_FORM_ACTION, XTOUCH_AMS_ACTION_APPLY);
        xtouch_portal_add(page, "<button type=\"submit\">Put it in the slot</button>\n");
    }

    xtouch_portal_add(page, "</form>\n");

    // The way back: one step up, or to the list of the slots.
    if (step == XTOUCH_AMS_STEP_PROFILE)
    {
        xtouch_portal_addf(page,
                           "<p><a class=\"again\" href=\"/ams?unit=%d&slot=%d\">"
                           "Another kind of material</a></p>\n", unit, slot);
    }
    else if (step == XTOUCH_AMS_STEP_COLOUR)
    {
        xtouch_portal_addf(page,
                           "<p><a class=\"again\" href=\"/ams?unit=%d&slot=%d&kind=%d\">"
                           "Another profile</a></p>\n", unit, slot, kind);
    }

    xtouch_ams_back_to_slots(page);

    xtouch_portal_add(page, "</main>\n</body>\n</html>\n");

    return page->len;
}

// The choice of the filament, built in a buffer.
static size_t xtouch_ams_page_picker(char *out, size_t outLen,
                                     int unit, int slot, int step,
                                     int kind, int profile)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    XTouchPortalPage page;
    xtouch_portal_begin(&page, out, outLen);

    size_t length = xtouch_ams_page_picker_into(&page, unit, slot, step, kind, profile);

    if (page.full)
    {
        out[0] = '\0';
        return 0;
    }

    return length;
}

// The choice of the filament, written to the browser as it is built.
static bool xtouch_ams_page_picker_to(bool (*write)(void *context, const char *data, size_t length),
                                      void *context,
                                      int unit, int slot, int step,
                                      int kind, int profile)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    xtouch_ams_page_picker_into(&page, unit, slot, step, kind, profile);

    return !page.full;
}

// The page that says the filament was put in the slot.
static size_t xtouch_ams_page_done(char *out, size_t outLen, const char *name)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    XTouchPortalPage page;
    xtouch_portal_begin(&page, out, outLen);

    xtouch_ams_head(&page, "xTouch filament");

    xtouch_portal_add(&page, "<h1>The filament is in the slot</h1>\n");
    xtouch_portal_add(&page, "<p class=\"note\">");
    xtouch_portal_add_escaped(&page, name != NULL ? name : "");
    xtouch_portal_add(&page, " was written to the printer.</p>\n");
    xtouch_portal_add(&page, "<p><a class=\"again\" href=\"/ams\">All the slots</a></p>\n");
    xtouch_portal_add(&page, "<p><a class=\"again\" href=\"/\">Back to the setup</a></p>\n");
    xtouch_portal_add(&page, "</main>\n</body>\n</html>\n");

    if (page.full)
    {
        out[0] = '\0';
        return 0;
    }

    return page.len;
}

// The page that says the filament was put in the slot, written to the browser
// as it is built.
//
// The page of the filaments carries the style of the portal, and that does
// not fit in the small buffer of a page that is built in one piece. It is
// written as it is made, like every other page of the portal.
static bool xtouch_ams_page_done_to(bool (*write)(void *context, const char *data, size_t length),
                                     void *context, const char *name)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    xtouch_ams_head(&page, "xTouch filament");

    xtouch_portal_add(&page, "<h1>The filament is in the slot</h1>\n");
    xtouch_portal_add(&page, "<p class=\"note\">");
    xtouch_portal_add_escaped(&page, name != NULL ? name : "");
    xtouch_portal_add(&page, " was written to the printer.</p>\n");
    xtouch_portal_add(&page, "<p><a class=\"again\" href=\"/ams\">All the slots</a></p>\n");
    xtouch_portal_add(&page, "<p><a class=\"again\" href=\"/\">Back to the setup</a></p>\n");
    xtouch_portal_add(&page, "</main>\n</body>\n</html>\n");

    return !page.full;
}

// The page that says the filament is kept for the printer.
//
// The chip holds one secure connection at a time: the printer is put on hold
// while a browser is on the page of the setup, so the command could not go
// out while the page was open. The page says what is true: the device has
// the command and it goes out when the printer is reached again.
static bool xtouch_ams_page_kept_to(bool (*write)(void *context, const char *data, size_t length),
                                    void *context, const char *name)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    xtouch_ams_head(&page, "xTouch filament");

    xtouch_portal_add(&page, "<h1>The filament is kept for the printer</h1>\n");
    xtouch_portal_add(&page, "<p class=\"note\">");
    xtouch_portal_add_escaped(&page, name != NULL ? name : "");
    xtouch_portal_add(&page, " is kept. The printer is put on hold while this page is open, so the command could not go out now.</p>\n");
    xtouch_portal_add(&page, "<p>The device sends it as soon as the printer is reached again.</p>\n");
    xtouch_portal_add(&page, "<p><a class=\"again\" href=\"/ams\">All the slots</a></p>\n");
    xtouch_portal_add(&page, "<p><a class=\"again\" href=\"/\">Back to the setup</a></p>\n");
    xtouch_portal_add(&page, "</main>\n</body>\n</html>\n");

    return !page.full;
}

// The page that says something went wrong.
static size_t xtouch_ams_page_error(char *out, size_t outLen, const char *message)
{
    if (out == NULL || outLen == 0)
    {
        return 0;
    }

    XTouchPortalPage page;
    xtouch_portal_begin(&page, out, outLen);

    xtouch_ams_head(&page, "xTouch filament");

    xtouch_portal_add(&page, "<h1>Not saved</h1>\n");
    xtouch_portal_add(&page, "<p class=\"note\">");
    xtouch_portal_add_escaped(&page, message != NULL ? message : "");
    xtouch_portal_add(&page, "</p>\n");
    xtouch_portal_add(&page, "<p><a class=\"again\" href=\"/ams\">All the slots</a></p>\n");
    xtouch_portal_add(&page, "</main>\n</body>\n</html>\n");

    if (page.full)
    {
        out[0] = '\0';
        return 0;
    }

    return page.len;
}

// The page that says something went wrong, written to the browser as it is
// built.
static bool xtouch_ams_page_error_to(bool (*write)(void *context, const char *data, size_t length),
                                      void *context, const char *message)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    xtouch_ams_head(&page, "xTouch filament");

    xtouch_portal_add(&page, "<h1>Not saved</h1>\n");
    xtouch_portal_add(&page, "<p class=\"note\">");
    xtouch_portal_add_escaped(&page, message != NULL ? message : "");
    xtouch_portal_add(&page, "</p>\n");
    xtouch_portal_add(&page, "<p><a class=\"again\" href=\"/ams\">All the slots</a></p>\n");
    xtouch_portal_add(&page, "</main>\n</body>\n</html>\n");

    return !page.full;
}

// ---------------------------------------------------------------------------
// the choices of the filament, as the browser reads them
//
// The browser asks for one level at a time, so the page of the device stays
// small and the choice is made in the page the user is already in. The walk
// is the same walk the device does: the kind of the material, then the
// profile of it, then the colour of it.
//
// The names of the filaments and of the networks come from the outside, so
// every text is put in the answer as a text of JSON and not as a mark.

// The levels of the list.
#define XTOUCH_AMS_LEVEL_SLOTS 0
#define XTOUCH_AMS_LEVEL_KIND 1
#define XTOUCH_AMS_LEVEL_PROFILE 2
#define XTOUCH_AMS_LEVEL_COLOUR 3
#define XTOUCH_AMS_LEVEL_OWN 4

// The name of a level.
static const char *xtouch_ams_level_name(int level)
{
    switch (level)
    {
    case XTOUCH_AMS_LEVEL_SLOTS:
        return "slots";
    case XTOUCH_AMS_LEVEL_KIND:
        return "kind";
    case XTOUCH_AMS_LEVEL_PROFILE:
        return "profile";
    case XTOUCH_AMS_LEVEL_OWN:
        return "own";
    default:
        return "colour";
    }
}

// The comma between two choices.
//
// The comma goes between the choices and not after every one of them: a
// comma at the end of a list is not a list the browser can read.
static void xtouch_ams_json_sep(XTouchPortalPage *page, bool *first)
{
    if (!*first)
    {
        xtouch_portal_add(page, ",");
    }

    *first = false;
}

// One choice of the list.
//
// The choice says what it is (the level), where it comes from (the catalogue
// of the device or the spools of the user) and, when it is a profile, the
// kind of material it belongs to, so the browser can walk on without keeping
// a list of its own.
static void xtouch_ams_json_choice(XTouchPortalPage *page,
                                    const char *value, const char *label,
                                    const char *signal, const char *colour,
                                    const char *from, const char *level,
                                    int kind)
{
    xtouch_portal_add(page, "{\"value\":");
    xtouch_portal_add_json(page, value);
    xtouch_portal_add(page, ",\"label\":");
    xtouch_portal_add_json(page, label);

    if (signal != NULL && signal[0] != '\0')
    {
        xtouch_portal_add(page, ",\"signal\":");
        xtouch_portal_add_json(page, signal);
    }

    if (colour != NULL && colour[0] != '\0')
    {
        xtouch_portal_add(page, ",\"colour\":");
        xtouch_portal_add_json(page, colour);
    }

    if (from != NULL && from[0] != '\0')
    {
        xtouch_portal_add(page, ",\"from\":");
        xtouch_portal_add_json(page, from);
    }

    xtouch_portal_add(page, ",\"level\":");
    xtouch_portal_add_json(page, level);

    if (kind >= 0)
    {
        xtouch_portal_add(page, ",\"kind\":");
        xtouch_portal_addf(page, "%d", kind);
    }

    xtouch_portal_add(page, "}");
}

// One slot of the printer.
//
// The slot carries the unit and the number of the slot, so the browser can
// ask for the next level without keeping a list of its own.
static void xtouch_ams_json_slot(XTouchPortalPage *page, int unit, int slot,
                                 const char *name, const char *content, const char *colour)
{
    char value[16];

    snprintf(value, sizeof(value), "%d:%d", unit, slot);

    xtouch_portal_add(page, "{\"value\":");
    xtouch_portal_add_json(page, value);
    xtouch_portal_add(page, ",\"label\":");
    xtouch_portal_add_json(page, name);
    xtouch_portal_add(page, ",\"signal\":");
    xtouch_portal_add_json(page, content);

    if (colour != NULL && colour[0] != '\0')
    {
        xtouch_portal_add(page, ",\"colour\":");
        xtouch_portal_add_json(page, colour);
    }

    xtouch_portal_add(page, ",\"level\":\"slot\",\"unit\":");
    xtouch_portal_addf(page, "%d", unit);
    xtouch_portal_add(page, ",\"slot\":");
    xtouch_portal_addf(page, "%d", slot);
    xtouch_portal_add(page, "}");
}

// The list of the choices of one level, as the browser reads it.
//
// The list is written as it is made: the memory of the chip is small, and a
// list of fifty colours does not fit in a buffer of two kilobytes.
static void xtouch_ams_json_level_to(bool (*write)(void *context, const char *data, size_t length),
                                     void *context,
                                     int unit, int slot, int level, int kind, int profile)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    bool first = true;

    xtouch_portal_add(&page, "{\"level\":");
    xtouch_portal_add_json(&page, xtouch_ams_level_name(level));
    xtouch_portal_add(&page, ",\"unit\":");
    xtouch_portal_addf(&page, "%d", unit);
    xtouch_portal_add(&page, ",\"slot\":");
    xtouch_portal_addf(&page, "%d", slot);
    xtouch_portal_add(&page, ",\"choices\":[");

    if (level == XTOUCH_AMS_LEVEL_SLOTS)
    {
        // The slots of every unit, and the external spool.
        int unitCount = xtouch_ams_unit_count();

        for (int u = 0; u < unitCount; u++)
        {
            for (int s = 0; s < XTOUCH_AMS_MAX_TRAYS; s++)
            {
                const XTouchAmsTray *tray = xtouch_ams_tray(u, s);

                char slotName[48];
                xtouch_ams_slot_name(u, s, slotName, sizeof(slotName));

                char content[192];
                xtouch_ams_slot_content(tray, content, sizeof(content));

                char swatch[16];
                xtouch_ams_colour(tray != NULL ? tray->tray_color : "", swatch, sizeof(swatch));

                xtouch_ams_json_sep(&page, &first);
                xtouch_ams_json_slot(&page, u, s, slotName, content, swatch);
            }
        }

        {
            const XTouchAmsTray *tray = xtouch_ams_tray(XTOUCH_AMS_EXTERNAL_UNIT, 0);

            char content[192];
            xtouch_ams_slot_content(tray, content, sizeof(content));

            char swatch[16];
            xtouch_ams_colour(tray != NULL ? tray->tray_color : "", swatch, sizeof(swatch));

            xtouch_ams_json_sep(&page, &first);
            xtouch_ams_json_slot(&page, XTOUCH_AMS_EXTERNAL_UNIT, 0,
                                 "The external spool", content, swatch);
        }
    }
    else if (level == XTOUCH_AMS_LEVEL_KIND)
    {
        // The kinds of material. The spools of the user come first: they
        // are the spools that are on the shelf.
        if (xtouch_materials_count() > 0)
        {
            xtouch_ams_json_sep(&page, &first);
            xtouch_ams_json_choice(&page, "-1", "My spools", NULL, NULL, "own", "own", -1);
        }

        for (int i = 0; i < xtouch_catalogue_type_count(); i++)
        {
            char value[16];
            snprintf(value, sizeof(value), "%d", i);

            char signal[32];
            snprintf(signal, sizeof(signal), "%d profiles", xtouch_catalogue_type_profile_count(i));

            xtouch_ams_json_sep(&page, &first);
            xtouch_ams_json_choice(&page, value, xtouch_catalogue_type_name(i), signal,
                                    NULL, "catalogue", "kind", -1);
        }
    }
    else if (level == XTOUCH_AMS_LEVEL_PROFILE)
    {
        // The profiles of the kind of material.
        int count = xtouch_catalogue_type_profile_count(kind);

        for (int i = 0; i < count; i++)
        {
            int index = xtouch_catalogue_type_profile(kind, i);

            if (index < 0)
            {
                continue;
            }

            char value[16];
            snprintf(value, sizeof(value), "%d", index);

            char signal[32];
            snprintf(signal, sizeof(signal), "%d colours", xtouch_catalogue_profile_size(index));

            // The profile carries the kind it belongs to, so the browser can
            // ask for the colours of it without keeping a list of its own.
            xtouch_ams_json_sep(&page, &first);
            xtouch_ams_json_choice(&page, value, xtouch_catalogue_profile_name(index), signal,
                                    NULL, "catalogue", "profile", kind);
        }
    }
    else if (level == XTOUCH_AMS_LEVEL_OWN)
    {
        // The spools of the user.
        int count = xtouch_materials_count();

        for (int i = 0; i < count; i++)
        {
            const XTouchMaterial *material = xtouch_materials_get(i);

            if (material == NULL)
            {
                continue;
            }

            char value[16];
            snprintf(value, sizeof(value), "%d", i);

            char swatch[16];
            xtouch_ams_colour(material->color, swatch, sizeof(swatch));

            xtouch_ams_json_sep(&page, &first);
            xtouch_ams_json_choice(&page, value, material->name, NULL, swatch,
                                    "store", "filament", -1);
        }
    }
    else
    {
        // The colours of the profile.
        int firstColour = xtouch_catalogue_profile_first(profile);
        int size = xtouch_catalogue_profile_size(profile);

        for (int i = 0; i < size; i++)
        {
            int index = firstColour + i;

            XTouchMaterial material;

            if (!xtouch_catalogue_get(index, &material))
            {
                continue;
            }

            char value[16];
            snprintf(value, sizeof(value), "%d", index);

            char swatch[16];
            xtouch_ams_colour(material.color, swatch, sizeof(swatch));

            xtouch_ams_json_sep(&page, &first);
            xtouch_ams_json_choice(&page, value, xtouch_catalogue_colour_name(index), NULL,
                                    swatch, "catalogue", "filament", -1);
        }
    }

    xtouch_portal_add(&page, "]}");
}

// The answer of the device when a filament was chosen, as the browser reads
// it.
//
// There are three answers, and the browser says which one is true:
//
// - the command went to the printer (taken and sent);
// - the command is kept for the printer (taken, but the printer could not
//   take it while the page is open): it goes out when the printer is reached
//   again;
// - the device did not take the command (not taken).
static void xtouch_ams_json_done_to(bool (*write)(void *context, const char *data, size_t length),
                                     void *context, bool taken, bool sent, const char *name)
{
    XTouchPortalPage page;
    xtouch_portal_begin_to(&page, write, context);

    bool kept = taken && !sent;

    xtouch_portal_add(&page, "{\"ok\":");
    xtouch_portal_add(&page, sent ? "true" : "false");
    xtouch_portal_add(&page, ",\"kept\":");
    xtouch_portal_add(&page, kept ? "true" : "false");
    xtouch_portal_add(&page, ",\"name\":");
    xtouch_portal_add_json(&page, name != NULL ? name : "");
    xtouch_portal_add(&page, ",\"error\":");
    xtouch_portal_add_json(&page, sent ? ""
                                       : (kept ? "The command is kept for the printer."
                                               : "The filament was not written."));
    xtouch_portal_add(&page, "}");
}

#endif
