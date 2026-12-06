// Native test for the page of the portal that holds the filament.
//
// The page walks the same way the device does: the kind of the material,
// then the profile of it, then the colour of it. Every page has to fit in
// the buffer of the device and every choice has to be a list of marks.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include "xtouch/provision_ams.hpp"

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition)
    {
        failures++;
        printf("  FAIL  %s\n", what);
    }
}

// The state of the device the page reads: one unit of AMS with four slots
// and an external spool.
static void a_printer_with_a_spool(void)
{
    memset(&bambuStatus, 0, sizeof(bambuStatus));

    bambuStatus.ams_unit_count = 1;

    XTouchAmsUnit *unit = &bambuStatus.ams_units[0];
    unit->id = 0;
    unit->exist = true;
    unit->humidity = 42;
    unit->temp = 23.0f;

    unit->trays[0].exist = true;
    unit->trays[0].remain = 80;
    strcpy(unit->trays[0].tray_type, "PLA");
    strcpy(unit->trays[0].tray_color, "0000FFFF");

    unit->trays[1].exist = true;
    strcpy(unit->trays[1].tray_type, "PETG");
    strcpy(unit->trays[1].tray_color, "00FF00FF");

    bambuStatus.vt_tray_count = 1;
    bambuStatus.vt_tray[0].exist = true;
    strcpy(bambuStatus.vt_tray[0].tray_type, "ABS");
    strcpy(bambuStatus.vt_tray[0].tray_color, "FF0000FF");
}

// The list of the slots of the printer.
static void test_the_slots(void)
{
    char page[18 * 1024];

    a_printer_with_a_spool();

    size_t written = xtouch_ams_page_slots(page, sizeof(page));
    check(written > 0, "the page of the slots is built");
    if (written == 0)
    {
        return;
    }

    check(strstr(page, "AMS 1, slot 1") != NULL, "the slots of the unit are on the page");
    check(strstr(page, "AMS 1, slot 4") != NULL, "every slot of the unit is on the page");
    check(strstr(page, "The external spool") != NULL, "the external spool is on the page");
    check(strstr(page, "PLA") != NULL, "the filament of the slot is on the page");
    check(strstr(page, "empty") != NULL, "an empty slot says so");

    // Every slot has a link that opens the choice of that slot.
    check(strstr(page, "href=\"/ams?unit=0&slot=0\"") != NULL, "the first slot has a link");
    check(strstr(page, "href=\"/ams?unit=-1&slot=0\"") != NULL, "the external spool has a link");

    // The colours are squares of their own.
    check(strstr(page, "class=\"swatch\"") != NULL, "the colours are shown");

    // The square of the colour keeps the size it has.
    //
    // The rule of the text of a choice would otherwise pull the square over
    // the whole line, and a white filament would be a white bar on a white
    // card: the user would not see that there is a filament there at all.
    check(strstr(page, ".choice .swatch") != NULL,
          "the square of the colour does not grow over the line");
    check(strstr(page, "flex:0 0 auto") != NULL,
          "the square of the colour keeps its own size");

    // The name of the colour is with the square: a number of colours says
    // nothing to the user.
    check(strstr(page, "Blue PLA") != NULL, "the slot says the colour of the filament");
    check(strstr(page, "Green PETG") != NULL, "the slot says the colour of the filament");
    check(strstr(page, "Red ABS") != NULL, "the external spool says the colour of the filament");

    // The page has to fit in the buffer of the device.
    check(written < sizeof(page), "the page of the slots fits in its buffer");
}

// The kinds of material: the first step of the choice.
static void test_the_kinds_of_material(void)
{
    char page[18 * 1024];

    a_printer_with_a_spool();

    size_t written = xtouch_ams_page_picker(page, sizeof(page), 0, 0,
                                             XTOUCH_AMS_STEP_KIND, 0, 0);
    check(written > 0, "the page of the kinds of material is built");
    if (written == 0)
    {
        return;
    }

    check(strstr(page, "The kind of material") != NULL, "the page says what it asks for");
    check(strstr(page, "name=\"kind\"") != NULL, "the kinds are a list of marks");
    check(strstr(page, "PLA") != NULL, "PLA is a kind of material");
    check(strstr(page, "PETG") != NULL, "PETG is a kind of material");
    check(strstr(page, "ABS") != NULL, "ABS is a kind of material");
    check(strstr(page, "action=\"/ams\"") != NULL, "the choice goes to the portal");

    // The spools of the user come first.
    check(strstr(page, "My spools") == NULL, "there are no spools of the user yet");

    // Every kind of the catalogue is offered.
    int kinds = 0;
    const char *at = page;
    while ((at = strstr(at, "name=\"kind\"")) != NULL)
    {
        kinds++;
        at++;
    }
    check(kinds == xtouch_catalogue_type_count(), "every kind of material is offered");

    check(written < sizeof(page), "the page of the kinds fits in its buffer");
}

