#include <robco/input.h>
#include <robco/klibc.h>
#include <robco/rimg.h>

#include "holoscan.h"
#include "vfs.h"

#define ROW_SUB     1u
#define ROW_LIST    3u
#define ROW_RULE2   28u

hs_scan_t hs_scan_result(int list_rc, size_t total)
{
    switch (list_rc) {
    case VFS_OK:
        return total == 0 ? HS_SCAN_EMPTY : HS_SCAN_LIST;
    case VFS_E_NOFILES:
    case VFS_E_NOTFOUND:
        return HS_SCAN_EMPTY;
    case VFS_E_NOCARD:
        return HS_SCAN_NOCARD;
    case VFS_E_NOTREE:
    case VFS_E_DIRNF:
        return HS_SCAN_NOFOLDER;
    default:
        return HS_SCAN_ERROR;
    }
}

const char *hs_scan_name(hs_scan_t s)
{
    static const char *const names[HS_SCAN_NUM] = {
        "list", "empty", "nocard", "nofolder", "error",
    };

    return (unsigned)s < HS_SCAN_NUM ? names[s] : "unknown";
}

hs_load_t hs_load_result(int read_rc, int hi_rc)
{
    switch (read_rc) {
    case VFS_OK:
        return hi_rc == HI_OK ? HS_LOAD_OK : HS_LOAD_DAMAGED;
    case VFS_E_NOMEM:
        return HS_LOAD_NOMEM;
    case VFS_E_NOCARD:
    case VFS_E_NOTREE:
        return HS_LOAD_NOCARD;
    case VFS_E_NOTFOUND:
    case VFS_E_DIRNF:
        return HS_LOAD_GONE;
    case VFS_E_TOOBIG:
        return HS_LOAD_DAMAGED;
    default:
        return HS_LOAD_RETRY;
    }
}

int hs_read_err(int read_rc)
{
    return read_rc == VFS_E_TOOBIG ? HI_E_TOOBIG : HF_UNCHECKED;
}

int hs_tape_of(const vfs_entry_t *e, hf_tape_info_t *out)
{
    char name[HI_FOLDER_MAX + 1];

    k_memset(out, 0, sizeof(*out));
    out->err = HF_UNCHECKED;
    if (e->is_dir) {
        if (hi_folder_name(e->name, name) != 0) {
            return 0;
        }
        k_snprintf(out->file, sizeof(out->file), "%s", name);
        out->folder = 1;
        return 1;
    }
    if (k_strcmp(e->type, "HTP") != 0 || e->name[0] == '\0') {
        return 0;
    }
    k_snprintf(out->file, sizeof(out->file), "%.8s.HTP", e->name);
    return 1;
}

void hs_folder_label(hf_tape_info_t *t, int read_rc, int hi_rc, const hi_label_t *l)
{
    t->title[0] = '\0';
    t->err = HI_OK;
    /* HI_E_KIND: the header checks passed and the kind is not 5. A valid
     * item of another kind is no label, so the tape has none. */
    if (read_rc == VFS_E_NOTFOUND || (read_rc == VFS_OK && hi_rc == HI_E_KIND)) {
        t->label = HF_LABEL_NONE;
    } else if (read_rc == VFS_E_TOOBIG ||
               (read_rc == VFS_OK && (hi_rc != HI_OK || l == NULL || l->damaged))) {
        t->label = HF_LABEL_DAMAGED;
    } else if (read_rc == VFS_OK) {
        t->label = HF_LABEL_OK;
        k_snprintf(t->title, sizeof(t->title), "%s", l->title);
    } else {
        t->label = HF_LABEL_NONE;
        t->err = HF_UNCHECKED;
    }
}

int hs_label_open(const void *file, size_t size, hi_label_t *out)
{
    uint32_t kind;
    int rc = hi_kind(file, size, &kind);

    if (rc != HI_OK) {
        return rc;
    }
    return kind == RIMG_HOLO_LABEL ? hi_label_open(file, size, out) : HI_E_KIND;
}

const char *hs_label_name(const hf_tape_info_t *t)
{
    if (t->err == HF_UNCHECKED) {
        return "unchecked";
    }
    return t->label == HF_LABEL_OK ? "ok" : t->label == HF_LABEL_DAMAGED ? "damaged" : "none";
}

static int is_label_file(const char *file)
{
    static const char label[] = HS_LABEL_FILE;
    size_t i;

    for (i = 0; label[i] != '\0'; i++) {
        char c = file[i];

        if (c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        }
        if (c != label[i]) {
            return 0;
        }
    }
    return file[i] == '\0';
}

void hs_list_label_init(hs_list_label_t *ll)
{
    k_memset(ll, 0, sizeof(*ll));
}

