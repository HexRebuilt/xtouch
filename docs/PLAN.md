# XTouch 2.8 — Feature-Parity, HA Integration & SD-less Plan

Status: proposal for sign-off. No feature code written yet; only build fixes.

---

## 1. Baseline (done)

The clone now builds cleanly from a fresh checkout.

Fixes applied to reach a green build:

- `platformio.ini`: pinned `platform = espressif32@6.9.0` (the floating
  `espressif32` pulled an ESP32 core whose `WebServer` needs `WiFiServer.h`,
  and whose compiler treats the existing warnings as errors).
- Removed `FS`, `SD`, `ESPAsyncWebServer` from `lib_deps` (unused; the async
  web server dragged in the broken `WebServer` library).
- `src/ui/components/ui_comp_homecomponent.c`: added the missing `default`
  return in `printingLevelToIndex` (was `-Werror=return-type`).
- `src/ui/ui_events.c`: `onTemperatureNozzle(int32_t)` → `(int)` to match its
  declaration.
- `src/xtouch/net.h`: include `WiFiClientSecure.h` (used by the HTTPS download
  path).
- `resources/lv_conf.h` and `resources/User_Setup.h` must be copied into
  `.pio/libdeps/esp32dev/` before the first build (documented; will be
  automated with a pre-build step so a fresh clone builds without manual copy).
- `scripts/post-build.py`: writes release artifacts to repo-local `dist/`
  instead of `../xtouch-bin/`, resolves `esptool` from the PlatformIO
  toolchain, and only bumps `version.json` when `XTOUCH_BUMP_VERSION=1`.

Current size (release, `min_spiffs.csv`):

| Resource | Used | Total | Free |
|---|---|---|---|
| Flash (app0) | 1,580,629 B (80.4%) | 1,966,080 B | **385,451 B (~376 KB)** |
| RAM (static) | 108,412 B (33.1%) | 327,680 B | **219,268 B (~214 KB)** |
| FS (`spiffs` part) | — | 131,072 B (128 KB) | 128 KB |

Hardware: ESP32-2432S028R, classic ESP32, **4 MB flash, ~320 KB RAM, no PSRAM**,
240×320 TFT, XPT2046 touch.

---

## 2. The two hard constraints

Everything below is shaped by these:

1. **Flash is nearly full.** ~376 KB headroom on the current partition. Any
   meaningful feature set needs either aggressive pruning or a partition change.
2. **No PSRAM.** LVGL already reserves 28 KB (`LV_MEM_SIZE`). A TLS server plus
   async networking plus LVGL must fit in ~214 KB of static-free RAM.

### 2.1 Partition decision (needs sign-off)

`min_spiffs.csv` gives two 1.875 MB OTA slots and a 128 KB FS. Two viable paths:

- **A — Keep OTA (recommended for "retain all functionality").** Stay on
  `min_spiffs`, keep the app under ~1.85 MB by pruning (see §2.2), store only
  JSON in the 128 KB FS. In-device OTA keeps working.
- **B — Full feature set (no in-device OTA).** Switch to `huge_app.csv`
  (~3 MB app, ~0.9 MB FS) or a custom single-app table. More room for
  multi-printer, Klipper, previews, material DB — but in-device OTA is lost;
  updates go through USB / web flasher only.

A hybrid is possible: ship **two build environments** — `xtouch28-ota`
(compact, path A) and `xtouch28-full` (path B) — from the same sources behind
`build_flags` feature switches.

### 2.2 Flash pruning candidates (to buy room under path A)

- `src/xtouch/bbl/bbl-errors.c` is a generated error database compiled into the
  image. Measure its size; if large, move to FS or trim to codes actually
  surfaced.
- Unused LVGL fonts/widgets: only `MONTSERRAT_14` and `_28` are enabled today —
  keep it that way; enable `LV_USE_QRCODE` (small) but avoid extra fonts.
