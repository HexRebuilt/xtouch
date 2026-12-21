#include <driver/i2s.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <freertos/task.h>
#include <lwip/tcpip.h>
#include "xtouch/net_room.hpp"
#include "xtouch/tls_room.hpp"
#include "xtouch/reliability.hpp"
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
#include "xtouch/certificate.h"
#include "xtouch/materials.hpp"
#include "xtouch/cloud.h"
#include "xtouch/datasource.h"
#include "xtouch/datasource_bambuddy.hpp"
#include "xtouch/objects.h"
#include "xtouch/settings_apply.hpp"
#include "xtouch/provisioning.h"
#include "xtouch/mirror.h"
#include "xtouch/screen_dump.h"
#include "xtouch/heap.h"
#include "xtouch/panic.h"
#include "xtouch/tls_room.hpp"
#include "xtouch/net_room.hpp"
#include "xtouch/status_publish.h"
#include "xtouch/command_result.h"
#include "ui/components/ui_comp_objectskip.h"
#include "ui/components/ui_comp_provision.h"

// The stack of the task of the user interface.
//
// The task of the user interface reads the message of the printer and reads
// it as JSON, and the reader of the JSON walks the message with a recursion
// that is as deep as the message is nested. The eight kilobytes that the
// framework of the chip gives were not enough: the reader went past the end
// of the stack of the task and into the memory of the tasks of the system,
// and the memory of the tasks of the system is the memory of the lists of
// the tasks. The device stopped with "LoadProhibited" in the clock of the
// system, and the backtrace of the stop was rubbish.
//
// The stack is taken when the device starts, while the memory of the chip is
// still in one piece, so the room of it is not a problem.
//
// The macro gives the core of the chip the number: it makes the function
// `getArduinoLoopTaskStackSize()` that the core of the chip asks before it
// makes the task.
SET_LOOP_TASK_STACK_SIZE(12288)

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

// How long the printer may be quiet before the device says something.
//
// A printer that is switched off is a normal thing and must not keep the
// device busy. But a printer that is switched off when the device is set up
// to watch it is a problem the user has to know about: the device would
// show nothing and the user would not know why.
#define XTOUCH_PRINTER_SILENT_MS 60000

// The moment the printer answered for the last time.
static uint32_t xtouch_printer_answeredAt = 0;

