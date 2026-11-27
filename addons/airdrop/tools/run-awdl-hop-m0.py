#!/usr/bin/env python3
"""PC controller for M0 of the off-channel hopping design (visits with the Mac present).

M0 asks one question: does the phone, associated to its router on channel 36, hear the
Mac's AWDL frames on channel 44 during short bounded visits? It runs, on driver 0032
as installed (no install, no reboot, no module load, no router change):
  visit window    op2 session with visits allowed, 28 requests of 100 ms to channel 44,
                  one per second (not aligned to the Mac), 10/s ping to the gateway
                  (defaults; M0b sweeps set --dwell-ms, --interval-ms, --visits, see --help)
  control window  same window and ping, visits off (no op4)

The Mac's AirDrop window (Finder > AirDrop) must be open before the run phase. The owner
opens it; this tool does not touch the Mac. A 'no frame heard' result is a valid FAIL,
not an error.

--check is offline. Device phases need --phase, --approved and --usb; none starts the next:
  stage    baseline check, create /opt/awdl-hop-m0, upload the tools (nothing run)
  run      launch the detached phone-side run (own cleanup trap); about 90 s
  collect  read the evidence back and print the PASS/FAIL summary
--report DIR re-prints the summary from a collected evidence directory (offline).

Services stopped during run and restarted by its cleanup: mediashare-airdropd.service,
owlyd.service (same pattern as the single-visit controller). No D-Bus method call is made;
the only D-Bus access is the read-only 'busctl get-property ... Radio1 State' of owlyd in
the baseline. Vendor commands (vq wlan0 ce7 5e): 03, 05 and 06 status queries, 02 session
start/renew/stop, 04 visit request/cancel.
"""
import argparse
import datetime
import hashlib
import importlib.util
import io
import json
import re
import subprocess
import tarfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
PROJECT = TOOLS.parents[2]
BUNDLE = PROJECT / 'scratchpad/out/awdl-offchannel-recovery-20261113'
STAGE = '/opt/awdl-hop-m0'
SCRIPT = 'awdl-hop-m0.sh'
COLLECTOR = 'awdl-visit-capture'
COLLECTOR_SHA256 = 'e023fc4badf3a182611e83bf56fcc3d28b326f53ec94e574bc8fdc07e674a3c4'
MAC = 'ae:9e:84:5b:46:7d'
OWN_AWDL_MAC = '50:56:a8:07:00:4e'
VISIT_CHANNEL = 44
LOSS_MARGIN_PCT = 1.0
WINDOWS = ('visit', 'control')
DEFAULT_DWELL_MS, DEFAULT_INTERVAL_MS, DEFAULT_VISITS = 100, 1000, 28
CAPTURE_USABLE_MS = 28000  # the collector captures 30 s; the visits must fit in 28 s of it
WINDOW_FILES = ('capture.raw', 'collector.txt', 'requests.tsv', 'status.tsv', 'ping.txt',
                'dmesg-before.txt', 'dmesg-after.txt')
KERNEL_LINES = re.compile(r'awdl|off-?chan|TxAllowed|channel grant|ChPrivilege|remain.on.chan', re.I)


