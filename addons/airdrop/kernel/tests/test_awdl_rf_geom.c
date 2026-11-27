/* Exhaustive host test of include/nic/awdl_rf_geom.h (patch 0030).
 *
 * The accepted input set must equal the set derived by two independent
 * oracles: (a) a hand-written channel list from the IEEE 802.11 channelization
 * (pairs and blocks, not copied from the table), and (b) the driver's own
 * nicGetS1() extracted from nic/nic.c. Reason codes are checked against a
 * table-driven reference. With a 0029 tree the 80 MHz subset is compared with
 * the old awdl_rf_profile().
 */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "awdl_rf_geom.h"
#include "geom-fixed.h"
#include "geom-oracle-b.h"
#ifdef HAVE_OLD_PROFILE
#include "geom-old.h"
#endif

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); \
	abort(); } } while (0)

/* --- oracle (a): channelization lists ---------------------------------------- */
static const uint8_t ch5[] = {36, 40, 44, 48, 52, 56, 60, 64, 100, 104, 108, 112, 116,
	120, 124, 128, 132, 136, 140, 144, 149, 153, 157, 161, 165};
static const uint8_t pairs40[][2] = {{36, 40}, {44, 48}, {52, 56}, {60, 64}, {100, 104},
	{108, 112}, {116, 120}, {124, 128}, {132, 136}, {140, 144}, {149, 153}, {157, 161}};
static const uint8_t blocks80[][4] = {{36, 40, 44, 48}, {52, 56, 60, 64},
	{100, 104, 108, 112}, {116, 120, 124, 128}, {132, 136, 140, 144}, {149, 153, 157, 161}};
static const uint8_t dfs5[] = {52, 56, 60, 64, 100, 104, 108, 112, 116, 120, 124, 128,
	132, 136, 140, 144};

static uint8_t valid20[256], c40[256], sco40[256], c80[256], isdfs[256], valid24[256];

struct expect {
	uint8_t band, pri, sco, width, s1, s2;
	struct awdl_rf_geom out;
};
static struct expect exps[512];
static unsigned nexp;

static void add(uint8_t band, uint8_t pri, uint8_t sco, uint8_t width, uint8_t s1,
	uint8_t nsub, const uint8_t *sub, uint8_t centre)
{
	struct expect *e = &exps[nexp++];

	assert(nexp <= 512);
	memset(e, 0, sizeof(*e));
	e->band = band; e->pri = pri; e->sco = sco; e->width = width; e->s1 = s1; e->s2 = 0;
	e->out.band = band; e->out.pri = pri; e->out.sco = sco; e->out.width = width;
	e->out.s1 = centre; e->out.s2 = 0; e->out.nsub = nsub;
	memcpy(e->out.sub, sub, nsub);
	e->out.dfs = band == 2 && isdfs[pri];
	e->out.validated = band == 2 && pri == 36 && sco == 1 && width == 1 && centre == 42;
}

static void build_oracle(void)
{
	unsigned i, j;
	uint8_t sub[4];

	for (i = 0; i < sizeof(ch5); i++)
		valid20[ch5[i]] = 1;
	for (i = 0; i < sizeof(dfs5); i++)
		isdfs[dfs5[i]] = 1;
	for (i = 0; i < sizeof(pairs40) / 2; i++) {
		uint8_t lo = pairs40[i][0], hi = pairs40[i][1];

		c40[lo] = c40[hi] = (uint8_t)((lo + hi) / 2);
		sco40[lo] = 1;	/* SCA: the secondary channel is above */
		sco40[hi] = 3;	/* SCB */
	}
	for (i = 0; i < sizeof(blocks80) / 4; i++)
		for (j = 0; j < 4; j++)
			c80[blocks80[i][j]] = (uint8_t)((blocks80[i][0] + blocks80[i][3]) / 2);
	for (i = 1; i <= 13; i++)
		valid24[i] = 1;

	for (i = 1; i <= 13; i++) {		/* 2.4 GHz */
		sub[0] = (uint8_t)i;
		add(1, i, 0, 0, 0, 1, sub, i);
		add(1, i, 0, 0, i, 1, sub, i);
		if (i + 4 <= 13) {
			sub[1] = (uint8_t)(i + 4);
			add(1, i, 1, 0, 0, 2, sub, i + 2);
			add(1, i, 1, 0, i + 2, 2, sub, i + 2);
		}
		if ((int)i - 4 >= 1) {
			sub[0] = (uint8_t)(i - 4);
			sub[1] = (uint8_t)i;
			add(1, i, 3, 0, 0, 2, sub, i - 2);
			add(1, i, 3, 0, i - 2, 2, sub, i - 2);
		}
	}
	for (i = 0; i < sizeof(ch5); i++) {	/* 5 GHz */
		uint8_t ch = ch5[i];

		sub[0] = ch;
		add(2, ch, 0, 0, 0, 1, sub, ch);
		add(2, ch, 0, 0, ch, 1, sub, ch);
		if (c40[ch]) {
			sub[0] = sco40[ch] == 1 ? ch : (uint8_t)(ch - 4);
			sub[1] = (uint8_t)(sub[0] + 4);
			add(2, ch, sco40[ch], 0, 0, 2, sub, c40[ch]);
			add(2, ch, sco40[ch], 0, c40[ch], 2, sub, c40[ch]);
		}
		if (c80[ch]) {
			for (j = 0; j < 4; j++)
				sub[j] = (uint8_t)(c80[ch] - 6 + 4 * j);
			add(2, ch, sco40[ch], 1, c80[ch], 4, sub, c80[ch]);
		}
	}
}

