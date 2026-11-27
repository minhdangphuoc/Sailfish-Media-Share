# Off-channel hopping after M0: what the data shows, M0b and M1 (19 Nov 2026)

Status: analysis and spec only. No driver code changed, nothing installed, no phone contact for
this document. Inputs: the M0 run of 19 Nov (driver 0032, phone on router channel 165 / 20 MHz,
op2 session with visits, Mac AirDrop window open), evidence
`scratchpad/out/awdl-hop-m0-collect-20261119T121737Z` and `scratchpad/out/awdl-hop-m0-run-20261119T121608Z`,
design `docs/airdrop-offchannel-hopping-design-20261118.md` (sections 4, 5, 8.1, 8.2).

## Short answer

1. **Schedule.** Every AWDL frame in the capture is a MIF from one device (`be:f6:61:19:94:b4`, the
   Mac with a rotated address; it is its own sync master). Its channel sequence is
   `[165,165,149,0,0,0,0,165,6,165,44,165,0,0,0,165]`: **6 slots on the router channel 165**, one
   slot each on 149 (slot 2), 6 (slot 8) and 44 (slot 10). It sends about one MIF per slot,
   16 to 49 ms into the slot. With the Mac's clock rebuilt from the frames (±1 ms residual, drift
   about 40 ppm), only visits 19 to 22 of the 28 overlapped the Mac's single 44 slot, and only
   visits 20 and 21 covered the moment the MIF went out. Both heard it. So the result is 2 hits out
   of 2 chances, not "2 out of 28". The other 26 visits were on 44 while the Mac was not there.
   Visits aligned to slot 10 would all have been on 44 at MIF time, so up to 28 hits were possible.
2. **Ping loss.** The 3.33 % is not downlink lost while the phone is away. Each of the 5 loss
   events lost 2 pings in a row and is followed by two replies released together (round-trip times
   about 200 and 100 ms). That is the receive reorder buffer waiting out its 200 ms gap timeout
   (`QM_RX_BA_ENTRY_MISS_TIMEOUT_MS`), the same op2 A-MSDU defect that 0029 fixes under op6. Two of
   the events are fully logged:
   - The request held during the visit and the next request left together after the return
     (`TX DONE` in the same millisecond).
   - The router's two replies used a single sequence number (SSN 2295, and later 2490). That
     sequence number never reached the host. The driver logged `Bub Timeout ... {2295 -> 2298}`.

   The transmit hold itself only delays packets; it lost nothing. Moving visits to op6 (M1)
   removes this mechanism. Shorter visits (under about 85 ms) also stop the two requests from
   leaving together at the 10/s ping rate.
3. **Next step:** M0b, with no kernel change.
   - A: the dwell × interval sweep the M0 script already accepts, with better loss accounting and
     a downlink ping from the PC.
   - B: optional, but it is the real test of scheduling: visits locked to the Mac's 44 slot,
     sent by a small phone-side timer program.

   Then M1 (kernel 0033): visits under op6 with the visit flag, the op6 watchdog made
   visit-aware, cancel-before-disable, a "requested" event, a duty-cycle limit and an automatic
   stop that disables visits after any anomaly.
4. **owly:** the first version needs no full `Visit` presence. It does need visits **locked to the
   master's AW clock** (one visit per 1048.576 ms period, at a chosen slot). A visit loop at a fixed
   rate but unaligned phase, run from the add-on, cannot prove discovery (numbers in section 6).
5. **Router channel 165 is not a "non-Apple" channel for this Mac.** The Mac already spends
   6 of its 16 slots on 165, including multicast slot 0. A hopping proof needs a home channel
   outside the Mac's sequence, for example 36 as on 18 Nov.

## 1. Schedule analysis (M0 capture)

Method: `decode-awdl-visit.py` (`Decoder`) on `run-visit-capture.raw.stdout` and
`run-control-capture.raw.stdout`. Every `0xa004` record that is an AWDL action frame was split
into TLVs using owly's layout (`~/Work/airdrop-work/owly/crates/owly-awdl/src/tlv.rs`,
`channel.rs`, `sync.rs`):

- action header 16 bytes; subtype 0 = PSF, 3 = MIF;
- Sync Parameters TLV 4: next-AW channel @0, TU to the next slot boundary @1 (le16),
  AW period @5, AF period @7, master @21, presence mode @27, AW counter @29;
- Channel Sequence TLV 18.