- Compile-time feature flags so disabled modules cost zero flash.

---

## 3. Gap analysis: 2.8 today vs 5" Pro

Sources: public repo (`src/devices/2.8` only) and archived `xperiments.in/xtouch-pro`.

| Capability | 5" Pro | 2.8 today | Target here | Feasible on 2.8? |
|---|---|---|---|---|
| Local Bambu printer control | yes | yes (`mqtt.h`, `device.h`) | keep | yes |
| Bambu Cloud printers | up to 10 | no (develop branch has login/pair) | optional, 1–3 | partial (RAM/flash) |
| Multi-printer (local) | up to 10 | 1 | 3–5 | yes with refactor |
| Klipper printers | up to 10 | no | phase 6, optional | yes, large effort |
| AMS status | full | presence + active tray | keep | yes |
| AMS per-slot filament editing | full | **none** | full, multi-AMS | **yes** |
| Custom material presets | yes | no | yes (JSON DB) | yes |
| Temp / fan profiles | yes | no | yes | yes |
| Skip objects | yes | no | yes (MQTT) | yes |
| Preview images | yes | no | optional | tight (no PSRAM) |
| HA direct integration | n/a | no | **yes** | yes |
| Bambuddy | n/a | no | **yes** | yes |
| SD card | not required | **required at boot** | **removed** | yes (128 KB FS + NVS) |
| AP provisioning + QR | n/a | no | **yes** | yes |
| HTTPS config portal | n/a | no | **yes** | tight but yes |

Note: ESPHome is **not** an option — this is an Arduino/C++ firmware, not an
ESPHome YAML project. The correct flashing paths are USB and the browser
**ESP Web Tools** flasher (§7).

---

## 4. Architecture changes

### 4.1 Storage abstraction (remove SD)

Today every config/settings/touch/OTA artifact lives on `SD`
(`filesystem.h`, `paths.h`, `settings.h`, `sdcard.h`, `net.h`, `firmware.h`).
Boot hard-loops until an SD card mounts (`main.cpp` → `xtouch_sdcard_setup`).

Plan:

- Introduce `src/xtouch/storage.h` with a thin API over **LittleFS**
  (`xtouch_fs_read/write/exists/remove`, `xtouch_fs_json_read/write`).
- Migrate: `config.json`, settings, touch calibration, cloud cache → LittleFS.
  These are all small (KB), so the 128 KB partition is sufficient.
- Small scalars (TFT flip, brightness, calibration magic) → **NVS**
  (`Preferences`), which survives OTA and is more robust than a file.
- OTA download: stream directly into `Update` (no SD staging file), verify MD5
  on the fly.
- `main.cpp`: remove the SD hard-loop; boot from LittleFS, and if LittleFS is
  empty, enter provisioning (§6).
- Keep an optional SD path behind a flag for users who still want it.

Note: `platformio.ini` says `board_build.filesystem = littlefs` but the code
uses `SPIFFS`. Standardize on **LittleFS** (mounts the `spiffs`-subtype
partition fine) and drop `SPIFFS` calls.

Files: `storage.h` (new), `filesystem.h`, `paths.h`, `settings.h`, `sdcard.h`,
`net.h`, `firmware.h`, `eeprom.h`, `main.cpp`, `devices/2.8/touch.h`.

### 4.2 Data-source abstraction (printer / HA / Bambuddy)

Today `mqtt.h` talks directly to one printer as `bblp` + access code, parsing
`push_status` into `bambuStatus`.

Plan: a `DataSource` interface with three implementations, all writing into the
same `bambuStatus` + a new AMS model:

- **PrinterLocal** (existing): direct printer MQTT.
- **HomeAssistantMQTT**: subscribe to the user's HA broker; map HA entity topics
  (or a documented topic contract) → `bambuStatus`. Configurable host, port,
  user, pass, base topic. This is the "pull data from the MQTT channel" option.
