#!/usr/bin/env python3
"""Offline ICS decoder. JSONL on stdout; malformed/truncated input exits2.
No device access.0xa005 is shared by visits and standalone: dwell eligibility alone
does not identify its producer. Unknown IDs are not visit evidence.
"""
from pathlib import Path
import argparse
import json
import struct
import sys

MAGIC = bytes.fromhex('9ac9d944')


def decode_payload(kind, payload):
    if kind == 0xa006:
        if len(payload) != 64 or payload[0] != 1 or payload[1] or any(payload[42:]):
            raise ValueError('invalid RX diagnostic sample layout')
        valid, bucket = payload[2:4]
        epoch, tick, ordinal, dw2, fc, seq, length, received = struct.unpack_from('<IQIIHHHH', payload, 4)
        if valid & 128 or not epoch or not 1 <= ordinal <= 32 or payload[36] > 1 or payload[37] > 1 or payload[38] > 1 or payload[39] & ~7:
            raise ValueError('invalid RX diagnostic flags/epoch/budget')
        if bucket != ((fc >> 2) & 63 if valid & 1 else 255):
            raise ValueError('invalid RX diagnostic frame classification')
        return dict(kind='rx_drop_sample', version=1, epoch=epoch, boottime_ns=tick,
                    ordinal=ordinal, valid=valid, frame_bucket=bucket, descriptor_dw2=dw2,
                    frame_control=fc, sequence=seq if valid & 4 else None,
                    packet_length=length, received_length=received, wlan_index=payload[32],
                    station_index=payload[33], group_valid=payload[34], tid=payload[35] if valid & 8 else None,
                    translated=bool(payload[36]), data_flag=bool(payload[37]), reorder_flag=bool(payload[38]),
                    address_relations=payload[39], channel=payload[40], band=payload[41])
    if kind == 0xa007:
        if len(payload) != 336 or payload[0] != 1 or payload[1] > 1 or any(payload[2:4]) or any(payload[324:]):
            raise ValueError('invalid RX diagnostic summary layout')
        epoch, tick = struct.unpack_from('<IQ', payload, 4)
        total, attempted, written, failed, capped, unclassified = struct.unpack_from('<6I', payload, 16)
        histogram = list(struct.unpack_from('<64I', payload, 40))
        flags = list(struct.unpack_from('<7I', payload, 296))
        if not epoch or attempted > 32 or written + failed != attempted or attempted + capped != total or unclassified > total or sum(histogram) > total or flags[0] + flags[1] != total or any(x > total for x in flags):
            raise ValueError('invalid RX diagnostic summary accounting')
        if not payload[1] and any([total, attempted, written, failed, capped, unclassified, *histogram, *flags]):
            raise ValueError('nonzero RX diagnostic begin counters')
        return dict(kind='rx_drop_summary', version=1, phase='end' if payload[1] else 'begin',
                    epoch=epoch, boottime_ns=tick, total=total, attempted=attempted,
                    written=written, failed=failed, capped=capped, unclassified=unclassified,
                    type_histogram=histogram, flag_counts=dict(zip(
                        ['raw', 'translated', 'ndata', 'namp', 'own_ra', 'own_ta', 'bssid_addr3'], flags)))
    if kind == 0xa005:
        if len(payload) != 16 or payload[0] != 1 or payload[1] not in (1, 2, 3, 4, 5) or payload[7] != 0:
            raise ValueError('invalid visit event header')
        reason = payload[6]
        if (payload[1] == 5 and reason not in (1, 2, 3, 4, 5)) or (payload[1] != 5 and reason != 0):
            raise ValueError('invalid visit event reason')
        channel, band = payload[2:4]
        dwell = int.from_bytes(payload[4:6], 'little')
        if channel not in (6, 44, 149) or band != (1 if channel == 6 else 2) or not 20 <= dwell <= 5000:
            raise ValueError('invalid visit event channel/band/dwell')
        names = {1: 'arrived', 2: 'returned', 3: 'cancelled', 4: 'requested', 5: 'disabled'}
        out = dict(kind='channel_event', visit_dwell_eligible=20 <= dwell <= 250, event=names[payload[1]],
                   channel=channel, band=band, dwell_ms=dwell,
                   boottime_ns=int.from_bytes(payload[8:16], 'little'))
        if payload[1] == 5:
            out['reason'] = reason
        return out
    if kind not in (0xa001, 0xa004):
        return None
    metadata = 4 if kind == 0xa001 else 20
    if not metadata+24 <= len(payload) <= metadata+2048:
        raise ValueError('invalid complete RX frame length')
    if kind == 0xa001:
        if payload[0] != 1 or payload[1] or payload[3]:
            raise ValueError('invalid legacy RX header')
        record = dict(kind='rx', metadata_version=1, channel=None, band=None,
                      boottime_ns=None, hardware_timestamp=None, rssi_dbm=None)
    else:
        if payload[0] != 2 or payload[1] & ~3 or payload[6:8] != b'\0\0' or payload[4] > 3:
            raise ValueError('invalid RX metadata header')
        stamp = int.from_bytes(payload[16:20], 'little')
        if not payload[1] & 1 and stamp:
            raise ValueError('unflagged hardware timestamp')
        record = dict(kind='rx', metadata_version=2, channel=payload[3] or None,
                      band=payload[4] or None, hardware_band=payload[5],
                      boottime_ns=int.from_bytes(payload[8:16], 'little'),
                      hardware_timestamp=stamp if payload[1] & 1 else None,
                      rssi_dbm=struct.unpack('b', payload[2:3])[0] if payload[1] & 2 else None)
    frame = payload[metadata:]
    record.update(length=len(frame), source=':'.join(f'{b:02x}' for b in frame[10:16]),
                  frame_hex=frame.hex())
    return record