From each frame the start of the Mac's slot 0 was rebuilt from its boottime, the next-slot
countdown and the AW counter: start of slot 0 = t + next_tu − ((aw_counter/4 + 1) mod 16) × 64 TU,
modulo 16 × 64 TU. Scripts and per-frame JSON are kept in
`scratchpad/out/awdl-hop-m0-analysis-20261119/` (`an.py <collect dir> visit|control`, then
`sched.py`).

### 1.1 What the peer announces

| Field | Value (all 156 + 171 frames identical) |
|---|---|
| Frames | 156 MIF in the visit window (154 on 165, 2 on 44), 171 MIF in the control window (all 165); **no PSF** |
| Source / master | `be:f6:61:19:94:b4`, master = itself |
| AW period / presence mode / AF period | 16 TU / 4 AW per slot (64 TU = 65.5 ms) / 110 TU |
| Channel Sequence TLV | `[165,165,149,0,0,0,0,165,6,165,44,165,0,0,0,165]` |
| Sequence copy inside Sync Parameters | `[165,165,151,0,0,0,0,165,6,165,46,165,...]`: names the 40 MHz centre for 149 and 44 |
| Next-AW channel | 165 for the home frames, 44 for the two frames heard on 44 |

### 1.2 Timing

- The rebuilt phase is stable: residual standard deviation 0.8 to 1.0 ms, maximum 4.3 ms, over
  30 s in each window. The two windows, 42 s apart, agree within 1.4 ms. Drift against the
  phone's boottime is about −0.04 ms/s (40 ppm), so a phase measured once stays within ±3 ms for
  more than a minute.
- The Mac sends about **one MIF per slot**, in AW 1 or 2 (16 to 49 ms into the slot). Per
  165 slot (0, 1, 7, 9, 11, 15) the control window has 28 to 29 frames in about 28.5 periods,
  so the phone at home hears nearly every MIF the Mac sends on 165.
- The two frames on 44 were both 39.3 ms into slot 10 (`next_tu` 25), at AW counters 2410 and
  2474, exactly one period apart.

### 1.3 Visits against the Mac's 44 slot

Visits were 1000 ms apart and the Mac's period is 1048.6 ms, so the visit phase moved 48.6 ms
earlier each time and swept the whole period in about 21 visits. The kernel stay was 88 to 96 ms.

| Visit | Overlap with slot 10 | Covers the MIF instant (≈39 ms into the slot)? | Mac frame heard on 44 |
|---|---|---|---|
| 19 | last 10.9 ms of the slot | no | no |
| 20 | 63.9 ms (3 full AWs) | yes | yes |
| 21 | 41.0 ms (first 2 AWs) | yes | yes |
| 22 | first 15.1 ms | no | no |
| other 24 | none | - | no |

Expected hits for unaligned visits: a stay of about 90 ms contains the one MIF per period with
probability 90 / 1048.6 = 8.6 %, which gives 2.4 hits in 28 visits. **Observed: 2.** With
visits aligned to slot 10, every visit would have contained the MIF; at the home hit rate
(about 98 %) that is about 27 of 28.

### 1.4 What the data supports, and what it does not

Supported:

- During a CNM remain-on-channel visit to 44, under the op2 narrow monitor set for 165, the
  firmware delivers AWDL action frames received on 44 to the host, with correct channel
  metadata (2 of 2 opportunities).
- The Mac's schedule can be predicted from home-channel MIFs to about ±3 ms. This is far finer
  than the timing jitter of a visit (section 2.2).
- The miss rate in M0 is fully explained by misalignment.

Not supported (no data):

- **Reliability.** n = 2. A 95 % interval for the conditional hit rate is about 16 % to 100 %.
- Receive under the **op6** RF-preserving monitor (0017 geometry) during a visit.
- Unicast or data receive, any transmit on 44, and whether the Mac hears the phone.
- PSF timing: there were no PSFs at all.
- That this Mac's sequence holds on other router channels. On 18 Nov, with the router on 36, the
  phone heard only about 0.75 Mac frames/s on 36 (`docs/airdrop-connected-ch36-peer-flap-20261118.md`).
- The phone-side exit code 1 from the run (section 8.2 of the design document) was not looked at
  here.

## 2. Where the 3.33 % ping loss comes from

### 2.1 The visit path in driver 0032 (`scratchpad/build/gen4m-awdl-fix-0032`)