- **BambuddyREST**: poll Bambuddy HTTP API for status; POST commands back.
  Configurable base URL + API key. (Bambuddy also publishes MQTT; support its
  topic contract as a variant.)

UI: a Settings → Data Source screen to pick source and enter credentials,
persisted in LittleFS.

Files: `src/xtouch/datasource/` (new), `mqtt.h` (refactor into PrinterLocal),
`config.h`, `settings.h`, new settings screen.

### 4.3 Full AMS model + editing

Today `types.h` stores only `m_ams_id` / `m_tray_id` / status bits — no per-slot
filament data, and `ams.c` only parses `tray_now`/status.

Plan:

- Extend `types.h` with `XTouchAmsUnit[]` → `XTouchAmsTray[]`:
  `tray_type`, `tray_color` (RRGGBBAA), `tray_info_idx`, `nozzle_temp_min/max`,
  `remain`, `exist`, per unit `id`, `humidity`, `temp`.
- Parse the `ams` array from `push_status` (multiple units, each `tray[]`).
- Add `xtouch_device_set_ams_filament(ams_id, tray_id, tray_type, color,
  tray_info_idx, temp_min, temp_max)` emitting the `ams_filament_setting`
  command (verified payload shape below).
- UI (240×320): AMS slot grid → tap slot → edit sheet (type picker, colour,
  temp min/max, preset picker) → apply. Scroll for multi-AMS.
- Preset list: built-in Bambu/Generic presets as a JSON table in LittleFS;
  custom presets editable on-device or via the web portal.

Verified command shape:

```json
{"print":{"sequence_id":"0","command":"ams_filament_setting",
 "ams_id":0,"tray_id":0,"tray_info_idx":"GFL99","tray_color":"FF0000FF",
 "nozzle_temp_min":190,"nozzle_temp_max":230,"tray_type":"PLA"}}
```

Files: `types.h`, `ams.c`, `device.h`, `mqtt.h`, `ui/components/ui_comp_filamentcomponent.c`,
new `ui/components/ui_comp_amsedit.c`, `ui/screens/ui_filamentScreen.c`,
`ui_msgs.h`, `ui_loaders.c`.

### 4.4 Provisioning (no WiFi → AP + QR + HTTPS)

Boot logic: if no valid WiFi config in LittleFS → start SoftAP.

- SSID: `XTouch-XXXX` (last MAC bytes). Password: generated, stored in NVS.
- On-screen: SSID, password, and a **QR code** encoding
  `WIFI:T:WPA;S:<ssid>;P:<pass>;;` so phones join in one scan. Enable
  `LV_USE_QRCODE` in `lv_conf.h` (currently `0`).
- Captive portal page over **HTTPS** with a self-signed certificate:
  - Ship a per-build self-signed cert/key pair in firmware (simple, unique per
    build not per device), **or**
  - Generate a per-device cert at first boot with mbedTLS and store in NVS
    (better; ~1–3 s one-time cost, more code).
  - Page collects SSID/password → writes LittleFS → reboot into normal mode.
- Use a TLS-capable server sized for no-PSRAM (single concurrent client). If
  full async TLS is too heavy, use the synchronous `WiFiServerSecure`-based
  server during provisioning only, with LVGL in a reduced mode.

Files: `src/xtouch/provisioning.h` (new), `connection.h`, `main.cpp`,
`ui/screens/ui_provisioningScreen.c` (new), `lv_conf.h`.

---

## 5. Phased plan (each phase is independently shippable)

### Phase 1 — Storage foundation + SD removal
- `storage.h` over LittleFS + NVS; migrate config/settings/touch/cloud.
- Remove SD hard-loop; OTA streams to `Update`.
- Acceptance: boots and runs with **no SD card**; settings survive reboot and
  OTA; `pio run` still green.
- Files: §4.1.

