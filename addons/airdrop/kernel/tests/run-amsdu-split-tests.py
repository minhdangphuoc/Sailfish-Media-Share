#!/usr/bin/env python3
"""Extract the raw A-MSDU handler of patch 0029 (and the packet-number check of
patches 0030 and 0031) from nic_rx.c and exercise it on the build host, together with the
driver's own observer, struct SW_RFB, nicRxFillSSN/nicRxFillEthTypeLen,
qmAmsduValidation and nicRxIndicatePackets. No device access.

usage: run-amsdu-split-tests.py <patched tree> [--base <earlier tree>]
                                [--census-lines <dmesg with E1 census lines>]

--base enables the source-level differential: files the patch must not touch
are byte-identical, nicRxProcessDataPacket and nicRxIndicatePackets only gained
lines, and (with a 0029 base) a transcript of the converted frames is
identical between the two trees apart from the new PN field.
--census-lines replays real 'AWDL census' lines instead of the built-in copy
of the E1 run of 17 November 2026.
"""
import argparse
import difflib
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
ap.add_argument('--census-lines', type=Path)
args = ap.parse_args()
tree = args.tree.resolve()


def read(root, rel):
    return (root / rel).read_text(encoding='utf-8', errors='surrogateescape')


def define(text, name):
    m = re.search(r'^#define[ \t]+' + name + r'\b((?:.*\\\n)*.*)\n', text, re.M)
    if not m:
        sys.exit('missing #define ' + name)
    return '#define ' + name + m.group(1) + '\n'


def block(text, pattern):
    m = re.search(pattern, text, re.M | re.S)
    if not m:
        sys.exit('missing ' + pattern)
    return m.group(0) + '\n'


def function(text, name):
    # a definition starts in column 0; calls are indented
    m = re.search(r'^(?![ \t])[^\n;{}]*\b' + name + r'\s*\([^;{}]*\)\s*\{', text, re.M)
    if not m:
        sys.exit('missing function ' + name)
    end, depth = m.end(), 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[m.start():end] + '\n'


nic_rx_c = read(tree, 'nic/nic_rx.c')
nic_rx_h = read(tree, 'include/nic/nic_rx.h')
mac_h = read(tree, 'include/nic/mac.h')
que_mgt = read(tree, 'nic/que_mgt.c')

types = ['/* generated from %s */\n' % tree]
for name in ('MAC_ADDR_LEN', 'ETH_HLEN', 'ETHER_HEADER_LEN', 'MASK_SC_SEQ_NUM_OFFSET',
             'MASK_FC_TYPE', 'MASK_FC_SUBTYPE', 'MASK_FC_TO_DS', 'MASK_FC_FROM_DS',
             'MASK_FC_PROTECTED_FRAME', 'MASK_FRAME_TYPE', 'MASK_TO_DS_FROM_DS',
             'MAC_FRAME_TYPE_DATA', 'MAC_FRAME_QOS_DATA', 'UNEQUAL_MAC_ADDR'):
    types.append(define(mac_h, name))
for name in ('RX_PAYLOAD_FORMAT_MSDU', 'RX_PAYLOAD_FORMAT_FIRST_SUB_AMSDU',
             'RX_PAYLOAD_FORMAT_MIDDLE_SUB_AMSDU', 'RX_PAYLOAD_FORMAT_LAST_SUB_AMSDU',
             'RX_STATUS_SEQ_NUM_OFFSET', 'RXM_IS_QOS_DATA_FRAME', 'RXM_IS_TO_DS',
             'RXM_IS_FROM_DS'):
    types.append(define(nic_rx_h, name))
types.append(define(read(tree, 'include/config.h'), 'CFG_RX_MAX_PKT_SIZE'))
privacy = read(tree, 'include/mgmt/privacy.h')
for name in ('NONE', 'WEP40', 'TKIP', 'TKIP_WO_MIC', 'CCMP', 'WEP104', 'BIP', 'WEP128',
             'WPI', 'CCMP_W_CCX', 'CCMP_256', 'GCMP_128', 'GCMP_256', 'GCM_WPI_128'):
    types.append(define(privacy, 'CIPHER_SUITE_' + name))
