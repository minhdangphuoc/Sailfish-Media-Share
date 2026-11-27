#!/usr/bin/env python3
"""Offline decoder for the AWDL receive-loss census (driver patch 0028) and
the raw A-MSDU handling counters (driver patch 0029).

Reads the 0xa008 / 0xa009 ICS records (raw ICS capture) and/or the 'AWDL census'
and 'AWDL amsdu' kernel log lines. Read-only; no device access. Missing or
inconsistent evidence exits 2.

  decode-awdl-census.py --raw rxonly.raw --dmesg dmesg.txt \
      [--acks aggregate-ack-evidence.json] [--out census.json]

--acks joins numbered census lines to the 802.11 sequence numbers a monitor
capture saw Block-Acked, answering "did the host ever see this SN, and in what
shape (HdrTran, payload format, length)?".
"""
import argparse
import json
import re
import struct
import sys
from pathlib import Path

MAGIC = 0x44D9C99A
HDR = struct.Struct('<IBBHIHH')          # magic ver rsv seq ts msgid length
A008_ID, A008_LEN = 0xA008, 256
REJECT = ['no_hdrtran', 'length', 'span', 'ethertype', 'ip_fields', 'udp',
          'tag_hex', 'seq', 'pattern']
NOTE = ['read_not_ready', 'read_segmented', 'type_out_of_def',
        'swdef_mgmt_divert', 'swdef_data_path']
PKT = ['tx_status', 'rx_vector', 'rx_data', 'dup_rfb', 'tm_report',
       'msdu_report', 'sw_defined', 'rx_report', 'ics', 'unknown', 'n10', 'n11']
LENGTH_BUCKETS = ['lt200', '200_553', '554_1600', 'gt1600']

# 0xa009 counters in wire order (awdl_census.h, AWDL_AMSDU_C_*); append only.
A009_ID = 0xA009
AMSDU_REJECT = ['short', 'fc', 'ds', 'frag', 'hdrlen', 'no_amsdu', 'tid', 'ra', 'ta',
                'prot', 'da', 'subhdr', 'sublen', 'trail', 'count', 'room']
AMSDU = (['seen', 'sanity_cipher', 'sanity_fcs', 'sanity_icv', 'sanity_other',
          'mode_off', 'gate_desc', 'gate_integrity', 'gate_sta', 'gate_bss',
          'gate_sec', 'gate_span'] + ['parse_' + n for n in AMSDU_REJECT] +
         ['norfb', 'ok', 'msdu_out', 'snap', 'nonsnap', 'max_sub', 'dst_host',
          'dst_null', 'seg_first_own', 'seg_first_other', 'seg_first_unknown',
          # patch 0030: packet-number replay check of converted sub-frames
          'gate_pn', 'pn_missing_obs', 'pn_seed', 'pn_new', 'pn_cont', 'pn_drop_old',
          'pn_drop_cont', 'pn_drop_hold', 'pn_drop_id', 'pn_would', 'pn_rekey',
          'pn_reset',
          # patch 0031: generation drops, translated-PN feed, non-HOST marked frames
          'pn_drop_gen', 'pn_feed_seed', 'pn_feed_raised', 'pn_feed_not_above',
          'pn_shadow'])
AMSDU_V0029 = 39    # counters of a 0029 driver; a 0030 driver writes 51, a 0031 driver len(AMSDU)
PN_DROPS = ['pn_drop_old', 'pn_drop_cont', 'pn_drop_hold', 'pn_drop_id', 'pn_drop_gen']
PN_VERDICTS = ['seed', 'new', 'cont', 'drop_old', 'drop_cont', 'drop_hold', 'drop_id',
               'drop_gen']
# Every candidate ends in exactly one of these; 'seen' minus their sum is 0.
AMSDU_OUTCOMES = [n for n in AMSDU if n.startswith(('sanity_', 'gate_', 'parse_'))] + \
    ['mode_off', 'norfb', 'ok']
