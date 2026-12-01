/*
 * The rules of the two knobs and of their store. See uos_knobs.h.
 */

#include <stdint.h>

#include <robco/ini.h>
#include <robco/klibc.h>

#include "uos_knobs.h"
#include "uos_levels.h"

const uos_knob_pins_t uos_knob_pins[UOS_KNOBS] = {
    { 23, 24 },     /* UOS_LEVEL_VOLUME */
    { 16, 19 },     /* UOS_LEVEL_BRIGHTNESS */
};

static const char *const names[] = { "on", "off", "error" };

uint32_t uos_knobs_mask(void)
{
    uint32_t m = 0;
    unsigned i;

    for (i = 0; i < UOS_KNOBS; i++) {
        m |= (1u << uos_knob_pins[i].pin_a) | (1u << uos_knob_pins[i].pin_b);
    }
    return m;
}

int uos_knobs_result(int setting, int rc)
{
    if (!setting) {
        return UOS_KNOBS_R_OFF;
    }
    return rc == 0 ? UOS_KNOBS_R_ON : UOS_KNOBS_R_ERROR;
}

const char *uos_knobs_result_name(int result)
{
    if (result < 0 || (size_t)result >= sizeof(names) / sizeof(names[0])) {
        return "unknown";
    }
    return names[result];
}

void uos_knob_init(uos_knob_t *k)
{
    k->seen = 0;
}

int32_t uos_knob_net(uos_knob_t *k, int32_t total)
{
    /* The difference in 32 bits, as the total wraps in 32 bits. */
    uint32_t d = (uint32_t)total - (uint32_t)k->seen;

    k->seen = total;
    return (int32_t)d;
}

unsigned uos_knob_move(unsigned level, int32_t net, unsigned lo, unsigned hi)
{
    int64_t v = (int64_t)level + (int64_t)net * UOS_KNOB_STEP;

    if (v < (int64_t)lo) {
        return lo;
    }
    if (v > (int64_t)hi) {
        return hi;
    }
    return (unsigned)v;
}

int uos_knob_store_format(char *buf, size_t size, unsigned volume, unsigned brightness)
{
    int n;

    if (buf == NULL || size == 0) {
        return -1;
    }
    n = k_snprintf(buf, size, "[knobs]\nvolume = %u\nbrightness = %u\n", volume, brightness);
    if (n < 0 || (size_t)n >= size) {
        return -1;
    }
    return n;
}

typedef struct {
    unsigned sections;          /* section headers seen */
    unsigned seen[UOS_LEVEL_COUNT];
    unsigned value[UOS_LEVEL_COUNT];
    int bad;
} parse_t;

static int on_section(const char *section, unsigned line, void *ctx)
{
    parse_t *p = ctx;

    (void)line;
    p->sections++;
    if (p->sections != 1 || k_strcmp(section, "knobs") != 0) {
        p->bad = 1;
        return 1;
    }
    return 0;
}

static int on_key(const char *section, const char *key, const char *value, unsigned line, void *ctx)
{
    parse_t *p = ctx;
    int what = uos_level_find(key);

    (void)line;
    if (k_strcmp(section, "knobs") != 0 || what < 0 || p->seen[what] != 0 ||
        uos_level_parse((unsigned)what, value, &p->value[what]) != 0) {
        p->bad = 1;
        return 1;
    }
    p->seen[what] = 1;
    return 0;
}

int uos_knob_store_parse(const char *text, size_t len, unsigned *volume, unsigned *brightness)
{
    parse_t p;

    if (text == NULL || volume == NULL || brightness == NULL || len == 0) {
        return -1;
    }
    k_memset(&p, 0, sizeof(p));
    if (ini_parse_sections(text, len, on_key, on_section, &p, NULL) != 0 || p.bad ||
        p.sections != 1 || !p.seen[UOS_LEVEL_VOLUME] || !p.seen[UOS_LEVEL_BRIGHTNESS]) {
        return -1;
    }
    *volume = p.value[UOS_LEVEL_VOLUME];
    *brightness = p.value[UOS_LEVEL_BRIGHTNESS];
    return 0;
}

void uos_knob_store_init(uos_knob_store_t *s, int have, unsigned volume, unsigned brightness)
{
    s->have = have;
    s->volume = volume;
    s->brightness = brightness;
    s->last[UOS_LEVEL_VOLUME] = volume;
    s->last[UOS_LEVEL_BRIGHTNESS] = brightness;
    s->changed = 0;
    s->waiting = 0;
}

int uos_knob_store_look(uos_knob_store_t *s, uint32_t now, uint32_t wait, unsigned volume,
                        unsigned brightness)
{
    if (volume != s->last[UOS_LEVEL_VOLUME] || brightness != s->last[UOS_LEVEL_BRIGHTNESS]) {
        s->last[UOS_LEVEL_VOLUME] = volume;
        s->last[UOS_LEVEL_BRIGHTNESS] = brightness;
        s->changed = now;
        s->waiting = 1;
    }
    if (!s->waiting || now - s->changed < wait) {
        return 0;
    }
    if (s->have && s->volume == s->last[UOS_LEVEL_VOLUME] &&
        s->brightness == s->last[UOS_LEVEL_BRIGHTNESS]) {
        s->waiting = 0;
        return 0;
    }
    return 1;
}

void uos_knob_store_done(uos_knob_store_t *s, int ok)
{
    if (ok) {
        s->have = 1;
        s->volume = s->last[UOS_LEVEL_VOLUME];
        s->brightness = s->last[UOS_LEVEL_BRIGHTNESS];
    }
    s->waiting = 0;
}
