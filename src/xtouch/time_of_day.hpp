#ifndef _XLCD_TIME_OF_DAY_HPP
#define _XLCD_TIME_OF_DAY_HPP

// The arithmetic of the time of the day.
//
// The device has to know the time of the day: the library of the secure side
// refuses every certificate whose time of the day is in the future, and a
// chip whose clock says the first of January of 1970 refuses every
// certificate of the world - the certificate of the printer, the certificate
// of the instance of BambuBuddy, the certificate of the cloud. The device
// would then say that the certificate of the user is not good, when the
// certificate of the user is good and the clock of the chip is not.
//
// The time of the day comes from two places:
//
//   - the network, which has a server of the time of the day (SNTP);
//   - the answer of a server, which carries the time of the day in its
//     headers: "Date: Fri, 11 Dec 2026 16:56:45 GMT".
//
// The part here is the arithmetic of the dates, and nothing of the chip: the
// test of the host can therefore try every kind of date that a server may
// write.

#include <stdbool.h>
#include <stddef.h>

// The oldest date the device believes.
//
// Every certificate that the device meets was made after the first of January
// of 2024, and every certificate of the world that the device meets is good
// for years. A clock that says less than this is a clock that was never set.
#define XTOUCH_TIME_OLDEST 1704067200L

// A date of the calendar.
struct XTouchCivilTime
{
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;
};

// The number of days between the first of January of 1970 and the day of the
// date.
//
// The days are counted from the first of March of the year 0, and the year
// comes after the month: the months of February are shortened in the years
// that are not leap years, and the count of the days is then the same in
// every year.
long xtouch_time_days_from_civil(int year, int month, int day);

// The number of seconds between the first of January of 1970 and the moment
// of the date.
long xtouch_time_epoch(const XTouchCivilTime &civil);

// Reads a date of the headers of an answer.
//
// The date is like "Fri, 11 Dec 2026 16:56:45 GMT". The name of the day is
// not needed and is left alone. Returns false when the text does not hold a
// date that the device can believe.
bool xtouch_time_read_date(const char *text, XTouchCivilTime &out);

// Makes a date of the calendar from the numbers of a date.
//
// The numbers come from the certificate of a thing, which says the day it
// was made and the day it will not be good any more.
void xtouch_time_make_civil(int year, int month, int day, int hour, int minute,
                            int second, XTouchCivilTime &out);

// The number of the month, from its three letters.
//
// Returns zero when the three letters are not the name of a month.
int xtouch_time_month_of(const char *text);

#endif
