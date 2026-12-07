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
buffer of the drawing (2 048 lines) and on the room of the pieces of the
screen of the portal (8 216 bytes, asked for only when a browser asks for it).

The plan and the numbers are in [TLS-MEMORY.md](TLS-MEMORY.md).

### B3 — The parameters of the source of the material in the page — **done**

The fields of the page — the address of Bambuddy and its key, the address of
the broker of Home Assistant with its port, its user and its password, the
prefix of the topics, the serial of the printer and the topic of the status —
go into the settings of the device, and the settings are read into the source
of the status at the next start. The screen of the device and the page of the
setup change the same thing.

### B6 — The documentation of what the device does now — **done**

The readme and `BRING-UP.md` tell what the device does now: the wizard of six
steps, the catalogue of the materials and the three steps of the picker, the
boxes of the AMS in the top bar, the page of the filaments with the colours,
the watch of the screen of the device, the light of the chamber in the settings
of the device, the memory of the screen and the two connections of TLS.

### B7 — The light of the chamber, from end to end — **done**

The device publishes `ledctrl`, the printer takes the light, and the report of
the printer (`lights_report`) brings the device back to the right picture: the
bulb of the settings shows the state the printer reported, and it does not
change before the printer has answered.

The light is **not** in the page of the setup: the page is a picture of the
device and cannot touch it. The light is in the settings of the device, where
the rest of the settings of the printer are.

### B8 — The screen of the device in the page — **done**

The fifth step of the page shows the screen of the device **as it is**, in the
size it has (320 by 240). The device draws its screen in pieces, and every
piece is sent to the browser as it is drawn: the piece says where it is on the
screen and carries the colours of its pixels, and the browser puts the pieces
together in a canvas. The letters of the device are the letters of the
browser.

The room of the pieces is made only while a browser watches and is given back
when the browser is gone.

The colours of a piece are carried in **runs** — the length of the run and its
colour — when that is shorter than the colours themselves. The screen of the
device is mostly flat, so a band of the screen comes down from 3 852 bytes to
a hundred or so. A whole screen is a few kilobytes instead of a quarter of a
megabyte: the radio of the device has one pipe and the connection of the
printer has to get through it as well.

The write to the browser does not wait for it. The framework of the network
writes in blocks and waits for the socket when it is full — and it waits for
ten whole seconds, which would close the page of the setup for everybody else.
The socket is asked instead whether it can take the bytes now.

### B9 — The device comes back when the network goes away — **done**

The network of the user may go away for a moment: the router may restart or
the access point may change. The device used to stay off the network for ever
after that, and the page of the setup could not be reached any more without
pulling the plug of the device.

A task now watches the network and puts the device back on it with the network
it was told about. The configuration of the network is never erased and the
password of the network stays in the store of the secrets.

The radio of the device does not go to sleep, listens with a narrow band and
comes back by itself. A radio that sleeps between the beacons of the network
answers the page of the setup a whole second later, and the connection of the
printer is given up and made again and again. The times of the handshake of
the page and of the connection of the printer are longer as well, because a
network that is weak or busy needs seconds for every step.

The signal of the network is worth watching: the device of the bench sees the
access point at **-56 dBm** with the radio awake. Everything about the
network is slow and fragile when the signal is weak — no firmware can make it
otherwise — the device wants to be near the access point, and the antenna of
the board wants to be in the open.

The radio of the device was the cause of a long list of things that looked like
faults of the firmware: the handshake of the browser was not made in time, the
connection of the printer was given up and made again, and the stream of the
screen stopped after the first piece. With the radio asleep between the
beacons of the network, the answer of the device took **800 milliseconds**;
with the radio awake it takes **six**.

The connection of the printer is the proof that it was the radio and not the
firmware. Before, the connection was given up and made again every few
seconds, and the log said `start_ssl_client: -1` — the connection of the
socket itself failed, not the handshake of TLS. With the radio awake the
connection was watched for **seven minutes** with **413 reports of the
printer** and **not one failure**, at a signal of **-80 dBm** — a signal that
is bad enough to break anything that sleeps.

### B10 — The page of the setup opens at once — **done**

The page of the portal took **twenty seconds** to open after the device was
started, and every page after that took two. Twenty seconds is a long time to
wait for a page, and the cause was not the page at all:

- the portal task waited **twenty seconds** for the printer to be tried at
  before it accepted a single browser — the user was waiting for a page that
  the device was not even looking for yet,
- the look for the networks around the device came **after** that wait, and
  the page waits for the list of the networks,
- the look takes the radio for itself, so the account of the cloud and the
  check for an update had to wait for it as well.

The first two are gone: the portal serves from the first moment, and the look
around comes first.

The third one was the real one, and it was not fixed by changing the order:
**the radio cannot receive anything while it is looking around.** The page
waited for the list, the list waited for the look, and the look took the radio
away from the browser that was already waiting for an answer — so the first
page came after the look was over, and every page after it took two seconds.

The look around is now only made when the radio is carrying nothing:

- the device has **no network of its own**: it opens one, the radio carries
  nothing, and the look is made right away. The user needs the list to give
  the device a network, and the look costs the page nothing but the seconds
  it takes,
- the device **is on the network of the user**: the radio carries the
  connection of the printer, so the look is only made when the user asks for
  it with the link under the list. The page opens at once, with the network
  the device is on in the field.

The look itself was slow as well: **seven seconds** for the list, because the
library of Arduino asks every network for its name and waits three hundred
milliseconds on every channel. The look only listens now — every access point
says its name in its beacons — and the radio listens a quarter of a second on
every channel. The look is over in **five and a half seconds** and it finds
the weak networks as well: a quicker look (an eighth of a second on every
channel) was over in two seconds, but it did not hear the network that is
furthest away.

The look is never made while the radio is carrying the connection of the
printer, so it does not make the page slower. The page asks for the list when
the user asks for it.

The room where the pieces of the page wait before they go out is taken at the
start of the device too, while the memory of the chip is still in one piece: a
room that is taken while the page is written would take a piece of the memory
away from the handshake of the printer.

The pieces are gathered in a buffer of two kilobytes, so the page goes out in
about ten records of TLS and not two hundred small ones. The overhead of a
record is twenty-one bytes, so two hundred records would carry four kilobytes
of nothing on top of a page of seventeen.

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