def validate_rx_diagnostic_session(records):
    diagnostic = [r for r in records if r.get('kind') in ('rx_drop_sample', 'rx_drop_summary')]
    if len(diagnostic) < 2 or diagnostic[0].get('phase') != 'begin' or diagnostic[-1].get('phase') != 'end':
        raise ValueError('missing RX diagnostic begin/end; not zero-event evidence')
    begin, end = diagnostic[0], diagnostic[-1]
    samples = diagnostic[1:-1]
    if any(r.get('kind') != 'rx_drop_sample' for r in samples) or end['failed'] or len(samples) != end['written']:
        raise ValueError('missing, duplicated or failed RX diagnostic samples')
    if [r['ordinal'] for r in samples] != list(range(1, end['attempted'] + 1)):
        raise ValueError('RX diagnostic sample ordinal gap')
    if any(r['epoch'] != begin['epoch'] for r in diagnostic):
        raise ValueError('mixed RX diagnostic sessions')
    times = [r['boottime_ns'] for r in diagnostic]
    if times != sorted(times):
        raise ValueError('RX diagnostic timestamps out of order')
    return end


class Decoder:
    def __init__(self):
        self.tail = bytearray()
        self.errors = 0
        self.resync_bytes = 0
        self.unknown = 0

    def feed(self, data):
        self.tail.extend(data)
        result = []
        while len(self.tail) >= 4:
            if self.tail[:4] != MAGIC:
                pos = self.tail.find(MAGIC, 1)
                skip = pos if pos >= 0 else len(self.tail)-3
                self.resync_bytes += skip
                del self.tail[:skip]
                continue
            if len(self.tail) < 16:
                break
            kind, length = struct.unpack_from('<HH', self.tail, 12)
            if len(self.tail) < 16+length:
                break
            payload = bytes(self.tail[16:16+length])
            version = self.tail[4]
            del self.tail[:16+length]
            try:
                if version != 1:
                    raise ValueError('invalid ICS record version')
                decoded = decode_payload(kind, payload)
                if decoded is None:
                    self.unknown += 1
                else:
                    result.append(decoded)
            except ValueError:
                self.errors += 1
        return result

    def finish(self):
        if self.tail:
            self.errors += 1
        return not (self.errors or self.resync_bytes)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('raw', type=Path)
    parser.add_argument('--include-frame', action='store_true')
    parser.add_argument('--rx-diagnostic', action='store_true', help='Require one complete lossless bounded RX diagnostic session')
    args = parser.parse_args()
    decoder = Decoder()
    diagnostic = []
    with args.raw.open('rb') as capture:
        while chunk := capture.read(65536):
            for record in decoder.feed(chunk):
                if args.rx_diagnostic and record.get('kind') in ('rx_drop_sample', 'rx_drop_summary'):
                    diagnostic.append(record)
                if not args.include_frame:
                    record.pop('frame_hex', None)
                print(json.dumps(record, sort_keys=True))
    valid = decoder.finish()
    if args.rx_diagnostic:
        try:
            validate_rx_diagnostic_session(diagnostic)
        except ValueError as error:
            print(str(error), file=sys.stderr)
            valid = False
    print(json.dumps(dict(valid=valid, errors=decoder.errors,
                          resync_bytes=decoder.resync_bytes, unknown_records=decoder.unknown)), file=sys.stderr)
    return 0 if valid else 2


if __name__ == '__main__':
    raise SystemExit(main())
