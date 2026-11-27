#!/usr/bin/env python3
"""One temporary scan-recovery experiment. --check is offline; device phases require approval."""
import argparse
import datetime
import hashlib
import importlib.util
import io
import json
import subprocess
import tarfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location('addon_rf', HERE/'run-awdl-addon-rf-test.py')
base = importlib.util.module_from_spec(spec)
spec.loader.exec_module(base)
BUNDLE = base.rf.base.PROJECT/'scratchpad/out/awdl-scan-recovery-20261113'
STAGE = '/opt/awdl-scan-recovery-20261113-r1'


def files():
    meta = json.loads((BUNDLE/'verification.json').read_text())
    binary = (BUNDLE/'mediashare-airdropd').read_bytes()
    if hashlib.sha256(binary).hexdigest() != meta['binary_sha256']:
        raise ValueError('Candidate differs from verified build')
    prefix = base.script().split('case "${1:-}" in\n', 1)[0].replace(base.STAGE, STAGE)
    controller = prefix + (HERE/'awdl-scan-recovery-body.sh').read_text()
    result = {'controller.sh': controller.encode(), 'mediashare-airdropd': binary}
    result['SHA256SUMS'] = ''.join(f'{hashlib.sha256(data).hexdigest()}  {name}\n'
                                 for name, data in result.items()).encode()
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--phase', choices=['stage', 'run', 'collect'])
    parser.add_argument('--approved', action='store_true')
    parser.add_argument('--usb', default='enx3a3fafa6fbc0')
    args = parser.parse_args()
    contents = files()
    if args.check:
        subprocess.run(['sh', '-n'], input=contents['controller.sh'], check=True)
        subprocess.run(['python3', '-m', 'unittest', 'discover', '-s', str(HERE/'tests'),
                        '-p', 'test_scan_recovery.py'], check=True)
        print('PC checks passed; no phone access')
        return
    if not args.phase or not args.approved:
        parser.error('Device phase needs explicit owner approval; --check is offline')
    spec = importlib.util.spec_from_file_location('usb', HERE/'collect-awdl-readonly.py')
    usb = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(usb)
    if not usb.usb_name(args.usb):
        parser.error('Invalid USB interface')
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ')
    out = BUNDLE.parent/f'awdl-scan-recovery-{args.phase}-{stamp}'
    out.mkdir()
    (out/'controller.sh').write_bytes(contents['controller.sh'])

    def remote(label, command, data=None, timeout=60):
        r = subprocess.run(usb.ssh(args.usb)+[command], input=data, capture_output=True, timeout=timeout)
        (out/(label+'.stdout')).write_bytes(r.stdout)
        (out/(label+'.stderr')).write_bytes(r.stderr)
        r.check_returncode()
        return r

    if args.phase == 'stage':
        remote('baseline', 'sh -s -- baseline --approved', contents['controller.sh'])
        buf = io.BytesIO()
        with tarfile.open(fileobj=buf, mode='w') as archive:
            for name, data in contents.items():
                entry = tarfile.TarInfo(name)
                entry.size = len(data)
                entry.mode = 0o700 if name != 'SHA256SUMS' else 0o600
                archive.addfile(entry, io.BytesIO(data))
        remote('upload', f'mkdir {STAGE} && tar -C {STAGE} -xf -', buf.getvalue())
        remote('hashes', f'cd {STAGE} && sha256sum -c SHA256SUMS')
    elif args.phase == 'run':
        remote('hashes', f'cd {STAGE} && sha256sum -c -', contents['SHA256SUMS'])
        remote('launch', f'''set -eu
test ! -e {STAGE}/launched
mkdir {STAGE}/launched
nohup sh -c 'sh {STAGE}/controller.sh run --approved; result=$?; echo "$result" > {STAGE}/exit' > {STAGE}/controller.log 2>&1 < /dev/null &
''')
    else:
        remote('evidence.tar.gz', f'test -f {STAGE}/exit && tar -C {STAGE} -czf - .', timeout=90)
    print(out)


if __name__ == '__main__':
    main()
