#ifndef UOS_HOLOREAD_H
#define UOS_HOLOREAD_H

/*
 * The holotape reader model: the tape list, the entry list of one tape,
 * the reader, and their layout. Pure: the caller lists folders, reads
 * files and owns all memory. Items and labels are holoitem.h.
 * See docs/modules/holo.md.
 */

#include <stddef.h>
#include <stdint.h>

#include "holoitem.h"

typedef enum hf_err {
    HF_OK = 0,
    HF_E_ARG,       /* NULL pointer or bad argument */
    HF_E_BUF,       /* caller buffer too small */
    HF_E_STATE,     /* call not valid on the current screen */
} hf_err_t;

/*
 * The state of a tape or an item, in hf_tape_info_t.err and
 * hf_item_info_t.err: HI_OK, a hi_err_t that says why it is damaged, or
 * HF_UNCHECKED when the caller could not read it yet.
 */
#define HF_UNCHECKED    HI_E_COUNT_OF

/* Short name of a state, such as "crc" or "unchecked". "unknown" for others. */
const char *hf_err_name(int err);

/*
 * The character to draw for a text byte. Printable ASCII, tab, CR and LF
 * stay as they are; any other byte shows as '.'. This is not an error.
 */
char hf_display_char(uint8_t c);

/* ---- Screen sizes ---- */

#define HF_COLS         80u
#define HF_ROWS         30u
#define HF_ROW_FOOTER   29u     /* the keys row: fixed text only */
#define HF_LINE_MAX     78u
#define HF_LINE_SIZE    (HF_LINE_MAX + 1u)
#define HF_LIST_ROWS    25u     /* rows 3 to 27 */
#define HF_TAPES_MAX    32u     /* tapes the list holds */
#define HF_FILE_MAX     HI_NAME_MAX     /* "NAME.HTP" or a folder name */
#define HF_STEM_MAX     8u

/*
 * A tape name as a person types it: a stem of 1 to 8 of A-Z 0-9 $ _ -, any
 * case, then nothing or ".HTP". Writes it in upper case and returns 0;
 * returns -1 for any other name and writes "". A longer name is refused,
 * never cut.
 */
int hf_tape_name(const char *in, char out[HF_FILE_MAX + 1]);

/* ---- The tape list ---- */

typedef enum hf_label {
    HF_LABEL_NONE = 0,  /* no TAPE.HTP, one of another kind, or a loose item */
    HF_LABEL_OK,
    HF_LABEL_DAMAGED,   /* TAPE.HTP fails before its kind is known, or is kind 5 and fails */
} hf_label_t;

typedef struct hf_tape_info {
    char file[HF_FILE_MAX + 1];     /* "PROCS" for a folder, "NOTE.HTP" for a loose item */
    char title[HI_TITLE_MAX + 1];   /* "": show the file name */
    uint8_t folder;                 /* 1: a tape folder, 0: a loose item */
    uint8_t label;                  /* hf_label_t, for a folder */
    int err;                        /* HI_OK, HF_UNCHECKED, or why a loose item is damaged */
} hf_tape_info_t;

/*
 * The tape `want` names, a name hf_tape_name() wrote: the folder of its
 * stem first, then the loose item STEM.HTP. Returns its index, or -1.
 */
int hf_tape_find(const hf_tape_info_t *tapes, uint32_t ntapes, const char *want);

/* ---- The entry list ---- */

typedef struct hf_item_info {
    char file[HF_FILE_MAX + 1];     /* "INTRO.HTP" */
    char title[HI_TITLE_MAX + 1];   /* "": show the file name */
    uint32_t kind;                  /* header subtype; 4 when the file does not say */
    int err;                        /* HI_OK, or why hi_text_open() refused it */
} hf_item_info_t;

typedef enum hf_screen {
    HF_SCR_TAPES = 0,
    HF_SCR_ENTRIES,
    HF_SCR_READING,
} hf_screen_t;

typedef enum hf_event {
    HF_EV_UP = 0,
    HF_EV_DOWN,
    HF_EV_ENTER,    /* ENTER or SELECT */
    HF_EV_BACK,
} hf_event_t;

