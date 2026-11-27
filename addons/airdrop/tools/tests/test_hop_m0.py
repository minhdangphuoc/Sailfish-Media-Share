"""Offline checks for the M0 controller pair: actual shell branches with mocked radio,
services and ping, plus the PC-side analysis. No phone access."""
import importlib.util
from pathlib import Path
import re
import shlex
import struct
import subprocess
import tempfile
import time
import unittest

TOOLS = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('hopm0', TOOLS/'run-awdl-hop-m0.py')
hop = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hop)
SCRIPT = (TOOLS/'awdl-hop-m0.sh').read_text()
DEFS = SCRIPT.split('\ncase "${1:-}" in', 1)[0]
DEFS = '\n'.join(x for x in DEFS.splitlines() if not x.startswith('test "$#" -ge 2'))
RUN = SCRIPT.split('\n run)\n', 1)[1].split('\n  ;;', 1)[0]
BASELINE_CASE = SCRIPT.split('\n baseline)\n', 1)[1].split('\n  ;;', 1)[0]
NEW_NOTE = '040000001400000003000000474e55006051cbac1220f8cff2c3883ec6787bf8b00f94bd'
MODULE_HASH = '3d9415bef065cfb759fccdd460bd6d56c1219f609b2b1d2a88bd2b40224f92a1'


def status_hex(visits, vstate='00', perm='01', active='01', wd=0, channel='24', rx='02'):
    le = lambda n: struct.pack('<I', n).hex()
    return ('1c00020002' + active + '05' + rx + '02' + channel + '02' + '00' + '00000000'
            + vstate + '2c' + perm + '00' + le(visits) + le(wd))