/* Reference for the reason code, table driven from the lists above. */
static int oracle_reason(uint8_t band, uint8_t pri, uint8_t sco, uint8_t width, uint8_t s1,
	uint8_t s2)
{
	uint8_t c;

	if (band != 1 && band != 2)
		return AWDL_RF_GEOM_E_BAND;
	if (width > 1 || (width == 1 && band != 2))
		return AWDL_RF_GEOM_E_WIDTH;
	if (band == 1) {
		if (!valid24[pri])
			return AWDL_RF_GEOM_E_PRI;
		if (sco == 0)
			c = pri;
		else if (sco == 1 && pri + 4 <= 13)
			c = pri + 2;
		else if (sco == 3 && pri - 4 >= 1)
			c = pri - 2;
		else
			return AWDL_RF_GEOM_E_SCO;
		if (s1 && s1 != c)
			return AWDL_RF_GEOM_E_S1;
	} else {
		if (!valid20[pri])
			return AWDL_RF_GEOM_E_PRI;
		if (width == 1) {
			if (!c80[pri])
				return AWDL_RF_GEOM_E_PRI;
			if (sco != sco40[pri])
				return AWDL_RF_GEOM_E_SCO;
			if (s1 != c80[pri])
				return AWDL_RF_GEOM_E_S1;
		} else {
			if (sco == 0)
				c = pri;
			else if (c40[pri] && sco == sco40[pri])
				c = c40[pri];
			else
				return AWDL_RF_GEOM_E_SCO;
			if (s1 && s1 != c)
				return AWDL_RF_GEOM_E_S1;
		}
	}
	return s2 ? AWDL_RF_GEOM_E_S2 : AWDL_RF_GEOM_OK;
}

static const struct expect *lookup(uint8_t band, uint8_t pri, uint8_t sco, uint8_t width,
	uint8_t s1, uint8_t s2)
{
	unsigned i;

	for (i = 0; i < nexp; i++)
		if (exps[i].band == band && exps[i].pri == pri && exps[i].sco == sco &&
		    exps[i].width == width && exps[i].s1 == s1 && exps[i].s2 == s2)
			return &exps[i];
	return NULL;
}

static bool geom_equal(const struct awdl_rf_geom *a, const struct awdl_rf_geom *b)
{
	return !memcmp(a, b, sizeof(*a));
}

static int cmp_geom(const void *a, const void *b)
{
	const struct awdl_rf_geom *x = a, *y = b;

	return memcmp(x, y, sizeof(*x));
}

