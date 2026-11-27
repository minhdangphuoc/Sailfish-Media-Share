/* Host test of include/nic/awdl_amsdu.h, the parser the driver itself uses to
 * convert an untranslated own-station QoS A-MSDU. Build with
 * -fsanitize=address,undefined: every frame is handed to the parser with no
 * readable byte before or after it, so a one-byte over-read aborts the test.
 */
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#include "awdl_census.h"
#include "awdl_amsdu.h"

#ifndef __SANITIZE_ADDRESS__
#ifdef __has_feature
#if __has_feature(address_sanitizer)
#define __SANITIZE_ADDRESS__ 1
#endif
#endif
#endif
#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/asan_interface.h>
#define HAVE_ASAN 1
#define POISON(p, n) ASAN_POISON_MEMORY_REGION(p, n)
#define UNPOISON(p, n) ASAN_UNPOISON_MEMORY_REGION(p, n)
#else
#define HAVE_ASAN 0
#define POISON(p, n) ((void)(p), (void)(n))
#define UNPOISON(p, n) ((void)(p), (void)(n))
#endif

#define CHECK(c) do { if (!(c)) { \
	fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

#define MAXF 8192
static const uint8_t own[6] = {0x50, 0x56, 0xa8, 0x07, 0x00, 0x4e};
static const uint8_t bssid[6] = {0x28, 0xd1, 0x27, 0x5a, 0x70, 0xa8};
static const uint8_t pc[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55};
static const uint8_t rfc1042[6] = {0xaa, 0xaa, 0x03, 0x00, 0x00, 0x00};
static const uint8_t tunnel[6] = {0xaa, 0xaa, 0x03, 0x00, 0x00, 0xf8};

/* --- frame builder ------------------------------------------------------ */

#define PKT_LEN 554 /* the numbered UDP packet of test_awdl_census.c */
static void make_packet(uint8_t *f, uint32_t seq)
{
	uint32_t i;
	uint8_t *ip = f + 14, *udp = ip + 20, *body = udp + 8;

	memset(f, 0, PKT_LEN);
	memcpy(f, own, 6);
	memcpy(f + 6, pc, 6);
	f[12] = 8;
	ip[0] = 0x45;
	ip[2] = 540 >> 8; ip[3] = 540 & 0xff;
	ip[9] = 17;
	udp[0] = 41494 >> 8; udp[1] = 41494 & 0xff;
	udp[4] = 520 >> 8; udp[5] = 520 & 0xff;
	memcpy(body, "AWDLUDP1", 8);
	memcpy(body + 8, "0123456789abcdef", 16);
	body[24] = seq >> 24; body[25] = seq >> 16; body[26] = seq >> 8; body[27] = seq;
	for (i = 28; i < 512; i++)
		body[i] = (uint8_t)((seq + i) % 251);
}

struct spec {
	const uint8_t *da, *sa;
	const uint8_t *msdu;
	uint32_t msdu_len;
};

/* 802.11 QoS Data header: 26 bytes, or 30 when the Order bit (HT Control) is
 * set. Returns its length.
 */
static uint32_t build_hdr(uint8_t *out, uint16_t fc, uint16_t sn, uint16_t qos,
	const uint8_t *ra, const uint8_t *ta)
{
	memset(out, 0, 30);
	out[0] = fc & 0xff; out[1] = fc >> 8;
	memcpy(out + 4, ra, 6);
	memcpy(out + 10, ta, 6);
	memcpy(out + 16, pc, 6);
	out[22] = (sn << 4) & 0xff; out[23] = sn >> 4;
	out[24] = qos & 0xff; out[25] = qos >> 8;
	if (!(fc & 0x8000))
		return 26;
	out[26] = 0x11; out[27] = 0x22; out[28] = 0x33; out[29] = 0x44;
	return 30;
}

/* Header + sub-frames. Each sub-frame is padded to a multiple of 4 of its own
 * length, except the last, which gets last_pad bytes.
 */
static uint32_t build2(uint8_t *out, uint16_t fc, uint16_t sn, uint16_t qos,
	const uint8_t *ra, const uint8_t *ta, const struct spec *subs, uint32_t n,
	uint32_t last_pad)
{
	uint32_t pos = build_hdr(out, fc, sn, qos, ra, ta), i, k;

	for (i = 0; i < n; i++) {
		uint32_t sub_len = 14 + subs[i].msdu_len;
		uint32_t pad = i + 1 < n ? (4 - (sub_len & 3)) & 3 : last_pad;

		memcpy(out + pos, subs[i].da, 6);
		memcpy(out + pos + 6, subs[i].sa, 6);
		out[pos + 12] = subs[i].msdu_len >> 8;
		out[pos + 13] = subs[i].msdu_len & 0xff;
		if (subs[i].msdu_len)
			memcpy(out + pos + 14, subs[i].msdu, subs[i].msdu_len);
		pos += sub_len;
		for (k = 0; k < pad; k++)
			out[pos++] = 0;
	}
	return pos;
}

static uint32_t snap_msdu(uint8_t *m, const uint8_t *llc, uint16_t proto,
	const uint8_t *payload, uint32_t len)
{
	memcpy(m, llc, 6);
	m[6] = proto >> 8; m[7] = proto & 0xff;
	memcpy(m + 8, payload, len);
	return 8 + len;
}