class RunHarness:
    """Runs the real run) branch; every phone interface is a mock writing to a trace."""

    def __init__(self, folder, scenario='', terminate=False, args=()):
        self.args = list(args)
        self.root = Path(folder)
        self.scenario = scenario
        self.terminate = terminate

    def go(self):
        root = self.root
        (root/'run-state').mkdir()
        config = root/'radio.toml'
        config.write_text('unchanged\n')
        capture = root/'awdl-visit-capture'
        capture.write_text('#!/bin/sh\nrm -f ' + shlex.quote(str(root/'run-state/ender')) + '\necho $$ > ' + shlex.quote(str(root/'capture.pid')) +
                           '\necho "READY boottime_ns=1 seconds=30" >&2\ntrap "exit 0" TERM INT\n'
                           'while test ! -e ' + shlex.quote(str(root/'run-state/ender')) + '; do /bin/sleep 0.05; done\n')
        capture.chmod(0o755)
        trace = root/'trace'
        sc = self.scenario
        pings = '1 2 3 $(seq 20 $ping_count)' if sc == 'burst' else '$(seq 1 $ping_count)'
        mock = f'''
set -eu
p={shlex.quote(str(root))}
S={shlex.quote(str(root/'run-state'))}
trace={shlex.quote(str(trace))}
note() {{ echo {NEW_NOTE}; }}
baseline() {{ echo baseline >> "$trace"; }}
sha256sum() {{ return 0; }}
systemctl() {{ echo "systemctl $*" >> "$trace"; return 0; }}
dmesg() {{ echo '[ 1.0] old'; if test -e "$S/bug"; then echo '[ 2.0] BUG: unable to handle fault'; fi; }}
app_closed() {{ return 0; }}
no_reader() {{ return 0; }}
sleep() {{ /bin/sleep 0.03; }}
wait() {{ if test "$1" = "${{reader:-x}}"; then touch "$S/ender"; fi; command wait "$@"; }}
inactive() {{ echo inactive >> "$trace"; {'test ! -e "$S/owned"' if sc == 'owned' else 'return 0'}; }}
link36() {{ echo link >> "$trace"; test ! -e "$S/lostlink"; }}
gateway() {{ echo gateway >> "$trace"; return 0; }}
ping() {{ for s in {pings}; do echo "64 bytes from 192.168.31.1: icmp_seq=$s ttl=64 time=3 ms"; done
 echo '10 packets transmitted, 10 received, 0% packet loss'; }}
echo 0 > "$S/visits"; echo 00 > "$S/vstate"; echo 0 > "$S/count"; echo 01 > "$S/perm"
vq() {{
 echo "vq $1" >> "$trace"
 case "$1" in
 042c000000) ;;
 042c00??00)
  n=$(( $(cat "$S/count") + 1 )); echo $n > "$S/count"
  {'if test $n = 3 || test $n = 4; then echo "ack: -16 (Device or resource busy)"; return 1; fi' if sc == 'refuse2' else 'if test $n = 3; then echo "ack: -16 (Device or resource busy)"; return 1; fi' if sc == 'refuse1' else ':'}
  {'if test $n = 5; then touch "$S/lostlink"; fi' if sc == 'lost' else ':'}
  {'if test $n = 4; then echo 01 > "$S/vstate"; fi' if sc == 'badstate' else ':'}
  {'if test $n = 4; then touch "$S/bug"; fi' if sc == 'bug' else ':'}
  {'if test $n = 4; then touch "$S/owned"; fi' if sc == 'owned' else ':'}
  {'if test $n = 4; then kill "$(cat "$p/capture.pid")"; fi' if sc == 'reader' else ':'}
  echo $(( $(cat "$S/visits") + 1 )) > "$S/visits"
  echo 'ack: 0 (ok)'; return 0;;
 0201050201) echo 01 > "$S/perm";;
 0201050200) echo 00 > "$S/perm";;
 esac
 echo 'ack: 0 (ok)'; return 0
}}
query() {{
 hex=$(python3 -c "import struct,sys;le=lambda n:struct.pack('<I',n).hex();print('1c00020002'+'01'+'05'+'02'+'02'+'24'+'02'+'00'+'00000000'+sys.argv[1]+'2c'+sys.argv[2]+'00'+le(int(sys.argv[3]))+le(0))" "$(cat "$S/vstate")" "$(cat "$S/perm")" "$(cat "$S/visits")")
 return 0
}}
'''
        body = RUN.replace('/etc/owly/radio.toml', str(config))
        # defs go first so that the mocks override them
        command = ['sh', '-c', DEFS + '\n' + mock + '\n' + body, 'sh', *self.args]
        command[2] = command[2].replace('/etc/owly/radio.toml', str(config))
        command[2] = command[2].replace('cd "$p"; sha256sum -c SHA256SUMS', ':')
        if self.terminate:
            process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            until = time.monotonic() + 8
            while time.monotonic() < until:
                if trace.exists() and 'vq 042c006400' in trace.read_text():
                    break
                time.sleep(0.01)
            process.terminate()
            stdout, stderr = process.communicate(timeout=20)
            run = subprocess.CompletedProcess(command, process.returncode, stdout, stderr)
        else:
            run = subprocess.run(command, capture_output=True, text=True, timeout=60)
        return run, trace.read_text()


def go(scenario='', terminate=False, args=()):
    with tempfile.TemporaryDirectory() as folder:
        run, trace = RunHarness(folder, scenario, terminate, args).go()
        go.params = (Path(folder)/'run/params.txt').read_text() if (Path(folder)/'run/params.txt').exists() else ''
        return run, trace


def shell_params(*args):
    """Run the phone script's own parsing/derivation with the given option words."""
    code = DEFS + '\nprintf "%s\\n" "$dwell" "$interval" "$visits" "$visit" "$wait_ms" "$window_ms" "$ping_count" "$ping_limit"'
    run = subprocess.run(['sh', '-c', code, 'sh', 'run', '--approved', *args], capture_output=True, text=True)
    return run


def derive(*args):
    run = shell_params(*args)
    assert run.returncode == 0, run.stdout
    keys = ['dwell', 'interval', 'visits', 'visit', 'wait_ms', 'window_ms', 'ping_count', 'ping_limit']
    return dict(zip(keys, run.stdout.split()))


def vqs(trace):
    return [x for x in trace.splitlines() if x.startswith('vq ')]