AMSDU_SUMMARY = re.compile(
    r'AWDL amsdu (begin|end) v=1 epoch=(\d+) on=(\d) seen=(\d+) '
    r'sanity\[cipher=(\d+) fcs=(\d+) icv=(\d+) other=(\d+)\] off=(\d+) '
    r'gate\[desc=(\d+) integ=(\d+) sta=(\d+) bss=(\d+) sec=(\d+) span=(\d+)\] '
    r'parse=(\d+) norfb=(\d+) ok=(\d+) msdu=(\d+) snap=(\d+) nonsnap=(\d+) '
    r'maxsub=(\d+) dst\[host=(\d+) null=(\d+)\] seg\[own=(\d+) other=(\d+) unk=(\d+)\]$')
AMSDU_SUMMARY_KEYS = ['seen', 'sanity_cipher', 'sanity_fcs', 'sanity_icv', 'sanity_other',
                      'mode_off', 'gate_desc', 'gate_integrity', 'gate_sta', 'gate_bss',
                      'gate_sec', 'gate_span', 'parse_total', 'norfb', 'ok', 'msdu_out',
                      'snap', 'nonsnap', 'max_sub', 'dst_host', 'dst_null',
                      'seg_first_own', 'seg_first_other', 'seg_first_unknown']
AMSDU_PN_LINE = re.compile(
    r'AWDL amsdu pn v=1 epoch=(\d+) n=(\d+) sn=(\d+) tid=(\d+) key=(\d+) retry=([01]) '
    r'pn=([0-9a-fA-F]{12})$')
# Release lines: v=1 (patch 0030) and v=2 (patch 0031: dst, tag and gen added, verdict 7).
PN_REL_LINE = re.compile(
    r'AWDL pn rel v=1 epoch=(\d+) n=(\d+) tid=(\d+) sn=(\d+) pf=([0-3]) '
    r'pn=([0-9a-fA-F]{12}) last=([0-9a-fA-F]{12}) verdict=([0-6])'
    r'(?: site=(\S+) cpu=(\d+))?$')
PN_REL_LINE2 = re.compile(
    r'AWDL pn rel v=2 epoch=(\d+) n=(\d+) tid=(\d+) sn=(\d+) pf=([0-3]) '
    r'pn=([0-9a-fA-F]{12}) last=([0-9a-fA-F]{12}) verdict=([0-7]) dst=(\d+) tag=(\d+) '
    r'gen=(\d+)(?: site=(\S+) cpu=(\d+))?$')
PN_FEED_LINE = re.compile(
    r'AWDL pn feed v=1 epoch=(\d+) n=(\d+) tid=(\d+) sn=(\d+) pn=([0-9a-fA-F]{12}) '
    r'last=([0-9a-fA-F]{12}) res=([1-3]) tag=(\d+)(?: site=(\S+) cpu=(\d+))?$')
PN_FEED_RESULTS = ['ignored', 'seed', 'raised', 'not_above']
PN_SUMMARY = re.compile(
    r'AWDL pn (begin|end) v=1 epoch=(\d+) mode=([0-2]) seed=(\d+) new=(\d+) cont=(\d+) '
    r'drop\[old=(\d+) cont=(\d+) hold=(\d+) id=(\d+)\] would=(\d+) unchecked=(\d+) '
    r'gate_pn=(\d+) rekey=(\d+) reset=(\d+) hold_ms=(\d+)$')
PN_SUMMARY2 = re.compile(
    r'AWDL pn (begin|end) v=2 epoch=(\d+) mode=([0-2]) seed=(\d+) new=(\d+) cont=(\d+) '
    r'drop\[old=(\d+) cont=(\d+) hold=(\d+) id=(\d+) gen=(\d+)\] would=(\d+) '
    r'unchecked=(\d+) gate_pn=(\d+) rekey=(\d+) reset=(\d+) '
    r'feed\[seed=(\d+) raised=(\d+) not_above=(\d+)\] shadow=(\d+) hold_ms=(\d+)$')
