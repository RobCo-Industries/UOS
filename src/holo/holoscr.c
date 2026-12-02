/*
 * The holotape reader screen and the `holo` maintenance command. Thin:
 * the model is holoread.c, the screen's own rules are holoscan.c.
 *
 * Reads use vfs_list() and vfs_read_all() with the session's context and
 * privileges: SYS$HOLO is readable by every user in the access table, so
 * a later rule that hides a tape applies here too. With nobody logged in
 * the reader reads with no privilege and no home, as the least user.
 *
 * Maintenance command:
 *   holo open          posts holo_screen_start()
 *   holo list          one line per tape: i= file= kind= label= err= title=
 *   holo items         one line per item of the open tape: i= file= kind= err= title=
 *   holo pick <n>      moves the selection to row n of the shown list, then ENTER;
 *                      the index and the screen it was meant for travel in the call
 *   holo state         state= scan= screen= tapes= total= sel= entry= open= msg= pending=
 * Test builds only (UOS_TEST_HOOKS=1):
 *   holo hog           takes the heap until the largest text item does not fit,
 *                      or gives it back
 * Markers: see docs/modules/holo.md.
 */

#include <robco/alloc.h>
#include <robco/console.h>
#include <robco/input.h>
#include <robco/klibc.h>
#include <robco/timer.h>
#include <robco/uart.h>

#include "con.h"
#include "holoscan.h"
#include "holoscr.h"
#include "path.h"
#include "sess.h"
#include "sh.h"
#include "uos.h"
#include "uos_keytext.h"
#include "uos_maint.h"
#include "uos_text.h"
#include "uos_service.h"
#include "vfs.h"

/* Entries of SYS$HOLO the scan looks at: folders, loose items and others. */
#define HOLO_SCAN_MAX   64u
/* "SYS$HOLO:[.FOLDER]NAME.HTP" at its longest, with the NUL. */
#define HOLO_SPEC_SIZE  (sizeof("SYS$HOLO:[.]") + VP_NAME_MAX + VP_NAME_MAX + 1u + VP_TYPE_MAX)
/* "FOLDER/NAME.HTP" at its longest, with the NUL. */
#define HOLO_SHOW_SIZE  (HF_FILE_MAX + 1u + HF_FILE_MAX + 1u)

typedef enum {
    ST_CLOSED = 0,
    ST_SCAN,
    ST_LIST,            /* the model's tape or entry list */
    ST_LISTING,         /* reading a tape folder, one file per pass */
    ST_LOADING,
    ST_READING,
} holo_st_t;

static const char *const st_names[] = { "closed", "scan", "list", "listing", "loading",
                                        "reading" };

static struct {
    holo_st_t st;
    hs_scan_t scan;
    int scan_rc;
    uint32_t total;             /* tapes the listing found */
    uint32_t kept;              /* tapes in the list */
    uint32_t next;              /* the scan's next tape */
    vfs_entry_t ent[HOLO_SCAN_MAX];
    hf_tape_info_t tapes[HF_TAPES_MAX];
    hf_reader_t r;
    /* The listing of one tape folder. */
    vfs_entry_t fent[HS_FOLDER_FILES];
    hf_item_info_t all[HS_FOLDER_FILES];
    hf_item_info_t items[HI_ITEMS_MAX];     /* the entry list, in order */
    uint32_t nfiles, fnext, nitems;
    int list_rc;
    int listed;                 /* 1 once the folder's own listing ran */
    hi_label_t label;           /* the scan's */
    hs_list_label_t ll;         /* the open tape's, from its listing */
    int have_label;
    /* The open item. */
    char *buf;                  /* from the heap */
    uint32_t open;              /* the tape */
    uint32_t item;              /* the item, HF_NO_ITEM for a loose item */
    char msg[HF_LINE_SIZE];
    holo_done_fn done;
    void *ctx;
    unsigned posted;            /* maintenance calls not yet run */
    uint16_t closes;            /* times the screen closed: tags posted calls */
    uint16_t step;              /* tags posted steps: a cancelled one does nothing */
    char want[HF_FILE_MAX + 1]; /* holo_screen_start_tape(): the tape to open, "" for none */
} hs;

static uos_screen_t holo_screen;

/* ---- Reads ---- */

