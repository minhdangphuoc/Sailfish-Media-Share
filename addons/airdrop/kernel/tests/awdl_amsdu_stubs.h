/* Kernel and driver stand-ins for the raw A-MSDU handler extracted from
 * nic_rx.c (host tests only). The runner generates, from the tree under test:
 *   amsdu-types.h  struct SW_RFB, struct HW_MAC_RX_STS_GROUP_4 and constants
 *   amsdu-fns.h    nicRxFillSSN, nicRxFillEthTypeLen, qmAmsduValidation
 *   observer.h     the epoch/census observer (same text run-rx-diag-tests uses)
 *   handler.h      everything between the "AWDL raw A-MSDU" markers
 * so the test exercises the driver's own text. Stubbed here: the RX descriptor
 * parser (a compact test descriptor instead of the hardware one), the RFB
 * pool, the socket buffer and the station/BSS tables.
 */
#ifndef AWDL_AMSDU_STUBS_H
#define AWDL_AMSDU_STUBS_H
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include "awdl_census.h"
#include "awdl_amsdu.h"
#if __has_include("awdl_pn.h")
#include "awdl_pn.h"	/* patches 0030, 0031 */
#endif

/* --- kernel ---------------------------------------------------------------- */
#define DEFINE_SPINLOCK(n) pthread_mutex_t n = PTHREAD_MUTEX_INITIALIZER
/* lock_note() counts acquisitions of the PN lock (pn_lock_addr, set by the test). */
static void *pn_lock_addr;
static unsigned pn_lock_count;
/* pn_lock_held is per thread: DBGLOG must never run with the PN lock held. */
static __thread int pn_lock_held;
static inline void lock_note(void *p)
{
	if (p == pn_lock_addr) {
		__atomic_add_fetch(&pn_lock_count, 1, __ATOMIC_RELAXED);
		pn_lock_held++;
	}
}
static inline void unlock_note(void *p) { if (p == pn_lock_addr) pn_lock_held--; }
#define spin_lock_irqsave(p, f) do { (f) = 0; lock_note(p); assert(!pthread_mutex_lock(p)); } while (0)
#define spin_unlock_irqrestore(p, f) do { (void)(f); unlock_note(p); assert(!pthread_mutex_unlock(p)); } while (0)
#define READ_ONCE(x) __atomic_load_n(&(x), __ATOMIC_ACQUIRE)
#define WRITE_ONCE(x, v) __atomic_store_n(&(x), (v), __ATOMIC_RELEASE)
typedef struct { int v; } atomic_t;
#define ATOMIC_INIT(x) {x}
#define atomic_read(p) __atomic_load_n(&(p)->v, __ATOMIC_RELAXED)
#define atomic_set(p, x) __atomic_store_n(&(p)->v, (x), __ATOMIC_RELAXED)
#define atomic_inc(p) ((void)__atomic_add_fetch(&(p)->v, 1, __ATOMIC_RELAXED))
#define atomic_inc_return(p) __atomic_add_fetch(&(p)->v, 1, __ATOMIC_RELAXED)
#define likely(x) (x)
#define unlikely(x) (x)
#define HZ 100
static unsigned long jiffies;
#define time_after(a, b) ((long)((b) - (a)) < 0)
#define time_before(a, b) time_after(b, a)
#define msecs_to_jiffies(ms) ((unsigned long)(ms) * HZ / 1000)
#define BIT(n) (1u << (n))
#define BITS(m, n) (~(BIT(m) - 1) & ((BIT(n) - 1) | BIT(n)))
#define TRUE 1
#define FALSE 0
#define ASSERT(x) assert(x)
#define kalMemZero(p, n) memset(p, 0, n)
#define kalMemCopy(p, q, n) memcpy(p, q, n)
#define kalMemCmp(p, q, n) memcmp(p, q, n)
#define WLAN_SET_FIELD_16(p, v) do { uint16_t t = (v); memcpy(p, &t, 2); } while (0)
#define WLAN_SET_FIELD_32(p, v) do { uint32_t t = (v); memcpy(p, &t, 4); } while (0)
#define WLAN_SET_FIELD_64(p, v) do { uint64_t t = (v); memcpy(p, &t, 8); } while (0)
#define WLAN_GET_FIELD_32(p, v) memcpy(v, p, 4)
#define OFFSET_OF(t, f) offsetof(t, f)
#define MACSTR "%02x:%02x:%02x:%02x:%02x:%02x"
#define MAC2STR(a) (a)[0], (a)[1], (a)[2], (a)[3], (a)[4], (a)[5]
#define NTOHS(x) ((uint16_t)((((x) & 0xff) << 8) | (((x) >> 8) & 0xff)))

