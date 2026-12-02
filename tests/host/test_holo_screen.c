#include <string.h>

#include <robco/input.h>
#include <robco/rimg.h>

#include "holoscan.h"
#include "vfs.h"
#include "vfsrules.h"

#include "rc_test.h"

TEST(held_keys)
{
    hf_event_t e = HF_EV_BACK;

    /* Movement repeats. */
    CHECK_EQ(hs_key(INPUT_KEY_UP, INPUT_PRESS, &e), 1);
    CHECK_EQ(e, HF_EV_UP);
    CHECK_EQ(hs_key(INPUT_KEY_DOWN, INPUT_REPEAT, &e), 1);
    CHECK_EQ(e, HF_EV_DOWN);
    CHECK_EQ(hs_key(INPUT_KEY_UP, INPUT_REPEAT, &e), 1);
    CHECK_EQ(e, HF_EV_UP);
    /* Enter and back take the press only. */
    CHECK_EQ(hs_key(INPUT_KEY_SELECT, INPUT_PRESS, &e), 1);
    CHECK_EQ(e, HF_EV_ENTER);
    CHECK_EQ(hs_key(INPUT_KEY_RIGHT, INPUT_PRESS, &e), 1);
    CHECK_EQ(e, HF_EV_ENTER);
    CHECK_EQ(hs_key(INPUT_KEY_BACK, INPUT_PRESS, &e), 1);
    CHECK_EQ(e, HF_EV_BACK);
    CHECK_EQ(hs_key(INPUT_KEY_LEFT, INPUT_PRESS, &e), 1);
    CHECK_EQ(e, HF_EV_BACK);
    CHECK_EQ(hs_key(INPUT_KEY_SELECT, INPUT_REPEAT, &e), 0);
    CHECK_EQ(hs_key(INPUT_KEY_RIGHT, INPUT_REPEAT, &e), 0);
    CHECK_EQ(hs_key(INPUT_KEY_BACK, INPUT_REPEAT, &e), 0);
    CHECK_EQ(hs_key(INPUT_KEY_LEFT, INPUT_REPEAT, &e), 0);
    /* Releases and other keys do nothing. */
    CHECK_EQ(hs_key(INPUT_KEY_UP, INPUT_RELEASE, &e), 0);
    CHECK_EQ(hs_key(INPUT_KEY_F1, INPUT_PRESS, &e), 0);
}

TEST(scan_results)
{
    CHECK_EQ(hs_scan_result(VFS_OK, 3), HS_SCAN_LIST);
    CHECK_EQ(hs_scan_result(VFS_OK, 0), HS_SCAN_EMPTY);
    CHECK_EQ(hs_scan_result(VFS_E_NOFILES, 0), HS_SCAN_EMPTY);
    CHECK_EQ(hs_scan_result(VFS_E_NOTFOUND, 0), HS_SCAN_EMPTY);
    CHECK_EQ(hs_scan_result(VFS_E_NOCARD, 0), HS_SCAN_NOCARD);
    CHECK_EQ(hs_scan_result(VFS_E_NOTREE, 0), HS_SCAN_NOFOLDER);
    CHECK_EQ(hs_scan_result(VFS_E_DIRNF, 0), HS_SCAN_NOFOLDER);
    CHECK_EQ(hs_scan_result(VFS_E_READ, 0), HS_SCAN_ERROR);
    CHECK_STR(hs_scan_name(HS_SCAN_NOFOLDER), "nofolder");
    CHECK_STR(hs_scan_name(HS_SCAN_NUM), "unknown");
}

