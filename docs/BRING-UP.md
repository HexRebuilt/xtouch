# Bringing the device up — the checklist for the first hands-on test

Everything in this list was checked on the host before the device was in a
hand: the tests of the framework, the tests of the parsers, the harness of the
screen and the builds of the firmware. What is left is the part that only a
real device can show: the glass, the touch, the radio and the printer.

The list is in the order of the first boot. Every step says what to do, what
to look at and what to do when it does not work.

---

## 0. What to put on the device

Two builds are made. They hold the same program; they differ in the way the
device updates itself.

| Build | Program | Update | Use it when |
|---|---|---|---|
| `xtouch28-ota` | 1.875 MB in each of two places | The device updates itself over the air | The normal case |
| `xtouch28-full` | 3 MB in one place | The device is flashed over USB | A feature does not fit in the small build |

The files are in `dist/<build>/`:

- `webusb/` — the page that flashes the device over USB from a browser
  (ESP Web Tools). The build publishes it on the address of the page of the
  project.
- `ota/` — the program of the device and the list of the updates.
- `fw/` — the plain `.bin` for `esptool`.

The device that is already on the printer can be flashed over USB:

```sh
pio run -e xtouch28-ota -t upload
```

The first flash of a device with a blank chip needs the offsets of the
partition table and the bootloader: the `webusb` folder has them
(`partitions.bin`, `bootloader.bin`).

**Never erase the flash of a device that is set up.** The network of the
device, the code of the printer, the account of the cloud and the name of the
access point of the device live in the NVS of the chip (`0x9000`), and the NVS
is gone with `erase_flash`:

```sh
# This throws the network and the secrets of the device away:
esptool.py --chip esp32 erase_flash
```

Only write the pieces that hold the program:

```sh
esptool.py --chip esp32 --port /dev/cu.usbserial-140 --baud 460800 write_flash -z \
    0x1000 dist/xtouch28-ota/webusb/bootloader.bin \
    0x8000 dist/xtouch28-ota/webusb/partitions.bin \
    0xe000 dist/xtouch28-ota/webusb/boot_app0.bin \
    0x10000 dist/xtouch28-ota/webusb/firmware.bin
```

`0x9000` (the NVS) and the place of the filesystem (`0x3D0000` in the build
with the update over the air, `0x310000` in the other one) are not in that
list, so the device keeps everything it knows and comes up on the network it
was on.

A device that has to start over is set up again through the portal: the
network and the printer are written in the page of the portal and the device
restarts by itself.

---

## 1. The first boot: the access point of the device

The device has no network, so it opens one of its own.

**What to look at.** The screen of the introduction turns into the screen of
the setup of the device:

- `NETWORK` — the name of the network of the device (`XTouch-` and four
  characters that the device drew when it was set up, e.g. `XTouch-GLKM`),
- `PASSWORD` — the password of that network (also drawn at the same time),
- `THEN OPEN` — the address of the device on its own network (`192.168.4.1`),
- the address of the portal (`https://192.168.4.1/`), written out so it can
  be copied,
- a **QR code with the network of the device and its password**. The code is
  the usual `WIFI:` code of a phone, so scanning it joins the phone to the
  network of the device. It does **not** open the portal: the address of the
  portal is on the screen.

The name and the password are drawn once and kept in the memory of the chip,
so they do not change from one boot to the next. They are not made out of the
address of the chip: a device of somebody else cannot guess them.

**What to do.** Scan the code with the camera of the phone (or type the
network and the password by hand), join the network of the device and open
the address of the portal. The browser warns that the certificate of the
device is not trusted — the device made the certificate for itself, so it
cannot be anything else. Go on.

**What to look for.** The page of the portal opens with:

- the field of the network of the user, empty or filled in with the network
  the device knows,
- **a search and a list of the networks around the device**. The device
  looks for them while it has no network of its own — the radio is carrying
  nothing then — so the list is there when the page opens; the strongest
  network comes first and the strength of the signal is written next to the
  name. Choosing a network puts its name in the field above; a network that
  is not in the list can still be typed there. When the device is already on
  the network of the user, the radio carries the connection of the printer and
  the list is only made when the user asks for it with the link under it,
- the field of the password of the network — **always empty**, the device
  never shows it again,
- the field of the host of the printer, the field of the code of the printer,
  the field of the serial and the field of the model,
- the account of the cloud: the region, the email, the password (always
  empty) and the list of the printers of the account,
- a button to forget the printer of the account.

**When it does not work.** The QR code is the network of the device and its
password, so scanning it joins the phone to the network of the device. The
address of the portal is on the screen under `THEN OPEN`; open that address
in the browser of the phone. If the phone cannot join the network, check the
password on the screen: it is written with the name of the device and it
does not change from one boot to the next. If the list of the networks is
empty, the device has not found any yet: wait a moment and open the page
again, or type the name of the network by hand.

### 1.1 The page of the portal is a page of sections

The page is **not a walk**. Every part of the setup is a section, and every
section can be opened at will: the menu at the top of the page is a list of
links, and a touch on one of them opens that part and nothing else.

| Section | What is in it |
|---|---|
| `network` | the list of the networks around the device with a search, the name of the network and its password |
| `printer` | the host, the code, the serial and the model of the printer, the account of the cloud and the printer of the account |
| `status` | the source of the status and the fields of that source |
| `filament` | the address of Bambuddy and its key, the slots of the AMS of the printer, and the kind, the profile and the colour of every slot |
| `updates` | the place of the updates and the way out of the cloud |

The section that is open is in the address of the browser:
`https://192.168.0.83/#filament` opens the part about the filaments, and the
button of the browser that goes back goes to the section that was open before
it. The walk used to send the browser back to the beginning of the pairing,
which is of no use to anybody: the user who wants to add a Bambuddy opens the
section `filament` and comes back to the page he was on.

**The save is always there.** The button `Save and restart` is at the foot of
every section, and it sends the whole form: the sections are parts of one
form, so the page saves everything that is in it, whichever section is open.

**The page shows the device that is running.** The page is not read from the
files of the settings alone: the source of the status, the address of Bambuddy
and the fields of the printer are shown as the device has them **now**, in the
memory of the chip. The device runs on the settings that are in its memory, and
a page that shows an old file is a page that lies: the user pressed SAVE, and
the page wrote the source that was shown over the source that was working — and
the status of the printer stopped coming.

The save writes the memory and the file together, so the two cannot be apart
any more. The secrets are not shown and not written by the page: an empty
field of a secret keeps the secret that the device knows.

**The fields of the source of the status.** The section `status` shows the
source of the status as a list of radio buttons, and the fields of the source
that is chosen — and only those fields. The fields of the other sources are
hidden, so the page does not show a field for a source that is not in use.

**The screen of the device has a page of its own.** It is at
`https://192.168.0.83/mirror`. It is not a section of the setup: it is a
picture of the device and not a part of the setup.

A browser that does not run scripts shows every section at once, and the page
still works: the form is one form and the save button sends everything. The
picker of the filaments is the one part that needs the scripts, so a browser
without them is offered the old page of the slots (`/ams`), which does the
same thing.

Every choice in the page is a **list of radio buttons**, never a drop-down: a
drop-down on a phone hides the choices behind a touch, and the user has to
open it to see what is there.

**The picture of the printer.** The second step has a button `READ THE
PICTURE`: the phone reads a picture of the label of the printer and fills in
the host, the code, the serial and the model with what it finds. The picture
**never leaves the phone** — the reading happens in the browser of the phone,
not on the device.

