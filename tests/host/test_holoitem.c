/* Text items, tape labels, the order of a tape folder and folder names. */

#include <stdio.h>
#include <string.h>

#include <robco/rimg.h>

#include "holo/holoitem.h"
#include "rc_test.h"

/* Room for the largest item plus slack for "one over" cases. */
static uint8_t img[HI_FILE_MAX + 64];
static uint32_t img_size;
static hi_text_t txt;
static hi_label_t lab;

static void wr16(uint32_t off, uint32_t v)
{
    img[off] = (uint8_t)v;
    img[off + 1] = (uint8_t)(v >> 8);
}

static void wr32(uint32_t off, uint32_t v)
{
    wr16(off, v & 0xffff);
    wr16(off + 2, v >> 16);
}

#define H(x)        (RIMG_HDR_OFFSET + (x))
#define OFF_FSIZE   H(0x14)
#define OFF_MSIZE   H(0x18)
#define OFF_CRC     H(0x1c)
#define OFF_KIND    H(0x28)
#define D(x)        (RIMG_DATA_OFFSET + (x))
#define PL          RIMG_DATA_END

static void reseal(void)
{
    wr32(OFF_CRC, rimg_crc(img, img_size));
}

/*
 * A sealed data item of `kind` with `title` and the `len` bytes of `pl`,
 * the payload at `off`, then `tail` zero bytes.
 */
static void build_at(uint32_t kind, const char *title, const void *pl, uint32_t len,
                     uint32_t off, uint32_t tail)
{
    memset(img, 0, sizeof(img));
    wr32(0, RIMG_DATA_STUB);
    memcpy(img + RIMG_HDR_OFFSET, RIMG_MAGIC_ROBCO78, 8);
    wr16(H(0x08), 1);
    wr16(H(0x0a), 64);
    wr32(H(0x0c), RIMG_FLAG_META);
    wr32(H(0x20), 1u << 16);
    wr32(OFF_KIND, kind);
    memcpy(img + H(0x2c), "TEST", 4);
    memcpy(img + RIMG_META_OFFSET, title, strlen(title));
    wr32(D(0), off);
    wr32(D(4), len);
    memcpy(img + off, pl, len);
    img_size = off + len + tail;
    wr32(OFF_FSIZE, img_size);
    wr32(OFF_MSIZE, img_size);
    reseal();
}

/* A sealed data item of `kind` with `title` and the `len` bytes of `pl`. */
static void build(uint32_t kind, const char *title, const void *pl, uint32_t len)
{
    build_at(kind, title, pl, len, PL, 0);
}

static const char body[] = "Day 1. The vault door stuck again.\n";

static void build_text(void)
{
    build(RIMG_HOLO_TEXT, "Overseer log", body, sizeof(body) - 1);
}

static void build_label(const char *ini)
{
    build(RIMG_HOLO_LABEL, "Field journal", ini, (uint32_t)strlen(ini));
}

static int open_text(void)
{
    return hi_text_open(img, img_size, &txt);
}

static int open_label(void)
{
    return hi_label_open(img, img_size, &lab);
}

/* ---- Text items ---- */

TEST(text_valid)
{
    build_text();
    CHECK_EQ(open_text(), HI_OK);
    CHECK_STR(txt.title, "Overseer log");
    CHECK(txt.text == (const char *)img + PL);
    CHECK_EQ(txt.len, sizeof(body) - 1);
}

TEST(text_from_the_library_builder)
{
    static uint8_t out[PL + sizeof(body)];
    rimg_data_opts_t o;
    size_t n = 0;

    memset(&o, 0, sizeof(o));
    o.seal.name = "LOG";
    o.seal.title = "Built by rimg_data";
    o.subtype = RIMG_HOLO_TEXT;
    CHECK_EQ(rimg_data(body, sizeof(body) - 1, &o, out, sizeof(out), &n), RIMG_OK);
    CHECK_EQ(hi_text_open(out, n, &txt), HI_OK);
    CHECK_STR(txt.title, "Built by rimg_data");
    CHECK_EQ(txt.len, sizeof(body) - 1);
}

