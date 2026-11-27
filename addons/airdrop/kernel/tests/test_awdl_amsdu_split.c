/* Host test of the raw A-MSDU handler of patch 0029: the handler, the observer
 * and the helpers are the driver's own text, pulled out of the tree by
 * run-amsdu-split-tests.py. See awdl_amsdu_stubs.h for what is stubbed.
 * Every RX buffer is an exact-size heap block, so any access past
 * CFG_RX_MAX_PKT_SIZE aborts under the address sanitizer.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <unistd.h>
#include "awdl_amsdu_stubs.h"
#define AWDL_RAW_AMSDU 1
#include "observer.h"
#include "handler.h"

#define CHECK(c) do { if (!(c)) { \
	fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

static const uint8_t own[6] = {0x50, 0x56, 0xa8, 0x07, 0x00, 0x4e};
static const uint8_t bssid[6] = {0x28, 0xd1, 0x27, 0x5a, 0x70, 0xa8};
static const uint8_t pc[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55};
static const uint8_t other[6] = {0x3a, 0x9e, 0xbe, 0xbb, 0xd4, 0x06};
static const uint8_t rfc1042[6] = {0xaa, 0xaa, 0x03, 0x00, 0x00, 0x00};
static const uint8_t bcast[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

/* --- world ---------------------------------------------------------------- */
#define POOL CFG_RX_MAX_PKT_NUM
static struct GLUE_INFO glue0;
static struct mt66xx_chip_info chip = {.rxd_size = TRXD_SIZE};
static struct ADAPTER ad, foreign;
static struct STA_RECORD ap_sta, other_sta;
static struct BSS_INFO bss0, bss1;
static struct SW_RFB pool[POOL];
static struct sk_buff skbs[POOL];
#define RX (&pool[0])	/* the RFB the "hardware" delivered */

static void world_reset(void)
{
	struct ADAPTER *a;
	uint32_t i;

	for (i = 0; i < POOL; i++) {
		if (!skbs[i].data) {
			skbs[i].data = malloc(CFG_RX_MAX_PKT_SIZE);
			skbs[i].head = skbs[i].data;
			CHECK(skbs[i].data);
		}
		/* Free RFBs keep whatever their previous use left behind. */
		memset(&pool[i], i ? 0xa5 : 0, sizeof(pool[i]));
		memset(skbs[i].data, i ? 0x77 : 0, CFG_RX_MAX_PKT_SIZE);
		memset(skbs[i].cb, 0, sizeof(skbs[i].cb));
		pool[i].rQueEntry.prNext = pool[i].rQueEntry.prPrev = NULL;
		pool[i].pvPacket = &skbs[i];
		pool[i].pucRecvBuff = skbs[i].data;
		pool[i].prRxStatus = skbs[i].data;
		pool[i].u4RfbTrackId = i + 1;
	}
	for (a = &ad; a; a = a == &ad ? &foreign : NULL) {
		memset(a, 0, sizeof(*a));
		a->prGlueInfo = &glue0;
		a->chip_info = &chip;
	}
	for (i = 1; i < POOL; i++)
		QUEUE_INSERT_TAIL(&ad.rRxCtrl.rFreeSwRfbList, &pool[i].rQueEntry);
	ap_sta = (struct STA_RECORD){.ucIndex = 6, .ucWlanIndex = 6, .ucBssIndex = 0,
		.ucStaState = STA_STATE_3, .fgIsInUse = TRUE, .fgTransmitKeyExist = TRUE};
	other_sta = (struct STA_RECORD){.ucIndex = 9, .ucWlanIndex = 9, .ucBssIndex = 1,
		.ucStaState = STA_STATE_3, .fgIsInUse = TRUE, .fgTransmitKeyExist = TRUE};
	bss0 = (struct BSS_INFO){.ucBssIndex = 0, .eNetworkType = NETWORK_TYPE_AIS,
		.eCurrentOPMode = OP_MODE_INFRASTRUCTURE,
		.eConnectionState = MEDIA_STATE_CONNECTED, .fgIsInUse = TRUE,
		.fgIsNetActive = TRUE, .prStaRecOfAP = &ap_sta, .protected_bss = true};
	memcpy(bss0.aucOwnMacAddr, own, 6);
	memcpy(bss0.aucBSSID, bssid, 6);
	bss1 = bss0;
	bss1.ucBssIndex = 1;
	bss1.eNetworkType = NETWORK_TYPE_P2P;
	bss1.prStaRecOfAP = &other_sta;
	ad.bss[0] = &bss0;
	ad.bss[1] = &bss1;
	ad.sta_by_wlan[6] = &ap_sta;
	ad.sta_by_wlan[9] = &other_sta;
	dequeue_limit = sanity_fail_at = setup_fail_at = -1;
	dequeue_calls = dequeued = returned = setup_calls = sanity_calls = 0;
}

static void epoch(int handler)	/* -1: no epoch, 0: epoch + legacy, 1: handler on */
{
	nicRxAwdlDiagEnd(&ad);
	nicRxAwdlRawAmsduSet(&ad, 0);
	if (handler < 0)
		return;
	nicRxAwdlRawAmsduSet(&ad, (uint8_t)handler);
	nicRxAwdlDiagBegin(&ad, own, bssid);
	CHECK(awdl_diag.owner == &ad);
}

/* --- frames ----------------------------------------------------------------- */
#define PKT_LEN 554
static uint8_t F[4096], M[4][2400], P1[PKT_LEN], P2[PKT_LEN];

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

struct spec { const uint8_t *da, *sa, *msdu; uint32_t msdu_len; };

static uint32_t build(uint8_t *out, uint16_t fc, uint16_t sn, uint16_t qos,
	const uint8_t *ra, const uint8_t *ta, const struct spec *subs, uint32_t n,
	uint32_t last_pad)
{
	uint32_t pos = 26, i, k;

	memset(out, 0, 30);
	out[0] = fc & 0xff; out[1] = fc >> 8;
	memcpy(out + 4, ra, 6);
	memcpy(out + 10, ta, 6);
	memcpy(out + 16, pc, 6);
	out[22] = (sn << 4) & 0xff; out[23] = sn >> 4;
	out[24] = qos & 0xff; out[25] = qos >> 8;
	if (fc & 0x8000) {
		out[26] = 0x11; out[27] = 0x22; out[28] = 0x33; out[29] = 0x44;
		pos = 30;
	}
	for (i = 0; i < n; i++) {
		uint32_t sub_len = 14 + subs[i].msdu_len;
		uint32_t pad = i + 1 < n ? (4 - (sub_len & 3)) & 3 : last_pad;

		memcpy(out + pos, subs[i].da, 6);
		memcpy(out + pos + 6, subs[i].sa, 6);
		out[pos + 12] = subs[i].msdu_len >> 8;
		out[pos + 13] = subs[i].msdu_len & 0xff;
		memcpy(out + pos + 14, subs[i].msdu, subs[i].msdu_len);
		pos += sub_len;
		for (k = 0; k < pad; k++)
			out[pos++] = 0;
	}
	return pos;
}

static uint32_t snap_msdu(uint8_t *m, uint16_t proto, const uint8_t *payload, uint32_t len)
{
	memcpy(m, rfc1042, 6);
	m[6] = proto >> 8; m[7] = proto & 0xff;
	memcpy(m + 8, payload, len);
	return 8 + len;
}

static uint32_t golden(uint8_t *out, uint16_t sn, uint32_t seq)
{
	struct spec s[2];

	make_packet(P1, seq);
	make_packet(P2, seq + 1);
	s[0] = (struct spec){own, pc, M[0], snap_msdu(M[0], 0x0800, P1 + 14, PKT_LEN - 14)};
	s[1] = (struct spec){own, pc, M[1], snap_msdu(M[1], 0x0800, P2 + 14, PKT_LEN - 14)};
	return build(out, 0x4288, sn, 0x0080, own, bssid, s, 2, 0);
}

/* Independent reference for the Ethernet frame of the sub-frame at off. */
static uint32_t reference(uint8_t *out, const uint8_t *frame, uint32_t off, uint32_t *next)
{
	const uint8_t *p = frame + off;
	uint32_t msdu_len = (p[12] << 8) | p[13], i, o = 0, sub_len = 14 + msdu_len;
	bool snap = msdu_len >= 8 && !memcmp(p + 14, rfc1042, 5) &&
		((p[19] == 0 && !(p[20] == 0x80 && p[21] == 0xf3) &&
		  !(p[20] == 0x81 && p[21] == 0x37)) || p[19] == 0xf8);

	for (i = 0; i < 12; i++)
		out[o++] = p[i];
	for (i = snap ? 6 : 0; i < msdu_len + (snap ? 0 : 2); i++)
		out[o++] = snap ? p[14 + i] : p[12 + i];
	*next = off + sub_len + ((4 - (sub_len & 3)) & 3);
	return o;
}

/* --- delivering a frame to the seam ------------------------------------------ */
struct desc {
	uint8_t groups, hdr_off, hdr_len, wlan, tid, flags, pf, sec, ofld;
	uint32_t dw2;
	uint8_t keyid;
	uint64_t pn;	/* group 1 PN to write; 0: keep the recognisable filler; PN_ZERO: zero */
};
#define PN_ZERO (1ULL << 63)
static const struct desc RAW = {.groups = 0x17, .hdr_off = 6, .hdr_len = 26, .wlan = 6,
	.sec = 4 /* CCMP */, .dw2 = 0x60000000};
static const struct desc TRANSLATED = {.groups = 0x1f, .hdr_off = 2, .hdr_len = 14,
	.wlan = 6, .flags = TF_HDRTRAN, .sec = 4, .dw2 = 0x60000000};

static uint32_t status_len(uint8_t groups)
{
	return TRXD_SIZE + ((groups & 8) ? 16 : 0) + ((groups & 1) ? 16 : 0) +
		((groups & 2) ? 8 : 0) + ((groups & 4) ? 8 : 0) + ((groups & 16) ? 72 : 0);
}

/* Put a frame with its descriptor into an RFB the way the DMA read does. */
static void deliver(struct SW_RFB *rfb, const struct desc *d, const uint8_t *frame,
	uint32_t len)
{
	uint8_t *b = rfb->pucRecvBuff;
	uint32_t off = status_len(d->groups) + d->hdr_off, total = off + len, i;

	CHECK(total <= CFG_RX_MAX_PKT_SIZE);
	for (i = 0; i < off; i++)	/* recognisable descriptor and RX vector bytes */
		b[i] = (uint8_t)(0xc0 ^ i);
	b[0] = total & 0xff; b[1] = total >> 8;
	b[2] = d->groups; b[3] = d->hdr_off; b[4] = d->hdr_len; b[5] = d->wlan;
	b[6] = d->tid; b[7] = d->flags;
	memcpy(b + 8, &d->dw2, 4);
	b[12] = d->pf; b[13] = d->sec; b[14] = d->ofld; b[15] = d->keyid;
	if ((d->groups & 1) && d->pn) {
		uint32_t g1 = TRXD_SIZE + ((d->groups & 8) ? 16 : 0);

		for (i = 0; i < 6; i++)
			b[g1 + i] = d->pn == PN_ZERO ? 0 : (uint8_t)(d->pn >> (8 * i));
	}
	memcpy(b + off, frame, len);
	rfb->ucPacketType = RX_PKT_TYPE_RX_DATA;
}

/* Group 4 of a translated frame, as hardware provides it. */
static void put_g4(struct SW_RFB *rfb, uint16_t fc, const uint8_t *ta, uint16_t sn, uint16_t qos)
{
	struct HW_MAC_RX_STS_GROUP_4 *g4 = (void *)(rfb->pucRecvBuff + TRXD_SIZE);

	g4->u2FrameCtl = fc;
	memcpy(g4->aucTA, ta, 6);
	g4->u2SeqFrag = (uint16_t)(sn << 4);
	g4->u2Qos = qos;
	g4->u4HTC = 0;
}

/* Model of nicRxProcessDataPacket up to the seam (test code, not extracted):
 * per-frame flags, descriptor fill, census, the software cipher-mismatch rule
 * and the parts of the sanity check that matter here. Returns true if dropped.
 */
static bool pre_seam(struct SW_RFB *rfb)
{
	bool drop;

	rfb->fgDataFrame = TRUE;
	rfb->fgFragFrame = FALSE;
	rfb->fgReorderBuffer = FALSE;
	rfb->fgIsFirstSubAMSDULLCMS = FALSE;
	rfb->fgAwdlSub = FALSE;
#ifdef HAVE_PN
	rfb->u4AwdlPnGen = nicRxAwdlPnTag(&ad);
#endif
	nicRxFillRFB(&ad, rfb);
	nicRxAwdlCensus(&ad, rfb);
	nicRxAwdlProbe(&ad, rfb, 0);
	if (rfb->prStaRec && rfb->prStaRec->fgTransmitKeyExist &&
	    rfb->prStaRec->ucStaState == STA_STATE_3 && !rfb->fgIsBC && !rfb->fgIsMC &&
	    !rfb->fgIsCipherMS) {
		uint16_t fc = rfb->fgHdrTran ? rfb->prRxStatusGroup4->u2FrameCtl :
			((struct WLAN_MAC_HEADER *)rfb->pvHeader)->u2FrameCtrl;

		rfb->fgIsCipherMS = !(fc & MASK_FC_PROTECTED_FRAME);
	}
	drop = rfb->fgIsFCS || rfb->fgIcvErr || rfb->fgIsCipherMS;
	if (!drop)
		rfb->fgReorderBuffer = TRUE;
	if (drop)
		nicRxAwdlAmsduSanity(&ad, rfb);
	return drop;
}

static struct SW_RFB *seam(struct SW_RFB *rfb)
{
	return !rfb->fgHdrTran ? nicRxAwdlRawAmsdu(&ad, rfb) : NULL;
}

static void release(struct SW_RFB *list)
{
	while (list) {
		struct SW_RFB *next = QM_RX_GET_NEXT_SW_RFB(list);

		QM_RX_SET_NEXT_SW_RFB(list, NULL);
		nicRxReturnRFB(&ad, list);
		list = next;
	}
}

/* --- snapshots ---------------------------------------------------------------- */
struct snap {
	struct SW_RFB rfb;
	uint8_t buf[CFG_RX_MAX_PKT_SIZE];
	int counter[AWDL_AMSDU_C_NUM];
	uint32_t free_count;
	unsigned dequeued, returned, fills;
};

static void take(struct snap *s, const struct SW_RFB *rfb)
{
	uint32_t i;

	memcpy(&s->rfb, rfb, sizeof(*rfb));
	memcpy(s->buf, skbs[rfb - pool].data, sizeof(s->buf));
	for (i = 0; i < AWDL_AMSDU_C_NUM; i++)
		s->counter[i] = atomic_read(&awdlAmsdu[i]);
	s->free_count = ad.rRxCtrl.rFreeSwRfbList.u4NumElem;
	s->dequeued = dequeued;
	s->returned = returned;
	s->fills = fill_calls;
}

static bool untouched(const struct snap *s, const struct SW_RFB *rfb)
{
	return !memcmp(&s->rfb, rfb, sizeof(*rfb)) &&
		!memcmp(s->buf, skbs[rfb - pool].data, sizeof(s->buf));
}

/* Number of counters that moved; *which gets the last one, *by its delta. */
static uint32_t moved(const struct snap *s, uint32_t *which, int *by)
{
	uint32_t i, n = 0;

	for (i = 0; i < AWDL_AMSDU_C_NUM; i++)
		if (atomic_read(&awdlAmsdu[i]) != s->counter[i]) {
			n++;
			*which = i;
			*by = atomic_read(&awdlAmsdu[i]) - s->counter[i];
		}
	return n;
}

/* Every RFB of the pool is either free or in the given list, exactly once. */
static void pool_whole(struct SW_RFB *list)
{
	static uint8_t seen[POOL];
	struct QUE_ENTRY *e;
	uint32_t n = 0;

	memset(seen, 0, sizeof(seen));
	for (e = ad.rRxCtrl.rFreeSwRfbList.prHead; e; e = e->prNext, n++) {
		CHECK((struct SW_RFB *)e >= pool && (struct SW_RFB *)e < pool + POOL);
		CHECK(!seen[(struct SW_RFB *)e - pool]++);
	}
	CHECK(n == ad.rRxCtrl.rFreeSwRfbList.u4NumElem);
	for (; list; list = QM_RX_GET_NEXT_SW_RFB(list), n++)
		CHECK(!seen[list - pool]++);
	CHECK(n == POOL - 1 && !seen[0]);
}

/* A rejected MPDU: RFB and buffer bit-identical, pool restored, and exactly
 * the expected counter moved by one (want < 0: no counter at all).
 */
static void expect_untouched(const struct snap *s, struct SW_RFB *next, int want)
{
	uint32_t which = 0;
	int by = 0;

	CHECK(!next);
	CHECK(untouched(s, RX));
	CHECK(ad.rRxCtrl.rFreeSwRfbList.u4NumElem == s->free_count);
	CHECK(dequeued - s->dequeued == returned - s->returned);
	pool_whole(NULL);
	if (want < 0) {
		CHECK(moved(s, &which, &by) == 0);
	} else {
		CHECK(moved(s, &which, &by) == 1);
		CHECK(which == (uint32_t)want && by == 1);
	}
}

/* --- checks on converted sub-frames -------------------------------------------- */
static void check_view(const struct SW_RFB *r, const struct awdl_amsdu_hdr *hdr,
	uint32_t g4_off, const uint8_t *eth, uint32_t eth_len, uint8_t pf)
{
	const uint8_t *b = r->pucRecvBuff;
	uint32_t i;

	CHECK(r->fgHdrTran == TRUE && (r->ucGroupVLD & BIT(RX_GROUP_VLD_4)) && r->fgAwdlSub);
	CHECK((const uint8_t *)r->prRxStatusGroup4 == b + g4_off && !(g4_off & 3));
	CHECK(r->prRxStatusGroup4->u2FrameCtl == hdr->fc);
	CHECK(!memcmp(r->prRxStatusGroup4->aucTA, hdr->ta, 6));
	CHECK(r->prRxStatusGroup4->u2SeqFrag == hdr->seq_ctrl);
	CHECK(r->prRxStatusGroup4->u2Qos == hdr->qos && r->prRxStatusGroup4->u4HTC == hdr->htc);
	CHECK((const uint8_t *)r->pvHeader == b + g4_off + 18);
	CHECK(((const uint8_t *)r->pvHeader - b) % 4 == 2);
	CHECK(r->u2PacketLen == eth_len && r->u2HeaderLen == 14);
	CHECK((uint32_t)((const uint8_t *)r->pvHeader - b) + r->u2PacketLen == r->u2RxByteCount);
	CHECK(r->u2RxByteCount <= CFG_RX_MAX_PKT_SIZE);
	CHECK(!memcmp(r->pvHeader, eth, eth_len));
	CHECK(r->u2SSN == hdr->seq_ctrl >> 4 && r->ucTid == (hdr->qos & 15));
	CHECK(r->ucPayloadFormat == pf);
	CHECK(r->u2EthTypeLen == (eth_len > 14 ? (eth[12] << 8 | eth[13]) : 0));
	for (i = 0; i < CSUM_TYPE_NUM; i++)
		CHECK(r->aeCSUM[i] == CSUM_RES_NONE);
	CHECK(r->prRxStatus == (void *)b && r->ucPacketType == RX_PKT_TYPE_RX_DATA);
}

/* Deliver (frame, len) raw, run the handler and verify all n sub-frames against
 * the independent reference. Leaves the list for the caller.
 */
