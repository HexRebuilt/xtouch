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
  ui_introScreen_screen_init();
  lv_disp_load_scr(introScreen);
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
    // The account of the user, when there is one, gives the device the
    // printer it watches and the filaments of the account. It is asked
    // before anything else, so the rest of the device already knows the
    // printer it works with.
    if (xTouchConfig.xTouchCloudEmail[0] != '\0')
    {
      lv_label_set_text(introScreenCaption, LV_SYMBOL_CHARGE " Connecting to the Bambu Cloud");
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
    }
    else
    {
      ConsoleInfo.println(F("[XTouch] There is no printer to watch yet"));

      lv_label_set_text(introScreenCaption, LV_SYMBOL_WARNING " No printer");
      lv_obj_set_style_text_color(introScreenCaption, lv_color_hex(0xFF9500), LV_PART_MAIN | LV_STATE_DEFAULT);
      lv_timer_handler();

      xtouch_provision_start();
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

  if (xtouch_provision_saved())
  {
    // The settings were stored over the air: the device restarts with them.
    ConsoleInfo.println(F("[XTouch] The settings were stored, restarting"));
    delay(500);
    ESP.restart();
  }
}