### Phase 2 — Full AMS editing (multi-AMS) — **done**
- AMS model + `ams` array parsing + `ams_filament_setting` + edit UI + presets.
- Acceptance: set type/colour/temps on any slot of any AMS unit from the 2.8
  screen; printer reflects it; multiple AMS units listed and editable.
- Files: §4.3.
- Shipped in `0909286`+:
  - `types.h`: `XTouchAmsUnit` / `XTouchAmsTray` (up to 4 units × 4 trays),
    the external spool (`vt_tray`, ids 254/255) and the pending
    `ams_filament_setting` payload.
  - `ams_data.hpp`: one parser for the printer's `push_status` **and** a
    Bambuddy MQTT status (same field shape), including the per-unit
    `tray_exist_bits` presence mask.
  - `device.h`: `ams_filament_setting` with Bambu Studio's addressing
    (`ams_id` = unit, `slot_id`/`tray_id` = local slot; external spool =
    `ams_id` 255 + `tray_id` 254) and `ams_change_filament` to load a slot.
  - `materials.h` / `materials.c` / `materials.hpp`: the material library
    (generic presets + remote catalogue + manual entries) with a LittleFS cache.
  - `ui_comp_amseditor.c`: the AMS manager (one unit per page), the slot view
    (choose / load / clear), the material picker (type filters, paging) and the
    manual material editor. Reached from the filament screen via **AMS SLOTS**.
  - `materials_remote.cpp`: pulls the catalogue from a Bambuddy instance
    (`GET /api/v1/printers/inventory-filaments`), configured from the editor's
    **SRC** view (address + optional API key, persisted in `settings.json`).
- Verified command shape (Bambu Studio `command_ams_filament_settings` and the
  Bambu Studio → printer captures quoted by Bambuddy):
  `{"print":{"command":"ams_filament_setting","ams_id":0,"slot_id":1,"tray_id":1,
  "tray_info_idx":"GFA00","tray_type":"PLA","tray_color":"C8A26BFF",
  "nozzle_temp_min":200,"nozzle_temp_max":230,"sequence_id":"…"}}`
- Generic filament ids (the ones the printer resolves by material) are taken
  from Bambuddy's `GENERIC_FILAMENT_IDS`: PLA `GFL99`, PETG `GFG99`, ABS
  `GFB99`, ASA `GFB98`, TPU `GFU99`, PA `GFN99`, PC `GFC99`, PLA-CF `GFL98`,
  PETG-CF `GFG98`, PA-CF `GFN98`, PLA Silk `GFL96`, PLA High Speed `GFL95`,
  PETG HF `GFG96`, PCTG `GFG97`, PVA `GFS99`, HIPS `GFS98`, PE `GFP99`,
  PP `GFP97`.
- Note for the slicer side: `tray_info_idx` must be an id the **printer**
  knows (Bambu catalogue). OrcaSlicer 2.4+ stopped syncing custom filaments to
  Bambu Cloud, so an Orca-only preset cannot reach the printer — Orca Cloud is
  therefore useful for *type and temperatures*, not for the slot id.

### Phase 3 — Data-source abstraction + HA MQTT + Bambuddy
- `DataSource` interface; refactor PrinterLocal; add HA MQTT and Bambuddy REST;
  Settings UI to choose + configure.
- Acceptance: status/AMS render from each source; commands route to the active
  source; credentials persist.
- Files: §4.2.
- Shipped in `0909286`+:
  - `datasource.h`: the source choice and the helpers around it. The printer
    connection always stays open, because the **commands** only the printer
    accepts; the source only decides where the **status** comes from.
  - `datasource_bambuddy.hpp`: one mapper for the Bambuddy MQTT status and the
    Bambuddy REST status. The fields are the ones the printer uses, so the
    same model fills either way.
  - `datasource_config.cpp`: the source and its credentials in `settings.json`.
  - The source is picked in the AMS editor (**STS**): the printer's own MQTT,
    Bambuddy over MQTT, Bambuddy over REST or a Home Assistant MQTT feed.
    Only the fields the chosen source needs are shown.
  - A Home Assistant feed has a topic of its own, so **TOPIC** can be set
    outright. Without it the Bambuddy default
    `"<prefix>/printers/<serial>/status"` is used.