// The profiles of a kind of material: the second step.
static void test_the_profiles(void)
{
    char page[18 * 1024];

    a_printer_with_a_spool();

    // The kind of PLA, the way the catalogue counts them.
    int kind = -1;
    for (int i = 0; i < xtouch_catalogue_type_count(); i++)
    {
        if (strcmp(xtouch_catalogue_type_name(i), "PLA") == 0)
        {
            kind = i;
            break;
        }
    }

    check(kind >= 0, "the catalogue has the kind PLA");
    if (kind < 0)
    {
        return;
    }

    size_t written = xtouch_ams_page_picker(page, sizeof(page), 0, 0,
                                             XTOUCH_AMS_STEP_PROFILE, kind, 0);
    check(written > 0, "the page of the profiles is built");
    if (written == 0)
    {
        return;
    }

    check(strstr(page, "The profile of the material") != NULL, "the page says what it asks for");
    check(strstr(page, "name=\"profile\"") != NULL, "the profiles are a list of marks");
    check(strstr(page, "colours") != NULL, "the page says how many colours a profile has");

    // The kind of the material is carried along.
    check(strstr(page, "name=\"kind\"") != NULL, "the kind of material is carried along");
    check(strstr(page, "name=\"unit\" value=\"0\"") != NULL, "the unit of the slot is carried along");
    check(strstr(page, "name=\"slot\" value=\"0\"") != NULL, "the slot is carried along");

    check(written < sizeof(page), "the page of the profiles fits in its buffer");
}

// The colours of a profile: the last step.
static void test_the_colours(void)
{
    char page[18 * 1024];

    a_printer_with_a_spool();

    // The first profile of the catalogue.
    int profile = xtouch_catalogue_type_profile(0, 0);
    check(profile >= 0, "the catalogue has a profile");

    size_t written = xtouch_ams_page_picker(page, sizeof(page), 0, 0,
                                             XTOUCH_AMS_STEP_COLOUR, 0, profile);
    check(written > 0, "the page of the colours is built");
    if (written == 0)
    {
        return;
    }

    check(strstr(page, "The colour of the material") != NULL, "the page says what it asks for");
    check(strstr(page, "name=\"filament\"") != NULL, "the colours are a list of marks");
    check(strstr(page, "class=\"swatch\"") != NULL, "the colours are shown as squares");
    check(strstr(page, "Put it in the slot") != NULL, "the page says what the choice does");

    // Every colour of the profile is offered.
    int colours = 0;
    const char *at = page;
    while ((at = strstr(at, "name=\"filament\"")) != NULL)
    {
        colours++;
        at++;
    }
    check(colours == xtouch_catalogue_profile_size(profile), "every colour of the profile is offered");

    check(written < sizeof(page), "the page of the colours fits in its buffer");
}

// The biggest page: the kind of material with the most profiles, and the
// profile with the most colours.
static void test_the_biggest_page(void)
{
    char page[18 * 1024];

    a_printer_with_a_spool();

    int biggestKind = 0;
    int biggestCount = 0;

    for (int i = 0; i < xtouch_catalogue_type_count(); i++)
    {
        int count = xtouch_catalogue_type_profile_count(i);
        if (count > biggestCount)
        {
            biggestCount = count;
            biggestKind = i;
        }
    }

    size_t written = xtouch_ams_page_picker(page, sizeof(page), 0, 0,
                                             XTOUCH_AMS_STEP_PROFILE, biggestKind, 0);
    check(written > 0, "the biggest page of the profiles is built");

    // The profile with the most colours.
    int biggestProfile = 0;
    int mostColours = 0;

    for (int i = 0; i < xtouch_catalogue_profile_count(); i++)
    {
        int count = xtouch_catalogue_profile_size(i);
        if (count > mostColours)
        {
            mostColours = count;
            biggestProfile = i;
        }
    }

    size_t colours = xtouch_ams_page_picker(page, sizeof(page), 0, 0,
                                             XTOUCH_AMS_STEP_COLOUR, 0, biggestProfile);
    check(colours > 0, "the biggest page of the colours is built");

    printf("  the biggest page is %d bytes of the %d bytes of the buffer\n",
           (int)(written > colours ? written : colours), (int)sizeof(page));

    check(written < sizeof(page) - 512, "the biggest page of the profiles has room to grow");
    check(colours < sizeof(page) - 512, "the biggest page of the colours has room to grow");
}

