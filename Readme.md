# ![image](readme-assets/xtouch.png)

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/I3I8PSAYU)

[Discord Server](https://discord.gg/RytEDEgfR3)

## NEW 5 inch Screen

![image](readme-assets/xtouch_5.png)

### xtouch-pro **NEW WEBSITE**

- [https://xtouch.pro/](https://xtouch.pro/)
- [BUY New 5inch Screen](https://s.click.aliexpress.com/e/_DBdoa6n)

## 2.8 - Table of Contents

1. [Introduction](#introduction)
   - [Required Hardware](#required-hardware)
   - [Optional Hardware](#optional-hardware)
   - [Powering the xtouch Screen](#powering-the-xtouch-screen)
2. [Features](#features)
3. [Installation](#installation)
4. [Screens](#screens)
   - [Main](#main-screen)
   - [Temperature / Fan](#temperature--fan-screen)
   - [Control](#control-screen)
   - [Filament](#filament-screen)
   - [Settings](#settings-screen)
5. [OTA Update Procedure](#ota-update-procedure)
6. [Standard Firmware Update](#standard-firmware-update)
7. [Building the firmware](#building-the-firmware)
8. [Troubleshooting](#troubleshooting)

## Introduction

The xtouch screen is a revolutionary addition to your BambuLab Printer, enhancing the user experience and providing advanced control and monitoring capabilities. This detailed README.md guide will walk you through the product's features, installation process, and the functionality of different screens.

### Required Hardware

![image](readme-assets/screen-2-8.png)
![image](readme-assets/screen-2-8-back.png)

Currently, it has only been tested on the affordable 2.8-inch ESP32-2432S028R board, which is available for purchase here:

- [ESP32-2432S028R](https://s.click.aliexpress.com/e/_DmcFFVz)
- [ESP32-2432S028R](https://s.click.aliexpress.com/e/_EwiGjNZ)

### Optional Hardware

- **[DS18B20 Temperature Sensor](docs/temperature-sensor.md)**: For printers that do not have an integrated chamber temperature sensor, you have the option to add an external DS18B20 temperature sensor. This sensor will provide accurate chamber temperature readings and enhance the functionality of your xtouch screen. Connector on the screen is 1.25 MZ JST 4P.
- **DS18B20 P1P/P1S Chamber Temp Enclosure**: Additionally, we have created a 3D model that allows you to easily integrate the DS18B20 Temperature Sensor inside your P1P/P1S printer.

You can buy the Temperature Sensor here:

- [Temp Sensor A](https://s.click.aliexpress.com/e/_ol1shM9)
- [Temp Sensor B](https://s.click.aliexpress.com/e/_EvOTULH)

You can find the 3D models

<img src="https://github.com/xperiments-in/xtouch/assets/417709/a8d14564-09e9-4d36-9ad9-10fd8f295c86" width="200">
<img src="https://github.com/xperiments-in/xtouch/assets/417709/22871bdf-ba37-44f0-a4b3-33c6352f7f86" width="300">

- [Model A](https://makerworld.com/en/models/19658)
- [Model B](https://makerworld.com/en/models/42533)

### Powering the xtouch Screen

The xtouch screen can be powered in two different ways: through a USB port or via a JST 1.25 4-pin connector. Below are the details on how to power the screen using each method:

#### Powering via USB

1. Connect a suitable USB cable to an available USB port on your computer or a USB power source.

2. At the opposite end of the USB cable, connect the USB connector to the xtouch screen.

3. Ensure that the xtouch screen is turned on and that power is being supplied properly through the USB cable. The screen should light up and display the startup information.

#### Powering via the JST 1.25 4-Pin Connector

The JST 1.25 4-pin connector is an alternative method for powering the xtouch screen. Here is a pinout diagram of this connector:

<img src="readme-assets/power-pinout.png" width="300" style="padding-bottom:16px">

To power the screen using this connector, follow these steps:

1. Locate the JST 1.25 4-pin connector on the xtouch screen.

2. Align the pins of the JST 1.25 connector with the corresponding pins on the xtouch screen.

3. Connect the JST 1.25 connector to the xtouch screen, ensuring that the pins are properly aligned.

4. Provide the proper power through the JST 1.25 connector using a compatible power source. Make sure the polarity is correct to prevent damage to the screen.

5. Turn on the xtouch screen and verify that it is receiving power properly.

The choice between USB and the JST 1.25 4-pin connector depends on your preference and resource availability. Make sure the xtouch screen receives the necessary power for optimal operation.

## Features

- **Advanced Touch Screen**: A touch screen interface for intuitive printer control.
- **Status Indicators**: Top bar indicating WiFi connectivity, camera status, timelapse recording, and AMS status.
- **The slots of the AMS in the top bar**: the four boxes of the top bar of the home screen show the colour of the filaments of the first unit of the AMS. They are always there, even when the printer says nothing, and a touch on them opens the editor of the slots.
- **The code of the page of the setup in the top bar**: the fourth mark of the top bar is a picture of a code. A touch on it opens the screen of the setup with the code of the address of the page, so the phone is one touch away from the page of the setup.
- **Temperature Monitoring**: Real-time display of nozzle, bed, and chamber temperatures.
- **The status reaches the screen in real time**: every source of the status — the printer itself, a Home Assistant feed, a BambuBuddy instance over MQTT or over HTTPS, the Bambu Cloud — tells the screen when it fills the model of the printer. The screen shows the temperature of the nozzle, the state of the print and the layer that is being printed as they change, and not the numbers the screen was built with.
- **Printing Control**: Full control over your print job, including the ability to change print speed during printing.
- **Precise Control**: Control your printer's XYZ position with adjustable head movement steps (1mm and 10mm).
- **Filament Handling**: Load, unload, extrude, and retract filament.
- **The material of the AMS**: The screen of the filament shows every unit of the AMS and every slot of it. The material of a slot is chosen out of the catalogue of the firmware (the list of Bambu and of OrcaSlicer), out of the spools of the user (the inventory of the Bambu Cloud account or of a Bambuddy instance) or out of a material of the user's own.
- **The material is chosen in three steps**: a row of chips for the kinds that are used most, a list of all the kinds with the number of profiles of each, then the profiles of the kind and the colours of the profile. The spools of the user come first.
- **Where the status comes from**: The screen always sends its commands to the printer itself. The state it shows can come from the printer, from a Home Assistant feed of the user (MQTT), from a Bambuddy instance (MQTT or HTTPS) or from the Bambu Cloud.
- **The Bambu Cloud**: The account of the user gives the screen its printers and the spools of the user, so the screen can be paired with a printer without typing the code of the printer by hand. The account is filled in on the phone, in the page of the setup.
- **The page of the setup is a page of sections**: the network, the printer, the place the status comes from, the filament of the slots and the updates are sections of one page, and every one of them can be opened at will. The section that is open is in the address of the browser, so the button of the browser that goes back goes to the section that was open before it — and not to the beginning of the pairing. The save is at the foot of every section, and the filament of a slot is chosen in the same page: the slot, the kind, the profile and the colour, all as lists of radio buttons. The page is on the network of the user when the screen is on it, so the phone does not have to join a network of the screen first, and the QR code on the screen opens the page.
- **The source of the status is chosen in the page**: the printer, Home Assistant, Bambuddy (MQTT or HTTPS) and the Bambu Cloud are radio buttons, and the page shows the fields of the source that is chosen. The address of Bambuddy and its key, the address of the broker of Home Assistant and the serial of the printer are all filled in from the browser.
- **The screen of the screen is in the page**: the page `/mirror` shows the screen of the device as it is, piece by piece, in the size the device has. The device sends every piece of its screen as it draws it, and the browser puts the pieces together. The screen of the device keeps working all the time; the page only watches it.
- **The objects of the plate can be skipped**: while the printer is printing, the home screen has an `OBJECTS` button. It opens the plate of the printer, seen from above with the front at the bottom, and the user chooses the object to skip with a touch. The list of the objects comes from Bambuddy and the command goes to the printer itself.
- **The plate says in red what is going to happen**: the object that the user has touched is **red** with a white edge, and the object that the printer has skipped already is **red** with a dark red edge: the two are told apart by the edge, and both are red. The object that is not touched stays grey. The button that reads the plate again (`RELOAD`) is wide enough for its word.
- **The light of the chamber is in the settings of the device**: the bulb in the settings of the screen turns the light of the printer on and off. It is not on the page of the setup: the page is for the setup, the light is for the day.
- **The phone reads the label of the printer**: a button in the page of the setup reads a picture of the label of the printer with the camera of the phone and fills in the host, the code, the serial and the model. The picture never leaves the phone. The reader is a program of the internet, so the phone needs internet for it; every field can also be typed by hand.
- **The certificate of the user**: the printer section of the page of the setup takes the certificate of the CA of his own Bambuddy — the one Bambuddy gives to the slicer. The device then checks the certificate of the printer against it instead of taking every certificate for the right one. The certificates of BambuLab stay in the chip for the cloud, and the page says what came of it: `The printer took it.`
- **Every section of the page can be tried**: a button in each section asks the device to check the settings that are in the page, and the answer comes under the button. A thing that refused the certificate, a thing that is not there at all, and a device that did not have the memory for the question are told apart. An empty field of a secret means the secret that the device knows, the numbers of the answers are said by their name, and the browser is never sent away while a test runs.
- **The page shows the device that is running**: the source of the status, the address of Bambuddy and the fields of the printer are shown as the device has them now, and not as an old file says. The save writes the memory of the device and the file together, so the page cannot lie about what the device is doing. A question — asking for the list of the spools, for instance — writes nothing at all.
- **The device says what is wrong**: when something is not right, the screen of the setup says so in red — the device stopped itself, there is no broker, there is no Bambuddy, there is no printer, the printer is quiet — and the mark of the code in the top bar takes the user to the page where it can be put right.
- **A command that did not go out is said on the screen**: when the instance of Bambuddy refuses a command — or does not know it, or does not answer — the screen says which command it was and why it did not go out, and it keeps saying it until a command goes out. A button that changes when nothing happened is a lie, and the device does not tell it.
- **The light of the chamber is honest in every source**: the bulb shows the state the **printer** reported, not the state the button would like. When the status comes from the API of Bambuddy, the light of the printer is not switched by the press of the finger: the command goes out, the printer does what it is asked, and the bulb follows the report of the printer.
- **The address of Bambuddy and its key go together**: the two are read as one piece, so a reader can never get the address of one instance and the key of another one.
- **The printer of the device is the printer the serial names**: the list of the printers of the account of Bambuddy is read through a filter that keeps the number and the serial of every printer and nothing else — the answer of the instance carries every field of every printer, and the room of the chip does not hold that. A serial that the account does not hold finds nothing: the device does not quietly watch another printer.
- **A change of the place of the status starts the device again**: the source of the status and the address of the instance want a connection of their own, and a connection that is made while the device is running asks for its room from a memory that is in pieces. The device therefore starts itself again when the place of the status changes, and the page says what it is doing. Everything else is taken by the device that is running, without a restart.
- **The page of the setup is a page of the device, not a page of a server**: it is served by the device itself, over HTTPS, with a certificate the device made for itself. Nothing is sent to any cloud account unless an account is filled in.
- **The printer keeps talking while the page is open**: the lock of the room of the chip and the lock of the connection to the printer are two locks, and the printer is read while the page of the setup holds the room of the chip for the handshake of the browser. A printer that is not read closes its window, and a page that is on its way then finds no room for its own messages.
- **The page comes whole**: the page of the setup is written to the browser in pieces of one segment each, and it is never cut in the middle: eight fetches out of eight brought the whole page of 27 166 bytes, with the printer connected and without a crash.
- **The device says the truth about the certificate of the user**: the file of the certificate is read back after it is written, and a certificate that cannot be read is not a certificate. The device says so in the log and in the page of the setup instead of going on without it silently.
- **The device never talks to a thing without checking its certificate**: a connection that is not checked is a connection that anybody may read and anybody may write to, and the device has the key of BambuBuddy and the commands of the user to say over it. The firmware that ships has no way to talk without a certificate: the printer and the instance are refused until the certificate of the user is given, and the screen says why.
- **No SD card**: Everything the screen needs lives in its own memory. The passwords of the screen live in the NVS of the chip, not in the files of the screen.
- **Switch Between Printers**: With a single xtouch screen, you can seamlessly switch between different printers. The access code for linked printers is saved for future use, making it convenient to switch printer connections.
- **Customizable Settings**: Access a wide range of LCD and printer-related settings.
- **OTA Updates**: Enable over-the-air updates for firmware enhancements.

The list of what to do with a screen in your hand, in the order of the first
boot, is in [docs/BRING-UP.md](docs/BRING-UP.md).

## Installation

# xtouch Screen Setup and Installation Guide

This guide will walk you through the steps required to initialize and configure your xtouch screen for use with your 3D printer.

---

## Required Tools and Preparation

Before beginning, ensure you have the following:

1. **Computer with Google Chrome, Edge or Opera** (only to write the firmware into the screen)

2. **USB Cable** (a data cable, not only a charging cable)

3. **A phone** (only for the first time, to tell the screen which network it belongs to)

There is **no SD card** and **no configuration file** anymore. The screen keeps everything in its own memory and asks for what it needs on its own screen.

## Installation Process

### Step 1: Open the installer page

1. Open the *Install the firmware* page of this project in Chrome, Edge or Opera.
   The page is published together with the firmware, on the address where this project is published.
2. Pick the version you want:
   - **Standard** — the screen can update itself over the air. Use this one.
   - **Full** — the same program with more room in the flash, for the features that do not fit in the standard version. The screen cannot update itself with this one.

### Step 2: Use the installer

1. Plug the **USB cable** of the screen into the computer. The light of the screen comes on.
2. Press **Install** and pick the port of the screen when the browser asks for it.
3. Wait for the bar to reach the end. The screen restarts and shows its own screen.

### Step 3: The first time: the screen opens a network of its own

The screen has no network yet, so it opens one of its own and shows it on the screen:

- the **name** of the network (`XTouch-` followed by four characters that the screen drew),
- the **password**,
- a **code** that a phone can read with its camera.

Join that network with the phone and open `https://192.168.4.1/` in the browser of the phone. The browser will warn that the certificate of the screen is not known — that is expected, the screen makes its own certificate, and the warning is the price of not sending the phone to a certificate office. Continue anyway.

The page is a **page of sections**, and every one of them can be opened at
will — the menu at the top of the page is a list of links:

1. **The network of the screen** — a list of the networks around the screen with a search; pick one or type the name. The password of the network is only needed here. The screen only looks around when the radio is carrying nothing, so the list is there when the screen has no network of its own; when it is already on your network, the link under the list looks for the networks around it.
2. **The printer** — the address, the access code, the serial number and the model. The button **Read the picture** lets the phone read the label of the printer with its camera and fill these in; the picture never leaves the phone. The account of the Bambu Cloud is filled in here as well, with the printer of the account in a list.
3. **Where the status comes from** — the printer itself, a Bambuddy instance, a Home Assistant feed or the Bambu Cloud, with the fields of the source that is chosen.
4. **The filament of the slots** — the address of Bambuddy and its key, the slots of the AMS of the printer, the kind of the material of every slot, the profile and the colour. The choice is written to the printer as soon as it is made. When the printer is put on hold at that moment — the chip holds one secure connection at a time, and the browser holds it while the page is open — the command is kept and the page says so plainly: the device sends it as soon as the printer is reached again.
5. **The updates of the screen** — where the screen looks for its updates, and the way out of the cloud.

The section that is open is in the address of the browser, so the button of
the browser that goes back goes to the section that was open before it. The
**Save** button is at the foot of every section, and it saves the whole form.

The screen of the screen is **not** one of the sections: it is a picture and
not a part of the setup, so it has a page of its own at
`https://<address of the screen>/mirror`.

Then press **Save and restart**.

The passwords of the screen are never shown again: an empty field keeps the
password the screen knows. They live in the NVS of the chip, not in the files
of the screen.

The screen restarts, joins your network and is ready.

**After the first setup** the screen is on your network, so the page of the
setup is on the address of the screen there (`https://192.168.x.x/`). The
screen of the setup then shows the name of your network and the address of
the page, and the code on it opens the page in the browser of the phone. The
password of your network is not shown there: the screen does not write it on
a screen that anybody can look at.

Nothing is sent to any cloud account unless you fill in an account, and no browser extension is needed.

---

## Screens

### Main Screen

- **Top Bar**: Displays WiFi, camera, timelapse, and AMS status. The fourth mark of the bar is a picture of a code: a touch on it opens the screen of the setup with the code of the address of the page. The four boxes on the right of the bar show the colour of the filaments of the first unit of the AMS; the first box is the external spool when the printer has no AMS. A touch on them opens the editor of the slots.
- **Temperature Indicators**: Real-time nozzle, bed, and chamber temperature indicators.
- **Status Area**: The Status Area on the touch screen serves two main purposes:

  - **Idle State**: When the printer is not in use, it displays a "Ready" message with the main logo.
  - **Printing State**: During printing, it provides pause/stop buttons, a progress bar, layer info, and a print speed selector for real-time control and monitoring.
  - **The objects of the plate**: While the printer is printing, the row of the transport has an `OBJECTS` button. It opens the plate of the printer, seen from above with the front at the bottom; a touch chooses the object to skip and `SKIP` sends the command to the printer. The plate says in red what is going to happen: the object the user has touched is red with a white edge, the object the printer has skipped already is red with a dark red edge, and the object that is not touched stays grey. The panel says what really happened: it does not say that the printer is skipping something when the command never left the device.

### Temperature / Fan Screen

On this screen, you'll find four buttons, each representing the temperature or fan speed of a specific sensor. Tapping any of these buttons will direct you to a numeric keyboard screen where you can easily adjust the corresponding temperature or speed value. After making your changes, you can return to the initial screen with a simple tap.

### Control Screen

This screen provides essential controls for managing your printer:

- **Homing**: Initiates printer homing procedure.
- **XYZ Position Control**: Enables precise control of the print head's XYZ position.
- **Step Size**: Allows you to toggle between 1mm and 10mm head movement increments for finer or quicker adjustments.

### Filament Screen

- **Filament Handling**: Load, unload, extrude, and retract filament.
- **The AMS**: Every unit of the AMS and every slot of it is shown with the kind of the material in it. Tapping a slot opens the editor of the slot, where the material is chosen.
- **The material**: The editor chooses the material in three steps — the kind of the material, then the profile of that kind, then the colour. The kinds that are used most are on a row of chips at the top; the list of all the kinds is behind `MORE`. The spools of the user come first, behind `MY SPOOLS`.
- **Set colour**: The colour of the chosen material is picked in the last step; the colour of the slot is drawn on the tile of the slot and in the top bar of the home screen.
- **The source of the material**: The row `SRC` of the editor sets where the spools of the user come from; the row `STS` sets where the state of the printer comes from. Both show the address of the page of the setup, where their parameters are written — they are too long to type on the small screen.

### Settings Screen

#### LCD

- **Change Backlight**: In the "Change Backlight" settings, you can adjust the screen backlight to your preferred brightness level.
- **Set Screen Sleep Time**: Set Screen Sleep Time: Adjusts the screen's inactivity timer. When the screen is idle for the specified time (in minutes), it enters sleep mode to save power. Set to 0 to keep the screen always active. During an active print job, the screen stays on for real-time monitoring.
- **Invert Screen Colors**: Toggle to reverse screen colors. Useful for addressing compatibility issues with certain devices.
- **Flip Screen**: Flip the screen orientation.

#### The light of the chamber

- **The light of the printer**: The bulb in the settings turns the light of the chamber on and off. It is honest: the bulb shows the state the **printer** reported, not the state the button would like. It is red when the printer is away, because the command cannot go out.

#### XTOUCH

- **AUX FAN**: Enable the auxiliary fan for printers that initially lack it.
- **CHAMBER Temp**: Enable chamber temperature monitoring for printers without it.
- **OTA Update**: Enable OTA upgrades for firmware updates.
- **CLOUD**: The printer of the Bambu Cloud account the screen watches. Touching it makes the screen open its own network again and show the address of the setup page: join that network with the phone and open the page, where the account and the printer are chosen — and where the printer of the account can be forgotten.

## OTA Update Procedure

The xtouch screen supports Over-The-Air (OTA) firmware updates, making it easy to keep your device up to date with the latest features and improvements. To enable and utilize OTA updates, follow these steps:

1. **Access the Settings Screen**:

   - Navigate to the Settings Screen on your xtouch screen.

2. **Enable OTA Updates**:

   - In the Settings Screen, locate the OTA Update section. You will find an option to enable OTA updates. Toggle this option to "ON" to enable automatic firmware update checks.

3. **Automatic Update Check on Boot**:

   - With OTA updates enabled, your touch screen will automatically check for firmware updates every time it boots up.

4. **Download and Apply Updates**:

   - If an update is available, the touch screen will automatically download the latest firmware and apply the upgrade. This process is seamless and requires no manual intervention.

By enabling OTA updates in the Settings Screen, you ensure that your xtouch screen stays current with the latest software enhancements and bug fixes without the need for manual updates. This convenient feature ensures that you always have access to the best performance and functionality that the device can offer.

## Standard Firmware Update

If you prefer to write the firmware with the tools of the chip, or if the browser of your computer cannot talk to the screen, the build leaves a single file with everything in it: `dist/xtouch28-ota/webusb/xtouch.web.<version>.bin`.

```sh
esptool.py --chip ESP32 write_flash 0x0 xtouch.web.<version>.bin
```

> **Never erase the flash of a screen that is set up.** The network of the
> screen, the code of the printer, the account of the cloud and the name of
> the access point of the screen live in the NVS of the chip (`0x9000`), and
> `erase_flash` throws all of it away. Write the pieces that hold the
> program instead, and leave the NVS and the filesystem alone.

The build leaves the parts of the flash apart as well, in `dist/xtouch28-ota/webusb/`:

| File | Where it belongs |
| --- | --- |
| `bootloader.bin` | `0x1000` |
| `partitions.bin` | `0x8000` |
| `boot_app0.bin` | `0xE000` |
| `firmware.bin` | `0x10000` |

> The **full** build has only one place for the program, so it cannot be installed over the air. Writing it with the tools of the chip is the only way to get it on the screen.

```sh
# The pieces of the program, without the NVS (0x9000) and without the
# filesystem (0x3D0000 in the build with the update over the air).
esptool.py --chip esp32 --port /dev/cu.usbserial-140 --baud 460800 write_flash -z \
    0x1000 dist/xtouch28-ota/webusb/bootloader.bin \
    0x8000 dist/xtouch28-ota/webusb/partitions.bin \
    0xe000 dist/xtouch28-ota/webusb/boot_app0.bin \
    0x10000 dist/xtouch28-ota/webusb/firmware.bin
```

## Building the firmware

Two builds of the device are made from the same sources. They differ in the way the flash of the chip is cut in pieces:

| Build | The flash | Over the air |
| --- | --- | --- |
| `xtouch28-ota` | two places for the program, of 1.875 MB each | yes |
| `xtouch28-full` | one place for the program, of 3 MB | no |

```sh
pio run -e xtouch28-ota
pio run -e xtouch28-full
```

The result of a build is in `dist/<build>/`:

- `webusb/` — the parts of the flash and the list of them, for the page that flashes the device,
- `fw/firmware.bin` — the program of the device on its own,
- `ota/` — only in the build that can update itself: the program and the list of the updates.

The tests run on the computer, without the device:

```sh
./test/native/run.sh          # the parsers, the portal and the certificate
./test/host/ui/run.sh         # the screens, for both builds of the device
./test/host/site/run.sh       # the page that flashes the device
```

## The tools of the bench

The tools that talk to the device from the machine that is beside it are in
`tools/host/`, and everything they write goes to `.out/` in the project itself:
a cut of the power takes nothing away.

| The tool | What it does |
| --- | --- |
| `tools/host/reset_watch2.py` | Resets the device and writes everything it says to `.out/device/serial.log`, with the time of every line |
| `tools/host/screen_dump.py` | Puts the pieces of the screen that the device wrote to the serial port together into a picture |
| `tools/host/picture_colours.py` | Says where the colours of the plate of the objects are in a picture |
| `tools/host/screen_ppm.py` | Takes the screen of the device through the page `/mirror` and writes it as a picture |
| `tools/host/probe_portal.py` | Says when the portal of the device answers |
| `tools/host/broker_bench.py` | Asks the broker of the printer what it does with a report of nine kilobytes |

The code of the printer is a secret of the user and it is not in the files of
the tools: the bench asks for it in the environment
(`XTOUCH_PRINTER_CODE=... ./tools/host/broker_bench.py`).

The picture of the screen of the device **without the network** is described in
[docs/BRING-UP.md](docs/BRING-UP.md) (§6.1).

The page that flashes the device is built from `webflash/index.html` and published by the build on the server, together with the firmware. The place where the device looks for its updates is the address of that page, so the device and the page are always served from the same place. It can be pointed somewhere else with the environment variable `XTOUCH_OTA_BASE_URL`, and the address is also a field of the sixth step of the page of the setup, so it can be changed on the device itself.

Every build on the server gets a version of its own, so the device knows that there is something new to install.

## The page of the setup

The page of the setup is served by the device itself. It is a real HTTPS server
with a certificate the device made for itself the first time it booted, so the
browser warns that the certificate is not known — that is the price of not
sending the phone to a certificate office.

The page is **written as it is built** (`xtouch_portal_begin_to()`): the device
does not hold the whole page in its memory, so a page of seventeen kilobytes
costs almost nothing. The pieces are gathered in a buffer of two kilobytes
before they go out, so the page is a handful of records of TLS and not two
hundred small ones. The page has no outside files — no picture, no font, no
script from another place — so it works on a network without internet. The one
thing that is fetched from the internet is the reader of the pictures, and only
when the phone asks for it.

The page is a **page of sections** and not a walk: the network, the printer, the
place the status comes from, the filament of the slots and the updates are
sections of one page, and every one of them can be opened at will. The section
that is open is in the address of the browser — the address follows the
section, and `https://<address of the device>/#filament` opens the part about
the filaments at once — so the button of the browser that goes back goes to
the section that was open before it. The save is at the foot of every section
and saves the whole form, whichever section is open.

The **screen of the device** is not a section of the setup: it is a picture and
not a part of the setup, so it has a page of its own at
`https://<address of the device>/mirror`.

The page opens in about two and a half seconds: the device makes a lot of
maths for the handshake of TLS, and the page itself goes out in a handful of
pieces. The page does not wait for anything else — in particular it does not
wait for the look around for the networks, because **the radio cannot receive
anything while it is looking around**. The look is made when the radio is
carrying nothing (the device has no network of its own) or when the user asks
for it with the link under the list of the networks. When the device is trying
to reach the printer at the same time, the two want the same radio and the
same memory, and the page waits for the printer.

The device serves **one visitor at a time**. The page of the screen of the
device watches it, and that watch holds the portal while it lasts; the other
pages are quick. The screen of the device keeps working all the time in every
case.

## The certificate of the user

The printer section of the page of the setup takes **the certificate of the
user**: the certificate of the CA of his own Bambuddy, the `ca.pem` that
BambuBuddy gives to the slicer. It is not a secret — it is the public half of
a promise — so it lives in the file of the device and not in the store of the
secrets.

The certificates of BambuLab are in the chip already, for the cloud and for
the service of Bambu, and they stay there. The certificate of the user is used
**instead of** the default for the things of the user — the printer, and the
instance of Bambuddy — and a thing that does not take it is asked without it,
so the device keeps working. The page says what came of it:

> The device has your certificate (MIIC7j...). The printer took it.

The certificate of a printer carries the **serial** of the printer in it, and
not the address of the network. The core of the chip asks the certificate of
the thing for the address of the thing, so a good certificate was refused for
a name that was not in it. The device asks for the serial now, and learns the
name from the certificate itself when it has to; the certificate is always
checked in the question that counts.

## The status of the printer reaches the screen

The screen of the device does not look at the state of the printer by itself:
it waits to be told. The printer's own MQTT tells it, message by message, the
way it always did. The other sources — a Home Assistant feed, a BambuBuddy
instance over MQTT or over HTTPS, the Bambu Cloud — fill the model of the
printer in one go, and they now **say that they did**: the task of the user
takes the word and tells the screen when it comes round again.

The state of the print is a word of its own in every source, and the device has
its own words for it. The rule that turns one into the other is in
`src/xtouch/print_state.hpp`: `RUNNING` and `PRINTING` are a print that runs,
`FINISH` and `FINISHED` and `DONE` are a print that is done, `FAILED` is a
print that went wrong, and a word the device does not know is a printer that
is not printing.

**What it looks like when it is broken.** The screen shows the numbers it was
built with and never changes them, while the log of the device says that the
source answered. The status arrives; the screen is not told.

## The commands that did not go out

The commands of the screen are always written in the language of the printer,
and they always go to the printer's own MQTT. When the **status** comes from
the API of Bambuddy, the commands are translated into the addresses of that
API — the loading of a filament, the taking out of a filament, the speed of
the print, the light of the chamber, the holding and the going on of the
print, and the objects of the plate that are to be skipped.

A command that the API does not know, or that the API refuses, is **said on
the screen**:

```
THE COMMAND FAILED: the light of the chamber: THE INSTANCE DOES NOT ACCEPT THE KEY.
```

The words name the command, because a refusal that does not name the command
is a refusal the user cannot do anything about. The screen keeps saying it
until a command goes out.

The filament of a slot is written with the address that the API knows:

```
/api/v1/printers/1/slots/0/2/configure?tray_info_idx=GFL99&tray_type=PLA
```

The spool **outside** the printer is not a slot of an AMS, and the API has no
place for it: the command is refused, and the user is told that it is
refused.

A command of the **page** that could not go out because the printer was put
on hold for the page is **kept**, and not lost: the device sends it at the
connection that is made after the browser is gone, and the page says that the
command is kept. The page says that a command was written to the printer only
when it really went (the kept row and its rules are in
`src/xtouch/pending_filament.hpp`, tried without a device).

## The memory of the screen

The screen of the device and the memory of the chip share the same DRAM. The
memory of the screen is one pool of **44 KB** (`LV_MEM_SIZE` in
`resources/lv_conf.h`), and the buffer of the drawing is taken from the heap of
the chip instead of from the static memory, so that the pool can be that big.

The rule that follows from it is simple and is kept everywhere:

> **A screen that stands on top of another screen throws the other one away
> first.** The editor of the AMS and the page of the setup are drawn over the
> screen of the printer. The pool of the screen is not big enough for both, so
> the screen under is deleted before the one over is built, and it is built
> again when the one over closes.

Two more rules keep the device alive:

- Every object of the screen is made only when the pool has the room for it.
  The framework of LVGL does not check, and a device that runs out of memory
  falls over inside the framework.
- The room of the pool is measured by the harness of the screen
  (`test/host/ui`), which builds every screen of the device and writes the
  numbers down. The biggest screen of the device is the screen of the
  temperatures, and it leaves about 2.5 KB of the pool free.

The two connections of TLS (the printer and the browser of the page) are the
other big piece of memory. The library of TLS of the core is built again with
a smaller content length, so a connection asks for 5 453 bytes per buffer of
the inward room and 2 381 bytes per buffer of the outward room instead of
16 717. The plan is in [docs/TLS-MEMORY.md](docs/TLS-MEMORY.md).

The network of the chip takes its pieces out of the same memory, and it asks
for a piece of **1536 bytes** for every message it sends, whatever the size
of the message is. The pieces of the network therefore have a room of their
own, in the slow memory of the clock of the chip, and the room of TLS is
49 152 bytes — a room that is carved out of the **biggest piece** of the chip
**before** the radio is asked for the network, because the radio is what
breaks the memory of the chip in pieces. The whole story, with the
measurements, is in [docs/TLS-MEMORY.md](docs/TLS-MEMORY.md).

## Troubleshooting

If you encounter issues during the installation or operation of your BambuLab Printers Touch Screen, you can refer to the following troubleshooting steps to resolve common problems:

1. **Use a Data Cable**:

   - Ensure that you are using a data cable (not just a charging cable) to connect your touch screen to your computer during the installation process. A data cable is required for proper communication.

2. **The browser cannot talk to the screen**:

   - The installer needs a browser with Web Serial: Chrome, Edge or Opera, on a computer. Firefox and Safari cannot talk to the screen yet.
   - The page has to be opened over `https://`. A page opened from a file on the disk is refused by the browser.

3. **The screen keeps asking for the network**:

   - The name and the password of the network have to be the ones of a network the screen can see. A network of 5 GHz only, or one with a hidden name, is not seen by the screen.
   - The screen keeps the network it was given. If it does not reach it, it opens its own network again and you can set it up once more.

4. **Recalibrating the Screen**:

   The screen calibrates itself the first time it is started. If the touch does not follow the finger, the calibration can be thrown away: turn the screen off, hold the touch on the corner of the screen while turning it on, and let it calibrate again.


[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/I3I8PSAYU)
