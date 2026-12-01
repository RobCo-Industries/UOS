/* Host tests of src/kernel/settings.c: the UOS.CFG reader. */

#include "rc_test.h"

#include "uos_settings.h"

static int parse(const char *text, uos_settings_t *s, uos_settings_report_t *r)
{
    uos_settings_default(s);
    return uos_settings_parse(text, strlen(text), s, r);
}

TEST(defaults)
{
    uos_settings_t s;

    uos_settings_default(&s);
    CHECK_STR(s.name, "ROBCO TERMINAL");
    CHECK_EQ(s.scheme, UOS_SCHEME_UNSET);
    CHECK_EQ(s.brightness, 100u);
    CHECK_EQ(s.login_retries, 3u);
    CHECK_EQ(s.login_lockout_s, 30u);
    CHECK_EQ(s.login_idle_s, 0u);
    CHECK_EQ(s.hack_enabled, 1);
    CHECK_STR(s.hack_user, "GUEST");
    CHECK_EQ(s.hack_attempts, 4u);
    CHECK_EQ(s.hack_difficulty, UOS_DIFF_ADVANCED);
    CHECK_EQ(s.hack_lockout_s, 60u);
    CHECK_EQ(s.hwdog_enabled, 0);
    CHECK_EQ(s.hwdog_timeout_ms, 8000u);
    CHECK_EQ(s.buttons_enabled, 1);
    CHECK_EQ(s.keyboard, UOS_KBD_AUTO);
    CHECK_EQ(s.knobs_enabled, 0);
    CHECK_EQ(s.sound_enabled, 0);
    CHECK_EQ(s.fan_enabled, 0);
    CHECK_EQ(s.volume, 80u);
    CHECK_EQ(s.trace_enabled, 0);
}