static void user_ctx(vp_ctx_t *ctx, uint32_t *privs)
{
    if (sess_vp_ctx(ctx) != 0) {
        vp_ctx_init(ctx, NULL);
    }
    *privs = sess_privs();
}

/* The spec of `file` in tape folder `folder`, or in SYS$HOLO when `folder` is NULL. */
static void spec_of(char *out, size_t size, const char *folder, const char *file)
{
    if (folder != NULL) {
        k_snprintf(out, size, "SYS$HOLO:[.%s]%s", folder, file);
    } else {
        k_snprintf(out, size, "SYS$HOLO:%s", file);
    }
}

static int read_file(const char *folder, const char *file, char **buf, size_t *len,
                     uint32_t *us)
{
    char spec[HOLO_SPEC_SIZE];
    vp_ctx_t ctx;
    uint32_t privs;
    uint64_t t0 = timer_now_us();
    int rc;

    user_ctx(&ctx, &privs);
    spec_of(spec, sizeof(spec), folder, file);
    rc = vfs_read_all(&ctx, privs, spec, NULL, HI_FILE_MAX, buf, len);
    *us = (uint32_t)(timer_now_us() - t0);
    return rc;
}

/* The item the model's open tape and item name: "TAPE/ITEM.HTP" or "NOTE.HTP". */
static void item_show(char out[HOLO_SHOW_SIZE], uint32_t tape, uint32_t item)
{
    if (item == HF_NO_ITEM) {
        k_snprintf(out, HOLO_SHOW_SIZE, "%s", hs.tapes[tape].file);
    } else {
        k_snprintf(out, HOLO_SHOW_SIZE, "%s/%s", hs.tapes[tape].file, hs.items[item].file);
    }
}

/* ---- Drawing ---- */

static void put_row(unsigned row, const char *text, unsigned attr)
{
    unsigned n = (unsigned)k_strlen(text);
    unsigned cols;

    if (!uos.fb_ok || row >= con_text_rows()) {
        return;
    }
    cols = console_cols();
    if (n > cols - 1) {
        n = cols - 1;
    }
    console_set_cursor(0, row);
    console_set_attr(attr);
    console_write(text, n);
    console_set_attr(CONSOLE_ATTR_NORMAL);
    for (; n < cols - 1; n++) {
        console_putc(' ');
    }
}

static void holo_draw(uos_screen_t *s)
{
    static char lines[HF_ROWS][HF_LINE_SIZE];
    char keys[HF_LINE_SIZE];
    unsigned i;

    (void)s;
    if (!uos.fb_ok) {
        return;
    }
    console_set_attr(CONSOLE_ATTR_NORMAL);
    console_clear();
    if (hs.st == ST_SCAN) {
        put_row(0, "UOS HOLOTAPE READER", CONSOLE_ATTR_BRIGHT);
        put_row(3, "  Scanning SYS$HOLO ...", CONSOLE_ATTR_NORMAL);
        con_status_redraw();
        return;
    }
    if (hf_layout(&hs.r, lines, HF_ROWS) != HF_OK) {
        con_status_redraw();
        return;
    }
    hs_apply(lines, hs.r.screen == HF_SCR_TAPES, hs.scan, hs.kept, hs.total, hs.msg);
    /* The footer is fixed text: hs_apply() never writes it. */
    uos_key_hint(keys, sizeof(keys), lines[HF_ROW_FOOTER], uos_kbd_named());
    uos_key_hint(lines[HF_ROW_FOOTER], HF_LINE_SIZE, keys, 0);
    for (i = 0; i < HF_ROWS; i++) {
        put_row(i, lines[i], i == 0 ? CONSOLE_ATTR_BRIGHT :
                             lines[i][0] == '>' ? CONSOLE_ATTR_INVERSE : CONSOLE_ATTR_NORMAL);
    }
    con_status_redraw();
}

/* A load result or a refusal: the message row, and the same line once on
 * the PL011, as the password game does. The loading line is progress and
 * stays on the screen only. */
static void say(const char *text)
{
    k_snprintf(hs.msg, sizeof(hs.msg), "%s", text);
    if (text[0] != '\0') {
        uos_serial_break();
        uart_puts(text);
        uart_putc('\n');
    }
}

/* ---- Scan ---- */

/* The step carries the step tag: a step left over from a closed reader or
 * a cancelled listing never runs. */
