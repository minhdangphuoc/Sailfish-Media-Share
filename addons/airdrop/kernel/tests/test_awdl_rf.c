/* Actual-source RF-preserving monitor diagnostic; all kernel/firmware I/O mocked. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
typedef uint8_t u_int8_t;
#define CFG_SUPPORT_ICS 1
#define WLAN_STATUS_SUCCESS 0u
#define WLAN_STATUS_INVALID_LENGTH 1u
#define WLAN_STATUS_INVALID_DATA 2u
#define WLAN_STATUS_NOT_ACCEPTED 3u
#define WLAN_STATUS_NOT_SUPPORTED 4u
#define BAND_2G4 1
#define BAND_5G 2
#define CW_80MHZ 1
#define CHNL_EXT_SCA 1
#define CHNL_EXT_SCB 3
#define ENUM_DBDC_MODE_DISABLED 0
#define ENUM_BAND_AUTO 4
#define ENUM_BAND_0 0
#define MEDIA_STATE_CONNECTED 1
#define AIS_STATE_NORMAL_TR 2
#define AIS_STATE_IDLE 0
#define MAX_BSSID_NUM 2
#define IS_BSS_INDEX_VALID(i) ((i)<2)
#define IS_BSS_INDEX_AIS(ad,i) ((void)(ad),(i)==0)
#define IS_BSS_ACTIVE(b) ((b)->active)
#define GET_BSS_INFO_BY_INDEX(ad,i) ((void)(ad),(i)?&other_bss:&home)
#define ARRAY_SIZE(a) (sizeof(a)/sizeof((a)[0]))
#define kalMemZero(p,n) memset(p,0,n)
#define kalMemCopy(p,q,n) memcpy(p,q,n)
#define kalMemCmp(p,q,n) memcmp(p,q,n)
#define DBGLOG(module,level,...) do {if(0)printf(__VA_ARGS__);}while(0)
#define DBGLOG_LIMITED(module,level,...) do {if(0)printf(__VA_ARGS__);}while(0)
#define HZ 1000
#define time_after_eq(a,b) ((long)((a)-(b))>=0)
#define time_before(a,b) ((long)((a)-(b))<0)
#define DIV_ROUND_UP(a,b) (((a)+(b)-1)/(b))
#define mutex_lock(p) ((void)(p))
#define mutex_unlock(p) ((void)(p))
#define msecs_to_jiffies(n) (n)
#define NL80211_IFTYPE_STATION 2
#define BIT(n) (1u << (n))
#define AWDL_OC_TRIP_SNAP_MISMATCH 4
#define AWDL_OC_TRIP_SKIP_CAP 5
#include "rf-types.h"
#ifdef AWDL_TEST_HAS_GEOM
#include "awdl_rf_geom.h"
#endif
struct STA_RECORD {bool fgIsTxAllowed;};
struct ADAPTER {struct {int eDbdcMode;} rWifiVar;};
struct GLUE_INFO {unsigned u4ReadyFlag,u4DevNum;struct ADAPTER *prAdapter;};
struct BSS_INFO {
 int eConnectionState,eBand,eBssSCO,eHwBandIdx;
 uint8_t ucPrimaryChannel,ucVhtChannelWidth,ucVhtChannelFrequencyS1,ucVhtChannelFrequencyS2;
 bool fgIsInUse,active,fgIsAisCsaPending,fgIsAisSwitchingChnl;
 struct STA_RECORD *prStaRecOfAP;
 uint8_t aucBSSID[6],aucOwnMacAddr[6];
};
struct AIS_FSM_INFO {
 int eCurrentState,rJoinTimeoutTimer;
 bool ucIsStaRoaming,fgIsChannelRequested,fgIsChannelGranted;
 struct {unsigned u4NumElem;} rPendingReqList;
};
struct work_struct {int unused;};
struct wiphy {int unused;};
struct wireless_dev {void *netdev;int iftype;};
struct sk_buff {uint8_t body[40];unsigned attribute,length;};
static struct sk_buff response;
static struct ADAPTER adapter;
static struct GLUE_INFO glue;
static struct STA_RECORD station;
static struct BSS_INFO home,other_bss;
static struct AIS_FSM_INFO ais;
static struct {bool active;} awdl,awdl_st;
static struct {
 struct GLUE_INFO *glue;struct AWDL_RF_SNAPSHOT saved;
 unsigned long expires;uint8_t lease,rx;bool active,failed;
#ifdef AWDL_TEST_HAS_RF_VISITS
 uint8_t skips;
#endif
#ifdef AWDL_TEST_HAS_RAW_AMSDU
 uint8_t flags; /* op6 start byte 3, patch 0029 */
#endif
} awdl_rf;
static int awdl_lock,awdl_rf_wd;
static unsigned long jiffies;
static bool reader,enable_fail,disable_fail,allocate_fail,nla_fail;
static unsigned links,blocked_channel,sent,scheduled,last_sched_ms,format,replies,freed;
#ifdef AWDL_TEST_HAS_RF_VISITS
static bool oc_settling,oc_had_visit,oc_cancel_fail;
static unsigned oc_cancels,oc_start_resets,oc_clears,oc_trips,oc_last_trip;
static void awdl_oc_rf_start_reset(void) {oc_start_resets++;}
static void awdl_oc_rf_clear(void) {oc_clears++;}
static bool awdl_oc_rf_settling(void) {return oc_settling;}
static bool awdl_oc_rf_had_visit(void) {return oc_had_visit;}
static int awdl_offchan_cancel_locked(void) {oc_cancels++;return oc_cancel_fail?-EIO:0;}
static void awdl_oc_trip(struct ADAPTER *ad,uint8_t reason) {(void)ad;oc_trips++;oc_last_trip=reason;}
#endif
#ifdef AWDL_TEST_HAS_DIAG
#ifdef AWDL_TEST_HAS_RAW_AMSDU
static void amsdu_event(char c);
#else
#define amsdu_event(c) ((void)0)
#endif
static void nicRxAwdlDiagBegin(struct ADAPTER *ad,const uint8_t *own,const uint8_t *bssid) {(void)ad;(void)own;(void)bssid;amsdu_event('B');}
static void nicRxAwdlDiagEnd(struct ADAPTER *ad) {(void)ad;amsdu_event('E');}
#endif
#ifdef AWDL_TEST_HAS_RAW_AMSDU
/* Order of the calls matters: the handler is armed before the epoch begins and
 * disarmed after it ended (events: 'S'/'s' set on/off, 'B' begin, 'E' end). */
