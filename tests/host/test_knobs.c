/* Host tests of src/kernel/knobs.c: the two knobs, their steps and their store. */

#include "rc_test.h"

#include <robco/input.h>

#include "dev.h"
#include "uos_buttons.h"
#include "uos_knobs.h"
#include "uos_levels.h"

static const char store_80_100[] = "[knobs]\nvolume = 80\nbrightness = 100\n";

static int parse(const char *text, unsigned *v, unsigned *b)
{
    return uos_knob_store_parse(text, strlen(text), v, b);
}

TEST(pins_and_numbers)
{
    uint32_t m = (1u << 16) | (1u << 19) | (1u << 23) | (1u << 24);

    CHECK_EQ(UOS_KNOBS, 2);
    CHECK_EQ(uos_knob_pins[UOS_LEVEL_VOLUME].pin_a, 23u);
    CHECK_EQ(uos_knob_pins[UOS_LEVEL_VOLUME].pin_b, 24u);
    CHECK_EQ(uos_knob_pins[UOS_LEVEL_BRIGHTNESS].pin_a, 16u);
    CHECK_EQ(uos_knob_pins[UOS_LEVEL_BRIGHTNESS].pin_b, 19u);
    CHECK_EQ(uos_knobs_mask(), m);
    CHECK_EQ(uos_knobs_mask() & uos_buttons_mask(), 0u);
    CHECK_EQ(uos_knobs_mask() & (uint32_t)DV_PINS_FIXED, 0u);
    CHECK_EQ(uos_knobs_mask(), (uint32_t)DV_PINS_KNOBS);
    CHECK_EQ(UOS_KNOB_STEP, 5);
    CHECK_EQ(UOS_KNOB_PER_DETENT, 4);
    CHECK_EQ(UOS_KNOB_STORE_MS, 3000);
}

TEST(result_follows_the_table)
{
    CHECK_EQ(uos_knobs_result(0, 0), UOS_KNOBS_R_OFF);
    CHECK_EQ(uos_knobs_result(0, INPUT_ERR_STATE), UOS_KNOBS_R_OFF);
    CHECK_EQ(uos_knobs_result(1, 0), UOS_KNOBS_R_ON);
    CHECK_EQ(uos_knobs_result(1, INPUT_ERR_STATE), UOS_KNOBS_R_ERROR);
    CHECK_EQ(uos_knobs_result(1, INPUT_ERR_SPACE), UOS_KNOBS_R_ERROR);
    CHECK_STR(uos_knobs_result_name(UOS_KNOBS_R_ON), "on");
    CHECK_STR(uos_knobs_result_name(UOS_KNOBS_R_OFF), "off");
    CHECK_STR(uos_knobs_result_name(UOS_KNOBS_R_ERROR), "error");
    CHECK_STR(uos_knobs_result_name(3), "unknown");
    CHECK_STR(uos_knobs_result_name(-1), "unknown");
}

TEST(net_is_the_steps_since_the_last_look)
{
    uos_knob_t k;

    uos_knob_init(&k);
    CHECK_EQ(uos_knob_net(&k, 3), 3);
    CHECK_EQ(uos_knob_net(&k, 3), 0);
    CHECK_EQ(uos_knob_net(&k, 1), -2);
}

TEST(a_turn_before_the_first_look_counts)
{
    uos_knob_t k;

    uos_knob_init(&k);
    CHECK_EQ(k.seen, 0);
    CHECK_EQ(uos_knob_net(&k, 4), 4);
}

TEST(net_survives_the_wrap)
{
    uos_knob_t k;

    uos_knob_init(&k);
    (void)uos_knob_net(&k, INT32_MAX - 1);
    CHECK_EQ(uos_knob_net(&k, INT32_MIN + 1), 3);
    CHECK_EQ(uos_knob_net(&k, INT32_MAX - 1), -3);
}

TEST(move_steps_by_five)
{
    CHECK_EQ(uos_knob_move(80, -3, 0, 100), 65u);
    CHECK_EQ(uos_knob_move(37, 1, 0, 100), 42u);
}

TEST(move_stops_at_both_limits)
{
    CHECK_EQ(uos_knob_move(95, 3, 0, 100), 100u);
    CHECK_EQ(uos_knob_move(100, 1, 0, 100), 100u);
    CHECK_EQ(uos_knob_move(5, -3, 0, 100), 0u);
    CHECK_EQ(uos_knob_move(25, -3, 20, 100), 20u);
    CHECK_EQ(uos_knob_move(20, -1, 20, 100), 20u);
}

TEST(move_takes_any_count)
{
    CHECK_EQ(uos_knob_move(50, 1000000, 0, 100), 100u);
    CHECK_EQ(uos_knob_move(50, -1000000, 20, 100), 20u);
    CHECK_EQ(uos_knob_move(50, INT32_MAX, 0, 100), 100u);
    CHECK_EQ(uos_knob_move(50, INT32_MIN, 0, 100), 0u);
    CHECK_EQ(uos_knob_move(50, INT32_MIN, 20, 100), 20u);
}

TEST(store_text)
{
    char buf[UOS_SET_TEXT_MAX];
    int n = uos_knob_store_format(buf, sizeof(buf), 80, 100);

    CHECK_EQ(n, (int)strlen(store_80_100));
    CHECK_STR(buf, store_80_100);
    CHECK_EQ(uos_knob_store_format(buf, strlen(store_80_100) + 1, 80, 100), n);
    CHECK_EQ(uos_knob_store_format(buf, strlen(store_80_100), 80, 100), -1);
}