The reader is a program of the internet (Tesseract.js), so **the phone needs
internet for it**. The page says so when the reader cannot be fetched, and
every field can be typed by hand. The device itself never sees the picture
and never needs internet.

**How the page goes out.** The page is written to the browser as it is built:
the page of seventeen kilobytes does not fit beside the connection of the
browser in the memory of the chip. The pieces are gathered in a buffer of two
kilobytes before they go out, so the page is a handful of records of TLS and
not two hundred small ones.

**How fast the page opens.** The page opens as soon as the device is on the
network. The chip holds **one** secure connection at a time, so the printer is
put on hold while a browser is on the page and is made again when the browser is
gone: the page and the printer do not talk at the same time, and the page does
not wait for the printer to be made.
The one thing the page used to wait for was the look for the networks around
the device. **The radio cannot receive anything while it is looking around**,
so the look took the radio away from the browser that was already waiting for
an answer: the page came after the look was over, and every page after it took
two seconds.
The look around is now only made when the radio is carrying nothing:

- the device has **no network of its own**: it opens one, the radio carries
  nothing, and the look is made right away. The user needs the list to give
  the device a network.
- the device **is on the network of the user**: the radio carries the
  connection of the printer, so the look is only made when the user asks for
  it with the link under the list. The page opens at once, with the network
  the device is on in the field.

| The time | What it is |
|---|---|
| about two seconds | the handshake of TLS: the device has to make a lot of maths for it |
| the rest of a third of a second | the page itself goes out in ten pieces |

The page opens in **two and a half seconds** when the connection of the
printer is quiet, and in **about four seconds** when the printer is connected:
the printer is put on hold for the handshake of the page, and the page is
served in the memory of the chip that the hold frees (measured: the page of
27 239 bytes in 4.2 s while the printer was connected).

Before the printer was put on hold, the page opened the **first** time and not
after. The open connection of the printer left the biggest piece of the memory
of the chip at **2292 bytes**, and the handshake of the browser could not be
made in that memory: every browser after the printer connected waited ten
seconds and was sent away. The printer was made again when the browser was
gone, so that only one connection of TLS lives in the memory of the chip at a
time. The measure and the reason are in [TLS-MEMORY.md](TLS-MEMORY.md), under
*The page that would not open after the printer connected*.

**The machine that is beside the device cannot always reach the device.** The
device is a client of the wireless network of the router, and the machine of
the bench is often on the **wire** of the same router. Many routers keep the
clients of the wire and the clients of the radio apart from one another
(the setting is called *client isolation* or *AP isolation*), and the machine
then cannot even ask the device who it is:

```sh
# The answer is 000 and the address of the device is not in the table of the
# neighbours:
curl -sk -m 5 https://192.168.0.83/
arp -an | grep 192.168.0.83
```

Nothing is wrong with the device: a phone on the **wireless** network opens the
page at once. The ways out are the phone, the setting of the router, or a
machine that is on the same wireless network. The address of the device is on
the screen of the setup, under `PAGE`.

### 1.1.1 The filament of the slots (the section `filament`)

The section holds the **address of Bambuddy and its key** as well as the slots
of the AMS of the printer. The address is the place where the list of the
materials of the user comes from; the button `REFRESH` asks Bambuddy for the
list again, which is wanted after a new spool has been added to it.

The slots are a list of choices, and the choice is made **in the same page** —
there is no other page to go to:

1. the **slot** itself, with the colour it has now,
2. the **kinds** of the material (a page of them at a time),
3. the **profiles** of the kind that is chosen (a page of them at a time),
4. the **colours** of the profile (a grid of them).

The choices come from the device as JSON (`GET /ams/list`) and the page draws
them as radio buttons, so the page and the device always show the same list.

The choice is written to the printer as soon as it is made: the device holds
it until its next turn in the loop and then sends the command to the printer.

**The page does not lie about the command.** The chip holds **one** secure
connection at a time, and the printer is put on hold while a browser is on the
page (above). A command made from the page therefore cannot always reach the
printer at that moment: the device **keeps** the command and sends it as soon
as the printer is reached again — usually seconds after the request of the
browser is done — and the page says so plainly: *"The filament is kept; the
printer will get it as soon as it is reached again."* The page says *"was
written to the printer"* only when the command really went. The rules of the
kept row (the order, the replacement of a slot that waits, the full row) are
tried without a device (`test/native/pending_filament_test.cpp`,
`src/xtouch/pending_filament.hpp`).

The colour of a filament is drawn as a **square of that colour** next to the
name, so the white, the black and the grey can be told apart — a name alone
is not enough on a small screen.

**The slots of the section are the slots of the printer.** The list comes from
the model of the printer, and the model is filled by the source of the status:
the slots of the section are the slots that the printer says it has, with the
filament and the colour that are in them. When the source of the status has
not answered yet, the device does not know the slots, and the page says so
plainly instead of showing a list of nothing that says "choose one".

**The spools of the user may be none.** The list of the spools of the user
comes from the account of Bambuddy, and an account may hold no spools at all.
The page says so plainly: *"The account of BambuBuddy holds no spools of its
own. The filaments of the printer are in the slots above."* The button
`FETCH THE SPOOLS NOW` asks Bambuddy for the list again, and it uses the
address that the device knows when the field of the address is left empty —
the user does not have to write the same address twice.

**A fetch never writes the settings.** Asking Bambuddy for the list of the
spools is a question, and a question does not write anything: the address and
the key that the device uses are not replaced by the ones that were typed in
the page. A fetch that wrote the settings could break a source that works
without the user having asked for it — and it did: the list of the spools was
empty because the address of the instance had been replaced by an address that
was only being tried. The rule is a rule of its own, away from the network, and
it is tried without a device (`test/native/materials_source_test.cpp`).

### 1.1.2 The screen of the device (the page `/mirror`)

The page `/mirror` shows the screen of the device **as it is**, in the size it
has (320 by 240 pixels). The device draws its screen in pieces, and every
piece is sent to the browser as it is drawn: the piece says where it is on the
screen and carries the colours of its pixels, and the browser puts the pieces
together in a canvas of the size of the screen. The letters of the device are
the letters of the browser.

It is a **picture**: the page cannot touch the device, so the light of the
chamber and everything else that is touched is done on the device itself.

The room for the pieces is made **on demand**: it is only asked for when a
browser asks for it, and it is given back when the browser goes away. It is a
room of eight kilobytes — two pieces of the screen — and the printer has the
room of the chip that is left. The portal serves **one visitor at a time**, so
the watch of the screen holds the portal while it lasts. The screen of the
device keeps working all the time in every case — the watch does not take the
memory of the screen.

When a piece does not fit (a browser that reads too slowly), the piece is
dropped and the device is asked to draw the screen again, so the browser gets
a whole picture in the end.

**The address of the section.** The section that is open is in the address of
the browser: `https://192.168.0.83/#filament` opens the part about the
filaments at once, and the address follows the section when the user walks
through the menu. A phone may be sent straight to a part of the setup.

**The shape of the stream.** The stream is a row of messages. Every message
has a head of twelve bytes and, for a piece, the colours of its pixels:

| Byte | What it is |
|---|---|
| 0 | the kind: 1 = clear the canvas, 2 = a piece, 3 = the browser is still there |
| 1 | the flags: bit 0 = the colours come in runs |
| 2-3 | where the piece is on the screen, from the left |
| 4-5 | where the piece is on the screen, from the top |
| 6-7 | how wide the piece is |
| 8-9 | how high the piece is |
| 10-11 | how many bytes of colours the piece carries |