static void later(uos_call_fn fn)
{
    uos_timer_id_t id;
    void *arg = (void *)(uintptr_t)hs.step;

    if (uos_post(fn, arg) != 0 && uos_timer_start(1, 0, fn, arg, &id) != 0) {
        uos_set_error("holo");
    }
}

static int stale(void *arg, holo_st_t st)
{
    return hs.st != st || (uint16_t)(uintptr_t)arg != hs.step;
}

static void model_event(hf_event_t ev);

/* holo_screen_start_tape(): selects the wanted tape and opens it, as
 * ENTER would. A tape the list does not hold leaves the list shown. */
static void open_wanted(void)
{
    char line[HF_LINE_SIZE];
    int i;

    if (hs.want[0] == '\0') {
        return;
    }
    i = hf_tape_find(hs.tapes, hs.kept, hs.want);
    UOS_MARK("holo op=want tape=%s result=%s", hs.want, i >= 0 ? "found" : "missing");
    if (i < 0) {
        k_snprintf(line, sizeof(line), "No holotape %s", hs.want);
        hs.want[0] = '\0';
        say(line);
        return;
    }
    hs.want[0] = '\0';
    while (hs.r.sel_tape != (uint32_t)i) {
        model_event(hs.r.sel_tape < (uint32_t)i ? HF_EV_DOWN : HF_EV_UP);
    }
    model_event(HF_EV_ENTER);
}

static void scan_done(void)
{
    uint32_t i, damaged = 0, unchecked = 0;

    for (i = 0; i < hs.kept; i++) {
        unchecked += hs.tapes[i].err == HF_UNCHECKED;
        damaged += hs.tapes[i].err != HI_OK && hs.tapes[i].err != HF_UNCHECKED;
    }
    (void)hf_reader_init(&hs.r, hs.tapes, hs.kept);
    hs.st = ST_LIST;
    UOS_MARK("holo op=scan result=%s total=%u kept=%u damaged=%u unchecked=%u rc=%d",
             hs_scan_name(hs.scan), (unsigned)hs.total, (unsigned)hs.kept, (unsigned)damaged,
             (unsigned)unchecked, hs.scan_rc);
    uos_screen_dirty(&holo_screen);
    open_wanted();
}

static void scan_step(void *arg)
{
    hf_tape_info_t *ti;
    hi_text_t t;
    char *buf = NULL;
    size_t len = 0;
    uint32_t us = 0;
    int rc, hrc = HI_OK;

    if (stale(arg, ST_SCAN)) {
        return;
    }
    if (hs.next >= hs.kept) {
        scan_done();
        return;
    }
    ti = &hs.tapes[hs.next];
    if (ti->folder) {
        rc = read_file(ti->file, HS_LABEL_FILE, &buf, &len, &us);
        if (rc == VFS_OK) {
            hrc = hs_label_open(buf, len, &hs.label);
        }
        hs_folder_label(ti, rc, hrc, rc == VFS_OK && hrc == HI_OK ? &hs.label : NULL);
        UOS_MARK("holo op=tape i=%u file=%s kind=folder label=%s result=%s bytes=%u us=%u "
                 "rc=%d",
                 (unsigned)hs.next, ti->file, hs_label_name(ti), hf_err_name(ti->err),
                 (unsigned)len, (unsigned)us, rc);
    } else {
        rc = read_file(NULL, ti->file, &buf, &len, &us);
        if (rc == VFS_OK) {
            ti->err = hi_text_open(buf, len, &t);
            if (ti->err == HI_OK) {
                k_snprintf(ti->title, sizeof(ti->title), "%s", t.title);
            }
        } else {
            ti->err = hs_read_err(rc);
        }
        UOS_MARK("holo op=tape i=%u file=%s kind=item result=%s bytes=%u us=%u rc=%d",
                 (unsigned)hs.next, ti->file, hf_err_name(ti->err), (unsigned)len,
                 (unsigned)us, rc);
    }
    vfs_free(buf);
    hs.next++;
    later(scan_step);
}

