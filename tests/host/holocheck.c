/*
 * Host tool, not a unit test: validates the files of a tape folder with
 * hi_text_open() and hi_label_open(), so the Python tests can check that
 * the C module agrees with tools/mkholo.py.
 *   holocheck text FILE...    each FILE as a kind 4 text item
 *   holocheck label FILE...   each FILE as a kind 5 label
 * Prints "FILE ok" or "FILE <error name>" per file. Exits 0 when every
 * file is valid, 1 otherwise, 2 on a usage or read failure.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "holo/holoitem.h"

/* Same order as hi_err_t in src/holo/holoitem.h. */
static const char *const names[HI_E_COUNT_OF] = {
    "ok",     "arg", "toobig", "short", "magic",   "version", "size",
    "bounds", "abi", "crc",    "kind",  "format", "payload", "title",
};

int main(int argc, char **argv)
{
    static unsigned char buf[HI_FILE_MAX + 1];
    int i, bad = 0, label;

    if (argc < 2 || (strcmp(argv[1], "text") != 0 && strcmp(argv[1], "label") != 0)) {
        fprintf(stderr, "usage: holocheck text|label FILE...\n");
        return 2;
    }
    label = strcmp(argv[1], "label") == 0;
    for (i = 2; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        size_t n;
        int rc;

        if (f == NULL) {
            fprintf(stderr, "%s: cannot open\n", argv[i]);
            return 2;
        }
        n = fread(buf, 1, sizeof(buf), f);
        fclose(f);
        if (label) {
            static hi_label_t l;

            rc = hi_label_open(buf, n, &l);
        } else {
            hi_text_t t;

            rc = hi_text_open(buf, n, &t);
        }
        printf("%s %s\n", argv[i], names[rc]);
        if (rc != HI_OK) {
            bad = 1;
        }
    }
    return bad;
}