typedef enum hf_act_kind {
    HF_ACT_NONE = 0,
    HF_ACT_LIST,    /* list tapes[tape], a folder, and call hf_reader_listed() */
    HF_ACT_LOAD,    /* read the item, tapes[tape] or items[item], and call hf_reader_loaded() */
    HF_ACT_REFUSED, /* the selected tape or item is damaged; nothing opens */
    HF_ACT_FOREIGN, /* the selected item is of a kind this terminal does not read */
    HF_ACT_SHOW,    /* show text/len with title in the pager, then send BACK */
    HF_ACT_CLOSE,   /* the open item closed; its buffer may be freed */
    HF_ACT_UNLIST,  /* the entry list closed */
    HF_ACT_EXIT,    /* leave the reader */
} hf_act_kind_t;

#define HF_NO_ITEM  0xffffffffu

typedef struct hf_action {
    hf_act_kind_t kind;
    uint32_t tape;          /* index into the tape list */
    uint32_t item;          /* index into the items, or HF_NO_ITEM for a loose item */
    const char *title;      /* SHOW */
    const char *text;       /* SHOW */
    uint32_t len;           /* SHOW */
} hf_action_t;

typedef struct hf_reader {
    const hf_tape_info_t *tapes;
    uint32_t ntapes;
    const hf_item_info_t *items;    /* the entry list, in order */
    uint32_t nitems;
    hf_screen_t screen;
    uint32_t sel_tape, top_tape;
    uint32_t sel_entry, top_entry;
    uint32_t open_tape;
    uint32_t open_item;             /* HF_NO_ITEM: a loose item */
    char title[HI_TITLE_MAX + 1];   /* the entry list's tape title */
    char show[HI_TITLE_MAX + 1];    /* the open item's title */
} hf_reader_t;

/* Starts on the tape list. HF_E_ARG if ntapes > HF_TAPES_MAX or tapes is NULL with ntapes > 0. */
int hf_reader_init(hf_reader_t *r, const hf_tape_info_t *tapes, uint32_t ntapes);

/*
 * Applies one event and fills *act. UP and DOWN wrap.
 *   Tape list: ENTER lists a folder, loads a good or unchecked loose item,
 *   or refuses a damaged one. BACK exits.
 *   Entry list: ENTER loads a text item, refuses a damaged one, or gives
 *   HF_ACT_FOREIGN for another kind. BACK gives HF_ACT_UNLIST.
 *   Reader: BACK gives HF_ACT_CLOSE and returns to the screen it came from.
 * Events on an empty list do nothing. Events while reading other than
 * BACK do nothing.
 */
int hf_reader_event(hf_reader_t *r, hf_event_t ev, hf_action_t *act);

/*
 * The caller listed the folder HF_ACT_LIST asked for: `items` in the order
 * of hi_order(), at most HI_ITEMS_MAX, valid until HF_ACT_UNLIST. Opens
 * the entry list with the tape's title.
 */
int hf_reader_listed(hf_reader_t *r, const hf_item_info_t *items, uint32_t nitems);

/*
 * The caller read the item HF_ACT_LOAD asked for. Checks it with
 * hi_text_open(); on HI_OK opens the reader and fills *act with
 * HF_ACT_SHOW, its text pointing into `file`. Otherwise the model stays
 * where it was and returns the hi_err_t: the caller marks the item.
 * HF_LOADED_STATE when an argument is NULL or no load is due.
 */
int hf_reader_loaded(hf_reader_t *r, const void *file, size_t size, hf_action_t *act);
#define HF_LOADED_STATE (-1)

/*
 * Fills HF_ROWS lines of at most HF_LINE_MAX characters for the tape list
 * or the entry list. `nlines` below HF_ROWS gives HF_E_BUF and writes
 * nothing. While reading gives HF_E_STATE: the pager draws that screen.
 */
int hf_layout(const hf_reader_t *r, char lines[][HF_LINE_SIZE], uint32_t nlines);

#endif
