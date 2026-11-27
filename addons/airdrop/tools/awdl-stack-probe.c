/* Bounded read-only IPv4 packet tap; no monitor, promiscuity or transmit calls. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <linux/if_ether.h>
#include <linux/if_packet.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

struct sample {uint32_t seq; uint16_t ip_id;};
static uint16_t be16(const unsigned char *p) {return (uint16_t)((p[0]<<8)|p[1]);}
/* Input is the IPv4 body from AF_PACKET/SOCK_DGRAM, not an Ethernet header. */
static int identify(const unsigned char *p, size_t n, uint32_t peer, uint32_t local,
                    unsigned port, const char *token, struct sample *sample) {
 if (n<20 || p[0]>>4!=4 || p[9]!=17) return 0;
 size_t ihl=(p[0]&15u)*4u;
 if (ihl<20 || n<ihl+8 || (be16(p+6)&0x3fff)) return 0;
 if (memcmp(p+12,&peer,4) || memcmp(p+16,&local,4)) return 0;
 const unsigned char *udp=p+ihl, *body=udp+8;
 if (be16(udp)!=port || n<ihl+8+28 ||
     memcmp(body,"AWDLUDP1",8) || memcmp(body+8,token,16)) return 0;
 if (be16(udp+4)!=520 || be16(p+2)!=ihl+520 || n<ihl+520) return -1;
 uint32_t seq; memcpy(&seq,body+24,4); seq=ntohl(seq);
 if (seq>=600) return -1;
 for (unsigned i=28;i<512;i++) if (body[i]!=(unsigned char)((seq+i)%251)) return -1;
 sample->seq=seq; sample->ip_id=be16(p+4);
 return 1;
}

#ifndef STACK_PROBE_TEST
static volatile sig_atomic_t stopped;
static void stop_capture(int sig) {(void)sig; stopped=1;}
static int64_t now_us(void) {
 struct timespec t;
 if (clock_gettime(CLOCK_MONOTONIC,&t)) {perror("clock");exit(2);}
 return (int64_t)t.tv_sec*1000000+t.tv_nsec/1000;
}
static unsigned bound(const char *text,unsigned low,unsigned high) {
 char *end; errno=0; unsigned long n=strtoul(text,&end,10);
 if (errno || !*text || *end || n<low || n>high) {fprintf(stderr,"invalid bound\n");exit(2);}
 return (unsigned)n;
}
int main(int argc,char **argv) {
 if (argc!=6 || strcmp(argv[5],"wlan0")) {
  fprintf(stderr,"usage: PEER PORT TOKEN16 SECONDS wlan0\n");return 2;
 }
 struct in_addr peer;
 if (inet_pton(AF_INET,argv[1],&peer)!=1 ||
     (ntohl(peer.s_addr)&0xffffff00u)!=0xc0a81f00u ||
     strlen(argv[3])!=16 || strspn(argv[3],"0123456789abcdef")!=16) return 2;
 unsigned port=bound(argv[2],1024,65535),seconds=bound(argv[4],1,90);
 unsigned index=if_nametoindex("wlan0"); if (!index) {perror("ifindex");return 2;}
 int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
 if (fd<0) {perror("address socket");return 2;}
 struct ifreq iface={0}; memcpy(iface.ifr_name,"wlan0",6);
 if (ioctl(fd,SIOCGIFADDR,&iface)) {perror("local address");close(fd);return 2;}
 struct in_addr local=((struct sockaddr_in *)&iface.ifr_addr)->sin_addr;
 close(fd);
 if ((ntohl(local.s_addr)&0xffffff00u)!=0xc0a81f00u || local.s_addr==peer.s_addr) return 2;
 fd=socket(AF_PACKET,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,htons(ETH_P_IP));
 if (fd<0) {perror("packet socket");return 2;}
 struct sockaddr_ll link={.sll_family=AF_PACKET,.sll_protocol=htons(ETH_P_IP),.sll_ifindex=(int)index};
 if (bind(fd,(struct sockaddr *)&link,sizeof(link))) {perror("bind");close(fd);return 2;}
 struct sigaction action={.sa_handler=stop_capture}; sigemptyset(&action.sa_mask);
 if (sigaction(SIGTERM,&action,NULL) || sigaction(SIGINT,&action,NULL)) {perror("signal");close(fd);return 2;}
 unsigned examined=0,unique=0,duplicates=0,invalid=0,errors=0;
 unsigned char seen[600]={0};
 setvbuf(stdout,NULL,_IOLBF,0);
 printf("{\"event\":\"ready\",\"interface\":\"wlan0\",\"seconds\":%u}\n",seconds);
 int64_t deadline=now_us()+(int64_t)seconds*1000000;
 while (!stopped && now_us()<deadline && examined<100000) {
  struct pollfd pollfd={.fd=fd,.events=POLLIN};
  int status=poll(&pollfd,1,100);
  if (status<0) {if(errno==EINTR)continue;errors++;break;}
  if (!status) continue;
  unsigned char packet[2048]; struct sockaddr_ll source={0}; socklen_t length=sizeof(source);
  ssize_t size=recvfrom(fd,packet,sizeof(packet),MSG_TRUNC,(struct sockaddr *)&source,&length);
  if (size<0) {if(errno==EAGAIN || errno==EINTR)continue;errors++;break;}
  examined++;
  if (size>(ssize_t)sizeof(packet) || source.sll_ifindex!=(int)index ||
      source.sll_pkttype==PACKET_OUTGOING) continue;
  struct sample sample;
  int matched=identify(packet,(size_t)size,peer.s_addr,local.s_addr,port,argv[3],&sample);
  if (matched<0) {invalid++;continue;}
  if (!matched) continue;
  unsigned duplicate=seen[sample.seq];
  if (duplicate) duplicates++; else {unique++;seen[sample.seq]=1;}
  printf("{\"event\":\"stack_reply\",\"seq\":%u,\"ip_id\":%u,\"packet_type\":%u,\"duplicate\":%s,\"monotonic_us\":%lld}\n",
         sample.seq,sample.ip_id,source.sll_pkttype,duplicate?"true":"false",(long long)now_us());
 }
 struct tpacket_stats stats={0}; socklen_t length=sizeof(stats);
 if (getsockopt(fd,SOL_PACKET,PACKET_STATISTICS,&stats,&length) || length!=sizeof(stats)) errors++;
 close(fd);
 printf("{\"event\":\"summary\",\"interrupted\":%s,\"examined\":%u,\"unique\":%u,\"duplicates\":%u,\"invalid_matching\":%u,\"errors\":%u,\"socket_packets\":%u,\"socket_drops\":%u,\"limit_reached\":%s}\n",
        stopped?"true":"false",examined,unique,duplicates,invalid,errors,
        stats.tp_packets,stats.tp_drops,examined>=100000?"true":"false");
 return errors || invalid || stats.tp_drops || examined>=100000;
}
#endif