static struct SW_RFB *convert_ok(const struct desc *d, const uint8_t *frame,
	uint32_t len, uint32_t n, bool prot)
{
	static uint8_t eth[4096];
	struct awdl_amsdu_hdr hdr;
	struct SW_RFB *next, *r;
	struct snap s;
	uint32_t hdr_off = status_len(d->groups) + d->hdr_off;
	uint32_t g4 = awdl_amsdu_g4_off(hdr_off), off, i, eth_len, which = 0, snap = 0;
	int by = 0;
#ifdef HAVE_PN
	uint64_t want_pn;
	uint32_t want_tag;
	uint8_t want_mode = READ_ONCE(awdl_amsdu_mode);
#endif

	CHECK(!awdl_amsdu_head(frame, len, d->hdr_len, d->tid, own, bssid, prot, &hdr));
	deliver(RX, d, frame, len);
	CHECK(!pre_seam(RX));
#ifdef HAVE_PN
	want_pn = prot ? awdl_pn_from_bytes(RX->pucRecvBuff + TRXD_SIZE + ((d->groups & 8) ? 16 : 0)) : 0;
	want_tag = RX->u4AwdlPnGen;
#endif
	for (i = 0; i < CSUM_TYPE_NUM; i++)
		RX->aeCSUM[i] = CSUM_RES_SUCCESS;	/* as the checksum fill may leave it */
	RX->rIntTime = 0x1122334455667788ULL;
	memset(((struct sk_buff *)RX->pvPacket)->cb, 0x5c, sizeof(skbs[0].cb));
	take(&s, RX);
	next = seam(RX);
	CHECK((n > 1) == !!next && !QM_RX_GET_NEXT_SW_RFB(RX));
	CHECK(dequeued - s.dequeued == n - 1 && returned == s.returned);
	CHECK(s.free_count - ad.rRxCtrl.rFreeSwRfbList.u4NumElem == n - 1);
	pool_whole(next);
	off = hdr.hdrlen;
	for (i = 0, r = RX; i < n; i++, r = i == 1 ? next : QM_RX_GET_NEXT_SW_RFB(r)) {
		uint32_t msdu_len = (frame[off + 12] << 8) | frame[off + 13];

		CHECK(r);
		eth_len = reference(eth, frame, off, &off);
		snap += eth_len != 14 + msdu_len;
		check_view(r, &hdr, g4, eth, eth_len, awdl_amsdu_pf(i, n));
#ifdef HAVE_PN
		/* every sub-frame carries the MPDU's PN (0 for an open BSS) */
		CHECK(r->u8AwdlPn == want_pn && (!prot || want_pn));
		/* ... the receive tag of the original and the mode at conversion */
		CHECK(r->u4AwdlPnGen == want_tag && r->ucAwdlPnMode == want_mode);
#endif
		/* everything but the view is what the original carried */
		CHECK(r->prStaRec == s.rfb.prStaRec && r->ucStaRecIdx == s.rfb.ucStaRecIdx);
		CHECK(r->ucWlanIdx == s.rfb.ucWlanIdx && r->ucSecMode == s.rfb.ucSecMode);
		CHECK(r->fgDataFrame == TRUE && r->fgFragFrame == FALSE);
		CHECK(r->fgReorderBuffer == TRUE && r->fgIsCipherMS == FALSE);
		CHECK(r->fgIsBC == FALSE && r->fgIsMC == FALSE && r->fgIsFirstSubAMSDULLCMS == FALSE);
		CHECK(r->rIntTime == 0x1122334455667788ULL && r->eDst == 0);
		CHECK(!memcmp(((struct sk_buff *)r->pvPacket)->cb, skbs[0].cb, sizeof(skbs[0].cb)));
		if (r != RX) {
			CHECK(r >= pool + 1 && r < pool + POOL && r->pucRecvBuff == skbs[r - pool].data);
			CHECK(r->u4RfbTrackId == (uint32_t)(r - pool) + 1);
			/* descriptor, RX vector groups and 802.11 header were copied */
			CHECK(!memcmp(r->pucRecvBuff, s.buf, g4));
			CHECK((uint8_t *)r->prRxStatusGroup1 - r->pucRecvBuff ==
				(uint8_t *)s.rfb.prRxStatusGroup1 - RX->pucRecvBuff);
			CHECK((uint8_t *)r->prRxStatusGroup5 - r->pucRecvBuff ==
				(uint8_t *)s.rfb.prRxStatusGroup5 - RX->pucRecvBuff);
		}
	}
	CHECK(i == n && !r);	/* the list ends after n - 1 clones */
	/* the original's descriptor and RX vector groups are still in place */
	CHECK(!memcmp(RX->pucRecvBuff, s.buf, g4));
	CHECK(moved(&s, &which, &by) >= 3);
	CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_OK]) - s.counter[AWDL_AMSDU_C_OK] == 1);
	CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_MSDU_OUT]) - s.counter[AWDL_AMSDU_C_MSDU_OUT] == (int)n);
	CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_SNAP]) - s.counter[AWDL_AMSDU_C_SNAP] == (int)snap);
	CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_NONSNAP]) - s.counter[AWDL_AMSDU_C_NONSNAP] == (int)(n - snap));
	CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_MAX_SUB]) >= (int)n);
	return next;
}

/* --- tests ---------------------------------------------------------------------- */

static void test_golden(void)
{
	struct SW_RFB *next, a, b;
	uint32_t len, seq = 0, tag[2];

	world_reset();
	epoch(1);
	len = golden(F, 71, 17);
	CHECK(len == 1152);
	next = convert_ok(&RAW, F, len, 2, true);
	/* E1 shape in: rx 1286, header at +134, groups 0x17. Out: two RFBs. */
	CHECK(next && next != RX && !QM_RX_GET_NEXT_SW_RFB(next));
	CHECK(RX->ucPayloadFormat == RX_PAYLOAD_FORMAT_FIRST_SUB_AMSDU);
	CHECK(next->ucPayloadFormat == RX_PAYLOAD_FORMAT_LAST_SUB_AMSDU);
	CHECK(RX->u2SSN == 71 && next->u2SSN == 71 && RX->ucTid == 0 && next->ucTid == 0);
	CHECK(RX->u2PacketLen == 554 && next->u2PacketLen == 554);
	CHECK((uint8_t *)RX->pvHeader - RX->pucRecvBuff == 154 && RX->u2RxByteCount == 708);
	CHECK((uint8_t *)RX->prRxStatusGroup4 - RX->pucRecvBuff == 136);
	CHECK(RX->prRxStatusGroup4->u2FrameCtl == 0x4288 && RX->prRxStatusGroup4->u2Qos == 0x0080);
	CHECK(!memcmp(RX->prRxStatusGroup4->aucTA, bssid, 6));
	CHECK(RX->prRxStatusGroup4->u2SeqFrag >> RX_STATUS_SEQ_NUM_OFFSET == 71);
	CHECK(!memcmp(RX->pvHeader, P1, PKT_LEN) && !memcmp(next->pvHeader, P2, PKT_LEN));
	CHECK(RX->u2EthTypeLen == 0x0800 && next->u2EthTypeLen == 0x0800);
	CHECK(awdl_probe_match(RX->pvHeader, 554, true, true, &seq, tag) == AWDL_PROBE_ACCEPT && seq == 17);
	CHECK(awdl_probe_match(next->pvHeader, 554, true, true, &seq, tag) == AWDL_PROBE_ACCEPT && seq == 18);
	/* the clone equals the original in every field but its own pointers,
	 * the payload format and the track id, although it came from a dirty RFB
	 */
	memset(&a, 0, sizeof(a));
	memset(&b, 0, sizeof(b));
	memcpy((uint8_t *)&a + offsetof(struct SW_RFB, pvHeader), (uint8_t *)RX + offsetof(struct SW_RFB, pvHeader),
		sizeof(a) - offsetof(struct SW_RFB, pvHeader));
	memcpy((uint8_t *)&b + offsetof(struct SW_RFB, pvHeader), (uint8_t *)next + offsetof(struct SW_RFB, pvHeader),
		sizeof(b) - offsetof(struct SW_RFB, pvHeader));
	a.pvHeader = b.pvHeader = NULL;
	a.ucPayloadFormat = b.ucPayloadFormat = 0;
	a.u4RfbTrackId = b.u4RfbTrackId = 0;
	CHECK(!memcmp(&a, &b, sizeof(a)));
	CHECK(RX->ucGroupVLD == next->ucGroupVLD && RX->u2RxStatusOffst == next->u2RxStatusOffst);
	/* numbered-packet trace got an ingress stage for both */
	CHECK(awdl_diag.probe[0] == 2);
	release(next);
	puts("PASS: golden E1 RFB (rx 1286, header +134, groups 0x17) becomes FIRST + LAST, 554 B each");
}

static void test_shapes(void)
{
	static struct spec s[70];
	struct desc d;
	struct SW_RFB *next;
	uint8_t ip[64];
	uint32_t n, i, len;

	memset(ip, 0x45, sizeof(ip));
	world_reset();
	epoch(1);
	/* 1, 2, 3 and 64 sub-frames, mixed SNAP / 802.3, any later DA */
	for (n = 1; n <= 64; n = n < 3 ? n + 1 : n == 3 ? 64 : 65) {
		for (i = 0; i < n; i++) {
			s[i] = (struct spec){i ? pc : own, pc, M[i & 3], 0};
			s[i].msdu_len = (i & 1) ? 9 + (i % 7) :
				snap_msdu(M[i & 3], i & 2 ? 0x86dd : 0x0800, ip, i % 5);
			if (i & 1)
				memset(M[i & 3], 0x45, 40);
		}
		len = build(F, 0x4288, 300 + n, 0x0085, own, bssid, s, n, 0);
		d = RAW;
		d.tid = 5;
		next = convert_ok(&d, F, len, n, true);
		CHECK(RX->ucPayloadFormat == (n == 1 ? RX_PAYLOAD_FORMAT_MSDU : RX_PAYLOAD_FORMAT_FIRST_SUB_AMSDU));
		release(next);
	}
	CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_MAX_SUB]) == 64);
	/* single sub-frame: converted in place, no extra RFB, plain MSDU */
	s[0] = (struct spec){own, pc, M[0], snap_msdu(M[0], 0x0800, ip, 40)};
	len = build(F, 0x4288, 7, 0x0080, own, bssid, s, 1, 2);
	CHECK(!convert_ok(&RAW, F, len, 1, true) && RX->fgAwdlSub && RX->fgHdrTran);
	/* HT Control: 30-byte header, 2 bytes of header offset */
	d = RAW;
	d.hdr_len = 30;
	d.hdr_off = 2;
	len = build(F, 0xc288, 8, 0x0080, own, bssid, s, 1, 0);
	CHECK(!convert_ok(&d, F, len, 1, true));
	CHECK(RX->prRxStatusGroup4->u4HTC == 0x44332211);
	CHECK((uint8_t *)RX->pvHeader - RX->pucRecvBuff == 150);
	/* every header offset 0..7: the view stays aligned and in bounds */
	for (i = 0; i < 8; i++) {
		s[1] = s[0];
		d = RAW;
		d.hdr_off = (uint8_t)i;
		len = build(F, 0x4288, 9, 0x0080, own, bssid, s, 2, 0);
		release(convert_ok(&d, F, len, 2, true));
	}
	/* open BSS: no key, Protected clear, security mode none */
	bss0.protected_bss = false;
	ap_sta.fgTransmitKeyExist = FALSE;
	d = RAW;
	d.sec = CIPHER_SUITE_NONE;
	len = build(F, 0x0288, 10, 0x0080, own, bssid, s, 2, 0);
	release(convert_ok(&d, F, len, 2, false));
	bss0.protected_bss = true;
	ap_sta.fgTransmitKeyExist = TRUE;
	/* every cipher the gate admits */
	for (i = 0; i < 4; i++) {
		static const uint8_t ok[4] = {CIPHER_SUITE_CCMP, CIPHER_SUITE_CCMP_256,
			CIPHER_SUITE_GCMP_128, CIPHER_SUITE_GCMP_256};

		d = RAW;
		d.sec = ok[i];
		len = build(F, 0x4288, 11, 0x0080, own, bssid, s, 2, 0);
		release(convert_ok(&d, F, len, 2, true));
	}
	/* largest MPDU one RX buffer can carry behind a 134-byte head */
	memset(M[0], 0x42, sizeof(M[0]));
	memset(M[1], 0x43, sizeof(M[1]));
	s[0] = (struct spec){own, pc, M[0], 1100};
	s[1] = (struct spec){own, pc, M[1], CFG_RX_MAX_PKT_SIZE - 134 - 26 - 1116 - 14};
	len = build(F, 0x4288, 12, 0x0080, own, bssid, s, 2, 0);
	CHECK(134 + len == CFG_RX_MAX_PKT_SIZE);
	release(convert_ok(&RAW, F, len, 2, true));
	puts("PASS: 1/2/3/64 sub-frames, single MSDU in place, HT Control, header offsets, open BSS, ciphers, full buffer");
}

/* One parser reject per reachable reason, through the handler. */
static void test_parser_rejects(void)
{
	static struct spec s[70];
	static const uint8_t mc[6] = {0x51, 0x56, 0xa8, 0x07, 0x00, 0x4e};
	struct snap snap;
	struct desc d;
	uint8_t ip[64];
	uint32_t len, i, c;

	memset(ip, 0x45, sizeof(ip));
	world_reset();
	epoch(1);
	for (c = 0; ; c++) {
		int want = -1, reason = 0;
		bool candidate = true;

		d = RAW;
		s[0] = (struct spec){own, pc, M[0], snap_msdu(M[0], 0x0800, ip, 40)};
		s[1] = s[0];
		len = build(F, 0x4288, 50, 0x0080, own, bssid, s, 2, 0);
		switch (c) {
		case 0: len = 39; reason = AWDL_AMSDU_REJ_SHORT; break;
		case 1: len = 26; reason = AWDL_AMSDU_REJ_SHORT; break;
		case 2: F[0] = 0x89; reason = AWDL_AMSDU_REJ_FC; break;		/* version 1 */
		case 3: F[1] = 0x41; reason = AWDL_AMSDU_REJ_DS; break;		/* ToDS */
		case 4: F[1] = 0x43; reason = AWDL_AMSDU_REJ_DS; break;		/* 4-address */
		case 5: F[1] = 0x46; reason = AWDL_AMSDU_REJ_FRAG; break;
		case 6: F[22] |= 1; reason = AWDL_AMSDU_REJ_FRAG; break;
		case 7: d.hdr_len = 24; reason = AWDL_AMSDU_REJ_HDRLEN; break;
		case 8: d.hdr_len = 30; reason = AWDL_AMSDU_REJ_HDRLEN; break;
		case 9: F[1] |= 0x80; reason = AWDL_AMSDU_REJ_HDRLEN; break;	/* Order, descriptor says 26 */
		case 10: d.tid = 3; reason = AWDL_AMSDU_REJ_TID; break;
		case 11: F[24] = 0x84; reason = AWDL_AMSDU_REJ_TID; break;
		case 12: memcpy(F + 10, other, 6); reason = AWDL_AMSDU_REJ_TA; break;
		case 13: F[1] = 0x02; reason = AWDL_AMSDU_REJ_PROT; break;	/* plaintext, protected BSS */
		case 14: memcpy(F + 26, other, 6); reason = AWDL_AMSDU_REJ_DA; break;
		case 15: memcpy(F + 26, rfc1042, 6); reason = AWDL_AMSDU_REJ_DA; break;
		case 16: F[26 + 12] = 0; F[26 + 13] = 0; reason = AWDL_AMSDU_REJ_SUBLEN; break;
		case 17: F[26 + 64 + 13]++; reason = AWDL_AMSDU_REJ_SUBLEN; break;	/* 2nd, 1 past the end */
		case 18: len += 4; reason = AWDL_AMSDU_REJ_TRAIL; break;
		case 19: len += 13; reason = AWDL_AMSDU_REJ_TRAIL; break;
		case 20:
			for (i = 0; i < 65; i++)
				s[i] = (struct spec){own, pc, ip, 17};
			len = build(F, 0x4288, 50, 0x0080, own, bssid, s, 65, 0);
			reason = AWDL_AMSDU_REJ_COUNT;
			break;
		/* not even candidates: nothing is counted */
		case 21: F[0] = 0x08; candidate = false; break;			/* non-QoS data */
		case 22: F[0] = 0xc8; candidate = false; break;			/* QoS Null */
		case 23: F[24] = 0x00; candidate = false; break;		/* A-MSDU bit clear */
		case 24: memcpy(F + 4, other, 6); candidate = false; break;	/* RA not ours */
		case 25: memcpy(F + 4, mc, 6); candidate = false; break;	/* multicast RA */
		case 26: memcpy(F + 4, bcast, 6); candidate = false; break;
		case 27: len = 25; candidate = false; break;
		case 28: F[0] = 0x80; candidate = false; break;			/* beacon */
		case 29: F[0] = 0x84; candidate = false; break;			/* control */
		default: c = 0; break;
		}
		if (!c && reason == 0)
			break;
		if (candidate)
			want = AWDL_AMSDU_C_PARSE + reason - 1;
		memset(F + len, 0, 16);
		deliver(RX, &d, F, len);
		pre_seam(RX);
		RX->fgIsCipherMS = FALSE;	/* reach the parser even for case 13 */
		take(&snap, RX);
		expect_untouched(&snap, seam(RX), want);
		CHECK(candidate == awdl_amsdu_cand(&ad, RX));
	}
	/* open BSS but the frame claims protection */
	bss0.protected_bss = false;
	ap_sta.fgTransmitKeyExist = FALSE;
	d = RAW;
	d.sec = CIPHER_SUITE_NONE;
	len = build(F, 0x4288, 50, 0x0080, own, bssid, s, 2, 0);
	deliver(RX, &d, F, len);
	CHECK(!pre_seam(RX));
	take(&snap, RX);
	expect_untouched(&snap, seam(RX), AWDL_AMSDU_C_PARSE + AWDL_AMSDU_REJ_PROT - 1);
	/* our MAC changed after the epoch began: the frame is a candidate by the
	 * epoch's address but not ours any more
	 */
	world_reset();
	epoch(1);
	bss0.aucOwnMacAddr[5] ^= 1;
	len = golden(F, 71, 17);
	deliver(RX, &RAW, F, len);
	CHECK(!pre_seam(RX));
	take(&snap, RX);
	expect_untouched(&snap, seam(RX), AWDL_AMSDU_C_PARSE + AWDL_AMSDU_REJ_RA - 1);
	puts("PASS: every reachable parser reject leaves RFB, buffer and pool untouched; non-candidates are not counted");
}

/* Flip one gate input at a time. Returns the expected counter, -1 for a frame
 * that is no candidate any more, -2 when the list is exhausted.
 */
static int gate_case(uint32_t c, struct SW_RFB *r)
{
	switch (c) {
	case 0: r->ucPacketType = RX_PKT_TYPE_SW_DEFINED; return AWDL_AMSDU_C_GATE_DESC;
	case 1: r->ucPayloadFormat = RX_PAYLOAD_FORMAT_LAST_SUB_AMSDU; return AWDL_AMSDU_C_GATE_DESC;
	case 2: r->ucPayloadFormat = RX_PAYLOAD_FORMAT_FIRST_SUB_AMSDU; return AWDL_AMSDU_C_GATE_DESC;
	case 3: r->fgDataFrame = FALSE; return AWDL_AMSDU_C_GATE_DESC;
	case 4: r->fgFragFrame = TRUE; return AWDL_AMSDU_C_GATE_DESC;
	case 5: r->fgIsFrag = TRUE; return AWDL_AMSDU_C_GATE_DESC;
	case 6: r->ucOFLD = 1; return AWDL_AMSDU_C_GATE_DESC;
	case 7: r->fgIsBC = TRUE; return AWDL_AMSDU_C_GATE_DESC;
	case 8: r->fgIsMC = TRUE; return AWDL_AMSDU_C_GATE_DESC;
	case 9: r->ucTid = 8; return AWDL_AMSDU_C_GATE_DESC;
	case 10: r->fgIsFCS = TRUE; return AWDL_AMSDU_C_GATE_INTEGRITY;
	case 11: r->fgIcvErr = TRUE; return AWDL_AMSDU_C_GATE_INTEGRITY;
	case 12: r->fgIsCipherMS = TRUE; return AWDL_AMSDU_C_GATE_INTEGRITY;
	case 13: r->fgIsCipherLenMS = TRUE; return AWDL_AMSDU_C_GATE_INTEGRITY;
	case 14: r->prStaRec = NULL; return AWDL_AMSDU_C_GATE_STA;
	case 15: ap_sta.fgIsInUse = FALSE; return AWDL_AMSDU_C_GATE_STA;
	case 16: ap_sta.ucStaState = 1; return AWDL_AMSDU_C_GATE_STA;
	case 17: r->ucWlanIdx = 255; return AWDL_AMSDU_C_GATE_STA;
	case 18: ap_sta.ucWlanIndex = 7; return AWDL_AMSDU_C_GATE_STA;
	case 19: ap_sta.ucBssIndex = MAX_BSSID_NUM; return AWDL_AMSDU_C_GATE_BSS;	/* no BSS */
	case 20: ap_sta.ucBssIndex = 3; return AWDL_AMSDU_C_GATE_BSS;		/* empty slot */
	case 21: bss0.eNetworkType = NETWORK_TYPE_P2P; return AWDL_AMSDU_C_GATE_BSS;
	case 22: bss0.fgIsInUse = FALSE; return AWDL_AMSDU_C_GATE_BSS;
	case 23: bss0.eCurrentOPMode = OP_MODE_ACCESS_POINT; return AWDL_AMSDU_C_GATE_BSS;
	case 24: bss0.fgIsNetActive = FALSE; return AWDL_AMSDU_C_GATE_BSS;
	case 25: bss0.eConnectionState = MEDIA_STATE_DISCONNECTED; return AWDL_AMSDU_C_GATE_BSS;
	case 26: bss0.prStaRecOfAP = &other_sta; return AWDL_AMSDU_C_GATE_BSS;
	case 27: bss0.prStaRecOfAP = NULL; return AWDL_AMSDU_C_GATE_BSS;
	case 28: r->prStaRec = &other_sta; r->ucWlanIdx = 9; return AWDL_AMSDU_C_GATE_BSS;	/* P2P peer */
	case 29: ap_sta.fgTransmitKeyExist = FALSE; return AWDL_AMSDU_C_GATE_SEC;
	case 30: r->ucSecMode = CIPHER_SUITE_NONE; return AWDL_AMSDU_C_GATE_SEC;
	case 31: r->ucSecMode = CIPHER_SUITE_WEP40; return AWDL_AMSDU_C_GATE_SEC;
	case 32: r->ucSecMode = CIPHER_SUITE_TKIP; return AWDL_AMSDU_C_GATE_SEC;
	case 33: r->ucSecMode = CIPHER_SUITE_TKIP_WO_MIC; return AWDL_AMSDU_C_GATE_SEC;
	case 34: r->ucSecMode = CIPHER_SUITE_WEP104; return AWDL_AMSDU_C_GATE_SEC;
	case 35: r->ucSecMode = CIPHER_SUITE_WEP128; return AWDL_AMSDU_C_GATE_SEC;
	case 36: r->ucSecMode = CIPHER_SUITE_WPI; return AWDL_AMSDU_C_GATE_SEC;
	case 37: r->ucSecMode = CIPHER_SUITE_BIP; return AWDL_AMSDU_C_GATE_SEC;
	case 38: r->ucSecMode = CIPHER_SUITE_CCMP_W_CCX; return AWDL_AMSDU_C_GATE_SEC;
	case 39: r->ucSecMode = CIPHER_SUITE_GCM_WPI_128; return AWDL_AMSDU_C_GATE_SEC;
	case 40: r->ucSecMode = 200; return AWDL_AMSDU_C_GATE_SEC;
	case 41: bss0.protected_bss = false; return AWDL_AMSDU_C_GATE_SEC;	/* open BSS, cipher set */
	case 42: r->u2RxByteCount = CFG_RX_MAX_PKT_SIZE + 1; return -1;	/* beyond the one-buffer bound: not a candidate */
	case 43: r->u2RxByteCount = 4096; return -1;
	case 44: r->prRxStatus = r->pucRecvBuff + 4; return AWDL_AMSDU_C_GATE_SPAN;
	/* outside the advertised extent: not a candidate, never parsed */
	case 45: r->u2RxByteCount = 4097; return -1;
	case 46: r->u2PacketLen++; return -1;
	case 47: r->u2RxByteCount--; return -1;
	case 48: r->pvHeader = r->pucRecvBuff - 1; return -1;
	case 49: r->pvHeader = r->pucRecvBuff + r->u2RxByteCount + 1; return -1;
	case 50: r->pvHeader = NULL; return -1;
	case 51: r->pucRecvBuff = NULL; return -1;
	case 52: r->u2PacketLen = 25; return -1;
	case 53: r->fgHdrTran = TRUE; return -1;
#ifdef HAVE_PN
	/* patch 0030: the PN of a protected BSS must be readable, or the frame is left alone */
	case 54: r->ucGroupVLD &= (uint8_t)~BIT(RX_GROUP_VLD_1); return AWDL_AMSDU_C_GATE_PN;
	case 55: r->prRxStatusGroup1 = NULL; return AWDL_AMSDU_C_GATE_PN;
	case 56: r->prRxStatusGroup1 = (void *)(r->pucRecvBuff - 1); return AWDL_AMSDU_C_GATE_PN;
	case 57: r->prRxStatusGroup1 = (void *)(r->pucRecvBuff + CFG_RX_MAX_PKT_SIZE); return AWDL_AMSDU_C_GATE_PN;
	case 58: r->prRxStatusGroup1 = (void *)((uint8_t *)r->pvHeader - 15); return AWDL_AMSDU_C_GATE_PN;
	case 59: r->prRxStatusGroup1 = (void *)(r->pucRecvBuff + r->u2RxByteCount - 8); return AWDL_AMSDU_C_GATE_PN;
	case 60: r->ucKeyID = 4; return AWDL_AMSDU_C_GATE_PN;
	case 61: r->ucKeyID = 8; return AWDL_AMSDU_C_GATE_PN;
	case 62: r->ucKeyID = 255; return AWDL_AMSDU_C_GATE_PN;
	case 63: memset(r->prRxStatusGroup1->aucPN, 0, 6); return AWDL_AMSDU_C_GATE_PN;
	case 64: r->prRxStatusGroup1 = (void *)(r->pucRecvBuff + r->u2RxByteCount + 4); return AWDL_AMSDU_C_GATE_PN;
#define GATE_CASES 65
#else
#define GATE_CASES 54
#endif
	default: return -2;
	}
}

