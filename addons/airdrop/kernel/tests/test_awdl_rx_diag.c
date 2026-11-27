#include <assert.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <sys/types.h>
#define DEFINE_SPINLOCK(n) pthread_mutex_t n=PTHREAD_MUTEX_INITIALIZER
#define spin_lock_irqsave(p,f) do {(f)=0;assert(!pthread_mutex_lock(p));}while(0)
#define spin_unlock_irqrestore(p,f) do {(void)(f);assert(!pthread_mutex_unlock(p));}while(0)
#define READ_ONCE(x) __atomic_load_n(&(x),__ATOMIC_ACQUIRE)
#define WRITE_ONCE(x,v) __atomic_store_n(&(x),(v),__ATOMIC_RELEASE)
#define kalMemZero(p,n) memset(p,0,n)
#define kalMemCopy(p,q,n) memcpy(p,q,n)
#define kalMemCmp(p,q,n) memcmp(p,q,n)
static void log_sink(const char *f,...) {(void)f;}
#define DBGLOG(a,b,...) do {if(0)log_sink(__VA_ARGS__);}while(0)
#define BIT(n) (1u<<(n))
#define RX_GET_PACKET_MAX_SIZE(ad) 128u
#define CFG_RX_MAX_PKT_SIZE 128u
#define QM_RX_BA_ENTRY_MISS_TIMEOUT_MS 200
#define WLAN_SET_FIELD_16(p,v) do {uint16_t t=(v);memcpy(p,&t,2);}while(0)
#define WLAN_SET_FIELD_32(p,v) do {uint32_t t=(v);memcpy(p,&t,4);}while(0)
#define WLAN_SET_FIELD_64(p,v) do {uint64_t t=(v);memcpy(p,&t,8);}while(0)
#define WLAN_GET_FIELD_32(p,v) memcpy(v,p,4)
#include "awdl_census_stubs.h"
struct ICS_BIN_LOG_HDR {uint8_t data[12];uint16_t id,len;};
struct SW_RFB {
 uint8_t *pucRecvBuff;void *pvHeader,*prRxStatus;
 uint16_t u2RxByteCount,u2PacketLen,u2SSN;
 uint8_t ucWlanIdx,ucStaRecIdx,ucGroupVLD,ucTid,ucChnlNum,eRfBand;
 uint8_t fgHdrTran,fgDataFrame,fgReorderBuffer,ucPayloadFormat;
#ifdef AWDL_HAVE_AMSDU
 struct HW_MAC_RX_STS_GROUP_1 *prRxStatusGroup1;struct HW_MAC_RX_STS_GROUP_4 *prRxStatusGroup4;
#endif
};
static uint64_t now=1;
static uint64_t ktime_get_boottime_ns(void) {return now++;}
static void nicRxAwdlHeader(struct ADAPTER *ad,struct ICS_BIN_LOG_HDR *h,uint16_t id,uint16_t len) {memset(h,0,sizeof(*h));h->id=id;h->len=len;}
static unsigned emitted,samples,summaries,census_records,amsdu_records;static bool full;static uint8_t last[336],last008[256],last009[512];
static ssize_t kalIcsWrite(void *gl,char *buffer,size_t length) {
 struct ICS_BIN_LOG_HDR h;memcpy(&h,buffer,sizeof(h));assert(length==sizeof(h)+h.len);
 if(full)return 0;
 if(h.id==0xa009){assert(h.len<=sizeof(last009));amsdu_records++;memcpy(last009,buffer+sizeof(h),h.len);return length;} /* patch 0029 */
 emitted++;if(h.id==0xa008){assert(h.len==256);census_records++;memcpy(last008,buffer+sizeof(h),h.len);return length;}
 if(h.id==0xa006)samples++;else {assert(h.id==0xa007);summaries++;}
 memcpy(last,buffer+sizeof(h),h.len);return length;
}
#include "observer.h"
static struct GLUE_INFO glue0;static struct ADAPTER ad={.prGlueInfo=&glue0},foreign={.prGlueInfo=&glue0};
static const uint8_t own[6]={0x50,0x56,0xa8,7,0,0x4e},bssid[6]={0x28,0xd1,0x27,0x5a,0x70,0xa8};
static uint8_t buffer[128];
static struct SW_RFB packet(void) {
 memset(buffer,0,sizeof(buffer));uint32_t flags=BIT(29)|BIT(30);memcpy(buffer+8,&flags,4);
 uint8_t *f=buffer+32;f[0]=0x80;memcpy(f+4,own,6);memcpy(f+10,own,6);memcpy(f+16,bssid,6);f[22]=0x50;
 return (struct SW_RFB){.pucRecvBuff=buffer,.prRxStatus=buffer,.pvHeader=f,.u2RxByteCount=128,.u2PacketLen=24,.ucChnlNum=36,.eRfBand=2};
}
static struct SW_RFB thread_packet;
static void *worker(void *unused) {struct SW_RFB r=thread_packet;for(int i=0;i<1000;i++)nicRxAwdlDiagDrop(&ad,&r);return NULL;}
#ifdef AWDL_HAVE_CENSUS
static uint32_t le32(const uint8_t *p){uint32_t v;memcpy(&v,p,4);return v;}
static struct SW_RFB data_rfb(uint8_t hdrtran,uint8_t fmt,uint16_t len,uint16_t sn) {
 struct SW_RFB r=packet();r.fgHdrTran=hdrtran;r.ucPayloadFormat=fmt;r.u2PacketLen=len;r.u2SSN=sn;r.fgDataFrame=1;return r;
}
static void census_tests(void) {
 struct SW_RFB a=data_rfb(1,0,594,150),b=data_rfb(1,2,562,151),c=data_rfb(0,3,2000,152),d=data_rfb(0,1,100,153);
 unsigned before=census_records;
 /* No epoch: nothing is counted, nothing emitted. */
 nicRxAwdlCensus(&ad,&a);nicRxAwdlNote(AWDL_NOTE_READ_NOTREADY);
 assert(atomic_read(&awdlCensus[awdl_census_index(1,0,594)])==0&&atomic_read(&awdlNote[0])==0);
 /* RF-role epoch: payload-independent census, per-adapter isolation. */
 nicRxAwdlDiagBegin(&ad,own,bssid);assert(!awdl_census_only);
 assert(atomic_read(&awdlCensusLogged)==0);
 nicRxAwdlCensus(&ad,&a);nicRxAwdlCensus(&ad,&a);nicRxAwdlCensus(&ad,&b);nicRxAwdlCensus(&ad,&c);nicRxAwdlCensus(&ad,&d);
 nicRxAwdlCensus(&foreign,&a);nicRxAwdlCensus(NULL,&a);nicRxAwdlCensus(&ad,NULL);
 assert(atomic_read(&awdlCensus[awdl_census_index(1,0,594)])==2);
 assert(atomic_read(&awdlCensus[awdl_census_index(1,2,562)])==1);
 assert(atomic_read(&awdlCensus[awdl_census_index(0,3,2000)])==1);
 assert(atomic_read(&awdlCensus[awdl_census_index(0,1,100)])==1);
 {int total=0;for(int i=0;i<AWDL_CENSUS_CELLS;i++)total+=atomic_read(&awdlCensus[i]);assert(total==5);}
 /* Numbered lines only for data-bearing sizes, capped. */
 assert(atomic_read(&awdlCensusLogged)==3);
 for(int i=0;i<400;i++)nicRxAwdlCensus(&ad,&a);
 assert(atomic_read(&awdlCensusLogged)>AWDL_CENSUS_LOG_MAX);
 /* Notes count only for the owner window and ignore bad kinds. */
 nicRxAwdlNote(AWDL_NOTE_SWDEF_MGMT);nicRxAwdlNote(AWDL_NOTE_SWDEF_MGMT);nicRxAwdlNote(200);
 assert(atomic_read(&awdlNote[AWDL_NOTE_SWDEF_MGMT])==2);
 /* Probe reject reasons are counted at stage 0 only, never altering the RFB. */
 {
  struct SW_RFB x=data_rfb(0,0,594,1),y=x;
  nicRxAwdlProbe(&ad,&x,0);assert(atomic_read(&awdlProbeReject[AWDL_REJ_NOHDRTRAN])==1);
  nicRxAwdlProbe(&ad,&x,1);nicRxAwdlProbe(&ad,&x,2);nicRxAwdlProbe(&ad,&x,3);
  assert(atomic_read(&awdlProbeReject[AWDL_REJ_NOHDRTRAN])==1&&!memcmp(&x,&y,sizeof(x)));
  x=data_rfb(1,0,100,1);nicRxAwdlProbe(&ad,&x,0);assert(atomic_read(&awdlProbeReject[AWDL_REJ_LENGTH])==1);
  x=data_rfb(1,0,594,1);x.u2RxByteCount=10;nicRxAwdlProbe(&ad,&x,0);assert(atomic_read(&awdlProbeReject[AWDL_REJ_SPAN])==1);
  /* 128-byte stub buffer: a data-sized frame cannot fit, so it is a span reject here. */
  x=data_rfb(1,0,594,1);nicRxAwdlProbe(&ad,&x,0);assert(atomic_read(&awdlProbeReject[AWDL_REJ_SPAN])==2);
 }
 /* End record: counters, flags and identity land in the 0xa008 body. */
 glue0.fgIsEnableMon=0;nicRxAwdlDiagEnd(&ad);
 assert(!awdl_diag.owner&&census_records==before+2);
 assert(last008[0]==1&&last008[1]==1&&le32(last008+4)==awdl_diag.epoch);
 assert(le32(last008+16+4*awdl_census_index(1,0,594))==402);
 assert(le32(last008+144+4*AWDL_REJ_NOHDRTRAN)==1&&le32(last008+180+4*AWDL_NOTE_SWDEF_MGMT)==2);
 assert(last008[248]==0&&last008[249]==1);
 /* Census-only control epoch: bounded, exclusive, superseded by an RF role. */
 before=census_records;
 assert(nicRxAwdlCensusStart(&ad,own,bssid,0)==-EINVAL&&nicRxAwdlCensusStart(&ad,own,bssid,61)==-EINVAL);
 assert(nicRxAwdlCensusStart(&ad,NULL,bssid,5)==-EINVAL&&!awdl_diag.owner);
 jiffies=1000;assert(!nicRxAwdlCensusStart(&ad,own,bssid,5));
 assert(awdl_diag.owner==&ad&&awdl_census_only&&census_records==before+1&&last008[1]==0);
 assert(nicRxAwdlCensusStart(&ad,own,bssid,5)==-EBUSY);
 {unsigned long e=awdl_diag.epoch;assert(nicRxAwdlCensusStart(&foreign,own,bssid,5)==-EBUSY&&awdl_diag.epoch==e);}
 nicRxAwdlCensus(&ad,&a);assert(atomic_read(&awdlCensus[awdl_census_index(1,0,594)])==1);
 nicRxAwdlCensusStop(&foreign);assert(awdl_diag.owner==&ad);
 jiffies=1000+5*HZ;nicRxAwdlCensus(&ad,&a);assert(awdl_diag.owner==&ad); /* deadline not yet passed */
 jiffies=1000+5*HZ+1;nicRxAwdlCensus(&ad,&a);
 assert(!awdl_diag.owner&&!awdl_census_only&&census_records==before+2&&last008[1]==1);
 assert(le32(last008+16+4*awdl_census_index(1,0,594))==2); /* first frame + frame at the deadline tick; the expiring frame is not counted */
 nicRxAwdlCensusStop(&ad);assert(census_records==before+2); /* idempotent */
 /* explicit stop */
 assert(!nicRxAwdlCensusStart(&ad,own,bssid,3));nicRxAwdlCensusStop(&ad);assert(!awdl_diag.owner&&!awdl_census_only);
 /* RF-role start supersedes a running control epoch, with its end record */
 {unsigned long e;before=census_records;
  assert(!nicRxAwdlCensusStart(&ad,own,bssid,9));e=awdl_diag.epoch;
  nicRxAwdlNote(AWDL_NOTE_READ_SEGMENT);assert(atomic_read(&awdlNote[AWDL_NOTE_READ_SEGMENT])==1);
  nicRxAwdlDiagBegin(&ad,own,bssid);
  assert(awdl_diag.owner==&ad&&!awdl_census_only&&awdl_diag.epoch==e+1);
  assert(census_records==before+3&&atomic_read(&awdlNote[AWDL_NOTE_READ_SEGMENT])==0);
  nicRxAwdlDiagEnd(&ad);assert(!awdl_diag.owner);
 }
 /* DiagEnd clears control-epoch state too */
 assert(!nicRxAwdlCensusStart(&ad,own,bssid,9));nicRxAwdlDiagEnd(&ad);assert(!awdl_diag.owner&&!awdl_census_only);
 /* mon flag and rx format are recorded for the evidence record */
 glue0.fgIsEnableMon=1;assert(!nicRxAwdlCensusStart(&ad,own,bssid,2));nicRxAwdlCensusStop(&ad);
 assert(last008[248]==1);glue0.fgIsEnableMon=0;
 puts("PASS: census counters, reject reasons, notes, 0xa008 end record, census-only epoch lease/expiry/exclusion/supersede");
}
#endif