The colours of a piece are either the colours themselves (two bytes for every
pixel, red in the highest five bits, green in the six in the middle and blue
in the lowest five) or the colours **in runs**: the length of the run (one
byte, so at most 255 pixels) and its colour (two bytes). The screen of the
device is mostly flat, so the runs are much shorter: a band of the screen
comes down from 3 852 bytes to about a hundred.

The runs matter. The radio of the device has one pipe and the connection of
the printer has to get through it as well: a screen of raw colours is a
quarter of a megabyte, and the browser that cannot be fed at that speed gets a
picture with holes in it. A whole screen in runs is a few kilobytes.

### 1.1.3 The light of the chamber is in the settings of the device

### 1.1.4 The certificate of the user (the section `printer`)

The section `printer` holds a field for **the certificate of the user**. It is
the certificate of the CA of his own Bambuddy — the `ca.pem` that Bambuddy
gives to the slicer, the same one for every printer that Bambuddy fronts. It
is not a secret: it is the public half of a promise, so it lives in the file
of the device and not in the store of the secrets.

The certificate is given with the button `GIVE THE CERTIFICATE` (the file is
picked on the phone or on the computer) and taken away with `FORGET IT`.

**What it changes.** The device used to take every certificate for the right
one when it talked to the printer. With the certificate of the user, the
device checks the certificate of the printer against it, and against **nothing
else**: the certificates of BambuLab are in the chip already, for the cloud and
for the service of Bambu, and they stay there. The certificate of the user is
used **instead of** the default for the things of the user — the printer and
the instance of Bambuddy — and a thing that does not take it is asked without
it, so the device keeps working.

**The page says what happened.** Under the field there is a line that says
what the device knows:

- `The device has your certificate (MIIC7j...).` — the certificate is with the
  device. The first line of the certificate is written down, so the user can
  tell at a glance whether it is the certificate he meant to give.
- `The printer took it.` — the printer proved who it is with a certificate
  signed by the certificate of the user.
- `The printer did not take it: the device went on without it.` — the printer
  does not know that certificate. The device asks it without the certificate
  and keeps working.
- `Your BambuBuddy has a certificate of its own: your certificate is not used
  for it.` — the instance of Bambuddy is a server of the internet with a
  certificate of its own, which is often the one of a public house. The
  certificate of the user is for the printer that Bambuddy fronts.

**The name of the certificate.** The core of the chip asks the certificate of
the thing for the **address** of the thing. The certificate of a printer
carries the **serial** of the printer in it, and not the address of the
network, so a good certificate was refused for a name that was not in it. The
device asks now for the serial of the printer, and, when the certificate
carries another name, it learns the name from the certificate itself and asks
again with it. The certificate is always checked in the question that counts:
the name is a word and not a proof.

Measured on the device with the certificate of Bambuddy:

```
The printer takes the certificate of the user.
```

and the line of the page says `The printer took it.`

**The certificate is read back.** The file of the certificate is read after it
is written, and a file that cannot be read is not a certificate: the device
says so and goes on without it. A certificate that cannot be written over a
broken file of the chip is cut away and written again. The page never says
that the device has a certificate of the user when the file of the device
cannot be read.

### 1.1.5 The test of a section

Every section of the page has a button **TRY THIS SECTION**. The button asks
the device to check the settings that are in the page — the ones that are
typed in, not the ones the device has stored — and the answer comes under the
button.

The test of the section `printer` says, for instance:

```
The address of the printer is 192.168.0.205.
The access code has eight characters.
The printer answers at 192.168.0.205:8883.
The device has the certificate of the user (MIIC7j...).
The printer takes the certificate of the user.
```

The answer is honest about **what** is wrong: a thing that refused the
certificate, a thing that is not there at all, and a device that did not have
the memory for the question are three different things and are told apart.

The test is made in the background, because the instance of Bambuddy can take
twenty seconds to answer, and the page asks and waits.

**An empty field is what the device knows.** The page does not show the secrets
(the key of Bambuddy, the password of the broker, the password of the network),
so those fields are empty when the page opens. An empty field means *the device
knows it already*, and the test uses the secret of the device. The same goes
for the address of Bambuddy: a field that the user has emptied asks about the
address that the device knows, and not about nothing. A test that says "there
is no address of Bambuddy" while the device has one is a test that lies.

**The numbers are said by their name.** The answer of Bambuddy is not "the
number 502" but "the instance is in trouble"; a 404 is "the address is not an
address of Bambuddy"; a 401 is "BambuBuddy does not accept the key". The
account of Bambuddy that holds no spools of its own is **not a fault**: the
filaments of the printer are in the slots of the printer, and the test says so.

**The browser is never sent away.** The test holds the room of the chip only
while it is asking, and the page waits for that room instead of being closed.
A test that took twenty seconds used to close the connection of the browser in
the middle of its question, and the browser said that the page of the setup was
broken.

**The certificate of the printer.** The question of the certificate of the
printer wants a secure connection of its own, and the chip has room for one at
a time. When the device is talking to the instance of Bambuddy, the question is
not made, and the test says so:

```
The certificate of the printer was not tried: the device is talking to the
instance of Bambuddy, and the memory of the chip does not have room for two
secure connections at the same time.
```

That is not a fault: while the status comes from the instance, the printer is
not asked over MQTT at all, and the certificate of the printer is not needed.
When the device talks to the printer over MQTT, **that connection is the
question of the certificate**, and the test says what it found.

The light of the chamber is **not** on the page of the setup. It is a command
for the printer and not a setting of the device, so it belongs to the day and
not to the setup: the bulb is in the **settings** of the screen.

There the bulb shows the state the **printer** reported (`lights_report`), not
the state the button would like: the printer is the only one that knows. The
bulb is red when the printer is away, because the command cannot go out.

