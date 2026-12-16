// The list of the printers of the account of BambuBuddy.
//
// The answer of the instance carries every field of every printer of the
// account, and the room of the chip does not hold it as it is. The filter
// keeps the fields the device does not read out of the reader, and the
// reader is what the device finds the printer of the user in.
//
// The test reads the answer of the instance - the one that was really
// answered, with its thirty fields and more - through the filter, and says:
// the answer is read, the number and the serial of the printer are there,
// the other fields are gone, and the rooms are big enough for an account
// with eight printers.

#include <ArduinoJson.h>

#include <stdio.h>
#include <string.h>

#include "../../src/xtouch/printers_list.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool condition, const char *what)
{
    checks++;

    if (!condition)
    {
        failures++;
        printf("  FAILED: %s\n", what);
    }
}

// The answer of the instance for an account with one printer.
//
// It is the answer that the instance gave, field for field.
static const char *theAnswer =
    "[{\"auto_archive\":true,\"camera_light_auto\":false,\"camera_rotation\":0,"
    "\"created_at\":\"2026-06-07T16:31:34\",\"dispatch_priority\":null,"
    "\"external_camera_enabled\":true,\"external_camera_snapshot_url\":null,"
    "\"external_camera_type\":null,\"external_camera_url\":null,\"id\":1,"
    "\"ip_address\":\"192.168.0.75\",\"is_active\":true,\"location\":\"Box\","
    "\"model\":\"P1S\",\"name\":\"Hex P1S\",\"nozzle_count\":1,"
    "\"plate_capacity\":null,\"plate_changer_show_count\":true,"
    "\"plate_detection_enabled\":false,\"plate_detection_roi\":null,"
    "\"plates_remaining\":null,\"print_hours_offset\":0.0,"
    "\"require_plate_clear\":null,\"serial_number\":\"01P00A380200138\","
    "\"supports_nozzle_flow_type\":true,\"updated_at\":\"2026-12-11T15:41:25\","
    "\"wear_cost_per_hour\":null,\"wled_config\":null}]";

// The answer of an account with eight printers.
static const char *theAnswerOfEight =
    "[{\"id\":1,\"serial_number\":\"01P00A380200138\",\"name\":\"one\",\"ip_address\":\"192.168.0.75\"},"
    "{\"id\":2,\"serial_number\":\"01P00A380200139\",\"name\":\"two\",\"ip_address\":\"192.168.0.76\"},"
    "{\"id\":3,\"serial_number\":\"01P00A380200140\",\"name\":\"three\",\"ip_address\":\"192.168.0.77\"},"
    "{\"id\":4,\"serial_number\":\"01P00A380200141\",\"name\":\"four\",\"ip_address\":\"192.168.0.78\"},"
    "{\"id\":5,\"serial_number\":\"01P00A380200142\",\"name\":\"five\",\"ip_address\":\"192.168.0.79\"},"
    "{\"id\":6,\"serial_number\":\"01P00A380200143\",\"name\":\"six\",\"ip_address\":\"192.168.0.80\"},"
    "{\"id\":7,\"serial_number\":\"01P00A380200144\",\"name\":\"seven\",\"ip_address\":\"192.168.0.81\"},"
    "{\"id\":8,\"serial_number\":\"01P00A380200145\",\"name\":\"eight\",\"ip_address\":\"192.168.0.82\"}]";

static void test_the_filter_fits(void)
{
    printf("the filter of the list of the printers\n");

    StaticJsonDocument<XTOUCH_PRINTERS_FILTER_ROOM> filter;

    check(!xtouch_printers_fill_filter(filter), "the filter of the list fits in its room");
    check(!filter.overflowed(), "the filter of the list does not overflow");

    printf("  the filter of the list takes %u bytes of its %d\n",
           (unsigned)filter.memoryUsage(), XTOUCH_PRINTERS_FILTER_ROOM);
}

static void test_the_answer_through_the_filter(void)
{
    printf("the answer of the instance through the filter\n");

    StaticJsonDocument<XTOUCH_PRINTERS_FILTER_ROOM> filter;
    StaticJsonDocument<XTOUCH_PRINTERS_LIST_ROOM> reader;

    XtouchPrinterEntry list[XTOUCH_PRINTERS_LIST_MAX];

    int count = xtouch_printers_read(reader, filter, theAnswer, strlen(theAnswer),
                                      list, XTOUCH_PRINTERS_LIST_MAX);

    check(count == 1, "the answer of the instance is read through the filter");
    check(!reader.overflowed(), "the reader of the list does not overflow");

    if (count != 1)
    {
        printf("  the answer was not read\n");
        return;
    }

    check(list[0].id == 1, "the number of the printer is there");
    check(strcmp(list[0].serial, "01P00A380200138") == 0, "the serial of the printer is there");

    // The fields the device does not read are gone: the room of the reader
    // is what the filter is for.
    check(!reader[0].containsKey("ip_address"), "the address of the printer is not in the reader");
    check(!reader[0].containsKey("name"), "the name of the printer is not in the reader");
    check(!reader[0].containsKey("wled_config"), "the light of the printer is not in the reader");

    printf("  the reader takes %u bytes of its %d for an answer of %u bytes\n",
           (unsigned)reader.memoryUsage(), XTOUCH_PRINTERS_LIST_ROOM,
           (unsigned)strlen(theAnswer));
}