class ScriptGateTests(unittest.TestCase):
    def test_shell_syntax(self):
        subprocess.run(['sh', '-n', str(TOOLS/'awdl-hop-m0.sh')], check=True)

    def test_identity_is_driver_0032_and_no_old_identity_remains(self):
        self.assertIn(NEW_NOTE, SCRIPT)
        self.assertIn(MODULE_HASH, SCRIPT)
        self.assertIn('6.12.38-4k', SCRIPT)
        for old in ['7ddcaaff', 'b107d306', '88004719', 'c5cd31a6', '5a4446a2', 'da261a33']:
            self.assertNotIn(old, SCRIPT)

    def test_no_forbidden_actions(self):
        code = '\n'.join(x for x in SCRIPT.splitlines() if not x.lstrip().startswith('#'))
        for word in ['rmmod', 'insmod', 'modprobe', 'reboot', 'connmanctl', 'net.connman', 'iw dev wlan0 set',
                     'wpa_cli', 'systemctl enable', 'systemctl disable', 'cp -p "$p/backup', 'mv -f', 'busctl --system call']:
            self.assertNotIn(word, code)
        self.assertEqual(sorted(re.findall(r'systemctl (stop|start)[^\n]*', code)), ['start', 'stop'])
        self.assertIn('systemctl stop mediashare-airdropd.service owlyd.service', code)
        self.assertIn('systemctl start owlyd.service mediashare-airdropd.service', code)
        # vendor commands: only op2, op3, op4 (visit/cancel), op5, op6 queries
        calls = set()
        for line in code.splitlines():
            if line.lstrip().startswith('hash ') or line.startswith('vq()'):
                continue
            calls.update(re.findall(r'\bvq "?([0-9a-f$][^\s;|)"]*)', line))
        # op2 start/renew/stop, op4 visit/cancel, op6 query, and the op3/op5 queries through query()
        self.assertEqual(calls, {'$visit', '042c000000', '0200000100', '0201050201', '0201050200',
                                 '0602000000', '$1'})

    def test_window_parameters(self):
        self.assertIn('visits=28', SCRIPT)
        self.assertIn('dwell=100', SCRIPT)
        self.assertIn('interval=1000', SCRIPT)
        self.assertIn('vq "$visit"', SCRIPT)
        # The op4 payload must match gl_vendor.c awdl_offchan_ctrl: exactly 4 bytes,
        # [u8 channel][u8 0][le16 dwell_ms]; run 2 on 19 Nov sent 042c6400 (3 bytes) -> -EINVAL.
        visit = bytes.fromhex(derive()['visit'])
        self.assertEqual(visit[0], 4)
        payload = visit[1:]
        self.assertEqual(len(payload), 4)
        self.assertEqual(payload[0], 44)
        self.assertEqual(payload[1], 0)
        self.assertEqual(struct.unpack('<H', payload[2:])[0], 100)
        # session start: [enable 1][lease 5][rx_format 2][flags bit0 = OFFCHANNEL]
        self.assertEqual(bytes.fromhex('0201050201')[1:], bytes([1, 5, 2, 1]))
        self.assertIn('-i 0.1', SCRIPT)

    def test_no_implicit_device_action(self):
        for args in [[], ['arm'], ['run'], ['run', '--other']]:
            run = subprocess.run(['sh', str(TOOLS/'awdl-hop-m0.sh'), *args], capture_output=True)
            self.assertEqual(run.returncode, 2)
        py = str(TOOLS/'run-awdl-hop-m0.py')
        for args in [[], ['--phase', 'run'], ['--phase', 'stage', '--usb', 'enx0123456789ab'],
                     ['--phase', 'run', '--approved'], ['--phase', 'collect', '--approved'],
                     ['--phase', 'run', '--approved', '--usb', 'wlan0'], ['--phase', 'bogus']]:
            run = subprocess.run(['python3', py, *args], capture_output=True)
            self.assertEqual(run.returncode, 2, args)

    def test_help_mentions_mac_window_and_services(self):
        text = subprocess.run(['python3', str(TOOLS/'run-awdl-hop-m0.py'), '--help'],
                              capture_output=True, text=True).stdout
        self.assertIn('AirDrop window', text)
        self.assertIn('mediashare-airdropd.service', text)

    def test_collector_hash_pinned(self):
        self.assertEqual(set(hop.files()), {'awdl-visit-capture', 'awdl-hop-m0.sh', 'SHA256SUMS'})