PN_SUMMARY_KEYS = ['mode', 'pn_seed', 'pn_new', 'pn_cont', 'pn_drop_old', 'pn_drop_cont',
                   'pn_drop_hold', 'pn_drop_id', 'pn_would', 'pn_missing_obs', 'gate_pn',
                   'pn_rekey', 'pn_reset', 'hold_ms']
PN_SUMMARY_KEYS2 = ['mode', 'pn_seed', 'pn_new', 'pn_cont', 'pn_drop_old', 'pn_drop_cont',
                    'pn_drop_hold', 'pn_drop_id', 'pn_drop_gen', 'pn_would', 'pn_missing_obs',
                    'gate_pn', 'pn_rekey', 'pn_reset', 'pn_feed_seed', 'pn_feed_raised',
                    'pn_feed_not_above', 'pn_shadow', 'hold_ms']
CENSUS_PN_LINE = re.compile(
    r'AWDL census pn v=1 epoch=(\d+) n=(\d+) pn=([0-9a-fA-F]{12}) retry=([0-2])$')
AMSDU_LINE = re.compile(
    r'AWDL amsdu v=1 epoch=(\d+) n=(\d+) sn=(\d+) tid=(\d+) res=(\d+) rej=(\d+) '
    r'nsub=(\d+) len=(\d+) hdrlen=(\d+) prot=(\d) sec=(\d+) reorder=(\d) '
    r'dw2=0x([0-9a-fA-F]{8})$')
AMSDU_REJECT_LINE = re.compile(
    r'AWDL amsdu reject epoch=(\d+) n=(\d+) rej=(\d+) at=(\d+) sub=([0-9a-fA-F]{32})$')

LINE = re.compile(
    r'AWDL census v=1 epoch=(\d+) n=(\d+) sn=(\d+) tid=(\d+) fmt=(\d+) '
    r'hdrtran=(\d+) len=(\d+) rx=(\d+) wlan=(\d+) sta=(\d+) grp=0x([0-9a-fA-F]{2})$')
SUMMARY = re.compile(r'AWDL census (begin|end) v=1 epoch=(\d+) mon=(\d+) fmt=(\d+) '
                     r'rxd=(\d+) ops=(\S+) ')


def le(body, off, n):
    return int.from_bytes(body[off:off + n], 'little')


def decode_a008(body):
    """Decode one 256-byte 0xa008 body (layout: awdl_census.h)."""
    if len(body) != A008_LEN or body[0] != 1 or body[1] > 1:
        raise ValueError('bad 0xa008 body')
    census = {}
    for hdrtran in range(2):
        for fmt in range(4):
            for bucket in range(4):
                index = (hdrtran * 4 + fmt) * 4 + bucket
                census[f'hdrtran{hdrtran}/fmt{fmt}/{LENGTH_BUCKETS[bucket]}'] = \
                    le(body, 16 + 4 * index, 4)
    return dict(
        end=bool(body[1]), epoch=le(body, 4, 4), boottime_ns=le(body, 8, 8),
        census=census,
        probe_reject={n: le(body, 144 + 4 * i, 4) for i, n in enumerate(REJECT)},
        note={n: le(body, 180 + 4 * i, 4) for i, n in enumerate(NOTE)},
        pkt_type_abs={n: le(body, 200 + 4 * i, 4) for i, n in enumerate(PKT)},
        fg_is_enable_mon=body[248], rx_format=body[249], rxd_size=le(body, 250, 2))


def decode_a009(body):
    """Decode one 0xa009 body (layout: awdl_census.h). Counters appended by a
    newer driver are kept under their index."""
    if len(body) < 16 or body[0] != 1 or body[1] > 1 or body[2] > 1:
        raise ValueError('bad 0xa009 body')
    count = body[3]
    if count < AMSDU_V0029 or len(body) != 16 + 4 * count:
        raise ValueError('bad 0xa009 counter count')
    # A 0029 record (39 counters) decodes with only those names.
    names = AMSDU[:count] + [f'c{i}' for i in range(len(AMSDU), count)]
    return dict(end=bool(body[1]), handler_on=bool(body[2]), epoch=le(body, 4, 4),
                boottime_ns=le(body, 8, 8),
                counters={n: le(body, 16 + 4 * i, 4) for i, n in enumerate(names)})


