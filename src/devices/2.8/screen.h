#ifndef _XLCD_SCREEN
#define _XLCD_SCREEN

#include <TFT_eSPI.h>
#include <esp_heap_caps.h>

#define SD_SCK 18
#define SD_MISO 19
#define SD_MOSI 23
#define SD_CS 5

#define LCD_BACK_LIGHT_PIN 21

// use first channel of 16 channels (started from zero)
#define LEDC_CHANNEL_0 0

// use 12 bit precission for LEDC timer
#define LEDC_TIMER_12_BIT 12

// use 5000 Hz as a LEDC base frequency
#define LEDC_BASE_FREQ 5000

static const uint16_t screenWidth = 240;
static const uint16_t screenHeight = 320;

static lv_disp_draw_buf_t draw_buf;

// The buffer of the drawing is taken from the memory of the chip, not from
// the static memory of the firmware.
//
// The static memory of the firmware and the heap of the chip share one
// piece of RAM, and the linker gives the static memory one region of a
// hundred and twenty-four kilobytes. The pool of the screen of the
// framework lives there, and so does everything else the device keeps
// while it is on. The buffer of the drawing is eight kilobytes that are
// only needed while the screen is being drawn, and the heap of the chip
// has that room in one piece at the start of the device, before the
// network of the user and the printer have taken theirs.
//
// When the memory of the chip does not have eight kilobytes in one piece,
// a smaller buffer is taken: the screen is then drawn in more pieces, which
// is slower but works.
static lv_color_t *buf = NULL;
static const uint32_t XTOUCH_SCREEN_DRAW_LINES = 2048;

// The room behind the buffer of the drawing.
//
// The buffer of the drawing is taken from the memory of the chip, and
// something that writes behind it takes the memory of the chip with it.
// The room behind the buffer is filled with a known sign, so the trace can
// say how far behind the buffer the writing went.
static const uint32_t XTOUCH_SCREEN_DRAW_GUARD = 1024;
static uint8_t *drawAllocation = NULL;
static uint32_t drawLines = 0;

// True when the room the chip gave is memory that can be read.
//
// The chip has a heap of its own for the memory of the code, and that heap
// takes the room that is asked for with MALLOC_CAP_INTERNAL before the
// memory of the chip is looked at. A buffer of pixels that lands there is a
// buffer that cannot be read: the writes go nowhere and the first read stops
// the device.
//
// The memory of the chip is the memory between 0x3FF00000 and 0x3FFF0000.
// The memory of the code is above 0x40000000.
static bool xtouch_screen_draw_room_can_be_read(void *pointer)
{
    uintptr_t address = (uintptr_t)pointer;

    return address >= 0x3FF00000UL && address < 0x3FFF0000UL;
}

TFT_eSPI tft = TFT_eSPI(screenWidth, screenHeight); /* TFT instance */

#include "ui/ui.h"
#include "touch.h"
#include "xtouch/globals.h"
#include "xtouch/mirror.h"
#include "xtouch/screen_dump.h"

bool xtouch_screen_touchFromPowerOff = false;

void xtouch_screen_ledcAnalogWrite(uint8_t channel, uint32_t value, uint32_t valueMax = 255)
{
    // calculate duty, 4095 from 2 ^ 12 - 1
    uint32_t duty = (4095 / valueMax) * min(value, valueMax);

    // write duty to LEDC
    ledcWrite(channel, duty);
}

void xtouch_screen_setBrightness(byte brightness)
{
    xtouch_screen_ledcAnalogWrite(LEDC_CHANNEL_0, brightness);
}

void xtouch_screen_setBackLedOff()
{
    pinMode(4, OUTPUT);
    pinMode(16, OUTPUT);
    pinMode(17, OUTPUT);
    digitalWrite(4, HIGH);
    digitalWrite(16, HIGH);
    digitalWrite(17, HIGH); // The LEDs are "active low", meaning HIGH == off, LOW == on
}

void xtouch_screen_wakeUp()
{
    lv_timer_reset(xtouch_screen_onScreenOffTimer);
    xtouch_screen_touchFromPowerOff = false;
    loadScreen(0);
    xtouch_screen_setBrightness(xTouchConfig.xTouchBacklightLevel);
}

void xtouch_screen_onScreenOff(lv_timer_t *timer)
{
    // if (bambuStatus.print_status == XTOUCH_PRINT_STATUS_RUNNING)
    // {
    //     return;
    // }

    if (xTouchConfig.xTouchTFTOFFValue < XTOUCH_LCD_MIN_SLEEP_TIME)
    {
        return;
    }

    ConsoleInfo.println("[XTouch][SCREEN] Screen Off");
    xtouch_screen_setBrightness(0);
    xtouch_screen_touchFromPowerOff = true;
}

