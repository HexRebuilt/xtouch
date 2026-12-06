# The backlog of the device

The work that is wanted and not done yet. Every entry says what it is, why it
is wanted and what "done" means for it, so that anybody (or anything) can pick
it up and finish it without asking.

The plan of the work that is running is in [PLAN.md](PLAN.md). The list of what
to do with a device in a hand is in [BRING-UP.md](BRING-UP.md).

---

## What is done

### B2 — The two connections of TLS and the memory of the chip — **done**

The library of TLS of the core is built again for the chip with a smaller
content length, so a connection asks for 8 525 bytes per buffer instead of
16 717. The secure side of the portal is made **once**, at the start, while the
memory of the chip is still in one piece, and every browser takes it again with
`mbedtls_ssl_session_reset` — the two connections no longer take turns.

The room that came back is spent on the pool of the screen (44 KB), on the
buffer of the drawing (2 048 lines) and on the shadow of the screen of the
portal (13 824 bytes, asked for only when a browser asks for it).

The plan and the numbers are in [TLS-MEMORY.md](TLS-MEMORY.md).

### B3 — The parameters of the source of the material in the page — **done**

The fields of the page — the address of Bambuddy and its key, the address of
the broker of Home Assistant with its port, its user and its password, the
prefix of the topics, the serial of the printer and the topic of the status —
go into the settings of the device, and the settings are read into the source
of the status at the next start. The screen of the device and the page of the
setup change the same thing.

### B6 — The documentation of what the device does now — **done**

The readme and `BRING-UP.md` tell what the device does now: the wizard of seven
steps, the catalogue of the materials and the three steps of the picker, the
boxes of the AMS in the top bar, the page of the filaments with the colours,
the watch of the screen of the device, the light of the chamber, the memory of
the screen and the two connections of TLS.

### B7 — The light of the chamber, from end to end — **done**

The device publishes `ledctrl`, the printer takes the light, and the report of
the printer (`lights_report`) brings the device back to the right picture: the
bulb of the settings and the sixth step of the page show the state the printer
reported, and they do not change before the printer has answered.

---

## B1 — The code of the page of the setup in the top bar

**Wanted by:** the user of the device, on the device in the hand.

### What

The top bar of the home screen carries the mark of the network, the mark of the
camera and the boxes of the filaments. A mark of the code goes with them: a
phone that reads it opens the page of the setup of the device.

The mark opens the code of the address of the page — the very same code and the
very same payload as the page of the network shows when the device is on the
network of the user: `https://<address of the device>/`.

### Why

The page of the setup is where the printer, the filaments, the source of the
status and the account of the cloud are set. Getting there today means going
to the page of the network first. A mark in the top bar is one touch away, and
the top bar is on every screen of the device.

### How

- The address of the page comes from `xtouch_provision_url()` — the same call
  the page of the network uses, so the two can never say different things.
- The code is drawn by the overlay of the setup
  (`ui_provision_draw_code()` in `src/ui/components/ui_comp_provision.c`): the
  white card, the margin of four squares and the code itself are already
  right. The overlay of the top bar reuses it instead of drawing its own.
- The mark goes into the top bar of the home screen
  (`src/ui/components/ui_comp_homecomponent.c`), next to the mark of the
  network and the mark of the camera, and it takes the room of the boxes of the
  filaments that is left — the filament section must not move.
- The mark of the network, the mark of the camera and the mark of the code
  need a glyph each in `ui_font_xlcd`. The font has no glyph for a code yet:
  it needs one that is in the font, or the mark is a hole on the screen. The
  same trap as the bulb of the light, which had no glyph for a warning.

### Done when

- The mark is in the top bar of the home screen, with the other marks, and it
  does not move the filament section.
- A touch on the mark opens the code of `https://<address of the device>/`,
  and the code is the same one the page of the network shows.
- A device without a network shows the address of the access point in the code
  (or says that there is no page yet) instead of a code of nothing.
- The host test measures the top bar: the marks do not overlap, the boxes of
  the filaments keep their place, and the mark of the code is there.

---

## B4 — The sign-in to OrcaCloud in the page of the setup

**Wanted by:** the user of the device, who wants the catalogue of the
filaments of OrcaSlicer.

### What

The page of the setup has a way to sign in to the Bambu Cloud. OrcaCloud is
the other place where the catalogue of the filaments is.

The API of OrcaCloud is not written down anywhere that could be found, so this
needs a careful look at what the slicer itself does before anything is built.

### Done when

- It is known what the slicer asks OrcaCloud for, and the answer is written
  down in the plan of the work.
- The page has a way to sign in to OrcaCloud, or the entry says plainly that
  the API of OrcaCloud cannot be used from the device and why.

---

## B5 — The touch of the device

**Wanted by:** the user of the device.

### What

The screen of the device is drawn and the drawing is right. The touch of the
screen has never been read on the device: the first touch after the device is
switched on is swallowed on purpose (`xtouch_screen_touchFromPowerOff`).

### Done when

- A touch on the device opens the screen it points at, and the answer is seen
  on the device and not only in the log.