TEST(load_results)
{
    CHECK_EQ(hs_load_result(VFS_OK, HI_OK), HS_LOAD_OK);
    CHECK_EQ(hs_load_result(VFS_OK, HI_E_CRC), HS_LOAD_DAMAGED);
    CHECK_EQ(hs_load_result(VFS_E_NOMEM, HI_OK), HS_LOAD_NOMEM);
    CHECK_EQ(hs_load_result(VFS_E_NOCARD, HI_OK), HS_LOAD_NOCARD);
    CHECK_EQ(hs_load_result(VFS_E_NOTREE, HI_OK), HS_LOAD_NOCARD);
    CHECK_EQ(hs_load_result(VFS_E_NOTFOUND, HI_OK), HS_LOAD_GONE);
    CHECK_EQ(hs_load_result(VFS_E_TOOBIG, HI_OK), HS_LOAD_DAMAGED);
    CHECK_EQ(hs_load_result(VFS_E_READ, HI_OK), HS_LOAD_RETRY);
    CHECK_EQ(hs_load_result(VFS_E_BUSY, HI_OK), HS_LOAD_RETRY);
    CHECK_EQ(hs_read_err(VFS_E_TOOBIG), HI_E_TOOBIG);
    /* Only the size says something about the item: every other read error
     * leaves it unchecked, never damaged. */
    CHECK_EQ(hs_read_err(VFS_E_NOMEM), HF_UNCHECKED);
    CHECK_EQ(hs_read_err(VFS_E_READ), HF_UNCHECKED);
    CHECK_EQ(hs_read_err(VFS_E_BUSY), HF_UNCHECKED);
    CHECK_EQ(hs_read_err(VFS_E_NOCARD), HF_UNCHECKED);
    CHECK_EQ(hs_read_err(VFS_E_NOTFOUND), HF_UNCHECKED);
    CHECK_EQ(hs_read_err(VFS_E_NOPRIV), HF_UNCHECKED);
    CHECK_STR(hs_load_name(HS_LOAD_RETRY), "retry");
    CHECK(strlen(hs_load_text(HS_LOAD_RETRY)) <= 72);
    CHECK_STR(hs_load_name(HS_LOAD_NOMEM), "nomem");
    CHECK_STR(hs_load_text(HS_LOAD_OK), "");
    CHECK_STR(hs_load_text(HS_LOAD_NOMEM), "NOT ENOUGH MEMORY TO LOAD THIS HOLOTAPE.");
    CHECK(strlen(hs_load_text(HS_LOAD_NOCARD)) <= 72);
}

static char lines[HF_ROWS][HF_LINE_SIZE];

static void layout(hf_reader_t *r, const hf_tape_info_t *t, uint32_t n)
{
    CHECK_EQ(hf_reader_init(r, t, n), HF_OK);
    CHECK_EQ(hf_layout(r, lines, HF_ROWS), HF_OK);
}

TEST(apply_notices)
{
    hf_reader_t r;
    hf_tape_info_t t[2];

    memset(t, 0, sizeof(t));
    strcpy(t[0].file, "A.HTP");
    strcpy(t[0].title, "First");
    strcpy(t[1].file, "B.HTP");
    t[1].err = HI_E_CRC;
    layout(&r, t, 0);
    hs_apply(lines, 1, HS_SCAN_NOCARD, 0, 0, "");
    CHECK_STR(lines[3], "  No card. Insert a UOS card to read holotapes.");
    layout(&r, t, 0);
    hs_apply(lines, 1, HS_SCAN_NOFOLDER, 0, 0, NULL);
    CHECK_STR(lines[3], "  This card has no holotape folder, SYS$HOLO.");
    layout(&r, t, 0);
    hs_apply(lines, 1, HS_SCAN_EMPTY, 0, 0, NULL);
    CHECK_STR(lines[3], "  No holotapes found in SYS$HOLO.");
    /* More tapes than the list holds. */
    layout(&r, t, 2);
    hs_apply(lines, 1, HS_SCAN_LIST, 32, 40, NULL);
    CHECK_STR(lines[1], "Holotapes in SYS$HOLO: 40, first 32 shown");
    CHECK(strncmp(lines[3], "> A.HTP", 7) == 0);
    CHECK(strstr(lines[4], "DAMAGED: ") != NULL);
    /* A message replaces the bottom rule; no message keeps it. */
    CHECK_EQ(lines[28][0], '-');
    layout(&r, t, 2);
    hs_apply(lines, 1, HS_SCAN_LIST, 2, 2, "NOT ENOUGH MEMORY TO LOAD THIS HOLOTAPE.");
    CHECK_STR(lines[28], "** NOT ENOUGH MEMORY TO LOAD THIS HOLOTAPE.");
    CHECK_STR(lines[1], "Holotapes in SYS$HOLO: 2");
}