static void scan_begin(void)
{
    vp_ctx_t ctx;
    uint32_t privs;
    size_t count = 0, total = 0, i;
    uint32_t found = 0;

    user_ctx(&ctx, &privs);
    hs.scan_rc = vfs_list(&ctx, privs, "SYS$HOLO:*.*", hs.ent, HOLO_SCAN_MAX, &count, &total);
    hs.kept = 0;
    for (i = 0; hs.scan_rc == VFS_OK && i < count; i++) {
        hf_tape_info_t t;

        if (hs_tape_of(&hs.ent[i], &t)) {
            found++;
            if (hs.kept < HF_TAPES_MAX) {
                hs.tapes[hs.kept++] = t;
            }
        }
    }
    /* Entries past the window are not looked at: they count as tapes. */
    if (hs.scan_rc == VFS_OK && total > count) {
        found += (uint32_t)(total - count);
    }
    hs.scan = hs_scan_result(hs.scan_rc, found);
    if (hs.scan != HS_SCAN_LIST) {
        hs.kept = 0;
        found = 0;
    }
    hs.total = found;
    hs.next = 0;
    hs.st = ST_SCAN;
    uos_screen_dirty(&holo_screen);
    later(scan_step);
}

/* ---- The listing of a tape folder ---- */

static void list_end(const char *result)
{
    static hi_file_t files[HS_FOLDER_FILES];
    uint32_t out[HI_ITEMS_MAX], nout = 0, left = 0, i, damaged = 0, other = 0;
    const char *tape = hs.tapes[hs.open].file;

    for (i = 0; i < hs.nfiles; i++) {
        files[i].name = hs.all[i].file;
        files[i].kind = hs.all[i].kind;
    }
    (void)hi_order(files, hs.nfiles, hs.have_label ? &hs.ll.label : NULL, out, &nout, &left);
    for (i = 0; i < nout; i++) {
        hs.items[i] = hs.all[out[i]];
        other += hs.items[i].kind != RIMG_HOLO_TEXT;
        damaged += hs.items[i].kind == RIMG_HOLO_TEXT && hs.items[i].err != HI_OK &&
                   hs.items[i].err != HF_UNCHECKED;
    }
    hs.nitems = nout;
    UOS_MARK("holo op=items tape=%s result=%s total=%u shown=%u damaged=%u other=%u left=%u "
             "rc=%d",
             tape, result, (unsigned)hs.nfiles, (unsigned)nout, (unsigned)damaged,
             (unsigned)other, (unsigned)left, hs.list_rc);
    /* The label just read wins over what the scan saw. */
    hs_list_label_apply(&hs.ll, &hs.tapes[hs.open]);
    hs.st = ST_LIST;
    hs.msg[0] = '\0';
    (void)hf_reader_listed(&hs.r, hs.items, hs.nitems);
    uos_screen_dirty(&holo_screen);
}

static void list_fail(void)
{
    hs_load_t res = hs_load_result(hs.list_rc, HI_OK);

    UOS_MARK("holo op=items tape=%s result=%s total=0 shown=0 damaged=0 other=0 left=0 rc=%d",
             hs.tapes[hs.open].file, hs_load_name(res), hs.list_rc);
    hs.st = ST_LIST;
    say(hs_load_text(res));
    uos_screen_dirty(&holo_screen);
}

static void list_step(void *arg)
{
    const char *tape = hs.tapes[hs.open].file;
    hf_item_info_t *it;
    char spec[HOLO_SPEC_SIZE];
    char *buf = NULL;
    size_t len = 0, count = 0, total = 0;
    uint32_t us = 0;
    vp_ctx_t ctx;
    uint32_t privs;
    int rc;

    if (stale(arg, ST_LISTING)) {
        return;
    }
    if (!hs.listed) {
        hs.listed = 1;
        user_ctx(&ctx, &privs);
        spec_of(spec, sizeof(spec), tape, "*.HTP");
        hs.list_rc = vfs_list(&ctx, privs, spec, hs.fent, HS_FOLDER_FILES, &count, &total);
        if (hs.list_rc == VFS_E_NOFILES || hs.list_rc == VFS_E_NOTFOUND) {
            count = 0;
        } else if (hs.list_rc != VFS_OK) {
            list_fail();
            return;
        }
        hs.nfiles = (uint32_t)count;
        later(list_step);
        return;
    }
    if (hs.fnext >= hs.nfiles) {
        list_end(hs.nfiles == 0 ? "empty" : "list");
        return;
    }
    it = &hs.all[hs.fnext];
    {
        char file[HF_FILE_MAX + 1];

        k_snprintf(file, sizeof(file), "%.8s.%.3s", hs.fent[hs.fnext].name,
                   hs.fent[hs.fnext].type);
        rc = read_file(tape, file, &buf, &len, &us);
        hs_item_of(it, file, rc, buf, len);
    }
    if (hs_list_label_read(&hs.ll, it->file, rc, buf, len)) {
        hs.have_label = 1;
    }
    vfs_free(buf);
    UOS_MARK("holo op=item tape=%s file=%s kind=%u result=%s bytes=%u rc=%d", tape, it->file,
             (unsigned)it->kind, hf_err_name(it->err), (unsigned)len, rc);
    hs.fnext++;
    later(list_step);
}