void xtouch_screen_setupScreenTimer()
{
    xtouch_screen_onScreenOffTimer = lv_timer_create(xtouch_screen_onScreenOff, xTouchConfig.xTouchTFTOFFValue * 1000 * 60, NULL);
    lv_timer_pause(xtouch_screen_onScreenOffTimer);
}

void xtouch_screen_startScreenTimer()
{
    lv_timer_resume(xtouch_screen_onScreenOffTimer);
}

void xtouch_screen_setScreenTimer(uint32_t period)
{
    lv_timer_set_period(xtouch_screen_onScreenOffTimer, period);
}

void xtouch_screen_invertColors()
{
    tft.invertDisplay(xTouchConfig.xTouchTFTInvert);
}

byte xtouch_screen_getTFTFlip()
{
    byte val = xtouch_eeprom_read(XTOUCH_EEPROM_POS_TFTFLIP);
    xTouchConfig.xTouchTFTFlip = val;
    return val;
}

void xtouch_screen_setTFTFlip(byte mode)
{
    xTouchConfig.xTouchTFTFlip = mode;
    xtouch_eeprom_write(XTOUCH_EEPROM_POS_TFTFLIP, mode);
}

void xtouch_screen_toggleTFTFlip()
{
    xtouch_screen_setTFTFlip(!xtouch_screen_getTFTFlip());
    xtouch_resetTouchConfig();
}

void xtouch_screen_setupTFTFlip()
{
    byte eepromTFTFlip = xtouch_screen_getTFTFlip();
    tft.setRotation(eepromTFTFlip == 1 ? 3 : 1);
    x_touch_touchScreen.setRotation(eepromTFTFlip == 1 ? 3 : 1);
}

void xtouch_screen_dispFlush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p)
{
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);

    tft.startWrite();
    tft.setAddrWindow(area->x1, area->y1, w, h);
    tft.pushColors((uint16_t *)&color_p->full, w * h, true);
    tft.endWrite();

    // The copy of the piece goes to the room of the pieces, so the browser of
    // the portal can show what the device shows.
    //
    // The copy is made after the piece went to the panel, so the panel is
    // never held up by the browser that is watching.
    //
    // The room of the pieces takes only the piece of the band that is being
    // drawn for the browser. The pieces that the device draws for itself are
    // not copied, and the device never waits for the browser: the screen of
    // the device is more important than the picture in the browser.
    xtouch_mirror_push((int)area->x1, (int)area->y1, (int)w, (int)h,
                       (const uint16_t *)&color_p->full);

#ifdef XTOUCH_DEBUG_SCREEN_DUMP
    // The piece goes to the serial port as well, so that the picture of the
    // screen of the chip can be put together on the machine that is beside
    // it. This is only in the build of the test: the line of the serial port
    // is the task of the network of the chip.
    xtouch_screen_dump_piece((int)area->x1, (int)area->y1, (int)w, (int)h,
                              (const uint16_t *)&color_p->full);
#endif

    lv_disp_flush_ready(disp);
}

// Draws a band of the screen, so the browser of the portal sees it.
//
// The band is one piece of the screen: six lines of it. The framework of the
// screen is asked to draw that band and nothing else, so the device waits
// for the browser between the bands and not in the middle of a picture.
//
// The screen is drawn here and not in the task of the portal: the framework
// of the screen belongs to the task of the user alone.
void xtouch_screen_draw_band(int band)
{
    if (band < 0)
    {
        return;
    }

    lv_area_t area;

    area.x1 = 0;
    area.x2 = XTOUCH_MIRROR_SCREEN_WIDTH - 1;
    area.y1 = band;
    area.y2 = band + XTOUCH_MIRROR_BAND_LINES - 1;

    if (area.y2 > XTOUCH_MIRROR_SCREEN_HEIGHT - 1)
    {
        area.y2 = XTOUCH_MIRROR_SCREEN_HEIGHT - 1;
    }

    lv_obj_invalidate_area(lv_scr_act(), &area);

    // The panels that lie over the screen live on the layer on top, and they
    // have to be copied to the browser as well.
    lv_obj_invalidate_area(lv_layer_top(), &area);

    // The screen is drawn now and not later: the piece of the band has to be
    // in the room of the pieces before the browser is asked for it.
    lv_refr_now(lv_disp_get_default());
}

void xtouch_screen_touchRead(lv_indev_drv_t *indev_driver, lv_indev_data_t *data)
{

    if (x_touch_touchScreen.tirqTouched() && x_touch_touchScreen.touched())
    {
        lv_timer_reset(xtouch_screen_onScreenOffTimer);
        // dont pass first touch after power on
        if (xtouch_screen_touchFromPowerOff)
        {
            xtouch_screen_wakeUp();
            while (x_touch_touchScreen.touched())
                ;
            return;
        }

        ScreenPoint sp = ScreenPoint();
        TS_Point p = x_touch_touchScreen.getPoint();
        sp = getScreenCoords(p.x, p.y);
        data->state = LV_INDEV_STATE_PR;
        data->point.x = sp.x;
        data->point.y = sp.y;
    }
    else
    {
        data->state = LV_INDEV_STATE_REL;
    }
}

