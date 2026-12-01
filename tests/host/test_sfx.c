/* Host tests of src/sfx/sfxrules.c and the generated src/sfx/sfx_table.c. */
#include <stdint.h>
#include <string.h>

#include "rc_test.h"

#include "hack.h"
#include "sfx_table.h"
#include "sfxrules.h"

/* The first 32 keys from seed 1: a for key_a, b for key_b. */
#define PICKS "aabbbbabaabbaabbbbbaaabbbabbaaab"

static uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t c = 0xffffffffu;
    size_t i;
    int k;

    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8; k++) {
            c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
        }
    }
    return ~c;
}

TEST(sfx_pick_sequence)
{
    sfx_pick_t p;
    char got[sizeof(PICKS)];
    unsigned i;

    sfx_pick_init(&p);
    for (i = 0; i < sizeof(PICKS) - 1; i++) {
        unsigned id = sfx_pick_key(&p);

        CHECK(id == UOS_SFX_ID_KEY_A || id == UOS_SFX_ID_KEY_B);
        got[i] = id == UOS_SFX_ID_KEY_A ? 'a' : 'b';
    }
    got[i] = 0;
    CHECK_STR(got, PICKS);
    /* A new init starts the same sequence again. */
    sfx_pick_init(&p);
    CHECK_EQ(sfx_pick_key(&p), UOS_SFX_ID_KEY_A);
}

static void table(unsigned id, const uint8_t *data, size_t len, uint32_t crc, int loop)
{
    const sfx_sound_t *s = sfx_sound(id);

    CHECK(s != NULL);
    CHECK(s->data == data);
    CHECK_EQ(s->len, len);
    CHECK_EQ(s->loop, loop);
    CHECK_EQ(crc32(s->data, s->len), crc);
}

TEST(sfx_tables_match_header)
{
    CHECK_EQ(UOS_SFX_RATE_HZ, 37500u);
    table(UOS_SFX_ID_KEY_A, uos_sfx_key_a, UOS_SFX_KEY_A_LEN, UOS_SFX_KEY_A_CRC32,
          UOS_SFX_KEY_A_LOOP);
    table(UOS_SFX_ID_KEY_B, uos_sfx_key_b, UOS_SFX_KEY_B_LEN, UOS_SFX_KEY_B_CRC32,
          UOS_SFX_KEY_B_LOOP);
    table(UOS_SFX_ID_CHAR_SCROLL, uos_sfx_char_scroll, UOS_SFX_CHAR_SCROLL_LEN,
          UOS_SFX_CHAR_SCROLL_CRC32, UOS_SFX_CHAR_SCROLL_LOOP);
    table(UOS_SFX_ID_PASS_GOOD, uos_sfx_pass_good, UOS_SFX_PASS_GOOD_LEN,
          UOS_SFX_PASS_GOOD_CRC32, UOS_SFX_PASS_GOOD_LOOP);
    table(UOS_SFX_ID_PASS_BAD, uos_sfx_pass_bad, UOS_SFX_PASS_BAD_LEN, UOS_SFX_PASS_BAD_CRC32,
          UOS_SFX_PASS_BAD_LOOP);
    table(UOS_SFX_ID_FAN, uos_sfx_fan, UOS_SFX_FAN_LEN, UOS_SFX_FAN_CRC32, UOS_SFX_FAN_LOOP);
    CHECK(sfx_sound(UOS_SFX_ID_COUNT) == NULL);
}

/* Each table's loudest sample sits exactly its peak from 128. */
TEST(sfx_tables_peaks)
{
    static const unsigned peaks[UOS_SFX_ID_COUNT] = {
        UOS_SFX_KEY_A_PEAK, UOS_SFX_KEY_B_PEAK, UOS_SFX_CHAR_SCROLL_PEAK,
        UOS_SFX_PASS_GOOD_PEAK, UOS_SFX_PASS_BAD_PEAK, UOS_SFX_FAN_PEAK,
    };
    unsigned id;

    for (id = 0; id < UOS_SFX_ID_COUNT; id++) {
        const sfx_sound_t *s = sfx_sound(id);
        unsigned top = 0;
        size_t i;

        for (i = 0; i < s->len; i++) {
            unsigned d = s->data[i] >= 128 ? s->data[i] - 128u : 128u - s->data[i];

            top = d > top ? d : top;
        }
        CHECK_EQ(top, peaks[id]);
    }
}

