/* Host test of include/nic/awdl_census.h, the helpers the driver itself uses. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "awdl_census.h"

#define CHECK(c) do { if (!(c)) { \
	fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

#define PKT_LEN 554 /* 14 eth + 20 ip + 8 udp + 512 body */

static void make_packet(uint8_t *f, uint32_t seq)
{
	uint32_t i;
	uint8_t *ip = f + 14, *udp = ip + 20, *body = udp + 8;

	memset(f, 0, 2048);
	f[12] = 8;
	ip[0] = 0x45;
	ip[2] = (540) >> 8; ip[3] = 540 & 0xff;
	ip[9] = 17;
	udp[0] = 41494 >> 8; udp[1] = 41494 & 0xff;
	udp[4] = 520 >> 8; udp[5] = 520 & 0xff;
	memcpy(body, "AWDLUDP1", 8);
	memcpy(body + 8, "0123456789abcdef", 16);
	body[24] = seq >> 24; body[25] = seq >> 16; body[26] = seq >> 8; body[27] = seq;
	for (i = 28; i < 512; i++)
		body[i] = (uint8_t)((seq + i) % 251);
}

static int run(uint8_t *f, uint16_t len, bool ht, bool span, uint32_t *seq, uint32_t *tag)
{
	return awdl_probe_match(f, len, ht, span, seq, tag);
}

static void test_reasons(void)
{
	static uint8_t f[2048];
	uint32_t seq = 0, tag[2];

	make_packet(f, 17);
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_PROBE_ACCEPT);
	CHECK(seq == 17 && tag[0] == 0x01234567 && tag[1] == 0x89abcdef);
	CHECK(run(f, PKT_LEN, false, true, &seq, tag) == AWDL_REJ_NOHDRTRAN);
	CHECK(run(f, 553, true, true, &seq, tag) == AWDL_REJ_LENGTH);
	CHECK(run(f, 1601, true, true, &seq, tag) == AWDL_REJ_LENGTH);
	CHECK(run(f, 1600, true, true, &seq, tag) != AWDL_REJ_LENGTH);
	CHECK(run(f, PKT_LEN, true, false, &seq, tag) == AWDL_REJ_SPAN);
	f[13] = 0x06; /* ARP */
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_REJ_ETHERTYPE);
	make_packet(f, 17); f[14] = 0x65; /* version 6 */
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_REJ_IPFIELDS);
	make_packet(f, 17); f[14 + 9] = 6; /* TCP */
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_REJ_IPFIELDS);
	make_packet(f, 17); f[14 + 6] = 0x20; /* more fragments */
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_REJ_IPFIELDS);
	make_packet(f, 17); f[14 + 3] = 100; /* total length */
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_REJ_IPFIELDS);
	make_packet(f, 17); f[14 + 20 + 1] = 1; /* port */
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_REJ_UDP);
	make_packet(f, 17); f[14 + 20 + 5] = 7; /* udp length */
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_REJ_UDP);
	make_packet(f, 17); f[14 + 28 + 7] = '2'; /* magic */
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_REJ_UDP);
	make_packet(f, 17); f[14 + 28 + 8] = 'G'; /* tag not hex */
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_REJ_TAGHEX);
	make_packet(f, 600);
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_REJ_SEQ);
	make_packet(f, 599);
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_PROBE_ACCEPT && seq == 599);
	make_packet(f, 17); f[14 + 28 + 300] ^= 1; /* pattern */
	CHECK(run(f, PKT_LEN, true, true, &seq, tag) == AWDL_REJ_PATTERN);
	/* IP options (ihl 24) are accepted when lengths agree. */
	make_packet(f, 5);
	memmove(f + 14 + 24, f + 14 + 20, 540 - 20 + 0);
	f[14] = 0x46; f[14 + 3] = 544 & 0xff; f[14 + 2] = 544 >> 8;
	CHECK(run(f, 14 + 544, true, true, &seq, tag) == AWDL_PROBE_ACCEPT && seq == 5);
	puts("PASS: probe classification, every reject reason and boundaries");
}