def scan_records(data, wanted, decode):
    pos, out = 0, []
    while pos + HDR.size <= len(data):
        magic, _ver, _rsv, _seq, _ts, msgid, length = HDR.unpack_from(data, pos)
        if magic != MAGIC:
            pos += 1
            continue
        end = pos + HDR.size + length
        if end > len(data):
            break
        if msgid == wanted:
            out.append(decode(data[pos + HDR.size:end]))
        pos = end
    return out


def scan_raw(data):
    """Yield decoded 0xa008 records from an ICS stream; other records skipped."""
    return scan_records(data, A008_ID, decode_a008)


def scan_raw_amsdu(data):
    """Decoded 0xa009 records of an ICS stream (none before patch 0029)."""
    return scan_records(data, A009_ID, decode_a009)


def amsdu_balance(counters):
    """Candidates seen minus candidates accounted for; 0 when consistent."""
    return counters['seen'] - sum(counters.get(n, 0) for n in AMSDU_OUTCOMES)


def pn_checks(counters):
    """Consistency of the 0030 PN counters of one epoch (protected BSS only; an
    open BSS delivers sub-frames the check never sees). Returns a dict of
    violations, empty when consistent; {} for a 0029 record without them.
    """
    if 'pn_seed' not in counters:
        return {}
    c = counters
    drops = sum(c.get(n, 0) for n in PN_DROPS)
    bad = {}
    # observe mode counts every drop verdict as 'would'; enforce never does
    if c['pn_would'] not in (0, drops):
        bad['would'] = c['pn_would'] - drops
    # every marked sub-frame that reached HOST got a verdict, or was unchecked
    accepted = c['pn_seed'] + c['pn_new'] + c['pn_cont']
    balance = c['dst_host'] - (accepted + c['pn_would'] + c['pn_missing_obs'])
    if balance:
        bad['dst_host_balance'] = balance
    if c['pn_missing_obs'] and c['gate_pn']:
        bad['gate_pn_and_observe'] = c['gate_pn']
    return bad


def pair_amsdu(records):
    """Begin/end pairs of 0xa009; counters reset at begin, so end holds totals."""
    epochs, active = [], None
    for rec in records:
        if not rec['end']:
            if active is not None:
                raise ValueError('nested amsdu begin')
            if any(rec['counters'].values()):
                raise ValueError('amsdu begin with non-zero counters')
            active = rec
        else:
            if active is None or active['epoch'] != rec['epoch']:
                raise ValueError('amsdu end without matching begin')
            c = rec['counters']
            epochs.append(dict(epoch=rec['epoch'], handler_on=rec['handler_on'],
                               counters=c, balance=amsdu_balance(c),
                               pn_violations=pn_checks(c),
                               duration_ns=rec['boottime_ns'] - active['boottime_ns']))
            active = None
    if active is not None:
        raise ValueError('amsdu begin without end')
    return epochs


def delta(begin, end, key):
    return {k: end[key][k] - begin[key][k] for k in end[key]}


def pair_epochs(records):
    epochs, active = [], None
    for rec in records:
        if not rec['end']:
            if active is not None:
                raise ValueError('nested census begin')
            active = rec
        else:
            if active is None or active['epoch'] != rec['epoch']:
                raise ValueError('census end without matching begin')
            # Counters reset at begin, so end holds the epoch totals; the
            # packet-type counters are absolute and need the begin baseline.
            epochs.append(dict(
                epoch=rec['epoch'], census=rec['census'],
                probe_reject=rec['probe_reject'], note=rec['note'],
                pkt_type_delta=delta(active, rec, 'pkt_type_abs'),
                fg_is_enable_mon=rec['fg_is_enable_mon'],
                rx_format=rec['rx_format'], rxd_size=rec['rxd_size']))
            active = None
    if active is not None:
        raise ValueError('census begin without end')
    return epochs