static void test_gate(void)
{
	struct snap snap;
	uint32_t c, len;
	int want;

	for (c = 0; ; c++) {
		world_reset();
		epoch(1);
		len = golden(F, 71, 17);
		deliver(RX, &RAW, F, len);
		CHECK(!pre_seam(RX));
		want = gate_case(c, RX);
		if (want == -2)
			break;
		take(&snap, RX);
		/* the handler is called directly: the seam's own test must not
		 * be what protects a translated frame
		 */
		expect_untouched(&snap, nicRxAwdlRawAmsdu(&ad, RX), want);
	}
	CHECK(c == GATE_CASES);
	/* arguments */
	CHECK(!nicRxAwdlRawAmsdu(NULL, RX) && !nicRxAwdlRawAmsdu(&ad, NULL));
	printf("PASS: %u gate inputs flipped one at a time: untouched, one counter each, nothing outside the buffer extent is parsed\n", GATE_CASES);
}

static void test_mode(void)
{
	struct snap snap;
	uint32_t len = golden(F, 71, 17);
	int mode;

	/* no epoch (monitor role off), another adapter's epoch: no trace at all */
	for (mode = -1; mode <= 0; mode++) {
		world_reset();
		epoch(mode);
		deliver(RX, &RAW, F, len);
		CHECK(!pre_seam(RX));
		take(&snap, RX);
		expect_untouched(&snap, seam(RX), mode < 0 ? -1 : AWDL_AMSDU_C_MODE_OFF);
		CHECK(!nicRxAwdlRawAmsdu(&foreign, RX));
		CHECK(untouched(&snap, RX));
	}
	/* the handler flag alone is not enough: it needs the RF-role epoch */
	world_reset();
	epoch(-1);
	nicRxAwdlRawAmsduSet(&ad, 1);
	deliver(RX, &RAW, F, len);
	CHECK(!pre_seam(RX));
	take(&snap, RX);
	expect_untouched(&snap, seam(RX), -1);
	/* a foreign adapter cannot switch our handler off, the owner can */
	epoch(1);
	nicRxAwdlRawAmsduSet(&foreign, 0);
	CHECK(awdl_amsdu_owner == &ad);
	nicRxAwdlRawAmsduSet(&ad, 0);
	CHECK(!awdl_amsdu_owner);
	deliver(RX, &RAW, F, len);
	CHECK(!pre_seam(RX));
	take(&snap, RX);
	expect_untouched(&snap, seam(RX), AWDL_AMSDU_C_MODE_OFF);
	/* census-only control epoch (no monitor): legacy handling */
	world_reset();
	epoch(-1);
	jiffies = 1000;
	CHECK(!nicRxAwdlCensusStart(&ad, own, bssid, 5));
	deliver(RX, &RAW, F, len);
	CHECK(!pre_seam(RX));
	take(&snap, RX);
	expect_untouched(&snap, seam(RX), AWDL_AMSDU_C_MODE_OFF);
	nicRxAwdlCensusStop(&ad);
	puts("PASS: role off / legacy flag / foreign adapter / census-only epoch keep the legacy path, untouched");
}

static void test_resources(void)
{
	static struct spec s[70];
	struct snap snap;
	uint8_t ip[64];
	uint32_t n, k, len, i, mode;

	memset(ip, 0x45, sizeof(ip));
	for (n = 2; n <= 64; n = n == 2 ? 3 : n == 3 ? 5 : n == 5 ? 64 : 65) {
		for (i = 0; i < n; i++)
			s[i] = (struct spec){own, pc, ip, 9};
		len = build(F, 0x4288, 9, 0x0080, own, bssid, s, n, 0);
		/* mode 0: dequeue hands out only k of n-1 (a racing consumer)
		 * mode 1: the kth extra RFB fails the pointer sanity check
		 * mode 2: the kth clone cannot be set up (emit pass under way)
		 * mode 3: free count k below what the reserve rule needs
		 */
		for (mode = 0; mode < 4; mode++) {
			for (k = 0; k < n - 1; k++) {
				world_reset();
				epoch(1);
				if (mode == 0)
					dequeue_limit = (int)k;
				else if (mode == 1)
					sanity_fail_at = (int)k;
				else if (mode == 2)
					setup_fail_at = (int)k;
				else {
					struct SW_RFB *r;
					uint32_t keep = CFG_RX_MAX_PKT_NUM - (CFG_NUM_OF_QM_RX_PKT_NUM - 16) + k;

					while (ad.rRxCtrl.rFreeSwRfbList.u4NumElem > keep)
						QUEUE_REMOVE_HEAD(&ad.rRxCtrl.rFreeSwRfbList, r, struct SW_RFB *);
				}
				deliver(RX, &RAW, F, len);
				CHECK(!pre_seam(RX));
				take(&snap, RX);
				CHECK(!seam(RX));
				CHECK(untouched(&snap, RX));
				CHECK(ad.rRxCtrl.rFreeSwRfbList.u4NumElem == snap.free_count);
				CHECK(dequeued - snap.dequeued == returned - snap.returned);
				CHECK(mode == 3 ? dequeued == snap.dequeued : dequeued - snap.dequeued ==
					(mode == 0 ? k : n - 1));
				CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_NORFB]) == 1);
				CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_OK]) == 0 &&
					atomic_read(&awdlAmsdu[AWDL_AMSDU_C_MSDU_OUT]) == 0);
				if (mode != 3)
					pool_whole(NULL);
			}
		}
		/* exactly at the reserve: converts */
		world_reset();
		epoch(1);
		{
			struct SW_RFB *r;
			uint32_t keep = CFG_RX_MAX_PKT_NUM - (CFG_NUM_OF_QM_RX_PKT_NUM - 16) + n - 1;

			while (ad.rRxCtrl.rFreeSwRfbList.u4NumElem > keep)
				QUEUE_REMOVE_HEAD(&ad.rRxCtrl.rFreeSwRfbList, r, struct SW_RFB *);
		}
		deliver(RX, &RAW, F, len);
		CHECK(!pre_seam(RX));
		CHECK(seam(RX) && atomic_read(&awdlAmsdu[AWDL_AMSDU_C_OK]) == 1);
	}
	puts("PASS: RFB shortage at every position (dequeue, sanity, setup, reserve): original untouched, pool restored, counted as norfb");
}

/* Translated frames and foreign traffic through the same entry, role on, legacy
 * and off: nothing may differ from not having the handler at all.
 */
static void test_differential(void)
{
	static uint8_t eapol[64], arp[60];
	struct snap snap;
	struct desc d;
	uint8_t qos_null[26], data[80];
	uint32_t c, len;
	int mode;

	make_packet(P1, 3);
	memset(eapol, 0, sizeof(eapol));
	memcpy(eapol, own, 6);
	memcpy(eapol + 6, bssid, 6);
	eapol[12] = 0x88; eapol[13] = 0x8e;
	memset(arp, 0, sizeof(arp));
	memcpy(arp, bcast, 6);
	memcpy(arp + 6, pc, 6);
	arp[12] = 0x08; arp[13] = 0x06;
	for (mode = -1; mode <= 1; mode++) {
		for (c = 0; c < 16; c++) {
			const uint8_t *frame = P1;
			bool translated = c < 9;

			world_reset();
			epoch(mode);
			d = TRANSLATED;
			len = PKT_LEN;
			switch (c) {
			case 0: break;							/* single MSDU */
			case 1: d.pf = RX_PAYLOAD_FORMAT_FIRST_SUB_AMSDU; break;
			case 2: d.pf = RX_PAYLOAD_FORMAT_MIDDLE_SUB_AMSDU; break;
			case 3: d.pf = RX_PAYLOAD_FORMAT_LAST_SUB_AMSDU; break;
			case 4: frame = eapol; len = sizeof(eapol); break;
			case 5: frame = arp; len = sizeof(arp); d.flags |= TF_BC; break;
			case 6: d.groups = 0x0f; break;					/* no group 5 */
			case 7: d.groups = 0x08; break;					/* group 4 only */
			case 8: d.wlan = 255; break;					/* no station */
			case 9:		/* untranslated QoS Null to us */
				memset(qos_null, 0, sizeof(qos_null));
				qos_null[0] = 0xc8; qos_null[1] = 0x42;
				memcpy(qos_null + 4, own, 6);
				memcpy(qos_null + 10, bssid, 6);
				d = RAW; frame = qos_null; len = sizeof(qos_null);
				break;
			case 10:	/* untranslated QoS data to us, not an A-MSDU */
			case 11:	/* another station's A-MSDU seen by the monitor */
			case 12:	/* same, wrongly attributed to our WLAN index */
			case 13:	/* group-addressed */
				memset(data, 0x45, sizeof(data));
				data[0] = 0x88; data[1] = 0x42;
				memcpy(data + 4, c == 10 ? own : c == 13 ? bcast : other, 6);
				memcpy(data + 10, bssid, 6);
				data[24] = c == 10 ? 0x00 : 0x80; data[25] = 0;
				d = RAW; frame = data; len = sizeof(data);
				if (c == 11)
					d.wlan = 255;
				if (c == 13)
					d.flags |= TF_MC;
				break;
			case 14:	/* untranslated management frame on the data path */
				memset(data, 0, sizeof(data));
				data[0] = 0x80;
				memcpy(data + 4, bcast, 6);
				d = RAW; d.wlan = 255; frame = data; len = 60;
				break;
			default:	/* runt */
				memset(data, 0, sizeof(data));
				data[0] = 0x88;
				d = RAW; frame = data; len = 10;
			}
			deliver(RX, &d, frame, len);
			if (translated)
				put_g4(RX, 0x4288, bssid, 100 + c, d.pf ? 0x0080 : 0x0000);
			pre_seam(RX);
			CHECK(RX->fgHdrTran == translated);
			take(&snap, RX);
			/* through the seam and, harder, straight into the handler */
			expect_untouched(&snap, seam(RX), -1);
			expect_untouched(&snap, nicRxAwdlRawAmsdu(&ad, RX), -1);
			CHECK(dequeued == snap.dequeued && fill_calls == snap.fills);
		}
	}
	puts("PASS: translated corpus (single, FIRST/MIDDLE/LAST, EAPOL, broadcast, group variants) and foreign raw frames: bit-identical, no dequeue, no counter, role on/legacy/off");
}

/* The form hardware delivers with the role off (E0): compare what the reorder,
 * duplicate and validation code read, then run the real qmAmsduValidation.
 */
static void same_view(const struct SW_RFB *a, const struct SW_RFB *b)
{
	CHECK(a->fgHdrTran == b->fgHdrTran && a->fgIsBC == b->fgIsBC && a->fgIsMC == b->fgIsMC);
	CHECK(a->prRxStatusGroup4 && b->prRxStatusGroup4);
	CHECK(a->prRxStatusGroup4->u2FrameCtl == b->prRxStatusGroup4->u2FrameCtl);
	CHECK(!memcmp(a->prRxStatusGroup4->aucTA, b->prRxStatusGroup4->aucTA, 6));
	CHECK(a->prRxStatusGroup4->u2SeqFrag == b->prRxStatusGroup4->u2SeqFrag);
	CHECK((a->ucGroupVLD & BIT(RX_GROUP_VLD_4)) && (b->ucGroupVLD & BIT(RX_GROUP_VLD_4)));
	CHECK(a->prStaRec == b->prStaRec && a->ucStaRecIdx == b->ucStaRecIdx && a->ucWlanIdx == b->ucWlanIdx);
	CHECK(a->fgDataFrame == b->fgDataFrame && a->fgFragFrame == b->fgFragFrame);
	CHECK(a->fgReorderBuffer == b->fgReorderBuffer && a->fgIsCipherMS == b->fgIsCipherMS);
	CHECK(a->fgIsFirstSubAMSDULLCMS == b->fgIsFirstSubAMSDULLCMS);
	CHECK(a->ucTid == b->ucTid && a->u2SSN == b->u2SSN && a->ucPayloadFormat == b->ucPayloadFormat);
	CHECK(a->ucSecMode == b->ucSecMode && a->u2EthTypeLen == b->u2EthTypeLen);
	CHECK(a->u2PacketLen == b->u2PacketLen && !memcmp(a->pvHeader, b->pvHeader, a->u2PacketLen));
	CHECK(a->u2RxByteCount <= CFG_RX_MAX_PKT_SIZE && b->u2RxByteCount <= CFG_RX_MAX_PKT_SIZE);
	CHECK(a->ucRxMode == b->ucRxMode && a->ucPacketType == b->ucPacketType);
	CHECK(((uintptr_t)a->pvHeader & 3) == ((uintptr_t)b->pvHeader & 3));
}

static void test_equivalence(void)
{
	struct SW_RFB *next, *hw[2];
	struct desc d;
	uint32_t len, i;

	world_reset();
	epoch(1);
	len = golden(F, 71, 17);
	next = convert_ok(&RAW, F, len, 2, true);
	/* E0: fmt 3 then fmt 1, same SN, 554 bytes, rx 700, group 4 present */
	for (i = 0; i < 2; i++) {
		QUEUE_REMOVE_HEAD(&ad.rRxCtrl.rFreeSwRfbList, hw[i], struct SW_RFB *);
		CHECK(hw[i] && nicRxSetupRFB(&ad, hw[i]) == WLAN_STATUS_SUCCESS);
		d = TRANSLATED;
		d.pf = i ? RX_PAYLOAD_FORMAT_LAST_SUB_AMSDU : RX_PAYLOAD_FORMAT_FIRST_SUB_AMSDU;
		deliver(hw[i], &d, i ? P2 : P1, PKT_LEN);
		put_g4(hw[i], 0x4288, bssid, 71, 0x0080);
		CHECK(!pre_seam(hw[i]) && hw[i]->u2RxByteCount == 700);
		CHECK((uint8_t *)hw[i]->pvHeader - hw[i]->pucRecvBuff == 146);
	}
	same_view(RX, hw[0]);
	same_view(next, hw[1]);
	/* the unmodified validation accepts both forms alike */
	CHECK(qmAmsduValidation(&ad, hw[0]) == FALSE && qmAmsduValidation(&ad, hw[1]) == FALSE);
	CHECK(qmAmsduValidation(&ad, RX) == FALSE && ap_sta.afgIsAmsduInvalid[0] == FALSE);
	CHECK(ap_sta.au2AmsduInvalidSN[0] == 71);
	CHECK(qmAmsduValidation(&ad, next) == FALSE && ap_sta.au2AmsduInvalidSN[0] == 0xffff);
	/* and still guards the converted form: a first DA that is not ours drops
	 * the whole aggregate (hand-built, the handler itself refuses this MPDU)
	 */
	memcpy(RX->pvHeader, other, 6);
	CHECK(qmAmsduValidation(&ad, RX) == TRUE && ap_sta.afgIsAmsduInvalid[0] == TRUE);
	CHECK(qmAmsduValidation(&ad, next) == TRUE);
	CHECK(ap_sta.afgIsAmsduInvalid[0] == FALSE);
	/* a single converted MSDU is not an aggregate for the validation */
	release(next);
	nicRxReturnRFB(&ad, hw[0]);
	nicRxReturnRFB(&ad, hw[1]);
	{
		struct spec one = {own, pc, M[0], snap_msdu(M[0], 0x0800, P1 + 14, 100)};

		len = build(F, 0x4288, 72, 0x0080, own, bssid, &one, 1, 0);
		CHECK(!convert_ok(&RAW, F, len, 1, true));
		CHECK(qmAmsduValidation(&ad, RX) == FALSE);
	}
	puts("PASS: converted FIRST/LAST match the hardware-translated form field by field; real qmAmsduValidation accepts them and still drops a foreign first DA");
}

static uint32_t le32(const uint8_t *p)
{
	uint32_t v;

	memcpy(&v, p, 4);
	return v;
}

static unsigned lines_with(const char *needle, unsigned from)
{
	unsigned i, n = 0;

	CHECK(log_count - from <= LOG_KEEP);
	for (i = from; i < log_count; i++)
		if (strstr(log_line[i % LOG_KEEP], needle))
			n++;
	return n;
}

