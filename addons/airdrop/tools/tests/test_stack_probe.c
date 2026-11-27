#define STACK_PROBE_TEST
#include "../awdl-stack-probe.c"
#include <assert.h>
static unsigned checks;
#define CHECK(x) do {checks++;assert(x);} while(0)
static const char token[]="0123456789abcdef";
static uint32_t peer,local;
static void put16(unsigned char *p,unsigned n) {p[0]=n>>8;p[1]=n;}
static unsigned build(unsigned char *p,unsigned options,uint32_t seq) {
 unsigned ihl=20+options; memset(p,0,640);p[0]=0x40|(ihl/4);p[9]=17;
 put16(p+2,ihl+520);put16(p+4,1234);memcpy(p+12,&peer,4);memcpy(p+16,&local,4);
 unsigned char *udp=p+ihl,*body=udp+8;put16(udp,41495);put16(udp+2,50001);put16(udp+4,520);
 memcpy(body,"AWDLUDP1",8);memcpy(body+8,token,16);uint32_t wire=htonl(seq);memcpy(body+24,&wire,4);
 for(unsigned i=28;i<512;i++)body[i]=(seq+i)%251;
 return ihl+520;
}
int main(void) {
 struct in_addr address;assert(inet_pton(AF_INET,"192.168.31.239",&address)==1);peer=address.s_addr;
 assert(inet_pton(AF_INET,"192.168.31.124",&address)==1);local=address.s_addr;
 unsigned char p[640];struct sample sample;
 for(unsigned options=0;options<=40;options+=4) {
  unsigned n=build(p,options,599);
  CHECK(identify(p,n,peer,local,41495,token,&sample)==1);
  CHECK(sample.seq==599 && sample.ip_id==1234);
  for(unsigned len=0;len<n;len++)CHECK(identify(p,len,peer,local,41495,token,&sample)!=1);
 }
 unsigned n=build(p,0,1);
 CHECK(!identify(p,n,local,peer,41495,token,&sample));
 CHECK(!identify(p,n,peer,local,41494,token,&sample));
 CHECK(!identify(p,n,peer,local,41495,"abcdef0123456789",&sample));
 p[0]=0x65;CHECK(!identify(p,n,peer,local,41495,token,&sample));
 build(p,0,1);p[0]=0x44;CHECK(!identify(p,n,peer,local,41495,token,&sample));
 build(p,0,1);p[9]=6;CHECK(!identify(p,n,peer,local,41495,token,&sample));
 build(p,0,1);put16(p+6,0x2000);CHECK(!identify(p,n,peer,local,41495,token,&sample));
 put16(p+6,1);CHECK(!identify(p,n,peer,local,41495,token,&sample));
 put16(p+6,0x4000);CHECK(identify(p,n,peer,local,41495,token,&sample)==1);
 build(p,0,600);CHECK(identify(p,n,peer,local,41495,token,&sample)==-1);
 build(p,0,1);p[50]^=1;CHECK(!identify(p,n,peer,local,41495,token,&sample));
 build(p,0,1);p[n-1]^=1;CHECK(identify(p,n,peer,local,41495,token,&sample)==-1);
 build(p,0,1);put16(p+24,519);CHECK(identify(p,n,peer,local,41495,token,&sample)==-1);
 build(p,0,1);put16(p+2,n-1);CHECK(identify(p,n,peer,local,41495,token,&sample)==-1);
 printf("%u stack parser checks passed\n",checks);
}
