/* Real driver request/watchdog functions, with a deterministic AIS/CNM model. */
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BIT(n) (1U << (n))
#define BITS(m, n) (~(BIT(m) - 1) & ((BIT(n) - 1) | BIT(n)))
#define min_t(t, a, b) ((t)(a) < (t)(b) ? (t)(a) : (t)(b))
#define max_t(t, a, b) ((t)(a) > (t)(b) ? (t)(a) : (t)(b))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#include "extracted.h"

typedef uint8_t u_int8_t;
#define CFG_SUPPORT_ICS 1
#define FALSE 0
#define TRUE 1
#define WLAN_STATUS_SUCCESS 0
#define WLAN_STATUS_PENDING 1
#define WLAN_STATUS_RESOURCES 2
#define WLAN_STATUS_NOT_ACCEPTED 3
#define RAM_TYPE_MSG 0
#define MID_MNY_AIS_REMAIN_ON_CHANNEL 0
#define MID_MNY_AIS_CANCEL_REMAIN_ON_CHANNEL 1
#define CH_REQ_TYPE_ROC 0
#define CHNL_EXT_SCN 0
#define MEDIA_STATE_CONNECTED 1
#define IS_BSS_ACTIVE(bss) ((bss)->active)
#define kalMemZero(p, n) memset(p, 0, n)
#define DBGLOG(c, l, ...) do { if (0) fprintf(stderr, __VA_ARGS__); } while (0)
#define time_after_eq(a, b) ((long)((a) - (b)) >= 0)
#define msecs_to_jiffies(n) (n)
#define jiffies_to_msecs(n) (n)
static unsigned long jiffies;
enum { AIS_STATE_IDLE, AIS_STATE_SCAN, AIS_STATE_REQ_REMAIN_ON_CHANNEL,
       AIS_STATE_REMAIN_ON_CHANNEL, AIS_STATE_NORMAL_TR, AIS_STATE_SEARCH };