class IdentityTests(unittest.TestCase):
    def baseline(self, **kw):
        c = dict(uname='6.12.38-4k', note=NEW_NOTE, module=MODULE_HASH, owly='s "idle"', app=0, inact=0, ping=1)
        c.update(kw)
        mock = f'''
set -eu
m=/lib/modules/m.ko
pgrep() {{ return 0; }}
fuser() {{ return 0; }}
command() {{ return 0; }}
id() {{ echo 0; }}
uname() {{ echo '{c['uname']}'; }}
ping() {{ {'return 0' if c['ping'] else 'return 1'}; }}
note() {{ echo {c['note']}; }}
hash() {{ case "$1" in "$m") test "$2" = {c['module']};; *) return 0;; esac; }}
hash_any() {{ return 0; }}
systemctl() {{ return 0; }}
busctl() {{ echo {shlex.quote(c['owly'])}; }}
app_closed() {{ return {c['app']}; }}
guard_off() {{ return 0; }}
inactive() {{ return {c['inact']}; }}
roles_off() {{ return 0; }}
interfaces_idle() {{ return 0; }}
link36() {{ return 0; }}
gateway() {{ return 0; }}
dmesg() {{ echo ok; }}
'''
        return subprocess.run(['sh', '-c', DEFS + '\n' + mock + '\nbaseline'], capture_output=True, text=True)

    def test_correct_identity_passes(self):
        self.assertEqual(self.baseline().returncode, 0, self.baseline().stderr)

    def test_wrong_identity_or_state_refused(self):
        for kw in [dict(note=NEW_NOTE.replace('6051cbac', '5a4446a2')),
                   dict(note='040000001400000003000000474e5500c5cd31a688004719420b44f8d9b416d9eff8c208'),
                   dict(module='0'*64), dict(uname='6.12.38-5k'), dict(owly='s "busy"'),
                   dict(app=1), dict(inact=1), dict(ping=0)]:
            self.assertNotEqual(self.baseline(**kw).returncode, 0, kw)

    def test_fatal_message_in_old_log_refuses(self):
        mock = 'dmesg() { echo "[ 1.0] BUG: x"; }'
        run = subprocess.run(['sh', '-c', DEFS + '\n' + mock + '\nfatal_since 0'], capture_output=True)
        self.assertEqual(run.returncode, 0)

    def test_fatal_pattern(self):
        for text, fatal in [('BUG: unable to handle fault', True), ('Kernel panic', True), ('firmware assert', True),
                            ('FW assert 3', True), ('firmware reset', True), ('binder_debug: x', False),
                            ('mtk-pmic-debug: supply missing', False), ('[wlan] RX WARN', False)]:
            mock = f'dmesg() {{ echo {shlex.quote("[ 5.0] " + text)}; }}'
            run = subprocess.run(['sh', '-c', DEFS + '\n' + mock + '\nfatal_since 0'], capture_output=True)
            self.assertEqual(run.returncode == 0, fatal, text)