1. Request: `awdl_offchan_ctrl` (`os/linux/gl_vendor.c:2732`) → `awdl_offchan_start_locked`
   (`:1691`; op2-only check at `:1703`) → `wlanoidAwdlOffchanStart` on the main thread (`:1479`).
   It refuses unless the AIS is in `NORMAL_TR` and nothing is pending, then posts
   `MID_MNY_AIS_REMAIN_ON_CHANNEL` → `aisFsmRunEventRemainOnChannel` (`mgmt/ais_fsm.c:8269`).
2. `aisFsmSteps` `AIS_STATE_REQ_REMAIN_ON_CHANNEL` (`ais_fsm.c:3956-4011`) calls
   `qmSetStaRecTxAllowed(..., FALSE)` (`:3980`) **at request time**. Then it sends `MID_MNY_CNM_CH_REQ` with
   `u4MaxInterval` = dwell (`:3994`). `qmSetStaRecTxAllowed` (`nic/que_mgt.c:1058-1097`) moves
   the AP station's TX queues to `arPendingTxQueue`. Frames are **kept, not dropped**: the log
   shows `nicTxDirectEnqueueStaPendQ ... fgIsTxAllowed isn't TRUE!`.
3. The firmware grants the channel (`aisFsmRunEventChGrant`, `ais_fsm.c:6937`) and reports
   absence to the host (`qmHandleEventBssAbsencePresence`, `que_mgt.c:8202`; log `NAF:B=0,A=1`).
   The ROC timer is set to `awdlStandaloneGrantTimeout` = grant − `AIS_JOIN_CH_GRANT_THRESHOLD`
   (10 ms) (`gl_vendor.c:1153-1158`, `include/mgmt/ais_fsm.h:52`). **The stay on channel is
   therefore dwell − 10 ms plus CNM timer lateness.**
4. Return: the timer fires, `aisFsmReleaseCh` runs, then `awdlOffchanIndicate` (`gl_vendor.c:1421`,
   called from `gl_kal.c:8525`) and `awdlOffchanRestoreTx` (`:1404`), which calls
   `qmSetStaRecTxAllowed(TRUE)`. Pending frames go back on the normal queue and
   `nicTxDirectStartCheckQTimer` (`nic/nic_tx.c:5177`) flushes them **10 to 17 ms later**.
   The firmware reports presence (`NAF:...A=0`) 4 to 8 ms after the return.

### 2.2 Measured from the kernel log (28 visits, `run-visit-dmesg-*.txt`)

| Step | min | median | p95 | max |
|---|---|---|---|---|
| request → grant (`REQ_REMAIN_ON_CHANNEL` → `REMAIN_ON_CHANNEL`) | 7.7 | 9.9 | 14.3 | 15.1 ms |
| grant → home (`REMAIN_ON_CHANNEL` → `NORMAL_TR`) | 88.2 | 90.9 | 92.8 | 96.5 ms |
| TX held (TxAllowed 1→0 to 0→1) | 96.0 | 102.0 | 106.3 | 110.8 ms |

`requests.tsv` shows 12 to 30 ms from request to arrival. That figure also includes the phone
shell's 10 ms clock and the start-up of the `vq` process; the kernel itself takes 8 to 15 ms.
Model for later: TX hold ≈ dwell + 2 ms; stay ≈ dwell − 10 ms (+0 to 7 ms).

### 2.3 The five loss events

The busybox ping on the phone prints no timestamps. Events were placed using the driver's
`statsParseICMPInfo` lines, which log every ICMP TX and RX with the ICMP and 802.11 sequence
numbers but are rate-limited, so some events are only partly logged.

| Lost pings | Next replies (RTT) | Where | Driver evidence |
|---|---|---|---|
| 20, 21 | 22 = 202 ms, 23 = 102 ms | visit 3 return | 20 held at request, 21 sent 6 ms after return, both `TX DONE` at the same ms; RX SSN 2294 (seq 19) → 2296 (seq 22): **one SSN (2295) for two replies**, never delivered; `qmFlushTimeoutReorderBubble: Bub Timeout ... [2295]{2295,2550} -> {2298,2553}` |
| 30, 31 | 32 = 203, 33 = 103 | visit 4 return | log rate-limited |
| 179, 180 | 181 = 202, 182 = 102 | visit 19 return | log rate-limited |
| 193, 194 | 195 = 202, 196 = 102 | about 0.4 s after visit 20, mid-gap | log rate-limited; not visit-timed |
| 219, 220 | 221 = 203, 222 = 102 | visit 23 return | 219 held, 220 sent 3 ms after return, both `TX DONE` at 22.161; RX SSN 2489 (seq 218) → 2491 (seq 221): **2490 for two replies**, never delivered |