/* One sound over a loop never clips: the loudest one-shot plus the
 * loudest loop stays within 127 steps of the midpoint. */
TEST(sfx_sum_fits)
{
    unsigned shot = 0, loop = 0, id;
    static const unsigned peaks[UOS_SFX_ID_COUNT] = {
        UOS_SFX_KEY_A_PEAK, UOS_SFX_KEY_B_PEAK, UOS_SFX_CHAR_SCROLL_PEAK,
        UOS_SFX_PASS_GOOD_PEAK, UOS_SFX_PASS_BAD_PEAK, UOS_SFX_FAN_PEAK,
    };

    for (id = 0; id < UOS_SFX_ID_COUNT; id++) {
        unsigned *top = sfx_sound(id)->loop ? &loop : &shot;

        *top = peaks[id] > *top ? peaks[id] : *top;
    }
    CHECK(loop > 0);
    CHECK(shot + loop <= 127u);
}

/* A fake driver for the rest gate. A ramp plays while `playing`; a call
 * to rest_mid() starts one unless one has ended or `rc` is set. */
static struct {
    int playing, ended, rc, calls, stops;
} drv;

static int fake_rest_mid(void)
{
    drv.calls++;
    if (drv.rc || drv.ended) {
        return drv.rc;
    }
    drv.playing = 1;
    return 0;
}

static int fake_busy(void)
{
    return drv.playing;
}

static void fake_stop(void)
{
    drv.stops++;
    drv.playing = 0;
}

static const sfx_rest_ops_t fake = { fake_rest_mid, fake_busy, fake_stop };

static void gate_start(sfx_rest_t *r)
{
    memset(&drv, 0, sizeof(drv));
    CHECK_EQ(fake_rest_mid(), 0);
    sfx_rest_init(r);
}

/* While the ramp plays nothing passes; once it ends the gate opens. */
TEST(sfx_rest_waits_for_the_ramp)
{
    sfx_rest_t r;

    gate_start(&r);
    CHECK_EQ(sfx_rest_ready(&r, &fake), 0);
    CHECK_EQ(drv.calls, 1);
    drv.playing = 0;
    drv.ended = 1;
    CHECK_EQ(sfx_rest_ready(&r, &fake), 1);
    CHECK_EQ(sfx_rest_ready(&r, &fake), 1);
    CHECK_EQ(drv.calls, 2);
}

/* A cut ramp: the gate starts one more and opens when that one ends. */
TEST(sfx_rest_retries_a_cut_ramp)
{
    sfx_rest_t r;

    gate_start(&r);
    drv.playing = 0;
    CHECK_EQ(sfx_rest_ready(&r, &fake), 0);
    CHECK_EQ(drv.playing, 1);
    CHECK_EQ(sfx_rest_ready(&r, &fake), 0);
    drv.playing = 0;
    drv.ended = 1;
    CHECK_EQ(sfx_rest_ready(&r, &fake), 1);
    CHECK_EQ(drv.stops, 0);
}

/* The retry cut too: the gate stops the third ramp it started and stays shut. */
TEST(sfx_rest_shuts_after_one_retry)
{
    sfx_rest_t r;

    gate_start(&r);
    drv.playing = 0;
    CHECK_EQ(sfx_rest_ready(&r, &fake), 0);
    drv.playing = 0;
    CHECK_EQ(sfx_rest_ready(&r, &fake), 0);
    CHECK_EQ(drv.stops, 1);
    CHECK_EQ(drv.playing, 0);
    drv.ended = 1;
    CHECK_EQ(sfx_rest_ready(&r, &fake), 0);
    CHECK_EQ(drv.calls, 3);
}

/* A refused retry counts as the retry; a second refusal shuts the gate. */
TEST(sfx_rest_refused_retry)
{
    sfx_rest_t r;

    gate_start(&r);
    drv.playing = 0;
    drv.rc = -3;
    CHECK_EQ(sfx_rest_ready(&r, &fake), 0);
    CHECK_EQ(sfx_rest_ready(&r, &fake), 0);
    CHECK_EQ(r.shut, 1);
    CHECK_EQ(drv.stops, 0);
    drv.rc = 0;
    drv.ended = 1;
    CHECK_EQ(sfx_rest_ready(&r, &fake), 0);
}

/* char_scroll starts at most once per 30 ms: 29 ms after a start is
 * refused, 30 and 31 pass. The first move always passes. */