wlan_lib = read(tree, 'include/wlan_lib.h')
types.append(block(wlan_lib, r'^enum ENUM_CSUM_TYPE \{.*?^\};'))
types.append(block(wlan_lib, r'^enum ENUM_CSUM_RESULT \{.*?^\};'))
types.append(block(nic_rx_h, r'^enum ENUM_RX_PKT_DESTINATION \{.*?^\};'))
types.append(block(nic_rx_h, r'^enum ENUM_MAC_RX_GROUP_VLD \{.*?^\};'))
types.append(block(nic_rx_h, r'^enum \{\n\tAWDL_NOTE_READ_NOTREADY.*?^\};'))
types.append(block(read(tree, 'include/nic/nic_rxd_v2.h'),
                   r'^struct HW_MAC_RX_STS_GROUP_4 \{.*?^\};'))
types.append(block(read(tree, 'include/nic/nic_rxd_v2.h'),
                   r'^struct HW_MAC_RX_STS_GROUP_1 \{.*?^\};'))
HAS_PN = 'u4AwdlPnGen' in nic_rx_h
HAS_PN30 = 'awdl_pn.h' in nic_rx_c
types.append(block(nic_rx_h, r'^struct SW_RFB \{.*?^\};'))

fns = [function(nic_rx_c, 'nicRxFillSSN'), function(nic_rx_c, 'nicRxFillEthTypeLen'),
       function(que_mgt, 'qmAmsduValidation')]
indicate = function(nic_rx_c, 'nicRxIndicatePackets') if HAS_PN else ''
if HAS_PN:
    # patch 0031: a recycled RFB loses its mark, PN and tag; __nicRxReturnRFB must call it
    # before the RFB is queued, and the test harness's own return stub calls the same code
    clear_fn = function(nic_rx_c, 'nicRxAwdlRfbClear')
    for f in ('fgAwdlSub = FALSE', 'u8AwdlPn = 0', 'u4AwdlPnGen = 0', 'ucAwdlPnMode = 0'):
        assert f in clear_fn, 'nicRxAwdlRfbClear must reset ' + f
    ret_fn = function(nic_rx_c, '__nicRxReturnRFB')
    assert ret_fn.index('nicRxAwdlRfbClear(prSwRfb);') < ret_fn.index('KAL_ACQUIRE_SPIN_LOCK(prAdapter, SPIN_LOCK_RX_FREE_QUE)'), \
        '__nicRxReturnRFB must clear the mark before queueing the RFB'
if HAS_PN:
    # the release hook is the only change to the function (patch 0031 form)
    m = re.search(r'#if CFG_SUPPORT_ICS\n(\t\t/\*.*?\*/\n)(.*?)#endif\n\t\t/\*\*\n\t\t \* Collect RXV information', indicate, re.S)
    assert m, 'release hook block'
    hook = m.group(2)
    assert hook == (
        '\t\tif (unlikely(prRetSwRfb->fgAwdlSub)) {\n'
        '\t\t\tif (nicRxAwdlPnDrop(prAdapter, prRetSwRfb,\n'
        '\t\t\t\t\t__builtin_return_address(0)))\n'
        '\t\t\t\tprRetSwRfb->eDst = RX_PKT_DESTINATION_NULL;\n'
        '\t\t} else if (unlikely(prRetSwRfb->u4AwdlPnGen >=\n'
        '\t\t\t\tAWDL_PN_GEN_FIRST) &&\n'
        '\t\t\t   prRetSwRfb->eDst == RX_PKT_DESTINATION_HOST) {\n'
        '\t\t\tnicRxAwdlPnFeed(prAdapter, prRetSwRfb,\n'
        '\t\t\t\t__builtin_return_address(0));\n'
        '\t\t}\n'), 'release hook text'
    assert indicate.index('nicRxAwdlPnDrop') < indicate.index('nicRxProcessRxv') < \
        indicate.index('nicRxAwdlAmsduDst(prRetSwRfb, 0)') < indicate.index('nicRxProcessPacketToHost')
    assert indicate.count('nicRxAwdlPnDrop') == 1 and indicate.count('nicRxAwdlPnFeed') == 1
    # the hook runs at the top of the loop body, before anything reads eDst
    assert indicate.index('while (prRetSwRfb) {\n#if CFG_SUPPORT_ICS') < indicate.index('nicRxAwdlPnDrop')