Mechanism: the held request and the next one reach the router back to back. The router answers
both in one MPDU (one SSN; an A-MSDU, from the evidence). With a monitor on, the firmware gives
the host the router's A-MSDUs untranslated. The op2 path has no 0029 handler, so the host drops
the MPDU. The reorder buffer then holds the next two replies until its 200 ms gap timeout
(`include/nic/que_mgt.h:229`). This is the defect already documented for op2
(`docs/airdrop-plan-next-20261117.md`; 0029 is active only under op6,
`nic/nic_rx.c:2246-2253`). The control window, with no back-to-back requests, has no event.

Why it happens on only some visits: the held request is flushed 10 to 17 ms after the return. The
next ping (100 ms after the held one) joins it only if the hold is longer than about 85 ms and
the ping lands in that flush window: 14 to 17 % per visit at a 100 ms dwell. That predicts 4 to
5 events in 28 visits; 4 visit-timed events were seen. **With a dwell of 80 ms or less, a 10/s
ping cannot join a held request,** so M0b-A predicts no visit-caused ping loss at 20/40/60 ms.

Side observation, not caused by hopping: both windows have duplicate replies (29 in the visit
window, 22 in the control window; for example seq 0 arrived three times with the same SSN 2275).
The op2 receive path passes MAC retransmissions up.

### 2.4 What the ping test cannot see

The ping requests are held during the visit, so no reply can be due while the phone is away
(except one in flight at departure). **The test does not measure downlink lost during the
absence.** Downlink-only traffic needs its own test: a PC → phone ping. The PC is on the same LAN
(`wlp0s20f3` 192.168.31.239/24).

### 2.5 Power-save signalling

- The stock ROC path sends nothing to the AP itself. `bssSendNullFrame` / `bssSendQoSNullFrame`
  (`mgmt/bss.c:813, 859`, PM bit from `prStaRec->fgSetPwrMgtBit`) exist but have **no callers** in
  this tree. The AIS ROC path only stops TX. The firmware reports absence/presence
  (`EVENT_BSS_ABSENCE_PRESENCE`) and owns the PM signalling. Whether it sends a PM=1 null
  before switching channel is invisible to the host. It needs a sniffer, or the downlink test
  in M0b-A.
- The phone normally runs in power save (PM=1), so the AP already buffers for it most of the
  time.

### 2.6 Levers, ranked by what the data says

| Lever | Effect on the observed loss | Cost / risk |
|---|---|---|
| Visits under op6 with 0029 (M1) | Removes the mechanism: A-MSDUs are converted, so there is no reorder gap | Kernel patch, install, reboot |
| Dwell ≤ 80 ms | A 10/s ping cannot coalesce; other bursty traffic still can under op2 | None (M0b-A) |
| Fewer visits | Linear in visit count | Fewer AWDL hits unless aligned |
| Aligned visits | Same hits at much lower duty (one short visit per period instead of sweeping) | Phone-side timer (M0b-B) |
| Host PM=1 null before leaving, PM=0 after | No effect on this loss. Matters only if M0b-A shows downlink lost during absence | Fights the firmware's own PS state; not exposed as a command; last resort |
| AP-side buffering | Already in place while the phone dozes; same condition as above | Router not under our control |

## 3. Decision: next milestone

Options: (a) go straight to M1; (b) M0b sweep on the current driver first; (c) owly work first.
**Choose (b), then M1.** M0b costs no install or reboot and answers three things M1 needs:
- whether shorter visits remove the router cost on the current firmware (prediction: yes);
- whether downlink is lost during an absence (the PS question);
- whether host-timed visits can hit a 65 ms Mac slot reliably (M0b-B).

M1 is needed in any case, because op6 is where 0029-0031 run.

## 4. M0b: no kernel change (PC tooling + existing phone tools)

### 4.1 M0b-A: dwell × interval sweep

The controller (`addons/airdrop/tools/run-awdl-hop-m0.py`, `awdl-hop-m0.sh`) already takes
`--dwell-ms/--interval-ms/--visits`. The limits are the driver's: dwell 20 to 250 ms, interval
≥ max(dwell + 150, 250) ms, visits ≤ min(28000 / interval, 60). Each run keeps the paired control
window.

