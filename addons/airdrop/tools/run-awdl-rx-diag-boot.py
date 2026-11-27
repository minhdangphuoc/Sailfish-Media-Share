#!/usr/bin/env python3
"""Guarded boot only for0018. --check is PC-only; each device phase needs approval."""
import argparse
import hashlib
import importlib.util
from pathlib import Path
import subprocess
import sys

HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('visit_boot',HERE/'run-awdl-single-visit.py')
base=importlib.util.module_from_spec(spec)
spec.loader.exec_module(base)
base.BUNDLE=base.PROJECT/'scratchpad/out/awdl-rx-diagnostic-0018-20261113'
base.STAGE='/opt/awdl-rx-diagnostic-0018'
base.MODULE='wlan_awdl_rx_diagnostic_0018.stripped.ko'
base.EXPECTED={base.MODULE:'1c8a5e830043fff5894b698790700c3b6b2a5a015d99f41e87fc5d088ef53225',
               'awdl-visit-capture':'e023fc4badf3a182611e83bf56fcc3d28b326f53ec94e574bc8fdc07e674a3c4'}
original_files=base.files


def files(*flags):
    if any(flags[:5]) or (len(flags)>5 and flags[5]!=1):
        raise ValueError('0018 boot preparation cannot launch a radio trial')
    result=original_files()
    script=result['awdl-single-visit.sh'].decode()
    replacements={
        'p=/opt/awdl-offchannel-0016\n':f'p={base.STAGE}\n',
        'candidate=b107d306a69f359c04230df66ca39ac9e3bd2e8214aaa1d83423d9e3ca412c55':
            'candidate='+base.EXPECTED[base.MODULE],
        'oldnote=040000001400000003000000474e5500c5cd31a688004719420b44f8d9b416d9eff8c208':
            'oldnote=040000001400000003000000474e5500b8daff2be6415ab8fbe5475190210d39792e5a90',
        'newnote=040000001400000003000000474e55008788487bc6fc0064ebdcc61af6cbf511d7cec598':
            'newnote=040000001400000003000000474e5500bae9b11cac07f6097b3c090155b50cfa43e5a76e',
        'wlan_awdl_offchannel_0016.stripped.ko':base.MODULE,
        'test "${#hex}" = 56':'test "${#hex}" = "${3:-56}"',
    }
    # Replace the notes simultaneously: the expected previous note equals the old new-note.
    lines=script.splitlines(keepends=True)
    for i,line in enumerate(lines):
        for old,new in replacements.items():
            if old in line:
                lines[i]=line.replace(old,new)
                break
    script=''.join(lines)
    start=script.index('\n visit)\n')
    end=script.index('\n  ;;',start)+len('\n  ;;')
    script=script[:start]+script[end:]
    marker="  echo 'BOOT_PASS:"
    assert script.count(marker)==1
    query='''  query 0602000000 2c00040001 88
  test "$(printf %s "$hex" | cut -c11-12)" = 00
  test "$(printf %s "$hex" | cut -c21-22)" = 00
'''
    script=script.replace(marker,query+marker,1)
    result['awdl-single-visit.sh']=script.encode()
    result['SHA256SUMS']=''.join(f'{hashlib.sha256(data).hexdigest()}  {name}\n'
        for name,data in result.items() if name!='SHA256SUMS').encode()
    return result


def check():
    script=files()['awdl-single-visit.sh']
    subprocess.run(['sh','-n'],input=script,check=True)
    assert b'p=/opt/awdl-rx-diagnostic-0018\n' in script
    assert b'candidate=1c8a5e830043fff5894b698790700c3b6b2a5a015d99f41e87fc5d088ef53225' in script
    assert b'oldnote=040000001400000003000000474e5500b8daff2be6415ab8fbe5475190210d39792e5a90' in script
    assert b'newnote=040000001400000003000000474e5500bae9b11cac07f6097b3c090155b50cfa43e5a76e' in script
    verify=script.decode().split('\n verify)\n',1)[1].split('\n  ;;',1)[0]
    assert verify.index('systemctl stop "$unit"') < verify.index('query 0602000000')
    assert '0601030200' not in verify
    assert b'\n visit)\n' not in script
    print('PC PASS:0018/previous identities, working-disk fallback, guarded boot order and read-only op6 query; no phone access')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    parser.add_argument('--phase',choices=['stage','boot','verify'])
    parser.add_argument('--approved',action='store_true')
    parser.add_argument('--usb',default='enx667d9c3a5e22')
    args=parser.parse_args()
    check()
    if args.check:return
    if not args.phase or not args.approved:
        parser.error('Obtain approval for this phase first; --check never contacts the phone')
    base.files=files
    sys.argv=[str(Path(__file__)), '--phase',args.phase,'--approved','--usb',args.usb]
    base.main()


if __name__=='__main__':main()