TEST(sfx_gap_boundaries)
{
    sfx_gap_t g;

    CHECK_EQ(SFX_SCROLL_GAP_MS, 30u);
    sfx_gap_init(&g);
    CHECK_EQ(sfx_gap_pass(&g, 0), 1);
    CHECK_EQ(sfx_gap_pass(&g, 29), 0);
    CHECK_EQ(sfx_gap_pass(&g, 30), 1);
    CHECK_EQ(sfx_gap_pass(&g, 59), 0);
    CHECK_EQ(sfx_gap_pass(&g, 61), 1);
    CHECK_EQ(sfx_gap_pass(&g, 61), 0);
    sfx_gap_init(&g);
    CHECK_EQ(sfx_gap_pass(&g, 5000), 1);
    CHECK_EQ(sfx_gap_pass(&g, 5031), 1);
}

/* The millisecond clock wraps at 2^32: only the difference counts. */
TEST(sfx_gap_wraps)
{
    sfx_gap_t g;

    sfx_gap_init(&g);
    CHECK_EQ(sfx_gap_pass(&g, 0xfffffff0u), 1);
    CHECK_EQ(sfx_gap_pass(&g, 0x0000000cu), 0);     /* 28 ms later */
    CHECK_EQ(sfx_gap_pass(&g, 0x0000000du), 0);     /* 29 ms */
    CHECK_EQ(sfx_gap_pass(&g, 0x0000000eu), 1);     /* 30 ms */
    sfx_gap_init(&g);
    CHECK_EQ(sfx_gap_pass(&g, 0xffffffffu), 1);
    CHECK_EQ(sfx_gap_pass(&g, 0x0000001eu), 1);     /* 31 ms */
}

/* A char_scroll the lane drops does not start the gap: a move one tick
 * later sounds. One that played starts it. */
TEST(sfx_gap_dropped_scroll)
{
    sfx_gap_t g;
    sfx_lane_t l;

    sfx_gap_init(&g);
    sfx_lane_init(&l);
    sfx_lane_took(&l, UOS_SFX_ID_PASS_GOOD, 7);
    /* Tick 7 at 70 ms: the result waits, the scroll is dropped. */
    CHECK_EQ(sfx_gap_open(&g, 70), 1);
    CHECK_EQ(sfx_lane_may(&l, UOS_SFX_ID_CHAR_SCROLL, 7), 0);
    /* Tick 8 at 80 ms: nothing stands in the way. */
    CHECK_EQ(sfx_gap_open(&g, 80), 1);
    CHECK_EQ(sfx_lane_may(&l, UOS_SFX_ID_CHAR_SCROLL, 8), 1);
    sfx_lane_took(&l, UOS_SFX_ID_CHAR_SCROLL, 8);
    sfx_gap_mark(&g, 80);
    CHECK_EQ(sfx_gap_open(&g, 90), 0);
    CHECK_EQ(sfx_gap_open(&g, 109), 0);
    CHECK_EQ(sfx_gap_open(&g, 110), 1);
}

/* A peek does not step the pick: a dropped key keeps the order of the
 * keys that sound. */
TEST(sfx_pick_dropped_key)
{
    sfx_pick_t p;
    char got[sizeof(PICKS)];
    unsigned i;

    sfx_pick_init(&p);
    for (i = 0; i < sizeof(PICKS) - 1; i++) {
        unsigned id = sfx_pick_peek(&p);

        /* A dropped key: peeked twice, never taken. */
        CHECK_EQ(sfx_pick_peek(&p), id);
        sfx_pick_take(&p);
        got[i] = id == UOS_SFX_ID_KEY_A ? 'a' : 'b';
    }
    got[i] = 0;
    CHECK_STR(got, PICKS);
}

/* One SELECT, one sound. */
TEST(sfx_hack_one_sound)
{
    CHECK_EQ(sfx_hack_sound(HK_EV_WIN), UOS_SFX_ID_PASS_GOOD);
    CHECK_EQ(sfx_hack_sound(HK_EV_DENIED), UOS_SFX_ID_PASS_BAD);
    CHECK_EQ(sfx_hack_sound(HK_EV_LOCKOUT), UOS_SFX_ID_PASS_BAD);
    CHECK_EQ(sfx_hack_sound(HK_EV_DUD), UOS_SFX_PICK_KEY);
    CHECK_EQ(sfx_hack_sound(HK_EV_RESET), UOS_SFX_PICK_KEY);
    CHECK_EQ(sfx_hack_sound(HK_EV_NONE), UOS_SFX_NONE);
    CHECK_EQ(sfx_hack_sound(99), UOS_SFX_NONE);
    /* The two markers are not sound ids. */
    CHECK(sfx_sound(UOS_SFX_PICK_KEY) == NULL);
    CHECK(sfx_sound(UOS_SFX_NONE) == NULL);
}