class RunPathTests(unittest.TestCase):
    def assert_cleaned(self, run, trace):
        self.assertIn('systemctl stop mediashare-airdropd.service owlyd.service', trace)
        self.assertIn('systemctl start owlyd.service mediashare-airdropd.service', trace)
        self.assertIn('vq 0200000100', trace)
        self.assertIn('HOP_EXIT=', run.stdout)

    def test_success_visit_then_control(self):
        run, trace = go()
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        commands = vqs(trace)
        self.assertEqual(commands.count('vq 042c006400'), 28)
        self.assertEqual(commands.count('vq 042c000000'), 1)  # visit window end; control never cancels
        self.assertEqual(commands.count('vq 0200000100'), 2)
        first_control = commands.index('vq 0201050200')
        self.assertNotIn('vq 042c006400', commands[first_control:])
        self.assertIn('WINDOW_END visit accepted=28 refused=0', run.stdout)
        self.assertIn('WINDOW_END control accepted=0 refused=0', run.stdout)
        self.assertIn('HOP_EXIT=0 CLEANUP=0 SAFE=1', run.stdout)
        self.assert_cleaned(run, trace)

    def test_single_refusal_is_logged_not_fatal(self):
        run, trace = go('refuse1')
        self.assertEqual(run.returncode, 0, run.stdout)
        self.assertIn('WINDOW_END visit accepted=27 refused=1', run.stdout)
        self.assertIn('VISIT 3 rc=1 ack: -16 (Device or resource busy)', run.stdout)

    def test_abort_paths_always_clean_up(self):
        cases = {'refuse2': 'two refusals in a row', 'lost': 'lost association', 'burst': 'ping loss burst',
                 'badstate': 'unexpected op state: visit state', 'bug': 'kernel BUG/assert',
                 'reader': 'reader gone'}
        for scenario, message in cases.items():
            run, trace = go(scenario)
            self.assertNotEqual(run.returncode, 0, (scenario, run.stdout, run.stderr))
            self.assertIn('ABORT: ' + message, run.stdout, (scenario, run.stdout))
            self.assertNotIn('WINDOW_START control', run.stdout, scenario)
            self.assertIn('vq 042c000000', trace)  # visits ended
            self.assert_cleaned(run, trace)
            self.assertNotIn('HOP_EXIT=0', run.stdout)

    def test_ping_burst_edge(self):
        for log, sent, burst in [('1 2 3 4 5', 7, 0), ('1 2 3 8', 9, 4), ('1 2 6', 9, 3), ('1 2', 12, 8)]:
            lines = ''.join(f'64 bytes from x: icmp_seq={n} ttl=64 time=1 ms\n' for n in log.split())
            with tempfile.NamedTemporaryFile('w') as handle:
                handle.write(lines); handle.flush()
                run = subprocess.run(['sh', '-c', DEFS + f'\nping_burst {handle.name} {sent}'],
                                     capture_output=True, text=True)
            self.assertEqual(run.stdout.strip(), str(burst), (log, sent, run.stderr))

    def test_unowned_session_leaves_services_stopped(self):
        run, trace = go('owned')
        self.assertNotEqual(run.returncode, 0)
        self.assertNotIn('systemctl start', trace)
        self.assertIn('RECOVERY_REQUIRED', run.stdout)
        self.assertIn('vq 0200000100', trace)

    def test_termination_runs_cleanup(self):
        run, trace = go(terminate=True)
        self.assertEqual(run.returncode, 143, run.stdout + run.stderr)
        self.assert_cleaned(run, trace)
        self.assertIn('vq 042c000000', trace)
        self.assertIn('HOP_EXIT=143', run.stdout)


