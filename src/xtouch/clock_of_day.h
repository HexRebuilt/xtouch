#ifndef _XLCD_CLOCK_OF_DAY
#define _XLCD_CLOCK_OF_DAY

// The clock of the device.
//
// The device has to know the time of the day. The library of the secure side
// refuses every certificate whose time of the day is in the future, and a
// chip whose clock says the first of January of 1970 refuses every
// certificate of the world: the certificate of the printer, the certificate
// of the instance of BambuBuddy, the certificate of the cloud. The device
// would then say that the certificate of the user is not good, when the
// certificate of the user is good and the clock of the chip is not.
//
// The clock is set in three ways, in the order of how much they can be
// believed:
//
//   1. the network of the user has a server of the time of the day (SNTP),
//      and the device asks it as soon as it joins the network;
//   2. the answer of a server carries the time of the day in its headers,
//      and the device reads it there;
//   3. the certificate of a thing carries the dates between which it is good,
//      and the device uses them when it has nothing else.
//
// The third way is the last one, and it is a guess: the date of a certificate
// says when the certificate was made, and not what the time of the day is
// now. A guess is not a time that the device can believe, and the device
// says so.
//
// There are therefore two questions about the clock, and they have different
// answers:
//
//   - is the time of the day plausible? A clock that says the first of
//     January of 1970 is not plausible, and every certificate of the world
//     is a certificate of the future for it.
//   - is the time of the day trusted? A clock that was set by the network or
//     by a server is trusted; a clock that was guessed from a certificate is
//     not.
//
// The memory of the chip keeps the time of the day when the device is off, and
// the time that was kept may be old: the device may wake up with a clock that
// says the sixth of June of 2026 when the world says the eleventh of
// December of 2026. Such a clock is plausible and is not trusted, and a
// certificate that was made in the meantime is a certificate of the future
// for it. The device therefore asks the network and the servers for the time
// of the day, and it believes a certificate only when nothing else is there.

#include <Arduino.h>

// Asks the network for the time of the day.
//
// The call is made when the device joins the network. The answer of the
// server of the time of the day comes a moment later, and the device waits
// for it before it asks a server for anything that is checked.
void xtouch_clock_start(void);

// True when the clock of the device says a time that the device believes.
//
// A clock that says the first of January of 1970 is a clock that was never
// set, and every certificate of the world is a certificate of the future for
// it.
bool xtouch_clock_is_known(void);

// True when the time of the day comes from the network or from a server.
//
// A clock that was guessed from the dates of a certificate is not trusted:
// the dates of a certificate say when the certificate was made, and not what
// the time of the day is now. A refusal that happens while the clock is not
// trusted is not a refusal of the certificate, and the device must not
// remember it as one.
bool xtouch_clock_is_trusted(void);

// True when the device has to ask a server for the time of the day.
//
// The question is made once: a server that answers without a date in its
// headers will not answer with one the second time either.
bool xtouch_clock_wants_the_time(void);

// Says that a server answered.
//
// The answer carries the time of the day in its headers, and the clock of the
// chip is set from it.
void xtouch_clock_the_server_answered(const char *dateHeader);

// Learns the time of the day from the headers of an answer.
//
// The date is like "Fri, 11 Dec 2026 16:56:45 GMT". Returns true when the
// clock was set.
bool xtouch_clock_learn(const char *dateHeader);

// Sets the clock of the device.
//
// The number is the number of seconds since the first of January of 1970.
// The clock is not made trusted by this: only the network and a server may
// do that. Returns true when the clock was set.
bool xtouch_clock_learn_epoch(long epoch);

// Learns the time of the day from the dates of a certificate.
//
// The dates are the beginning and the end of the time that the certificate is
// good for. The clock is set at the beginning of that time: the certificate
// was made at that time, and the clock of the device is then behind the real
// time and not in front of it. A clock that is behind the real time does not
// refuse a certificate that is good; a clock that is in front of it does.
//
// This is the last way: the time of the day of a network is better, and the
// time of the day of an answer is better still.
bool xtouch_clock_learn_certificate(int fromYear, int fromMonth, int fromDay,
                                    int toYear, int toMonth, int toDay);

// What the device says about its clock.
//
// The words are said in the page of the setup and in the test of the printer:
// a device that does not know the time of the day cannot check any
// certificate, and the user has to know that.
const char *xtouch_clock_words(void);

#endif
