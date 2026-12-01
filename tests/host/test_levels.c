/* Host tests of src/kernel/levels.c: the rules of the two live levels. */

#include "rc_test.h"

#include "uos_levels.h"

TEST(ranges)
{
    CHECK_EQ(uos_level_min(UOS_LEVEL_VOLUME), 0u);
    CHECK_EQ(uos_level_max(UOS_LEVEL_VOLUME), 100u);
    CHECK_EQ(uos_level_min(UOS_LEVEL_BRIGHTNESS), 20u);
    CHECK_EQ(uos_level_max(UOS_LEVEL_BRIGHTNESS), 100u);
    CHECK_EQ(uos_level_min(UOS_LEVEL_COUNT), 0u);
    CHECK_EQ(uos_level_max(UOS_LEVEL_COUNT), 0u);
}

TEST(names_and_find)
{
    CHECK_STR(uos_level_name(UOS_LEVEL_VOLUME), "volume");
    CHECK_STR(uos_level_name(UOS_LEVEL_BRIGHTNESS), "brightness");
    CHECK_STR(uos_level_name(2), "unknown");
    CHECK_EQ(uos_level_find("volume"), UOS_LEVEL_VOLUME);
    CHECK_EQ(uos_level_find("brightness"), UOS_LEVEL_BRIGHTNESS);
    CHECK_EQ(uos_level_find("Volume"), -1);
    CHECK_EQ(uos_level_find(""), -1);
    CHECK_EQ(uos_level_find(NULL), -1);
}

TEST(parse_takes_whole_numbers_in_range)
{
    static const char *const refused[] = {
        "19", "101", "-5", "4x", "", "1234567890", "+50",
    };
    unsigned out;
    unsigned i;

    CHECK_EQ(uos_level_parse(UOS_LEVEL_VOLUME, "0", &out), 0);
    CHECK_EQ(out, 0u);
    CHECK_EQ(uos_level_parse(UOS_LEVEL_VOLUME, "100", &out), 0);
    CHECK_EQ(out, 100u);
    CHECK_EQ(uos_level_parse(UOS_LEVEL_VOLUME, "37", &out), 0);
    CHECK_EQ(out, 37u);
    CHECK_EQ(uos_level_parse(UOS_LEVEL_BRIGHTNESS, "20", &out), 0);
    CHECK_EQ(out, 20u);
    CHECK_EQ(uos_level_parse(UOS_LEVEL_BRIGHTNESS, "100", &out), 0);
    CHECK_EQ(out, 100u);
    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) {
        out = 77;
        CHECK_EQ(uos_level_parse(UOS_LEVEL_BRIGHTNESS, refused[i], &out), -1);
        CHECK_EQ(out, 77u);
    }
    out = 77;
    CHECK_EQ(uos_level_parse(UOS_LEVEL_VOLUME, "101", &out), -1);
    CHECK_EQ(uos_level_parse(UOS_LEVEL_VOLUME, "-5", &out), -1);
    CHECK_EQ(uos_level_parse(UOS_LEVEL_VOLUME, NULL, &out), -1);
    CHECK_EQ(uos_level_parse(UOS_LEVEL_COUNT, "50", &out), -1);
    CHECK_EQ(out, 77u);
}
