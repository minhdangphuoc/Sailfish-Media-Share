import importlib.util
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path

TOOLS=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('data_compare',TOOLS/'run-awdl-data-comparison.py')
m=importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
SCRIPT=m.files()['controller.sh'].decode()


class ComparisonTests(unittest.TestCase):
    def test_no_implicit_device_permission(self):
        run=subprocess.run(['python3',str(TOOLS/'run-awdl-data-comparison.py'),'--phase','run'],capture_output=True)
        self.assertEqual(run.returncode,2)

    def test_failed_control_prevents_monitor_phase(self):
        baseline=' window=baseline'+SCRIPT.split(' window=baseline',1)[1].split(' changed=1\n',1)[0]
        for successful in [True,False]:
            with tempfile.TemporaryDirectory() as folder:
                root=Path(folder);(root/'visit').mkdir()
                probe=root/'awdl-data-probe'
                probe.write_text('#!/bin/sh\nexit '+('0' if successful else '1')+'\n');probe.chmod(0o700)
                (root/'clock').write_text('0')
                code=f'''set -eu
p={shlex.quote(folder)}
date() {{ x=$(cat "$p/clock"); x=$((x+100)); echo "$x" > "$p/clock"; echo "$x"; }}
ping() {{ echo '60 packets transmitted, 60 packets received'; }}
'''+baseline+'\necho MONITOR_PHASE_ALLOWED\n'
                run=subprocess.run(['sh','-c',code],capture_output=True,text=True,timeout=3)
                self.assertEqual(run.returncode==0,successful,run.stdout+run.stderr)
                self.assertEqual('MONITOR_PHASE_ALLOWED' in run.stdout,successful)

    def test_scan_fallback_policy_is_exact_and_assertions_still_fail(self):
        function='traffic_diagnostics() {'+SCRIPT.split('traffic_diagnostics() {',1)[1].split('\nno_duplicates() {',1)[0]
        for message,allowed in [
            ('scanSetRequestChannel:(SCN WARN) No channel to scan, set to full scan',True),
            ('scanSetRequestChannel:(SCN WARN) No channel to scan, set to full scan EXTRA',False),
            ('other:(SCN WARN) No channel to scan, set to full scan',False),
            ('other:(HAL ERROR) firmware assert',False),
            ('other:(RX WARN) unexpected failure',False),
        ]:
            with tempfile.TemporaryDirectory() as folder:
                root=Path(folder);(root/'visit').mkdir()
                text='[1.0] [ T1] [wlan][1]'+message
                setup=f'''p={shlex.quote(folder)}
diagnostics() {{ printf '%s\\n' {shlex.quote(text)} > "$p/visit/checked-dmesg.txt"; return 1; }}
'''
                run=subprocess.run(['sh','-c',setup+function+'\ntraffic_diagnostics'],capture_output=True)
                self.assertEqual(run.returncode==0,allowed,message)

    def test_readiness_wait_is_bounded_and_never_accepts_owned_or_wrong_geometry(self):
        def wait_function(script):
            return 'wait_rf_ready() {'+script.split('wait_rf_ready() {',1)[1].split('\ncase "$1" in',1)[0]
        validated='00022401012a00000000010000000000'
        previous=m.EXPECT_GEOMETRY
        try:
            m.EXPECT_GEOMETRY=validated
            exact=wait_function(m.files()['controller.sh'].decode())
        finally:
            m.EXPECT_GEOMETRY=previous
        default=wait_function(SCRIPT)
        self.assertNotIn(validated,default)	# no exact geometry unless asked for
        self.assertIn(validated,exact)
        def state(active=0,valid=0,pending=0,channel=36):
            value=bytearray(44);value[0:5]=bytes.fromhex('2c00040001')
            value[5]=active;value[9]=valid;value[10]=pending
            value[28:44]=bytes.fromhex(validated)
            value[30]=channel
            return value.hex()
        # (states, accepted with the default controller, accepted with --expect-geometry)
        cases=[([state(),state(valid=1)],True,True),([state()],False,False),
               ([state(active=1)],False,False),([state(pending=1)],False,False),
               ([state(valid=1,channel=44)],True,False)]
        for function,column in [(default,1),(exact,2)]:
          for case in cases:
            states,allowed=case[0],case[column]
            with tempfile.TemporaryDirectory() as folder:
                root=Path(folder);(root/'clock').write_text('0')
                branches='\n'.join(f'{i}) hex={value};;' for i,value in enumerate(states,1))
                setup=f'''p={shlex.quote(folder)}
count=0
awk() {{ x=$(cat "$p/clock"); x=$((x+1)); echo "$x" > "$p/clock"; echo "$x"; }}
sleep() {{ :; }}
query() {{ count=$((count+1)); case "$count" in
{branches}
*) hex={states[-1]};;
esac
}}
'''
                run=subprocess.run(['sh','-c',setup+function+'\nwait_rf_ready'],capture_output=True,text=True,timeout=2)
                self.assertEqual(run.returncode==0,allowed,run.stdout+run.stderr)
                self.assertEqual('STATION_READY_BEFORE_START' in run.stdout,allowed)

    def test_timer_rejection_survives_second_diagnostic_filter(self):
        first = 'filter_diagnostics() {' + SCRIPT.split('filter_diagnostics() {', 1)[1].split('\ndiagnostics() {', 1)[0]
        diagnostic = 'diagnostics() {' + SCRIPT.split('\ndiagnostics() {', 1)[1].split('\ninterfaces_idle() {', 1)[0]
        traffic = 'traffic_diagnostics() {' + SCRIPT.split('traffic_diagnostics() {', 1)[1].split('\nno_duplicates() {', 1)[0]
        for next_time, current_time, allowed in [(100, 101, True), (100, 116, True),
                (4294967295, 0, True), (100, 100, False), (100, 117, False),
                (483688, 483708, False), (100, 200, False)]:
            with tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                (root / 'visit').mkdir()
                text = ('[2.0] [ T1] [wlan][1]cnmTimerStartTimerList:(CNM WARN) '
                        f'Invalid NextExpiredSysTime: {next_time}, currentSysTime: {current_time}')
                setup = f'''p={shlex.quote(folder)}
started=1; stock_wake_diagnostic=2
dmesg() {{ printf '%s\\n' {shlex.quote(text)}; }}
'''
                run = subprocess.run(['sh', '-c', '\n'.join([setup, first, diagnostic, traffic, 'traffic_diagnostics'])],
                                     capture_output=True, text=True)
                self.assertEqual(run.returncode == 0, allowed, run.stdout + run.stderr)

    def test_cleanup_chooses_no_drain_for_new_firmware_faults(self):
        function='cleanup() {'+SCRIPT.split(' cleanup() {',1)[1].split('\n trap cleanup EXIT',1)[0]
        for text,expected in [('[2.0] firmware assert','-INT 424242'),('[0.5] firmware assert','-TERM 424242'),('[2.0] normal message','-TERM 424242'),('[2.0] [wlan][1]other:(HAL ERROR) failed','-INT 424242')]:
            with tempfile.TemporaryDirectory() as folder:
                root=Path(folder);(root/'visit').mkdir();(root/'visit/radio.toml').write_text('original');(root/'config').write_text('original')
                setup=f'''p={shlex.quote(folder)}
addon_drop="$p/drop";changed=0;udp=424242;traffic=;scan=;started=1
api() {{ :; }}
systemctl() {{ :; }}
send() {{ :; }}
sleep() {{ :; }}
kill() {{ echo "$*" >> "$p/signal.txt"; }}
wait() {{ :; }}
rf_inactive() {{ :; }}
inactive() {{ :; }}
no_reader() {{ :; }}
identities() {{ :; }}
idle() {{ :; }}
link36() {{ :; }}
gateway() {{ :; }}
dmesg() {{ printf '%s\\n' {shlex.quote(text)}; }}
filter_diagnostics() {{ cat; }}
journalctl() {{ :; }}
'''
                run=subprocess.run(['sh','-c',setup+function.replace('/etc/owly/radio.toml',str(root/'config'))+'\ncleanup'],capture_output=True,text=True)
                self.assertEqual((root/'signal.txt').read_text().strip(),expected,run.stdout+run.stderr)

    def test_cleanup_does_not_restart_services_with_owned_radio(self):
        function='cleanup() {'+SCRIPT.split(' cleanup() {',1)[1].split('\n trap cleanup EXIT',1)[0]
        for safe in [True,False]:
            with tempfile.TemporaryDirectory() as folder:
                root=Path(folder);(root/'visit').mkdir();(root/'visit/radio.toml').write_text('original')
                (root/'config').write_text('original');(root/'drop').touch()
                setup=f'''p={shlex.quote(folder)}
addon_drop="$p/drop"; changed=1; udp=; traffic=; scan=; started=0
api() {{ :; }}
systemctl() {{ echo "service $*"; }}
send() {{ :; }}
sleep() {{ :; }}
rf_inactive() {{ {'true' if safe else 'false'}; }}
inactive() {{ {'true' if safe else 'false'}; }}
no_reader() {{ :; }}
identities() {{ :; }}
idle() {{ :; }}
link36() {{ :; }}
gateway() {{ :; }}
dmesg() {{ :; }}
journalctl() {{ :; }}
'''
                run=subprocess.run(['sh','-c',setup+function.replace('/etc/owly/radio.toml',str(root/'config'))+'\ncleanup'],capture_output=True,text=True)
                self.assertEqual(run.returncode==0,safe,run.stdout+run.stderr)
                self.assertEqual('service start' in run.stdout,safe)
                self.assertFalse((root/'drop').exists())


if __name__=='__main__':
    unittest.main()
