/* Exclusive, bounded ICS raw collector for approved visit experiments.
 * This tool never requests a visit, enables the vendor monitor or injects frames.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#define ICS_SET_LEVEL 0x4004fc01u
#define ICS_ON_OFF 0x4004fc00u
static volatile sig_atomic_t stopped;
static void stop_capture(int sig) { (void)sig; stopped=1; }
static int seconds_arg(const char *s) {
 char *end;errno=0;long n=strtol(s,&end,10);
 if(errno||!*s||*end||n<1||n>30)return -1;
 return (int)n;
}
static int write_all(int fd,const unsigned char *p,size_t n) {
 while(n) {
  ssize_t k=write(fd,p,n);
  if(k<0&&errno==EINTR&&!stopped)continue;
  if(k<=0)return -1;
  p+=k;n-=(size_t)k;
 }
 return 0;
}
static uint64_t boottime_ns(void) {
 struct timespec t;
 if(clock_gettime(CLOCK_BOOTTIME,&t)<0)return 0;
 return (uint64_t)t.tv_sec*1000000000u+(uint64_t)t.tv_nsec;
}
int main(int argc,char **argv) {
 int secs=3,c,rc=0,fd=-1;const char *path=NULL;
 while((c=getopt(argc,argv,"t:o:h"))!=-1) {
  if(c=='t')secs=seconds_arg(optarg);
  else if(c=='o')path=optarg;
  else if(c=='h'){puts("usage: awdl-visit-capture -t 1..30 -o NEW.raw");return 0;}
  else return 2;
 }
 if(secs<1||!path||optind!=argc){fputs("need -t 1..30 -o NEW.raw\n",stderr);return 2;}
 int out=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
 if(out<0){perror("capture output");return 1;}
 struct sigaction action={.sa_handler=stop_capture};sigemptyset(&action.sa_mask);
 if(sigaction(SIGINT,&action,NULL)<0||sigaction(SIGTERM,&action,NULL)<0){perror("signal handler");rc=1;goto done;}
 fd=open("/dev/fw_log_ics",O_RDONLY|O_NONBLOCK|O_CLOEXEC);
 if(fd<0){perror("ICS open");rc=1;goto done;}
 if(ioctl(fd,ICS_SET_LEVEL,(unsigned long)1)<0||ioctl(fd,ICS_ON_OFF,(unsigned long)1)<0){perror("ICS setup");rc=1;goto done;}
 uint64_t start=boottime_ns();
 if(!start){perror("CLOCK_BOOTTIME");rc=1;goto done;}
 fprintf(stderr,"READY boottime_ns=%llu seconds=%d\n",(unsigned long long)start,secs);fflush(stderr);
 uint64_t end=start+(uint64_t)secs*1000000000u;
 unsigned char buf[65536];struct pollfd poller={.fd=fd,.events=POLLIN};
 while(!stopped) {
  uint64_t now=boottime_ns();
  if(!now){rc=1;break;}
  if(now>=end)break;
  unsigned left=(unsigned)((end-now+999999u)/1000000u);
  int ready=poll(&poller,1,left<250?(int)left:250);
  if(ready<0){if(errno==EINTR)continue;perror("ICS poll");rc=1;break;}
  if(!ready)continue;
  if(poller.revents&(POLLERR|POLLHUP|POLLNVAL)){fputs("ICS poll error\n",stderr);rc=1;break;}
  ssize_t n=read(fd,buf,sizeof buf);
  if(n<0){if(errno==EAGAIN||errno==EINTR)continue;perror("ICS read");rc=1;break;}
  if(!n){poll(NULL,0,10);continue;}
  if(write_all(out,buf,(size_t)n)<0){perror("capture write");rc=1;break;}
 }
done:
 if(fd>=0) {
  if(ioctl(fd,ICS_ON_OFF,(unsigned long)0)<0){perror("ICS OFF");rc=1;}
  if(close(fd)<0){perror("ICS close");rc=1;}
 }
 if(close(out)<0){perror("output close");rc=1;}
 return rc;
}