start = nic_rx_c.index('/* Observation only:')
observer = nic_rx_c[start:nic_rx_c.index('static void nicRxExportAwdl(', start)]
begin = nic_rx_c.index('/* AWDL raw A-MSDU begin')
handler = nic_rx_c[begin:nic_rx_c.index('/* AWDL raw A-MSDU end */', begin)]
# The handler block must not contain anything but what is tested here.
assert 'nicRxProcessDataPacket' not in handler and handler.count('#if AWDL_RAW_AMSDU') == 1

# Structure of the seam in nicRxProcessDataPacket (the one part not executed).
body = function(nic_rx_c, 'nicRxProcessDataPacket')
seam = body.index('if (unlikely(!prSwRfb->fgHdrTran))')
assert body.index('nicRxExportAwdl(prAdapter, prSwRfb, TRUE);') < seam, \
    'raw export must still see the untouched MPDU'
assert body.index('prAdapter->fgTestMode == FALSE && fgDrop == FALSE') < seam
assert seam < body.index('awdl_sub_next:') < body.index('GLUE_SET_PKT_BSS_IDX') \
    < body.index('qmHandleRxPackets(prAdapter, prSwRfb)') \
    < body.index('nicRxIndicatePackets(prAdapter, prRetSwRfb)') \
    < body.index('goto awdl_sub_next;')
assert body.count('#if AWDL_RAW_AMSDU') == 3 and body.count('goto ') == 1
# RFBs dropped earlier are reused without being zeroed: the marker is cleared
# for every data frame before anything can read it.
assert body.index('prSwRfb->fgAwdlSub = FALSE;') < body.index('nicRxFillRFB(prAdapter, prSwRfb);')
if HAS_PN:
    # patch 0031: every data RFB is tagged right next to the marker reset, before anything reads it
    tag_line = ('\tprSwRfb->fgAwdlSub = FALSE;\n#if CFG_SUPPORT_ICS\n'
                '\t/* Patch 0031: generation the frame is received in (0 if not armed). */\n'
                '\tprSwRfb->u4AwdlPnGen = nicRxAwdlPnTag(prAdapter);\n#endif\n\n\tnicRxFillRFB(prAdapter, prSwRfb);')
    assert tag_line in body, 'tag line'
    assert body.count('u4AwdlPnGen') == 1
assert re.search(r'#if CFG_SUPPORT_ICS && !CFG_SUPPORT_WIFI_SYSDVT\n#define AWDL_RAW_AMSDU 1',
                 nic_rx_c), 'handler must be compiled out with the SYSDVT block'
print('PASS: seam order (after sanity, checksum fill and raw export; one RFB per pass)')

if HAS_PN:
    # Patch 0031 orders the translated feed against the converted check by the release
    # order. That holds on the RX path and the bubble-timeout flush only because each pops
    # and indicates inside one SPIN_LOCK_RX_DIRECT section, and HAL_IS_RX_DIRECT is a
    # constant TRUE in this build. Pin all three; if one changes, the argument is void.
    direct = re.compile(r'if \(HAL_IS_RX_DIRECT\(prAdapter\)\) \{\s*KAL_ACQUIRE_SPIN_LOCK_BH\(prAdapter,\s*SPIN_LOCK_RX_DIRECT\);\s*'
                        r'nicRxProcessDataPacket\(\s*prAdapter,\s*prSwRfb\);\s*'
                        r'KAL_RELEASE_SPIN_LOCK_BH\(prAdapter,\s*SPIN_LOCK_RX_DIRECT\);')
    assert len(direct.findall(nic_rx_c)) == 2, 'nicRxProcessDataPacket must run under SPIN_LOCK_RX_DIRECT (2 sites)'
    bubble = function(que_mgt, 'qmFlushTimeoutReorderBubble')
    assert re.search(r'KAL_ACQUIRE_SPIN_LOCK_BH\(prAdapter, SPIN_LOCK_RX_DIRECT\);\s*'
                     r'qmHandleEventCheckReorderBubble\(prAdapter, prReorderQueParm\);\s*'
                     r'KAL_RELEASE_SPIN_LOCK_BH\(prAdapter, SPIN_LOCK_RX_DIRECT\);', bubble), \
        'qmFlushTimeoutReorderBubble must hold SPIN_LOCK_RX_DIRECT around qmHandleEventCheckReorderBubble'
    assert re.search(r'-DCFG_RX_DIRECT=1\b', read(tree, 'Kbuild.6858')), 'CFG_RX_DIRECT=1'
    assert re.search(r'#define HAL_IS_RX_DIRECT\(_prAdapter\) \\\n\t\(\(CFG_RX_DIRECT\) \? TRUE : FALSE\)',
                     read(tree, 'include/nic/hal.h')), 'HAL_IS_RX_DIRECT is not the CFG_RX_DIRECT constant'
    print('PASS: release-order pins (nicRxProcessDataPacket and the bubble flush run under SPIN_LOCK_RX_DIRECT; '
          'CFG_RX_DIRECT=1 makes HAL_IS_RX_DIRECT constant)')

