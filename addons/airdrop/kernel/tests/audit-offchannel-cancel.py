#!/usr/bin/env python3
"""PC-only audit of the actual0014 cancel helper. Exit2 exposes false-home state."""
from pathlib import Path
import argparse
import re
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('tree', type=Path)
args = parser.parse_args()
source = (args.tree/'os/linux/gl_vendor.c').read_text()
start = source.index('static int awdl_offchan_cancel_locked(void)')
brace = source.index('{', start)
depth = 1
end = brace+1
while depth:
    depth += (source[end] == '{') - (source[end] == '}')
    end += 1
helper = source[start:end]
def define(name):
    match = re.search(r'^#define\s+'+name+r'\s+(\d+)\s*$', source, re.M)
    if not match: raise ValueError('Review changed constant '+name)
    return '#define '+name+' '+match[1]+'\n'

stub = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <errno.h>
#define WLAN_STATUS_SUCCESS 0u
#define WLAN_STATUS_ADAPTER_NOT_READY 1u
#define WLAN_STATUS_RESOURCES 2u
#define AWDL_OC_IDLE 0
#define spin_lock_irqsave(lock, flags) do { (void)(lock); (flags)=0; } while(0)
#define spin_unlock_irqrestore(lock, flags) do { (void)(lock); (void)(flags); } while(0)
static int awdl_oc_lock, awdl_oc_wd, glue;
static unsigned long jiffies=1000;
static struct { void *glue; } awdl;
static struct { unsigned state, cancel_fail; unsigned long home_since; } awdl_oc;
static bool kernel_still_away;
static uint32_t mock_status;
static unsigned scheduled;
static uint32_t wlanoidAwdlOffchanCancel(void) { return 0; }
static uint32_t kalIoctl(void *g, uint32_t (*oid)(void), void *buffer,
    unsigned len, uint32_t *written) {
    (void)g; (void)oid; (void)buffer; (void)len; (void)written;
    if (mock_status==WLAN_STATUS_SUCCESS) {
        kernel_still_away=false;
        awdl_oc.state=AWDL_OC_IDLE;
    }
    return mock_status;
}
static unsigned awdl_offchan_state(void) { return awdl_oc.state; }
static unsigned msecs_to_jiffies(unsigned ms) { return ms; }
static void schedule_delayed_work(int *work, unsigned delay) {
    (void)work; assert(delay>0); scheduled++;
}
'''
test = r'''
static void reset(uint32_t status) {
    awdl.glue=&glue;
    awdl_oc.state=1;
    awdl_oc.cancel_fail=0;
    awdl_oc.home_since=0;
    kernel_still_away=true;
    mock_status=status;
    scheduled=0;
}
int main(void) {
    assert(jiffies==1000);
    reset(WLAN_STATUS_SUCCESS);
    assert(awdl_offchan_cancel_locked()==0);
    assert(!kernel_still_away && awdl_oc.state==AWDL_OC_IDLE);
    reset(WLAN_STATUS_RESOURCES);
    assert(awdl_offchan_cancel_locked()==-EIO);
    assert(kernel_still_away && awdl_oc.state!=AWDL_OC_IDLE && scheduled==1);
    mock_status=WLAN_STATUS_SUCCESS;
    assert(awdl_offchan_cancel_locked()==0 && !kernel_still_away);
    reset(WLAN_STATUS_RESOURCES);
    int result=-EIO;
    for (unsigned n=0; n<AWDL_OC_CANCEL_RETRIES; n++)
        result=awdl_offchan_cancel_locked();
    if (result==0 && awdl_oc.state==AWDL_OC_IDLE && kernel_still_away) {
        puts("FAIL: actual cancel helper reports home after repeated failed cancellations; simulated AIS still away");
        printf("cancel_fail=%u retries_scheduled=%u home_since=%lu\n",
            awdl_oc.cancel_fail, scheduled, awdl_oc.home_since);
        return 2;
    }
    assert(result!=0 && awdl_oc.state!=AWDL_OC_IDLE && kernel_still_away);
    puts("PASS: failed cancellation retains away ownership and does not report home");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='awdl-offchannel-audit-') as work:
    work = Path(work)
    cfile = work/'audit.c'
    cfile.write_text(stub+define('AWDL_OC_CANCEL_RETRIES')+
                     define('AWDL_OC_CANCEL_RETRY_MS')+
                     (define('AWDL_OC_CANCEL_BACKOFF_MS') if 'AWDL_OC_CANCEL_BACKOFF_MS' in source else '')+helper+'\n'+test)
    subprocess.run(['cc','-std=gnu11','-O1','-g','-Wall','-Wextra','-Werror',
                    '-fsanitize=undefined','-fno-sanitize-recover=all',
                    str(cfile),'-o',str(work/'audit')],check=True)
    result=subprocess.run([str(work/'audit')],capture_output=True,text=True)
    print(result.stdout,end='')
    print(result.stderr,end='')
    raise SystemExit(result.returncode)