enum { AIS_REQUEST_SCAN, AIS_REQUEST_REMAIN_ON_CHANNEL, AIS_REQUEST_RECONNECT };
struct TIMER { bool running; unsigned long deadline; };
struct CMD_MONITOR_SET_INFO { int unused; };
struct MSG_HDR { int eMsgId; };
struct MSG_REMAIN_ON_CHANNEL {
	struct MSG_HDR rMsgHdr;
	uint64_t u8Cookie;
	uint32_t u4DurationMs;
	int eReqType, eBand, eSco;
	uint8_t ucChannelNum, ucBssIdx;
};
struct MSG_CANCEL_REMAIN_ON_CHANNEL {
	struct MSG_HDR rMsgHdr;
	uint64_t u8Cookie;
	uint8_t ucBssIdx;
};
struct AIS_FSM_INFO {
	int eCurrentState;
	bool fgIsChannelRequested, fgIsChannelGranted;
	struct TIMER rJoinTimeoutTimer, rChannelTimeoutTimer;
	struct { unsigned u4NumElem; } rPendingReqList;
	struct {
		uint64_t u8Cookie;
		int eBand, eSco, eReqType;
		uint8_t ucChannelNum;
		uint32_t u4DurationMs;
	} rChReqInfo;
	uint32_t u4ChGrantedInterval;
	int queue[32];
};
struct BSS_INFO { bool active; int eConnectionState; };
struct ADAPTER;
struct GLUE_INFO { struct ADAPTER *prAdapter; };
struct ADAPTER {
	struct GLUE_INFO *prGlueInfo;
	struct AIS_FSM_INFO ais;
	struct BSS_INFO bss;
	bool other, missing;
};
static struct ADAPTER ad;
static struct GLUE_INFO glue;
static bool reader, fail_alloc, fail_insert;
static uint32_t monitor_status;
static unsigned requests;
void awdlStandaloneRequestStarted(struct ADAPTER *, uint8_t);
u_int8_t awdlStandaloneAllowRoc(struct ADAPTER *, uint8_t, uint64_t);
static uint32_t awdlStStop(struct ADAPTER *, uint8_t);
static uint32_t awdlStEnableMonitor(struct ADAPTER *);
static struct AIS_FSM_INFO *aisGetAisFsmInfo(struct ADAPTER *a, uint8_t i)
{ return a->missing || i ? NULL : &a->ais; }
static struct BSS_INFO *aisGetAisBssInfo(struct ADAPTER *a, uint8_t i)
{ return a->missing || i ? NULL : &a->bss; }
static bool awdlStOtherActive(struct ADAPTER *a, uint8_t i)
{ (void)i; return a->other; }
static bool timerPendingTimer(struct TIMER *t) { return t->running; }
static void cnmTimerStartTimer(struct ADAPTER *a, struct TIMER *t, unsigned n)
{ (void)a; t->running = true; t->deadline = jiffies + n; }
static void cnmTimerStopTimer(struct ADAPTER *a, struct TIMER *t)
{ (void)a; t->running = false; }
static void *cnmMemAlloc(struct ADAPTER *a, int pool, size_t n)
{
	(void)a; (void)pool;
	if (fail_alloc) { fail_alloc = false; return NULL; }
	return calloc(1, n);
}
static void cnmMemFree(struct ADAPTER *a, void *p) { (void)a; free(p); }
static bool ics_get_onoff(struct GLUE_INFO *g) { (void)g; return reader; }
static unsigned ics_reader_count(struct GLUE_INFO *g) { (void)g; return reader; }
static void nicRxAwdlEvent(struct ADAPTER *a, int event, int ch, int band, int ms)
{ (void)a; (void)event; (void)ch; (void)band; (void)ms; }
static uint32_t awdlStMonitor(struct ADAPTER *a, uint8_t enable)
{ (void)a; (void)enable; return monitor_status; }
static bool aisFsmIsRequestPending(struct ADAPTER *a, int kind, bool remove,
	void *out, uint8_t bss)
{
	assert(!remove && !out && !bss);
	for (unsigned i = 0; i < a->ais.rPendingReqList.u4NumElem; i++)
		if (a->ais.queue[i] == kind) return true;
	return false;
}
static bool aisFsmInsertRequest(struct ADAPTER *a, int kind, uint8_t bss)
{
	assert(!bss);
	if (fail_insert) return false;
	unsigned *n = &a->ais.rPendingReqList.u4NumElem;
	assert(*n < ARRAY_SIZE(a->ais.queue));
	a->ais.queue[(*n)++] = kind;
	if (kind == AIS_REQUEST_REMAIN_ON_CHANNEL) requests++;
	return true;
}
static bool aisFsmClearRequest(struct ADAPTER *a, int kind, uint8_t bss)
{
	assert(!bss);
	unsigned write = 0, n = a->ais.rPendingReqList.u4NumElem;
	for (unsigned i = 0; i < n; i++)
		if (a->ais.queue[i] != kind) a->ais.queue[write++] = a->ais.queue[i];
	a->ais.rPendingReqList.u4NumElem = write;
	return write != n;
}
static void aisFsmReleaseCh(struct ADAPTER *a, uint8_t bss)
{ assert(!bss); a->ais.fgIsChannelRequested = a->ais.fgIsChannelGranted = false; }
static void aisFsmSteps(struct ADAPTER *a, int state, uint8_t bss)
{
	assert(!bss);
	if (state == AIS_STATE_IDLE && a->ais.rPendingReqList.u4NumElem) {
		int next = a->ais.queue[0];
		unsigned n = --a->ais.rPendingReqList.u4NumElem;
		memmove(a->ais.queue, a->ais.queue + 1, n * sizeof(int));
		state = next == AIS_REQUEST_SCAN ? AIS_STATE_SCAN :
			next == AIS_REQUEST_REMAIN_ON_CHANNEL ? AIS_STATE_REQ_REMAIN_ON_CHANNEL : AIS_STATE_SEARCH;
	}
	a->ais.eCurrentState = state;
	if (state == AIS_STATE_REQ_REMAIN_ON_CHANNEL) {
		awdlStandaloneRequestStarted(a, bss);
		a->ais.fgIsChannelRequested = true;
	}
}

#include "extracted.h.fsm"