/* --- guarded evaluation --------------------------------------------------
 * The frame sits at the very end of an exact-size heap block, so the bytes
 * before and after it are not addressable.
 */
struct result {
	int head, scan;
	uint32_t n, steps;
	struct awdl_amsdu_hdr hdr;
	struct awdl_amsdu_sub sub[AWDL_AMSDU_MAX_SUB];
};

static uint32_t steps;
static int next_counted(const uint8_t *frame, uint32_t len, uint32_t *pos,
	struct awdl_amsdu_sub *sub)
{
	steps++;
	return awdl_amsdu_next(frame, len, pos, sub);
}

static void evaluate(const uint8_t *frame, uint32_t len, uint32_t rxd_hdrlen,
	uint8_t tid, bool prot, uint32_t room, struct result *r)
{
	uint32_t pos, i, end = 0;
	int k;

	memset(r, 0, sizeof(*r));
	r->head = awdl_amsdu_head(frame, len, rxd_hdrlen, tid, own, bssid, prot,
		&r->hdr);
	if (r->head) {
		r->scan = r->head;
		return;
	}
	CHECK(r->hdr.hdrlen == 26 || r->hdr.hdrlen == 30);
	CHECK(r->hdr.hdrlen + 14 <= len);
	r->scan = awdl_amsdu_scan(frame, len, &r->hdr, own, room, &r->n);
	/* The iterator is bounded whatever the bytes are. */
	pos = r->hdr.hdrlen;
	steps = 0;
	for (i = 0; i < 70; i++) {
		struct awdl_amsdu_sub s;

		k = next_counted(frame, len, &pos, &s);
		CHECK(pos <= len);
		if (k != 1)
			break;
		if (i < AWDL_AMSDU_MAX_SUB)
			r->sub[i] = s;
	}
	r->steps = steps;
	if (r->scan) {
		CHECK(r->scan < 0 && -r->scan < AWDL_AMSDU_REJ_NUM && !r->n);
		return;
	}
	/* Accept: scan and the emit-pass iterator agree; sub-frames increase,
	 * do not overlap, stay inside [hdrlen, len] and account for all bytes.
	 */
	CHECK(r->n >= 1 && r->n <= AWDL_AMSDU_MAX_SUB);
	CHECK(i == r->n && k == 0 && pos == len && r->steps == r->n + 1);
	CHECK(r->steps <= AWDL_AMSDU_MAX_SUB + 1);
	end = r->hdr.hdrlen;
	for (i = 0; i < r->n; i++) {
		const struct awdl_amsdu_sub *s = &r->sub[i];
		uint32_t sub_len = s->eth_len + (s->snap ? 8 : 0);

		CHECK(s->off == end);
		CHECK(s->eth_len >= 14 && s->eth_len <= room && sub_len >= 15);
		CHECK(s->off + sub_len <= len);
		CHECK(sub_len == 14u + ((frame[s->off + 12] << 8) | frame[s->off + 13]));
		end = s->off + sub_len;
		if (i + 1 < r->n)
			end += (4 - (sub_len & 3)) & 3;
	}
	CHECK(len - end <= 3 && len - end <= ((4 - ((end - r->sub[r->n - 1].off) & 3)) & 3));
	CHECK(awdl_amsdu_mac_eq(frame + r->sub[0].off, own));
}

/* Reference conversion, written independently of awdl_amsdu_emit(). */
static uint32_t reference(uint8_t *out, const uint8_t *frame,
	const struct awdl_amsdu_sub *s)
{
	const uint8_t *p = frame + s->off;
	uint32_t msdu_len = (p[12] << 8) | p[13], i, o = 0;

	for (i = 0; i < 12; i++)
		out[o++] = p[i];
	if (s->snap) {
		for (i = 6; i < msdu_len; i++)
			out[o++] = p[14 + i];
	} else {
		out[o++] = p[12];
		out[o++] = p[13];
		for (i = 0; i < msdu_len; i++)
			out[o++] = p[14 + i];
	}
	return o;
}

/* Emit every accepted sub-frame into an exact-size block and compare. */
static void check_emit(const uint8_t *frame, const struct result *r)
{
	static uint8_t want[MAXF];
	uint32_t i;

	for (i = 0; i < r->n; i++) {
		uint8_t *dst = malloc(r->sub[i].eth_len);

		CHECK(dst);
		CHECK(reference(want, frame, &r->sub[i]) == r->sub[i].eth_len);
		awdl_amsdu_emit(dst, frame, &r->sub[i]);
		CHECK(!memcmp(dst, want, r->sub[i].eth_len));
		free(dst);
	}
}

static void run_exact(const uint8_t *src, uint32_t len, uint32_t rxd_hdrlen,
	uint8_t tid, bool prot, uint32_t room, struct result *r)
{
	uint8_t *block = malloc(len ? len : 1);
	uint8_t *frame = block + (len ? 0 : 1);

	CHECK(block);
	if (len)
		memcpy(frame, src, len);
	evaluate(frame, len, rxd_hdrlen, tid, prot, room, r);
	if (!r->scan)
		check_emit(frame, r);
	free(block);
}

