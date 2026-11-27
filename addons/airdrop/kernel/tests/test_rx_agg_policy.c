#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
struct WIFI_VAR {
 uint8_t ucAmsduInAmpduRx, ucHtAmsduInAmpduRx, ucVhtAmsduInAmpduRx;
 uint8_t ucHeAmsduInAmpduRx, ucEhtAmsduInAmpduRx;
};
struct ADAPTER { struct WIFI_VAR rWifiVar; uint32_t unchanged; };
struct GLUE_INFO { struct ADAPTER *prAdapter; };
struct net_device { struct GLUE_INFO *private_area; };
#define netdev_priv(dev) (&(dev)->private_area)
#define READ_ONCE(value) (value)
#define kalSnprintf snprintf
#include "query.h"
int main(void)
{
 unsigned values[]={0,1,2,255}, checks=0;
 struct ADAPTER ad={0}, before;
 struct GLUE_INFO glue={&ad}; struct net_device dev={&glue};
 unsigned mask=7|(CFG_SUPPORT_802_11AX?8:0)|(CFG_SUPPORT_802_11BE?16:0);
 for(unsigned a=0;a<4;a++) for(unsigned b=0;b<4;b++) for(unsigned c=0;c<4;c++)
 for(unsigned d=0;d<4;d++) for(unsigned e=0;e<4;e++) {
  ad.rWifiVar=(struct WIFI_VAR){values[a],values[b],values[c],values[d],values[e]};
  ad.unchanged=0x12345678;before=ad;
  unsigned char buffer[66];memset(buffer,0xa5,sizeof(buffer));char expected[64];
  int n=priv_driver_get_rx_agg_policy(&dev,(char *)buffer,64);
  int expected_n=snprintf(expected,sizeof(expected),"v=1 mask=%u rx=%u ht=%u vht=%u he=%u eht=%u",mask,values[a],values[b],values[c],CFG_SUPPORT_802_11AX?values[d]:255,CFG_SUPPORT_802_11BE?values[e]:255);
  assert(n==expected_n && !strcmp((char *)buffer,expected));
  assert(buffer[64]==0xa5 && buffer[65]==0xa5);
  assert(!memcmp(&ad,&before,sizeof(ad)));checks++;
 }
 for(int n=0;n<64;n++) {
  char buffer[65],copy[65];memset(buffer,0x5a,sizeof(buffer));memcpy(copy,buffer,sizeof(copy));
  assert(priv_driver_get_rx_agg_policy(&dev,buffer,n)==-EINVAL);
  assert(!memcmp(buffer,copy,sizeof(buffer)));checks++;
 }
 char buffer[64];
 assert(priv_driver_get_rx_agg_policy(NULL,buffer,64)==-EINVAL);
 assert(priv_driver_get_rx_agg_policy(&dev,NULL,64)==-EINVAL);
 dev.private_area=NULL;assert(priv_driver_get_rx_agg_policy(&dev,buffer,64)==-EINVAL);
 dev.private_area=&glue;glue.prAdapter=NULL;assert(priv_driver_get_rx_agg_policy(&dev,buffer,64)==-EINVAL);
 printf("AX=%d BE=%d: %u runtime query checks plus4 null-pointer guards passed\n",CFG_SUPPORT_802_11AX,CFG_SUPPORT_802_11BE,checks);
}
