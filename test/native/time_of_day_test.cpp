// The arithmetic of the time of the day.
//
// The device has to know the time of the day: the library of the secure side
// refuses every certificate whose time of the day is in the future, and a
// chip whose clock says the first of January of 1970 refuses every
// certificate of the world.
//
// The test reads the dates that the servers and the certificates write, and
// checks that the device counts the seconds of the day the way the world
// counts them.

#include <stdio.h>
#include <string.h>

#include "../../src/xtouch/time_of_day.hpp"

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

int main()
{
    XTouchCivilTime civil;

    // The date of the headers of an answer.
    check(xtouch_time_read_date("Fri, 11 Dec 2026 16:56:45 GMT", civil),
          "the date of the headers of an answer is read");
    check(civil.year == 2026, "the year of the answer is 2026");
    check(civil.month == 12, "the month of the answer is December");
    check(civil.day == 11, "the day of the answer is the eleventh");
    check(civil.hour == 16, "the hour of the answer is sixteen");
    check(civil.minute == 56, "the minute of the answer is fifty-six");
    check(civil.second == 45, "the second of the answer is forty-five");
    check(xtouch_time_epoch(civil) == 1797008205L,
          "the seconds of the answer are the seconds of the world");

    // The same date without the name of the day.
    check(xtouch_time_read_date("11 Dec 2026 16:56:45 GMT", civil),
          "a date without the name of the day is read");
    check(xtouch_time_epoch(civil) == 1797008205L,
          "the date without the name of the day is the same date");

    // The date of a certificate.
    xtouch_time_make_civil(2026, 6, 7, 0, 0, 0, civil);
    check(civil.year == 2026 && civil.month == 6 && civil.day == 7,
          "the date of a certificate is the seventh of June of 2026");
    check(xtouch_time_epoch(civil) == 1780790400L,
          "the seconds of the certificate are the seconds of the world");

    // The first of January of 1970 is the day the count starts at.
    check(xtouch_time_days_from_civil(1970, 1, 1) == 0,
          "the first of January of 1970 is the first day of the count");
    check(xtouch_time_days_from_civil(1970, 2, 1) == 31,
          "the first of February of 1970 is the thirty-second day of the count");
    check(xtouch_time_days_from_civil(2024, 1, 1) == 19723,
          "the first of January of 2024 is the day the count says");

    // The year that is a leap year has a day more in February.
    check(xtouch_time_days_from_civil(2024, 3, 1) - xtouch_time_days_from_civil(2024, 2, 1) == 29,
          "the year 2024 has twenty-nine days in February");
    check(xtouch_time_days_from_civil(2023, 3, 1) - xtouch_time_days_from_civil(2023, 2, 1) == 28,
          "the year 2023 has twenty-eight days in February");

    // The names of the months.
    check(xtouch_time_month_of("Jan") == 1, "January is the first month");
    check(xtouch_time_month_of("dec") == 12, "December is the twelfth month");
    check(xtouch_time_month_of("Feb") == 2, "February is the second month");
    check(xtouch_time_month_of("Xxx") == 0, "a name that is not a month is not a month");
    check(xtouch_time_month_of("") == 0, "nothing is not a month");

    // The texts that are not dates.
    check(!xtouch_time_read_date("no date here", civil), "a text without a date is not a date");
    check(!xtouch_time_read_date("", civil), "an empty text is not a date");
    check(!xtouch_time_read_date(NULL, civil), "nothing is not a date");
    check(!xtouch_time_read_date("Fri, 32 Dec 2026 16:56:45 GMT", civil),
          "a day that is not there is not a date");
    check(!xtouch_time_read_date("Fri, 11 Xxx 2026 16:56:45 GMT", civil),
          "a month that is not there is not a date");
    check(!xtouch_time_read_date("Fri, 11 Dec 2026 16:56 GMT", civil),
          "a time without seconds is not a date");

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