/* Log capture: the last lines, and counts by prefix. */
#define LOG_KEEP 512
static char log_line[LOG_KEEP][400];
static unsigned log_count;
static void log_sink(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void log_sink(const char *fmt, ...)
{
	va_list args;

	assert(!pn_lock_held);
	va_start(args, fmt);
	vsnprintf(log_line[log_count % LOG_KEEP], sizeof(log_line[0]), fmt, args);
	va_end(args);
	log_count++;
}
/* %ps (function name) is a kernel-only conversion. */
#define DBGLOG(a, b, ...) do { if (!strstr(#__VA_ARGS__, "%ps")) log_sink(__VA_ARGS__); } while (0)

#define raw_smp_processor_id() 0u
#define QM_RX_BA_ENTRY_MISS_TIMEOUT_MS 200

/* --- driver configuration (values of the 6858 build) ------------------------ */
#define CFG_SUPPORT_FRAG_AGG_VALIDATION 1
#define CFG_TCP_IP_CHKSUM_OFFLOAD 1
#define CFG_SUPPORT_HOST_OFFLOAD 0
#define CFG_RFB_TRACK 1
#define CFG_SUPPORT_WED_PROXY 0
#define CFG_RX_MAX_BA_TID_NUM 8
/* A small pool: reserve = MAX - (QM - 16) = 70, as the real formula gives. */
#define CFG_NUM_OF_QM_RX_PKT_NUM 96
#define CFG_RX_MAX_PKT_NUM (54 + CFG_NUM_OF_QM_RX_PKT_NUM)
#define PKT_TYPE_NUM 10
#define MAX_BSSID_NUM 4
#define WLAN_STATUS_SUCCESS 0u
#define WLAN_STATUS_RESOURCES 1u
#define WLAN_STATUS_INVALID_PACKET 2u
#define STA_STATE_3 2
enum { MEDIA_STATE_CONNECTED = 0, MEDIA_STATE_DISCONNECTED };
enum { OP_MODE_INFRASTRUCTURE = 0, OP_MODE_ACCESS_POINT = 2 };
enum { NETWORK_TYPE_AIS = 0, NETWORK_TYPE_P2P };
enum { RX_PKT_TYPE_TX_STATUS, RX_PKT_TYPE_RX_VECTOR, RX_PKT_TYPE_RX_DATA,
	RX_PKT_TYPE_SW_DEFINED = 6 };
enum { RFB_TRACK_FREE = 1, RFB_TRACK_DATA = 4 };
enum ENUM_BAND { BAND_NULL, BAND_2G4, BAND_5G };
enum ENUM_TRAFFIC_CLASS_INDEX { TC0_INDEX };
struct HW_MAC_RX_STS_GROUP_1;
struct HW_MAC_RX_STS_GROUP_2;
struct HW_MAC_RX_STS_GROUP_5;
struct QUE_ENTRY { struct QUE_ENTRY *prNext, *prPrev; };
struct QUE { struct QUE_ENTRY *prHead, *prTail; uint32_t u4NumElem; };

#define TID_NUM 16
struct STA_RECORD {
	uint8_t ucIndex, ucWlanIndex, ucBssIndex, ucStaState;
	u_int8_t fgIsInUse, fgTransmitKeyExist;
	uint16_t au2AmsduInvalidSN[TID_NUM + 1];
	u_int8_t afgIsAmsduInvalid[TID_NUM + 1];
};
struct BSS_INFO {
	uint8_t ucBssIndex;
	int eNetworkType, eCurrentOPMode, eConnectionState;
	u_int8_t fgIsInUse, fgIsNetActive;
	struct STA_RECORD *prStaRecOfAP;
	uint8_t aucOwnMacAddr[6], aucBSSID[6];
	bool protected_bss;	/* what secIsProtectedBss() answers */
};
#define IS_BSS_ACTIVE(b) ((b)->fgIsNetActive)
#define IS_BSS_AIS(b) ((b) && (b)->eNetworkType == NETWORK_TYPE_AIS && (b)->fgIsInUse)

/* --- generated from the tree under test ------------------------------------- */
#include "amsdu-types.h"

struct WLAN_MAC_HEADER {
	uint16_t u2FrameCtrl, u2DurationID;
	uint8_t aucAddr1[6], aucAddr2[6], aucAddr3[6];
	uint16_t u2SeqCtrl;
} __attribute__((packed));	/* packed in the driver too */
struct ETH_FRAME {
	uint8_t aucDestAddr[6], aucSrcAddr[6];
	uint16_t u2TypeLen;
} __attribute__((packed));	/* packed in the driver too */
#define HAL_RX_STATUS_GET_FRAME_CTL_FIELD(g4) ((g4)->u2FrameCtl)
#define HAL_RX_STATUS_GET_TA(g4, ta) kalMemCopy(ta, &(g4)->aucTA[0], 6)
#define HAL_RX_STATUS_GET_SEQFrag_NUM(g4) ((g4)->u2SeqFrag)

struct sk_buff { uint8_t *data, *head; uint8_t cb[48]; };
struct GLUE_INFO { uint8_t fgIsEnableMon; };
struct RX_DESC_OPS_T { void *nic_rxd_get_pkt_type; };
struct mt66xx_chip_info { uint16_t rxd_size; struct RX_DESC_OPS_T *prRxDescOps; };
enum { RX_DST_NULL_DROP_COUNT, RX_DROP_TOTAL_COUNT, RX_CNT_NUM };
struct RX_CTRL {
	struct QUE rFreeSwRfbList;
	uint64_t au8PktTypeCnt[AWDL_PKT_TYPES];
	uint64_t cnt[RX_CNT_NUM];
};
#define RX_INC_CNT(c, n) ((c)->cnt[n]++)
struct ADAPTER {
	struct GLUE_INFO *prGlueInfo;
	struct mt66xx_chip_info *chip_info;
	struct RX_CTRL rRxCtrl;
	struct QUE rRxMainToNapiQue;
	struct BSS_INFO *bss[MAX_BSSID_NUM];
	struct STA_RECORD *sta_by_wlan[256];
};
#define GET_BSS_INFO_BY_INDEX(ad, i) ((i) < MAX_BSSID_NUM ? (ad)->bss[i] : NULL)
/* NAPI hand-over queue (nicRxEnqueueRfbMainToNapi / nicRxIndicateRfbMainToNapi) */
enum { SPIN_LOCK_RX_TO_NAPI = 1 };
#define RFB_TRACK_MAIN_TO_NAPI 0
static unsigned napi_lock_count __attribute__((unused));
#define KAL_ACQUIRE_SPIN_LOCK_BH(ad, c) do { (void)(ad); napi_lock_count++; } while (0)
#define KAL_RELEASE_SPIN_LOCK_BH(ad, c) do { (void)(ad); } while (0)
#define QUEUE_IS_EMPTY(q) ((q)->u4NumElem == 0)
#define QUEUE_GET_TAIL(q) ((void *)(q)->prTail)
#define QUEUE_ENTRY_SET_NEXT(e, n) (((struct QUE_ENTRY *)(e))->prNext = (struct QUE_ENTRY *)(n))
#define QUEUE_CONCATENATE_QUEUES(dst, src) do { \
	if ((src)->u4NumElem) { \
		if ((dst)->prTail) (dst)->prTail->prNext = (src)->prHead; else (dst)->prHead = (src)->prHead; \
		if ((src)->prHead) (src)->prHead->prPrev = (dst)->prTail; \
		(dst)->prTail = (src)->prTail; (dst)->u4NumElem += (src)->u4NumElem; \
		(src)->prHead = (src)->prTail = NULL; (src)->u4NumElem = 0; } } while (0)
