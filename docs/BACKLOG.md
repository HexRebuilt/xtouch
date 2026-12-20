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

### B13 — The certificate of the user — **done**

The device took every certificate for the right one when it talked to the
printer. The user wanted to give the device **his own** certificate — the CA
of his own Bambuddy, the one that Bambuddy gives to the slicer — and to have
it used **instead of** the default.

The certificates of BambuLab stay in the chip for the cloud and for the
service of Bambu. The certificate of the user is used for the things of the
user: the printer, and the instance of Bambuddy. A thing that does not take
it is asked without it, and the device keeps working.

The certificate is given in the section `printer` of the page of the setup,
it lives in the file of the device (it is not a secret), and the page says
what came of it: `The printer took it.`, `The printer did not take it: the
device went on without it.`, or `Your BambuBuddy has a certificate of its
own`.

The hard part was the **name** of the certificate: the core of the chip asks
the certificate for the address of the thing, and the certificate of a
printer carries the serial of the printer. The device asks for the serial
now, and learns the name from the certificate itself when it has to.

Measured on the device with the certificate of Bambuddy:

```
The printer takes the certificate of the user.
```

### B14 — The device says what is wrong — **done**

The device was silent when it could not do what it was asked to do. It now
shows a **screen of the problem** with the reason in red: it stopped itself
the last time, there is no broker, there is no Bambuddy, there is no printer,
the printer is quiet. The mark of the code in the top bar takes the user to
the page where it can be put right.

### B15 — Every section of the page can be tried — **done**

Every section of the page of the setup has a button **TRY THIS SECTION**. The
button asks the device to check the settings that are in the page and the
answer comes under the button. The answer tells apart a thing that refused
the certificate, a thing that is not there at all, and a device that did not
have the memory for the question.

### B16 — The device does not stop itself any more — **done**

The device was stopping itself in a loop. Three things were at the bottom of
it, and all three are measured and fixed:

- the **client of MQTT** was made without a network client, and the library
  called a null pointer (`LoadProhibited`);
- the **second connection of TLS** took 5 300 bytes of the memory of the chip
  before the scheduler of the system, and the idle task of the system had not
  enough room left for its stack;
- the **reading of a message** could abandon a message in the middle, and the
  broker then dropped the connection.

The memory of the connections of TLS is the subject of
[docs/TLS-MEMORY.md](TLS-MEMORY.md). The device now boots, serves the page,
talks to Bambuddy and keeps the printer, without a single stop.

### B17 — The status reaches the screen in real time — **done**

The status of the printer reached the **model** of the device but never
reached the **screen**. The printer's own MQTT tells the screen itself,
message by message, the way it always did; the other sources (the API of
BambuBuddy, the broker of the user) filled the model in one go and said
nothing, and the screen kept the numbers it was built with. The user saw a
screen that never changed and thought the printer had stopped reporting.

Every source now says that it filled the model, and the task of the user
tells the screen when it comes round again. The words of the state of the
print are turned into the words of the device by a rule of its own, so a
source that says `FINISH` and a source that says `RUNNING` are both
understood. The rule is tried without a device (`test/native/print_state_test.cpp`)
and the screen is tried without a device (`test/host/ui`).

### B18 — The page of the filaments tells the truth — **done**

The section `filament` of the page of the setup showed a list of nothing and
said "choose one" when the account of BambuBuddy held no spools, and it asked
the user to write the address of BambuBuddy again to fetch the list. The page
now says plainly that the account holds no spools of its own, that the
filaments of the printer are in the slots above, and it uses the address that
the device knows when the field is left empty. The slots of the section are
the slots that the printer says it has, and the page says so when the source
of the status has not answered yet.

### B19 — The rooms of the memory are asked for at the right time — **done**

The room of the answer of a question of the internet, the room of the reading
of the status and the room of its filter were asked for **after** the memory
of the chip was already in pieces, and they did not come: the status of
BambuBuddy was lost, again and again, and the log said that the answer did
not fit in the room of the reader. The rooms are asked for at the start of
the program now, while the pool is still whole, and the room of the answer is
a `String` that is made once and never grows.

The rooms of the MQTT of the printer are the opposite: they are twenty-two
kilobytes of the pool of eight bits of the chip, and they are dead weight
when the source of the status is the API of BambuBuddy. They are asked for
when the first message of the printer comes, and never otherwise.

The subject is [docs/TLS-MEMORY.md](TLS-MEMORY.md).

### B20 — The page shows the device that is running — **done**

