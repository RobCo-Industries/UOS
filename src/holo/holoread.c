/* Holotape reader model: the tape list, the entry list and the layout. Pure. */

#include <stddef.h>
#include <stdint.h>

#include <robco/klibc.h>

#include "holoread.h"

#define ROW_HEADER  0u
#define ROW_SUB     1u
#define ROW_RULE1   2u
#define ROW_LIST    3u
#define ROW_RULE2   28u

static const char header_text[] = "UOS HOLOTAPE READER";
static const char footer_tapes[] = "UP/DOWN move   ENTER open tape   BACK leave reader";
static const char footer_entries[] = "UP/DOWN move   ENTER read entry   BACK tape list";
static const char empty_tapes[] = "  No holotapes found in SYS$HOLO.";
static const char empty_items[] = "  This tape holds no text.";

/* Same order as hi_err_t, then HF_UNCHECKED. */
static const char *const err_names[HF_UNCHECKED + 1] = {
    "ok",     "arg", "toobig", "short", "magic",  "version", "size",  "bounds",
    "abi",    "crc", "kind",   "format", "payload", "title",  "unchecked",
};

const char *hf_err_name(int err)
{
    if (err < 0 || err > HF_UNCHECKED) {
        return "unknown";
    }
    return err_names[err];
}

static int printable(uint8_t c)
{
    return c >= 0x20 && c <= 0x7e;
}

char hf_display_char(uint8_t c)
{
    if (printable(c) || c == '\t' || c == '\r' || c == '\n') {
        return (char)c;
    }
    return '.';
}

static char up(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

int hf_tape_name(const char *in, char out[HF_FILE_MAX + 1])
{
    size_t i;
    char c;

    if (out == NULL) {
        return -1;
    }
    out[0] = '\0';
    if (in == NULL) {
        return -1;
    }
    for (i = 0; in[i] != '\0' && in[i] != '.'; i++) {
        c = up(in[i]);
        if (i >= HF_STEM_MAX ||
            !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '$' || c == '_' ||
              c == '-')) {
            out[0] = '\0';
            return -1;
        }
        out[i] = c;
    }
    out[i] = '\0';
    if (i == 0) {
        return -1;
    }
    if (in[i] == '.') {
        if (!(up(in[i + 1]) == 'H' && up(in[i + 2]) == 'T' && up(in[i + 3]) == 'P' &&
              in[i + 4] == '\0')) {
            out[0] = '\0';
            return -1;
        }
        k_memcpy(out + i, ".HTP", 5);
    }
    return 0;
}

/* 1 when `file` is `stem` then `type`, "" or ".HTP". */
static int names(const char *file, const char *stem, size_t n, const char *type)
{
    return k_strncmp(file, stem, n) == 0 && k_strcmp(file + n, type) == 0;
}

int hf_tape_find(const hf_tape_info_t *tapes, uint32_t ntapes, const char *want)
{
    size_t n;
    uint32_t i;
    int pass;

    if (tapes == NULL || want == NULL) {
        return -1;
    }
    for (n = 0; want[n] != '\0' && want[n] != '.'; n++) {
    }
    for (pass = 1; pass >= 0; pass--) {
        for (i = 0; i < ntapes; i++) {
            if (tapes[i].folder == (uint8_t)pass &&
                names(tapes[i].file, want, n, pass ? "" : ".HTP")) {
                return (int)i;
            }
        }
    }
    return -1;
}

int hf_reader_init(hf_reader_t *r, const hf_tape_info_t *tapes, uint32_t ntapes)
{
    if (r == NULL || ntapes > HF_TAPES_MAX || (tapes == NULL && ntapes > 0)) {
        return HF_E_ARG;
    }
    k_memset(r, 0, sizeof(*r));
    r->tapes = tapes;
    r->ntapes = ntapes;
    r->screen = HF_SCR_TAPES;
    r->open_item = HF_NO_ITEM;
    return HF_OK;
}

/* Moves *sel by one with wrap and keeps it inside the window at *top. */
static void move(uint32_t *sel, uint32_t *top, uint32_t n, int down)
{
    if (n == 0) {
        return;
    }
    if (down) {
        *sel = (*sel + 1 >= n) ? 0 : *sel + 1;
    } else {
        *sel = (*sel == 0) ? n - 1 : *sel - 1;
    }
    if (*sel < *top) {
        *top = *sel;
    } else if (*sel >= *top + HF_LIST_ROWS) {
        *top = *sel - HF_LIST_ROWS + 1;
    }
}

static void clear(hf_action_t *act)
{
    act->kind = HF_ACT_NONE;
    act->tape = 0;
    act->item = HF_NO_ITEM;
    act->title = NULL;
    act->text = NULL;
    act->len = 0;
}

