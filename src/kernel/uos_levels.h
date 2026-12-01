/*
 * The two live levels: the sound level and the screen brightness.
 * Pure: src/kernel/levels.c. The service in svc_levels.c holds them.
 */
#ifndef UOS_LEVELS_H
#define UOS_LEVELS_H

#define UOS_LEVEL_VOLUME        0
#define UOS_LEVEL_BRIGHTNESS    1
#define UOS_LEVEL_COUNT         2

/* The lowest value of a level: 0 and 20; 0 for another value. */
unsigned uos_level_min(unsigned what);
/* The highest value of a level: 100 and 100; 0 for another value. */
unsigned uos_level_max(unsigned what);
/* "volume", "brightness"; "unknown" otherwise. */
const char *uos_level_name(unsigned what);
/* UOS_LEVEL_* for a name in small letters, or -1. */
int uos_level_find(const char *word);
/*
 * Reads a whole decimal number inside the range of `what` into *out and
 * returns 0. Returns -1 and leaves *out for anything else: an empty
 * text, a sign, a letter, more than nine digits, a number out of range.
 */
int uos_level_parse(unsigned what, const char *text, unsigned *out);

#endif
