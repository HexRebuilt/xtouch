# The reliability of the device and the tests that hold it

The device lives on a road that dies. The bridge of the printer pushes a report
of thirteen thousand seven hundred bytes every second, and the receive path of
the chip cannot always sustain it: the road goes quiet, the device must notice,
mend it, and go on — without ever freezing and without ever showing a state that
is not the state of the printer.

This page is the map of that reliability: the model, the corner cases that can
break it, and the test that holds each one. It is written so that the next hand
can tell, for any failure, whether a test already covers it, whether it can only
be covered on the device in a hand, and where the gap is.

---

## The model of the reliability

```
        report every second
printer ─────────────────────▶ device
                                   │  reads the report, fills the status, draws the screen
                                   │
                                   ├─ the road goes quiet ──▶ the watch of the quietness
                                   │                           (ten seconds in service,
                                   │                            thirty for the first report)
                                   │                              └─▶ the road is named closed
                                   │
                                   ├─ the tries fail ──▶ the streak of the failures
                                   │                     (two in a row)
                                   │
                                   └─ either sign ──▶ the ladder of the healing
                                                       stage 0: the radio is asked for the network again
                                                       stage 1: a minute to come back
                                                       then:    the device starts again
```

The device is **reliable** when, on any road, it: notices the death, mends the
road, never freezes for long, and never shows a state that the printer did not
say. The heal ladder is the last resort; the watch of the quietness and the
streak of the failed tries are the fast signs.

---

## The layers of the test

| Layer | What it covers | Where it runs | Can it catch a regression like fix6? |
|---|---|---|---|
| **Unit (native)** | the decisions: the quiet watch, the heal ladder, the parse | the computer, `test/native/run.sh` | **yes** — the fix6 breakage is pinned |
| **Live (device)** | the road itself: the receive path, the radio, the bridge | the device in a hand + `tools/host/` | the road death, which no unit test can reach |

The unit layer is fast, deterministic, and runs in the build. The live layer is
the only place the road death can be seen, because it is a property of the chip
and the air, not of the logic.

---

## The corner-case matrix

### The decisions (unit-tested, `test/native/reliability_test.cpp`)

| # | Corner case | The rule it holds | Status |
|---|---|---|---|
| 1 | A connection that has not read its first report, at ten seconds | must **not** be named closed — the fix6 breakage, pinned | ✅ tested |
| 2 | A connection that has not read its first report, at thirty seconds | named closed only past thirty | ✅ tested |
| 3 | A connection served, then silent, at ten seconds | named closed (the road died in service) | ✅ tested |
| 4 | A connection that is not made | never quiet, whatever the clock | ✅ tested |
| 5 | The clock at the moment of the last report | not quiet | ✅ tested |
| 6 | The printer deaf at two minutes and a half | the threshold, at its edge (149 s no, 150 s yes) | ✅ tested |
| 7 | The tries failing | the streak, at its edge (1 no, 2 yes) | ✅ tested |
| 8 | The radio down while the ladder is at a step | the ladder waits, the stage is kept | ✅ tested |
| 9 | The printer never heard | no deaf link, the ladder rests | ✅ tested |
| 10 | The printer speaks again mid-ladder | the ladder is given up, the restart does not come | ✅ tested |
| 11 | The wait of the re-join | holds at fifty-nine and sixty seconds, restarts past | ✅ tested |
| 12 | The clock wrapped during the wait | the ladder holds, the wrap is not a minute up | ✅ tested |

### The reading of the printer (unit-tested, `test/native/parse_robustness_test.cpp`)

| # | Corner case | The rule it holds | Status |
|---|---|---|---|
| 13 | A report cut in half, a brace left open, garbage | the reader turns it away at the door | ✅ tested |
| 14 | A string where a number must be, a null unit, empty arrays | the parser survives, the state is not put in pieces | ✅ tested |
| 15 | **More units than the room holds (six, when the room is four)** | the count is kept inside — **no write past the room** | ✅ tested |
| 16 | The real two-unit report | the robustness does not cost the truth | ✅ tested |
| 17 | The AMS bits, the sparse trays, the Bambu answer | (already held by `ams_parse_test.cpp`) | ✅ tested |

### The road itself (live-only — cannot be reached by a unit test)

| # | Corner case | How it is tested live | Status |
|---|---|---|---|
| 18 | The road dies under the sustained stream | `tools/host/long_watch.py` — the dead gaps, the heals, the verdicts | 🔄 watched |
| 19 | The bridge stops pushing while the road is open | the death log names it (`the road is open and the reports stopped`) | 🔄 logged |
| 20 | The large records stall while the small packets go on | the death log + `bridge_observe.py` (the ping answered, the reports gone) | 🔄 logged |
| 21 | The device recovers and serves again | the watch: the dead gap, the reconnect, the reports read | 🔄 watched |
| 22 | The device never freezes | the watch: the longest dead gap (93 s over four and a half hours) | 🔄 watched |
| 23 | The light: the report vs. the physical lamp | `bridge_observe.py` — the report is the authority the device can see | ✅ understood (the desync is on the bridge side) |

---

## The live tests, and how to run them

The unit tests run in the build:

```sh
./test/native/run.sh        # 1971 checks, the decisions and the reading
./test/host/site/run.sh     # the page of the updates
```

The live tests need the device in a hand on the serial port, and the bridge on
the network. They are the only way to see the road death:

```sh
# The long watch: listens for hours, names a stuck device, reports the dead gaps.
~/.platformio/penv/bin/python tools/host/long_watch.py --hours 4.5

# The observer: watches the bridge push, and can command the light.
python3 tools/host/bridge_observe.py 300 --pass <the code>
python3 tools/host/bridge_observe.py 60 --led on --pass <the code>
```

The death log of the device is the evidence of the road: every death names the
reports read on the connection, the time it lived, the memory of the chip, the
pieces the network starved of, and the signal. The hunt of the road death reads
those lines.

---

## The gap, named

The unit layer holds the **decisions** and the **reading**. It cannot hold the
**road** — the receive path of the chip under the sustained stream is a property
of the hardware and the air, and no test on the computer reaches it. The road
death (corner cases 18–22) is watched live, and it is not yet cured: the device
recovers from it quickly (the heal ladder, the watch of the quietness), but the
road still dies every minute or so under the stream of two AMS units.

The change that would attack the root of the road death is the **polling of the
REST** of BambuBuddy instead of the MQTT stream: the sustained stream of thirteen
thousand seven hundred bytes a second is what the receive path cannot always
carry, and a poll every few seconds does not sustain it. That change is in the
backlog (B35) and is the next step when the cycling is to be cured, not only
mended.