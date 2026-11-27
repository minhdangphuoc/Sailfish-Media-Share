#!/usr/bin/env python3
"""Compile and run the real awdl_pn.h (patch 0030) on the build host: golden
sequences, byte order against the driver's own qmRxPNtoU64 (extracted from
nic/que_mgt.c), table rules and a seeded fuzz against a reference model.

usage: run-pn-tests.py <gen4m tree with include/nic/awdl_pn.h>
                       [--events N] [--libfuzzer SECONDS]

No device access; nothing is loaded or installed. --libfuzzer is extra
evidence (clang with libFuzzer needed), not a gate.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('tree', type=Path)
ap.add_argument('--events', type=int, default=10000000)
ap.add_argument('--libfuzzer', type=int, default=0, metavar='SECONDS')
args = ap.parse_args()
tree = args.tree.resolve()
header = tree / 'include/nic/awdl_pn.h'
text = header.read_text()
includes = [l.strip() for l in text.splitlines() if l.startswith('#include')]
assert includes == ['#include <linux/types.h>', '#include <stdbool.h>',
                    '#include <stdint.h>'], includes
for word in ('kmalloc', 'printk', 'DBGLOG', 'SW_RFB', 'ADAPTER', 'spin_lock', 'jiffies'):
    assert word not in text, word


def function(src, name):
    m = re.search(r'^[^\n;{}]*\b' + name + r'\s*\([^;{}]*\)\s*\{', src, re.M)
    assert m, name
    end, depth = m.end(), 1
    while depth:
        depth += (src[end] == '{') - (src[end] == '}')
        end += 1
    return src[m.start():end] + '\n'


que_mgt = (tree / 'nic/que_mgt.c').read_text(errors='replace')
privacy = ''
for rel in ('include/nic/que_mgt.h', 'include/mgmt/privacy.h', 'include/nic/nic_rx.h',
            'include/config.h'):
    privacy += (tree / rel).read_text(errors='replace')
m = re.search(r'^#define[ \t]+CCMPTSCPNNUM[ \t]+(\d+)', privacy, re.M)
assert m, 'CCMPTSCPNNUM'
assert m.group(1) == '6', m.group(1)

flags = ['-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
         '-fno-sanitize-recover=all', '-I' + str(tree / 'include/nic')]
source = str(here / 'test_awdl_pn.c')
env = {**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'}
with tempfile.TemporaryDirectory(prefix='awdl-pn-') as work:
    work = Path(work)
    (work / 'qm-pn.h').write_text('#define CCMPTSCPNNUM %s\n' % m.group(1) +
                                  function(que_mgt, 'qmRxPNtoU64'))
    flags.append('-I' + str(work))
    exe = work / 'test'
    subprocess.run(['cc', *flags, '-fsanitize=address,undefined', source, '-o', str(exe)],
                   check=True)
    subprocess.run([str(exe), str(args.events)], check=True, env=env)
    if args.libfuzzer:
        clang = shutil.which('clang')
        fuzz = work / 'fuzz'
        built = clang and subprocess.run(
            [clang, *flags, '-Wno-unused-function', '-fsanitize=fuzzer,address,undefined',
             '-DAWDL_PN_LIBFUZZER', source, '-o', str(fuzz)],
            capture_output=True).returncode == 0
        if not built:
            print('SKIP: coverage-guided run (clang with libFuzzer not available)')
        else:
            corpus = work / 'corpus'
            corpus.mkdir()
            result = subprocess.run([str(fuzz), '-max_total_time=%d' % args.libfuzzer,
                                     '-max_len=2048', '-print_final_stats=1', str(corpus)],
                                    capture_output=True, text=True, env=env)
            if result.returncode:
                print(result.stderr[-3000:])
                sys.exit('FAIL: coverage-guided run found a fault')
            print('PASS: coverage-guided run, %d s, no fault' % args.libfuzzer)
