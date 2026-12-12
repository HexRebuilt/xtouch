// The arithmetic of the time of the day.
//
// The story of the time of the day of the device is in time_of_day.hpp.

#include "time_of_day.hpp"

#include <string.h>

// The number of the month, from its three letters.
//
// The months are written in English in the headers of an answer and in the
// certificates: "Jan", "Feb", ... "Dec".
int xtouch_time_month_of(const char *text)
{
    static const char *const names[12] = {
        "jan", "feb", "mar", "apr", "may", "jun",
        "jul", "aug", "sep", "oct", "nov", "dec"};

    if (text == NULL || strlen(text) < 3)
    {
        return 0;
    }

    char lower[4] = {text[0], text[1], text[2], '\0'};

    for (int i = 0; i < 3; i++)
    {
        if (lower[i] >= 'A' && lower[i] <= 'Z')
        {
            lower[i] = (char)(lower[i] - 'A' + 'a');
        }
    }

    for (int month = 0; month < 12; month++)
    {
        if (strcmp(lower, names[month]) == 0)
        {
            return month + 1;
        }
    }

    return 0;
}

// The number of the days between the first of January of 1970 and the day of
// the date.
//
// The days are counted from the first of March of the year 0, and the year
// comes after the month: the months of February are shortened in the years
// that are not leap years, and the count of the days is then the same in
// every year.
long xtouch_time_days_from_civil(int year, int month, int day)
{
    year -= (month <= 2) ? 1 : 0;

    long era = (year >= 0 ? year : year - 399) / 400;
    unsigned yearOfEra = (unsigned)(year - era * 400);
    unsigned dayOfYear = (unsigned)((153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1);
    unsigned dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;

    return era * 146097L + (long)dayOfEra - 719468L;
}

// The number of seconds between the first of January of 1970 and the moment
// of the date.
long xtouch_time_epoch(const XTouchCivilTime &civil)
{
    long days = xtouch_time_days_from_civil(civil.year, civil.month, civil.day);

    return (days * 86400L) +
           (civil.hour * 3600L) +
           (civil.minute * 60L) +
           civil.second;
}

// Reads a number of the text and moves the text past it.
//
// The number may have from the least to the most digits: the day of the
// headers of an answer may be written with one digit or with two, and the
// year is always written with four.
//
// Returns false when there is no number where the text is, or when the
// number has too many digits.
static bool xtouch_time_read_number(const char *&text, int least, int most, int &out)
{
    int value = 0;
    int digits = 0;

    while (digits < most && *text >= '0' && *text <= '9')
    {
        value = (value * 10) + (*text - '0');
        text++;
        digits++;
    }

    if (digits < least)
    {
        return false;
    }

    out = value;

    return true;
}

// Reads a date of the headers of an answer.
//
// The date is like "Fri, 11 Dec 2026 16:56:45 GMT". The name of the day is
// not needed and is left alone.
bool xtouch_time_read_date(const char *text, XTouchCivilTime &out)
{
    if (text == NULL)
    {
        return false;
    }

    // The date begins at the first number of the text: the name of the day
    // comes first and is of no use here.
    while (*text != '\0' && (*text < '0' || *text > '9'))
    {
        text++;
    }

    if (*text == '\0')
    {
        return false;
    }

    int day = 0;

    if (!xtouch_time_read_number(text, 1, 2, day))
    {
        return false;
    }

    // The name of the month.
    while (*text == ' ' || *text == '-' || *text == ',')
    {
        text++;
    }

    int month = xtouch_time_month_of(text);

    if (month == 0)
    {
        return false;
    }

    text += 3;

    while (*text == ' ' || *text == '-')
    {
        text++;
    }

    int year = 0;

    if (!xtouch_time_read_number(text, 4, 4, year))
    {
        return false;
    }

    while (*text == ' ' || *text == '-')
    {
        text++;
    }

    int hour = 0;
    int minute = 0;
    int second = 0;

    if (!xtouch_time_read_number(text, 2, 2, hour))
    {
        return false;
    }

    if (*text != ':')
    {
        return false;
    }

    text++;

    if (!xtouch_time_read_number(text, 2, 2, minute))
    {
        return false;
    }

    if (*text != ':')
    {
        return false;
    }

    text++;

    if (!xtouch_time_read_number(text, 2, 2, second))
    {
        return false;
    }

    if (day < 1 || day > 31 || hour > 23 || minute > 59 || second > 60)
    {
        return false;
    }

    out.year = year;
    out.month = month;
    out.day = day;
    out.hour = hour;
    out.minute = minute;
    out.second = second;

    return true;
}

// Makes a date of the calendar from the numbers of a date.
//
// The numbers come from the certificate of a thing, which says the day it
// was made and the day it will not be good any more.
void xtouch_time_make_civil(int year, int month, int day, int hour, int minute,
                            int second, XTouchCivilTime &out)
{
    out.year = year;
    out.month = month;
    out.day = day;
    out.hour = hour;
    out.minute = minute;
    out.second = second;
}