/* Each rank against each other, both ways, in one tick and the next. */
TEST(sfx_rank_pairs)
{
    static const unsigned ids[] = { UOS_SFX_ID_KEY_A, UOS_SFX_ID_CHAR_SCROLL,
                                    UOS_SFX_ID_PASS_BAD };
    sfx_lane_t l;
    unsigned a, b;

    CHECK_EQ(sfx_rank(UOS_SFX_ID_KEY_A), SFX_RANK_KEY);
    CHECK_EQ(sfx_rank(UOS_SFX_ID_KEY_B), SFX_RANK_KEY);
    CHECK_EQ(sfx_rank(UOS_SFX_ID_CHAR_SCROLL), SFX_RANK_SCROLL);
    CHECK_EQ(sfx_rank(UOS_SFX_ID_PASS_GOOD), SFX_RANK_RESULT);
    CHECK_EQ(sfx_rank(UOS_SFX_ID_PASS_BAD), SFX_RANK_RESULT);
    for (a = 0; a < 3; a++) {
        for (b = 0; b < 3; b++) {
            sfx_lane_init(&l);
            CHECK_EQ(sfx_lane_may(&l, ids[a], 7), 1);
            sfx_lane_took(&l, ids[a], 7);
            /* Same tick: the first still waits; only the same or a higher rank replaces it. */
            CHECK_EQ(sfx_lane_may(&l, ids[b], 7), b >= a);
            /* A tick later it plays, and any sound replaces it. */
            CHECK_EQ(sfx_lane_may(&l, ids[b], 8), 1);
        }
    }
}

/*
 * A model of the library: one play waits for the tick, a new ask replaces
 * it, and the tick starts it and traces it. The service asks through the
 * lane, as uos_sfx() does.
 */
static unsigned drv_wait;
static int drv_has;
static unsigned drv_trace[8];
static unsigned drv_n;
static uint32_t drv_tick;

static void drv_ask(sfx_lane_t *l, unsigned id)
{
    if (!sfx_lane_may(l, id, drv_tick)) {
        return;
    }
    drv_wait = id;
    drv_has = 1;
    sfx_lane_took(l, id, drv_tick);
}

static void drv_run_tick(void)
{
    drv_tick++;
    if (drv_has && drv_n < 8) {
        drv_trace[drv_n++] = drv_wait;
    }
    drv_has = 0;
}

/* Enter at a login: a key sound and the result in one tick, either order. */
TEST(sfx_result_wins_one_tick)
{
    sfx_lane_t l;

    sfx_lane_init(&l);
    drv_n = 0;
    drv_has = 0;
    drv_tick = 100;
    drv_ask(&l, UOS_SFX_ID_KEY_B);
    drv_ask(&l, UOS_SFX_ID_PASS_BAD);
    drv_run_tick();
    drv_ask(&l, UOS_SFX_ID_PASS_GOOD);
    drv_ask(&l, UOS_SFX_ID_KEY_A);
    drv_ask(&l, UOS_SFX_ID_CHAR_SCROLL);
    drv_run_tick();
    /* A key the next tick replaces the result that plays: one voice. */
    drv_ask(&l, UOS_SFX_ID_KEY_A);
    drv_run_tick();
    CHECK_EQ(drv_n, 3);
    CHECK_EQ(drv_trace[0], UOS_SFX_ID_PASS_BAD);
    CHECK_EQ(drv_trace[1], UOS_SFX_ID_PASS_GOOD);
    CHECK_EQ(drv_trace[2], UOS_SFX_ID_KEY_A);
}

/* One head and one rest against the generated header. */
static void head(unsigned id, size_t head_len, uint32_t head_crc, size_t rest_len,
                 uint32_t rest_crc)
{
    static uint8_t buf[UOS_SFX_BED_HEAD_MAX];
    const sfx_sound_t *s = sfx_sound(id);

    CHECK(s->len <= UOS_SFX_BED_HEAD_MAX);
    CHECK_EQ(s->len, head_len);
    sfx_mix_head(buf, s->data, uos_sfx_fan, s->len);
    CHECK_EQ(crc32(buf, s->len), head_crc);
    CHECK_EQ(UOS_SFX_FAN_LEN - s->len, rest_len);
    CHECK_EQ(crc32(uos_sfx_fan + s->len, UOS_SFX_FAN_LEN - s->len), rest_crc);
}