# Lines patch 0030 replaced in files it extends (signature and call changes of its
# own functions, the comment of the counter block); nothing else may be removed.
REMOVED_BY_0030 = {
    'nic/nic_rx.c': {
        '', '{',	# structural: the replaced Set() and the new functions around it
        'void nicRxAwdlRawAmsduSet(struct ADAPTER *ad, uint8_t on)', '\tif (on)',
        '\telse if (READ_ONCE(awdl_amsdu_owner) == ad)', '\tuint8_t pf)',
        '\tbool prot = false;', '\t\t\tawdl_amsdu_pf(i, n));',
        '\tawdl_amsdu_view(rfb, &hdr, frame, &first, g4_off, awdl_amsdu_pf(0, n));'},
    'include/nic/nic_rx.h': {'void nicRxAwdlRawAmsduSet(struct ADAPTER *ad, uint8_t on);'},
    'include/nic/awdl_census.h': {
        '/* Raw A-MSDU handling counters (patch 0029), one epoch like the census.',
        ' * A "candidate" is an untranslated QoS Data frame to our own MAC with the',
        ' * A-MSDU Present bit. Every candidate that reaches the data path ends in',
        ' * exactly one of: SANITY_*, MODE_OFF, GATE_*, PARSE_*, NORFB, OK.'},
}
# Patch 0031 replaced exactly these lines of 0030 (the release hook, the generation and
# seed handling, the PN check, the log formats, and the STA/BSS rules, which moved
# unchanged into awdl_amsdu_peer). Anything else lost is a failure.
REMOVED_BY_0031 = {
    'nic/nic_rx.c': {
        '\t\t\t"AWDL pn rel v=1 epoch=%u n=%d tid=%u sn=%u pf=%u "',
        '\t\t\t"pn=%012llx last=%012llx verdict=%d site=%ps cpu=%u\\n",',
        '\t\t\t(unsigned long long)last, verdict, site,',
        '\t\t\t__builtin_return_address(0)))',
        '\t\t\tawdl_amsdu_pf(i, n), pn);',
        '\t\t\tprRetSwRfb->eDst = RX_PKT_DESTINATION_NULL;',
        '\t\t    nicRxAwdlPnDrop(prAdapter, prRetSwRfb,',
        '\t\t    prRetSwRfb->eDst == RX_PKT_DESTINATION_HOST &&',
        '\t\t"AWDL pn %s v=1 epoch=%u mode=%u seed=%u new=%u cont=%u "',
        '\t\t"drop[old=%u cont=%u hold=%u id=%u] would=%u unchecked=%u "',
        '\t\t"gate_pn=%u rekey=%u reset=%u hold_ms=%u\\n",',
        '\t\t/* Converted sub-frames: strict per-TID PN check in release order */',
        '\t\tAWDL_AMSDU_C_PN_DROP_ID };',
        '\t\tawdl_pn.gen = awdl_pn_gen;',
        '\t\tawdl_pn_table_clear(&awdl_pn);',
        '\t\tc[AWDL_AMSDU_C_PN_DROP_ID], c[AWDL_AMSDU_C_PN_WOULD],',
        '\t\tif (READ_ONCE(awdl_amsdu_mode) != 2) {',
        '\t\tif (unlikely(prRetSwRfb->fgAwdlSub) &&',
        '\t\tlast = awdl_pn.tid[tid].pn;',
        '\t\tmsecs_to_jiffies(AWDL_PN_REKEY_HOLD_MS));',
        '\t\tpn);',
        '\t\treturn AWDL_AMSDU_C_GATE_BSS;',
        '\t\treturn AWDL_AMSDU_C_GATE_STA;',
        '\t\treturn false;',
        '\t\trfb->u2SSN, rfb->ucPayloadFormat, &reset);',
        '\t\trfb->ucWlanIdx, rfb->ucStaRecIdx, rfb->ucTid, rfb->u8AwdlPn,',
        '\t\tw[i / 4] = (w[i / 4] << 8) | frame[hl + i];',
        '\t    !IS_BSS_ACTIVE(bss) ||',
        '\t    bss->eConnectionState != MEDIA_STATE_CONNECTED ||',
        '\t    bss->eCurrentOPMode != OP_MODE_INFRASTRUCTURE ||',
        '\t    bss->prStaRecOfAP != sta)',
        '\t    rfb->ucWlanIdx != sta->ucWlanIndex)',
        '\t"rekey hold covers the reorder timeout");',
        '\tatomic_inc(&awdlAmsdu[counter[verdict]]);',
        '\tawdl_pn_gen++;',
        '\tbool reset, hold;',
        '\tbss = GET_BSS_INFO_BY_INDEX(ad, sta->ucBssIndex);',
        '\thold = awdl_pn_rekeyed && time_before(now, awdl_pn_rekey_at +',
        '\tif (!awdl_pn_dropped(verdict))',
        '\tif (!bss || !IS_BSS_AIS(bss) ||',
        '\tif (!rfb->u8AwdlPn || READ_ONCE(awdl_amsdu_owner) != ad || !mode)',
        '\tif (!sta || !sta->fgIsInUse || sta->ucStaState != STA_STATE_3 ||',
        '\tif (READ_ONCE(awdl_amsdu_owner) == ad)',
        '\tif (mode == 2) {',
        '\tif (tid < AWDL_PN_TIDS)',
        '\tuint32_t tid = rfb->ucTid;',
        '\tuint8_t mode = READ_ONCE(awdl_amsdu_mode);',
        '\tuint8_t pf, uint64_t pn)',
        '\tunsigned long flags, now = jiffies;',
        '\tverdict = awdl_pn_table_check(&awdl_pn, awdl_pn_gen, hold,',
        ' * True: drop it. Observe mode only',
        ' * counts. Sub-frames without a PN (open BSS) and any frame once the role is',
        ' * host (patch 0030, decision in awdl_pn.h). site is the caller of',
        ' * must outlast twice that. It is logged with each epoch.',
        ' * non-zero mode) clears the PN table; a renewal does not come through here.',
        ' * over are not checked. Translated frames never get here.',
        ' * queued it): converted sub-frames decrypted with the old key may still be in',
        ' * rekey hold is derived, not measured: a frame decrypted with the old key can',
        " * the host pipeline and must not seed the table of the new key's PN space.",
        ' * wait in the reorder buffer for QM_RX_BA_ENTRY_MISS_TIMEOUT_MS, so the hold',
        '/* PN replay check (patch 0030), see awdl_pn.h; state below the observer. The',
        '/* Release-order PN check of a marked sub-frame that is about to go to the',
        'static struct awdl_pn_table awdl_pn;',
        'static uint32_t awdl_pn_gen;',
        'static_assert(AWDL_PN_REKEY_HOLD_MS >= 2 * QM_RX_BA_ENTRY_MISS_TIMEOUT_MS,',
    },
}
LOG_CHANGED_BY_0031 = {'AWDL pn %s v=1 epoch=%u mode=%u seed=%u new=%u cont=%u ',
                       'AWDL pn rel v=1 epoch=%u n=%d tid=%u sn=%u pf=%u '}
