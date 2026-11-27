#!/usr/bin/env python3
"""Check real AArch64 ELF production-table relocations, not source text alone."""
import argparse
import importlib.util
import json
from pathlib import Path
import struct


def inspect(path):
    spec = importlib.util.spec_from_file_location('module_elf', Path(__file__).with_name('check-module-compat.py'))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    elf = module.Elf(path)
    symtab = elf.sections['.symtab']
    strings = elf.section_data(elf.table[symtab[6]])
    symbols = []
    for offset in range(0, symtab[5], 24):
        name, info, other, section, value, size = struct.unpack_from('<IBBHQQ', elf.get('.symtab'), offset)
        symbols.append(dict(name=strings[name:].split(b'\0', 1)[0].decode(), section=section, value=value, size=size))
    by_name = {s['name']: s for s in symbols}
    customer = by_name['priv_cmd_handlers_customer']
    assert customer['size'] % 40 == 0, 'Unexpected AArch64 handler layout'
    data = elf.section_data(elf.table[customer['section']])
    relocs = {}
    for section in elf.table:
        if section[1] != 4 or section[7] != customer['section']:
            continue
        raw = elf.section_data(section)
        for offset in range(0, len(raw), 24):
            target, info, addend = struct.unpack_from('<QQq', raw, offset)
            if customer['value'] <= target < customer['value'] + customer['size']:
                assert info & 0xffffffff == 257, 'Expected AArch64 absolute pointer relocation'
                relocs[target] = (symbols[info >> 32], addend)

    def string_at(reloc):
        symbol, addend = reloc
        return elf.section_data(elf.table[symbol['section']])[symbol['value'] + addend:].split(b'\0', 1)[0].decode()

    expected = {'GET_RX_AGG_POLICY': ('priv_driver_get_rx_agg_policy', 1),
                'SET_AMSDU_RX': ('priv_driver_set_amsdu_rx', 2)}
    found = {}
    for offset in range(customer['value'], customer['value'] + customer['size'], 40):
        command = string_at(relocs[offset])
        if command not in expected:
            continue
        assert command not in found, 'Duplicate production command'
        handler, argc = expected[command]
        assert relocs[offset + 8][0]['name'] == handler and relocs[offset + 8][1] == 0
        assert struct.unpack_from('<I', data, offset + 16)[0] == 1, 'Exact argument policy required'
        assert data[offset + 20] == argc
        if command == 'SET_AMSDU_RX':
            policy, addend = relocs[offset + 24]
            assert policy['name'] == 'set_flag_policy' and addend == 0
            assert struct.unpack_from('<I', data, offset + 32)[0] == 2
            raw = elf.section_data(elf.table[policy['section']])
            kind, length, minimum, maximum = struct.unpack_from('<BxHII', raw, policy['value'] + 12)
            assert (kind, length, minimum, maximum) == (1, 0, 0, 1), 'Setter must accept only0/1'
        else:
            assert offset + 24 not in relocs
            assert struct.unpack_from('<Q', data, offset + 24)[0] == 0
            assert struct.unpack_from('<I', data, offset + 32)[0] == 0
        found[command] = dict(handler=handler, argc=argc, table_index=(offset - customer['value']) // 40)
    return dict(valid=len(found) == len(expected), production_entries=customer['size'] // 40,
                found=found, missing=sorted(expected.keys() - found.keys()))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('module', type=Path)
    args = parser.parse_args()
    report = inspect(args.module)
    print(json.dumps(report, indent=2))
    raise SystemExit(0 if report['valid'] else 1)
