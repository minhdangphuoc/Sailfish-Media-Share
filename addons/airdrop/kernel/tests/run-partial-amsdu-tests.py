#!/usr/bin/env python3
"""Replay partial-A-MSDU recovery decisions from the supplied driver source."""
import argparse
import importlib.util
import os
import subprocess
import tempfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tree', type=Path)
    args = parser.parse_args()
    spec = importlib.util.spec_from_file_location(
        'extract', Path(__file__).with_name('run-rx-disposition-tests.py'))
    extract = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(extract)
    source = (args.tree / 'nic/que_mgt.c').read_text()
    names = ['qmPartialAmsduResetState', 'qmPartialAmsduSetDrop',
             'qmPartialAmsduSetPopOut', 'qmDetectPartialAmsdu']
    with tempfile.TemporaryDirectory(prefix='awdl-partial-amsdu-') as folder:
        folder = Path(folder)
        (folder / 'partial.h').write_text('\n'.join(
            extract.function(source, name) for name in names))
        subprocess.run(['cc', '-std=c11', '-O1', '-g', '-Wall', '-Wextra',
                        '-Werror', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all', '-I' + str(folder),
                        str(Path(__file__).with_name('test_partial_amsdu.c')),
                        '-o', str(folder / 'test')], check=True)
        subprocess.run([str(folder / 'test')], check=True,
                       env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'})


if __name__ == '__main__':
    main()