TEST(text_largest_and_one_byte)
{
    static char big[RIMG_TEXT_MAX];

    memset(big, 'x', sizeof(big));
    build(RIMG_HOLO_TEXT, "Big", big, RIMG_TEXT_MAX);
    CHECK_EQ(open_text(), HI_OK);
    CHECK_EQ(txt.len, RIMG_TEXT_MAX);
    build(RIMG_HOLO_TEXT, "One", "x", 1);
    CHECK_EQ(open_text(), HI_OK);
    CHECK_EQ(txt.len, 1);
}

TEST(text_largest_at_a_later_offset)
{
    static char big[RIMG_TEXT_MAX + 1];

    memset(big, 'x', sizeof(big));
    build_at(RIMG_HOLO_TEXT, "Big", big, RIMG_TEXT_MAX, PL + 4, 0);
    CHECK_EQ(open_text(), HI_OK);
    CHECK_EQ(txt.len, RIMG_TEXT_MAX);
    CHECK(txt.text == (const char *)img + PL + 4);

    /* Bytes may follow the payload. */
    build_at(RIMG_HOLO_TEXT, "Tail", big, RIMG_TEXT_MAX, PL, 16);
    CHECK_EQ(open_text(), HI_OK);

    build(RIMG_HOLO_TEXT, "Over", big, RIMG_TEXT_MAX + 1);
    CHECK_EQ(open_text(), HI_E_PAYLOAD);
}

TEST(file_limit)
{
    static char big[RIMG_TEXT_MAX];

    memset(big, 'x', sizeof(big));
    /* A file of exactly HI_FILE_MAX bytes passes the size step. */
    build_at(RIMG_HOLO_TEXT, "Max", big, RIMG_TEXT_MAX, PL, HI_FILE_MAX - PL - RIMG_TEXT_MAX);
    CHECK_EQ(img_size, 65536);
    CHECK_EQ(open_text(), HI_OK);
    build_at(RIMG_HOLO_TEXT, "Max", big, RIMG_TEXT_MAX, PL,
             HI_FILE_MAX + 1 - PL - RIMG_TEXT_MAX);
    CHECK_EQ(img_size, 65537);
    CHECK_EQ(open_text(), HI_E_TOOBIG);
    CHECK_EQ(open_label(), HI_E_TOOBIG);
}

TEST(kind_of_any_header)
{
    static const uint32_t kinds[] = { 0, 1, 2, 3, 4, 5, 6, 9, 255 };
    uint32_t i, k;

    for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
        build(kinds[i], "Any", body, sizeof(body) - 1);
        k = 77;
        CHECK_EQ(hi_kind(img, img_size, &k), HI_OK);
        CHECK_EQ(k, kinds[i]);
    }
}

TEST(kind_of_a_bad_header)
{
    uint32_t k;

    CHECK_EQ(hi_kind(NULL, 0, &k), HI_E_ARG);
    build_text();
    CHECK_EQ(hi_kind(img, HI_FILE_MIN - 1, &k), HI_E_SHORT);
    CHECK_EQ(hi_kind(img, HI_FILE_MAX + 1, &k), HI_E_TOOBIG);
    img[RIMG_HDR_OFFSET] ^= 1;
    CHECK_EQ(hi_kind(img, img_size, &k), HI_E_MAGIC);
    CHECK_EQ(hi_text_open(img, img_size, &txt), HI_E_MAGIC);
    build_text();
    wr16(H(0x08), 2);
    reseal();
    CHECK_EQ(hi_kind(img, img_size, &k), HI_E_VERSION);
    CHECK_EQ(hi_text_open(img, img_size, &txt), HI_E_VERSION);
    /* Steps 4 to 6 are for an item the device opens. */
    build(9, "Later", body, sizeof(body) - 1);
    img[img_size - 1] ^= 1;
    CHECK_EQ(hi_kind(img, img_size, &k), HI_OK);
    CHECK_EQ(k, 9);
}

TEST(text_empty_title)
{
    build(RIMG_HOLO_TEXT, "", body, sizeof(body) - 1);
    CHECK_EQ(open_text(), HI_OK);
    CHECK_STR(txt.title, "");
}

TEST(text_bytes_are_not_checked)
{
    build(RIMG_HOLO_TEXT, "Raw", "\x01\xff\x00", 3);
    CHECK_EQ(open_text(), HI_OK);
}