/* Counters over a whole epoch, the 0xa009 record and the log lines. */
static void test_accounting(void)
{
	struct spec one;
	struct desc d;
	struct SW_RFB *next;
	uint32_t len, i, sum, c[AWDL_AMSDU_C_NUM];
	unsigned before_records, log_from;
	const char *line;

	world_reset();
	epoch(-1);
	before_records = records_a009;
	log_from = log_count;
	epoch(1);
	CHECK(records_a009 == before_records + 1 && last_a009[0] == 1 && last_a009[1] == 0);
	CHECK(last_a009[2] == 1 && last_a009[3] == AWDL_AMSDU_C_NUM);
	for (i = 0; i < AWDL_AMSDU_C_NUM; i++)
		CHECK(!le32(last_a009 + 16 + 4 * i));
	CHECK(lines_with("AWDL amsdu begin v=1 epoch=", log_from) == 1);
	/* 70 good aggregates, each delivered through the indicate hook */
	for (i = 0; i < 70; i++) {
		len = golden(F, 100 + i, i);
		deliver(RX, &RAW, F, len);
		CHECK(!pre_seam(RX));
		next = seam(RX);
		CHECK(next);
		nicRxAwdlAmsduDst(RX, 0);
		CHECK(!RX->fgAwdlSub);
		nicRxAwdlAmsduDst(RX, 0);			/* counted once */
		nicRxAwdlAmsduDst(next, i % 7 == 0);		/* some dropped as duplicates */
		CHECK(!next->fgAwdlSub);
		release(next);
	}
	/* 5 parser rejects, 3 gate rejects, 4 sanity drops of each kind, 2 foreign */
	for (i = 0; i < 5; i++) {
		len = golden(F, 200 + i, i);
		memcpy(F + 26, other, 6);
		deliver(RX, &RAW, F, len);
		CHECK(!pre_seam(RX) && !seam(RX));
	}
	for (i = 0; i < 3; i++) {
		len = golden(F, 210 + i, i);
		d = RAW;
		d.sec = CIPHER_SUITE_TKIP;
		deliver(RX, &d, F, len);
		CHECK(!pre_seam(RX) && !seam(RX));
	}
	for (i = 0; i < 16; i++) {
		len = golden(F, 220 + i, i);
		d = RAW;
		if (i % 4 == 0)
			d.flags |= TF_FCS;
		else if (i % 4 == 1)
			d.flags |= TF_ICV;
		else if (i % 4 == 2)
			F[1] &= ~0x40;		/* Protected bit cleared: software mismatch */
		else
			d.flags |= TF_FCS | TF_ICV | TF_CIPHER_MS;
		deliver(RX, &d, F, len);
		CHECK(pre_seam(RX));
	}
	for (i = 0; i < 2; i++) {
		len = golden(F, 240 + i, i);
		memcpy(F + 4, other, 6);
		d = RAW;
		d.wlan = 255;
		deliver(RX, &d, F, len);
		pre_seam(RX);
		CHECK(!seam(RX));
	}
	/* a single MSDU and a non-SNAP one */
	one = (struct spec){own, pc, M[0], 60};
	memset(M[0], 0x45, 60);
	len = build(F, 0x4288, 250, 0x0080, own, bssid, &one, 1, 0);
	deliver(RX, &RAW, F, len);
	CHECK(!pre_seam(RX) && !seam(RX) && RX->fgAwdlSub);
	nicRxAwdlAmsduDst(RX, 0);
	for (i = 0; i < AWDL_AMSDU_C_NUM; i++)
		c[i] = (uint32_t)atomic_read(&awdlAmsdu[i]);
	CHECK(c[AWDL_AMSDU_C_SEEN] == 70 + 5 + 3 + 16 + 1);
	CHECK(c[AWDL_AMSDU_C_OK] == 71 && c[AWDL_AMSDU_C_MSDU_OUT] == 141);
	CHECK(c[AWDL_AMSDU_C_SNAP] == 140 && c[AWDL_AMSDU_C_NONSNAP] == 1 && c[AWDL_AMSDU_C_MAX_SUB] == 2);
	CHECK(c[AWDL_AMSDU_C_PARSE + AWDL_AMSDU_REJ_DA - 1] == 5 && c[AWDL_AMSDU_C_GATE_SEC] == 3);
	CHECK(c[AWDL_AMSDU_C_SANITY_FCS] == 8 && c[AWDL_AMSDU_C_SANITY_ICV] == 4);
	CHECK(c[AWDL_AMSDU_C_SANITY_CIPHER] == 4 && c[AWDL_AMSDU_C_SANITY_OTHER] == 0);
	CHECK(c[AWDL_AMSDU_C_DST_HOST] + c[AWDL_AMSDU_C_DST_NULL] == c[AWDL_AMSDU_C_MSDU_OUT]);
	CHECK(c[AWDL_AMSDU_C_DST_NULL] == 10);
	/* every candidate ends in exactly one outcome */
	sum = c[AWDL_AMSDU_C_OK] + c[AWDL_AMSDU_C_NORFB] + c[AWDL_AMSDU_C_MODE_OFF];
	for (i = AWDL_AMSDU_C_SANITY_CIPHER; i <= AWDL_AMSDU_C_SANITY_OTHER; i++)
		sum += c[i];
	for (i = AWDL_AMSDU_C_GATE_DESC; i < AWDL_AMSDU_C_NORFB; i++)
		sum += c[i];
#ifdef HAVE_PN
	sum += c[AWDL_AMSDU_C_GATE_PN];	/* patch 0030 outcome, appended behind the others */
#endif
	CHECK(sum == c[AWDL_AMSDU_C_SEEN]);
	/* numbered candidate lines: capped at 64, header fields only */
	CHECK(lines_with("AWDL amsdu v=1 epoch=", log_from) == AWDL_AMSDU_LOG_MAX);
	line = NULL;
	for (i = log_from; i < log_count; i++)
		if (strstr(log_line[i % LOG_KEEP], "AWDL amsdu v=1 ") &&
		    strstr(log_line[i % LOG_KEEP], " n=1 sn=100 "))
			line = log_line[i % LOG_KEEP];
	CHECK(line && strstr(line, "tid=0 res=29 rej=0 nsub=2 len=1152 hdrlen=26 prot=1 sec=4 reorder=1 dw2=0x60000000"));
	CHECK(AWDL_AMSDU_C_OK == 29);
	CHECK(lines_with("AWDL amsdu reject", log_from) == 0);	/* rejects came after the cap */
	CHECK(lines_with("AWDLUDP1", log_from) == 0);
	/* end record carries the same numbers; the next epoch starts from zero */
	nicRxAwdlDiagEnd(&ad);
	CHECK(records_a009 == before_records + 2 && last_a009[1] == 1 && last_a009[2] == 1);
	for (i = 0; i < AWDL_AMSDU_C_NUM; i++)
		CHECK(le32(last_a009 + 16 + 4 * i) == c[i]);
	CHECK(lines_with("AWDL amsdu end v=1 epoch=", log_from) == 1);
	nicRxAwdlRawAmsduSet(&ad, 0);
	epoch(0);
	CHECK(last_a009[1] == 0 && last_a009[2] == 0);
	for (i = 0; i < AWDL_AMSDU_C_NUM; i++)
		CHECK(!atomic_read(&awdlAmsdu[i]));
	/* reject dump: first four only, 16 bytes behind the header, no payload */
	epoch(1);
	log_from = log_count;
	for (i = 0; i < 9; i++) {
		len = golden(F, 300 + i, i);
		memcpy(F + 26, other, 6);
		deliver(RX, &RAW, F, len);
		CHECK(!pre_seam(RX) && !seam(RX));
	}
	CHECK(lines_with("AWDL amsdu reject", log_from) == 4);
	for (i = log_from; i < log_count; i++) {
		line = log_line[i % LOG_KEEP];
		if (!strstr(line, "AWDL amsdu reject"))
			continue;
#ifdef HAVE_PN
		/* patch 0031: the middle four bytes of DA and SA are masked */
		CHECK(strstr(line, "rej=11 at=26 sub=3a00000000060200000000550224aaaa"));
		CHECK(!strstr(line, "9ebebbd4") && !strstr(line, "11223344"));
#else
		CHECK(strstr(line, "rej=11 at=26 sub=3a9ebebbd4060211223344550224aaaa"));
#endif
		CHECK(strlen(strstr(line, "sub=")) == 4 + 32 + 1);
	}
#ifdef HAVE_PN
	/* a reject before the sub-frame checks (layout not verified, here address 2 is not the BSSID): the
	 * sub-frame header may be shifted, so no byte of the dump is printed */
	epoch(0);
	epoch(1);
	log_from = log_count;
	len = golden(F, 320, 0);
	memcpy(F + 10, other, 6);
	deliver(RX, &RAW, F, len);
	CHECK(!pre_seam(RX) && !seam(RX));
	line = NULL;
	for (i = log_from; i < log_count; i++)
		if (strstr(log_line[i % LOG_KEEP], "AWDL amsdu reject"))
			line = log_line[i % LOG_KEEP];
	CHECK(line && strstr(line, "rej=9 at=26 sub=00000000000000000000000000000000"));
	/* patch 0031: no complete DA or SA of the test frame appears in any captured log line */
	for (i = 0; i < log_count && i < LOG_KEEP; i++)
		CHECK(!strstr(log_line[i], "3a9ebebbd406") && !strstr(log_line[i], "021122334455") &&
		      !strstr(log_line[i], "3a:9e:be:bb:d4:06") && !strstr(log_line[i], "02:11:22:33:44:55"));
#endif
	puts("PASS: epoch accounting (seen == sum of outcomes), 0xa009 begin/end records, 64-line cap, bounded reject dump");
}

static void test_segnote(void)
{
	struct snap snap;
	uint32_t len = golden(F, 71, 17), which = 0;
	int by = 0;

	world_reset();
	epoch(-1);
	deliver(RX, &RAW, F, len);
	take(&snap, RX);
	nicRxAwdlSegNote(&ad, RX, 2352);
	CHECK(untouched(&snap, RX) && !moved(&snap, &which, &by));
	epoch(0);	/* counted in every epoch, with or without the handler */
	take(&snap, RX);
	nicRxAwdlSegNote(&ad, RX, 2352);
	CHECK(untouched(&snap, RX) && moved(&snap, &which, &by) == 1 && which == AWDL_AMSDU_C_SEG_FIRST_OWN);
	nicRxAwdlSegNote(&foreign, RX, 2352);
	nicRxAwdlSegNote(NULL, RX, 2352);
	nicRxAwdlSegNote(&ad, NULL, 2352);
	CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_SEG_FIRST_OWN]) == 1);
	memcpy(RX->pucRecvBuff + 134 + 4, other, 6);
	take(&snap, RX);
	nicRxAwdlSegNote(&ad, RX, 2352);
	CHECK(untouched(&snap, RX) && moved(&snap, &which, &by) == 1 && which == AWDL_AMSDU_C_SEG_FIRST_OTHER);
	/* valid length ends before the receiver address, or is no descriptor */
	take(&snap, RX);
	nicRxAwdlSegNote(&ad, RX, 134 + 9);
	CHECK(untouched(&snap, RX) && moved(&snap, &which, &by) == 1 && which == AWDL_AMSDU_C_SEG_FIRST_UNK);
	nicRxAwdlSegNote(&ad, RX, 134 + 10);
	CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_SEG_FIRST_OTHER]) == 2);
	nicRxAwdlSegNote(&ad, RX, TRXD_SIZE - 1);
	nicRxAwdlSegNote(&ad, RX, CFG_RX_MAX_PKT_SIZE + 1);
	CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_SEG_FIRST_UNK]) == 3);
	/* translated first segment: destination address at the frame start */
	deliver(RX, &TRANSLATED, P1, PKT_LEN);
	take(&snap, RX);
	nicRxAwdlSegNote(&ad, RX, 2352);
	CHECK(untouched(&snap, RX) && atomic_read(&awdlAmsdu[AWDL_AMSDU_C_SEG_FIRST_OWN]) == 2);
	puts("PASS: segment note classifies own/other/unreadable first segments without writing the RFB");
}

/* Offline replay of the E1 census lines through the real handler and a model
 * duplicate filter (first copy of an (SN, sub-frame) wins, as reordering does).
 */
static void test_replay(const char *path)
{
	static uint8_t seen[4096][2], single[4096];
	FILE *in = fopen(path, "r");
	unsigned sn, tid, hdrtran, length, wlan, lines = 0;
	unsigned unique = 0, dup = 0, singles = 0, single_dup = 0, foreign_raw = 0;
	struct SW_RFB *next;
	struct desc d;
	struct snap snap;
	uint32_t len;

	CHECK(in);
	world_reset();
	epoch(1);
	while (fscanf(in, "%u %u %u %u %u", &sn, &tid, &hdrtran, &length, &wlan) == 5) {
		lines++;
		CHECK(sn < 4096 && tid < 8);
		if (hdrtran) {
			CHECK(length == PKT_LEN && wlan == 6);
			make_packet(P1, sn);
			d = TRANSLATED;
			d.tid = (uint8_t)tid;
			deliver(RX, &d, P1, PKT_LEN);
			put_g4(RX, 0x4288, bssid, (uint16_t)sn, 0);
			CHECK(!pre_seam(RX));
			take(&snap, RX);
			expect_untouched(&snap, seam(RX), -1);
			if (single[sn]++)
				single_dup++;
			else
				singles++;
		} else if (wlan == 6) {
			CHECK(length == 1152);
			len = golden(F, (uint16_t)sn, sn * 2);
			d = RAW;
			d.tid = (uint8_t)tid;
			deliver(RX, &d, F, len);
			CHECK(!pre_seam(RX) && RX->u2RxByteCount == 1286 && RX->u2PacketLen == 1152);
			next = seam(RX);
			CHECK(next && RX->u2SSN == sn && next->u2SSN == sn);
			CHECK(RX->ucPayloadFormat == 3 && next->ucPayloadFormat == 1);
			if (seen[sn][0]++) dup++; else unique++;
			if (seen[sn][1]++) dup++; else unique++;
			release(next);
		} else {
			/* another station's frame the monitor shows us */
			static uint8_t f[1310];

			CHECK(length <= sizeof(f) && wlan == 255);
			memset(f, 0x5a, sizeof(f));
			f[0] = 0x88; f[1] = 0x42;
			memcpy(f + 4, other, 6);
			memcpy(f + 10, bssid, 6);
			f[22] = (sn << 4) & 0xff; f[23] = sn >> 4;
			f[24] = 0x80; f[25] = 0;
			d = RAW;
			d.wlan = 255;
			deliver(RX, &d, f, length);
			pre_seam(RX);
			take(&snap, RX);
			expect_untouched(&snap, seam(RX), -1);
			foreign_raw++;
		}
	}
	fclose(in);
	CHECK(lines > 0);
	printf("replay: %u lines, %u unique MSDUs from aggregates, %u duplicate sub-frames, "
		"%u unique singles (%u duplicate), %u foreign raw frames untouched\n",
		lines, unique, dup, singles, single_dup, foreign_raw);
	CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_SEEN]) == atomic_read(&awdlAmsdu[AWDL_AMSDU_C_OK]));
	CHECK((unsigned)atomic_read(&awdlAmsdu[AWDL_AMSDU_C_MSDU_OUT]) == unique + dup);
	if (lines == 44) {	/* the E1 run of 17 November 2026 */
		CHECK(atomic_read(&awdlAmsdu[AWDL_AMSDU_C_OK]) == 33);
		CHECK(unique == 46 && dup == 20 && singles == 4 && unique + singles == 50);
		puts("PASS: E1 replay: 33 copies of 23 aggregates give 46 MSDUs, plus 4 singles = 50; 20 duplicate sub-frames");
	} else {
		puts("PASS: replay of the given census lines (no fixed expectation)");
	}
}

static uint64_t rng = 0x2545f4914f6cdd1dULL;
static uint32_t rnd(void)
{
	rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
	return (uint32_t)(rng >> 16);
}

/* Random frames and descriptors through the whole handler. Either nothing is
 * written, or every produced sub-frame satisfies the view invariants.
 */
static void test_fuzz(uint32_t rounds)
{
	static uint8_t base[3][2400], f[2400];
	static struct spec s[70];
	uint32_t blen[3], n, i, j, ok = 0;
	uint8_t ip[128];
	struct snap snap;
	struct SW_RFB *next, *r;
	struct desc d;

	for (i = 0; i < sizeof(ip); i++)
		ip[i] = (uint8_t)(i * 13);
	blen[0] = golden(base[0], 71, 17);
	for (i = 0; i < 5; i++)
		s[i] = (struct spec){own, pc, M[2], (i & 1) ? 33 + i : snap_msdu(M[2], 0x0800, ip, 50)};
	blen[1] = build(base[1], 0x4288, 9, 0x0080, own, bssid, s, 5, 0);
	for (i = 0; i < 64; i++)
		s[i] = (struct spec){own, pc, ip, 9 + (i & 3)};
	blen[2] = build(base[2], 0x4288, 9, 0x0080, own, bssid, s, 64, 0);
	world_reset();
	epoch(1);
	for (n = 0; n < rounds; n++) {
		uint32_t b = rnd() % 3, len = blen[b], kind = rnd() % 8, count = 0;
		uint32_t g4;

		memcpy(f, base[b], len);
		d = RAW;
		switch (kind) {
		case 0: break;
		case 1:
			for (j = 1 + rnd() % 3; j; j--)
				f[rnd() % len] ^= (uint8_t)(1u << (rnd() & 7));
			break;
		case 2: f[26 + 12 + (rnd() & 1)] = (uint8_t)rnd(); break;
		case 3: len = rnd() % (len + 1); break;
		case 4: len += rnd() % 16; break;
		case 5: d.hdr_off = rnd() & 7; break;
		case 6:
			d.tid = rnd() & 15;
			d.hdr_len = 24 + (rnd() & 7);
			d.sec = rnd() & 15;
			break;
		default:
			f[rnd() % 26] = (uint8_t)rnd();
		}
		if (!(rnd() & 31))
			d.flags = (uint8_t)rnd() & ~TF_HDRTRAN;
		if (len < 2)
			len = 2;
		if (status_len(d.groups) + d.hdr_off + len > CFG_RX_MAX_PKT_SIZE)
			len = CFG_RX_MAX_PKT_SIZE - status_len(d.groups) - d.hdr_off;
		deliver(RX, &d, f, len);
		if (pre_seam(RX))
			continue;
		take(&snap, RX);
		next = seam(RX);
		if (!RX->fgAwdlSub) {
			CHECK(!next && untouched(&snap, RX));
			CHECK(ad.rRxCtrl.rFreeSwRfbList.u4NumElem == snap.free_count);
			continue;
		}
		ok++;
		g4 = awdl_amsdu_g4_off(status_len(d.groups) + d.hdr_off);
		for (r = RX; r; r = r == RX ? next : QM_RX_GET_NEXT_SW_RFB(r), count++) {
			uint32_t off = (uint32_t)((uint8_t *)r->pvHeader - r->pucRecvBuff);

			CHECK(off == g4 + 18 && off % 4 == 2 && r->fgHdrTran && r->fgAwdlSub);
			CHECK(off + r->u2PacketLen == r->u2RxByteCount && r->u2RxByteCount <= CFG_RX_MAX_PKT_SIZE);
			CHECK(r->u2PacketLen >= 14 && (uint8_t *)r->prRxStatusGroup4 == r->pucRecvBuff + g4);
			CHECK(r->u2SSN == snap.rfb.u2SSN && r->ucTid == snap.rfb.ucTid && r->prStaRec == &ap_sta);
			/* own station only: RA, TA and first DA were checked */
			CHECK(!memcmp(snap.buf + status_len(d.groups) + d.hdr_off + 4, own, 6));
			CHECK(!memcmp(r->prRxStatusGroup4->aucTA, bssid, 6));
			CHECK(r != RX || !memcmp(r->pvHeader, own, 6));
		}
		CHECK(count >= 1 && count <= 64);
		CHECK(snap.free_count - ad.rRxCtrl.rFreeSwRfbList.u4NumElem == count - 1);
		CHECK(RX->ucPayloadFormat == awdl_amsdu_pf(0, count));
		pool_whole(next);
		release(next);
	}
	CHECK(ok > rounds / 20);
	printf("PASS: %u random frames/descriptors through the handler: %u converted with valid views, the rest bit-identical\n",
		rounds, ok);
}

#if defined(HAVE_PN) || defined(HAVE_PN30)
/* ============================ patch 0030: PN replay check ============================ */

/* The real nicRxIndicatePackets, with its collaborators recorded. */
#define CFG_SUPPORT_ICS 1
#define CFG_SUPPORT_WIFI_SYSDVT 0
#define CFG_SUPPORT_CONNAC2X 0
static struct SW_RFB *delivered[256], *forwarded[16], *broadcast[16];
static unsigned n_delivered, n_forwarded, n_broadcast, rxv_calls, without_reorder;
static void nicRxProcessRxv(struct ADAPTER *a, struct SW_RFB *r) { (void)a; (void)r; rxv_calls++; }
static uint32_t nicRxProcessPacketToHost(struct ADAPTER *a, struct SW_RFB *r)
{
	(void)a;
	CHECK(n_delivered < 256);
	delivered[n_delivered++] = r;
	return WLAN_STATUS_INVALID_PACKET;	/* not SUCCESS: no "without reorder" step */
}
static void nicRxProcessPktWithoutReorder(struct ADAPTER *a, struct SW_RFB *r) { (void)a; (void)r; without_reorder++; }
static void nicRxProcessForwardPkt(struct ADAPTER *a, struct SW_RFB *r) { (void)a; forwarded[n_forwarded++] = r; }
static void nicRxProcessGOBroadcastPkt(struct ADAPTER *a, struct SW_RFB *r) { (void)a; broadcast[n_broadcast++] = r; }
#include "indicate.h"
#include "napi.h"
#undef CFG_SUPPORT_ICS
#undef CFG_SUPPORT_WIFI_SYSDVT
#undef CFG_SUPPORT_CONNAC2X

#define PNC(i) ((unsigned)atomic_read(&awdlAmsdu[AWDL_AMSDU_C_##i]))

static uint8_t PF[4096];
static void unfree(struct SW_RFB *rfb);

/* An MPDU with n small sub-frames, to us, tid 0. */
static uint32_t mpdu_frame(uint8_t *out, uint16_t sn, uint32_t n)
{
	static struct spec sp[8];
	static uint8_t ip[8][64];
	uint32_t i;

	CHECK(n >= 1 && n <= 8);
	for (i = 0; i < n; i++) {
		memset(ip[i], 0x45, sizeof(ip[i]));
		ip[i][0] = 0x45;
		sp[i] = (struct spec){own, pc, M[i & 3], snap_msdu(M[i & 3], 0x0800, ip[i], 40)};
		/* the SN is also stamped into the payload so deliveries can be told apart */
		M[i & 3][8 + 2] = (uint8_t)sn;
		M[i & 3][8 + 3] = (uint8_t)(sn >> 8);
		M[i & 3][8 + 4] = (uint8_t)i;
	}
	return build(out, 0x4288, sn, 0x0080, own, bssid, sp, n, 0);
}