/* ---- The model's actions ---- */

static void close_item(void)
{
    char show[HOLO_SHOW_SIZE];

    if (hs.buf != NULL) {
        item_show(show, hs.open, hs.item);
        UOS_MARK("holo op=close file=%s", show);
        vfs_free(hs.buf);
        hs.buf = NULL;
    }
}

static void act(const hf_action_t *a);

static void pager_done(int result, void *ctx)
{
    hf_action_t a;

    (void)result;
    (void)ctx;
    if (hs.st != ST_READING) {
        return;
    }
    hs.st = ST_LIST;
    (void)hf_reader_event(&hs.r, HF_EV_BACK, &a);
    act(&a);
    uos_screen_dirty(&holo_screen);
}

static void load_step(void *arg)
{
    char show[HOLO_SHOW_SIZE];
    hf_action_t a;
    size_t len = 0;
    uint32_t us = 0, t0 = uos_ticks();
    hs_load_t res;
    char *buf = NULL;
    int rc, hrc = HI_OK, *err;
    char *title;
    const char *file;

    if (stale(arg, ST_LOADING)) {
        return;
    }
    if (hs.item == HF_NO_ITEM) {
        file = hs.tapes[hs.open].file;
        rc = read_file(NULL, file, &buf, &len, &us);
        err = &hs.tapes[hs.open].err;
        title = hs.tapes[hs.open].title;
    } else {
        file = hs.items[hs.item].file;
        rc = read_file(hs.tapes[hs.open].file, file, &buf, &len, &us);
        err = &hs.items[hs.item].err;
        title = hs.items[hs.item].title;
    }
    a.kind = HF_ACT_NONE;
    if (rc == VFS_OK) {
        hrc = hf_reader_loaded(&hs.r, buf, len, &a);
    } else {
        hrc = hs_read_err(rc);
    }
    res = hs_load_result(rc, hrc);
    item_show(show, hs.open, hs.item);
    UOS_MARK("holo op=load file=%s result=%s why=%s bytes=%u us=%u ticks=%u", show,
             hs_load_name(res), rc == VFS_OK ? hf_err_name(hrc) : vfs_strerror(rc),
             (unsigned)len, (unsigned)us, (unsigned)(uos_ticks() - t0));
    hs.st = ST_LIST;
    say(hs_load_text(res));
    if (res == HS_LOAD_OK) {
        hs.buf = buf;
        /* An item the scan or the listing could not read is checked now. */
        if (*err == HF_UNCHECKED) {
            hi_text_t t;

            *err = HI_OK;
            if (hi_text_open(buf, len, &t) == HI_OK) {
                k_snprintf(title, HI_TITLE_MAX + 1u, "%s", t.title);
            }
        }
        act(&a);
    } else {
        vfs_free(buf);
        if (res == HS_LOAD_DAMAGED) {
            *err = hrc;
        }
    }
    uos_screen_dirty(&holo_screen);
}

static void begin(holo_st_t st, const char *what, uos_call_fn fn)
{
    hs.st = st;
    hs_loading_text(what, hs.msg, sizeof(hs.msg));
    uos_screen_dirty(&holo_screen);
    /* The draw runs before the next pass: the loading line shows while
     * the read holds the loop. */
    later(fn);
}