/* The probe's accept condition exactly as it was before the refactor
 * (patch 0027 nic_rx.c), kept here as the differential reference.
 */
static bool old_accept(const uint8_t *frame, uint16_t length, bool hdrtran,
	bool span_ok, uint32_t *seq_out)
{
	const uint8_t *ip, *udp, *body;
	uint16_t ihl, port;
	uint32_t i, seq;

	if (!hdrtran || length < 554 || length > 1600 || !span_ok ||
	    frame[12] != 8 || frame[13] != 0)
		return false;
	ip = frame + 14;
	ihl = (ip[0] & 15) * 4;
	if ((ip[0] >> 4) != 4 || ip[9] != 17 || ihl < 20 ||
	    length < 14 + ihl + 520 || (((ip[6] << 8) | ip[7]) & 0x3fff) ||
	    ((ip[2] << 8) | ip[3]) != ihl + 520)
		return false;
	udp = ip + ihl;
	port = (udp[0] << 8) | udp[1];
	body = udp + 8;
	if ((port != 41494 && port != 41495) || ((udp[4] << 8) | udp[5]) != 520 ||
	    memcmp(body, "AWDLUDP1", 8))
		return false;
	for (i = 8; i < 24; i++)
		if (!((body[i] >= '0' && body[i] <= '9') ||
		      (body[i] >= 'a' && body[i] <= 'f')))
			return false;
	seq = ((uint32_t)body[24] << 24) | ((uint32_t)body[25] << 16) |
		((uint32_t)body[26] << 8) | body[27];
	if (seq >= 600)
		return false;
	for (i = 28; i < 512; i++)
		if (body[i] != (uint8_t)((seq + i) % 251))
			return false;
	*seq_out = seq;
	return true;
}

static void test_differential(void)
{
	static uint8_t base[2048], f[2048];
	uint32_t n, i, j, seq_old, seq_new, tag[2], agree_accept = 0;
	uint16_t len;
	bool ht, span;

	srand(777);
	make_packet(base, 321);
	for (n = 0; n < 300000; n++) {
		memcpy(f, base, sizeof(base));
		for (i = 0, j = rand() % 4; i < j; i++)
			f[rand() % 700] = (uint8_t)rand();
		len = (rand() % 8) ? PKT_LEN : (uint16_t)(540 + rand() % 1100);
		ht = rand() % 16 != 0;
		span = rand() % 16 != 0;
		seq_old = seq_new = 0;
		bool a = old_accept(f, len, ht, span, &seq_old);
		bool b = awdl_probe_match(f, len, ht, span, &seq_new, tag) ==
			AWDL_PROBE_ACCEPT;
		CHECK(a == b);
		if (a) {
			CHECK(seq_old == seq_new);
			agree_accept++;
		}
	}
	CHECK(agree_accept > 1000);
	puts("PASS: refactored classifier accepts exactly what the 0027 probe accepted");
}

static void test_fuzz(void)
{
	static uint8_t base[2048], f[2048];
	uint32_t seq, tag[2], n, hits[AWDL_REJ_NUM] = {0}, accepted = 0, i, j;
	int r;

	srand(12345);
	make_packet(base, 42);
	for (n = 0; n < 200000; n++) {
		memcpy(f, base, sizeof(base));
		for (i = 0, j = 1 + rand() % 3; i < j; i++)
			f[rand() % PKT_LEN] = (uint8_t)rand();
		r = run(f, PKT_LEN, true, true, &seq, tag);
		CHECK(r == AWDL_PROBE_ACCEPT || (r >= 0 && r < AWDL_REJ_NUM));
		if (r == AWDL_PROBE_ACCEPT) {
			accepted++;
			CHECK(seq < 600);
			for (i = 28; i < 512; i++)
				CHECK(f[14 + 28 + i] == (uint8_t)((seq + i) % 251));
		} else
			hits[r]++;
	}
	CHECK(accepted > 0);
	CHECK(hits[AWDL_REJ_PATTERN] > 0 && hits[AWDL_REJ_ETHERTYPE] > 0);
	puts("PASS: 200000 mutated frames classify without fault or false accept");
}