#define ROOM (2352 - 154)

/* --- tests ---------------------------------------------------------------- */

static uint8_t F[MAXF], M1[4096], M2[4096], P1[PKT_LEN], P2[PKT_LEN];

static uint32_t golden(uint8_t *out, uint16_t sn, uint32_t seq)
{
	struct spec s[2];

	make_packet(P1, seq);
	make_packet(P2, seq + 1);
	s[0] = (struct spec){own, pc, M1, snap_msdu(M1, rfc1042, 0x0800, P1 + 14, PKT_LEN - 14)};
	s[1] = (struct spec){own, pc, M2, snap_msdu(M2, rfc1042, 0x0800, P2 + 14, PKT_LEN - 14)};
	return build2(out, 0x4288, sn, 0x0080, own, bssid, s, 2, 0);
}

static void test_golden(void)
{
	struct result r;
	uint8_t eth[PKT_LEN];
	uint32_t len = golden(F, 71, 17), seq = 0, tag[2];

	/* The E1 shape: 26 + (562 + 2 pad) + 562 = 1152 bytes, SN 71, TID 0. */
	CHECK(len == 1152 && F[0] == 0x88 && F[1] == 0x42 && F[24] == 0x80);
	run_exact(F, len, 26, 0, true, ROOM, &r);
	CHECK(!r.head && !r.scan && r.n == 2);
	CHECK(r.hdr.fc == 0x4288 && r.hdr.seq_ctrl >> 4 == 71 && r.hdr.qos == 0x0080);
	CHECK(r.hdr.hdrlen == 26 && !r.hdr.htc && !memcmp(r.hdr.ta, bssid, 6));
	CHECK(r.sub[0].off == 26 && r.sub[1].off == 26 + 564);
	CHECK(r.sub[0].eth_len == PKT_LEN && r.sub[1].eth_len == PKT_LEN);
	CHECK(r.sub[0].snap && r.sub[1].snap);
	awdl_amsdu_emit(eth, F, &r.sub[0]);
	CHECK(!memcmp(eth, P1, PKT_LEN));
	CHECK(awdl_probe_match(eth, PKT_LEN, true, true, &seq, tag) == AWDL_PROBE_ACCEPT && seq == 17);
	awdl_amsdu_emit(eth, F, &r.sub[1]);
	CHECK(!memcmp(eth, P2, PKT_LEN));
	CHECK(awdl_probe_match(eth, PKT_LEN, true, true, &seq, tag) == AWDL_PROBE_ACCEPT && seq == 18);
	CHECK(awdl_amsdu_candidate(F, len, own) && !awdl_amsdu_candidate(F, len, bssid));
	CHECK(!awdl_amsdu_candidate(F, 25, own));
	CHECK(awdl_amsdu_pf(0, 1) == 0 && awdl_amsdu_pf(0, 2) == 3 && awdl_amsdu_pf(1, 2) == 1);
	CHECK(awdl_amsdu_pf(0, 3) == 3 && awdl_amsdu_pf(1, 3) == 2 && awdl_amsdu_pf(2, 3) == 1);
	CHECK(awdl_amsdu_g4_off(134) == 136 && awdl_amsdu_g4_off(136) == 136 && awdl_amsdu_g4_off(133) == 136);
	puts("PASS: golden E1 frame (1152 B, SN 71) gives two 554 B numbered packets");
}

/* In-place conversion exactly as the driver does it for sub-frame 0: the
 * Ethernet frame is written at ALIGN_4(header offset) + 18 of the same buffer.
 */
static void test_inplace(void)
{
	static uint8_t buf[MAXF], want[MAXF];
	struct result r;
	uint32_t len = golden(F, 71, 5), off, hdr;

	for (hdr = 0; hdr < 2; hdr++) {
		struct spec s[2] = {{own, pc, M1, 100}, {own, pc, M2, 37}};
		uint16_t fc = hdr ? 0xc288 : 0x4288;

		memset(M1 + 8, 0x5a, 200);
		if (hdr)	/* non-SNAP first sub-frame too */
			M1[0] = 0x45;
		else
			snap_msdu(M1, rfc1042, 0x86dd, M1 + 8, 92);
		len = build2(F, fc, 9, 0x0080, own, bssid, s, 2, 0);
		for (off = 120; off < 152; off++) {
			uint32_t g4 = awdl_amsdu_g4_off(off);

			memset(buf, 0xcc, sizeof(buf));
			memcpy(buf + off, F, len);
			run_exact(F, len, hdr ? 30 : 26, 0, true, ROOM, &r);
			CHECK(!r.scan && r.n == 2);
			CHECK(reference(want, F, &r.sub[0]) == r.sub[0].eth_len);
			CHECK(g4 + AWDL_AMSDU_G4_LEN <= off + r.hdr.hdrlen);
			CHECK(g4 + AWDL_AMSDU_ETH_OFF < off + r.sub[0].off);
			CHECK((g4 + AWDL_AMSDU_ETH_OFF + 14) % 4 == 0);
			awdl_amsdu_emit(buf + g4 + AWDL_AMSDU_ETH_OFF, buf + off, &r.sub[0]);
			CHECK(!memcmp(buf + g4 + AWDL_AMSDU_ETH_OFF, want, r.sub[0].eth_len));
		}
	}
	puts("PASS: in-place conversion of sub-frame 0 for every header offset and both header lengths");
}