TEST(loading_text)
{
    char b[HF_LINE_SIZE];

    hs_loading_text("TECHLOG.HTP", b, sizeof(b));
    CHECK_STR(b, "LOADING TECHLOG.HTP ...");
    hs_loading_text(NULL, b, sizeof(b));
    CHECK_STR(b, "LOADING  ...");
    /* The longest path into a tape folder. */
    hs_loading_text("ABCDEFGH/ABCDEFGH.HTP", b, sizeof(b));
    CHECK_STR(b, "LOADING ABCDEFGH/ABCDEFGH.HTP ...");
}

static vfs_entry_t ent(const char *name, const char *type, int is_dir)
{
    vfs_entry_t e;

    memset(&e, 0, sizeof(e));
    strcpy(e.name, name);
    strcpy(e.type, type);
    e.is_dir = (uint8_t)is_dir;
    return e;
}

TEST(tapes_of_the_listing)
{
    hf_tape_info_t t;
    vfs_entry_t e;

    e = ent("PROCS", "DIR", 1);
    CHECK_EQ(hs_tape_of(&e, &t), 1);
    CHECK_STR(t.file, "PROCS");
    CHECK_EQ(t.folder, 1);
    CHECK_EQ(t.err, HF_UNCHECKED);
    e = ent("ABCDEFGH", "DIR", 1);
    CHECK_EQ(hs_tape_of(&e, &t), 1);
    CHECK_STR(t.file, "ABCDEFGH");
    e = ent("NOTE", "HTP", 0);
    CHECK_EQ(hs_tape_of(&e, &t), 1);
    CHECK_STR(t.file, "NOTE.HTP");
    CHECK_EQ(t.folder, 0);
    CHECK_STR(t.title, "");
    /* A folder of a bad name, a file of another type. */
    e = ent("A$B", "DIR", 1);
    CHECK_EQ(hs_tape_of(&e, &t), 0);
    e = ent("README", "TXT", 0);
    CHECK_EQ(hs_tape_of(&e, &t), 0);
    e = ent("NOTE", "", 0);
    CHECK_EQ(hs_tape_of(&e, &t), 0);
}

/* The listing's order: name, then type, so a folder comes before a loose item of its name. */
TEST(tape_order)
{
    vfs_entry_t list[4];
    vfs_entry_t e;
    size_t n = 0;

    e = ent("STORY", "HTP", 0);
    vfs_list_insert(list, &n, 4, &e);
    e = ent("STORY", "DIR", 1);
    vfs_list_insert(list, &n, 4, &e);
    e = ent("A", "HTP", 0);
    vfs_list_insert(list, &n, 4, &e);
    e = ent("PROCS", "DIR", 1);
    vfs_list_insert(list, &n, 4, &e);
    CHECK_EQ(n, 4);
    CHECK_STR(list[0].name, "A");
    CHECK_STR(list[1].name, "PROCS");
    CHECK_STR(list[2].type, "DIR");
    CHECK_STR(list[3].type, "HTP");
}

