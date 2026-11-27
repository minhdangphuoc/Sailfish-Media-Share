/* Bounded ordinary UDP measurement; does not control the radio. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define SIZE 512
#define MAX_SIZE 1472
static int pkt_size = SIZE;
#define MAX_COUNT 600
static volatile sig_atomic_t stop_mode;
static void stop_probe(int signal_number) {
 if (signal_number==SIGINT) stop_mode=2;
 else if (!stop_mode) stop_mode=1;
}
static int64_t now_us(void) {
 struct timespec t;
 if (clock_gettime(CLOCK_MONOTONIC, &t)) { perror("clock"); exit(2); }
 return (int64_t)t.tv_sec*1000000+t.tv_nsec/1000;
}
static long number(const char *s, long low, long high) {
 char *end; errno=0; long v=strtol(s,&end,10);
 if (errno || !*s || *end || v<low || v>high) { fprintf(stderr,"invalid bound\n"); exit(2); }
 return v;
}
static void packet(unsigned char *p, const char *token, uint32_t seq) {
 memcpy(p,"AWDLUDP1",8); memcpy(p+8,token,16);
 uint32_t wire=htonl(seq); memcpy(p+24,&wire,4);
 for (int i=28;i<pkt_size;i++) p[i]=(unsigned char)((seq+i)%251);
}
static int compare(const void *a,const void *b) {
 int64_t x=*(const int64_t *)a,y=*(const int64_t *)b; return (x>y)-(x<y);
}
int main(int argc,char **argv) {
 if (argc<7 || argc>9) { fprintf(stderr,"usage: HOST PORT TOKEN16 COUNT INTERVAL_MS wlan0|- [BURST 1-8 [SIZE 512-1472]]\n"); return 2; }
 struct sockaddr_in addr={.sin_family=AF_INET};
 if (inet_pton(AF_INET,argv[1],&addr.sin_addr)!=1) return 2;
 uint32_t host=ntohl(addr.sin_addr.s_addr);
 if ((host&0xffffff00u)!=0xc0a81f00u && host!=0x7f000001u) return 2;
 addr.sin_port=htons((uint16_t)number(argv[2],1024,65535));
 if (strlen(argv[3])!=16 || strspn(argv[3],"0123456789abcdef")!=16) return 2;
 int count=(int)number(argv[4],1,MAX_COUNT);
 int64_t interval=number(argv[5],100,1000)*1000;
 /* BURST>1 sends that many consecutive numbered requests back-to-back per slot, so
  * the echoes leave the server together and the router can aggregate them. */
 int burst=argc>=8?(int)number(argv[7],1,8):1;
 if (argc==9) pkt_size=(int)number(argv[8],512,MAX_SIZE);
 if (strcmp(argv[6],"wlan0") && !(host==0x7f000001u && !strcmp(argv[6],"-"))) return 2;
 int fd=socket(AF_INET,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);
 if (fd<0) { perror("socket"); return 2; }
 if (!strcmp(argv[6],"wlan0") && setsockopt(fd,SOL_SOCKET,SO_BINDTODEVICE,"wlan0",6)) { perror("bind device"); close(fd); return 2; }
 if (connect(fd,(struct sockaddr *)&addr,sizeof(addr))) { perror("connect"); close(fd); return 2; }
 struct sigaction action={.sa_handler=stop_probe};
 sigemptyset(&action.sa_mask);
 if (sigaction(SIGTERM,&action,NULL) || sigaction(SIGINT,&action,NULL)) { perror("sigaction");close(fd);return 2; }
 int interrupted=0,drained=1;
 int64_t sent[MAX_COUNT]={0},rtt[MAX_COUNT]={0}; unsigned char seen[MAX_COUNT]={0};
 int next=0,unique=0,duplicates=0,invalid=0,send_errors=0,receive_errors=0,out_of_order=0,highest=-1;
 int64_t start=now_us(),deadline=start+((count-1)/burst)*interval+2000000;
 setvbuf(stdout,NULL,_IOLBF,0);
 for (;;) {
  int64_t current=now_us();
  if (stop_mode==2) { interrupted=1;drained=0;break; }
  if (stop_mode && !interrupted) { interrupted=1;deadline=current+2000000; }
  if (current>=deadline) break;
  if (!stop_mode && !interrupted && next<count && current>=start+(next/burst)*interval) {
   do {
    unsigned char p[MAX_SIZE]; packet(p,argv[3],(uint32_t)next); sent[next]=now_us();
    if (send(fd,p,(size_t)pkt_size,0)!=(ssize_t)pkt_size) { send_errors++; sent[next]=0; }
    next++;
   } while (next<count && next%burst);
  }
  int64_t until=!interrupted && next<count?start+(next/burst)*interval:deadline;
  int wait=(int)((until-now_us()+999)/1000); if (wait<0) wait=0; if (wait>100) wait=100;
  struct pollfd pollfd={.fd=fd,.events=POLLIN};
  int ready=poll(&pollfd,1,wait);
  if (ready<0) { if(errno==EINTR)continue; perror("poll"); close(fd);return 2; }
  if (!ready) continue;
  /* A per-poll bound keeps unexpected traffic from starving the send/deadline. */
  for (int batch=0;batch<128;batch++) {
   unsigned char p[MAX_SIZE+1],expected[MAX_SIZE]; ssize_t n=recv(fd,p,sizeof(p),0);
   if (n<0) { if(errno==EAGAIN || errno==EWOULDBLOCK)break; if(errno==EINTR)continue; receive_errors++;break; }
   uint32_t seq=0;
   if (n!=pkt_size) { invalid++; continue; }
   memcpy(&seq,p+24,4); seq=ntohl(seq);
   if (seq>=(uint32_t)next || !sent[seq]) { invalid++;continue; }
   packet(expected,argv[3],seq);
   if (memcmp(p,expected,(size_t)pkt_size)) { invalid++;continue; }
   int64_t delay=now_us()-sent[seq]; int duplicate=seen[seq];
   if (duplicate) duplicates++;
   else { seen[seq]=1; rtt[unique++]=delay; if ((int)seq<highest)out_of_order++; if((int)seq>highest)highest=(int)seq; }
   printf("{\"event\":\"reply\",\"seq\":%u,\"duplicate\":%s,\"rtt_ms\":%.3f}\n",seq,duplicate?"true":"false",delay/1000.0);
  }
 }
 close(fd); qsort(rtt,(size_t)unique,sizeof(*rtt),compare);
 printf("{\"event\":\"summary\",\"planned\":%d,\"burst\":%d,\"size\":%d,\"interrupted\":%s,\"drain_completed\":%s,\"attempted\":%d,\"sent\":%d,\"unique\":%d,\"duplicates\":%d,\"invalid\":%d,\"send_errors\":%d,\"receive_errors\":%d,\"out_of_order\":%d,",
 count,burst,pkt_size,interrupted?"true":"false",drained?"true":"false",next,next-send_errors,unique,duplicates,invalid,send_errors,receive_errors,out_of_order);
 if (drained) printf("\"lost\":%d,",next-send_errors-unique);
 else printf("\"lost\":null,\"outstanding_at_abort\":%d,",next-send_errors-unique);
 if (unique) printf("\"p50_ms\":%.3f,\"p95_ms\":%.3f,\"max_ms\":%.3f}\n",rtt[(unique-1)/2]/1000.0,rtt[(unique*95+99)/100-1]/1000.0,rtt[unique-1]/1000.0);
 else printf("\"p50_ms\":null,\"p95_ms\":null,\"max_ms\":null}\n");
 return interrupted || unique!=count || duplicates || invalid || send_errors || receive_errors;
}
