// Who is the printer at an address.
//
// The device is set up with three things that belong to the same printer: the
// address of it, the serial of it, and the code of it. When one of them
// belongs to another printer, the broker of the printer says no and the device
// says that the printer is not there.
//
// The instance of BambuBuddy knows the printers of the account: the real ones
// and the virtual ones that front them for the slicer. The device says what
// the printer at an address really is, so that the user is not left with a
// printer that answers and a device that does not.

#include <cstdio>
#include <cstring>

#include "xtouch/printer_identity.hpp"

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

// The printers of the account of the user: the real one and the virtual one
// that BambuBuddy runs for the slicer.
static void make_list(XTouchPrinterOfInstance *printers, int *count)
{
    strcpy(printers[0].serial, "01P00A380200138");
    strcpy(printers[0].address, "192.168.0.75");
    printers[0].virtualPrinter = false;

    strcpy(printers[1].serial, "01P00A391800001");
    strcpy(printers[1].address, "192.168.0.205");
    printers[1].virtualPrinter = true;

    *count = 2;
}

static void test_the_list(void)
{
    XTouchPrinterOfInstance printers[XTOUCH_PRINTERS_MAX];
    int count = 0;

    make_list(printers, &count);

    const XTouchPrinterOfInstance *real = xtouch_printer_at_address("192.168.0.75", printers, count);
    check(real != NULL, "the real printer is found at its address");
    check(real != NULL && strcmp(real->serial, "01P00A380200138") == 0,
          "the real printer carries its own serial");
    check(real != NULL && !real->virtualPrinter, "the real printer is not a virtual one");

    const XTouchPrinterOfInstance *virtualPrinter =
        xtouch_printer_at_address("192.168.0.205", printers, count);
    check(virtualPrinter != NULL, "the virtual printer is found at its address");
    check(virtualPrinter != NULL && strcmp(virtualPrinter->serial, "01P00A391800001") == 0,
          "the virtual printer carries its own serial");
    check(virtualPrinter != NULL && virtualPrinter->virtualPrinter,
          "the virtual printer is a virtual one");

    check(xtouch_printer_at_address("192.168.0.99", printers, count) == NULL,
          "an address that the instance does not know has no printer");

    const XTouchPrinterOfInstance *withSerial =
        xtouch_printer_with_serial("01P00A391800001", printers, count);
    check(withSerial != NULL && strcmp(withSerial->address, "192.168.0.205") == 0,
          "the virtual printer is found by its serial");
}

static void test_the_verdict(void)
{
    XTouchPrinterOfInstance printers[XTOUCH_PRINTERS_MAX];
    int count = 0;

    make_list(printers, &count);

    check(xtouch_printer_verdict("192.168.0.75", "01P00A380200138", printers, count) ==
              XTOUCH_PRINTER_MATCH,
          "the real printer with its own serial is a match");
    check(xtouch_printer_verdict("192.168.0.205", "01P00A391800001", printers, count) ==
              XTOUCH_PRINTER_MATCH,
          "the virtual printer with its own serial is a match");
    check(xtouch_printer_verdict("192.168.0.205", "01P00A380200138", printers, count) ==
              XTOUCH_PRINTER_OTHER,
          "the virtual printer with the serial of the real printer is another printer");
    check(xtouch_printer_verdict("192.168.0.75", "01P00A391800001", printers, count) ==
              XTOUCH_PRINTER_OTHER,
          "the real printer with the serial of the virtual printer is another printer");
    check(xtouch_printer_verdict("192.168.0.99", "01P00A380200138", printers, count) ==
              XTOUCH_PRINTER_NOT_KNOWN,
          "an address that the instance does not know says nothing");
}

static void test_the_words(void)
{
    XTouchPrinterOfInstance printers[XTOUCH_PRINTERS_MAX];
    int count = 0;
    char words[256];

    make_list(printers, &count);

    // The printer at the address is the one of the device.
    xtouch_printer_words(XTOUCH_PRINTER_MATCH, "192.168.0.75", "01P00A380200138",
                         printers, count, words, sizeof(words));
    check(strstr(words, "192.168.0.75") != NULL, "the words say the address of the printer");
    check(strstr(words, "01P00A380200138") != NULL, "the words say the serial of the printer");

    // The printer at the address is another printer.
    xtouch_printer_words(XTOUCH_PRINTER_OTHER, "192.168.0.205", "01P00A380200138",
                         printers, count, words, sizeof(words));
    check(strstr(words, "01P00A391800001") != NULL,
          "the words say the serial of the printer that is really there");
    check(strstr(words, "01P00A380200138") != NULL,
          "the words say the serial of the printer of the device");
    check(strstr(words, "virtual printer") != NULL,
          "the words say that the printer at the address is a virtual one");
    check(strstr(words, "same printer") != NULL,
          "the words say what has to be the same");

    // The instance does not know the address.
    xtouch_printer_words(XTOUCH_PRINTER_NOT_KNOWN, "192.168.0.99", "01P00A380200138",
                         printers, count, words, sizeof(words));
    check(strstr(words, "does not know") != NULL,
          "the words say that the instance does not know the address");
}

int main(void)
{
    printf("who is the printer at an address\n");

    test_the_list();
    test_the_verdict();
    test_the_words();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
