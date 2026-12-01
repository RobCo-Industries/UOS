/*
 * The rules of the two live levels. See uos_levels.h.
 */

#include <robco/klibc.h>

#include "uos_levels.h"
#include "uos_settings.h"

#define DIGITS_MAX 9

static const char *const names[UOS_LEVEL_COUNT] = { "volume", "brightness" };

unsigned uos_level_min(unsigned what)
{
    switch (what) {
    case UOS_LEVEL_VOLUME:
        return UOS_VOLUME_MIN;
    case UOS_LEVEL_BRIGHTNESS:
        return UOS_BRIGHT_MIN;
    default:
        return 0;
    }
}

unsigned uos_level_max(unsigned what)
{
    switch (what) {
    case UOS_LEVEL_VOLUME:
        return UOS_VOLUME_MAX;
    case UOS_LEVEL_BRIGHTNESS:
        return UOS_BRIGHT_MAX;
    default:
        return 0;
    }
}

const char *uos_level_name(unsigned what)
{
    return what < UOS_LEVEL_COUNT ? names[what] : "unknown";
}

int uos_level_find(const char *word)
{
    unsigned i;

    if (word == NULL) {
        return -1;
    }
    for (i = 0; i < UOS_LEVEL_COUNT; i++) {
        if (k_strcmp(word, names[i]) == 0) {
            return (int)i;
        }
    }
    return -1;
}

int uos_level_parse(unsigned what, const char *text, unsigned *out)
{
    unsigned n = 0;
    unsigned i;

    if (what >= UOS_LEVEL_COUNT || text == NULL || out == NULL || text[0] == '\0') {
        return -1;
    }
    for (i = 0; text[i] != '\0'; i++) {
        if (i >= DIGITS_MAX || text[i] < '0' || text[i] > '9') {
            return -1;
        }
        n = n * 10u + (unsigned)(text[i] - '0');
    }
    if (n < uos_level_min(what) || n > uos_level_max(what)) {
        return -1;
    }
    *out = n;
    return 0;
}