- The bugs this phase uncovered in the existing firmware:
  - `tray_now` was read as a string although the printer sends a number, so
    `strlen` ran on a null pointer on every status update.
  - `m_tray_now` was never assigned, although the load and unload buttons are
    gated on it. They could therefore never be enabled.
  - The presence masks (`ams_exist_bits`, `tray_exist_bits`, ...) are
    hexadecimal strings and were read as decimal, so `"e"` became 0 and every
    slot looked empty.
  - The settings document was 256 bytes for 19 keys, so ArduinoJson silently
    dropped what did not fit and the settings were lost on every save.
  - The global `tray_exist_bits` mask covers every unit, but every unit read
    its own bits from it. The layout is now the one Bambu Studio and
    Bambuddy use: `ams_id * 4 + slot` for a regular AMS, `16 + (ams_id - 128)`
    for an AMS-HT, `28 + slot` for a rack AMS and `24 + slot` for the A2L AMS
    Lite, whose physical unit id 16 is folded to 6.
- The parser and the two AMS commands are covered by a native test
  (`test/native/run.sh`, 91 checks): the payload shapes of the printer and of
  Bambuddy, the bit layout, the hexadecimal masks and the addressing of
  `ams_filament_setting` and `ams_change_filament`.

### Phase 4 — AP provisioning + HTTPS + QR — **done**
- SoftAP fallback, on-screen QR, HTTPS config portal, credential capture.
- Acceptance: fresh device with no config shows QR; phone joins and submits
  WiFi; device reboots online; HTTPS page served with self-signed cert.
- Files: §4.4.

**What was built**

- A portable core, one file per part, each with its own native test:
  `provision_form.hpp` (the form of the portal), `provision_http.hpp` (the
  request and the answer), `provision_sec1.hpp` (the key in the format the
  library reads), `provision_cert.hpp` (the certificate of the device),
  `provision_tls.hpp` (the handshake), `provision_net.hpp` (the name of the
  network and the text of the code) and `provision_portal.hpp` (the page).
  The core has no dependency on the device, so it is tested on the host.
- The device side is thin: `src/xtouch/provisioning.{h,cpp}` opens the access
  point, keeps the password and the certificate in NVS (`xtouchap`), and
  serves the portal on port 443 from its own FreeRTOS task so the screen
  stays alive.
- The certificate is made by the device itself: a key of the curve P-256 and
  a certificate for the address of the portal, both in NVS, so the phone
  sees a certificate of the device and not of every device there is.
- The screen of the portal (`src/ui/components/ui_comp_provision.c`) shows the
  name of the network, the password, the address of the portal and the code.
  The code stands on a white card with square corners, because a round
  corner cuts into the light margin a phone needs to read it.
- The settings screen got a **NETWORK** entry that opens the portal, and the
  device opens it by itself when it has no network at all.

**How it was tested**

- 308 native checks (`test/native/run.sh`): the parser of the AMS, the seven
  parts of the provisioning core, the certificate and the key checked by
  OpenSSL, and a real TLS 1.2 handshake against `openssl s_client`.
- 420 checks of the screen (`test/host/ui/`): the harness builds the very
  same screens on the host with the very same pool of memory as the device,
  so the screen is measured, not guessed. The code is compared square by
  square with the code the library draws, and it is read back by a real
  scanner (`zbarimg`).
- The edge of the memory is walked through step by step, with a short name
  and with a long one: the device may not fall over at any step, and the
  code is left out only when there is really no room for it.
- The room the screen keeps for the code follows the length of the text,
  because the library needs more room for a code with more squares. The
  numbers are checked against the library itself for every length between
  one and 256 bytes.

