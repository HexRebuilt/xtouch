#ifndef _XLCD_PRINTER_ID_H
#define _XLCD_PRINTER_ID_H

#include <stdbool.h>

// The number Bambuddy gives the printer of the user.
//
// Bambuddy names its printers with a number, and every path that belongs to
// one printer carries that number. The device knows the serial of the
// printer, so the number is looked up once and remembered.
//
// The lookup is here, in a place of its own, because two parts of the device
// need it: the status that comes from Bambuddy and the list of the objects
// of the plate. One lookup, one request.

#ifdef __cplusplus
extern "C" {
#endif

    // Looks the number of the printer of the user up.
    //
    // Returns true when the number is known. The number is written to the
    // place that is asked for.
    bool xtouch_printer_id(int *out);

    // Forgets the number of the printer.
    //
    // The number belongs to the printer of the user: when the printer
    // changes, the old number belongs to the old printer.
    void xtouch_printer_id_forget(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