int hs_list_label_read(hs_list_label_t *ll, const char *file, int read_rc, const void *data,
                       size_t len)
{
    if (ll->seen || !is_label_file(file)) {
        return 0;
    }
    ll->seen = 1;
    ll->read_rc = read_rc;
    ll->hi_rc = read_rc == VFS_OK ? hs_label_open(data, len, &ll->label) : HI_OK;
    return read_rc == VFS_OK && ll->hi_rc == HI_OK && !ll->label.damaged;
}

void hs_list_label_apply(const hs_list_label_t *ll, hf_tape_info_t *t)
{
    if (!ll->seen) {
        hs_folder_label(t, VFS_E_NOTFOUND, HI_OK, NULL);
        return;
    }
    hs_folder_label(t, ll->read_rc, ll->hi_rc,
                    ll->read_rc == VFS_OK && ll->hi_rc == HI_OK ? &ll->label : NULL);
}

void hs_item_of(hf_item_info_t *it, const char *file, int read_rc, const void *data,
                size_t len)
{
    hi_text_t t;
    uint32_t kind;

    k_memset(it, 0, sizeof(*it));
    k_snprintf(it->file, sizeof(it->file), "%s", file);
    it->kind = is_label_file(file) ? RIMG_HOLO_LABEL : RIMG_HOLO_TEXT;
    if (read_rc != VFS_OK) {
        it->err = hs_read_err(read_rc);
        if (it->err == HF_UNCHECKED) {
            it->kind = RIMG_HOLO_TEXT;
        }
        return;
    }
    /* Steps 1 to 3 give the kind. Only a text item gets the full check. */
    it->err = hi_kind(data, len, &kind);
    if (it->err != HI_OK) {
        return;
    }
    it->kind = kind;
    if (kind != RIMG_HOLO_TEXT) {
        it->err = HI_E_KIND;
        return;
    }
    it->err = hi_text_open(data, len, &t);
    if (it->err == HI_OK) {
        k_snprintf(it->title, sizeof(it->title), "%s", t.title);
    }
}

const char *hs_load_name(hs_load_t l)
{
    static const char *const names[HS_LOAD_NUM] = {
        "ok", "nomem", "nocard", "gone", "damaged", "retry",
    };

    return (unsigned)l < HS_LOAD_NUM ? names[l] : "unknown";
}

const char *hs_load_text(hs_load_t l)
{
    static const char *const text[HS_LOAD_NUM] = {
        "",
        "NOT ENOUGH MEMORY TO LOAD THIS HOLOTAPE.",
        "NO CARD: PUT THE UOS CARD BACK AND OPEN THE READER AGAIN.",
        "THIS HOLOTAPE IS NOT ON THE CARD ANY MORE.",
        "THIS HOLOTAPE IS DAMAGED AND CANNOT BE READ.",
        "THIS HOLOTAPE COULD NOT BE READ NOW. TRY AGAIN.",
    };

    return (unsigned)l < HS_LOAD_NUM ? text[l] : "";
}

void hs_loading_text(const char *file, char *buf, size_t size)
{
    k_snprintf(buf, size, "LOADING %.21s ...", file != NULL ? file : "");
}

static void put(char *line, const char *text)
{
    k_snprintf(line, HF_LINE_SIZE, "%.78s", text);
}

void hs_apply(char lines[][HF_LINE_SIZE], int on_tape_list, hs_scan_t scan, uint32_t kept,
              uint32_t total, const char *msg)
{
    if (on_tape_list) {
        if (scan == HS_SCAN_NOCARD) {
            put(lines[ROW_LIST], "  No card. Insert a UOS card to read holotapes.");
        } else if (scan == HS_SCAN_NOFOLDER) {
            put(lines[ROW_LIST], "  This card has no holotape folder, SYS$HOLO.");
        } else if (scan == HS_SCAN_ERROR) {
            put(lines[ROW_LIST], "  The holotape folder cannot be read.");
        }
        if (kept < total) {
            k_snprintf(lines[ROW_SUB], HF_LINE_SIZE, "Holotapes in SYS$HOLO: %u, first %u shown",
                       (unsigned)total, (unsigned)kept);
        }
    }
    if (msg != NULL && msg[0] != '\0') {
        k_snprintf(lines[ROW_RULE2], HF_LINE_SIZE, "** %.72s", msg);
    }
}

int hs_key(unsigned code, int32_t value, hf_event_t *out)
{
    if (value != INPUT_PRESS && value != INPUT_REPEAT) {
        return 0;
    }
    switch (code) {
    case INPUT_KEY_UP:
        *out = HF_EV_UP;
        return 1;
    case INPUT_KEY_DOWN:
        *out = HF_EV_DOWN;
        return 1;
    case INPUT_KEY_SELECT:
    case INPUT_KEY_RIGHT:
        *out = HF_EV_ENTER;
        return value == INPUT_PRESS;
    case INPUT_KEY_BACK:
    case INPUT_KEY_LEFT:
        *out = HF_EV_BACK;
        return value == INPUT_PRESS;
    default:
        return 0;
    }
}
