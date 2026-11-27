#!/usr/bin/env python3
"""PC controller for separately approved stage/boot/verify/one-visit phases.
--check is offline. No phase advances to the next phase automatically.
"""
import argparse
import datetime
import hashlib
import importlib.util
import io
import json
import re
from pathlib import Path
import subprocess
import tarfile

TOOLS = Path(__file__).resolve().parent
PROJECT = TOOLS.parents[2]
BUNDLE = PROJECT / 'scratchpad/out/awdl-offchannel-recovery-20261113'
STAGE = '/opt/awdl-offchannel-0016'
MODULE = 'wlan_awdl_offchannel_0016.stripped.ko'
EXPECTED = {
    MODULE: 'b107d306a69f359c04230df66ca39ac9e3bd2e8214aaa1d83423d9e3ca412c55',
    'awdl-visit-capture': 'e023fc4badf3a182611e83bf56fcc3d28b326f53ec94e574bc8fdc07e674a3c4',
}


def files(retry=False, stock_wake=False, baseline_diagnostic=False, monitor_control=False, return_observation=False, observation_run=1):
    paths = {name: BUNDLE/name for name in EXPECTED}
    paths.update({
        'awdl-single-visit.sh': TOOLS/'awdl-single-visit.sh',
        'boot-test-rollback.sh': TOOLS/'boot-test-rollback.sh',
        'airdrop-boot-test-rollback.service': TOOLS.parent/'kernel/airdrop-boot-test-rollback.service',
    })
    result = {name: path.read_bytes() for name, path in paths.items()}
    if retry or stock_wake or baseline_diagnostic or monitor_control or return_observation:
        suffix = '-return-observation' if return_observation else '-monitor-control' if monitor_control else '-v1r4' if baseline_diagnostic else '-v1r3' if stock_wake else '-v1r2'
        if (return_observation or monitor_control) and observation_run > 1:
            suffix += f'-{observation_run}'
        result['awdl-single-visit.sh'] = result['awdl-single-visit.sh'].replace(
            f'p={STAGE}\n'.encode(), f'p={STAGE}{suffix}\n'.encode())
    if stock_wake or baseline_diagnostic or monitor_control or return_observation:
        result['awdl-single-visit.sh'] = result['awdl-single-visit.sh'].replace(
            b'stock_wake_diagnostic=0\n',
            b'stock_wake_diagnostic=2\n' if baseline_diagnostic or monitor_control or return_observation else b'stock_wake_diagnostic=1\n')
    if monitor_control:
        result['awdl-single-visit.sh'] = result['awdl-single-visit.sh'].replace(
            b'monitor_control=0\n', b'monitor_control=1\n')
    for name, digest in EXPECTED.items():
        if hashlib.sha256(result[name]).hexdigest() != digest:
            raise ValueError(f'Candidate hash changed: {name}')
    result['SHA256SUMS'] = ''.join(
        f'{hashlib.sha256(data).hexdigest()}  {name}\n'
        for name, data in result.items()).encode()
    return result


def archive(contents):
    output = io.BytesIO()
    with tarfile.open(fileobj=output, mode='w') as tar:
        for name, data in contents.items():
            entry = tarfile.TarInfo(name)
            entry.size = len(data)
            entry.mode = 0o755 if name.endswith('.sh') or name in ('awdl-visit-capture', 'owlyd', 'mediashare-airdropd') else 0o600
            tar.addfile(entry, io.BytesIO(data))
    return output.getvalue()


