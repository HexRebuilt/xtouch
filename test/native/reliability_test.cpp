// The rules of the reliability of the device.
//
// These are the decisions that keep the device alive on a road that dies: the
// watch of the quietness that names a road closed, and the ladder of the
// healing that mends the road or starts the device again. They are tested here
// because they are the decisions that broke: a flat ten-second watch named
// every connection closed before its first report came, and the device came up
// with a page and no printer at all. Every corner case that breakage could
// hide is pinned here, so the next hand cannot bring it back by accident.
//
// Build and run:
//   ./test/native/run.sh

#include <stdint.h>
#include <stdio.h>

#include "xtouch/reliability.hpp"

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

// The measures themselves: a hand that changes a number without the meaning of
// the number is stopped here.
static void testTheMeasures()
{
    check(XTOUCH_MQTT_SERVER_PUSH_STATUS_TIMEOUT == 30, "the measure of the service is thirty seconds");
    check(XTOUCH_MQTT_FIRST_REPORT_TIMEOUT == 30, "the measure of the first report is thirty seconds");
    check(XTOUCH_LINK_DEAF_MS == 150000, "the printer is deaf at two minutes and a half");
    check(XTOUCH_LINK_HEAL_WAIT_MS == 60000, "the ladder waits a minute for the re-join");
    check(XTOUCH_LINK_FAIL_STREAK == 2, "two failed tries in a row close the road");

    check(xtouch_quiet_timeout_s(0) == 30, "a connection that was never served waits thirty seconds");
    check(xtouch_quiet_timeout_s(1) == 30, "a connection that was served is judged in thirty seconds");
    check(xtouch_quiet_timeout_s(99) == 30, "a connection served many times is still judged in thirty seconds");
}

// The watch of the quietness. The corner case that matters most is the first
// one: it is the breakage that fix6 brought, and a test of it would have named
// the breakage before the device was in the hand of the user.
static void testTheQuietWatch()
{
    // ---- THE BREAKAGE, PINNED: a connection that has not read its first
    // report must NOT be named closed at ten seconds. The bridge is late with
    // the first report more often than ten seconds, and the flat watch killed
    // every connection before it was ever served. ----
    check(!xtouch_quiet_fire(true, 0, 10 * 1000ULL + 1),
          "the breakage: zero reports must NOT fire at ten seconds");
    check(!xtouch_quiet_fire(true, 0, 29 * 1000ULL),
          "zero reports at twenty-nine seconds is still the wait of the first report");
    check(!xtouch_quiet_fire(true, 0, 30 * 1000ULL),
          "zero reports at exactly thirty seconds has not passed the measure");
    check(xtouch_quiet_fire(true, 0, 30 * 1000ULL + 1),
          "zero reports past thirty seconds is a road that never opened");

    // ---- A connection that was served: stabilized at thirty seconds. The fast
    // ten seconds were measured to feed the churn and the restarts, so the
    // connection in service is no longer judged at ten — it is judged at thirty,
    // the pace that was proven, until the polling of the REST changes the road. ----
    check(!xtouch_quiet_fire(true, 1, 10 * 1000ULL),
          "a connection in service is NOT judged at ten seconds — the fast watch fed the churn");
    check(!xtouch_quiet_fire(true, 1, 29 * 1000ULL),
          "a connection in service at twenty-nine seconds has not passed the measure");
    check(xtouch_quiet_fire(true, 1, 30 * 1000ULL + 1),
          "a connection in service past thirty seconds is a road that died");
    check(xtouch_quiet_fire(true, 7, 31 * 1000ULL),
          "seven reports then silence for thirty-one seconds is a dead road");

    // ---- A connection that is not made is never quiet: the watch waits for a
    // connection before it judges one. ----
    check(!xtouch_quiet_fire(false, 0, 1000 * 1000ULL),
          "a connection that is not made is never quiet, whatever the clock says");
    check(!xtouch_quiet_fire(false, 50, 1000 * 1000ULL),
          "a connection that is not made, served long ago, is still not quiet");

    // ---- The clock at zero and the road that died long ago. ----
    check(!xtouch_quiet_fire(true, 1, 0), "the moment of the last report is not quiet");
    check(xtouch_quiet_fire(true, 1, 10 * 60 * 1000ULL), "ten minutes of silence is a dead road");
}

