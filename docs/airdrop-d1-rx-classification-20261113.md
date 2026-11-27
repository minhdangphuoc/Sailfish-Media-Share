# D1: receive-warning classification on0018

**D1 repeat Mac capture reviewed:** six recovery replies each transmitted once,
zero retries, observed BAs64–65us. A Null/ACK exchange during the inferred active
window offers a plausible ACK candidate for the single own-RA warning, but does
not prove its identity. Warning gate remains FAIL; no general stability claim.
Next proposed gate is active-session router data health, not another recovery-only
repeat or a queue/ACK change. No new experiment authorized.
[Capture proof and limits](airdrop-d1-repeat-capture-analysis-20261113.md).

2026-11-13. One owner-approved stage/run/cleanup, Mac sniffer36/80MHz confirmed
recording. Module0018 was already loaded from D0. No module install/reboot,
channel visit, injection, renewal or second run.

Evidence under `scratchpad/out/`:
`awdl-rf-monitor-stage-20261113T125722Z`,
`awdl-rf-monitor-run-20261113T125737Z`,
`awdl-rf-monitor-collect-20261113T125801Z`.

Start0601030200 and Stop0600000000 acknowledged0. Two active queries validated
saved/current band2/primary36/SCO1/width1/centre42/S2zero/HWband0; after Stop,
owned0/pending0. Driver logs enable394.726133s and Stop395.664097s. The diagnostic
boottime epoch spans394.732926117–395.671570473s. Kernel log and CLOCK_BOOTTIME
are distinct clocks; record order/within-clock intervals are used, not direct
cross-clock event subtraction.

## Complete bounded evidence

Strict decoder validation passed: one begin/end epoch1,32 ordered samples,
32 written, zero failed writes,62 further events counted after the cap,94 total,
zero unclassified. No stream errors/resynchronization. All94 events were raw,
NDATA and NAMP; no translated frames. The complete histogram is:

| FC type/subtype | Events |
|---|---:|
| Control2 (HE trigger) |3|
| Control5 |1|
| Management8 (beacon) |18|
| Control9 (Block Ack) |10|
| Control11 (RTS) |13|
| Control12 (CTS) |25|
| Management13 (action) |4|
| Control13 (ACK) |20|
| **Total** |**94**|

There were no data-type FCs among these94 warning events. Aggregate relation
counts: own RA0, own TA0, snapshot BSSID in address3=0. Address3 is not a generic
BSSID location for every DS layout. The32 samples all show WLAN index255 and
station index254; the latter is STA_REC_INDEX_NOT_FOUND
(`include/mgmt/cnm_mem.h:62`). Typical packet sizes are10-byte CTS/ACK,16-byte
RTS,28/52-byte BAs, with longer trigger/beacon samples. Full per-sample values
are in decoded.jsonl. The cap means later samples are not available individually;
aggregate FC/address/descriptor counts do cover every observed event.

This identifies the collected warnings as non-data control/management traffic
with no observed station address relation, consistent with additional monitor
traffic entering the stock non-data disposal branch. It does not show data-frame
loss in this branch during this run. It does **not** prove there is no loss
elsewhere, that every management frame is irrelevant, or that a broad warning
waiver/normal RX reclassification is safe. In particular, do not turn these
frames into ordinary station data or bypass BAR/reorder logic.

## Connected AWDL receive observation

Four complete0xa004 RX records were exported during the epoch, each1124 bytes,
reported channel36/band2/HWband0, RSSI−58dBm, source e6:31:f4:8e:b3:35.
Offline inspection of the original raw frames confirms FCd000, AWDL BSSID
00:25:00:ff:94:73 and action prefix7f0017f208 for all four. Their boottimes are
395.095794204,395.227507850,395.357271539,395.618775413s, within the active epoch.
Peer identity is unassigned: do not call it the Mac or iPad without independent
identification. `awdl-rx-verified.json` preserves metadata/prefix checks without
duplicating full payloads. No file transfer or active-session gateway probe ran.

The histogram also has four action warnings, but the capped samples do not
include their individual identities. Equal counts alone do not establish that
they are exactly these four exported AWDL actions. Export-before-queue handling
can legitimately copy an AWDL frame before ordinary station processing rejects
it; that is a source-supported explanation, not a complete per-frame correlation.

## Cleanup and decision

The agreed warning gate FAILED on94 RX WARN entries. One exact reviewed stock
HAL wake message was separately recorded. No fresh firmware assert/reset/panic
was found in the trial window. Cleanup verified role/legacy roles inactive, no
pending disable, reader closed, original services active and configuration
unchanged. Immediate gateway3/3 at11.024/23.058/10.606ms; after services3/3 at
10.299/12.688/10.520ms. Working0015 remains on disk;0018 remains temporarily
loaded, with op6 off. No warning policy was changed and no repeat was performed.

This is a useful diagnostic and connected-AWDL-RX result, not a full stability
PASS. Next, review the owner Mac capture for independent receive/correlation and
post-Stop router retry/Block Ack timing. Then review a narrowly scoped treatment
of unbound monitor control/management copies, retaining normal packet disposition
and counters and keeping malformed/associated-station cases visible. Any policy
change or kernel/radio experiment requires its own review/approval; none is
currently authorized. Manual send/receive remains deferred.

## Explicitly approved repeat — Mac recording confirmed

Owner missed the first Mac recording. After a blocked staging request, owner
explicitly approved staging and one repeat and confirmed recording. Fresh stage
`/opt/awdl-rx-diagnostic-0018-monitor-repeat1`; no kernel/policy change. Controller
PC checks13 plus decoder5 passed. Evidence under `scratchpad/out/`:
`awdl-rf-monitor-stage-20261113T131107Z`,
`awdl-rf-monitor-run-20261113T131233Z`,
`awdl-rf-monitor-collect-20261113T131300Z`.

Exactly one active op6 start/Stop, matching36/80MHz saved/current geometry;
complete epoch2 with426 total,32 written samples,394 capped,0 failed writes and
0 unclassified. Histogram:6 control subtype2,2 control subtype5,20 beacons,
167 Block Acks,107 RTS,107 CTS,15 ACK,2 management subtype14 (Action No Ack).
All426 were raw/NDATA/NAMP with no data-type FCs. No decoded AWDL RX exports
in this repeat. **Aggregate own-RA count is1**, own-TA0, BSSID-in-address3=0.
The first run's zero-address-relation result does not generalize. A receiver
match alone does not establish data loss, but it rules out a blanket claim that
every warning frame is unrelated to the station. Preserve normal control/BAR
handling and review the Mac capture before proposing any narrower classification.

The warning gate FAILED again. Cleanup confirmed roles inactive/pending0,
reader closed, services active, unchanged configuration. Immediate gateway3/3
at11.759/10.656/10.813ms; after services3/3 at11.156/12.492/10.049ms. No fresh
assert/reset/panic found in the trial log. Mac recording may now be stopped and
saved; capture link pending. No further repeat authorized or performed.