**What was found and fixed on the way**

- The four screens that are not the home parented the side bar to a screen
  that had been thrown away already.
- The tables of the error codes stood in the memory of the chip (twenty
  kilobytes) because `PROGMEM` is empty on this chip; they are in the flash
  now.
- The room for the code did not count the characters that have to be
  escaped, so a name with a `;` could be written past the end of the buffer.
- A failed allocation of the framework froze the screen; the device now
  restarts itself instead.
- The pool of the framework was too small for the portal over the settings
  screen: it is 48 kilobytes now, with the tables of the errors in the flash.

### Phase 5 — Flashing & delivery — **done**

- Auto-copy `lv_conf.h`/`User_Setup.h` in pre-build (fresh-clone builds).
- GitHub Actions: build `xtouch28-ota` + `xtouch28-full`, publish `dist/` to
  GitHub Pages with an **ESP Web Tools** page (`manifest.json` already produced).
- Acceptance: one-click browser flash from the Pages URL; CI builds both envs.
- Files: `scripts/pre-build.py`, `.github/workflows/`, `webflash/` (new).

#### What was built

- **Two builds** (`platformio.ini`, a `[common]` section and two environments):
  - `xtouch28-ota` — `min_spiffs.csv` (app0 + app1 of 1.875 MB, 128 KB of
    LittleFS), the device can update itself over the air.
  - `xtouch28-full` — `huge_app.csv` (one app of 3 MB, 896 KB of LittleFS), no
    update over the air. The build says so with `XTOUCH_OTA_SUPPORTED=0`: the
    code returns at once and the settings screen does not show a switch that
    could never work.
- **The artefacts of a build** are in `dist/<build>/` (`ota/`, `webusb/`, `fw/`),
  so the two builds never write over each other. The script of the build no
  longer knows the name of the build: it asks the build where it is.
- **The page that flashes the device** (`webflash/index.html`) uses ESP Web
  Tools 10.5.2 from a pinned address. It offers the two builds, says which one
  is the one to use, reads the version of each build out of its own list, and
  explains what to do when the browser refuses.
- **The list of the parts of the flash** names the four parts and where each of
  them belongs, the way ESP Web Tools expects them. The single file with
  everything in it is still made, for the people who flash the device with the
  tools of the chip.
- **The place where the device looks for its updates** is the address of the
  page that flashes it. It is set by the build (`XTOUCH_OTA_BASE_URL`), can be
  changed in the portal of the device, and is written into the configuration
  the device reads at boot.
- **The build on the server** (`build.yml`) runs the tests first, then builds
  both environments, then publishes the page and the firmware to GitHub Pages.
  Every action is pinned to a commit, the jobs wait for each other, a new push
  throws away the work of the old one, and the permissions are the smallest
  that work.

#### How it was tested

- The **native suite** grew a test for the list of the updates (11 checks) and
  a check for the new field of the portal (the place of the updates).
- A **test for the version** (5 checks): the build on the server gives every
  build a version of its own, so the device knows that there is something new
  to install, and the name of the program and the version inside the program
  are always the same.
- A **new test for the published page** (`test/host/site/`) builds the site the
  same way the server does and checks it: the page is there, every part of
  every list is there and at its own place, the single file has every part at
  its own place, the list of the updates names a program that is really there
  with the right fingerprint, and the program of the device fits in the place
  the table of the flash gives it (48 checks).
- The **harness of the screen** is built for both builds of the device now,
  because the only thing the user sees of the difference is the switch for the
  updates: the build that cannot update itself over the air does not offer it
  (421 checks each).
- Both builds were made and linked: the standard build is 1,624,925 bytes of a
  1,966,080 byte place (82.6%), the full build 1,601,089 bytes of 3,145,728
  (50.9%). The static memory is 116,368 bytes of the 124,580 bytes of the
  segment of the chip.