TEST(folder_labels)
{
    hf_tape_info_t t;
    hi_label_t l;

    memset(&l, 0, sizeof(l));
    strcpy(l.title, "Procedures");
    memset(&t, 0, sizeof(t));
    strcpy(t.file, "PROCS");
    t.folder = 1;
    hs_folder_label(&t, VFS_OK, HI_OK, &l);
    CHECK_EQ(t.label, HF_LABEL_OK);
    CHECK_EQ(t.err, HI_OK);
    CHECK_STR(t.title, "Procedures");
    CHECK_STR(hs_label_name(&t), "ok");
    l.damaged = 1;
    hs_folder_label(&t, VFS_OK, HI_OK, &l);
    CHECK_EQ(t.label, HF_LABEL_DAMAGED);
    CHECK_STR(t.title, "");
    CHECK_STR(hs_label_name(&t), "damaged");
    hs_folder_label(&t, VFS_OK, HI_E_CRC, NULL);
    CHECK_EQ(t.label, HF_LABEL_DAMAGED);
    hs_folder_label(&t, VFS_E_TOOBIG, HI_OK, NULL);
    CHECK_EQ(t.label, HF_LABEL_DAMAGED);
    hs_folder_label(&t, VFS_E_NOTFOUND, HI_OK, NULL);
    CHECK_EQ(t.label, HF_LABEL_NONE);
    CHECK_EQ(t.err, HI_OK);
    CHECK_STR(hs_label_name(&t), "none");
    hs_folder_label(&t, VFS_E_READ, HI_OK, NULL);
    CHECK_EQ(t.err, HF_UNCHECKED);
    CHECK_STR(hs_label_name(&t), "unchecked");
}

/* A sealed data item, enough for hi_text_open() and the header kind. */
static uint8_t file[RIMG_DATA_END + 32];

static void wr32(uint32_t off, uint32_t v)
{
    file[off] = (uint8_t)v;
    file[off + 1] = (uint8_t)(v >> 8);
    file[off + 2] = (uint8_t)(v >> 16);
    file[off + 3] = (uint8_t)(v >> 24);
}

static size_t item_of(uint32_t kind, const char *title, const char *body)
{
    uint32_t blen = (uint32_t)strlen(body);
    size_t size = RIMG_DATA_END + blen;

    memset(file, 0, sizeof(file));
    wr32(0, RIMG_DATA_STUB);
    memcpy(file + RIMG_HDR_OFFSET, RIMG_MAGIC_ROBCO78, 8);
    file[RIMG_HDR_OFFSET + 0x08] = 1;
    file[RIMG_HDR_OFFSET + 0x0a] = 64;
    wr32(RIMG_HDR_OFFSET + 0x0c, RIMG_FLAG_META);
    wr32(RIMG_HDR_OFFSET + 0x14, (uint32_t)size);
    wr32(RIMG_HDR_OFFSET + 0x18, (uint32_t)size);
    wr32(RIMG_HDR_OFFSET + 0x20, 1u << 16);
    wr32(RIMG_HDR_OFFSET + 0x28, kind);
    memcpy(file + RIMG_META_OFFSET, title, strlen(title));
    wr32(RIMG_DATA_OFFSET, RIMG_DATA_END);
    wr32(RIMG_DATA_OFFSET + 4, blen);
    memcpy(file + RIMG_DATA_END, body, blen);
    wr32(RIMG_HDR_OFFSET + 0x1c, rimg_crc(file, (uint32_t)size));
    return size;
}

static size_t item(uint32_t kind, const char *title)
{
    return item_of(kind, title, "text");
}

TEST(label_file_of_another_kind)
{
    hf_tape_info_t t;
    hf_item_info_t it;
    hi_label_t l;
    size_t n;
    int rc;

    /* A valid TAPE.HTP of kind 4 is a text item: the tape has no label. */
    memset(&t, 0, sizeof(t));
    strcpy(t.file, "JOURNAL");
    t.folder = 1;
    n = item(RIMG_HOLO_TEXT, "Day one");
    rc = hi_label_open(file, n, &l);
    CHECK_EQ(rc, HI_E_KIND);
    hs_folder_label(&t, VFS_OK, rc, NULL);
    CHECK_EQ(t.label, HF_LABEL_NONE);
    CHECK_EQ(t.err, HI_OK);
    CHECK_STR(t.title, "");
    CHECK_STR(hs_label_name(&t), "none");
    /* The entry list shows the same file as a text item. */
    hs_item_of(&it, "TAPE.HTP", VFS_OK, file, n);
    CHECK_EQ(it.kind, RIMG_HOLO_TEXT);
    CHECK_EQ(it.err, HI_OK);
    /* Damage found before the kind is known still damages the label. */
    file[RIMG_HDR_OFFSET] ^= 1;
    rc = hs_label_open(file, n, &l);
    CHECK_EQ(rc, HI_E_MAGIC);
    hs_folder_label(&t, VFS_OK, rc, NULL);
    CHECK_EQ(t.label, HF_LABEL_DAMAGED);
    /* So does a kind 5 file that fails hi_label_open(). */
    n = item(RIMG_HOLO_LABEL, "Tape");
    file[n - 1] ^= 1;
    rc = hs_label_open(file, n, &l);
    CHECK_EQ(rc, HI_E_CRC);
    hs_folder_label(&t, VFS_OK, rc, NULL);
    CHECK_EQ(t.label, HF_LABEL_DAMAGED);
}