UNTOUCHED = ('nic/que_mgt.c', 'nic/nic_rxd_v2.c', 'os/linux/gl_kal.c', 'mgmt/privacy.c',
             'mgmt/arp_mon.c', 'include/wsys_cmd_handler_fw.h',
             'os/linux/hif/common/kal_pdma.c')
base = None
if args.base:
    base = args.base.resolve()
    for rel in UNTOUCHED:
        assert (tree / rel).read_bytes() == (base / rel).read_bytes(), rel + ' differs'
    base_nic_rx = read(base, 'nic/nic_rx.c')
    base_seam = 'awdl_sub_next:' in base_nic_rx
    old = function(base_nic_rx, 'nicRxProcessDataPacket').splitlines()
    new = body.splitlines()
    removed = [l for l in difflib.ndiff(old, new) if l.startswith('- ')]
    assert not removed, 'nicRxProcessDataPacket lost or changed lines: %r' % removed[:3]
    added = [l[2:] for l in difflib.ndiff(old, new) if l.startswith('+ ')]
    base_tagged = 'u4AwdlPnGen' in base_nic_rx
    if base_seam and HAS_PN and not base_tagged:
        # relative to 0030 the function gains only the tag line (with its guard and comment)
        assert added == ['#if CFG_SUPPORT_ICS',
                         '\t/* Patch 0031: generation the frame is received in (0 if not armed). */',
                         '\tprSwRfb->u4AwdlPnGen = nicRxAwdlPnTag(prAdapter);', '#endif'], \
            'nicRxProcessDataPacket changed beyond the tag line: %r' % added[:6]
    elif base_seam:
        assert not added, 'nicRxProcessDataPacket changed after the 0029 seam: %r' % added[:3]
    else:
        assert 20 < len(added) < 40, len(added)
    if HAS_PN and base_seam:
        old_i = function(base_nic_rx, 'nicRxIndicatePackets').splitlines()
        new_i = indicate.splitlines()
        if 'u4AwdlPnGen' in base_nic_rx:
            assert not [l for l in difflib.ndiff(old_i, new_i) if l.startswith('- ')], \
                'nicRxIndicatePackets lost or changed lines'
        else:
            assert 'nicRxAwdlPnDrop' in base_nic_rx, \
                'the base tree has no 0030 release hook: use the 0030 tree as --base'
            # relative to 0030 the function differs only inside the release hook block
            def strip(lines):
                text = '\n'.join(lines)
                return re.sub(r'#if CFG_SUPPORT_ICS\n\t\t/\*.*?\*/\n.*?#endif\n(?=\t\t/\*\*\n\t\t \* Collect RXV)',
                              '#HOOK\n', text, flags=re.S)
            assert strip(old_i) == strip(new_i) and '#HOOK' in strip(new_i), \
                'nicRxIndicatePackets differs outside the release hook block'
        added_i = [l for l in difflib.ndiff(old_i, new_i) if l.startswith('+ ')]
    for rel in ('nic/nic_rx.c', 'include/nic/nic_rx.h', 'include/nic/awdl_census.h',
                'os/linux/hif/common/kal_pdma.c'):
        a = read(base, rel).splitlines()
        b = read(tree, rel).splitlines()
        lost = [l[1:] for l in difflib.unified_diff(a, b, lineterm='', n=0)
                if l.startswith('-') and not l.startswith('---')]
        if base_seam and HAS_PN and 'u4AwdlPnGen' not in read(base, 'include/nic/nic_rx.h'):
            lost = [l for l in lost if l not in REMOVED_BY_0031.get(rel, ())]
        elif base_seam and HAS_PN30:
            lost = [l for l in lost if l not in REMOVED_BY_0030.get(rel, ())]
        assert not lost, rel + ' lost lines: %r' % lost[:3]
    # No aggregation, BA or scatter setting is touched anywhere in the tree.
    kb = read(tree, 'Kbuild.6858')
    assert '-DCFG_SUPPORT_PDMA_SCATTER=0' in kb and 'SNIFFER_RADIOTAP' not in kb
    if HAS_PN and base_seam:
        # every log format that exists in the base tree is unchanged
        for rel in ('nic/nic_rx.c', 'os/linux/gl_vendor.c'):
            new_text = read(tree, rel)
            for lit in re.findall(r'"((?:AWDL|AWDL amsdu|seg\[|gate\[|dst\[)[^"\n]*)"', read(base, rel)):
                if lit in LOG_CHANGED_BY_0031 and 'u4AwdlPnGen' not in read(base, 'include/nic/nic_rx.h'):
                    continue	# the two PN lines patch 0031 versions (v=2), asserted by the tests
                assert '"' + lit + '"' in new_text, 'log format changed: ' + lit
        # key-install hooks: pairwise only, before the group-key branch, both paths intact
        cmd = read(tree, 'nic/nic_cmd_event.c')
        fn = function(cmd, 'nicCmdEventDetectReplayInfo')
        assert fn.count('nicRxAwdlPnRekey(prAdapter)') == 1
        assert re.search(r'#if CFG_SUPPORT_ICS\n[^\n]*\n\tif \(ucKeyType\)\n\t\tnicRxAwdlPnRekey\(prAdapter\);\n#endif\n',
                         fn) and fn.index('nicRxAwdlPnRekey') < fn.index('if (!ucKeyType && ucKeyId < 4)')
        assert fn.index('IS_BSS_INDEX_AIS') < fn.index('nicRxAwdlPnRekey')
        assert cmd.count('nicCmdEventDetectReplayInfo(prAdapter, prCmdKey->ucKeyId,') == 1
        assert 'nicCmdEventDetectReplayInfo(prAdapter, tag->ucKeyId,' in read(tree, 'nic/nic_uni_cmd_event.c')
        assert read(tree, 'nic/nic_uni_cmd_event.c') == read(base, 'nic/nic_uni_cmd_event.c')
        oid = read(tree, 'common/wlan_oid.c')
        assert oid.count('nicRxAwdlPnRekey(prAdapter)') == 1
        pos = oid.index('nicRxAwdlPnRekey(prAdapter)')
        assert 'prStaRec->fgTransmitKeyExist = TRUE;' in oid[pos - 500:pos]
        # AIS key of the AP only: not a P2P/GO key, not a TDLS peer key
        assert ('if (IS_BSS_AIS(prBssInfo) &&\n\t\t\t    prStaRec == prBssInfo->prStaRecOfAP)\n\t\t\t\t'
                'nicRxAwdlPnRekey(prAdapter);') in oid[pos - 120:pos + 40], 'OID rekey hook guard'
        assert 'if (prCmdKey->ucKeyType) {\t/* RSN STA */' in oid[:pos][-900:]
        assert oid[pos:pos + 200].count('#endif') >= 1
        # nothing else of the 0029 tree moved (changed set is exactly the 0030 set)
        print('PASS: key-install hooks (pairwise only, before the group-key branch, both call '
              'paths present) and unchanged log formats')
    print('PASS: source differential against %s (untouched files identical, '
          'data path only gained %d lines)' % (base.name, len(added)))