static char amsdu_events[64];static unsigned amsdu_event_count;static int amsdu_on=-1;
static void amsdu_event(char c) {if(amsdu_event_count<sizeof(amsdu_events)-1)amsdu_events[amsdu_event_count++]=c;amsdu_events[amsdu_event_count]=0;}
static void nicRxAwdlRawAmsduSet(struct ADAPTER *ad,uint8_t on) {(void)ad;amsdu_on=on;amsdu_event(on?'S':'s');}
#endif
#ifdef AWDL_TEST_HAS_CENSUS
static unsigned census_starts,census_stops,census_lease;static int census_result;
static uint8_t census_own[6],census_bssid[6];
static int nicRxAwdlCensusStart(struct ADAPTER *ad,const uint8_t *own,const uint8_t *bssid,uint8_t lease) {
 (void)ad;census_starts++;census_lease=lease;memcpy(census_own,own,6);memcpy(census_bssid,bssid,6);return census_result;
}
static void nicRxAwdlCensusStop(struct ADAPTER *ad) {(void)ad;census_stops++;}
#endif
static struct CMD_MONITOR_SET_INFO last_command;
static uint8_t last_enable;
static struct BSS_INFO *aisGetAisBssInfo(struct ADAPTER *ad,uint8_t bss) {(void)ad;return bss?NULL:&home;}
static struct AIS_FSM_INFO *aisGetAisFsmInfo(struct ADAPTER *ad,uint8_t bss) {(void)ad;return bss?NULL:&ais;}
static unsigned aisGetLinkNum(struct AIS_FSM_INFO *p) {(void)p;return links;}
static bool timerPendingTimer(int *timer) {return *timer!=0;}
static uint8_t queried[16];static unsigned nqueried;
static bool rlmDomainIsLegalChannel(struct ADAPTER *ad,uint8_t band,uint8_t channel) {(void)ad;(void)band;if(nqueried<sizeof(queried))queried[nqueried]=channel;nqueried++;return channel!=blocked_channel;}
typedef uint32_t (*oid)(struct ADAPTER *,void *,uint32_t,uint32_t *);
static uint32_t kalIoctl(struct GLUE_INFO *g,oid callback,void *p,uint32_t n,uint32_t *written) {return callback(g->prAdapter,p,n,written);}
static bool awdl_has_reader(struct GLUE_INFO *g) {(void)g;return reader;}
static void nicRxAwdlSetFormat(unsigned rx) {format=rx;}
static void schedule_delayed_work(int *work,unsigned delay) {(void)work;
#ifdef AWDL_TEST_HAS_RF_VISITS
 assert(delay==1000||delay==AWDL_RF_VISIT_SETTLE_MS);
#else
 assert(delay==1000);
#endif
 last_sched_ms=delay;scheduled++;}
