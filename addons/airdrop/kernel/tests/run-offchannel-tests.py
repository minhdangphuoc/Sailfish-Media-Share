#!/usr/bin/env python3
"""Extract actual kernel recovery paths and exercise them on the PC, no device."""
from pathlib import Path
import argparse,re,subprocess,tempfile
p=argparse.ArgumentParser(description=__doc__);p.add_argument('tree',type=Path);args=p.parse_args()
vendor=(args.tree/'os/linux/gl_vendor.c').read_text();ais=(args.tree/'mgmt/ais_fsm.c').read_text()
def function(text,name):
    m=re.search(r'^[^\n]*\b'+name+r'\s*\([^;{}]*\)\s*\{',text,re.M)
    if not m:raise ValueError('Missing definition '+name)
    end=m.end();depth=1
    while depth:
        depth+=(text[end]=='{')-(text[end]=='}');end+=1
    return text[m.start():end]+'\n'
def define(name):
    m=re.search(r'^#define\s+'+name+r'\b[^\n]*',vendor,re.M)
    if not m:raise ValueError('Missing constant '+name)
    return m[0]+'\n'
has_rf_visits = 'AWDL_RF_F_VISITS' in vendor
extra_defs = ['AWDL_RF_F_VISITS','AWDL_OC_LATE_RETURN_MS','AWDL_OC_DUTY_WINDOW_MS',
              'AWDL_OC_DUTY_MAX_MS','AWDL_OC_RING_SIZE'] if has_rf_visits else []
extra_fns = ['awdl_oc_trip','awdl_oc_duty_finish_locked','awdl_oc_duty_ok_locked',
             'awdl_oc_owner'] if has_rf_visits else []
extra_tail = ['awdl_offchan_watchdog'] if has_rf_visits else []
parts=[define(n) for n in ['AWDL_OC_COOKIE_PREFIX','AWDL_OC_CANCEL_RETRIES',
       'AWDL_OC_CANCEL_RETRY_MS','AWDL_OC_DWELL_MIN_MS','AWDL_OC_DWELL_MAX_MS',
       'AWDL_OC_HOME_MIN_MS','AWDL_OC_MARGIN_MS','AWDL_OC_CANCEL_BACKOFF_MS','AWDL_WD_PERIOD_MS','AWDL_NO_READER_GRACE_S'] + extra_defs]
parts += [function(ais,'aisFsmReleaseCh'),function(ais,'aisFsmRunEventCancelRemainOnChannel')]
parts += [function(vendor,n) for n in extra_fns + ['awdlOffchanRestoreTx','awdlOffchanIndicate',
 'wlanoidAwdlOffchanCancel','awdl_offchan_state','awdl_offchan_cancel_locked'] + extra_tail + [
 'awdl_session_stop_locked','awdl_watchdog','awdlSessionTeardown',
 'wlanoidAwdlOffchanStart','awdl_offchan_start_locked']]
if has_rf_visits:
    parts.insert(0,'#define AWDL_TEST_HAS_RF_VISITS 1\n')
if 'struct AWDL_RF_SNAPSHOT' in vendor:
    parts.insert(0,'#define AWDL_TEST_HAS_RF 1\n')
with tempfile.TemporaryDirectory(prefix='awdl-offchannel-tests-') as tmp:
    tmp=Path(tmp);(tmp/'offchannel-extracted.h').write_text(''.join(parts))
    defs = (['-DAWDL_TEST_HAS_RF_VISITS=1'] if has_rf_visits else []) + (['-DAWDL_TEST_HAS_RF=1'] if 'struct AWDL_RF_SNAPSHOT' in vendor else [])
    subprocess.run(['cc','-std=gnu11','-O1','-g','-Wall','-Wextra','-Werror',
      '-Wno-unused-function','-Wno-unused-parameter','-fsanitize=address,undefined',
      '-fno-sanitize-recover=all',*defs,'-I'+str(tmp),str(Path(__file__).with_name('test_awdl_offchannel.c')),
      '-o',str(tmp/'test')],check=True)
    subprocess.run([str(tmp/'test')],check=True)
