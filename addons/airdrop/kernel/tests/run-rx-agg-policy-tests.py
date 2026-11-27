#!/usr/bin/env python3
"""Extract the actual read-only private-command handler; exercise feature variants."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('tree', type=Path)
a = p.parse_args()
source = (a.tree / 'os/linux/gl_wext_priv.c').read_text()
start = source.index('int priv_driver_get_rx_agg_policy(')
end = source.index('\nint priv_driver_set_amsdu_rx(', start)
table = (a.tree / 'os/linux/gl_cmd_validate.c').read_text()
entry = table.split('.pcCmdStr  = CMD_GET_RX_AGG_POLICY,', 1)[1].split('\n\t},', 1)[0]
assert '.pfHandler = priv_driver_get_rx_agg_policy' in entry
assert 'VERIFY_EXACT_ARG_NUM' in entry and 'COMMON_CMD_SET_ARG_NUM(1)' in entry
with tempfile.TemporaryDirectory(prefix='awdl-rx-policy-') as folder:
    folder = Path(folder)
    (folder / 'query.h').write_text(source[start:end])
    for ax in (0, 1):
        for be in (0, 1):
            binary = folder / 'test'
            subprocess.run(['cc', '-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                f'-DCFG_SUPPORT_802_11AX={ax}', f'-DCFG_SUPPORT_802_11BE={be}',
                '-I' + str(folder), str(Path(__file__).with_name('test_rx_agg_policy.c')),
                '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True,
                           env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'})
print('PASS: read-only runtime values, bounded output, feature masks and command arity')
