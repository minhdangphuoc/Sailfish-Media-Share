#!/usr/bin/env python3
"""Compare actual wake-clear register traces and outcome classification offline."""
import argparse
import importlib.util
import os
import subprocess
import tempfile
from pathlib import Path


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('tree', type=Path)
    p.add_argument('baseline', type=Path)
    args = p.parse_args()
    spec = importlib.util.spec_from_file_location(
        'extract', Path(__file__).with_name('run-rx-disposition-tests.py'))
    extract = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(extract)
    name = 'asicConnac2xLowPowerOwnClear'
    path = 'chips/common/cmm_asic_connac2x.c'
    actual = extract.function((args.tree / path).read_text(), name)
    old = extract.function((args.baseline / path).read_text(), name)
    with tempfile.TemporaryDirectory(prefix='awdl-wake-result-') as folder:
        folder = Path(folder)
        (folder / 'wake.h').write_text(old.replace(name, 'baselineOwnClear', 1) + actual)
        for eint in [0, 1]:
            for irq in [0, 1]:
                binary = folder / f'test-{eint}-{irq}'
                subprocess.run(['cc', '-std=c11', '-O1', '-g', '-Wall', '-Wextra',
                    '-Werror', '-Wno-unused-function', '-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all', '-I' + str(folder),
                    f'-DCFG_CHECK_DRVOWN_EINT={eint}',
                    f'-DCFG_MTK_WIFI_FORCE_HOST_CSR_IRQ_EN={irq}',
                    str(Path(__file__).with_name('test_wake_result.c')),
                    '-o', str(binary)], check=True)
                subprocess.run([str(binary)], check=True,
                               env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'})


if __name__ == '__main__':
    main()
