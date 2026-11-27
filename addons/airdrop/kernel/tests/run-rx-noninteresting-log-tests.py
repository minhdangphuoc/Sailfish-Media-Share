#!/usr/bin/env python3
"""Source check for patch 0032: the 'non-interesting type' RX message is rate
limited, and nothing else in nic/que_mgt.c changed from the base tree (so the
drop, its counter and the AWDL diagnostic hook are untouched). Host only."""
import argparse
import difflib
from pathlib import Path

MSG = '"Mark NULL the Packet for non-interesting type\\n"'
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('tree', type=Path)
p.add_argument('--base', type=Path, required=True)
a = p.parse_args()
new = (a.tree / 'nic/que_mgt.c').read_text()
old = (a.base / 'nic/que_mgt.c').read_text()

assert new.count(MSG) == 1 and old.count(MSG) == 1
# The tail of the default case: hook, message, counter, drop, in this order.
case = new[new.rindex('default:', 0, new.index(MSG)):new.index(MSG) + 700]
order = ['nicRxAwdlDiagDrop(prAdapter, prCurrSwRfb)', 'DBGLOG_LIMITED(RX, WARN,', MSG,
         'RX_INC_CNT(&prAdapter->rRxCtrl,', 'RX_NO_INTEREST_DROP_COUNT',
         'QUEUE_INSERT_TAIL(prReturnedQue, prCurrSwRfb)']
pos = [case.index(s) for s in order]
assert pos == sorted(pos), pos
assert 'DBGLOG(RX, WARN,\n\t\t\t\t\t' + MSG not in new
print('PASS: message uses DBGLOG_LIMITED; hook, counter and drop kept in order')

# Every changed line of que_mgt.c is the log call or the comment above it.
changed = [l for l in difflib.unified_diff(old.splitlines(), new.splitlines(), lineterm='', n=0)
           if l[:1] in '+-' and not l.startswith(('+++', '---'))]
removed = [l for l in changed if l[0] == '-']
added = [l for l in changed if l[0] == '+']
assert [l.strip() for l in removed] == ['-\t\t\t\tDBGLOG(RX, WARN,'.strip()], removed
assert any('DBGLOG_LIMITED(RX, WARN,' in l for l in added)
assert all(('DBGLOG_LIMITED' in l or l.strip().lstrip('+').strip().startswith(('/*', '*'))) for l in added), added
print('PASS: que_mgt.c differs from the base only by the limited log call and its comment (%d lines added, %d removed)' % (len(added), len(removed)))