Tool additions (PC side plus the phone shell script; no new binary):

1. **Downlink probe.** For both windows of each run, the PC runs
   `ping -D -i 0.1 -W 1 <phone wlan0 IPv4>` from `wlp0s20f3` (iputils on the PC, timestamped). The
   phone script prints `CLOCK uptime=<s> epoch=<s.ns>` at each window start, so PC timestamps
   map to the phone's boottime. The baseline gate checks that the phone answers ICMP on wlan0
   (3/3) before the run. Skip the probe, and say so, if the PC is not on 192.168.31.0/24 at
   run time.
2. **Loss classification** in `analyze_window`:
   - a loss event is a run of lost pings;
   - it has the *bubble* signature if the next received reply has RTT 190 to 215 ms;
   - it is *visit-timed* if it falls in [request, return + 150 ms] of a visit.

   Send times come from a linear fit of seq → time through the delayed pings (RTT > 15 ms),
   which lie inside visit holds. Also report the SSN gaps and `Bub Timeout` lines found in the
   kernel log.
3. **Kernel timing** from dmesg (as in section 2.2): request → grant, stay, TX hold, per visit.
4. **Expected hits** per run (unaligned): visits × stay / 1048.6 for each Mac slot on the visit
   channel. Reported next to the observed hits; not gated.

Matrix (channel 44, Mac AirDrop window open, router channel as found; the M0 run 100/1000 is
the reference):

| Run | dwell ms | interval ms | visits | expected hold ms | TX-off duty | expected unaligned hits (one 44 slot) |
|---|---|---|---|---|---|---|
| A1 | 20 | 1000 | 28 | 22 | 2.2 % | 0.3 |
| A2 | 40 | 1000 | 28 | 42 | 4.2 % | 0.8 |
| A3 | 60 | 1000 | 28 | 62 | 6.2 % | 1.3 |
| A4 | 20 | 500 | 56 | 22 | 4.4 % | 0.6 |
| A5 | 40 | 500 | 56 | 42 | 8.4 % | 1.6 |
| A6 | 60 | 500 | 56 | 62 | **12.4 % (target duty)** | 2.7 |
| A7 | 20 | 250 | 60 (15 s) | 22 | 8.8 % | 0.7 |
| A8 | 40 | 250 | 60 (15 s) | 42 | 16.8 % | 1.7 |
| A9 | 60 | 250 | 60 (15 s) | 62 | 24.8 % | 2.9 |

Target duty = the M2 plan, one 2-slot window per period (about 12.5 %). Because of the
collector's 30 s limit, A7 to A9 visit only during the first 15 s. Their loss is computed over
the visit span (seq range covered by visits + 1 s), as well as over the whole window.

Pass rules (each run against its own control):

- Mechanics: refused = 0; arrivals = returns = accepted = visits; watchdog returns = 0; stay
  p95 within [dwell − 12, dwell + 2] ms and hold p95 ≤ dwell + 20 ms; association and BSSID
  unchanged; no BUG/assert/firmware reset.
- Uplink-initiated (phone → gateway, 10/s): loss ≤ control + 1.0 percentage point in every
  run, longest gap ≤ 2. **At A6 and A9: no visit-timed loss event at all.**
  max RTT ≤ hold max + 30 ms.
- Downlink-initiated (PC → phone, 10/s): loss ≤ control + 1.0 point at A6. If, in any run,
  ≥ 50 % of the PC pings that reach the AP while the phone is away are lost (lost pings
  ≈ visits × stay / 100 ms), record **"firmware does not make the AP buffer during ROC"**. That
  is a firmware-limitation finding: hopping would then need a PS indication the driver does not
  expose. Stop and decide before M1.
- Hits: report only.

Readout: a table of loss (gateway, PC), loss events by type, hold, stay, and hits for A1 to A9.
If the A6 rule fails only through bubble events, the cost is op2-specific: go to M1. If it fails
through non-bubble or downlink loss, the cost is the absence itself: rethink dwell and duty
before M1.

Phone time: 9 × about 75 s plus staging, about 15 min. Owner needed only to keep the Mac window
open.

### 4.2 M0b-B: visits aligned to the Mac's slot (recommended; also needed by M1)

