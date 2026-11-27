"""Offline checks: actual shell branches with mocked radio/services and temporary files."""
import importlib.util
import io
from pathlib import Path
import shlex
import struct
import subprocess
import tarfile
import tempfile
import time
import unittest

TOOLS = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('controller', TOOLS/'run-awdl-single-visit.py')
controller = importlib.util.module_from_spec(spec)
spec.loader.exec_module(controller)
SCRIPT = (TOOLS/'awdl-single-visit.sh').read_text()


def helper(name, next_name):
    return name+'() {'+SCRIPT.split(name+'() {', 1)[1].split('\n'+next_name+'() {', 1)[0]


class ControllerTests(unittest.TestCase):
    def test_diagnostic_severity_uses_log_level_not_info_counters(self):
        function=helper('filter_diagnostics','interfaces_idle')
        for text,passed in [
            ('wlanLinkQualityMonitor:(SW4 INFO) Rx(total:47237, error:1), ACK fail:2137',True),
            ('example:(HAL DEBUG) old ERROR counter 1',True),
            ('example:(HAL ERROR) failure',False),
            ('example:(RX WARN) unexpected frame',False),
            ('example:(SW4 INFO) firmware assert',False)]:
            with tempfile.TemporaryDirectory() as folder:
                (Path(folder)/'visit').mkdir()
                line='[ 6705.0] [ T3126] [wlan][3126]'+text
                mock=f'p={shlex.quote(folder)}\nstarted=0\nstock_wake_diagnostic=0\ndmesg() {{ printf "%s\\n" {shlex.quote(line)}; }}\n'
                run=subprocess.run(['sh','-c',mock+function+'\ndiagnostics'],capture_output=True,text=True)
                self.assertEqual(run.returncode==0,passed,(line,run.stdout,run.stderr))

    def test_return_observation_changes_only_stage_not_visit_or_stop_policy(self):
        baseline=controller.files(baseline_diagnostic=True)
        observed=controller.files(return_observation=True)
        self.assertEqual(observed['awdl-single-visit.sh'],baseline['awdl-single-visit.sh'].replace(
            b'p=/opt/awdl-offchannel-0016-v1r4\n',b'p=/opt/awdl-offchannel-0016-return-observation\n'))
        self.assertEqual(observed[controller.MODULE],baseline[controller.MODULE])
        repeated=controller.files(return_observation=True,observation_run=2)
        self.assertEqual(repeated['awdl-single-visit.sh'],observed['awdl-single-visit.sh'].replace(
            b'p=/opt/awdl-offchannel-0016-return-observation\n',
            b'p=/opt/awdl-offchannel-0016-return-observation-2\n'))
        run=subprocess.run(['python3',str(TOOLS/'run-awdl-single-visit.py'),
                            '--phase','stage','--observation-run','2','--approved'],capture_output=True)
        self.assertEqual(run.returncode,2)
        for phase in ['boot','verify']:
            run=subprocess.run(['python3',str(TOOLS/'run-awdl-single-visit.py'),
                                '--phase',phase,'--return-observation','--approved'],capture_output=True)
            self.assertEqual(run.returncode,2)

    def test_reviewed_timer_policy_is_bounded_and_wrap_aware(self):
        function=helper('filter_diagnostics','interfaces_idle')
        for mode, next_time, current_time, suffix, passed in [
            (0,100,108,'',False),(1,100,108,'',False),(2,100,108,'',True),
            (2,100,101,'',True),(2,100,116,'',True),(2,100,117,'',False),
            (2,100,100,'',False),(2,108,100,'',False),
            (2,4294967295,3,'',True),(2,4294967296,4,'',False),
            (2,100,4294967296,'',False),(2,100,108,' firmware assert',False)]:
            text=f'[ 2139.986276] [ T3126] [wlan][3126]cnmTimerStartTimerList:(CNM WARN) Invalid NextExpiredSysTime: {next_time}, currentSysTime: {current_time}{suffix}'
            with tempfile.TemporaryDirectory() as folder:
                (Path(folder)/'visit').mkdir()
                mock=f'p={shlex.quote(folder)}\nstarted=0\nstock_wake_diagnostic={mode}\ndmesg() {{ printf "%s\\n" {shlex.quote(text)}; }}\n'
                run=subprocess.run(['sh','-c',mock+function+'\ndiagnostics'],capture_output=True,text=True)
                self.assertEqual(run.returncode==0,passed,(mode,text,run.stdout,run.stderr))
                self.assertEqual(bool((Path(folder)/'visit/known-timer-lateness.txt').read_text()),passed)
        self.assertIn(b'p=/opt/awdl-offchannel-0016-v1r4\n',controller.files(baseline_diagnostic=True)['awdl-single-visit.sh'])
        for phase in ['boot','verify']:
            run=subprocess.run(['python3',str(TOOLS/'run-awdl-single-visit.py'),
                                '--phase',phase,'--baseline-diagnostic','--approved'],capture_output=True)
            self.assertEqual(run.returncode,2)

    def test_exact_stock_wake_policy_and_all_other_diagnostics(self):
        function=helper('filter_diagnostics','interfaces_idle')
        prefix='[  599.723146] [ T3129] [wlan][3129]'
        message='soc7_0ForceEnableHostCsrIrq:(HAL ERROR) Polling conn_infra ID failed. (0xdeadfeed)'
        known=prefix+message
        cases=[(0,known,False),(1,known,True),
               (1,known.replace('deadfeed','dead0001'),False),
               (1,known.replace('soc7_0Force','otherForce'),False),
               (1,known+' firmware assert',False),
               (1,known+'\n[ 600.0] [ T1] firmware reset',False),
               (1,known+'\n[ 600.0] [ T1] BUG: bad state',False),
               (1,known+'\n[ 600.0] [ T1] Kernel panic',False),
               (1,known+'\n[ 600.0] [ T1] [wlan][1]other:(HAL ERROR) failed',False),
               (1,known+'\n[ 600.0] [ T1] [wlan][1]timer:(CNM WARN) invalid',False),
               (1,'[ 600.0] [ T1] debug: ordinary log',True)]
        for allow, text, passed in cases:
            with tempfile.TemporaryDirectory() as folder:
                (Path(folder)/'visit').mkdir()
                mock=f'p={shlex.quote(folder)}\nstarted=0\nstock_wake_diagnostic={allow}\ndmesg() {{ printf "%s\\n" {shlex.quote(text)}; }}\n'
                run=subprocess.run(['sh','-c',mock+function+'\ndiagnostics'],capture_output=True,text=True)
                self.assertEqual(run.returncode==0,passed,(allow,text,run.stdout,run.stderr))
                self.assertEqual((Path(folder)/'visit/dmesg-after.txt').read_text(),text+'\n')
                recorded=(Path(folder)/'visit/known-stock-wake.txt').read_text()
                self.assertEqual(bool(recorded),bool(allow and known in text.splitlines()))

    def test_diagnostic_stage_is_explicit_and_cannot_boot(self):
        data=controller.files(stock_wake=True)['awdl-single-visit.sh']
        self.assertIn(b'p=/opt/awdl-offchannel-0016-v1r3\n',data)
        self.assertIn(b'stock_wake_diagnostic=1\n',data)
        self.assertIn(b'stock_wake_diagnostic=0\n',controller.files()['awdl-single-visit.sh'])
        for phase in ['boot','verify']:
            run=subprocess.run(['python3',str(TOOLS/'run-awdl-single-visit.py'),
                                '--phase',phase,'--stock-wake-diagnostic','--approved'],capture_output=True)
            self.assertEqual(run.returncode,2)

    def test_native_reader_scan_refuses_users_and_errors(self):
        function=helper('no_reader','diagnostics').replace('/dev/fw_log_ics','/dev/null')
        for status, output, idle in [(1,'',True),(0,'1234',False),(1,'permission denied',False),
                                     (2,'',False),(127,'',False)]:
            mock=f'fuser() {{ printf %s {shlex.quote(output)}; return {status}; }}\n'
            run=subprocess.run(['sh','-c',mock+function+'\nno_reader'],capture_output=True)
            self.assertEqual(run.returncode==0,idle)

    def test_fatal_matcher_rejects_real_bug_not_debug_labels(self):
        import re
        pattern=re.search(r"grep -Eiq '([^']+)'",SCRIPT).group(1)
        for text, fatal in [('mtk-pmic-debug: supply missing',False),
                            ('binder_debug: callbacks suppressed',False),
                            ('BUG: unable to handle fault',True),
                            ('[wlan] BUG: bad state',True),
                            ('firmware fatal assert',True),('Kernel panic',True)]:
            run=subprocess.run(['grep','-Eiq',pattern],input=text,text=True)
            self.assertEqual(run.returncode==0,fatal,text)

    def test_only_disconnected_unaddressed_p2p_clients_allowed(self):
        function=helper('interfaces_idle','baseline')
        for case in ['idle','connected','address','AP','unknown']:
            name='other' if case=='unknown' else 'p2p0'
            mock=f'''
iw() {{
 case "$*" in
 dev) printf 'Interface wlan0\\nInterface {name}\\n';;
 *info) echo 'type {"AP" if case=="AP" else "P2P-client"}';;
 *link) echo '{"Connected to aa:bb:cc:dd:ee:ff" if case=="connected" else "Not connected."}';;
 *) return 1;;
 esac
}}
ip() {{ {'echo address' if case=='address' else ':'}; }}
'''
            run=subprocess.run(['sh','-c',mock+function+'\ninterfaces_idle'],capture_output=True)
            self.assertEqual(run.returncode==0,case=='idle')

    def test_no_implicit_device_action(self):
        # Even with an invalid USB interface these paths must never invoke SSH.
        for args in [[], ['--phase', 'visit'],
                     ['--phase','boot','--retry-stage','--approved'],
                     ['--phase','verify','--retry-stage','--approved']]:
            run = subprocess.run(['python3', str(TOOLS/'run-awdl-single-visit.py'), *args],
                                 capture_output=True)
            self.assertEqual(run.returncode, 2)
        run = subprocess.run(['sh', str(TOOLS/'awdl-single-visit.sh'), 'arm'], capture_output=True)
        self.assertEqual(run.returncode, 2)

    def test_archive_and_natural_event_gate(self):
        retry=controller.files(retry=True)
        self.assertIn(b'p=/opt/awdl-offchannel-0016-v1r2\n',retry['awdl-single-visit.sh'])
        self.assertNotIn(b'p=/opt/awdl-offchannel-0016\n',retry['awdl-single-visit.sh'])
        content = {'plain': b'data', 'tool.sh': b'exit 0\n'}
        with tarfile.open(fileobj=io.BytesIO(controller.archive(content))) as archive:
            self.assertEqual(archive.getnames(), list(content))
            self.assertEqual(archive.extractfile('plain').read(), b'data')
            self.assertEqual(archive.getmember('tool.sh').mode, 0o755)
        events = [dict(event=kind, channel=44, dwell_ms=20, boottime_ns=i+10)
                  for i, kind in enumerate(['arrived', 'returned'])]
        self.assertTrue(controller.valid_events(events,9))
        self.assertFalse(controller.valid_events(events,11))
        late = [events[0],dict(events[1],boottime_ns=5_000_000_010)]
        self.assertFalse(controller.valid_events(late,9))
        for invalid in [[], events[:1], events+events, list(reversed(events)),
                        [events[0], dict(events[1], event='cancelled')],
                        [events[0], dict(events[1], dwell_ms=5000)],
                        [events[0], dict(events[1], boottime_ns=10)]]:
            self.assertFalse(controller.valid_events(invalid,9))

    def test_status_framing_and_inactive_gate(self):
        query = helper('query', 'inactive')
        inactive = helper('inactive', 'link36')
        def reply(attribute=2, version=2, active=0, visit=0, permission=0):
            body = bytearray(24)
            body[0], body[1], body[12], body[14] = version, active, visit, permission
            return struct.pack('<HH', 28, attribute)+body
        for invalid in [None, 'active', 'visit', 'permission', 'truncated', 'wrong-attribute', 'ack-failed']:
            status = reply(active=invalid == 'active', visit=invalid == 'visit',
                           permission=invalid == 'permission', attribute=3 if invalid == 'wrong-attribute' else 2)
            if invalid == 'truncated': status = status[:-1]
            hold = reply(attribute=3, version=1)
            def dump(data):
                return '\n'.join(' '.join(f'{x:02x}' for x in data[i:i+16])+' ' for i in range(0,len(data),16))
            ack = 'ack: -16 (busy)' if invalid == 'ack-failed' else 'ack: 0 (ok)'
            mock = f'''vq() {{
case "$1" in 03) printf '%s\\n' {shlex.quote(dump(status))};; *) printf '%s\\n' {shlex.quote(dump(hold))};; esac
printf '%s\\n' {shlex.quote(ack)}
}}
'''
            result = subprocess.run(['sh', '-c', mock+query+'\n'+inactive+'\ninactive'], capture_output=True)
            self.assertEqual(result.returncode == 0, invalid is None, (invalid, result.stdout))

    def visit(self, failure=None, terminate=False, monitor=False):
        body = SCRIPT.split('\n visit)\n', 1)[1].split('\n  ;;', 1)[0]
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            config = root/'radio.toml'
            config.write_text('unchanged\n')
            capture = root/'awdl-visit-capture'
            capture.write_text('#!/bin/sh\necho "READY boottime_ns=1" >&2\ntrap "exit 0" TERM INT\nwhile :; do sleep 0.1; done\n')
            capture.chmod(0o755)
            trace = root/'trace'
            mock = f'''
set -eu
p={shlex.quote(folder)}
newnote=test-note
monitor_control={1 if monitor else 0}
trace={shlex.quote(str(trace))}
note() {{ echo test-note; }}
baseline() {{ echo baseline >> "$trace"; }}
sha256sum() {{ return 0; }}
systemctl() {{ echo "systemctl $*" >> "$trace"; return 0; }}
dmesg() {{ echo '[ 1.0] old message'; }}
app_closed() {{ return 0; }}
no_reader() {{ {'sleep 0.2;' if terminate else ''} return 0; }}
inactive() {{ echo inactive >> "$trace"; {'return 1' if failure == 'owned' else 'return 0'}; }}
link36() {{ echo link >> "$trace"; return 0; }}
gateway() {{ echo gateway >> "$trace"; return 0; }}
diagnostics() {{ echo diagnostics >> "$trace"; return 0; }}
vq() {{
 echo "vq $1" >> "$trace"
 if test "$1" = 042c001400; then {'return 16' if failure == 'refused' else ':'}; fi
 if test "$1" = 042c000000; then {'return 12' if failure == 'cancel' else ':'}; fi
 if test "$1" = 0200000100; then {'return 12' if failure == 'stop' else ':'}; fi
 return 0
}}
query() {{ hex={'1c000200020103020224000000000000000000000000000000000000' if monitor else '1c000200020103020224000000000000000001000000000000000000'}; }}
'''
            # An owned state is injected only after SESSION, not at preflight.
            if failure == 'owned':
                mock = mock.replace('inactive() { echo inactive >> "$trace"; return 1;',
                    'inactive() { echo inactive >> "$trace"; test "$session" != 1;')
            command=['sh', '-c', mock+body.replace('/etc/owly/radio.toml', str(config))]
            if terminate:
                process=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
                until=time.monotonic()+3
                while time.monotonic()<until:
                    if trace.exists() and 'systemctl stop' in trace.read_text(): break
                    time.sleep(0.005)
                process.terminate()
                stdout,stderr=process.communicate(timeout=10)
                run=subprocess.CompletedProcess(command,process.returncode,stdout,stderr)
            else:
                run = subprocess.run(command,capture_output=True, text=True, timeout=10)
            return run, trace.read_text()

    def test_termination_during_preflight_restores_services(self):
        run,trace=self.visit(terminate=True)
        self.assertEqual(run.returncode,143,run.stdout+run.stderr)
        self.assertIn('systemctl start owlyd.service mediashare-airdropd.service',trace)
        self.assertNotIn('vq 042c001400',trace)
        self.assertIn('VISIT_EXIT=143',run.stdout)

    def test_one_visit_and_cleanup_success(self):
        result, trace = self.visit()
        self.assertEqual(result.returncode, 0, result.stdout+result.stderr)
        commands = [x for x in trace.splitlines() if x.startswith('vq ')]
        self.assertEqual(commands, ['vq 0201030201', 'vq 042c001400', 'vq 042c000000', 'vq 0200000100'])
        self.assertIn('systemctl start owlyd.service mediashare-airdropd.service', trace)

    def test_monitor_control_never_sends_op4_or_enables_visit_permission(self):
        result,trace=self.visit(monitor=True)
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        self.assertEqual([line for line in trace.splitlines() if line.startswith('vq ')],
                         ['vq 0201030200','vq 0200000100'])
        self.assertIn('MONITOR_CONTROL_COMPLETE',result.stdout)
        data=controller.files(monitor_control=True)['awdl-single-visit.sh']
        self.assertIn(b'p=/opt/awdl-offchannel-0016-monitor-control\n',data)
        self.assertIn(b'monitor_control=1\n',data)
        repeated=controller.files(monitor_control=True,observation_run=2)['awdl-single-visit.sh']
        self.assertEqual(repeated,data.replace(
            b'p=/opt/awdl-offchannel-0016-monitor-control\n',
            b'p=/opt/awdl-offchannel-0016-monitor-control-2\n'))
        for number in [3,4]:
            later=controller.files(monitor_control=True,observation_run=number)['awdl-single-visit.sh']
            self.assertEqual(later,data.replace(
                b'p=/opt/awdl-offchannel-0016-monitor-control\n',
                f'p=/opt/awdl-offchannel-0016-monitor-control-{number}\n'.encode()))
        for phase in ['boot','verify']:
            run=subprocess.run(['python3',str(TOOLS/'run-awdl-single-visit.py'),
                                '--phase',phase,'--monitor-control','--approved'],capture_output=True)
            self.assertEqual(run.returncode,2)

    def test_refusal_cancel_stop_and_owned_failure(self):
        for failure in ['refused', 'cancel', 'stop', 'owned']:
            result, trace = self.visit(failure)
            self.assertNotEqual(result.returncode, 0, (failure, result.stdout, trace))
            self.assertEqual(trace.count('vq 042c001400\n'), 1)
            self.assertIn('vq 042c000000\n', trace)
            self.assertIn('vq 0200000100\n', trace)
            if failure == 'owned':
                self.assertNotIn('systemctl start', trace)
                self.assertIn('RECOVERY_REQUIRED', result.stdout)

    def test_guarded_arm_failure_and_verify_restore_working_disk(self):
        arm = SCRIPT.split('\n arm)\n',1)[1].split('\n  ;;',1)[0]
        verify = SCRIPT.split('\n verify)\n',1)[1].split('\n  ;;',1)[0]
        for reboot_fails in [False, True]:
            with tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                stage = root/'stage'; stage.mkdir()
                system = root/'system'; system.mkdir()
                wants = system/'sysinit.target.wants'; wants.mkdir()
                local = root/'sbin'; local.mkdir()
                config = root/'radio.toml'; config.write_text('config')
                (root/'keep').touch()
                for name, value in [('working.ko','W'), ('working.ko.before-airdrop-test','PREVIOUS'),
                                    ('owlyd','owly'), ('mediashare-airdropd','addon')]:
                    (root/name).write_text(value)
                unit = 'airdrop-boot-test-rollback.service'
                (system/unit).write_text('OLD UNIT')
                (local/'airdrop-boot-test-rollback.sh').write_text('OLD SCRIPT')
                for name in [controller.MODULE,'boot-test-rollback.sh',unit]:
                    (stage/name).write_text('C')
                def paths(text):
                    return (text.replace('/etc/systemd/system',str(system))
                            .replace('/usr/local/sbin',str(local))
                            .replace('/usr/bin/owlyd',str(root/'owlyd'))
                            .replace('/usr/bin/mediashare-airdropd',str(root/'mediashare-airdropd'))
                            .replace('/run/airdrop-test-keep',str(root/'keep'))
                            .replace('/etc/owly/radio.toml',str(config)))
                mock = f'''
set -eu
p={stage}
m={root}/working.ko
unit={unit}
hook={wants}/{unit}
working=W
candidate=C
oldnote=OLD
newnote=NEW
note() {{ echo OLD; }}
baseline() {{ return 0; }}
guard_off() {{ test ! -e "$hook"; }}
hash() {{ test "$(cat "$1")" = "$2"; }}
sha256sum() {{ return 0; }}
sync() {{ return 0; }}
systemctl() {{
 case "$1" in
 enable) ln -s "{system}/{unit}" "$hook";;
 stop) cp "$p/backup/working.ko" "$m"; rm -f "$hook";;
 *) return 0;;
 esac
}}
reboot() {{ return {1 if reboot_fails else 0}; }}
'''+paths(helper('restore_guard_files','app_closed'))+'\n'
                result = subprocess.run(['sh','-c',mock+paths(arm)],capture_output=True,text=True)
                if reboot_fails:
                    self.assertNotEqual(result.returncode,0)
                else:
                    self.assertEqual(result.returncode,0,result.stderr)
                    self.assertEqual((root/'working.ko').read_text(),'C')
                    self.assertEqual((stage/'backup/working.ko').read_text(),'W')
                    self.assertTrue((wants/unit).is_symlink())
                    result = subprocess.run(['sh','-c',mock+'\nnote() { echo NEW; }\n'+paths(verify)],
                                            capture_output=True,text=True)
                    self.assertEqual(result.returncode,0,result.stderr)
                self.assertEqual((root/'working.ko').read_text(),'W')
                self.assertEqual((root/'working.ko.before-airdrop-test').read_text(),'PREVIOUS')
                self.assertEqual((system/unit).read_text(),'OLD UNIT')
                self.assertEqual((local/'airdrop-boot-test-rollback.sh').read_text(),'OLD SCRIPT')
                self.assertFalse((wants/unit).exists())
                self.assertEqual((root/'keep').exists(),reboot_fails)


if __name__ == '__main__':
    unittest.main()