TEST(items_of_a_kind_the_terminal_cannot_open)
{
    static const uint32_t kinds[] = { 9, 0, 3 };
    hf_tape_info_t t;
    hf_item_info_t it;
    hi_label_t l;
    uint32_t i;
    size_t n;

    for (i = 0; i < 3; i++) {
        n = item(kinds[i], "Later");
        hs_item_of(&it, "LATER.HTP", VFS_OK, file, n);
        CHECK_EQ(it.kind, kinds[i]);
        CHECK_EQ(it.err, HI_E_KIND);
    }
    /* A TAPE.HTP of kind 9 is no label and lists as an item of another kind. */
    n = item(9, "Later");
    memset(&t, 0, sizeof(t));
    strcpy(t.file, "JOURNAL");
    t.folder = 1;
    hs_folder_label(&t, VFS_OK, hs_label_open(file, n, &l), NULL);
    CHECK_EQ(t.label, HF_LABEL_NONE);
    hs_item_of(&it, "TAPE.HTP", VFS_OK, file, n);
    CHECK_EQ(it.kind, 9);
    CHECK_EQ(it.err, HI_E_KIND);
    n = item(RIMG_HOLO_GAME, "Prog");
    hs_folder_label(&t, VFS_OK, hs_label_open(file, n, &l), NULL);
    CHECK_EQ(t.label, HF_LABEL_NONE);
    n = item(RIMG_HOLO_LABEL, "Tape");
    CHECK_EQ(hs_label_open(file, n, &l), HI_OK);
}

TEST(an_open_reads_the_label_again)
{
    hf_reader_t r;
    hf_tape_info_t t[1];
    hf_item_info_t items[1];
    hf_action_t a;
    hs_list_label_t ll;
    size_t n;

    /* The scan could not read TAPE.HTP: the folder name is the title. */
    memset(t, 0, sizeof(t));
    strcpy(t[0].file, "PROCS");
    t[0].folder = 1;
    hs_folder_label(&t[0], VFS_E_READ, HI_OK, NULL);
    layout(&r, t, 1);
    CHECK_EQ(hf_reader_event(&r, HF_EV_ENTER, &a), HF_OK);
    CHECK_EQ(a.kind, HF_ACT_LIST);
    /* The open reads it well: the label gives the title and the state. */
    hs_list_label_init(&ll);
    n = item(RIMG_HOLO_TEXT, "Day one");
    CHECK_EQ(hs_list_label_read(&ll, "A.HTP", VFS_OK, file, n), 0);
    hs_item_of(&items[0], "A.HTP", VFS_OK, file, n);
    n = item_of(RIMG_HOLO_LABEL, "Procedures", "version = 1\n");
    CHECK_EQ(hs_list_label_read(&ll, "TAPE.HTP", VFS_OK, file, n), 1);
    hs_list_label_apply(&ll, &t[0]);
    CHECK_STR(hs_label_name(&t[0]), "ok");
    CHECK_EQ(t[0].err, HI_OK);
    CHECK_EQ(hf_reader_listed(&r, items, 1), HF_OK);
    CHECK_EQ(hf_layout(&r, lines, HF_ROWS), HF_OK);
    CHECK_STR(lines[1], "Tape: Procedures");
    CHECK_EQ(hf_reader_event(&r, HF_EV_BACK, &a), HF_OK);
    CHECK_EQ(hf_layout(&r, lines, HF_ROWS), HF_OK);
    CHECK_STR(lines[3], "> PROCS        Procedures");
    /* The other way round: a label gone at the open is no label. */
    hs_list_label_init(&ll);
    hs_list_label_apply(&ll, &t[0]);
    CHECK_STR(hs_label_name(&t[0]), "none");
    CHECK_STR(t[0].title, "");
    /* A label damaged at the open is damaged. */
    hs_list_label_init(&ll);
    file[n - 1] ^= 1;
    CHECK_EQ(hs_list_label_read(&ll, "tape.htp", VFS_OK, file, n), 0);
    hs_list_label_apply(&ll, &t[0]);
    CHECK_STR(hs_label_name(&t[0]), "damaged");
    /* A read that fails at the open leaves it unchecked. */
    hs_list_label_init(&ll);
    CHECK_EQ(hs_list_label_read(&ll, "TAPE.HTP", VFS_E_READ, NULL, 0), 0);
    hs_list_label_apply(&ll, &t[0]);
    CHECK_STR(hs_label_name(&t[0]), "unchecked");
}