class ParamTests(unittest.TestCase):
    def test_defaults_unchanged(self):
        d = derive()
        self.assertEqual((d['dwell'], d['interval'], d['visits']), ('100', '1000', '28'))
        self.assertEqual((d['visit'], d['wait_ms'], d['ping_count'], d['ping_limit']), ('042c006400', '400', '300', '35'))
        self.assertEqual(hop.resolve_params(), dict(
            dwell_ms=100, interval_ms=1000, visits=28, visit_hex='042c006400', wait_ms=400, window_ms=28000, ping_count=300))

    def test_request_bytes_for_several_dwells(self):
        for dwell in (20, 50, 100, 150, 250):
            expect = bytes([4, 44, 0]) + struct.pack('<H', dwell)
            self.assertEqual(len(expect), 5)
            interval = max(dwell * 2, dwell + 150, 250)
            self.assertEqual(derive('--dwell-ms', str(dwell), '--interval-ms', str(interval))['visit'], expect.hex())
            self.assertEqual(hop.resolve_params(dwell, interval)['visit_hex'], expect.hex())
        self.assertEqual(hop.resolve_params(250, 500)['visit_hex'], '042c00fa00')

    def test_timing_math_matches_both_sides(self):
        for dwell, interval, visits in [(100, 1000, 28), (20, 250, 60), (250, 500, 56), (100, 500, 40), (50, 2000, 14), (100, 250, 1)]:
            d = derive('--dwell-ms', str(dwell), '--interval-ms', str(interval), '--visits', str(visits))
            h = hop.resolve_params(dwell, interval, visits)
            self.assertEqual(int(d['window_ms']), visits * interval)
            self.assertEqual(int(d['ping_count']), h['ping_count'])
            self.assertGreaterEqual(h['ping_count'], visits * interval / 100)   # 10/s for the whole window
            self.assertEqual(int(d['wait_ms']), h['wait_ms'])
            # home check after the dwell has ended, before the next request
            self.assertGreaterEqual(h['wait_ms'], dwell + 100)
            self.assertLess(h['wait_ms'], interval)
            self.assertLessEqual(visits * interval, 28000)

    def test_validation_both_sides(self):
        bad = [(['--dwell-ms', '19'], (19, 1000, None)), (['--dwell-ms', '251', '--interval-ms', '2000'], (251, 2000, None)),
               (['--interval-ms', '249'], (100, 249, None)), (['--interval-ms', '249'], (100, 249, None)),
               (['--dwell-ms', '250', '--interval-ms', '499'], (250, 499, None)),   # home time < dwell
               (['--dwell-ms', '100', '--interval-ms', '249'], (100, 249, None)),
               (['--dwell-ms', '20', '--interval-ms', '169'], (20, 169, None)),
               (['--visits', '0'], (100, 1000, 0)), (['--visits', '61', '--interval-ms', '250'], (100, 250, 61)),
               (['--visits', '29'], (100, 1000, 29)),                      # does not fit 28 s
               (['--visits', '57', '--interval-ms', '500'], (100, 500, 57)),
               (['--dwell-ms', 'x'], None), (['--dwell-ms', '-5'], None), (['--visits', '1.5'], None),
               (['--bogus', '1'], None), (['--dwell-ms'], None)]
        for words, py in bad:
            run = shell_params(*words)
            self.assertEqual(run.returncode, 2, (words, run.stdout))
            self.assertIn('REFUSED', run.stdout)
            if py:
                with self.assertRaises(ValueError, msg=words):
                    hop.resolve_params(*py)
        good = [(20, 250, 60), (250, 500, 56), (100, 1000, 28), (50, 200 + 50, 60), (100, 250, 60)]
        for dwell, interval, visits in good:
            hop.resolve_params(dwell, interval, visits)
            derive('--dwell-ms', str(dwell), '--interval-ms', str(interval), '--visits', str(visits))
        # the entry gate still refuses without --approved, before any parameter is read
        run = subprocess.run(['sh', str(TOOLS/'awdl-hop-m0.sh'), 'run', '--dwell-ms', '100'], capture_output=True, text=True)
        self.assertEqual(run.returncode, 2)
        self.assertIn('approval', run.stdout)
        run = subprocess.run(['sh', str(TOOLS/'awdl-hop-m0.sh'), 'run', '--approved', '--dwell-ms', '5'], capture_output=True, text=True)
        self.assertEqual((run.returncode, 'REFUSED' in run.stdout), (2, True))

    def test_default_visits_capped_to_capture(self):
        self.assertEqual(hop.resolve_params(100, 2000)['visits'], 14)
        self.assertEqual(derive('--interval-ms', '2000')['visits'], '14')
        self.assertEqual(hop.resolve_params(20, 250)['visits'], 28)
        self.assertEqual(hop.resolve_params(20, 250, 60)['visits'], 60)

    def test_cli_rejects_bad_params_and_parses_good(self):
        py = str(TOOLS/'run-awdl-hop-m0.py')
        for args in (['--dwell-ms', '300'], ['--interval-ms', '100'], ['--visits', '61'], ['--dwell-ms', '250', '--interval-ms', '400']):
            self.assertEqual(subprocess.run(['python3', py, *args], capture_output=True).returncode, 2, args)

    def test_nondefault_run_uses_params(self):
        run, trace = go(args=['run', '--approved', '--dwell-ms', '250', '--interval-ms', '500', '--visits', '5'])
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        commands = vqs(trace)
        self.assertEqual(commands.count('vq 042c00fa00'), 5)
        self.assertNotIn('vq 042c006400', commands)
        self.assertIn('WINDOW_END visit accepted=5 refused=0', run.stdout)
        self.assertIn('PARAMS dwell_ms=250 interval_ms=500 visits=5 visit=042c00fa00 wait_ms=350 ping_count=45', run.stdout)
        self.assertIn('dwell_ms=250\ninterval_ms=500\nvisits=5\nvisit_hex=042c00fa00\n', go.params)
        # control window: same timing, no op4
        first_control = commands.index('vq 0201050200')
        self.assertNotIn('vq 042c00fa00', commands[first_control:])

    def test_params_in_summary(self):
        text = 'dwell_ms=250\ninterval_ms=500\nvisits=56\nvisit_hex=042c00fa00\nwait_ms=350\nwindow_ms=28000\nping_count=300\n'
        raw = event(1, 100*S + 30_000_000, dwell=250) + event(2, 100*S + 280_000_000) + rx(100*S + 50_000_000, mac_frame())
        evidence = {f'{w}/{f}': b'' for w in hop.WINDOWS for f in hop.WINDOW_FILES}
        evidence.update({'visit/capture.raw': raw, 'visit/requests.tsv': b'1\t100.00\t100.00\t0\trequest\n',
                         'visit/ping.txt': ping_text(300, 297).encode(), 'control/ping.txt': ping_text(300, 300).encode()})
        _, out = hop.summary(evidence, dict(exit='0', params=text,
                                            log='WINDOW_END visit a\nWINDOW_END control b\nHOP_EXIT=0 CLEANUP=0 SAFE=1\n'))
        self.assertIn('params: dwell_ms=250 interval_ms=500 visits=56 request=042c00fa00', out)
        self.assertIn('duty cycle: 50.0% (dwell 250 ms / interval 500 ms)', out)
        self.assertIn('per dwell 250 ms / interval 500 ms: visit-window ping loss 1.00%, frames heard on 44 inside visits = 1', out)