static void test_buckets(void)
{
	static const uint16_t edge[][2] = {{0, 0}, {199, 0}, {200, 1}, {553, 1},
		{554, 2}, {1600, 2}, {1601, 3}, {65535, 3}};
	bool seen[AWDL_CENSUS_CELLS] = {false};
	uint32_t i, h, fm, l;
	static const uint16_t lens[4] = {10, 300, 600, 2000};

	for (i = 0; i < sizeof(edge) / sizeof(edge[0]); i++)
		CHECK(awdl_census_bucket(edge[i][0]) == edge[i][1]);
	for (h = 0; h < 2; h++)
		for (fm = 0; fm < 4; fm++)
			for (l = 0; l < 4; l++) {
				uint32_t k = awdl_census_index(h, fm, lens[l]);
				CHECK(k < AWDL_CENSUS_CELLS && !seen[k]);
				CHECK(k == (h * 4 + fm) * 4 + l);
				seen[k] = true;
			}
	CHECK(awdl_census_index(true, 7, 100) == awdl_census_index(true, 3, 100));
	puts("PASS: census index is a bijection over hdrtran/format/length");
}

static void write_record(FILE *out, uint16_t id, uint16_t seq, const uint8_t *body,
	uint16_t len)
{
	uint8_t h[16] = {0x9a, 0xc9, 0xd9, 0x44, 1, 0};

	awdl_put16(h + 6, seq);
	awdl_put16(h + 12, id);
	awdl_put16(h + 14, len);
	fwrite(h, 1, sizeof(h), out);
	fwrite(body, 1, len, out);
}