/* Convert one MPDU (sn, pn, n sub-frames) and return the linked release list. */
static struct SW_RFB *converted(uint16_t sn, uint64_t pn, uint32_t n, uint8_t tid)
{
	struct desc d = RAW;
	struct SW_RFB *next;
	uint32_t len = mpdu_frame(PF, sn, n);

	d.pn = pn;
	d.tid = tid;
	/* the frame's QoS TID must match: rebuild with it */
	PF[24] = (uint8_t)(0x80 | tid);
	deliver(RX, &d, PF, len);
	CHECK(!pre_seam(RX));
	next = seam(RX);
	CHECK(RX->fgAwdlSub && RX->u8AwdlPn == pn && (n > 1) == !!next);
	QM_RX_SET_NEXT_SW_RFB(RX, next);
	return RX;
}

static unsigned list_len(struct SW_RFB *l)
{
	unsigned n = 0;

	for (; l; l = QM_RX_GET_NEXT_SW_RFB(l))
		n++;
	return n;
}

static void indicate_list(struct SW_RFB *head)
{
	struct SW_RFB *r;

	for (r = head; r; r = QM_RX_GET_NEXT_SW_RFB(r))
		r->eDst = RX_PKT_DESTINATION_HOST;
	n_delivered = n_forwarded = n_broadcast = rxv_calls = without_reorder = 0;
	nicRxIndicatePackets(&ad, head);
}

/* Return what the host stage kept, so the pool is whole again. */
static void drain_delivered(void)
{
	unsigned i;

	for (i = 0; i < n_delivered; i++) {
		QM_RX_SET_NEXT_SW_RFB(delivered[i], NULL);
		nicRxReturnRFB(&ad, delivered[i]);
	}
	n_delivered = 0;
	unfree(RX);
}

/* RX is the RFB the "hardware" delivered: it is never part of the free list. */
static void unfree(struct SW_RFB *rfb)
{
	struct QUE keep;
	struct SW_RFB *e;

	QUEUE_INITIALIZE(&keep);
	for (;;) {
		QUEUE_REMOVE_HEAD(&ad.rRxCtrl.rFreeSwRfbList, e, struct SW_RFB *);
		if (!e)
			break;
		if (e != rfb)
			QUEUE_INSERT_TAIL(&keep, &e->rQueEntry);
	}
	for (;;) {
		QUEUE_REMOVE_HEAD(&keep, e, struct SW_RFB *);
		if (!e)
			break;
		QUEUE_INSERT_TAIL(&ad.rRxCtrl.rFreeSwRfbList, &e->rQueEntry);
	}
}

static void pn_world(int mode)
{
	world_reset();
	pn_lock_addr = &awdl_pn_lock;
	jiffies += 1000;	/* the clock only moves forward: an earlier rekey hold is over */
	epoch(mode);
}

/* A "hardware" RFB other than RX: taken from the free list and zeroed like a received one. */
static struct SW_RFB *hw_rfb(void)
{
	struct QUE q;
	struct SW_RFB *h;

	QUEUE_INITIALIZE(&q);
	nicRxDequeueFreeQue(&ad, 1, &q, 0, NULL);
	QUEUE_REMOVE_HEAD(&q, h, struct SW_RFB *);
	CHECK(h && !nicRxSetupRFB(&ad, h));
	return h;
}

/* A translated own-station single with group-1 PN pn, received (tagged) now. */
static struct SW_RFB *translated(uint16_t sn, uint64_t pn, uint8_t tid)
{
	struct SW_RFB *t = hw_rfb();
	struct desc d = TRANSLATED;

	make_packet(P1, sn);
	d.tid = tid;
	d.pn = pn;
	deliver(t, &d, P1, PKT_LEN);
	put_g4(t, 0x4288, bssid, sn, 0);
	CHECK(!pre_seam(t));
	CHECK(!t->fgAwdlSub && t->fgHdrTran);
	t->eDst = RX_PKT_DESTINATION_HOST;
	QM_RX_SET_NEXT_SW_RFB(t, NULL);
	return t;
}


static void dump_rfb(FILE *f, const char *tag, const struct SW_RFB *r);

/* A replay-free in-order enforce stream, translated singles and converted aggregates
 * interleaved, PNs rising: through the real nicRxIndicatePackets. The transcript of
 * what reaches the host (every field, every byte, destination) and the number of PN
 * drops must be identical between patch 0030 and 0031 (run-amsdu-split-tests.py). */
static void stream_dump(FILE *f)
{
	uint64_t pn = 1000;
	uint32_t i, k, nd;
	unsigned drops;
	char name[32];

	pn_world(1);
	for (i = 0; i < 300; i++) {
		uint32_t pick = (i * 7 + i / 3) % 5;
		struct SW_RFB *head;

		pn += 1 + (i % 4 == 0 ? 3 : 0);
		if (pick < 2)
			head = translated((uint16_t)(i & 0xfff), pn, 0);
		else
			head = converted((uint16_t)(i & 0xfff), pn, 1 + i % 3, 0);
		indicate_list(head);
		nd = n_delivered;
		for (k = 0; k < nd; k++) {
			snprintf(name, sizeof(name), "stream%u.%u dst=%d", i, k, delivered[k]->eDst);
			dump_rfb(f, name, delivered[k]);
		}
		drain_delivered();
	}
	drops = PNC(PN_DROP_OLD) + PNC(PN_DROP_CONT) + PNC(PN_DROP_HOLD) + PNC(PN_DROP_ID);
	fprintf(f, "stream drops=%u\n", drops);
	CHECK(drops == 0);
	unfree(RX);
}

#ifdef HAVE_PN

/* A hand-made marked sub-frame as the RX path leaves it: tagged now (nicRxAwdlPnTag
 * is the driver's own), destination HOST, converted in the current mode. */
static struct SW_RFB mark(uint64_t pn, uint16_t sn, uint8_t tid, uint8_t pf)
{
	struct SW_RFB r;

	memset(&r, 0, sizeof(r));
	r.fgAwdlSub = TRUE;
	r.u8AwdlPn = pn;
	r.u2SSN = sn;
	r.ucTid = tid;
	r.ucPayloadFormat = pf;
	r.ucWlanIdx = 6;
	r.ucStaRecIdx = 6;
	r.eDst = RX_PKT_DESTINATION_HOST;
	r.u4AwdlPnGen = nicRxAwdlPnTag(&ad);
	r.ucAwdlPnMode = READ_ONCE(awdl_amsdu_mode);
	return r;
}

#define VERDICT(r) nicRxAwdlPnDrop(&ad, &(r), NULL)

/* Convert one MPDU into any hardware RFB; the release list is linked from it. */
static struct SW_RFB *converted_into(struct SW_RFB *hw, uint16_t sn, uint64_t pn, uint32_t n, uint8_t tid)
{
	struct desc d = RAW;
	struct SW_RFB *next;
	uint32_t len = mpdu_frame(PF, sn, n);

	d.pn = pn;
	d.tid = tid;
	PF[24] = (uint8_t)(0x80 | tid);
	deliver(hw, &d, PF, len);
	CHECK(!pre_seam(hw));
	next = seam(hw);
	CHECK(hw->fgAwdlSub && hw->u8AwdlPn == pn && (n > 1) == !!next);
	QM_RX_SET_NEXT_SW_RFB(hw, next);
	return hw;
}

static unsigned drops_total(void)
{
	return PNC(PN_DROP_OLD) + PNC(PN_DROP_CONT) + PNC(PN_DROP_HOLD) + PNC(PN_DROP_ID) + PNC(PN_DROP_GEN);
}

static const char *last_rel_line(unsigned from)
{
	int j;

	for (j = (int)log_count - 1; j >= (int)from; j--)
		if (strstr(log_line[j % LOG_KEEP], "AWDL pn rel v=2"))
			return log_line[j % LOG_KEEP];
	return NULL;
}

/* The function a return address lies in (needs -rdynamic and an exported function). */
static const char *site_name(uintptr_t a)
{
	Dl_info info;

	return dladdr((void *)a, &info) && info.dli_sname ? info.dli_sname : "";
}

static uintptr_t line_site(const char *l)
{
	const char *p = strstr(l, "site=");

	CHECK(p);
	return (uintptr_t)strtoull(p + 5, NULL, 16);
}

/* (A4) the release hook: translated frames are fed and never touched, a replay is dropped */
static void test_release_hook(void)
{
	struct SW_RFB *t1, *t2, *list, *tail;
	struct SW_RFB t_before[2];
	unsigned before_lock;

	pn_world(1);
	/* list: T1 (pn 90), FIRST(pn 100), LAST, T2 (pn 110) */
	t1 = translated(40, 90, 0);
	t2 = translated(41, 110, 0);
	list = converted(10, 100, 2, 0);
	CHECK(list_len(list) == 2);
	tail = QM_RX_GET_NEXT_SW_RFB(list);
	QM_RX_SET_NEXT_SW_RFB(tail, t2);
	QM_RX_SET_NEXT_SW_RFB(t1, list);
	QM_RX_SET_NEXT_SW_RFB(t2, NULL);
	memcpy(&t_before[0], t1, sizeof(*t1));
	memcpy(&t_before[1], t2, sizeof(*t2));
	before_lock = pn_lock_count;
	indicate_list(t1);
	CHECK(n_delivered == 4 && n_forwarded == 0 && n_broadcast == 0);
	CHECK(delivered[0] == t1 && delivered[1] == RX && delivered[2] == tail && delivered[3] == t2);
	CHECK(pn_lock_count - before_lock == 4);	/* two checks and two feeds, nothing else */
	/* T1 seeds the empty TID, so the converted MPDU is NEW, not SEED; T2 raises the floor */
	CHECK(PNC(PN_FEED_SEED) == 1 && PNC(PN_FEED_RAISED) == 1 && PNC(PN_FEED_NOT_ABOVE) == 0);
	CHECK(PNC(PN_SEED) == 0 && PNC(PN_NEW) == 1 && PNC(PN_CONT) == 1 && drops_total() == 0);
	CHECK(PNC(DST_HOST) == 2 && PNC(DST_NULL) == 0 && !RX->fgAwdlSub && !tail->fgAwdlSub);
	CHECK(awdl_pn.tid[0].pn == 110);
	/* translated frames: bit-identical (a feed reads, never writes) */
	CHECK(!memcmp(t1, &t_before[0], sizeof(*t1)) && !memcmp(t2, &t_before[1], sizeof(*t2)));
	CHECK(rxv_calls == 4);
	drain_delivered();
	/* a replay of that MPDU (same PN, forged SN) reaches HOST and is dropped on the NULL path */
	list = converted(11, 100, 2, 0);
	tail = QM_RX_GET_NEXT_SW_RFB(list);
	{
		uint64_t null_cnt = ad.rRxCtrl.cnt[RX_DST_NULL_DROP_COUNT], total = ad.rRxCtrl.cnt[RX_DROP_TOTAL_COUNT];
		unsigned ret = returned, free_before = ad.rRxCtrl.rFreeSwRfbList.u4NumElem;

		indicate_list(list);
		CHECK(n_delivered == 0 && rxv_calls == 0);	/* never reached the host or the RXV code */
		CHECK(PNC(PN_DROP_OLD) == 1 && PNC(PN_DROP_CONT) == 1 && PNC(DST_NULL) == 2);
		CHECK(PNC(DST_HOST) == 2);
		CHECK(ad.rRxCtrl.cnt[RX_DST_NULL_DROP_COUNT] == null_cnt + 2);
		CHECK(ad.rRxCtrl.cnt[RX_DROP_TOTAL_COUNT] == total + 2);
		CHECK(returned == ret + 2 && ad.rRxCtrl.rFreeSwRfbList.u4NumElem == free_before + 2);
		CHECK(!RX->fgAwdlSub && !tail->fgAwdlSub);
		unfree(RX);
	}
	/* a destination that is not HOST is counted only: the table never sees it, the frame is never revived */
	list = converted(12, 90, 1, 0);
	before_lock = pn_lock_count;
	list->eDst = RX_PKT_DESTINATION_NULL;
	n_delivered = 0;
	nicRxIndicatePackets(&ad, list);
	CHECK(pn_lock_count == before_lock && PNC(PN_DROP_OLD) == 1 && PNC(PN_SHADOW) == 1);
	CHECK(PNC(DST_NULL) == 3 && n_delivered == 0 && list->eDst == RX_PKT_DESTINATION_NULL);
	unfree(RX);
	/* a translated frame that is not bound for the host (a duplicate the reorder buffer dropped)
	 * is not fed: its PN must not raise the floor */
	{
		struct SW_RFB *dup = translated(42, 5000, 0);
		unsigned fb = PNC(PN_FEED_SEED) + PNC(PN_FEED_RAISED) + PNC(PN_FEED_NOT_ABOVE);

		dup->eDst = RX_PKT_DESTINATION_NULL;
		n_delivered = 0;
		nicRxIndicatePackets(&ad, dup);
		CHECK(n_delivered == 0 && awdl_pn.tid[0].pn == 110);
		CHECK(PNC(PN_FEED_SEED) + PNC(PN_FEED_RAISED) + PNC(PN_FEED_NOT_ABOVE) == fb);
	}
	/* observe mode: the verdict is counted, the frame is delivered */
	epoch(2);
	list = converted(20, 500, 2, 0);
	indicate_list(list);
	CHECK(n_delivered == 2 && PNC(PN_SEED) == 1 && PNC(PN_CONT) == 1);
	drain_delivered();
	list = converted(21, 500, 2, 0);
	indicate_list(list);
	CHECK(n_delivered == 2 && PNC(PN_DROP_OLD) == 1 && PNC(PN_DROP_CONT) == 1 && PNC(PN_WOULD) == 2);
	CHECK(PNC(DST_HOST) == 4 && PNC(DST_NULL) == 0);
	drain_delivered();
	unfree(RX);
	/* open BSS: converted with PN 0, only the generation rule applies */
	epoch(1);
	bss0.protected_bss = false;
	ap_sta.fgTransmitKeyExist = FALSE;
	{
		struct desc d = RAW;
		uint32_t len = mpdu_frame(PF, 30, 2);

		d.sec = CIPHER_SUITE_NONE;
		PF[1] = 0x02;	/* FromDS, Protected clear */
		deliver(RX, &d, PF, len);
		CHECK(!pre_seam(RX));
		list = seam(RX);
		CHECK(list && RX->fgAwdlSub && RX->u8AwdlPn == 0 && list->u8AwdlPn == 0);
		CHECK(RX->u4AwdlPnGen >= AWDL_PN_GEN_FIRST && list->u4AwdlPnGen == RX->u4AwdlPnGen);
		QM_RX_SET_NEXT_SW_RFB(RX, list);
		indicate_list(RX);
		CHECK(n_delivered == 2 && PNC(PN_SEED) == 0 && PNC(PN_NEW) == 0 && drops_total() == 0);
		drain_delivered();
	}
	pool_whole(NULL);
	puts("PASS: release hook: translated frames fed and bit-identical, replays dropped on the NULL path (counted, RFB returned), non-HOST frames shadow-fed, observe delivers, open BSS only generation-checked");
}

/* (A5) reset rules */
static void test_resets(void)
{
	struct SW_RFB a, b, c;
	unsigned long hold = msecs_to_jiffies(AWDL_PN_REKEY_HOLD_MS);

	/* role first start clears the table and bumps the generation; a renewal (no Set call) keeps it */
	pn_world(1);
	a = mark(100, 1, 0, AWDL_PN_PF_MSDU);
	CHECK(!VERDICT(a) && PNC(PN_SEED) == 1);
	b = mark(50, 2, 0, AWDL_PN_PF_MSDU);
	CHECK(VERDICT(b) && PNC(PN_DROP_OLD) == 1);			/* renewal: state kept */
	nicRxAwdlRawAmsduSet(&ad, 1);					/* a new first start */
	CHECK(VERDICT(b) && PNC(PN_DROP_GEN) == 1);			/* tagged before the start */
	b = mark(50, 2, 0, AWDL_PN_PF_MSDU);
	CHECK(!VERDICT(b) && PNC(PN_SEED) == 2);			/* cleared: seeds */
	/* a stop: frames marked before or after it are dropped by the generation rule */
	b = mark(60, 3, 0, AWDL_PN_PF_MSDU);
	nicRxAwdlRawAmsduSet(&ad, 0);
	CHECK(nicRxAwdlPnTag(&ad) == AWDL_PN_TAG_NONE && !awdl_pn_armed);	/* disarmed under the lock */
	a = mark(10, 3, 0, AWDL_PN_PF_MSDU);
	CHECK(a.u4AwdlPnGen == AWDL_PN_TAG_NONE && VERDICT(a) && VERDICT(b) && PNC(PN_DROP_GEN) == 3);
	CHECK(PNC(PN_SEED) == 2 && PNC(PN_NEW) == 0);
	nicRxAwdlRawAmsduSet(&ad, 2);
	CHECK(awdl_pn_armed);
	a = mark(60, 3, 0, AWDL_PN_PF_MSDU);
	CHECK(!VERDICT(a) && PNC(PN_SEED) == 3 && awdl_amsdu_mode == 2 && a.ucAwdlPnMode == 2);
	/* the frame's own mode decides, not the global one at release time */
	b = mark(5, 4, 0, AWDL_PN_PF_MSDU);			/* converted in observe mode (2) */
	WRITE_ONCE(awdl_amsdu_mode, 1);
	CHECK(!VERDICT(b) && PNC(PN_WOULD) == 1);			/* observe: counted, delivered */
	c = mark(4, 5, 0, AWDL_PN_PF_MSDU);			/* converted in enforce mode (1) */
	WRITE_ONCE(awdl_amsdu_mode, 2);
	CHECK(VERDICT(c) && PNC(PN_WOULD) == 1);			/* enforce: dropped, whatever the global says */
	WRITE_ONCE(awdl_amsdu_mode, 2);
	/* a foreign adapter is never tagged; a PN 0 frame of the current generation has no decision */
	{
		unsigned before = pn_lock_count, sum_before = 0, i, sum_after = 0;

		CHECK(nicRxAwdlPnTag(&foreign) == AWDL_PN_TAG_NONE && pn_lock_count == before);
		for (i = 0; i < AWDL_AMSDU_C_NUM; i++)
			sum_before += (unsigned)atomic_read(&awdlAmsdu[i]);
		b = mark(0, 1, 0, 0);
		CHECK(!VERDICT(b));
		for (i = 0; i < AWDL_AMSDU_C_NUM; i++)
			sum_after += (unsigned)atomic_read(&awdlAmsdu[i]);
		CHECK(sum_before == sum_after);
	}
	/* rekey: generation bump, zero floors; the hold tags frames received in it; the tag is
	 * fixed at receive, so the end of the hold does not revive them */
	pn_world(1);
	a = mark(1000, 1, 0, AWDL_PN_PF_MSDU);
	b = mark(2000, 1, 3, AWDL_PN_PF_MSDU);
	CHECK(!VERDICT(a) && !VERDICT(b) && PNC(PN_SEED) == 2);
	c = mark(3000, 1, 5, AWDL_PN_PF_MSDU);			/* received before the key install */
	nicRxAwdlPnRekey(&ad);
	CHECK(PNC(PN_REKEY) == 1 && PNC(PN_RESET) == 1);
	CHECK(awdl_pn.tid[0].valid && awdl_pn.tid[0].pn == 0 && awdl_pn.tid[3].valid && !awdl_pn.ident_valid);
	CHECK(VERDICT(c) && PNC(PN_DROP_GEN) == 1);			/* old generation, however late */
	a = mark(5, 2, 0, AWDL_PN_PF_MSDU);				/* received inside the hold */
	CHECK(a.u4AwdlPnGen == AWDL_PN_TAG_HOLD);
	CHECK(VERDICT(a) && PNC(PN_DROP_HOLD) == 1);
	jiffies += hold - 1;
	b = mark(5, 2, 0, AWDL_PN_PF_MSDU);
	CHECK(b.u4AwdlPnGen == AWDL_PN_TAG_HOLD && VERDICT(b) && PNC(PN_DROP_HOLD) == 2);
	jiffies += 1;			/* exactly at the end of the hold */
	CHECK(VERDICT(a) && PNC(PN_DROP_HOLD) == 3);			/* still the frame's own tag */
	b = mark(1, 3, 0, AWDL_PN_PF_MSDU);				/* the new key's first PN */
	CHECK(b.u4AwdlPnGen == awdl_pn.gen && !VERDICT(b) && PNC(PN_NEW) == 1 && PNC(PN_SEED) == 2);
	c = mark(2, 4, 0, AWDL_PN_PF_MSDU);
	CHECK(!VERDICT(c) && PNC(PN_NEW) == 2 && VERDICT(b) && PNC(PN_DROP_OLD) == 1);
	/* two key installs: both the OID hook and the event hook may fire for one key */
	nicRxAwdlPnRekey(&ad);
	nicRxAwdlPnRekey(&ad);
	CHECK(PNC(PN_REKEY) == 3 && PNC(PN_RESET) == 3);
	jiffies += hold;
	a = mark(7, 4, 0, AWDL_PN_PF_MSDU);
	CHECK(a.u4AwdlPnGen == awdl_pn.gen && !VERDICT(a));
	/* another adapter's key install still bumps the (global) generation, uncounted */
	{
		unsigned rk = PNC(PN_REKEY);

		nicRxAwdlPnRekey(&foreign);
		CHECK(PNC(PN_REKEY) == rk);
		CHECK(VERDICT(a) && PNC(PN_DROP_GEN) == 2);
	}
	/* WLAN index / station change: the frame is dropped, the table is NOT touched (a mismatching frame
	 * must never reset it; a real identity change comes with a key install, whose hook resets) */
	pn_world(1);
	a = mark(100, 1, 0, AWDL_PN_PF_MSDU);
	CHECK(!VERDICT(a));
	{
		uint32_t gen_before = awdl_pn.gen;

		b = mark(101, 2, 0, AWDL_PN_PF_MSDU);
		b.ucWlanIdx = 7;
		CHECK(VERDICT(b) && PNC(PN_DROP_ID) == 1 && PNC(PN_RESET) == 0);
		c = mark(102, 3, 0, AWDL_PN_PF_MSDU);
		c.ucWlanIdx = 6;
		c.ucStaRecIdx = 8;
		CHECK(VERDICT(c) && PNC(PN_DROP_ID) == 2 && PNC(PN_RESET) == 0);
		CHECK(awdl_pn.gen == gen_before && awdl_pn.wlan == 6 && awdl_pn.sta == 6 && awdl_pn.tid[0].pn == 100);
		/* no reset: an old replay is still dropped, the old identity's next frame is still accepted */
		a = mark(100, 1, 0, AWDL_PN_PF_MSDU);
		CHECK(VERDICT(a) && PNC(PN_DROP_OLD) == 1 && PNC(PN_DROP_GEN) == 0);
		a = mark(101, 2, 0, AWDL_PN_PF_MSDU);
		CHECK(!VERDICT(a) && PNC(PN_NEW) == 1);
	}
	/* observe mode counts the same verdicts, never drops */
	pn_world(2);
	a = mark(100, 1, 0, AWDL_PN_PF_FIRST);
	CHECK(!VERDICT(a));
	b = mark(100, 1, 0, AWDL_PN_PF_FIRST);
	CHECK(!VERDICT(b) && PNC(PN_DROP_OLD) == 1 && PNC(PN_WOULD) == 1);
	b.ucPayloadFormat = AWDL_PN_PF_LAST;
	CHECK(!VERDICT(b) && PNC(PN_DROP_CONT) == 0 && PNC(PN_WOULD) == 1);	/* open MPDU: continues */
	nicRxAwdlPnRekey(&ad);
	CHECK(!VERDICT(a) && PNC(PN_DROP_GEN) == 1 && PNC(PN_WOULD) == 2);
	/* a TID the table does not have: dropped, never an out-of-range access */
	pn_world(1);
	a = mark(5, 1, 9, AWDL_PN_PF_MSDU);
	CHECK(VERDICT(a) && PNC(PN_DROP_CONT) == 1);
	a.ucTid = 255;
	CHECK(VERDICT(a));
	puts("PASS: reset rules: start bumps and clears, renewal keeps; stop and rekey bump (old tags drop, hold tags drop, no seeding); identity change; observe counts without dropping");
}