// A printer that says nothing: the page still has to be there.
static void test_without_a_printer(void)
{
    char page[18 * 1024];

    memset(&bambuStatus, 0, sizeof(bambuStatus));
    xTouchConfig.xTouchAmsUnits = 0;

    size_t written = xtouch_ams_page_slots(page, sizeof(page));
    check(written > 0, "the page of the slots is built without a printer");
    check(strstr(page, "AMS 1, slot 1") != NULL, "one unit is assumed when nothing was seen");
    check(strstr(page, "The external spool") != NULL, "the external spool is always there");
}

// The spools of the user are the first choice of the kind of material.
static void test_the_spools_of_the_user(void)
{
    char page[18 * 1024];

    a_printer_with_a_spool();

    xtouch_materials_init();
    xtouch_materials_add("GFLR1", "PLA SILK", "Bambu PLA Silk Galaxy Black",
                         "000000FF", 190, 230, 2, XTOUCH_MATERIAL_SOURCE_REMOTE);

    size_t written = xtouch_ams_page_picker(page, sizeof(page), 0, 0,
                                             XTOUCH_AMS_STEP_KIND, 0, 0);
    check(written > 0, "the page of the kinds of material is built");
    check(strstr(page, "My spools") != NULL, "the spools of the user are the first choice");

    xtouch_materials_init();
}

// The pages that are written as they are made.
//
// The page of the filaments carries the style of the portal, and that does
// not fit in the small buffer of a page that is built in one piece. These two
// pages are therefore written to the browser as they are made, and the test
// holds them in a sink the same way the browser does.
struct Sink
{
    char *out;
    size_t size;
    size_t used;
};

static bool sink_write(void *context, const char *data, size_t length)
{
    Sink *sink = (Sink *)context;

    if (sink == NULL || data == NULL)
    {
        return false;
    }

    if (sink->used + length >= sink->size)
    {
        return false;
    }

    memcpy(sink->out + sink->used, data, length);
    sink->used += length;
    sink->out[sink->used] = '\0';

    return true;
}

static void test_the_pages_that_are_written_as_they_are_made(void)
{
    char page[18 * 1024];
    Sink sink;

    memset(&sink, 0, sizeof(sink));
    sink.out = page;
    sink.size = sizeof(page);

    check(xtouch_ams_page_done_to(sink_write, &sink, "Bambu PLA Basic White"),
          "the page that says the filament is in the slot is written");
    check(strstr(page, "The filament is in the slot") != NULL, "the page says what happened");
    check(strstr(page, "Bambu PLA Basic White") != NULL, "the page says which filament it was");
    check(strstr(page, "</html>") != NULL, "the page is whole");

    // The page in one piece does not fit in the small buffer of the device:
    // that is why it is written as it is made.
    char small[2048];
    size_t written = xtouch_ams_page_done(small, sizeof(small), "Bambu PLA Basic White");
    check(written == 0, "the page does not fit in the small buffer of the device");
    check(small[0] == '\0', "the small buffer is left empty when the page does not fit");

    memset(&sink, 0, sizeof(sink));
    sink.out = page;
    sink.size = sizeof(page);

    check(xtouch_ams_page_error_to(sink_write, &sink, "That slot does not exist."),
          "the page that says something went wrong is written");
    check(strstr(page, "Not saved") != NULL, "the page says what went wrong");
    check(strstr(page, "That slot does not exist.") != NULL, "the page says what the mistake was");
}

int main(void)
{
    printf("provision ams page\n");

    test_the_slots();
    test_the_kinds_of_material();
    test_the_profiles();
    test_the_colours();
    test_the_biggest_page();
    test_without_a_printer();
    test_the_spools_of_the_user();
    test_the_pages_that_are_written_as_they_are_made();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