static void act(const hf_action_t *a)
{
    char show[HOLO_SHOW_SIZE];
    int rc;

    switch (a->kind) {
    case HF_ACT_LIST:
        hs.open = a->tape;
        hs.listed = 0;
        hs.have_label = 0;
        hs_list_label_init(&hs.ll);
        hs.nfiles = hs.fnext = hs.nitems = 0;
        hs.list_rc = VFS_OK;
        begin(ST_LISTING, hs.tapes[a->tape].file, list_step);
        break;
    case HF_ACT_LOAD:
        hs.open = a->tape;
        hs.item = a->item;
        item_show(show, hs.open, hs.item);
        begin(ST_LOADING, show, load_step);
        break;
    case HF_ACT_REFUSED:
    case HF_ACT_FOREIGN:
        item_show(show, a->tape, a->item);
        say(a->kind == HF_ACT_FOREIGN ? HS_FOREIGN_TEXT : hs_load_text(HS_LOAD_DAMAGED));
        UOS_MARK("holo op=load file=%s result=%s", show,
                 a->kind == HF_ACT_FOREIGN ? "foreign" : "refused");
        break;
    case HF_ACT_SHOW:
        rc = con_page_text(&holo_screen, a->title, a->text, a->len, pager_done, NULL);
        UOS_MARK("holo op=show tape=%s entry=%u bytes=%u rc=%d", hs.tapes[hs.open].file,
                 (unsigned)(a->item == HF_NO_ITEM ? 0 : a->item + 1), (unsigned)a->len, rc);
        if (rc == 0) {
            hs.st = ST_READING;
        } else {
            hf_action_t b;

            (void)hf_reader_event(&hs.r, HF_EV_BACK, &b);
            close_item();
            say(hs_load_text(HS_LOAD_NOMEM));
        }
        break;
    case HF_ACT_CLOSE:
        close_item();
        break;
    case HF_ACT_UNLIST:
        hs.nitems = 0;
        break;
    case HF_ACT_EXIT:
        (void)uos_screen_pop(&holo_screen);
        break;
    default:
        break;
    }
}

static void model_event(hf_event_t ev)
{
    hf_action_t a;

    if (hs.st == ST_LISTING && ev == HF_EV_BACK) {
        /* BACK while a tape lists: the pending step does nothing and the
         * model never left the tape list. */
        hs.step++;
        UOS_MARK("holo op=items tape=%s result=back total=%u shown=0 damaged=0 other=0 "
                 "left=0 rc=%d",
                 hs.tapes[hs.open].file, (unsigned)hs.fnext, hs.list_rc);
        hs.st = ST_LIST;
        hs.msg[0] = '\0';
        uos_screen_dirty(&holo_screen);
        return;
    }
    if (hs.st != ST_LIST) {
        return;
    }
    hs.msg[0] = '\0';
    if (hf_reader_event(&hs.r, ev, &a) == HF_OK) {
        act(&a);
    }
    if (hs.st != ST_CLOSED) {
        uos_screen_dirty(&holo_screen);
    }
}

/* ---- The screen ---- */

static void holo_enter(uos_screen_t *s)
{
    (void)s;
    UOS_MARK("holo op=open");
    scan_begin();
}

static void holo_leave(uos_screen_t *s)
{
    holo_done_fn done = hs.done;
    void *ctx = hs.ctx;

    (void)s;
    close_item();
    hs.st = ST_CLOSED;
    hs.closes++;
    hs.step++;
    hs.nitems = 0;
    hs.done = NULL;
    hs.msg[0] = '\0';
    hs.want[0] = '\0';
    UOS_MARK("holo op=exit");
    if (done != NULL) {
        done(ctx);
    }
}

static int holo_event(uos_screen_t *s, const uos_event_t *ev)
{
    hf_event_t hev;

    (void)s;
    if (ev->type == UOS_EV_KEY && hs_key(ev->code, ev->value, &hev)) {
        model_event(hev);
    }
    return ev->type == UOS_EV_KEY || ev->type == UOS_EV_CHAR;
}

static uos_screen_t holo_screen = {
    .name = "holo",
    .enter = holo_enter,
    .leave = holo_leave,
    .event = holo_event,
    .draw = holo_draw,
    .full = 1,
};

int holo_screen_start(holo_done_fn done, void *ctx)
{
    return holo_screen_start_tape(NULL, done, ctx);
}

int holo_screen_start_tape(const char *tape, holo_done_fn done, void *ctx)
{
    if (hs.st != ST_CLOSED) {
        return HOLO_ERR_BUSY;
    }
    if (tape != NULL && tape[0] != '\0' && hf_tape_name(tape, hs.want) != 0) {
        return HOLO_ERR_NAME;
    }
    if (tape == NULL || tape[0] == '\0') {
        hs.want[0] = '\0';
    }
    hs.done = done;
    hs.ctx = ctx;
    hs.msg[0] = '\0';
    if (uos_screen_push(&holo_screen) != 0) {
        hs.want[0] = '\0';
        hs.done = NULL;
        return HOLO_ERR_SCREEN;
    }
    return 0;
}

