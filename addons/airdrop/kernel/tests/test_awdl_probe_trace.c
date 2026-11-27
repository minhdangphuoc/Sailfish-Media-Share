#include <assert.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <stdarg.h>
#include <sys/types.h>
#define DEFINE_SPINLOCK(n) pthread_mutex_t n=PTHREAD_MUTEX_INITIALIZER
#define spin_lock_irqsave(p,f) do {(f)=0;assert(!pthread_mutex_lock(p));}while(0)
#define spin_unlock_irqrestore(p,f) do {(void)(f);assert(!pthread_mutex_unlock(p));}while(0)
#define READ_ONCE(x) __atomic_load_n(&(x),__ATOMIC_ACQUIRE)
#define WRITE_ONCE(x,v) __atomic_store_n(&(x),(v),__ATOMIC_RELEASE)
#define kalMemZero(p,n) memset(p,0,n)
#define kalMemCopy(p,q,n) memcpy(p,q,n)
#define kalMemCmp(p,q,n) memcmp(p,q,n)
static char logline[512],endline[512]; /* endline: last "AWDL probe end" (census lines follow it) */
static unsigned probe_lines;
static FILE *trace_sink;
static void trace_log(const char *fmt, ...) {
 va_list args; va_start(args,fmt);vsnprintf(logline,sizeof(logline),fmt,args);va_end(args);
 if(trace_sink)fputs(logline,trace_sink);
 if(strstr(logline,"AWDL probe v=1"))probe_lines++;
 if(strstr(logline,"AWDL probe end"))memcpy(endline,logline,sizeof(endline));
}
#define DBGLOG(a,b,...) trace_log(__VA_ARGS__)
#define BIT(n) (1u<<(n))
#define RX_GET_PACKET_MAX_SIZE(ad) 1024u
#define CFG_RX_MAX_PKT_SIZE 1024u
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
static unsigned emitted,samples,summaries,census_records;static bool full;static uint8_t last[336];
static ssize_t kalIcsWrite(void *gl,char *buffer,size_t length) {
 struct ICS_BIN_LOG_HDR h;memcpy(&h,buffer,sizeof(h));assert(length==sizeof(h)+h.len);
 if(full)return 0;
 if(h.id==0xa009)return length; /* raw A-MSDU counters, patch 0029 */
 emitted++;if(h.id==0xa008){census_records++;return length;}
 if(h.id==0xa006)samples++;else {assert(h.id==0xa007);summaries++;}
 memcpy(last,buffer+sizeof(h),h.len);return length;
}

