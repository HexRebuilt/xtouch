#ifndef _XLCD_RELIABILITY
#define _XLCD_RELIABILITY

// The rules of the reliability of the device: when the watch of the
// quietness names a road closed, and when the ladder of the healing mends the
// road or starts the device again.
//
// These are the decisions that keep the device alive on a road that dies. They
// are kept here, apart from the radio and the screen, so that a test on the
// computer can hold them to the fire. The measure of the device says why: a
// flat ten-second watch once named every connection closed before its first
// report came, and the device came up with a page and no printer at all. A
// test of these rules would have named that breakage before the device was in
// the hand of the user.
//
// Every function here is pure: the same inputs always give the same answer,
// and none of them touch the hardware. The firmware does the side effects (the
// log, the radio, the restart) that the answers name.

#include <stdint.h>

/* ---------------------------------------------- */
/* The watch of the quietness                     */
/* ---------------------------------------------- */

// A connection that has read a report and then heard nothing is a road that
// died in service. The ten seconds that named it fast were measured to be too
// fast: the four hours and a half of the fast watch said the device re-connected
// twice as often, every re-connection churned the memory of the chip, the pieces
// that the network starved of climbed to ninety-six, and the restarts climbed
// with them — the fast watch fed the instability it was meant to reduce. The
// measure is thirty seconds, the pace of the watch that was proven, until the
// polling of the REST takes the sustained stream away and the road stops dying
// under it.
#define XTOUCH_MQTT_SERVER_PUSH_STATUS_TIMEOUT 30

// A connection that has not read its first report yet is given thirty seconds,
// for the first report of the bridge is late more often than the ten seconds
// allow: the measure of the device says one connection waited nine and twenty
// seconds for its first report and lived.
#define XTOUCH_MQTT_FIRST_REPORT_TIMEOUT 30

// The measure of the quietness for a connection. The two measures stand apart
// so that each can be weighed on its own: the first report is given its thirty
// because the bridge is late with it, and the road that dies in service is
// given its thirty because the fast ten were measured to feed the churn. Today
// the two are the same thirty; the structure stays so that each measure can be
// weighed again on the day the polling of the REST changes the road.
static inline uint32_t xtouch_quiet_timeout_s(uint32_t pushesThisConnection)
{
    return (pushesThisConnection > 0) ? XTOUCH_MQTT_SERVER_PUSH_STATUS_TIMEOUT
                                      : XTOUCH_MQTT_FIRST_REPORT_TIMEOUT;
}

// The road is named closed when the connection is made and the last report is
// older than the measure of the quietness. The connection that is not made is
// never quiet: the watch waits for a connection before it judges one.
static inline bool xtouch_quiet_fire(bool connected, uint32_t pushesThisConnection,
                                     unsigned long long sinceLastPushMs)
{
    if (!connected)
    {
        return false;
    }

    unsigned long long timeoutMs =
        (unsigned long long)xtouch_quiet_timeout_s(pushesThisConnection) * 1000ULL;

    return sinceLastPushMs > timeoutMs;
}

/* ---------------------------------------------- */
/* The ladder of the healing                      */
/* ---------------------------------------------- */

// The printer that says nothing for two minutes and a half is deaf.
#define XTOUCH_LINK_DEAF_MS 150000

// The radio is asked for the network again, and if the device is still deaf a
// minute after the ask, the device starts again.
#define XTOUCH_LINK_HEAL_WAIT_MS 60000

// The tries that fail this many times in a row say the road is closed sooner
// than the silence of the reports does.
#define XTOUCH_LINK_FAIL_STREAK 2

// The printer is deaf when it has said nothing for two minutes and a half.
static inline bool xtouch_link_deaf(unsigned long long deafForMs)
{
    return deafForMs >= (unsigned long long)XTOUCH_LINK_DEAF_MS;
}

// The tries say the road is closed when they fail twice in a row.
static inline bool xtouch_tries_failing(uint32_t failStreak)
{
    return failStreak >= (uint32_t)XTOUCH_LINK_FAIL_STREAK;
}

// The actions of the ladder of the healing.
typedef enum
{
    XTOUCH_HEAL_IDLE = 0,   // nothing to do: the road is fine, the radio is down, or the ladder waits
    XTOUCH_HEAL_RESET,      // the ladder is given up: the printer speaks, or the radio is not up
    XTOUCH_HEAL_REJOIN,     // the radio is asked for the network again, and the ladder steps to one
    XTOUCH_HEAL_RESTART     // the road is still dead a minute after the re-join: the device starts again
} xtouch_heal_action_t;

// The decision of the ladder of the healing, kept apart from the radio and the
// restart so that a test can walk every step of it.
//
//   wifiConnected   the radio of the device is made;
//   heardThePrinter the device has made the connection with the printer at least once;
//   deafForMs       the time since the last real report of the printer;
//   failStreak      the tries at the printer that failed in a row;
//   healStage       the step of the ladder now (zero or one);
//   sinceHealMs     the time since the re-join of the ladder (the 32-bit difference of the clock,
//                   the way the firmware computes it);
//   nextStage       out: the step the ladder is at after the action.
//
// The firmware does the side effects that the action names: the log of the
// road, the ask of the radio (REJOIN, with the clock of the heal set to now),
// and the start of the device again (RESTART).
static inline xtouch_heal_action_t xtouch_heal_step(bool wifiConnected, bool heardThePrinter,
                                                    unsigned long long deafForMs,
                                                    uint32_t failStreak, int healStage,
                                                    uint32_t sinceHealMs, int *nextStage)
{
    // The radio that is not made is the work of the old watch (the device asks
    // for the network again by itself). The ladder waits for the radio to come
    // back; it does not climb while the radio is down.
    if (!wifiConnected)
    {
        *nextStage = healStage;
        return XTOUCH_HEAL_IDLE;
    }

    // A device that never made the connection with the printer has no deaf
    // link: the printer may be off, and the radio must not be touched.
    if (!heardThePrinter)
    {
        *nextStage = 0;
        return XTOUCH_HEAL_RESET;
    }

    bool deaf = xtouch_link_deaf(deafForMs);
    bool triesFailing = xtouch_tries_failing(failStreak);

    // The printer speaks again (or the tries go on): the ladder is given up,
    // and the next deafness starts at its first step.
    if (!deaf && !triesFailing)
    {
        *nextStage = 0;
        return XTOUCH_HEAL_RESET;
    }

    // The first ask: the radio is asked for the network again, and the ladder
    // steps to the wait of the answer.
    if (healStage == 0)
    {
        *nextStage = 1;
        return XTOUCH_HEAL_REJOIN;
    }

    // The ladder waits for the radio to bring the printer back. The minute of
    // the wait is told with the difference of the clock as a signed number, the
    // way the firmware tells it, so that the wrap of the clock is the wrap of
    // the firmware and not a new one.
    if ((int32_t)sinceHealMs > (int32_t)XTOUCH_LINK_HEAL_WAIT_MS)
    {
        *nextStage = 0;
        return XTOUCH_HEAL_RESTART;
    }

    // The wait is not up: the ladder holds at its step.
    *nextStage = healStage;
    return XTOUCH_HEAL_IDLE;
}

#endif