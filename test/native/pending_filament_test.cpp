// The filament commands that the page of the setup kept.
//
// The printer is put on hold while a browser is on the page, and a command of
// the page cannot go out: it is kept and it goes out when the printer is
// reached again. The test says that the row keeps the commands in the order
// they were given, that a command of the same slot replaces the one that
// waits, and that a full row lets the oldest command fall out.

#include <stdio.h>
#include <string.h>

#include "../../src/xtouch/pending_filament.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool condition, const char *what)
{
    checks++;

    if (!condition)
    {
        failures++;
        printf("  FAILED: %s\n", what);
    }
}

static XTouchAmsFilamentSetting make_setting(int amsId, int slotId, const char *name)
{
    XTouchAmsFilamentSetting setting;

    memset(&setting, 0, sizeof(setting));

    setting.ams_id = amsId;
    setting.slot_id = slotId;
    strncpy(setting.tray_id_name, name, sizeof(setting.tray_id_name) - 1);
    strncpy(setting.tray_type, "ABS", sizeof(setting.tray_type) - 1);
    strncpy(setting.tray_color, "000000", sizeof(setting.tray_color) - 1);
    setting.nozzle_temp_min = 240;
    setting.nozzle_temp_max = 260;

    return setting;
}

static void test_the_row_is_empty_at_the_start(void)
{
    printf("the row is empty at the start\n");

    XTouchPendingFilaments kept;

    memset(&kept, 0, sizeof(kept));

    XTouchAmsFilamentSetting out;

    check(!xtouch_pending_filaments_take(&kept, &out), "nothing comes out of an empty row");
    check(xtouch_pending_filaments_count(&kept) == 0, "the empty row holds nothing");
    check(!xtouch_pending_filaments_put(&kept, NULL), "a setting that is not there is not put");
    check(xtouch_pending_filaments_count(&kept) == 0, "the row is still empty");
}

static void test_a_command_is_kept_and_comes_back_whole(void)
{
    printf("a command is kept and comes back whole\n");

    XTouchPendingFilaments kept;

    memset(&kept, 0, sizeof(kept));

    XTouchAmsFilamentSetting in = make_setting(2, 3, "Bambu PLA Basic White");

    check(!xtouch_pending_filaments_put(&kept, &in), "nothing falls out of a row that is not full");
    check(xtouch_pending_filaments_count(&kept) == 1, "the command waits");

    XTouchAmsFilamentSetting out;

    check(xtouch_pending_filaments_take(&kept, &out), "the command comes out");
    check(out.ams_id == 2 && out.slot_id == 3, "the slot comes back whole");
    check(strcmp(out.tray_id_name, "Bambu PLA Basic White") == 0, "the name comes back whole");
    check(strcmp(out.tray_type, "ABS") == 0, "the kind comes back whole");
    check(out.nozzle_temp_min == 240 && out.nozzle_temp_max == 260, "the temperatures come back whole");
    check(xtouch_pending_filaments_count(&kept) == 0, "the row is empty after the take");
    check(!xtouch_pending_filaments_take(&kept, &out), "the second take finds nothing");
}

static void test_the_commands_come_out_in_the_order(void)
{
    printf("the commands come out in the order they were given\n");

    XTouchPendingFilaments kept;

    memset(&kept, 0, sizeof(kept));

    for (int slot = 0; slot < 4; slot++)
    {
        XTouchAmsFilamentSetting setting = make_setting(0, slot, "the filament");
        xtouch_pending_filaments_put(&kept, &setting);
    }

    check(xtouch_pending_filaments_count(&kept) == 4, "the four commands wait");

    for (int slot = 0; slot < 4; slot++)
    {
        XTouchAmsFilamentSetting out;

        check(xtouch_pending_filaments_take(&kept, &out), "a command comes out");
        check(out.slot_id == slot, "the command that waited longest comes out first");
    }
}

