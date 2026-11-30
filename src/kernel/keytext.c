#include "uos_keytext.h"

struct key_word {
    const char *word;
    const char *kbd;
};

static const struct key_word words[] = {
    { "UP/DOWN", "ALT+I/K" },
    { "ARROWS", "ALT+I/J/K/L" },
    { "ENTER", "RETURN" },
    { "SELECT", "RETURN" },
    { "F4", "SHIFT AND FN1" },
};

static int alnum(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

/* The length of the word at `s` when it is a whole word, else 0. */
static size_t match(const char *s, const char *word)
{
    size_t n = 0;

    while (word[n] != '\0') {
        if (s[n] != word[n]) {
            return 0;
        }
        n++;
    }
    return alnum(s[n]) ? 0 : n;
}

void uos_key_hint(char *out, size_t size, const char *text, int kbd)
{
    size_t o = 0;
    const char *s = text;

    if (out == NULL || size == 0) {
        return;
    }
    if (s == NULL) {
        s = "";
    }
    while (*s != '\0' && o + 1 < size) {
        const char *put = NULL;
        size_t used = 0;
        unsigned i;

        if (kbd && (s == text || !alnum(s[-1]))) {
            for (i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
                used = match(s, words[i].word);
                if (used > 0) {
                    put = words[i].kbd;
                    break;
                }
            }
        }
        if (put == NULL) {
            out[o++] = *s++;
            continue;
        }
        while (*put != '\0' && o + 1 < size) {
            out[o++] = *put++;
        }
        s += used;
    }
    out[o] = '\0';
}
