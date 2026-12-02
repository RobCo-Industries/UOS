/* The holotape reader model: tape folders, loose items, the entry list and the reader. */

#include <stdio.h>
#include <string.h>

#include <robco/rimg.h>

#include "holo/holoread.h"
#include "rc_test.h"

/* ---- A sealed text item ---- */

static uint8_t img[HI_FILE_MAX + 64];
static uint32_t img_size;

static void wr32(uint32_t off, uint32_t v)
{
    img[off] = (uint8_t)v;
    img[off + 1] = (uint8_t)(v >> 8);
    img[off + 2] = (uint8_t)(v >> 16);
    img[off + 3] = (uint8_t)(v >> 24);
}

#define H(x)    (RIMG_HDR_OFFSET + (x))

static void build(uint32_t kind, const char *title, const char *text)
{
    uint32_t len = (uint32_t)strlen(text);

    memset(img, 0, sizeof(img));
    wr32(0, RIMG_DATA_STUB);
    memcpy(img + RIMG_HDR_OFFSET, RIMG_MAGIC_ROBCO78, 8);
    img[H(0x08)] = 1;
    img[H(0x0a)] = 64;
    wr32(H(0x0c), RIMG_FLAG_META);
    wr32(H(0x20), 1u << 16);
    wr32(H(0x28), kind);
    memcpy(img + H(0x2c), "TEST", 4);
    memcpy(img + RIMG_META_OFFSET, title, strlen(title));
    wr32(RIMG_DATA_OFFSET, RIMG_DATA_END);
    wr32(RIMG_DATA_OFFSET + 4, len);
    memcpy(img + RIMG_DATA_END, text, len);
    img_size = RIMG_DATA_END + len;
    wr32(H(0x14), img_size);
    wr32(H(0x18), img_size);
    wr32(H(0x1c), rimg_crc(img, img_size));
}

/* ---- Fixtures ---- */

static hf_tape_info_t tapes[6] = {
    { "PROCS", "Operating procedures", 1, HF_LABEL_OK, HI_OK },
    { "STORY", "", 1, HF_LABEL_DAMAGED, HI_OK },
    { "TECHLOG", "", 1, HF_LABEL_NONE, HI_OK },
    { "NOTE.HTP", "A note", 0, HF_LABEL_NONE, HI_OK },
    { "OLD.HTP", "", 0, HF_LABEL_NONE, HI_E_KIND },
    { "LATER.HTP", "", 0, HF_LABEL_NONE, HF_UNCHECKED },
};

static hf_item_info_t items[4] = {
    { "A.HTP", "First", 4, HI_OK },
    { "B.HTP", "", 4, HI_OK },
    { "C.HTP", "", 4, HI_E_CRC },
    { "G.HTP", "", 0, HI_E_KIND },
};

static hf_reader_t rd;
static hf_action_t act;
static char lines[HF_ROWS][HF_LINE_SIZE];

static int ev(hf_event_t e)
{
    return hf_reader_event(&rd, e, &act);
}

static const char *rule78 =
    "------------------------------------------------------------------------------";

static void fits(void)
{
    uint32_t i;

    for (i = 0; i < HF_ROWS; i++) {
        CHECK(strlen(lines[i]) <= HF_LINE_MAX);
    }
}

/* Opens tape `t` (a folder) and lists `n` items. */
static void open_folder(uint32_t t, const hf_item_info_t *it, uint32_t n)
{
    hf_reader_init(&rd, tapes, 6);
    while (rd.sel_tape != t) {
        ev(HF_EV_DOWN);
    }
    ev(HF_EV_ENTER);
    CHECK_EQ(act.kind, HF_ACT_LIST);
    CHECK_EQ(act.tape, t);
    CHECK_EQ(hf_reader_listed(&rd, it, n), HF_OK);
    CHECK_EQ(rd.screen, HF_SCR_ENTRIES);
}

