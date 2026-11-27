/* Actual-source off-channel recovery checks. Kernel I/O is simulated. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
typedef unsigned char u_int8_t;
#define TRUE 1
#define FALSE 0
#define CFG_SUPPORT_ICS 1
#define WLAN_STATUS_SUCCESS 0u
#define WLAN_STATUS_ADAPTER_NOT_READY 1u
#define WLAN_STATUS_RESOURCES 2u
#define WLAN_STATUS_NOT_ACCEPTED 3u
#define WLAN_STATUS_INVALID_LENGTH 4u
#define WLAN_STATUS_INVALID_DATA 5u
#define WLAN_STATUS_NOT_SUPPORTED 6u
#define IS_BSS_INDEX_VALID(i) ((i)==0)
#define IS_BSS_INDEX_AIS(ad,i) ((void)(ad),(i)==0)
#define MAX_BSSID_NUM 2
#define GET_BSS_INFO_BY_INDEX(ad,i) ((void)(ad),(i)?&other_bss:&home_bss)
#define IS_BSS_ACTIVE(b) ((b)->active)
#define BAND_2G4 1
#define BAND_5G 2
#define CH_REQ_TYPE_ROC 0
#define CHNL_EXT_SCN 0
#define MID_MNY_AIS_REMAIN_ON_CHANNEL 3
#define MEDIA_STATE_CONNECTED 1
#define RAM_TYPE_MSG 0
#define MID_MNY_CNM_CH_ABORT 1
#define MID_MNY_AIS_CANCEL_REMAIN_ON_CHANNEL 2
#define MBOX_ID_0 0
#define MSG_SEND_METHOD_UNBUF 0
#define AWDL_STOP_NONE 0
#define AWDL_STOP_USER 1
#define AWDL_STOP_LEASE 2
#define AWDL_STOP_NO_READER 3
#define AWDL_STOP_LINK 4
#define AWDL_STOP_DRIVER_DOWN 5
#define AWDL_STOP_RETRIES 5
#define AWDL_OC_IDLE 0
#define AWDL_OC_REQUESTED 1
#define AWDL_OC_ON_CHANNEL 2
#define AWDL_OC_EV_ON_CHANNEL 1
#define AWDL_OC_EV_RETURNED 2
#define AWDL_OC_EV_CANCELLED 3
#define AWDL_OC_EV_REQUESTED 4
#define AWDL_OC_EV_DISABLED 5
#define AWDL_OC_TRIP_WATCHDOG 1
#define AWDL_OC_TRIP_CANCEL_FAIL 2
#define AWDL_OC_TRIP_LATE_RETURN 3
#define AWDL_OC_TRIP_SNAP_MISMATCH 4
#define AWDL_OC_TRIP_SKIP_CAP 5
#define DBGLOG(module, level, ...) do { if(0)printf(__VA_ARGS__); } while(0)
#define spin_lock_irqsave(lock, flags) do { (void)(lock); (flags)=0; } while(0)
#define spin_unlock_irqrestore(lock, flags) do { (void)(lock); (void)(flags); } while(0)
#define mutex_lock(lock) ((void)(lock))
#define mutex_unlock(lock) ((void)(lock))
#define time_after(a,b) ((long)((b)-(a)) < 0)
#define time_before(a,b) time_after(b,a)
#define max_t(t,a,b) ((t)(a)>(t)(b)?(t)(a):(t)(b))
#define BIT(n) (1u << (n))
#define kalMemZero(p,n) memset(p,0,n)
enum { AIS_STATE_NORMAL_TR, AIS_STATE_REQ_REMAIN_ON_CHANNEL,
 AIS_STATE_REMAIN_ON_CHANNEL, AIS_STATE_OFF_CHNL_TX, AIS_STATE_SCAN, AIS_STATE_IDLE };
struct ADAPTER { int unused; };
struct GLUE_INFO { struct ADAPTER *prAdapter; };
struct STA_RECORD { uint8_t ucIndex; bool fgIsTxAllowed; };
struct BSS_INFO { struct STA_RECORD *prStaRecOfAP; int eConnectionState,eBand,ucPrimaryChannel; bool fgIsInUse,active,fgIsAisCsaPending,fgIsAisSwitchingChnl; };
struct AIS_FSM_INFO {
 int eCurrentState, rChannelTimeoutTimer,rJoinTimeoutTimer;
 struct { unsigned u4NumElem; } rPendingReqList;
 unsigned ucIsStaRoaming;
 bool fgIsChannelRequested, fgIsChannelGranted;
 struct { uint64_t u8Cookie; } rChReqInfo;
 uint8_t ucChReqNum, ucBssIndexOfChReq, ucSeqNumOfChReq;
};
struct MSG_HDR { int eMsgId; };
struct MSG_CH_ABORT { struct MSG_HDR rMsgHdr; uint8_t ucBssIndex,ucTokenID,ucExtraChReqNum; };
struct MSG_CANCEL_REMAIN_ON_CHANNEL { struct MSG_HDR rMsgHdr; uint64_t u8Cookie; uint8_t ucBssIdx; };
struct MSG_REMAIN_ON_CHANNEL { struct MSG_HDR rMsgHdr; uint64_t u8Cookie; uint32_t u4DurationMs; uint8_t eReqType,ucChannelNum,eBand,eSco,ucBssIdx; };
struct AWDL_OC_REQ { uint64_t u8Cookie; uint16_t u2DwellMs; uint8_t ucBssIndex,ucBand,ucChannel;
#ifdef AWDL_TEST_HAS_RF_VISITS
 bool fgRfOwner;
#endif
};
struct CMD_MONITOR_SET_INFO { uint8_t ucBand,ucPriChannel; };
struct AWDL_LINK_REQ { uint8_t ucBssIndex,ucBand,ucChannel,ucOk; };
struct work_struct { int unused; };
static struct ADAPTER adapter;
static struct GLUE_INFO glue={&adapter};
static struct STA_RECORD station;
static struct BSS_INFO home_bss,other_bss;
static struct AIS_FSM_INFO ais;
static int awdl_oc_lock,awdl_lock,awdl_oc_wd,awdl_wd;
static unsigned long jiffies=10000;
static struct {
#ifdef AWDL_TEST_HAS_RF_VISITS
 struct GLUE_INFO *glue;
 unsigned long req_at;
 struct { unsigned long start; uint16_t away_ms; bool valid; } ring[8];
 uint8_t ring_pos,last_ring,trip_reason;
 bool rf_owner,rf_had_visit,tripped;
#endif
 uint64_t cookie; unsigned long home_since,deadline;
 uint32_t visits,wd_returns,seq; uint16_t dwell_ms,last_dwell_ms;
 uint8_t state,channel,band,bss_index,sta_index,cancel_fail;
} awdl_oc;
static struct {
 struct GLUE_INFO *glue; struct CMD_MONITOR_SET_INFO mon;
 unsigned long lease_end; uint8_t lease_s,no_reader_s,stop_fail,bss_index;
 bool active,offchan_ok;
} awdl;
static struct { struct ADAPTER *ad; bool active,monitor; int timer; } awdl_st;
static struct {
 struct GLUE_INFO *glue;
 struct { uint8_t bss; } saved;
 uint8_t flags;
 bool active,failed;
} awdl_rf __attribute__((unused));
static int awdl_rf_wd __attribute__((unused));
static unsigned rf_cancelled __attribute__((unused));
static void awdl_rf_clear(void) {awdl_rf.active=false;awdl_rf.flags=0;}
static bool alloc_cancel_fail,alloc_abort_fail,adapter_ready=true,reader=true;
static bool missing_ais,queued_foreign,standalone_cookie,reject_start,legal=true;
static unsigned links=1;
static unsigned aborts,events,last_event,last_reason,tx_restores,scheduled,last_delay,monitor_off,freed;
static uint8_t event_log[32];
static unsigned event_log_n;
static struct AIS_FSM_INFO *aisGetAisFsmInfo(struct ADAPTER *ad,uint8_t index) {
 (void)ad; assert(index==0); return missing_ais?NULL:&ais;
}
static struct BSS_INFO *aisGetAisBssInfo(struct ADAPTER *ad,uint8_t index) {
 (void)ad; assert(index==0); return &home_bss;
}
static void *cnmMemAlloc(struct ADAPTER *ad,int kind,size_t size) {
 (void)ad;(void)kind;
 if ((size==sizeof(struct MSG_CH_ABORT) && alloc_abort_fail) ||
     (size==sizeof(struct MSG_CANCEL_REMAIN_ON_CHANNEL) && alloc_cancel_fail))return NULL;
 void *p=calloc(1,size);assert(p);return p;
}
static void cnmMemFree(struct ADAPTER *ad,void *p) {(void)ad;free(p);freed++;}
static void mboxSendMsg(struct ADAPTER *ad,int box,struct MSG_HDR *p,int mode) {
 (void)ad;(void)box;(void)mode;assert(p->eMsgId==MID_MNY_CNM_CH_ABORT);aborts++;free(p);
}
static void qmSetStaRecTxAllowed(struct ADAPTER *ad,struct STA_RECORD *s,bool on) {
 (void)ad;assert(on);s->fgIsTxAllowed=true;tx_restores++;
}
static void cnmTimerStopTimer(struct ADAPTER *ad,int *timer) {(void)ad;(void)timer;}
static int aisFsmClearRequest(struct ADAPTER *ad,int type,uint8_t index) {
 (void)ad;(void)type;(void)index;ais.rPendingReqList.u4NumElem=0;return 1;
}
#define AIS_REQUEST_REMAIN_ON_CHANNEL 1
static void aisFsmSteps(struct ADAPTER *ad,int state,uint8_t index) {
 (void)ad;(void)index;ais.eCurrentState=state;
 if (queued_foreign) {
  ais.rChReqInfo.u8Cookie=99;ais.fgIsChannelRequested=true;
  ais.eCurrentState=AIS_STATE_REQ_REMAIN_ON_CHANNEL;
 }
}
static unsigned msecs_to_jiffies(unsigned ms) {return ms;}
static void schedule_delayed_work(int *work,unsigned delay) {(void)work;scheduled++;last_delay=delay;}
static void cancel_delayed_work_sync(int *work) {if(work==&awdl_rf_wd)rf_cancelled++;}
static void nicRxAwdlEventReason(struct ADAPTER *ad,uint8_t ev,uint8_t ch,uint8_t band,uint16_t dwell,uint8_t reason) {
 (void)ad;assert((ch==6&&band==1)||(ch==44&&band==2)||(ch==149&&band==2));
 assert(dwell>=20&&dwell<=250);
 if(ev==AWDL_OC_EV_DISABLED)assert(reason>=1&&reason<=5);else assert(reason==0);
 events++;last_event=ev;last_reason=reason;
 if(event_log_n<sizeof(event_log))event_log[event_log_n++]=ev;
}
static void nicRxAwdlEvent(struct ADAPTER *ad,uint8_t ev,uint8_t ch,uint8_t band,uint16_t dwell) {
 nicRxAwdlEventReason(ad,ev,ch,band,dwell,0);
}
static bool awdlStIndicate(struct GLUE_INFO *g,uint64_t cookie,bool ready) {
 (void)g;(void)cookie;(void)ready;return standalone_cookie;
}
static bool awdl_fixed_channel_supported(uint8_t band,uint8_t ch) {return band==2&&ch==36;}
static uint32_t awdl_monitor_send(struct GLUE_INFO *g,struct CMD_MONITOR_SET_INFO *mon,int on) {
 (void)g;(void)mon;assert(!on);monitor_off++;return WLAN_STATUS_SUCCESS;
}
static void awdl_session_clear_locked(uint8_t reason) {(void)reason;awdl.active=false;}
static bool awdl_has_reader(struct GLUE_INFO *g) {(void)g;return reader;}
static uint32_t wlanoidAwdlLinkCheck(struct ADAPTER *ad,void *p,uint32_t n,uint32_t *written) {
 (void)ad;(void)n;(void)written;((struct AWDL_LINK_REQ*)p)->ucOk=1;return WLAN_STATUS_SUCCESS;
}
static uint32_t kalIoctl(struct GLUE_INFO *g,
 uint32_t (*fn)(struct ADAPTER*,void*,uint32_t,uint32_t*),void *p,uint32_t n,uint32_t *w) {
 if(!adapter_ready)return WLAN_STATUS_ADAPTER_NOT_READY;
 return fn(g->prAdapter,p,n,w);
}
static unsigned aisGetLinkNum(struct AIS_FSM_INFO *a) {(void)a;return links;}
static bool rlmDomainIsLegalChannel(struct ADAPTER *ad,uint8_t band,uint8_t channel) {(void)ad;(void)band;(void)channel;return legal;}
static bool timerPendingTimer(int *timer) {return *timer!=0;}
static unsigned jiffies_to_msecs(unsigned long t) {return (unsigned)t;}
static void aisFsmRunEventRemainOnChannel(struct ADAPTER *ad,struct MSG_HDR *hdr) {
 struct MSG_REMAIN_ON_CHANNEL *m=(void*)hdr;ais.rChReqInfo.u8Cookie=m->u8Cookie;
 if(reject_start) {ais.eCurrentState=AIS_STATE_SCAN;ais.rPendingReqList.u4NumElem=1;}
 else {ais.eCurrentState=AIS_STATE_REQ_REMAIN_ON_CHANNEL;ais.fgIsChannelRequested=true;station.fgIsTxAllowed=false;}
 cnmMemFree(ad,hdr);
}
#include "offchannel-extracted.h"
static void reset(void) {
 memset(&home_bss,0,sizeof home_bss);memset(&other_bss,0,sizeof other_bss);
 memset(&awdl_oc,0,sizeof awdl_oc);memset(&awdl,0,sizeof awdl);memset(&ais,0,sizeof ais);
 awdl_oc.state=AWDL_OC_ON_CHANNEL;awdl_oc.cookie=AWDL_OC_COOKIE_PREFIX<<32|1;
 awdl_oc.channel=44;awdl_oc.band=2;awdl_oc.dwell_ms=20;awdl_oc.sta_index=7;
 ais.eCurrentState=AIS_STATE_REMAIN_ON_CHANNEL;ais.fgIsChannelGranted=true;
 ais.rChReqInfo.u8Cookie=awdl_oc.cookie;ais.ucChReqNum=1;
 home_bss.prStaRecOfAP=&station;home_bss.eConnectionState=MEDIA_STATE_CONNECTED;
 station.ucIndex=7;station.fgIsTxAllowed=false;
 awdl.active=true;awdl.offchan_ok=true;awdl.glue=&glue;awdl.mon.ucBand=2;awdl.mon.ucPriChannel=36;
 alloc_cancel_fail=alloc_abort_fail=missing_ais=queued_foreign=standalone_cookie=false;
 adapter_ready=reader=legal=true;reject_start=false;links=1;aborts=events=tx_restores=scheduled=monitor_off=freed=0;
 last_event=last_reason=last_delay=event_log_n=0;memset(&awdl_st,0,sizeof awdl_st);memset(&awdl_rf,0,sizeof awdl_rf);
}
static void reset_start(void) {
 reset();awdl_oc.state=AWDL_OC_IDLE;ais.eCurrentState=AIS_STATE_NORMAL_TR;
 ais.fgIsChannelGranted=ais.fgIsChannelRequested=false;
 station.fgIsTxAllowed=true;home_bss.eBand=2;home_bss.ucPrimaryChannel=36;
}
int main(void) {
 reset();assert(awdl_offchan_cancel_locked()==0);assert(aborts==1&&awdl_oc.state==0);
 assert(station.fgIsTxAllowed&&last_event==AWDL_OC_EV_CANCELLED);
 reset();alloc_cancel_fail=true;
 for(unsigned i=0;i<300;i++)assert(awdl_offchan_cancel_locked()==-EIO);
 assert(awdl_oc.state!=0&&ais.fgIsChannelGranted&&awdl_oc.cancel_fail==AWDL_OC_CANCEL_RETRIES);
 assert(last_delay==AWDL_OC_CANCEL_BACKOFF_MS&&!tx_restores&&!events);
 alloc_cancel_fail=false;assert(awdl_offchan_cancel_locked()==0&&aborts==1);
 reset();alloc_abort_fail=true;aisFsmReleaseCh(&adapter,0);
 assert(ais.fgIsChannelGranted&&!aborts);
 assert(awdl_offchan_cancel_locked()==-EIO&&awdl_oc.state!=0&&!station.fgIsTxAllowed);
 alloc_abort_fail=false;assert(awdl_offchan_cancel_locked()==0&&aborts==1&&station.fgIsTxAllowed);
 reset();alloc_abort_fail=true;aisFsmReleaseCh(&adapter,0);
 assert(awdlOffchanIndicate(&glue,awdl_oc.cookie,false));
 assert(awdl_oc.state==AWDL_OC_ON_CHANNEL&&!events&&!tx_restores&&scheduled);
 ais.eCurrentState=AIS_STATE_NORMAL_TR;alloc_abort_fail=false;
 assert(awdl_offchan_cancel_locked()==0&&aborts==1&&station.fgIsTxAllowed);
 reset();aisFsmReleaseCh(&adapter,0);
 assert(awdlOffchanIndicate(&glue,awdl_oc.cookie,false));
 assert(awdl_oc.state==0&&last_event==AWDL_OC_EV_RETURNED&&station.fgIsTxAllowed);
 reset();queued_foreign=true;assert(awdl_offchan_cancel_locked()==0);
 assert(ais.fgIsChannelRequested&&!station.fgIsTxAllowed&&awdl_oc.state==0);
 unsigned event_count=events;
 assert(awdlOffchanIndicate(&glue,awdl_oc.cookie,false));
 assert(!station.fgIsTxAllowed&&events==event_count);
 assert(awdlOffchanIndicate(&glue,awdl_oc.cookie,true));
 assert(awdl_oc.state==0&&events==event_count);
 reset();assert(!awdlOffchanIndicate(&glue,123,true));assert(awdl_oc.state==2&&!events);
 standalone_cookie=true;assert(awdlOffchanIndicate(&glue,123,true));assert(awdl_oc.state==2&&!events);
 reset();missing_ais=true;uint32_t written;
 assert(wlanoidAwdlOffchanCancel(&adapter,NULL,0,&written)==WLAN_STATUS_ADAPTER_NOT_READY);
 assert(awdl_oc.state!=0&&!events);missing_ais=false;
 for(unsigned reason=AWDL_STOP_USER;reason<=AWDL_STOP_NO_READER;reason++) {
  reset();alloc_cancel_fail=true;assert(awdl_session_stop_locked(reason)==-EIO);
  assert(awdl.active&&!awdl.offchan_ok&&awdl_oc.state!=0&&!monitor_off);
  alloc_cancel_fail=false;assert(awdl_session_stop_locked(reason)==0&&!awdl.active&&monitor_off==1);
 }
 reset();alloc_cancel_fail=true;awdl.lease_s=1;awdl.lease_end=jiffies-1;
 awdl_watchdog(NULL);assert(awdl.active&&awdl_oc.state!=0&&!monitor_off);
 alloc_cancel_fail=false;awdl_watchdog(NULL);assert(!awdl.active&&monitor_off);
 reset();alloc_cancel_fail=true;reader=false;
 for(unsigned n=0;n<AWDL_NO_READER_GRACE_S;n++)awdl_watchdog(NULL);
 assert(awdl.active&&awdl_oc.state!=0&&!monitor_off);
 alloc_cancel_fail=false;awdl_watchdog(NULL);assert(!awdl.active&&monitor_off);
 reset();adapter_ready=false;assert(awdl_offchan_cancel_locked()==-EIO&&awdl_oc.state!=0);
 awdlSessionTeardown(&glue);assert(awdl_oc.state==0&&!awdl.active&&awdl.glue==NULL);
 assert(awdl_offchan_cancel_locked()==0);
 reset_start();assert(awdl_offchan_start_locked(&glue,44,20)==0);
 assert(awdl_oc.state==AWDL_OC_REQUESTED&&awdl_oc.visits==1&&awdl_oc.deadline==jiffies+170);
 assert(awdl_offchan_start_locked(&glue,44,20)==-EBUSY);
 reset_start();assert(awdl_offchan_start_locked(&glue,36,20)==-EINVAL);
 assert(awdl_offchan_start_locked(&glue,44,19)==-EINVAL);
 assert(awdl_offchan_start_locked(&glue,44,251)==-EINVAL);
 awdl.active=false;assert(awdl_offchan_start_locked(&glue,44,20)==-EPERM);
 reset_start();awdl.offchan_ok=false;assert(awdl_offchan_start_locked(&glue,44,20)==-EPERM);
 for(unsigned gate=0;gate<9;gate++) {
  reset_start();
  switch(gate) {
   case 0:ais.eCurrentState=AIS_STATE_SCAN;break;
   case 1:ais.rJoinTimeoutTimer=1;break;
   case 2:ais.rPendingReqList.u4NumElem=1;break;
   case 3:ais.ucIsStaRoaming=1;break;
   case 4:ais.fgIsChannelRequested=true;break;
   case 5:ais.fgIsChannelGranted=true;break;
   case 6:home_bss.fgIsAisCsaPending=true;break;
   case 7:home_bss.fgIsAisSwitchingChnl=true;break;
   default:station.fgIsTxAllowed=false;break;
  }
  assert(awdl_offchan_start_locked(&glue,44,20)==-EBUSY&&awdl_oc.state==0);
 }
 reset_start();legal=false;assert(awdl_offchan_start_locked(&glue,44,20)==-EOPNOTSUPP);
 reset_start();links=2;assert(awdl_offchan_start_locked(&glue,44,20)==-EOPNOTSUPP);
 reset_start();other_bss.fgIsInUse=other_bss.active=true;other_bss.eConnectionState=MEDIA_STATE_CONNECTED;
 assert(awdl_offchan_start_locked(&glue,44,20)==-EOPNOTSUPP);
 reset_start();awdl_oc.visits=1;awdl_oc.home_since=jiffies;awdl_oc.last_dwell_ms=100;
 assert(awdl_offchan_start_locked(&glue,44,20)==-EAGAIN);
 reset_start();reject_start=true;assert(awdl_offchan_start_locked(&glue,44,20)==-EBUSY);
 assert(awdl_oc.state==0&&!ais.rPendingReqList.u4NumElem);
 reset_start();reject_start=alloc_cancel_fail=true;
 assert(awdl_offchan_start_locked(&glue,44,20)==0&&awdl_oc.state!=0&&scheduled);
 alloc_cancel_fail=false;assert(awdl_offchan_cancel_locked()==0&&awdl_oc.state==0);
#ifdef AWDL_TEST_HAS_RF
 awdl.glue=NULL;awdl_st.active=false;awdl_rf.active=true;awdl_rf.glue=&glue;rf_cancelled=0;
 struct GLUE_INFO foreign_glue=glue;
 awdlSessionTeardown(&foreign_glue);assert(awdl_rf.active&&rf_cancelled==0);
 awdlSessionTeardown(&glue);assert(!awdl_rf.active&&awdl_rf.glue==NULL&&rf_cancelled==1);
#endif
#ifdef AWDL_TEST_HAS_RF_VISITS
 /* M1: op6 + AWDL_RF_F_VISITS ownership, event order, cancel glue, duty cap, and circuit breaker */
 reset_start();awdl.active=false;awdl.glue=NULL;
 awdl_rf.active=true;awdl_rf.glue=&glue;awdl_rf.flags=0;
 assert(awdl_offchan_start_locked(&glue,44,20)==-EPERM);
 awdl_rf.flags=AWDL_RF_F_VISITS;
 event_log_n=0;jiffies=20000;
 assert(awdl_offchan_start_locked(&glue,44,20)==0);
 assert(awdl_oc.rf_owner&&awdl_oc.rf_had_visit&&awdl_oc.glue==&glue);
 assert(awdlOffchanIndicate(&glue,awdl_oc.cookie,true));
 jiffies+=20;aisFsmReleaseCh(&adapter,0);ais.eCurrentState=AIS_STATE_NORMAL_TR;
 assert(awdlOffchanIndicate(&glue,awdl_oc.cookie,false));
 assert(event_log_n==3&&event_log[0]==AWDL_OC_EV_REQUESTED&&event_log[1]==AWDL_OC_EV_ON_CHANNEL&&event_log[2]==AWDL_OC_EV_RETURNED);
 assert(!awdl_oc.tripped);

 /* Cancel uses op6 glue when op2 is idle */
 jiffies+=100;
 assert(awdl_offchan_start_locked(&glue,44,40)==0);
 assert(awdlOffchanIndicate(&glue,awdl_oc.cookie,true));
 assert(awdl_offchan_cancel_locked()==0&&awdl_oc.state==AWDL_OC_IDLE&&last_event==AWDL_OC_EV_CANCELLED);

 /* Duty cap: four 100 ms requests 200 ms apart -> 4th gets -EAGAIN */
 reset_start();awdl.active=false;awdl.glue=NULL;
 awdl_rf.active=true;awdl_rf.glue=&glue;awdl_rf.flags=AWDL_RF_F_VISITS;
 jiffies=30000;
 for(int k=0;k<3;k++) {
  assert(awdl_offchan_start_locked(&glue,44,100)==0);
  assert(awdlOffchanIndicate(&glue,awdl_oc.cookie,true));
  jiffies+=100;aisFsmReleaseCh(&adapter,0);ais.eCurrentState=AIS_STATE_NORMAL_TR;
  assert(awdlOffchanIndicate(&glue,awdl_oc.cookie,false));
  jiffies+=100;
 }
 assert(awdl_offchan_start_locked(&glue,44,100)==-EAGAIN);
 jiffies+=500; /* oldest 100 ms visit ages past 1000 ms window */
 assert(awdl_offchan_start_locked(&glue,44,100)==0);
 jiffies+=100;aisFsmReleaseCh(&adapter,0);ais.eCurrentState=AIS_STATE_NORMAL_TR;
 assert(awdlOffchanIndicate(&glue,awdl_oc.cookie,false));

 /* Circuit breaker: late return (> dwell + 50 ms), cancel fail, watchdog return */
 reset_start();awdl.active=false;awdl.glue=NULL;
 awdl_rf.active=true;awdl_rf.glue=&glue;awdl_rf.flags=AWDL_RF_F_VISITS;
 jiffies=40000;
 assert(awdl_offchan_start_locked(&glue,44,40)==0);
 jiffies+=91;aisFsmReleaseCh(&adapter,0);ais.eCurrentState=AIS_STATE_NORMAL_TR;
 event_log_n=0;
 assert(awdlOffchanIndicate(&glue,awdl_oc.cookie,false));
 assert(awdl_oc.tripped&&awdl_oc.trip_reason==AWDL_OC_TRIP_LATE_RETURN);
 assert(event_log_n==2&&event_log[0]==AWDL_OC_EV_RETURNED&&event_log[1]==AWDL_OC_EV_DISABLED&&last_reason==AWDL_OC_TRIP_LATE_RETURN);
 /* Subsequent start gets -EPERM, and repeated trip does not emit a second event 5 */
 jiffies+=200;
 assert(awdl_offchan_start_locked(&glue,44,40)==-EPERM);
 unsigned ev_before=events;
 awdl_oc_trip(&adapter,AWDL_OC_TRIP_WATCHDOG);
 assert(events==ev_before);

 /* Cancel failure under op6 trips reason 2 */
 reset_start();awdl.active=false;awdl.glue=NULL;
 awdl_rf.active=true;awdl_rf.glue=&glue;awdl_rf.flags=AWDL_RF_F_VISITS;
 jiffies=50000;
 assert(awdl_offchan_start_locked(&glue,44,40)==0);
 alloc_cancel_fail=true;
 assert(awdl_offchan_cancel_locked()==-EIO);
 assert(awdl_oc.tripped&&last_event==AWDL_OC_EV_DISABLED&&last_reason==AWDL_OC_TRIP_CANCEL_FAIL);
 alloc_cancel_fail=false;assert(awdl_offchan_cancel_locked()==0);

 /* Watchdog return under op6 trips reason 1 */
 reset_start();awdl.active=false;awdl.glue=NULL;
 awdl_rf.active=true;awdl_rf.glue=&glue;awdl_rf.flags=AWDL_RF_F_VISITS;
 jiffies=60000;
 assert(awdl_offchan_start_locked(&glue,44,40)==0);
 jiffies=awdl_oc.deadline;
 event_log_n=0;
 awdl_offchan_watchdog(NULL);
 assert(awdl_oc.tripped&&awdl_oc.trip_reason==AWDL_OC_TRIP_WATCHDOG&&awdl_oc.wd_returns==1);
 assert(event_log_n==2&&event_log[0]==AWDL_OC_EV_DISABLED&&event_log[1]==AWDL_OC_EV_CANCELLED);
#endif
 puts("PASS: actual-source cancellation, abort allocation, expiry, late/foreign callbacks, Stop, lease, reader loss, teardown, admission and failed withdrawal");
 return 0;
}