static void test_accept(void)
{
	static struct spec s[70];
	struct result r;
	uint32_t n, len, pad, i;
	uint8_t ip[64];

	memset(ip, 0x45, sizeof(ip));
	/* 1, 2, 3 and 64 sub-frames */
	for (n = 1; n <= 64; n = n < 3 ? n + 1 : n == 3 ? 64 : 65) {
		for (i = 0; i < n; i++)
			s[i] = (struct spec){i ? pc : own, pc, M1,
				snap_msdu(M1, rfc1042, 0x0800, ip, 20 + (i % 3))};
		len = build2(F, 0x4288, 100, 0x0085, own, bssid, s, n, 0);
		run_exact(F, len, 26, 5, true, ROOM, &r);
		CHECK(!r.scan && r.n == n && r.steps == n + 1);
		for (i = 0; i < n; i++)
			CHECK(r.sub[i].snap && r.sub[i].eth_len == 14 + 20 + (i % 3));
	}
	/* trailing pad on the last sub-frame: 0..(4 - len % 4) % 4 accepted */
	for (i = 0; i < 4; i++) {
		uint32_t msdu = 8 + 20 + i, need = (4 - ((14 + msdu) & 3)) & 3;

		s[0] = (struct spec){own, pc, M1, snap_msdu(M1, rfc1042, 0x0800, ip, 20 + i)};
		for (pad = 0; pad <= 3; pad++) {
			len = build2(F, 0x4288, 1, 0x0080, own, bssid, s, 1, pad);
			run_exact(F, len, 26, 0, true, ROOM, &r);
			if (pad <= need)
				CHECK(!r.scan && r.n == 1);
			else
				CHECK(r.scan == -AWDL_AMSDU_REJ_TRAIL);
		}
	}
	/* HT Control present: 30-byte header, value carried */
	s[0] = (struct spec){own, pc, M1, snap_msdu(M1, rfc1042, 0x0800, ip, 40)};
	len = build2(F, 0xc288, 1, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 30, 0, true, ROOM, &r);
	CHECK(!r.scan && r.n == 1 && r.hdr.hdrlen == 30 && r.hdr.htc == 0x44332211 && r.sub[0].off == 30);
	/* open BSS: Protected clear, expect_protected false */
	len = build2(F, 0x0288, 1, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 26, 0, false, ROOM, &r);
	CHECK(!r.scan && r.n == 1);
	/* non-SNAP payload stays an 802.3 length frame */
	memset(M1, 0x42, 64);
	s[0] = (struct spec){own, pc, M1, 46};
	len = build2(F, 0x4288, 1, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 26, 0, true, ROOM, &r);
	CHECK(!r.scan && r.n == 1 && !r.sub[0].snap && r.sub[0].eth_len == 60);
	/* shortest SNAP sub-frame (LLC/SNAP only) and a 7-byte look-alike */
	s[0] = (struct spec){own, pc, M1, snap_msdu(M1, rfc1042, 0x0800, ip, 0)};
	len = build2(F, 0x4288, 1, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 26, 0, true, ROOM, &r);
	CHECK(!r.scan && r.sub[0].snap && r.sub[0].eth_len == 14);
	s[0].msdu_len = 7;
	len = build2(F, 0x4288, 1, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 26, 0, true, ROOM, &r);
	CHECK(!r.scan && !r.sub[0].snap && r.sub[0].eth_len == 21);
	/* bridge-tunnel header converts, also for AARP/IPX */
	s[0] = (struct spec){own, pc, M1, snap_msdu(M1, tunnel, 0x80f3, ip, 30)};
	len = build2(F, 0x4288, 1, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 26, 0, true, ROOM, &r);
	CHECK(!r.scan && r.sub[0].snap && r.sub[0].eth_len == 44);
	/* RFC 1042 with AARP or IPX keeps the length form */
	for (i = 0; i < 2; i++) {
		s[0] = (struct spec){own, pc, M1, snap_msdu(M1, rfc1042, i ? 0x8137 : 0x80f3, ip, 30)};
		len = build2(F, 0x4288, 1, 0x0080, own, bssid, s, 1, 0);
		run_exact(F, len, 26, 0, true, ROOM, &r);
		CHECK(!r.scan && !r.sub[0].snap && r.sub[0].eth_len == 14 + 38);
	}
	/* other OUI is not SNAP-converted */
	s[0] = (struct spec){own, pc, M1, snap_msdu(M1, rfc1042, 0x0800, ip, 30)};
	M1[5] = 0x01;
	len = build2(F, 0x4288, 1, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 26, 0, true, ROOM, &r);
	CHECK(!r.scan && !r.sub[0].snap);
	/* largest MSDU the field allows */
	memset(M1, 0x33, 2304);
	s[0] = (struct spec){own, pc, M1, 2304};
	len = build2(F, 0x4288, 1, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 26, 0, true, 4000, &r);
	CHECK(!r.scan && r.sub[0].eth_len == 2318);
	/* later sub-frames may carry any DA (only the first is checked) */
	s[0] = (struct spec){own, pc, M1, 40};
	s[1] = (struct spec){bssid, own, M1, 40};
	len = build2(F, 0x4288, 1, 0x0080, own, bssid, s, 2, 0);
	run_exact(F, len, 26, 0, true, ROOM, &r);
	CHECK(!r.scan && r.n == 2);
	puts("PASS: accept cases (1/2/3/64 sub-frames, trailing pad, HT Control, open BSS, SNAP rules, limits)");
}

