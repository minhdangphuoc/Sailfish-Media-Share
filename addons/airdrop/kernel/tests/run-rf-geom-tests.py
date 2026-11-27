#!/usr/bin/env python3
"""Exhaustive host test of include/nic/awdl_rf_geom.h (patch 0030).

usage: run-rf-geom-tests.py <gen4m tree> [--base <0029 tree>] [--write-golden]

Sweeps band x primary x SCO x width x S1 x S2 (about 135 million calls) under
the address and undefined-behaviour sanitizers, against two independent
oracles (a hand-written channel list; the driver's nicGetS1 extracted from
nic/nic.c), checks reason codes, idempotence and the golden list of the 104
geometries. With --base also compares the 80 MHz subset with the 0029
awdl_rf_profile. No device access.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('tree', type=Path)
ap.add_argument('--base', type=Path)
ap.add_argument('--write-golden', action='store_true')
args = ap.parse_args()
tree = args.tree.resolve()
golden = here / 'golden/awdl-rf-geometries.txt'

header = (tree / 'include/nic/awdl_rf_geom.h').read_text()
includes = [l.strip() for l in header.splitlines() if l.startswith('#include')]
assert includes == ['#include <linux/types.h>', '#include <stdbool.h>',
                    '#include <stdint.h>'], includes
for word in ('kmalloc', 'printk', 'DBGLOG', 'ADAPTER', 'BSS_INFO', 'rlmDomain'):
    assert word not in header, word


def function(src, name):
    m = re.search(r'^[^\n;{}]*\b' + name + r'\s*\([^;{}]*\)\s*\{', src, re.M)
    assert m, name
    end, depth = m.end(), 1
    while depth:
        depth += (src[end] == '{') - (src[end] == '}')
        end += 1
    return src[m.start():end] + '\n'


def enum(src, name):
    m = re.search(r'^enum ' + name + r' \{.*?^\};\n', src, re.M | re.S)
    assert m, name
    return re.sub(r'^#.*\n', '', m.group(0), flags=re.M)


def fixed_channel(root):
    vendor = (root / 'os/linux/gl_vendor.c').read_text(errors='replace')
    return function(vendor, 'awdl_fixed_channel_supported')


nic = (tree / 'nic/nic.c').read_text(errors='replace')
wlan_lib = (tree / 'include/wlan_lib.h').read_text(errors='replace')
wlan_def = (tree / 'include/nic/wlan_def.h').read_text(errors='replace')
kbuild = (tree / 'Kbuild.6858').read_text()
assert '-DCFG_SUPPORT_UNII4=0' in kbuild and '-DCFG_SUPPORT_WIFI_6G=1' in kbuild
# the 2.4 GHz default SCO rule the test relies on is still the driver's
assert 'eSCO = (ucPrimaryCh > 7) ? CHNL_EXT_SCB : CHNL_EXT_SCA;' in nic

env = {**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'}
with tempfile.TemporaryDirectory(prefix='awdl-rf-geom-') as work:
    work = Path(work)
    common = ('#define BAND_NULL 0\n#define BAND_2G4 1\n#define BAND_5G 2\n'
              '#define BAND_6G 3\ntypedef uint8_t u_int8_t;\n')
    (work / 'geom-fixed.h').write_text(common + fixed_channel(tree))
    (work / 'geom-oracle-b.h').write_text(
        common + enum(wlan_lib, 'ENUM_MAX_BANDWIDTH_SETTING') +
        enum(wlan_def, 'ENUM_CHNL_EXT') +
        '#define CFG_SUPPORT_WIFI_6G 1\n#define CFG_SUPPORT_UNII4 0\n'
        '#define DBGLOG(...) do { } while (0)\n' +
        function(nic, 'nicGetS1').replace('enum ENUM_BAND eBand', 'uint8_t eBand'))
    flags = ['-std=gnu11', '-O2', '-g', '-Wall', '-Wextra', '-Werror',
             '-Wno-unused-function', '-fsanitize=address,undefined',
             '-fno-sanitize-recover=all', '-I' + str(work), '-I' + str(tree / 'include/nic')]
    base_geometry = bool(args.base) and 'awdl_rf_geom' in (
        args.base.resolve() / 'os/linux/gl_vendor.c').read_text(errors='replace')
    if base_geometry:
        # The base already has the geometry code (patch 0030 or later): the RF geometry code
        # of this tree must be byte-identical to it, files and all.
        base = args.base.resolve()
        for rel in ('include/nic/awdl_rf_geom.h', 'os/linux/gl_vendor.c'):
            assert (base / rel).read_bytes() == (tree / rel).read_bytes(), rel + ' differs from the base'
        assert fixed_channel(base) == fixed_channel(tree)
        print('PASS: RF geometry code (awdl_rf_geom.h, gl_vendor.c) byte-identical to ' + base.name)
    elif args.base:
        base = args.base.resolve()
        vendor = (base / 'os/linux/gl_vendor.c').read_text(errors='replace')
        # awdl_fixed_channel_supported is shared with op1/op5 and must not have changed
        assert fixed_channel(base) == fixed_channel(tree)
        (work / 'geom-old.h').write_text((
            '#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))\n'
            '#define CW_80MHZ 1\n' +
            fixed_channel(base) + function(vendor, 'awdl_rf_profile')).replace(
                'awdl_fixed_channel_supported', 'old_fixed_channel_supported'))
        flags.append('-DHAVE_OLD_PROFILE')
    exe = work / 'test'
    subprocess.run(['cc', *flags, str(here / 'test_awdl_rf_geom.c'), '-o', str(exe)],
                   check=True)
    cmd = [str(exe)]
    if args.write_golden:
        cmd += [str(golden), '--write']
    elif golden.exists():
        cmd += [str(golden)]
    else:
        print('SKIP: golden file missing (run with --write-golden)')
    subprocess.run(cmd, check=True, env=env)