def record(kind, payload):
    return bytes.fromhex('9ac9d944') + bytes([1]) + bytes(7) + struct.pack('<HH', kind, len(payload)) + payload


def event(code, tick, channel=44, dwell=100):
    return record(0xa005, bytes([1, code, channel, 2]) + struct.pack('<H', dwell) + b'\0\0' + struct.pack('<Q', tick))


def mac_frame(src=hop.MAC, action=True):
    mac = bytes.fromhex(src.replace(':', ''))
    head = bytes([0xd0 if action else 0x08, 0]) + b'\x3a\x01' + b'\xff'*6 + mac + mac + b'\0\0'
    body = bytes([0x7f, 0, 0x17, 0xf2, 8]) + bytes(20) if action else bytes(30)
    return head + body


def rx(tick, frame, channel=44):
    meta = bytes([2, 0, 0, channel, 2, 2, 0, 0]) + struct.pack('<Q', tick) + bytes(4)
    return record(0xa004, meta + frame)


def ping_text(sent, received):
    lines = ''.join(f'64 bytes from 192.168.31.1: icmp_seq={n} ttl=64 time=3 ms\n' for n in range(1, received + 1))
    return lines + f'{sent} packets transmitted, {received} received, 0% packet loss\n'


S = 1_000_000_000