int holo_screen_active(void)
{
    return hs.st != ST_CLOSED;
}

/* ---- The maintenance command ---- */

static void post_open(void *arg)
{
    int rc;

    (void)arg;
    hs.posted--;
    rc = holo_screen_start(NULL, NULL);
    if (rc != 0) {
        UOS_MARK("holo result=%s", rc == HOLO_ERR_BUSY ? "busy" : "screen");
    }
}

/* The index and the screen's close count travel in the argument: two picks
 * posted back to back each keep their own, and a pick meant for a reader
 * that has closed since does nothing. */
static void post_pick(void *arg)
{
    uintptr_t v = (uintptr_t)arg;
    uint32_t want = (uint32_t)(v & 0xffffu), *sel, n;

    hs.posted--;
    if ((uint16_t)(v >> 16) != hs.closes || hs.st == ST_CLOSED) {
        UOS_MARK("holo result=gone");
        return;
    }
    if (hs.st != ST_LIST) {
        UOS_MARK("holo result=busy");
        return;
    }
    /* A covered reader takes no pick: its pager would open over the
     * screen on top. */
    if (!uos_screen_on_top(&holo_screen)) {
        UOS_MARK("holo result=covered");
        return;
    }
    sel = hs.r.screen == HF_SCR_TAPES ? &hs.r.sel_tape : &hs.r.sel_entry;
    n = hs.r.screen == HF_SCR_TAPES ? hs.r.ntapes : hs.r.nitems;
    if (want >= n) {
        UOS_MARK("holo result=range");
        return;
    }
    while (*sel != want) {
        model_event(*sel < want ? HF_EV_DOWN : HF_EV_UP);
    }
    model_event(HF_EV_ENTER);
}

static int post(uos_call_fn fn, void *arg)
{
    if (uos_post(fn, arg) != 0) {
        return uos_maint_fail("full");
    }
    hs.posted++;
    return 0;
}

#if defined(UOS_TEST_HOOKS) && UOS_TEST_HOOKS
/* Test builds only: the nm test proves the shipped image has none of this.
 * Each block holds the next one's address in its first word. */
static void *hog_list;

static void __attribute__((noinline)) uos_test_holo_hog(void)
{
    k_heap_stats_t st;
    void *p;
    size_t n;

    if (hog_list != NULL) {
        while (hog_list != NULL) {
            p = hog_list;
            hog_list = *(void **)p;
            k_free(p);
        }
        uos_maint_reply("hog freed");
        return;
    }
    for (;;) {
        k_heap_stats(&st);
        /* Below RIMG_TEXT_MAX: the largest text item never fits. */
        if (st.largest_free < RIMG_TEXT_MAX) {
            break;
        }
        n = st.largest_free - RIMG_TEXT_MAX / 2;
        p = k_malloc(n);
        if (p == NULL) {
            break;
        }
        *(void **)p = hog_list;
        hog_list = p;
    }
    uos_maint_reply("hog largest_free=%u", (unsigned)st.largest_free);
}
#endif

static void cmd_state(void)
{
    char show[HOLO_SHOW_SIZE];

    if (hs.buf != NULL) {
        item_show(show, hs.open, hs.item);
    } else {
        k_snprintf(show, sizeof(show), "none");
    }
    uos_maint_reply("holo state=%s scan=%s screen=%s tapes=%u total=%u sel=%u entry=%u "
                    "open=%s msg=%s pending=%u",
                    st_names[hs.st], hs_scan_name(hs.scan),
                    hs.st == ST_CLOSED || hs.st == ST_SCAN ? "none" :
                    hs.r.screen == HF_SCR_TAPES ? "tapes" :
                    hs.r.screen == HF_SCR_ENTRIES ? "entries" : "reading",
                    (unsigned)hs.kept, (unsigned)hs.total, (unsigned)hs.r.sel_tape,
                    (unsigned)hs.r.sel_entry, show, hs.msg[0] != '\0' ? "yes" : "none",
                    uos_input_pending() + hs.posted +
                        (hs.st == ST_SCAN || hs.st == ST_LOADING || hs.st == ST_LISTING ? 1u
                                                                                         : 0u));
}