def parse_amsdu_dmesg(lines):
    """'AWDL amsdu' lines: epoch summaries, numbered candidates, reject dumps."""
    summaries, rows, rejects = [], [], []
    for line in lines:
        line = line.rstrip()
        if AMSDU_PN_LINE.search(line) or PN_REL_LINE.search(line) or \
                PN_REL_LINE2.search(line) or PN_FEED_LINE.search(line) or \
                PN_SUMMARY.search(line) or PN_SUMMARY2.search(line) or \
                CENSUS_PN_LINE.search(line):
            continue    # parsed by parse_pn_dmesg
        if match := AMSDU_SUMMARY.search(line):
            kind, epoch, on, *values = match.groups()
            summaries.append(dict(kind=kind, epoch=int(epoch), handler_on=bool(int(on)),
                                  counters=dict(zip(AMSDU_SUMMARY_KEYS, map(int, values)))))
        elif match := AMSDU_LINE.search(line):
            v = match.groups()
            e, n, sn, tid, res, rej, nsub, ln, hl, prot, sec, reorder = map(int, v[:12])
            if (sn > 4095 or tid > 15 or res >= len(AMSDU) or rej > len(AMSDU_REJECT)
                    or nsub > 64 or ln > 65535):
                raise ValueError('amsdu line out of bounds: ' + line)
            rows.append(dict(epoch=e, n=n, sn=sn, tid=tid, result=AMSDU[res],
                             reject=AMSDU_REJECT[rej - 1] if rej else None, nsub=nsub,
                             length=ln, header_length=hl, protected=bool(prot),
                             sec_mode=sec, reorder=bool(reorder), dw2=int(v[12], 16)))
        elif match := AMSDU_REJECT_LINE.search(line):
            e, n, rej, at = map(int, match.groups()[:4])
            if not 1 <= rej <= len(AMSDU_REJECT):
                raise ValueError('amsdu reject line out of bounds: ' + line)
            rejects.append(dict(epoch=e, n=n, reject=AMSDU_REJECT[rej - 1], offset=at,
                                bytes_behind_header=match.group(5).lower()))
    by_epoch = {}
    for row in rows:
        by_epoch.setdefault(row['epoch'], []).append(row)
    for epoch, group in by_epoch.items():
        if [r['n'] for r in group] != list(range(1, len(group) + 1)) or len(group) > 64:
            raise ValueError(f'amsdu epoch {epoch}: ordinal gap, duplicate or over cap')
    return summaries, rows, rejects


def parse_pn_feed(lines):
    """Patch 0031 'AWDL pn feed' lines: translated own-station PNs fed into the table
    (res: seed, raised or not_above; an ignored feed is never logged)."""
    feeds, last = [], {}
    for line in lines:
        if not (m := PN_FEED_LINE.search(line.rstrip())):
            continue
        e, n, tid, sn = map(int, m.groups()[:4])
        if sn > 4095 or tid > 7 or not 1 <= n <= 32:
            raise ValueError('pn feed line out of bounds: ' + line)
        if n <= last.get(e, 0):
            raise ValueError(f'pn feed lines of epoch {e}: ordinal repeats')
        last[e] = n
        feeds.append(dict(epoch=e, n=n, tid=tid, sn=sn, pn=int(m.group(5), 16),
                          last=int(m.group(6), 16), result=PN_FEED_RESULTS[int(m.group(7))],
                          tag=int(m.group(8)), site=m.group(9),
                          cpu=int(m.group(10)) if m.group(10) else None))
    return feeds


