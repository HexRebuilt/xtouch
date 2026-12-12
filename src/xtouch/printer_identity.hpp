#ifndef _XLCD_PRINTER_IDENTITY
#define _XLCD_PRINTER_IDENTITY

// Who is the printer at an address.
//
// The device is set up with three things that belong to the same printer: the
// address of it, the serial of it, and the code of it. When one of them
// belongs to another printer, the broker of the printer says no ("identifier
// rejected"), and the device says that the printer is not there. The user is
// left with a printer that answers and a device that does not, and with
// nothing that says why.
//
// The instance of BambuBuddy knows the printers of the account: the real ones
// and the virtual ones that front them for the slicer. A virtual printer of
// BambuBuddy has a serial of its own, and it lives at an address of its own:
// the device that is set up with the address of the virtual printer and the
// serial of the real printer is set up with two printers at once.
//
// The device can therefore say what the printer at an address really is, and
// the page of the setup says it in words.
//
// The part here is free of Arduino, so the native test can check it on the
// host (test/native/printer_identity_test.cpp).

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

// What the instance of BambuBuddy knows about a printer of the account.
//
// The room of the list is small on purpose: the list is in the memory that is
// always there, and that memory has no room to spare. The serial of a printer
// of Bambu is fifteen characters long, and the address of a printer in the
// network of the user is fifteen characters long as well.
struct XTouchPrinterOfInstance
{
    // The serial of the printer.
    char serial[24];

    // The address of the printer in the network of the user.
    char address[32];

    // True when the printer is the virtual one that BambuBuddy runs for the
    // slicer, and false when it is a printer of the user.
    bool virtualPrinter;
};

// The number of printers that the device can hold in its list.
//
// The account of the user has a few printers, and the list is made for the
// moment of the question and given back.
#define XTOUCH_PRINTERS_MAX 6

// What the device knows about the printer it is set up for.
enum XTouchPrinterVerdict
{
    // The instance of BambuBuddy does not know a printer at that address.
    //
    // The device cannot say anything about the printer then: the printer may
    // be a printer that is not in the account of the user, or the address may
    // be wrong.
    XTOUCH_PRINTER_NOT_KNOWN = 0,

    // The serial of the device is the serial of the printer at that address.
    XTOUCH_PRINTER_MATCH = 1,

    // The instance knows a printer at that address, and it is another printer
    // than the one the device is set up for.
    XTOUCH_PRINTER_OTHER = 2,
};

// The printer of the instance at an address.
//
// Returns NULL when the instance does not know a printer at that address.
static inline const XTouchPrinterOfInstance *xtouch_printer_at_address(
    const char *address, const XTouchPrinterOfInstance *printers, int count)
{
    if (address == NULL || address[0] == '\0' || printers == NULL)
    {
        return NULL;
    }

    for (int i = 0; i < count; i++)
    {
        if (strcmp(printers[i].address, address) == 0)
        {
            return &printers[i];
        }
    }

    return NULL;
}

// The printer of the instance with a serial.
//
// Returns NULL when the instance does not know a printer with that serial.
static inline const XTouchPrinterOfInstance *xtouch_printer_with_serial(
    const char *serial, const XTouchPrinterOfInstance *printers, int count)
{
    if (serial == NULL || serial[0] == '\0' || printers == NULL)
    {
        return NULL;
    }

    for (int i = 0; i < count; i++)
    {
        if (strcmp(printers[i].serial, serial) == 0)
        {
            return &printers[i];
        }
    }

    return NULL;
}

// The verdict of the device about the printer it is set up for.
//
// The address and the serial must belong to the same printer: the broker of
// a printer of Bambu refuses the client that carries the serial of another
// printer, and the device has nothing to say about it.
static inline int xtouch_printer_verdict(const char *address, const char *serial,
                                         const XTouchPrinterOfInstance *printers, int count)
{
    const XTouchPrinterOfInstance *atAddress = xtouch_printer_at_address(address, printers, count);

    if (atAddress == NULL)
    {
        return XTOUCH_PRINTER_NOT_KNOWN;
    }

    if (serial != NULL && serial[0] != '\0' && strcmp(atAddress->serial, serial) == 0)
    {
        return XTOUCH_PRINTER_MATCH;
    }

    return XTOUCH_PRINTER_OTHER;
}

// The words of the verdict.
//
// The words are what the user reads in the page of the setup, so they say
// what to do and not only what is wrong.
static inline void xtouch_printer_words(int verdict, const char *address, const char *serial,
                                        const XTouchPrinterOfInstance *printers, int count,
                                        char *out, size_t outLen)
{
    if (out == NULL || outLen == 0)
    {
        return;
    }

    out[0] = '\0';

    const XTouchPrinterOfInstance *atAddress = xtouch_printer_at_address(address, printers, count);

    if (verdict == XTOUCH_PRINTER_NOT_KNOWN || atAddress == NULL)
    {
        snprintf(out, outLen,
                 "The instance of BambuBuddy does not know a printer at %s.",
                 address != NULL ? address : "?");
        return;
    }

    if (verdict == XTOUCH_PRINTER_MATCH)
    {
        snprintf(out, outLen,
                 "The printer at %s is %s: the serial of the device is the serial of that printer.",
                 address != NULL ? address : "?", atAddress->serial);
        return;
    }

    // The printer at the address is another printer than the one of the
    // device.
    //
    // The words say which printer is where, because the user has to choose:
    // the address of the real printer with its own serial, or the address of
    // the virtual printer with the serial of the virtual printer and the code
    // of the virtual printer.
    snprintf(out, outLen,
             "The printer at %s is %s%s, but the device is set up for %s. "
             "The serial and the code belong to the same printer.",
             address != NULL ? address : "?",
             atAddress->virtualPrinter ? "the virtual printer " : "",
             atAddress->serial,
             serial != NULL && serial[0] != '\0' ? serial : "another printer");
}

#endif