#include "observer.h"
static struct GLUE_INFO glue0;static struct ADAPTER ad={.prGlueInfo=&glue0},foreign={.prGlueInfo=&glue0};
static uint8_t buffer[1024];
static const uint8_t own[6]={0x50,0x56,0xa8,7,0,0x4e},bssid[6]={0x28,0xd1,0x27,0x5a,0x70,0xa8};
static unsigned checks;
#define CHECK(x) do{checks++;assert(x);}while(0)
static void put16(uint8_t *p,unsigned n){p[0]=n>>8;p[1]=n;}
static struct SW_RFB packet(unsigned options) {
 memset(buffer,0,sizeof(buffer));uint32_t dw2=0x60000000;memcpy(buffer+8,&dw2,4);
 uint8_t *f=buffer+32,*ip=f+14,*udp=ip+20+options,*p=udp+8;
 memcpy(f,own,6);memcpy(f+6,bssid,6);f[12]=8;
 ip[0]=0x40+(20+options)/4;ip[9]=17;put16(ip+2,540+options);put16(ip+4,1234);
 put16(udp,41495);put16(udp+2,50000);put16(udp+4,520);
 memcpy(p,"AWDLUDP10123456789abcdef",24);memset(p+24,0,4);p[27]=17;
 for(unsigned i=28;i<512;i++)p[i]=(17+i)%251;
 return (struct SW_RFB){.pucRecvBuff=buffer,.prRxStatus=buffer,.pvHeader=f,
 .u2RxByteCount=32+554+options,.u2PacketLen=554+options,.fgHdrTran=1,
 .fgDataFrame=1,.fgReorderBuffer=1,.ucPayloadFormat=1,.ucWlanIdx=6,.ucStaRecIdx=0};
}
static void basic(void) {
 struct SW_RFB r=packet(0),copy=r;uint8_t saved[1024];memcpy(saved,buffer,sizeof(saved));
 nicRxAwdlProbe(&ad,&r,0);CHECK(!probe_lines);
 nicRxAwdlDiagBegin(&ad,own,bssid);
 nicRxAwdlProbe(NULL,&r,0);nicRxAwdlProbe(&ad,NULL,0);nicRxAwdlProbe(&foreign,&r,0);nicRxAwdlProbe(&ad,&r,4);
 CHECK(!awdl_diag.probe_logged);
 for(unsigned stage=0;stage<4;stage++){nicRxAwdlProbe(&ad,&r,stage);CHECK(awdl_diag.probe[stage]==1);}
 CHECK(awdl_diag.probe_logged==4 && !memcmp(&copy,&r,sizeof(r)) && !memcmp(saved,buffer,sizeof(saved)));
 CHECK(strstr(logline,"seq=17 ipid=1234 fmt=1") && strstr(logline,"dv=1 dw2=0x60000000"));
 CHECK(strstr(logline,"tag=0123456789abcdef") && !strstr(logline,"AWDLUDP1"));
 r.prRxStatus=(void *)1;nicRxAwdlProbe(&ad,&r,0);CHECK(strstr(logline,"dv=0 dw2=0x00000000"));
 nicRxAwdlDiagEnd(&ad);unsigned count=awdl_diag.probe_logged;nicRxAwdlProbe(&ad,&r,0);CHECK(awdl_diag.probe_logged==count);
}
static void bounds(void) {
 nicRxAwdlDiagBegin(&ad,own,bssid);
 for(unsigned options=0;options<=40;options+=4){struct SW_RFB r=packet(options);unsigned before=awdl_diag.probe[0];nicRxAwdlProbe(&ad,&r,0);CHECK(awdl_diag.probe[0]==before+1);}
 for(unsigned n=0;n<554;n++) {struct SW_RFB r=packet(0);r.u2PacketLen=n;unsigned before=awdl_diag.probe[0];nicRxAwdlProbe(&ad,&r,0);CHECK(before==awdl_diag.probe[0]);}
 for(unsigned n=0;n<586;n++) {struct SW_RFB r=packet(0);r.u2RxByteCount=n;unsigned before=awdl_diag.probe[0];nicRxAwdlProbe(&ad,&r,0);CHECK(before==awdl_diag.probe[0]);}
 for(unsigned off=0;off<=1100;off++) {struct SW_RFB r=packet(0);r.u2RxByteCount=1024;r.pvHeader=(void *)((uintptr_t)buffer+off);nicRxAwdlProbe(&ad,&r,0);CHECK(1);}
 struct SW_RFB r=packet(0);r.pvHeader=(void *)1;unsigned before=awdl_diag.probe[0];nicRxAwdlProbe(&ad,&r,0);CHECK(before==awdl_diag.probe[0]);
 r=packet(0);r.u2RxByteCount=65535;nicRxAwdlProbe(&ad,&r,0);CHECK(before==awdl_diag.probe[0]);
 nicRxAwdlDiagEnd(&ad);
}

