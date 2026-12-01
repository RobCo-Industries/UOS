/*
 * The two knobs beside the screen: the volume and the brightness. Pure:
 * src/kernel/knobs.c. The boot step in main.c adds them as dials of the
 * library's GPIO input backend, and the levels service in svc_levels.c
 * reads their totals and keeps the two levels in /UOS/UOS.SET.
 *
 * The pins are those of the board support spec, "Terminal knobs".
 * UOS.CFG [input] knobs turns both on. They are off by default.
 */
#ifndef UOS_KNOBS_H
#define UOS_KNOBS_H

#include <stddef.h>
#include <stdint.h>

#define UOS_KNOBS               2       /* dial 0: the volume. dial 1: the brightness */
#define UOS_KNOB_STEP           5       /* level steps per detent */
#define UOS_KNOB_PER_DETENT     4       /* transitions per detent of the encoder */
#define UOS_KNOB_STORE_MS       3000    /* quiet time after the last change, then the write */
#define UOS_SET_PATH            "/UOS/UOS.SET"
#define UOS_SET_FILE_MAX        128     /* bytes of UOS.SET read */
#define UOS_SET_TEXT_MAX        48      /* the text of a store, with its end */

typedef struct {
    unsigned pin_a, pin_b;              /* BCM GPIO numbers of the two signals */
} uos_knob_pins_t;

/* The two knobs, in dial order: { 23, 24 }, { 16, 19 }. */
extern const uos_knob_pins_t uos_knob_pins[UOS_KNOBS];

/* Bit n set for each knob pin n. */
uint32_t uos_knobs_mask(void);

/* The boot step's results. */
#define UOS_KNOBS_R_ON          0
#define UOS_KNOBS_R_OFF         1
#define UOS_KNOBS_R_ERROR       2

/*
 * The result from the setting and the first failing library code `rc` of
 * the step's adds and its start, 0 when none failed. A setting of 0 gives
 * OFF whatever the code.
 */
int uos_knobs_result(int setting, int rc);
/* "on", "off", "error"; "unknown" otherwise. */
const char *uos_knobs_result_name(int result);

/* One knob: the dial total at the last look. */
typedef struct {
    int32_t seen;
} uos_knob_t;

/* `seen` is 0, the total input_init() gives, so a turn during the boot counts. */
void uos_knob_init(uos_knob_t *k);
/* The steps since the last look, right across the wrap of the total. */
int32_t uos_knob_net(uos_knob_t *k, int32_t total);
/* level + net * UOS_KNOB_STEP, kept inside lo to hi. Never wraps. */
unsigned uos_knob_move(unsigned level, int32_t net, unsigned lo, unsigned hi);

/*
 * The text of UOS.SET: "[knobs]", "volume = <n>", "brightness = <n>", each
 * line ended by a line feed. Returns the length, or -1 when `size` is too
 * small.
 */
int uos_knob_store_format(char *buf, size_t size, unsigned volume, unsigned brightness);
/*
 * Reads a whole UOS.SET: the one section "knobs" and the keys "volume" and
 * "brightness" once each, inside their ranges. Returns 0, or -1 for any
 * other text, and then leaves both values.
 */
int uos_knob_store_parse(const char *text, size_t len, unsigned *volume, unsigned *brightness);

/* When to write UOS.SET. */
typedef struct {
    int have;                   /* the card holds `volume` and `brightness` */
    unsigned volume, brightness;
    unsigned last[UOS_KNOBS];   /* the levels at the last look */
    uint32_t changed;           /* the tick of the last change */
    int waiting;                /* a change waits for its write */
} uos_knob_store_t;

/* `have` with the levels the card holds; else the levels in use. */
void uos_knob_store_init(uos_knob_store_t *s, int have, unsigned volume, unsigned brightness);
/*
 * One look with the tick count and the levels in use. Returns 1 when the
 * levels changed, then stayed for `wait` ticks, and differ from what the
 * card holds: write now. Else 0.
 */
int uos_knob_store_look(uos_knob_store_t *s, uint32_t now, uint32_t wait, unsigned volume,
                        unsigned brightness);
/* After the write: with `ok` the card holds the last levels. Nothing waits. */
void uos_knob_store_done(uos_knob_store_t *s, int ok);

#endif