/* Log lines of the PN check are capped; every line carries its own n. */
static void test_pn_lines(void)
{
	unsigned from, i, lines;
	struct SW_RFB a, *t;
	const char *l;

	pn_world(1);
	from = log_count;
	for (i = 0; i < 200; i++) {
		a = mark(100 + i, (uint16_t)i, i & 7, AWDL_PN_PF_MSDU);
		CHECK(!VERDICT(a));
	}
	lines = lines_with("AWDL pn rel v=2 epoch=", from);
	CHECK(lines == 64);
	l = last_rel_line(from);
	CHECK(l && strstr(l, "n=64 tid=7 sn=63 ") && strstr(l, "verdict=1 dst=0 tag=") && strstr(l, " gen=") &&
	      strstr(l, " site=") && strstr(l, " cpu=0"));
	/* the next epoch starts counting again */
	epoch(1);
	from = log_count;
	a = mark(7, 1, 0, AWDL_PN_PF_MSDU);
	CHECK(!VERDICT(a) && lines_with("AWDL pn rel v=2 epoch=", from) == 1);
	CHECK(lines_with("n=1 tid=0 sn=1 pf=0 pn=000000000007 last=000000000000 verdict=0 dst=0", from) == 1);
	/* the feed lines have their own cap of 32 per epoch */
	epoch(1);
	from = log_count;
	for (i = 0; i < 40; i++) {
		t = translated((uint16_t)i, 1000 + i, 1);
		indicate_list(t);
		drain_delivered();
	}
	CHECK(lines_with("AWDL pn feed v=1 epoch=", from) == 32);
	CHECK(lines_with("n=32 tid=1 sn=31 pn=", from) == 1 && PNC(PN_FEED_RAISED) == 39 && PNC(PN_FEED_SEED) == 1);
	CHECK(lines_with("res=2 tag=", from) >= 1 && lines_with(" site=", from) >= 32);
	/* the summary lines carry the mode, counters and the hold */
	pn_world(2);
	epoch(-1);
	from = log_count;
	epoch(2);
	CHECK(lines_with("AWDL pn begin v=2 epoch=", from) == 1);
	CHECK(lines_with("mode=2 seed=0 new=0 cont=0 drop[old=0 cont=0 hold=0 id=0 gen=0] would=0 unchecked=0 "
			 "gate_pn=0 rekey=0 reset=0 feed[seed=0 raised=0 not_above=0] shadow=0 hold_ms=500", from) == 1);
	from = log_count;
	nicRxAwdlDiagEnd(&ad);
	CHECK(lines_with("AWDL pn end v=2 epoch=", from) == 1);
	CHECK(lines_with("AWDL pn rel v=1", from) == 0 && lines_with("AWDL pn begin v=1", from) == 0);
	unfree(RX);
	puts("PASS: PN log lines: 64-line cap per epoch (rel v=2), 32-line feed cap, begin/end v=2 summary with mode, feed counters and hold");
}

/* Raw PN line, census PN line, observe-mode conversion of frames without a usable PN. */
static void test_pn_observe_and_lines(void)
{
	struct SW_RFB *next, *r;
	struct desc d;
	unsigned from, c;
	uint32_t len;
	int j;

	/* every GATE_PN input: enforce leaves the frame alone; observe converts it like a frame
	 * with a good PN and counts the sub-frames as unchecked */
	for (c = 54; c < GATE_CASES; c++) {
		static uint8_t before_view[2][CFG_RX_MAX_PKT_SIZE];
		struct SW_RFB ref[2];
		struct SW_RFB *rn;

		/* reference: the same frame with a valid PN, observe mode */
		pn_world(2);
		len = golden(F, 71, 17);
		deliver(RX, &RAW, F, len);
		CHECK(!pre_seam(RX));
		rn = seam(RX);
		CHECK(rn && RX->fgAwdlSub && RX->u8AwdlPn != 0);
		memcpy(&ref[0], RX, sizeof(*RX));
		memcpy(&ref[1], rn, sizeof(*rn));
		memcpy(before_view[0], RX->pucRecvBuff, CFG_RX_MAX_PKT_SIZE);
		memcpy(before_view[1], rn->pucRecvBuff, CFG_RX_MAX_PKT_SIZE);
		release(rn);
		/* the faulty PN input */
		pn_world(2);
		deliver(RX, &RAW, F, len);
		CHECK(!pre_seam(RX));
		CHECK(gate_case(c, RX) == AWDL_AMSDU_C_GATE_PN);
		next = seam(RX);
		CHECK(next && RX->fgAwdlSub && RX->u8AwdlPn == 0 && next->u8AwdlPn == 0);
		CHECK(PNC(GATE_PN) == 0 && PNC(PN_MISSING_OBS) == 2 && PNC(OK) == 1 && PNC(MSDU_OUT) == 2);
		/* the converted view equals the reference one, field by field and byte by byte */
		for (r = RX, j = 0; r; r = r == RX ? next : NULL, j++) {
			uint32_t g4 = awdl_amsdu_g4_off(status_len(RAW.groups) + RAW.hdr_off);

			CHECK(r->fgHdrTran && r->u2RxByteCount == ref[j].u2RxByteCount);
			CHECK(r->u2PacketLen == ref[j].u2PacketLen && r->ucPayloadFormat == ref[j].ucPayloadFormat);
			CHECK(r->u2SSN == ref[j].u2SSN && r->ucTid == ref[j].ucTid && r->u2EthTypeLen == ref[j].u2EthTypeLen);
			CHECK((uint8_t *)r->pvHeader - r->pucRecvBuff == (uint8_t *)ref[j].pvHeader - ref[j].pucRecvBuff);
			CHECK(!memcmp(r->pucRecvBuff + g4, before_view[j] + g4, r->u2RxByteCount - g4));
		}
		release(next);
	}
	/* the raw-PN line: readable group -> a line with PN, key and the retry bit; unreadable -> none */
	pn_world(1);
	len = golden(F, 71, 17);
	d = RAW;
	d.pn = 0x0000112233445566ULL;
	d.keyid = 2;
	F[1] |= 0x08;	/* Retry */
	deliver(RX, &d, F, len);
	CHECK(!pre_seam(RX));
	from = log_count;
	next = seam(RX);
	CHECK(next);
	CHECK(lines_with("AWDL amsdu pn v=1 epoch=", from) == 1);
	CHECK(lines_with("n=1 sn=71 tid=0 key=2 retry=1 pn=112233445566", from) == 1);
	CHECK(lines_with("AWDL amsdu v=1 epoch=", from) == 1);
	release(next);
	/* without the Retry bit: retry=0 */
	pn_world(1);
	F[1] &= (uint8_t)~0x08;
	deliver(RX, &d, F, len);
	CHECK(!pre_seam(RX));
	from = log_count;
	next = seam(RX);
	CHECK(next && lines_with("key=2 retry=0 pn=112233445566", from) == 1);
	release(next);
	pn_world(1);
	deliver(RX, &RAW, F, len);
	CHECK(!pre_seam(RX));
	RX->ucGroupVLD &= (uint8_t)~BIT(RX_GROUP_VLD_1);
	from = log_count;
	CHECK(!seam(RX));
	CHECK(lines_with("AWDL amsdu v=1 epoch=", from) == 1 && lines_with("AWDL amsdu pn v=1", from) == 0);
	/* PN 0 is printed as such (a zero PN is a finding, not a skipped line) */
	pn_world(1);
	d = RAW;
	d.pn = PN_ZERO;
	deliver(RX, &d, F, len);
	CHECK(!pre_seam(RX));
	from = log_count;
	CHECK(!seam(RX) && lines_with("pn=000000000000", from) == 1 && PNC(GATE_PN) == 1);
	/* positive boundaries of the PN read: group 1 at the very start of the buffer and ending
	 * exactly at the header are both readable */
	pn_world(1);
	deliver(RX, &RAW, F, len);
	CHECK(!pre_seam(RX));
	RX->prRxStatusGroup1 = (void *)RX->pucRecvBuff;
	{
		uint64_t at_start = awdl_pn_from_bytes(RX->pucRecvBuff);

		next = seam(RX);
		CHECK(next && RX->fgAwdlSub && RX->u8AwdlPn == at_start && at_start && PNC(GATE_PN) == 0);
	}
	release(next);
	pn_world(1);
	deliver(RX, &RAW, F, len);
	CHECK(!pre_seam(RX));
	RX->prRxStatusGroup1 = (void *)((uint8_t *)RX->pvHeader - 16);
	next = seam(RX);
	CHECK(next && RX->fgAwdlSub && RX->u8AwdlPn == awdl_pn_from_bytes((uint8_t *)RX->prRxStatusGroup1) && PNC(GATE_PN) == 0);
	release(next);
	/* census PN line: translated frame, handler armed -> printed with the Retry bit of group 4;
	 * census-only epoch (handler unarmed) -> nothing extra */
	pn_world(1);
	make_packet(P1, 5);
	d = TRANSLATED;
	deliver(RX, &d, P1, PKT_LEN);
	put_g4(RX, 0x4288 | 0x0800, bssid, 5, 0);
	from = log_count;
	pre_seam(RX);
	CHECK(lines_with("AWDL census v=1 epoch=", from) == 1);
	CHECK(lines_with("AWDL census pn v=1 epoch=", from) == 1);
	CHECK(lines_with(" pn=", from) >= 1);
	{
		char want[64];
		uint32_t g1 = TRXD_SIZE + 16;

		snprintf(want, sizeof(want), "pn=%012llx retry=1",
			 (unsigned long long)awdl_pn_from_bytes(skbs[0].data + g1));
		CHECK(lines_with(want, from) == 1);
	}
	/* no group 4 -> retry unknown (2) */
	pn_world(1);
	d = TRANSLATED;
	d.groups = 0x17;
	deliver(RX, &d, P1, PKT_LEN);
	from = log_count;
	nicRxFillRFB(&ad, RX);
	nicRxAwdlCensus(&ad, RX);
	CHECK(lines_with("AWDL census pn v=1 epoch=", from) == 1 && lines_with("retry=2", from) == 1);
	/* a raw frame: retry from its frame control */
	pn_world(1);
	deliver(RX, &RAW, F, len);
	from = log_count;
	pre_seam(RX);
	CHECK(lines_with("AWDL census pn v=1 epoch=", from) == 1 && lines_with("retry=0", from) == 1);
	F[1] |= 0x08;
	pn_world(1);
	deliver(RX, &RAW, F, len);
	from = log_count;
	pre_seam(RX);
	CHECK(lines_with("retry=1", from) == 1);
	pn_world(-1);
	CHECK(!nicRxAwdlCensusStart(&ad, own, bssid, 5));
	d = TRANSLATED;
	deliver(RX, &d, P1, PKT_LEN);
	put_g4(RX, 0x4288, bssid, 5, 0);
	from = log_count;
	pre_seam(RX);
	CHECK(lines_with("AWDL census v=1 epoch=", from) == 1 && lines_with("AWDL census pn", from) == 0);
	nicRxAwdlCensusStop(&ad);
	puts("PASS: raw-PN and census-PN lines (PN, key, Retry; none when unreadable or unarmed); every GATE_PN input converts like a good frame in observe mode with the PN counted as unchecked");
}

/* (A4) E1 through handler + a model reorder (duplicate filter) + the release hook. The
 * synthetic PNs rise with the sequence number and are equal across copies of one MPDU,
 * as retransmissions are. */
static void indicate_as_is(struct SW_RFB *head)
{
	n_delivered = n_forwarded = n_broadcast = rxv_calls = without_reorder = 0;
	nicRxIndicatePackets(&ad, head);
}

static void test_pn_pipeline(const char *path)
{
	int with_reorder;

	for (with_reorder = 1; with_reorder >= 0; with_reorder--) {
		static uint8_t seen[4096][2], single[4096];
		FILE *in = fopen(path, "r");
		unsigned sn, tid, hdrtran, length, wlan, lines = 0, unique = 0, dup = 0;
		unsigned singles = 0, single_delivered = 0, agg_delivered = 0;
		struct SW_RFB *next, *r;
		struct desc d;
		uint32_t len, idx;

		CHECK(in);
		memset(seen, 0, sizeof(seen));
		memset(single, 0, sizeof(single));
		pn_world(1);
		while (fscanf(in, "%u %u %u %u %u", &sn, &tid, &hdrtran, &length, &wlan) == 5) {
			lines++;
			if (hdrtran) {
				bool dupe = single[sn]++;

				make_packet(P1, sn);
				d = TRANSLATED;
				d.tid = (uint8_t)tid;
				d.pn = 5000 + 3ULL * sn;
				deliver(RX, &d, P1, PKT_LEN);
				put_g4(RX, 0x4288, bssid, (uint16_t)sn, 0);
				CHECK(!pre_seam(RX));
				CHECK(!seam(RX) && !RX->fgAwdlSub);
				singles += !dupe;
				QM_RX_SET_NEXT_SW_RFB(RX, NULL);
				RX->eDst = (with_reorder && dupe) ? RX_PKT_DESTINATION_NULL : RX_PKT_DESTINATION_HOST;
				indicate_as_is(RX);
				single_delivered += n_delivered;
				drain_delivered();
				unfree(RX);
			} else if (wlan == 6) {
				len = golden(F, (uint16_t)sn, sn * 2);
				d = RAW;
				d.tid = (uint8_t)tid;
				d.pn = 5000 + 3ULL * sn;
				deliver(RX, &d, F, len);
				CHECK(!pre_seam(RX));
				next = seam(RX);
				CHECK(next && RX->fgAwdlSub && RX->u8AwdlPn == 5000 + 3ULL * sn);
				QM_RX_SET_NEXT_SW_RFB(RX, next);
				for (r = RX, idx = 0; r; r = QM_RX_GET_NEXT_SW_RFB(r), idx++) {
					bool dupe = seen[sn][idx]++;

					unique += !dupe;
					dup += dupe;
					r->eDst = (with_reorder && dupe) ? RX_PKT_DESTINATION_NULL : RX_PKT_DESTINATION_HOST;
				}
				indicate_as_is(RX);
				agg_delivered += n_delivered;
				drain_delivered();
				unfree(RX);
			}
		}
		fclose(in);
		CHECK(lines > 0);
		if (with_reorder) {
			/* the reorder model drops the copies; the PN check never sees a replay */
			CHECK(PNC(PN_DROP_OLD) + PNC(PN_DROP_CONT) + PNC(PN_DROP_HOLD) + PNC(PN_DROP_ID) + PNC(PN_DROP_GEN) == 0);
			/* the translated singles feed the same table and never change a verdict */
			CHECK(PNC(PN_FEED_SEED) == 0 && PNC(PN_FEED_RAISED) > 0 && PNC(PN_SHADOW) == dup);
			/* ... and the duplicates the reorder model dropped still pass through the table (shadow) without effect */
			CHECK(agg_delivered == unique && PNC(PN_SEED) == 1);
			CHECK(PNC(PN_SEED) + PNC(PN_NEW) + PNC(PN_CONT) == unique && PNC(DST_HOST) == unique);
			CHECK(PNC(DST_NULL) == dup && single_delivered == singles);
			if (lines == 44)
				CHECK(unique == 46 && dup == 20 && singles == 4 && unique + singles == 50);
			printf("PASS: E1 through handler, model reorder and release hook: %u unique sub-frames "
			       "delivered, %u duplicates dropped by the reorder model, 0 PN drops, %u singles\n",
			       unique, dup, singles);
		} else {
			/* no reorder buffer: the same copies are PN drops instead of deliveries */
			CHECK(agg_delivered == unique);
			CHECK(PNC(PN_DROP_OLD) + PNC(PN_DROP_CONT) == dup);
			CHECK(PNC(DST_NULL) == dup && PNC(DST_HOST) == unique);
			CHECK(PNC(PN_DROP_HOLD) == 0 && PNC(PN_DROP_ID) == 0 && PNC(PN_DROP_GEN) == 0 && PNC(PN_SEED) == 1);
			CHECK(single_delivered >= singles && PNC(PN_FEED_NOT_ABOVE) > 0);
			printf("PASS: same stream without a reorder buffer: %u copies are PN drops (old %u, "
			       "continuation %u), %u unique sub-frames delivered\n",
			       dup, PNC(PN_DROP_OLD), PNC(PN_DROP_CONT), unique);
		}
	}
}

/* Concurrency: checks, feeds, key installs and role start/stop at once. Every check call
 * ends in exactly one verdict counter, every feed in at most one feed counter. */
struct pn_worker { unsigned tid, calls, dropped, feeds; struct SW_RFB tr; uint8_t *buf; };
static volatile int pn_stop;
static void *pn_thread(void *arg)
{
	struct pn_worker *w = arg;
	unsigned i;

	for (i = 0; i < w->calls; i++) {
		struct SW_RFB r = mark(1 + i, (uint16_t)(i & 0xfff), (uint8_t)w->tid, AWDL_PN_PF_MSDU);

		if (nicRxAwdlPnDrop(&ad, &r, NULL))
			w->dropped++;
		if (i % 4 == 0) {
			uint64_t pn = 1 + i;
			unsigned k;

			for (k = 0; k < 6; k++)
				w->buf[TRXD_SIZE + 16 + k] = (uint8_t)(pn >> (8 * k));
			w->tr.u4AwdlPnGen = nicRxAwdlPnTag(&ad);
			nicRxAwdlPnFeed(&ad, &w->tr, NULL);
			w->feeds++;
		}
	}
	return NULL;
}

static void *rekey_thread(void *unused)
{
	unsigned long t = 20000;
	unsigned n = 0;

	(void)unused;
	while (!pn_stop) {
		nicRxAwdlPnRekey(&ad);
		/* the clock runs past the hold again before the next key install */
		__atomic_store_n(&jiffies, t += 10, __ATOMIC_RELAXED);
		usleep(300);
		__atomic_store_n(&jiffies, t += 60, __ATOMIC_RELAXED);
		usleep(600);
		if (++n % 8 == 0) {
			nicRxAwdlRawAmsduSet(&ad, 0);
			usleep(100);
			nicRxAwdlRawAmsduSet(&ad, 1);
		}
	}
	return NULL;
}