#ifdef AWDL_HAVE_CENSUS
static int rejects_total(void){int t=0;for(int i=0;i<AWDL_REJ_NUM;i++)t+=atomic_read(&awdlProbeReject[i]);return t;}
static void reject_reasons(void) {
 struct {const char *what;int reason;} want[]={
  {"hdrtran",AWDL_REJ_NOHDRTRAN},{"length",AWDL_REJ_LENGTH},{"span",AWDL_REJ_SPAN},
  {"ethertype",AWDL_REJ_ETHERTYPE},{"ipver",AWDL_REJ_IPFIELDS},{"port",AWDL_REJ_UDP},
  {"magic",AWDL_REJ_UDP},{"tag",AWDL_REJ_TAGHEX},{"seq",AWDL_REJ_SEQ},{"pattern",AWDL_REJ_PATTERN}};
 nicRxAwdlDiagBegin(&ad,own,bssid);
 for(unsigned i=0;i<sizeof(want)/sizeof(want[0]);i++) {
  struct SW_RFB r=packet(0);uint8_t *f=buffer+32,*ip=f+14,*udp=ip+20,*p=udp+8;
  int before[AWDL_REJ_NUM];for(int k=0;k<AWDL_REJ_NUM;k++)before[k]=atomic_read(&awdlProbeReject[k]);
  switch(i) {
   case 0:r.fgHdrTran=0;break;case 1:r.u2PacketLen=553;break;case 2:r.u2RxByteCount=100;break;
   case 3:f[12]=0x86;break;case 4:ip[0]=0x65;break;case 5:udp[1]=1;break;case 6:p[3]='X';break;
   case 7:p[10]='G';break;case 8:p[27]=0;p[26]=3;break; /* seq 768 */
   default:p[300]^=1;
  }
  nicRxAwdlProbe(&ad,&r,1);nicRxAwdlProbe(&ad,&r,2);nicRxAwdlProbe(&ad,&r,3);
  CHECK(rejects_total()==before[0]+before[1]+before[2]+before[3]+before[4]+before[5]+before[6]+before[7]+before[8]);
  nicRxAwdlProbe(&ad,&r,0);
  for(int k=0;k<AWDL_REJ_NUM;k++)CHECK(atomic_read(&awdlProbeReject[k])==before[k]+(k==want[i].reason));
 }
 {struct SW_RFB r=packet(0);int t=rejects_total();nicRxAwdlProbe(&ad,&r,0);CHECK(rejects_total()==t&&awdl_diag.probe[0]>0);}
 /* census log lines: numbered, capped, carry SN/TID/format for the join */
 {struct SW_RFB r=packet(0);r.u2SSN=173;r.ucTid=5;probe_lines=0;
  nicRxAwdlCensus(&ad,&r);CHECK(strstr(logline,"AWDL census v=1 epoch=")&&strstr(logline,"n=1 sn=173 tid=5 fmt=1 hdrtran=1 len=554"));
  for(int i=0;i<AWDL_CENSUS_LOG_MAX+50;i++)nicRxAwdlCensus(&ad,&r);
  CHECK(atomic_read(&awdlCensusLogged)>AWDL_CENSUS_LOG_MAX);}
 nicRxAwdlDiagEnd(&ad);
 CHECK(strstr(logline,"AWDL census totals epoch="));
}
#endif
static void filters(void) {
 nicRxAwdlDiagBegin(&ad,own,bssid);
 for(unsigned test=0;test<12;test++) {
  struct SW_RFB r=packet(0);uint8_t *f=buffer+32,*ip=f+14,*udp=ip+20,*p=udp+8;
  switch(test) {
   case 0:r.fgHdrTran=0;break;case 1:f[12]=0x86;break;case 2:ip[0]=0x65;break;
   case 3:ip[0]=0x44;break;case 4:ip[9]=6;break;case 5:ip[6]=0x20;break;
   case 6:put16(ip+2,539);break;case 7:put16(udp,41493);break;
   case 8:put16(udp+4,519);break;case 9:p[0]^=1;break;case 10:p[8]='z';break;case 11:p[511]^=1;break;
  }
  unsigned before=awdl_diag.probe[0];nicRxAwdlProbe(&ad,&r,0);CHECK(before==awdl_diag.probe[0]);
 }
 struct SW_RFB r=packet(0);uint8_t *p=buffer+32+14+20+8;p[24]=0;p[25]=0;p[26]=2;p[27]=88;
 unsigned before=awdl_diag.probe[0];nicRxAwdlProbe(&ad,&r,0);CHECK(before==awdl_diag.probe[0]);
 nicRxAwdlDiagEnd(&ad);
}
static struct SW_RFB thread_packet;
static void *worker(void *arg){(void)arg;for(unsigned i=0;i<1000;i++)nicRxAwdlProbe(&ad,&thread_packet,0);return NULL;}
static void cap_stop(void) {
 struct SW_RFB r=packet(0);nicRxAwdlDiagBegin(&ad,own,bssid);
 for(unsigned i=0;i<300;i++)nicRxAwdlProbe(&ad,&r,0);
 CHECK(awdl_diag.probe[0]==300 && awdl_diag.probe_logged==256);
 nicRxAwdlDiagEnd(&ad);CHECK(strstr(endline,"ingress=300") && strstr(endline,"logged=256"));
 thread_packet=packet(0);nicRxAwdlDiagBegin(&ad,own,bssid);CHECK(!awdl_diag.probe[0] && !awdl_diag.probe_logged);
 pthread_t threads[4];for(unsigned i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,worker,NULL));
 nicRxAwdlDiagEnd(&ad);for(unsigned i=0;i<4;i++)assert(!pthread_join(threads[i],NULL));
 CHECK(!awdl_diag.owner && awdl_diag.probe_logged<=256);
}
int main(int argc,char **argv){
 basic();bounds();filters();
#ifdef AWDL_HAVE_CENSUS
 reject_reasons();
#endif
 cap_stop();
 if(argc==2){
  trace_sink=fopen(argv[1],"w");assert(trace_sink);
  struct SW_RFB r=packet(0);nicRxAwdlDiagBegin(&ad,own,bssid);
  nicRxAwdlProbe(&ad,&r,0);nicRxAwdlProbe(&ad,&r,2);nicRxAwdlDiagEnd(&ad);
  assert(!fclose(trace_sink));trace_sink=NULL;
 }
 printf("%u probe trace checks passed; actual observer/parser, cap, bounds, unchanged RFB and concurrent Stop\n",checks);
}