TEST(items_of_the_listing)
{
    hf_item_info_t it;
    size_t n;

    n = item(RIMG_HOLO_TEXT, "Day one");
    hs_item_of(&it, "A.HTP", VFS_OK, file, n);
    CHECK_STR(it.file, "A.HTP");
    CHECK_STR(it.title, "Day one");
    CHECK_EQ(it.kind, 4);
    CHECK_EQ(it.err, HI_OK);
    /* Another kind keeps its header kind. */
    n = item(RIMG_HOLO_AUDIO, "Song");
    hs_item_of(&it, "SONG.HTP", VFS_OK, file, n);
    CHECK_EQ(it.kind, RIMG_HOLO_AUDIO);
    CHECK_EQ(it.err, HI_E_KIND);
    n = item(RIMG_HOLO_LABEL, "Tape");
    hs_item_of(&it, "TAPE.HTP", VFS_OK, file, n);
    CHECK_EQ(it.kind, RIMG_HOLO_LABEL);
    /* A damaged file keeps the kind its header gives. */
    n = item(RIMG_HOLO_TEXT, "Day one");
    file[n - 1] ^= 1;
    hs_item_of(&it, "B.HTP", VFS_OK, file, n);
    CHECK_EQ(it.kind, 4);
    CHECK_EQ(it.err, HI_E_CRC);
    CHECK_STR(it.title, "");
    hs_item_of(&it, "tape.htp", VFS_OK, file, n);
    CHECK_EQ(it.kind, 4);
    /* With no kind known, a damaged TAPE.HTP is the label. */
    file[RIMG_HDR_OFFSET] ^= 1;
    hs_item_of(&it, "tape.htp", VFS_OK, file, n);
    CHECK_EQ(it.kind, RIMG_HOLO_LABEL);
    CHECK_EQ(it.err, HI_E_MAGIC);
    /* A bad magic is damage found before the kind is known. */
    n = item(RIMG_HOLO_TEXT, "Day one");
    file[RIMG_HDR_OFFSET] ^= 1;
    hs_item_of(&it, "M.HTP", VFS_OK, file, n);
    CHECK_EQ(it.kind, 4);
    CHECK_EQ(it.err, HI_E_MAGIC);
    hs_item_of(&it, "C.HTP", VFS_E_TOOBIG, NULL, 0);
    CHECK_EQ(it.kind, 4);
    CHECK_EQ(it.err, HI_E_TOOBIG);
    hs_item_of(&it, "D.HTP", VFS_E_READ, NULL, 0);
    CHECK_EQ(it.err, HF_UNCHECKED);
    /* The longest name fits. */
    hs_item_of(&it, "ABCDEFGH.HTP", VFS_E_READ, NULL, 0);
    CHECK_STR(it.file, "ABCDEFGH.HTP");
}
