#!/usr/bin/env python3
"""Offline numbered-packet trace decoder; missing/capped evidence exits 2."""
import argparse
import json
import re
from pathlib import Path

BEGIN = re.compile(r'AWDL probe begin v=1 epoch=(\d+) cap=(\d+)$')
PACKET = re.compile(r'AWDL probe v=1 epoch=(\d+) n=(\d+) stage=(\d+) seq=(\d+) '
                    r'ipid=(\d+) fmt=(\d+) data=(\d+) reorder=(\d+) wlan=(\d+) '
                    r'sta=(\d+) dv=(\d+) dw2=0x([0-9a-fA-F]{8}) tag=([0-9a-fA-F]{16})$')
END = re.compile(r'AWDL probe end v=1 epoch=(\d+) ingress=(\d+) sanity=(\d+) '
                 r'host=(\d+) null=(\d+) logged=(\d+)$')
STAGES = ['decoded_ingress', 'sanity_drop', 'host_candidate', 'queue_null']


def decode(lines):
    epochs, active = [], None
    for line in lines:
        if 'AWDL probe ' not in line:
            continue
        line = line.rstrip()
        if match := BEGIN.search(line):
            epoch, cap = map(int, match.groups())
            if active is not None or not epoch or cap != 256:
                raise ValueError('nested/invalid trace begin')
            if any(previous['epoch'] == epoch for previous in epochs):
                raise ValueError('reused epoch')
            active = dict(epoch=epoch, records=[])
        elif match := PACKET.search(line):
            fields = match.groups()
            values = list(map(int, fields[:-2]))
            epoch, ordinal, stage, seq, ipid, fmt, data, reorder, wlan, sta, valid = values
            word = int(fields[-2], 16)
            if active is None or epoch != active['epoch']:
                raise ValueError('packet without matching begin')
            if ordinal != len(active['records']) + 1 or ordinal > 256:
                raise ValueError('packet ordinal gap/duplicate or over cap')
            if (stage > 3 or seq >= 600 or ipid > 65535 or max(fmt, wlan, sta) > 255
                    or max(data, reorder, valid) > 1 or (not valid and word)):
                raise ValueError('invalid packet metadata bounds')
            active['records'].append(dict(stage=STAGES[stage], seq=seq, ip_id=ipid,
                payload_format=fmt, data_flag=bool(data), reorder_flag=bool(reorder),
                wlan_index=wlan, station_index=sta,
                descriptor_dw2=word if valid else None, test_tag=fields[-1].lower()))
        elif match := END.search(line):
            epoch, *numbers = map(int, match.groups())
            counts, logged = numbers[:4], numbers[4]
            if active is None or active['epoch'] != epoch or logged != len(active['records']):
                raise ValueError('missing/mismatched trace end')
            if logged != min(sum(counts), 256) or any(n > 0xffffffff for n in counts):
                raise ValueError('inconsistent trace counts')
            observed = [sum(r['stage'] == name for r in active['records']) for name in STAGES]
            if any(a > b for a, b in zip(observed, counts)):
                raise ValueError('records exceed stage count')
            complete = sum(counts) <= 256
            if complete and observed != counts:
                raise ValueError('incomplete stage records')
            tags = sorted({r['test_tag'] for r in active['records']})
            active.update(counts=dict(zip(STAGES, counts)), complete=complete,
                sequences_by_tag={tag: {
                    name: sorted({r['seq'] for r in active['records']
                                  if r['stage'] == name and r['test_tag'] == tag})
                    for name in STAGES} for tag in tags})
            epochs.append(active)
            active = None
        else:
            raise ValueError('unrecognized/malformed probe trace record')
    if active is not None or not epochs:
        raise ValueError('missing trace begin/end; not zero-event evidence')
    return epochs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    args = parser.parse_args()
    try:
        with args.log.open() as stream:
            epochs = decode(stream)
    except (OSError, ValueError) as error:
        print(json.dumps(dict(valid=False, error=str(error))))
        return 2
    complete = all(epoch['complete'] for epoch in epochs)
    print(json.dumps(dict(valid=True, complete=complete, epochs=epochs)))
    return 0 if complete else 2


if __name__ == '__main__':
    raise SystemExit(main())