TEST(text_size)
{
    build_text();
    CHECK_EQ(hi_text_open(img, HI_FILE_MAX + 1, &txt), HI_E_TOOBIG);
    CHECK_EQ(hi_text_open(img, HI_FILE_MIN - 1, &txt), HI_E_SHORT);
    CHECK_EQ(hi_text_open(img, 0, &txt), HI_E_SHORT);
}

TEST(text_rimg_steps)
{
    build_text();
    img[RIMG_HDR_OFFSET] = 'X';
    reseal();
    CHECK_EQ(open_text(), HI_E_MAGIC);

    build_text();
    wr16(H(0x08), 2);
    reseal();
    CHECK_EQ(open_text(), HI_E_VERSION);

    /* file_size differs from the bytes the caller read. */
    build_text();
    CHECK_EQ(hi_text_open(img, img_size - 1, &txt), HI_E_SIZE);
    /* A file too short for the data block. */
    build_text();
    img_size = 0x130;
    wr32(OFF_FSIZE, img_size);
    wr32(OFF_MSIZE, img_size);
    reseal();
    CHECK_EQ(open_text(), HI_E_SIZE);

    /* Step 4: header part and data block part. */
    build_text();
    wr32(OFF_MSIZE, img_size + 4);
    reseal();
    CHECK_EQ(open_text(), HI_E_BOUNDS);
    build_text();
    wr32(D(0), 0x13c);
    reseal();
    CHECK_EQ(open_text(), HI_E_BOUNDS);
    build_text();
    wr32(D(4), 0);
    reseal();
    CHECK_EQ(open_text(), HI_E_BOUNDS);
    build_text();
    wr32(D(4), sizeof(body));
    reseal();
    CHECK_EQ(open_text(), HI_E_BOUNDS);
    build_text();
    wr32(OFF_KIND, 6);
    reseal();
    CHECK_EQ(open_text(), HI_E_BOUNDS);

    build_text();
    wr32(H(0x20), 2u << 16);
    reseal();
    CHECK_EQ(open_text(), HI_E_ABI);

    build_text();
    img[img_size - 1] ^= 1;
    CHECK_EQ(open_text(), HI_E_CRC);
}

TEST(text_kind)
{
    static char audio[8000];

    build(RIMG_HOLO_DATA, "Data", body, sizeof(body) - 1);
    CHECK_EQ(open_text(), HI_E_KIND);
    memset(audio, 128, sizeof(audio));
    build(RIMG_HOLO_AUDIO, "Audio", audio, sizeof(audio));
    wr32(D(0x0c), 8000);
    reseal();
    CHECK_EQ(open_text(), HI_E_KIND);
    build_label("version = 1\n");
    CHECK_EQ(open_text(), HI_E_KIND);
    /* A program kind fails at the bounds step before the kind step. */
    build_text();
    wr32(OFF_KIND, RIMG_HOLO_GAME);
    reseal();
    CHECK_EQ(open_text(), HI_E_BOUNDS);
}

TEST(text_format)
{
    build_text();
    wr16(D(8), 1);
    reseal();
    CHECK_EQ(open_text(), HI_E_FORMAT);
    /* Flags, rate and reserved are ignored. */
    build_text();
    wr16(D(0x0a), 0xffff);
    wr32(D(0x0c), 8000);
    img[D(0x10)] = 7;
    reseal();
    CHECK_EQ(open_text(), HI_OK);
}

TEST(text_payload_after_a_gap)
{
    /* A reader uses data_offset: here the payload starts at 0x144. */
    build_text();
    memmove(img + PL + 4, img + PL, sizeof(body) - 1);
    memset(img + PL, 0, 4);
    img_size += 4;
    wr32(OFF_FSIZE, img_size);
    wr32(OFF_MSIZE, img_size);
    wr32(D(0), PL + 4);
    reseal();
    CHECK_EQ(open_text(), HI_OK);
    CHECK(txt.text == (const char *)img + PL + 4);
    CHECK_EQ(txt.len, sizeof(body) - 1);
}

