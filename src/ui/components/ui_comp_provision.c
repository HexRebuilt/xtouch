#include "../ui.h"
#include "ui_comp_provision.h"
#include "xtouch/provisioning.h"
#include "xtouch/provision_net.hpp"
#include "../ui_screen.h"

#include <stdio.h>
#include <string.h>

// The screen of the provisioning portal.
//
// The device has no network of its own, so it opens one and waits for a
// phone. The screen tells the user three things: the name of the network,
// the password of it and the address of the portal. The code in the corner
// does the same thing in one step, for a phone that can read it.
//
// The screen opens over whatever is showing, because the device has to be
// able to reach the portal from anywhere.

#define UI_PROVISION_BG 0x1c1c1e
#define UI_PROVISION_CARD_BG 0x2c2c2e
#define UI_PROVISION_ACCENT 0x0a84ff
#define UI_PROVISION_TEXT 0xffffff
#define UI_PROVISION_MUTED 0x8e8e93
#define UI_PROVISION_WARNING 0xff453a
#define UI_PROVISION_SUCCESS 0x30d158

// The colours of the code itself. A phone reads a code when the dark parts
// are dark and the light parts are light, so the code keeps its own black
// and white.
#define UI_PROVISION_QR_DARK 0x000000
#define UI_PROVISION_QR_LIGHT 0xffffff

// The side of the code. A code of this side holds the payload of the
// network with room to spare.
#define UI_PROVISION_QR_SIZE 140

// The place of the code on the screen.
#define UI_PROVISION_QR_X 12
#define UI_PROVISION_QR_Y 36

// The white card the code stands on.
//
// A phone only reads a code when there is a light margin of four squares of
// the code around it. The code of the framework leaves a margin of one
// square, so the card gives the rest. The card is a little bigger than the
// code for that reason.
#define UI_PROVISION_CARD_X 0
#define UI_PROVISION_CARD_Y 24
#define UI_PROVISION_CARD_SIZE 164

// The column next to the code.
#define UI_PROVISION_TEXT_X 172
#define UI_PROVISION_TEXT_MAX 140

// The place of the reason of a problem.
//
// The reason is longer than the place of the state of the portal: a command
// that the instance refuses is told to the user in words that take more than
// one line. The words are wrapped in the column next to the code, so the
// user can read all of them.
//
// The height is fixed, so a reason that is longer than the room is cut at
// the end instead of growing over the screen.
#define UI_PROVISION_WHY_Y 30
#define UI_PROVISION_WHY_HEIGHT 80

// The place of the reason of a problem when the device has no network of
// the user.
//
// The name of the network and its password are above the reason: the phone
// has to join the network of the device before it can open the page.
#define UI_PROVISION_WHY_OFFLINE_Y 104

// What the screen says at the foot of it when there is a problem.
//
// The reason itself is in the column next to the code. The line at the foot
// says what the user has to do about it.
#define UI_PROVISION_WHY_HINT "SCAN THE CODE AND FIX IT."

// The room the screen needs before it is opened at all.
//
// Without this the framework cannot make the objects it needs and the
// device falls over. The framework does not even notice that an object
// could not be made: it walks into the object that is not there. A screen
// that is not there is better than a device that keeps restarting.
//
// The number is measured on the device: the screen without the code takes
// about four and a half kilobytes.
#define UI_PROVISION_MIN_ROOM 6144

// The room the code needs before it is drawn.
//
// The code is the biggest thing on this screen. When the memory of the
// device is nearly full, the code is left out and the name and the
// password are shown on their own: a screen without a code is still useful,
// a device that falls over is not.
//
// The picture of the code and the object it stands on always cost the
// same. The room the library needs while it draws grows with the text of
// the code, because a longer text needs a code with more squares.
#define UI_PROVISION_QR_BASE 3072

// The room that is left over when the code is drawn.
//
// The library asks for its room in pieces, and the size of the pieces
// depends on the library. The room that is left over keeps the device
// safe when the library asks for a little more than expected.
#define UI_PROVISION_QR_MARGIN 512

static lv_obj_t *ui_provisionOverlay = NULL;
static lv_obj_t *ui_provisionStatus = NULL;
static lv_obj_t *ui_provisionRetry = NULL;

// What the screen was drawn with.
//
// The network of the device can change while the screen is on: the device
// can reach the network of the user after the screen was drawn. The screen
// has to follow it, so it remembers what it was drawn with.
static bool ui_provisionDrawnOnNetwork = false;
static char ui_provisionDrawnUrl[48] = "";