static int tapes_event(hf_reader_t *r, hf_event_t ev, hf_action_t *act)
{
    const hf_tape_info_t *t;

    if (ev == HF_EV_UP || ev == HF_EV_DOWN) {
        move(&r->sel_tape, &r->top_tape, r->ntapes, ev == HF_EV_DOWN);
    } else if (ev == HF_EV_ENTER) {
        if (r->ntapes == 0) {
            return HF_OK;
        }
        t = &r->tapes[r->sel_tape];
        act->tape = r->sel_tape;
        if (t->folder) {
            act->kind = HF_ACT_LIST;
        } else {
            act->kind = t->err == HI_OK || t->err == HF_UNCHECKED ? HF_ACT_LOAD : HF_ACT_REFUSED;
        }
    } else if (ev == HF_EV_BACK) {
        act->kind = HF_ACT_EXIT;
    } else {
        return HF_E_ARG;
    }
    return HF_OK;
}

static int entries_event(hf_reader_t *r, hf_event_t ev, hf_action_t *act)
{
    const hf_item_info_t *it;

    act->tape = r->open_tape;
    if (ev == HF_EV_UP || ev == HF_EV_DOWN) {
        move(&r->sel_entry, &r->top_entry, r->nitems, ev == HF_EV_DOWN);
    } else if (ev == HF_EV_ENTER) {
        if (r->nitems == 0) {
            return HF_OK;
        }
        it = &r->items[r->sel_entry];
        act->item = r->sel_entry;
        if (it->kind != RIMG_HOLO_TEXT) {
            act->kind = HF_ACT_FOREIGN;
        } else {
            act->kind = it->err == HI_OK || it->err == HF_UNCHECKED ? HF_ACT_LOAD
                                                                    : HF_ACT_REFUSED;
        }
    } else if (ev == HF_EV_BACK) {
        act->kind = HF_ACT_UNLIST;
        r->items = NULL;
        r->nitems = 0;
        r->screen = HF_SCR_TAPES;
    } else {
        return HF_E_ARG;
    }
    return HF_OK;
}

int hf_reader_event(hf_reader_t *r, hf_event_t ev, hf_action_t *act)
{
    if (r == NULL || act == NULL) {
        return HF_E_ARG;
    }
    clear(act);
    switch (r->screen) {
    case HF_SCR_TAPES:
        return tapes_event(r, ev, act);
    case HF_SCR_ENTRIES:
        return entries_event(r, ev, act);
    case HF_SCR_READING:
        if (ev == HF_EV_BACK) {
            act->kind = HF_ACT_CLOSE;
            act->tape = r->open_tape;
            act->item = r->open_item;
            r->screen = r->open_item == HF_NO_ITEM ? HF_SCR_TAPES : HF_SCR_ENTRIES;
        } else if (ev != HF_EV_UP && ev != HF_EV_DOWN && ev != HF_EV_ENTER) {
            return HF_E_ARG;
        }
        return HF_OK;
    }
    return HF_E_STATE;
}

/* The title to show: `title`, or `file` when it is empty. */
static const char *shown(const char *title, const char *file)
{
    return title[0] != '\0' ? title : file;
}

int hf_reader_listed(hf_reader_t *r, const hf_item_info_t *items, uint32_t nitems)
{
    const hf_tape_info_t *t;

    if (r == NULL || (items == NULL && nitems > 0)) {
        return HF_E_ARG;
    }
    if (r->screen != HF_SCR_TAPES || r->ntapes == 0 || !r->tapes[r->sel_tape].folder) {
        return HF_E_STATE;
    }
    if (nitems > HI_ITEMS_MAX) {
        return HF_E_ARG;
    }
    t = &r->tapes[r->sel_tape];
    r->items = items;
    r->nitems = nitems;
    r->open_tape = r->sel_tape;
    r->sel_entry = 0;
    r->top_entry = 0;
    k_snprintf(r->title, sizeof(r->title), "%s", shown(t->title, t->file));
    r->screen = HF_SCR_ENTRIES;
    return HF_OK;
}

int hf_reader_loaded(hf_reader_t *r, const void *file, size_t size, hf_action_t *act)
{
    hi_text_t t;
    const char *name;
    uint32_t item;
    int rc;

    if (r == NULL || act == NULL) {
        return HF_LOADED_STATE;
    }
    clear(act);
    if (r->screen == HF_SCR_TAPES && r->ntapes > 0 && !r->tapes[r->sel_tape].folder) {
        item = HF_NO_ITEM;
        name = r->tapes[r->sel_tape].file;
    } else if (r->screen == HF_SCR_ENTRIES && r->nitems > 0) {
        item = r->sel_entry;
        name = r->items[item].file;
    } else {
        return HF_LOADED_STATE;
    }
    rc = hi_text_open(file, size, &t);
    if (rc != HI_OK) {
        return rc;
    }
    if (item == HF_NO_ITEM) {
        r->open_tape = r->sel_tape;
    }
    r->open_item = item;
    k_snprintf(r->show, sizeof(r->show), "%s", shown(t.title, name));
    r->screen = HF_SCR_READING;
    act->kind = HF_ACT_SHOW;
    act->tape = r->open_tape;
    act->item = item;
    act->title = r->show;
    act->text = t.text;
    act->len = t.len;
    return HI_OK;
}

