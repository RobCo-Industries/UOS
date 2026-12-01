/* Host tests of src/kernel/keytext.c. */

#include <stddef.h>
#include <string.h>

#include "rc_test.h"

#include "hackui.h"
#include "login.h"
#include "shrules.h"
#include "tui.h"
#include "uos_keytext.h"

#define NROWS 13

/* Rows 1 to 7 are the literals of hint() and tui_layout() in
 * src/tui/tui.c. Rows 8 and 9 are the footers of src/holo/holoread.c.
 * Rows 10 to 13 come from their model functions in rows(). */
static char row_text[NROWS][96];

static const char *const plain[9] = {
    "ENTER: close  BACK: stay",
    "ENTER: log out  BACK: stay",
    "UP/DOWN: move  1-9: pick  ENTER: choose  BACK: up a level",
    "UP/DOWN: move  1-9: pick  ENTER: choose  BACK: close",
    "UP/DOWN: move  1-9: pick  ENTER: choose  BACK: log out",
    "Close the menu? ENTER: yes  BACK: no",
    "Log out? ENTER: yes  BACK: no",
    "UP/DOWN move   ENTER open tape   BACK leave reader",
    "UP/DOWN move   ENTER read entry   BACK tape list",
};

static const char *const forms[NROWS] = {
    "RETURN: close  BACK: stay",
    "RETURN: log out  BACK: stay",
    "ALT+I/K: move  1-9: pick  RETURN: choose  BACK: up a level",
    "ALT+I/K: move  1-9: pick  RETURN: choose  BACK: close",
    "ALT+I/K: move  1-9: pick  RETURN: choose  BACK: log out",
    "Close the menu? RETURN: yes  BACK: no",
    "Log out? RETURN: yes  BACK: no",
    "ALT+I/K move   RETURN open tape   BACK leave reader",
    "ALT+I/K move   RETURN read entry   BACK tape list",
    "ALT+I/J/K/L MOVE   RETURN TRIES A WORD OR BRACKETS   BACK LEAVES",
    "SYSTEM SHUTS DOWN IN 5 SECONDS.  RETURN: NOW  BACK OR CTRL-C: CANCEL",
    "RESTORE /UOS/SYSUAF.DAT FROM A BACKUP, THEN PRESS SHIFT AND FN1 TO RESTART.",
    "INSERT A UOS CARD, THEN PRESS SHIFT AND FN1 TO RESTART.",
};

static void rows(void)
{
    unsigned i;

    for (i = 0; i < 9; i++) {
        strcpy(row_text[i], plain[i]);
    }
    hg_keys_line(row_text[9], sizeof(row_text[9]));
    sh_halt_line(SH_HALT_SHUTDOWN, 5, row_text[10], sizeof(row_text[10]));
    lg_db_notice(LG_DB_MISSING, NULL, 1, row_text[11], sizeof(row_text[11]));
    lg_db_notice(LG_DB_NOCARD, NULL, 1, row_text[12], sizeof(row_text[12]));
}

TEST(hint_stays_without_the_keyboard)
{
    char out[96];
    unsigned i;

    rows();
    for (i = 0; i < NROWS; i++) {
        uos_key_hint(out, sizeof(out), row_text[i], 0);
        CHECK_STR(out, row_text[i]);
    }
}

TEST(hint_names_the_keys_of_the_keyboard)
{
    static const char *const old[] = { "ENTER", "UP/DOWN", "ARROWS", "SELECT", "F4" };
    char out[96];
    unsigned i, j;

    rows();
    for (i = 0; i < NROWS; i++) {
        uos_key_hint(out, sizeof(out), row_text[i], 1);
        CHECK_STR(out, forms[i]);
        CHECK(strlen(out) < 80);
        if (i < 5) {
            CHECK(strlen(out) <= TUI_HINT_MAX);
        }
        if (i >= 11) {
            CHECK(strlen(out) <= 79);
        }
        for (j = 0; j < sizeof(old) / sizeof(old[0]); j++) {
            CHECK(strstr(out, old[j]) == NULL);
        }
    }
}

TEST(hint_takes_whole_words_only)
{
    static const char *const same[] = {
        "ENTERED", "CENTER", "SELECTED", "F40", "AF4", "select",
        "BACK", "CTRL-C", "1-9", "Q", "",
    };
    char out[64];
    char small[8];
    unsigned i;

    for (i = 0; i < sizeof(same) / sizeof(same[0]); i++) {
        uos_key_hint(out, sizeof(out), same[i], 1);
        CHECK_STR(out, same[i]);
    }
    uos_key_hint(out, sizeof(out), "ENTER, ENTER", 1);
    CHECK_STR(out, "RETURN, RETURN");
    uos_key_hint(small, sizeof(small), "PRESS F4 NOW", 1);
    CHECK_STR(small, "PRESS S");
    uos_key_hint(small, sizeof(small), "ENTER", 1);
    CHECK_STR(small, "RETURN");
    uos_key_hint(small, 1, "ENTER", 1);
    CHECK_STR(small, "");
    strcpy(out, "x");
    uos_key_hint(out, sizeof(out), NULL, 1);
    CHECK_STR(out, "");
}
