#!/usr/bin/env python3
"""Compare actual old/new timer function state; only empty-root log level differs."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('old', type=Path)
p.add_argument('new', type=Path)
a = p.parse_args()
outputs = []
with tempfile.TemporaryDirectory(prefix='awdl-empty-timer-') as work:
    work = Path(work)
    for name, tree in [('old', a.old), ('new', a.new)]:
        source = (tree / 'mgmt/cnm_timer.c').read_text()
        start = source.index('void cnmTimerStartTimerList(')
        end = source.index('\n#if CFG_SUPPORT_HRTIMER', start)
        (work / 'timer-function.h').write_text(source[start:end])
        cmd = ['cc', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
               '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
               '-I' + str(work), str(Path(__file__).with_name('test_empty_timer.c')),
               '-o', str(work / 'test')]
        if name == 'new':
            cmd.insert(1, '-DEXPECT_EMPTY_INFO')
        subprocess.run(cmd, check=True)
        result = subprocess.run([str(work / 'test')], capture_output=True, text=True,
                                check=True, env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'})
        print(name, result.stderr.strip())
        outputs.append(result.stdout)
    assert outputs[0] == outputs[1], 'Timer state/scheduling/flag behavior changed'
print('PASS: actual timer state traces identical; only stale empty-root diagnostic changes')