// True when the user opened the screen, so it can be closed again.
static bool ui_provisionClosable = false;

// The words of the problem.
//
// The device says what is wrong on the screen of the setup, together with
// the code of the page: a problem that is only in the log of the device is a
// problem the user cannot do anything about.
static char ui_provisionProblemTitle[32] = "";
static char ui_provisionProblemText[96] = "";

// True when the panel is there because of a problem.
//
// The panel is closed again when the problem is over, and the screen that
// was under it comes back. A panel the user opened is not closed by the
// device: the user is busy with it.
static bool ui_provisionProblemOpened = false;

// The screen that was under the panel.
//
// The panel covers the whole screen, so the screen under it is not seen at
// all while it is there. It is thrown away while the panel is open and
// built again when the panel is closed: the memory of the device is small,
// and the screen of the settings and this panel do not fit in it together.
//
// The number is the index of the screen, the way the device counts them.
// The number -2 means that there is no screen to go back to.
static int ui_provisionReturnScreen = -2;

static void ui_provision_panel_destroy(void);
static void ui_provision_throw_the_screen_away(void);

// The room the user interface has left.
static size_t ui_provision_room(void)
{
#if LV_MEM_CUSTOM == 0
    lv_mem_monitor_t monitor;

    lv_mem_monitor(&monitor);

    return monitor.free_size;
#else
    return 0;
#endif
}

// Checks that there is one piece of memory big enough for something.
//
// The picture of the code is one big piece of memory, so the room for it
// has to be one piece too. The room is taken from the pool first and given
// back right away: when the pool cannot give it, there is no room for the
// code and it is left out.
static bool ui_provision_has_room(size_t bytes)
{
    void *room = lv_mem_alloc(bytes);

    if (room == NULL)
    {
        return false;
    }

    lv_mem_free(room);

    return true;
}

// The room the code of the network needs for the given text.
//
// The code is drawn in three pieces: the picture of the code, the object it
// stands on and the room the library needs while it draws. The picture and
// the object always cost the same. The room of the library grows with the
// text of the code: the longer the text, the more squares the code has,
// and the more room the library needs for them.
//
// The numbers are the ones of the library that draws the code. They are
// checked against the library itself by the test on the host, so a change
// of the library is caught before it reaches the device.
size_t ui_provision_code_room(size_t payloadLen)
{
    // The number of squares of the code grows with the length of the text.
    //
    // A code of a version holds at least twenty more bytes of text than
    // the version before it, so the version grows by one for every twenty
    // bytes. Two versions are added on top of that: the library adds one
    // when the code does not fill the picture well, and one for the text
    // that says what kind of text it is.
    size_t version = 3 + (payloadLen + 2) / 20;
    size_t squares = 4 * version + 17;

    // The room of the library: two pieces, one for the code and one for the
    // text that goes into it.
    size_t library = 2 * (((squares * squares + 7) / 8) + 1);

    return UI_PROVISION_QR_BASE + library + UI_PROVISION_QR_MARGIN;
}

// A caption above a value.
static lv_obj_t *ui_provision_caption(lv_obj_t *parent, int x, int y, const char *text)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_PROVISION_MUTED), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_width(label, UI_PROVISION_TEXT_MAX);
    lv_obj_set_height(label, LV_SIZE_CONTENT);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);

    // The text stays on one line. A text that wraps would grow over the
    // line below it and the screen would be a mess.
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);

    return label;
}

// A value under a caption.
static lv_obj_t *ui_provision_value(lv_obj_t *parent, int x, int y, const char *text)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_PROVISION_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_width(label, UI_PROVISION_TEXT_MAX);
    lv_obj_set_height(label, LV_SIZE_CONTENT);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);

    return label;
}