// The two signs of the deaf link: the silence of the reports and the streak of
// the failed tries.
static void testTheSignsOfTheDeafLink()
{
    check(!xtouch_link_deaf(149 * 1000ULL), "two minutes and forty-nine seconds is not deaf");
    check(xtouch_link_deaf(150 * 1000ULL), "two minutes and a half is deaf");
    check(xtouch_link_deaf(151 * 1000ULL), "past two minutes and a half is deaf");
    check(!xtouch_link_deaf(0), "the moment of the last report is not deaf");

    check(!xtouch_tries_failing(0), "no failed tries is not a closed road");
    check(!xtouch_tries_failing(1), "one failed try is not yet a streak");
    check(xtouch_tries_failing(2), "two failed tries in a row close the road");
    check(xtouch_tries_failing(9), "many failed tries close the road");
}

// The ladder of the healing, walked step by step. The order of the decisions is
// the order of the firmware: the radio first, then the printer that was never
// heard, then the two signs, then the stage.
static void testTheLadderOfTheHealing()
{
    int stage = 0;
    xtouch_heal_action_t action;

    // The radio that is not made: the ladder waits, it does not climb, and the
    // stage is kept.
    stage = 1;
    action = xtouch_heal_step(false, true, 200 * 1000ULL, 5, stage, 999, &stage);
    check(action == XTOUCH_HEAL_IDLE, "the radio down: the ladder waits");
    check(stage == 1, "the radio down: the stage is kept, not given up");

    // The device that never heard the printer: no deaf link, the ladder rests.
    action = xtouch_heal_step(true, false, 200 * 1000ULL, 5, 0, 0, &stage);
    check(action == XTOUCH_HEAL_RESET, "the printer never heard: the ladder rests");
    check(stage == 0, "the printer never heard: the stage is at zero");

    // The printer speaks (or the tries go on): the ladder is given up, even at
    // the step of the re-join.
    action = xtouch_heal_step(true, true, 10 * 1000ULL, 0, 1, 0, &stage);
    check(action == XTOUCH_HEAL_RESET, "the printer speaks: the ladder is given up");
    check(stage == 0, "the printer speaks: the stage returns to zero");

    // The deaf link, at the first step: the radio is asked for the network
    // again, and the ladder steps to the wait.
    action = xtouch_heal_step(true, true, 150 * 1000ULL, 0, 0, 0, &stage);
    check(action == XTOUCH_HEAL_REJOIN, "the deaf link at the first step: the radio is asked again");
    check(stage == 1, "the deaf link at the first step: the ladder steps to one");

    // The failed tries alone (the road is closed sooner than the silence says):
    // the same ask, at the same step.
    action = xtouch_heal_step(true, true, 5 * 1000ULL, 2, 0, 0, &stage);
    check(action == XTOUCH_HEAL_REJOIN, "the tries failing alone: the radio is asked again");
    check(stage == 1, "the tries failing alone: the ladder steps to one");

    // The wait of the answer: the ladder holds, it does not restart yet.
    action = xtouch_heal_step(true, true, 200 * 1000ULL, 0, 1, 59 * 1000, &stage);
    check(action == XTOUCH_HEAL_IDLE, "the wait not up at fifty-nine seconds: the ladder holds");
    check(stage == 1, "the wait not up: the stage is kept");

    action = xtouch_heal_step(true, true, 200 * 1000ULL, 0, 1, 60 * 1000, &stage);
    check(action == XTOUCH_HEAL_IDLE, "the wait at exactly a minute: the ladder still holds");

    // The minute is up and the road is still dead: the device starts again.
    action = xtouch_heal_step(true, true, 200 * 1000ULL, 0, 1, 60 * 1000 + 1, &stage);
    check(action == XTOUCH_HEAL_RESTART, "the wait up and the road dead: the device starts again");
    check(stage == 0, "the restart: the stage returns to zero");

    // The wrap of the clock: the difference of the clock is told as a signed
    // number, so a difference that has wrapped (a re-join moments ago) is not
    // read as a minute that is long up.
    action = xtouch_heal_step(true, true, 200 * 1000ULL, 0, 1, (uint32_t)0xFFFFFF00u, &stage);
    check(action == XTOUCH_HEAL_IDLE, "the clock wrapped (the re-join moments ago): the ladder holds");
    check(stage == 1, "the clock wrapped: the stage is kept");

    // The printer speaks again while the ladder waits: the ladder is given up,
    // the restart does not come.
    action = xtouch_heal_step(true, true, 3 * 1000ULL, 0, 1, 90 * 1000, &stage);
    check(action == XTOUCH_HEAL_RESET, "the printer speaks during the wait: the ladder is given up");
    check(stage == 0, "the printer speaks during the wait: the stage returns to zero");
}

int main()
{
    printf("the rules of the reliability of the device\n");

    testTheMeasures();
    testTheQuietWatch();
    testTheSignsOfTheDeafLink();
    testTheLadderOfTheHealing();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}