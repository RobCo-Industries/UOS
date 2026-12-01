/*
 * The levels service: the sound level and the screen brightness, two
 * levels that can change at any time. The sound service keeps the volume
 * and the console keeps the brightness; this service is the one way to
 * set either. Its init prints "levels volume=<n> brightness=<n> knobs=<0|1>
 * store=<s>" and registers the `level` maintenance command, which stands
 * for a control of the outside world and acts at once.
 *
 * With the knobs on, the init sets both levels from /UOS/UOS.SET when the
 * card holds a whole one, and the tick turns the steps of each dial into
 * its level, with one "knob what=..." marker per look that found steps.
 * The tick writes UOS.SET UOS_KNOB_STORE_MS after the last change of a
 * level, when the levels differ from what the card holds. A start never
 * writes, and the service has no shutdown: a change in the last seconds
 * before a halt or a restart is lost.
 */

#include <robco/console.h>
#include <robco/input.h>

#include "uos.h"
#include "uos_knobs.h"
#include "uos_maint.h"
#include "uos_service.h"
#include "sfx.h"
#include "vfs.h"

static uos_knob_t knob[UOS_KNOBS];
static uos_knob_store_t store;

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

/* Reads UOS.SET and sets both levels from a whole one. Returns the store word. */
static const char *load_store(void)
{
    unsigned v = 0, b = 0;
    size_t len = 0;
    char *buf = NULL;
    int rc = vfs_sys_read_all(UOS_SET_PATH, UOS_SET_FILE_MAX, &buf, &len);
    int ok = rc == 0 && uos_knob_store_parse(buf, len, &v, &b) == 0;

    if (rc == 0) {
        vfs_free(buf);
    }
    if (ok) {
        (void)uos_level_set(UOS_LEVEL_VOLUME, v);
        (void)uos_level_set(UOS_LEVEL_BRIGHTNESS, b);
    }
    uos_knob_store_init(&store, ok, uos_level(UOS_LEVEL_VOLUME), uos_level(UOS_LEVEL_BRIGHTNESS));
    return ok ? "loaded" : rc == VFS_E_NOTFOUND ? "missing" : "bad";
}

static int levels_init(void)
{
    const char *word = "off";
    unsigned i;

    if (uos.knobs == UOS_KNOBS_R_ON) {
        word = load_store();
        /* From 0, the total of input_init(): a turn during the boot counts. */
        for (i = 0; i < UOS_KNOBS; i++) {
            uos_knob_init(&knob[i]);
        }
    }
    UOS_MARK("levels volume=%u brightness=%u knobs=%d store=%s", uos_level(UOS_LEVEL_VOLUME),
             uos_level(UOS_LEVEL_BRIGHTNESS), uos.knobs == UOS_KNOBS_R_ON, word);
    return uos_maint_register("level", cmd_level, "the sound level and the screen brightness");
}

/* Dial i is level i: its steps since the last look move the level by UOS_KNOB_STEP. */
static void look_knob(unsigned what)
{
    int32_t steps = uos_knob_net(&knob[what], input_dial_total(what));
    unsigned value;

    if (steps == 0) {
        return;
    }
    value = uos_knob_move(uos_level(what), steps, uos_level_min(what), uos_level_max(what));
    if (uos_level_set(what, value) == 1 && what == UOS_LEVEL_VOLUME) {
        uos_sfx_key();      /* heard at the new level */
    }
    UOS_MARK("knob what=%s steps=%d value=%u", uos_level_name(what), (int)steps,
             uos_level(what));
}

static void write_store(uint32_t now)
{
    char text[UOS_SET_TEXT_MAX];
    unsigned v = uos_level(UOS_LEVEL_VOLUME), b = uos_level(UOS_LEVEL_BRIGHTNESS);
    int len = uos_knob_store_format(text, sizeof(text), v, b);
    int rc = len < 0 ? -1 : vfs_sys_write_all(UOS_SET_PATH, text, (size_t)len);

    if (rc == 0) {
        UOS_MARK("knob store=ok volume=%u brightness=%u after_ms=%u", v, b,
                 (unsigned)((now - store.changed) * (1000u / UOS_TICK_HZ)));
    } else {
        UOS_MARK("knob store=failed rc=%d", rc);
    }
    uos_knob_store_done(&store, rc == 0);
}

static void levels_tick(uint32_t now)
{
    unsigned i;

    if (uos.knobs != UOS_KNOBS_R_ON) {
        return;
    }
    for (i = 0; i < UOS_KNOBS; i++) {
        look_knob(i);
    }
    if (uos_knob_store_look(&store, now, UOS_MS_TO_TICKS(UOS_KNOB_STORE_MS),
                            uos_level(UOS_LEVEL_VOLUME), uos_level(UOS_LEVEL_BRIGHTNESS)) == 1) {
        write_store(now);
    }
}

const uos_service_t uos_svc_levels = { "levels", levels_init, levels_tick, NULL };