static uint32_t awdlStEnableMonitor(struct ADAPTER *a)
{ (void)a; awdl_st.monitor = true; return monitor_status; }
static void reset(void)
{
	memset(&ad, 0, sizeof(ad)); memset(&awdl_st, 0, sizeof(awdl_st));
	glue.prAdapter = &ad; ad.prGlueInfo = &glue; ad.bss.active = true;
	reader = true; fail_alloc = fail_insert = false; monitor_status = 0; requests = 0;
	jiffies = 10000; awdl_st.ad = &ad; awdl_st.active = true;
	awdl_st.expires = jiffies + 60000; awdl_st.channel = 44; awdl_st.dwell = 5000;
	awdl_st.gap_start = jiffies;
#if AWDL_FIFO_REGRANT
	assert(awdlStRequest(&ad, false) == WLAN_STATUS_SUCCESS);
#else
	assert(awdlStRequest(&ad) == WLAN_STATUS_SUCCESS);
#endif
}
static void grant(void)
{
	ad.ais.eCurrentState = AIS_STATE_REMAIN_ON_CHANNEL;
	ad.ais.fgIsChannelRequested = false; ad.ais.fgIsChannelGranted = true;
	ad.ais.u4ChGrantedInterval = 5000;
	assert(awdlStIndicate(&glue, awdl_st.cookie, true));
	awdlStWatchdog(&ad, 0); assert(awdl_st.monitor);
}
static void expire_into_scan(void)
{
	if (!aisFsmIsRequestPending(&ad, AIS_REQUEST_SCAN, false, NULL, 0))
		assert(aisFsmInsertRequest(&ad, AIS_REQUEST_SCAN, 0));
	assert(awdlStIndicate(&glue, awdl_st.cookie, false));
	aisFsmReleaseCh(&ad, 0); aisFsmSteps(&ad, AIS_STATE_IDLE, 0);
	assert(ad.ais.eCurrentState == AIS_STATE_SCAN && !awdl_st.monitor);
}
int main(void)
{
	/* Behavioral E4 regression: a new scan arrives during the old idle race. */
	reset(); grant(); expire_into_scan(); awdlStWatchdog(&ad, 0);
	jiffies += 3000; aisFsmSteps(&ad, AIS_STATE_IDLE, 0); jiffies += 20;
	if (ad.ais.eCurrentState == AIS_STATE_IDLE) ad.ais.eCurrentState = AIS_STATE_SCAN;
	else assert(aisFsmInsertRequest(&ad, AIS_REQUEST_SCAN, 0));
	awdlStWatchdog(&ad, 0);
	if (ad.ais.eCurrentState == AIS_STATE_REQ_REMAIN_ON_CHANNEL) grant();
	jiffies += 1100; awdlStWatchdog(&ad, 0);
	assert(awdl_st.active && awdlStReady(&ad) && awdl_st.grants == 2);
	assert(awdlStStop(&ad, AWDL_ST_STOP_USER) == 0);

	reset(); grant();
	for (unsigned cycle = 0; cycle < 10; cycle++) {
		awdl_st.expires = jiffies + 60000;
		jiffies += 5000; expire_into_scan(); awdlStWatchdog(&ad, 0);
		/* Regression: reserve FIFO position before another scan can steal idle. */
		assert(requests == cycle + 1);
		assert(aisFsmIsRequestPending(&ad, AIS_REQUEST_REMAIN_ON_CHANNEL, false, NULL, 0));
		for (int i = 0; i < 29; i++) {
			jiffies += 100; awdlStWatchdog(&ad, 0);
			assert(awdl_st.active && requests == cycle + 1);
		}
		jiffies += 100; aisFsmSteps(&ad, AIS_STATE_IDLE, 0);
		assert(ad.ais.eCurrentState == AIS_STATE_REQ_REMAIN_ON_CHANNEL);
		/* E4's next scan arrives 20 ms after completion, before watchdog tick. */
		jiffies += 20; assert(aisFsmInsertRequest(&ad, AIS_REQUEST_SCAN, 0));
		assert(ad.ais.eCurrentState == AIS_STATE_REQ_REMAIN_ON_CHANNEL);
		awdlStWatchdog(&ad, 0); assert(awdl_st.active); grant();
	}
	assert(awdl_st.grants == 11);
	assert(awdlStStop(&ad, AWDL_ST_STOP_USER) == 0 && !awdl_st.active);

	/* A queued scan may not extend either the gap deadline or grant timeout. */
	reset(); grant(); expire_into_scan(); awdlStWatchdog(&ad, 0);
	jiffies += 4000; awdl_st.expires = jiffies + 60000; awdlStWatchdog(&ad, 0);
	assert(!awdl_st.active && !ad.ais.rPendingReqList.u4NumElem);
	reset(); grant(); expire_into_scan(); awdlStWatchdog(&ad, 0);
	jiffies += 3000; aisFsmSteps(&ad, AIS_STATE_IDLE, 0);
	jiffies += 499; awdlStWatchdog(&ad, 0); assert(awdl_st.active);
	jiffies++; awdlStWatchdog(&ad, 0); assert(!awdl_st.active && awdl_st.reason == AWDL_ST_STOP_ERROR);
	for (unsigned why = 0; why < 8; why++) {
		reset(); grant(); expire_into_scan();
		if (why == 0) fail_alloc = true;
		if (why == 1) fail_insert = true;
		if (why == 2) reader = false;
		if (why == 3) ad.other = true;
		if (why == 4) ad.bss.eConnectionState = MEDIA_STATE_CONNECTED;
		if (why == 5) ad.ais.rChReqInfo.u8Cookie++;
		if (why == 6) ad.ais.rJoinTimeoutTimer.running = true;
		if (why == 7) awdl_st.expires = jiffies;
		awdlStWatchdog(&ad, 0); assert(!awdl_st.active);
	}
	reset(); grant(); expire_into_scan(); awdlStWatchdog(&ad, 0);
	assert(aisFsmClearRequest(&ad, AIS_REQUEST_REMAIN_ON_CHANNEL, 0));
	awdlStWatchdog(&ad, 0); assert(!awdl_st.active);
	reset(); grant(); expire_into_scan(); awdlStWatchdog(&ad, 0);
	assert(awdlStandaloneAllowRoc(&ad, 0, 123));
	assert(!awdl_st.active && !ad.ais.rPendingReqList.u4NumElem);
	/* A user connection queued before our ROC keeps its FIFO position. */
	reset(); grant(); expire_into_scan();
	assert(aisFsmInsertRequest(&ad, AIS_REQUEST_RECONNECT, 0));
	awdlStWatchdog(&ad, 0); jiffies += 3000; aisFsmSteps(&ad, AIS_STATE_IDLE, 0);
	assert(ad.ais.eCurrentState == AIS_STATE_SEARCH);
	awdlStWatchdog(&ad, 0); assert(!awdl_st.active && ad.ais.eCurrentState == AIS_STATE_SEARCH);
	assert(!ad.ais.rPendingReqList.u4NumElem);
	/* Death and a failed cleanup allocation also remove our queued ROC on retry. */
	reset(); grant(); expire_into_scan(); awdlStWatchdog(&ad, 0); reader = false;
	fail_alloc = true; awdlStWatchdog(&ad, 0); assert(awdl_st.active);
	jiffies += 100; awdlStWatchdog(&ad, 0);
	assert(!awdl_st.active && !ad.ais.rPendingReqList.u4NumElem);
	/* Gap and lease arithmetic remain valid across the clock's unsigned wrap. */
	reset(); grant(); jiffies = ULONG_MAX - 1000; awdl_st.expires = jiffies + 6000;
	expire_into_scan(); awdlStWatchdog(&ad, 0); jiffies += 3000;
	aisFsmSteps(&ad, AIS_STATE_IDLE, 0); grant(); assert(awdl_st.max_gap_ms == 3000);
	assert(awdlStStop(&ad, AWDL_ST_STOP_USER) == 0);
	/* With standalone off the extra AIS hook has no state or timer effect. */
	reset(); awdl_st.active = false;
	unsigned long deadline = awdl_st.requested_until;
	jiffies += 100; awdlStandaloneRequestStarted(&ad, 0); awdlStWatchdog(&ad, 0);
	assert(awdl_st.requested_until == deadline && requests == 0);
	puts("FIFO regrant: repeated scans, no duplicates, deadlines, failures and ownership loss passed");
	return 0;
}