TEST(system_brightness_key)
{
    static const unsigned good[] = { 20, 60, 100 };
    char text[64];
    uos_settings_t s;
    uos_settings_report_t r;
    unsigned i;

    for (i = 0; i < 3; i++) {
        snprintf(text, sizeof(text), "[system]\nbrightness = %u\n", good[i]);
        CHECK_EQ(parse(text, &s, &r), UOS_CFG_OK);
        CHECK_EQ(r.keys, 1u);
        CHECK_EQ(r.clamped, 0u);
        CHECK_EQ(s.brightness, good[i]);
    }
    CHECK_EQ(parse("[system]\nbrightness = 19\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.clamped, 1u);
    CHECK_EQ(s.brightness, 20u);
    CHECK_EQ(parse("[system]\nbrightness = 0\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.clamped, 1u);
    CHECK_EQ(s.brightness, 20u);
    CHECK_EQ(parse("[system]\nbrightness = 101\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.clamped, 1u);
    CHECK_EQ(s.brightness, 100u);
    CHECK_EQ(parse("[system]\nbrightness = dim\nbrightness =\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.bad, 2u);
    CHECK_EQ(r.unknown, 0u);
    CHECK_EQ(s.brightness, 100u);
    CHECK_EQ(parse("[system]\nbrightness = 40\nbrightness = 70\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(s.brightness, 70u);
}

TEST(audio_keys)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[audio]\nsound = on\nfan = on\nvolume = 35\ntrace = on\n", &s, &r),
             UOS_CFG_OK);
    CHECK_EQ(r.keys, 4u);
    CHECK_EQ(s.trace_enabled, 1);
    CHECK_EQ(s.sound_enabled, 1);
    CHECK_EQ(s.fan_enabled, 1);
    CHECK_EQ(s.volume, 35u);
    CHECK_EQ(parse("[audio]\nsound = on\nsound = off\nvolume = 0\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(s.sound_enabled, 0);
    CHECK_EQ(s.volume, 0u);
    CHECK_EQ(parse("[audio]\nvolume = 100\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.clamped, 0u);
    CHECK_EQ(s.volume, 100u);
    CHECK_EQ(parse("[audio]\nvolume = 101\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.clamped, 1u);
    CHECK_EQ(s.volume, 100u);
    CHECK_EQ(parse("[audio]\nsound = loud\nfan = maybe\nvolume = high\ntrace = loud\nbeep = on\n",
                   &s, &r),
             UOS_CFG_OK);
    CHECK_EQ(r.bad, 4u);
    CHECK_EQ(r.unknown, 1u);
    CHECK_EQ(r.keys, 0u);
    CHECK_EQ(s.sound_enabled, 0);
    CHECK_EQ(s.fan_enabled, 0);
    CHECK_EQ(s.volume, 80u);
    CHECK_EQ(s.trace_enabled, 0);
}

TEST(input_buttons_key)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[input]\nbuttons = off\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.keys, 1u);
    CHECK_EQ(s.buttons_enabled, 0);
    CHECK_EQ(parse("[input]\nbuttons = no\nbuttons = on\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(s.buttons_enabled, 1);
    CHECK_EQ(parse("[input]\nbuttons = maybe\ndial = on\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.bad, 1u);
    CHECK_EQ(r.unknown, 1u);
    CHECK_EQ(s.buttons_enabled, 1);
}

TEST(input_keyboard_key)
{
    static const char *const bad[] = { "yes", "1", "maybe", "" };
    uos_settings_t s;
    uos_settings_report_t r;
    char text[64];
    unsigned i;

    CHECK_EQ(parse("[input]\nkeyboard = on\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.keys, 1u);
    CHECK_EQ(s.keyboard, UOS_KBD_ON);
    CHECK_EQ(parse("[input]\nkeyboard = OFF\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.keys, 1u);
    CHECK_EQ(s.keyboard, UOS_KBD_OFF);
    CHECK_EQ(parse("[input]\nkeyboard = Auto\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.keys, 1u);
    CHECK_EQ(s.keyboard, UOS_KBD_AUTO);
    CHECK_EQ(parse("[input]\nkeyboard = off\nkeyboard = On\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.keys, 2u);
    CHECK_EQ(s.keyboard, UOS_KBD_ON);
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        snprintf(text, sizeof(text), "[input]\nkeyboard = %s\n", bad[i]);
        CHECK_EQ(parse(text, &s, &r), UOS_CFG_OK);
        CHECK_EQ(r.bad, 1u);
        CHECK_EQ(r.keys, 0u);
        CHECK_EQ(s.keyboard, UOS_KBD_AUTO);
    }
    CHECK_EQ(parse("[input]\nbuttons = off\nkeyboard = off\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.keys, 2u);
    CHECK_EQ(r.unknown, 0u);
    CHECK_EQ(s.buttons_enabled, 0);
    CHECK_EQ(s.keyboard, UOS_KBD_OFF);
}

TEST(input_knobs_key)
{
    static const char *const yes[] = { "on", "yes", "1" };
    static const char *const no[] = { "off", "no", "0" };
    uos_settings_t s;
    uos_settings_report_t r;
    char cfg[64];
    unsigned i;

    for (i = 0; i < 3; i++) {
        snprintf(cfg, sizeof(cfg), "[input]\nknobs = %s\n", yes[i]);
        CHECK_EQ(parse(cfg, &s, &r), UOS_CFG_OK);
        CHECK_EQ(r.keys, 1u);
        CHECK_EQ(r.bad + r.unknown, 0u);
        CHECK_EQ(s.knobs_enabled, 1);
        snprintf(cfg, sizeof(cfg), "[input]\nknobs = on\nknobs = %s\n", no[i]);
        CHECK_EQ(parse(cfg, &s, &r), UOS_CFG_OK);
        CHECK_EQ(s.knobs_enabled, 0);
    }
    CHECK_EQ(parse("[input]\nknobs = maybe\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.bad, 1u);
    CHECK_EQ(s.knobs_enabled, 0);
    CHECK_EQ(parse("[input]\nbuttons = off\nkeyboard = on\nknobs = on\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.keys, 3u);
    CHECK_EQ(r.bad + r.unknown, 0u);
    CHECK_EQ(s.buttons_enabled, 0);
    CHECK_EQ(s.keyboard, UOS_KBD_ON);
    CHECK_EQ(s.knobs_enabled, 1);
}

TEST(setting_names)
{
    CHECK_STR(uos_kbd_setting_name(UOS_KBD_AUTO), "auto");
    CHECK_STR(uos_kbd_setting_name(UOS_KBD_ON), "on");
    CHECK_STR(uos_kbd_setting_name(UOS_KBD_OFF), "off");
    CHECK_STR(uos_kbd_setting_name(-1), "unknown");
    CHECK_STR(uos_kbd_setting_name(3), "unknown");
}

TEST(watchdog_keys)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[watchdog]\nenabled = on\ntimeout_ms = 4000\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.keys, 2u);
    CHECK_EQ(s.hwdog_enabled, 1);
    CHECK_EQ(s.hwdog_timeout_ms, 4000u);
    CHECK_EQ(parse("[watchdog]\ntimeout_ms = 999\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.clamped, 1u);
    CHECK_EQ(s.hwdog_timeout_ms, 1000u);
    CHECK_EQ(s.hwdog_enabled, 0);
    CHECK_EQ(parse("[watchdog]\ntimeout_ms = 16000\nenabled = maybe\nkick = 1\n", &s, &r),
             UOS_CFG_OK);
    CHECK_EQ(r.clamped, 1u);
    CHECK_EQ(r.bad, 1u);
    CHECK_EQ(r.unknown, 1u);
    CHECK_EQ(s.hwdog_timeout_ms, 15000u);
    CHECK_EQ(s.hwdog_enabled, 0);
}

TEST(empty_file_keeps_defaults)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.keys, 0u);
    CHECK_STR(s.name, "ROBCO TERMINAL");
}

TEST(every_key)
{
    uos_settings_t s;
    uos_settings_report_t r;
    const char *cfg =
        "[system]\nname = Vault 7 Overseer\nscheme = AMBER\n"
        "[login]\nretries = 5\nlockout_s = 120\n"
        "[hack]\nenabled = no\nuser = oper\nattempts = 2\ndifficulty = master\nlockout_s = 0\n";

    CHECK_EQ(parse(cfg, &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.keys, 9u);
    CHECK_EQ(r.bad + r.clamped + r.unknown, 0u);
    CHECK_STR(s.name, "Vault 7 Overseer");
    CHECK_EQ(s.scheme, 1);
    CHECK_EQ(s.login_retries, 5u);
    CHECK_EQ(s.login_lockout_s, 120u);
    CHECK_EQ(s.hack_enabled, 0);
    CHECK_STR(s.hack_user, "OPER");
    CHECK_EQ(s.hack_attempts, 2u);
    CHECK_EQ(s.hack_difficulty, UOS_DIFF_MASTER);
    CHECK_EQ(s.hack_lockout_s, 0u);
}

TEST(clamps_to_the_limits)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[login]\nretries = 0\nlockout_s = 3601\n"
                   "[hack]\nattempts = 10\nlockout_s = 99999999999\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(s.login_retries, 1u);
    CHECK_EQ(s.login_lockout_s, 3600u);
    CHECK_EQ(s.hack_attempts, 9u);
    CHECK_EQ(s.hack_lockout_s, 3600u);
    CHECK_EQ(r.clamped, 4u);
    CHECK_EQ(r.keys, 4u);
    CHECK_EQ(r.bad, 0u);
}

TEST(values_at_the_limits_are_not_clamped)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[login]\nretries = 9\nlockout_s = 0\n[hack]\nattempts = 1\n"
                   "lockout_s = 3600\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.clamped, 0u);
    CHECK_EQ(s.login_retries, 9u);
    CHECK_EQ(s.login_lockout_s, 0u);
    CHECK_EQ(s.hack_attempts, 1u);
    CHECK_EQ(s.hack_lockout_s, 3600u);
    CHECK_EQ(parse("[login]\nidle_s = 600\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(s.login_idle_s, 600u);
    CHECK_EQ(r.clamped, 0u);
    CHECK_EQ(parse("[login]\nidle_s = 86401\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(s.login_idle_s, 86400u);
    CHECK_EQ(r.clamped, 1u);
}

TEST(mode_is_an_unknown_key)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[system]\nmode = shell\nname = ROOM 4\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.unknown, 1u);
    CHECK_EQ(r.keys, 1u);
    CHECK_EQ(r.bad + r.clamped, 0u);
    CHECK_STR(s.name, "ROOM 4");
}

TEST(bad_values_are_skipped_and_counted)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[system]\nscheme = purple\n"
                   "name = 12345678901234567890123456789012\n"
                   "[login]\nretries = three\nlockout_s = -5\n"
                   "[hack]\nenabled = maybe\nuser = no one\ndifficulty = easy\nattempts =\n",
                   &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.bad, 8u);
    CHECK_EQ(r.keys, 0u);
    CHECK_EQ(s.scheme, UOS_SCHEME_UNSET);
    CHECK_STR(s.name, "ROBCO TERMINAL");
    CHECK_EQ(s.login_retries, 3u);
    CHECK_STR(s.hack_user, "GUEST");
}

TEST(name_length_limit)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[system]\nname = 1234567890123456789012345678901\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.keys, 1u);
    CHECK_EQ(strlen(s.name), (size_t)UOS_NAME_MAX);
}

TEST(user_length_limit)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[hack]\nuser = A23456789012345\n", &s, &r), UOS_CFG_OK);
    CHECK_STR(s.hack_user, "A23456789012345");
    CHECK_EQ(parse("[hack]\nuser = A234567890123456\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.bad, 1u);
    CHECK_STR(s.hack_user, "GUEST");
}

TEST(unknown_keys_and_sections)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("top = 1\n[system]\ncolour = green\n[net]\nhost = x\n[hack]\nwords = 9\n",
                   &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.unknown, 4u);
    CHECK_EQ(r.keys, 0u);
}

TEST(last_key_wins)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[system]\nscheme = blue\nscheme = white\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(s.scheme, 3);
}

TEST(syntax_error_keeps_the_keys_before_it)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[system]\nscheme = blue\nthis is not ini\nname = LATE\n", &s, &r),
             UOS_CFG_SYNTAX);
    CHECK_EQ(r.err_line, 3u);
    CHECK_EQ(s.scheme, 2);
    CHECK_STR(s.name, "ROBCO TERMINAL");
}

TEST(numbers_with_leading_zeros)
{
    uos_settings_t s;
    uos_settings_report_t r;

    CHECK_EQ(parse("[login]\nlockout_s = 000000000000045\n", &s, &r), UOS_CFG_OK);
    CHECK_EQ(s.login_lockout_s, 45u);
    CHECK_EQ(r.clamped, 0u);
}

TEST(bad_arguments)
{
    uos_settings_t s;
    uos_settings_report_t r;

    uos_settings_default(&s);
    CHECK_EQ(uos_settings_parse(NULL, 4, &s, &r), UOS_CFG_ARG);
    CHECK_EQ(uos_settings_parse("", 0, NULL, &r), UOS_CFG_ARG);
    CHECK_EQ(uos_settings_parse("", 0, &s, NULL), UOS_CFG_ARG);
    CHECK_EQ(uos_settings_parse(NULL, 0, &s, &r), UOS_CFG_OK);
}

TEST(names)
{
    CHECK_STR(uos_scheme_name(0), "green");
    CHECK_STR(uos_scheme_name(1), "amber");
    CHECK_STR(uos_scheme_name(2), "blue");
    CHECK_STR(uos_scheme_name(3), "white");
    CHECK_STR(uos_scheme_name(UOS_SCHEME_UNSET), "default");
    CHECK_STR(uos_scheme_name(4), "unknown");
    CHECK_STR(uos_difficulty_name(UOS_DIFF_NOVICE), "novice");
    CHECK_STR(uos_difficulty_name(UOS_DIFF_EXPERT), "expert");
    CHECK_STR(uos_difficulty_name(-1), "unknown");
}

/* The shipped card keeps the hardware watchdog off: QEMU resets at once
 * when it starts, so a card that turned it on could never boot there. */
TEST(shipped_card_keeps_watchdog_off)
{
    static char text[4096];
    uos_settings_t s;
    uos_settings_report_t r;
    FILE *f = fopen("card/UOS/UOS.CFG", "rb");
    size_t n;

    CHECK(f != NULL);
    if (f == NULL) {
        return;
    }
    n = fread(text, 1, sizeof(text), f);
    fclose(f);
    uos_settings_default(&s);
    CHECK_EQ(uos_settings_parse(text, n, &s, &r), UOS_CFG_OK);
    CHECK_EQ(r.bad + r.clamped + r.unknown, 0u);
    CHECK_EQ(s.hwdog_enabled, 0);
    CHECK_EQ(s.hwdog_timeout_ms, 8000u);
    CHECK_EQ(s.buttons_enabled, 1);
    CHECK_EQ(s.keyboard, UOS_KBD_AUTO);
    CHECK_EQ(s.knobs_enabled, 0);
    CHECK_EQ(s.sound_enabled, 0);
    CHECK_EQ(s.fan_enabled, 0);
    CHECK_EQ(s.volume, 80u);
    CHECK_EQ(s.trace_enabled, 0);
    CHECK_EQ(s.brightness, 100u);
}
