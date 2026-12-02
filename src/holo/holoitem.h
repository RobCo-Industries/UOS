#ifndef UOS_HOLOITEM_H
#define UOS_HOLOITEM_H

/*
 * Text items and tape labels: the kind 4 and kind 5 data items of
 * docs/spec/IMAGE_FORMAT.md in RobCo-Core, and the list of a tape folder.
 * Pure: the caller reads the files and owns all memory. The reader model
 * is holoread.h.
 */

#include <stddef.h>
#include <stdint.h>

#include <robco/rimg.h>

#define HI_TITLE_MAX    63u     /* META title, characters before the NUL */
#define HI_NAME_MAX     12u     /* "NAME.HTP": an 8.3 name */
#define HI_REASON_MAX   48u     /* characters of hi_err_text() */
/*
 * A terminal reads an item file of at most 64 KiB, of either kind. The
 * payload may start after RIMG_DATA_END and bytes may follow it, so the
 * file limit is not the header plus the largest payload. The payload's own
 * limit comes from the data block: see hi_text_open().
 */
#define HI_FILE_MAX     65536u
#define HI_FILE_MIN     (RIMG_HDR_OFFSET + RIMG_HDR_SIZE) /* what rimg_validate reads */
#define HI_ORDER_MAX    31u     /* keys 1 to 31 of [items] */
#define HI_ITEMS_MAX    32u     /* items a terminal lists */
#define HI_FOLDER_MAX   8u      /* characters of a tape folder name */

typedef enum hi_err {
    HI_OK = 0,
    HI_E_ARG,       /* NULL pointer */
    HI_E_TOOBIG,    /* file larger than HI_FILE_MAX */
    HI_E_SHORT,     /* fewer bytes than the rimg header (rimg step 0) */
    HI_E_MAGIC,     /* rimg step 1 */
    HI_E_VERSION,   /* rimg step 2 */
    HI_E_SIZE,      /* rimg step 3 */
    HI_E_BOUNDS,    /* rimg step 4: header or data block of a data item */
    HI_E_ABI,       /* rimg step 5 */
    HI_E_CRC,       /* rimg step 6 */
    HI_E_KIND,      /* subtype is not the kind asked for */
    HI_E_FORMAT,    /* data block format is not 0 */
    HI_E_PAYLOAD,   /* payload size outside the kind's range */
    HI_E_TITLE,     /* META title unterminated, too long or not printable */
    HI_E_COUNT_OF
} hi_err_t;

/* One line of text for a code, at most HI_REASON_MAX characters. */
const char *hi_err_text(int code);

/* A checked text item. Points into the caller's file; valid while it lives. */
typedef struct hi_text {
    char title[HI_TITLE_MAX + 1];   /* may be "": show the file name instead */
    const char *text;               /* not NUL-terminated */
    uint32_t len;                   /* 1 to RIMG_TEXT_MAX */
} hi_text_t;

/*
 * Checks one whole kind 4 file of `size` bytes, in this order: size, at
 * most HI_FILE_MAX, rimg_validate() steps 1 to 6 as a data item with no
 * slot, kind, format, payload size, 1 to RIMG_TEXT_MAX, META title. Returns the first failure. On HI_OK
 * fills *out. The bytes of the text are not checked: see hf_display_char() in holoread.h.
 */
int hi_text_open(const void *file, size_t size, hi_text_t *out);

/*
 * The kind of an item, for a listing. Checks the size as hi_text_open()
 * does, then rimg validation steps 1 to 3 alone: magic, header version,
 * file size. On HI_OK sets *kind to the header subtype, 0 to 255 or more.
 * The steps that follow are for an item the device opens.
 */
int hi_kind(const void *file, size_t size, uint32_t *kind);

/* A checked label. Holds copies: the file may go once this returns. */
typedef struct hi_label {
    char title[HI_TITLE_MAX + 1];
    uint32_t count;                             /* names in order, 0 to 31 */
    char order[HI_ORDER_MAX][HI_NAME_MAX + 1];  /* upper case, in key order */
    int damaged;                                /* 1: payload is not INI text */
} hi_label_t;

/*
 * Checks one whole kind 5 file, by the same steps as hi_text_open() with
 * a payload of 1 to RIMG_LABEL_MAX bytes, then reads the payload by the spec's key table.
 * A `version` other than 1, or none, gives an empty order. A payload that
 * does not parse gives an empty order and damaged = 1. Neither is an
 * error: the title stands.
 */
int hi_label_open(const void *file, size_t size, hi_label_t *out);

/* One .HTP file of a tape folder. */
typedef struct hi_file {
    const char *name;   /* "INTRO.HTP", any case */
    uint32_t kind;      /* header subtype */
} hi_file_t;

/*
 * The list a terminal shows for one tape folder. `label` may be NULL.
 * Hides kinds 2 and 5, by kind alone: a TAPE.HTP of kind 4 shows. The label's names come first, in key
 * order, each once; a name that matches no visible file is skipped. The
 * rest follow, sorted by the bytes of their upper case names. Writes at
 * most HI_ITEMS_MAX indexes into `files` to `out` and their count to
 * *nout. *left_out gets the number of visible files that did not fit.
 */
int hi_order(const hi_file_t *files, uint32_t nfiles, const hi_label_t *label,
             uint32_t out[HI_ITEMS_MAX], uint32_t *nout, uint32_t *left_out);

/*
 * A tape folder name: 1 to 8 characters of A-Z, 0-9, _ and -, any case,
 * starting with a letter or a digit. No dot and no $. Writes it upper case and returns 0; returns -1 for any
 * other name and writes "".
 */
int hi_folder_name(const char *in, char out[HI_FOLDER_MAX + 1]);

#endif