else:
    print('SKIP: source differential (no --base tree given)')

E1_LINES = None
if args.census_lines:
    rows = []
    for line in args.census_lines.read_text(errors='replace').splitlines():
        m = re.search(r'AWDL census v=1 epoch=\d+ n=\d+ sn=(\d+) tid=(\d+) fmt=\d+ '
                      r'hdrtran=(\d) len=(\d+) rx=\d+ wlan=(\d+)', line)
        if m:
            rows.append(tuple(map(int, m.groups())))
    assert rows, 'no census lines in ' + str(args.census_lines)
    E1_LINES = rows
else:
    # (sn, tid, hdrtran, len, wlan) of the 44 census lines of the E1 run
    agg = lambda sn: (sn, 0, 0, 1152, 6)
    one = lambda sn: (sn, 0, 1, 554, 6)
    E1_LINES = ([agg(71), agg(72), one(73), agg(74), one(75)] +
                [agg(s) for s in range(76, 84)] +
                [agg(84), agg(84), agg(85)] + [agg(84), agg(85)] * 4 +
                [(2611, 0, 0, 1310, 255), (2634, 0, 0, 1310, 255)] +
                [agg(s) for s in range(86, 90)] + [one(90)] * 5 +
                [agg(91), one(90), agg(91), one(92)] +
                [agg(s) for s in range(93, 98)])
    assert len(E1_LINES) == 44