#define NIC_RX_DEQUEUE_MOVE_ALL(ad, dst, src, lock, track) do { \
	(void)(ad); napi_lock_count++; *(dst) = *(src); \
	(src)->prHead = (src)->prTail = NULL; (src)->u4NumElem = 0; } while (0)
#define RX_GET_FREE_RFB_CNT(c) ((c)->rFreeSwRfbList.u4NumElem)
/* Same value as the driver: CFG_RX_MAX_MPDU_SIZE - rxd_size (24) with the 2352-byte build. */
#define RX_GET_PACKET_MAX_SIZE(ad) (CFG_RX_MAX_PKT_SIZE - 24u)
#define QM_RX_SET_NEXT_SW_RFB(a, b) ((a)->rQueEntry.prNext = (struct QUE_ENTRY *)(b))
#define QM_RX_GET_NEXT_SW_RFB(a) ((struct SW_RFB *)(a)->rQueEntry.prNext)
#define QUEUE_INITIALIZE(q) { (q)->prHead = NULL; (q)->prTail = NULL; (q)->u4NumElem = 0; }
#define QUEUE_GET_HEAD(q) ((void *)(q)->prHead)
#define QUEUE_GET_NEXT_ENTRY(e) ((void *)((struct QUE_ENTRY *)(e))->prNext)
#define QUEUE_INSERT_TAIL(q, e) do { \
	struct QUE_ENTRY *_e = (struct QUE_ENTRY *)(e); \
	_e->prPrev = (q)->prTail; _e->prNext = NULL; \
	if ((q)->prTail) (q)->prTail->prNext = _e; else (q)->prHead = _e; \
	(q)->prTail = _e; (q)->u4NumElem++; } while (0)
