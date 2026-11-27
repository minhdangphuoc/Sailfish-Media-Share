#!/usr/bin/env python3
"""Mutation check of the host tests of patches 0030 and 0031: introduce one deliberate fault at a time
into a scratch view of the tree and require that at least one test runner fails.

usage: run-mutation-checks.py <patched tree> --base <earlier tree> [--only NAME]

The scratch view is a forest of symlinks to the real tree with only the mutated file
replaced by a modified copy, so nothing in the real tree is touched. A mutant that does
not compile is reported as INVALID (it is not evidence); every other mutant must be
KILLED by a runner. Exit status 1 if one survives. No device access.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('tree', type=Path)
ap.add_argument('--base', type=Path, required=True)
ap.add_argument('--only')
args = ap.parse_args()
tree, base = args.tree.resolve(), args.base.resolve()

# (name, file, old text (exactly once), new text)
M = []
def mut(name, rel, old, new):
    M.append((name, rel, old, new))

PN = 'include/nic/awdl_pn.h'
RX = 'nic/nic_rx.c'
GEO = 'include/nic/awdl_rf_geom.h'
VEN = 'os/linux/gl_vendor.c'
mut('pn: >= for >', PN, '	if (pn > t->pn) {', '	if (pn >= t->pn) {')
mut('pn: byte order swapped', PN,
    'return (uint64_t)b[0] | ((uint64_t)b[1] << 8) | ((uint64_t)b[2] << 16) |\n\t\t((uint64_t)b[3] << 24) | ((uint64_t)b[4] << 32) |\n\t\t((uint64_t)b[5] << 40);',
    'return (uint64_t)b[5] | ((uint64_t)b[4] << 8) | ((uint64_t)b[3] << 16) |\n\t\t((uint64_t)b[2] << 24) | ((uint64_t)b[1] << 32) |\n\t\t((uint64_t)b[0] << 40);')
mut('pn: DROP_OLD closes open again', PN, '	return AWDL_PN_DROP_OLD;\n}', '	t->open = 0;\n	return AWDL_PN_DROP_OLD;\n}')
mut('pn: LAST does not close', PN, '		if (pf == AWDL_PN_PF_LAST)\n			t->open = 0;\n', '')
mut('pn: tag verdict ignores the hold tag', PN, '	if (tag == AWDL_PN_TAG_HOLD)\n		return AWDL_PN_DROP_HOLD;\n', '')
mut('pn: tag verdict always -1', PN, '	if (tag != t->gen)\n		return AWDL_PN_DROP_GEN;\n	return -1;', '	(void)t;\n	return -1;')
mut('pn: check ignores the tag', PN, '	verdict = awdl_pn_tag_verdict(t, tag);\n	if (verdict >= 0)\n		return verdict;\n', '	(void)tag;\n')
mut('pn: identity change ignored', PN, '	if (t->ident_valid && (t->wlan != wlan || t->sta != sta))\n		return AWDL_PN_DROP_ID;', '	if (0)\n		return AWDL_PN_DROP_ID;')
mut('pn: identity mismatch resets the table again', PN, '	if (t->ident_valid && (t->wlan != wlan || t->sta != sta))\n		return AWDL_PN_DROP_ID;', '	if (t->ident_valid && (t->wlan != wlan || t->sta != sta)) {\n		t->gen = awdl_pn_next_gen(t->gen);\n		awdl_pn_table_reset(t, true);\n		*reset = true;\n		return AWDL_PN_DROP_ID;\n	}')
mut('pn: continuation sn not compared', PN, 'pn != t->pn || sn != t->sn)', 'pn != t->pn)')
mut('pn: continuation pn not compared', PN, 'pn != t->pn || sn != t->sn)', 'sn != t->sn)')
mut('pn: dropped continuation sets identity', PN, '	if (!awdl_pn_dropped(verdict) && !t->ident_valid) {', '	if (!t->ident_valid) {')
mut('pn: next_gen can return 0 or 1', PN, '	return g < AWDL_PN_GEN_FIRST ? AWDL_PN_GEN_FIRST : g;', '	return g;')
mut('pn: feed assigns the PN without the max', PN, '	if (pn > e->pn) {\n		e->pn = pn;', '	if (1) {\n		e->pn = pn;')
mut('pn: feed ignores the tag', PN, '	if (tag != t->gen || tid >= AWDL_PN_TIDS || pn == 0 ||', '	if ((tag & 0) != 0 || tid >= AWDL_PN_TIDS || pn == 0 ||')
mut('pn: feed ignores the identity', PN, '	    (t->ident_valid && (t->wlan != wlan || t->sta != sta)))\n		return AWDL_PN_FEED_IGNORED;', '	    0)\n		return AWDL_PN_FEED_IGNORED;')
mut('pn: feed accepts PN 0', PN, 'tid >= AWDL_PN_TIDS || pn == 0 ||\n	    (t->ident_valid', 'tid >= AWDL_PN_TIDS ||\n	    (t->ident_valid')
mut('pn: rekey seed pn=0 reset drops valid', PN, '	for (i = 0; i < AWDL_PN_TIDS; i++)\n		t->tid[i].valid = 1;\n}', '	for (i = 0; i < AWDL_PN_TIDS; i++)\n		t->tid[i].valid = 0;\n}')
mut('driver: group-1 valid bit not tested', RX, '	if (!(rfb->ucGroupVLD & BIT(RX_GROUP_VLD_1)) || !g1 ||\n	    !awdl_diag_span(rfb, g1, sizeof(*g1), CFG_RX_MAX_PKT_SIZE) ||\n	    (const uint8_t *)g1 + sizeof(*g1) > (const uint8_t *)rfb->pvHeader ||',
    '	if (!g1 ||\n	    !awdl_diag_span(rfb, g1, sizeof(*g1), CFG_RX_MAX_PKT_SIZE) ||\n	    (const uint8_t *)g1 + sizeof(*g1) > (const uint8_t *)rfb->pvHeader ||')
mut('driver: group-1 span test off by one', RX, '(const uint8_t *)g1 + sizeof(*g1) > (const uint8_t *)rfb->pvHeader ||', '(const uint8_t *)g1 + sizeof(*g1) - 1 > (const uint8_t *)rfb->pvHeader ||')
mut('driver: group-1 span test dropped', RX, '	    !awdl_diag_span(rfb, g1, sizeof(*g1), CFG_RX_MAX_PKT_SIZE) ||\n	    (const uint8_t *)g1 + sizeof(*g1) > (const uint8_t *)rfb->pvHeader ||', '	    (const uint8_t *)g1 + sizeof(*g1) > (const uint8_t *)rfb->pvHeader ||')
mut('driver: group-1 span strict at the buffer start', RX, '	    !awdl_diag_span(rfb, g1, sizeof(*g1), CFG_RX_MAX_PKT_SIZE) ||\n	    (const uint8_t *)g1 + sizeof(*g1) > (const uint8_t *)rfb->pvHeader ||', '	    !awdl_diag_span(rfb, (const uint8_t *)g1 - 1, sizeof(*g1) + 1, CFG_RX_MAX_PKT_SIZE) ||\n	    (const uint8_t *)g1 + sizeof(*g1) > (const uint8_t *)rfb->pvHeader ||')
mut('driver: key id not checked', RX, '	    rfb->ucKeyID > 3)', '	    0)')
mut('driver: key id 4 accepted', RX, '	    rfb->ucKeyID > 3)', '	    rfb->ucKeyID > 4)')
mut('driver: zero PN accepted', RX, '	return *pn != 0;', '	return true;')
mut('driver: PN not stored in the sub-frames', RX, '	rfb->u8AwdlPn = pn;\n', '')
mut('driver: clone tag not copied', RX, '	rfb->u4AwdlPnGen = tag;\n', '')
mut('driver: tag line removed from nicRxProcessDataPacket', RX, '	prSwRfb->u4AwdlPnGen = nicRxAwdlPnTag(prAdapter);\n', '')
mut('driver: marked frames only for HOST reach the check', RX, '		if (unlikely(prRetSwRfb->fgAwdlSub)) {\n			if (nicRxAwdlPnDrop(', '		if (unlikely(prRetSwRfb->fgAwdlSub) && prRetSwRfb->eDst == RX_PKT_DESTINATION_HOST) {\n			if (nicRxAwdlPnDrop(')
mut('driver: unmarked frames reach the check', RX, '		if (unlikely(prRetSwRfb->fgAwdlSub)) {\n			if (nicRxAwdlPnDrop(', '		if (1) {\n			if (nicRxAwdlPnDrop(')
mut('driver: feed call removed from the hook', RX, '			nicRxAwdlPnFeed(prAdapter, prRetSwRfb,\n				__builtin_return_address(0));\n', '')
mut('driver: feed for frames not bound for the host', RX, '			   prRetSwRfb->eDst == RX_PKT_DESTINATION_HOST) {\n			nicRxAwdlPnFeed(', '			   1) {\n			nicRxAwdlPnFeed(')
mut('driver: feed sets eDst NULL', RX, '	spin_unlock_irqrestore(&awdl_pn_lock, flags);\n	if (res == AWDL_PN_FEED_IGNORED)', '	spin_unlock_irqrestore(&awdl_pn_lock, flags);\n	rfb->eDst = RX_PKT_DESTINATION_NULL;\n	if (res == AWDL_PN_FEED_IGNORED)')
mut('driver: observe mode drops', RX, '	if (rfb->ucAwdlPnMode == 2) {\n		atomic_inc(&awdlAmsdu[AWDL_AMSDU_C_PN_WOULD]);\n		return false;\n	}\n', '	if (rfb->ucAwdlPnMode == 2)\n		atomic_inc(&awdlAmsdu[AWDL_AMSDU_C_PN_WOULD]);\n')
mut('driver: mode read from the global instead of the frame', RX, '	if (rfb->ucAwdlPnMode == 2) {', '	if (READ_ONCE(awdl_amsdu_mode) == 2) {')
mut('driver: frames not bound for the host reach the table', RX, '	if (rfb->eDst != RX_PKT_DESTINATION_HOST) {\n		/* Not bound', '	if (0) {\n		/* Not bound')
mut('driver: recycled RFB keeps its PN and tag', RX, '	prSwRfb->u8AwdlPn = 0;\n	prSwRfb->u4AwdlPnGen = 0;\n	prSwRfb->ucAwdlPnMode = 0;\n', '')
mut('driver: recycled RFB keeps its mark', RX, '	prSwRfb->fgAwdlSub = FALSE;\n	prSwRfb->u8AwdlPn = 0;', '	prSwRfb->u8AwdlPn = 0;')
mut('driver: return path does not clear the mark', RX, '	nicRxAwdlRfbClear(prSwRfb);\n#endif', '#endif')
mut('driver: feed takes non-QoS frames', RX, '!awdl_amsdu_qos(rfb) || tid >= CFG_RX_MAX_BA_TID_NUM', 'tid >= CFG_RX_MAX_BA_TID_NUM')
mut('driver: QoS test accepts a missing group 4', RX, '	return (rfb->ucGroupVLD & BIT(RX_GROUP_VLD_4)) && g4 &&\n		awdl_diag_span(rfb, g4, sizeof(*g4), CFG_RX_MAX_PKT_SIZE) &&\n		RXM_IS_QOS_DATA_FRAME(HAL_RX_STATUS_GET_FRAME_CTL_FIELD(g4));', '	return !(rfb->ucGroupVLD & BIT(RX_GROUP_VLD_4)) || !g4 ||\n		(awdl_diag_span(rfb, g4, sizeof(*g4), CFG_RX_MAX_PKT_SIZE) &&\n		RXM_IS_QOS_DATA_FRAME(HAL_RX_STATUS_GET_FRAME_CTL_FIELD(g4)));')
mut('driver: reject mask only by position', RX, '((rej < AWDL_AMSDU_REJ_DA ||\n			(i < 12', '((0 ||\n			(i < 12')
mut('driver: first start keeps the table', RX, '		awdl_pn_table_reset(&awdl_pn, false);\n', '')
mut('driver: start does not bump the generation', RX, '		awdl_pn.gen = awdl_pn_next_gen(awdl_pn.gen);\n		awdl_pn_table_reset(&awdl_pn, false);\n', '		awdl_pn_table_reset(&awdl_pn, false);\n')
mut('driver: stop does not bump the generation', RX, '		awdl_pn_armed = false;\n		awdl_pn.gen = awdl_pn_next_gen(awdl_pn.gen);\n', '		awdl_pn_armed = false;\n')
mut('driver: stop does not clear armed', RX, '		awdl_pn_armed = false;\n		awdl_pn.gen', '		awdl_pn.gen')
mut('driver: rekey does not bump the generation', RX, '	awdl_pn.gen = awdl_pn_next_gen(awdl_pn.gen);\n	awdl_pn_table_reset(&awdl_pn, true);\n', '	awdl_pn_table_reset(&awdl_pn, true);\n')
mut('driver: rekey resets with valid=0 instead of pn=0', RX, '	awdl_pn_table_reset(&awdl_pn, true);\n	awdl_pn_rekey_at', '	awdl_pn_table_reset(&awdl_pn, false);\n	awdl_pn_rekey_at')
mut('driver: rekey does not start the hold', RX, '	awdl_pn_rekeyed = true;\n', '')
mut('driver: tag ignores the hold', RX, '	else if (awdl_pn_rekeyed && time_before(', '	else if (0 && awdl_pn_rekeyed && time_before(')
mut('driver: hold of 0 ms', RX, 'msecs_to_jiffies(AWDL_PN_REKEY_HOLD_MS)))', 'msecs_to_jiffies(0)))')
mut('driver: PN log cap removed', RX, '	if (n <= AWDL_PN_LOG_MAX)\n		DBGLOG(INIT, INFO,\n			"AWDL pn rel', '	if (1)\n		DBGLOG(INIT, INFO,\n			"AWDL pn rel')
mut('driver: GATE_PN not an outcome in enforce mode', RX, '		if (mode != 2) {\n			awdl_amsdu_done(ad, rfb, AWDL_AMSDU_C_GATE_PN', '		if (0) {\n			awdl_amsdu_done(ad, rfb, AWDL_AMSDU_C_GATE_PN')
mut('driver: reject line masking removed', RX, '((rej < AWDL_AMSDU_REJ_DA ||\n			(i < 12 && i % 6 >= 1 && i % 6 <= 4)) ? 0 : frame[hl + i])', 'frame[hl + i]')
mut('driver: rekey hook missing (event)', 'nic/nic_cmd_event.c', '	if (ucKeyType)\n		nicRxAwdlPnRekey(prAdapter);\n', '')
mut('driver: rekey hook for group keys too', 'nic/nic_cmd_event.c', '	if (ucKeyType)\n		nicRxAwdlPnRekey(prAdapter);\n', '	nicRxAwdlPnRekey(prAdapter);\n')
mut('driver: rekey hook missing (OID)', 'common/wlan_oid.c', '				nicRxAwdlPnRekey(prAdapter);\n', '				(void)prAdapter;\n')
mut('driver: OID rekey hook for any BSS', 'common/wlan_oid.c', '			if (IS_BSS_AIS(prBssInfo) &&\n			    prStaRec == prBssInfo->prStaRecOfAP)\n', '			if (1)\n')
mut('driver: OID rekey hook for any station', 'common/wlan_oid.c', '			    prStaRec == prBssInfo->prStaRecOfAP)\n', '			    1)\n')
mut('geometry: a 40 MHz centre off by 2', GEO, '{44, 46, AWDL_RF_SCA, 42, 0}', '{44, 48, AWDL_RF_SCA, 42, 0}')
mut('geometry: an 80 MHz centre off by 2', GEO, '{100, 102, AWDL_RF_SCA, 106, 1}', '{100, 102, AWDL_RF_SCA, 108, 1}')
mut('geometry: SCO parity flipped', GEO, '{36, 38, AWDL_RF_SCA, 42, 0}', '{36, 38, AWDL_RF_SCB, 42, 0}')
mut('geometry: S1 0 refused at 20 MHz', GEO, '	if (s1 != 0 && s1 != centre)', '	if (s1 != centre)')
mut('geometry: S1 171 block back', GEO, '	{165, 0, 0, 0, 0},', '	{165, 0, 0, 171, 0},')
mut('geometry: 2.4 GHz SCB allowed for channel 4', GEO, '} else if (sco == AWDL_RF_SCB && pri >= 5) {', '} else if (sco == AWDL_RF_SCB && pri >= 4) {')
mut('geometry: S2 ignored', GEO, '	if (s2)\n		return AWDL_RF_GEOM_E_S2;', '\t(void)s2;')
mut('geometry: DFS flag lost', GEO, '{52, 54, AWDL_RF_SCA, 58, 1}', '{52, 54, AWDL_RF_SCA, 58, 0}')
mut('vendor: disable path refuses non-80 MHz', VEN, '		    awdl_rf_geom(req->mon.ucBand, req->mon.ucPriChannel,', '		    req->mon.ucChannelWidth != CW_80MHZ ||\n		    awdl_rf_geom(req->mon.ucBand, req->mon.ucPriChannel,')
mut('vendor: disable path compares nothing', VEN, '		    geom.sco != req->mon.ucSco ||\n		    geom.width != req->mon.ucChannelWidth ||\n		    geom.s1 != req->mon.ucChannelS1 ||\n		    geom.s2 != req->mon.ucChannelS2)', '		    0)')
mut('vendor: snapshot checks 4 sub-channels always', VEN, '	for (i = 0; i < geom.nsub; i++)\n		if (!rlmDomainIsLegalChannel(ad, bss->eBand, geom.sub[i]))', '	for (i = 0; i < 4; i++)\n		if (!rlmDomainIsLegalChannel(ad, bss->eBand, bss->ucVhtChannelFrequencyS1 - 6 + i * 4))')
mut('vendor: monitor S1 taken from the BSS', VEN, '	req->mon.ucChannelS1 = geom.s1;', '	req->mon.ucChannelS1 = bss->ucVhtChannelFrequencyS1;')
mut('vendor: start flags 3 accepted', VEN, 'data[3] > (data[0] == 1 ? 2 : 0)', 'data[3] > (data[0] == 1 ? 3 : 0)')
mut('vendor: flags 2 means enforce', VEN, '(flags & 1) ? 0 : ((flags & 2) ? 2 : 1)', '(flags & 1) ? 0 : ((flags & 2) ? 1 : 1)')
mut('vendor: stop with flags accepted', VEN, '	if (len != 4 || data[0] > 4 || data[3] > (data[0] == 1 ? 2 : 0))', '	if (len != 4 || data[0] > 4 || data[3] > 2)')

RUNNERS = [
    ['run-pn-tests.py', '{tree}'],
    ['run-rf-geom-tests.py', '{tree}', '--base', '{base}'],
    ['run-rf-tests.py', '{tree}', '--base', '{base}'],
    ['run-census-tests.py', '{tree}'],
    ['run-amsdu-split-tests.py', '{tree}', '--base', '{base}'],
]


def forest(src, dst, rel, text):
    """dst mirrors src with symlinks; the file rel is replaced by `text`."""
    parts = rel.split('/')
    cur_src, cur_dst = src, dst
    for part in parts[:-1]:
        cur_dst = cur_dst / part
        cur_src = cur_src / part
    # top level: link everything but the first component
    for item in src.iterdir():
        if item.name != parts[0]:
            (dst / item.name).symlink_to(item)
    cur_src, cur_dst = src, dst
    for part in parts[:-1]:
        cur_src, cur_dst = cur_src / part, cur_dst / part
        cur_dst.mkdir(exist_ok=True)
        nxt = parts[parts.index(part) + 1]
        for item in cur_src.iterdir():
            if item.name != nxt:
                (cur_dst / item.name).symlink_to(item)
    (cur_dst / parts[-1]).write_text(text)


results = []
for name, rel, old, new in M:
    if args.only and args.only not in name:
        continue
    text = (tree / rel).read_text(errors='surrogateescape')
    assert text.count(old) == 1, (name, text.count(old))
    with tempfile.TemporaryDirectory(prefix='awdl-mutant-') as work:
        view = Path(work) / 'tree'
        view.mkdir()
        forest(tree, view, rel, text.replace(old, new))
        verdict, by = 'SURVIVED', ''
        for runner in RUNNERS:
            cmd = [sys.executable, str(here / runner[0])] + [a.format(tree=view, base=base) for a in runner[1:]]
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode:
                out = r.stdout + r.stderr
                invalid = 'error:' in out and ('cc1' in out or 'Error 1' in out or 'error: ' in out)
                verdict = 'INVALID' if invalid and 'FAIL' not in out and 'Assertion' not in out else 'KILLED'
                by = runner[0]
                if verdict == 'INVALID':
                    by += ' (compile error)'; print(out[:900], file=sys.stderr) if os.environ.get('MUT_DEBUG') else None
                break
    results.append((name, verdict, by))
    print('%-8s %-52s %s' % (verdict, name, by), flush=True)


# --- airdropd (Rust): the op6 query parser. The scratch copy is a sibling of the real crate
# so its relative path dependencies resolve; the real source is never touched.
RUST = [
    ('airdropd: start flags > 2 accepted (parse limit 3)', '|| data[5] > 1 || data[6] > 1 || data[7] > 2 {',
     '|| data[5] > 1 || data[6] > 1 || data[7] > 3 {'),
    ('airdropd: start flags > 1 refused (parse limit 1)', '|| data[5] > 1 || data[6] > 1 || data[7] > 2 {',
     '|| data[5] > 1 || data[6] > 1 || data[7] > 1 {'),
    ('airdropd: start flags still must be 0', '|| data[5] > 1 || data[6] > 1 || data[7] > 2 {',
     '|| data[5] > 1 || data[6] > 1 || data[7] != 0 {'),
    ('airdropd: a flagged role is adopted (compatible)', 'self.0[3] == 1 && self.0[7] == 0 && (',
     'self.0[3] == 1 && ('),
]
crate = here.parents[1] / 'airdropd'
if os.environ.get('SKIP_RUST') is None:
    target = Path(tempfile.gettempdir()) / 'awdl-mut-cargo-target'
    for name, old, new in RUST:
        if args.only and args.only not in name:
            continue
        text = (crate / 'src/main.rs').read_text()
        assert text.count(old) == 1, (name, text.count(old))
        scratch = Path(tempfile.mkdtemp(prefix='airdropd-mut-', dir=str(crate.parent)))
        try:
            shutil.copy(crate / 'Cargo.toml', scratch / 'Cargo.toml')
            shutil.copy(crate / 'Cargo.lock', scratch / 'Cargo.lock')
            shutil.copytree(crate / 'src', scratch / 'src')
            (scratch / 'src/main.rs').write_text(text.replace(old, new))
            r = subprocess.run(['cargo', 'test', '--offline', '-q'], cwd=scratch, capture_output=True,
                               text=True, env={**os.environ, 'CARGO_TARGET_DIR': str(target)})
        finally:
            shutil.rmtree(scratch, ignore_errors=True)
        out = r.stdout + r.stderr
        if r.returncode == 0:
            verdict, by = 'SURVIVED', ''
        elif 'error[' in out or 'could not compile' in out:
            verdict, by = 'INVALID', 'cargo test (compile error)'
        else:
            verdict, by = 'KILLED', 'cargo test'
        results.append((name, verdict, by))
        print('%-8s %-52s %s' % (verdict, name, by), flush=True)

killed = sum(v == 'KILLED' for _, v, _ in results)
bad = [n for n, v, _ in results if v != 'KILLED']
print('%d mutants: %d killed, %d not killed%s' % (len(results), killed, len(bad), (': ' + ', '.join(bad)) if bad else ''))
sys.exit(1 if bad else 0)