// Says on the screen what is wrong with the device.
//
// The device must never go on quietly with a setting that is not right, and
// it must never stop without saying why. When something is wrong the screen
// of the setup says what is wrong and shows the code of the page of the
// setup, so the user can set the device right with a phone.
//
// The check is made often and it must be cheap: it looks at what the device
// knows and asks nothing of anybody.
static void xtouch_problem_check(void)
{
  // The device stopped the last time it ran.
  //
  // The device starts again and says so, instead of stopping again and
  // again without a word. The user goes to the page of the setup and sets
  // the device right; the device forgets the stop when the settings are
  // stored.
  if (xtouch_panic_happened())
  {
    // A device that stops again and again is a device that is broken in a
    // way the page of the setup cannot mend: the user has to know that, so
    // he does not look for a setting that is not the reason.
    int times = xtouch_panic_count();

    if (times > 1)
    {
      ui_provision_problem("THE DEVICE STOPPED", "IT STOPPED MANY TIMES. SCAN THE CODE TO SET IT RIGHT.");
    }
    else
    {
      ui_provision_problem("THE DEVICE STOPPED", "IT STARTED AGAIN. SCAN THE CODE TO SET IT RIGHT.");
    }

    return;
  }

  // The source of the status is not set: the device cannot know anything.
  int source = xtouch_datasource_mode();

  if ((source == XTOUCH_DATASOURCE_BAMBUDDY_MQTT || source == XTOUCH_DATASOURCE_HA_MQTT) &&
      xTouchConfig.xTouchBrokerHost[0] == '\0' &&
      !xtouch_datasource_bambuddy_uses_rest())
  {
    ui_provision_problem("NO BROKER", "THE SOURCE IS NOT SET. SCAN THE CODE TO SET IT RIGHT.");
    return;
  }

  if (source == XTOUCH_DATASOURCE_BAMBUDDY_REST && xTouchConfig.xTouchBambuddyUrl[0] == '\0')
  {
    ui_provision_problem("NO BAMBUBUDDY", "THE SOURCE IS NOT SET. SCAN THE CODE TO SET IT RIGHT.");
    return;
  }

  // The device reads the printer itself and does not know which printer it
  // is: the device cannot show anything at all.
  if (source == XTOUCH_DATASOURCE_PRINTER && !xtouch_mqtt_printer_ready())
  {
    ui_provision_problem("NO PRINTER", "THE PRINTER IS NOT SET. SCAN THE CODE TO SET IT RIGHT.");
    return;
  }

  // The printer does not answer.
  //
  // The device talks to the printer over its own connection, and that
  // connection is also the way the commands go. A printer that does not
  // answer is a printer the device cannot talk to.
  if (xtouch_mqtt_printer_ready())
  {
    // The certificate of the printer was refused.
    //
    // The device does not talk to a printer whose certificate it cannot
    // check, and the user has to know that the certificate is the reason and
    // not the printer: the page of the setup is where the certificate is
    // given.
    if (xtouch_certificate_refused(XTOUCH_CERTIFICATE_PRINTER, XTOUCH_CERTIFICATE_SLOT_USER))
    {
      ui_provision_problem("THE CERTIFICATE WAS REFUSED",
                           "THE PRINTER DID NOT TAKE IT. SCAN THE CODE TO GIVE IT.");
      return;
    }
    // The connection of the printer belongs to one task at a time.
    //
    // The library of the MQTT closes the connection when it is asked whether
    // the connection is there while it is not there yet, and the room of the
    // connection of TLS is emptied with it. The question is therefore not
    // asked while the task of the try is in the middle of a handshake: the
    // device would stop with a panic that says nothing about the reason.
    //
    // The question is not asked at all when the connection is busy, and the
    // answer comes a moment later.
    bool asked = false;
    bool talking = false;

    if (xtouch_mqtt_client_try())
    {
      asked = true;
      talking = xtouch_pubSubClient.connected();
      xtouch_mqtt_client_give();
    }

    if (asked && talking)
    {
      xtouch_printer_answeredAt = millis();
    }
    else if (asked && xtouch_printer_answeredAt != 0 &&
             (int32_t)(millis() - xtouch_printer_answeredAt) > XTOUCH_PRINTER_SILENT_MS)
    {
      ui_provision_problem("THE PRINTER IS QUIET", "SCAN THE CODE IF IT SHOULD ANSWER.");
      return;
    }
  }

  // A command that did not go out is a standing problem.
  //
  // The user pressed a button and nothing happened: the device has to say
  // so, and it has to keep saying it until a command goes out. The words are
  // left by the task of the instance, and the screen belongs to this task
  // alone.
  static char told[XTOUCH_COMMAND_REFUSAL_MAX] = "";

  char refusal[XTOUCH_COMMAND_REFUSAL_MAX];

  if (xtouch_command_result_words(refusal, sizeof(refusal)))
  {
    // The words are said once, when they are new: the problem is standing,
    // and the device says it over and over on the screen. The log says it
    // once, so the log can be read.
    if (strcmp(told, refusal) != 0)
    {
      snprintf(told, sizeof(told), "%s", refusal);

      ConsoleInfo.printf("[XTouch][Problem] The command was refused: %s\n", refusal);
    }

    ui_provision_problem("THE COMMAND FAILED", refusal);

    return;
  }

  told[0] = '\0';

  // Nothing is wrong: the words of the problem go away.
  ui_provision_problem_clear();
}

#ifdef XTOUCH_DEBUG_MIRROR
// Says what the room of the pieces of the screen did.
//
// The room is plain C and does not know the chip, so it is given the call
// that says it. The call is made in the task of the user interface, and the
// line of the serial port is the task of the network of the chip: a trace
// that says one piece at a time slows the network down more than the piece it
// talks about. The trace is therefore only in the build of the test.
static void xtouch_mirror_trace_say(const char *text)
{
  ConsoleInfo.printf("[TRACE][MIRROR] %s\n", text);
}
#endif