#define QUEUE_REMOVE_HEAD(q, e, T) do { \
	e = NULL; \
	if ((q)->u4NumElem == 0) break; \
	e = (T)((q)->prHead); \
	if (e) { \
		(q)->prHead = ((struct QUE_ENTRY *)(e))->prNext; \
		if ((q)->prHead) (q)->prHead->prPrev = NULL; else (q)->prTail = NULL; \
		((struct QUE_ENTRY *)(e))->prPrev = NULL; \
		((struct QUE_ENTRY *)(e))->prNext = NULL; \
		(q)->u4NumElem--; } } while (0)

/* Public declarations nic_rx.h provides. */
void nicRxAwdlCensus(struct ADAPTER *ad, struct SW_RFB *rfb);
void nicRxAwdlNote(uint8_t kind);
int nicRxAwdlCensusStart(struct ADAPTER *ad, const uint8_t *own, const uint8_t *bssid, uint8_t lease_s);
void nicRxAwdlCensusStop(struct ADAPTER *ad);
void nicRxAwdlProbe(struct ADAPTER *ad, struct SW_RFB *rfb, uint8_t stage);
void nicRxAwdlRawAmsduSet(struct ADAPTER *ad, uint8_t mode);
bool nicRxAwdlPnDrop(struct ADAPTER *ad, struct SW_RFB *rfb, const void *site);
void nicRxAwdlPnFeed(struct ADAPTER *ad, struct SW_RFB *rfb, const void *site);
void nicRxAwdlPnRekey(struct ADAPTER *ad);
struct SW_RFB *nicRxAwdlRawAmsdu(struct ADAPTER *ad, struct SW_RFB *rfb);
void nicRxAwdlAmsduSanity(struct ADAPTER *ad, struct SW_RFB *rfb);
void nicRxAwdlAmsduDst(struct SW_RFB *rfb, uint8_t null);
void nicRxAwdlSegNote(struct ADAPTER *ad, struct SW_RFB *rfb, uint32_t len);
void nicRxFillSSN(struct ADAPTER *prAdapter, struct SW_RFB *prSwRfb);
void nicRxFillEthTypeLen(struct SW_RFB *prSwRfb);