TEST(tape_list_layout)
{
    uint32_t i;

    CHECK_EQ(hf_reader_init(&rd, tapes, 6), HF_OK);
    CHECK_EQ(hf_layout(&rd, lines, HF_ROWS), HF_OK);
    CHECK_STR(lines[0], "UOS HOLOTAPE READER");
    CHECK_STR(lines[1], "Holotapes in SYS$HOLO: 6");
    CHECK_STR(lines[2], rule78);
    CHECK_STR(lines[3], "> PROCS        Operating procedures");
    CHECK_STR(lines[4], "  STORY        STORY  (LABEL DAMAGED)");
    CHECK_STR(lines[5], "  TECHLOG      TECHLOG");
    CHECK_STR(lines[6], "  NOTE.HTP     A note");
    CHECK_STR(lines[7], "  OLD.HTP      DAMAGED: wrong kind of item");
    CHECK_STR(lines[8], "  LATER.HTP    NOT CHECKED: select it to try again");
    for (i = 9; i < 28; i++) {
        CHECK_STR(lines[i], "");
    }
    CHECK_STR(lines[28], rule78);
    CHECK_STR(lines[29], "UP/DOWN move   ENTER open tape   BACK leave reader");
    CHECK_EQ(hf_layout(&rd, lines, HF_ROWS - 1), HF_E_BUF);
    fits();
}

TEST(tape_list_long_names_fit)
{
    static hf_tape_info_t one[2];

    memset(one, 0, sizeof(one));
    strcpy(one[0].file, "ABCDEFGH.HTP");
    memset(one[0].title, 'W', HI_TITLE_MAX);
    strcpy(one[1].file, "ABCDEFGH");
    one[1].folder = 1;
    one[1].label = HF_LABEL_DAMAGED;
    hf_reader_init(&rd, one, 2);
    hf_layout(&rd, lines, HF_ROWS);
    CHECK_EQ(strlen(lines[3]), HF_LINE_MAX);
    CHECK_EQ(memcmp(lines[3], "> ABCDEFGH.HTP W", 16), 0);
    CHECK_STR(lines[4], "  ABCDEFGH     ABCDEFGH  (LABEL DAMAGED)");
    one[0].err = HI_E_TITLE;
    hf_layout(&rd, lines, HF_ROWS);
    CHECK_STR(lines[3], "> ABCDEFGH.HTP DAMAGED: item title is not plain text");
}

TEST(moves_wrap_and_damaged_refused)
{
    hf_reader_init(&rd, tapes, 6);
    CHECK_EQ(ev(HF_EV_UP), HF_OK);
    CHECK_EQ(act.kind, HF_ACT_NONE);
    CHECK_EQ(rd.sel_tape, 5);
    ev(HF_EV_DOWN);
    CHECK_EQ(rd.sel_tape, 0);
    /* OLD.HTP is damaged: nothing opens. */
    ev(HF_EV_DOWN);
    ev(HF_EV_DOWN);
    ev(HF_EV_DOWN);
    ev(HF_EV_DOWN);
    ev(HF_EV_ENTER);
    CHECK_EQ(act.kind, HF_ACT_REFUSED);
    CHECK_EQ(act.tape, 4);
    CHECK_EQ(rd.screen, HF_SCR_TAPES);
    /* LATER.HTP was not checked: ENTER loads it. */
    ev(HF_EV_DOWN);
    ev(HF_EV_ENTER);
    CHECK_EQ(act.kind, HF_ACT_LOAD);
    CHECK_EQ(act.tape, 5);
    CHECK_EQ(act.item, HF_NO_ITEM);
    ev(HF_EV_BACK);
    CHECK_EQ(act.kind, HF_ACT_EXIT);
    CHECK_EQ(hf_reader_event(&rd, (hf_event_t)9, &act), HF_E_ARG);
}

TEST(a_damaged_label_still_opens)
{
    open_folder(1, items, 2);
    hf_layout(&rd, lines, HF_ROWS);
    CHECK_STR(lines[1], "Tape: STORY");
}

TEST(entry_list_layout)
{
    open_folder(0, items, 4);
    CHECK_EQ(hf_layout(&rd, lines, HF_ROWS), HF_OK);
    CHECK_STR(lines[0], "UOS HOLOTAPE READER");
    CHECK_STR(lines[1], "Tape: Operating procedures");
    CHECK_STR(lines[3], "> 01  First");
    CHECK_STR(lines[4], "  02  B.HTP");
    CHECK_STR(lines[5], "  03  DAMAGED: item is damaged");
    CHECK_STR(lines[6], "  04  NOT FOR THIS TERMINAL");
    CHECK_STR(lines[7], "");
    CHECK_STR(lines[29], "UP/DOWN move   ENTER read entry   BACK tape list");
    fits();
    /* A damaged item and another kind open nothing. */
    ev(HF_EV_DOWN);
    ev(HF_EV_DOWN);
    ev(HF_EV_ENTER);
    CHECK_EQ(act.kind, HF_ACT_REFUSED);
    CHECK_EQ(act.item, 2);
    ev(HF_EV_DOWN);
    ev(HF_EV_ENTER);
    CHECK_EQ(act.kind, HF_ACT_FOREIGN);
    CHECK_EQ(act.item, 3);
    CHECK_EQ(rd.screen, HF_SCR_ENTRIES);
}