static void test_an_account_with_eight_printers(void)
{
    printf("an account with eight printers\n");

    StaticJsonDocument<XTOUCH_PRINTERS_FILTER_ROOM> filter;
    StaticJsonDocument<XTOUCH_PRINTERS_LIST_ROOM> reader;

    XtouchPrinterEntry list[XTOUCH_PRINTERS_LIST_MAX];

    int count = xtouch_printers_read(reader, filter, theAnswerOfEight,
                                      strlen(theAnswerOfEight), list,
                                      XTOUCH_PRINTERS_LIST_MAX);

    check(count == 8, "the eight printers of the account are read");
    check(!reader.overflowed(), "the reader holds eight printers without overflow");

    if (count != 8)
    {
        printf("  the answer was not read\n");
        return;
    }

    check(list[7].id == 8, "the number of the eighth printer is there");
    check(strcmp(list[7].serial, "01P00A380200145") == 0,
          "the serial of the eighth printer is there");

    printf("  the reader takes %u bytes of its %d for eight printers\n",
           (unsigned)reader.memoryUsage(), XTOUCH_PRINTERS_LIST_ROOM);
}

static void test_the_printer_of_the_device(void)
{
    printf("the printer of the device in the list\n");

    StaticJsonDocument<XTOUCH_PRINTERS_FILTER_ROOM> filter;
    StaticJsonDocument<XTOUCH_PRINTERS_LIST_ROOM> reader;

    XtouchPrinterEntry list[XTOUCH_PRINTERS_LIST_MAX];

    int count = xtouch_printers_read(reader, filter, theAnswerOfEight,
                                      strlen(theAnswerOfEight), list,
                                      XTOUCH_PRINTERS_LIST_MAX);

    if (count != 8)
    {
        check(false, "the list of the printers is read");
        return;
    }

    // The printer of the device is the one whose serial is the serial the
    // device was set up with.
    int place = xtouch_printers_find(list, count, "01P00A380200144");

    check(place == 6, "the printer of the device is found in the list");
    check(place >= 0 && list[place].id == 7, "the number of the printer of the device is right");

    // A serial that the account does not hold: the printer of the device is
    // not in the account, and the status of another printer is not the
    // status of the device.
    place = xtouch_printers_find(list, count, "01P00A999999999");

    check(place == -1, "a serial that is not in the list finds no printer");

    // The device does not know a serial.
    place = xtouch_printers_find(list, count, "");

    check(place == 0, "a device without a serial takes the first printer");

    // The list is empty.
    check(xtouch_printers_find(list, 0, "01P00A380200138") == -1,
          "an empty list holds no printer of the device");
}

static void test_answers_that_are_not_a_list(void)
{
    printf("answers that are not a list of printers\n");

    StaticJsonDocument<XTOUCH_PRINTERS_FILTER_ROOM> filter;
    StaticJsonDocument<XTOUCH_PRINTERS_LIST_ROOM> reader;

    XtouchPrinterEntry list[XTOUCH_PRINTERS_LIST_MAX];

    // An empty list is a list with no printer: it is read, and it holds
    // nothing.
    int count = xtouch_printers_read(reader, filter, "[]", 2, list,
                                      XTOUCH_PRINTERS_LIST_MAX);

    check(count == 0, "an empty list is read as a list with no printer");
    check(xtouch_printers_find(list, count, "") == -1,
          "an empty list holds no printer of the device");

    // An answer that is not JSON at all.
    count = xtouch_printers_read(reader, filter, "not json", 8, list,
                                  XTOUCH_PRINTERS_LIST_MAX);

    check(count == -1, "an answer that is not JSON is refused");

    // An answer that is JSON but not a list.
    count = xtouch_printers_read(reader, filter, "{\"id\":1}", 9, list,
                                  XTOUCH_PRINTERS_LIST_MAX);

    check(count == -1, "an answer that is not a list is refused");
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    test_the_filter_fits();
    test_the_answer_through_the_filter();
    test_an_account_with_eight_printers();
    test_the_printer_of_the_device();
    test_answers_that_are_not_a_list();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