- A **fresh clone** was made and both builds were made in it, with the tests,
  to be sure that the build does not need anything that is not in the sources.

#### What was found and fixed

- The name of the build was written in three places (the library of the tests,
  the script of the build, the page) and broke when the build was renamed. The
  tests now look for the library wherever the build put it.
- The header of the form of the portal was included from two places and gave
  two copies of every function. The functions are inline now.
- The list of the parts of the flash named one part with the whole program of
  the device in it. The parts are named apart now, and the empty update table
  is part of the list, so a device that is flashed can be updated over the air.
- The list of the updates offered the program with the highest name, not the
  program with the highest version: `1.2.3` was offered instead of `1.10.0`.
  The versions are compared as numbers now.
- The build had no way to say where its updates are; the address was written
  in the source. It is a build flag now, and the portal can change it too.
- Every build on the server had the same version, so the device would never
  see anything new to install. The number of the build is added to the
  version of the file now.
- The script of the build could not find the script that knows the version,
  because the build runs it without a file name. The build itself says where
  the project is.

### Phase 6 — Pro extras (optional, prioritized after sign-off)
- Skip objects (MQTT `skip_objects`), temp/fan profiles, custom material presets,
  multi-printer (3–5), Bambu Cloud, Klipper (Moonraker).
- Each behind a build flag; path B (no OTA) if flash demands it.

### Phase 6a — The Bambu Cloud — **done**

The account of the user gives the device the printers of the account, the code
of the printer and the filaments of the account. The device asks the account
by itself, so the user does not have to type the code of the printer by hand.

#### What was built
- `cloud.h` — what the rest of the firmware talks to.
- `cloud_core.hpp` — the parts that need no network: the places of the cloud
  (the accounts of China live on another address), what the answers look like
  and how they are read. Free of Arduino, so the native test checks it.
- `cloud.cpp` — the parts that do need the network: the sign in, the list of
  the printers, the filaments of the account and the presets of the account.
- `datasource_cloud.hpp` — the status that comes from the cloud. The cloud
  publishes the very same payload the printer publishes itself, so the same
  reader serves both.
- The account lives in the **portal**, not on the small screen: the region,
  the email, the password and the choice of the printer are typed on the
  phone. The screen shows the printer the device watches and opens the portal
  when it is touched.
- The printer of the account is chosen out of a list in the portal. With one
  printer in the account the device pairs with it by itself.
- **Forgetting the printer** is a button in the portal. The account stays, so
  the user can pair again later, but the device does not pick a printer by
  itself any more.

#### The places of the cloud
| What | Where |
|---|---|
| Sign in | `https://api.bambulab.com/v1/user-service/user/login` |
| The printers of the account | `https://api.bambulab.com/v1/iot-service/api/user/bind` |
| The filaments of the account | `https://api.bambulab.com/v1/design-user-service/my/filament/v2` |
| The presets of the account | `https://api.bambulab.com/v1/iot-service/api/slicer/setting?version=1.10.0.89&public=false` |
| The status of the printer | `us.mqtt.bambulab.com:8883`, topic `device/<serial>/status` |

The accounts of China use `api.bambulab.cn` and `cn.mqtt.bambulab.com`. The
certificate of the cloud is pinned, so the password of the account only ever
goes to the cloud. The name of the user is in the token of the account, and
the token is the password of the connection to the printers in the cloud.

#### How it was tested
- `test/native/cloud_test.cpp` (82 checks): the places of the cloud, the
  reading of the token, the name of the user, the answer of the sign in, the
  printers of the account, the filaments of the account and the presets.
- `test/native/provision_portal_test.cpp`: the list of the printers, the
  printer that is chosen and the way out of the cloud.
- The harness of the screen (421 checks) builds the settings screen with the
  new row and measures the memory of the worst case.

