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
- **Temperature Monitoring**: Real-time display of nozzle, bed, and chamber temperatures.
- **Printing Control**: Full control over your print job, including the ability to change print speed during printing.
- **Precise Control**: Control your printer's XYZ position with adjustable head movement steps (1mm and 10mm).
- **Filament Handling**: Load, unload, extrude, and retract filament.
- **The material of the AMS**: The screen of the filament shows every unit of the AMS and every slot of it. The material of a slot is chosen out of the presets of the firmware, out of the spools of the user (the inventory of the Bambu Cloud account or of a Bambuddy instance) or out of a material of the user's own.
- **Where the status comes from**: The screen always sends its commands to the printer itself. The state it shows can come from the printer, from a Home Assistant feed of the user (MQTT), from a Bambuddy instance (MQTT or HTTPS) or from the Bambu Cloud.
- **The Bambu Cloud**: The account of the user gives the screen its printers and the spools of the user, so the screen can be paired with a printer without typing the code of the printer by hand. The account is filled in on the phone, in the page of the setup.
- **The page of the setup is a wizard**: four steps — the network of the screen, the printer, the place the status comes from and the updates. The page is on the network of the user when the screen is on it, so the phone does not have to join a network of the screen first, and the QR code on the screen opens the page.
- **The phone reads the label of the printer**: a button in the page of the setup reads a picture of the label of the printer with the camera of the phone and fills in the host, the code, the serial and the model. The picture never leaves the phone. The reader is a program of the internet, so the phone needs internet for it; every field can also be typed by hand.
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

The page is a **wizard** of four steps:

1. **The network of the screen** — a list of the networks around the screen with a search; pick one or type the name. The password of the network is only needed here.
2. **The printer** — the address, the access code, the serial number and the model. The button **Read the picture** lets the phone read the label of the printer with its camera and fill these in; the picture never leaves the phone. The account of the Bambu Cloud is filled in here as well, with the printer of the account in a list.
3. **Where the status comes from** — the printer itself, a Bambuddy instance, a Home Assistant feed or the Bambu Cloud, with the fields of the source that is chosen.
4. **The updates of the screen** — where the screen looks for its updates, and the way out of the cloud.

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

- **Top Bar**: Displays WiFi, camera, timelapse, and AMS status.
- **Light Control**: Toggle the printer's light on/off.
- **Temperature Indicators**: Real-time nozzle, bed, and chamber temperature indicators.
- **Status Area**: The Status Area on the touch screen serves two main purposes:

  - **Idle State**: When the printer is not in use, it displays a "Ready" message with the main logo.
  - **Printing State**: During printing, it provides pause/stop buttons, a progress bar, layer info, and a print speed selector for real-time control and monitoring.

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
- **The material**: The editor offers the presets of the firmware, the spools of the user (the inventory of the Bambu Cloud account or of a Bambuddy instance) and a material of the user's own. The spools of the user come first.
- **The source of the material**: The row `SRC` of the editor sets where the spools of the user come from; the row `STS` sets where the state of the printer comes from.

### Settings Screen

#### LCD

- **Change Backlight**: In the "Change Backlight" settings, you can adjust the screen backlight to your preferred brightness level.
- **Set Screen Sleep Time**: Set Screen Sleep Time: Adjusts the screen's inactivity timer. When the screen is idle for the specified time (in minutes), it enters sleep mode to save power. Set to 0 to keep the screen always active. During an active print job, the screen stays on for real-time monitoring.
- **Invert Screen Colors**: Toggle to reverse screen colors. Useful for addressing compatibility issues with certain devices.
- **Flip Screen**: Flip the screen orientation.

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

The page that flashes the device is built from `webflash/index.html` and published by the build on the server, together with the firmware. The place where the device looks for its updates is the address of that page, so the device and the page are always served from the same place. It can be pointed somewhere else with the environment variable `XTOUCH_OTA_BASE_URL`, and the address is also a field of the fourth step of the page of the setup, so it can be changed on the device itself.

Every build on the server gets a version of its own, so the device knows that there is something new to install.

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
