/* Kernel stand-ins for the census code extracted from nic_rx.c (host tests). */
#ifndef AWDL_CENSUS_STUBS_H
#define AWDL_CENSUS_STUBS_H
#include <assert.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#if __has_include("awdl_census.h")
#define AWDL_HAVE_CENSUS 1
#include "awdl_census.h"
#if __has_include("awdl_amsdu.h")
#define AWDL_HAVE_AMSDU 1 /* trees from patch 0029 on */
#include "awdl_amsdu.h"
#endif
#else
struct GLUE_INFO {uint8_t fgIsEnableMon;};
struct ADAPTER {struct GLUE_INFO *prGlueInfo;}; /* trees from before patch 0028 */
#endif
#ifdef AWDL_HAVE_CENSUS
typedef struct {int v;} atomic_t;
#define ATOMIC_INIT(x) {x}
#define atomic_read(p) __atomic_load_n(&(p)->v,__ATOMIC_RELAXED)
#define atomic_set(p,x) __atomic_store_n(&(p)->v,(x),__ATOMIC_RELAXED)
#define atomic_inc(p) ((void)__atomic_add_fetch(&(p)->v,1,__ATOMIC_RELAXED))
#define atomic_inc_return(p) __atomic_add_fetch(&(p)->v,1,__ATOMIC_RELAXED)
#define HZ 100
static unsigned long jiffies;
#define time_after(a,b) ((long)((b)-(a))<0)
#define time_before(a,b) time_after(b,a)
#define PKT_TYPE_NUM 10
#if __has_include("awdl_pn.h")
#include "awdl_pn.h" /* trees from patch 0030 on */
#define MAX_KEY_NUM 8
enum {RX_GROUP_VLD_1,RX_GROUP_VLD_2,RX_GROUP_VLD_3,RX_GROUP_VLD_4,RX_GROUP_VLD_5,RX_GROUP_VLD_NUM};
struct HW_MAC_RX_STS_GROUP_1 {uint8_t aucPN[16];};
struct HW_MAC_RX_STS_GROUP_4 {uint16_t u2FrameCtl;uint8_t aucTA[6];uint16_t u2SeqFrag;uint16_t u2Qos;uint32_t u4HTC;};
#define HAL_RX_STATUS_GET_FRAME_CTL_FIELD(g4) ((g4)->u2FrameCtl)
#endif
static atomic_t awdlRxFormat=ATOMIC_INIT(1); /* defined above the extracted region */
struct GLUE_INFO {uint8_t fgIsEnableMon;};
struct RX_DESC_OPS_T {void *nic_rxd_get_pkt_type;};
struct mt66xx_chip_info {uint16_t rxd_size;struct RX_DESC_OPS_T *prRxDescOps;};
struct ADAPTER {
 struct GLUE_INFO *prGlueInfo;struct mt66xx_chip_info *chip_info;
 struct {uint64_t au8PktTypeCnt[AWDL_PKT_TYPES];} rRxCtrl;
};
/* Public declarations the driver header provides. */
enum {AWDL_NOTE_READ_NOTREADY,AWDL_NOTE_READ_SEGMENT,AWDL_NOTE_TYPE_OUT_OF_DEF,
 AWDL_NOTE_SWDEF_MGMT,AWDL_NOTE_SWDEF_DATA,AWDL_NOTE_NUM};
struct SW_RFB;
void nicRxAwdlCensus(struct ADAPTER *ad,struct SW_RFB *rfb);
void nicRxAwdlNote(uint8_t kind);
int nicRxAwdlCensusStart(struct ADAPTER *ad,const uint8_t *own,const uint8_t *bssid,uint8_t lease_s);
void nicRxAwdlCensusStop(struct ADAPTER *ad);
#endif /* AWDL_HAVE_CENSUS */
#endif