TEST(open_read_back)
{
    open_folder(0, items, 4);
    ev(HF_EV_DOWN);
    ev(HF_EV_ENTER);
    CHECK_EQ(act.kind, HF_ACT_LOAD);
    CHECK_EQ(act.tape, 0);
    CHECK_EQ(act.item, 1);
    build(RIMG_HOLO_TEXT, "", "bcdefghijk");
    CHECK_EQ(hf_reader_loaded(&rd, img, img_size, &act), HI_OK);
    CHECK_EQ(act.kind, HF_ACT_SHOW);
    /* An empty title shows the file name. */
    CHECK_STR(act.title, "B.HTP");
    CHECK_EQ(act.len, 10);
    CHECK_MEM(act.text, "bcdefghijk", 10);
    CHECK_EQ(rd.screen, HF_SCR_READING);
    CHECK_EQ(hf_layout(&rd, lines, HF_ROWS), HF_E_STATE);
    /* Only BACK leaves the reader. */
    ev(HF_EV_DOWN);
    ev(HF_EV_ENTER);
    CHECK_EQ(act.kind, HF_ACT_NONE);
    CHECK_EQ(rd.screen, HF_SCR_READING);
    ev(HF_EV_BACK);
    CHECK_EQ(act.kind, HF_ACT_CLOSE);
    CHECK_EQ(rd.screen, HF_SCR_ENTRIES);
    CHECK_EQ(rd.sel_entry, 1);
    ev(HF_EV_BACK);
    CHECK_EQ(act.kind, HF_ACT_UNLIST);
    CHECK_EQ(act.tape, 0);
    CHECK_EQ(rd.screen, HF_SCR_TAPES);
    CHECK_EQ(rd.sel_tape, 0);
}

/* An item the listing could not read is not damaged: ENTER reads it again. */
TEST(an_unchecked_item_loads)
{
    static hf_item_info_t one[1] = { { "LATER.HTP", "", 4, HF_UNCHECKED } };

    open_folder(0, one, 1);
    hf_layout(&rd, lines, HF_ROWS);
    CHECK_STR(lines[3], "> 01  NOT CHECKED: select it to try again");
    ev(HF_EV_ENTER);
    CHECK_EQ(act.kind, HF_ACT_LOAD);
    CHECK_EQ(act.item, 0);
}

TEST(a_titled_item_shows_its_title)
{
    open_folder(0, items, 4);
    ev(HF_EV_ENTER);
    build(RIMG_HOLO_TEXT, "Day one", "x");
    CHECK_EQ(hf_reader_loaded(&rd, img, img_size, &act), HI_OK);
    CHECK_STR(act.title, "Day one");
}

TEST(a_load_failure_stays)
{
    open_folder(0, items, 4);
    ev(HF_EV_ENTER);
    build(RIMG_HOLO_TEXT, "T", "abc");
    img[img_size - 1] ^= 1;
    CHECK_EQ(hf_reader_loaded(&rd, img, img_size, &act), HI_E_CRC);
    CHECK_EQ(act.kind, HF_ACT_NONE);
    CHECK_EQ(rd.screen, HF_SCR_ENTRIES);
    build(RIMG_HOLO_LABEL, "T", "abc");
    CHECK_EQ(hf_reader_loaded(&rd, img, img_size, &act), HI_E_KIND);
    CHECK_EQ(hf_reader_loaded(NULL, img, img_size, &act), HF_LOADED_STATE);
}