static int cmd_holo(int argc, char **argv)
{
    char word[HI_TITLE_MAX * 3 + 1];
    uint32_t i;

    if (argc == 1 && k_strcmp(argv[0], "state") == 0) {
        cmd_state();
        return 0;
    }
    if (argc == 1 && k_strcmp(argv[0], "list") == 0) {
        for (i = 0; hs.st != ST_CLOSED && hs.st != ST_SCAN && i < hs.kept; i++) {
            uos_quote_word(hs.tapes[i].title, word, sizeof(word));
            uos_maint_reply("tape i=%u file=%s kind=%s label=%s err=%s title=%s", (unsigned)i,
                            hs.tapes[i].file, hs.tapes[i].folder ? "folder" : "item",
                            hs.tapes[i].folder ? hs_label_name(&hs.tapes[i]) : "-",
                            hf_err_name(hs.tapes[i].err), word[0] != '\0' ? word : "-");
        }
        return 0;
    }
    if (argc == 1 && k_strcmp(argv[0], "items") == 0) {
        for (i = 0; hs.st != ST_CLOSED && hs.st != ST_SCAN && hs.r.items != NULL &&
                    i < hs.r.nitems;
             i++) {
            uos_quote_word(hs.items[i].title, word, sizeof(word));
            uos_maint_reply("item i=%u file=%s kind=%u err=%s title=%s", (unsigned)i,
                            hs.items[i].file, (unsigned)hs.items[i].kind,
                            hf_err_name(hs.items[i].err), word[0] != '\0' ? word : "-");
        }
        return 0;
    }
    if (uos.phase != UOS_PHASE_READY) {
        return uos_maint_fail("not ready");
    }
#if defined(UOS_TEST_HOOKS) && UOS_TEST_HOOKS
    if (argc == 1 && k_strcmp(argv[0], "hog") == 0) {
        uos_test_holo_hog();
        return 0;
    }
#endif
    if (argc == 1 && k_strcmp(argv[0], "open") == 0) {
        return post(post_open, NULL);
    }
    if (argc == 2 && k_strcmp(argv[0], "pick") == 0) {
        uint32_t n;

        if (uos_dec_u32(argv[1], HF_TAPES_MAX, &n) != 0) {
            return uos_maint_fail("usage holo pick <n>");
        }
        return post(post_pick, (void *)(((uintptr_t)hs.closes << 16) | n));
    }
    return uos_maint_fail("usage holo open|list|items|pick <n>|state");
}

/* ---- RUN HOLOTAPE and the HOLOTAPE verb ---- */

static char prog_tape[HF_FILE_MAX + 1];  /* from hf_tape_name(), "" for none */
static int prog_posted;

static void push_program(int live)
{
    int rc;

    prog_posted = 0;
    if (!live) {
        return;
    }
    rc = holo_screen_start_tape(prog_tape, NULL, NULL);
    UOS_MARK("holo op=program tape=%s rc=%d", prog_tape[0] != '\0' ? prog_tape : "-", rc);
}

/*
 * The HOLOTAPE program, `args` the tape name or "". As RUN TERMINAL, the
 * run ends at once and the push is posted after it: the shell owes only
 * its prompt while the reader covers it, and shows it when BACK closes
 * the reader.
 */
static int prog_start(const char *args, sh_prog_done_fn done, void *tag)
{
    if (holo_screen_active() || prog_posted) {
        return 1;
    }
    if (args != NULL && args[0] != '\0') {
        if (hf_tape_name(args, prog_tape) != 0) {
            return SH_PROG_IVSPEC;
        }
    } else {
        prog_tape[0] = '\0';
    }
    if (sh_program_post(push_program) != 0) {
        return 1;
    }
    prog_posted = 1;
    done(tag, 0, NULL);
    return 0;
}

static int holo_svc_init(void)
{
    int rc = uos_maint_register("holo", cmd_holo, "the holotape reader: open list items pick state");

    if (rc != 0) {
        return rc;
    }
    return sh_program_register("HOLOTAPE", prog_start);
}

static void holo_svc_shutdown(int why)
{
    (void)why;
}

const uos_service_t uos_svc_holo = { "holo", holo_svc_init, NULL, holo_svc_shutdown };
