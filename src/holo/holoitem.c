/* Text items, tape labels and the order of a tape folder. Pure: works on bytes in memory. */

#include <stddef.h>
#include <stdint.h>

#include <robco/ini.h>
#include <robco/klibc.h>
#include <robco/rimg.h>

#include "holoitem.h"

static const char *const err_text[HI_E_COUNT_OF] = {
    "no error",
    "bad argument",
    "item file is too large",
    "item file is too short",
    "not a holotape item",
    "unsupported item header",
    "item size does not match the file",
    "bad data block or memory size",
    "unsupported item version",
    "item is damaged",
    "wrong kind of item",
    "item needs a newer system",
    "item payload has a bad size",
    "item title is not plain text",
};

const char *hi_err_text(int code)
{
    if (code < 0 || code >= HI_E_COUNT_OF) {
        return "unknown error";
    }
    return err_text[code];
}

static uint32_t rd16(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static char up(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

static int map_rimg(int rc)
{
    switch (rc) {
    case RIMG_OK:
        return HI_OK;
    case RIMG_E_MAGIC:
        return HI_E_MAGIC;
    case RIMG_E_VERSION:
        return HI_E_VERSION;
    case RIMG_E_SIZE:
        return HI_E_SIZE;
    case RIMG_E_BOUNDS:
        return HI_E_BOUNDS;
    case RIMG_E_ABI:
        return HI_E_ABI;
    case RIMG_E_CRC:
        return HI_E_CRC;
    default:
        return HI_E_SHORT; /* RIMG_E_IO: fewer bytes than the header */
    }
}

/* 0 to 63 printable characters, then NUL to the end of the 64-byte field. */
static int title_ok(const uint8_t *f)
{
    uint32_t i = 0;

    while (i < RIMG_META_SIZE - 128u && f[i] != 0) {
        if (f[i] < 0x20 || f[i] > 0x7e) {
            return 0;
        }
        i++;
    }
    if (i > HI_TITLE_MAX) {
        return 0;
    }
    for (; i < HI_TITLE_MAX + 1u; i++) {
        if (f[i] != 0) {
            return 0;
        }
    }
    return 1;
}

/*
 * The checks both kinds share. On HI_OK sets *pl and *plen to the payload
 * and copies the title.
 */
static int item_open(const void *file, size_t size, uint32_t kind, uint32_t pl_max,
                     char title[HI_TITLE_MAX + 1], const uint8_t **pl, uint32_t *plen)
{
    const rimg_expect_t expect = { RIMG_MAGIC_ROBCO78, 0, 0, 0, (uint32_t)size };
    const uint8_t *img = file;
    uint32_t off, len;
    int rc;

    if (size > HI_FILE_MAX) {
        return HI_E_TOOBIG;
    }
    if (size < HI_FILE_MIN) {
        return HI_E_SHORT;
    }
    rc = map_rimg(rimg_validate(img, size, &expect, NULL));
    if (rc != HI_OK) {
        return rc;
    }
    if (rd32(img + RIMG_HDR_OFFSET + 0x28) != kind) {
        return HI_E_KIND;
    }
    if (rd16(img + RIMG_DATA_OFFSET + 8) != 0) {
        return HI_E_FORMAT;
    }
    /* rimg step 4 put the payload inside the file; this checks the kind's
     * range, 1 to pl_max bytes. */
    off = rd32(img + RIMG_DATA_OFFSET);
    len = rd32(img + RIMG_DATA_OFFSET + 4);
    if (len < 1 || len > pl_max || off > size || len > size - off) {
        return HI_E_PAYLOAD;
    }
    if (!title_ok(img + RIMG_META_OFFSET)) {
        return HI_E_TITLE;
    }
    k_memcpy(title, img + RIMG_META_OFFSET, HI_TITLE_MAX + 1u);
    *pl = img + off;
    *plen = len;
    return HI_OK;
}

int hi_text_open(const void *file, size_t size, hi_text_t *out)
{
    hi_text_t t;
    const uint8_t *pl;
    int rc;

    if (file == NULL || out == NULL) {
        return HI_E_ARG;
    }
    rc = item_open(file, size, RIMG_HOLO_TEXT, RIMG_TEXT_MAX, t.title, &pl, &t.len);
    if (rc != HI_OK) {
        return rc;
    }
    t.text = (const char *)pl;
    *out = t;
    return HI_OK;
}

int hi_kind(const void *file, size_t size, uint32_t *kind)
{
    const rimg_expect_t expect = { RIMG_MAGIC_ROBCO78, 0, 0, 0, (uint32_t)size };
    int rc;

    if (file == NULL || kind == NULL) {
        return HI_E_ARG;
    }
    if (size > HI_FILE_MAX) {
        return HI_E_TOOBIG;
    }
    if (size < HI_FILE_MIN) {
        return HI_E_SHORT;
    }
    /* rimg_check_header() runs steps 1 to 5 in order. A failure at step 4
     * or 5 means steps 1 to 3 passed: a later kind fails at step 4. */
    rc = rimg_check_header(file, size, &expect);
    if (rc != RIMG_OK && rc != RIMG_E_BOUNDS && rc != RIMG_E_ABI) {
        return map_rimg(rc);
    }
    *kind = rd32((const uint8_t *)file + RIMG_HDR_OFFSET + 0x28);
    return HI_OK;
}

/* A label file name, by the spec's rule: 1 to 8 name characters, then ".HTP". */
static int name_char(char c)
{
    static const char extra[] = "!#$%&'()-@^_`{}~";
    uint32_t i;

    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
        return 1;
    }
    for (i = 0; extra[i] != '\0'; i++) {
        if (c == extra[i]) {
            return 1;
        }
    }
    return 0;
}

static int label_name(const char *in, char out[HI_NAME_MAX + 1])
{
    uint32_t i;

    for (i = 0; in[i] != '\0' && in[i] != '.'; i++) {
        if (i >= 8u || !name_char(up(in[i]))) {
            return -1;
        }
        out[i] = up(in[i]);
    }
    if (i == 0 || in[i] != '.' || up(in[i + 1]) != 'H' || up(in[i + 2]) != 'T' ||
        up(in[i + 3]) != 'P' || in[i + 4] != '\0') {
        return -1;
    }
    k_memcpy(out + i, ".HTP", 5);
    return 0;
}

/* A key of [items]: 1 to 31, decimal, no leading zero. 0 for any other key. */
static uint32_t item_key(const char *k)
{
    uint32_t n = 0, i;

    if (k[0] < '1' || k[0] > '9') {
        return 0;
    }
    for (i = 0; k[i] != '\0'; i++) {
        if (i >= 2u || k[i] < '0' || k[i] > '9') {
            return 0;
        }
        n = n * 10u + (uint32_t)(k[i] - '0');
    }
    return n <= HI_ORDER_MAX ? n : 0;
}

typedef struct label_ctx {
    int version_ok;
    char slot[HI_ORDER_MAX + 1][HI_NAME_MAX + 1]; /* by key; "" for none */
} label_ctx_t;

static int label_key(const char *section, const char *key, const char *value, unsigned line,
                     void *ctx)
{
    label_ctx_t *c = ctx;
    uint32_t n;

    (void)line;
    if (section[0] == '\0' && k_strcmp(key, "version") == 0) {
        c->version_ok = k_strcmp(value, "1") == 0;
    } else if (k_strcmp(section, "items") == 0 && (n = item_key(key)) != 0) {
        /* The last value counts: a value that is no name empties the key. */
        if (label_name(value, c->slot[n]) != 0) {
            c->slot[n][0] = '\0';
        }
    }
    return 0;
}

int hi_label_open(const void *file, size_t size, hi_label_t *out)
{
    label_ctx_t ctx;
    hi_label_t l;
    const uint8_t *pl;
    uint32_t plen, i;
    int rc;

    if (file == NULL || out == NULL) {
        return HI_E_ARG;
    }
    k_memset(&l, 0, sizeof(l));
    rc = item_open(file, size, RIMG_HOLO_LABEL, RIMG_LABEL_MAX, l.title, &pl, &plen);
    if (rc != HI_OK) {
        return rc;
    }
    k_memset(&ctx, 0, sizeof(ctx));
    if (ini_parse((const char *)pl, plen, label_key, &ctx, NULL) != 0) {
        l.damaged = 1;
    } else if (ctx.version_ok) {
        for (i = 1; i <= HI_ORDER_MAX; i++) {
            if (ctx.slot[i][0] != '\0') {
                k_memcpy(l.order[l.count++], ctx.slot[i], HI_NAME_MAX + 1u);
            }
        }
    }
    *out = l;
    return HI_OK;
}

/* Compares two names by the bytes of their upper case forms. */
static int name_cmp(const char *a, const char *b)
{
    uint32_t i;

    for (i = 0;; i++) {
        char ca = up(a[i]), cb = up(b[i]);

        if (ca != cb) {
            return (unsigned char)ca < (unsigned char)cb ? -1 : 1;
        }
        if (ca == '\0') {
            return 0;
        }
    }
}

/* Hidden by kind alone: a TAPE.HTP of kind 4 is a text item. */
static int visible(const hi_file_t *f)
{
    return f->kind != RIMG_HOLO_DATA && f->kind != RIMG_HOLO_LABEL;
}

static int listed(const uint32_t *out, uint32_t n, uint32_t idx)
{
    uint32_t i;

    for (i = 0; i < n; i++) {
        if (out[i] == idx) {
            return 1;
        }
    }
    return 0;
}

int hi_order(const hi_file_t *files, uint32_t nfiles, const hi_label_t *label,
             uint32_t out[HI_ITEMS_MAX], uint32_t *nout, uint32_t *left_out)
{
    uint32_t n = 0, head, left = 0, i, j, k;

    if ((files == NULL && nfiles > 0) || out == NULL || nout == NULL || left_out == NULL) {
        return HI_E_ARG;
    }
    for (i = 0; i < nfiles; i++) {
        if (files[i].name == NULL) {
            return HI_E_ARG;
        }
    }
    /* The label's names, in key order, each file once. */
    if (label != NULL) {
        for (k = 0; k < label->count && k < HI_ORDER_MAX; k++) {
            for (i = 0; i < nfiles; i++) {
                if (visible(&files[i]) && name_cmp(files[i].name, label->order[k]) == 0) {
                    if (!listed(out, n, i)) {
                        out[n++] = i;
                    }
                    break;
                }
            }
        }
    }
    /* The rest, kept sorted by insertion. Equal names keep folder order. */
    /* A stored tape of a terminal lists the items its label does not name by name, so a tool can predict the order. */
    head = n;
    for (i = 0; i < nfiles; i++) {
        if (!visible(&files[i]) || listed(out, head, i)) {
            continue;
        }
        for (j = n; j > head && name_cmp(files[i].name, files[out[j - 1]].name) < 0; j--) {
        }
        if (n == HI_ITEMS_MAX) {
            left++;
            if (j == n) {
                continue;
            }
            n--;
        }
        for (k = n; k > j; k--) {
            out[k] = out[k - 1];
        }
        out[j] = i;
        n++;
    }
    *nout = n;
    *left_out = left;
    return HI_OK;
}

int hi_folder_name(const char *in, char out[HI_FOLDER_MAX + 1])
{
    uint32_t i;
    char c;

    if (out == NULL) {
        return -1;
    }
    out[0] = '\0';
    if (in == NULL) {
        return -1;
    }
    /* 1 to 8 of A-Z, 0-9, _ and -, any case. The first is a letter or a
     * digit: the directory parser refuses a component such as `-`. */
    for (i = 0; in[i] != '\0'; i++) {
        c = up(in[i]);
        if (i >= HI_FOLDER_MAX ||
            !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              (i > 0 && (c == '_' || c == '-')))) {
            out[0] = '\0';
            return -1;
        }
        out[i] = c;
    }
    out[i] = '\0';
    return i == 0 ? -1 : 0;
}
