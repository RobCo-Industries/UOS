/* Host tests of src/kernel/keyboard.c: the keyboard boot step's rules. */

#include "rc_test.h"

#include <robco/input.h>
#include <robco/kbd.h>

#include "uos_keyboard.h"
#include "uos_settings.h"

TEST(result_follows_the_table)
{
    static const int settings[] = { UOS_KBD_AUTO, UOS_KBD_ON };
    unsigned i;

    CHECK_EQ(uos_kbd_result(UOS_KBD_OFF, 0, 0), UOS_KBD_R_OFF);
    CHECK_EQ(uos_kbd_result(UOS_KBD_OFF, INPUT_ERR_NO_CHIP, KBD_ERR_ABSENT), UOS_KBD_R_OFF);
    CHECK_EQ(uos_kbd_result(UOS_KBD_OFF, INPUT_ERR_STATE, KBD_ERR_BUS), UOS_KBD_R_OFF);
    for (i = 0; i < 2; i++) {
        int s = settings[i];

        CHECK_EQ(uos_kbd_result(s, 0, 0), UOS_KBD_R_ACTIVE);
        CHECK_EQ(uos_kbd_result(s, 0, KBD_ERR_BUS), UOS_KBD_R_ACTIVE);
        CHECK_EQ(uos_kbd_result(s, INPUT_ERR_NO_CHIP, KBD_ERR_ABSENT), UOS_KBD_R_ABSENT);
        CHECK_EQ(uos_kbd_result(s, INPUT_ERR_NO_CHIP, KBD_ERR_BUS), UOS_KBD_R_ERROR);
        CHECK_EQ(uos_kbd_result(s, INPUT_ERR_NO_CHIP, KBD_ERR_ID), UOS_KBD_R_ERROR);
        CHECK_EQ(uos_kbd_result(s, INPUT_ERR_STATE, 0), UOS_KBD_R_ERROR);
        CHECK_EQ(uos_kbd_result(s, INPUT_ERR_SPACE, 0), UOS_KBD_R_ERROR);
        CHECK_EQ(uos_kbd_result(s, INPUT_ERR_ARG, 0), UOS_KBD_R_ERROR);
    }
}

TEST(every_result_name)
{
    CHECK_STR(uos_kbd_result_name(UOS_KBD_R_ACTIVE), "active");
    CHECK_STR(uos_kbd_result_name(UOS_KBD_R_ABSENT), "absent");
    CHECK_STR(uos_kbd_result_name(UOS_KBD_R_OFF), "off");
    CHECK_STR(uos_kbd_result_name(UOS_KBD_R_ERROR), "error");
    CHECK_STR(uos_kbd_result_name(-1), "unknown");
    CHECK_STR(uos_kbd_result_name(4), "unknown");
}

TEST(fault_rule)
{
    static const int settings[] = { UOS_KBD_AUTO, UOS_KBD_ON, UOS_KBD_OFF };
    unsigned i;

    for (i = 0; i < 3; i++) {
        CHECK_EQ(uos_kbd_fault(settings[i], UOS_KBD_R_ERROR), 1);
        CHECK_EQ(uos_kbd_fault(settings[i], UOS_KBD_R_ACTIVE), 0);
        CHECK_EQ(uos_kbd_fault(settings[i], UOS_KBD_R_OFF), 0);
    }
    CHECK_EQ(uos_kbd_fault(UOS_KBD_ON, UOS_KBD_R_ABSENT), 1);
    CHECK_EQ(uos_kbd_fault(UOS_KBD_AUTO, UOS_KBD_R_ABSENT), 0);
    CHECK_EQ(uos_kbd_fault(UOS_KBD_OFF, UOS_KBD_R_ABSENT), 0);
}

TEST(show_word)
{
    CHECK_STR(uos_kbd_show(UOS_KBD_R_ACTIVE, INPUT_KBD_LOST), "lost");
    CHECK_STR(uos_kbd_show(UOS_KBD_R_ACTIVE, INPUT_KBD_ACTIVE), "active");
    CHECK_STR(uos_kbd_show(UOS_KBD_R_ABSENT, INPUT_KBD_ABSENT), "absent");
    CHECK_STR(uos_kbd_show(UOS_KBD_R_ABSENT, INPUT_KBD_LOST), "absent");
    CHECK_STR(uos_kbd_show(UOS_KBD_R_OFF, INPUT_KBD_OFF), "off");
    CHECK_STR(uos_kbd_show(UOS_KBD_R_ERROR, INPUT_KBD_LOST), "error");
    CHECK_STR(uos_kbd_show(-1, INPUT_KBD_OFF), "unknown");
}

TEST(repeat_numbers)
{
    CHECK_EQ(UOS_KBD_REPEAT_MS, 500);
    CHECK_EQ(UOS_KBD_RATE_MS, 150);
}
