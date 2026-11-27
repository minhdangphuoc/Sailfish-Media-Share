#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#define TRUE 1
#define FALSE 0
#define CFG_RFB_TRACK 0
#define DBGLOG(a,b,...) do {if(0)printf(__VA_ARGS__);}while(0)
enum {RX_PKT_DESTINATION_HOST, RX_PKT_DESTINATION_NULL};
enum ENUM_RX_STATISTIC_COUNTER {RX_DUPICATE_DROP_COUNT,RX_REORDER_AHEAD_DROP_COUNT,RX_DATA_REORDER_WITHIN_COUNT};
struct STA_RECORD {uint8_t ucIndex;};
struct SW_RFB {struct SW_RFB *next,*prev;int eDst;uint16_t u2SSN;uint8_t ucWlanIdx,ucTid;struct STA_RECORD *prStaRec;};
struct QUE {struct SW_RFB *head,*tail;unsigned count;};
struct RX_CTRL {unsigned counts[3],reordering;};
struct ADAPTER {struct RX_CTRL rRxCtrl;unsigned quality_duplicates;};
struct RX_BA_ENTRY {struct QUE rPendingAheadQue,rReOrderQue;bool fgPaTentative;uint16_t u2PaOldWinStart,u2PaOldWinEnd,u2WinStart,u2WinEnd;uint8_t ucStaRecIdx,ucTid;unsigned cleared,resets;};
static void append(struct QUE *q,struct SW_RFB *r) {r->next=NULL;r->prev=q->tail;if(q->tail)q->tail->next=r;else q->head=r;q->tail=r;q->count++;}
static struct SW_RFB *remove_head(struct QUE *q) {struct SW_RFB *r=q->head;if(!r)return NULL;q->head=r->next;if(q->head)q->head->prev=NULL;else q->tail=NULL;q->count--;r->next=r->prev=NULL;return r;}
static struct SW_RFB *remove_tail(struct QUE *q) {struct SW_RFB *r=q->tail;if(!r)return NULL;q->tail=r->prev;if(q->tail)q->tail->next=NULL;else q->head=NULL;q->count--;r->next=r->prev=NULL;return r;}
#define QUEUE_INSERT_TAIL(q,r) append(q,r)
#define QUEUE_IS_EMPTY(q) (!(q)->head)
#define QUEUE_GET_TAIL(q) ((q)->tail)
#define QUEUE_REMOVE_HEAD(q,r,t) do{r=remove_head(q);}while(0)
#define QUEUE_REMOVE_TAIL(q,r,t) do{r=remove_tail(q);}while(0)
#define SEQ_SMALLER(a,b) ((((a)-(b))&4095)>2048)
#define SEQ_WITHIN_WINDOW(s,a,b) ((SEQ_SMALLER(a,s)||(s)==(a)) && (SEQ_SMALLER(s,b)||(s)==(b)))
#define RX_ADD_CNT(c,n,v) ((c)->counts[n]+=(v))
#define REORDERING_DEC_BSS_CNT(c,b) do{assert((b)==0);(c)->reordering--;}while(0)
#define LINK_QUALITY_COUNT_DUP(a,r) ((a)->quality_duplicates++)
static unsigned secGetBssIdxByWlanIdx(struct ADAPTER *a,uint8_t i) {return 0;}
static void clearReorderingIndexCache(struct RX_BA_ENTRY *b,struct SW_RFB *r) {b->cleared++;}
/* Queue/timer internals outside the disposal contract are not modeled. */
static void paTentativeClear(struct RX_BA_ENTRY *b) {b->fgPaTentative=false;}
static void paResetState(struct RX_BA_ENTRY *b) {b->resets++;}
#include "disposition.h"
static unsigned failures,checks;
#define CHECK(x) do{checks++;if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);failures++;}}while(0)
static struct SW_RFB packet(uint16_t sn) {return (struct SW_RFB){.eDst=RX_PKT_DESTINATION_HOST,.u2SSN=sn};}
static struct ADAPTER adapter(void) {return (struct ADAPTER){.rRxCtrl.reordering=100};}
static void duplicate(void) {
 struct ADAPTER a=adapter();struct RX_BA_ENTRY b={0};struct QUE out={0};struct SW_RFB r=packet(160);
 CHECK(!paDropDup(&a,&b,&r,&out,"completed"));
 CHECK(out.count==1 && out.head==&r && out.tail==&r);
 CHECK(r.eDst==RX_PKT_DESTINATION_NULL);
 CHECK(a.rRxCtrl.counts[RX_DUPICATE_DROP_COUNT]==1 && a.quality_duplicates==1);
 CHECK(a.rRxCtrl.reordering==99 && b.cleared==1);
}
static void discard(void) {
 struct ADAPTER a=adapter();struct RX_BA_ENTRY b={.fgPaTentative=true};struct QUE out={0};struct SW_RFB r[3];
 for(unsigned i=0;i<3;i++){r[i]=packet(100+i);append(&b.rPendingAheadQue,&r[i]);}
 paDiscard(&a,&b,&out);
 CHECK(!b.fgPaTentative && b.resets==1 && !b.rPendingAheadQue.count && out.count==3);
 for(unsigned i=0;i<3;i++) {CHECK(remove_head(&out)==&r[i]);CHECK(r[i].eDst==RX_PKT_DESTINATION_NULL);}
 CHECK(a.rRxCtrl.counts[RX_REORDER_AHEAD_DROP_COUNT]==3 && b.cleared==3);
}
static void rollback(uint16_t first,uint16_t last,uint16_t valid,uint16_t ahead) {
 struct ADAPTER a=adapter();struct RX_BA_ENTRY b={.fgPaTentative=true,.u2PaOldWinStart=first,.u2PaOldWinEnd=last,.u2WinStart=500,.u2WinEnd=550};struct QUE out={0};struct SW_RFB good=packet(valid),bad=packet(ahead);
 append(&b.rReOrderQue,&good);append(&b.rReOrderQue,&bad);
 CHECK(paRollback(&a,&b,&out,valid));
 CHECK(b.u2WinStart==first && b.u2WinEnd==last && !b.fgPaTentative);
 CHECK(out.count==1 && out.head==&bad && b.rReOrderQue.count==1 && b.rReOrderQue.head==&good);
 CHECK(bad.eDst==RX_PKT_DESTINATION_NULL && good.eDst==RX_PKT_DESTINATION_HOST);
 CHECK(a.rRxCtrl.counts[RX_REORDER_AHEAD_DROP_COUNT]==1 && b.cleared==1);
}
static void no_rollback(void) {
 struct ADAPTER a=adapter();struct RX_BA_ENTRY b={.fgPaTentative=true,.u2PaOldWinStart=100,.u2PaOldWinEnd=120};struct QUE out={0};struct SW_RFB r=packet(130);append(&b.rReOrderQue,&r);
 CHECK(!paRollback(&a,&b,&out,130));CHECK(b.fgPaTentative && !out.count && b.rReOrderQue.count==1 && r.eDst==RX_PKT_DESTINATION_HOST);
 b.fgPaTentative=false;CHECK(!paRollback(&a,&b,&out,110));CHECK(!out.count && r.eDst==RX_PKT_DESTINATION_HOST);
}
static void delivery_unchanged(void) {
 struct ADAPTER a=adapter();struct RX_BA_ENTRY b={0};struct QUE out={0};struct SW_RFB r=packet(200);
 qmPopOutReorderPkt(&a,&b,&r,&out,RX_DATA_REORDER_WITHIN_COUNT);
 CHECK(r.eDst==RX_PKT_DESTINATION_HOST && out.count==1 && a.rRxCtrl.counts[RX_DATA_REORDER_WITHIN_COUNT]==1);
}
int main(void) {duplicate();discard();rollback(100,120,110,130);rollback(4090,5,0,6);no_rollback();delivery_unchanged();printf("%u contract checks, %u failures\n",checks,failures);return failures?1:0;}