See [§8.2](#82-the-light-of-the-chamber).

### 1.1.6 The rules of the save

The button of the save sends the whole form, and the device has to decide what
it does with it. There are three rules, and the two of them that decide are in
`src/xtouch/settings_policy.hpp` — a rule that is away from the network can be
tried on the host.

**An empty field keeps what the device knows.** The page shows the device that
is running, so a field that is empty is a field the device has already
answered. This is the rule of the source of the status in particular:

> A browser that sends no radio at all — a page that was made by an older
> version of the page, a program that asks the page of the device, a form that
> was sent without its radio — must not turn the device into another source.

The source that was written here without this rule was the printer itself,
because a name that is not known is the printer. A browser that sent no radio
turned a device that was reading the status of BambuBuddy into a device that
talks to the printer, and the status of the printer stopped coming without
anybody asking for it. The rule is in
`src/xtouch/provision_form.hpp` (`xtouch_form_build_settings()`).

**A change of the place of the status makes the device restart.** The *place*
of the status is the source of the status and the address of the instance of
BambuBuddy. When either of them changes, the connection to the instance has to
be made again — and the chip has room for **one** secure connection at a time
(see [TLS-MEMORY.md](TLS-MEMORY.md)), and the second handshake after the heap
of the chip has been broken up does not come out well. So the device **restarts**
instead of changing the connection while it is running:

```
The settings were stored, restarting
```

Every other change is applied at once, and the device goes on: the network, the
fields of the printer, the filaments, the place of the updates. The restart is
only for the place of the status.

**A fetch never writes the settings.** The page asks the device for the list of
the spools, for the objects of the plate, for the list of the printers. Those
questions carry the address of the instance and its key, so that a user can
look at another instance without changing the device — and **nothing that
comes back from a question is written into the settings**. The settings are
written by the save of the page and by nothing else.

### 1.2 The device is already on the network of the user

When the device reaches the network of the user, the portal is on the address
of the device there and not only on the address of its own access point:

```
[XTouch][Provision] The portal is ready at https://192.168.0.83/
[XTouch][Provision] The portal is also on the network of the device: https://192.168.4.1/
```

The screen of the setup changes with it:

- `NETWORK` — the name of the network of the user. **The password of that
  network is not on the screen**: it is a secret of the user and the screen can
  be looked at by anybody.
- `PAGE` — the address of the portal on that network,
- `CONFIGURE` / `IN THE BROWSER` — what to do with it,
- a **QR code with the address of the portal**. Scanning it opens the page in
  the browser of the phone; the phone does not have to join a network of the
  device first, because it is most likely on the same network already.

The password of the network of the user is only shown when the device has no
network of its own to offer — that is, when the phone has to join the access
point of the device first.

The screen of the setup is **one touch away** from the home screen: the mark of
the code in the top bar — the picture of a code between the mark of the camera
and the boxes of the filaments — opens the very same screen with the very same
code.

### 1.3 The network goes away and comes back

The network of the user may go away for a moment: the router may restart, the
access point may change or the radio of the device may lose the connection for
a moment. The device used to stay off the network for ever after that, and
the page of the setup could not be reached any more without pulling the plug
of the device.

The device now asks for the network again by itself, every ten seconds, with
the network it was told about:

```
[XTOUCH][CONNECTION] The network was left, the reason is 8
[XTOUCH][CONNECTION] The network "HexRebuilt-WiFi" was lost, the device tries to get back on it
[XTOUCH][CONNECTION] The device is back on the network with the IP: 192.168.0.83
```

The radio asks for the network by itself and says when it is there, so the
device does not wait for it: the screen and the rest of the device go on
working while the network comes back.

**The configuration of the network is never erased.** The device only gives
the network up for a moment and asks for it again, and the password of the
network stays in the store of the secrets. The NVS partition (`0x9000`) is
never written.

**What to look for.** After the network comes back, the portal answers on the
address of the device again — and on a new address if the router gave the
device a new one. The QR code on the screen of the device and the address in
the log follow the new address.

### 1.3.1 The radio is made and the device hears nothing

There is a failure the watch of 1.3 cannot see: the radio says that it is
made — no "the network was left" is said — and yet the device hears nothing:
the printer does not answer and the page of the setup does not load. The old
watch acts only when the radio says that it left the network, so a device
whose radio is made and whose ear is gone stays deaf for ever.

The device watches its own deafness now. When the printer is heard of no
more for two minutes and a half, while the radio is made and the printer was
heard of at least once since the start, the device says what it sees, asks
the radio for the network again — the configuration is not touched — and
starts itself one minute later when the printer did not come back:

```
[XTouch][Link] the printer is deaf: no report for 150 s; the radio is made
(the signal is -52), the task of the network of the chip beat 143 times (the
last ask said 0), the chip has 44820 bytes free and 2292 in one piece; the
radio is asked for the network again
```

The beats are the heart of the task of the network of the chip: a heart that
stops while the device is deaf says that the task is held, and a heart that
goes on while the socket is empty says that the device does not receive the
frames of the network. The log names the place.

### 1.4 The radio of the device does not go to sleep

The radio of the device goes to sleep between the beacons of the network when
the framework of the network is left to itself. The device then answers a
packet of the network of the user **a whole second later**, and that is
enough to break the portal and the connection of the printer:

- the page of the setup takes seconds to open, and the handshake of the
  browser may not be made in time,
- the reports of the printer are big, and the connection of the printer is
  given up and made again and again.

The radio of the device stays awake (`WiFi.setSleep(false)`), listens with a
narrow band (`WIFI_BW_HT20`) and comes back by itself
(`WiFi.setAutoReconnect(true)`). The device is on the network of the user and
not on a battery, so the radio may stay awake.

**How to tell.** The answer of the device to a packet of the network is the
time between the packet and the answer:

```sh
ping -c 5 192.168.0.83
```

| The answer | What it means |
|---|---|
| under 20 ms | the radio is awake: everything works |
| over 500 ms | the radio is asleep: the page and the printer will both suffer |

**The strength of the signal matters.** The device of the bench sees the
access point at **-56 dBm** when it stands near it, and at **-80 dBm** when it
does not. The connection of the printer holds at -80 dBm — it was watched for
**seven minutes** with **413 reports** and not one failure — but everything
about the network is slower at that strength. A device that is far away sees
it at -90 dBm, and no firmware can make that otherwise: the device wants to
be near the access point, and the antenna of the board wants to be in the
open.

### 1.5 How long the device takes to come up

The device is ready for the user when the portal listens. The log of the
device says when every part of the start was done (`XTOUCH_HEAP_TRACE` writes
the time of every step of the start):

```
[TRACE] the device starts at 50 ms
[TRACE] the screen of the start is up at 815 ms
[TRACE] the reader of the printer is ready at 2029 ms
[TRACE] the secure side of the page is ready at 2359 ms
[TRACE] the radio asks for the network at 2757 ms
[TRACE] the network is there at 4683 ms
[TRACE] the server of the portal listens at 4732 ms
```

| The time | What it is |
|---|---|
| about 0.7 s | the screen of the panel is set up and the screen of the start is drawn |
| about 1.2 s | the reader of the printer takes its room |
| about 0.3 s | the secure side of the page takes its room |
| about 2.5 s | the radio asks for the network |
| about 1.9 s more | the radio gets the network and the address |
| the rest of a tenth of a second | the portal listens |

Two waits used to make the start much longer and are gone:

- the device waited **five seconds** on the screen of the start when it was
  given power, so the user could see that it came up. A second is enough, and
  the wait can still be set with the `coldboot` key of the configuration.
- the device waited **two seconds** after the radio got the network before it
  went on.

The check for an update of the firmware is a request to the internet and
takes a couple of seconds. It is made after the device is on the network, and
the page of the setup does not wait for it.

---

## 2. The network and the printer

Fill in the network and the printer and press save.

- The **network** is the name of the network of the user and its password.
  A network without a password is fine: leave the field empty.
- The **printer** is the printer of the user on the local network: the host
  (the address of the printer or the name of it), the code of the printer
  (eight characters, on the back of the printer or in the Bambu Studio) and
  the serial and the model (both are filled in for the printers of the
  cloud).

**What to look for.** The device restarts itself after the save and comes
up on the network. The screen of the home shows the printer.

The device needs three things to talk to the printer: its address, its
serial number and its code. The page of the portal asks for all three, and
the log says what is missing when the device cannot watch a printer yet:

```
[XTouch] There is no printer to watch yet (the address is "192.168.0.205", the serial is missing, the code is missing)
```

**What to look for in the log** (115200 baud):

```
[XTOUCH][CONNECTION] Connecting to WiFi .. (try 1 of 3)
[XTOUCH][CONNECTION] Connected to the WiFi network with IP: 192.168.x.x
```

The device tries three times before it gives up. A network that is made of
more than one access point (a mesh) refuses the first try now and then, and
the second try usually works. The reason the driver gives for leaving the
network is written in the log:

```
[XTOUCH][CONNECTION] The network was left, the reason is 202
```

202 means the password was refused, 201 that the access point did not answer.
When the password is wrong, the device tries again with the same password and
gives up after the third try; the network is then set up again in the portal.

**The connection with the printer.** The device asks the broker of the printer
over TLS and the answer of the broker is `20 02 00 00`:

```
[XTouch][MQTT] Connecting
[XTouch][MQTT] ---- CONNECTED ----
[XTouch][TLS room] the printer: 25800 of 49152 bytes out, 62 pieces, the peak 32599, 0 refused
```

The two numbers of the room are the two numbers that matter when the printer
is silent: **25 800 bytes out of 49 152** is the normal state of a connected
printer, and **0 refused** says that the room had room for everything. A
number of **refused** pieces that is not zero means that the pieces went to
the memory of the chip, and the memory of the chip is then in pieces — and
the network of the chip wants a piece of 1536 bytes for every message it
sends, whatever the size of the message is.

A printer that is connected and that says nothing is a printer that is not
there:

```
[XTouch][MQTT] The printer is quiet: the connection is made again
```

The device makes the connection again, once, and does not tear it down again
and again. If the line comes many times in a row, the room of the chip is the
thing to look at (see [docs/TLS-MEMORY.md](TLS-MEMORY.md)).

**When it does not work.**

- "No such network": the name of the network is not the name of the network.
  A network on a band of 5 GHz is not seen by the device: the network has to
  be on 2.4 GHz.
- The reason is 202 on every try: the password of the network is not the
  password of the network. A network of an enterprise (802.1x) is not a
  network the device can join.
- The device connects but the printer stays empty: the host of the printer is
  not the address of the printer, or the printer is on another network.
- The screen of the home shows the printer but nothing changes: the code of
  the printer is wrong. The device asks the printer over MQTT with the code.
- The printer is connected but the reports stop after a few seconds: the
  memory of the chip is in pieces and the network of the chip cannot make the
  piece of 1536 bytes that every message of the network wants. The room of
  the chip is the thing to look at, and the answer of the room is in the log
  of every connection.

### 2.1 The filaments of the AMS

The device reads the slots of the AMS from the printer itself, and the page
of the setup says what is in them:

```sh
curl -sk https://<the address of the device>/ams/list
```

```json
{"level":"slots","unit":0,"slot":0,"choices":[
  {"value":"0:0","label":"AMS 1, slot 1","signal":"Gray PLA | OCCUPIED | 919191FF | GFL99 | 190-240 C","colour":"#919191"},
  {"value":"0:1","label":"AMS 1, slot 2","signal":"White PLA | OCCUPIED | FEFFFFFF | GFA00 | 190-240 C","colour":"#FEFFFF"},
  {"value":"0:2","label":"AMS 1, slot 3","signal":"Black PETG | OCCUPIED | 000000FF | GFG00 | 230-270 C","colour":"#000000"},
  {"value":"0:3","label":"AMS 1, slot 4","signal":"White ASA | OCCUPIED | FFFFFFFF | GFB01 | 240-280 C","colour":"#FFFFFF"},
  {"value":"-1:0","label":"The external spool","signal":"occupancy unknown | TPU | 000000FF | GFU01 | 200-240 C","colour":"#000000"}]}
```

Every slot has the **kind** of the material (PLA, PETG, ASA, TPU), the
**brand** and the profile (`GFL99`, `GFA00`, `GFG00`, `GFB01`, `GFU01`), the
**colour** in the two forms that the printer uses (the six digits of the
colour and the eight digits with the alpha), the **temperatures** of the
nozzle and the **occupancy**.

The colour is a **fact of the printer**, and not a colour that the page
guesses: the page draws it with the colour that the printer reported.

The external spool is not a slot of an AMS: it is the spool that is not in the
device, and its occupancy is not known when the printer does not say it.

The kind of the material and the colour of a slot can be set from the device
and from the page; the external spool cannot take one (the instance does not
know a slot that is not there, and the device says so instead of guessing).

---

## 3. The account of the cloud (the Bambu Cloud)

The account is filled in in the portal, not on the small screen.

- **The region**: `world` for the accounts outside China, `china` for the
  accounts of China. The accounts of China live on another address of the
  cloud.
- **The email** and the **password** of the account.
- **The printer of the account**: a list of the printers of the account. The
  device pairs with the printer that is chosen.

**What to look at.** The settings of the device show the printer of the
account. The name of the printer wraps when it is long. Touching that row
makes the device open its own network again and show the address of the
portal, so the account and the printer can be changed from the phone.

**What to look for in the log:**

```
[XTouch][Cloud] Signed in as <the name of the user>
[XTouch][Provision] Paired with <the name of the printer>
```

**When it does not work.**

- "The password is wrong": the password of the account is not the password of
  the account. The cloud asks for a code by mail for some accounts; the
  device cannot answer that, so the password has to be used.
- "The account asks for a second factor": the cloud wants a second factor
  that the device cannot give. The device has to work with the printer on
  the local network instead.
- The list of the printers is empty: the account has no printer, or the
  device has not asked the cloud yet. Open the portal again after a minute.

---

## 4. The status of the printer: where it comes from

The device always sends its commands to the printer itself, over the MQTT of
the printer. The **source of the status** is a different thing: it decides
where the device reads the state of the printer from.

| Chip | Source | What it is |
|---|---|---|
| `PRINTER` | The printer | The printer tells the device itself over its own MQTT |
| `BAM MQTT` | Bambuddy over MQTT | A Bambuddy instance of the user that publishes the status |
| `BAM REST` | Bambuddy over HTTPS | A Bambuddy instance of the user that is asked |
| `HA MQTT` | Home Assistant | An MQTT feed of the user, with a topic of the user's own |
| `CLOUD` | Bambu Cloud | The status the cloud publishes for the printer of the account |

**What to look at.** The source of the status is chosen in the editor of the
AMS: the row `STS` at the top of the editor opens the row of the sources
(`PRINTER`, `BAM MQTT`, `BAM REST`, `HA MQTT`, `CLOUD`). The fields of the
source are in the same editor:

| Source | The fields |
|---|---|
| `BAM MQTT` | `BROKER`, `PORT`, `PREFIX`, `SERIAL` |
| `BAM REST` | `URL`, `KEY`, `SERIAL` |
| `HA MQTT` | `BROKER`, `PORT`, `USER`, `PASS`, `TOPIC` |
| `CLOUD` | none: the account and the printer are set in the portal |

`TOPIC` is the exact topic of the status. It overrides the one the device
would build itself, which is what a Home Assistant feed needs: the layout of
that feed is the user's own.

**When it does not work.** The status stays empty but the printer is
reachable: the topic of the status is not the topic of the user. The topic
of a Home Assistant feed is the one the user has given to the integration;
the exact topic field overrides the one the device would build itself.

The source of the status is also chosen in the portal: the section `status`
has the list of the sources and the fields of the source that is chosen — and
only those fields. What is written there goes into the settings of the
device, so the editor of the AMS and the portal change the same thing.

### 4.1 The status reaches the screen in real time

The screen of the device does not look at the state of the printer by itself:
it waits to be told. Every source of the status fills the model of the
printer, and every source has to **say that it did**.

| Source | Who tells the screen |
|---|---|
| The printer, over its own MQTT | The printer's message itself, message by message |
| Bambuddy over MQTT, Bambuddy over HTTPS, Home Assistant over MQTT | The task of the source leaves a word, and the task of the user tells the screen when it comes round again |

The word is left in `src/xtouch/status_publish.cpp`. The task of the user
takes it in the loop of `src/main.cpp` and sends the messages of the screen
(`XTOUCH_ON_BED_TEMP`, `XTOUCH_ON_NOZZLE_TEMP`, `XTOUCH_ON_PRINT_STATUS`, and
the rest). The messages are sent with `lv_msg_send()`, which is synchronous:
the screen is told before the task of the user goes on.

**What it looks like when it is broken.** The screen shows the numbers it was
built with and never changes them: the state of the print says "Ready" while
the printer is printing, and the temperature of the nozzle stays at the
number the screen was built with. The log of the device says that the source
answered (`[XTouch][Source] BambuBuddy answered the status of the printer:
FINISHED, the nozzle is at 9 degrees`), so the status **is** arriving: it is
the screen that is not being told.

**The words of the state of the print.** The state of the printer is a word of
its own in every source, and the device has its own words for it. The rule
that turns one into the other is in `src/xtouch/print_state.hpp`:

| The source says | The device shows |
|---|---|
| `RUNNING`, `PRINTING` | running |
| `PAUSE`, `PAUSED` | paused |
| `PREPARE`, `PREPARING`, `SLICING` | preparing |
| `FINISH`, `FINISHED`, `COMPLETED`, `DONE` | finished |
| `FAILED`, `FAIL`, `ERROR` | failed |
| anything else | idle |

A word the device does not know is not a failure: the printer is shown as one
that is not printing, which is what a printer that is not printing looks like.
The words of BambuBuddy are in capitals, and the rule does not lower them.

**The numbers are whole degrees.** The screen shows whole degrees, and the
model holds fractions: the nozzle of a printer that is at 9.09 degrees is
shown as 9. This is the way the printer's own MQTT has always shown it.

### 4.2 The list of the printers of the account

The device asks the instance for the list of the printers of the account, and
it does it **through a filter**: the answer of the instance carries every field
of every printer of the account — thirty fields and more for each one — and the
room of the chip does not hold that. The filter keeps the number and the serial
of every printer and nothing else.

The reader is in `src/xtouch/printers_list.hpp`, and it is tried on the host by
`test/native/printers_list_test.cpp`, which reads the answer that the instance
really gave.

**The printer of the device.** The serial that the source names comes first,
and the serial of the printer the device was set up with is the second one.
A serial that the account does not hold finds **nothing**: the printer of the
device is not in the account, and the status of another printer is not the
status of the device. When neither serial is known, the first printer of the
account is the printer of the device.

The rule is the same in the device and in the test of the section `status`, so
that the page and the device always look at the same printer:

```
BambuBuddy holds 1 printer.
BambuBuddy answered with the status of the printer: the status can come from it.
```

---

## 5. The material of the AMS

The screen of the filament shows the units of the AMS and the slots of every
unit. Open the editor of a slot to choose the material of the slot.

**What to look at.**

- The tiles show the number of the slot and the kind of the material on two
  lines. A kind that does not fit is cut with `...` — that is on purpose, the
  user sees that it is cut and not that it is wrong.
- The material is chosen in **three steps**:
  1. a row of chips at the top with the kinds that are used most (`PLA`,
     `PETG`, `ABS`, `ASA`, `TPU`, `PC`), the kind that is chosen now, `MY
     SPOOLS` and `MORE`;
  2. `MORE` opens the list of **all** the kinds, a page of six at a time,
     each with the number of profiles it has;
  3. the profiles of the kind, and then the colours of the profile in a grid
     of four columns, twelve at a time.
- `MY SPOOLS` holds the **spools of the user** (the inventory of the Bambuddy
  or of the account of the cloud, depending on the source of the material).
  They come first: the user is looking for the spool that is on the shelf.
- The **catalogue of the firmware** holds the kinds, the profiles and the
  colours of Bambu and of OrcaSlicer. It is in the flash of the device
  (`src/xtouch/materials_catalogue.c`), so it is always there — with or
  without a network, with or without an account.
- A **material of the user's own** (a name and a kind that the user types) is
  made with the button `CUSTOM`.
- A row of the list shows the name of the spool, the id of the filament, the
  range of the temperatures and the number of spools the user has of that
  material (`x2`). A name that does not fit is cut with `...`.
- The **colour** of the chosen material is picked in the last step, and it is
  drawn on the tile of the slot and in the top bar of the home screen.

**What to look for.** The kind of the material is the one the printer
understands: `PLA` is `GFL99`, `PETG` is `GFG99`, `ABS` is `GFB99` and so on.
A material of the user's own without an id of Bambu falls back to the
generic id of its kind, so the printer always gets a material it knows.

**The read-back.** The printer ignores the setting of a spool with an RFID
tag, and the printer only tells what it has in the next status it pushes.
To see whether the printer took the material:

1. Open the editor of the slot, choose the material and save it. The device
   publishes an `ams_filament_setting` command with the id of the material
   (`tray_info_idx`), its kind (`tray_type`), its colour and the range of
   the temperatures of the nozzle.
2. Wait for the next status of the printer (the printer pushes its own state
   every second or so; the device reconnects when nothing comes for 30 s).
3. Look at the slot in the screen of the filament: the kind of the material
   is the one the printer has, not the one that was chosen.

The command itself is built in `src/xtouch/ams_command.hpp` and checked by
`test/native/ams_parse_test.cpp`: a wrong `ams_id` or `slot_id` writes the
filament of one slot into another, which is the kind of mistake that only
shows up on the printer.

**When it does not work.**

- The printer does not take the material: the spool has an RFID tag. The
  printer reads the tag itself and ignores what the device says.
- The list of the materials is empty: the source of the material is not set,
  or the account of the cloud is not signed in. The presets of the firmware
  are always there.
- The list of the materials runs out of memory: it does not any more. The
  editor shares its styles with the rest of the editor and gives them back
  when it closes. The memory of the worst case is measured by the harness of
  the screen (`test/host/ui`).

---

## 6. The objects of the plate: skipping an object

While the printer is printing, the home screen has an **OBJECTS** button. It
opens a panel with the plate of the printer, seen from above and **with the
front of the plate at the bottom** — the front is the side the user stands on,
and it is drawn as a blue line at the bottom of the plate.

**What to look at.**

- Every object of the plate is a **dot with its number**. A dot that the
  printer says is skipped is drawn in another colour.
- A touch on the plate chooses the object that is nearest to the touch, and
  the name of that object is written under the plate.
- The foot of the panel has `SKIP`, `CLEAR`, `RELOAD` and the cross that
  closes it. `SKIP` sends the command, `CLEAR` gives the choice up and
  `RELOAD` asks for the list of the objects again.
- The panel says what really happened: `THE PRINTER SKIPS THEM AFTER THIS
  LAYER` when the command went out to the printer, and `THE COMMAND DID NOT
  GO OUT. THE PRINTER IS NOT ANSWERING` when it did not. The device never
  says that the printer is skipping something when the command never left the
  device.

**Where the list of the objects comes from.** The printer does **not** tell the
device which objects are on the plate: the list lives in the file of the
sliced print, and that file is far too big for the device to read it. The list
therefore comes from **Bambuddy**, which keeps the file of the print and reads
it (`GET /api/v1/printers/<id>/print/objects`). The address of Bambuddy and
its key are in the section `filament` of the page of the setup.

The **command** that skips the object goes to the printer itself, over the
connection of the printer, and it is the same command for every source of the
status:

```json
{"print":{"command":"skip_objects","sequence_id":"3","obj_list":[504]}}
```

The ids are the `identify_id` of the objects in the sliced file — the ids the
printer knows the objects by. The command is built in
`src/xtouch/objects_command.hpp` and checked by
`test/native/objects_test.cpp`: a wrong id skips the wrong object on a
printer that is printing, and there is no way to take that back.

**What the printer says.** The printer tells in its status which objects are
skipped (`print.s_obj`). The device reads that list and draws the skipped
objects in another colour, so the panel shows the truth and not the wish of
the user.

**When the panel does not open.** The skip is a thing the printer can do, and
not every printer can do it:

- a plate with **one object** cannot be skipped: the print would end at once,
- a plate with **more than sixty-four objects** cannot be skipped,
- the printer may say what it can do (`print.fun`, bit forty-nine). A printer
  that says nothing about it is not held back because of it — many printers
  say nothing about many things.

The panel says where the list comes from when Bambuddy is not set:
`THE LIST OF THE OBJECTS COMES FROM BAMBUBUDDY. SET IT IN THE SETTINGS`.

### 6.1 The picture of the screen of the device

The screen of the device can be looked at **without the network and without a
camera**: the build of the test writes the pieces of the screen to the line of
the serial port, and the machine that is beside the device puts the pieces
together into a picture.

```sh
# The build of the test has to be made with the flag of the picture:
#   -D XTOUCH_DEBUG_SCREEN_DUMP=1
pio run -e xtouch28-ota
# ... and flashed over USB ...

# The reading of the line (the machine writes the log in .out/device):
~/.platformio/penv/bin/python tools/host/reset_watch2.py .out/device/serial.log 90

# The pieces become a picture:
python3 tools/host/screen_dump.py .out/device/serial.log .out/host/device.ppm
```

The picture is **the screen of the real chip**: the pixels that are in it are
the pixels the panel shows, and the colours are the colours of the device
(five bits of red, six of green and five of blue).

**The reading of the line must be in pieces.** The reading of one line at a
time reads one byte per call of the system, and the device writes the picture
of its screen in one long burst: the driver of the line then throws away what
the machine did not take in time, and the log loses the ends of the lines. The
first picture was only 56 % whole for that reason, and the pieces that were
lost looked like pieces that the device never wrote. The reader takes the line
in one go now, and the picture of the whole screen is 97 % whole (the rest is
the few pixels that fall between two bands).

**The line of the serial port of the chip goes at 115200 and no faster.** A
faster line was tried (921600) and the chip cannot do it: the core of the chip
ignores the error of the divider of the baud, and the line then carries
nothing that can be read.

**What was measured on the device** (the build with the three objects of the
test, `XTOUCH_DEBUG_OBJECTS=1`):

| the object | what the picture shows |
|---|---|
| the one the user has touched | **red** (`#d32f2f`) with a **white** edge — it can still be given up |
| the one the printer has skipped already | **red** (`#d32f2f`) with a **dark red** edge (`#7a1a1a`) — it cannot be taken back |
| the one that is not touched | grey (`#3a3a3c`) with a muted edge |
| the button of `RELOAD` | the word is **whole**: every letter of the six is drawn, 31 pixels wide in a button of 68 pixels |

The count of the panel (`1 OF 2 CHOSEN`) is written on the same line, and the
button of `SKIP` holds its four letters in the same way.

---

## 7. The secrets of the device

The passwords of the device are not in the files of the device: they live in
the NVS of the chip.

| Secret | Where it was | Where it is now |
|---|---|---|
| The password of the network | `/xtouch.json` | NVS, group `device` |
| The code of the printer | `/xtouch.json`, `/xtouch/printers.json`, `/xtouch/pair.json` | NVS, group `device` and group `printers` |
| The password of the account | `/xtouch.json` | NVS, group `device` |
| The key of Bambuddy | `/xtouch/settings.json` | NVS, group `device` |
| The password of the broker | `/xtouch/settings.json` | NVS, group `device` |

**What to look at.** The proof that the secrets moved is the device itself:
after the first boot with this firmware the device restarts, finds its
network and its printer without asking anything, and the files of the device
have no password in them any more.

To look at the files, read the partition of the filesystem out of the flash
and look for the passwords in it (LittleFS does not squeeze the text, so the
names of the secrets are in there when they are there):

```sh
# The build with the update over the air: the filesystem is at 0x3D0000.
esptool.py --chip esp32 read_flash 0x3D0000 0x20000 fs-ota.bin
strings fs-ota.bin | grep -iE "pwd|accessCode|password|bambuddyKey"

# The build without it: the filesystem is at 0x310000.
esptool.py --chip esp32 read_flash 0x310000 0xE0000 fs-full.bin
strings fs-full.bin | grep -iE "pwd|accessCode|password|bambuddyKey"
```

Nothing has to come out. The NVS of the chip is at `0x9000` in both builds;
the secrets are there, in the group `device` and in the group `printers`.

**A device that was set up with an older firmware** keeps its passwords in
its files until the first boot with this firmware. The first boot moves them
to the NVS and writes the files again without them.

**When it does not work.** A device whose NVS cannot be written keeps its
passwords in its files: it still reaches its printer, the passwords are just
not out of reach of a program that gets hold of the flash. The NVS itself is
not encrypted without the encryption of the flash, so this is a step and not
a wall.

---

## 8. The corner cases of the screen

The screen of the device is small: 240 by 320. These are the corners that
were checked on the host and that the glass shows best.

- **A long name of a network**: the field of the network of the portal has
  room for the name and the code of the printer beside it. The name of the
  printer of the account wraps on two lines instead of being cut.
- **A long name of a material**: the name is cut with `...` in the tile of
  the slot and in the editor.
- **A lot of materials**: the list is scrolled. The pager of the list and the
  button of a material of the user's own are on the screen, not below it.
- **A lot of kinds of material**: the kinds are a page of six at a time, and
  the pager of the kinds is on the screen.
- **Two units of the AMS**: the screen of the filament shows the units one
  after the other.
- **A printer that does not answer**: the screen of the home keeps the last
  state it got. The device asks the printer again and reconnects when
  nothing comes for 30 s.
- **The editor that is opened and closed again**: the memory of the editor
  goes back with it. The harness of the screen checks this: the screen of
  the filament takes the same memory after fifty times opening the editor.
- **A long name of the network of the user on the screen of the setup**: the
  name is cut with `...` and the rest of the screen stays as it is.
- **The boxes of the top bar with no AMS**: the first box shows the external
  spool, and with no data at all all four boxes are the grey of an empty
  slot. The boxes are always there and always touchable.
- **The mark of the code in the top bar**: the mark stands between the mark of
  the camera and the boxes of the slots, and it touches neither of them. A
  touch on it opens the screen of the setup with the code of the address of
  the page. The mark of the camera comes and goes with the camera of the
  printer, and the boxes of the slots keep their place when it goes.

### 8.1 The memory of the screen

The screen of the device and the memory of the chip share the same DRAM. The
memory of the screen is one pool of **44 KB** (`LV_MEM_SIZE` in
`resources/lv_conf.h`), and the buffer of the drawing (2 048 lines) is taken
from the heap of the chip instead of from the static memory.

The rule that follows from it is kept everywhere:

> **A screen that stands on top of another screen throws the other one away
> first.** The editor of the AMS and the page of the setup are drawn over the
> screen of the printer. The pool of the screen is not big enough for both, so
> the screen under is deleted before the one over is built, and it is built
> again when the one over closes.

Two more rules keep the device alive:

- Every object of the screen is made only when the pool has the room for it.
  The framework of LVGL does not check, and a device that runs out of memory
  falls over inside the framework (`lv_obj_create()` follows a null pointer
  into `lv_obj_mark_layout_as_dirty`).
- The room of the pool is measured by the harness of the screen
  (`test/host/ui`), which builds every screen of the device and writes the
  numbers down. The biggest screen of the device is the screen of the
  temperatures, and it leaves about 2.5 KB of the pool free.

The number of the pool is printed after every screen that is built, when the
build is made with `XTOUCH_HEAP_TRACE`:

```
[TRACE] the pool of the screen (a screen is built): 45056 bytes, 24064 used, 20992 free
```

The two connections of TLS (the printer and the browser of the page) are the
other big piece of memory. The library of TLS of the core is built again with
a smaller content length, so a connection asks for 5 453 bytes per buffer of
the inward room and 2 381 bytes per buffer of the outward room instead of
16 717. The plan is in [TLS-MEMORY.md](TLS-MEMORY.md).

### 8.1.1 The memory of the chip, and the network of the chip

The memory of the chip is the memory of the screen and the memory of the two
connections of TLS at the same time, and the network of the chip takes its
pieces out of it too. The numbers of a boot that works:

| what | bytes |
|---|---|
| the memory of the chip at the start of the program | 217 740 free, **112 628 in one piece** |
| the room of TLS (taken before the radio) | 49 152 |
| what is left after the room | 168 596 free, **63 476 in one piece** |
| after the radio | about 52 000 free, 2 400–13 000 in one piece |
| the connection of the printer | 25 800 out of the room of TLS |
| the browser of the page | 24 765–24 882 out of the room of TLS, given back when it is gone |

The number that is watched is the **biggest piece**: the network of the chip
copies **every** message it sends into a piece of **1536 bytes**, whatever the
size of the message is (`LWIP_NETIF_TX_SINGLE_PBUF` of ESP-IDF), and a piece
of the memory of the chip that is too small is a message that does not go out.
The rule that follows from it is:

> **The biggest piece of the memory of the chip stays above 1600 bytes.** Below
> that, the printer's reports stop and the page of the setup does not open.

The room of the pieces of the network (6 400 bytes in the slow memory of the
clock) and the room of TLS keep that number above the wall. **No room is
carved out of the memory of the chip after the radio is up**: a room of 16 384
bytes carved out of the heap after the radio left the chip with 11 764 bytes
in one piece, the radio associated with the network and no packet went out —
the printer could not be reached at all and the page of the setup was closed.

---

## 8.2 The light of the chamber

The light of the chamber is in the **settings** of the device, not on every
screen. The bulb is honest: it shows the state the **printer** reported
(`lights_report`), not the state the button would like.

| The bulb | What it means |
|---|---|
| green | the printer says the light is on |
| grey | the printer says the light is off |
| red | the printer is away: the command cannot go out |

**What to look for.** Touch the bulb, then look at the report of the printer:
the `lights_report` of the printer flips and the bulb follows it a moment
later. The device does not change its own picture before the printer has
answered — the button publishes the command, and the picture of the bulb is
drawn from the report.

**When it does not work.** The bulb stays red: the device is not connected to
the printer. The bulb does not change when the command goes out: the printer
did not take the command, and the report it sends says nothing about the
light.

---

## 9. The updates of the device

The device can update itself over the air. The place where it looks for its
updates is published with the build: the list of the updates (`ota.json`) is
served next to the program, on the address of the page of the project.

The sixth step of the portal has the field of that address, so the place of
the updates can be pointed somewhere else — a server of the user, or a copy
of the list of the updates next to the printer.

**What to look for in the log:**

```
[XTouch][OTA] There is an update: <the version>
```

**When it does not work.** The device does not find an update: the address of
the list of the updates is not reachable from the network of the printer. The
build with the update over the air (`xtouch28-ota`) is the one that can
update itself; the other one (`xtouch28-full`) is flashed over USB.

---

## 10. What to do when something goes wrong

| What happened | What to do |
|---|---|
| The screen is blank | The device is not flashed. Flash it again over USB. |
| The screen stays on the introduction | The device did not reach the network. It opens its own access point after the time of the configuration; join it and set the network up again. |
| The portal does not open | The address of the portal is on the screen under `THEN OPEN` (or under `PAGE` when the device is on the network of the user). The certificate of the device is its own: the browser warns about it. |
| The list of the networks is empty | The device has not found any yet. Wait a moment and open the page again, or type the name of the network by hand. |
| The screen still shows the network of the device | The device has not reached the network of the user yet. The screen follows the device: it changes by itself when the address of the page is known. |
| The reader of the pictures does nothing | The phone has no internet. The reader is a program of the internet; the fields can be typed by hand. |
| The device forgets the network | Set it up again through the portal. Do **not** erase the flash: that throws the secrets of the device away as well. |
| The device is on the wrong printer | Choose the printer in the portal, or fill the code of the printer in by hand. |
| The status does not come | Check the source of the status and its fields in the editor of the AMS (the row `STS`) or in the third step of the portal. |
| The firmware has to go back | Flash the build that was on the device before over USB. The settings and the secrets of the device stay in the flash. |
| The name of the server was not found | The address in the settings is not a name that the network of the user can answer. The device says so by name, and not with the error of the last thing it did. Check the spelling of the address of the instance in the section `filament`. |

### 10.1 The screen of the problem

The device does not go on being silent when something is wrong. The screen of
the setup shows **what** is wrong, and the mark of the code in the top bar
takes the user to the page where it can be put right.

| What the screen says | What it means | What to do |
|---|---|---|
| `THE DEVICE STOPPED` | The device stopped itself the last time it ran | Open the page of the setup: the section that is wrong is named there. |
| `IT STOPPED MANY TIMES` | The device stopped itself more than once | The same, and tell the name of the section that is wrong. |
| `NO BROKER` | The source of the status is a broker and the address of the broker is empty | Fill the address of the broker in the section `status`, or choose another source. |
| `NO BAMBUBUDDY` | The source of the status is Bambuddy and the address of the instance is empty | Fill the address of the instance in the section `filament`. |
| `NO PRINTER` | The source of the status is the printer and the device does not know it | Fill the host, the code and the serial of the printer in the section `printer`. |
| `THE PRINTER IS QUIET` | The printer has not said anything for a minute | The printer is off, or it is not the printer the device is set up for. |

The screen of the problem is a warning in red, and the panel can be closed
when the user wants to see the screen of the printer underneath. The device
does not stop itself any more because of it: the device goes on with what it
can do, and it says what it cannot do.

---

## 11. The tests that run before every build

```sh
./test/native/run.sh      # the parsers, the cloud, the form, the secrets
./test/host/ui/run.sh     # the screens of the device, on the host
./test/host/site/run.sh   # the page that flashes the device
pio run -e xtouch28-ota   # the build with the update over the air
pio run -e xtouch28-full  # the build without it
```

The harness of the screen writes the screens as pictures in
`test/host/ui/out/`, so a screen can be looked at before it is on the glass.

**The tests of the status.** Two of the tests are about the status of the
printer, and both can be run without a device and without a printer:

| The test | What it tries |
|---|---|
| `test/native/print_state_test.cpp` | The rule that turns the word of a source into the state of the device |
| `test/native/http_exchange_test.cpp` | The reading of the answer of a question, including a header that is longer than the room of the reader |
| `test/host/ui/provision_ui_test.cpp` | That the status of the printer reaches the screen: the temperatures, the layer and the progress of the print |

**The test of the rule of a fetch.** The rule of what a fetch of the list of the
spools uses — the address that is written in the page, or the one the device
knows when the field is empty; the key the device knows when the field is
empty — is a rule of its own, away from the network, and it is tried without a
device:

| The test | What it tries |
|---|---|
| `test/native/materials_source_test.cpp` | That a fetch of the spools uses the right address and the right key, and that it writes nothing |
| `test/native/settings_policy_test.cpp` | That a change of the network makes the device restart, that a change of the place of the status makes it restart, and that anything else is applied at once |
| `test/native/printers_list_test.cpp` | That the list of the printers of the account is read through the filter, that the rooms are big enough, and that the printer of the device is found in the list |
| `test/native/provision_test.cpp` | That an empty field of the form keeps what the device knows — the source of the status in particular |
