#!/usr/bin/env python3
"""One separately approved op6 monitor-only comparison. --check never contacts a phone."""
import argparse
import datetime
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import subprocess

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location('visit_helpers', HERE/'run-awdl-single-visit.py')
base = importlib.util.module_from_spec(spec)
spec.loader.exec_module(base)
STAGE = '/opt/awdl-preserve-rf-0017-monitor-r2'
BUNDLE = base.PROJECT/'scratchpad/out/awdl-preserve-rf-0017-20261113'
NOTE = '040000001400000003000000474e5500b8daff2be6415ab8fbe5475190210d39792e5a90'
GEOMETRY = '00022401012a00000000010000000000'   # the validated geometry (channel 36 / 80 MHz)
# Optional exact current geometry (32 hex digits, --expect-geometry). By default the
# driver's own gate decides which geometries are acceptable and the controller only
# requires that the geometry the role started on is still the current one.
EXPECT_GEOMETRY = None
ACTIVE_HEALTH = False


def script():
    # Reuse the reviewed baseline/diagnostic helpers, not any legacy radio branch.
    text = (HERE/'awdl-single-visit.sh').read_text().split('case "${1:-}" in\n', 1)[0]
    text = text.replace('p=/opt/awdl-offchannel-0016\n', f'p={STAGE}\n')
    text = text.replace('stock_wake_diagnostic=0\n', 'stock_wake_diagnostic=2\n')
    text = text.replace('test "${#hex}" = 56', 'test "${#hex}" = "${3:-56}"')
    # The baseline calls inactive(): retain the old query-only guards as well.
    text = text.replace('inactive() {', 'legacy_inactive() {', 1)
    expect_current = ('test "$(printf %s "$hex" | cut -c57-88)" = ' + EXPECT_GEOMETRY
                      if EXPECT_GEOMETRY else 'true')
    generated = text + f'''
newnote={NOTE}
rf_inactive() {{
 query 0602000000 2c00040001 88 || return 1
 test "$(printf %s "$hex" | cut -c11-12)" = 00 &&
 test "$(printf %s "$hex" | cut -c21-22)" = 00
}}
inactive() {{ legacy_inactive && rf_inactive; }}
rf_geometry() {{
 # Valid snapshot (the driver accepts the geometry); invalid/busy snapshots stop preflight.
 test "$(printf %s "$hex" | cut -c19-20)" = 01 || return 1
 {expect_current}
}}
rf_active() {{
 query 0602000000 2c00040001 88 || return 1
 test "$(printf %s "$hex" | cut -c11-12)" = 01 || return 1
 test "$(printf %s "$hex" | cut -c15-16)" = 02 || return 1
 test "$(printf %s "$hex" | cut -c21-22)" = 00 || return 1
 test "$(printf %s "$hex" | cut -c25-56)" = "$(printf %s "$hex" | cut -c57-88)" || return 1
 rf_geometry
}}
send() {{
 printf 'RF_COMMAND=%s\\n' "$1"
 send_rc=0
 reply=$(vq "$1") || send_rc=$?
 printf '%s\\n' "$reply"
 test "$send_rc" = 0 || return 1
 printf '%s\\n' "$reply" | grep -Fq 'ack: 0 (ok)' 
}}
case "${{1:-}}" in
 baseline-loaded)
  test "$(note)" = "$newnote"; baseline
  echo RF_BASELINE_PASS
  ;;
 visit)
  test "$(note)" = "$newnote"; baseline
  cd "$p"; sha256sum -c SHA256SUMS
  mkdir "$p/visit"
  started=$(awk '{{print $1}}' /proc/uptime)
  dmesg > "$p/visit/dmesg-before.txt"
  cp -p /etc/owly/radio.toml "$p/visit/radio.toml"
  systemctl show -p ActiveState -p UnitFileState -p ExecStart owlyd.service mediashare-airdropd.service > "$p/visit/services-before.txt"
  reader=; session=0; stopped=0
  cleanup() {{
   exit_status=$?; trap - EXIT; trap '' HUP INT TERM; set +e
   safe=1; clean=0
   if test "$session" = 1; then
    send 0600000000 || clean=1
    # Query only: no retry/renewal. The kernel retains failed-disable ownership.
    n=0
    until rf_inactive; do
     n=$((n+1)); test "$n" -lt 6 || break
     sleep 0.5
    done
    rf_inactive || {{ safe=0; clean=1; }}
   fi
   if test -n "$reader"; then
    kill -TERM "$reader" 2>/dev/null
    wait "$reader" || clean=1
   fi
   no_reader || {{ safe=0; clean=1; }}
   inactive || {{ safe=0; clean=1; }}
   cmp /etc/owly/radio.toml "$p/visit/radio.toml" || {{ clean=1; safe=0; }}
   # Baseline before services resume isolates monitor stop from daemon startup.
   link36 && gateway || clean=1
   if test "$stopped" = 1 && test "$safe" = 1; then
    systemctl start owlyd.service mediashare-airdropd.service || clean=1
    systemctl is-active owlyd.service mediashare-airdropd.service || clean=1
   fi
   link36 && gateway || clean=1
   diagnostics || clean=1
   test "$safe" = 1 || echo 'RECOVERY_REQUIRED: ownership/reader/config uncertain; services left stopped'
   test "$exit_status" != 0 || exit_status=$clean
   echo "RF_MONITOR_EXIT=$exit_status CLEANUP=$clean SAFE=$safe"
   exit "$exit_status"
  }}
  trap cleanup EXIT
  trap 'exit 130' INT
  trap 'exit 143' HUP TERM
  stopped=1
  systemctl stop mediashare-airdropd.service owlyd.service
  app_closed; no_reader; inactive; link36
  rf_geometry
  gateway
  "$p/awdl-visit-capture" -t 5 -o "$p/visit/visit.raw" 2> "$p/visit/collector.txt" &
  reader=$!
  n=0
  until grep -q '^READY ' "$p/visit/collector.txt"; do
   kill -0 "$reader"; n=$((n+1)); test "$n" -lt 10; sleep 0.1
  done
  app_closed; diagnostics
  session=1
  send 0601030200
  rf_active
  kill -0 "$reader"
  sleep 0.5
  kill -0 "$reader"
  app_closed; link36; rf_active; diagnostics
  echo 'RF_MONITOR_COMPLETE: one op6 enable, no off-channel request or injection'
  ;;
 *) echo 'usage: baseline-loaded|visit --approved'; exit 2;;
esac
'''

    if ACTIVE_HEALTH:
        # One normal IP echo, bounded below the unchanged three-second lease.
        helper = r"""
active_gateway() {
 active_rc=0
 active_reply=$(ping -I wlan0 -c 1 -W 1 -w 1 192.168.31.1) || active_rc=$?
 printf '%s\n' "$active_reply" > "$p/visit/active-gateway.txt"
 printf '%s\n' "$active_reply"
 test "$active_rc" = 0 || return 1
 printf '%s\n' "$active_reply" | grep -Eq '1 packets transmitted, 1 (packets )?received' || return 1
 ! printf '%s\n' "$active_reply" | grep -Fq 'DUP!'
}
"""
        generated = generated.replace('case "${1:-}" in\n', helper+'case "${1:-}" in\n', 1)
        generated = generated.replace('  dmesg > "$p/visit/dmesg-before.txt"',
            '  : > "$p/visit/active-gateway.txt"\n  dmesg > "$p/visit/dmesg-before.txt"',1)
        generated = generated.replace('  kill -0 "$reader"\n  sleep 0.5\n',
            '  kill -0 "$reader"\n  app_closed; link36; rf_active\n  active_gateway\n',1)
        generated = generated.replace('RF_MONITOR_COMPLETE:', 'ACTIVE_HEALTH_COMPLETE:',1)
    return generated