static void test_pn_threads(void)
{
	pthread_t th[4], rk;
	struct pn_worker w[4];
	unsigned i, total = 0, dropped = 0, sum = 0, feeds = 0, feed_sum;

	pn_world(1);
	for (i = 0; i < 4; i++) {
		struct desc d = TRANSLATED;

		w[i] = (struct pn_worker){.tid = i, .calls = 50000};
		w[i].buf = malloc(CFG_RX_MAX_PKT_SIZE);
		CHECK(w[i].buf);
		/* a private translated RFB per thread, built through the same fill code as the others */
		memset(&w[i].tr, 0, sizeof(w[i].tr));
		w[i].tr.pucRecvBuff = w[i].buf;
		w[i].tr.prRxStatus = w[i].buf;
		make_packet(P1, i);
		d.tid = (uint8_t)i;
		d.pn = 1;
		{
			static struct sk_buff own_skb[4];

			own_skb[i].data = w[i].buf;
			w[i].tr.pvPacket = &own_skb[i];
		}
		deliver(&w[i].tr, &d, P1, PKT_LEN);
		put_g4(&w[i].tr, 0x4288, bssid, (uint16_t)i, 0);
		nicRxFillRFB(&ad, &w[i].tr);
		w[i].tr.fgDataFrame = TRUE;
		CHECK(w[i].tr.fgHdrTran && w[i].tr.prStaRec == &ap_sta);
		w[i].tr.eDst = RX_PKT_DESTINATION_HOST;
	}
	for (i = 0; i < 4; i++)
		CHECK(!pthread_create(&th[i], NULL, pn_thread, &w[i]));
	CHECK(!pthread_create(&rk, NULL, rekey_thread, NULL));
	for (i = 0; i < 4; i++) {
		CHECK(!pthread_join(th[i], NULL));
		total += w[i].calls;
		dropped += w[i].dropped;
		feeds += w[i].feeds;
		free(w[i].buf);
	}
	pn_stop = 1;
	CHECK(!pthread_join(rk, NULL));
	for (i = AWDL_AMSDU_C_PN_SEED; i <= AWDL_AMSDU_C_PN_DROP_ID; i++)
		sum += (unsigned)atomic_read(&awdlAmsdu[i]);
	sum += PNC(PN_DROP_GEN);
	CHECK(sum == total && PNC(PN_SHADOW) == 0);
	CHECK(drops_total() == dropped);
	feed_sum = PNC(PN_FEED_SEED) + PNC(PN_FEED_RAISED) + PNC(PN_FEED_NOT_ABOVE);
	CHECK(feed_sum <= feeds && feed_sum > 0);
	CHECK(PNC(PN_REKEY) > 0 && PNC(PN_RESET) > 0);
	CHECK(dropped < total && PNC(PN_SEED) + PNC(PN_NEW) > 0 && PNC(PN_DROP_GEN) > 0);
	/* the log hook asserted pn_lock_held == 0 on every line (awdl_amsdu_stubs.h) */
	printf("PASS: 4 threads x 50000 checks + feeds against concurrent key installs and role start/stop: "
	       "every check is exactly one counter, feeds at most one (%u dropped, %u feeds counted of %u, "
	       "%u rekeys, %u resets); no log call with the PN lock held\n",
	       dropped, feed_sum, feeds, PNC(PN_REKEY), PNC(PN_RESET));
}

/* ====================== patch 0031: ordering, stop, seed, rekey ====================== */

/* Item 6, inverted order across the NAPI queue. variant 0: C (sn5 pn10) waits in the NAPI
 * queue while the RX path indicates translated T (pn11) and C2 (pn12), then the queue is
 * drained: C is a (false) DROP_OLD, T and C2 are delivered untouched. variant 1: drained
 * before T: no drops. variant 2: converted only. */
static void napi_case(int variant)
{
	struct SW_RFB *C, *T = NULL, *C2, *hw2, *d0 = NULL, *d1 = NULL;
	struct SW_RFB t_before;
	struct QUE q;
	unsigned from, ret;
	uintptr_t site;

	pn_world(1);
	hw2 = hw_rfb();
	C = converted_into(RX, 5, 10, 1, 0);
	C->eDst = RX_PKT_DESTINATION_HOST;
	QM_RX_SET_NEXT_SW_RFB(C, NULL);
	QUEUE_INITIALIZE(&q);
	QUEUE_INSERT_TAIL(&q, &C->rQueEntry);
	nicRxEnqueueRfbMainToNapi(&ad, &q);
	CHECK(ad.rRxMainToNapiQue.u4NumElem == 1 && q.u4NumElem == 0);
	from = log_count;
	if (variant == 1) {
		n_delivered = 0;
		nicRxIndicateRfbMainToNapi(&ad);
		CHECK(n_delivered == 1 && PNC(PN_SEED) == 1 && drops_total() == 0);
		CHECK(!strcmp(site_name(line_site(last_rel_line(from))), "nicRxIndicateRfbMainToNapi"));	/* released by the NAPI drain */
		drain_delivered();
	}
	if (variant != 2)
		T = translated(6, 11, 0);
	C2 = converted_into(hw2, 7, 12, 1, 0);
	QM_RX_SET_NEXT_SW_RFB(C2, NULL);
	if (T) {
		QM_RX_SET_NEXT_SW_RFB(T, C2);
		memcpy(&t_before, T, sizeof(t_before));
	}
	from = log_count;
	indicate_list(T ? T : C2);
	CHECK(n_delivered == (T ? 2u : 1u));
	if (T)
		CHECK(delivered[0] == T && delivered[1] == C2);
	else
		CHECK(delivered[0] == C2);
	CHECK(strcmp(site_name(line_site(last_rel_line(from))), "nicRxIndicateRfbMainToNapi"));	/* the RX path's own caller */
	if (variant == 0) {
		CHECK(PNC(PN_FEED_SEED) == 1 && PNC(PN_NEW) == 1 && PNC(PN_SEED) == 0 && drops_total() == 0);
	} else if (variant == 2) {
		CHECK(PNC(PN_SEED) == 1 && drops_total() == 0);
	} else {
		CHECK(PNC(PN_FEED_RAISED) == 1 && PNC(PN_NEW) == 1 && drops_total() == 0);
	}
	d0 = n_delivered > 0 ? delivered[0] : NULL;
	d1 = n_delivered > 1 ? delivered[1] : NULL;
	n_delivered = 0;
	ret = returned;
	from = log_count;
	nicRxIndicateRfbMainToNapi(&ad);
	CHECK(ad.rRxMainToNapiQue.u4NumElem == 0);
	if (variant == 1) {
		CHECK(n_delivered == 0 && drops_total() == 0);
	} else {
		/* the late frame is a lost frame, never an accepted replay */
		CHECK(n_delivered == 0 && PNC(PN_DROP_OLD) == 1 && drops_total() == 1);
		CHECK(C->eDst == RX_PKT_DESTINATION_NULL && returned == ret + 1);
		CHECK(PNC(DST_NULL) == 1);
		site = line_site(last_rel_line(from));
		CHECK(!strcmp(site_name(site), "nicRxIndicateRfbMainToNapi"));	/* site is the NAPI drain */
		CHECK(strstr(last_rel_line(from), "verdict=3"));
	}
	if (T)
		CHECK(!memcmp(T, &t_before, sizeof(t_before)));		/* T was delivered byte-identical */
	CHECK(!d0 || (d0->eDst == RX_PKT_DESTINATION_HOST && (!d1 || d1->eDst == RX_PKT_DESTINATION_HOST)));
	if (d0) {
		QM_RX_SET_NEXT_SW_RFB(d0, NULL);
		nicRxReturnRFB(&ad, d0);
	}
	if (d1) {
		QM_RX_SET_NEXT_SW_RFB(d1, NULL);
		nicRxReturnRFB(&ad, d1);
	}
	unfree(RX);
	pool_whole(NULL);
}

static void test_napi_inversion(void)
{
	napi_case(0);
	napi_case(1);
	napi_case(2);
	puts("PASS: inverted release order across the NAPI queue: C dropped (DROP_OLD, site = the drain), "
	     "translated T and C2 delivered byte-identical; drained before T: 0 drops; converted only: as 0030");
}

/* Item 6, marked frames released after the role stopped. */
static void stop_case(int mode)
{
	struct SW_RFB *agg, *first, *last, *msdu, *hw2, *held, *translated_old, *translated_new;
	struct SW_RFB tr_snap[2];
	struct QUE q;
	unsigned floor_before, ret, nd;
	struct SW_RFB *dd[2];
	uint64_t pn_floor;

	pn_world(mode);
	hw2 = hw_rfb();
	agg = converted_into(RX, 20, 700, 2, 0);
	first = agg;
	last = QM_RX_GET_NEXT_SW_RFB(agg);
	msdu = converted_into(hw2, 21, 701, 1, 0);
	/* a translated frame received before the stop (old generation) and one after it */
	translated_old = translated(22, 702, 0);
	for (agg = first; agg; agg = QM_RX_GET_NEXT_SW_RFB(agg))
		agg->eDst = RX_PKT_DESTINATION_HOST;
	msdu->eDst = RX_PKT_DESTINATION_HOST;
	QM_RX_SET_NEXT_SW_RFB(first, NULL);
	QM_RX_SET_NEXT_SW_RFB(last, NULL);
	QM_RX_SET_NEXT_SW_RFB(msdu, NULL);
	QUEUE_INITIALIZE(&q);
	QUEUE_INSERT_TAIL(&q, &first->rQueEntry);
	QUEUE_INSERT_TAIL(&q, &last->rQueEntry);
	nicRxEnqueueRfbMainToNapi(&ad, &q);
	held = msdu;
	/* stop the role with all of them in flight */
	nicRxAwdlRawAmsduSet(&ad, 0);
	CHECK(nicRxAwdlPnTag(&ad) == AWDL_PN_TAG_NONE);
	pn_floor = awdl_pn.tid[0].pn;
	floor_before = (unsigned)awdl_pn.tid[0].valid;
	translated_new = translated(23, 703, 0);
	CHECK(translated_new->u4AwdlPnGen == AWDL_PN_TAG_NONE && translated_old->u4AwdlPnGen >= AWDL_PN_GEN_FIRST);
	QM_RX_SET_NEXT_SW_RFB(translated_old, translated_new);
	QM_RX_SET_NEXT_SW_RFB(translated_new, NULL);
	memcpy(&tr_snap[0], translated_old, sizeof(tr_snap[0]));
	memcpy(&tr_snap[1], translated_new, sizeof(tr_snap[1]));
	ret = returned;
	n_delivered = 0;
	nicRxIndicateRfbMainToNapi(&ad);		/* FIRST and LAST from the NAPI queue */
	nd = n_delivered;
	dd[0] = nd > 0 ? delivered[0] : NULL;
	dd[1] = nd > 1 ? delivered[1] : NULL;
	indicate_list(held);			/* the MSDU "from the reorder buffer" */
	nd += n_delivered;
	if (mode == 1) {
		CHECK(nd == 0 && PNC(PN_DROP_GEN) == 3 && PNC(DST_NULL) == 3 && PNC(PN_WOULD) == 0);
		CHECK(first->eDst == RX_PKT_DESTINATION_NULL && last->eDst == RX_PKT_DESTINATION_NULL &&
		      msdu->eDst == RX_PKT_DESTINATION_NULL);
		CHECK(returned == ret + 3);		/* RFBs back on the free list */
	} else {
		CHECK(nd == 3 && dd[0] == first && dd[1] == last && delivered[0] == msdu);
		CHECK(PNC(PN_DROP_GEN) == 3 && PNC(PN_WOULD) == 3 && PNC(DST_NULL) == 0);
		CHECK(first->eDst == RX_PKT_DESTINATION_HOST && msdu->eDst == RX_PKT_DESTINATION_HOST);
		drain_delivered();
		QM_RX_SET_NEXT_SW_RFB(first, NULL);
		QM_RX_SET_NEXT_SW_RFB(last, NULL);
		nicRxReturnRFB(&ad, first);
		nicRxReturnRFB(&ad, last);
	}
	CHECK(PNC(PN_SEED) == 0 && PNC(PN_NEW) == 0 && PNC(PN_CONT) == 0);
	/* translated frames after the stop: delivered, floor unchanged, nothing counted */
	{
		unsigned fb = PNC(PN_FEED_SEED) + PNC(PN_FEED_RAISED) + PNC(PN_FEED_NOT_ABOVE);

		indicate_list(translated_old);
		CHECK(n_delivered == 2 && delivered[0] == translated_old && delivered[1] == translated_new);
		CHECK(PNC(PN_FEED_SEED) + PNC(PN_FEED_RAISED) + PNC(PN_FEED_NOT_ABOVE) == fb);
		CHECK((unsigned)awdl_pn.tid[0].valid == floor_before && awdl_pn.tid[0].pn == pn_floor);
		CHECK(!memcmp(translated_old, &tr_snap[0], sizeof(tr_snap[0])) &&
		      !memcmp(translated_new, &tr_snap[1], sizeof(tr_snap[1])));
		drain_delivered();
	}
	unfree(RX);
	/* a start after the stop: a frame of the earlier role gets DROP_GEN, not SEED */
	{
		struct SW_RFB old = mark(5, 1, 0, AWDL_PN_PF_MSDU);	/* tagged NONE: no role */
		struct SW_RFB older;
		unsigned seeds = PNC(PN_SEED), gens = PNC(PN_DROP_GEN);

		nicRxAwdlRawAmsduSet(&ad, (uint8_t)mode);
		older = mark(6, 2, 0, AWDL_PN_PF_MSDU);
		nicRxAwdlRawAmsduSet(&ad, 0);
		nicRxAwdlRawAmsduSet(&ad, (uint8_t)mode);
		CHECK(mode == 2 ? !VERDICT(old) : VERDICT(old));
		CHECK(mode == 2 ? !VERDICT(older) : VERDICT(older));
		CHECK(PNC(PN_SEED) == seeds && PNC(PN_DROP_GEN) == gens + 2);
	}
	pool_whole(NULL);
}

static void test_marked_after_stop(void)
{
	stop_case(1);
	stop_case(2);
	puts("PASS: marked frames released after role stop: enforce drops them all (DROP_GEN, eDst NULL, RFBs returned); "
	     "observe counts WOULD and delivers; translated frames after stop delivered, floor unchanged; start after stop gives DROP_GEN, not SEED");
}

/* Item 6, seed-time replay and its residual window. */
static void test_seed_replay(void)
{
	struct SW_RFB *t, *list;
	unsigned i;

	/* translated TID-0 frames pn 100..105 first; a replayed raw A-MSDU pn 103 is DROP_OLD */
	pn_world(1);
	for (i = 0; i < 6; i++) {
		t = translated((uint16_t)(50 + i), 100 + i, 0);
		indicate_list(t);
		drain_delivered();
	}
	CHECK(PNC(PN_FEED_SEED) == 1 && PNC(PN_FEED_RAISED) == 5 && awdl_pn.tid[0].pn == 105);
	list = converted(60, 103, 2, 0);
	indicate_list(list);
	CHECK(PNC(PN_DROP_OLD) == 1 && PNC(PN_DROP_CONT) == 1 && n_delivered == 0);
	CHECK(list->eDst == RX_PKT_DESTINATION_NULL);
	unfree(RX);
	/* the residual window: with no translated traffic the first converted MPDU seeds with any PN */
	pn_world(1);
	list = converted(61, 50, 2, 0);
	indicate_list(list);
	CHECK(PNC(PN_SEED) == 1 && PNC(PN_CONT) == 1 && drops_total() == 0 && n_delivered == 2);
	drain_delivered();
	/* translated frames received before arming carry tag NONE and feed nothing */
	pn_world(-1);
	t = translated(70, 1000, 0);
	CHECK(t->u4AwdlPnGen == AWDL_PN_TAG_NONE);
	epoch(1);
	indicate_list(t);
	CHECK(n_delivered == 1 && PNC(PN_FEED_SEED) + PNC(PN_FEED_RAISED) + PNC(PN_FEED_NOT_ABOVE) == 0);
	CHECK(!awdl_pn.tid[0].valid);
	drain_delivered();
	list = converted(71, 50, 1, 0);
	indicate_list(list);
	CHECK(PNC(PN_SEED) == 1 && drops_total() == 0);	/* not DROP_OLD against 1000 */
	drain_delivered();
	unfree(RX);
	pool_whole(NULL);
	puts("PASS: seed-time replay: fed translated PNs make a replayed raw A-MSDU DROP_OLD; with no translated traffic the first converted MPDU seeds (documented residual); frames received before arming feed nothing");
}

/* Item 6, rekey generation mismatch. */
static void test_rekey_generation(void)
{
	struct SW_RFB *c, *t, *n, m0, m1, m2;
	unsigned long ten_s = 10UL * HZ;

	/* a frame converted before the install is dropped however long it waited */
	pn_world(1);
	c = converted(30, 900, 1, 0);
	nicRxAwdlPnRekey(&ad);
	jiffies += ten_s;				/* beyond any BA timeout and the hold */
	indicate_list(c);
	CHECK(n_delivered == 0 && PNC(PN_DROP_GEN) == 1 && c->eDst == RX_PKT_DESTINATION_NULL);
	unfree(RX);
	/* a frame received inside the hold is tagged HOLD */
	nicRxAwdlPnRekey(&ad);
	c = converted(31, 901, 1, 0);
	CHECK(c->u4AwdlPnGen == AWDL_PN_TAG_HOLD && c->ucAwdlPnMode == 1);
	jiffies += ten_s;				/* tag fixed at receive: the hold ending later changes nothing */
	indicate_list(c);
	CHECK(n_delivered == 0 && PNC(PN_DROP_HOLD) == 1);
	unfree(RX);
	/* an old-key translated frame with a huge PN cannot raise the new key's floor */
	pn_world(1);
	t = translated(80, 1000000000ULL, 0);
	nicRxAwdlPnRekey(&ad);
	jiffies += ten_s;
	indicate_list(t);
	CHECK(n_delivered == 1 && PNC(PN_FEED_SEED) + PNC(PN_FEED_RAISED) + PNC(PN_FEED_NOT_ABOVE) == 0);
	CHECK(awdl_pn.tid[0].valid && awdl_pn.tid[0].pn == 0);
	drain_delivered();
	n = converted(81, 1, 1, 0);			/* the new key's first PN */
	indicate_list(n);
	CHECK(n_delivered == 1 && PNC(PN_NEW) == 1 && PNC(PN_SEED) == 0 && drops_total() == 0);
	drain_delivered();
	unfree(RX);
	/* OID hook, then the event hook: frames of every stage in between are dropped */
	pn_world(1);
	m0 = mark(5, 1, 0, AWDL_PN_PF_MSDU);		/* before the OID bump */
	nicRxAwdlPnRekey(&ad);
	m1 = mark(6, 2, 0, AWDL_PN_PF_MSDU);		/* between the two bumps (inside the hold) */
	nicRxAwdlPnRekey(&ad);
	m2 = mark(7, 3, 0, AWDL_PN_PF_MSDU);		/* after the event bump (inside the hold) */
	jiffies += ten_s;
	CHECK(VERDICT(m0) && VERDICT(m1) && VERDICT(m2));
	CHECK(PNC(PN_DROP_GEN) == 1 && PNC(PN_DROP_HOLD) == 2);
	m0 = mark(1, 4, 0, AWDL_PN_PF_MSDU);
	CHECK(!VERDICT(m0) && PNC(PN_NEW) == 1);
	pool_whole(NULL);
	puts("PASS: rekey generation: a frame converted before the install is DROP_GEN after 10 s, a frame received in the hold is DROP_HOLD, "
	     "an old-key translated PN feeds nothing and the new key's pn 1 is NEW, OID and event bumps drop everything in between");
}

