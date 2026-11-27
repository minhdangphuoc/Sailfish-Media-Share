"""Run the actual generated RF shell branches against local service/radio mocks."""
import importlib.util
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile
import time
import unittest

TOOLS=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('rf_monitor',TOOLS/'run-awdl-rf-monitor.py')
rf=importlib.util.module_from_spec(spec);spec.loader.exec_module(rf)
SCRIPT=rf.script()


def function(name,next_name):
    return name+'() {'+SCRIPT.split(name+'() {',1)[1].split('\n'+next_name+'() {',1)[0]


class RFMonitorTests(unittest.TestCase):
    def test_0018_mode_has_own_stage_loaded_guard_and_same_radio_commands(self):
        previous = rf.STAGE, rf.BUNDLE, rf.NOTE, rf.ACTIVE_HEALTH
        try:
            rf.select_rx_diagnostic()
            candidate = rf.script()
            self.assertIn('p=/opt/awdl-rx-diagnostic-0018-monitor\n',candidate)
            self.assertIn('newnote=040000001400000003000000474e5500bae9b11cac07f6097b3c090155b50cfa43e5a76e',candidate)
            self.assertIn('send 0601030200',candidate)
            self.assertIn('send 0600000000',candidate)
            self.assertNotIn('042c',candidate)
            self.assertEqual(candidate,SCRIPT.replace(previous[0],rf.STAGE).replace(previous[2],rf.NOTE))
            rf.files()  # Collector bytes must match the approved immutable hash.
        finally:
            rf.STAGE, rf.BUNDLE, rf.NOTE, rf.ACTIVE_HEALTH = previous
        for args in [['--rx-diagnostic-0018'],['--rx-diagnostic-0018','--phase','run'],
                     ['--rx-diagnostic-0018','--phase','boot','--approved']]:
            run=subprocess.run(['python3',str(TOOLS/'run-awdl-rf-monitor.py'),*args],capture_output=True)
            self.assertEqual(run.returncode,2)

    def test_d1_repeat_changes_only_folder_and_keeps_one_shot_policy(self):
        previous = rf.STAGE, rf.BUNDLE, rf.NOTE, rf.ACTIVE_HEALTH
        try:
            rf.select_rx_diagnostic()
            original=rf.script()
            rf.select_rx_diagnostic(repeat=True)
            self.assertEqual(rf.script(),original.replace('/opt/awdl-rx-diagnostic-0018-monitor',
                '/opt/awdl-rx-diagnostic-0018-monitor-repeat1'))
            rf.files()
        finally:
            rf.STAGE, rf.BUNDLE, rf.NOTE, rf.ACTIVE_HEALTH = previous
        for args in [['--repeat-d1','--check'],['--rx-diagnostic-0018','--repeat-d1','--phase','run']]:
            run=subprocess.run(['python3',str(TOOLS/'run-awdl-rf-monitor.py'),*args],capture_output=True)
            self.assertEqual(run.returncode,2)

    def test_no_implicit_device_or_boot_phase(self):
        for args in [[],['--phase','run'],['--phase','boot','--approved'],
                     ['--phase','verify','--approved'],['--phase','run','--approved','--usb','wlan0']]:
            run=subprocess.run(['python3',str(TOOLS/'run-awdl-rf-monitor.py'),*args],capture_output=True)
            self.assertEqual(run.returncode,2)
        self.assertNotIn('\n arm)\n',SCRIPT)
        self.assertNotIn('\n verify)\n',SCRIPT)
        self.assertNotIn('reboot\n',SCRIPT)
        body=SCRIPT.split('\n visit)\n',1)[1]
        for forbidden in ['020103','020000','042c','06013c','insmod','rmmod']:
            self.assertNotIn(forbidden,body)
        self.assertEqual(body.count('send 0601030200'),1)
        self.assertEqual(body.count('send 0600000000'),1)
        self.assertIn('stock_wake_diagnostic=2\n',SCRIPT)

    def test_status_query_and_exact_negotiated_geometry(self):
        helpers=function('query','legacy_inactive')+'\n'+function('rf_inactive','inactive')+'\n'+function('rf_geometry','rf_active')+'\n'+function('rf_active','send')
        for variant in ['good','inactive','pending','invalid','saved','current','width','format','length','attribute','ack']:
            data=bytearray(40);data[0]=1;data[1]=1;data[3]=2;data[5]=1
            data[8:24]=bytes.fromhex(rf.GEOMETRY);data[24:40]=bytes.fromhex(rf.GEOMETRY)
            if variant=='inactive': data[1]=0
            if variant=='pending': data[6]=1
            if variant=='invalid': data[5]=0
            if variant=='saved': data[13]=58
            if variant=='current': data[29]=58
            if variant=='width': data[28]=0
            if variant=='format': data[3]=1
            wire=struct.pack('<HH',44,3 if variant=='attribute' else 4)+data
            if variant=='length':wire=wire[:-1]
            dump='\n'.join(' '.join(f'{v:02x}' for v in wire[i:i+16])+' ' for i in range(0,len(wire),16))
            ack='ack: -16 (busy)' if variant=='ack' else 'ack: 0 (ok)'
            mock=f'vq() {{ printf "%s\\n" {shlex.quote(dump)} {shlex.quote(ack)}; }}\n'
            run=subprocess.run(['sh','-c',mock+helpers+'\nrf_active'],capture_output=True,text=True)
            self.assertEqual(run.returncode==0,variant=='good',(variant,run.stdout,run.stderr))

    def test_default_accepts_any_driver_geometry_if_unchanged_and_exact_option_pins_one(self):
        def helpers_for(script):
            def part(name,next_name):
                return name+'() {'+script.split(name+'() {',1)[1].split('\n'+next_name+'() {',1)[0]
            return part('query','legacy_inactive')+'\n'+part('rf_inactive','inactive')+'\n'+part('rf_geometry','rf_active')+'\n'+part('rf_active','send')
        previous=rf.EXPECT_GEOMETRY
        try:
            rf.EXPECT_GEOMETRY=rf.GEOMETRY
            exact=helpers_for(rf.script())
        finally:
            rf.EXPECT_GEOMETRY=previous
        default=helpers_for(SCRIPT)
        self.assertNotIn(rf.GEOMETRY,default)
        other='00022401019b00000000010000000000'.replace('0224','0295')	# 149, SCA, 80 MHz, centre 155 (untested)
        for helpers,geometry,saved,want in [(default,rf.GEOMETRY,rf.GEOMETRY,True),
                (default,other,other,True),(default,other,rf.GEOMETRY,False),
                (exact,rf.GEOMETRY,rf.GEOMETRY,True),(exact,other,other,False)]:
            data=bytearray(40);data[0]=1;data[1]=1;data[3]=2;data[5]=1
            data[8:24]=bytes.fromhex(saved);data[24:40]=bytes.fromhex(geometry)
            wire=struct.pack('<HH',44,4)+data
            dump='\n'.join(' '.join(f'{v:02x}' for v in wire[i:i+16])+' ' for i in range(0,len(wire),16))
            mock=f'vq() {{ printf "%s\\n" {shlex.quote(dump)} "ack: 0 (ok)"; }}\n'
            run=subprocess.run(['sh','-c',mock+helpers+'\nrf_active'],capture_output=True,text=True)
            self.assertEqual(run.returncode==0,want,(geometry,saved,run.stdout,run.stderr))
        run=subprocess.run(['python3',str(TOOLS/'run-awdl-rf-monitor.py'),'--check','--expect-geometry','xyz'],capture_output=True)
        self.assertEqual(run.returncode,2)

    def test_inactive_does_not_require_valid_context(self):
        helpers=function('query','legacy_inactive')+'\n'+function('rf_inactive','inactive')
        for active,pending in [(0,0),(1,0),(0,1)]:
            data=bytearray(40);data[0]=1;data[1]=active;data[6]=pending
            wire=struct.pack('<HH',44,4)+data
            dump=' '.join(f'{v:02x}' for v in wire)+' '
            mock=f'vq() {{ printf "%s\\n" {shlex.quote(dump)} "ack: 0 (ok)"; }}\n'
            run=subprocess.run(['sh','-c',mock+helpers+'\nrf_inactive'],capture_output=True)
            self.assertEqual(run.returncode==0,not(active or pending))

    def test_send_rejects_ack_failure(self):
        body=SCRIPT.split('send() {',1)[1].split('\ncase ',1)[0]
        helper='send() {'+body
        for status,ack in [(0,'ack: 0 (ok)'),(0,'ack: -16 (busy)'),(1,'ack: 0 (ok)')]:
            mock=f'vq() {{ echo {shlex.quote(ack)}; return {status}; }}\n'
            run=subprocess.run(['sh','-c',mock+helper+'\nsend 0601030200'],capture_output=True)
            self.assertEqual(run.returncode==0,status==0 and ack=='ack: 0 (ok)')
            self.assertIn(ack.encode(),run.stdout)
            self.assertIn(b'RF_COMMAND=0601030200',run.stdout)

    def trial(self,failure=None,terminate=False,health=False):
        selected=SCRIPT
        active_helper=''
        if health:
            previous=rf.STAGE,rf.BUNDLE,rf.NOTE,rf.ACTIVE_HEALTH
            try:
                rf.select_rx_diagnostic(active_health=True)
                selected=rf.script()
                active_helper='active_gateway() {'+selected.split('active_gateway() {',1)[1].split('case "${1:-}" in',1)[0]
            finally:
                rf.STAGE,rf.BUNDLE,rf.NOTE,rf.ACTIVE_HEALTH=previous
        body=selected.split('\n visit)\n',1)[1].split('\n  ;;',1)[0]
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);config=root/'radio.toml';config.write_text('unchanged\n')
            capture=root/'awdl-visit-capture'
            capture.write_text('#!/bin/sh\necho "READY boottime_ns=1" >&2\ntrap "exit 0" TERM INT\nwhile :; do sleep 0.05; done\n')
            capture.chmod(0o755);trace=root/'trace'
            mock=f'''
set -eu
p={shlex.quote(folder)}
newnote=test-note
trace={shlex.quote(str(trace))}
rf_checks=0
note() {{ echo test-note; }}
baseline() {{ echo baseline >> "$trace"; }}
sha256sum() {{ return 0; }}
systemctl() {{ echo "systemctl $*" >> "$trace"; return 0; }}
dmesg() {{ echo '[ 1.0] old message'; }}
app_closed() {{ {'test "$session" != 1' if failure=='app' else 'return 0'}; }}
no_reader() {{ {'sleep 0.4;' if terminate is True else ''} rc=1; return 0; }}
inactive() {{ echo inactive >> "$trace"; {'test "$session" != 1' if failure=='owned' else 'return 0'}; }}
rf_inactive() {{ echo rf_inactive >> "$trace"; {'return 1' if failure=='owned' else 'return 0'}; }}
rf_geometry() {{ {'return 1' if failure=='geometry' else 'return 0'}; }}
rf_active() {{ rf_checks=$((rf_checks+1)); echo rf_active >> "$trace"; {'sleep 0.4;' if terminate=='active' else ''} {'return 1' if failure=='active' else 'test "$rf_checks" -lt 3' if failure=='health-expired' else 'return 0'}; }}
link36() {{ echo link >> "$trace"; return 0; }}
gateway() {{ echo gateway >> "$trace"; {'test "$session" != 1' if failure=='ping' else 'return 0'}; }}
diagnostics() {{ echo diagnostics >> "$trace"; {'test "$session" != 1' if failure=='diagnostic' else 'return 0'}; }}
send() {{
 echo "send $1" >> "$trace"
 if test "$1" = 0601030200; then {'return 16' if failure=='start' else ':'}; fi
 if test "$1" = 0600000000; then {'return 12' if failure=='stop' else ':'}; fi
 return 0
}}
ping() {{
 echo "active_ping $*" >> "$trace"
 echo '{"0 packets transmitted, 0 packets received" if failure=='health-loss' else "1 packets transmitted, 1 packets received"}'
 return {1 if failure=='health-loss' else 0}
}}
'''
            command=['sh','-c',mock+active_helper+body.replace('/etc/owly/radio.toml',str(config))]
            if terminate:
                process=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
                deadline=time.monotonic()+3
                while time.monotonic()<deadline:
                    if trace.exists() and ('send 0601030200' if terminate=='active' else 'systemctl stop') in trace.read_text():break
                    time.sleep(0.005)
                process.terminate();out,err=process.communicate(timeout=10)
                run=subprocess.CompletedProcess(command,process.returncode,out,err)
            else:run=subprocess.run(command,capture_output=True,text=True,timeout=10)
            return run,trace.read_text()

    def test_one_start_stop_and_service_recovery_order(self):
        run,trace=self.trial()
        self.assertEqual(run.returncode,0,run.stdout+run.stderr)
        self.assertEqual([s for s in trace.splitlines() if s.startswith('send ')],
                         ['send 0601030200','send 0600000000'])
        stop=trace.index('send 0600000000');resume=trace.index('systemctl start')
        self.assertLess(stop,resume)
        self.assertIn('gateway',trace[stop:resume])
        self.assertIn('gateway',trace[resume:])
        self.assertIn('RF_MONITOR_EXIT=0 CLEANUP=0 SAFE=1',run.stdout)

    def test_start_failure_still_owns_cleanup(self):
        run,trace=self.trial('start')
        self.assertNotEqual(run.returncode,0)
        self.assertIn('send 0600000000',trace)
        self.assertIn('systemctl start',trace)

    def test_preflight_geometry_failure_never_enables(self):
        run,trace=self.trial('geometry')
        self.assertNotEqual(run.returncode,0)
        self.assertNotIn('send ',trace)
        self.assertIn('systemctl start',trace)

    def test_failed_stop_or_owned_state_is_not_success(self):
        for failure in ['stop','owned']:
            run,trace=self.trial(failure)
            self.assertNotEqual(run.returncode,0,(failure,run.stdout))
            if failure=='owned':
                self.assertNotIn('systemctl start',trace)
                self.assertIn('SAFE=0',run.stdout)

    def test_runtime_gates_stop_and_restore(self):
        for failure in ['active','app','diagnostic','ping']:
            run,trace=self.trial(failure)
            self.assertNotEqual(run.returncode,0,(failure,run.stdout))
            self.assertIn('send 0600000000',trace)
            self.assertIn('systemctl start',trace)

    def test_active_health_sends_one_echo_between_active_queries_and_stop(self):
        run,trace=self.trial(health=True)
        self.assertEqual(run.returncode,0,run.stdout+run.stderr)
        self.assertEqual(trace.count('active_ping '),1)
        self.assertIn('active_ping -I wlan0 -c 1 -W 1 -w 1 192.168.31.1',trace)
        start=trace.index('send 0601030200');ping=trace.index('active_ping ');stop=trace.index('send 0600000000')
        self.assertLess(start,ping);self.assertLess(ping,stop)
        self.assertIn('rf_active',trace[ping:stop])
        self.assertIn('ACTIVE_HEALTH_COMPLETE',run.stdout)

    def test_active_health_loss_or_expiry_fails_and_cleans_up(self):
        for failure in ['health-loss','health-expired','diagnostic']:
            run,trace=self.trial(failure,health=True)
            self.assertNotEqual(run.returncode,0,(failure,run.stdout))
            self.assertIn('send 0600000000',trace)
            self.assertIn('systemctl start',trace)

    def test_active_health_is_explicit_and_unchanged_warning_gate(self):
        previous=rf.STAGE,rf.BUNDLE,rf.NOTE,rf.ACTIVE_HEALTH
        try:
            rf.select_rx_diagnostic(active_health=True)
            script=rf.script()
            self.assertIn('/opt/awdl-rx-diagnostic-0018-monitor-active-health1',script)
            self.assertEqual(script.count('send 0601030200'),1)
            self.assertIn('app_closed; link36; rf_active; diagnostics',script)
            self.assertNotIn('sleep 0.5',script.split('  send 0601030200\n',1)[1])
            self.assertNotIn('042c',script)
            rf.files()
        finally:
            rf.STAGE,rf.BUNDLE,rf.NOTE,rf.ACTIVE_HEALTH=previous
        for args in [['--active-health','--check'],['--rx-diagnostic-0018','--active-health','--phase','run'],
                     ['--rx-diagnostic-0018','--active-health','--repeat-d1','--check']]:
            run=subprocess.run(['python3',str(TOOLS/'run-awdl-rf-monitor.py'),*args],capture_output=True)
            self.assertEqual(run.returncode,2)

    def test_signal_after_enable_stops_before_service_restore(self):
        run,trace=self.trial(terminate='active')
        self.assertEqual(run.returncode,143,run.stdout+run.stderr)
        self.assertIn('send 0600000000',trace)
        self.assertLess(trace.index('send 0600000000'),trace.index('systemctl start'))

    def test_signal_before_enable_restores_services(self):
        run,trace=self.trial(terminate=True)
        self.assertEqual(run.returncode,143,run.stdout+run.stderr)
        self.assertNotIn('send ',trace)
        self.assertIn('systemctl start',trace)


if __name__=='__main__':unittest.main()