Purpose: show that host-timed visits hit a 65 ms Mac slot reliably, and measure the lead time
needed.

- New phone helper `addons/airdrop/tools/awdl-visit-pacer.c` (static aarch64, built and
  hash-pinned like `awdl-visit-capture`). Arguments: `epoch_ns period_us offset_us dwell_ms count
  channel`. It sends op4 itself over nl80211 (reuse `nlframe.c` / `vq` code), at
  `clock_nanosleep(CLOCK_BOOTTIME, TIMER_ABSTIME)` targets epoch + k × period + offset. For each
  request it logs the boottime and the driver's ack. No shell sleeps and no process start per
  visit.
- New controller phase `--phase probe`: a 10 s home capture with no visits. The PC rebuilds the
  Mac's slot-0 epoch and drift as in section 1 (code moves from
  `scratchpad/out/awdl-hop-m0-analysis-20261119/sched.py` into `run-awdl-hop-m0.py`). It then picks
  the slot: the Mac's 44 slot (slot 10 today; with the Mac sequence of 36/80 days, prefer slot 0
  or 10, the multicast slots).
- `--phase run --align <epoch_ns>,<drift_ppm>,<slot>` starts within 60 s of the probe. Period
  1048.576 ms, 26 visits (fits the 28 s capture), offset = slot start − 20 ms (lead = kernel
  p95 request → grant 15 ms + 5 ms).
- Runs: B1 dwell 60 (stay about 50 ms, covers −5 to +45 ms of the slot; the MIF is at 16 to 49 ms)
  and B2 dwell 80 (stay about 70 ms, covers −5 to +65 ms).
- Pass: in B2, ≥ 22 of 26 visits (85 %) contain ≥ 1 Mac frame on 44. The grant time relative to
  the slot start has p95 within [−20, +5] ms. In B1, report the hit rate (MIFs 45 to 49 ms into the
  slot can fall just past the stay).
  Router rules as in A (the duty is 6 to 8 %).
- Fail (< 50 % in B2 with good timing): receive during ROC is unreliable even when aligned. Stop
  and look at the frame-level evidence before any kernel work.

Effort: half a day for M0b-A tooling, one day for M0b-B (helper, probe phase, tests in
`addons/airdrop/tools/tests/test_hop_m0.py`, which already mocks every phone command).

## 5. M1: kernel patch 0033, visits under op6

New tree copied from `scratchpad/build/gen4m-awdl-fix-0032`. Patch
`addons/airdrop/kernel/0033-gen4m-awdl-op6-visits.patch`. All changes are in
`os/linux/gl_vendor.c` unless stated.

### 5.1 Change list

1. **op6 start flag.** Add `AWDL_RF_F_VISITS` = bit 2 (value 4) in the op6 start byte 3.
   - `awdl_rf_check` (`:2866`): for start, accept `(data[3] & ~7) == 0 && (data[3] & 3) != 3`;
     today it accepts only 0 to 2.
   - `awdl_rf_start_locked` (`:2054`) stores it in `awdl_rf.flags` (renewals must repeat it, as
     today). The `nicRxAwdlRawAmsduSet` call keeps using bits 0 and 1 only.
   - Op6 query byte 7 shows the flag.
