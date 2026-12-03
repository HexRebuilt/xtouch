#include <driver/i2s.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include "xtouch/debug.h"
#include "xtouch/paths.h"
#include "xtouch/eeprom.h"
#include "xtouch/types.h"
#include "xtouch/bblp.h"
#include "xtouch/globals.h"
#include "xtouch/filesystem.h"
#include "ui/ui.h"
#include "xtouch/storage.h"
#include "xtouch/hms.h"

#if defined(__XTOUCH_SCREEN_28__)
#include "devices/2.8/screen.h"
#endif

#include "xtouch/settings.h"
#include "xtouch/net.h"
#include "xtouch/firmware.h"
#include "xtouch/mqtt.h"
#include "xtouch/sensors/chamber.h"
#include "xtouch/events.h"
#include "xtouch/connection.h"
#include "xtouch/coldboot.h"
#include "xtouch/materials.h"
#include "xtouch/materials.hpp"
#include "xtouch/cloud.h"
#include "xtouch/datasource.h"
#include "xtouch/datasource_bambuddy.hpp"
#include "xtouch/provisioning.h"

void xtouch_intro_show(void)
{
  loadScreen(-1);
  lv_timer_handler();
}

void setup()
{

#if XTOUCH_USE_SERIAL == true || XTOUCH_DEBUG_ERROR == true || XTOUCH_DEBUG_DEBUG == true || XTOUCH_DEBUG_INFO == true
  Serial.begin(115200);
#endif

  xtouch_eeprom_setup();
  xtouch_globals_init();

  // Mount the internal filesystem before anything reads config or settings.
  while (!xtouch_storage_setup())
    ;

  xtouch_screen_setup();
  xtouch_intro_show();

  xtouch_coldboot_check();

  xtouch_settings_loadSettings();

  // Material library: the built-in generic presets plus the catalogue cached
  // from the remote source (Bambuddy / Bambu Cloud).
  xtouch_materials_init();
  xtouch_materials_load_cache();

  xtouch_touch_setup();

  if (xtouch_wifi_setup())
  {
    // The portal is always there.
    //
    // The page of the setup has to be there when the user needs it: the
    // printer is away, the network changed, or the user simply wants to
    // change something. The address on the screen has to work every time,
    // so the portal does not wait for a printer to be missing.
    //
    // It comes first: the account of the cloud and the check for an update
    // both talk to the internet, and neither of them may hold the page up.
    xtouch_provision_start();

    // The account of the user, when there is one, gives the device the
    // printer it watches and the filaments of the account. It is asked
    // before anything else, so the rest of the device already knows the
    // printer it works with.
    if (xTouchConfig.xTouchCloudEmail[0] != '\0')
    {
      introCaptionSet(LV_SYMBOL_CHARGE " Connecting to the Bambu Cloud");
      lv_timer_handler();
      lv_task_handler();
      delay(32);

      xtouch_cloud_setup();
    }

    xtouch_firmware_checkOnlineFirmwareUpdate();

    xtouch_screen_setupScreenTimer();
    xtouch_setupGlobalEvents();

    // The commands go to the printer over its own MQTT connection. Without a
    // printer there is nothing to talk to: the device stays on the network
    // and opens the portal, so the user can set the printer up.
    if (xtouch_mqtt_printer_ready())
    {
      xtouch_mqtt_setup();
      xtouch_datasource_setup();
      xtouch_chamber_timer_init();

      // The device is set up, so the system comes up.
      //
      // The printer does not have to answer for that: a printer that is
      // switched off must not keep the device on the screen of the start.
      // The device waits for the printer in the background and the status
      // comes in as soon as the printer says something.
      loadScreen(0);
      xtouch_screen_startScreenTimer();

    }
    else
    {
      // The device needs the address of the printer, its serial number and
      // its code before it can talk to it. The page of the portal asks for
      // all three.
      ConsoleInfo.printf("[XTouch] There is no printer to watch yet (the address is \"%s\", the serial is %s, the code is %s)\n",
                         xtouch_mqtt_printer_host(),
                         xTouchConfig.xTouchSerialNumber[0] != '\0' ? "known" : "missing",
                         xTouchConfig.xTouchAccessCode[0] != '\0' ? "known" : "missing");

      introCaptionSet(LV_SYMBOL_WARNING " No printer");

      if (introScreenIsAlive())
      {
        lv_obj_set_style_text_color(introScreenCaption, lv_color_hex(0xFF9500), LV_PART_MAIN | LV_STATE_DEFAULT);
      }

      lv_timer_handler();

      // The screen of the setup comes up, because there is nothing else to
      // show: the device has no printer and no system to run.
      ui_provision_open(true);
    }
  }
  else
  {
    // The device has no network, so it opens one of its own and waits for
    // a phone to set it up. The screen stays awake: the name, the password
    // and the code of the network are on it.
    xtouch_setupGlobalEvents();

    xtouch_provision_start();
    ui_provision_open(false);
  }
}

void loop()
{
  lv_timer_handler();
  lv_task_handler();
  xtouch_mqtt_loop();
  xtouch_datasource_loop();
  ui_provision_update();

  // The colours of the slots in the top bar follow the status of the
  // printer. They are painted here, so the colours are right whichever
  // source the status comes from.
  ui_home_update_ams();

  // The number of the AMS units is remembered, so the editor of the AMS is
  // not empty when the printer stops talking. The file is written only when
  // the number changes, and never from the callback of the printer.
  if (bambuStatus.ams_unit_count > 0 && bambuStatus.ams_unit_count != xTouchConfig.xTouchAmsUnits)
  {
    xTouchConfig.xTouchAmsUnits = bambuStatus.ams_unit_count;
    xtouch_settings_save();
  }

  static const char *lastState = NULL;

  const char *state = xtouch_provision_task_state();

  if (state != lastState)
  {
    lastState = state;
    ConsoleInfo.printf("[XTouch] The portal task: %s\n", state);
  }

  if (xtouch_provision_saved())
  {
    // The settings were stored over the air: the device restarts with them.
    ConsoleInfo.println(F("[XTouch] The settings were stored, restarting"));
    delay(500);
    ESP.restart();
  }
}