with tempfile.TemporaryDirectory(prefix='awdl-amsdu-split-') as work:
    work = Path(work)
    (work / 'amsdu-types.h').write_text(''.join(types), errors='surrogateescape')
    (work / 'amsdu-fns.h').write_text(''.join(fns), errors='surrogateescape')
    (work / 'observer.h').write_text(observer.replace('%ps', '%p'), errors='surrogateescape')
    (work / 'handler.h').write_text(handler.replace('%ps', '%p'), errors='surrogateescape')
    (work / 'indicate.h').write_text(indicate + (clear_fn if HAS_PN else ''), errors='surrogateescape')
    (work / 'napi.h').write_text(
        function(nic_rx_c, 'nicRxEnqueueRfbMainToNapi') + function(nic_rx_c, 'nicRxIndicateRfbMainToNapi')
        if HAS_PN else '', errors='surrogateescape')
    (work / 'e1.txt').write_text(''.join('%d %d %d %d %d\n' % r for r in E1_LINES))
    cflags = ['-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
              '-Wno-unused-parameter', '-Wno-unused-function', '-pthread', '-rdynamic',
              '-fsanitize=address,undefined', '-fno-sanitize-recover=all']
    incs = ['-I' + str(work), '-I' + str(here), '-I' + str(tree / 'include/nic')]
    subprocess.run(['cc', *cflags, *incs, *(['-DHAVE_PN', '-DHAVE_PN30'] if HAS_PN else []),
                    str(here / 'test_awdl_amsdu_split.c'), '-o', str(work / 'test')],
                   check=True)
    env = {**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'}
    cmd = [str(work / 'test'), str(work / 'e1.txt')]
    subprocess.run(cmd + ['200000', '--dump', str(work / 'new.txt')], check=True, env=env)
    new_dump = (work / 'new.txt').read_text()

if base is not None and HAS_PN and 'awdl_sub_next:' in read(base, 'nic/nic_rx.c'):
    # The same frames through the 0029 handler: identical transcript.
    bnic = read(base, 'nic/nic_rx.c')
    bb = bnic.index('/* AWDL raw A-MSDU begin')
    bhandler = bnic[bb:bnic.index('/* AWDL raw A-MSDU end */', bb)]
    bstart = bnic.index('/* Observation only:')
    bobserver = bnic[bstart:bnic.index('static void nicRxExportAwdl(', bstart)]
    btypes = [t for t in types]
    btypes[-1] = block(read(base, 'include/nic/nic_rx.h'), r'^struct SW_RFB \{.*?^\};')
    with tempfile.TemporaryDirectory(prefix='awdl-amsdu-split-base-') as work:
        work = Path(work)
        (work / 'amsdu-types.h').write_text(''.join(btypes), errors='surrogateescape')
        (work / 'amsdu-fns.h').write_text(''.join(fns), errors='surrogateescape')
        (work / 'observer.h').write_text(bobserver.replace('%ps', '%p'), errors='surrogateescape')
        (work / 'handler.h').write_text(bhandler.replace('%ps', '%p'), errors='surrogateescape')
        (work / 'e1.txt').write_text(''.join('%d %d %d %d %d\n' % r for r in E1_LINES))
        base_pn = 'u4AwdlPnGen' not in read(base, 'include/nic/nic_rx.h')
        (work / 'indicate.h').write_text(function(bnic, 'nicRxIndicatePackets') if base_pn else '',
                                         errors='surrogateescape')
        (work / 'napi.h').write_text('')
        subprocess.run(['cc', *cflags, *(['-DHAVE_PN30'] if base_pn else []), '-I' + str(work), '-I' + str(here),
                        '-I' + str(base / 'include/nic'),
                        str(here / 'test_awdl_amsdu_split.c'), '-o', str(work / 'test')],
                       check=True)
        subprocess.run([str(work / 'test'), str(work / 'e1.txt'), '1000', '--dump',
                        str(work / 'old.txt')], check=True, env=env)
        old_dump = (work / 'old.txt').read_text()
    assert old_dump == new_dump, 'transcript differs from the base tree'
    print('PASS: transcript of %d converted/untouched frames identical to the base tree handler '
          '(every field and the whole buffer, incl. a replay-free in-order enforce stream with translated frames interleaved: same frames, same order, 0 PN drops in both)' % len(new_dump.splitlines()))