2. **Visit owner.** A new helper `awdl_oc_owner(glue, &bss)` returns true for either:
   - the op2 session with `offchan_ok` (today's rule), or
   - the op6 role, `awdl_rf.active && !awdl_rf.failed && awdl_rf.glue == glue && (awdl_rf.flags & AWDL_RF_F_VISITS)`,
     with `bss = awdl_rf.saved.bss`.

   Use it in `awdl_offchan_start_locked` (replace the check at `:1703`, and set
   `req.ucBssIndex` from it at `:1722`). Store the owner's glue in `awdl_oc.glue` and use it in
   `awdl_offchan_cancel_locked` (`:1652`, today `awdl.glue`). Leave the op2 `-EBUSY` while op6
   runs (`awdl_session_ctrl`, `:2704`) unchanged: op6 does not need op2.
3. **Cancel before disable.** In `awdl_rf_stop_locked` (`:2011`), call
   `awdl_offchan_cancel_locked()` first. If it fails, set `failed` and return `-EIO`; the
   1 s watchdog retries, as for the disable itself. Reason: `wlanoidAwdlRfDisable` (`:1953`)
   refuses the saved geometry while the AIS has channel activity. `awdl_rf_clear` (`:1931`)
   also clears the visit permission.
4. **Visit-aware op6 watchdog.** In `awdl_rf_watchdog` (`:2108`), the lease, reader and failed
   checks stay as they are. Today the snapshot is refused while TX is off or a channel is
   requested or granted (`wlanoidAwdlRfSnapshot`, `:1846`), and that stops the role. At 12 %
   duty that happens within about 10 s. New rule: if `awdl_offchan_state() != IDLE`, or less than
   `AWDL_RF_VISIT_SETTLE_MS` (100) since `awdl_oc.home_since`, skip the snapshot and re-arm
   after 100 ms. After `AWDL_RF_SKIP_MAX` (10) skips in a row (1 s with no clean check), stop the
   role with a new reason. A snapshot that differs after a return still stops the role, as today.
5. **Duty cap** (kernel-enforced, op6 owner only). Keep a ring of the last 8 visits
   (start jiffies, actual away time). Refuse a request with `-EAGAIN` when the requested dwell
   plus the away time in the past 1000 ms exceeds `AWDL_OC_DUTY_MAX_MS` (300). The existing
   rule "home time ≥ max(last dwell, 50 ms)" stays.
6. **Events.** `0xa005` gets event 4 "requested", stamped in `wlanoidAwdlOffchanStart` just
   before `aisFsmRunEventRemainOnChannel`, and event 5 "disabled", with the reason in body
   byte 6:
   - 1 watchdog return, 2 cancel failed, 3 late return, 4 snapshot mismatch after return,
     5 skip cap reached.

   Byte 6 stays 0 for events 1 to 4. Update `decode-awdl-visit.py` (it accepts only events
   1 to 3 and a zero byte 6) and its tests.
7. **Automatic disable** (`awdl_oc.tripped`, op6 owner). Set it on any of:
   - the visit watchdog return (`awdl_offchan_watchdog`, the `away` branch);
   - a cancel failure;
   - a return later than dwell + 50 ms after the request (measured in `awdlOffchanIndicate` from a
     request jiffies stored at start);
   - a snapshot mismatch after a return.

   While it is set, op4 returns `-EPERM` until the op6 role is started again. The role itself
   keeps running at home. Emit event 5 once. Report it in the op3 status reply, byte 15
   (bit 0: op6 visits allowed, bit 1: disabled after an anomaly). The byte is 0 today and the
   layout version stays 2.
8. **Not changed (decision):** the stay stays dwell − 10 ms (stock `AIS_JOIN_CH_GRANT_THRESHOLD`
   in `awdlStandaloneGrantTimeout`); user space asks for dwell = wanted stay + 10. Changing the
   grant timer would end the stay exactly when the firmware's grant expires. That risks the
   firmware pulling the channel first, for 10 ms of gain. `AWDL_OC_MARGIN_MS` (150) stays as the
   hard cancel; the late-return disable at +50 ms is the tighter check.

### 5.2 Host tests (`addons/airdrop/kernel/tests`)

- `test_awdl_offchannel.c` / `run-offchannel-tests.py` (extract `awdl_oc_owner`, the new
  start, cancel and stop paths):
  - op6 + VISITS starts a visit; op6 without the flag gets `-EPERM`;
  - op2 behaviour is unchanged (same return codes for the M0 sequence);
  - the duty cap refuses the 4th 100 ms request within 1 s;
  - every disable reason sets `tripped`, emits event 5 once, and later requests get `-EPERM`;
  - event order requested → arrived → returned;
  - the cancel uses the op6 glue when op2 is idle.
- `test_awdl_rf.c` / `run-rf-tests.py`:
  - `awdl_rf_check` accepts 0, 1, 2, 4, 5, 6 and rejects 3, 7, 8;
  - the watchdog skips while away and within 100 ms of home, and stops on the 11th skip in a row;
  - `awdl_rf_stop_locked` cancels a visit before disable and keeps the failed state if the
    cancel fails;
  - `--base` with the 0032 tree: the validated 36/80 transcript is identical with bit 2 clear.
- `run-mutation-checks.py`: add mutants for these and require each to fail a test:
  - skip cap removed;
  - cancel-before-disable removed;
  - duty cap off by one;
  - `tripped` not checked in start.
- `addons/airdrop/tools/tests/test_awdl_visit.py`: decoder accepts events 4 and 5, rejects a
  non-zero byte 6 on events 1 to 4.
- `check-module-compat.py`, `run-host-tests.sh`: unchanged and must pass.

### 5.3 Device test (after install and reboot of 0033; existing install tooling pattern, `run-awdl-0032-install.py` → 0033)

- **T0 regression:** the M0 command sequence on op2 behaves as on 0032.
- **T1 router cost, no Mac needed:** op6 start `0601 3c 02 04` (lease 60, rx format 2,
  flags 4), renewed every 30 s. 120 visits of 40 ms to 44, every 500 ms, for 60 s. Gateway
  ping 10/s plus PC → phone ping 10/s. Paired control: 60 s op6 without visits.
  Pass:
  - op6 still owned and not failed at the end;
  - visits = arrivals = returns = 120; watchdog returns 0; never disabled;
  - association, BSSID and channel unchanged;
  - gateway loss ≤ control + 0.5 point, no bubble event that the control lacks;
  - PC → phone loss ≤ control + 1 point;
  - p95 RTT ≤ 80 ms;
  - stay p95 within [28, 42] ms.
- **T2 receive under op6, Mac window open:** the M0b-B pacer, 26 aligned visits of 80 ms to the
  Mac's 44 slot under op6 with flags 4. Pass: ≥ 22/26 visits with a Mac frame on 44, plus the
  T1 router rules.
- **T3 failure paths:**
  - op6 without the flag: op4 gets `-EPERM`;
  - four 100 ms requests 200 ms apart: the 4th gets `-EAGAIN` (duty cap);
  - `iw dev wlan0 scan trigger` during visits: requests refused `-EBUSY` while scanning, no
    automatic disable, and the role behaves as on 0032 under scans;
  - op6 stop while away: radio home, then the role is disabled; the status shows home.
- Rollback: the previous module on disk (`/opt/awdl-fix-0033/prior-on-disk.ko` = 0032) and a
  reboot, with the boot-test rollback service as for 0029 to 0032.

### 5.4 Risks

- The op6 RF-preserving monitor geometry may change what the firmware delivers on 44 during
  ROC. T2 decides. The fallback is to re-point the monitor per visit, which is a new firmware
  experiment.
- Skipping the watchdog while away makes the role blind for up to 1 s. The skip cap and the
  post-return snapshot bound this.
- The duty cap and automatic disable add state on the main-thread/workqueue boundary. They use
  the existing `awdl_oc_lock` and the spinlock-only rule.
- Downlink loss during absences, if M0b-A finds it, is not fixable in this driver.
- The router channel is not ours to set. On 165 the Mac shares 6 of its slots, so hopping has
  little to prove there.

## 6. owly: is a Visit scheduler needed in the first version?

- **An unaligned visit loop at a fixed rate, from the add-on, is not enough.**
  - On 165 it heard the Mac in 2 of 28 visits: one frame every 14 s, against owly's 5 s peer
    timeout (`node.rs` `PEER_TIMEOUT_US`).
  - With the Mac sequence seen on 36/80 days (four 44 slots), a 90 ms visit per second contains
    a Mac MIF about 34 % of the time: about one frame every 3 s, which is the flapping already
    seen on 36.
  - The Mac must also hear the phone's PSF/MIF inside its own 44 slots. Random timing gives the
    same low odds.
  - The add-on does not parse AWDL frames, so it cannot align.
- **The first version needs a phase-locked visit, not the full `Visit` presence.** One visit
  per AWDL period (1048.576 ms), to one slot of the master's sequence, timed from owly's
  existing `Clock` (`sync.rs`), which already tracks the master's AW counter and phase. Request
  dwell = slot + 10 ms at slot start − lead (15 to 20 ms). Send PSF/MIF only between `arrival`
  and `return − guard`. Advertise the visited channel in that slot and 0 elsewhere. That is
  about one schedule function plus TX gating in owly. Slot choice from the full sequence,
  multi-window and transfers stay in M2/M3 as designed.
- For the kernel tests (M0b-B, M1 T2), the pacer helper with a phase computed on the PC
  stands in for owly.
- Before any of this, run a cheap check on the current router channel with **no** hopping:
  owly Fixed presence on 165 with the Mac window open, about 5 min with the existing add-on.
  The Mac is on 165 in 6 of 16 slots including multicast slot 0, so discovery may already be
  stable there. If it is, hopping is only needed when the router is on a channel the Mac does
  not use, and the end-to-end hopping proof has to wait for such a router state.