static uint32_t awdl_monitor_send(struct GLUE_INFO *g,const struct CMD_MONITOR_SET_INFO *mon,uint8_t enable) {
 (void)g;sent++;last_command=*mon;last_enable=enable;
 return (enable?enable_fail:disable_fail)?WLAN_STATUS_NOT_ACCEPTED:WLAN_STATUS_SUCCESS;
}
#ifdef AWDL_TEST_HAS_IDLE_DISABLE
static uint32_t wlanoidAwdlMonitorProbe(struct ADAPTER *ad,void *buffer,uint32_t length,uint32_t *written) {
 (void)ad;assert(length==sizeof(last_command));*written=length;
 last_command=*(struct CMD_MONITOR_SET_INFO *)buffer;last_enable=last_command.ucEnable;sent++;
 assert(last_enable==0);return disable_fail?WLAN_STATUS_NOT_ACCEPTED:WLAN_STATUS_SUCCESS;
}
#endif
static struct GLUE_INFO *awdl_glue(struct wiphy *w) {(void)w;return &glue;}
static uint8_t wlanGetBssIdx(void *netdev) {(void)netdev;return 0;}
static unsigned nla_total_size(unsigned n) {return n+4;}
static struct sk_buff *cfg80211_vendor_cmd_alloc_reply_skb(struct wiphy *w,unsigned n) {(void)w;assert(n==44);return allocate_fail?NULL:&response;}
static int nla_put(struct sk_buff *s,unsigned attr,unsigned length,const void *body) {
 if(nla_fail)return -1;
 assert(length==40);s->attribute=attr;s->length=length;memcpy(s->body,body,length);return 0;
}
static void kfree_skb(struct sk_buff *s) {(void)s;freed++;}
static int cfg80211_vendor_cmd_reply(struct sk_buff *s) {(void)s;replies++;return 0;}
#include "rf-extracted.h"
#ifdef AWDL_TEST_HAS_RAW_AMSDU
/* Existing cases start with flags 0, exactly what earlier clients send. */
#define awdl_rf_start_locked(g,b,l,r) (awdl_rf_start_locked)(g,b,l,r,0)
#endif
static void reset(void) {
 memset(&adapter,0,sizeof(adapter));memset(&home,0,sizeof(home));memset(&other_bss,0,sizeof(other_bss));memset(&ais,0,sizeof(ais));memset(&awdl_rf,0,sizeof(awdl_rf));
 glue=(struct GLUE_INFO){1,0,&adapter};station.fgIsTxAllowed=true;home.prStaRecOfAP=&station;
 home.fgIsInUse=home.active=true;home.eConnectionState=MEDIA_STATE_CONNECTED;home.eBand=BAND_5G;home.ucPrimaryChannel=36;home.eBssSCO=1;home.ucVhtChannelWidth=1;home.ucVhtChannelFrequencyS1=42;home.eHwBandIdx=4;home.aucBSSID[0]=0x28;
 ais.eCurrentState=AIS_STATE_NORMAL_TR;reader=true;links=1;blocked_channel=0;awdl.active=awdl_st.active=false;
 enable_fail=disable_fail=allocate_fail=nla_fail=false;sent=scheduled=last_sched_ms=replies=freed=0;format=1;jiffies=10000;
#ifdef AWDL_TEST_HAS_RF_VISITS
 oc_settling=oc_had_visit=oc_cancel_fail=false;oc_cancels=oc_start_resets=oc_clears=oc_trips=oc_last_trip=0;
#endif
}
#ifndef AWDL_TEST_HAS_GEOM
static void profile_tests_old(void) {
 const uint8_t centers[]={42,58,106,122,138,155,171};
 for(unsigned c=0;c<ARRAY_SIZE(centers);c++)for(int delta=-6;delta<=6;delta+=4) {
  uint8_t primary=centers[c]+delta,sco=(delta==-6||delta==2)?1:3;
  assert(awdl_rf_profile(2,primary,sco,1,centers[c],0));
  assert(!awdl_rf_profile(2,primary,sco==1?3:1,1,centers[c],0));
 }
 assert(!awdl_rf_profile(1,6,1,1,42,0));assert(!awdl_rf_profile(2,36,1,0,42,0));
 assert(!awdl_rf_profile(2,36,1,2,50,0));assert(!awdl_rf_profile(2,36,1,1,40,0));
 assert(!awdl_rf_profile(2,36,1,1,42,58));
}
#endif
static void profile_tests(void) {
 for(unsigned action=0;action<7;action++)for(unsigned lease=0;lease<65;lease++)for(unsigned rx=0;rx<4;rx++)for(unsigned reserved=0;reserved<256;reserved++) {
#ifdef AWDL_TEST_HAS_CENSUS
  /* 3 = census-only epoch (lease 1..60, no rx mode); 4 = stop it */
  bool idle=action==0||action==2||action==4,census=action==3&&lease>=1&&lease<=60&&rx==0;
#else
  bool idle=action==0||action==2,census=false;
#endif
#ifdef AWDL_TEST_HAS_RAW_AMSDU
  /* byte 3: start accepts 0, 1 (legacy raw A-MSDU handling) and, from patch 0030, 2
   * (PN check observe-only); every other value, and any value for the other actions, is invalid */
#ifdef AWDL_TEST_HAS_RF_VISITS
  bool flags_ok=(action==1)?(((reserved&~7u)==0)&&((reserved&3u)!=3u)):(reserved==0);
#elif defined(AWDL_TEST_HAS_GEOM)
  bool flags_ok=reserved<=(action==1?2u:0u);
#else
  bool flags_ok=reserved<=(action==1?1u:0u);
#endif
#else
  bool flags_ok=!reserved;
#endif
  uint8_t d[]={action,lease,rx,reserved};bool valid=flags_ok&&(action==1?(lease>=1&&lease<=60&&rx>=1&&rx<=2):(census||(idle&&lease==0&&rx==0)));
  assert(awdl_rf_check(d,4)==valid);for(int len=0;len<6;len++)if(len!=4)assert(!awdl_rf_check(d,len));
 }
}

static void hexline(const char *name,const void *p,unsigned n) {
 const uint8_t *b=p;printf("TRANSCRIPT %s ",name);for(unsigned i=0;i<n;i++)printf("%02x",b[i]);putchar('\n');
}
/* Wire-visible behaviour on the validated geometry (channel 36 / 80 MHz). The runner compares
 * these lines between two trees (run-rf-tests.py --base): they must be identical. */