TEST(enter_on_a_loose_item_reads_at_once)
{
    hf_reader_init(&rd, tapes, 6);
    ev(HF_EV_UP);
    ev(HF_EV_UP);
    ev(HF_EV_UP);
    CHECK_EQ(rd.sel_tape, 3);
    ev(HF_EV_ENTER);
    CHECK_EQ(act.kind, HF_ACT_LOAD);
    CHECK_EQ(act.item, HF_NO_ITEM);
    build(RIMG_HOLO_TEXT, "", "note");
    CHECK_EQ(hf_reader_loaded(&rd, img, img_size, &act), HI_OK);
    CHECK_EQ(act.kind, HF_ACT_SHOW);
    CHECK_STR(act.title, "NOTE.HTP");
    CHECK_EQ(rd.screen, HF_SCR_READING);
    ev(HF_EV_BACK);
    CHECK_EQ(act.kind, HF_ACT_CLOSE);
    CHECK_EQ(rd.screen, HF_SCR_TAPES);
    CHECK_EQ(rd.sel_tape, 3);
}

TEST(a_tape_with_no_text)
{
    open_folder(2, NULL, 0);
    hf_layout(&rd, lines, HF_ROWS);
    CHECK_STR(lines[1], "Tape: TECHLOG");
    CHECK_STR(lines[3], "  This tape holds no text.");
    CHECK_STR(lines[4], "");
    ev(HF_EV_DOWN);
    ev(HF_EV_ENTER);
    CHECK_EQ(act.kind, HF_ACT_NONE);
    ev(HF_EV_BACK);
    CHECK_EQ(act.kind, HF_ACT_UNLIST);
}

TEST(empty_tape_list)
{
    CHECK_EQ(hf_reader_init(&rd, NULL, 0), HF_OK);
    ev(HF_EV_DOWN);
    ev(HF_EV_ENTER);
    CHECK_EQ(act.kind, HF_ACT_NONE);
    CHECK_EQ(hf_reader_listed(&rd, items, 1), HF_E_STATE);
    hf_layout(&rd, lines, HF_ROWS);
    CHECK_STR(lines[1], "Holotapes in SYS$HOLO: 0");
    CHECK_STR(lines[3], "  No holotapes found in SYS$HOLO.");
    CHECK_EQ(hf_reader_init(&rd, NULL, 1), HF_E_ARG);
    CHECK_EQ(hf_reader_init(&rd, tapes, HF_TAPES_MAX + 1), HF_E_ARG);
    CHECK_EQ(hf_reader_listed(NULL, items, 1), HF_E_ARG);
}

TEST(scrolls_32_items)
{
    static hf_item_info_t many[HI_ITEMS_MAX];
    uint32_t i;

    for (i = 0; i < HI_ITEMS_MAX; i++) {
        snprintf(many[i].file, sizeof(many[i].file), "E%u.HTP", (unsigned)(i + 1));
        snprintf(many[i].title, sizeof(many[i].title), "Entry %u", (unsigned)(i + 1));
        many[i].kind = 4;
    }
    open_folder(0, many, HI_ITEMS_MAX);
    CHECK_EQ(hf_reader_listed(&rd, many, HI_ITEMS_MAX + 1), HF_E_STATE);
    ev(HF_EV_UP);
    CHECK_EQ(rd.sel_entry, 31);
    CHECK_EQ(rd.top_entry, 7);
    hf_layout(&rd, lines, HF_ROWS);
    CHECK_STR(lines[3], "  08  Entry 8");
    CHECK_STR(lines[27], "> 32  Entry 32");
    ev(HF_EV_DOWN);
    CHECK_EQ(rd.top_entry, 0);
    hf_layout(&rd, lines, HF_ROWS);
    CHECK_STR(lines[3], "> 01  Entry 1");
    CHECK_STR(lines[27], "  25  Entry 25");
    for (i = 0; i < 25; i++) {
        ev(HF_EV_DOWN);
    }
    CHECK_EQ(rd.sel_entry, 25);
    CHECK_EQ(rd.top_entry, 1);
}

TEST(listed_refuses_too_many)
{
    static hf_item_info_t many[HI_ITEMS_MAX + 1];

    hf_reader_init(&rd, tapes, 6);
    ev(HF_EV_ENTER);
    CHECK_EQ(hf_reader_listed(&rd, many, HI_ITEMS_MAX + 1), HF_E_ARG);
    CHECK_EQ(rd.screen, HF_SCR_TAPES);
}