// A small button in the corner of the screen.
static lv_obj_t *ui_provision_button(lv_obj_t *parent, int x, int y, int width, const char *text)
{
    lv_obj_t *button = lv_label_create(parent);
    lv_obj_set_width(button, width);
    lv_obj_set_height(button, 24);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_radius(button, 6, LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(UI_PROVISION_CARD_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_text_color(button, lv_color_hex(UI_PROVISION_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(button, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_align(button, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_label_set_text(button, text);
    return button;
}

// The text of the state of the portal and the colour it is shown in.
static void ui_provision_state_text(XTouchProvisionState state, const char **text, uint32_t *color)
{
    switch (state)
    {
    case XTOUCH_PROVISION_STARTING:
        *text = "Preparing the portal...";
        *color = UI_PROVISION_ACCENT;
        break;

    case XTOUCH_PROVISION_RUNNING:
        *text = "Waiting for the phone...";
        *color = UI_PROVISION_ACCENT;
        break;

    case XTOUCH_PROVISION_SAVED:
        *text = "Saved. The device restarts.";
        *color = UI_PROVISION_SUCCESS;
        break;

    case XTOUCH_PROVISION_FAILED:
        *text = "The portal could not be opened.";
        *color = UI_PROVISION_WARNING;
        break;

    case XTOUCH_PROVISION_IDLE:
    default:
        *text = "The portal is closed.";
        *color = UI_PROVISION_MUTED;
        break;
    }
}

// The user asks for the portal to be opened again.
static void ui_provision_on_retry(lv_event_t *e)
{
    (void)e;

    xtouch_provision_stop();
    xtouch_provision_start();

    // The screen is built again, because the name of the network and the
    // code may have changed.
    bool closable = ui_provisionClosable;
    ui_provision_panel_destroy();
    ui_provision_open(closable);
}

// The user closes the screen and goes back to what was showing.
static void ui_provision_on_close(lv_event_t *e)
{
    (void)e;
    ui_provision_close();
}

// Draws the code that joins the network.
//
// The code is the biggest thing on this screen. When the memory of the
// device is nearly full, it is left out and the name and the password are
// shown on their own: a screen without a code is still useful, a device
// that falls over is not.
//
// The room is measured after the rest of the screen is built, so the code
// only takes what is really left. The picture of the code is one big piece
// of memory, so the room for it has to be one piece too.
static void ui_provision_draw_code(const char *payload)
{
    if (payload == NULL || payload[0] == '\0')
    {
        return;
    }

    size_t payloadLen = strlen(payload);

    if (!ui_provision_has_room(ui_provision_code_room(payloadLen)))
    {
        return;
    }

    // The white card the code stands on.
    //
    // A phone only reads a code when there is a light margin around it of
    // four squares of the code. The framework leaves a margin of one square
    // of its own, so the card gives the rest of it.
    //
    // The card has square corners on purpose: a round corner would cut
    // into the light margin of the code.
    lv_obj_t *card = lv_obj_create(ui_provisionOverlay);
    lv_obj_set_size(card, UI_PROVISION_CARD_SIZE, UI_PROVISION_CARD_SIZE);
    lv_obj_set_pos(card, UI_PROVISION_CARD_X, UI_PROVISION_CARD_Y);
    lv_obj_set_style_bg_color(card, lv_color_hex(UI_PROVISION_QR_LIGHT), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(card, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 0, LV_PART_MAIN);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    // A code is only read by a phone when the dark parts are dark and the
    // light parts are light. The code therefore carries its own black and
    // white, whatever the colours of the screen around it are.
    lv_obj_t *code = lv_qrcode_create(ui_provisionOverlay, UI_PROVISION_QR_SIZE,
                                      lv_color_hex(UI_PROVISION_QR_DARK),
                                      lv_color_hex(UI_PROVISION_QR_LIGHT));
    lv_obj_set_pos(code, UI_PROVISION_QR_X, UI_PROVISION_QR_Y);

    if (lv_qrcode_update(code, payload, payloadLen) != LV_RES_OK)
    {
        // The code does not fit, so it is taken away: the name and the
        // password are on the screen anyway. The card goes with it, or the
        // screen would show a white square with nothing on it.
        lv_obj_del(code);
        lv_obj_del(card);
    }
}

// The address of the portal without the scheme and without the last slash.
//
// The address has to fit in the column of the screen, so only the address
// itself is shown there. The whole address is at the bottom of the screen.
static const char *ui_provision_address(const char *url)
{
    static char address[32];

    address[0] = '\0';

    if (url == NULL)
    {
        return address;
    }

    const char *start = strstr(url, "://");
    start = (start != NULL) ? start + 3 : url;

    snprintf(address, sizeof(address), "%s", start);

    size_t length = strlen(address);

    while (length > 0 && address[length - 1] == '/')
    {
        address[--length] = '\0';
    }

    return address;
}

// Takes the panel off the screen.
//
// The screen that was under it is not built again: the panel is going away
// for a moment, and the screen comes back when the panel is closed for good.
static void ui_provision_panel_destroy(void)
{
    if (ui_provisionOverlay != NULL)
    {
        lv_obj_del(ui_provisionOverlay);
        ui_provisionOverlay = NULL;
        ui_provisionStatus = NULL;
        ui_provisionRetry = NULL;
    }
}

// Throws the screen under the panel away.
//
// The screen that is showing cannot be thrown away while it is showing: the
// framework does not allow that. An empty screen takes its place first, and
// the screen that was there is thrown away behind it.
//
// The screen of the introduction is not thrown away: the device is still
// waking up, and the text of that screen is still being written.
static void ui_provision_throw_the_screen_away(void)
{
    if (introScreenIsAlive())
    {
        return;
    }

    lv_obj_t *screen = lv_scr_act();

    if (screen == NULL)
    {
        return;
    }

    lv_obj_t *empty = ui_screen_empty_takes_the_place();

    if (empty == NULL)
    {
        // There is no room for the empty screen, so the screen under the
        // panel stays. The panel is on the top layer and covers it anyway.
        return;
    }

    ui_screen_throw_away(screen);
}

void ui_provision_open(bool closable)
{
    ui_provision_panel_destroy();

    const char *ssid = xtouch_provision_ssid();
    const char *password = xtouch_provision_password();

    char network[64] = "";
    char url[48] = "";

    xtouch_provision_network(network, sizeof(network));
    xtouch_provision_url(url, sizeof(url));

    // The name of the network of the device and its password.
    //
    // The device knows them at any time: they are made from the number of
    // the chip. They are only kept when the portal starts, so a device that
    // is already set up does not have them. The screen of the setup is
    // shown when something is wrong, and a device that is set up can be
    // wrong as well: the screen has to come up in that case too.
    char ownSsid[XTOUCH_AP_SSID_MAX + 1] = "";
    char ownPassword[XTOUCH_AP_PASSWORD_MAX + 1] = "";

    if (ssid == NULL || ssid[0] == '\0')
    {
        if (!xtouch_provision_identity(ownSsid, sizeof(ownSsid),
                                        ownPassword, sizeof(ownPassword)))
        {
            // The device does not know who it is, so there is nothing to
            // show.
            return;
        }

        ssid = ownSsid;
        password = ownPassword;
    }

    // The device is on the network of the user when it was set up already.
    // The portal is then on the address of the device there, and the phone
    // does not have to join the network of the device first.
    bool onNetwork = xtouch_provision_on_network();

    // The code on the screen. It joins the network of the device when the
    // device has no other network, and it opens the page of the portal when
    // it has one.
    char payload[256];
    size_t payloadLen = 0;

    if (onNetwork)
    {
        // The address of the portal: scanning it opens the page.
        payloadLen = snprintf(payload, sizeof(payload), "%s", url);
    }
    else
    {
        // The code that joins the network of the device. The characters that
        // would end a field are escaped, so the payload is longer than the
        // name and the password.
        payloadLen = xtouch_wifi_qr(ssid, password, payload, sizeof(payload));
    }

    if (payloadLen == 0 || payloadLen >= sizeof(payload))
    {
        payload[0] = '\0';
    }

    // The screen remembers what it is drawn with, so it can tell when the
    // network of the device has changed.
    ui_provisionDrawnOnNetwork = onNetwork;
    snprintf(ui_provisionDrawnUrl, sizeof(ui_provisionDrawnUrl), "%s", url);

    // The panel takes the place of the screen it covers. The screen under it
    // is not seen while the panel is there, and the memory of the device is
    // better off without it.
    //
    // The screen is thrown away before the room is measured: the room the
    // panel needs comes out of the screen it covers. A panel that is built
    // on top of a screen that is still there does not fit, and the device
    // falls over when the framework cannot make the objects it needs.
    ui_provisionReturnScreen = xTouchConfig.currentScreenIndex;
    ui_provision_throw_the_screen_away();

    // The screen is not opened when the memory of the user interface is
    // nearly full. The framework cannot make the objects it needs and the
    // device would fall over.
    if (ui_provision_room() < UI_PROVISION_MIN_ROOM)
    {
        // There is not enough room, even without the screen under the panel.
        // The screen that was there is built again, so the user sees
        // something and the device is not left with an empty screen.
        int back = ui_provisionReturnScreen;
        ui_provisionReturnScreen = -2;

        if (back >= 0 && back <= 4)
        {
            loadScreen(back);
        }

        return;
    }

    ui_provisionOverlay = lv_obj_create(lv_layer_top());
    ui_provisionClosable = closable;
    lv_obj_set_size(ui_provisionOverlay, 320, 240);
    lv_obj_center(ui_provisionOverlay);
    lv_obj_set_style_bg_color(ui_provisionOverlay, lv_color_hex(UI_PROVISION_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui_provisionOverlay, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui_provisionOverlay, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(ui_provisionOverlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(ui_provisionOverlay, 0, LV_PART_MAIN);
    lv_obj_clear_flag(ui_provisionOverlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui_provisionOverlay, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *title = lv_label_create(ui_provisionOverlay);
    lv_label_set_text(title, ui_provisionProblemTitle[0] != '\0' ? ui_provisionProblemTitle : "xTouch setup");
    lv_obj_set_style_text_color(title, lv_color_hex(ui_provisionProblemTitle[0] != '\0'
                                                        ? UI_PROVISION_WARNING
                                                        : UI_PROVISION_TEXT),
                                 LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_pos(title, 8, 4);

    if (closable)
    {
        lv_obj_t *close = ui_provision_button(ui_provisionOverlay, 284, 0, 28, "X");
        lv_obj_add_event_cb(close, ui_provision_on_close, LV_EVENT_CLICKED, NULL);
    }

    // The reason of a problem takes the place of the column next to the
    // code.
    //
    // What went wrong is more important than what the network is called: the
    // user has to know what went wrong before he can do anything about it.
    // The code and the address at the foot of the screen stay: they are the
    // two ways to the page where the problem is put right.
    bool problem = ui_provisionProblemText[0] != '\0';

    if (problem && !onNetwork)
    {
        // The phone has to join the network of the device before it can
        // open the page, so the name of the network and its password are
        // above the reason.
        ui_provision_caption(ui_provisionOverlay, UI_PROVISION_TEXT_X, 30, "NETWORK");
        ui_provision_value(ui_provisionOverlay, UI_PROVISION_TEXT_X, 48, ssid);
        ui_provision_caption(ui_provisionOverlay, UI_PROVISION_TEXT_X, 66, "PASSWORD");
        ui_provision_value(ui_provisionOverlay, UI_PROVISION_TEXT_X, 84, password);
    }
    else if (!problem && onNetwork)
    {
        // The device is on the network of the user. The name of that network
        // is shown, but not its password: the password of the network of the
        // user is a secret of the user and has no place on a screen that
        // anyone can look at.
        ui_provision_caption(ui_provisionOverlay, UI_PROVISION_TEXT_X, 30, "NETWORK");
        ui_provision_value(ui_provisionOverlay, UI_PROVISION_TEXT_X, 48, network);
        ui_provision_caption(ui_provisionOverlay, UI_PROVISION_TEXT_X, 74, "PAGE");
        ui_provision_value(ui_provisionOverlay, UI_PROVISION_TEXT_X, 92, ui_provision_address(url));
        ui_provision_caption(ui_provisionOverlay, UI_PROVISION_TEXT_X, 118, "CONFIGURE");
        ui_provision_value(ui_provisionOverlay, UI_PROVISION_TEXT_X, 136, "IN THE BROWSER");
    }
    else if (!problem)
    {
        // The device has no network of the user, so it opens one of its own
        // and waits for a phone. The phone has to join that network first,
        // so the name of it and its password are on the screen.
        ui_provision_caption(ui_provisionOverlay, UI_PROVISION_TEXT_X, 30, "NETWORK");
        ui_provision_value(ui_provisionOverlay, UI_PROVISION_TEXT_X, 48, ssid);
        ui_provision_caption(ui_provisionOverlay, UI_PROVISION_TEXT_X, 74, "PASSWORD");
        ui_provision_value(ui_provisionOverlay, UI_PROVISION_TEXT_X, 92, password);
        ui_provision_caption(ui_provisionOverlay, UI_PROVISION_TEXT_X, 118, "THEN OPEN");
        ui_provision_value(ui_provisionOverlay, UI_PROVISION_TEXT_X, 136, ui_provision_address(url));
    }

    if (problem)
    {
        int whyY = onNetwork ? UI_PROVISION_WHY_Y : UI_PROVISION_WHY_OFFLINE_Y;

        lv_obj_t *why = lv_label_create(ui_provisionOverlay);
        lv_label_set_text(why, ui_provisionProblemText);
        lv_obj_set_style_text_color(why, lv_color_hex(UI_PROVISION_WARNING), LV_PART_MAIN);
        lv_obj_set_style_text_font(why, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_set_pos(why, UI_PROVISION_TEXT_X, whyY);
        lv_obj_set_width(why, UI_PROVISION_TEXT_MAX);
        lv_obj_set_height(why, UI_PROVISION_WHY_HEIGHT);
        lv_obj_set_style_text_align(why, LV_TEXT_ALIGN_LEFT, 0);

        // The reason is wrapped: it is longer than one line, and every word
        // of it has to be read.
        lv_label_set_long_mode(why, LV_LABEL_LONG_WRAP);
    }

    // The address of the portal, with the scheme, so it can be copied.
    lv_obj_t *urlLabel = lv_label_create(ui_provisionOverlay);
    lv_label_set_text(urlLabel, url);
    lv_obj_set_style_text_color(urlLabel, lv_color_hex(UI_PROVISION_MUTED), LV_PART_MAIN);
    lv_obj_set_style_text_font(urlLabel, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_pos(urlLabel, 8, 189);
    lv_label_set_long_mode(urlLabel, LV_LABEL_LONG_CLIP);

    // The state of the portal.
    ui_provisionStatus = lv_label_create(ui_provisionOverlay);
    lv_obj_set_width(ui_provisionStatus, 200);
    lv_obj_set_height(ui_provisionStatus, 24);
    lv_obj_set_pos(ui_provisionStatus, 8, 208);
    lv_obj_set_style_radius(ui_provisionStatus, 6, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui_provisionStatus, lv_color_hex(UI_PROVISION_CARD_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui_provisionStatus, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui_provisionStatus, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_left(ui_provisionStatus, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_right(ui_provisionStatus, 6, LV_PART_MAIN);
    lv_obj_set_style_text_color(ui_provisionStatus, lv_color_hex(UI_PROVISION_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui_provisionStatus, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui_provisionStatus, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(ui_provisionStatus, LV_LABEL_LONG_CLIP);

    // The button that opens the portal again. It only shows when something
    // went wrong.
    ui_provisionRetry = ui_provision_button(ui_provisionOverlay, 216, 208, 96, "RETRY");
    lv_obj_add_event_cb(ui_provisionRetry, ui_provision_on_retry, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(ui_provisionRetry, LV_OBJ_FLAG_HIDDEN);

    // The code goes on the screen last, so the room that is left is known.
    ui_provision_draw_code(payload);

    ui_provision_update();
}

void ui_provision_close(void)
{
    ui_provision_panel_destroy();

    // The screen that was under the panel is built again.
    int back = ui_provisionReturnScreen;
    ui_provisionReturnScreen = -2;

    if (back >= 0 && back <= 4)
    {
        loadScreen(back);
    }
}

void ui_provision_update(void)
{
    if (ui_provisionStatus == NULL)
    {
        return;
    }

    // The screen is drawn again when the network of the device has changed.
    //
    // The device can reach the network of the user after the screen was
    // drawn: the code on the screen has to become the address of the page,
    // and the password of the network of the user has to go away.
    {
        char url[48] = "";
        xtouch_provision_url(url, sizeof(url));

        bool onNetwork = xtouch_provision_on_network();

        bool changed = (onNetwork != ui_provisionDrawnOnNetwork) ||
                       (onNetwork && strcmp(url, ui_provisionDrawnUrl) != 0);

        if (changed)
        {
            // The screen is only drawn again when there is room for it.
            // Without room the screen that is on stays on: it is not right
            // any more, but it is something.
            if (ui_provision_room() < UI_PROVISION_MIN_ROOM)
            {
                return;
            }

            // The panel is drawn again, but the screen under it is not
            // built again: it was thrown away when the panel came, and it
            // is thrown away again when the panel goes.
            bool closable = ui_provisionClosable;
            ui_provision_panel_destroy();
            ui_provision_open(closable);
            return;
        }
    }

    XTouchProvisionState state = xtouch_provision_state();
    const char *text = NULL;
    uint32_t color = UI_PROVISION_MUTED;

    // A problem comes before the state of the portal: what is wrong is more
    // important than how the portal is doing.
    //
    // The words of the problem are in the column next to the code, where
    // they can be read in full. The line at the foot of the screen says what
    // the user has to do about them.
    if (ui_provisionProblemText[0] != '\0')
    {
        text = UI_PROVISION_WHY_HINT;
        color = UI_PROVISION_WARNING;
    }

    if (text == NULL && state == XTOUCH_PROVISION_FAILED)
    {
        const char *message = xtouch_provision_message();

        if (message != NULL && message[0] != '\0')
        {
            text = message;
            color = UI_PROVISION_WARNING;
        }
    }

    if (text == NULL && state == XTOUCH_PROVISION_RUNNING && xtouch_provision_on_network())
    {
        // The device is on the network of the user: the phone does not have
        // to wait for the device, it only has to open the page.
        text = "The page is open.";
        color = UI_PROVISION_ACCENT;
    }

    if (text == NULL)
    {
        ui_provision_state_text(state, &text, &color);
    }

    lv_label_set_text(ui_provisionStatus, text);
    lv_obj_set_style_text_color(ui_provisionStatus, lv_color_hex(color), LV_PART_MAIN);

    // A problem needs the whole width of the screen: the words of it are
    // longer than the words of the state of the portal, and the button to
    // try again is of no use while the problem is there.
    bool problem = ui_provisionProblemText[0] != '\0';

    lv_obj_set_width(ui_provisionStatus, problem ? 304 : 200);

    // The button to try again only shows when the portal did not open.
    if (ui_provisionRetry != NULL)
    {
        if (!problem && state == XTOUCH_PROVISION_FAILED)
        {
            lv_obj_clear_flag(ui_provisionRetry, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(ui_provisionRetry, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

bool ui_provision_is_open(void)
{
    return ui_provisionOverlay != NULL;
}

// Says on the screen that something is wrong.
//
// The screen of the setup is the one that is already there, with the code of
// the page of the setup on it. The words of the problem go in the place of
// the title and of the state of the portal, so the user sees what is wrong
// and the code that takes him to the place where it is put right.
void ui_provision_problem(const char *title, const char *message)
{
    const char *newTitle = (title != NULL) ? title : "";
    const char *newMessage = (message != NULL) ? message : "";

    // The same words again do not open the screen a second time: the device
    // says the problem once, and the screen does not jump up and down. The
    // user may also have closed the screen, and a screen the user closed
    // stays closed.
    if (strcmp(ui_provisionProblemTitle, newTitle) == 0 &&
        strcmp(ui_provisionProblemText, newMessage) == 0)
    {
        return;
    }

    snprintf(ui_provisionProblemTitle, sizeof(ui_provisionProblemTitle), "%s", newTitle);
    snprintf(ui_provisionProblemText, sizeof(ui_provisionProblemText), "%s", newMessage);

    // The screen is drawn again when it is already there: the words of the
    // problem are part of the screen, and the screen is built with them.
    //
    // A panel that the device opens for a problem can be closed by the user:
    // the user may want to look at the device while the problem is there.
    bool wasOpen = ui_provisionOverlay != NULL;
    bool closable = wasOpen ? ui_provisionClosable : true;

    ui_provision_panel_destroy();
    ui_provision_open(closable);

    // The device knows that the panel is there because of the problem, so it
    // can close it when the problem is over.
    ui_provisionProblemOpened = !wasOpen;
}

// Takes the words of the problem away.
//
// The screen stays where it is: the problem is over and the user is where he
// was. The panel that the device opened for the problem is closed, and the
// screen that was under it comes back. A panel the user opened stays: the
// user is busy with it.
void ui_provision_problem_clear(void)
{
    if (ui_provisionProblemTitle[0] == '\0' && ui_provisionProblemText[0] == '\0')
    {
        return;
    }

    ui_provisionProblemTitle[0] = '\0';
    ui_provisionProblemText[0] = '\0';

    if (ui_provisionProblemOpened)
    {
        ui_provisionProblemOpened = false;

        if (ui_provisionOverlay != NULL)
        {
            ui_provision_close();
        }

        return;
    }

    if (ui_provisionOverlay != NULL)
    {
        bool closable = ui_provisionClosable;
        ui_provision_panel_destroy();
        ui_provision_open(closable);
    }
}

// True when there is a problem on the screen.
bool ui_provision_has_problem(void)
{
    return ui_provisionProblemTitle[0] != '\0' || ui_provisionProblemText[0] != '\0';
}