static void put(char *line, const char *s)
{
    k_strncpy(line, s, HF_LINE_SIZE);
    line[HF_LINE_MAX] = '\0';
}

static void rule(char *line)
{
    k_memset(line, '-', HF_LINE_MAX);
    line[HF_LINE_MAX] = '\0';
}

static void tape_row(char *line, const hf_tape_info_t *ti, int selected)
{
    char mark = selected ? '>' : ' ';

    if (ti->folder && ti->label == HF_LABEL_DAMAGED) {
        k_snprintf(line, HF_LINE_SIZE, "%c %-12.12s %.8s  (LABEL DAMAGED)", mark, ti->file,
                   ti->file);
    } else if (ti->err == HI_OK || ti->folder) {
        k_snprintf(line, HF_LINE_SIZE, "%c %-12.12s %.63s", mark, ti->file,
                   shown(ti->title, ti->file));
    } else if (ti->err == HF_UNCHECKED) {
        k_snprintf(line, HF_LINE_SIZE, "%c %-12.12s NOT CHECKED: select it to try again", mark,
                   ti->file);
    } else {
        k_snprintf(line, HF_LINE_SIZE, "%c %-12.12s DAMAGED: %.48s", mark, ti->file,
                   hi_err_text(ti->err));
    }
}

static void item_row(char *line, const hf_item_info_t *it, uint32_t n, int selected)
{
    char mark = selected ? '>' : ' ';

    if (it->kind != RIMG_HOLO_TEXT) {
        k_snprintf(line, HF_LINE_SIZE, "%c %02u  NOT FOR THIS TERMINAL", mark, (unsigned)n);
    } else if (it->err == HF_UNCHECKED) {
        k_snprintf(line, HF_LINE_SIZE, "%c %02u  NOT CHECKED: select it to try again", mark,
                   (unsigned)n);
    } else if (it->err != HI_OK) {
        k_snprintf(line, HF_LINE_SIZE, "%c %02u  DAMAGED: %.48s", mark, (unsigned)n,
                   hi_err_text(it->err));
    } else {
        k_snprintf(line, HF_LINE_SIZE, "%c %02u  %.63s", mark, (unsigned)n,
                   shown(it->title, it->file));
    }
}

int hf_layout(const hf_reader_t *r, char lines[][HF_LINE_SIZE], uint32_t nlines)
{
    uint32_t i;

    if (r == NULL || lines == NULL) {
        return HF_E_ARG;
    }
    if (nlines < HF_ROWS) {
        return HF_E_BUF;
    }
    if (r->screen == HF_SCR_READING) {
        return HF_E_STATE;
    }
    for (i = 0; i < HF_ROWS; i++) {
        lines[i][0] = '\0';
    }
    put(lines[ROW_HEADER], header_text);
    rule(lines[ROW_RULE1]);
    rule(lines[ROW_RULE2]);

    if (r->screen == HF_SCR_TAPES) {
        k_snprintf(lines[ROW_SUB], HF_LINE_SIZE, "Holotapes in SYS$HOLO: %u",
                   (unsigned)r->ntapes);
        put(lines[HF_ROW_FOOTER], footer_tapes);
        if (r->ntapes == 0) {
            put(lines[ROW_LIST], empty_tapes);
        }
        for (i = 0; i < HF_LIST_ROWS && r->top_tape + i < r->ntapes; i++) {
            tape_row(lines[ROW_LIST + i], &r->tapes[r->top_tape + i],
                     r->top_tape + i == r->sel_tape);
        }
    } else {
        k_snprintf(lines[ROW_SUB], HF_LINE_SIZE, "Tape: %.63s", r->title);
        put(lines[HF_ROW_FOOTER], footer_entries);
        if (r->nitems == 0) {
            put(lines[ROW_LIST], empty_items);
        }
        for (i = 0; i < HF_LIST_ROWS && r->top_entry + i < r->nitems; i++) {
            item_row(lines[ROW_LIST + i], &r->items[r->top_entry + i], r->top_entry + i + 1,
                     r->top_entry + i == r->sel_entry);
        }
    }
    return HF_OK;
}
