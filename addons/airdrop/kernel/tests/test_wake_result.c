#include <assert.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef unsigned char u_int8_t;
#define TRUE 1
#define FALSE 0
#define IS_ENABLED(c) (c)
#define BIT(n) (1u << (n))
#define BITS(a,b) ((~0u << (a)) & (~0u >> (31 - (b))))
#define LP_OWN_EINT_CHECK_RETRY_CNT 2
#define LP_OWN_EINT_CHECK_DELAY 156
#define CONNAC2X_BN0_LPCTL_ADDR 0x1800u
#define PCIE_LPCR_HOST_CLR_OWN 1u
#define PCIE_LPCR_AP_HOST_OWNER_STATE_SYNC 4u
enum {TRACE, INFO, ERROR};
struct ADAPTER;
struct mt66xx_chip_info {
 bool is_support_asic_lp;
 void (*forceEnableHostCsrIrq)(struct ADAPTER *);
};
struct ADAPTER {struct mt66xx_chip_info *chip_info;};
struct event {uint32_t type, address, value;};
struct observation {
 struct event events[128];
 unsigned count, errors, recovered, delays, force_calls, wake_reads;
};
static struct observation observation;
static unsigned wake_after;
static uint32_t debug_value, final_owner;
static void trace(uint32_t type, uint32_t addr, uint32_t value) {
 assert(observation.count < 128);
 observation.events[observation.count++] = (struct event){type, addr, value};
}
static uint32_t read_register(uint32_t address) {
 uint32_t value = 0;
 if (address == 0x7c060A10) {
  observation.wake_reads++;
  value = observation.wake_reads >= wake_after ? BIT(4) : 0;
 } else if (address == 0x7c060B10) value = debug_value;
 else if (address == CONNAC2X_BN0_LPCTL_ADDR) value = final_owner;
 else assert(address == 0x7c060B00 || address == 0x7c060B04 || address == 0x7c060B14);
 trace(0, address, value);
 return value;
}
static void delay(unsigned us) {
 assert(us == LP_OWN_EINT_CHECK_DELAY);
 observation.delays++; trace(2, 0, us);
}
static void force_irq(struct ADAPTER *a) {
 (void)a; observation.force_calls++; trace(3, 0, 0);
}
static void log_message(unsigned level, const char *fmt, ...) {
 char text[256]; va_list ap;
 va_start(ap, fmt); vsnprintf(text, sizeof(text), fmt, ap); va_end(ap);
 if (level == ERROR) observation.errors++;
 if (strstr(text, "EINT trigger recovered")) {
  assert(level == INFO); observation.recovered++;
 }
}
#define HAL_MCR_RD(a,addr,out) do {(void)(a); *(out)=read_register(addr);} while (0)
#define HAL_MCR_WR(a,addr,value) do {(void)(a); trace(1,addr,value);} while (0)
#define kalUdelay(us) delay(us)
#define DBGLOG(module,level,...) log_message(level,__VA_ARGS__)
#include "wake.h"
static unsigned checks, failures;
#define CHECK(x) do {checks++;if(!(x)){failures++;fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);}} while(0)
static void scenario(bool supported, bool force, unsigned awake, uint32_t debug, uint32_t owner) {
 struct mt66xx_chip_info chip = {supported, force ? force_irq : NULL};
 struct ADAPTER a = {&chip};
 u_int8_t result = 0, old_result = 0;
 wake_after = awake; debug_value = debug; final_owner = owner;
 memset(&observation, 0, sizeof(observation));
 baselineOwnClear(&a, &old_result);
 struct observation old = observation;
 memset(&observation, 0, sizeof(observation));
 asicConnac2xLowPowerOwnClear(&a, &result);
 CHECK(result == old_result);
 CHECK(observation.count == old.count);
 CHECK(!memcmp(observation.events, old.events, old.count * sizeof(struct event)));
 CHECK(observation.delays == old.delays);
 CHECK(observation.force_calls == old.force_calls);
 if (!supported) {
  CHECK(result && observation.count == 0 && observation.errors == 0);
  return;
 }
 CHECK(result == !(owner & PCIE_LPCR_AP_HOST_OWNER_STATE_SYNC));
 bool saw_retry = CFG_CHECK_DRVOWN_EINT && awake > 1 &&
                  (debug & BIT(0)) && (debug & BIT(10));
 CHECK(observation.errors == (unsigned)(saw_retry && !result));
 CHECK(observation.recovered == (unsigned)(saw_retry && result));
 if (saw_retry) CHECK(old.errors > 0);
}
int main(void) {
 for (unsigned awake = 1; awake <= 5; awake++)
  for (unsigned debug = 0; debug < 4; debug++)
   for (unsigned owner = 0; owner < 2; owner++)
    for (unsigned force = 0; force < 2; force++)
     scenario(true, force, awake, (debug & 1 ? BIT(0) : 0) |
              (debug & 2 ? BIT(10) : 0) | 0x14014000u, owner ? 4 : 0);
 scenario(false, false, 1, 0, 4);
 scenario(false, true, 5, 0x14014401, 0);
 printf("EINT=%d IRQ=%d: %u wake checks, %u failures\n",
        CFG_CHECK_DRVOWN_EINT, CFG_MTK_WIFI_FORCE_HOST_CSR_IRQ_EN, checks, failures);
 return failures ? 1 : 0;
}