TEST(body_bytes_are_not_errors)
{
    CHECK_EQ(hf_display_char('a'), 'a');
    CHECK_EQ(hf_display_char(' '), ' ');
    CHECK_EQ(hf_display_char('~'), '~');
    CHECK_EQ(hf_display_char('\t'), '\t');
    CHECK_EQ(hf_display_char('\r'), '\r');
    CHECK_EQ(hf_display_char('\n'), '\n');
    CHECK_EQ(hf_display_char(0), '.');
    CHECK_EQ(hf_display_char(0x1b), '.');
    CHECK_EQ(hf_display_char(0x7f), '.');
    CHECK_EQ(hf_display_char(0xff), '.');
}

TEST(err_names)
{
    int i;

    for (i = 0; i <= HF_UNCHECKED; i++) {
        CHECK(strcmp(hf_err_name(i), "unknown") != 0);
    }
    CHECK_STR(hf_err_name(HI_OK), "ok");
    CHECK_STR(hf_err_name(HI_E_CRC), "crc");
    CHECK_STR(hf_err_name(HI_E_SHORT), "short");
    CHECK_STR(hf_err_name(HF_UNCHECKED), "unchecked");
    CHECK_STR(hf_err_name(-1), "unknown");
    CHECK_STR(hf_err_name(HF_UNCHECKED + 1), "unknown");
}

/* A typed tape name is used whole or refused, never cut to fit. */
TEST(tape_name_rule)
{
    char out[HF_FILE_MAX + 1];

    CHECK_EQ(hf_tape_name("procs", out), 0);
    CHECK_STR(out, "PROCS");
    CHECK_EQ(hf_tape_name("Procs.htp", out), 0);
    CHECK_STR(out, "PROCS.HTP");
    CHECK_EQ(hf_tape_name("ABCDEFGH", out), 0);
    CHECK_STR(out, "ABCDEFGH");
    CHECK_EQ(hf_tape_name("ABCDEFGH.HTP", out), 0);
    CHECK_STR(out, "ABCDEFGH.HTP");
    CHECK_EQ(hf_tape_name("A$_-9", out), 0);
    CHECK_STR(out, "A$_-9");
    CHECK_EQ(hf_tape_name("ABCDEFGHI", out), -1);
    CHECK_STR(out, "");
    CHECK_EQ(hf_tape_name("ABCDEFGH.HTPX", out), -1);
    CHECK_STR(out, "");
    CHECK_EQ(hf_tape_name("ABCDEFGH.HT", out), -1);
    CHECK_EQ(hf_tape_name("STORY.TXT", out), -1);
    CHECK_EQ(hf_tape_name("STORY.", out), -1);
    CHECK_EQ(hf_tape_name(".HTP", out), -1);
    CHECK_EQ(hf_tape_name("", out), -1);
    CHECK_EQ(hf_tape_name(NULL, out), -1);
    CHECK_EQ(hf_tape_name("A B", out), -1);
    CHECK_EQ(hf_tape_name("A*", out), -1);
    CHECK_EQ(hf_tape_name("A/B", out), -1);
    CHECK_EQ(hf_tape_name("A.B.HTP", out), -1);
    CHECK_EQ(hf_tape_name("X", NULL), -1);
}

/* The folder of a stem comes first, then the loose item; with or without .HTP. */
TEST(tape_find)
{
    static hf_tape_info_t both[3] = {
        { "STORY", "", 1, HF_LABEL_OK, HI_OK },
        { "STORY.HTP", "", 0, HF_LABEL_NONE, HI_OK },
        { "NOTE.HTP", "", 0, HF_LABEL_NONE, HI_OK },
    };

    CHECK_EQ(hf_tape_find(both, 3, "STORY"), 0);
    CHECK_EQ(hf_tape_find(both, 3, "STORY.HTP"), 0);
    CHECK_EQ(hf_tape_find(both + 1, 2, "STORY"), 0);
    CHECK_EQ(hf_tape_find(both, 3, "NOTE"), 2);
    CHECK_EQ(hf_tape_find(both, 3, "NOTE.HTP"), 2);
    CHECK_EQ(hf_tape_find(both, 3, "PROCS"), -1);
    CHECK_EQ(hf_tape_find(both, 3, "STOR"), -1);
    CHECK_EQ(hf_tape_find(NULL, 0, "STORY"), -1);
    CHECK_EQ(hf_tape_find(both, 3, NULL), -1);
}