void setup()
{

#if XTOUCH_USE_SERIAL == true || XTOUCH_DEBUG_ERROR == true || XTOUCH_DEBUG_DEBUG == true || XTOUCH_DEBUG_INFO == true
  // The line of the serial port of the chip goes at 115200.
  //
  // A faster line was tried for the build that writes the screen of the
  // device to the serial port, and the chip cannot do it: the core of the
  // chip ignores the error of the divider of the baud, and the line then
  // carries nothing that can be read.
  Serial.begin(115200);
#endif

  // The version of the software of the device.
  //
  // The device shows it in the settings of its own screen and the page of the
  // setup shows it in her foot, but the line of the serial port is the place
  // that says which build is running when something goes wrong.
  ConsoleInfo.printf("[XTouch] The software of the device is XTOUCH %s\n", XTOUCH_FIRMWARE_VERSION);

  // The handler of the stop of the device is in place from the first moment
  // of the program: the link puts it in front of the one of the chip.
  xtouch_panic_install();

#ifdef XTOUCH_DEBUG_MIRROR
  // The room of the pieces of the screen says what it does, when the build
  // asks for it: the room is plain C and does not know the chip, so the call
  // that says it is given to it here.
  xtouch_mirror_set_trace(xtouch_mirror_trace_say);
#endif

  // The room of the small pieces of mbedTLS is in place before anything else.
  //
  // The library of TLS asks for its pieces in the middle of a handshake, and
  // the memory of the chip is in bits by then. The handshake of the page of
  // the setup died with "BIGNUM - Memory allocation failed" because of it, and
  // the connection of the printer would die the same way when it comes back.
  //
  // The room is in the static memory of the chip: it is never in bits.
  xtouch_tls_room_install();

  // The room of the pieces of the network is in place before anything else.
  //
  // The network of the chip copies every message it sends into a piece of
  // memory of 1536 bytes, even when the message is a short one, and the
  // memory of the chip is in bits when the printer is connected. The network
  // then says that it is not ready, the connection with the printer dies, and
  // the page of the setup is not written.
  //
  // The room lives in the slow memory of the clock of the chip: the radio
  // cannot break that memory in pieces.
  xtouch_net_room_start_room();

  // The door of the asks that the chip cannot answer is opened here.
  //
  // The chip says nothing when an ask cannot be answered, and the library of
  // the chip says that the handshake of TLS failed, and not how much memory
  // it wanted. This is the door through which the failed asks come out.
  xtouch_heap_watch_failed_allocations();

  xtouch_heap_trace("the device starts");
  xtouch_heap_check("the device starts");

  xtouch_eeprom_setup();
  xtouch_globals_init();

  // The room of the body of the answer of the questions to the internet is
  // taken here, while the memory of the chip is still in one piece.
  //
  // A String that grows asks the memory of the chip for a bigger room every
  // time it grows, and after the handshake of TLS the memory of the chip is
  // in pieces: a room of two kilobytes is not found any more, and the answer
  // of the server is cut short. The room of the answer is therefore taken
  // here, and every answer of the device goes into it whole.
  xtouch_internet_body_room_take();

  xtouch_heap_trace("the room of the answer is ready");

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

  // The reader of the answer of the instance takes its room here as well.
  //
  // The same reason as the reader of the message of the printer: the answer
  // of the instance is read through a filter, and the room of the reader and
  // the room of the filter have to be found while the memory of the chip is
  // still in one piece. After the handshake of TLS the memory of the chip is
  // in pieces, and a room of four kilobytes is not found any more.
  if (xtouch_datasource_uses_bambuddy_rest())
  {
    xtouch_datasource_prepare_reader();
  }

  xtouch_heap_trace("the reader of the instance is ready");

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

    // The connection with the place of the status is opened before anything
    // else asks for the memory of the chip.
    //
    // The handshake of TLS wants twenty kilobytes in one piece, and the
    // arithmetic of the key of four thousand and ninety-six bits of the
    // certificate of BambuBuddy wants four pieces of a kilobyte in one piece
    // each. The memory of the chip is in one piece here, at the start of the
    // device; it is in small pieces later, and a handshake that is made then
    // fails with a certificate that is "not trusted" when the truth is that
    // the chip had no room left.
    //
    // The connection is kept and the questions that follow use it.
    if (xtouch_datasource_uses_bambuddy_rest())
    {
      xtouch_heap_trace("before the connection with the internet");

      bool opened = xtouch_http_warm_up(xTouchConfig.xTouchBambuddyUrl,
                                        XTOUCH_CERTIFICATE_BAMBUDDY);

      xtouch_heap_trace("after the connection with the internet");

      if (!opened)
      {
        ConsoleError.println(F("[XTouch][Net] The connection with the instance of BambuBuddy did not open"));
      }
    }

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

// The device starts itself again when the network changed.
//
// The start is put off for a while: the browser that stored the settings
// must have the answer of the page first. Five seconds are enough for that
// on any network, and the device has nothing else to do in the meantime.
#define XTOUCH_RESTART_GRACE 5000

static bool xtouch_restartPending = false;
static uint32_t xtouch_restartAt = 0;

// ---------------------------------------------------------------------------
// The heart of the network of the chip, and the watch of the deaf link.
//
// The device was seen made to the network of the user and hearing nothing
// any more: the page of the setup did not answer, the printer did not answer,
// and the radio said that it was made — with no report of the network being
// left. The task of the network of the chip is asked of itself every second,
// so the log can say whether that task was alive when the silence came: a
// heart that stops is a task that is held, and a heart that goes on with the
// socket empty is a device that the network of the user does not reach.
//
// The watch of the deaf link heals it. The printer is heard of no more for
// two minutes and a half, and the radio says that it is made: the radio is
// asked for the network again — the configuration is not touched, the device
// only asks the network of the user to take it again. When that does not
// bring the printer back, the device starts itself again. A device that is
// deaf must not stay deaf until a hand restarts it.
// ---------------------------------------------------------------------------

static volatile uint32_t xtouchTcpipBeats = 0;
static volatile int xtouchTcpipAsk = 0;

static void xtouch_tcpip_beat(void *ctx)
{
  (void)ctx;
  xtouchTcpipBeats++;
}

// Asks the task of the network of the chip to say that it is alive, once a
// second. The ask that is not taken (the mailbox of the task is full) is
// kept: it says the task does not take its work any more.
static void xtouch_net_heart()
{
  static uint32_t lastAsk = 0;

  if ((int32_t)(millis() - lastAsk) < 1000)
  {
    return;
  }
  lastAsk = millis();

  err_t ask = tcpip_try_callback(xtouch_tcpip_beat, NULL);

  if (ask != ERR_OK)
  {
    xtouchTcpipAsk = (int)ask;
  }
}

// The deafness the device must not live with: two minutes and a half without
// a report of the printer, while the radio is made and the printer was heard
// of at least once. One minute after the radio has asked for the network
// again, the device starts itself again.
// The measures of the deaf link and the wait of the heal live in
// xtouch/reliability.hpp, apart from the radio and the restart, and the
// decision of every step is xtouch_heal_step — walked by the test of the
// computer (test/native/reliability_test.cpp). The firmware does the side
// effects that the decision names: the log of the road, the ask of the radio,
// and the start of the device again. The decision itself is no longer made
// here, so a test can hold the ladder to the fire.
static void xtouch_link_watch()
{
  static uint32_t healAt = 0;
  static int healStage = 0;

  unsigned long long deafFor = millis() - xtouch_mqtt_lastRealPush;
  int nextStage = healStage;

  // The radio that is not made is the work of the old watch (the device asks
  // for the network again by itself): the ladder waits for the radio to come
  // back, it does not climb. The decision of every step — the radio, the
  // printer never heard, the two signs of the deaf link (the silence of the
  // reports and the streak of the failed tries), the stage, and the wait of
  // the re-join — is in xtouch_heal_step.
  xtouch_heal_action_t action = xtouch_heal_step(WiFi.status() == WL_CONNECTED,
                                                 xtouch_mqtt_heardThePrinter, deafFor,
                                                 xtouch_mqtt_failStreak, healStage,
                                                 (uint32_t)(millis() - healAt), &nextStage);

  if (action == XTOUCH_HEAL_RESET)
  {
    // The printer speaks again (or the tries go on, or the printer was never
    // heard): the ladder is given up, and the next deafness starts at its
    // first step.
    healStage = nextStage;
    return;
  }

  if (action == XTOUCH_HEAL_REJOIN)
  {
    // The radio is asked for the network again, and the ladder steps to the
    // wait of the answer.
    healStage = nextStage;
    healAt = millis();

    Serial.printf("[XTouch][Link] the printer is deaf: no report for %u s, the tries "
                  "failed %u times in a row; the radio is made (the signal is %d), the "
                  "task of the network of the chip beat %u times (the last ask said %d), "
                  "the chip has %d bytes free and %d in one piece; the radio is asked "
                  "for the network again\n",
                  (unsigned)(deafFor / 1000), (unsigned)xtouch_mqtt_failStreak,
                  WiFi.RSSI(), (unsigned)xtouchTcpipBeats,
                  xtouchTcpipAsk, ESP.getFreeHeap(),
                  heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

    // The state of the two rooms and the number of the pieces that every
    // source refused: the device that starves of pieces says so here, and
    // the log names the place where the frames of the network stop.
    xtouch_net_room_report();
    xtouch_tls_room_report("the deaf link");
    Serial.printf("[XTouch][Link] every source refused %u pieces since the start\n",
                  (unsigned)xtouch_net_room_starved());

    WiFi.reconnect();
    return;
  }

  if (action == XTOUCH_HEAL_RESTART)
  {
    // The minute of the wait is up and the road is still dead: the device
    // starts again.
    healStage = nextStage;

    Serial.printf("[XTouch][Link] the network again did not bring the printer; every source "
                  "refused %u pieces since the start; the device starts again\n",
                  (unsigned)xtouch_net_room_starved());

    ESP.restart();
  }

  // XTOUCH_HEAL_IDLE: the road is fine, the radio is down, or the ladder waits
  // for the radio to bring the printer back. Nothing is done.
}

void loop()
{
  xtouch_loop_beats++;

  // The time of every section of the round: the screen answers the finger
  // between these sections, and a section that takes a second takes the
  // answer of the finger with it. A slow section is said out loud, so the
  // hunt of a slow screen names the section instead of guessing.
  uint32_t sectionStart = millis();

  auto slowSection = [&sectionStart](const char *what) {
    uint32_t now = millis();

    if ((uint32_t)(now - sectionStart) > 200)
    {
      Serial.printf("[XTouch][Loop] the section of %s took %u ms\n", what,
                    (unsigned)(now - sectionStart));
    }

    sectionStart = now;
  };

  xtouch_loop_stage = 1;
  lv_timer_handler();
  xtouch_loop_stage = 2;
  lv_task_handler();
  slowSection("the screen");
  xtouch_loop_stage = 3;
  xtouch_mqtt_loop();
  slowSection("the printer");
  xtouch_loop_stage = 4;
  xtouch_datasource_loop();
  slowSection("the datasource");
  xtouch_loop_stage = 5;
  ui_provision_update();
  slowSection("the page of the setup");
  xtouch_problem_check();
  slowSection("the problem");
  xtouch_loop_stage = 6;

  // The network of the user may go away while the device is on: the router
  // may restart or the access point may change. The device asks for the
  // network again by itself, so the page of the setup and the printer come
  // back without the user doing anything.
  //
  // The function does not wait for the network: the radio asks for it and
  // says when it is there.
  xtouch_wifi_keep_alive();

  // The heart of the network of the chip beats here, and the watch of the
  // deaf link looks at it: a device that hears nothing must heal itself.
  xtouch_net_heart();
  xtouch_link_watch();
  slowSection("the watch");

#ifdef XTOUCH_HEAP_TRACE
  // The trend of the memory during the hunt of the leak: every five seconds
  // the memory of the chip is said, with the number of the pieces that every
  // source refused; every thirty seconds the two rooms say their state. The
  // decay names the place of the leak while the device hears the printer.
  {
    static uint32_t lastTrend = 0;
    static uint32_t lastRooms = 0;
    uint32_t nowTrend = millis();

    if ((uint32_t)(nowTrend - lastTrend) >= 5000)
    {
      lastTrend = nowTrend;

      lv_mem_monitor_t pool;
      lv_mem_monitor(&pool);

      Serial.printf("[TREND] %u ms: %d free, %d in one piece, %u pieces starved; "
                    "the memory of the screen has %u free of %u\n",
                    (unsigned)nowTrend, ESP.getFreeHeap(),
                    heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
                    (unsigned)xtouch_net_room_starved(),
                    (unsigned)pool.free_size, (unsigned)pool.total_size);
    }

    if ((uint32_t)(nowTrend - lastRooms) >= 30000)
    {
      lastRooms = nowTrend;
      xtouch_net_room_report();
      xtouch_tls_room_report("the trend");
    }
  }
#endif

  xtouch_loop_stage = 0;

  // The browser of the portal is watching the screen: the screen is copied
  // to the browser piece by piece.
  //
  // The copy is made here and not in the task of the portal: the framework
  // of the screen belongs to this task alone.
  //
  // The screen is copied in bands of six lines, and a band is drawn only
  // when the room of the pieces is free: the screen of the device is never
  // held up by a browser that does not read.
  int band = xtouch_mirror_next_band();

  if (band >= 0)
  {
    xtouch_screen_draw_band(band);
    xtouch_mirror_band_drawn();
  }

  // The colours of the slots in the top bar follow the status of the
  // printer. They are painted here, so the colours are right whichever
  // source the status comes from.
  ui_home_update_ams();

  // The numbers of the screen follow the status of the printer.
  //
  // The sources of the status fill the model of the printer from their own
  // task, and the screen is drawn by this task. The screen is told here,
  // where the framework of the screen belongs to this task alone.
  //
  // Without this the screen keeps the numbers it was built with: the printer
  // is printing and the screen says nothing about it.
  if (xtouch_status_take_the_change())
  {
    xtouch_status_publish();
  }

#ifdef XTOUCH_DEBUG_OBJECTS
  // The build of the test of the objects of the plate.
  //
  // The device pretends that the printer is printing, so the button of the
  // objects is on the screen without a print, and it opens the panel of the
  // objects by itself after a while, so the panel can be looked at from the
  // page of the portal.
  bambuStatus.print_status = XTOUCH_PRINT_STATUS_RUNNING;

  {
    // The stack of the task of the screen.
    //
    // The task of the screen draws everything that the user sees, and the
    // panel of the objects draws more than the other panels: the plate, the
    // objects on it and their numbers.
    static uint32_t lastTrace = 0;

    if ((int32_t)(millis() - lastTrace) > 2000)
    {
      lastTrace = millis();

      ConsoleInfo.printf("[TRACE] the stack of the task of the screen has %d bytes left\n",
                          (int)uxTaskGetStackHighWaterMark(NULL));
    }
  }

  {
    // The panel of the objects opens itself after a while, so that the panel
    // can be looked at from the page of the portal.
    //
    // The clock of the chip says how long the device has been up, and the
    // panel opens when the device has been up for eight seconds. The clock is
    // asked every time, and no room of the memory of the program is needed
    // for the answer: the memory of the program must not move, or the radio
    // of the chip breaks the memory of the chip in another way.
    if (millis() > 8000 && ui_objectSkip_plate() == NULL)
    {
      ConsoleInfo.println(F("[TRACE] The build of the test opens the panel of the objects"));
      ui_objectSkip_open();
    }
  }
#endif

#ifdef XTOUCH_DEBUG_SCREEN_DUMP
  // The screen of the chip is written to the serial port, so that the
  // picture of the screen of the device can be put together on the machine
  // that is beside it.
  //
  // The picture is taken when the plate of the objects is there: a picture of
  // the panel that waits for the plate says nothing about the objects.
  //
  // The picture is taken band by band, one band in every turn of the loop:
  // the line of the serial port is the task of the network of the chip, and
  // the device has to keep working while the picture is written.
  {
    static bool dumped = false;
    static uint32_t arrived = 0;
    static int line = -1;

    if (!dumped && arrived == 0 && xtouch_objects_count() > 0)
    {
      arrived = millis();
    }

    // The panel is given a moment to show the objects that came: the panel
    // reads them with its own clock, and the picture is taken after it has
    // had its turn.
    if (!dumped && line < 0 && arrived != 0 && (int32_t)(millis() - arrived) > 2500)
    {
      line = 0;

      xtouch_screen_dump_arm();
    }

    if (line >= 0)
    {
      xtouch_screen_draw_band(line);

      line += XTOUCH_MIRROR_BAND_LINES;

      if (line >= XTOUCH_MIRROR_SCREEN_HEIGHT)
      {
        xtouch_screen_dump_disarm();

        // The picture is done. The device must not begin it again: the line
        // of the serial port is the task of the network of the chip, and a
        // picture that begins again and again says nothing new.
        dumped = true;
        line = -1;

        ConsoleInfo.println(F("[SCREEN] the screen of the device is written"));
      }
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
  //
  // The command is sent from here and not through the message of the screen:
  // the message runs the same function in the task that sends it, and the
  // task of the portal has to know whether the command went to the printer
  // or was kept for it. The answer is written before the flag is given back,
  // so the portal reads the answer of its own command.
  if (xtouch_provision_filament_ready)
  {
    xTouchAmsFilamentSetting = xtouch_provision_filament;

    bool sent = xtouch_device_set_ams_filament(
        xtouch_provision_filament.ams_id,
        xtouch_provision_filament.slot_id,
        xtouch_provision_filament.tray_info_idx,
        xtouch_provision_filament.tray_type,
        xtouch_provision_filament.tray_color,
        xtouch_provision_filament.tray_id_name,
        xtouch_provision_filament.setting_id,
        xtouch_provision_filament.nozzle_temp_min,
        xtouch_provision_filament.nozzle_temp_max);

    if (sent)
    {
      ConsoleInfo.println(F("[XTouch] The filament command went to the printer"));
    }
    else
    {
      // The printer is put on hold while a browser is on the page of the
      // setup, or the printer is away: the command is kept and it goes out
      // when the printer is reached again. The page says so, and it does not
      // say that the printer heard of it.
      xtouch_pending_filament_put(&xtouch_provision_filament);

      ConsoleInfo.println(F("[XTouch] The printer could not take the filament command; it is kept for the printer"));
    }

    xtouch_provision_filament_sent = sent;
    xtouch_provision_filament_ready = false;
  }

  // The kept commands go out when the printer is talking and one still waits.
  //
  // The flush at the connection is the way that counts: the printer is made
  // again a moment after the browser is gone, and the kept command goes out
  // with the connection. This watch is the net under it: a printer that was
  // already talking when the command was kept makes no new connection, and a
  // command that waits would wait for ever without it.
  if (xtouchMqttTalking && xtouch_pending_filament_count() > 0)
  {
    static uint32_t lastKeepTry = 0;

    if ((int32_t)(millis() - lastKeepTry) >= 2000)
    {
      lastKeepTry = millis();

      xtouch_device_flush_pending_filaments();
    }
  }

  // The number of the AMS units is remembered, so the editor of the AMS is
  // not empty when the printer stops talking. The file is written only when
  // the number changes, and never from the callback of the printer.
  if (bambuStatus.ams_unit_count > 0 && bambuStatus.ams_unit_count != xTouchConfig.xTouchAmsUnits)
  {
    xTouchConfig.xTouchAmsUnits = bambuStatus.ams_unit_count;

    // The number is said out loud: it is the proof that the report of the
    // printer was read whole, and the number of the AMS units the device
    // knows about changed.
    ConsoleInfo.printf("[XTouch] The printer has %d AMS unit%s now\n",
                       bambuStatus.ams_unit_count,
                       bambuStatus.ams_unit_count == 1 ? "" : "s");

    xtouch_settings_save();
  }

  // The state of the task of the portal is not said here.
  //
  // The task goes from "running" to "waiting" and back many times a
  // second, and every word of it on the wire is a word the device does not
  // need: the wire of the device is narrow, and the words of the trace have
  // to get through it.

  // The settings that the page of the setup stored are taken by the device
  // that is running.
  //
  // The device does not start itself again: the browser that stored the
  // settings is still there, and a device that starts itself again takes the
  // answer of the page away with it. The browser sees the connection closed
  // in the middle of the answer, and it says that the page of the setup is
  // broken. The settings are taken here, and the connections are asked again
  // with them.
  if (xtouch_provision_saved())
  {
    // The flag of the start is read before the flag of the settings is
    // forgotten: forgetting the settings forgets the reason for the start too.
    bool restart = xtouch_provision_restart_wanted();

    xtouch_provision_reset();

    if (restart)
    {
      // The network of the device changed: the device has to join the new
      // network, and the only honest way of doing that is to start again.
      //
      // The start is put off for a while: the browser that stored the
      // settings must have the answer of the page first. A device that
      // starts itself while the browser is reading the answer takes the
      // answer away, and the browser says that the page is broken.
      xtouch_restartPending = true;
      xtouch_restartAt = millis() + XTOUCH_RESTART_GRACE;

      ConsoleInfo.println(F("[XTouch] The settings were stored; the device starts again in a moment"));
    }
    else
    {
      xtouch_settings_apply_now();
    }
  }

  // The device starts itself again when the network changed.
  //
  // The wait is long enough for the browser to have the answer of the page,
  // and the device waits for the page to be done: the answer goes out of the
  // device before the device goes away.
  if (xtouch_restartPending && !xtouch_provision_serving() &&
      (int32_t)(millis() - xtouch_restartAt) >= 0)
  {
    ConsoleInfo.println(F("[XTouch] The settings were stored, restarting"));
    delay(200);
    ESP.restart();
  }
}
