/*
 * The names of keys in fixed screen text. Pure: src/kernel/keytext.c.
 *
 * The matrix keyboard has no key marked ENTER, no arrow keys and no F4.
 * A screen passes a row of its own fixed text through uos_key_hint() to
 * name the keys of that keyboard. Text that comes from data never goes
 * through it.
 */
#ifndef UOS_KEYTEXT_H
#define UOS_KEYTEXT_H

#include <stddef.h>

/*
 * Copies `text` to `out`, cut to size - 1. With `kbd` not 0 it writes each
 * whole word below as the key of the matrix keyboard. NULL text is "".
 *
 *   UP/DOWN  ALT+I/K
 *   ARROWS   ALT+I/J/K/L
 *   ENTER    RETURN
 *   SELECT   RETURN
 *   F4       SHIFT AND FN1
 *
 * A word counts only when no letter and no digit stands right before or
 * after it. The match is exact in case.
 */
void uos_key_hint(char *out, size_t size, const char *text, int kbd);

#endif
