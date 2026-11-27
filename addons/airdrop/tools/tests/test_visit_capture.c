/* No actual device I/O: execute the collector with syscall mocks. */
#define _GNU_SOURCE
#define open mock_open
#define close mock_close
#define ioctl mock_ioctl
#define poll mock_poll
#define read mock_read
#define write mock_write
#define clock_gettime mock_clock_gettime
#define main collector_main
#include "../awdl-visit-capture.c"
#undef main
#undef open
#undef close
#undef ioctl
#undef poll
#undef read
#undef write
#undef clock_gettime
#include <assert.h>
#include <stdarg.h>
static int scenario,off_calls,read_calls,writes,closed_ics;
static uint64_t clock_ns;
int mock_open(const char *path,int flags,...) {
 if(!strcmp(path,"capture.raw")) {
  assert((flags&O_EXCL)&&(flags&O_CREAT));
  if(scenario==0){errno=EEXIST;return -1;}return 10;
 }
 assert(!strcmp(path,"/dev/fw_log_ics"));
 if(scenario==1){errno=ENODEV;return -1;}return 11;
}
int mock_close(int fd) {assert(fd==10||fd==11);if(fd==11){assert(off_calls==1);closed_ics++;}return 0;}
int mock_ioctl(int fd,unsigned long request,...) {
 assert(fd==11&&!closed_ics);va_list ap;va_start(ap,request);unsigned long value=va_arg(ap,unsigned long);va_end(ap);
 assert(request==ICS_SET_LEVEL||request==ICS_ON_OFF);
 if(request==ICS_ON_OFF&&!value){off_calls++;if(scenario==7){errno=EIO;return -1;}return 0;}
 assert(value==1);
 if((scenario==2&&request==ICS_SET_LEVEL)||(scenario==3&&request==ICS_ON_OFF)){errno=EIO;return -1;}
 return 0;
}
int mock_clock_gettime(clockid_t id,struct timespec *t) {
 assert(id==CLOCK_BOOTTIME);clock_ns+=100000000u;
 t->tv_sec=clock_ns/1000000000u;t->tv_nsec=clock_ns%1000000000u;return 0;
}
int mock_poll(struct pollfd *p,nfds_t n,int timeout) {
 assert(timeout>=0);if(!n)return 0;
 if(scenario==6){errno=EIO;return -1;}
 if(scenario==8){stop_capture(SIGTERM);errno=EINTR;return -1;}
 p->revents=POLLIN;return 1;
}
ssize_t mock_read(int fd,void *p,size_t n) {
 assert(fd==11&&n>=3);read_calls++;
 if(scenario==5){errno=EIO;return -1;}
 if(read_calls==1){memcpy(p,"abc",3);return 3;}return 0;
}
ssize_t mock_write(int fd,const void *p,size_t n) {
 assert(fd==10&&n==3&&!memcmp(p,"abc",3));writes++;
 if(scenario==4){errno=EIO;return -1;}return (ssize_t)n;
}
int main(void) {
 assert(seconds_arg("1")==1&&seconds_arg("30")==30);
 for(unsigned i=0;i<6;i++) {
  const char *bad[]={"","0","31","-1","3x","99999999999999999999"};assert(seconds_arg(bad[i])==-1);
 }
 for(scenario=0;scenario<=9;scenario++) {
  off_calls=read_calls=writes=closed_ics=0;clock_ns=0;stopped=0;optind=1;
  char *argv[]={"collector","-t","1","-o","capture.raw",NULL};
  int rc=collector_main(5,argv);
  assert(rc==((scenario==8||scenario==9)?0:1));
  assert(off_calls==(scenario>=2?1:0));assert(closed_ics==(scenario>=2?1:0));
  if(scenario==9)assert(writes==1);
 }
 puts("PASS: bounded collector arguments and10 mocked open/setup/read/write/poll/signal/OFF cleanup paths");
 return 0;
}
