/* Exercise the extracted production function; compare state traces across builds. */
#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t OS_SYSTIME;
typedef unsigned char u_int8_t;
struct LINK { unsigned u4NumElem; };
struct ROOT_TIMER { struct LINK rLinkHead; OS_SYSTIME rNextExpiredSysTime; };
struct GLUE { unsigned long ulFlag; };
struct ADAPTER { struct ROOT_TIMER rRootTimer; struct GLUE *prGlueInfo; int fgCnmDoTimeOut; };
struct TIMER { void (*pfMgmtTimeOutFunc)(void); const char *pFuncString; unsigned u2Minutes; OS_SYSTIME rExpiredSysTime; int eType, rLinkEntry, pending, valid; };
enum { TRACE, INFO, WARN };
static unsigned now, scheduled, delay, warning, information, insertions;
#define FALSE 0
#define TRUE 1
#define MSEC_PER_SEC 1000u
#define MSEC_PER_MIN 60000u
#define KAL_HZ 250u
#define ASSERT assert
#define KAL_SPIN_LOCK_DECLARATION()
#define KAL_ACQUIRE_SPIN_LOCK(a,b) ((void)0)
#define KAL_RELEASE_SPIN_LOCK(a,b) ((void)0)
#define GLUE_FLAG_TIMEOUT_BIT 0
#define KAL_TEST_BIT(b,p) (((p) >> (b)) & 1)
#define KAL_SET_BIT(b,p) ((p) |= 1ul << (b))
#define LINK_IS_EMPTY(p) (!(p)->u4NumElem)
#define LINK_INSERT_TAIL(p,e) ((p)->u4NumElem++,insertions++)
#define TIME_BEFORE(a,b) ((int32_t)((a)-(b)) < 0)
#define MSEC_TO_SYSTIME(t) (t)
#define kalGetTimeTick() now
#define timerPendingTimer(t) ((t)->pending)
#define cnmTimerIsTimerValid(a,t) ((t)->valid)
static void cnmTimerSetTimer(struct ADAPTER *a, unsigned d, int type)
{ (void)a; (void)type; scheduled++; delay=d; }
static void log_record(int level, const char *fmt, ...)
{
 if (!strncmp(fmt,"Invalid NextExpiredSysTime:",26)) { assert(level==WARN); warning++; }
 if (!strncmp(fmt,"Stale empty timer root:",23)) { assert(level==INFO); information++; }
}
#define DBGLOG_LIMITED(module,level,...) log_record(level,__VA_ARGS__)
#include "timer-function.h"
static void callback(void) {}
int main(void)
{
 const unsigned times[]={10000u,2u,0xfffffff0u};
 const unsigned intervals[]={0,1,500,60000,60001};
 unsigned cases=0, empty_warn=0, pending_warn=0, empty_info=0;
 for(unsigned ti=0;ti<3;ti++) for(unsigned count=0;count<3;count++)
 for(unsigned overdue=0;overdue<2;overdue++) for(unsigned flagged=0;flagged<2;flagged++)
 for(unsigned pending=0;pending<2;pending++) for(unsigned valid=0;valid<2;valid++)
 for(unsigned callback_set=0;callback_set<2;callback_set++) for(unsigned timeout=0;timeout<5;timeout++) {
  now=times[ti]; scheduled=delay=warning=information=insertions=0;
  struct GLUE glue={flagged};
  struct ADAPTER ad={.rRootTimer={{count},now+(overdue ? -4288u : 1000u)},.prGlueInfo=&glue};
  struct TIMER timer={.pfMgmtTimeOutFunc=callback_set?callback:NULL,.pFuncString="test",.pending=pending,.valid=valid};
  cnmTimerStartTimerList(&ad,&timer,intervals[timeout]);
  /* A warning with a pending timer must never be downgraded. */
  unsigned expected=overdue&&!flagged;
#ifdef EXPECT_EMPTY_INFO
  assert(warning==(expected&&count!=0));
  assert(information==(expected&&count==0));
#else
  assert(warning==expected); assert(information==0);
#endif
  if(count) pending_warn+=warning; else {empty_warn+=warning;empty_info+=information;}
  printf("STATE %u %u %u %u %u %lu %u %u %u\n",cases++,ad.rRootTimer.rLinkHead.u4NumElem,ad.rRootTimer.rNextExpiredSysTime,timer.u2Minutes,timer.rExpiredSysTime,glue.ulFlag,scheduled,delay,insertions);
 }
 fprintf(stderr,"cases=%u empty_warn=%u pending_warn=%u empty_info=%u\n",cases,empty_warn,pending_warn,empty_info);
 return 0;
}