def resolve_params(dwell=DEFAULT_DWELL_MS, interval=DEFAULT_INTERVAL_MS, visits=None):
    """Validate M0b window parameters (same rules as the phone script) and derive the rest.
    visits=None means the default 28, capped to what fits in the collector window."""
    for name, value in (('dwell-ms', dwell), ('interval-ms', interval), ('visits', visits)):
        if value is not None and (isinstance(value, bool) or not isinstance(value, int)):
            raise ValueError(f'{name} must be an integer')
    if not 20 <= dwell <= 250:
        raise ValueError('dwell-ms must be 20..250')
    floor = max(dwell + 150, 250)
    if interval < floor:
        raise ValueError(f'interval-ms must be >= {floor} (max(dwell+150, 250))')
    home = max(dwell, 50)
    if interval - dwell < home:
        raise ValueError(f'interval-ms must leave home time >= {home} ms after the dwell')
    if interval > CAPTURE_USABLE_MS:
        raise ValueError(f'interval-ms must be <= {CAPTURE_USABLE_MS}')
    limit = min(60, CAPTURE_USABLE_MS // interval)
    if visits is None:
        visits = min(DEFAULT_VISITS, limit)
    if not 1 <= visits <= limit:
        raise ValueError(f'visits must be 1..{limit} for interval-ms {interval} (1..60, must fit in 28 s of the 30 s capture)')
    window_ms = visits * interval
    ping_count = (window_ms + 99) // 100 + 20
    wait_ms = max(min(interval - 150, 400), dwell + 100)
    return dict(dwell_ms=dwell, interval_ms=interval, visits=visits, visit_hex='042c00%02x%02x' % (dwell % 256, dwell // 256),
                wait_ms=wait_ms, window_ms=window_ms, ping_count=ping_count)


def parse_params_text(text):
    """Phone-side params.txt (key=value lines) to a dict; ints converted. Empty -> defaults."""
    data = dict(line.split('=', 1) for line in text.splitlines() if '=' in line)
    if not data:
        return resolve_params()
    return {k: (v if k == 'visit_hex' else int(v)) for k, v in data.items()}


def params_lines(params, visit):
    duty = 100.0 * params['dwell_ms'] / params['interval_ms']
    ping = visit['ping']
    loss = 'n/a' if ping['loss_pct'] is None else format(ping['loss_pct'], '.2f')
    mac44 = sum(1 for f in visit['frames'] if f['mac'] and f['channel'] == VISIT_CHANNEL and f['inside_visit'])
    return [f"params: dwell_ms={params['dwell_ms']} interval_ms={params['interval_ms']} visits={params['visits']} "
            f"request={params['visit_hex']} window_ms={params['window_ms']} ping_count={params['ping_count']}",
            f"duty cycle: {duty:.1f}% (dwell {params['dwell_ms']} ms / interval {params['interval_ms']} ms)",
            f"per dwell {params['dwell_ms']} ms / interval {params['interval_ms']} ms: visit-window ping loss {loss}%, "
            f"frames heard on {VISIT_CHANNEL} inside visits = {mac44}"]


def files():
    collector = (BUNDLE / COLLECTOR).read_bytes()
    if hashlib.sha256(collector).hexdigest() != COLLECTOR_SHA256:
        raise ValueError('Collector hash changed')
    result = {COLLECTOR: collector, SCRIPT: (TOOLS / SCRIPT).read_bytes()}
    result['SHA256SUMS'] = ''.join(
        f'{hashlib.sha256(data).hexdigest()}  {name}\n' for name, data in result.items()).encode()
    return result


def archive(contents):
    output = io.BytesIO()
    with tarfile.open(fileobj=output, mode='w') as tar:
        for name, data in contents.items():
            entry = tarfile.TarInfo(name)
            entry.size = len(data)
            entry.mode = 0o755 if name.endswith('.sh') or name == COLLECTOR else 0o600
            tar.addfile(entry, io.BytesIO(data))
    return output.getvalue()


def load_decoder():
    spec = importlib.util.spec_from_file_location('decode_visit', TOOLS / 'decode-awdl-visit.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def is_awdl_action(frame):
    """802.11 management Action frame, vendor-specific category with the Apple AWDL OUI/type."""
    return (len(frame) >= 29 and frame[0] & 0xfc == 0xd0
            and frame[24] == 0x7f and frame[25:28] == b'\x00\x17\xf2' and frame[28] == 8)


def parse_requests(text):
    rows = []
    for line in text.splitlines():
        parts = line.split('\t')
        if len(parts) not in (5, 6):  # 6th column: the driver's ack text (added 19 Nov)
            continue
        rows.append(dict(index=int(parts[0]), request_s=float(parts[1]), done_s=float(parts[2]),
                         rc=int(parts[3]), kind=parts[4], ack=parts[5] if len(parts) == 6 else ''))
    return rows


def parse_ping(text, expected=300):
    if 'icmp_seq=' in text:
        seqs = ({int(m) for m in re.findall(r'icmp_seq=(\d+)', text)}
                - {int(m) for m in re.findall(r'no answer yet for icmp_seq=(\d+)', text)})
    else:  # busybox ping: seq=N counts from 0
        seqs = {int(m) + 1 for m in re.findall(r'\bseq=(\d+)', text)}
    summary = re.search(r'(\d+) packets transmitted, (\d+) (?:packets )?received', text)
    sent, received = (int(summary.group(1)), int(summary.group(2))) if summary else (None, len(seqs))
    if sent is None:
        sent = max(seqs) if seqs else 0
    top = max(sent, max(seqs) if seqs else 0)
    run = best = 0
    for seq in range(1, top + 1):
        run = 0 if seq in seqs else run + 1
        best = max(best, run)
    loss = 100.0 * (sent - received) / sent if sent else None
    return dict(sent=sent, received=received, loss_pct=loss, max_burst=best,
                complete=summary is not None and sent == expected)


def analyze_window(raw, requests_text, ping_text, dmesg_before='', dmesg_after='', ping_count=300):
    decoder_module = load_decoder()
    decoder = decoder_module.Decoder()
    records = decoder.feed(raw)
    clean = decoder.finish()
    events = [r for r in records if r.get('kind') == 'channel_event']
    requests = parse_requests(requests_text)
    # Pair each arrival with the next return/cancel.
    visits = []
    pending = None
    for event in events:
        if event['event'] == 'arrived':
            pending = dict(arrive_ns=event['boottime_ns'], channel=event['channel'],
                           dwell_ms=event['dwell_ms'], return_ns=None, end='open')
            visits.append(pending)
        elif pending and event['event'] in ('returned', 'cancelled'):
            pending['return_ns'] = event['boottime_ns']
            pending['end'] = event['event']
            pending = None
    frames = []
    for record in records:
        if record.get('kind') != 'rx' or record.get('metadata_version') != 2:
            continue
        frame = bytes.fromhex(record['frame_hex'])
        action = is_awdl_action(frame)
        # The Mac changes its AWDL address between sessions, so any AWDL action frame received
        # from another device counts as heard; the known address is kept for the listing only.
        mac = record['source'] == MAC or (action and record['source'] != OWN_AWDL_MAC)
        if not (mac or action):
            continue
        tick = record['boottime_ns']
        inside = None
        for number, visit in enumerate(visits, 1):
            if visit['return_ns'] is not None and visit['arrive_ns'] <= tick <= visit['return_ns']:
                inside = number
                break
        frames.append(dict(boottime_ns=tick, channel=record['channel'], source=record['source'],
                           mac=mac, awdl_action=action, inside_visit=inside, length=len(frame)))
    per_visit = []
    for number, visit in enumerate(visits, 1):
        sent = [r for r in requests if r['kind'] == 'request' and r['request_s'] * 1e9 <= visit['arrive_ns'] + 1e6]
        request = sent[-1] if sent else None
        per_visit.append(dict(
            visit=number, request_s=request['request_s'] if request else None,
            arrive_ns=visit['arrive_ns'], return_ns=visit['return_ns'], end=visit['end'],
            request_to_arrival_ms=(visit['arrive_ns'] - request['request_s'] * 1e9) / 1e6 if request else None,
            arrival_to_return_ms=(visit['return_ns'] - visit['arrive_ns']) / 1e6 if visit['return_ns'] else None,
            channel=visit['channel'], frames=sum(f['inside_visit'] == number for f in frames)))
    before = set(dmesg_before.splitlines())
    kernel = [line for line in dmesg_after.splitlines() if line not in before and KERNEL_LINES.search(line)]
    return dict(decoder_clean=clean, requests=requests, visits=per_visit, frames=frames,
                ping=parse_ping(ping_text, ping_count),
                requested=sum(r['kind'] == 'request' for r in requests),
                refused=sum(r['kind'] == 'refused' for r in requests),
                arrivals=len(visits), returns=sum(v['end'] == 'returned' for v in visits),
                kernel_lines=kernel)


def verdict(visit, control, phone_exit_ok):
    """M0 pass rule (design doc): >=1 complete Mac frame on channel 44 inside a visit,
    phone stays associated, ping loss no worse than control + 1 percentage point."""
    reasons = []
    mac44 = [f for f in visit['frames'] if f['mac'] and f['channel'] == VISIT_CHANNEL and f['inside_visit']]
    if not mac44:
        reasons.append('no complete Mac frame recorded on channel 44 inside a visit')
    if not phone_exit_ok:
        reasons.append('phone-side run aborted, lost association or cleanup not clean')
    if not visit['decoder_clean'] or not control['decoder_clean']:
        reasons.append('ICS capture did not decode cleanly')
    vl, cl = visit['ping']['loss_pct'], control['ping']['loss_pct']
    if vl is None or cl is None:
        reasons.append('ping loss unavailable')
    elif vl > cl + LOSS_MARGIN_PCT:
        reasons.append(f'ping loss {vl:.2f}% worse than control {cl:.2f}% + {LOSS_MARGIN_PCT:g}%')
    return not reasons, reasons, mac44


def summary(evidence, phone):
    params = parse_params_text(phone.get('params', ''))
    pc = params['ping_count']
    visit = analyze_window(evidence['visit/capture.raw'], evidence['visit/requests.tsv'].decode(),
                           evidence['visit/ping.txt'].decode(errors='replace'),
                           evidence['visit/dmesg-before.txt'].decode(errors='replace'),
                           evidence['visit/dmesg-after.txt'].decode(errors='replace'), pc)
    control = analyze_window(evidence['control/capture.raw'], evidence['control/requests.tsv'].decode(),
                             evidence['control/ping.txt'].decode(errors='replace'),
                             evidence['control/dmesg-before.txt'].decode(errors='replace'),
                             evidence['control/dmesg-after.txt'].decode(errors='replace'), pc)
    log = phone.get('log', '')
    exit_ok = (phone.get('exit') == '0' and 'ABORT:' not in log
               and 'HOP_EXIT=0 CLEANUP=0 SAFE=1' in log
               and all(f'WINDOW_END {w} ' in log for w in WINDOWS))
    passed, reasons, mac44 = verdict(visit, control, exit_ok)
    lines = params_lines(params, visit)
    for name, data in (('visit', visit), ('control', control)):
        ping = data['ping']
        lines.append(f"{name}: requests={data['requested']} refused={data['refused']} "
                     f"arrivals={data['arrivals']} returns={data['returns']} "
                     f"ping tx={ping['sent']} rx={ping['received']} loss="
                     f"{'n/a' if ping['loss_pct'] is None else format(ping['loss_pct'], '.2f')}% "
                     f"max_burst={ping['max_burst']} mac_awdl_frames={len(data['frames'])}")
    for v in visit['visits']:
        lines.append('  visit {visit}: request@{request_s}s grant/arrival {request_to_arrival_ms} ms, '
                     'arrival->return {arrival_to_return_ms} ms ({end}) channel {channel} frames {frames}'.format(**{
                         k: ('n/a' if x is None else (round(x, 1) if isinstance(x, float) else x))
                         for k, x in v.items()}))
    for f in visit['frames']:
        lines.append(f"  frame: src={f['source']} channel={f['channel']} mac={f['mac']} "
                     f"awdl_action={f['awdl_action']} inside_visit={f['inside_visit']}")
    lines.append(f"kernel log lines during visit window: {len(visit['kernel_lines'])}")
    lines.extend('  ' + line for line in visit['kernel_lines'][:20])
    lines.append(f"phone-side: exit={phone.get('exit')!r} clean_exit={exit_ok}")
    lines.append(f"M0 {'PASS' if passed else 'FAIL'}: Mac frames on channel 44 inside a visit = {len(mac44)}")
    lines.extend('  reason: ' + r for r in reasons)
    if not mac44:
        lines.append('  (a no-frame result is a valid M0 result, not a tool error)')
    return passed, '\n'.join(lines)


def check():
    contents = files()
    subprocess.run(['sh', '-n'], input=contents[SCRIPT], check=True)
    subprocess.run(['python3', '-m', 'unittest', 'discover', '-s', str(TOOLS / 'tests'),
                    '-p', 'test_hop_m0.py'], check=True)
    print('PC PASS: collector hash, shell syntax, identity/abort/cleanup/analysis checks. No phone access.')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--dwell-ms', type=int, default=DEFAULT_DWELL_MS,
                        help='M0b: visit dwell, 20..250 ms (default 100)')
    parser.add_argument('--interval-ms', type=int, default=DEFAULT_INTERVAL_MS,
                        help='M0b: time between visit requests, >= max(dwell+150, 250) and dwell + max(dwell, 50) ms (default 1000)')
    parser.add_argument('--visits', type=int, default=None,
                        help='M0b: visit count 1..60 and <= floor(28000/interval-ms) so it fits the 30 s capture (default 28, capped)')
    parser.add_argument('--phase', choices=['stage', 'run', 'collect'])
    parser.add_argument('--approved', action='store_true', help='Only after approval for this exact phase')
    parser.add_argument('--usb', help='USB interface enx<12 hex digits>; required for device phases')
    parser.add_argument('--report', type=Path, help='Offline: summarise a collected evidence directory')
    args = parser.parse_args()
    try:
        params = resolve_params(args.dwell_ms, args.interval_ms, args.visits)
    except ValueError as error:
        parser.error(str(error))
    if args.check:
        check()
        return
    if args.report:
        print(summary_from_dir(args.report)[1])
        return
    if not args.phase or not args.approved:
        parser.error('No device action selected: use --check, or obtain phase approval first')
    if not args.usb:
        parser.error('--usb is required for device phases')
    contents = files()
    spec = importlib.util.spec_from_file_location('usb', TOOLS / 'collect-awdl-readonly.py')
    usb = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(usb)
    if not usb.usb_name(args.usb):
        parser.error('USB interface must be enx followed by 12 hex digits')
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ')
    output = PROJECT / 'scratchpad/out' / f'awdl-hop-m0-{args.phase}-{stamp}'
    output.mkdir()
    (output / 'controller.sh').write_bytes(contents[SCRIPT])
    (output / 'controller.py').write_bytes(Path(__file__).read_bytes())

    def remote(label, command, data=None, timeout=45):
        started = datetime.datetime.now(datetime.timezone.utc).isoformat()
        try:
            result = subprocess.run(usb.ssh(args.usb) + [command], input=data,
                                    capture_output=True, timeout=timeout)
        except subprocess.TimeoutExpired as error:
            (output / (label + '.stdout')).write_bytes(error.stdout or b'')
            (output / (label + '.stderr')).write_bytes(error.stderr or b'')
            raise RuntimeError(f'Transport timed out; do not repeat phase. Evidence: {output}') from error
        (output / (label + '.stdout')).write_bytes(result.stdout)
        (output / (label + '.stderr')).write_bytes(result.stderr)
        (output / (label + '.json')).write_text(json.dumps(dict(
            started=started, ended=datetime.datetime.now(datetime.timezone.utc).isoformat(),
            returncode=result.returncode), indent=2) + '\n')
        if result.returncode:
            raise RuntimeError(f'{label} refused/failed ({result.returncode}); inspect {output}')
        return result.stdout

    print('Evidence:', output, flush=True)
    if args.phase == 'stage':
        remote('baseline', 'sh -s -- baseline --approved', contents[SCRIPT])
        remote('stage-create', f'mkdir {STAGE}')
        remote('upload', f'tar -C {STAGE} -xf -', archive(contents), timeout=90)
        remote('stage-hashes', f'cd {STAGE} && sha256sum -c SHA256SUMS')
        print('STAGED ONLY: no radio session started, no service touched.')
    elif args.phase == 'run':
        print('Mac AirDrop window must be open now (owner). Launching.')
        remote('controller-hashes', f'cd {STAGE} && sha256sum -c -', contents['SHA256SUMS'])
        flags = f"--dwell-ms {params['dwell_ms']} --interval-ms {params['interval_ms']} --visits {params['visits']}"
        # A local process owns cleanup even if USB/this PC disappears. mkdir is the one-shot gate.
        remote('launch', f'''set -eu
test ! -e {STAGE}/run-launched
mkdir {STAGE}/run-launched
nohup sh -c 'sh {STAGE}/{SCRIPT} run --approved {flags}; rc=$?; echo "$rc" > {STAGE}/run-exit' > {STAGE}/run-controller.log 2>&1 < /dev/null &
''')
        (output / 'params.json').write_text(json.dumps(params, indent=2) + '\n')
        print('Parameters:', json.dumps(params), flush=True)
        print('Detached run launched (about 90 s). Collect after it ends; do not launch again.')
    else:
        names = ['run-exit', 'run-controller.log', 'run/params.txt', 'run/services-before.txt', 'run/radio.toml']
        names += [f'run/{w}/{f}' for w in WINDOWS for f in WINDOW_FILES]
        for name in names:
            remote(name.replace('/', '-'), f'cat {STAGE}/{name} 2>/dev/null || true')
        passed, text = summary_from_dir(output)
        (output / 'summary.txt').write_text(text + '\n')
        print(text)


def summary_from_dir(folder):
    def read(window, name):
        path = folder / f'run-{window}-{name}.stdout'
        return path.read_bytes() if path.exists() else b''
    evidence = {f'{w}/{f}': read(w, f) for w in WINDOWS for f in WINDOW_FILES}
    phone = dict(exit=(folder / 'run-exit.stdout').read_text().strip() if (folder / 'run-exit.stdout').exists() else None,
                 log=(folder / 'run-controller.log.stdout').read_text(errors='replace')
                 if (folder / 'run-controller.log.stdout').exists() else '',
                 params=(folder / 'run-params.txt.stdout').read_text(errors='replace')
                 if (folder / 'run-params.txt.stdout').exists() else '')
    return summary(evidence, phone)


if __name__ == '__main__':
    main()