/* --- ICS sink ---------------------------------------------------------------- */
static atomic_t awdlRxFormat = ATOMIC_INIT(1);
struct ICS_BIN_LOG_HDR { uint8_t data[12]; uint16_t id, len; };
static uint64_t now_ns = 1;
static uint64_t ktime_get_boottime_ns(void) { return now_ns++; }
static void nicRxAwdlHeader(struct ADAPTER *ad, struct ICS_BIN_LOG_HDR *h, uint16_t id, uint16_t len)
{
	(void)ad;
	memset(h, 0, sizeof(*h));
	h->id = id;
	h->len = len;
}
static unsigned records_a009;
static uint8_t last_a009[AWDL_A009_BODY];
static ssize_t kalIcsWrite(void *gl, char *buffer, size_t length)
{
	struct ICS_BIN_LOG_HDR h;

	(void)gl;
	memcpy(&h, buffer, sizeof(h));
	assert(length == sizeof(h) + h.len);
	if (h.id == 0xa009) {
		assert(h.len == AWDL_A009_BODY);
		records_a009++;
		memcpy(last_a009, buffer + sizeof(h), h.len);
	}
	return length;
}

/* --- RFB pool and socket buffers ---------------------------------------------- */
#define FILE_AND_LINE_NUMBER NULL
#define GLUE_COPY_PRIV_DATA(d, s) \
	kalMemCopy(((struct sk_buff *)(d))->cb, ((struct sk_buff *)(s))->cb, sizeof(((struct sk_buff *)(d))->cb))
static unsigned dequeue_calls, dequeued, returned, setup_calls;
static int dequeue_limit = -1;	/* >= 0: hand out at most this many */
static int sanity_fail_at = -1;	/* >= 0: fail the nth sanity check */
static int setup_fail_at = -1;	/* >= 0: fail the nth clone setup */
static unsigned sanity_calls;

static void nicRxDequeueFreeQue(struct ADAPTER *ad, uint32_t num, struct QUE *que,
	uint8_t track, uint8_t *where)
{
	struct SW_RFB *rfb;
	uint32_t i;

	(void)track; (void)where;
	dequeue_calls++;
	QUEUE_INITIALIZE(que);
	for (i = 0; i < num; i++) {
		if (dequeue_limit >= 0 && i >= (uint32_t)dequeue_limit)
			break;
		QUEUE_REMOVE_HEAD(&ad->rRxCtrl.rFreeSwRfbList, rfb, struct SW_RFB *);
		if (!rfb)
			break;
		dequeued++;
		QUEUE_INSERT_TAIL(que, &rfb->rQueEntry);
	}
}
#define NIC_RX_DEQUEUE_FREE_QUE(ad, n, q, t) nicRxDequeueFreeQue(ad, n, q, t, FILE_AND_LINE_NUMBER)

#ifdef HAVE_PN
static inline void nicRxAwdlRfbClear(struct SW_RFB *prSwRfb);	/* the driver's own, from indicate.h */
#endif
static void nicRxReturnRFB(struct ADAPTER *ad, struct SW_RFB *rfb)
{
	if (!rfb)
		return;
#ifdef HAVE_PN
	nicRxAwdlRfbClear(rfb);		/* as __nicRxReturnRFB does (asserted by the runner) */
#endif
	returned++;
	QUEUE_INSERT_TAIL(&ad->rRxCtrl.rFreeSwRfbList, &rfb->rQueEntry);
}

/* Same contract as the driver's: zero from prRxStatus on, keep the track id. */
static uint32_t nicRxSetupRFB(struct ADAPTER *ad, struct SW_RFB *rfb)
{
	uint32_t id = rfb->u4RfbTrackId;

	(void)ad;
	if (setup_fail_at >= 0 && (int)setup_calls++ == setup_fail_at)
		return WLAN_STATUS_RESOURCES;
	assert(rfb->pvPacket);
	memset((uint8_t *)rfb + offsetof(struct SW_RFB, prRxStatus), 0,
		sizeof(*rfb) - offsetof(struct SW_RFB, prRxStatus));
	rfb->prRxStatus = rfb->pucRecvBuff;
	rfb->u4RfbTrackId = id;
	return WLAN_STATUS_SUCCESS;
}

