#!/usr/bin/env python3
"""Compile and run the real awdl_amsdu.h parser on the build host.

usage: run-amsdu-tests.py <gen4m tree with include/nic/awdl_amsdu.h>
                          [--rounds N] [--libfuzzer SECONDS]

Always runs the unit vectors, the deterministic mutation fuzzing (N rounds,
default 1000000) and the exhaustive two-sub-frame case under the address and
undefined-behaviour sanitizers. --libfuzzer additionally runs the same entry
point coverage-guided for the given time when clang is available; it is extra
evidence, not a gate. No device access; nothing is loaded or installed.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('tree', type=Path)
ap.add_argument('--rounds', type=int, default=1000000)
ap.add_argument('--libfuzzer', type=int, default=0, metavar='SECONDS')
args = ap.parse_args()
tree = args.tree.resolve()
header = tree / 'include/nic/awdl_amsdu.h'
text = header.read_text()
# The header stays free of kernel dependencies: only the type/string includes.
includes = [l.strip() for l in text.splitlines() if l.startswith('#include')]
assert includes == ['#include <linux/types.h>', '#include <linux/string.h>',
                    '#include <stdbool.h>', '#include <stdint.h>',
                    '#include <string.h>'], includes
for word in ('kmalloc', 'printk', 'DBGLOG', 'SW_RFB', 'ADAPTER', 'skb'):
    assert word not in text, word

flags = ['-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
         '-fno-sanitize-recover=all', '-I' + str(tree / 'include/nic')]
source = str(here / 'test_awdl_amsdu.c')
env = {**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'}
with tempfile.TemporaryDirectory(prefix='awdl-amsdu-') as work:
    work = Path(work)
    exe = work / 'test'
    subprocess.run(['cc', *flags, '-fsanitize=address,undefined', source, '-o', str(exe)],
                   check=True)
    subprocess.run([str(exe), str(args.rounds)], check=True, env=env)

    if args.libfuzzer:
        clang = shutil.which('clang')
        fuzz = work / 'fuzz'
        built = clang and subprocess.run(
            [clang, *flags, '-Wno-unused-function',
             '-fsanitize=fuzzer,address,undefined',
             '-DAWDL_AMSDU_LIBFUZZER', source, '-o', str(fuzz)],
            capture_output=True).returncode == 0
        if not built:
            print('SKIP: coverage-guided run (clang with libFuzzer not available)')
        else:
            corpus = work / 'corpus'
            corpus.mkdir()
            subprocess.run([str(exe), '--seeds', str(corpus)], check=True, env=env)
            result = subprocess.run(
                [str(fuzz), '-max_total_time=%d' % args.libfuzzer, '-max_len=2400',
                 '-print_final_stats=1', str(corpus)], capture_output=True, text=True, env=env)
            stats = [l for l in result.stderr.splitlines() if l.startswith('stat::')]
            if result.returncode:
                print(result.stderr[-3000:])
                sys.exit('FAIL: coverage-guided run found a fault')
            print('PASS: coverage-guided run, %d s, no fault (%s)' % (
                args.libfuzzer, ', '.join(s.replace('stat::', '').replace(' ', '')
                                          for s in stats[:2])))