#### What the upstream branch had, and what happened to it
The branch `develop` of the upstream project carried a first attempt at the
cloud. It was not taken as it is: it read the configuration from the SD card,
it restarted the device when something was wrong, it chose the printer with a
roller that blocked the screen, and it had no test. The account and the
printer of the account are chosen in the portal here, the pair is kept on the
disk of the device and the branch is not needed any more.

### One branch

The work of the project happens on `main`. The branches of the upstream
project were inherited with the first clone and are not needed here: the
`upstream` remote keeps them, so nothing is lost by closing them in the fork.

---

## 6. Risks

- **Flash ceiling**: path A caps added features; path B loses OTA. Mitigation:
  dual build environments.
- **RAM / TLS**: HTTPS + async + LVGL on 214 KB free is tight. Mitigation:
  provisioning-only synchronous TLS, single client, reduced LVGL.
- **Self-signed cert UX**: browsers warn; document the bypass and/or generate
  per-device certs.
- **Bambuddy/HA topic contracts** may differ by version; pin to documented
  topics and make them configurable.
- **Cloud/Klipper scope** is large; treat as phase 6.

---

## 7. Flashing (ESPHome clarification)

ESPHome cannot build this firmware. The supported paths are:

1. **USB** via PlatformIO (`pio run -t upload`) or `esptool`.
2. **Browser** via ESP Web Tools using `dist/<build>/webusb/webusb.manifest.json` —
   hostable on GitHub Pages and embeddable in a Home Assistant dashboard
   (iframe / local page). This satisfies "Git-hosted webpage to flash".

The page of this project (`webflash/index.html`) is published by the build on
the server together with the firmware, so the address of the page and the
address where the device looks for its updates are the same.

---

## 8. Decisions (locked)

1. Partition strategy: **both build variants if space allows** — `xtouch28-ota`
   (compact, keeps in-device OTA) and `xtouch28-full` (large single app, no
   OTA). Same sources behind feature flags. If the compact variant cannot hold
   a feature, that feature is `full`-only and documented as such.
2. Data sources: **both in Phase 3** — DataSource abstraction, then HA MQTT and
   Bambuddy REST, selectable in settings.
3. HTTPS cert: **per-device generated** at first boot with mbedTLS, stored in
   NVS.
4. Klipper: **in scope, Phase 6** (Moonraker), `full` build only.

### The secrets of the device — **done**

The passwords of the device are not in the files of the device any more: they
live in the NVS of the chip.

| Secret | Where it was | Where it is now |
|---|---|---|
| The password of the network | `/xtouch.json` | NVS, group `device` |
| The code of the printer | `/xtouch.json`, `/xtouch/printers.json`, `/xtouch/pair.json` | NVS, group `device` and group `printers` |
| The password of the account | `/xtouch.json` | NVS, group `device` |
| The key of Bambuddy | `/xtouch/settings.json` | NVS, group `device` |
| The password of the broker | `/xtouch/settings.json` | NVS, group `device` |

- `secrets.h` — the names of the secrets and what happens to them. Free of
  Arduino, so the native test checks it.
- `secrets.cpp` — the store of the device: the NVS of the chip.
- A device that was set up with an older firmware keeps its passwords in its
  files until the first boot with this firmware; the first boot moves them
  to the NVS and writes the files again without them.
- **A secret that cannot be stored stays in the file it came from.** A device
  with a broken NVS still reaches its printer: the device never loses its
  printer because of this.
- The NVS is not encrypted without the encryption of the flash, so this is a
  step and not a wall.

### The first hands-on test

The list of what to do with a device in a hand, in the order of the first
boot, is in [BRING-UP.md](BRING-UP.md): the access point of the device, the
portal, the account of the cloud, the source of the status, the material of
the AMS, the secrets and the corners of the small screen.

### Immediate execution order

Phase 1 (storage foundation + SD removal) starts now. Phase 1 must keep a green
build and working local printer control at every step; HA/Bambuddy reconnection
is re-validated after each storage change.

