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

The readme and `BRING-UP.md` tell what the device does now: the page of
sections, the catalogue of the materials and the three steps of the picker,
the boxes of the AMS in the top bar, the page of the filaments with the
colours, the watch of the screen of the device, the objects of the plate, the
light of the chamber in the settings of the device, the memory of the screen
and the two connections of TLS.

### B7 — The light of the chamber, from end to end — **done**

The device publishes `ledctrl`, the printer takes the light, and the report of
the printer (`lights_report`) brings the device back to the right picture: the
bulb of the settings shows the state the printer reported, and it does not
change before the printer has answered.

The light is **not** in the page of the setup: the page is a picture of the
device and cannot touch it. The light is in the settings of the device, where
the rest of the settings of the printer are.

### B8 — The screen of the device in the page — **done**

The page of the screen of the device shows it **as it is**, in the size it has
(320 by 240). The device draws its screen in pieces, and every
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

### B1 — The code of the page of the setup in the top bar — **done**

The top bar of the home screen carries the mark of the network, the mark of the
camera, the mark of the code and the boxes of the filaments. A touch on the mark
of the code opens the screen of the setup with the code of the address of the
page — the very same code and the very same payload the page of the network
shows: `https://<address of the device>/` when the device is on the network of
the user, and the code that joins the network of the device when it has none.

The mark is **not** a glyph of the icon font. Three letters of the font are not
used yet — `j`, `m` and `o` — and none of them reads as a code: `j` is a disc
with a slash through it, `m` is a narrow tower and `o` is a table of dots. A
mark that lies about what it is is worse than no mark at all, so the code is a
picture of the framework: one bit for every square, a code of twenty-one
squares with the three finder patterns of a real code.

The picture is in the flash of the program — seventy-one bytes of squares and
colours — and the object that shows it takes **88 bytes** of the pool of the
screen. The worst screen of the device still needs 21 568 bytes of the 45 056
bytes of the pool, and the most the device has to carry at the same time is
30 144 bytes.

The boxes of the filaments **keep their place**: the strip of the slots has a
width of its own (77 pixels) and does not grow with the room that is left; the
room that is left goes to the mark of the camera, which is the mark that can
grow ("y 2" when the camera takes a picture every layer). The mark of the code
stands at 136 to 156 on the screen and 7 to 27 down, and the boxes of the slots
still end where the top bar ends.

The mark of the camera **comes and goes** with the camera of the printer, and it
takes its room with it: it is emptied and not hidden, because a hidden object
is not in the row of the top bar at all and the boxes of the slots would move
to the left every time the printer says something about its camera.

Measured on the device: the mark is drawn where it should be, with its three
finder patterns, in the stream of the screen of the device itself (276 pieces
in ten seconds). The host test measures the top bar as well: the marks do not
overlap, the boxes of the slots keep their place — with a camera and without
one —, the mark has the dark squares of a code, and a touch on it opens the
screen of the setup (2 559 checks).

### B11 — The page of the setup is a page of sections and not a walk — **done**

The page of the setup was a wizard of six steps, and the steps could only be
walked in one direction. The user who had paired the device and wanted to add
a Bambuddy had to walk through the pairing again to get to the place where
the source of the status is chosen — and the button of the browser that goes
back sent him to the beginning of the pairing, which is of no use to anybody.

The page is now a **page of sections**: `network`, `printer`, `status`,
`filament` and `updates`. The menu at the top of the page is a list of links,
the section that is open is in the address of the browser, and the button of
the browser goes back to the section that was open before it.

- The **save** is at the foot of every section, and it saves the whole form,
  whichever section is open.
- The **filaments** are chosen in the same page: the section `filament` holds
  the address of Bambuddy and its key, the slots of the AMS of the printer,
  and the kinds, the profiles and the colours of every slot. The choices come
  from the device as JSON (`GET /ams/list`) and are drawn as radio buttons,
  so the page and the device always show the same list. The old page of the
  slots (`/ams`) is still there for the browsers that do not run scripts.
- The **fields of the source of the status** are grouped per source, and the
  page shows only the fields of the source that is chosen.
- The step of the **screen of the device** is gone: it was a picture and not a
  part of the setup, so it has a page of its own (`/mirror`).

Measured on the device with a real browser: the page opens in **2.5 seconds**
and holds **20 324 bytes**, the menu opens the section that is touched, the
button of the browser goes back to the section that was open before it and
the forward comes back to it, and only the fields of the source that is
chosen are in the page.

### B12 — The objects of the plate can be skipped from the device — **done**

Home Assistant can skip an object of the plate while the printer is printing,
and the device could not. The home screen has now an **OBJECTS** button that
is there while the printer is printing. It opens a panel with the plate of
the printer, seen from above and **with the front of the plate at the
bottom**, and the user chooses the object to skip with a touch.

The **list of the objects** comes from Bambuddy
(`GET /api/v1/printers/<id>/print/objects`): the printer does not tell the
device which objects are on the plate, because the list lives in the file of
the sliced print and that file is far too big for the device to read. The
**command** that skips the object goes to the printer itself, over the
connection of the printer, and it is the same command for every source of the
status.

The panel is honest: it says `THE PRINTER SKIPS THEM AFTER THIS LAYER` only
when the command really went out, and `THE COMMAND DID NOT GO OUT. THE
PRINTER IS NOT ANSWERING` when it did not. The objects that the printer says
are skipped (`print.s_obj`) are drawn in another colour.

Measured on the device: the panel shows the three objects of the plate in the
right places, with the front at the bottom, and the command

```json
{"print":{"command":"skip_objects","sequence_id":"3","obj_list":[504]}}
```

went out to the printer. **The printer took it**: its own status says
`s_obj: [504]`.

The panel is measured by the harness of the screen as well: the button is
where it should be, the plate turns the millimetres of the printer into
pixels with the front at the bottom, a touch chooses the object that is
nearest, and the panel says what really happened (2 586 checks).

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
