/*
 * The levels service: the sound level and the screen brightness, two
 * levels that can change at any time. The sound service keeps the volume
 * and the console keeps the brightness; this service is the one way to
 * set either. Its init prints "levels volume=<n> brightness=<n>" and
 * registers the `level` maintenance command, which stands for a control
 * of the outside world and acts at once.
 */

#include <robco/console.h>

#include "uos.h"
#include "uos_maint.h"
#include "uos_service.h"
#include "sfx.h"

unsigned uos_level(unsigned what)
{
    switch (what) {
    case UOS_LEVEL_VOLUME:
        return uos_sfx_volume();
    case UOS_LEVEL_BRIGHTNESS:
        return console_brightness();
    default:
        return 0;
    }
}

int uos_level_set(unsigned what, unsigned value)
{
    /* The range of uos_level_min() is the floor that keeps the screen readable. */
    if (what >= UOS_LEVEL_COUNT || value < uos_level_min(what) || value > uos_level_max(what)) {
        return -1;
    }
    if (uos_level(what) == value) {
        return 0;
    }
    if (what == UOS_LEVEL_VOLUME) {
        uos_sfx_set_volume(value);
        return 1;
    }
    /* The console redraws its grid, which wipes what is painted outside
     * it, such as the menu frame: the expose paints every screen again. */
    console_set_brightness(value);
    if (uos.phase == UOS_PHASE_READY) {
        uos_screen_expose();
    }
    return 1;
}

static void reply_levels(void)
{
    uos_maint_reply("level volume=%u brightness=%u", uos_level(UOS_LEVEL_VOLUME),
                    uos_level(UOS_LEVEL_BRIGHTNESS));
}

/* `level`: both levels. `level <volume|brightness> <n>`: sets one. */
static int cmd_level(int argc, char **argv)
{
    unsigned value;
    int what;

    if (argc == 0) {
        reply_levels();
        return 0;
    }
    if (argc != 2) {
        return uos_maint_fail("unknown command");
    }
    what = uos_level_find(argv[0]);
    if (what < 0) {
        return uos_maint_fail("bad level");
    }
    if (uos_level_parse((unsigned)what, argv[1], &value) != 0) {
        return uos_maint_fail("bad value");
    }
    /* No loop runs after a panic or a halt: a set needs one. */
    if (uos.phase != UOS_PHASE_READY) {
        return uos_maint_fail("not ready");
    }
    (void)uos_level_set((unsigned)what, value);
    reply_levels();
    return 0;
}

static int levels_init(void)
{
    UOS_MARK("levels volume=%u brightness=%u", uos_level(UOS_LEVEL_VOLUME),
             uos_level(UOS_LEVEL_BRIGHTNESS));
    return uos_maint_register("level", cmd_level, "the sound level and the screen brightness");
}

const uos_service_t uos_svc_levels = { "levels", levels_init, NULL, NULL };