int main(int argc, char **argv)
{
	static const uint8_t bands[] = {0, 1, 2, 3, 4, 5, 255};
	static const uint8_t scos[] = {0, 1, 2, 3, 4, 255};
	static const uint8_t widths[] = {0, 1, 2, 3, 4, 5, 255};
	static const uint8_t s2s[] = {0, 1, 42, 50, 155, 163, 255};
	static struct awdl_rf_geom outs[512];
	unsigned b, p, c, w, s, t, i, accepted = 0, distinct = 0, validated = 0, dfs = 0;
	unsigned long long calls = 0, old_both __attribute__((unused)) = 0,
		old_only __attribute__((unused)) = 0, old_171 __attribute__((unused)) = 0;
	struct awdl_rf_geom g;
	const char *golden = argc > 1 ? argv[1] : NULL;
	int write_golden = argc > 2 && !strcmp(argv[2], "--write");

	build_oracle();
	if (nexp != 184) fprintf(stderr, "nexp=%u\n", nexp);
	CHECK(nexp == 184);
	CHECK(awdl_rf_rows5[0].pri == 36);

	/* the stock default 2.4 GHz SCO (nicGetSco) is always an accepted geometry */
	for (i = 1; i <= 13; i++)
		CHECK(lookup(1, i, i > 7 ? 3 : 1, 0, 0, 0));

	for (b = 0; b < sizeof(bands); b++)
	for (p = 0; p < 256; p++)
	for (c = 0; c < sizeof(scos); c++)
	for (w = 0; w < sizeof(widths); w++)
	for (s = 0; s < 256; s++)
	for (t = 0; t < sizeof(s2s); t++) {
		uint8_t band = bands[b], sco = scos[c], width = widths[w], s2 = s2s[t];
		int r, want;

		memset(&g, 0xa5, sizeof(g));
		r = awdl_rf_geom(band, (uint8_t)p, sco, width, (uint8_t)s, s2, &g);
		want = oracle_reason(band, (uint8_t)p, sco, width, (uint8_t)s, s2);
		calls++;
		if (r != want) {
			fprintf(stderr, "reason %d want %d for %u/%u/%u/%u/%u/%u\n", r, want,
				band, p, sco, width, s, s2);
			abort();
		}
#ifdef HAVE_OLD_PROFILE
		{
			bool old = awdl_rf_profile(band, (uint8_t)p, sco, width, (uint8_t)s, s2);

			if (width != 1)
				CHECK(!old);	/* every non-80 geometry is a widening */
			if (width == 1) {
				if (old && s == 171) {
					old_171++;
					CHECK(r != 0);	/* outside this build's channel plan */
				} else {
					CHECK(old == (r == 0));
				}
				old_both += old && r == 0;
				old_only += old && r != 0 && s != 171;
			}
		}
#endif
		if (r)
			continue;
		{
			const struct expect *e = lookup(band, (uint8_t)p, sco, width, (uint8_t)s, s2);

			CHECK(e);
			CHECK(geom_equal(&g, &e->out));
		}
		/* idempotent on its own output: a started geometry can always be stopped */
		{
			struct awdl_rf_geom again;

			CHECK(awdl_rf_geom(g.band, g.pri, g.sco, g.width, g.s1, g.s2, &again) == 0);
			CHECK(geom_equal(&g, &again));
		}
		/* inside the 5 GHz plan the driver already supports (op1/op5 share it) */
		CHECK(awdl_fixed_channel_supported(g.band, g.pri));
		/* 80 MHz: the output is the input */
		if (width == 1)
			CHECK(g.band == band && g.pri == p && g.sco == sco && g.width == width &&
			      g.s1 == s && g.s2 == s2);
		/* widths 1, 2, 4 sub-channels, ascending, 4 apart, containing the primary */
		CHECK(g.nsub == (g.width == 1 ? 4 : g.sco == 0 ? 1 : 2));
		{
			int found = 0;

			for (i = 0; i < g.nsub; i++) {
				if (i)
					CHECK(g.sub[i] == g.sub[i - 1] + 4);
				found |= g.sub[i] == g.pri;
			}
			CHECK(found);
		}
		accepted++;
		for (i = 0; i < distinct; i++)
			if (geom_equal(&outs[i], &g))
				break;
		if (i == distinct)
			outs[distinct++] = g;
	}
	CHECK(accepted == 184);
	CHECK(distinct == 104);
	/* every oracle tuple is accepted (the sweep accepted exactly 184, all in the list) */
	for (i = 0; i < nexp; i++) {
		CHECK(awdl_rf_geom(exps[i].band, exps[i].pri, exps[i].sco, exps[i].width,
				   exps[i].s1, exps[i].s2, &g) == 0);
		CHECK(geom_equal(&g, &exps[i].out));
	}
	for (i = 0; i < distinct; i++) {
		validated += outs[i].validated;
		dfs += outs[i].dfs;
	}
	CHECK(validated == 1);
	{
		unsigned n24 = 0, n20 = 0, n40 = 0, n80 = 0;

		for (i = 0; i < distinct; i++) {
			n24 += outs[i].band == 1;
			n20 += outs[i].band == 2 && outs[i].width == 0 && outs[i].sco == 0;
			n40 += outs[i].band == 2 && outs[i].width == 0 && outs[i].sco != 0;
			n80 += outs[i].width == 1;
		}
		CHECK(n24 == 31 && n20 == 25 && n40 == 24 && n80 == 24);
		/* DFS: rows 52..64 and 100..144 are 16 channels: 16 + 16 + 16 geometries
		 * minus none; 20 MHz 16, 40 MHz 16, 80 MHz 16 */
		CHECK(dfs == 48);
	}

	/* oracle (b): the driver's own nicGetS1 */
	for (p = 0; p < 256; p++)
		for (c = 0; c < 4; c++) {
			uint8_t s1_20 = nicGetS1(BAND_2G4, p, c, MAX_BW_20MHZ);
			uint8_t s1_40 = nicGetS1(BAND_2G4, p, c, MAX_BW_40MHZ);
			int ok20 = awdl_rf_geom(1, p, 0, 0, 0, 0, &g) == 0;
			int ok40 = awdl_rf_geom(1, p, c, 0, 0, 0, &g) == 0;

			if (p >= 1 && p <= 13) {
				CHECK(ok20 && s1_20 == p);
				if (c == 1 || c == 3) {
					CHECK(ok40 == (s1_40 != 0));
					if (ok40)
						CHECK(g.s1 == s1_40 && g.width == 0 && g.sco == c);
				} else if (c == 0) {
					CHECK(ok40 && g.s1 == p);
				} else {
					CHECK(!ok40);
				}
			} else {
				CHECK(!ok20 && !ok40);
			}
		}
	for (i = 0; i < sizeof(ch5); i++) {
		uint8_t pri = ch5[i];

		CHECK(awdl_rf_geom(2, pri, 0, 0, 0, 0, &g) == 0 &&
		      nicGetS1(BAND_5G, pri, 0, MAX_BW_20MHZ) == g.s1);
		for (c = 1; c <= 3; c += 2) {
			uint8_t d40 = nicGetS1(BAND_5G, pri, c, MAX_BW_40MHZ);
			uint8_t d80 = nicGetS1(BAND_5G, pri, c, MAX_BW_80MHZ);

			if (awdl_rf_geom(2, pri, c, 0, 0, 0, &g) == 0)
				CHECK(g.s1 == d40 && d40 != 0);
			else
				CHECK(!d40 || c != sco40[pri]);
			if (awdl_rf_geom(2, pri, c, 1, d80, 0, &g) == 0)
				CHECK(g.s1 == d80 && d80 != 0 && c == sco40[pri]);
			else
				CHECK(!d80 || c != sco40[pri]);
		}
	}
	printf("PASS: %llu calls; accepted set = oracle (a) = 184 tuples / 104 geometries "
	       "(2.4 GHz 13+9+9, 5 GHz 25+24+24), reason codes, idempotence, nicGetS1 (b)\n", calls);
#ifdef HAVE_OLD_PROFILE
	/* 80 MHz: identical to 0029's awdl_rf_profile except S1 171 (outside the channel plan) */
	CHECK(old_only == 0 && old_both == 24 && old_171 > 0);
	printf("PASS: 80 MHz subset equals 0029 awdl_rf_profile (24 tuples) except S1=171 "
	       "(%llu accepted there by 0029); every non-80 tuple was rejected by 0029\n", old_171);
#endif
	/* golden file of the 104 geometries */
	qsort(outs, distinct, sizeof(outs[0]), cmp_geom);
	if (golden) {
		FILE *f = fopen(golden, write_golden ? "w" : "r");
		char line[256], want[256];

		CHECK(f);
		if (write_golden)
			fprintf(f, "# band pri sco width s1 s2 nsub sub0 sub1 sub2 sub3 dfs validated\n");
		else
			CHECK(fgets(line, sizeof(line), f));
		for (i = 0; i < distinct; i++) {
			snprintf(want, sizeof(want), "%u %u %u %u %u %u %u %u %u %u %u %u %u\n",
				 outs[i].band, outs[i].pri, outs[i].sco, outs[i].width, outs[i].s1,
				 outs[i].s2, outs[i].nsub, outs[i].sub[0], outs[i].sub[1],
				 outs[i].sub[2], outs[i].sub[3], outs[i].dfs, outs[i].validated);
			if (write_golden)
				fputs(want, f);
			else
				CHECK(fgets(line, sizeof(line), f) && !strcmp(line, want));
		}
		if (!write_golden)
			CHECK(!fgets(line, sizeof(line), f));
		fclose(f);
		puts(write_golden ? "WROTE: golden geometry list" :
		     "PASS: the 104 geometries equal tests/golden/awdl-rf-geometries.txt");
	}
	return 0;
}
