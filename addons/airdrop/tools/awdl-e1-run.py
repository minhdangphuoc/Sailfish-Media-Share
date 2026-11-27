#!/usr/bin/env python3
"""One receive experiment on the phone over the USB SSH endpoint, then collect evidence.

kind e1: stop the two services, open the ICS reader, start the RF receive-only role (op6),
         run the numbered UDP probe through the router, stop the role, restart the services.
kind e0: monitor-off control (census-only epoch, no RF role).
The phone-side script owns its cleanup, so a lost USB link still ends the role and restarts
the services. Retries a refused RF start up to 3 times. Needs the staged tools in
/opt/awdl-census-0028/bin (awdl-data-probe-size, awdl-visit-capture, awdl-census-ctl).

usage: awdl-e1-run.py IFACE KIND TAG PORT [--size N] [--flags HH] [--count N] [--burst N]
                      [--lease HH] [--build-id HEX40]
"""
import argparse
import hashlib
import importlib.util
from pathlib import Path
import re
import secrets
import subprocess
import time

ROOT = Path(__file__).resolve().parents[3]
TOOLS = ROOT / 'addons/airdrop/tools'
TEMPLATE = ROOT / 'scratchpad/out/awdl-census-e1-20261117T100922Z/e1.sh'
OLD_NOTE = '26b97bb5b622dac6e06d4485a5dce4834d0413c9'
STAGE = '/opt/awdl-census-0028'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('iface'); ap.add_argument('kind', choices=['e1', 'e0'])
    ap.add_argument('tag'); ap.add_argument('port')
    ap.add_argument('--size', default='512'); ap.add_argument('--flags', default='00')
    ap.add_argument('--count', default='50'); ap.add_argument('--burst', default='4')
    ap.add_argument('--lease', default='1e')
    ap.add_argument('--any-geometry', action='store_true',
                    help='do not require the validated 36/80 query bytes; log the reported geometry instead (other channels)')
    ap.add_argument('--build-id', default='5a4446a26c3b064dd87cf5eb47e43d3fe1b94d8e')
    a = ap.parse_args()
    spec = importlib.util.spec_from_file_location('u', TOOLS / 'collect-awdl-readonly.py')
    u = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(u)
    if not u.usb_name(a.iface):
        ap.error('interface must be enx plus 12 hex digits')

    def ssh(cmd, inp=None, t=60):
        r = subprocess.run(u.ssh(a.iface) + [cmd], input=inp, capture_output=True, timeout=t)
        return r.returncode, r.stdout, r.stderr.decode()[:200]

    out = ROOT / f'scratchpad/out/awdl-e1-{a.tag}'
    out.mkdir()
    token = secrets.token_hex(8)
    probe = ('"$B/awdl-data-probe-size" $PEER $PORT $TOKEN ' + a.count + ' 200 wlan0 ' + a.burst
             + ' ' + a.size)
    if a.kind == 'e1':
        sc = TEMPLATE.read_text()
        sc = re.sub(r'TOKEN=[0-9a-f]{16}', 'TOKEN=' + token, sc)
        sc = sc.replace('"$B/awdl-data-probe" $PEER $PORT $TOKEN 50 200 wlan0 4', probe)
        sc = sc.replace('d=$p/e1;', f'd=$p/{a.tag};').replace('PORT=41497', f'PORT={a.port}')
        sc = sc.replace(OLD_NOTE, a.build_id)
        sc = sc.replace('dmesg > "$d/dmesg-before.txt"', 'iw dev wlan0 link | head -5\ndmesg > "$d/dmesg-before.txt"', 1)
        if a.any_geometry:
            geom = ' && test "$(printf %s "$hex" | cut -c25-56)" = 00022401012a00000000010000000000'
            assert geom in sc
            sc = sc.replace(geom, ' && echo "RF_QUERY_GEOMETRY=$(printf %s "$hex" | cut -c25-56)"', 1)
        sc = sc.replace('send 06011e0100 || { status=7; exit 7; }',
                        f'n=0; until send 0601{a.lease}01{a.flags}; do n=$((n+1)); '
                        'test "$n" -lt 4 || { status=7; exit 7; }; sleep 2; done')
    else:
        sc = f'''set -u
d={STAGE}/{a.tag}; mkdir "$d" || exit 9; B={STAGE}/bin
dmesg > $d/dmesg-before.txt
$B/awdl-census-ctl start 40; echo ctl_start=$?
$B/awdl-data-probe-size 192.168.31.239 {a.port} {token} {a.count} 200 wlan0 {a.burst} {a.size} > $d/e1-probe.jsonl; echo probe_rc=$?
$B/awdl-census-ctl stop; echo ctl_stop=$?
dmesg > $d/dmesg-after.txt; echo 0 > $d/exit
'''
    subprocess.run(['sh', '-n'], input=sc.encode(), check=True)
    (out / 'run.sh').write_text(sc)
    srv = subprocess.Popen(['python3', str(TOOLS / 'awdl-data-echo.py'), '--bind', '192.168.31.239',
                            '--port', a.port, '--token', token, '--seconds', '120',
                            '--size', a.size], stdout=open(out / 'e1-server.jsonl', 'wb'),
                           stderr=open(out / 'srv.err', 'wb'))
    time.sleep(2)
    data = sc.encode()
    name = f'{STAGE}/{a.tag}.sh'
    got = ssh(f'cat > {name}; sha256sum {name}', data)[1].split()[0].decode()
    assert got == hashlib.sha256(data).hexdigest(), 'upload hash mismatch'
    ssh(f'nohup sh {name} > {name}.nohup 2>&1 < /dev/null &')
    exit_code = None
    for _ in range(60):
        time.sleep(3)
        try:
            text = ssh(f'cat {STAGE}/{a.tag}/exit 2>/dev/null', t=20)[1].decode().strip()
        except Exception:
            continue
        if text:
            exit_code = text
            break
    srv.terminate()
    for n in ['e1.log', 'e1-probe.jsonl', 'rxonly.raw', 'dmesg-before.txt', 'dmesg-after.txt']:
        (out / n).write_bytes(ssh(f'cat {STAGE}/{a.tag}/{n} 2>/dev/null', t=90)[1])
    before = (out / 'dmesg-before.txt').read_text(errors='replace').splitlines()
    after = (out / 'dmesg-after.txt').read_text(errors='replace').splitlines()
    new = after[len(before):] if after[:len(before)] == before else [l for l in after if l not in set(before)]
    (out / 'e1-dmesg-new.txt').write_text('\n'.join(new) + '\n')
    summary = [l for l in (out / 'e1-probe.jsonl').read_text().splitlines() if '"summary"' in l]
    print(a.tag, a.kind, 'exit', exit_code, '| probe:', summary[-1][:300] if summary else None)
    for l in new:
        if 'AWDL amsdu end' in l or 'AWDL pn end' in l or 'AWDL census end' in l:
            print(l.split(')', 1)[-1][:420])
    for l in new:
        if 'AWDL RF geometry' in l or 'AWDL RF snapshot' in l:
            print(l.split(')', 1)[-1][:200])
    log = (out / 'e1.log').read_text(errors='replace')
    for l in log.splitlines():
        if 'freq:' in l or 'RF_QUERY_GEOMETRY' in l:
            print(' ', l.strip()[:80]); 
    print('bub', sum('Bub Timeout' in l for l in new), 'seg', sum('Skip Segmented' in l for l in new),
          'bad', sum(bool(re.search('BUG:|Kernel panic|assert', l)) for l in new))


if __name__ == '__main__':
    main()