TEST(text_title)
{
    char t[65];

    memset(t, 'T', 63);
    t[63] = 0;
    build(RIMG_HOLO_TEXT, t, body, sizeof(body) - 1);
    CHECK_EQ(open_text(), HI_OK);
    CHECK_EQ(strlen(txt.title), 63);

    memset(t, 'T', 64);
    t[64] = 0;
    build(RIMG_HOLO_TEXT, t, body, sizeof(body) - 1);
    CHECK_EQ(open_text(), HI_E_TITLE);

    build(RIMG_HOLO_TEXT, "Tab\there", body, sizeof(body) - 1);
    CHECK_EQ(open_text(), HI_E_TITLE);
    build(RIMG_HOLO_TEXT, "Hi\x7f", body, sizeof(body) - 1);
    CHECK_EQ(open_text(), HI_E_TITLE);

    /* A byte after the NUL. */
    build_text();
    img[RIMG_META_OFFSET + 40] = 'x';
    reseal();
    CHECK_EQ(open_text(), HI_E_TITLE);
    /* The icon is not part of the title. */
    build_text();
    img[RIMG_META_OFFSET + 64] = 0xff;
    reseal();
    CHECK_EQ(open_text(), HI_OK);
}

TEST(text_null_arguments)
{
    build_text();
    CHECK_EQ(hi_text_open(NULL, img_size, &txt), HI_E_ARG);
    CHECK_EQ(hi_text_open(img, img_size, NULL), HI_E_ARG);
}

/* ---- Labels ---- */