TEST(sfx_heads_match_header)
{
    CHECK_STR(UOS_SFX_BED_NAME, "fan");
    head(UOS_SFX_ID_KEY_A, UOS_SFX_KEY_A_HEAD_LEN, UOS_SFX_KEY_A_HEAD_CRC32,
         UOS_SFX_KEY_A_REST_LEN, UOS_SFX_KEY_A_REST_CRC32);
    head(UOS_SFX_ID_KEY_B, UOS_SFX_KEY_B_HEAD_LEN, UOS_SFX_KEY_B_HEAD_CRC32,
         UOS_SFX_KEY_B_REST_LEN, UOS_SFX_KEY_B_REST_CRC32);
    head(UOS_SFX_ID_CHAR_SCROLL, UOS_SFX_CHAR_SCROLL_HEAD_LEN, UOS_SFX_CHAR_SCROLL_HEAD_CRC32,
         UOS_SFX_CHAR_SCROLL_REST_LEN, UOS_SFX_CHAR_SCROLL_REST_CRC32);
    head(UOS_SFX_ID_PASS_GOOD, UOS_SFX_PASS_GOOD_HEAD_LEN, UOS_SFX_PASS_GOOD_HEAD_CRC32,
         UOS_SFX_PASS_GOOD_REST_LEN, UOS_SFX_PASS_GOOD_REST_CRC32);
    head(UOS_SFX_ID_PASS_BAD, UOS_SFX_PASS_BAD_HEAD_LEN, UOS_SFX_PASS_BAD_HEAD_CRC32,
         UOS_SFX_PASS_BAD_REST_LEN, UOS_SFX_PASS_BAD_REST_CRC32);
}

TEST(sfx_mix_head_clamps)
{
    const uint8_t shot[4] = { 0, 255, 130, 128 };
    const uint8_t bed[4] = { 10, 200, 131, 125 };
    uint8_t out[4];

    sfx_mix_head(out, shot, bed, 4);
    CHECK_EQ(out[0], 0);
    CHECK_EQ(out[1], 255);
    CHECK_EQ(out[2], 133);
    CHECK_EQ(out[3], 125);
}

/* The loudest one-shot over the fan never needs the clamp. */
TEST(sfx_fan_sum_within_127)
{
    unsigned peaks[] = { UOS_SFX_KEY_A_PEAK, UOS_SFX_KEY_B_PEAK, UOS_SFX_CHAR_SCROLL_PEAK,
                         UOS_SFX_PASS_GOOD_PEAK, UOS_SFX_PASS_BAD_PEAK };
    unsigned i, top = 0;

    for (i = 0; i < sizeof(peaks) / sizeof(peaks[0]); i++) {
        top = peaks[i] > top ? peaks[i] : top;
    }
    CHECK(top + UOS_SFX_FAN_PEAK <= 127u);
}

/* The rest behind the longest head outlasts a top-up period. */
TEST(sfx_fan_rest_outlasts_topup)
{
    CHECK((UOS_SFX_FAN_LEN - UOS_SFX_BED_HEAD_MAX) * 1000u / UOS_SFX_RATE_HZ >= SFX_TOPUP_MS);
}

TEST(sfx_topup_rule)
{
    /* Playing with the queue free: the next pass. */
    CHECK_EQ(sfx_topup(1, 1), SFX_TOPUP_QUEUE);
    /* Playing with a pass already waiting: nothing. */
    CHECK_EQ(sfx_topup(1, 0), SFX_TOPUP_NONE);
    /* Nothing plays: start the fan again. */
    CHECK_EQ(sfx_topup(0, 0), SFX_TOPUP_START);
}

TEST(sfx_fan_volume_rule)
{
    CHECK_EQ(SFX_FAN_MIN_VOLUME, 50u);
    CHECK_EQ(sfx_fan_runs(0, 0), 0);
    CHECK_EQ(sfx_fan_runs(0, 50), 0);
    CHECK_EQ(sfx_fan_runs(0, 100), 0);
    CHECK_EQ(sfx_fan_runs(1, 0), 0);
    CHECK_EQ(sfx_fan_runs(1, 49), 0);
    CHECK_EQ(sfx_fan_runs(1, 50), 1);
    CHECK_EQ(sfx_fan_runs(1, 100), 1);
}