static void transcripts(void) {
 struct wiphy w={0};struct wireless_dev dev={(void *)1,NL80211_IFTYPE_STATION};
 uint8_t query[]={2,0,0,0},start[]={1,30,1,0},stop[]={0,0,0,0};struct AWDL_RF_SNAPSHOT snap;
 reset();
 assert(!awdl_rf_snapshot(&glue,0,&snap));hexline("snapshot-mon",&snap.mon,sizeof(snap.mon));
 assert(!awdl_rf_ctrl(&w,&dev,query,4));hexline("query-idle",response.body,40);
 assert(!awdl_rf_ctrl(&w,&dev,start,4));hexline("start-command",&last_command,sizeof(last_command));
 assert(!awdl_rf_ctrl(&w,&dev,query,4));hexline("query-owned",response.body,40);
 assert(!awdl_rf_ctrl(&w,&dev,stop,4));hexline("stop-command",&last_command,sizeof(last_command));
 assert(!awdl_rf_ctrl(&w,&dev,query,4));hexline("query-after-stop",response.body,40);
 /* the controller's validated hex (docs: 00022401012a00000000010000000000) */
 {static const uint8_t want[16]={0x00,0x02,0x24,0x01,0x01,0x2a,0,0,0,0,0x01,0,0,0,0,0};
  assert(sizeof(snap.mon)==16&&!memcmp(&snap.mon,want,16));}
 reset();
}
#ifdef AWDL_TEST_HAS_GEOM
struct gcase {uint8_t band,pri,sco,width,s1,s2;struct awdl_rf_geom g;};
static struct gcase cases[512],distinct[128];static unsigned ncases,ndistinct;
static void set_bss(uint8_t band,uint8_t pri,uint8_t sco,uint8_t width,uint8_t s1,uint8_t s2) {
 home.eBand=band;home.ucPrimaryChannel=pri;home.eBssSCO=sco;home.ucVhtChannelWidth=width;
 home.ucVhtChannelFrequencyS1=s1;home.ucVhtChannelFrequencyS2=s2;
}
static void set_case(const struct gcase *c) {set_bss(c->band,c->pri,c->sco,c->width,c->s1,c->s2);}
static void expect_mon(const struct CMD_MONITOR_SET_INFO *m,const struct awdl_rf_geom *g,uint8_t enable) {
 assert(m->ucEnable==enable&&m->ucBand==g->band&&m->ucPriChannel==g->pri&&m->ucSco==g->sco&&m->ucChannelWidth==g->width);
 assert(m->ucChannelS1==g->s1&&m->ucChannelS2==0&&m->ucBandIdx==0&&m->u2Aid==0&&m->fgDropFcsErrorFrame==1);
 for(int i=0;i<5;i++)assert(m->aucResv[i]==0);
}
static void geometry_tests(void) {
 static const uint8_t bands[]={0,1,2,3,255},widths[]={0,1,2},s2s[]={0,42};
 struct wiphy w={0};struct wireless_dev dev={(void *)1,NL80211_IFTYPE_STATION};
 uint8_t query[]={2,0,0,0};struct AWDL_RF_SNAPSHOT snap;
 unsigned long long sweep=0;unsigned valid_count=0,widths_seen[5]={0};
 reset();
 /* B1/B6: every tuple through the real snapshot and the real query */
 for(unsigned b=0;b<sizeof(bands);b++)for(unsigned pri=0;pri<256;pri++)for(unsigned sco=0;sco<4;sco++)
 for(unsigned wi=0;wi<sizeof(widths);wi++)for(unsigned s1=0;s1<256;s1++)for(unsigned t=0;t<sizeof(s2s);t++) {
  struct awdl_rf_geom g;
  bool ok=!awdl_rf_geom(bands[b],pri,sco,widths[wi],s1,s2s[t],&g);
  set_bss(bands[b],pri,sco,widths[wi],s1,s2s[t]);sweep++;
  int r=awdl_rf_snapshot(&glue,0,&snap);
  assert((r==0)==ok);
  if(ok) {
   expect_mon(&snap.mon,&g,0);valid_count++;
   assert(ncases<512);cases[ncases++]=(struct gcase){bands[b],pri,sco,widths[wi],s1,s2s[t],g};
   unsigned k;for(k=0;k<ndistinct;k++)if(!memcmp(&distinct[k].g,&g,sizeof(g)))break;
   if(k==ndistinct){assert(ndistinct<128);distinct[ndistinct++]=cases[ncases-1];}
  } else assert(r==-EOPNOTSUPP);
  /* the query reports the snapshot-valid byte and the current geometry at the same offsets */
  if((sweep&7)==0||ok) {
   assert(!awdl_rf_ctrl(&w,&dev,query,4));
   assert(response.length==40&&response.attribute==4&&response.body[0]==1&&response.body[1]==0);
   assert(response.body[5]==(ok?1:0));
   if(ok)assert(!memcmp(&response.body[24],&snap.mon,16)); else {static const uint8_t zero[16]={0};assert(!memcmp(&response.body[24],zero,16));}
   {static const uint8_t zero[16]={0};assert(!memcmp(&response.body[8],zero,16));}
  }
 }
 assert(valid_count==184&&ncases==184&&ndistinct==104);
 for(unsigned i=0;i<ndistinct;i++)widths_seen[distinct[i].g.nsub]++;
 assert(widths_seen[1]==38&&widths_seen[2]==42&&widths_seen[4]==24);
 /* B4: start, then stop, for every accepted tuple (the stop path accepts what start accepted),
  * with the radio still associated and with the station removed (idle radio) */
 for(unsigned i=0;i<ncases;i++) {
  for(int idle=0;idle<2;idle++) {
   reset();set_case(&cases[i]);
   assert(!awdl_rf_start_locked(&glue,0,3,2));assert(sent==1&&last_enable==1);expect_mon(&last_command,&cases[i].g,0);
   assert(awdl_rf.active);
   if(idle){home.eConnectionState=0;home.active=false;ais.eCurrentState=AIS_STATE_IDLE;}
   assert(!awdl_rf_stop_locked());assert(!awdl_rf.active&&!awdl_rf.failed&&sent==2&&last_enable==0);
   expect_mon(&last_command,&cases[i].g,0);
  }
 }
 /* regulatory domain: every sub-channel is looked at (1, 2 or 4 of them) and any one refuses */
 for(unsigned i=0;i<ndistinct;i++) {
  const struct awdl_rf_geom *g=&distinct[i].g;
  reset();set_case(&distinct[i]);nqueried=0;
  assert(!awdl_rf_snapshot(&glue,0,&snap));assert(nqueried==g->nsub);
  for(unsigned k=0;k<g->nsub;k++)assert(queried[k]==g->sub[k]);
  for(unsigned k=0;k<g->nsub;k++) {
   reset();set_case(&distinct[i]);blocked_channel=g->sub[k];
   assert(awdl_rf_start_locked(&glue,0,3,2)==-EOPNOTSUPP);assert(!awdl_rf.active&&sent==0);
   /* the same geometry on an idle radio cannot be stopped from saved state if refused */
  }
  reset();set_case(&distinct[i]);blocked_channel=(uint8_t)(g->sub[g->nsub-1]+4);
  assert(!awdl_rf_start_locked(&glue,0,3,2)&&awdl_rf.active);
 }
 /* B5: watchdog and renewal over all ordered pairs of the 104 geometries */
 unsigned pairs=0,rejected_variants=0;
 for(unsigned i=0;i<ndistinct;i++)for(unsigned j=0;j<ndistinct;j++) {
  reset();set_case(&distinct[i]);assert(!awdl_rf_start_locked(&glue,0,3,2));assert(sent==1);
  set_case(&distinct[j]);
  if(i==j) {
   assert(!awdl_rf_start_locked(&glue,0,3,2)&&sent==1&&awdl_rf.active);awdl_rf_watchdog(NULL);assert(awdl_rf.active&&sent==1);
  } else {
   /* renewal against a changed geometry: refused, the role is untouched */
   assert(awdl_rf_start_locked(&glue,0,3,2)==-EBUSY&&awdl_rf.active&&sent==1);
   awdl_rf_watchdog(NULL);
   assert(!awdl_rf.active&&sent==2&&last_enable==0);expect_mon(&last_command,&distinct[j].g,0);
   pairs++;
  }
 }
 assert(pairs==104*103);
 /* a change to any geometry the table refuses: the role is kept as failed (disable pending,
  * nothing sent for an unknown geometry) and is stopped once the geometry is back */
 for(unsigned i=0;i<ndistinct;i++) {
  const struct awdl_rf_geom *g=&distinct[i].g;
  struct {uint8_t band,pri,sco,width,s1,s2;} v[]={
   {g->band,g->pri,g->sco,2,g->s1,0},{g->band,g->pri,2,g->width,g->s1,0},
   {g->band,g->pri,g->sco,g->width,(uint8_t)(g->s1+2),0},{g->band,g->pri,g->sco,g->width,(uint8_t)(g->s1+4),0},
   {g->band,g->pri,g->sco,g->width,(uint8_t)(g->s1+16),0},{g->band,g->pri,g->sco,g->width,(uint8_t)(g->s1-2),0},
   {g->band,g->pri,g->sco,g->width,g->s1,1},{g->band,g->pri,g->sco,g->width,g->s1,g->s1},
   {3,g->pri,g->sco,g->width,g->s1,0},{g->band,(uint8_t)(g->pri+1),g->sco,g->width,g->s1,0},
   {g->band,g->pri,g->sco,3,g->s1,0},{g->band,g->pri,g->sco,4,g->s1,0},{g->band,g->pri,g->sco,5,g->s1,0},
   {0,g->pri,g->sco,g->width,g->s1,0},{g->band,0,g->sco,g->width,g->s1,0},{g->band,g->pri,g->sco,(uint8_t)(g->width^0x80),g->s1,0}};
  for(unsigned k=0;k<sizeof(v)/sizeof(v[0]);k++) {
   struct awdl_rf_geom tmp;
   if(!awdl_rf_geom(v[k].band,v[k].pri,v[k].sco,v[k].width,v[k].s1,v[k].s2,&tmp))continue; /* happens to be another valid geometry */
   reset();set_case(&distinct[i]);assert(!awdl_rf_start_locked(&glue,0,3,2));
   set_bss(v[k].band,v[k].pri,v[k].sco,v[k].width,v[k].s1,v[k].s2);
   assert(awdl_rf_start_locked(&glue,0,3,2)==-EOPNOTSUPP);
   awdl_rf_watchdog(NULL);assert(awdl_rf.active&&awdl_rf.failed&&sent==1);
   set_case(&distinct[i]);awdl_rf_watchdog(NULL);assert(!awdl_rf.active&&sent==2&&last_enable==0);
   rejected_variants++;
  }
 }
 assert(rejected_variants>1000);
 printf("PASS: geometry through the real snapshot/query: %llu inputs, 184 accepted, 104 geometries; start/stop "
        "round trip for each (associated and idle); regulatory check per sub-channel (1/2/4); %u ordered pairs "
        "stopped by the watchdog, renewals refused; %u refused variants kept failed until restored\n",
        sweep,pairs,rejected_variants);
}
#endif
int main(void) {
#ifndef AWDL_TEST_HAS_GEOM
 profile_tests_old();
#endif
 profile_tests();reset();struct AWDL_RF_SNAPSHOT snap;
 transcripts();
 assert(!awdl_rf_snapshot(&glue,0,&snap));assert(snap.mon.ucChannelWidth==1&&snap.mon.ucChannelS1==42&&snap.mon.ucSco==1&&snap.mon.ucBandIdx==0);
 for(int failure=0;failure<12;failure++) {
  reset();switch(failure) {
   case 0:home.eConnectionState=0;break;case 1:station.fgIsTxAllowed=false;break;
   case 2:ais.eCurrentState=9;break;case 3:ais.fgIsChannelRequested=true;break;
   case 4:ais.ucIsStaRoaming=true;break;case 5:adapter.rWifiVar.eDbdcMode=1;break;
   case 6:links=2;break;case 7:other_bss.fgIsInUse=other_bss.active=true;other_bss.eConnectionState=1;break;
   case 8:blocked_channel=48;break;case 9:home.ucVhtChannelWidth=2;break;
   case 10:ais.rJoinTimeoutTimer=1;break;case 11:ais.rPendingReqList.u4NumElem=1;break;
  }
  assert(awdl_rf_start_locked(&glue,0,3,2)<0);assert(!awdl_rf.active&&sent==0);
 }
 reset();assert(!awdl_rf_start_locked(&glue,0,3,2));assert(sent==1&&last_enable==1&&format==2);
 assert(!awdl_rf_start_locked(&glue,0,4,1));assert(sent==1&&format==1&&awdl_rf.expires==jiffies+4000);
 home.ucPrimaryChannel=44;assert(awdl_rf_start_locked(&glue,0,3,2)==-EBUSY);assert(!awdl_rf_stop_locked());assert(last_enable==0&&last_command.ucPriChannel==44&&last_command.ucChannelS1==42&&!awdl_rf.active);
 reset();enable_fail=true;assert(awdl_rf_start_locked(&glue,0,3,2)==-EIO&&awdl_rf.active&&awdl_rf.failed);enable_fail=false;awdl_rf_watchdog(NULL);assert(!awdl_rf.active&&last_enable==0);
 reset();assert(!awdl_rf_start_locked(&glue,0,3,2));disable_fail=true;jiffies=awdl_rf.expires;
 for(unsigned i=0;i<300;i++){awdl_rf_watchdog(NULL);assert(awdl_rf.active&&awdl_rf.failed);}
 disable_fail=false;awdl_rf_watchdog(NULL);assert(!awdl_rf.active&&format==1);
 reset();assert(!awdl_rf_start_locked(&glue,0,3,2));reader=false;awdl_rf_watchdog(NULL);assert(!awdl_rf.active);
 reset();assert(!awdl_rf_start_locked(&glue,0,3,2));home.aucBSSID[0]++;awdl_rf_watchdog(NULL);assert(!awdl_rf.active);
 reset();assert(!awdl_rf_start_locked(&glue,0,3,2));home.ucVhtChannelWidth=2;unsigned before=sent;
 assert(awdl_rf_stop_locked()<0&&awdl_rf.active&&awdl_rf.failed&&sent==before);
 awdl_rf_watchdog(NULL);assert(awdl_rf.active&&sent==before);home.ucVhtChannelWidth=1;awdl_rf_watchdog(NULL);assert(!awdl_rf.active);
 /* Regression: lease expiry after disconnect must still enqueue disable. */
 reset();assert(!awdl_rf_start_locked(&glue,0,3,2));
 home.eConnectionState=0;home.active=false;ais.eCurrentState=AIS_STATE_IDLE;
 jiffies=awdl_rf.expires;awdl_rf_watchdog(NULL);
 assert(!awdl_rf.active&&!awdl_rf.failed&&sent==2&&last_enable==0&&format==1);
 assert(last_command.ucPriChannel==36&&last_command.ucChannelS1==42);
 for(unsigned failure=0;failure<15;failure++) {
  reset();assert(!awdl_rf_start_locked(&glue,0,3,2));
  home.eConnectionState=0;home.active=false;ais.eCurrentState=AIS_STATE_IDLE;
  switch(failure) {
   case 0:home.active=true;break;
   case 1:home.eConnectionState=MEDIA_STATE_CONNECTED;break;
   case 2:ais.eCurrentState=9;break;
   case 3:ais.ucIsStaRoaming=true;break;
   case 4:ais.rJoinTimeoutTimer=1;break;
   case 5:ais.rPendingReqList.u4NumElem=1;break;
   case 6:ais.fgIsChannelRequested=true;break;
   case 7:ais.fgIsChannelGranted=true;break;
   case 8:home.fgIsAisCsaPending=true;break;
   case 9:home.fgIsAisSwitchingChnl=true;break;
   case 10:links=2;break;
   case 11:adapter.rWifiVar.eDbdcMode=1;break;
   case 12:other_bss.active=true;break;
   case 13:blocked_channel=48;break;
   case 14:glue.u4ReadyFlag=0;break;
  }
  assert(awdl_rf_stop_locked()<0&&awdl_rf.active&&awdl_rf.failed&&sent==1);
 }
 reset();assert(!awdl_rf_start_locked(&glue,0,3,2));
 home.eConnectionState=0;home.active=false;ais.eCurrentState=AIS_STATE_IDLE;disable_fail=true;
 assert(awdl_rf_stop_locked()<0&&awdl_rf.active&&awdl_rf.failed&&sent==2);
 disable_fail=false;awdl_rf_watchdog(NULL);assert(!awdl_rf.active&&last_enable==0);
#ifdef AWDL_TEST_HAS_IDLE_DISABLE
 reset();uint32_t written;
 assert(wlanoidAwdlRfDisable(&adapter,NULL,sizeof(snap),&written)==WLAN_STATUS_INVALID_LENGTH);
 assert(wlanoidAwdlRfDisable(&adapter,&snap,sizeof(snap)-1,&written)==WLAN_STATUS_INVALID_LENGTH);
 assert(sent==0);
#ifdef AWDL_TEST_HAS_GEOM
 /* idle disable of a saved geometry: only canonical table outputs are accepted. 2.4 GHz
  * channel 6 with S1 = 0 is a valid start input but its output carries S1 = 6, so a saved
  * record holding S1 = 0 was never produced by start and must be refused.
  */
 {
  struct AWDL_RF_SNAPSHOT idle;
  home.eConnectionState=0;home.active=false;ais.eCurrentState=AIS_STATE_IDLE;
  memset(&idle,0,sizeof(idle));
  idle.mon.ucBand=BAND_2G4;idle.mon.ucPriChannel=6;idle.mon.ucSco=0;
  idle.mon.ucChannelWidth=0;idle.mon.ucChannelS1=0;idle.mon.ucEnable=1;
  sent=0;
  assert(wlanoidAwdlRfDisable(&adapter,&idle,sizeof(idle),&written)==WLAN_STATUS_INVALID_DATA&&sent==0);
  idle.mon.ucChannelS1=6;
  assert(wlanoidAwdlRfDisable(&adapter,&idle,sizeof(idle),&written)==WLAN_STATUS_SUCCESS&&sent==1&&last_enable==0);
 }
#endif
#endif
 reset();awdl.active=true;assert(awdl_rf_start_locked(&glue,0,3,2)==-EBUSY);awdl.active=false;awdl_st.active=true;assert(awdl_rf_start_locked(&glue,0,3,2)==-EBUSY);
 reset();reader=false;assert(awdl_rf_start_locked(&glue,0,3,2)==-EAGAIN);
 reset();struct wiphy w={0};struct wireless_dev dev={(void *)1,NL80211_IFTYPE_STATION};uint8_t query[]={2,0,0,0},start[]={1,3,2,0},stop[]={0,0,0,0};
 reader=false;assert(!awdl_rf_ctrl(&w,&dev,query,4)&&sent==0&&replies==1&&response.attribute==4&&response.length==40&&response.body[1]==0&&response.body[5]==1&&response.body[28]==1&&response.body[29]==42);
 reader=true;assert(!awdl_rf_ctrl(&w,&dev,start,4));assert(!awdl_rf_ctrl(&w,&dev,query,4)&&response.body[1]==1&&response.body[2]==3&&response.body[12]==1&&response.body[13]==42);
 assert(!awdl_rf_ctrl(&w,&dev,stop,4)&&!awdl_rf.active);
#ifdef AWDL_TEST_HAS_CENSUS
 {
  uint8_t census_start[]={3,7,0,0},census_stop[]={4,0,0,0};
  /* census control epoch: no monitor command, no RF role, snapshot identity passed */
  reset();reader=true;sent=0;census_starts=census_stops=0;census_result=0;
  assert(!awdl_rf_ctrl(&w,&dev,census_start,4));
  assert(census_starts==1&&census_lease==7&&sent==0&&!awdl_rf.active&&!scheduled);
  assert(!memcmp(census_own,home.aucOwnMacAddr,6)&&!memcmp(census_bssid,home.aucBSSID,6));
  assert(!awdl_rf_ctrl(&w,&dev,census_stop,4)&&census_stops==1&&sent==0);
  census_result=-EBUSY;assert(awdl_rf_ctrl(&w,&dev,census_start,4)==-EBUSY&&census_starts==2);
  census_result=0;
  /* not associated: snapshot fails, census epoch never starts */
  blocked_channel=0;home.eConnectionState=0;unsigned before_start=census_starts;
  assert(awdl_rf_ctrl(&w,&dev,census_start,4)<0&&census_starts==before_start);
  home.eConnectionState=MEDIA_STATE_CONNECTED;
  /* a census request never reaches the monitor path even with an RF role held */
  reset();assert(!awdl_rf_start_locked(&glue,0,3,2));assert(sent==1);
  census_result=-EBUSY;assert(awdl_rf_ctrl(&w,&dev,census_start,4)==-EBUSY&&sent==1&&awdl_rf.active);
  census_result=0;assert(!awdl_rf_stop_locked());
 }
#endif
#ifdef AWDL_TEST_HAS_RAW_AMSDU
 {
  uint8_t legacy[]={1,3,2,1},bad[]={1,3,2,3},stop1[]={0,0,0,1},query1[]={2,0,0,1};
#ifdef AWDL_TEST_HAS_GEOM
  uint8_t observe[]={1,3,2,2};
#endif
  uint8_t census1[]={3,7,0,1},censusstop1[]={4,0,0,1};
  /* default start: handler armed before the epoch, query byte 7 stays 0 */
  reset();amsdu_event_count=0;amsdu_on=-1;
  assert(!awdl_rf_ctrl(&w,&dev,start,4)&&awdl_rf.active&&awdl_rf.flags==0&&amsdu_on==1);
  assert(!strcmp(amsdu_events,"SB"));
  assert(!awdl_rf_ctrl(&w,&dev,query,4)&&response.body[1]==1&&response.body[7]==0);
  /* renewal with the same flags keeps the role; other flags are refused */
  assert(!awdl_rf_ctrl(&w,&dev,start,4)&&!strcmp(amsdu_events,"SB"));
  assert(awdl_rf_ctrl(&w,&dev,legacy,4)==-EBUSY&&awdl_rf.flags==0&&amsdu_on==1&&sent==1);
  assert(!awdl_rf_ctrl(&w,&dev,stop,4)&&!awdl_rf.active&&awdl_rf.flags==0&&amsdu_on==0);
  assert(!strcmp(amsdu_events,"SBEs"));
  /* legacy start: same monitor command and geometry, handler off, reported */
  reset();amsdu_event_count=0;amsdu_on=-1;
  assert(!awdl_rf_ctrl(&w,&dev,legacy,4)&&awdl_rf.active&&awdl_rf.flags==1&&amsdu_on==0);
  assert(sent==1&&last_enable==1&&format==2&&!strcmp(amsdu_events,"sB"));
  assert(!awdl_rf_ctrl(&w,&dev,query,4)&&response.body[1]==1&&response.body[7]==1&&response.body[3]==2);
  assert(!awdl_rf_ctrl(&w,&dev,legacy,4)&&awdl_rf.flags==1);
  assert(awdl_rf_ctrl(&w,&dev,start,4)==-EBUSY&&awdl_rf.flags==1&&amsdu_on==0);
  jiffies=awdl_rf.expires;awdl_rf_watchdog(NULL);
  assert(!awdl_rf.active&&awdl_rf.flags==0&&amsdu_on==0&&!strcmp(amsdu_events,"sBEs"));
  assert(!awdl_rf_ctrl(&w,&dev,query,4)&&response.body[7]==0);
#ifdef AWDL_TEST_HAS_GEOM
  /* patch 0030: start byte 3 = 2 arms the handler in observe mode (mode 2), reported in byte 7 */
  reset();amsdu_event_count=0;amsdu_on=-1;
  assert(!awdl_rf_ctrl(&w,&dev,observe,4)&&awdl_rf.active&&awdl_rf.flags==2&&amsdu_on==2);
  assert(sent==1&&last_enable==1&&format==2&&!strcmp(amsdu_events,"SB"));
  assert(!awdl_rf_ctrl(&w,&dev,query,4)&&response.body[1]==1&&response.body[7]==2);
  assert(!awdl_rf_ctrl(&w,&dev,observe,4)&&awdl_rf.flags==2&&sent==1);
  assert(awdl_rf_ctrl(&w,&dev,start,4)==-EBUSY&&awdl_rf_ctrl(&w,&dev,legacy,4)==-EBUSY&&awdl_rf.flags==2&&amsdu_on==2);
  assert(!awdl_rf_ctrl(&w,&dev,stop,4)&&!awdl_rf.active&&awdl_rf.flags==0&&amsdu_on==0&&!strcmp(amsdu_events,"SBEs"));
  /* the same geometry command in all three modes: only the handler mode differs */
  {struct CMD_MONITOR_SET_INFO cmd[3];uint8_t modes[3][4]={{1,3,2,0},{1,3,2,1},{1,3,2,2}};int want[3]={1,0,2};
   for(int m=0;m<3;m++){reset();amsdu_on=-1;assert(!awdl_rf_ctrl(&w,&dev,modes[m],4)&&amsdu_on==want[m]);cmd[m]=last_command;assert(!awdl_rf_ctrl(&w,&dev,stop,4));}
   assert(!memcmp(&cmd[0],&cmd[1],sizeof(cmd[0]))&&!memcmp(&cmd[0],&cmd[2],sizeof(cmd[0])));}
#endif
  /* every other value or action with byte 3 set is invalid and has no effect */
  reset();amsdu_event_count=0;unsigned before=sent;
  assert(awdl_rf_ctrl(&w,&dev,bad,4)==-EINVAL&&awdl_rf_ctrl(&w,&dev,stop1,4)==-EINVAL);
  assert(awdl_rf_ctrl(&w,&dev,query1,4)==-EINVAL&&awdl_rf_ctrl(&w,&dev,census1,4)==-EINVAL);
  assert(awdl_rf_ctrl(&w,&dev,censusstop1,4)==-EINVAL);
  assert(!awdl_rf.active&&sent==before&&!amsdu_event_count);
  /* failed enable: the role is owned until cleanup, which disarms the handler */
  reset();amsdu_event_count=0;enable_fail=true;
  assert(awdl_rf_ctrl(&w,&dev,start,4)==-EIO&&awdl_rf.active&&awdl_rf.failed&&amsdu_on==1);
  enable_fail=false;awdl_rf_watchdog(NULL);assert(!awdl_rf.active&&amsdu_on==0&&!strcmp(amsdu_events,"SBEs"));
  /* refused start (no reader, busy): the handler is never armed */
  reset();amsdu_event_count=0;amsdu_on=-1;reader=false;
  assert(awdl_rf_ctrl(&w,&dev,start,4)==-EAGAIN&&amsdu_on==-1&&!amsdu_event_count);
  reset();
 }
#endif
 #ifdef AWDL_TEST_HAS_GEOM
 geometry_tests();
 #endif
 #ifdef AWDL_TEST_HAS_RF_VISITS
 {
  uint8_t start_vis[]={1,30,2,4},start_bad7[]={1,30,2,7},start_bad8[]={1,30,2,8};
  assert(awdl_rf_ctrl(&w,&dev,start_bad7,4)==-EINVAL&&awdl_rf_ctrl(&w,&dev,start_bad8,4)==-EINVAL);
  /* Watchdog skips up to 10 times with 100 ms re-arm while away/settling, stops on 11th */
  reset();assert(!awdl_rf_ctrl(&w,&dev,start_vis,4)&&awdl_rf.active&&awdl_rf.flags==4&&oc_start_resets==1);
  assert(!awdl_rf_ctrl(&w,&dev,query,4)&&response.body[7]==4);
  oc_settling=true;oc_had_visit=true;
  for(unsigned k=0;k<AWDL_RF_SKIP_MAX;k++) {
   awdl_rf_watchdog(NULL);
   assert(awdl_rf.active&&last_sched_ms==AWDL_RF_VISIT_SETTLE_MS&&oc_trips==0);
  }
  awdl_rf_watchdog(NULL);
  assert(!awdl_rf.active&&oc_trips==1&&oc_last_trip==AWDL_OC_TRIP_SKIP_CAP);

  /* Clean return resets skip counter; snapshot mismatch after visit trips reason 4 */
  reset();assert(!awdl_rf_ctrl(&w,&dev,start_vis,4));
  oc_settling=true;oc_had_visit=true;
  for(unsigned k=0;k<5;k++)awdl_rf_watchdog(NULL);
  oc_settling=false;awdl_rf_watchdog(NULL);
  assert(awdl_rf.active&&awdl_rf.skips==0&&last_sched_ms==1000&&oc_trips==0);
  home.aucBSSID[0]^=1;awdl_rf_watchdog(NULL);
  assert(!awdl_rf.active&&oc_trips==1&&oc_last_trip==AWDL_OC_TRIP_SNAP_MISMATCH);

  /* Stop cancels visit before disable and keeps failed state if cancel fails */
  reset();assert(!awdl_rf_ctrl(&w,&dev,start_vis,4));
  oc_cancel_fail=true;sent=0;
  assert(awdl_rf_ctrl(&w,&dev,stop,4)==-EIO&&awdl_rf.active&&awdl_rf.failed&&sent==0&&oc_cancels==1);
  oc_cancel_fail=false;
  awdl_rf_watchdog(NULL);
  assert(!awdl_rf.active&&!awdl_rf.failed&&sent==1&&last_enable==0&&oc_cancels==2);
  reset();
 }
 #endif
 allocate_fail=true;assert(awdl_rf_ctrl(&w,&dev,query,4)==-ENOMEM);allocate_fail=false;nla_fail=true;assert(awdl_rf_ctrl(&w,&dev,query,4)==-EMSGSIZE&&freed==1);
 puts("PASS: actual op6 validation, negotiated geometry, admission, renewals, fresh/idle disable geometry, guarded disconnected cleanup, failed enable/disable ownership, expiry/reader/context recovery and read-only query");
 return 0;
}
