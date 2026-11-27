#!/usr/bin/env python3
"""Exercise the actual op6 RF geometry, session and recovery code on the PC.

usage: run-rf-tests.py <tree> [--base <earlier tree>]

--base also runs the same harness on the earlier tree and requires the
wire-visible transcript of the validated geometry (36 / 80 MHz: snapshot, start
command, query replies, stop command) to be identical.
"""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('tree',type=Path)
p.add_argument('--base',type=Path)
args=p.parse_args()

def run(tree):
    source=(tree/'os/linux/gl_vendor.c').read_text()
    wire=(tree/'include/wsys_cmd_handler_fw.h').read_text()

    def function(name):
        match=re.search(r'^[^\n]*\b'+name+r'\s*\([^;{}]*\)\s*\{',source,re.M)
        if not match:raise ValueError(name)
        end=match.end();depth=1
        while depth:
            depth+=(source[end]=='{')-(source[end]=='}');end+=1
        return source[match.start():end]+'\n'

    def structure(text,name):
        return re.search(r'struct '+name+r'\s*\{.*?^\};',text,re.M|re.S)[0]+'\n'

    def define(name):
        m=re.search(r'^#define\s+'+name+r'\b[^\n]*',source,re.M)
        return m[0]+'\n' if m else ''

    geom='static uint32_t wlanoidAwdlRfSnapshot' in source and 'awdl_rf_geom(' in source
    rf_visits='AWDL_RF_F_VISITS' in source
    names=['awdl_fixed_channel_supported']+([] if geom else ['awdl_rf_profile'])+['wlanoidAwdlRfSnapshot',
           'awdl_rf_snapshot','awdl_rf_clear','awdl_rf_stop_locked']+(['awdl_rf_geom_log'] if geom else [])+[
           'awdl_rf_start_locked','awdl_rf_watchdog','awdl_rf_check','awdl_rf_ctrl']
    idle_disable = 'static uint32_t wlanoidAwdlRfDisable(' in source
    if idle_disable:
        names.insert(names.index('awdl_rf_stop_locked'), 'wlanoidAwdlRfDisable')
    with tempfile.TemporaryDirectory(prefix='awdl-rf-tests-') as directory:
        folder=Path(directory)
        (folder/'rf-types.h').write_text(('#define AWDL_TEST_HAS_RF_VISITS 1\n' if rf_visits else '')+define('AWDL_RF_F_VISITS')+define('AWDL_RF_VISIT_SETTLE_MS')+define('AWDL_RF_SKIP_MAX')+('#define AWDL_TEST_HAS_IDLE_DISABLE 1\n' if idle_disable else '')+('#define AWDL_TEST_HAS_DIAG 1\n' if 'nicRxAwdlDiagBegin(' in source else '')+('#define AWDL_TEST_HAS_CENSUS 1\n' if 'nicRxAwdlCensusStart(' in source else '')+('#define AWDL_TEST_HAS_RAW_AMSDU 1\n' if 'nicRxAwdlRawAmsduSet(' in source else '')+('#define AWDL_TEST_HAS_GEOM 1\n' if geom else '')+structure(wire,'CMD_MONITOR_SET_INFO')+
                                       structure(source,'AWDL_RF_SNAPSHOT'))
        (folder/'rf-extracted.h').write_text(''.join(function(name) for name in names))
        subprocess.run(['cc','-std=gnu11','-O1','-g','-Wall','-Wextra','-Werror',
                        '-Wno-unused-parameter','-Wno-unused-function','-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all','-I'+str(folder),'-I'+str(tree/'include/nic'),
                        str(Path(__file__).with_name('test_awdl_rf.c')),
                        '-o',str(folder/'test')],check=True)
        out=subprocess.run([str(folder/'test')],check=True,capture_output=True,text=True).stdout
    return out

out=run(args.tree.resolve())
sys.stdout.write(''.join(l+'\n' for l in out.splitlines() if not l.startswith('TRANSCRIPT')))
if args.base:
    old=run(args.base.resolve())
    new_t=[l for l in out.splitlines() if l.startswith('TRANSCRIPT')]
    old_t=[l for l in old.splitlines() if l.startswith('TRANSCRIPT')]
    assert new_t and new_t==old_t,(new_t,old_t)
    print('PASS: validated 36/80 transcript identical to %s (%d lines: snapshot, start/stop commands, query replies)'%(args.base.name,len(new_t)))
