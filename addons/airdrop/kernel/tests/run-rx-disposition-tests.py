#!/usr/bin/env python3
"""Extract actual pending-ahead disposal functions and test host-delivery decisions offline."""
import argparse
import os
import re
import subprocess
import tempfile
from pathlib import Path


def function(source,name):
    match=re.search(r'(?m)^(?:static )?(?:void|u_int8_t) '+re.escape(name)+r'\([^;{}]*\)\s*\{',source)
    if not match:
        raise ValueError('Missing definition: '+name)
    opening=source.index('{',match.start())
    depth=1
    end=opening+1
    while depth:
        if source[end]=='{': depth+=1
        if source[end]=='}': depth-=1
        end+=1
    return source[match.start():end]+'\n'


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('tree',type=Path)
    args=p.parse_args()
    source=(args.tree/'nic/que_mgt.c').read_text()
    names=['qmPopOutReorderPkt','paDropDup','paDiscard','paRollback']
    with tempfile.TemporaryDirectory(prefix='awdl-rx-disposition-') as folder:
        path=Path(folder)
        (path/'disposition.h').write_text('\n'.join(function(source,name) for name in names))
        subprocess.run(['cc','-std=gnu11','-O1','-g','-Wall','-Wextra','-Werror','-Wno-unused-parameter',
                        '-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+folder,
                        str(Path(__file__).with_name('test_awdl_rx_disposition.c')),'-o',str(path/'test')],check=True)
        subprocess.run([str(path/'test')],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})


if __name__=='__main__':
    main()