int main(void) {
 struct SW_RFB r=packet(),copy=r;nicRxAwdlDiagDrop(&ad,&r);assert(!emitted);
 nicRxAwdlDiagBegin(&ad,own,bssid);uint32_t epoch=awdl_diag.epoch;
 nicRxAwdlDiagBegin(&ad,own,bssid);assert(epoch==awdl_diag.epoch&&summaries==1);
 nicRxAwdlDiagDrop(&foreign,&r);nicRxAwdlDiagEnd(&foreign);assert(awdl_diag.owner==&ad&&!awdl_diag.total);
 for(int i=0;i<300;i++)nicRxAwdlDiagDrop(&ad,&r);
 assert(!memcmp(&copy,&r,sizeof(r)));assert(awdl_diag.total==300&&samples==32&&awdl_diag.capped==268);
 assert(awdl_diag.type[32]==300&&awdl_diag.flags[2]==300&&awdl_diag.flags[4]==300);
 nicRxAwdlDiagEnd(&ad);assert(!awdl_diag.owner&&summaries==2);
 nicRxAwdlDiagDrop(&ad,&r);assert(awdl_diag.total==300);
 nicRxAwdlDiagBegin(&ad,own,bssid);assert(awdl_diag.epoch==epoch+1&&!awdl_diag.total);
 full=true;nicRxAwdlDiagDrop(&ad,&r);assert(awdl_diag.failed==1&&awdl_diag.attempted==1&&!awdl_diag.written);full=false;
 nicRxAwdlDiagEnd(&ad);
 // All advertised extents and header positions, including no-access pointers.
 for(unsigned count=0;count<=140;count++)for(unsigned off=0;off<=140;off++) {
  r=packet();r.u2RxByteCount=count;r.pvHeader=(void *)((uintptr_t)buffer+off);r.u2PacketLen=24;
  nicRxAwdlDiagBegin(&ad,own,bssid);nicRxAwdlDiagDrop(&ad,&r);nicRxAwdlDiagEnd(&ad);
 }
 r=packet();r.prRxStatus=NULL;r.pvHeader=NULL;nicRxAwdlDiagBegin(&ad,own,bssid);nicRxAwdlDiagDrop(&ad,&r);assert(awdl_diag.unclassified==1);nicRxAwdlDiagEnd(&ad);
 for(unsigned len=0;len<=35;len++) {
  r=packet();r.u2PacketLen=len;buffer[32]=0xd4;
  nicRxAwdlDiagBegin(&ad,own,bssid);nicRxAwdlDiagDrop(&ad,&r);
  assert(!(last[2]&4)); // Control frames must never claim a sequence field.
  nicRxAwdlDiagEnd(&ad);
 }
 // RFB metadata remains stable while Stop competes with NAPI observers.
 r=packet();thread_packet=r;nicRxAwdlDiagBegin(&ad,own,bssid);
 pthread_t threads[4];for(int i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,worker,NULL));
 nicRxAwdlDiagEnd(&ad);for(int i=0;i<4;i++)assert(!pthread_join(threads[i],NULL));
 assert(!awdl_diag.owner&&awdl_diag.attempted<=32);
#ifdef AWDL_HAVE_CENSUS
 census_tests();
#endif
 puts("PASS: actual observer bounds, 32-sample cap, counters, role/adapter isolation, renewal, failed writes, unchanged RFB and concurrent Stop");
}
