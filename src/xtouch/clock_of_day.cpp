// The clock of the device.
//
// The story of the clock is in clock_of_day.h.

#include <Arduino.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

extern "C"
{
#include "esp_sntp.h"
}

#include "clock_of_day.h"
#include "debug.h"
#include "time_of_day.hpp"

// The time of the day the device believes.
//
// The clock of the chip is asked for the time of the day every time the
// device needs to know it: the clock of the chip is the clock of the system,
// and the system may change it at any moment.
bool xtouch_clock_is_known(void)
{
    time_t now = time(NULL);

    return now >= (time_t)XTOUCH_TIME_OLDEST;
}

// The time of the day is trusted when the network or a server gave it.
//
// A clock that was guessed from the dates of a certificate is not trusted:
// the dates of a certificate say when the certificate was made, and not what
// the time of the day is now. The memory of the chip keeps the time of the
// day when the device is off, and the time that was kept may be old.
static volatile bool xtouchClockTrusted = false;

// A server answered, and its headers were read.
//
// The question for the time of the day is made once: a server that answers
// without a date in its headers will not answer with one the second time
// either.
static volatile bool xtouchClockServerAnswered = false;

// True when the device has to ask a server for the time of the day.
bool xtouch_clock_wants_the_time(void)
{
    return !xtouchClockTrusted && !xtouchClockServerAnswered;
}

// Sets the clock of the device.
//
// The clock is not made trusted by this: only the network and a server may
// do that. A time that is set by hand is a time that the device cannot
// prove.
bool xtouch_clock_learn_epoch(long epoch)
{
    if (epoch < XTOUCH_TIME_OLDEST)
    {
        return false;
    }

    struct timeval when;

    when.tv_sec = (time_t)epoch;
    when.tv_usec = 0;

    if (settimeofday(&when, NULL) != 0)
    {
        ConsoleError.println(F("[XTouch][Clock] The clock of the device did not take the time of the day"));

        return false;
    }

    ConsoleInfo.printf("[XTouch][Clock] The clock of the device says %ld\n", epoch);

    return true;
}

// Learns the time of the day from the headers of an answer.
bool xtouch_clock_learn(const char *dateHeader)
{
    XTouchCivilTime civil;

    if (!xtouch_time_read_date(dateHeader, civil))
    {
        return false;
    }

    long epoch = xtouch_time_epoch(civil);

    if (!xtouch_clock_learn_epoch(epoch))
    {
        return false;
    }

    // The server of the answer is the master of the time of the day.
    xtouchClockTrusted = true;

    return true;
}

// Says that a server answered.
void xtouch_clock_the_server_answered(const char *dateHeader)
{
    xtouchClockServerAnswered = true;

    ConsoleInfo.printf("[XTouch][Clock] The server answered with the date \"%s\", the clock says %ld\n",
                        (dateHeader == NULL) ? "" : dateHeader, (long)time(NULL));

    // A clock that is already trusted is not moved: the network is the
    // master of the time of the day, and the network has spoken already.
    if (xtouchClockTrusted)
    {
        return;
    }

    if (dateHeader != NULL && dateHeader[0] != '\0')
    {
        if (!xtouch_clock_learn(dateHeader))
        {
            ConsoleError.println(F("[XTouch][Clock] The date of the server was not understood"));
        }
    }
}

// Learns the time of the day from the dates of a certificate.
bool xtouch_clock_learn_certificate(int fromYear, int fromMonth, int fromDay,
                                    int toYear, int toMonth, int toDay)
{
    XTouchCivilTime from;
    XTouchCivilTime to;

    xtouch_time_make_civil(fromYear, fromMonth, fromDay, 0, 0, 0, from);
    xtouch_time_make_civil(toYear, toMonth, toDay, 0, 0, 0, to);

    long beginning = xtouch_time_epoch(from);
    long end = xtouch_time_epoch(to);

    if (beginning < XTOUCH_TIME_OLDEST || end <= beginning)
    {
        return false;
    }

    // The clock is set at the beginning of the time that the certificate is
    // good for: the certificate was made at that time, and the clock of the
    // device is then behind the real time and not in front of it.
    //
    // A day is added, so that the certificate is not a certificate of the
    // very minute that the clock was set in.
    //
    // The clock is not trusted: the date of a certificate says when the
    // certificate was made, and not what the time of the day is now. The
    // device asks the network and the servers for the real time.
    return xtouch_clock_learn_epoch(beginning + 86400L);
}

// The network gave the time of the day.
//
// The call comes from the task of the network of the chip, and the task does
// nothing but remember that the time of the day is good: the words are said
// later, in the task of the device.
static void xtouch_clock_network_synced(struct timeval *tv)
{
    (void)tv;

    xtouchClockTrusted = true;
}

// The word of the network was said.
static volatile bool xtouchClockNetworkSaid = false;

// True when the time of the day comes from the network or from a server.
bool xtouch_clock_is_trusted(void)
{
    if (xtouchClockTrusted && !xtouchClockNetworkSaid)
    {
        xtouchClockNetworkSaid = true;

        ConsoleInfo.printf("[XTouch][Clock] The time of the day is trusted; the clock says %ld\n",
                            (long)time(NULL));
    }

    return xtouchClockTrusted;
}

// Asks the network for the time of the day.
void xtouch_clock_start(void)
{
    // The time of the day the chip kept when it was off.
    //
    // The memory of the chip keeps the time of the day, and the time that
    // was kept may be old: the device may wake up with a clock that says
    // the sixth of June of 2026 when the world says the eleventh of
    // December of 2026. Such a clock refuses every certificate that was
    // made in the meantime.
    ConsoleInfo.printf("[XTouch][Clock] The clock of the device says %ld before the network is asked\n",
                        (long)time(NULL));

    // The servers of the time of the day of the world.
    //
    // The device asks for the time of the day as soon as it joins the
    // network: the time of the day decides whether a certificate is good,
    // and a certificate that is good is the door to every server of the world.
    configTime(0, 0, "pool.ntp.org", "time.nist.gov", "0.pool.ntp.org");

    // The word of the network comes after the question: the core of the chip
    // stops the server of the time of the day before it asks it again, and
    // the stop takes the word with it.
    sntp_set_time_sync_notification_cb(xtouch_clock_network_synced);

    ConsoleInfo.println(F("[XTouch][Clock] The device asked the network for the time of the day"));
}

// What the device says about its clock.
const char *xtouch_clock_words(void)
{
    if (xtouchClockTrusted)
    {
        return "The device knows the time of the day.";
    }

    if (xtouch_clock_is_known())
    {
        return "The device has a time of the day that it cannot trust yet: the network will give it the right one.";
    }

    return "The device does not know the time of the day: it cannot check any certificate.";
}
