#!/usr/bin/env python3
"""Compile and run the real awdl_census.h helpers, then decode what they pack.

usage: run-census-tests.py <gen4m tree containing include/nic/awdl_census.h>
No device access; nothing is loaded or installed.
"""
import importlib.util
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent
tree = Path(sys.argv[1]).resolve()
spec = importlib.util.spec_from_file_location(
    'census', here.parents[1] / 'tools/decode-awdl-census.py')
census = importlib.util.module_from_spec(spec)
spec.loader.exec_module(census)

with tempfile.TemporaryDirectory(prefix='awdl-census-') as work:
    work = Path(work)
    exe, raw = work / 'test', work / 'ics.raw'
    subprocess.run(['cc', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I' + str(tree / 'include/nic'), str(here / 'test_awdl_census.c'),
                    '-o', str(exe)], check=True)
    subprocess.run([str(exe), str(raw)], check=True,
                   env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'})

    # Decoder reads exactly what the driver helper packed, ignoring other records.
    epochs = census.pair_epochs(census.scan_raw(raw.read_bytes()))
    assert len(epochs) == 1
    e = epochs[0]
    assert e['epoch'] == 263 and e['fg_is_enable_mon'] == 0 and e['rx_format'] == 2
    assert e['rxd_size'] == 0x1234
    assert list(e['census'].values()) == [i * 3 + 1 for i in range(32)]
    assert list(e['probe_reject'].values()) == [100 + i for i in range(9)]
    assert list(e['note'].values()) == [200 + i for i in range(5)]
    assert all(v == 100 for v in e['pkt_type_delta'].values()), e['pkt_type_delta']
    # cell order: hdrtran, format, length bucket
    assert e['census']['hdrtran1/fmt2/554_1600'] == ((1 * 4 + 2) * 4 + 2) * 3 + 1
    print('PASS: decoder recovers packed epoch, skips foreign records, packet-type delta')

    # Truncated tail and unmatched records are evidence failures, not zeros.
    data = raw.read_bytes()
    assert len(census.scan_raw(data[:-10])) == 1  # end record cut off
    try:
        census.pair_epochs(census.scan_raw(data[:-10]))
        raise SystemExit('FAIL: begin without end accepted')
    except ValueError:
        pass
    (work / 'trunc.raw').write_bytes(data[:-10])
    assert census.main(['--raw', str(work / 'trunc.raw')]) == 2
    assert census.main(['--raw', str(raw), '--out', str(work / 'o.json')]) == 0
    assert json.loads((work / 'o.json').read_text())['epochs'][0]['epoch'] == 263
    assert census.main([]) == 2
    print('PASS: truncated/missing evidence exits 2')

    # 0xa009 raw A-MSDU counters (patch 0029 on): same round trip and rules.
    if 'awdl_pack_a009' in (tree / 'include/nic/awdl_census.h').read_text():
        import struct
        records = census.scan_raw_amsdu(data)
        assert [r['end'] for r in records] == [False, True]
        amsdu = census.pair_amsdu(records)
        assert len(amsdu) == 1 and amsdu[0]['epoch'] == 263 and amsdu[0]['handler_on']
        counters = amsdu[0]['counters']
        assert list(counters) == census.AMSDU and len(census.AMSDU) == 56
        assert list(counters.values()) == [5000 + 7 * i for i in range(56)]
        assert counters['ok'] == 5000 + 7 * 29 and counters['parse_da'] == 5000 + 7 * 22
        assert amsdu[0]['balance'] == census.amsdu_balance(counters)
        # The wire order is the driver's enum order.
        header = (tree / 'include/nic/awdl_census.h').read_text()
        order = [n for n in __import__('re').findall(r'\bAWDL_AMSDU_C_([A-Z_]+)\b[ =,]',
                 header.split('enum {\n\tAWDL_AMSDU_C_SEEN')[1].split('};')[0])]
        order = ['SEEN'] + [n for n in order if n not in ('PARSE', 'NUM')]
        want = [n.upper().replace('UNKNOWN', 'UNK')
                for n in census.AMSDU if not n.startswith('parse_')]
        assert [o for o in order if o != 'PARSE'] == want, (order, want)
        out = work / 'a.json'
        assert census.main(['--raw', str(raw), '--out', str(out)]) == 0
        assert json.loads(out.read_text())['amsdu_epochs'][0]['counters']['msdu_out'] == 5000 + 7 * 30

        def find(msgid, nth):
            pos, hits = 0, []
            while pos + census.HDR.size <= len(data):
                magic, _v, _r, _s, _t, mid, length = census.HDR.unpack_from(data, pos)
                if magic != census.MAGIC:
                    pos += 1
                    continue
                if mid == msgid:
                    hits.append((pos, pos + census.HDR.size + length))
                pos += census.HDR.size + length
            return hits[nth]
        begin, end = find(0xA009, 0), find(0xA009, 1)
        cases = {
            'end record missing': data[:end[0]] + data[end[1]:],
            'begin record missing': data[:begin[0]] + data[begin[1]:],
            'end record cut short': data[:end[1] - 10] + data[end[1]:],
            'begin with counters': data[:begin[0]] + data[end[0]:end[0] + 17] + b'\0' +
                                   data[end[0] + 18:end[1]] + data[begin[1]:],
            'bad version': data[:end[0] + 16] + b'\2' + data[end[0] + 17:],
            'fewer counters than known': data[:end[0] + 19] + b'\5' + data[end[0] + 20:],
        }
        for name, blob in cases.items():
            (work / 'bad.raw').write_bytes(blob)
            assert census.main(['--raw', str(work / 'bad.raw')]) == 2, name
        # A newer driver may append counters; known ones still decode.
        body = bytearray(data[end[0] + 16:end[1]]) + struct.pack('<I', 77)
        body[3] += 1
        grown = data[:end[0] + 14] + struct.pack('<H', len(body)) + bytes(body) + data[end[1]:]
        more = census.pair_amsdu(census.scan_raw_amsdu(grown))[0]['counters']
        assert more['c56'] == 77 and more['ok'] == counters['ok']
        # A 0029 record (39 counters) still decodes, with the 39 names only.
        old39 = bytearray(data[end[0] + 16:end[1]])[:16 + 4 * 39]
        old39[3] = 39
        shrunk = data[:end[0] + 14] + struct.pack('<H', len(old39)) + bytes(old39) + data[end[1]:]
        # the begin record needs the same shape (counters all zero)
        bb = bytearray(data[begin[0] + 16:begin[1]])[:16 + 4 * 39]
        bb[3] = 39
        shrunk = (data[:begin[0] + 14] + struct.pack('<H', len(bb)) + bytes(bb) +
                  shrunk[begin[1]:])
        e39 = census.pair_amsdu(census.scan_raw_amsdu(shrunk))[0]
        assert list(e39['counters']) == census.AMSDU[:39] and e39['pn_violations'] == {}
        assert e39['balance'] == census.amsdu_balance(e39['counters'])
        # A 0030 record (51 counters) decodes with the 51 names; the 0031 ones are absent.
        def shrink_to(n):
            blob = data
            for rec in (find(0xA009, 1), find(0xA009, 0)):	# end first: offsets of begin stay valid
                body = bytearray(blob[rec[0] + 16:rec[1]])[:16 + 4 * n]
                body[3] = n
                blob = blob[:rec[0] + 14] + struct.pack('<H', len(body)) + bytes(body) + blob[rec[1]:]
            return blob
        e51 = census.pair_amsdu(census.scan_raw_amsdu(shrink_to(51)))[0]
        assert list(e51['counters']) == census.AMSDU[:51] and 'pn_drop_gen' not in e51['counters']
        assert e51['pn_violations'] == census.pn_checks(e51['counters'])
        # A capture of a driver without the record still decodes (no amsdu key).
        old = data[:begin[0]] + data[begin[1]:end[0]] + data[end[1]:]
        (work / 'old.raw').write_bytes(old)
        assert census.main(['--raw', str(work / 'old.raw'), '--out', str(out)]) == 0
        assert 'amsdu_epochs' not in json.loads(out.read_text())
        print('PASS: 0xa009 round trip, enum/wire order, truncated or unpaired record exits 2')

        log = [
            '[1] AWDL amsdu begin v=1 epoch=5 on=1 seen=0 sanity[cipher=0 fcs=0 icv=0 other=0] off=0 '
            'gate[desc=0 integ=0 sta=0 bss=0 sec=0 span=0] parse=0 norfb=0 ok=0 msdu=0 snap=0 '
            'nonsnap=0 maxsub=0 dst[host=0 null=0] seg[own=0 other=0 unk=0]',
            '[2] AWDL amsdu v=1 epoch=5 n=1 sn=71 tid=0 res=29 rej=0 nsub=2 len=1152 hdrlen=26 '
            'prot=1 sec=4 reorder=1 dw2=0x60000000',
            '[3] AWDL amsdu v=1 epoch=5 n=2 sn=72 tid=0 res=22 rej=11 nsub=0 len=1152 hdrlen=26 '
            'prot=1 sec=4 reorder=1 dw2=0x60000000',
            '[4] AWDL amsdu reject epoch=5 n=2 rej=11 at=26 sub=3a00000000060200000000550224aaaa',
            '[5] AWDL amsdu end v=1 epoch=5 on=1 seen=2 sanity[cipher=0 fcs=0 icv=0 other=0] off=0 '
            'gate[desc=0 integ=0 sta=0 bss=0 sec=0 span=0] parse=1 norfb=0 ok=1 msdu=2 snap=2 '
            'nonsnap=0 maxsub=2 dst[host=2 null=0] seg[own=0 other=3 unk=0]',
        ]
        summaries, rows, rejects = census.parse_amsdu_dmesg(log)
        assert [s['kind'] for s in summaries] == ['begin', 'end'] and summaries[1]['handler_on']
        assert summaries[1]['counters']['ok'] == 1 and summaries[1]['counters']['seg_first_other'] == 3
        assert [(r['sn'], r['result'], r['reject']) for r in rows] == \
            [(71, 'ok', None), (72, 'parse_da', 'da')]
        assert rows[0]['protected'] and rows[0]['sec_mode'] == 4 and rows[0]['nsub'] == 2
        assert rejects == [dict(epoch=5, n=2, reject='da', offset=26,
                                bytes_behind_header='3a00000000060200000000550224aaaa')]
        for bad in ([log[2]], [log[1].replace('sn=71', 'sn=5000')],
                    [log[1].replace('res=29', 'res=99')], [log[1], log[1]]):
            try:
                census.parse_amsdu_dmesg(bad)
                raise SystemExit('FAIL: bad amsdu line accepted')
            except ValueError:
                pass
        # The format strings the decoder matches are the driver's own.
        src = (tree / 'nic/nic_rx.c').read_text(errors='replace')
        for text in ('"AWDL amsdu %s v=1 epoch=%u on=%u seen=%u "',
                     '"AWDL amsdu v=1 epoch=%u n=%d sn=%u tid=%u res=%u rej=%u nsub=%u "',
                     '"len=%u hdrlen=%u prot=%u sec=%u reorder=%u dw2=0x%08x\\n"',
                     '"AWDL amsdu reject epoch=%u n=%d rej=%u at=%u sub=%08x%08x%08x%08x\\n"'):
            assert text in src, text
        print('PASS: amsdu summary, candidate and reject lines parse; bounds and ordinals enforced')

        # Patch 0030: PN counters, invariants and log lines.
        base = {n: 0 for n in census.AMSDU}
        assert census.pn_checks(base) == {}
        enforce = dict(base, pn_seed=1, pn_new=10, pn_cont=11, pn_drop_old=2, dst_host=22,
                       dst_null=2)
        assert census.pn_checks(enforce) == {}
        observe = dict(base, pn_seed=1, pn_new=10, pn_cont=11, pn_drop_old=2, pn_would=2,
                       dst_host=24)
        assert census.pn_checks(observe) == {}
        assert census.pn_checks(dict(enforce, dst_host=23)) == {'dst_host_balance': 1}
        assert census.pn_checks(dict(enforce, pn_would=1)) == \
            {'would': -1, 'dst_host_balance': -1}
        miss = dict(base, pn_missing_obs=4, dst_host=4)
        assert census.pn_checks(miss) == {}
        assert census.pn_checks(dict(miss, gate_pn=1)) == {'gate_pn_and_observe': 1}
        assert 'gate_pn' in census.AMSDU_OUTCOMES and 'pn_seed' not in census.AMSDU_OUTCOMES
        gp = dict(base, seen=5, gate_pn=2, ok=3)
        assert census.amsdu_balance(gp) == 0
        pn_log = [
            '[1] AWDL pn begin v=2 epoch=5 mode=2 seed=0 new=0 cont=0 drop[old=0 cont=0 hold=0 id=0 gen=0] '
            'would=0 unchecked=0 gate_pn=0 rekey=0 reset=0 feed[seed=0 raised=0 not_above=0] shadow=0 hold_ms=500',
            '[2] AWDL amsdu pn v=1 epoch=5 n=1 sn=71 tid=0 key=0 retry=0 pn=0000000a1b2c',
            '[3] AWDL amsdu pn v=1 epoch=5 n=2 sn=71 tid=0 key=0 retry=1 pn=0000000a1b2c',
            '[4] AWDL amsdu pn v=1 epoch=5 n=3 sn=72 tid=0 key=0 retry=0 pn=0000000a1b2d',
            '[5] AWDL pn rel v=2 epoch=5 n=1 tid=0 sn=71 pf=3 pn=0000000a1b2c last=000000000000 verdict=0 dst=0 tag=7 gen=7 site=nicRxProcessRFBs cpu=3',
            '[6] AWDL pn rel v=2 epoch=5 n=2 tid=0 sn=71 pf=1 pn=0000000a1b2c last=0000000a1b2c verdict=2 dst=0 tag=7 gen=7 site=nicRxProcessRFBs cpu=3',
            '[7] AWDL pn rel v=2 epoch=5 n=3 tid=0 sn=71 pf=3 pn=0000000a1b2c last=0000000a1b2c verdict=3 dst=0 tag=7 gen=7 site=qmHandleEventCheckReorderBubble cpu=1',
            '[8] AWDL census pn v=1 epoch=5 n=1 pn=0000000a1b2e retry=2',
            '[9] AWDL census pn v=1 epoch=5 n=2 pn=0000000a1b2f retry=1',
            '[10] AWDL pn end v=2 epoch=5 mode=2 seed=1 new=0 cont=1 drop[old=1 cont=0 hold=0 id=0 gen=2] '
            'would=1 unchecked=0 gate_pn=0 rekey=0 reset=0 feed[seed=1 raised=4 not_above=2] shadow=5 hold_ms=500',
        ]
        # a 0030 log (v=1 lines) still decodes
        old_log = [
            '[1] AWDL pn rel v=1 epoch=4 n=1 tid=0 sn=71 pf=3 pn=0000000a1b2c last=000000000000 verdict=0 site=nicRxProcessRFBs cpu=3',
            '[2] AWDL pn end v=1 epoch=4 mode=1 seed=1 new=0 cont=1 drop[old=1 cont=0 hold=0 id=0] '
            'would=0 unchecked=0 gate_pn=0 rekey=0 reset=0 hold_ms=500',
        ]
        o_raw, o_rel, o_sum, o_cpn = census.parse_pn_dmesg(old_log)
        assert o_rel[0]['verdict'] == 'seed' and 'dst' not in o_rel[0]
        assert o_sum[0]['counters']['pn_drop_old'] == 1 and 'pn_drop_gen' not in o_sum[0]['counters']
        # 0031 feed lines
        feed_log = [
            '[1] AWDL pn feed v=1 epoch=5 n=1 tid=0 sn=73 pn=0000000a1b2e last=0000000a1b2c res=2 tag=7 site=nicRxProcessRFBs cpu=3',
            '[2] AWDL pn feed v=1 epoch=5 n=2 tid=0 sn=73 pn=0000000a1b2e last=0000000a1b2e res=3 tag=7 site=nicRxProcessRFBs cpu=3',
        ]
        feeds = census.parse_pn_feed(feed_log)
        assert [f['result'] for f in feeds] == ['raised', 'not_above'] and feeds[0]['pn'] == 0xa1b2e
        for bad in ([feed_log[0], feed_log[0]], [feed_log[0].replace('res=2', 'res=0')],
                    [feed_log[0].replace('n=1 ', 'n=33 ')]):
            try:
                r = census.parse_pn_feed(bad)
                assert not r, bad
            except ValueError:
                pass
        assert census.parse_pn_feed([feed_log[0].replace('res=2', 'res=0')]) == []
        assert not census.parse_amsdu_dmesg(feed_log + pn_log)[0]
        raw_pn, rel, sums, cpn = census.parse_pn_dmesg(pn_log)
        assert [r['pn'] for r in raw_pn] == [0xa1b2c, 0xa1b2c, 0xa1b2d] and raw_pn[1]['retry']
        assert [r['verdict'] for r in rel] == ['seed', 'cont', 'drop_old']
        assert rel[0]['dst'] == 0 and rel[0]['tag'] == 7 and rel[0]['gen'] == 7
        assert rel[2]['site'] == 'qmHandleEventCheckReorderBubble' and rel[2]['cpu'] == 1
        assert [s_['kind'] for s_ in sums] == ['begin', 'end'] and sums[1]['counters']['pn_would'] == 1
        assert sums[0]['counters']['mode'] == 2 and sums[0]['counters']['hold_ms'] == 500
        assert sums[1]['counters']['pn_drop_gen'] == 2 and sums[1]['counters']['pn_feed_raised'] == 4 and \
            sums[1]['counters']['pn_feed_not_above'] == 2 and sums[1]['counters']['pn_shadow'] == 5
        assert [c_['retry'] for c_ in cpn] == [None, True]
        assert census.pn_consistency(raw_pn) == dict(rows=3, zero=0, copy_mismatch=0,
                                                     order_violations=0)
        bad_rows = [dict(epoch=1, tid=0, sn=1, pn=5), dict(epoch=1, tid=0, sn=1, pn=6),
                    dict(epoch=1, tid=0, sn=2, pn=0), dict(epoch=1, tid=0, sn=3, pn=2)]
        assert census.pn_consistency(bad_rows) == dict(rows=4, zero=1, copy_mismatch=1,
                                                       order_violations=1)
        # the amsdu parser ignores them, and they do not disturb its ordinal check
        a_s, a_r, a_j = census.parse_amsdu_dmesg(pn_log + [log[1]])
        assert not a_s and len(a_r) == 1
        for bad in ([pn_log[1].replace('sn=71', 'sn=9999')],
                    [pn_log[1], pn_log[1]], [pn_log[4], pn_log[4]],
                    [pn_log[1].replace('n=1 ', 'n=65 ')]):
            try:
                census.parse_pn_dmesg(bad)
                raise SystemExit('FAIL: bad pn line accepted: ' + bad[0])
            except ValueError:
                pass
        for ignored in (pn_log[1].replace('pn=0000000a1b2c', 'pn=0000000a1b2'),
                        pn_log[4].replace('verdict=0', 'verdict=8'),
                        pn_log[4].replace('pf=3', 'pf=4'),
                        pn_log[7].replace('retry=2', 'retry=3')):
            assert census.parse_pn_dmesg([ignored]) == ([], [], [], []), ignored
        # pn_checks: the generation drop counts like any drop, and a 0030 record has none
        gen = dict(base, pn_seed=1, pn_new=2, pn_cont=3, pn_drop_gen=4, dst_host=6, dst_null=4)
        assert census.pn_checks(gen) == {}
        assert census.pn_checks(dict(gen, pn_would=4, dst_host=10)) == {}
        assert census.pn_checks({k: v for k, v in enforce.items() if k not in census.AMSDU[51:]}) == {}
        # lines the regexes do not match are ignored, not decoded as something else
        assert census.parse_pn_dmesg([pn_log[1].replace('pn=0000000a1b2c', 'pn=0000000a1b2')]) == \
            ([], [], [], [])
        for text in ('"AWDL amsdu pn v=1 epoch=%u n=%d sn=%u tid=%u key=%u retry=%u "',
                     '"pn=%012llx\\n"',
                     '"AWDL pn rel v=2 epoch=%u n=%d tid=%u sn=%u pf=%u "',
                     '"pn=%012llx last=%012llx verdict=%d dst=%u tag=%u "',
                     '"gen=%u site=%ps cpu=%u\\n"',
                     '"AWDL pn feed v=1 epoch=%u n=%d tid=%u sn=%u "',
                     '"pn=%012llx last=%012llx res=%d tag=%u site=%ps cpu=%u\\n"',
                     '"AWDL pn %s v=2 epoch=%u mode=%u seed=%u new=%u cont=%u "',
                     '"drop[old=%u cont=%u hold=%u id=%u gen=%u] would=%u "',
                     '"unchecked=%u gate_pn=%u rekey=%u reset=%u "',
                     '"feed[seed=%u raised=%u not_above=%u] shadow=%u hold_ms=%u\\n"',
                     '"AWDL census pn v=1 epoch=%u n=%d pn=%012llx retry=%u\\n"'):
            assert text in src, text
        # every earlier line keeps its exact format (their regexes end in '$')
        for text in ('seg[own=%u other=%u unk=%u]\\n"',
                     '"AWDL census v=1 epoch=%u n=%d sn=%u tid=%u fmt=%u hdrtran=%u "'):
            assert text in src, text
        # Patch 0031 item 7: a log line carries no complete DA or SA. The reject dump is
        # the only line with frame addresses; its format masks the middle four bytes.
        body = src[src.index('static void awdl_amsdu_log('):]
        body = body[:body.index('\n}\n')]
        assert 'rej < AWDL_AMSDU_REJ_DA ||' in body and '(i < 12 && i % 6 >= 1 && i % 6 <= 4)) ? 0 : frame[hl + i]' in body
        assert '3a9ebebbd406' not in json.dumps(rejects) and '021122334455' not in json.dumps(rejects)
        print('PASS: 0030/0031 counters, PN invariants, old 39/51-counter records, v=1 and v=2 PN line parsing, feed lines, masked reject line')

    # kernel-log lines, ordinal checking, and the SN join against Block Acks
    lines = [
        '[1] AWDL census begin v=1 epoch=263 mon=0 fmt=2 rxd=36 ops=nic_rxd_v2_get_pkt_type rej[x',
        '[2] AWDL census v=1 epoch=263 n=1 sn=149 tid=0 fmt=0 hdrtran=1 len=594 rx=700 wlan=6 sta=6 grp=0x1f',
        '[3] AWDL census v=1 epoch=263 n=2 sn=153 tid=0 fmt=0 hdrtran=1 len=594 rx=700 wlan=6 sta=6 grp=0x1f',
        'noise line',
    ]
    rows, summaries = census.parse_dmesg(lines)
    assert [r['sn'] for r in rows] == [149, 153]
    assert summaries[0]['ops'] == 'nic_rxd_v2_get_pkt_type' and summaries[0]['kind'] == 'begin'
    acks = [dict(seq=150, amsdu=True, length=1172, block_ack_packets=[1]),
            dict(seq=153, amsdu=False, length=594, block_ack_packets=[2]),
            dict(seq=154, amsdu=False, length=594, block_ack_packets=[])]
    joined = census.join_acks(rows, acks)
    assert [(j['sn'], j['host_seen']) for j in joined] == [(150, False), (153, True)]
    try:
        census.parse_dmesg([lines[2]])
        raise SystemExit('FAIL: ordinal gap accepted')
    except ValueError:
        pass
    try:
        census.parse_dmesg([lines[1].replace('sn=149', 'sn=9999')])
        raise SystemExit('FAIL: out-of-bounds SN accepted')
    except ValueError:
        pass
    print('PASS: census log parsing, ordinal gap/bounds rejection, Block-Ack join')

    # Control-epoch client: payload matches the driver's op6 modes 3/4 exactly.
    ctl = work / 'ctl'
    subprocess.run(['cc', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Werror',
                    str(here.parents[1] / 'tools/awdl-census-ctl.c'), '-o', str(ctl)],
                   check=True)
    def dry(*a):
        r = subprocess.run([str(ctl), '--dry-run', *a], capture_output=True, text=True)
        return r.returncode, r.stdout.strip()
    assert dry('start', '7') == (0, '06 03 07 00 00')
    assert dry('start', '1') == (0, '06 03 01 00 00')
    assert dry('start', '60') == (0, '06 03 3c 00 00')
    assert dry('stop') == (0, '06 04 00 00 00')
    for bad in (('start', '0'), ('start', '61'), ('start', '-1'), ('start', '7x'),
                ('start', ''), ('start',), ('start', '7', '8'), ('stop', '1'),
                ('status',), ('enable', '3'), ()):
        assert dry(*bad)[0] == 2, bad
    # Same values the driver validator accepts (awdl_rf_check in gl_vendor.c).
    src = (tree / 'os/linux/gl_vendor.c').read_text()
    assert 'data[0] > 4' in src and 'data[0] == 3' in src
    assert 'static const' not in src.split('static bool awdl_rf_check')[1].split('}')[0]
    print('PASS: census control client payloads and bounds match the driver validator')