static void test_pack(const char *path)
{
	uint8_t body[AWDL_A008_BODY], other[304];
	uint32_t census[AWDL_CENSUS_CELLS], reject[AWDL_REJ_NUM];
	uint32_t note[AWDL_NOTE_COUNT], pkt[AWDL_PKT_TYPES], i;
	FILE *out = fopen(path, "wb");

	CHECK(out);
	for (i = 0; i < AWDL_CENSUS_CELLS; i++) census[i] = i * 3 + 1;
	for (i = 0; i < AWDL_REJ_NUM; i++) reject[i] = 100 + i;
	for (i = 0; i < AWDL_NOTE_COUNT; i++) note[i] = 200 + i;
	for (i = 0; i < AWDL_PKT_TYPES; i++) pkt[i] = 1000 + i;
	memset(other, 0xee, sizeof(other));
	fputs("garbage-before-first-record", out);
	/* begin: all counters zero except absolute packet-type baseline */
	{
		uint32_t z[AWDL_CENSUS_CELLS] = {0}, zr[AWDL_REJ_NUM] = {0};
		uint32_t zn[AWDL_NOTE_COUNT] = {0}, base[AWDL_PKT_TYPES];

		for (i = 0; i < AWDL_PKT_TYPES; i++) base[i] = 900 + i;
#ifdef AWDL_A009_BODY
		{	/* raw A-MSDU counters: the driver writes them just before 0xa008 */
			uint32_t zc[AWDL_AMSDU_C_NUM] = {0};
			uint8_t amsdu[AWDL_A009_BODY];

			awdl_pack_a009(amsdu, 0, 1, 263, 1, zc);
			write_record(out, 0xa009, 0, amsdu, AWDL_A009_BODY);
		}
#endif
		awdl_pack_a008(body, 0, 263, 1, z, zr, zn, base, 0, 2, 0x1234);
		write_record(out, 0xa008, 1, body, AWDL_A008_BODY);
	}
	write_record(out, 0x000c, 2, other, sizeof(other));
#ifdef AWDL_A009_BODY
	{
		uint32_t counter[AWDL_AMSDU_C_NUM];
		uint8_t amsdu[AWDL_A009_BODY];

		for (i = 0; i < AWDL_AMSDU_C_NUM; i++)
			counter[i] = 5000 + i * 7;
		awdl_pack_a009(amsdu, 1, 1, 263, 0x0102030405060708ULL, counter);
		CHECK(AWDL_A009_BODY == 16 + 4 * AWDL_AMSDU_C_NUM && AWDL_AMSDU_C_NUM == 56);
		CHECK(amsdu[0] == 1 && amsdu[1] == 1 && amsdu[2] == 1 && amsdu[3] == AWDL_AMSDU_C_NUM);
		CHECK(amsdu[4] == 7 && amsdu[5] == 1 && amsdu[8] == 8 && amsdu[15] == 1);
		CHECK(AWDL_AMSDU_C_NORFB == AWDL_AMSDU_C_PARSE + 16 && AWDL_AMSDU_C_OK == 29);
		/* 0030 appends 12 counters behind the 39 of 0029 (wire order = enum order) */
		CHECK(AWDL_AMSDU_C_SEG_FIRST_UNK == 38 && AWDL_AMSDU_C_GATE_PN == 39 &&
		      AWDL_AMSDU_C_PN_MISSING_OBS == 40 && AWDL_AMSDU_C_PN_SEED == 41 &&
		      AWDL_AMSDU_C_PN_NEW == 42 && AWDL_AMSDU_C_PN_CONT == 43 &&
		      AWDL_AMSDU_C_PN_DROP_OLD == 44 && AWDL_AMSDU_C_PN_DROP_CONT == 45 &&
		      AWDL_AMSDU_C_PN_DROP_HOLD == 46 && AWDL_AMSDU_C_PN_DROP_ID == 47 &&
		      AWDL_AMSDU_C_PN_WOULD == 48 && AWDL_AMSDU_C_PN_REKEY == 49 &&
		      AWDL_AMSDU_C_PN_RESET == 50 &&
		      /* patch 0031, appended */
		      AWDL_AMSDU_C_PN_DROP_GEN == 51 && AWDL_AMSDU_C_PN_FEED_SEED == 52 &&
		      AWDL_AMSDU_C_PN_FEED_RAISED == 53 && AWDL_AMSDU_C_PN_FEED_NOT_ABOVE == 54 &&
		      AWDL_AMSDU_C_PN_SHADOW == 55);
		CHECK(AWDL_A009_BODY == 240);
		for (i = 0; i < AWDL_AMSDU_C_NUM; i++) {
			uint32_t v = amsdu[16 + 4 * i] | (amsdu[17 + 4 * i] << 8) |
				((uint32_t)amsdu[18 + 4 * i] << 16) | ((uint32_t)amsdu[19 + 4 * i] << 24);
			CHECK(v == 5000 + i * 7);
		}
		write_record(out, 0xa009, 3, amsdu, AWDL_A009_BODY);
	}
#endif
	awdl_pack_a008(body, 1, 263, 0x0102030405060708ULL, census, reject, note, pkt,
		0, 2, 0x1234);
	CHECK(body[0] == 1 && body[1] == 1 && body[248] == 0 && body[249] == 2);
	CHECK(body[4] == 7 && body[5] == 1 && body[8] == 8 && body[15] == 1);
	write_record(out, 0xa008, 4, body, AWDL_A008_BODY);
	fclose(out);
	puts("PASS: 0xa008 packed (layout verified by decoder in runner)");
}

int main(int argc, char **argv)
{
	CHECK(argc == 2);
	test_reasons();
	test_fuzz();
	test_differential();
	test_buckets();
	test_pack(argv[1]);
	return 0;
}
