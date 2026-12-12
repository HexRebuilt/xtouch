#ifndef _XLCD_PRINTER_IDENTITY_H
#define _XLCD_PRINTER_IDENTITY_H

// The question that asks the instance of BambuBuddy who lives at an address.
//
// The words of the answer are what the page of the setup shows in the section
// of the printer: the user has to know that the address and the serial of the
// device do not belong to the same printer, and the instance of BambuBuddy is
// the one that knows.

#include <stddef.h>

#include "printer_identity.hpp"

// Asks the instance of BambuBuddy who lives at an address.
//
// The question is made with the key of the user, over a connection that is
// checked: the answer of the instance carries the printers of the account,
// and the address of the instance is the one that the user has given.
//
// The address of the instance is given here and not taken from the device:
// the test of a section is about what the user has written, and not about
// what the device has stored.
//
// The verdict is one of the XTouchPrinterVerdict, and the words say what the
// verdict means. Returns false when the instance did not answer or when the
// address of BambuBuddy is not known.
bool xtouch_printer_identity_ask(const char *bambuddyUrl, const char *address, const char *serial,
                                 int *verdict, char *words, size_t wordsLen);

#endif