The page of the setup was built from the **files** of the settings, and the
device runs on the settings that are in its **memory**. The two can be apart:
the device changed the source of the status without writing the file, and the
page showed a source that the device was not using. The user pressed SAVE, and
the page wrote the source that was shown over the source that was working — and
the status of the printer stopped coming without anybody touching the printer.

The page now shows the memory of the device: the source of the status, the
address of Bambuddy and the fields of the printer are the ones the device is
using now. The save writes the memory and the file together, so the two cannot
be apart any more.

### B21 — A fetch of the filaments does not write the settings — **done**

The button that asks Bambuddy for the list of the spools of the user wrote the
address and the key of the instance into the file of the settings. A fetch with
an address that was only being tried replaced the address that was working, and
the status of the printer stopped coming — the list of the spools was empty
because the device was asking a place that is not Bambuddy.

A fetch is a question now, and a question writes nothing. The rule of what a
fetch uses (the address that is written in the page, or the one the device
knows when the field is empty; the key the device knows when the field is
empty) is a rule of its own, away from the network, and it is tried without a
device (`test/native/materials_source_test.cpp`).

### B22 — The test of a section is honest and does not send the browser away — **done**

The test of a section held the room of the chip for the whole test, and a
question to the instance of Bambuddy takes twenty seconds and more. The page
waited eight seconds for that room and then **closed the connection of the
browser** in the middle of its question: the browser said that the page of the
setup was broken.

The test holds the room only while it is asking, and the page waits for it
instead of being closed.

The words of the answers were honest in the details and misleading in the
whole. A number was given instead of its name (502, 404, 401), an empty field
of a secret was read as "nothing" instead of "what the device knows", a
certificate that could not be tried was told as a failure of the certificate,
and an answer of 0 — the answer of a printer that took the device — was the
answer of a device that had not tried yet. All of that is fixed, and the
wording is in the page itself.

### B23 — An empty field does not turn the device into another source — **done**

The page of the setup showed the source of the status as a list of radio
buttons, and the save wrote the source of the radio that was chosen — **even
when no radio was chosen at all**. An empty source is the printer, because a
name that is not known is the printer.

