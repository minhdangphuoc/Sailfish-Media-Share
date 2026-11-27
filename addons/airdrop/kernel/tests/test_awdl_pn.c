/* Host tests for include/nic/awdl_pn.h (patches 0030, 0031): golden sequences,
 * byte order against the driver's own qmRxPNtoU64 (extracted into qm-pn.h by
 * the runner), the table rules (generation tag, hold, identity, seed rules,
 * feed), and a seeded fuzz against an independently written reference model
 * with property checks P1-P7.
 */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "awdl_pn.h"

#define TRUE 1
#define FALSE 0
typedef uint8_t u_int8_t;
#define DBGLOG(a, b, ...) do { } while (0)
#include "qm-pn.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); \
	abort(); } } while (0)

static uint64_t rng_state = 0x9e3779b97f4a7c15ULL;
static uint64_t rnd(void)
{
	rng_state ^= rng_state << 13;
	rng_state ^= rng_state >> 7;
	rng_state ^= rng_state << 17;
	return rng_state;
}
static uint32_t below(uint32_t n) { return (uint32_t)(rnd() % n); }

/* --- A1: golden sequences ---------------------------------------------------- */
static void golden(void)
{
	struct awdl_pn_tid t;
	uint32_t i;
	uint8_t b[16];

	memset(&t, 0, sizeof(t));
	CHECK(awdl_pn_release(&t, 100, 5, AWDL_PN_PF_FIRST) == AWDL_PN_SEED && t.open);
	CHECK(awdl_pn_release(&t, 100, 5, AWDL_PN_PF_LAST) == AWDL_PN_CONT && !t.open);
	/* the closed MPDU does not take another continuation */
	CHECK(awdl_pn_release(&t, 100, 5, AWDL_PN_PF_LAST) == AWDL_PN_DROP_CONT);
	CHECK(awdl_pn_release(&t, 100, 5, AWDL_PN_PF_MIDDLE) == AWDL_PN_DROP_CONT);
	/* singles: strictly increasing, an equal PN (a retry of a new MPDU) drops */
	CHECK(awdl_pn_release(&t, 101, 6, AWDL_PN_PF_MSDU) == AWDL_PN_NEW && !t.open);
	CHECK(awdl_pn_release(&t, 101, 7, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_OLD);
	CHECK(awdl_pn_release(&t, 100, 8, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_OLD);
	CHECK(awdl_pn_release(&t, 0, 8, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_OLD);
	CHECK(t.pn == 101 && t.sn == 6);
	CHECK(awdl_pn_release(&t, 105, 9, AWDL_PN_PF_MSDU) == AWDL_PN_NEW);	/* a gap is fine */
	/* a chain of 64: FIRST, 62 MIDDLE, LAST */
	CHECK(awdl_pn_release(&t, 200, 10, AWDL_PN_PF_FIRST) == AWDL_PN_NEW);
	for (i = 0; i < 62; i++)
		CHECK(awdl_pn_release(&t, 200, 10, AWDL_PN_PF_MIDDLE) == AWDL_PN_CONT && t.open);
	CHECK(awdl_pn_release(&t, 200, 10, AWDL_PN_PF_LAST) == AWDL_PN_CONT && !t.open);
	/* continuations that do not match the open MPDU change nothing */
	CHECK(awdl_pn_release(&t, 201, 11, AWDL_PN_PF_FIRST) == AWDL_PN_NEW && t.open);
	{
		struct awdl_pn_tid before = t;

		CHECK(awdl_pn_release(&t, 202, 11, AWDL_PN_PF_MIDDLE) == AWDL_PN_DROP_CONT);
		CHECK(awdl_pn_release(&t, 201, 12, AWDL_PN_PF_LAST) == AWDL_PN_DROP_CONT);
		CHECK(awdl_pn_release(&t, 200, 11, AWDL_PN_PF_LAST) == AWDL_PN_DROP_CONT);
		CHECK(!memcmp(&before, &t, sizeof(t)));
	}
	/* a truncated MPDU: a newer FIRST closes it implicitly; old tail is dropped */
	CHECK(awdl_pn_release(&t, 210, 12, AWDL_PN_PF_FIRST) == AWDL_PN_NEW);
	CHECK(awdl_pn_release(&t, 201, 11, AWDL_PN_PF_LAST) == AWDL_PN_DROP_CONT);
	CHECK(awdl_pn_release(&t, 210, 12, AWDL_PN_PF_LAST) == AWDL_PN_CONT);
	/* a dropped FIRST (replay) takes its LAST with it, and (0031) leaves the
	 * open MPDU open: the legitimate LAST still continues it
	 */
	CHECK(awdl_pn_release(&t, 220, 13, AWDL_PN_PF_FIRST) == AWDL_PN_NEW && t.open);
	CHECK(awdl_pn_release(&t, 100, 13, AWDL_PN_PF_FIRST) == AWDL_PN_DROP_OLD && t.open);
	CHECK(awdl_pn_release(&t, 100, 13, AWDL_PN_PF_LAST) == AWDL_PN_DROP_CONT);
	CHECK(awdl_pn_release(&t, 220, 13, AWDL_PN_PF_LAST) == AWDL_PN_CONT && !t.open);
	/* after a reset a continuation cannot seed */
	memset(&t, 0, sizeof(t));
	CHECK(awdl_pn_release(&t, 5, 1, AWDL_PN_PF_MIDDLE) == AWDL_PN_DROP_CONT && !t.valid);
	CHECK(awdl_pn_release(&t, 5, 1, AWDL_PN_PF_LAST) == AWDL_PN_DROP_CONT && !t.valid);
	CHECK(awdl_pn_release(&t, 5, 1, AWDL_PN_PF_MSDU) == AWDL_PN_SEED && !t.open);
	/* 2^48 - 1 is the largest PN; there is no wrap */
	memset(&t, 0, sizeof(t));
	CHECK(awdl_pn_release(&t, AWDL_PN_MASK - 1, 1, AWDL_PN_PF_MSDU) == AWDL_PN_SEED);
	CHECK(awdl_pn_release(&t, AWDL_PN_MASK, 2, AWDL_PN_PF_MSDU) == AWDL_PN_NEW);
	CHECK(awdl_pn_release(&t, AWDL_PN_MASK, 3, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_OLD);
	CHECK(awdl_pn_release(&t, 1, 3, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_OLD);
	/* a seed by a FIRST opens, by a MSDU does not */
	memset(&t, 0, sizeof(t));
	CHECK(awdl_pn_release(&t, 9, 1, AWDL_PN_PF_FIRST) == AWDL_PN_SEED && t.open);
	memset(&t, 0, sizeof(t));
	CHECK(awdl_pn_release(&t, 9, 1, AWDL_PN_PF_MSDU) == AWDL_PN_SEED && !t.open);
	CHECK(awdl_pn_release(&t, 9, 1, AWDL_PN_PF_LAST) == AWDL_PN_DROP_CONT);

	/* byte order: aucPN[0] is the least significant byte, bytes 6..15 are ignored */
	memset(b, 0, sizeof(b));
	b[0] = 1;
	CHECK(awdl_pn_from_bytes(b) == 1);
	memset(b, 0, sizeof(b));
	b[5] = 1;
	CHECK(awdl_pn_from_bytes(b) == (1ULL << 40));
	for (i = 6; i < 16; i++) {
		memset(b, 0, sizeof(b));
		b[0] = 0x11;
		b[5] = 0x22;
		b[i] = 0xff;
		CHECK(awdl_pn_from_bytes(b) == 0x220000000011ULL);
	}
	memset(b, 0xff, sizeof(b));
	CHECK(awdl_pn_from_bytes(b) == AWDL_PN_MASK);
	puts("PASS: golden sequences (FIRST/LAST, MSDU, 64-chain, gaps, equal PN, bad continuations, 2^48-1, byte order)");
}

/* --- byte order against the driver's qmRxPNtoU64 ------------------------------ */
static void qm_differential(void)
{
	uint8_t b[16];
	uint64_t want;
	uint32_t i, j;

	for (i = 0; i < 1000000; i++) {
		for (j = 0; j < 16; j++)
			b[j] = (uint8_t)rnd();
		if (i % 7 == 0)
			b[below(16)] = 0;
		CHECK(qmRxPNtoU64(b, 6, &want) == TRUE);
		CHECK(awdl_pn_from_bytes(b) == want);
	}
	puts("PASS: awdl_pn_from_bytes equals qmRxPNtoU64 over 1,000,000 random 16-byte groups");
}

/* --- table rules ------------------------------------------------------------- */
static struct awdl_pn_table fresh(void)
{
	struct awdl_pn_table t;

	memset(&t, 0, sizeof(t));
	t.gen = AWDL_PN_GEN_FIRST;
	return t;
}

static int chk(struct awdl_pn_table *t, uint32_t tag, uint8_t wlan, uint8_t sta,
	uint8_t tid, uint64_t pn, uint16_t sn, uint8_t pf)
{
	bool reset;

	return awdl_pn_table_check(t, tag, wlan, sta, tid, pn, sn, pf, &reset);
}

static void tag_rules(void)
{
	struct awdl_pn_table t = fresh(), before;
	bool reset;

	CHECK(awdl_pn_next_gen(0xffffffffu) == 2 && awdl_pn_next_gen(0) == 2 &&
	      awdl_pn_next_gen(1) == 2 && awdl_pn_next_gen(2) == 3);
	CHECK(awdl_pn_tag_verdict(&t, AWDL_PN_TAG_HOLD) == AWDL_PN_DROP_HOLD);
	CHECK(awdl_pn_tag_verdict(&t, AWDL_PN_TAG_NONE) == AWDL_PN_DROP_GEN);
	CHECK(awdl_pn_tag_verdict(&t, 3) == AWDL_PN_DROP_GEN);
	CHECK(awdl_pn_tag_verdict(&t, 2) == -1);
	CHECK(chk(&t, 2, 6, 1, 0, 10, 1, AWDL_PN_PF_MSDU) == AWDL_PN_SEED);
	before = t;
	CHECK(awdl_pn_table_check(&t, AWDL_PN_TAG_HOLD, 6, 1, 0, 11, 2, AWDL_PN_PF_MSDU, &reset) == AWDL_PN_DROP_HOLD && !reset);
	CHECK(awdl_pn_table_check(&t, AWDL_PN_TAG_NONE, 6, 1, 0, 11, 2, AWDL_PN_PF_MSDU, &reset) == AWDL_PN_DROP_GEN && !reset);
	CHECK(awdl_pn_table_check(&t, 9, 7, 2, 0, 11, 2, AWDL_PN_PF_MSDU, &reset) == AWDL_PN_DROP_GEN && !reset);
	CHECK(!memcmp(&before, &t, sizeof(t)));
	CHECK(awdl_pn_dropped(AWDL_PN_DROP_GEN) && AWDL_PN_VERDICTS == 8 && AWDL_PN_DROP_ID == 6);
	puts("PASS: tag rules (HOLD, NONE and stale tags drop without a state change; generation numbering)");
}

static void table_rules(void)
{
	struct awdl_pn_table t = fresh();
	bool reset;

	/* identity is taken from the first frame; the same one keeps passing */
	CHECK(awdl_pn_table_check(&t, 2, 6, 1, 0, 10, 1, AWDL_PN_PF_MSDU, &reset) == AWDL_PN_SEED && !reset);
	CHECK(t.ident_valid && t.wlan == 6 && t.sta == 1);
	CHECK(chk(&t, 2, 6, 1, 0, 11, 2, AWDL_PN_PF_MSDU) == AWDL_PN_NEW);
	/* TIDs are independent */
	CHECK(chk(&t, 2, 6, 1, 3, 5, 1, AWDL_PN_PF_MSDU) == AWDL_PN_SEED);
	CHECK(chk(&t, 2, 6, 1, 0, 11, 3, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_OLD);
	/* a TID outside the table never passes */
	CHECK(chk(&t, 2, 6, 1, 8, 99, 1, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_CONT);
	CHECK(chk(&t, 2, 6, 1, 255, 99, 1, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_CONT);
	puts("PASS: table rules (identity from the first frame, TID independence)");
}

static void identity_reset(void)
{
	struct awdl_pn_table t = fresh(), snap;
	bool reset = true;
	unsigned int i;

	CHECK(chk(&t, 2, 6, 1, 0, 50, 1, AWDL_PN_PF_MSDU) == AWDL_PN_SEED);
	CHECK(chk(&t, 2, 6, 1, 3, 5, 1, AWDL_PN_PF_MSDU) == AWDL_PN_SEED);
	snap = t;
	/* a mismatching identity drops the frame and changes nothing: it must never reset the table */
	CHECK(awdl_pn_table_check(&t, 2, 7, 1, 0, 60, 4, AWDL_PN_PF_MSDU, &reset) == AWDL_PN_DROP_ID && !reset);
	CHECK(!memcmp(&snap, &t, sizeof(t)));
	CHECK(awdl_pn_table_check(&t, 2, 6, 9, 3, 6, 4, AWDL_PN_PF_MSDU, &reset) == AWDL_PN_DROP_ID && !reset);
	CHECK(!memcmp(&snap, &t, sizeof(t)));
	CHECK(t.ident_valid && t.wlan == 6 && t.sta == 1 && t.tid[0].pn == 50 && t.tid[3].pn == 5);
	/* so a replay of the real station is still dropped, and its next frame still accepted */
	CHECK(chk(&t, 2, 6, 1, 0, 50, 1, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_OLD);
	CHECK(chk(&t, 2, 6, 1, 0, 51, 2, AWDL_PN_PF_MSDU) == AWDL_PN_NEW);
	/* a rekey (what a real identity change comes with) resets: zero floors, new identity can start */
	t.gen = awdl_pn_next_gen(t.gen);
	awdl_pn_table_reset(&t, true);
	for (i = 0; i < 8; i++)
		CHECK(t.tid[i].valid == 1 && t.tid[i].pn == 0 && !t.tid[i].open);
	CHECK(chk(&t, t.gen, 7, 1, 0, 1, 4, AWDL_PN_PF_MSDU) == AWDL_PN_NEW && t.ident_valid && t.wlan == 7);
	puts("PASS: identity mismatch (DROP_ID drops, never resets or changes the table; a rekey does the reset)");
}

static void drop_old_keeps_open(void)
{
	struct awdl_pn_table t = fresh();

	CHECK(chk(&t, 2, 6, 1, 0, 100, 7, AWDL_PN_PF_FIRST) == AWDL_PN_SEED);
	CHECK(chk(&t, 2, 6, 1, 0, 95, 6, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_OLD);
	CHECK(chk(&t, 2, 6, 1, 0, 100, 7, AWDL_PN_PF_LAST) == AWDL_PN_CONT);
	puts("PASS: DROP_OLD keeps the open MPDU open (FIRST, stale MSDU, LAST)");
}

static void dup_after_last_rejected(void)
{
	struct awdl_pn_table t = fresh();

	CHECK(chk(&t, 2, 6, 1, 0, 100, 7, AWDL_PN_PF_FIRST) == AWDL_PN_SEED);
	CHECK(chk(&t, 2, 6, 1, 0, 100, 7, AWDL_PN_PF_LAST) == AWDL_PN_CONT);
	CHECK(chk(&t, 2, 6, 1, 0, 100, 7, AWDL_PN_PF_FIRST) == AWDL_PN_DROP_OLD);
	CHECK(chk(&t, 2, 6, 1, 0, 100, 7, AWDL_PN_PF_LAST) == AWDL_PN_DROP_CONT);
	puts("PASS: a duplicate after LAST is dropped (FIRST old, LAST cont)");
}

static void seed_after_rekey(void)
{
	struct awdl_pn_table t = fresh();
	unsigned int i;

	CHECK(chk(&t, 2, 6, 1, 0, 5000, 1, AWDL_PN_PF_MSDU) == AWDL_PN_SEED);
	t.gen = awdl_pn_next_gen(t.gen);
	awdl_pn_table_reset(&t, true);
	for (i = 0; i < 8; i++)
		CHECK(t.tid[i].valid == 1 && t.tid[i].pn == 0 && !t.tid[i].open);
	CHECK(!t.ident_valid);
	CHECK(chk(&t, t.gen, 6, 1, 0, 1, 1, AWDL_PN_PF_MSDU) == AWDL_PN_NEW);
	/* a continuation cannot seed, a replay of an accepted PN is dropped */
	CHECK(chk(&t, t.gen, 6, 1, 1, 7, 1, AWDL_PN_PF_MIDDLE) == AWDL_PN_DROP_CONT);
	CHECK(chk(&t, t.gen, 6, 1, 0, 1, 2, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_OLD);
	/* old-key frames (the old tag) can neither seed nor raise */
	CHECK(chk(&t, t.gen - 1 < AWDL_PN_GEN_FIRST ? 99 : t.gen - 1, 6, 1, 2, 9000, 1, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_GEN);
	CHECK(chk(&t, t.gen, 6, 1, 2, 1, 1, AWDL_PN_PF_MSDU) == AWDL_PN_NEW);
	puts("PASS: seed after rekey (valid=1, pn=0; first pn 1 is NEW; old-key frames dropped)");
}

static void seed_at_role_start(void)
{
	struct awdl_pn_table t = fresh();

	t.gen = awdl_pn_next_gen(t.gen);
	awdl_pn_table_reset(&t, false);
	CHECK(chk(&t, t.gen, 6, 1, 0, 50, 1, AWDL_PN_PF_MSDU) == AWDL_PN_SEED);
	/* with a translated PN fed first the converted frames are held to it */
	t = fresh();
	awdl_pn_table_reset(&t, false);
	CHECK(awdl_pn_table_feed(&t, t.gen, 6, 1, 0, 100) == AWDL_PN_FEED_SEED);
	CHECK(chk(&t, t.gen, 6, 1, 0, 99, 1, AWDL_PN_PF_MSDU) == AWDL_PN_DROP_OLD);
	CHECK(chk(&t, t.gen, 6, 1, 0, 101, 2, AWDL_PN_PF_MSDU) == AWDL_PN_NEW);
	puts("PASS: seed at role start (empty TID seeds with any PN; a fed PN is the floor)");
}

static void feed_rules(void)
{
	struct awdl_pn_table t = fresh(), before;
	uint32_t g = t.gen;

	awdl_pn_table_reset(&t, false);
	/* wrong tag, tid, pn: ignored, nothing set */
	before = t;
	CHECK(awdl_pn_table_feed(&t, AWDL_PN_TAG_NONE, 6, 1, 0, 10) == AWDL_PN_FEED_IGNORED);
	CHECK(awdl_pn_table_feed(&t, AWDL_PN_TAG_HOLD, 6, 1, 0, 10) == AWDL_PN_FEED_IGNORED);
	CHECK(awdl_pn_table_feed(&t, g + 1, 6, 1, 0, 10) == AWDL_PN_FEED_IGNORED);
	CHECK(awdl_pn_table_feed(&t, g, 6, 1, 8, 10) == AWDL_PN_FEED_IGNORED);
	CHECK(awdl_pn_table_feed(&t, g, 6, 1, 0, 0) == AWDL_PN_FEED_IGNORED);
	CHECK(!memcmp(&before, &t, sizeof(t)));
	/* the identity is set by the first accepted feed, a different one is ignored */
	CHECK(awdl_pn_table_feed(&t, g, 6, 1, 0, 10) == AWDL_PN_FEED_SEED);
	CHECK(t.ident_valid && t.wlan == 6 && t.sta == 1 && t.tid[0].pn == 10);
	before = t;
	CHECK(awdl_pn_table_feed(&t, g, 7, 1, 0, 50) == AWDL_PN_FEED_IGNORED);
	CHECK(awdl_pn_table_feed(&t, g, 6, 2, 0, 50) == AWDL_PN_FEED_IGNORED);
	CHECK(!memcmp(&before, &t, sizeof(t)));
	/* raise only; equal or lower changes nothing */
	CHECK(awdl_pn_table_feed(&t, g, 6, 1, 0, 11) == AWDL_PN_FEED_RAISED && t.tid[0].pn == 11);
	before = t;
	CHECK(awdl_pn_table_feed(&t, g, 6, 1, 0, 11) == AWDL_PN_FEED_NOT_ABOVE);
	CHECK(awdl_pn_table_feed(&t, g, 6, 1, 0, 3) == AWDL_PN_FEED_NOT_ABOVE);
	CHECK(!memcmp(&before, &t, sizeof(t)));
	/* a raise closes an open MPDU, a not-above does not */
	CHECK(chk(&t, g, 6, 1, 0, 20, 5, AWDL_PN_PF_FIRST) == AWDL_PN_NEW && t.tid[0].open);
	CHECK(awdl_pn_table_feed(&t, g, 6, 1, 0, 20) == AWDL_PN_FEED_NOT_ABOVE && t.tid[0].open);
	CHECK(awdl_pn_table_feed(&t, g, 6, 1, 0, 21) == AWDL_PN_FEED_RAISED && !t.tid[0].open);
	CHECK(chk(&t, g, 6, 1, 0, 20, 5, AWDL_PN_PF_LAST) == AWDL_PN_DROP_CONT);
	/* a feed into a rekey-seeded TID raises from zero */
	t.gen = awdl_pn_next_gen(t.gen);
	awdl_pn_table_reset(&t, true);
	CHECK(awdl_pn_table_feed(&t, t.gen, 6, 1, 4, 1) == AWDL_PN_FEED_RAISED);
	puts("PASS: feed rules (never a drop; raise only; ident and tag guarded; raise closes open)");
}

/* --- A2: fuzz against a reference model with property checks ------------------- */

/* Reference model, written from the rules in awdl_pn.h's header comment and the
 * design, not from the implementation: -1 means "none".
 */
struct model {
	int64_t last[8];	/* last accepted MPDU-start or fed PN */
	int32_t last_sn[8];
	bool open[8];
	uint32_t gen;
	bool ident;
	uint8_t wlan, sta;
};

static uint32_t model_next(uint32_t g)
{
	g++;
	while (g < 2)
		g++;
	return g;
}

static void model_clear(struct model *m, int64_t floor)
{
	int i;

	for (i = 0; i < 8; i++) {
		m->last[i] = floor;
		m->last_sn[i] = -1;
		m->open[i] = false;
	}
	m->ident = false;
}

static void accept_ident(struct model *m, uint8_t wlan, uint8_t sta)
{
	if (!m->ident) {
		m->ident = true;
		m->wlan = wlan;
		m->sta = sta;
	}
}

static int model_check(struct model *m, uint32_t tag, uint8_t wlan,
	uint8_t sta, uint8_t tid, uint64_t pn, uint16_t sn, uint8_t pf)
{
	bool cont = pf == AWDL_PN_PF_MIDDLE || pf == AWDL_PN_PF_LAST;

	if (tag == AWDL_PN_TAG_HOLD)
		return AWDL_PN_DROP_HOLD;
	if (tag != m->gen)
		return AWDL_PN_DROP_GEN;
	if (m->ident && (m->wlan != wlan || m->sta != sta))
		return AWDL_PN_DROP_ID;
	if (tid > 7)
		return AWDL_PN_DROP_CONT;
	if (cont) {
		if (m->last[tid] == (int64_t)pn && m->last_sn[tid] == sn && m->open[tid]) {
			if (pf == AWDL_PN_PF_LAST)
				m->open[tid] = false;
			accept_ident(m, wlan, sta);
			return AWDL_PN_CONT;
		}
		return AWDL_PN_DROP_CONT;
	}
	if (m->last[tid] < 0 || (int64_t)pn > m->last[tid]) {
		int v = m->last[tid] < 0 ? AWDL_PN_SEED : AWDL_PN_NEW;

		m->last[tid] = (int64_t)pn;
		m->last_sn[tid] = sn;
		m->open[tid] = pf == AWDL_PN_PF_FIRST;
		accept_ident(m, wlan, sta);
		return v;
	}
	return AWDL_PN_DROP_OLD;
}

static int model_feed(struct model *m, uint32_t tag, uint8_t wlan, uint8_t sta,
	uint8_t tid, uint64_t pn)
{
	if (tag != m->gen || tid > 7 || pn == 0 ||
	    (m->ident && (m->wlan != wlan || m->sta != sta)))
		return AWDL_PN_FEED_IGNORED;
	accept_ident(m, wlan, sta);
	if (m->last[tid] < 0) {
		m->last[tid] = (int64_t)pn;
		m->open[tid] = false;
		return AWDL_PN_FEED_SEED;
	}
	if ((int64_t)pn > m->last[tid]) {
		m->last[tid] = (int64_t)pn;
		m->open[tid] = false;
		return AWDL_PN_FEED_RAISED;
	}
	return AWDL_PN_FEED_NOT_ABOVE;
}

struct frame {
	uint8_t tid, pf;
	uint64_t pn;
	uint16_t sn;
};

#define LOG_MPDUS 256
struct mpdu {
	uint8_t tid, n;
	uint64_t pn;
	uint16_t sn;
};

struct sim {
	struct awdl_pn_table t;
	struct model m;
	bool armed;
	uint32_t old_tag;		/* generation before the last bump */
	uint8_t wlan, sta;
	int hold_left;
	uint64_t next_pn[8];
	uint16_t next_sn[8];
	struct mpdu log[LOG_MPDUS];	/* accepted converted starts since the last reset */
	uint32_t logged;
	struct mpdu tlog[LOG_MPDUS];	/* translated MPDUs fed since the last reset */
	uint32_t tlogged;
	/* property bookkeeping, independent of the implementation's state */
	int64_t floor[8];		/* max over accepted starts and fed PNs since a reset */
	int64_t start_pn[8], start_sn[8];
	uint64_t events, accepted, dropped, resets, feeds, stale, replays_dropped;
	bool adversary;
};

static void sim_reset_props(struct sim *s, int64_t floor)
{
	int i;

	for (i = 0; i < 8; i++) {
		s->floor[i] = floor;
		s->start_pn[i] = s->start_sn[i] = -1;
	}
	s->logged = s->tlogged = 0;
	s->resets++;
}

static uint32_t cur_tag(const struct sim *s)
{
	return !s->armed ? AWDL_PN_TAG_NONE : s->hold_left > 0 ? AWDL_PN_TAG_HOLD : s->t.gen;
}

/* kind 0: role start, 1: role stop, 2: rekey (zero floors, then a hold) */
static void sim_bump(struct sim *s, int kind)
{
	s->old_tag = s->t.gen;
	s->t.gen = awdl_pn_next_gen(s->t.gen);
	s->m.gen = model_next(s->m.gen);
	if (kind == 0) {
		awdl_pn_table_reset(&s->t, false);
		model_clear(&s->m, -1);
		s->armed = true;
		s->hold_left = 0;
		sim_reset_props(s, -1);
	} else if (kind == 2) {
		awdl_pn_table_reset(&s->t, true);
		model_clear(&s->m, 0);
		s->hold_left = 1 + below(40);
		sim_reset_props(s, 0);
	} else {
		s->armed = false;
	}
	CHECK(s->t.gen == s->m.gen);
}

/* One marked frame through the implementation and the model, checking every
 * property. replay: the frame belongs to an MPDU that was already accepted
 * since the last reset (must never be accepted). must_drop: the frame must be
 * dropped (P6).
 */
static int step(struct sim *s, uint32_t tag, struct frame f, bool replay, bool must_drop)
{
	struct awdl_pn_table before = s->t;
	bool reset, was_open = before.tid[f.tid & 7].open;
	int v, mv;

	mv = model_check(&s->m, tag, s->wlan, s->sta, f.tid, f.pn, f.sn, f.pf);
	v = awdl_pn_table_check(&s->t, tag, s->wlan, s->sta, f.tid, f.pn, f.sn, f.pf, &reset);
	s->events++;
	CHECK(v == mv);
	CHECK(s->t.gen == s->m.gen);
	/* P4: a frame of another generation (or the hold) changes nothing */
	if (v == AWDL_PN_DROP_GEN || v == AWDL_PN_DROP_HOLD) {
		CHECK(!reset && !memcmp(&before, &s->t, sizeof(before)));
		CHECK(tag != before.gen);
		s->stale++;
	}
	CHECK(!reset);			/* a frame never resets the table */
	if (awdl_pn_dropped(v)) {
		s->dropped++;
		/* P7 (and the drop rule): a drop changes nothing */
		CHECK(!memcmp(&before, &s->t, sizeof(before)));
		if (replay || must_drop)
			s->replays_dropped++;
		return v;
	}
	CHECK(!must_drop);
	s->accepted++;
	CHECK(tag == s->t.gen && tag >= AWDL_PN_GEN_FIRST);
	/* P2: a replay of an accepted MPDU is never accepted */
	CHECK(!replay);
	if (f.pf == AWDL_PN_PF_MIDDLE || f.pf == AWDL_PN_PF_LAST) {
		/* a released continuation matches its FIRST's PN and SN */
		CHECK(was_open && s->start_pn[f.tid] == (int64_t)f.pn &&
		      s->start_sn[f.tid] == f.sn);
		return v;
	}
	/* P3: an accepted start is above every accepted start and every fed PN
	 * of its TID since the last reset
	 */
	CHECK((int64_t)f.pn > s->floor[f.tid]);
	s->floor[f.tid] = (int64_t)f.pn;
	s->start_pn[f.tid] = (int64_t)f.pn;
	s->start_sn[f.tid] = f.sn;
	if (s->logged < LOG_MPDUS) {
		struct mpdu *m = &s->log[s->logged++];

		m->tid = f.tid;
		m->pn = f.pn;
		m->sn = f.sn;
		m->n = 0;
	}
	return v;
}

/* One translated frame fed. P1: never a drop; P4 for stale tags. */
static int step_feed(struct sim *s, uint32_t tag, uint8_t tid, uint64_t pn)
{
	struct awdl_pn_table before = s->t;
	int r, mr;

	mr = model_feed(&s->m, tag, s->wlan, s->sta, tid, pn);
	r = awdl_pn_table_feed(&s->t, tag, s->wlan, s->sta, tid, pn);
	s->events++;
	s->feeds++;
	CHECK(r == mr);
	CHECK(r >= AWDL_PN_FEED_IGNORED && r <= AWDL_PN_FEED_NOT_ABOVE);	/* P1 */
	CHECK(s->t.gen == before.gen);
	if (r == AWDL_PN_FEED_IGNORED || r == AWDL_PN_FEED_NOT_ABOVE) {
		if (r == AWDL_PN_FEED_IGNORED)
			CHECK(!memcmp(&before, &s->t, sizeof(before)));
		else
			CHECK(!memcmp(&before.tid, &s->t.tid, sizeof(before.tid)));
	} else {
		CHECK(tag == s->t.gen && tid < 8);
		CHECK(s->t.tid[tid].pn == pn);
	}
	if (tag != before.gen)
		CHECK(r == AWDL_PN_FEED_IGNORED);
	if (r == AWDL_PN_FEED_SEED || r == AWDL_PN_FEED_RAISED) {
		if ((int64_t)pn > s->floor[tid])
			s->floor[tid] = (int64_t)pn;
		if (s->tlogged < LOG_MPDUS) {
			struct mpdu *m = &s->tlog[s->tlogged++];

			m->tid = tid;
			m->pn = pn;
			m->sn = 0;
			m->n = 0;
		}
	} else if (r == AWDL_PN_FEED_NOT_ABOVE && (int64_t)pn > s->floor[tid]) {
		CHECK(0);
	}
	return r;
}

static void emit_mpdu(struct sim *s, uint8_t tid, uint64_t pn, uint16_t sn,
	uint32_t n, bool replay, bool must_drop)
{
	uint32_t i;

	for (i = 0; i < n; i++) {
		struct frame f = {tid, n == 1 ? AWDL_PN_PF_MSDU :
			i == 0 ? AWDL_PN_PF_FIRST : i == n - 1 ? AWDL_PN_PF_LAST :
			AWDL_PN_PF_MIDDLE, pn, sn};

		if (s->hold_left > 0 && !below(3))
			s->hold_left--;
		step(s, cur_tag(s), f, replay, must_drop && i == 0);
	}
}

/* A translated MPDU: n sub-frames sharing one PN, each fed in release order. */
static void emit_translated(struct sim *s, uint8_t tid, uint64_t pn, uint32_t n)
{
	uint32_t i;

	for (i = 0; i < n; i++) {
		if (s->hold_left > 0 && !below(3))
			s->hold_left--;
		step_feed(s, cur_tag(s), tid, pn);
	}
}

static bool stable(const struct sim *s, uint8_t tid)
{
	return s->armed && s->hold_left == 0 && s->t.ident_valid &&
	       s->t.wlan == s->wlan && s->t.sta == s->sta && !s->t.tid[tid].open;
}

static void fuzz_run(struct sim *s, uint32_t events_wanted, bool adversary)
{
	uint64_t stop = s->events + events_wanted;
	uint8_t tid;
	uint32_t n;

	s->adversary = adversary;
	while (s->events < stop) {
		uint32_t pick = below(100);

		tid = (uint8_t)below(8);
		if (adversary && pick < 10 && s->logged) {
			/* replay a whole accepted converted MPDU (any SN) at a boundary */
			struct mpdu m = s->log[below(s->logged)];
			uint16_t sn = below(2) ? m.sn : (uint16_t)below(4096);

			if (stable(s, m.tid) && s->t.tid[m.tid].valid)
				emit_mpdu(s, m.tid, m.pn, sn, 1 + below(4), true, true);
		} else if (adversary && pick < 16 && s->tlogged) {
			/* P6: replay of an MPDU first delivered translated, as a raw
			 * A-MSDU, once the floor of its TID is at or above its PN
			 */
			struct mpdu m = s->tlog[below(s->tlogged)];

			if (stable(s, m.tid) && s->t.tid[m.tid].valid &&
			    s->t.tid[m.tid].pn >= m.pn)
				emit_mpdu(s, m.tid, m.pn, (uint16_t)below(4096), 1 + below(4), true, true);
		} else if (adversary && pick < 20) {
			/* a forged continuation, or one of an unrelated MPDU */
			struct frame f = {tid, below(2) ? AWDL_PN_PF_MIDDLE : AWDL_PN_PF_LAST,
				rnd() & AWDL_PN_MASK, (uint16_t)below(4096)};

			if (!s->t.tid[tid].open)
				step(s, cur_tag(s), f, false, false);
		} else if (adversary && pick < 23) {
			/* a duplicate of a single frame (a retry that reached release) */
			struct frame f = {tid, AWDL_PN_PF_MSDU, s->next_pn[tid] ? s->next_pn[tid] - 1 : 1,
				s->next_sn[tid]};

			step(s, cur_tag(s), f, false, false);
		} else if (adversary && pick < 27) {
			/* late frames of an older generation, the hold, or no role */
			uint32_t tag = below(3) == 0 ? AWDL_PN_TAG_NONE : below(2) ? AWDL_PN_TAG_HOLD :
				s->old_tag;

			if (tag == s->t.gen)
				tag = AWDL_PN_TAG_NONE;
			if (below(2)) {
				struct frame f = {tid, (uint8_t)below(4), rnd() & AWDL_PN_MASK,
					(uint16_t)below(4096)};

				step(s, tag, f, false, true);
			} else {
				step_feed(s, tag, tid, 1 + (rnd() & AWDL_PN_MASK) % 100000000ULL);
			}
		} else if (adversary && pick < 29) {
			sim_bump(s, 2);		/* rekey */
			memset(s->next_pn, 0, sizeof(s->next_pn));
		} else if (adversary && pick < 30) {
			sim_bump(s, below(2) ? 1 : 0);	/* stop, or a start */
			if (s->armed)
				memset(s->next_pn, 0, sizeof(s->next_pn));
			if (!s->armed && below(2))
				sim_bump(s, 0);
		} else if (adversary && pick < 31) {
			/* identity change without a key install: its frames are dropped (DROP_ID), nothing resets */
			s->wlan = (uint8_t)(s->wlan + 1);
			s->sta = (uint8_t)below(256);
			memset(s->next_pn, 0, sizeof(s->next_pn));
		} else if (adversary && pick < 33 && s->hold_left) {
			s->hold_left = 0;	/* the clock advances across the hold */
		} else if (!s->armed) {
			sim_bump(s, 0);
		} else if (below(3) == 0) {
			/* a legitimate translated MPDU (its PN shares the TID's counter) */
			s->next_pn[tid] += 1 + (below(10) ? 0 : below(1000));
			s->next_sn[tid] = (s->next_sn[tid] + 1) & 0xfff;
			emit_translated(s, tid, s->next_pn[tid], below(3) ? 1 : 1 + below(4));
		} else {
			/* a legitimate converted MPDU on a random TID */
			n = below(5) ? 1 + below(3) : 1 + below(64);
			s->next_pn[tid] += 1 + (below(10) ? 0 : below(1000));
			s->next_sn[tid] = (s->next_sn[tid] + 1) & 0xfff;
			emit_mpdu(s, tid, s->next_pn[tid], s->next_sn[tid], n, false, false);
		}
	}
}

static void fuzz(uint64_t total)
{
	struct sim *s = calloc(1, sizeof(*s));
	uint64_t done = 0, runs = 0, acc = 0, drp = 0, rst = 0, fds = 0, stl = 0, rpl = 0;

	CHECK(s);
	/* P5: legitimate in-order streams, converted and translated interleaved:
	 * no marked frame is dropped
	 */
	{
		memset(s, 0, sizeof(*s));
		s->t.gen = s->m.gen = AWDL_PN_GEN_FIRST;
		s->wlan = 6;
		s->sta = 3;
		sim_bump(s, 0);
		fuzz_run(s, 500000, false);
		CHECK(s->dropped == 0 && s->accepted + s->feeds == s->events && s->feeds > 1000);
		done += s->events;
		printf("PASS: legitimate in-order streams, %llu sub-frames (%llu translated), 0 drops\n",
		       (unsigned long long)s->events, (unsigned long long)s->feeds);
	}
	while (done < total) {
		memset(s, 0, sizeof(*s));
		s->wlan = (uint8_t)below(256);
		s->sta = (uint8_t)below(256);
		s->t.gen = s->m.gen = AWDL_PN_GEN_FIRST + below(3);
		model_clear(&s->m, -1);
		sim_reset_props(s, -1);
		s->resets = 0;
		s->armed = below(4) != 0;
		fuzz_run(s, 2000 + below(8000), true);
		done += s->events;
		acc += s->accepted;
		drp += s->dropped;
		rst += s->resets;
		fds += s->feeds;
		stl += s->stale;
		rpl += s->replays_dropped;
		runs++;
	}
	/* a run too short for any adversarial stream tests nothing */
	CHECK(runs > 0 && drp > 0 && acc > 0 && fds > 0 && stl > 0 && rpl > 0);
	printf("PASS: %llu fuzz events in %llu streams vs reference model (%llu accepted, "
	       "%llu dropped, %llu feeds, %llu stale-tag frames, %llu replays dropped, "
	       "%llu resets); properties P1-P7 held\n",
	       (unsigned long long)done, (unsigned long long)runs,
	       (unsigned long long)acc, (unsigned long long)drp, (unsigned long long)fds,
	       (unsigned long long)stl, (unsigned long long)rpl, (unsigned long long)rst);
	free(s);
}

#ifdef AWDL_PN_LIBFUZZER
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static struct awdl_pn_table t;
	static struct model m;
	size_t i;
	bool reset;

	if (size < 1 || size > 4096)
		return 0;
	if (data[0] & 1) {
		memset(&t, 0, sizeof(t));
		model_clear(&m, -1);
		m.gen = t.gen = AWDL_PN_GEN_FIRST;
	}
	for (i = 1; i + 6 <= size; i += 6) {
		uint8_t tid = data[i] & 15, pf = (data[i] >> 4) & 3, w = data[i + 1] & 1;
		uint64_t pn = (uint64_t)data[i + 2] | ((uint64_t)(data[i + 3] & 3) << 8);
		uint16_t sn = (uint16_t)(data[i + 4] | ((data[i + 5] & 15) << 8));
		uint32_t tag = (data[i + 1] >> 2) & 3;

		CHECK(model_check(&m, tag, w, 0, tid, pn, sn, pf) ==
		      awdl_pn_table_check(&t, tag, w, 0, tid, pn, sn, pf, &reset));
	}
	return 0;
}
#else
int main(int argc, char **argv)
{
	uint64_t total = argc > 1 ? strtoull(argv[1], NULL, 10) : 10000000ULL;

	golden();
	qm_differential();
	tag_rules();
	table_rules();
	identity_reset();
	drop_old_keeps_open();
	dup_after_last_rejected();
	seed_after_rekey();
	seed_at_role_start();
	feed_rules();
	fuzz(total);
	return 0;
}
#endif