def check():
    for contents in (files(), files(stock_wake=True), files(baseline_diagnostic=True), files(monitor_control=True), files(return_observation=True)):
        subprocess.run(['sh', '-n'], input=contents['awdl-single-visit.sh'], check=True)
    subprocess.run(['python3', '-m', 'unittest', 'discover', '-s', str(TOOLS/'tests'),
                    '-p', 'test_single_visit.py'], check=True)
    print('PC PASS: candidate hashes, shell syntax and controller failure-path checks. No phone access.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--phase', choices=['stage', 'boot', 'verify', 'visit', 'collect'])
    parser.add_argument('--approved', action='store_true', help='Only after approval for this exact phase')
    parser.add_argument('--retry-stage', action='store_true',
                        help='Fresh v1r2 stage on already verified 0016; preserves first-attempt evidence')
    parser.add_argument('--stock-wake-diagnostic', action='store_true',
                        help='Separately approved v1r3: record only the exact reviewed stock wake message')
    parser.add_argument('--baseline-diagnostic', action='store_true',
                        help='Separately approved v1r4: exact wake message and exact timer warning 1..16ms late')
    parser.add_argument('--monitor-control', action='store_true',
                        help='Separately approved control: same monitor setup, off-channel permission disabled, no op4')
    parser.add_argument('--return-observation', action='store_true',
                        help='Separately approved single-visit comparison with Mac capture on router channel36')
    parser.add_argument('--observation-run', type=int, choices=[1, 2, 3, 4], default=1,
                        help='Fresh observed-visit/control evidence; runs3/4 are monitor-only')
    parser.add_argument('--usb', default='enxba369ab36e0c')
    args = parser.parse_args()
    if args.check:
        check()
        return
    if not args.phase or not args.approved:
        parser.error('No device action selected: use --check, or obtain phase approval first')
    if (args.retry_stage or args.stock_wake_diagnostic or args.baseline_diagnostic or args.monitor_control or args.return_observation) and args.phase in ('boot', 'verify'):
        parser.error('Retry stage permits only stage/visit/collect; no boot or installation')
    if sum((args.retry_stage, args.stock_wake_diagnostic, args.baseline_diagnostic, args.monitor_control, args.return_observation)) > 1:
        parser.error('Choose only one trial stage/policy')
    if args.observation_run != 1 and not (args.return_observation or args.monitor_control):
        parser.error('Observation run2 requires --return-observation or --monitor-control')
    if args.observation_run >= 3 and not args.monitor_control:
        parser.error('Observation runs3/4 require --monitor-control')
    stage = STAGE + ('-return-observation' if args.return_observation else '-monitor-control' if args.monitor_control else '-v1r4' if args.baseline_diagnostic else '-v1r3' if args.stock_wake_diagnostic else '-v1r2' if args.retry_stage else '')
    if (args.return_observation or args.monitor_control) and args.observation_run > 1:
        stage += f'-{args.observation_run}'
    contents = files(args.retry_stage, args.stock_wake_diagnostic, args.baseline_diagnostic, args.monitor_control, args.return_observation, args.observation_run)
    spec = importlib.util.spec_from_file_location('usb', TOOLS/'collect-awdl-readonly.py')
    usb = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(usb)
    if not usb.usb_name(args.usb):
        parser.error('USB interface must be enx followed by 12 hex digits')
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ')
    output = PROJECT/'scratchpad/out'/f'awdl-visit-{args.phase}-{stamp}'
    output.mkdir()
    (output/'controller.sh').write_bytes(contents['awdl-single-visit.sh'])
    (output/'controller.py').write_bytes(Path(__file__).read_bytes())

    def remote(label, command, data=None, timeout=45, allow_disconnect=False):
        started = datetime.datetime.now(datetime.timezone.utc).isoformat()
        try:
            result = subprocess.run(usb.ssh(args.usb)+[command], input=data,
                                    capture_output=True, timeout=timeout)
        except subprocess.TimeoutExpired as error:
            (output/(label+'.stdout')).write_bytes(error.stdout or b'')
            (output/(label+'.stderr')).write_bytes(error.stderr or b'')
            (output/(label+'.json')).write_text(json.dumps(dict(started=started,
                ended=datetime.datetime.now(datetime.timezone.utc).isoformat(),
                returncode=124, timed_out=True), indent=2)+'\n')
            raise RuntimeError(f'Transport timed out; do not repeat phase. Evidence: {output}') from error
        (output/(label+'.stdout')).write_bytes(result.stdout)
        (output/(label+'.stderr')).write_bytes(result.stderr)
        (output/(label+'.json')).write_text(json.dumps(dict(started=started,
            ended=datetime.datetime.now(datetime.timezone.utc).isoformat(),
            returncode=result.returncode), indent=2)+'\n')
        if result.returncode and not (allow_disconnect and result.returncode == 255):
            raise RuntimeError(f'{label} refused/failed ({result.returncode}); inspect {output}')
        return result.stdout

    print('Evidence:', output, flush=True)
    if args.phase not in ('stage', 'collect'):
        remote('controller-hashes', f'cd {stage} && sha256sum -c -', contents['SHA256SUMS'])
    if args.phase == 'stage':
        baseline = 'baseline-loaded' if args.retry_stage or args.stock_wake_diagnostic or args.baseline_diagnostic or args.monitor_control or args.return_observation else 'baseline'
        remote('baseline', f'sh -s -- {baseline} --approved', contents['awdl-single-visit.sh'])
        remote('stage-create', f'mkdir {stage}')
        remote('upload', f'tar -C {stage} -xf -', archive(contents), timeout=90)
        remote('stage-hashes', f'cd {stage} && sha256sum -c SHA256SUMS')
        print('STAGED ONLY: no module installed or radio session started.')
    elif args.phase == 'visit':
        # A local process owns cleanup even if USB/this PC disappears. mkdir is the one-shot gate.
        remote('launch', f'''set -eu
test ! -e {stage}/visit
mkdir {stage}/visit-launched
nohup sh -c 'sh {stage}/awdl-single-visit.sh visit --approved; rc=$?; echo "$rc" > {stage}/visit-exit' > {stage}/visit-controller.log 2>&1 < /dev/null &
''')
        print(('Monitor-only control launched.' if args.monitor_control else 'One local visit launched.')
              + ' Collect evidence after cleanup; do not launch again.')
    elif args.phase == 'collect':
        # No extraction of device-controlled archive paths on the PC.
        names = ['visit-exit', 'visit-controller.log', 'visit/collector.txt',
                     'visit/visit.raw', 'visit/dmesg-before.txt', 'visit/dmesg-after.txt',
                 'visit/services-before.txt', 'visit/radio.toml', 'visit/known-stock-wake.txt']
        if args.baseline_diagnostic or args.monitor_control or args.return_observation:
            names.append('visit/known-timer-lateness.txt')
        for name in names:
            remote(name.replace('/', '-'), f'cat {stage}/{name}')
        raw = output/'visit-visit.raw.stdout'
        decoded = subprocess.run(['python3', str(TOOLS/'decode-awdl-visit.py'), str(raw)],
                                 capture_output=True)
        (output/'decoded.jsonl').write_bytes(decoded.stdout)
        (output/'decode-summary.json').write_bytes(decoded.stderr)
        if decoded.returncode or (output/'visit-exit.stdout').read_text().strip() != '0':
            raise RuntimeError(f'Visit or capture failed; no RF PASS. Inspect {output}')
        events = [json.loads(line) for line in decoded.stdout.splitlines()
                  if json.loads(line).get('kind') == 'channel_event']
        if args.monitor_control:
            if events:
                raise RuntimeError('Unexpected channel event in monitor-only control; not a PASS')
            print('MONITOR CONTROL: clean completion with no channel events; review traffic/diagnostics.')
            return
        ready = re.findall(r'^READY boottime_ns=(\d+) seconds=5$',
                           (output/'visit-collector.txt.stdout').read_text(), re.MULTILINE)
        if len(ready) != 1 or not valid_events(events, int(ready[0])):
            raise RuntimeError('Missing/mismatched one arrival and natural return; not a PASS')
        print('HOST EVIDENCE COMPLETE: one arrival/return pair; inspect diagnostics and gateway logs. RF return is inferred.')
    else:
        phase = {'boot': 'arm', 'verify': 'verify'}[args.phase]
        remote(args.phase, f'sh {stage}/awdl-single-visit.sh {phase} --approved', timeout=90,
               allow_disconnect=args.phase == 'boot')
        print('Boot requested; loaded identity unverified.' if args.phase == 'boot' else 'Boot verification finished.')
        print('No following phase authorized.')


def valid_events(events, ready_ns):
    return (len(events) == 2 and [x.get('event') for x in events] == ['arrived', 'returned']
            and all(x.get('channel') == 44 and x.get('dwell_ms') == 20 for x in events)
            and 0 < ready_ns <= events[0].get('boottime_ns', 0)
            < events[1].get('boottime_ns', 0) <= ready_ns+5_000_000_000)


if __name__ == '__main__':
    main()