TEST(store_parse_takes_a_whole_file)
{
    unsigned v = 1, b = 1;

    CHECK_EQ(parse(store_80_100, &v, &b), 0);
    CHECK_EQ(v, 80u);
    CHECK_EQ(b, 100u);
    CHECK_EQ(parse("[knobs]\nbrightness = 20\nvolume = 0\n", &v, &b), 0);
    CHECK_EQ(v, 0u);
    CHECK_EQ(b, 20u);
}

TEST(store_parse_refuses_a_part)
{
    static const char *const bad[] = {
        "",
        "[knobs]\nvolume = 80\n",
        "[knobs]\nvolume = 80\nvolume = 70\nbrightness = 100\n",
        "[knobs]\nvolume = 80\nbrightness = 100\nfan = 1\n",
        "[knobs]\nvolume = 80\nbrightness = 100\n[other]\n",
        "[knobs]\nvolume = 80\n[knobs]\nbrightness = 100\n",
        "volume = 80\n[knobs]\nbrightness = 100\n",
        "[knobs]\nvolume = 101\nbrightness = 100\n",
        "[knobs]\nvolume = 80\nbrightness = 19\n",
        "[knobs]\nvolume = loud\nbrightness = 100\n",
        "[knobs]\nvolume = 80\nbrightness 100\n",
    };
    unsigned i;

    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        unsigned v = 33, b = 44;

        CHECK_EQ(parse(bad[i], &v, &b), -1);
        CHECK_EQ(v, 33u);
        CHECK_EQ(b, 44u);
    }
}

TEST(store_waits_after_the_last_change)
{
    uos_knob_store_t s;

    uos_knob_store_init(&s, 1, 80, 100);
    CHECK_EQ(uos_knob_store_look(&s, 10, 300, 75, 100), 0);
    CHECK_EQ(uos_knob_store_look(&s, 309, 300, 75, 100), 0);
    CHECK_EQ(uos_knob_store_look(&s, 310, 300, 75, 100), 1);

    uos_knob_store_init(&s, 1, 80, 100);
    CHECK_EQ(uos_knob_store_look(&s, 10, 300, 75, 100), 0);
    CHECK_EQ(uos_knob_store_look(&s, 200, 300, 75, 95), 0);
    CHECK_EQ(uos_knob_store_look(&s, 310, 300, 75, 95), 0);
    CHECK_EQ(uos_knob_store_look(&s, 499, 300, 75, 95), 0);
    CHECK_EQ(uos_knob_store_look(&s, 500, 300, 75, 95), 1);
}

TEST(store_skips_a_level_turned_back)
{
    uos_knob_store_t s;

    uos_knob_store_init(&s, 1, 80, 100);
    CHECK_EQ(uos_knob_store_look(&s, 10, 300, 75, 100), 0);
    CHECK_EQ(uos_knob_store_look(&s, 20, 300, 80, 100), 0);
    CHECK_EQ(uos_knob_store_look(&s, 320, 300, 80, 100), 0);
    CHECK_EQ(s.waiting, 0);
    CHECK_EQ(uos_knob_store_look(&s, 1000, 300, 80, 100), 0);
}

TEST(store_writes_once)
{
    uos_knob_store_t s;
    uint32_t t;

    uos_knob_store_init(&s, 1, 80, 100);
    CHECK_EQ(uos_knob_store_look(&s, 10, 300, 75, 100), 0);
    CHECK_EQ(uos_knob_store_look(&s, 310, 300, 75, 100), 1);
    uos_knob_store_done(&s, 1);
    CHECK_EQ(s.waiting, 0);
    CHECK_EQ(s.have, 1);
    CHECK_EQ(s.volume, 75u);
    CHECK_EQ(s.brightness, 100u);
    for (t = 311; t < 2000; t += 50) {
        CHECK_EQ(uos_knob_store_look(&s, t, 300, 75, 100), 0);
    }
}

TEST(store_gives_up_until_the_next_change)
{
    uos_knob_store_t s;
    uint32_t t;

    uos_knob_store_init(&s, 1, 80, 100);
    CHECK_EQ(uos_knob_store_look(&s, 10, 300, 75, 100), 0);
    CHECK_EQ(uos_knob_store_look(&s, 310, 300, 75, 100), 1);
    uos_knob_store_done(&s, 0);
    CHECK_EQ(s.volume, 80u);
    for (t = 311; t < 2000; t += 50) {
        CHECK_EQ(uos_knob_store_look(&s, t, 300, 75, 100), 0);
    }
    CHECK_EQ(uos_knob_store_look(&s, 2000, 300, 70, 100), 0);
    CHECK_EQ(uos_knob_store_look(&s, 2299, 300, 70, 100), 0);
    CHECK_EQ(uos_knob_store_look(&s, 2300, 300, 70, 100), 1);
}

TEST(store_with_no_file_writes_the_first_change)
{
    uos_knob_store_t s;
    uint32_t t;

    uos_knob_store_init(&s, 0, 80, 100);
    for (t = 0; t < 2000; t += 50) {
        CHECK_EQ(uos_knob_store_look(&s, t, 300, 80, 100), 0);
    }
    CHECK_EQ(uos_knob_store_look(&s, 2000, 300, 80, 95), 0);
    CHECK_EQ(uos_knob_store_look(&s, 2299, 300, 80, 95), 0);
    CHECK_EQ(uos_knob_store_look(&s, 2300, 300, 80, 95), 1);
}

TEST(store_survives_the_tick_wrap)
{
    uos_knob_store_t s;

    uos_knob_store_init(&s, 1, 80, 100);
    CHECK_EQ(uos_knob_store_look(&s, 0xffffff00u, 300, 75, 100), 0);
    CHECK_EQ(uos_knob_store_look(&s, 43, 300, 75, 100), 0);
    CHECK_EQ(uos_knob_store_look(&s, 44, 300, 75, 100), 1);
}
