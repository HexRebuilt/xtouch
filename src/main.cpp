#include <driver/i2s.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <freertos/task.h>
#include "xtouch/debug.h"
#include "xtouch/paths.h"
#include "xtouch/eeprom.h"
#include "xtouch/types.h"
#include "xtouch/bblp.h"
#include "xtouch/globals.h"
#include "xtouch/loop_state.h"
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
#include "xtouch/mirror.h"
#include "xtouch/heap.h"
#include "ui/components/ui_comp_objectskip.h"

// The diagnosis of the memory of the device.
//
// The memory of the chip is checked, the room behind the buffer of the
// drawing is looked at, and the room that is left in the stack of the task
// is told. The three of them say where the memory of the device was hurt.
static void xtouch_diagnose(const char *when)
{
  Serial.printf("[TRACE] %s: %d bytes written behind the buffer of the drawing, the stack of the task has %d bytes left\n",
                when,
                xtouch_screen_draw_guard_damage(),
                (int)uxTaskGetStackHighWaterMark(NULL));

  xtouch_heap_check(when);
}

void xtouch_intro_show(void)
{
  loadScreen(-1);
  xtouch_diagnose("the intro screen is built");
  lv_timer_handler();
  xtouch_diagnose("the intro screen is drawn");
}
void setup()
{

#if XTOUCH_USE_SERIAL == true || XTOUCH_DEBUG_ERROR == true || XTOUCH_DEBUG_DEBUG == true || XTOUCH_DEBUG_INFO == true
  Serial.begin(115200);
#endif

  xtouch_heap_trace("the device starts");
  xtouch_heap_check("the device starts");

  xtouch_eeprom_setup();
  xtouch_globals_init();

  // Mount the internal filesystem before anything reads config or settings.
  while (!xtouch_storage_setup())
    ;

  xtouch_heap_check("the files are mounted");

  xtouch_screen_setup();
  xtouch_heap_check("the screen is set up");

  xtouch_intro_show();

  xtouch_heap_trace("the screen of the start is up");

  xtouch_coldboot_check();

  xtouch_settings_loadSettings();

  // The reader of the message of the printer takes its room before the page
  // of the setup takes its own.
  //
  // Both need a big piece of the memory of the chip, and the memory is in
  // one piece only here, at the start of the device.
  xtouch_mqtt_prepare();

  xtouch_heap_trace("the reader of the printer is ready");

  // The secure side of the page of the setup is made here, before the
  // network of the user is up.
  //
  // The certificate of the device and its key are read out of the memory of
  // the chip here, while the memory is still in one piece, and the shadow of
  // the screen is taken. The two pieces of sixteen kilobytes of the
  // handshake are not taken here: they are taken when a browser comes, from
  // the room of the printer, and given back when the browser is gone.
  xtouch_provision_prepare();

  xtouch_heap_trace("the secure side of the page is ready");

  // Material library: the built-in generic presets plus the catalogue cached
  // from the remote source (Bambuddy / Bambu Cloud).
  xtouch_materials_init();
  xtouch_materials_load_cache();

  xtouch_touch_setup();

  xtouch_heap_trace("before the network");

  if (xtouch_wifi_setup())
  {
    xtouch_heap_trace("after the network");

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

// The place the device is at, and the number of times it has been there.
//
// The numbers are here so the trace can say where the device was when the
// connection of the printer was being made: the handshake of TLS takes
// seconds, and the screen has to go on being drawn all that time.
volatile uint32_t xtouch_loop_stage = 0;
volatile uint32_t xtouch_loop_beats = 0;
void loop()
{
  xtouch_loop_beats++;

  xtouch_loop_stage = 1;
  lv_timer_handler();
  xtouch_loop_stage = 2;
  lv_task_handler();
  xtouch_loop_stage = 3;
  xtouch_mqtt_loop();
  xtouch_loop_stage = 4;
  xtouch_datasource_loop();
  xtouch_loop_stage = 5;
  ui_provision_update();
  xtouch_loop_stage = 6;

  // The network of the user may go away while the device is on: the router
  // may restart or the access point may change. The device asks for the
  // network again by itself, so the page of the setup and the printer come
  // back without the user doing anything.
  //
  // The function does not wait for the network: the radio asks for it and
  // says when it is there.
  xtouch_wifi_keep_alive();

  xtouch_loop_stage = 0;

  // The portal asked for the screen to be drawn again, so the shadow of the
  // screen that the portal sends to the browser is filled from the top.
  //
  // The screen is drawn here and not in the task of the portal: the
  // framework of the screen belongs to this task alone.
  if (xtouch_mirror_capture_wanted())
  {
    lv_obj_invalidate(lv_scr_act());
    lv_obj_invalidate(lv_layer_top());
    lv_refr_now(lv_disp_get_default());
    xtouch_mirror_capture_done();
  }

  // The colours of the slots in the top bar follow the status of the
  // printer. They are painted here, so the colours are right whichever
  // source the status comes from.
  ui_home_update_ams();

#ifdef XTOUCH_DEBUG_OBJECTS
  // The build of the test of the objects of the plate.
  //
  // The device pretends that the printer is printing, so the button of the
  // objects is on the screen without a print, and it opens the panel of the
  // objects by itself after a while, so the panel can be looked at from the
  // page of the portal.
  bambuStatus.print_status = XTOUCH_PRINT_STATUS_RUNNING;

  {
    static uint32_t openedAt = 0;

    if (openedAt == 0)
    {
      openedAt = millis();
    }
    else if ((int32_t)(millis() - openedAt) > 8000 && ui_objectSkip_plate() == NULL)
    {
      ConsoleInfo.println(F("[TRACE] The build of the test opens the panel of the objects"));
      ui_objectSkip_open();
    }
  }
#endif

#ifdef XTOUCH_TOUCH_TRACE
  // The state of the finger on the screen.
  //
  // The line of the touch controller says when a finger is on the screen,
  // and the controller itself says how hard it is pressed and where it is.
  // The two are told apart here, because the device once had a screen that
  // could be seen but not touched.
  {
    static uint32_t lastTrace = 0;

    if ((int32_t)(millis() - lastTrace) > 500)
    {
      lastTrace = millis();

      TS_Point p = x_touch_touchScreen.getPoint();

      ConsoleError.printf("[TRACE] touch: line=%d wake=%d z=%d x=%d y=%d\n",
                          (int)digitalRead(XPT2046_IRQ),
                          (int)x_touch_touchScreen.tirqTouched(),
                          (int)p.z, (int)p.x, (int)p.y);
    }
  }
#endif

  // The portal chose a filament for a slot. The command goes to the printer
  // from here, because the portal runs in its own task and cannot talk to
  // the framework of the screen itself.
  if (xtouch_provision_filament_ready)
  {
    xTouchAmsFilamentSetting = xtouch_provision_filament;
    xtouch_provision_filament_ready = false;
    lv_msg_send(XTOUCH_COMMAND_AMS_SET_FILAMENT, NULL);
  }

  // The number of the AMS units is remembered, so the editor of the AMS is
  // not empty when the printer stops talking. The file is written only when
  // the number changes, and never from the callback of the printer.
  if (bambuStatus.ams_unit_count > 0 && bambuStatus.ams_unit_count != xTouchConfig.xTouchAmsUnits)
  {
    xTouchConfig.xTouchAmsUnits = bambuStatus.ams_unit_count;
    xtouch_settings_save();
  }

  // The state of the task of the portal is not said here.
  //
  // The task goes from "running" to "waiting" and back many times a
  // second, and every word of it on the wire is a word the device does not
  // need: the wire of the device is narrow, and the words of the trace have
  // to get through it.

  if (xtouch_provision_saved())  {
    // The settings were stored over the air: the device restarts with them.
    ConsoleInfo.println(F("[XTouch] The settings were stored, restarting"));
    delay(500);
    ESP.restart();
  }
}