def parse_pn_dmesg(lines):
    """Patch 0030 and 0031 lines: raw-frame PN, release verdicts, epoch summaries and the
    PN of census frames. Returns (raw_pn, releases, summaries, census_pn)."""
    raw, rel, summaries, census_pn = [], [], [], []
    for line in lines:
        line = line.rstrip()
        if m := AMSDU_PN_LINE.search(line):
            e, n, sn, tid, key, retry = map(int, m.groups()[:6])
            if sn > 4095 or tid > 15 or key > 7 or not 1 <= n <= 64:
                raise ValueError('pn line out of bounds: ' + line)
            raw.append(dict(epoch=e, n=n, sn=sn, tid=tid, key=key, retry=bool(retry),
                            pn=int(m.group(7), 16)))
        elif m := PN_REL_LINE.search(line):
            e, n, tid, sn, pf = map(int, m.groups()[:5])
            verdict = int(m.group(8))
            if sn > 4095 or tid > 7 or not 1 <= n <= 64:
                raise ValueError('pn release line out of bounds: ' + line)
            rel.append(dict(epoch=e, n=n, tid=tid, sn=sn, pf=pf, pn=int(m.group(6), 16),
                            last=int(m.group(7), 16), verdict=PN_VERDICTS[verdict],
                            site=m.group(9), cpu=int(m.group(10)) if m.group(10) else None))
        elif m := PN_REL_LINE2.search(line):
            e, n, tid, sn, pf = map(int, m.groups()[:5])
            verdict = int(m.group(8))
            if sn > 4095 or tid > 7 or not 1 <= n <= 64:
                raise ValueError('pn release line out of bounds: ' + line)
            rel.append(dict(epoch=e, n=n, tid=tid, sn=sn, pf=pf, pn=int(m.group(6), 16),
                            last=int(m.group(7), 16), verdict=PN_VERDICTS[verdict],
                            dst=int(m.group(9)), tag=int(m.group(10)), gen=int(m.group(11)),
                            site=m.group(12), cpu=int(m.group(13)) if m.group(13) else None))
        elif m := PN_SUMMARY.search(line):
            kind, epoch, *values = m.groups()
            summaries.append(dict(kind=kind, epoch=int(epoch),
                                  counters=dict(zip(PN_SUMMARY_KEYS, map(int, values)))))
        elif m := PN_SUMMARY2.search(line):
            kind, epoch, *values = m.groups()
            summaries.append(dict(kind=kind, epoch=int(epoch),
                                  counters=dict(zip(PN_SUMMARY_KEYS2, map(int, values)))))
        elif m := CENSUS_PN_LINE.search(line):
            e, n = int(m.group(1)), int(m.group(2))
            if not 1 <= n <= 256:
                raise ValueError('census pn line out of bounds: ' + line)
            census_pn.append(dict(epoch=e, n=n, pn=int(m.group(3), 16),
                                  retry=None if m.group(4) == '2' else bool(int(m.group(4)))))
    for name, group in (('pn', raw), ('pn release', rel), ('census pn', census_pn)):
        last = {}
        for row in group:
            if row['n'] <= last.get(row['epoch'], 0):
                raise ValueError(f'{name} lines of epoch {row["epoch"]}: ordinal repeats')
            last[row['epoch']] = row['n']
    return raw, rel, summaries, census_pn


def pn_consistency(rows):
    """Observe-run evidence (device plan step 3): for rows with epoch/tid/sn/pn,
    count zero PNs, equal-SN copies with different PNs, and PN decreases when the
    rows are ordered by SN (modulo 4096 relative to the first SN of the TID)."""
    out = dict(rows=len(rows), zero=0, copy_mismatch=0, order_violations=0)
    by_tid = {}
    for r in rows:
        out['zero'] += r['pn'] == 0
        by_tid.setdefault((r['epoch'], r['tid']), []).append(r)
    for group in by_tid.values():
        base = group[0]['sn']
        seen = {}
        for r in group:
            if seen.setdefault(r['sn'], r['pn']) != r['pn']:
                out['copy_mismatch'] += 1
        ordered = sorted(seen.items(), key=lambda kv: (kv[0] - base) % 4096)
        out['order_violations'] += sum(b[1] <= a[1] for a, b in zip(ordered, ordered[1:]))
    return out