static uint32_t kalDuplicateSwRfbSanity(struct SW_RFB *rfb)
{
	struct sk_buff *skb = rfb->pvPacket;

	if (sanity_fail_at >= 0 && (int)sanity_calls++ == sanity_fail_at)
		return WLAN_STATUS_INVALID_PACKET;
	if (skb->data == rfb->pucRecvBuff && skb->data == rfb->prRxStatus)
		return WLAN_STATUS_SUCCESS;
	return WLAN_STATUS_INVALID_PACKET;
}

static u_int8_t secIsProtectedBss(struct ADAPTER *ad, struct BSS_INFO *bss)
{
	(void)ad;
	return bss->protected_bss;
}

/* --- test RX descriptor --------------------------------------------------------
 * 24 bytes like the device's, but a layout of our own:
 *  [0..1] rx byte count  [2] group valid  [3] header offset  [4] header length
 *  [5] WLAN index  [6] TID  [7] flags  [8..11] DW2  [12] payload format
 *  [13] security mode  [14] offload  [15] key id
 * Groups follow in the driver's order 4, 1, 2, 3, 5 with the device's sizes.
 */
#define TRXD_SIZE 24
enum { TF_HDRTRAN = 1, TF_BC = 2, TF_MC = 4, TF_FRAG = 8, TF_FCS = 16, TF_ICV = 32,
	TF_CIPHER_MS = 64, TF_CLM = 128 };
static unsigned fill_calls;

#include "amsdu-fns.h"

static void nicRxFillRFB(struct ADAPTER *ad, struct SW_RFB *rfb)
{
	static const uint8_t size[5] = {16, 8, 8, 16, 72};	/* groups 1..5 */
	uint8_t *d = rfb->prRxStatus, flags = d[7];
	uint16_t off = TRXD_SIZE;

	fill_calls++;
	rfb->ucGroupVLD = d[2];
	if (d[2] & BIT(RX_GROUP_VLD_4)) {
		rfb->prRxStatusGroup4 = (void *)(d + off);
		off += size[3];
	}
	if (d[2] & BIT(RX_GROUP_VLD_1)) {
		rfb->prRxStatusGroup1 = (void *)(d + off);
		off += size[0];
	}
	if (d[2] & BIT(RX_GROUP_VLD_2)) {
		rfb->prRxStatusGroup2 = (void *)(d + off);
		off += size[1];
	}
	if (d[2] & BIT(RX_GROUP_VLD_3)) {
		rfb->prRxStatusGroup3 = (void *)(d + off);
		off += size[2];
	}
	if (d[2] & BIT(RX_GROUP_VLD_5)) {
		rfb->prRxStatusGroup5 = (void *)(d + off);
		off += size[4];
	}
	rfb->u2RxStatusOffst = off;
	rfb->pvHeader = d + off + d[3];
	rfb->u2RxByteCount = (uint16_t)(d[0] | (d[1] << 8));
	rfb->u2PacketLen = (uint16_t)(rfb->u2RxByteCount - (off + d[3]));
	rfb->u2HeaderLen = d[4];
	rfb->ucWlanIdx = d[5];
	rfb->prStaRec = ad->sta_by_wlan[d[5]];
	rfb->ucStaRecIdx = rfb->prStaRec ? rfb->prStaRec->ucIndex : 254;
	rfb->ucTid = d[6];
	rfb->fgHdrTran = !!(flags & TF_HDRTRAN);
	rfb->ucPayloadFormat = d[12];
	rfb->fgIcvErr = !!(flags & TF_ICV);
	rfb->ucSecMode = d[13];
	rfb->ucOFLD = d[14];
	rfb->ucKeyID = d[15];
	rfb->fgIsBC = !!(flags & TF_BC);
	rfb->fgIsMC = !!(flags & TF_MC);
	rfb->fgIsCipherMS = !!(flags & TF_CIPHER_MS);
	rfb->fgIsCipherLenMS = !!(flags & TF_CLM);
	rfb->fgIsFrag = !!(flags & TF_FRAG);
	rfb->fgIsFCS = !!(flags & TF_FCS);
	rfb->fgIsAmpdu = 0;
	rfb->fgDriverGen = FALSE;
	nicRxFillSSN(ad, rfb);
	nicRxFillEthTypeLen(rfb);
}

#endif /* AWDL_AMSDU_STUBS_H */