So a browser that sent no radio — a page made by an older version of the page,
a program that asks the page of the device, a form that was sent without its
radio — turned a device that was reading the status of BambuBuddy into a
device that talks to the printer. The MQTT of the printer took the room of the
chip for its handshake, the page could not be written ("the page could not be
written"), the name of the instance could not be found, and the connection of
the instance died.

An empty field now keeps what the device knows. The rule is in
`src/xtouch/provision_form.hpp` and it is tried on the host by
`test/native/provision_test.cpp`.

### B24 — A change of the place of the status makes the device restart — **done**

The device holds **one** secure connection at a time (see
[docs/TLS-MEMORY.md](TLS-MEMORY.md)), and the second handshake after the heap
of the chip has been broken up does not come out well. A change of the source
of the status or of the address of the instance has to make a new connection,
so the device **restarts** instead of changing the connection while it is
running. Every other change is applied at once, and the device goes on.

The rule is in `src/xtouch/settings_policy.hpp` and it is tried on the host by
`test/native/settings_policy_test.cpp`.

### B25 — The list of the printers of the account fits in the room — **done**

The test of the section `status` read the list of the printers of the account
into a room of two kilobytes, and the answer of the instance is seven hundred
bytes **for one printer** — thirty fields and more for each one. The room was
too small, the answer came back with "no room", and the test said "BambuBuddy
answered with no printer": the page said that the status could not come from
the instance, while the device was reading it every minute.

The list is read through a filter that keeps the number and the serial of every
printer and nothing else. The reader is in `src/xtouch/printers_list.hpp`, it
is used by the device and by the test, and it is tried on the host by
`test/native/printers_list_test.cpp` — with the answer that the instance
really gave.

### B26 — The printer talks and the page comes whole — **done**

Two things were broken at the same time, and both of them looked like the
fault of the library of TLS.

**The printer went quiet after a few seconds.** The device was connected, the
broker answered, and the reports stopped. The cause was not the TLS and not
the MQTT: the network of the chip copies **every** message it sends into a
piece of **1536 bytes**, whatever the size of the message is
(`LWIP_NETIF_TX_SINGLE_PBUF` of ESP-IDF), and the memory of the chip was in
pieces — the biggest piece fell to 356 bytes at the very moment the data of
the broker began to arrive. The room of the pieces of the network (the slow
memory of the clock of the chip) and the room of TLS keep that number above
the wall.

The size of the room of TLS was the other half of it: a room of 53 248 bytes
is carved out of the **biggest piece** of the chip, and the radio of the chip
then breaks the leftover differently (20 468 bytes in one piece instead of
42 996). The room is **49 152** bytes now, and the printer reads nineteen
messages a second for as long as it is asked to.

**The page of the setup came half way.** The page holds the lock of the room of
the chip for the whole handshake of the browser, the printer is not read
during that time, and a printer that is not read closes its window: the
window of the device went down to 0, 16, 27 and 281 bytes and the broker
stopped sending. There are **two** locks now: the lock of the room of the
chip and the lock of the connection to the printer. The printer keeps talking
while the page holds the room.

The page comes whole now: **eight fetches out of eight**, every one of them
of the 27 166 bytes of the page, with the printer connected and no crash.

The whole story is in [docs/TLS-MEMORY.md](TLS-MEMORY.md), with the
measurements and with the theories that were measured and are **not** the
reason.

### B27 — The device says the truth about the certificate of the user — **done**

The device has been seen with a certificate of the user in the folder and a
certificate of the user that **cannot be read**: the folder of the device says
that the file is there, and the file cannot be opened. The device said "the
device has a certificate of the user" and went on without checking the
printer.

The file is read back after it is written, a file that cannot be written over
a broken file is cut away and written again, and a certificate that cannot be
read is **not** a certificate: the device says so in the log and in the page
of the setup.

### B28 — The message of the MQTT does not write past the end of its buffer — **done**

The buffer of the message of the MQTT grew in **sixteen bits**, and the sum of
the size of the buffer and of half of itself went over them: the buffer was
made **smaller** while the message was still being written, and the message
was written past the end of it. The device stopped with `Guru Meditation
Error: Core 1 panic'ed (LoadStoreError)`.

The length and the size are kept in the whole numbers of the machine now, and
a message that does not fit in 65 535 bytes is thrown away instead of being
read in half.

### B29 — The device never talks to a thing without checking its certificate — **done**

The device went on without a certificate when the certificate of the user was
missing or could not be read: it talked to the printer and to the instance of
BambuBuddy over a connection that **nobody was checking**. A connection that
is not checked is a connection that anybody may read and anybody may write
to, and the device has the key of BambuBuddy and the commands of the user to
say over it.

The rule is now in `src/xtouch/certificate_policy.hpp`: the firmware that
ships has **no try without a certificate** in the order of the certificates, a
certificate that is missing takes the certificate of the connection away
(`setCACert(NULL)`, and not `setInsecure()`), and the device says why:

* the printer: "THE CERTIFICATE WAS REFUSED — THE PRINTER DID NOT TAKE IT.
  SCAN THE CODE TO GIVE IT.";
* the instance: the page of the setup says that the device does not talk to
  the printer until it has a certificate it trusts, and it offers the field
  where the certificate of the user is given.

The try without a certificate is left for the **bench of the test**
(`XTOUCH_ALLOW_UNCHECKED_TLS`), which talks to a printer of the test whose
certificate is not known. It is never set in `platformio.ini`.

The rule is tried on the host: `test/native/certificate_policy_test.cpp`.

### B30 — The plate of the objects on the screen of the device — **done**

The panel of the objects of the plate said that an object was chosen, but the
plate itself did not tell the user **what** was going to happen: the object
that the user has touched was the same colour as the others, and the word of
the button that reads the plate again was **cut in half** by a button that was
too narrow for it.

The objects are red now:

| the object | the colour of the object | the colour of the edge |
|---|---|---|
| the one the user has touched | red (0xd32f2f) | white — it can still be given up |
| the one the printer has skipped already | red (0xd32f2f) | dark red (0x7a1a1a) — it cannot be taken back |
| the one that is not touched | grey | muted |

The button of RELOAD is 68 pixels wide and its word is 61 pixels wide in the
font of the panel: the word is whole and it is in the middle of the button.

The picture of the screen of the chip can be taken **without the network**:
the pieces of the screen are written to the serial port when the build says so
(`XTOUCH_DEBUG_SCREEN_DUMP`), band by band, and the machine that is beside
the device puts the pieces together into a picture
(`tools/host/screen_dump.py`). The line of the serial port of the chip goes at
115200 and no faster: the core of the chip ignores the error of the divider of
the baud, and the line then carries nothing that can be read.

**Measured on the device.** The picture of the real chip (97 % of the pixels)
shows the object that the user has touched in red with a white edge, the
object that the printer has skipped already in red with a dark red edge, and
the object that is not touched in grey. The word of the button of `RELOAD` is
whole: every one of its six letters is drawn, 31 pixels wide in a button of 68
pixels. The first picture was only 56 % whole, and the reason was the **reader**
and not the device: the reading of one line at a time reads one byte per call
of the system, and the driver of the line threw away what the machine did not
take in time. The reader takes the line in one go now
(`tools/host/reset_watch2.py`).

The steps are in [BRING-UP.md](BRING-UP.md) (§6.1).

### B31 — The page of the setup opens after the printer connected — **done**

The page of the setup opened the **first** time and not after. The open
connection of the printer left the biggest piece of the memory of the chip at
**2292 bytes**, and the handshake of the browser could not be made in that
memory: every browser after the printer connected waited ten seconds and was
sent away, and the printer itself could not make the connection again.

The portal now puts the printer **on hold for the whole visit** of a browser:
the connection of the printer is closed, the memory of the chip that it kept is
free, and the handshake of the browser is made in the memory that is free. The
printer is made again when the browser is gone, so that only **one** connection
of TLS lives in the memory of the chip at a time. The hold is the counted hold
of the printer that the questions to the internet already use
(`xtouch_client_lock_hold_printer`).

**Measured on the device.** The browser that came while the printer was
connected was put on hold at the moment it came ("The connection with the
printer is put on hold"), and the page of **27 239 bytes** was served in
**4.2 s** — and not the ten seconds of the wait that ended in nothing.

The measure and the reason are in [TLS-MEMORY.md](TLS-MEMORY.md), under *The
page that would not open after the printer connected*.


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

---

## B32 — The commands of the page of the setup reach the printer

**Wanted by:** the user of the device, who sets the filaments and the material
from the page of the setup.

### What

The chip holds **one** secure connection at a time (B31): the printer is put on
hold while a browser is on the page, and it is made again when the browser is
gone. So a command of the page — the filament of a slot, the material, the
light — **cannot reach the printer while the page is open**. The command is left
to the main loop of the device, the main loop tries to send it over the
connection of the printer, and the sending fails because the printer is on hold.

The page says all the same that the command went: the page of the filament says
that the filament "was written to the printer", and the answer of the page is
made from the fact that the device *took* the command, and not from the fact
that the printer *heard* it. A button that changes when nothing happened is a
lie, and the user has to know.

This was true before B31 as well — the page only opened while the printer was
not connected, so the command failed as well — but B31 makes the page open at
every time and the printer silent for the whole visit, so the command now fails
in a steady way and the page has to tell the truth about it.

### Done when

- The page does not say that a command was written to the printer when it was
  not. The choice is between:
  - **the queue**: the command is kept and is sent when the printer is made
    again after the browser is gone, and the page says that the command is kept
    and will be sent to the printer; or
  - **the honest refusal**: the page says that the printer is put on hold for
    the page, that the command did not go out, and that the user has to use the
    screen of the device or open the page again when the printer is reachable.
- The truth is measured on the device: a command of the page that did not go out
  is not said to have gone out, in the log and in the page.

---

## B33 — The own network of the device does not run dry of memory

**Found by:** the measure of the device, in the week of the second AMS unit
(the path was walked when the radio refused to start and the device opened
its own network).

### What

When the device cannot join the network of the user, it opens its own
network (the page of the setup says so, and the QR code on the screen joins
it). The measure of the chip showed what happens there: **44 820 bytes of
memory free and then 152 bytes, in two tenths of a second** — and the device
stopped ("the device was told to stop", the heap left at 152 bytes) and
started itself again, in a loop, for as long as the network of the user is
away.

The device must go on being a device when it has no network: the own network
is the way the user gives the device a network, and a device that stops in a
loop on the way cannot be given one.

### Done when

- The own network is opened and the page of the setup is served, with the
  memory of the chip in one piece or with the rooms of the chip, for as long
  as the network of the user is away — measured: the device does not stop and
  does not start again.
- The place where the memory runs dry is named in the log, and it is taken
  from a room of the chip or at the start of the device, as the rule of
  docs/TLS-MEMORY.md asks.

---

## B34 — A printer that is set up after the start is reached after the start

**Found by:** the reading of the code while the task of the try was being
sized (the week of the second AMS unit).

### What

The task of the try at the printer is made in the setup of the MQTT, at the
start of the device, when the printer is known. When the printer is **not**
known at the start and the user sets it up later with the page of the setup,
the setting asks for a try at once — and there is no task to make the try:
the printer is not reached until the device starts again.

### Done when

- The printer that is set up after the start of the device is reached without
  a restart, or the page says plainly that the device starts itself again for
  it (the device does restart for a change of the place of the status —
  docs/TLS-MEMORY.md — so the plain way may be the right one).

---

## B35 — The socket of the device hears nothing after the handshake

**Found by:** the measure of the device and of the computer against the
bridge, in the week of the second AMS unit (the hunt of the comms that would
not stay made).

### What

The device makes the connection with the bridge of the printer: the TCP
connect, the handshake of TLS and the CONNACK of MQTT all work, at every
start of the device. Then the socket of the device hears **nothing**: the
reading waits and says "nothing" (the select of the wrapper times out, the
question of the room of the socket says 0 bytes), and the report of the
printer never comes — while the bridge pushes the whole report (thirteen
thousand seven hundred bytes) **every second** to every other client.

The bridge was watched from the computer with `tools/host/bridge_observe.py`
and it is healthy: the whole report every second, the answer of the ping in
a millisecond, the answer of the version, the connection that never closes —
to a client of TLS 1.2 and of TLS 1.3, with a room of four kilobytes (smaller
than the window of the device), with the name of the device and its commands,
and in the same window in which the device heard nothing (29 reports to the
observer, none to the device).

What is known about the device in the same window:

- the handshake of the device works: about five kilobyte of records come in
  (the certificate, the finished, the ticket of the session) — the reading of
  the device works at that moment;
- the device sends after the handshake (the subscription, the commands, the
  ping — the counter of the bytes that went out grows), and the pings get no
  answer, so the library of MQTT cuts the connection at twenty seconds;
- the device is not reachable from the computer at all: the computer cannot
  ask the device for its address (no answer to the question of the address),
  although the device and the bridge are on the same network of the user;
- after a few connections that die, the TCP connects of the device time out
  (ten seconds, no answer), for minutes at a time, and then work again;
- the heap of the chip is in bits while the printer is connected (44 thousand
  bytes free and 236 to 2 400 in one piece), and the window of the device is
  5 760 bytes.

The places left for the hunt: the router of the user (it stops answering for
the device, and it may stop forwarding for it), the bridge (a connection that
is cut in a strange way may leave it in a state for that client), and the
radio of the device (the reading that works at the handshake and stops after
it).

**The device does not stay deaf any more.** The watch of the deaf link
(main.cpp) sees the made radio and the silence of two minutes and a half: it
says in the log the strength of the radio, the beats of the task of the
network of the chip and the heap, it asks the radio for the network again
(the configuration is not touched), and one minute later it starts the device
again if the printer did not come back. The task of the network of the chip
is asked of itself every second (the heart): a heart that stops says the task
is held, and a heart that goes on with the socket empty says the device does
not receive the frames of the network. The log of the next deafness names the
place.

The old watch of the network (xtouch_wifi_keep_alive) only acts when the
radio says it left the network, and the deaf device says that it is made —
that is why the new watch looks at the silence of the printer and not only at
the radio.

### Done when

- The device reads the report of the printer every second (or at the pace of
  the bridge) for as long as the bridge pushes: the log of the device shows
  the reader of the message at that pace, and the status on the screen moves.
- The connection stays made for minutes (the ping is answered, the quietness
  does not cut it), and the connects of the device do not time out.
- The place of the fault is named: the router, the bridge or the device — with
  the measure that says so.

---

## B36 — The settings of the device are not kept

**Found by:** the log of the device, in the week of the second AMS unit (the
write that came with the number of the AMS units).

### What

When the number of the AMS units changes, the device keeps the new number in
the settings, and the settings are written to the file:

```
[XTouch][SD] Writting JSON file: /xtouch/settings.json
[  E][Preferences.cpp:96] remove(): nvs_erase_key fail: brokerPassword NOT_FOUND
[  E][vfs_api.cpp:301] VFSFileImpl(): fopen(/littlefs/xtouch/settings.json) failed
[XTouch][SD] Failed to write json file: /xtouch/settings.json
```

The write fails (`fopen` of the file under `/littlefs/`), so the settings are
**not kept**: what the user changes with the page of the setup, and what the
device learns (the number of the AMS units), is gone at the next start. The
reading of the file works at the start (the file is read), so the file and the
folder are there — the write takes another path (`/littlefs/` in front of the
path that works for the reading).

### Done when

- The settings that the page of the setup stores are there at the next start
  of the device, measured: the number of the AMS units (or a setting of the
  page) is kept without the device being told again.
- The write is made once and the log does not carry the failure.