static int reject(uint16_t fc, uint16_t sn_frag, uint16_t qos, const uint8_t *ra,
	const uint8_t *ta, uint32_t rxd_hdrlen, uint8_t tid, bool prot)
{
	struct spec s = {own, pc, M1, 40};
	struct result r;
	uint32_t len;

	memset(M1, 0x45, 64);
	len = build2(F, fc, 0, qos, ra, ta, &s, 1, 0);
	F[22] = sn_frag & 0xff; F[23] = sn_frag >> 8;
	run_exact(F, len, rxd_hdrlen, tid, prot, ROOM, &r);
	CHECK(r.head == r.scan);
	return r.scan;
}

static void test_reject(void)
{
	static struct spec s[70];
	static const uint8_t mc[6] = {0x51, 0x56, 0xa8, 0x07, 0x00, 0x4e};
	static const uint8_t other[6] = {0x3a, 0x9e, 0xbe, 0xbb, 0xd4, 0x06};
	struct awdl_amsdu_hdr hdr = {.hdrlen = 26};
	struct awdl_amsdu_sub sub;
	struct result r;
	bool seen[AWDL_AMSDU_REJ_NUM] = {false};
	uint32_t len, i, n, pos;
	int k;

#define REJ(expr, reason) do { k = (expr); CHECK(k == -(reason)); seen[reason] = true; } while (0)
	CHECK(reject(0x4288, 0x10, 0x0080, own, bssid, 26, 0, true) == 0);
	/* frame control */
	REJ(reject(0x4208, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_FC); /* non-QoS data */
	REJ(reject(0x42c8, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_FC); /* QoS Null */
	REJ(reject(0x4298, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_FC); /* QoS Data+CF-Ack */
	REJ(reject(0x4289, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_FC); /* version 1 */
	REJ(reject(0x4280, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_FC); /* management */
	REJ(reject(0x4284, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_FC); /* control */
	REJ(reject(0x4188, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_DS); /* ToDS */
	REJ(reject(0x4388, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_DS); /* both */
	REJ(reject(0x4088, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_DS); /* neither */
	REJ(reject(0x4688, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_FRAG); /* More Fragments */
	REJ(reject(0x4288, 0x471, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_FRAG); /* fragment 1 */
	/* header length against the descriptor, both ways */
	REJ(reject(0x4288, 0, 0x0080, own, bssid, 24, 0, true), AWDL_AMSDU_REJ_HDRLEN);
	REJ(reject(0x4288, 0, 0x0080, own, bssid, 30, 0, true), AWDL_AMSDU_REJ_HDRLEN);
	REJ(reject(0xc288, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_HDRLEN);
	REJ(reject(0x4288, 0, 0x0080, own, bssid, 0, 0, true), AWDL_AMSDU_REJ_HDRLEN);
	/* QoS control */
	REJ(reject(0x4288, 0, 0x0000, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_NOAMSDU);
	REJ(reject(0x4288, 0, 0x0083, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_TID);
	REJ(reject(0x4288, 0, 0x0080, own, bssid, 26, 3, true), AWDL_AMSDU_REJ_TID);
	/* addresses */
	REJ(reject(0x4288, 0, 0x0080, other, bssid, 26, 0, true), AWDL_AMSDU_REJ_RA);
	REJ(reject(0x4288, 0, 0x0080, mc, bssid, 26, 0, true), AWDL_AMSDU_REJ_RA);
	REJ(reject(0x4288, 0, 0x0080, own, other, 26, 0, true), AWDL_AMSDU_REJ_TA);
	REJ(reject(0x4288, 0, 0x0080, own, own, 26, 0, true), AWDL_AMSDU_REJ_TA);
	/* Protected bit against the BSS, both directions */
	REJ(reject(0x0288, 0, 0x0080, own, bssid, 26, 0, true), AWDL_AMSDU_REJ_PROT);
	REJ(reject(0x4288, 0, 0x0080, own, bssid, 26, 0, false), AWDL_AMSDU_REJ_PROT);
	/* a multicast "own" address can never match */
	{
		struct spec one = {mc, pc, M1, 40};

		len = build2(F, 0x4288, 0, 0x0080, mc, bssid, &one, 1, 0);
		CHECK(awdl_amsdu_head(F, len, 26, 0, mc, bssid, true, &hdr) == -AWDL_AMSDU_REJ_RA);
	}
	/* length */
	len = build2(F, 0x4288, 0, 0x0080, own, bssid, s, 0, 0);
	CHECK(len == 26);
	for (i = 0; i < 40; i++) {
		run_exact(F, i, 26, 0, true, ROOM, &r);
		REJ(r.scan, AWDL_AMSDU_REJ_SHORT);
	}
	s[0] = (struct spec){own, pc, M1, 40};
	len = build2(F, 0xc288, 0, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, 43, 30, 0, true, ROOM, &r);	/* >= 40 but < 30 + 14 */
	REJ(r.scan, AWDL_AMSDU_REJ_SHORT);
	/* first sub-frame DA */
	s[0] = (struct spec){other, pc, M1, 40};
	len = build2(F, 0x4288, 0, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 26, 0, true, ROOM, &r);
	REJ(r.scan, AWDL_AMSDU_REJ_DA);
	s[0] = (struct spec){rfc1042, pc, M1, 40};	/* spoofed A-MSDU shape */
	len = build2(F, 0x4288, 0, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 26, 0, true, ROOM, &r);
	REJ(r.scan, AWDL_AMSDU_REJ_DA);
	/* sub-frame length field */
	s[0] = (struct spec){own, pc, M1, 40};
	len = build2(F, 0x4288, 0, 0x0080, own, bssid, s, 1, 0);
	F[26 + 12] = 0; F[26 + 13] = 0;			/* msdu_len 0 */
	run_exact(F, len, 26, 0, true, ROOM, &r);
	REJ(r.scan, AWDL_AMSDU_REJ_SUBLEN);
	F[26 + 13] = 41;				/* one byte past the end */
	run_exact(F, len, 26, 0, true, ROOM, &r);
	REJ(r.scan, AWDL_AMSDU_REJ_SUBLEN);
	F[26 + 12] = 0xff; F[26 + 13] = 0xff;
	run_exact(F, len, 26, 0, true, ROOM, &r);
	REJ(r.scan, AWDL_AMSDU_REJ_SUBLEN);
	memset(M2, 0x21, 2400);
	s[0] = (struct spec){own, pc, M2, 2305};	/* in bounds but > 2304 */
	len = build2(F, 0x4288, 0, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 26, 0, true, 4000, &r);
	REJ(r.scan, AWDL_AMSDU_REJ_SUBLEN);
	/* second sub-frame broken: nothing is accepted */
	s[0] = (struct spec){own, pc, M1, 40};
	s[1] = (struct spec){own, pc, M1, 40};
	len = build2(F, 0x4288, 0, 0x0080, own, bssid, s, 2, 0);
	F[26 + 56 + 13] = 41;
	run_exact(F, len, 26, 0, true, ROOM, &r);
	REJ(r.scan, AWDL_AMSDU_REJ_SUBLEN);
	CHECK(r.n == 0);
	/* stray bytes behind the last sub-frame: 14 + 40 = 54, pad 2 */
	s[0] = (struct spec){own, pc, M1, 40};
	for (i = 3; i <= 13; i++) {
		len = build2(F, 0x4288, 0, 0x0080, own, bssid, s, 1, i);
		run_exact(F, len, 26, 0, true, ROOM, &r);
		REJ(r.scan, AWDL_AMSDU_REJ_TRAIL);
	}
	s[0].msdu_len = 38;	/* 52: no pad allowed, 1..13 stray all reject */
	for (i = 1; i <= 13; i++) {
		len = build2(F, 0x4288, 0, 0x0080, own, bssid, s, 1, i);
		run_exact(F, len, 26, 0, true, ROOM, &r);
		REJ(r.scan, AWDL_AMSDU_REJ_TRAIL);
	}
	/* 65 sub-frames */
	for (i = 0; i < 65; i++)
		s[i] = (struct spec){own, pc, M1, 16};
	len = build2(F, 0x4288, 0, 0x0080, own, bssid, s, 65, 0);
	run_exact(F, len, 26, 0, true, ROOM, &r);
	REJ(r.scan, AWDL_AMSDU_REJ_COUNT);
	CHECK(r.steps <= 66);
	/* destination room, at the exact limit */
	s[0] = (struct spec){own, pc, M1, 40};
	len = build2(F, 0x4288, 0, 0x0080, own, bssid, s, 1, 0);
	run_exact(F, len, 26, 0, true, 54, &r);
	CHECK(!r.scan);
	run_exact(F, len, 26, 0, true, 53, &r);
	REJ(r.scan, AWDL_AMSDU_REJ_ROOM);
	/* iterator alone: short remainder, position past the end, clean end */
	len = build2(F, 0x4288, 0, 0x0080, own, bssid, s, 1, 0);
	for (i = 1; i < 14; i++) {
		pos = 26;
		REJ(awdl_amsdu_next(F, 26 + i, &pos, &sub), AWDL_AMSDU_REJ_SUBHDR);
		n = 99;
		REJ(awdl_amsdu_scan(F, 26 + i, &hdr, own, ROOM, &n), AWDL_AMSDU_REJ_SUBHDR);
		CHECK(n == 0);
	}
	pos = 27;
	REJ(awdl_amsdu_next(F, 26, &pos, &sub), AWDL_AMSDU_REJ_SUBHDR);
	pos = 26;
	CHECK(awdl_amsdu_next(F, 26, &pos, &sub) == 0);
	REJ(awdl_amsdu_scan(F, 26, &hdr, own, ROOM, &n), AWDL_AMSDU_REJ_SUBHDR);	/* no sub-frame at all */
#undef REJ
	for (i = 1; i < AWDL_AMSDU_REJ_NUM; i++)
		CHECK(seen[i]);
	puts("PASS: every reject reason, with boundary variants");
}

static uint64_t rng = 0x9e3779b97f4a7c15ULL;
static uint32_t rnd(void)
{
	rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
	return (uint32_t)(rng >> 16);
}

/* Deterministic mutation fuzzing; always run. */
static void test_fuzz(uint32_t rounds)
{
	static uint8_t base[4][MAXF], f[MAXF];
	static struct spec s[70];
	uint32_t blen[4], n, i, j, accepted = 0, hits[AWDL_AMSDU_REJ_NUM] = {0};
	struct result r;
	uint8_t ip[128];

	for (i = 0; i < sizeof(ip); i++)
		ip[i] = (uint8_t)(i * 7);
	blen[0] = golden(base[0], 71, 17);
	for (i = 0; i < 3; i++)
		s[i] = (struct spec){own, pc, M1, snap_msdu(M1, rfc1042, 0x0800, ip, 60 + i)};
	blen[1] = build2(base[1], 0x4288, 9, 0x0080, own, bssid, s, 3, 0);
	blen[2] = build2(base[2], 0xc288, 9, 0x0080, own, bssid, s, 1, 2);
	for (i = 0; i < 64; i++)
		s[i] = (struct spec){own, pc, ip, 17 + (i & 7)};
	blen[3] = build2(base[3], 0x4288, 9, 0x0080, own, bssid, s, 64, 0);

	for (n = 0; n < rounds; n++) {
		uint32_t b = rnd() & 3, len = blen[b], kind = rnd() % 8;
		uint32_t hl = base[b][1] & 0x80 ? 30 : 26;

		memcpy(f, base[b], len);
		switch (kind) {
		case 0: /* bit flips anywhere */
			for (j = 1 + rnd() % 4; j; j--)
				f[rnd() % len] ^= (uint8_t)(1u << (rnd() & 7));
			break;
		case 1: /* bit flips in the 802.11 header */
			for (j = 1 + rnd() % 2; j; j--)
				f[rnd() % hl] ^= (uint8_t)(1u << (rnd() & 7));
			break;
		case 2: /* a length field of some sub-frame */
		case 3: {
			struct result g;

			evaluate(base[b], len, hl, 0, true, ROOM, &g);
			CHECK(!g.scan);
			j = g.sub[rnd() % g.n].off + 12;
			if (kind == 2) {
				f[j] = (uint8_t)rnd() & 0x0f;
				f[j + 1] = (uint8_t)rnd();
			} else {
				uint32_t v = ((f[j] << 8) | f[j + 1]) + (rnd() % 9) - 4;

				f[j] = (v >> 8) & 0xff;
				f[j + 1] = v & 0xff;
			}
			break;
		}
		case 4: /* truncation to any length, 0 included */
			len = rnd() % (len + 1);
			break;
		case 5: /* random tail */
			for (j = hl + rnd() % (len - hl); j < len; j++)
				f[j] = (uint8_t)rnd();
			break;
		case 6: /* truncation plus flips */
			len = rnd() % (len + 1);
			for (j = 1 + rnd() % 3; j && len; j--)
				f[rnd() % len] ^= (uint8_t)(1u << (rnd() & 7));
			break;
		default: /* extension with stray bytes */
			for (j = rnd() % 20; j; j--)
				f[len++] = (uint8_t)rnd();
		}
		run_exact(f, len, (rnd() & 15) ? hl : 26 + (rnd() & 4), (rnd() & 15) ? 0 : rnd() & 15,
			(rnd() & 15) != 0, (rnd() & 7) ? ROOM : rnd() % 600, &r);
		CHECK(r.steps <= AWDL_AMSDU_MAX_SUB + 1);
		if (!r.scan)
			accepted++;
		else
			hits[-r.scan]++;
	}
	CHECK(accepted > rounds / 100);
	/* SUBHDR needs a frame head() refuses; COUNT needs a 65th sub-frame. */
	for (i = 1; i < AWDL_AMSDU_REJ_NUM; i++)
		CHECK(i == AWDL_AMSDU_REJ_COUNT || i == AWDL_AMSDU_REJ_SUBHDR || hits[i] > 0);
	printf("PASS: %u mutated frames in exact-size blocks: no fault, bounded loop, "
		"%u accepted with consistent sub-frames, every reachable reject reason hit\n",
		rounds, accepted);
}

/* Every MSDU length 0..2400 for either sub-frame of a two-sub-frame MPDU,
 * across every truncation length. The unreadable tail is poisoned instead of
 * reallocated, which gives the same one-byte precision.
 */
static void test_exhaustive(void)
{
	enum { ARENA = 32 + 8192 };
	uint8_t *arena = malloc(ARENA), *frame = arena + 32;
	struct awdl_amsdu_hdr hdr;
	struct spec s[2];
	uint32_t which, l, t, len, n, cases = 0, accepted = 0;
	int k;

	CHECK(arena);
	memset(M1, 0x45, sizeof(M1));
	POISON(arena, 32);
	for (which = 0; which < 2; which++) {
		for (l = 0; l <= 2400; l++) {
			UNPOISON(frame, ARENA - 32);
			s[0] = (struct spec){own, pc, M1, which ? 40 : l};
			s[1] = (struct spec){own, pc, M1, which ? l : 40};
			len = build2(frame, 0x4288, 3, 0x0080, own, bssid, s, 2, 0);
			POISON(frame + len, ARENA - 32 - len);
			for (t = len; ; t--) {
				/* everything behind is poisoned already */
				POISON(frame + t, 64);
				k = awdl_amsdu_head(frame, t, 26, 0, own, bssid, true, &hdr);
				if (!k)
					k = awdl_amsdu_scan(frame, t, &hdr, own, 4000, &n);
				cases++;
				if (!k) {
					accepted++;
					/* only the full frame (both lengths valid) or a
					 * cut exactly behind sub-frame 1 (+ its pad) can pass
					 */
					CHECK(n == 2 ? (t == len && l >= 1 && l <= 2304) :
						(n == 1 && which == 1 && t >= 26 + 54 && t <= 26 + 56) ||
						(n == 1 && which == 0 && l >= 1 && l <= 2304 &&
						 t >= 26 + 14 + l && t <= 26 + 14 + l + ((4 - ((14 + l) & 3)) & 3)));
				} else {
					CHECK(k < 0 && -k < AWDL_AMSDU_REJ_NUM);
				}
				if (!t)
					break;
			}
		}
	}
	UNPOISON(arena, ARENA);
	free(arena);
	CHECK(accepted > 4000);
	printf("PASS: exhaustive two-sub-frame lengths 0..2400 x every truncation "
		"(%u cases, %u accepted)\n", cases, accepted);
}

/* Prove the guard works. A 48-byte MPDU (26 + 14 + 8 bytes of LLC/SNAP) is
 * put in a 47-byte block; the parser trusts len and reads the last SNAP byte.
 * The child reports through a pipe that it reached the parser call, so an
 * abort there is told apart from any earlier failure.
 */
static int guard_child(uint32_t claim, char *reached)
{
	struct spec one = {own, pc, M1, snap_msdu(M1, rfc1042, 0x0800, M1, 0)};
	int fd[2], status = 0;
	pid_t pid;

	*reached = 0;
	fflush(stdout);
	CHECK(!pipe(fd));
	pid = fork();
	CHECK(pid >= 0);
	if (!pid) {
		uint8_t *block = malloc(47);
		struct awdl_amsdu_hdr hdr = {.hdrlen = 26};
		uint32_t n = 0;

		close(fd[0]);
		if (!block || !freopen("/dev/null", "w", stderr) ||
		    build2(F, 0x4288, 1, 0x0080, own, bssid, &one, 1, 0) != 48)
			_exit(0);
		memcpy(block, F, 47);
		if (write(fd[1], "A", 1) != 1)
			_exit(0);
		awdl_amsdu_scan(block, claim, &hdr, own, ROOM, &n);
		_exit(0);
	}
	close(fd[1]);
	if (read(fd[0], reached, 1) != 1)
		*reached = 0;
	close(fd[0]);
	CHECK(waitpid(pid, &status, 0) == pid);
	return status;
}

static void test_guard(void)
{
	char reached;
	int status;

	if (!HAVE_ASAN) {
		puts("SKIP: over-read guard self-test (built without AddressSanitizer)");
		return;
	}
	status = guard_child(47, &reached);	/* honest length: clean exit */
	CHECK(reached == 'A' && WIFEXITED(status) && !WEXITSTATUS(status));
	status = guard_child(48, &reached);	/* one byte too many: abort */
	CHECK(reached == 'A' && !(WIFEXITED(status) && !WEXITSTATUS(status)));
	puts("PASS: guard self-test, a one-byte over-read inside the parser aborts under the sanitizer");
}

#ifdef AWDL_AMSDU_LIBFUZZER
/* Optional coverage-guided entry point (clang -fsanitize=fuzzer). */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	struct result r;

	if (size < 4 || size > 4000)
		return 0;
	run_exact(data + 4, (uint32_t)size - 4, 26 + (data[0] & 4), data[1] & 15,
		data[2] & 1, (data[3] & 1) ? ROOM : data[3] * 4u, &r);
	return 0;
}
#else
int main(int argc, char **argv)
{
	if (argc == 3 && !strcmp(argv[1], "--seeds")) {
		/* write seed inputs for the optional libFuzzer harness */
		static uint8_t seed[MAXF];
		char path[512];
		uint32_t len, i;

		for (i = 0; i < 2; i++) {
			FILE *out;

			memset(seed, 0, 4);
			seed[2] = 1; seed[3] = 1;
			len = golden(seed + 4, 71, 17);
			if (i)
				len = 26 + 564;
			snprintf(path, sizeof(path), "%s/seed%u", argv[2], i);
			out = fopen(path, "wb");
			CHECK(out && fwrite(seed, 1, len + 4, out) == len + 4 && !fclose(out));
		}
		return 0;
	}
	test_golden();
	test_inplace();
	test_accept();
	test_reject();
	test_guard();
	test_fuzz(argc == 2 ? (uint32_t)strtoul(argv[1], NULL, 10) : 1000000);
	test_exhaustive();
	return 0;
}
#endif