def files():
    capture = (BUNDLE/'awdl-visit-capture').read_bytes()
    if hashlib.sha256(capture).hexdigest() != base.EXPECTED['awdl-visit-capture']:
        raise ValueError('Collector hash changed')
    result = {'awdl-single-visit.sh': script().encode(), 'awdl-visit-capture': capture}
    result['SHA256SUMS'] = ''.join(f'{hashlib.sha256(data).hexdigest()}  {name}\n'
                                 for name, data in result.items()).encode()
    return result


def select_rx_diagnostic(repeat=False, active_health=False):
    global STAGE, BUNDLE, NOTE, ACTIVE_HEALTH
    if repeat and active_health:
        raise ValueError("Choose only one fresh experiment")
    ACTIVE_HEALTH = active_health
    STAGE = '/opt/awdl-rx-diagnostic-0018-monitor' + ('-active-health1' if active_health else '-repeat1' if repeat else '')
    BUNDLE = base.PROJECT/'scratchpad/out/awdl-rx-diagnostic-0018-20261113'
    NOTE = '040000001400000003000000474e5500bae9b11cac07f6097b3c090155b50cfa43e5a76e'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--rx-diagnostic-0018', action='store_true', help='Require loaded0018, fresh diagnostic stage and complete bounded RX evidence')
    parser.add_argument('--repeat-d1', action='store_true', help='Separately authorized single D1 repeat in a fresh folder; same radio/stop policy')
    parser.add_argument('--active-health', action='store_true', help='One bounded normal IP echo while op6 is active; same diagnostic stop policy, no Mac required')
    parser.add_argument('--phase', choices=['stage', 'run', 'collect'])
    parser.add_argument('--approved', action='store_true')
    parser.add_argument('--usb', default='enx667d9c3a5e22')
    parser.add_argument('--expect-geometry', help='32 hex digits: also require this exact current monitor geometry '
                        '(default: any geometry the driver accepts, unchanged since start)')
    args = parser.parse_args()
    global EXPECT_GEOMETRY
    if args.expect_geometry:
        if not re.fullmatch(r'[0-9a-f]{32}', args.expect_geometry):
            parser.error('--expect-geometry must be 32 lowercase hex digits')
        EXPECT_GEOMETRY = args.expect_geometry
    if args.active_health and (not args.rx_diagnostic_0018 or args.repeat_d1):
        parser.error("--active-health requires --rx-diagnostic-0018 and cannot combine with --repeat-d1")
    if args.repeat_d1 and not args.rx_diagnostic_0018:
        parser.error('--repeat-d1 requires --rx-diagnostic-0018')
    if args.rx_diagnostic_0018:
        select_rx_diagnostic(args.repeat_d1, args.active_health)
    if args.check:
        subprocess.run(['sh', '-n'], input=files()['awdl-single-visit.sh'], check=True)
        subprocess.run(['python3', '-m', 'unittest', 'discover', '-s', str(HERE/'tests'),
                        '-p', 'test_rf_monitor.py'], check=True)
        if args.rx_diagnostic_0018:
            subprocess.run(['python3', '-m', 'unittest', 'discover', '-s', str(HERE/'tests'),
                            '-p', 'test_rx_diag_decode.py'], check=True)
        print('PC PASS: selected RF controller and evidence checks; no phone access')
        return
    if not args.phase or not args.approved:
        parser.error('Explicit approval for this experiment is required; --check is offline')
    spec = importlib.util.spec_from_file_location('usb', HERE/'collect-awdl-readonly.py')
    usb = importlib.util.module_from_spec(spec); spec.loader.exec_module(usb)
    if not usb.usb_name(args.usb): parser.error('Invalid USB interface')
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ')
    output = base.PROJECT/'scratchpad/out'/f'awdl-rf-monitor-{args.phase}-{stamp}'
    output.mkdir()
    (output/'invocation.json').write_text(json.dumps(dict(phase=args.phase,
        rx_diagnostic_0018=args.rx_diagnostic_0018, repeat_d1=args.repeat_d1, active_health=args.active_health, usb=args.usb, stage=STAGE,
        expect_geometry=EXPECT_GEOMETRY,
        expected_note=NOTE), indent=2)+'\n')
    contents = files()
    (output/'controller.sh').write_bytes(contents['awdl-single-visit.sh'])
    (output/'controller.py').write_bytes(Path(__file__).read_bytes())

    def remote(label, command, data=None, timeout=40, required=True):
        started = datetime.datetime.now(datetime.timezone.utc).isoformat()
        try:
            result = subprocess.run(usb.ssh(args.usb)+[command], input=data,
                                    capture_output=True, timeout=timeout)
        except subprocess.TimeoutExpired as error:
            result = subprocess.CompletedProcess(command, 124, error.stdout or b'', error.stderr or b'')
        (output/(label+'.stdout')).write_bytes(result.stdout)
        (output/(label+'.stderr')).write_bytes(result.stderr)
        (output/(label+'.json')).write_text(json.dumps(dict(started=started,
            ended=datetime.datetime.now(datetime.timezone.utc).isoformat(), returncode=result.returncode))+'\n')
        if required and result.returncode:
            raise RuntimeError(f'{label} failed; preserve evidence and do not repeat: {output}')
        return result

    print('Evidence:', output, flush=True)
    if args.phase == 'stage':
        remote('baseline', 'sh -s -- baseline-loaded --approved', contents['awdl-single-visit.sh'])
        remote('stage-create', f'mkdir {STAGE}')
        remote('upload', f'tar -C {STAGE} -xf -', base.archive(contents), timeout=90)
        remote('hashes', f'cd {STAGE} && sha256sum -c SHA256SUMS')
        print('Staged only: no services stopped or monitor enabled')
    elif args.phase == 'run':
        remote('hashes', f'cd {STAGE} && sha256sum -c -', contents['SHA256SUMS'])
        remote('launch', f'''set -eu
test ! -e {STAGE}/visit
mkdir {STAGE}/visit-launched
nohup sh -c 'sh {STAGE}/awdl-single-visit.sh visit --approved; rc=$?; echo "$rc" > {STAGE}/visit-exit' > {STAGE}/visit-controller.log 2>&1 < /dev/null &
''')
        print('One local RF monitor control launched; collect after cleanup, never relaunch')
    else:
        names = ['visit-exit', 'visit-controller.log', 'visit/collector.txt', 'visit/visit.raw',
                 'visit/dmesg-before.txt', 'visit/dmesg-after.txt', 'visit/services-before.txt',
                 'visit/radio.toml', 'visit/known-stock-wake.txt', 'visit/known-timer-lateness.txt']
        if args.active_health:
            names.append("visit/active-gateway.txt")
        failed = []
        for name in names:
            result = remote(name.replace('/', '-'), f'cat {STAGE}/{name}', required=False)
            if result.returncode: failed.append(name)
        if failed: raise RuntimeError(f'Incomplete evidence {failed}; preserve {output}, do not relaunch')
        decode_command = ['python3', str(HERE/'decode-awdl-visit.py'), str(output/'visit-visit.raw.stdout')]
        if args.rx_diagnostic_0018:
            decode_command.append('--rx-diagnostic')
        decoded = subprocess.run(decode_command, capture_output=True)
        (output/'decoded.jsonl').write_bytes(decoded.stdout)
        (output/'decode-summary.json').write_bytes(decoded.stderr)
        if decoded.returncode or (output/'visit-exit.stdout').read_text().strip() != '0':
            raise RuntimeError(f'Control failed; review {output}, do not relaunch')
        events = [json.loads(line) for line in decoded.stdout.splitlines()]
        if any(item.get('kind') == 'channel_event' for item in events):
            raise RuntimeError('Unexpected channel event; not a PASS')
        print('Host control completed; compare Mac capture before drawing an RF conclusion')


if __name__ == '__main__': main()