static void test_the_same_slot_replaces_the_command_that_waits(void)
{
    printf("the same slot replaces the command that waits\n");

    XTouchPendingFilaments kept;

    memset(&kept, 0, sizeof(kept));

    XTouchAmsFilamentSetting first = make_setting(1, 2, "the first choice");
    XTouchAmsFilamentSetting other = make_setting(1, 3, "another slot");
    XTouchAmsFilamentSetting second = make_setting(1, 2, "the second choice");

    xtouch_pending_filaments_put(&kept, &first);
    xtouch_pending_filaments_put(&kept, &other);
    check(!xtouch_pending_filaments_put(&kept, &second), "the replacement is not a fall out");
    check(xtouch_pending_filaments_count(&kept) == 2, "the row holds the two slots, not three commands");

    XTouchAmsFilamentSetting out;

    // The place of the row does not change: the slot that was first is still
    // first, and it carries the newest choice.
    check(xtouch_pending_filaments_take(&kept, &out), "a command comes out");
    check(out.slot_id == 2, "the slot that waited first comes out first");
    check(strcmp(out.tray_id_name, "the second choice") == 0, "the newest choice is the one that goes out");

    check(xtouch_pending_filaments_take(&kept, &out), "the other command comes out");
    check(out.slot_id == 3 && strcmp(out.tray_id_name, "another slot") == 0,
          "the other slot is not touched by the replacement");
}

static void test_the_external_spool_is_a_slot_of_its_own(void)
{
    printf("the external spool is a slot of its own\n");

    XTouchPendingFilaments kept;

    memset(&kept, 0, sizeof(kept));

    XTouchAmsFilamentSetting ams = make_setting(0, 0, "the AMS slot");
    XTouchAmsFilamentSetting external = make_setting(XTOUCH_AMS_EXTERNAL_MAIN_ID, 0, "the external spool");

    xtouch_pending_filaments_put(&kept, &ams);
    xtouch_pending_filaments_put(&kept, &external);

    check(xtouch_pending_filaments_count(&kept) == 2,
          "the external spool and the AMS slot are two commands, not one");

    XTouchAmsFilamentSetting out;

    check(xtouch_pending_filaments_take(&kept, &out) && out.ams_id == 0, "the AMS command comes out first");
    check(xtouch_pending_filaments_take(&kept, &out) && out.ams_id == XTOUCH_AMS_EXTERNAL_MAIN_ID,
          "the external spool comes out after it");
}

static void test_a_full_row_lets_the_oldest_command_fall_out(void)
{
    printf("a full row lets the oldest command fall out\n");

    XTouchPendingFilaments kept;

    memset(&kept, 0, sizeof(kept));

    // Seven commands for seven slots: the row holds six. The slots are all
    // different, so nothing is replaced and the row fills up.
    for (int i = 0; i < 7; i++)
    {
        XTouchAmsFilamentSetting setting = make_setting(i / 4, i, "the filament");
        bool dropped = xtouch_pending_filaments_put(&kept, &setting);

        check(dropped == (i >= XTOUCH_PENDING_FILAMENT_MAX),
              "the fall out is said when and only when the row is full");
    }

    check(xtouch_pending_filaments_count(&kept) == XTOUCH_PENDING_FILAMENT_MAX,
          "the row holds what it can hold");

    // The oldest command (slot 0) fell out: the row starts at slot 1.
    XTouchAmsFilamentSetting out;

    check(xtouch_pending_filaments_take(&kept, &out) && out.slot_id == 1,
          "the oldest command that is left comes out first");

    for (int i = 2; i <= 6; i++)
    {
        check(xtouch_pending_filaments_take(&kept, &out) && out.slot_id == i,
              "the commands come out in the order they were given");
    }

    check(!xtouch_pending_filaments_take(&kept, &out), "the row is empty at the end");
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    test_the_row_is_empty_at_the_start();
    test_a_command_is_kept_and_comes_back_whole();
    test_the_commands_come_out_in_the_order();
    test_the_same_slot_replaces_the_command_that_waits();
    test_the_external_spool_is_a_slot_of_its_own();
    test_a_full_row_lets_the_oldest_command_fall_out();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}