/*
 * The holotape reader screen's own decisions, pure, prefix hs_: what the
 * folder scan found, the texts the screen adds to the model's layout, and
 * the words of the markers. The model itself is holoread.h; the screen is
 * holoscr.c.
 */
#ifndef UOS_HOLOSCAN_H
#define UOS_HOLOSCAN_H

#include <stddef.h>
#include <stdint.h>

#include "holoread.h"
#include "vfs.h"

/* What the scan of SYS$HOLO found. */
typedef enum hs_scan {
    HS_SCAN_LIST = 0,       /* one tape or more */
    HS_SCAN_EMPTY,          /* the folder holds no tape */
    HS_SCAN_NOCARD,         /* no card mounted */
    HS_SCAN_NOFOLDER,       /* a card, but no /UOS or no /UOS/HOLO */
    HS_SCAN_ERROR,          /* the listing failed for another reason */
    HS_SCAN_NUM
} hs_scan_t;

/* The scan result for a listing's return code (VFS_OK or VFS_E_*) and
 * the files it matched. */
hs_scan_t hs_scan_result(int list_rc, size_t total);

/* "list", "empty", "nocard", "nofolder", "error". */
const char *hs_scan_name(hs_scan_t s);

/* What loading a tape gave. */
typedef enum hs_load {
    HS_LOAD_OK = 0,
    HS_LOAD_NOMEM,          /* the heap has no room for the tape */
    HS_LOAD_NOCARD,         /* the card went away */
    HS_LOAD_GONE,           /* the file is not there any more */
    HS_LOAD_DAMAGED,        /* a file too large, or hi_text_open() refused it */
    HS_LOAD_RETRY,          /* the read failed for a reason that is not the tape's bytes */
    HS_LOAD_NUM
} hs_load_t;

/* The load result for a read's return code and, when the read worked,
 * hi_text_open()'s code. A damaged item is marked damaged in its list;
 * the others leave the list as it is. */
hs_load_t hs_load_result(int read_rc, int hi_rc);

/* An item's state when a read fails before hi_text_open() runs. Only
 * VFS_E_TOOBIG says something about the item itself: HI_E_TOOBIG. Every
 * other code (no memory, card busy or gone, file gone, a read error that
 * may pass, no access) gives HF_UNCHECKED: the list shows it as not
 * checked and opening it reads it again. */
int hs_read_err(int read_rc);

/*
 * One entry of the listing of SYS$HOLO. A folder whose name
 * hi_folder_name() accepts is a tape folder; a .HTP file is a loose item.
 * Fills *out with the name, the kind and the state HF_UNCHECKED, and
 * returns 1, or returns 0 for anything else.
 */
int hs_tape_of(const vfs_entry_t *e, hf_tape_info_t *out);

/* The label file of a tape folder. */
#define HS_LABEL_FILE "TAPE.HTP"

/*
 * A tape folder after the scan read its label: `read_rc` from the read,
 * and when it worked `hi_rc` and `l` from hi_label_open(). No file, or a
 * file of another kind (HI_E_KIND), gives HF_LABEL_NONE. A file too large,
 * refused before its kind is known, or not INI text gives
 * HF_LABEL_DAMAGED and no title. A good label gives its title. A read
 * that fails for another reason leaves the folder HF_UNCHECKED.
 */
void hs_folder_label(hf_tape_info_t *t, int read_rc, int hi_rc, const hi_label_t *l);

/*
 * Opens a folder's TAPE.HTP as a label. Learns the kind with hi_kind()
 * first: a file of another kind, known or not, gives HI_E_KIND. A kind 5
 * file gives what hi_label_open() gives. The result feeds hs_folder_label().
 */
int hs_label_open(const void *file, size_t size, hi_label_t *out);

/* What the listing of an open tape learned of its TAPE.HTP. */
typedef struct hs_list_label {
    int seen;               /* 1 once the listing read TAPE.HTP */
    int read_rc;
    int hi_rc;
    hi_label_t label;
} hs_list_label_t;

void hs_list_label_init(hs_list_label_t *ll);

/*
 * One file the listing read. Keeps the first TAPE.HTP, any case, and opens
 * it with hs_label_open(). Returns 1 when that label is good for the order.
 */
int hs_list_label_read(hs_list_label_t *ll, const char *file, int read_rc, const void *data,
                       size_t len);

/*
 * The listing ended: the tape's title, label state and error state follow
 * the label it read, as hs_folder_label() gives them. No TAPE.HTP is no
 * label. The scan's view of the tape does not outlive an open.
 */
void hs_list_label_apply(const hs_list_label_t *ll, hf_tape_info_t *t);

/* "ok", "none", "damaged", or "unchecked" for a folder the scan could not read. */
const char *hs_label_name(const hf_tape_info_t *t);

/* .HTP files a terminal reads in one tape folder, at most. */
#define HS_FOLDER_FILES 64u

/*
 * One file of a tape folder after the listing read it: `read_rc`, and the
 * file's bytes when it worked. hi_kind() gives the header kind, so steps
 * 1 to 3 alone. A text item then gets the full check and its title. A file
 * of another kind, known or not, gets its kind and HI_E_KIND. A file that
 * fails before its kind is known counts as kind 4, damaged, except
 * TAPE.HTP, which counts as the label, kind 5. A read that fails for another reason leaves it
 * HF_UNCHECKED, kind 4.
 */
void hs_item_of(hf_item_info_t *it, const char *file, int read_rc, const void *data,
                size_t len);

/* "ok", "nomem", "nocard", "gone", "damaged", "retry". */
const char *hs_load_name(hs_load_t l);

/*
 * Applies the screen's own texts to the model's 30 lines from hf_layout():
 *   - for HS_SCAN_NOCARD, NOFOLDER and ERROR, line 3 says why there is no
 *     list in place of the model's empty-list line;
 *   - when the scan kept fewer tapes than it found, line 1 says so;
 *   - a message, when `msg` is not empty, replaces the rule of line 28.
 * `kept` and `total` are the tapes in the list and the tapes found.
 */
void hs_apply(char lines[][HF_LINE_SIZE], int on_tape_list, hs_scan_t scan, uint32_t kept,
              uint32_t total, const char *msg);

/* The message row text for a load result, "" for HS_LOAD_OK. */
const char *hs_load_text(hs_load_t l);

/* The message row while a tape loads or lists: "LOADING PROCS/A.HTP ...". */
void hs_loading_text(const char *file, char *buf, size_t size);

/* The message row for ENTER on an item of another kind. */
#define HS_FOREIGN_TEXT "THIS ITEM IS NOT FOR THIS TERMINAL."

/* A key for the tape and entry lists. UP and DOWN move on a press or a
 * repeat. SELECT and RIGHT enter, BACK and LEFT go back: press only, so a
 * held key does one step. Returns 1 and sets *out, or 0 for no action. */
int hs_key(unsigned code, int32_t value, hf_event_t *out);

#endif
