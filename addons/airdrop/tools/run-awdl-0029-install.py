#!/usr/bin/env python3
"""PC controller for the 0029 raw A-MSDU module install. One phase per invocation.

--check is offline and never contacts the phone. Every device phase needs
--phase NAME --approved after the owner approved that exact phase:

  preflight  read-only state check
  stage      create /opt/awdl-census-0028 and upload candidate + tools (nothing installed)
  install    atomic on-disk module swap (old module kept; no reboot)
  reboot     one normal reboot request
  verify     read-only check of the new boot
  restore    put the saved 0028 module back on disk (no reboot)

No phase starts the next one, and nothing here unloads or loads a module.
"""
import argparse
import datetime
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import subprocess
import tarfile

TOOLS = Path(__file__).resolve().parent
PROJECT = TOOLS.parents[2]
BUNDLE = PROJECT / 'scratchpad/out/awdl-fix-0029-20261117'
STAGE = '/opt/awdl-fix-0029'
EXPECTED = {
    'candidate.ko': ('wlan_awdl_fix_0029.stripped.ko',
                     'b103ec5027c63bc0f54ac90691ad3a90274150bbe8dafd3d2e4b9f3f7bbc6fca'),
}
PHASES = ['preflight', 'stage', 'install', 'reboot', 'verify', 'restore']


def files():
    result = {}
    for name, (source, digest) in EXPECTED.items():
        data = (BUNDLE / source).read_bytes()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f'Candidate hash changed: {name}')
        result[name] = data
    result['awdl-0029-install.sh'] = (TOOLS / 'awdl-0029-install.sh').read_bytes()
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
            entry.mode = 0o755 if name.endswith('.sh') else 0o600
            tar.addfile(entry, io.BytesIO(data))
    return output.getvalue()


def check():
    contents = files()
    subprocess.run(['sh', '-n'], input=contents['awdl-0029-install.sh'], check=True)
    subprocess.run(['python3', '-m', 'unittest', 'discover', '-s', str(TOOLS / 'tests'),
                    '-p', 'test_0029_install.py'], check=True)
    print('PC PASS: candidate hashes, shell syntax and controller gate checks. No phone access.')


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--phase', choices=PHASES)
    parser.add_argument('--approved', action='store_true',
                        help='Only after the owner approved this exact phase')
    parser.add_argument('--usb', default=None, required=False)
    args = parser.parse_args(argv)
    if args.check:
        check()
        return 0
    if not args.phase or not args.approved:
        parser.error('No device action selected: use --check, or obtain phase approval first')
    contents = files()
    spec = importlib.util.spec_from_file_location('usb', TOOLS / 'collect-awdl-readonly.py')
    usb = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(usb)
    if not usb.usb_name(args.usb):
        parser.error('USB interface must be enx followed by 12 hex digits')
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ')
    output = PROJECT / 'scratchpad/out' / f'awdl-0029-install-{args.phase}-{stamp}'
    output.mkdir()
    (output / 'controller.py').write_bytes(Path(__file__).read_bytes())
    (output / 'device.sh').write_bytes(contents['awdl-0029-install.sh'])

    def remote(label, command, data=None, timeout=60, allow_disconnect=False):
        started = datetime.datetime.now(datetime.timezone.utc).isoformat()
        try:
            result = subprocess.run(usb.ssh(args.usb) + [command], input=data,
                                    capture_output=True, timeout=timeout)
        except subprocess.TimeoutExpired as error:
            (output / (label + '.stdout')).write_bytes(error.stdout or b'')
            (output / (label + '.stderr')).write_bytes(error.stderr or b'')
            raise RuntimeError(f'Transport timed out; do not repeat the phase. Evidence: {output}') from error
        (output / (label + '.stdout')).write_bytes(result.stdout)
        (output / (label + '.stderr')).write_bytes(result.stderr)
        (output / (label + '.json')).write_text(json.dumps(dict(
            started=started, ended=datetime.datetime.now(datetime.timezone.utc).isoformat(),
            returncode=result.returncode), indent=2) + '\n')
        if result.returncode and not (allow_disconnect and result.returncode == 255):
            raise RuntimeError(f'{label} refused/failed ({result.returncode}); inspect {output}')
        return result.stdout

    print('Evidence:', output, flush=True)
    script = f'sh {STAGE}/awdl-0029-install.sh'
    if args.phase == 'preflight':
        remote('preflight', 'sh -s -- preflight --approved', contents['awdl-0029-install.sh'])
    elif args.phase == 'stage':
        remote('stage-create', f'mkdir {STAGE}')
        remote('upload', f'tar -C {STAGE} -xf -', archive(contents), timeout=120)
        remote('stage-hashes', f'cd {STAGE} && sha256sum -c SHA256SUMS')
        print('STAGED ONLY: no module installed, nothing loaded, no radio action.')
    elif args.phase == 'reboot':
        remote('staged-hashes', f'cd {STAGE} && sha256sum -c SHA256SUMS')
        remote('reboot-request', "nohup sh -c 'sleep 2; sync; systemctl reboot' >/dev/null 2>&1 &",
               allow_disconnect=True)
        print('Reboot requested; loaded identity unverified. No following phase authorized.')
    else:
        remote('staged-hashes', f'cd {STAGE} && sha256sum -c SHA256SUMS')
        remote(args.phase, f'{script} {args.phase} --approved')
        print(f'{args.phase} finished. No following phase authorized.')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