def parse_dmesg(lines):
    rows, summaries = [], []
    for line in lines:
        line = line.rstrip()
        if match := LINE.search(line):
            v = match.groups()
            e, n, sn, tid, fmt, ht, ln, rx, wlan, sta = map(int, v[:10])
            if sn > 4095 or tid > 15 or fmt > 3 or ht > 1 or ln > 65535:
                raise ValueError('census line out of bounds: ' + line)
            rows.append(dict(epoch=e, n=n, sn=sn, tid=tid, fmt=fmt, hdrtran=ht,
                             length=ln, rx_bytes=rx, wlan=wlan, sta=sta,
                             group_valid=int(v[10], 16)))
        elif match := SUMMARY.search(line):
            kind, epoch, mon, fmt, rxd, ops = match.groups()
            summaries.append(dict(kind=kind, epoch=int(epoch), mon=int(mon),
                                  rx_format=int(fmt), rxd_size=int(rxd), ops=ops))
    by_epoch = {}
    for row in rows:
        by_epoch.setdefault(row['epoch'], []).append(row)
    for epoch, group in by_epoch.items():
        if [r['n'] for r in group] != list(range(1, len(group) + 1)):
            raise ValueError(f'census epoch {epoch}: ordinal gap or duplicate')
    return rows, summaries


def join_acks(rows, acks):
    """For each Block-Acked MPDU, what did the host census record for its SN?"""
    by_sn = {}
    for row in rows:
        by_sn.setdefault(row['sn'], []).append(row)
    joined = []
    for ack in acks:
        if not ack.get('block_ack_packets'):
            continue
        seen = by_sn.get(ack['seq'], [])
        joined.append(dict(sn=ack['seq'], amsdu=bool(ack.get('amsdu')),
                           air_length=ack.get('length'), host_records=seen,
                           host_seen=bool(seen)))
    return joined


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--raw', type=Path)
    ap.add_argument('--dmesg', type=Path)
    ap.add_argument('--acks', type=Path)
    ap.add_argument('--out', type=Path)
    args = ap.parse_args(argv)
    result = {}
    try:
        if args.raw:
            data = args.raw.read_bytes()
            result['epochs'] = pair_epochs(scan_raw(data))
            if not result['epochs']:
                raise ValueError('no complete 0xa008 epoch in raw capture')
            amsdu = scan_raw_amsdu(data)
            if amsdu:   # drivers before patch 0029 write none
                result['amsdu_epochs'] = pair_amsdu(amsdu)
        if args.dmesg:
            text = args.dmesg.read_text(errors='replace').splitlines()
            rows, summaries = parse_dmesg(text)
            if not rows and not summaries:
                raise ValueError('no census lines or summaries in dmesg')
            result['census_lines'] = rows
            result['summaries'] = summaries
            a_summaries, a_rows, a_rejects = parse_amsdu_dmesg(text)
            if a_summaries or a_rows or a_rejects:
                result['amsdu_summaries'] = a_summaries
                result['amsdu_lines'] = a_rows
                result['amsdu_rejects'] = a_rejects
            raw_pn, rel, pn_sums, census_pn = parse_pn_dmesg(text)
            feeds = parse_pn_feed(text)
            if feeds:
                result['pn_feeds'] = feeds
            if raw_pn or rel or pn_sums or census_pn:
                result['pn_lines'] = raw_pn
                result['pn_releases'] = rel
                result['pn_summaries'] = pn_sums
                result['census_pn'] = census_pn
                result['pn_consistency'] = pn_consistency(raw_pn)
            if args.acks:
                result['ack_join'] = join_acks(rows, json.loads(args.acks.read_text()))
        if not result:
            raise ValueError('nothing to decode: pass --raw and/or --dmesg')
    except (ValueError, OSError) as exc:
        print(f'decode-awdl-census: {exc}', file=sys.stderr)
        return 2
    text = json.dumps(result, indent=1)
    if args.out:
        args.out.write_text(text + '\n')
    else:
        print(text)
    return 0


if __name__ == '__main__':
    sys.exit(main())