void xtouch_screen_setup()
{
    ConsoleInfo.println("[XTouch][SCREEN] Setup");
    pinMode(XPT2046_CS, OUTPUT);
    pinMode(TFT_CS, OUTPUT);
    pinMode(SD_CS, OUTPUT);

    digitalWrite(XPT2046_CS, HIGH); // Touch controller chip select (if used)
    digitalWrite(TFT_CS, HIGH);     // TFT screen chip select
    digitalWrite(SD_CS, HIGH);      // SD card chips select, must use GPIO 5 (ESP32 SS)

    xtouch_screen_setBackLedOff();

    lv_init();

    tft.init();

    ledcSetup(LEDC_CHANNEL_0, LEDC_BASE_FREQ, LEDC_TIMER_12_BIT);
    ledcAttachPin(LCD_BACK_LIGHT_PIN, LEDC_CHANNEL_0);

    x_touch_spi.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
    x_touch_touchScreen.begin(x_touch_spi);

    xtouch_screen_setupTFTFlip();

    xtouch_screen_setBrightness(255);

    // The buffer of the drawing comes from the memory of the chip.
    //
    // It is taken before the network of the user and the printer have taken
    // their room, so it comes out of the one big piece of memory that is
    // there at the start of the device.
    uint32_t lines = XTOUCH_SCREEN_DRAW_LINES;

    while (lines >= 256)
    {
        // The size comes first and the wish comes second.
        //
        // The other way round the chip gives the room of the code, which is
        // a piece of memory that cannot be read, and the device stops with
        // it. The room is asked for with the ability to be read and written
        // as a byte, which is the memory of the chip and not the memory of
        // the code.
        drawAllocation = (uint8_t *)heap_caps_malloc(lines * sizeof(lv_color_t) + XTOUCH_SCREEN_DRAW_GUARD,
                                                     MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);

        if (drawAllocation != NULL && !xtouch_screen_draw_room_can_be_read(drawAllocation))
        {
            // The room is not memory that can be read, so it is given back
            // and a smaller piece is asked for.
            free(drawAllocation);
            drawAllocation = NULL;
        }

        if (drawAllocation != NULL)
        {
            buf = (lv_color_t *)drawAllocation;
            drawLines = lines;
            memset(drawAllocation + lines * sizeof(lv_color_t), 0xA5, XTOUCH_SCREEN_DRAW_GUARD);
            break;
        }

        lines /= 2;
    }

    if (buf == NULL)
    {
        // There is no room at all: the screen cannot be drawn, but the
        // device may still be talked to over the network.
        ConsoleError.println("[XTouch][SCREEN] There is no memory for the drawing");
        return;
    }

    ConsoleInfo.printf("[XTouch][SCREEN] The buffer of the drawing is %d lines\n", (int)lines);

    lv_disp_draw_buf_init(&draw_buf, buf, NULL, lines);

    /*Initialize the display*/
    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = screenHeight;
    disp_drv.ver_res = screenWidth;
    disp_drv.flush_cb = xtouch_screen_dispFlush;
    disp_drv.draw_buf = &draw_buf;
    lv_disp_drv_register(&disp_drv);

    /*Initialize the (dummy) input device driver*/
    static lv_indev_drv_t indev_drv;
    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = xtouch_screen_touchRead;
    lv_indev_drv_register(&indev_drv);

    /*Initialize the graphics library */
    LV_EVENT_GET_COMP_CHILD = lv_event_register_id();

    lv_disp_t *dispp = lv_disp_get_default();
    lv_theme_t *theme = lv_theme_default_init(dispp, lv_palette_main(LV_PALETTE_BLUE), lv_palette_main(LV_PALETTE_RED), true, LV_FONT_DEFAULT);
    lv_disp_set_theme(dispp, theme);

    initTopLayer();
}

// How much of the room behind the buffer of the drawing has been written.
//
// The answer is the number of bytes that are not the sign they were filled
// with. Zero means that nothing went behind the buffer.
int xtouch_screen_draw_guard_damage(void)
{
    if (drawAllocation == NULL || drawLines == 0 || !xtouch_screen_draw_room_can_be_read(drawAllocation))
    {
        return 0;
    }

    uint8_t *guard = drawAllocation + drawLines * sizeof(lv_color_t);
    int damage = 0;

    for (uint32_t i = 0; i < XTOUCH_SCREEN_DRAW_GUARD; i++)
    {
        if (guard[i] != 0xA5)
        {
            damage++;
        }
    }

    return damage;
}

#endif