/* Item 5: continuation robustness. */
static void test_continuation_robustness(void)
{
	struct SW_RFB f, s, l, *t;

	/* FIRST, a stale start released in between (NAPI or DELBA flush), then LAST: LAST continues */
	pn_world(1);
	f = mark(100, 7, 0, AWDL_PN_PF_FIRST);
	CHECK(!VERDICT(f));
	s = mark(95, 6, 0, AWDL_PN_PF_MSDU);
	CHECK(VERDICT(s) && PNC(PN_DROP_OLD) == 1);
	l = mark(100, 7, 0, AWDL_PN_PF_LAST);
	CHECK(!VERDICT(l) && PNC(PN_CONT) == 1 && PNC(PN_DROP_CONT) == 0);
	/* a FIRST that is not bound for the host (eDst NULL) is counted only: it never opens the MPDU, so
	 * its LAST is DROP_CONT (documented: losing a FIRST still costs its MPDU), and it stays NULL */
	pn_world(1);
	f = mark(100, 7, 0, AWDL_PN_PF_FIRST);
	f.eDst = RX_PKT_DESTINATION_NULL;
	CHECK(!VERDICT(f) && f.eDst == RX_PKT_DESTINATION_NULL && PNC(PN_SHADOW) == 1);
	CHECK(!awdl_pn.tid[0].valid && !awdl_pn.tid[0].open && PNC(PN_SEED) == 0);
	l = mark(100, 7, 0, AWDL_PN_PF_LAST);
	CHECK(VERDICT(l) && PNC(PN_DROP_CONT) == 1);
	/* a shadow frame with an old PN never changes eDst and never touches the table */
	f = mark(50, 8, 0, AWDL_PN_PF_MSDU);
	f.eDst = RX_PKT_DESTINATION_NULL;
	CHECK(!VERDICT(f) && f.eDst == RX_PKT_DESTINATION_NULL && PNC(PN_DROP_OLD) == 0 && PNC(PN_SHADOW) == 2);
	/* the same through the release hook: FIRST bound elsewhere (eDst NULL), LAST for the host: the
	 * table does not see the FIRST, so the LAST is dropped (nothing is ever revived) */
	pn_world(1);
	{
		struct SW_RFB *agg = converted(40, 100, 2, 0), *nx = QM_RX_GET_NEXT_SW_RFB(agg);

		agg->eDst = RX_PKT_DESTINATION_NULL;
		nx->eDst = RX_PKT_DESTINATION_HOST;
		n_delivered = 0;
		nicRxIndicatePackets(&ad, agg);
		CHECK(n_delivered == 0 && nx->eDst == RX_PKT_DESTINATION_NULL);
		CHECK(PNC(PN_SHADOW) == 1 && PNC(PN_DROP_CONT) == 1 && PNC(PN_SEED) == 0);
		unfree(RX);
	}
	/* a translated frame with a higher PN between FIRST and LAST closes the MPDU (inversion-only case) */
	pn_world(1);
	f = mark(100, 7, 0, AWDL_PN_PF_FIRST);
	CHECK(!VERDICT(f));
	t = translated(90, 101, 0);
	indicate_list(t);
	drain_delivered();
	l = mark(100, 7, 0, AWDL_PN_PF_LAST);
	CHECK(VERDICT(l) && PNC(PN_DROP_CONT) == 1);
	unfree(RX);
	puts("PASS: continuation robustness: stale start between FIRST and LAST keeps the MPDU open; a FIRST with eDst NULL is counted only (its MPDU is lost, never revived); a higher translated PN in between closes it (inversion-only case)");
}

/* A duplicate the reorder buffer pops out at once (eDst NULL) ahead of the held original, before the
 * hole fills, must not raise the floor: no frame of the hole or of the original may be dropped. */
static void test_reorder_duplicate(void)
{
	struct SW_RFB *c10, *dup, *hole, *orig, *hw[4];
	struct SW_RFB *n;
	unsigned i;

	pn_world(1);
	for (i = 0; i < 4; i++)
		hw[i] = hw_rfb();
	c10 = converted_into(hw[0], 10, 100, 1, 0);
	indicate_list(c10);
	CHECK(n_delivered == 1 && PNC(PN_SEED) == 1);
	drain_delivered();
	dup = converted_into(hw[1], 12, 102, 2, 0);		/* retransmitted copy of SN12 (held behind the hole) */
	for (n = dup; n; n = QM_RX_GET_NEXT_SW_RFB(n))
		n->eDst = RX_PKT_DESTINATION_NULL;
	n_delivered = 0;
	nicRxIndicatePackets(&ad, dup);			/* popped out at once, not for the host */
	CHECK(n_delivered == 0 && PNC(PN_SHADOW) == 2 && awdl_pn.tid[0].pn == 100 && !awdl_pn.tid[0].open);
	hole = converted_into(hw[2], 11, 101, 1, 0);	/* the hole fills */
	indicate_list(hole);
	CHECK(n_delivered == 1 && PNC(PN_NEW) == 1);
	drain_delivered();
	orig = converted_into(hw[3], 12, 102, 2, 0);	/* the held original follows */
	indicate_list(orig);
	CHECK(n_delivered == 2 && PNC(PN_NEW) == 2 && PNC(PN_CONT) == 1);
	CHECK(drops_total() == 0 && PNC(DST_NULL) == 2);
	drain_delivered();
	unfree(RX);
	for (i = 0; i < 4; i++)
		unfree(hw[i]);
	puts("PASS: a reorder duplicate popped with eDst NULL before the hole fills never touches the table: hole and original delivered, 0 drops");
}

/* A recycled RFB must not carry a stale mark into the table (FW-drop-SSN placeholder). */
static void test_stale_mark(void)
{
	struct SW_RFB *c, *ph;
	struct QUE q;
	struct awdl_pn_table before;
	unsigned counters[AWDL_AMSDU_C_NUM], i;

	pn_world(1);
	c = converted(60, 700, 1, 0);			/* marked, PN, tag, mode set */
	CHECK(c->fgAwdlSub && c->u8AwdlPn == 700 && c->u4AwdlPnGen >= AWDL_PN_GEN_FIRST);
	nicRxReturnRFB(&ad, c);				/* returned without being indicated (a flush) */
	unfree(RX);
	CHECK(!c->fgAwdlSub && !c->u8AwdlPn && !c->u4AwdlPnGen && !c->ucAwdlPnMode);
	/* seed the table with an AP floor, then reuse the RFB the way FW-drop-SSN does (no setup) */
	{
		struct SW_RFB a = mark(100, 1, 0, AWDL_PN_PF_MSDU);

		CHECK(!VERDICT(a));
	}
	unfree(c);					/* taken from the free list again, not set up */
	(void)q;
	ph = c;
	ph->ucWlanIdx = 9;				/* another station */
	ph->ucStaRecIdx = 9;
	ph->ucTid = 3;
	ph->u2SSN = 5;
	ph->ucPayloadFormat = AWDL_PN_PF_MSDU;
	ph->eDst = RX_PKT_DESTINATION_HOST;
	memcpy(&before, &awdl_pn, sizeof(before));
	for (i = 0; i < AWDL_AMSDU_C_NUM; i++)
		counters[i] = (unsigned)atomic_read(&awdlAmsdu[i]);
	n_delivered = 0;
	nicRxIndicatePackets(&ad, ph);
	CHECK(n_delivered == 1 && ph->eDst == RX_PKT_DESTINATION_HOST);
	CHECK(!memcmp(&before, &awdl_pn, sizeof(before)));
	for (i = 0; i < AWDL_AMSDU_C_NUM; i++)
		if (i != AWDL_AMSDU_C_DST_HOST && i != AWDL_AMSDU_C_DST_NULL)
			CHECK(counters[i] == (unsigned)atomic_read(&awdlAmsdu[i]));
	drain_delivered();
	pool_whole(NULL);
	/* identity mismatch never resets the table, even for a frame that is really marked */
	{
		struct SW_RFB b = mark(900, 3, 0, AWDL_PN_PF_MSDU), r;

		b.ucWlanIdx = 9;
		b.ucStaRecIdx = 9;
		CHECK(VERDICT(b) && PNC(PN_DROP_ID) == 1);
		CHECK(!memcmp(&before, &awdl_pn, sizeof(before)));
		r = mark(100, 1, 0, AWDL_PN_PF_MSDU);
		CHECK(VERDICT(r) && PNC(PN_DROP_OLD) == 1);	/* the replay is still dropped */
	}
	puts("PASS: a recycled RFB loses its mark, PN and tag; a reused placeholder of another station leaves the table untouched; DROP_ID never resets the table");
}

/* Only QoS Data frames feed: a non-QoS translated frame bypasses the reorder buffer and its PN is not
 * ordered against held QoS frames of the TID. */
static void test_feed_qos_only(void)
{
	struct SW_RFB *c500, *nq, *c510, *g4gone, *hw[3];
	unsigned fb, i;

	pn_world(1);
	for (i = 0; i < 3; i++)
		hw[i] = hw_rfb();
	c500 = converted_into(hw[0], 20, 500, 1, 0);
	indicate_list(c500);
	CHECK(n_delivered == 1 && PNC(PN_SEED) == 1);
	drain_delivered();
	fb = PNC(PN_FEED_SEED) + PNC(PN_FEED_RAISED) + PNC(PN_FEED_NOT_ABOVE);
	nq = translated(21, 520, 0);			/* non-QoS data: frame control 0x4208 */
	put_g4(nq, 0x4208, bssid, 21, 0);
	indicate_list(nq);
	CHECK(n_delivered == 1 && awdl_pn.tid[0].pn == 500);
	CHECK(PNC(PN_FEED_SEED) + PNC(PN_FEED_RAISED) + PNC(PN_FEED_NOT_ABOVE) == fb);
	drain_delivered();
	g4gone = translated(22, 530, 0);		/* group 4 not valid: cannot be classified, not fed */
	g4gone->ucGroupVLD &= (uint8_t)~BIT(RX_GROUP_VLD_4);
	indicate_list(g4gone);
	CHECK(n_delivered == 1 && awdl_pn.tid[0].pn == 500);
	CHECK(PNC(PN_FEED_SEED) + PNC(PN_FEED_RAISED) + PNC(PN_FEED_NOT_ABOVE) == fb);
	drain_delivered();
	c510 = converted_into(hw[1], 23, 510, 1, 0);	/* held behind the non-QoS frame, lower PN */
	indicate_list(c510);
	CHECK(n_delivered == 1 && PNC(PN_NEW) == 1 && drops_total() == 0);
	drain_delivered();
	nq = translated(24, 540, 0);			/* the same frame as QoS data does feed */
	indicate_list(nq);
	CHECK(PNC(PN_FEED_RAISED) == 1 && awdl_pn.tid[0].pn == 540);
	drain_delivered();
	unfree(RX);
	for (i = 0; i < 3; i++)
		unfree(hw[i]);
	puts("PASS: non-QoS and unclassifiable translated frames never feed (a lower converted PN behind them is accepted); a QoS data frame does");
}

/* Translated frames are never dropped or changed by the new code, whatever the tag, identity,
 * PN order or destination. */
static void test_translated_never_dropped(void)
{
	static uint32_t state = 12345;
	struct SW_RFB *t, before;
	static uint8_t buf_before[CFG_RX_MAX_PKT_SIZE];
	struct awdl_pn_table tbl;
	unsigned long flags;
	unsigned i, k, fed = 0, stale = 0;
	static const uint8_t dsts[] = {RX_PKT_DESTINATION_HOST, RX_PKT_DESTINATION_NULL,
		RX_PKT_DESTINATION_FORWARD, RX_PKT_DESTINATION_HOST_WITH_FORWARD};

#define NEXT() (state = state * 1664525u + 1013904223u)
	pn_world(1);
	t = translated(95, 5, 0);
	for (i = 0; i < 200000; i++) {
		uint32_t r = NEXT() >> 8;
		uint64_t pn;
		uint32_t tag;
		uint8_t *g1 = (uint8_t *)t->prRxStatusGroup1;

		if (i % 997 == 0)
			nicRxAwdlPnRekey(&ad);
		if (i % 4999 == 0) {
			nicRxAwdlRawAmsduSet(&ad, 0);
			nicRxAwdlRawAmsduSet(&ad, 1);
		}
		switch (r % 5) {
		case 0: tag = AWDL_PN_TAG_NONE; break;
		case 1: tag = AWDL_PN_TAG_HOLD; break;
		case 2: tag = awdl_pn.gen - 1; break;
		case 3: tag = awdl_pn.gen + 7; break;
		default: tag = awdl_pn.gen; break;
		}
		switch ((r >> 3) % 5) {
		case 0: pn = 0; break;
		case 1: pn = awdl_pn.tid[0].pn; break;			/* equal to the floor */
		case 2: pn = awdl_pn.tid[0].pn ? awdl_pn.tid[0].pn - 1 : 1; break;	/* below */
		case 3: pn = awdl_pn.tid[0].pn + 1 + (NEXT() >> 20); break;	/* above */
		default: pn = AWDL_PN_MASK; break;
		}
		for (k = 0; k < 6; k++)
			g1[k] = (uint8_t)(pn >> (8 * k));
		t->u4AwdlPnGen = tag;
		t->eDst = dsts[(r >> 6) % 4];
		t->ucTid = (r >> 9) & 1 ? 0 : (uint8_t)((r >> 10) % 10);	/* also TIDs the table lacks */
		t->ucWlanIdx = (r >> 14) % 7 ? 6 : 9;			/* the other station: not our peer */
		t->prStaRec = t->ucWlanIdx == 6 ? &ap_sta : &other_sta;
		t->ucStaRecIdx = t->prStaRec->ucIndex;
		memcpy(&before, t, sizeof(before));
		memcpy(buf_before, t->pucRecvBuff, sizeof(buf_before));
		spin_lock_irqsave(&awdl_pn_lock, flags);
		tbl = awdl_pn;
		spin_unlock_irqrestore(&awdl_pn_lock, flags);
		if (i % 1000 == 0 && t->eDst == RX_PKT_DESTINATION_HOST) {
			/* through the real release loop */
			QM_RX_SET_NEXT_SW_RFB(t, NULL);
			n_delivered = 0;
			nicRxIndicatePackets(&ad, t);
			CHECK(n_delivered == 1 && delivered[0] == t);
			n_delivered = 0;
			unfree(RX);
		} else {
			nicRxAwdlPnFeed(&ad, t, NULL);
		}
		CHECK(t->eDst == before.eDst);
		CHECK(!memcmp(t->pucRecvBuff, buf_before, sizeof(buf_before)));
		/* the whole RFB equal; only the scheduler-visible next pointer may differ in the loop case */
		before.rQueEntry = t->rQueEntry;
		CHECK(!memcmp(t, &before, sizeof(before)));
		if (tag != tbl.gen)
{
			CHECK(!memcmp(&tbl, &awdl_pn, sizeof(tbl)));	/* a stale tag changes nothing */
			stale++;
		} else {
			fed++;
		}
		CHECK(awdl_pn.gen == tbl.gen);
	}
	CHECK(stale > 1000 && fed > 1000);
	{
		unsigned n = PNC(PN_FEED_SEED) + PNC(PN_FEED_RAISED) + PNC(PN_FEED_NOT_ABOVE);

		CHECK(n > 100 && drops_total() == 0 && PNC(PN_SHADOW) == 0);
	}
#undef NEXT
	nicRxReturnRFB(&ad, t);
	unfree(RX);
	pool_whole(NULL);
	printf("PASS: 200000 random translated frames (all tags, identities, PN orders, destinations): eDst, "
	       "every field and every byte unchanged, stale tags change nothing, 0 drops (%u stale, %u current-tag)\n",
	       stale, fed);
}
#endif /* HAVE_PN */
#endif /* HAVE_PN || HAVE_PN30 */

/* --- transcript for the differential against an earlier tree ------------------------ */
static void dump_rfb(FILE *f, const char *tag, const struct SW_RFB *r)
{
	uint32_t i;
	const uint8_t *b = r->pucRecvBuff;

	fprintf(f, "%s hdrtran=%d hdr=%ld hl=%u pl=%u rx=%u pf=%u ssn=%u tid=%u grp=%02x eth=%04x "
		"sub=%d wlan=%u sta=%u key=%u cs=", tag, r->fgHdrTran,
		r->pvHeader ? (long)((const uint8_t *)r->pvHeader - b) : -1, r->u2HeaderLen,
		r->u2PacketLen, r->u2RxByteCount, r->ucPayloadFormat, r->u2SSN, r->ucTid,
		r->ucGroupVLD, r->u2EthTypeLen, r->fgAwdlSub, r->ucWlanIdx, r->ucStaRecIdx, r->ucKeyID);
	for (i = 0; i < CSUM_TYPE_NUM; i++)
		fprintf(f, "%d", r->aeCSUM[i]);
	fprintf(f, " g1=%ld g4=%ld", r->prRxStatusGroup1 ? (long)((uint8_t *)r->prRxStatusGroup1 - b) : -1,
		r->prRxStatusGroup4 ? (long)((uint8_t *)r->prRxStatusGroup4 - b) : -1);
	if (r->prRxStatusGroup4)
		fprintf(f, " g4=%04x/%02x%02x%02x%02x%02x%02x/%04x/%04x/%08x", r->prRxStatusGroup4->u2FrameCtl,
			r->prRxStatusGroup4->aucTA[0], r->prRxStatusGroup4->aucTA[1], r->prRxStatusGroup4->aucTA[2],
			r->prRxStatusGroup4->aucTA[3], r->prRxStatusGroup4->aucTA[4], r->prRxStatusGroup4->aucTA[5],
			r->prRxStatusGroup4->u2SeqFrag, r->prRxStatusGroup4->u2Qos, r->prRxStatusGroup4->u4HTC);
	fprintf(f, " bytes=");
	for (i = 0; i < r->u2RxByteCount && i < CFG_RX_MAX_PKT_SIZE; i++)
		fprintf(f, "%02x", b[i]);
	fputc('\n', f);
}

static void dump_case(FILE *f, const char *name, const struct desc *d, const uint8_t *frame,
	uint32_t len, int handler)
{
	struct SW_RFB *next, *r;
	uint32_t i;

	world_reset();
	epoch(handler);
	deliver(RX, d, frame, len);
	fprintf(f, "case %s drop=%d\n", name, pre_seam(RX));
	next = seam(RX);
	dump_rfb(f, "rx", RX);
	for (r = next; r; r = QM_RX_GET_NEXT_SW_RFB(r))
		dump_rfb(f, "clone", r);
	fprintf(f, "free=%u", ad.rRxCtrl.rFreeSwRfbList.u4NumElem);
	for (i = 0; i <= AWDL_AMSDU_C_SEG_FIRST_UNK; i++)
		fprintf(f, " %d", atomic_read(&awdlAmsdu[i]));
	fputc('\n', f);
	release(next);
}

static void dump_transcript(const char *path)
{
	static struct spec s[70];
	static const uint32_t counts[] = {1, 2, 3, 5, 64};
	FILE *f = fopen(path, "w");
	uint8_t ip[64];
	struct desc d;
	uint32_t n, i, len;
	char name[64];

	CHECK(f);
	memset(ip, 0x45, sizeof(ip));
	len = golden(F, 71, 17);
	dump_case(f, "golden", &RAW, F, len, 1);
	dump_case(f, "golden-legacy", &RAW, F, len, 0);
	dump_case(f, "golden-no-epoch", &RAW, F, len, -1);
	for (i = 0; i < 5; i++) {
		n = counts[i];
		{
			uint32_t k;

			for (k = 0; k < n; k++) {
				s[k] = (struct spec){k ? pc : own, pc, M[k & 3], 0};
				s[k].msdu_len = (k & 1) ? 9 + (k % 7) : snap_msdu(M[k & 3], k & 2 ? 0x86dd : 0x0800, ip, k % 5);
				if (k & 1)
					memset(M[k & 3], 0x45, 40);
			}
		}
		len = build(F, 0x4288, 300 + n, 0x0085, own, bssid, s, n, 0);
		d = RAW;
		d.tid = 5;
		snprintf(name, sizeof(name), "n%u", n);
		dump_case(f, name, &d, F, len, 1);
	}
	len = golden(F, 72, 19);
	for (i = 0; i < 8; i++) {
		d = RAW;
		d.hdr_off = (uint8_t)i;
		snprintf(name, sizeof(name), "hdroff%u", i);
		dump_case(f, name, &d, F, len, 1);
	}
	/* HT Control */
	s[0] = (struct spec){own, pc, M[0], snap_msdu(M[0], 0x0800, ip, 40)};
	len = build(F, 0xc288, 8, 0x0080, own, bssid, s, 1, 0);
	d = RAW;
	d.hdr_len = 30;
	d.hdr_off = 2;
	dump_case(f, "htc", &d, F, len, 1);
	/* parser rejects and untouched frames */
	len = golden(F, 73, 21);
	memcpy(F + 26, other, 6);
	dump_case(f, "reject-da", &RAW, F, len, 1);
	make_packet(P1, 5);
	d = TRANSLATED;
	dump_case(f, "translated", &d, P1, PKT_LEN, 1);
	len = golden(F, 74, 23);
	d = RAW;
	d.wlan = 255;
	dump_case(f, "foreign", &d, F, len, 1);
#if defined(HAVE_PN) || defined(HAVE_PN30)
	stream_dump(f);
#endif
	fclose(f);
}

int main(int argc, char **argv)
{
	const char *dump = NULL;
	uint32_t rounds = 200000;
	int i;

	CHECK(argc >= 2);
	for (i = 2; i < argc; i++) {
		if (!strcmp(argv[i], "--dump") && i + 1 < argc)
			dump = argv[++i];
		else
			rounds = (uint32_t)strtoul(argv[i], NULL, 10);
	}
	test_golden();
	test_shapes();
	test_parser_rejects();
	test_gate();
	test_mode();
	test_resources();
	test_differential();
	test_equivalence();
	test_accounting();
	test_segnote();
	test_replay(argv[1]);
#ifdef HAVE_PN
	test_release_hook();
	test_resets();
	test_pn_lines();
	test_pn_observe_and_lines();
	test_pn_pipeline(argv[1]);
	test_pn_threads();
	test_napi_inversion();
	test_marked_after_stop();
	test_seed_replay();
	test_rekey_generation();
	test_continuation_robustness();
	test_reorder_duplicate();
	test_stale_mark();
	test_feed_qos_only();
	test_translated_never_dropped();
#endif
	test_fuzz(rounds);
	if (dump)
		dump_transcript(dump);
	return 0;
}
