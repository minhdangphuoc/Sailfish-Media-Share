#!/usr/bin/env python3
"""Guarded boot only for0019 over retained0018. --check is offline; device phases require approval."""
import argparse
import hashlib
import importlib.util
import subprocess
import sys
from pathlib import Path

HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('diag_boot',HERE/'run-awdl-rx-diag-boot.py')
previous=importlib.util.module_from_spec(spec)
spec.loader.exec_module(previous)
base=previous.base
base.BUNDLE=base.PROJECT/'scratchpad/out/awdl-rx-disposition-0019-20261114'
base.STAGE='/opt/awdl-rx-disposition-0019'
base.MODULE='wlan_awdl_rx_disposition_0019.stripped.ko'
base.EXPECTED={base.MODULE:'86e1516306e5ffcd290b1a6cf132748ca60ee9842c2e5fe3549ab0805d8dd225',
               'awdl-visit-capture':'e023fc4badf3a182611e83bf56fcc3d28b326f53ec94e574bc8fdc07e674a3c4'}


def files(*flags):
    result=previous.files(*flags)
    script=result['awdl-single-visit.sh'].decode()
    lines=[]
    for line in script.splitlines(keepends=True):
        if line.startswith('oldnote='):
            line='oldnote=040000001400000003000000474e5500bae9b11cac07f6097b3c090155b50cfa43e5a76e\n'
        elif line.startswith('newnote='):
            line='newnote=040000001400000003000000474e55006f0b8adbfa43681a9741db19b89354d6b20a00b3\n'
        elif line.startswith('working='):
            line='working=1c8a5e830043fff5894b698790700c3b6b2a5a015d99f41e87fc5d088ef53225\n'
        lines.append(line)
    script=''.join(lines)
    script=script.replace('f0c28be5e971d3ebff33ee532e1a8735813ee5eb37ece5ddd28bcb25b274d145','017b75afaccc9ab6041cc1fe1e6730aca18033ade83c27848261396c61afa8ce')
    script=script.replace('85dcfac7ec6b95a61079488be4bda30c95a229b9424dde70a9d02d8dea1f475a','509b3f78e9d24400a8691d54c7e1ae1a68b286a33fa1489108a4e157e17a00e5')
    needle=' systemctl is-active owlyd.service mediashare-airdropd.service\n'
    assert needle in script
    script=script.replace(needle,' hash /etc/owly/radio.toml ec7ceca8472084e20dc45c82f1efcf4b25873f8f6a88ea8678d5d2563a36fcb4\n'+needle,1)
    script=script.replace('inactive() {','legacy_inactive() {',1)
    script=script.replace('link36() {','''inactive() {
 legacy_inactive || return 1
 query 0602000000 2c00040001 88 || return 1
 test "$(printf %s "$hex" | cut -c11-12)" = 00 &&
 test "$(printf %s "$hex" | cut -c21-22)" = 00
}
link36() {''',1)
    result['awdl-single-visit.sh']=script.encode()
    result['SHA256SUMS']=''.join(f'{hashlib.sha256(data).hexdigest()}  {name}\n' for name,data in result.items() if name!='SHA256SUMS').encode()
    return result


def check():
    script=files()['awdl-single-visit.sh']
    subprocess.run(['sh','-n'],input=script,check=True)
    assert b'p=/opt/awdl-rx-disposition-0019\n' in script
    assert b'working=1c8a5e83' in script and b'candidate=86e15163' in script
    assert b'oldnote=040000001400000003000000474e5500bae9b11c' in script
    assert b'newnote=040000001400000003000000474e55006f0b8adb' in script
    assert b'\n visit)\n' not in script
    assert b'0601030200' not in script
    subprocess.run(['python3','-m','unittest','discover','-s',str(HERE/'tests'),'-p','test_rx_disposition_boot.py'],check=True)
    print('PC boot-controller checks passed; no phone access')


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--check',action='store_true')
    p.add_argument('--phase',choices=['stage','boot','verify'])
    p.add_argument('--approved',action='store_true')
    p.add_argument('--usb',default='enx3a3fafa6fbc0')
    args=p.parse_args()
    if not args.check and (not args.phase or not args.approved):p.error('Explicit approval required for device phase')
    check()
    if args.check:return
    base.files=files
    sys.argv=[str(Path(__file__)),'--phase',args.phase,'--approved','--usb',args.usb]
    base.main()


if __name__=='__main__':main()