TEST(label_valid)
{
    build_label("version = 1\n\n[tape]\nstart = INTRO.HTP\n\n[items]\n"
                "1 = INTRO.HTP\n2 = SIDE_A.HTP\n3 = SIDE_B.HTP\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_STR(lab.title, "Field journal");
    CHECK_EQ(lab.damaged, 0);
    CHECK_EQ(lab.count, 3);
    CHECK_STR(lab.order[0], "INTRO.HTP");
    CHECK_STR(lab.order[1], "SIDE_A.HTP");
    CHECK_STR(lab.order[2], "SIDE_B.HTP");
}

TEST(label_keys_out_of_order_and_gaps)
{
    build_label("version = 1\n[items]\n31 = C.HTP\n2 = B.HTP\n10 = X.HTP\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_EQ(lab.count, 3);
    CHECK_STR(lab.order[0], "B.HTP");
    CHECK_STR(lab.order[1], "X.HTP");
    CHECK_STR(lab.order[2], "C.HTP");
}

TEST(label_repeated_key)
{
    build_label("version = 1\n[items]\n1 = A.HTP\n2 = B.HTP\n1 = C.HTP\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_EQ(lab.count, 2);
    CHECK_STR(lab.order[0], "C.HTP");
    CHECK_STR(lab.order[1], "B.HTP");
    /* The last value counts, also when it is no file name. */
    build_label("version = 1\n[items]\n1 = A.HTP\n1 = NOPE\n2 = B.HTP\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_EQ(lab.count, 1);
    CHECK_STR(lab.order[0], "B.HTP");
}

TEST(label_bad_keys)
{
    build_label("version = 1\n[items]\n0 = A.HTP\n32 = B.HTP\n01 = C.HTP\n"
                "1x = D.HTP\n-1 = E.HTP\n100 = F.HTP\n5 = G.HTP\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_EQ(lab.count, 1);
    CHECK_STR(lab.order[0], "G.HTP");
}

TEST(label_bad_values)
{
    build_label("version = 1\n[items]\n1 = NOPE\n2 = TOOLONGNAME.HTP\n3 = A.TXT\n"
                "4 = .HTP\n5 = A B.HTP\n6 = \"#HASH.HTP\"\n7 = OK!~.HTP\n8 = A*.HTP\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_EQ(lab.count, 2);
    CHECK_STR(lab.order[0], "#HASH.HTP");
    CHECK_STR(lab.order[1], "OK!~.HTP");
}

TEST(label_lower_case)
{
    build_label("version = 1\n[items]\n1 = intro.htp\n2 = Side_A.Htp\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_EQ(lab.count, 2);
    CHECK_STR(lab.order[0], "INTRO.HTP");
    CHECK_STR(lab.order[1], "SIDE_A.HTP");
}

TEST(label_version)
{
    build_label("[items]\n1 = A.HTP\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_STR(lab.title, "Field journal");
    CHECK_EQ(lab.count, 0);
    CHECK_EQ(lab.damaged, 0);

    build_label("version = 2\n[items]\n1 = A.HTP\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_EQ(lab.count, 0);
    CHECK_EQ(lab.damaged, 0);

    /* version inside a section is not the version. */
    build_label("[tape]\nversion = 1\n[items]\n1 = A.HTP\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_EQ(lab.count, 0);
}

TEST(label_other_keys_ignored)
{
    build_label("version = 1\nauthor = x\n[tape]\nstart = A.HTP\n[more]\n1 = Z.HTP\n"
                "[items]\nfoo = B.HTP\n1 = A.HTP\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_EQ(lab.count, 1);
    CHECK_STR(lab.order[0], "A.HTP");
}

TEST(label_not_ini)
{
    build_label("version = 1\n[items]\n1 = A.HTP\nthis is not ini\n");
    CHECK_EQ(open_label(), HI_OK);
    CHECK_STR(lab.title, "Field journal");
    CHECK_EQ(lab.count, 0);
    CHECK_EQ(lab.damaged, 1);

    build(RIMG_HOLO_LABEL, "Nul", "version = 1\n\0", 13);
    CHECK_EQ(open_label(), HI_OK);
    CHECK_EQ(lab.damaged, 1);
    CHECK_EQ(lab.count, 0);
}

TEST(label_sizes)
{
    static char ini[RIMG_LABEL_MAX + 2];
    uint32_t i;

    /* 2048 bytes: a valid label padded with comment lines of 64 bytes. */
    memset(ini, '#', sizeof(ini));
    for (i = 63; i < sizeof(ini); i += 64) {
        ini[i] = '\n';
    }
    memcpy(ini, "version = 1\n[items]\n1 = A.HTP\n", 30);
    ini[RIMG_LABEL_MAX] = 0;
    build_label(ini);
    CHECK_EQ(img_size, PL + RIMG_LABEL_MAX);
    CHECK_EQ(open_label(), HI_OK);
    CHECK_EQ(lab.damaged, 0);
    CHECK_EQ(lab.count, 1);

    /* 2049 bytes. */
    ini[RIMG_LABEL_MAX] = '#';
    ini[RIMG_LABEL_MAX + 1] = 0;
    build_label(ini);
    CHECK_EQ(img_size, PL + RIMG_LABEL_MAX + 1);
    CHECK_EQ(open_label(), HI_E_PAYLOAD);
}

TEST(label_kind_and_steps)
{
    build_text();
    CHECK_EQ(open_label(), HI_E_KIND);

    build_label("version = 1\n");
    img[img_size - 1] ^= 1;
    CHECK_EQ(open_label(), HI_E_CRC);

    build_label("version = 1\n");
    wr16(D(8), 1);
    reseal();
    CHECK_EQ(open_label(), HI_E_FORMAT);

    build_label("version = 1\n");
    img[RIMG_META_OFFSET + 63] = 'x';
    reseal();
    CHECK_EQ(open_label(), HI_E_TITLE);
}

TEST(label_null_arguments)
{
    build_label("version = 1\n");
    CHECK_EQ(hi_label_open(NULL, img_size, &lab), HI_E_ARG);
    CHECK_EQ(hi_label_open(img, img_size, NULL), HI_E_ARG);
}

/* ---- Order ---- */

static uint32_t out[HI_ITEMS_MAX], nout, left;

static void set_order(hi_label_t *l, const char *const *names, uint32_t n)
{
    uint32_t i;

    memset(l, 0, sizeof(*l));
    for (i = 0; i < n; i++) {
        strcpy(l->order[i], names[i]);
    }
    l->count = n;
}

TEST(order_no_label)
{
    const hi_file_t f[] = {
        { "ZULU.HTP", 4 }, { "alpha.htp", 4 }, { "TAPE.HTP", 5 }, { "MIKE.HTP", 3 },
    };

    CHECK_EQ(hi_order(f, 4, NULL, out, &nout, &left), HI_OK);
    CHECK_EQ(nout, 3);
    CHECK_EQ(left, 0);
    CHECK_EQ(out[0], 1);
    CHECK_EQ(out[1], 3);
    CHECK_EQ(out[2], 0);
}

TEST(order_label_names_some)
{
    const hi_file_t f[] = {
        { "A.HTP", 4 }, { "B.HTP", 4 }, { "C.HTP", 4 }, { "D.HTP", 4 },
    };
    const char *const names[] = { "C.HTP", "A.HTP" };
    hi_label_t l;

    set_order(&l, names, 2);
    CHECK_EQ(hi_order(f, 4, &l, out, &nout, &left), HI_OK);
    CHECK_EQ(nout, 4);
    CHECK_EQ(out[0], 2);
    CHECK_EQ(out[1], 0);
    CHECK_EQ(out[2], 1);
    CHECK_EQ(out[3], 3);
}

TEST(order_label_missing_and_twice)
{
    const hi_file_t f[] = {
        { "a.htp", 4 }, { "B.HTP", 4 }, { "DATA.HTP", 2 },
    };
    const char *const names[] = { "GONE.HTP", "B.HTP", "A.HTP", "B.HTP", "DATA.HTP" };
    hi_label_t l;

    set_order(&l, names, 5);
    CHECK_EQ(hi_order(f, 3, &l, out, &nout, &left), HI_OK);
    CHECK_EQ(nout, 2);
    CHECK_EQ(out[0], 1);
    CHECK_EQ(out[1], 0);
}

TEST(order_hidden_kinds)
{
    const hi_file_t f[] = {
        { "TAPE.HTP", 4 }, { "tape.htp", 5 }, { "D.HTP", 2 }, { "L.HTP", 5 },
        { "G.HTP", 0 }, { "U.HTP", 1 }, { "N.HTP", 200 },
    };
    const char *const names[] = { "TAPE.HTP", "L.HTP" };
    hi_label_t l;

    /* Hidden by kind alone: TAPE.HTP of kind 4 is a text item. */
    set_order(&l, names, 2);
    CHECK_EQ(hi_order(f, 7, &l, out, &nout, &left), HI_OK);
    CHECK_EQ(nout, 4);
    CHECK_EQ(out[0], 0);
    CHECK_EQ(out[1], 4);
    CHECK_EQ(out[2], 6);
    CHECK_EQ(out[3], 5);
}

TEST(order_tape_name_of_kind_4)
{
    const hi_file_t lone[] = { { "TAPE.HTP", 4 } };
    const hi_file_t two[] = { { "A.HTP", 4 }, { "TAPE.HTP", 5 }, { "B.HTP", 4 } };

    CHECK_EQ(hi_order(lone, 1, NULL, out, &nout, &left), HI_OK);
    CHECK_EQ(nout, 1);
    CHECK_EQ(out[0], 0);
    CHECK_EQ(hi_order(two, 3, NULL, out, &nout, &left), HI_OK);
    CHECK_EQ(nout, 2);
    CHECK_EQ(out[0], 0);
    CHECK_EQ(out[1], 2);
}

TEST(order_33_items)
{
    static char names[33][13];
    hi_file_t f[33];
    const char *const first[] = { "I32.HTP" };
    hi_label_t l;
    uint32_t i;

    /* Given in reverse, so the sort has work to do. */
    for (i = 0; i < 33; i++) {
        snprintf(names[i], sizeof(names[i]), "I%02u.HTP", (unsigned)(32 - i));
        f[i].name = names[i];
        f[i].kind = 4;
    }
    CHECK_EQ(hi_order(f, 33, NULL, out, &nout, &left), HI_OK);
    CHECK_EQ(nout, 32);
    CHECK_EQ(left, 1);
    for (i = 0; i < 32; i++) {
        CHECK_EQ(out[i], 32 - i);
    }

    /* The label's name comes first, and I31 drops off the end. */
    set_order(&l, first, 1);
    CHECK_EQ(hi_order(f, 33, &l, out, &nout, &left), HI_OK);
    CHECK_EQ(nout, 32);
    CHECK_EQ(left, 1);
    CHECK_EQ(out[0], 0);
    CHECK_EQ(out[1], 32);
    CHECK_EQ(out[31], 2);
}

TEST(order_32_shown_and_hidden)
{
    static char names[36][13];
    hi_file_t f[36];
    uint32_t i;

    /* Hidden items sort first by name but take no place. */
    for (i = 0; i < 32; i++) {
        snprintf(names[i], sizeof(names[i]), "S%02u.HTP", (unsigned)i);
        f[i].name = names[i];
        f[i].kind = 4;
    }
    f[32].name = "A.HTP";
    f[32].kind = 2;
    f[33].name = "B.HTP";
    f[33].kind = 5;
    f[34].name = "TAPE.HTP";
    f[34].kind = 5;
    f[35].name = "C.HTP";
    f[35].kind = 2;
    CHECK_EQ(hi_order(f, 36, NULL, out, &nout, &left), HI_OK);
    CHECK_EQ(nout, 32);
    CHECK_EQ(left, 0);
    for (i = 0; i < 32; i++) {
        CHECK_EQ(out[i], i);
    }
}

TEST(order_case_only)
{
    const hi_file_t f[] = {
        { "b.htp", 4 }, { "a.htp", 4 }, { "A.HTP", 4 }, { "_.HTP", 4 },
    };

    /* '_' (0x5F) sorts after 'A' and 'B'; equal names keep their order. */
    CHECK_EQ(hi_order(f, 4, NULL, out, &nout, &left), HI_OK);
    CHECK_EQ(nout, 4);
    CHECK_EQ(out[0], 1);
    CHECK_EQ(out[1], 2);
    CHECK_EQ(out[2], 0);
    CHECK_EQ(out[3], 3);
}

TEST(order_null_arguments)
{
    const hi_file_t f[] = { { "A.HTP", 4 } };
    const hi_file_t bad[] = { { NULL, 4 } };

    CHECK_EQ(hi_order(NULL, 1, NULL, out, &nout, &left), HI_E_ARG);
    CHECK_EQ(hi_order(NULL, 0, NULL, out, &nout, &left), HI_OK);
    CHECK_EQ(nout, 0);
    CHECK_EQ(hi_order(f, 1, NULL, NULL, &nout, &left), HI_E_ARG);
    CHECK_EQ(hi_order(f, 1, NULL, out, NULL, &left), HI_E_ARG);
    CHECK_EQ(hi_order(f, 1, NULL, out, &nout, NULL), HI_E_ARG);
    CHECK_EQ(hi_order(bad, 1, NULL, out, &nout, &left), HI_E_ARG);
}

/* ---- Names and text ---- */

TEST(folder_name)
{
    char o[HI_FOLDER_MAX + 1];

    CHECK_EQ(hi_folder_name("journal", o), 0);
    CHECK_STR(o, "JOURNAL");
    CHECK_EQ(hi_folder_name("a_-9", o), 0);
    CHECK_STR(o, "A_-9");
    CHECK_EQ(hi_folder_name("A$B", o), -1);
    CHECK_STR(o, "");
    CHECK_EQ(hi_folder_name("ABCDEFGH", o), 0);
    CHECK_STR(o, "ABCDEFGH");
    CHECK_EQ(hi_folder_name("", o), -1);
    CHECK_STR(o, "");
    CHECK_EQ(hi_folder_name("ABCDEFGHI", o), -1);
    CHECK_STR(o, "");
    CHECK_EQ(hi_folder_name("A.HTP", o), -1);
    CHECK_EQ(hi_folder_name("AB.", o), -1);
    CHECK_EQ(hi_folder_name("A!", o), -1);
    CHECK_EQ(hi_folder_name("A B", o), -1);
    /* The first character is a letter or a digit. */
    CHECK_EQ(hi_folder_name("-", o), -1);
    CHECK_STR(o, "");
    CHECK_EQ(hi_folder_name("-A", o), -1);
    CHECK_EQ(hi_folder_name("_X", o), -1);
    CHECK_EQ(hi_folder_name("9_", o), 0);
    CHECK_STR(o, "9_");
    CHECK_EQ(hi_folder_name(NULL, o), -1);
    CHECK_EQ(hi_folder_name("A", NULL), -1);
}

TEST(error_text)
{
    int i;

    for (i = 0; i < HI_E_COUNT_OF; i++) {
        CHECK(hi_err_text(i) != NULL);
        CHECK(strlen(hi_err_text(i)) > 0);
        CHECK(strlen(hi_err_text(i)) <= HI_REASON_MAX);
    }
    CHECK_STR(hi_err_text(HI_OK), "no error");
    CHECK_STR(hi_err_text(-1), "unknown error");
    CHECK_STR(hi_err_text(HI_E_COUNT_OF), "unknown error");
}