class AnalysisTests(unittest.TestCase):
    requests = '1\t100.00\t100.00\t0\trequest\n2\t101.00\t101.00\t0\trequest\n'

    def window(self, frames, ping=(300, 300)):
        raw = (event(1, 100*S + 30_000_000) + event(2, 100*S + 130_000_000)
               + event(1, 101*S + 30_000_000) + event(2, 101*S + 130_000_000) + b''.join(frames))
        return hop.analyze_window(raw, self.requests, ping_text(*ping))

    def test_frame_inside_visit_on_44_passes(self):
        data = self.window([rx(100*S + 50_000_000, mac_frame())])
        self.assertEqual((data['arrivals'], data['returns'], data['requested']), (2, 2, 2))
        self.assertAlmostEqual(data['visits'][0]['request_to_arrival_ms'], 30.0)
        self.assertAlmostEqual(data['visits'][0]['arrival_to_return_ms'], 100.0)
        control = self.window([])
        control['ping'] = hop.parse_ping(ping_text(300, 300))
        ok, reasons, mac44 = hop.verdict(data, control, True)
        self.assertTrue(ok, reasons)
        self.assertEqual(len(mac44), 1)

    def test_outside_visit_wrong_channel_or_source_fails(self):
        control = self.window([])
        for frame in [rx(100*S + 500_000_000, mac_frame()),             # outside a visit
                      rx(100*S + 50_000_000, mac_frame(), channel=36),  # wrong channel
                      rx(100*S + 50_000_000, mac_frame(hop.OWN_AWDL_MAC))]:  # our own address
            ok, reasons, _ = hop.verdict(self.window([frame]), control, True)
            self.assertFalse(ok)
            self.assertIn('no complete Mac frame', ' '.join(reasons))

    def test_other_device_address_counts_as_heard(self):
        # The Mac changes its AWDL address between sessions: any other device's action frame counts.
        control = self.window([])
        control['ping'] = hop.parse_ping(ping_text(300, 300))
        data = self.window([rx(100*S + 50_000_000, mac_frame('be:f6:61:19:94:b4'))])
        ok, reasons, mac44 = hop.verdict(data, control, True)
        self.assertTrue(ok, reasons)
        self.assertEqual(len(mac44), 1)

    def test_no_frame_is_valid_fail_not_error(self):
        text = hop.summary({**{f'{w}/{f}': b'' for w in hop.WINDOWS for f in hop.WINDOW_FILES},
                            'visit/ping.txt': ping_text(300, 300).encode(),
                            'control/ping.txt': ping_text(300, 300).encode()},
                           dict(exit='0', log='WINDOW_END visit x\nWINDOW_END control x\nHOP_EXIT=0 CLEANUP=0 SAFE=1\n'))
        self.assertFalse(text[0])
        self.assertIn('M0 FAIL', text[1])
        self.assertIn('valid M0 result', text[1])

    def test_ping_rule_and_abort_reasons(self):
        good = self.window([rx(100*S + 50_000_000, mac_frame())], ping=(300, 297))   # 1.00 %
        control = self.window([], ping=(300, 300))
        self.assertTrue(hop.verdict(good, control, True)[0])
        bad = self.window([rx(100*S + 50_000_000, mac_frame())], ping=(300, 295))    # 1.67 %
        ok, reasons, _ = hop.verdict(bad, control, True)
        self.assertFalse(ok)
        self.assertIn('worse than control', ' '.join(reasons))
        self.assertFalse(hop.verdict(good, control, False)[0])

    def test_summary_pass_prints_raw_numbers(self):
        raw = (event(1, 100*S + 30_000_000) + event(2, 100*S + 130_000_000)
               + rx(100*S + 50_000_000, mac_frame()))
        evidence = {f'{w}/{f}': b'' for w in hop.WINDOWS for f in hop.WINDOW_FILES}
        evidence.update({'visit/capture.raw': raw, 'visit/requests.tsv': self.requests.encode(),
                         'visit/ping.txt': ping_text(300, 300).encode(),
                         'control/ping.txt': ping_text(300, 300).encode()})
        passed, text = hop.summary(evidence, dict(
            exit='0', log='WINDOW_END visit a\nWINDOW_END control b\nHOP_EXIT=0 CLEANUP=0 SAFE=1\n'))
        self.assertTrue(passed, text)
        self.assertIn('M0 PASS', text)
        self.assertIn('ping tx=300 rx=300 loss=0.00%', text)
        aborted = hop.summary(evidence, dict(exit='1', log='ABORT: lost association\nHOP_EXIT=1 CLEANUP=0 SAFE=1\n'))
        self.assertFalse(aborted[0])

    def test_parse_ping_burst(self):
        text = ''.join(f'64 bytes from x: icmp_seq={n} ttl=64 time=1 ms\n' for n in [1, 2, 3, 9, 10])
        data = hop.parse_ping(text + '10 packets transmitted, 5 received, 50% packet loss\n')
        self.assertEqual((data['sent'], data['received'], data['max_burst']), (10, 5, 5))


if __name__ == '__main__':
    unittest.main()
