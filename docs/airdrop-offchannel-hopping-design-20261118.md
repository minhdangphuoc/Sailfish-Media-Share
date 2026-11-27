# Connected AirDrop with channel hopping: history, firmware options and design (18 Nov 2026)

Status: **PC-only research and design.** No phone access, no driver or owly change, nothing
built. Goal from the owner: the phone stays associated to the router on any channel (36 in
practice) and its radio visits the Mac's AWDL channel (44, also 149/6) during the Mac's
availability windows, returning to the router channel in between, the way Apple devices do.

Line numbers refer to `scratchpad/build/gen4m-awdl-fix-0032` (the newest driver tree) unless
another tree is named, and to `~/Work/airdrop-work/owly` for owly.

## Short answer

- **Nothing that worked was reverted.** The connected visit code (patch 0014 plus the 0016
  cancel-recovery fix) is still in every tree up to 0032 (`os/linux/gl_vendor.c:1341-1745`) and
  its host tests still pass on 0032 (`python3 addons/airdrop/kernel/tests/run-offchannel-tests.py
  scratchpad/build/gen4m-awdl-fix-0032` → PASS, run today). It was **parked**, not removed: work
  moved to the RF-preserving monitor role (op6, 0017) and the receive-loss fixes (0029-0031),
  and op6 locks the visit path out (details in section 2).
- Real visits did run on the phone (13 Nov, driver 0016, one 20 ms visit to 44 each, three
  times). Each one arrived and came back (host events 11.0-13.4 ms apart), the phone stayed on
  router 36, and the router answered 3/3 after two of the three. **No visit-specific gate
  failed.** The runs were marked FAIL on gates that later proved to belong to the monitor
  session, not to the visit (RX warning count; a first-reply retry burst later fixed by 0017).
- The visit path was **never** run repeatedly, never on 44 with the Mac present, never with
  TX, never under the op6 role, and owly never had a hopping scheduler. That is the remaining
  work.

## 1. What was built and tested before

### 1.1 Kernel patch 0014: bounded connected visit (vendor 94 op4)

Source: `docs/airdrop-kernel-next.md:43-134`, code `gl_vendor.c:1341-1745`.

- Wraps the stock AIS remain-on-channel (ROC) state machine: `wlanoidAwdlOffchanStart`
  (`gl_vendor.c:1479-1563`) builds a `MID_MNY_AIS_REMAIN_ON_CHANNEL` message with its own cookie
  prefix `0x4157444c` and calls `aisFsmRunEventRemainOnChannel`; the AIS sends
  `CMD_ID_CH_PRIVILEGE` to the firmware (`mgmt/ais_fsm.c:3956-4003`).
- Limits: channels 6/44/149 only, dwell 20-250 ms, home time at least the last dwell and at
  least 50 ms (`gl_vendor.c:1358-1365, 1697-1716`). Refused (never queued) unless associated,
  keys in place, AIS in `NORMAL_TR`, no join/roam/pending request/CSA, no second connected BSS
  (`gl_vendor.c:1497-1526`).
- Restores AP TX on return (`awdlOffchanRestoreTx`, `gl_vendor.c:1404-1415`): the stock ROC
  path stops TX to the AP at request time (`ais_fsm.c:3979-3984`) and only the off-channel-TX
  path turns it back on.
- Kernel watchdog cancels at dwell + 150 ms (`gl_vendor.c:1676-1694`); arrival/return/cancel
  are reported as `0xa005` records in the ICS stream (`gl_vendor.c:1466-1470`,
  `nic/nic_rx.c:2191-2205`).
- Only usable inside an op2 monitor session that set flag bit 0 (`gl_vendor.c:1703`,
  `2715-2717`).

### 1.2 Patch 0016: cancel recovery

PC review found that after five failed cancels the helper reported "home" while the AIS was
still away (`docs/airdrop-connected-offchannel-test-plan.md:129-153`). 0016 keeps ownership on
failed cancel, retries at 1 s, allocates the abort before clearing flags, and restores AP TX
only when nothing else owns a channel request (`gl_vendor.c:1566-1674`). Host audit
`addons/airdrop/kernel/tests/audit-offchannel-cancel.py` and `run-offchannel-tests.py` cover it.

### 1.3 Tools

- `addons/airdrop/tools/run-awdl-single-visit.py` + `awdl-single-visit.sh`: one-shot
  controller (stop services, exclusive collector, 3 s non-renewed op2 session, one op4, cleanup,
  gateway check). Pinned to the 0016 module identity; with 0018+ on disk it refuses by design
  (`docs/airdrop-driver-retained-20261113.md`, "Historical test controllers ... should now
  refuse"). This is the only thing that is now unusable without an update.
- `addons/airdrop/tools/awdl-visit-capture.c`: static ICS collector (1-30 s).
- `addons/airdrop/tools/decode-awdl-visit.py`: strict decoder for `0xa004` (RX with channel)
  and `0xa005` (visit events).
- owly's reader skips `0xa004`/`0xa005` (`owly-radio/src/ics.rs`, noted in
  `docs/airdrop-connected-offchannel-test-plan.md:138`), so owly cannot see visit events today.

### 1.4 Phone results (13 Nov, driver 0016, router 36/80 MHz, op2 legacy monitor)

From `docs/airdrop-single-visit-controller.md`:

| Run | What ran | Visit result | Gate that failed and why |
|---|---|---|---|
| V1 (09:16) | nothing | no session | Controller: stock `cnmTimerStartTimerList (CNM WARN) Invalid NextExpiredSysTime` (timer 8 ms late) hit the "any new warning" stop rule before session start (lines 164-185). |
| V1r2 (09:21) | nothing | no session | Stock HAL wake message `Polling conn_infra ID failed (0xdeadfeed)` during ICS setup, also present on the original driver (lines 215-256). |
| V1r3 (09:47) | nothing | no session | Same CNM timer warning, 8 ms late (lines 336-361). |
| V1r4 (09:55) | one 20 ms visit to 44 | arrival→return 13.37 ms, counter 0→1, watchdog returns 0 | 235 RX "non-interesting type" warnings; first post-cleanup ping 2/3, later 3/3 without toggle (lines 393-423). |
| Monitor-only control (10:01) | op2, visits off | none | 123 of the same RX warnings: **they come from the monitor, not the visit** (lines 452-486). |
| Observed repeat 1 (10:18) | one 20 ms visit | 12.98 ms, ping 3/3 | 48 RX warnings only (lines 563-597). |
| Observed repeat 2 (10:25) | one 20 ms visit | 11.02 ms, ping 3/3 | 395 RX warnings only (lines 624-646). |

Driver timeline of V1r4 (lines 490-504): AP TX stopped at request 2620.2449 s; firmware grant at
2620.2750 s (**about 30 ms request→grant, with AP TX already blocked**); host abort at
2620.2885 s (13.5 ms after grant); AP TX back and AIS `NORMAL_TR` at 2620.2887 s. The
13 ms dwell for a 20 ms request is the stock timer: the grant timer is "granted interval minus
`AIS_JOIN_CH_GRANT_THRESHOLD` (10 ms)" (`gl_vendor.c:1153-1158`, `include/mgmt/ais_fsm.h:52`,
`ais_fsm.c:7063-7070`) plus main-thread lateness.

Mac captures on 36 (`docs/airdrop-return-capture-analysis-20261113.md`): first AP reply after
the visit run had 26 transmissions / 21.3 ms to the phone's Block Ack; the matched monitor-only
control had 20 retries / 14.4 ms. So the ACK/Block-Ack loss after cleanup is reproduced without
any visit. The cause was the legacy monitor forcing a narrow RF configuration
(`gl_vendor.c:1827`, `CW_20_40MHZ` on an 80 MHz BSS). 0017 preserves the negotiated geometry
and the same capture test then showed zero retries and 64-65 us BAs
(`docs/airdrop-preserve-rf-test-plan.md:200-231`). The phone's PM bit was set before and after
the visit (`airdrop-return-capture-analysis-20261113.md:42`).

Never tested on the phone: RX on 44 during a visit (V2-RX), TX on 44 during a visit (V2-TX),
watchdog return after controller death (V3), repeated visits (V4), anything with the Mac's
Finder open during a visit, anything under op6.

### 1.5 Other related tests, not visits

- **F1 (13 Nov, 0018, op6, Fixed on 36):** discovery worked (3 TLS/Discover exchanges); the
  60 s gate failed on a 20 ms CNM timer lateness against a 16 ms policy limit, plus two peer
  removals (`docs/airdrop-addon-station-rf-test-plan.md:1-10`). No visits were involved: the
  timer lateness is baseline main-thread behaviour of this driver (4-20 ms seen on the original
  driver too; `airdrop-single-visit-controller.md:355-361`).
- **Station scans:** the 300 s ONLINE_SCAN pauses the op6 role (`RF-preserving monitor paused /
  recovered`); BSS absence/presence events appear only during scans
  (`docs/airdrop-connected-ch36-peer-flap-20261118.md:81-86`). Scans are the one proven
  "leave and come back while associated" path, and AWDL action frames from 149 were received
  off-channel during scans (`docs/airdrop-codex-handoff.md:467-478`,
  `docs/airdrop-findings.md:516-520`).
- **Standalone 0015 (no router):** ROC hold on 44 with the monitor configured for 44 receives
  complete Mac frames and transmits on 44 (packet 10272, 5220 MHz) (`docs/airdrop-kernel-awdl-adr.md:343-347`).
- **Fixed on 36 (18 Nov, 0031):** peer flaps because the Mac is almost never on 36
  (0.75 action frames/s vs 9/s on 149) and its multicast slots are on 44
  (`docs/airdrop-connected-ch36-peer-flap-20261118.md`).

### 1.6 owly "Shared presence"

`Presence::Share` (`owly-awdl/src/node.rs:71-91, 725-748`) follows the master's sequence and
advertises only the slots where the master is on **our one channel**; it never hops. The
MediaTek backend allows it only when the station channel is 6, 44 or 149 and it is untested on
the phone (`owly-radio/src/mediatek.rs:7-13`: "No manual channel setting or per-slot radio
hopping is used"). It is not an off-channel mechanism and would not help on 36 (no overlap →
`no_overlap`, `node.rs:737-745`).

## 2. What was reverted or abandoned, precisely

| Piece | Status | Regression or experiment? |
|---|---|---|
| 0014 visit op4 + 0016 recovery | Present in 0032, host tests pass | Neither: parked. Last phone result was "visits work as host events; strict gate failed on monitor-caused warnings". |
| Visits under the current add-on mode | **Unreachable.** op2 (which owns visits) returns `-EBUSY` while op6 is active (`gl_vendor.c:2704-2707`) and op4 needs `awdl.offchan_ok` from op2 (`1703`). | A side effect of adding op6, not a deliberate revert. |
| 0029 A-MSDU receive fix | Enabled only by the op6 role (`nic/nic_rx.c:2246-2253, 2930-2941`) | So visits on op2 today would run without the 0029-0031 receive fixes (E1: 4/50 replies on the old path). |
| Single-visit controller | Identity-pinned to 0016, refuses on 0018+ | Stale tooling, not deleted. |
| owly hopping scheduler | Never written | Not abandoned work; it never existed. |
| One review revert in 0014's era | Real RSSI in `0xa001` was reverted (`docs/airdrop-codex-handoff.md:761-762`) | Unrelated to visits. |

So the owner's memory is half right: the visit mechanism got to "single visits work and
return", and then the project switched to the receive-loss work. It was not taken out.

## 3. What the firmware and driver offer for station-concurrent channel use

| Mechanism | Where | What it gives | Limits for AWDL |
|---|---|---|---|
| **ROC via CNM channel privilege** (used by 0014) | `ais_fsm.c:3956-4003, 7040-7080`; `CMD_CH_PRIVILEGE` `include/nic_cmd_event.h:2594-2610`, unified `include/nic_uni_cmd_event.h:3356-3380` | Firmware grants the channel for `u4MaxInterval` ms, leaves the BSS and reports absence/presence (`nic/que_mgt.c:8202-8245`). Used by stock wpa_supplicant for GAS/P2P while connected, so the firmware is designed to keep the association. | **No start-time field**: the grant is "as soon as possible". Timing is host-driven: about 30 ms request→grant seen once; return depends on a CNM timer on the main thread (8-20 ms lateness seen). AP TX is blocked from the request, not the grant. |
| **Online scan** | stock scan FSM | Firmware-timed off-channel dwells with absence handling; AWDL frames proven to arrive during scans | Dwell/channel set per scan request; scans stop the op6 role today; each scan is an AIS state change that blocks visits. Not schedulable to AWDL windows. Useful only as evidence that off-channel RX works. |
| **Firmware MCC (multi-channel concurrency)** | Interface combinations advertise 2 channels for STA+P2P, 4 for P2P (`os/linux/gl_p2p.c:186-210`); `cnmIsMccMode` (`mgmt/cnm.c:2359-2396`); tunables `MccBoost*` (`common/wlan_lib.c:8723-8727`) | Firmware time-slices two BSSes on different channels and does the PS signalling to the AP itself; no host timers | Slice lengths and phase are firmware choices (not alignable to the Mac's windows); needs a second BSS (P2P GO/GC) on 44; ICS monitor behaviour under MCC unknown. Plan B only. |
| **NoA** | `CMD_ID_SET_NOA_PARAM` (`include/wsys_cmd_handler_fw.h:242`) | GO-side absence schedule for P2P clients | We are a station of the router, not a GO; NoA does not tell the router anything. Not applicable. |
| **PS-null to the AP** | Firmware | The station tells the AP it dozes (PM=1), AP buffers, station wakes on return | Not exposed as a host command in this driver. The host only sees the firmware's absence/presence events. The phone already runs with PM=1 on 36 (capture), which favours hopping: the AP already buffers. Whether the firmware sends a fresh PM=1 null before an ROC dwell is **unverified** (needs a capture on 36). |

What the gen4m driver would need for Apple-like hopping:

1. Visits available while op6 owns the RF-preserving monitor (so 0017 geometry and the
   0029-0031 receive fixes stay in force).
2. The op6 watchdog must not treat our own visit as a broken station context. Today the 1 s
   watchdog takes a snapshot that is refused when the AIS is not `NORMAL_TR`, a channel is
   requested/granted or AP TX is off (`gl_vendor.c:1862-1870`), and any refusal stops the role
   (`gl_vendor.c:2108-2121`). At 25 % duty that would stop the role within seconds.
3. Dwell that means what it says: for our cookie, set the grant timer to the requested dwell
   (the same way 0015 does with `awdl_st_timeout`, `gl_vendor.c:1153-1158`), so a 120 ms request
   gives about 120 ms on channel, not 110 + lateness.
4. A "requested" event with a timestamp, so user space can measure request→grant and lead its
   requests.
5. A circuit breaker that disables visits for the rest of the session on any anomaly (section 4.6).

## 4. Design: Apple-like hopping

### 4.1 Roles

- **Kernel (patch 0033+):** executes single bounded visits on request, reports precise events,
  enforces safety limits and the circuit breaker. No schedule in the kernel.
- **owly (new presence mode, working name `Visit`):** knows the Mac's AWDL clock and sequence,
  decides which slots to visit, asks for each visit ahead of time, and sends only while the
  kernel says the radio is on the visited channel.
- **Add-on (airdropd):** turns the mode on only when connected on a non-AWDL channel, passes
  the op6 visit flag, and falls back to Fixed on any refusal or breaker event.

### 4.2 Slot schedule from the peer's availability windows

AWDL timing (owly `sync.rs:12-14`): AW = 16 TU, slot = 4 AWs = 64 TU = 65.5 ms, sequence = 16
slots = 1048.6 ms. The Mac's recorded sequence `[44,44,149,0,0,0,0,0,6,44,44,0,0,0,0,0]`
(`docs/airdrop-ipad-diagnosis.md`) has two 2-slot windows on 44 (slots 0-1 and 9-10) and its
multicast slots 0 and 10 on 44.

1. Take the master's sequence (owly already tracks it per peer, `node.rs:725-748`).
2. Pick visit windows on one channel, preferring the same band as home (44 or 149 from 36; 6
   only later because a 5→2.4 GHz switch is a bigger RF change). Merge adjacent slots.
   Prefer windows that contain slot 0 or 10 (multicast) so the phone hears the Mac's mDNS.
3. Cap: at most 2 windows per sequence, each ≤ 2 slots (131 ms), total duty ≤ 30 % at first.
   For the recorded Mac that is 262 ms away per 1049 ms (25 %), home gaps of about 458 and
   327 ms.
4. Request each visit `lead` ms before the window start, where `lead` is the measured p95
   request→grant latency (initial guess 30-40 ms, from V1r4), and dwell = window length + a small
   guard (one AW, 16 TU).
5. Advertise our own sequence as the visited channel in visited slots and 0 elsewhere (honest
   "unavailable"). Optionally later: advertise 36 in home slots.
6. Rank masters counter-first like `Share`, so the phone follows the Mac's schedule instead of
   imposing a Fixed one.
7. Re-derive on every master sequence change; if the master has no 6/44/149 slot, stop visiting
   (fall back to Fixed).

### 4.3 Leaving and returning (router link)

- **Before leaving:** the kernel path stops AP TX at request time (stock). The firmware owns
  the PS signalling. Requirement to verify in M0/M1 with a Mac capture on 36: before each
  absence the phone sends a Null (or QoS Null) with PM=1 and gets an ACK; after return it sends
  PM=0 Null or a PS-Poll/trigger and the AP delivers buffered frames with few retries. If the
  capture shows the AP retrying into the absence (as in the 26-transmission case), the design
  needs a host-requested PS indication, which this driver does not expose: that becomes a
  firmware-limitation finding.
- **Return deadline:** hard limit = dwell + 50 ms (kernel watchdog; tighter than today's 150 ms
  once lateness is measured). Firmware `u4MaxInterval` = dwell as well, so the firmware ends the
  grant even if the host timer is late (whether it does is an open question, see M1).
- **What keeps the router link alive:** the station stays in PS with the AP buffering;
  away ≤ 131 ms at a time misses at most 1-2 beacons (typical 102.4 ms interval); home gaps
  ≥ 300 ms contain at least two beacons with TIM; normal data and keepalives go during home
  time. No change to the router association, keys or BA sessions.
- **Scans and roams win:** if the AIS leaves `NORMAL_TR` the visit is refused and owly skips
  that window. No visit may be queued.

### 4.4 Receive during a visit

- Keep the op6 role (RF-preserving monitor, 0029 A-MSDU conversion, 0030/0031 PN checks) active
  across visits; those fixes apply to the home-channel traffic and are not changed.
- The op6 monitor command carries the home geometry (36/80). Whether the firmware ICS path
  delivers AWDL frames received on 44 during the ROC with that monitor setting is the **single
  biggest unknown** (V2-RX never ran). Evidence for: AWDL frames arrive during scans off-channel;
  the standalone hold on 44 receives. Evidence against: the four RX records in V1r4 were all on
  36, but no Mac was active then. If it fails, the next option is re-pointing the monitor to the
  visit channel for the dwell, which is a separate, riskier firmware experiment.
- Data (Mac → phone unicast) during a visit additionally needs the firmware to ACK frames to
  the AWDL MAC on 44 (gate (c), never isolated). Connected transfers on home 149 worked on
  11 Nov, so it works on the home channel; on a visited channel it is untested.

### 4.5 Transmit during a visit

- owly sends only between an `arrival` event and `return - guard`. Frames not sent by then stay
  queued in owly for the next window (owly already holds unicast until a shared slot,
  `node.rs:791-800`).
- Action frames (PSF/MIF) and multicast first, then unicast with ACK (`no_ack = false` in this
  mode: the peer is really on the channel for the whole window).
- Injection while at home must not be delayed into the visit or vice versa; a frame accepted
  by the kernel close to departure can go out on the wrong channel. Acceptable (harmless,
  wasted airtime) but counted.
- TX on 44 during an ROC is unverified (V2-TX); proven only for the standalone hold.

### 4.6 Failure handling: never lose the association

Kernel circuit breaker, per session; any of these sets `offchan_ok = false`, cancels a running
visit, emits a `0xa005` event with a reason, and the role keeps running at home:

- return not seen by dwell + 50 ms, or a cancel failing once;
- AP TX not restored within 10 ms of return, or BSS still absent after return;
- beacon-loss/disconnect/roam/CSA/join event, or AIS not back in `NORMAL_TR` after return;
- duty cycle over the cap in any 1 s window (kernel-enforced, not trusted from user space);
- a request refused for anything other than "busy" twice in a row.

owly/add-on: on a breaker event, owly drops to Fixed presence on the home channel (today's
behaviour) and the add-on keeps the session; it reports "hopping disabled" in the journal.
The add-on's 5 s link poll already fails the session on a lost or changed station; that stays.

## 5. Staged plan

Durations are rough and assume normal owner availability for reboots and the Mac.

### M0: answer the RX question without a new kernel (1 day incl. tooling)

Cheapest experiment that settles the biggest unknown. Uses the **current 0032 driver as
installed** (op2 + op4 still exist), no install, no reboot.

- Tooling (PC): a small loop runner from `awdl-visit-capture.c` + vq: op2 session with visit
  flag, RX format 2, one 100 ms op4 to 44 every 1000 ms, unaligned, for 30 s, collector on;
  plus a paired control with the visit flag off. Update the single-visit controller's identity
  check or write a new script; keep its cleanup.
- Test: Mac Finder AirDrop window open, phone on router 36, ping the gateway at 10/s during
  both runs, Mac sniffer on 36/80 if available.
- Pass: ≥ 1 complete `0xa004` frame from the Mac's AWDL MAC with channel 44 inside a visit
  window; association unchanged; ping loss during visit run ≤ loss in the control run + 1 %;
  no new firmware assert/reset; visit counter = number of requests minus logged refusals.
- Fail: zero Mac frames in ~30 visits (each overlaps a Mac 44 window with about 40 %
  probability, so ~12 expected overlaps) → RX during ROC with home monitor does not work;
  next is the monitor re-point experiment, and hopping becomes high-risk.
- Caveat: op2 runs the narrow monitor without the 0029 receive fix, so expect the known
  enable/disable retry transient and A-MSDU loss on bursts; the control run separates those.
- Rollback: Stop session (`0200000100`), cancel (`042c000000`); nothing on disk changes.

### M1: kernel 0033, visits under op6 (3-5 days incl. review, install, reboot)

New tree copied from `scratchpad/build/gen4m-awdl-fix-0032`.

- op6 start flag bit for "allow visits"; op4 accepted when op6 owns with that bit.
- op6 watchdog/snapshot: while our visit is requested/on channel, or within 100 ms after
  return, skip the check; after that, compare against the saved geometry as today.
- Grant timer for our cookie = requested dwell; firmware `u4MaxInterval` = dwell.
- New `0xa005` event "requested" (and reason codes for refusals/breaker).
- Circuit breaker and duty cap (4.6). Host tests extend `run-offchannel-tests.py` and the RF
  harness.
- Phone test (no Mac traffic needed, Mac sniffer on 36 wanted): op6 session, one 20 ms visit to
  44 every 500 ms for 60 s, ping gateway 10/s.
- Pass: 0 ping loss beyond the op6-only control; association, BSSID and op6 role unchanged
  for 60 s; all visits with arrival/return, p95 request→grant and arrival→return recorded;
  return late by > 20 ms in < 1 % of visits; no breaker trip; capture shows PM=1 Null before
  absence (or document that it does not).
- Rollback: previous module on disk (`/opt/awdl-fix-0033/prior-on-disk.ko` = 0032) + reboot.

### M2: one aligned window per sequence (owly, 1 week)

- owly: parse `0xa004`/`0xa005` in `ics.rs`; new `Visit` presence; schedule from the master
  sequence (4.2), TX gating (4.5); config `presence = "visit"`.
- Add-on: pass op6 visit flag when the home channel is not 6/44/149 and config allows it.
- Test: Mac Finder open, phone on 36, one 2-slot visit per sequence to 44 (12 % duty), 3 min.
- Pass: one `add peer`, 0 `remove peer`; rx_action ≥ 3/s (vs 0.75/s today); `queries heard`
  > 0; gateway ping loss 0 and p95 RTT < 200 ms; Mac lists the phone for the whole run.
- Rollback: `presence = "fixed"` in radio.toml (no driver change).

### M3: two windows, transfers (1 week)

- Both 44 windows (25 % duty), unicast with ACK.
- Test: Mac→phone and phone→Mac transfers of 1 MB and 25 MB, checksums both ends, ping to the
  gateway throughout.
- Pass: both transfers complete with matching hashes; router ping loss ≤ 1 %; no association
  change; no breaker trip. Throughput is recorded, not gated.

### M4: robustness (ongoing)

- 30 min soak with periodic transfers; 300 s scans during the run (visits must pause and
  resume); other home channels (149 → visit 44, 2.4 GHz home → visit 44 or 6); another router.
- Pass: no lost association, no manual Wi-Fi toggle, breaker events explained.

## 6. Risks, honestly

- **Main risk:** the firmware's off-channel RX/TX under ROC with an active monitor. If the ICS
  path does not deliver 44 frames during a visit (M0 fails), there is no cheap fix; re-pointing
  the monitor per visit is a new firmware behaviour experiment with unknown cost.
- Timing is host-driven: request→grant (one sample, 30 ms) and CNM timer lateness (up to 20 ms
  seen) add jitter. The 131 ms Mac windows tolerate tens of ms; finer schedules will not work.
- PS signalling to the router is the firmware's and unverified. If the AP keeps transmitting
  into absences, router throughput and BA state suffer; the driver gives no host control.
- AP TX is blocked from request to return (about 45 ms for a 13 ms visit in V1r4); at 25 %
  duty router latency will rise to ~100-150 ms worst case. That is how Apple devices behave
  too, but it must stay loss-free.
- Mac's sequence varies (other Macs/iPhones use 149 or 6 windows). 2.4 GHz visits from a
  5 GHz home are a bigger change and are left for M4.
- Plan B if ROC timing proves unusable: firmware MCC with a P2P interface on 44. Cheapest
  experiment for it: with the stock driver path, `wpa_cli -i p2p0 p2p_group_add freq=5220`
  while connected on 36, check the group comes up, ping the router, then remove the group. It
  only proves the firmware will time-slice; alignment to AWDL windows would still be absent.

## 7. Recommended order

1. M0 on the current driver (no kernel work), with the Mac open. It decides whether the whole
   approach is viable.
2. If M0 passes: M1 kernel 0033 (op6 visits, watchdog fix, exact dwell, events, breaker).
3. M2 owly `Visit` presence with one window, then M3, then M4.
4. If M0 fails: run the Plan B MCC probe and the monitor re-point experiment as separate
   decisions before writing any scheduler. Meanwhile the router-on-44/149 configuration
   (validation matrix item A) remains the working answer.

## 8. M0 controller (PC tooling, written 19 Nov 2026)

Files in `addons/airdrop/tools/`: `run-awdl-hop-m0.py` (PC controller), `awdl-hop-m0.sh`
(phone side, detached, own cleanup trap), `tests/test_hop_m0.py` (offline tests). It is the
single-visit controller updated to the current driver and extended to a 28-visit loop; the
single-visit controller itself is unchanged.

Usage (nothing touches the phone without `--approved` and `--usb`):

```
python3 addons/airdrop/tools/run-awdl-hop-m0.py --check                     # PC only
python3 addons/airdrop/tools/run-awdl-hop-m0.py --phase stage   --approved --usb enxXXXXXXXXXXXX
# owner opens the Mac's AirDrop window (Finder > AirDrop) and keeps it open
python3 addons/airdrop/tools/run-awdl-hop-m0.py --phase run     --approved --usb enxXXXXXXXXXXXX
python3 addons/airdrop/tools/run-awdl-hop-m0.py --phase collect --approved --usb enxXXXXXXXXXXXX
python3 addons/airdrop/tools/run-awdl-hop-m0.py --report scratchpad/out/awdl-hop-m0-collect-<stamp>
```

- Identity check: Build ID `6051cbac1220f8cff2c3883ec6787bf8b00f94bd` (driver 0032), module
  file hash `3d9415be...`, `uname -r` 6.12.38-4k, plus every other gate of the single-visit
  controller (router 28:d1:27:5a:70:a8 on 5180, gateway 192.168.31.1, owly idle, app closed,
  no boot-test guard, session and hold inactive, only idle p2p clients, no reader, no earlier
  kernel BUG/assert). Added: op6 roles off, iputils `ping` (needed for 10/s).
- `run` does: stop `mediashare-airdropd.service` and `owlyd.service`; visit window (op2 session
  with visits allowed, 28 requests of 100 ms to channel 44, one per second, 10/s gateway ping,
  ICS collector); 8 s home pause; control window (same, no op4); cleanup (cancel, session stop,
  collector stop, services started, link and gateway re-checked). No D-Bus method call, no
  connman call, no rmmod/insmod/install/reboot; the only D-Bus access is the baseline's
  read-only owly `State` property.
- Aborts at once (then cleans up) on: lost association, more than 3 lost pings in a row,
  kernel BUG/assert/firmware assert or reset, unexpected op state (session, rx format, channel,
  permission, visit not home 0.4 s after a request, visit counter not equal to accepted
  requests, watchdog return), two refusals in a row, collector gone.
- `collect` prints the per-visit table (request time, request-to-arrival, arrival-to-return, frames
  inside), every Mac or AWDL action frame with channel and visit membership, ping loss visit vs
  control with the raw counts, and `M0 PASS`/`M0 FAIL` with the reasons. A FAIL with no frame
  heard is a valid result. PASS needs all of: at least one complete frame from the Mac's AWDL
  MAC (ae:9e:84:5b:46:7d) with channel 44 inside a visit, clean phone-side exit (stayed
  associated, no abort, cleanup clean), ping loss in the visit window at most control loss + 1
  percentage point.

**M0b parameters** (PC tooling, 19 Nov 2026). The controller takes optional flags, forwarded to
the phone script, which validates them again and refuses (exit 2) out-of-range values:

- `--dwell-ms N`, 20..250, default 100. Sent as the little-endian 16-bit value in the 5-byte
  request `04 2c 00 <dwell le16>` (100 ms = `042c006400`, 250 ms = `042c00fa00`).
- `--interval-ms N`, default 1000. At least max(dwell+150, 250), and the home time between
  visits (interval - dwell) at least max(dwell, 50 ms); so dwell 250 needs interval >= 500.
- `--visits N`, 1..60, default 28, at most floor(28000 / interval-ms) so every visit fits in
  28 s of the collector's 30 s capture. When not given, the default is capped to that limit
  (stated in the params line); an explicit larger value is refused. Several collector
  windows are not used.
- Derived on the phone: window = visits * interval; ping count = window/100 ms + 20 (10/s plus
  2 s margin; 300 by default); the control window uses the same timing without op4.
  The home-state check waits max(dwell + 100, min(400, interval - 150)) ms after the request
  (400 ms by default), so it is after the dwell and before the next request.
- Evidence: `run/params.txt` on the phone, `params.json` in the PC run directory; `collect`
  prints a params line, the duty cycle (dwell/interval), and the visit-window ping loss with
  the frames heard on 44 inside visits for that dwell/interval. Defaults reproduce the earlier
  run exactly (100 ms, 1000 ms, 28 visits). No phone run has happened with other values.

Verified (PC only): 23 offline tests (identity refusal on a wrong build id, module hash, uname,
busy owly, open app, active session, non-iputils ping; every abort path above on mocked command
output with cleanup always running, including termination; analysis and pass rule on built ICS
records), `sh -n`, `--check`. **Not verified:** everything on the phone: that `ping -i 0.1`
works there, that the pinned program hashes match what is installed, that the visit counter
and watchdog fields behave as assumed across sessions, that the Mac's AWDL window shows up in
the capture, and the actual M0 outcome. No run has happened.

Choices where this document was ambiguous: (1) the collector tool is capped at 30 s, so the
visit loop sends 28 requests (one per second, inside the 30 s capture) instead of 30; the ping
runs the full 30 s. (2) "1 %" is read as one percentage point absolute. (3) "Complete Mac
frame" is a decoded `0xa004` record (the decoder already rejects truncated ones) whose source
is the Mac MAC; AWDL action frames from other sources are listed but do not satisfy PASS.
(4) The phone-side abort check on kernel messages uses BUG/assert/firmware-reset only; the
single-visit controller's "any `[wlan]` WARN/ERROR" rule is not applied, because the design
documents those as monitor-caused RX warnings (they are counted in the saved dmesg).

### 8.1 First runs on the phone (19 Nov 2026) and the refused visits

Router state since a router restart on 19 Nov: channel 165 / 20 MHz (5825 MHz, same BSSID),
not 36 / 80 MHz. The controller's `link36` gate and the status channel check accept 165 (a5)
as well as 36 (24); run 1 (`scratchpad/out/awdl-hop-m0-collect-20261119T120216Z`) aborted on
the channel check before that was added.

Run 2 (`awdl-hop-m0-collect-20261119T120334Z`): the op2 session started with visits allowed
(status byte 14 = 01), then the first two op4 requests returned rc=1 and the run aborted on
"two refusals in a row", with no kernel log line in the window. Cleanup was clean.

**Cause: the controller's op4 payload, not the driver and not channel 165.** The script sent
`042c6400`, i.e. a 3-byte payload `2c 64 00`. `awdl_offchan_ctrl` (`gl_vendor.c` 0032, line
2738) requires exactly 4 bytes `[u8 channel][u8 0][le16 dwell_ms]` and returns `-EINVAL`
before it reaches `awdl_offchan_start_locked` or the CNM/ROC path, which is why nothing was
logged. The 13 Nov single-visit controller used the correct form `042c001400` (20 ms). The
session start bytes `0201050201` are correct: `[enable 1][lease 5][rx_format 2][flags 01]`,
flags bit 0 = `AWDL_SESSION_F_OFFCHANNEL` (`data[3]`, line 2715). The offline tests had
pinned the same wrong string, so they could not catch it.

Bounded single-visit diagnostic on the phone (M0 gates and cleanup; evidence
`scratchpad/out/awdl-hop-diag-20261119T1410Z`, phone copy `/opt/awdl-hop-diag.1795090093`):

```
OLD_PAYLOAD  vq 042c6400    -> ack: -22 (Invalid argument)
NEW_PAYLOAD  vq 042c006400  -> ack: 0 (ok)
status +30 ms:  visit state 02 (away), visit channel 2c, visits 1
status +430 ms: visit state 00 (home), visits 1;   second request: ack 0, visits 2
ICS events: visit 1 request->arrival 10.9 ms, arrival->return 88.2 ms, channel 44
            visit 2 request->arrival 16.5 ms, arrival->return 88.5 ms, channel 44
gateway ping 10/s: 90 sent, 90 received, 0 % loss; no new kernel lines; services
active, still associated on 5825, session inactive after cleanup
```

So visits work from home channel 165 / 20 MHz with driver 0032; no driver change is needed.
The ~88 ms stay for a 100 ms request matches the stock grant-timer shortfall noted above.

Controller changes (PC side, 23 offline tests pass, `--check` passes):

- `awdl-hop-m0.sh`: visit request is `visit=042c006400` (channel 44, pad 0, 100 ms LE); the
  driver's ack text is recorded as a 6th column of `requests.tsv` and in the `VISIT` line.
- `awdl-hop-m0.sh`: the kernel BUG/assert check in the window compared dmesg timestamps
  (kernel clock, stops in suspend: ~41 000 s) with `/proc/uptime` (includes suspend:
  ~72 000 s), so it could never fire. It now uses the timestamp of the newest dmesg line as
  the start mark (`klog_mark`).
- `run-awdl-hop-m0.py`: `parse_requests` accepts the 6th column.
- `tests/test_hop_m0.py`: decodes the visit payload against the driver layout (4 bytes, pad
  0, channel 44, 100 ms); refusal mocks print the driver's ack; the BUG mock uses a kernel
  timestamp below the uptime, which the old check would have missed.

The fixed controller is staged (`/opt/awdl-hop-m0`; earlier copies `/opt/awdl-hop-m0.run1`,
`.run2`). The M0 question itself (Mac frames on 44 during a visit) is still open: it needs
the `run` phase with the Mac's AirDrop window open.

Note for the analysis: during run 2, AWDL action frames were recorded on channel 165 from
`be:f6:61:19:94:b4`, not from the known Mac address `ae:9e:84:5b:46:7d`. This is probably
the same Mac with a rotated AWDL address. The PASS rule only accepts `ae:9e:84:5b:46:7d`, so a
run where the Mac uses the new address would report FAIL even when frames are heard; check
the listed frame sources before reading a FAIL as "not heard".

### 8.2 M0 result, 19 November 2026 (phone on router channel 165 / 20 MHz, driver 0032, Mac AirDrop window open)

Evidence: `scratchpad/out/awdl-hop-m0-collect-20261119T12*` (newest) and `awdl-hop-m0-run-20261119T121608Z`.

- 28 visits of 100 ms to channel 44, one per second, all accepted, all returned: request-to-arrival
  12.3 to 30.3 ms, arrival-to-return 88.2 to 96.3 ms. The phone stayed associated; kernel log shows only the
  normal remain-on-channel transitions and the TxAllowed pause; no BUG/assert.
- AWDL action frames from another device were recorded **on channel 44 inside a visit** in 2 of 28 visits
  (visits 20 and 21): the firmware does hand frames heard on the visited channel to the host while the
  monitor is set for the home channel. This answers the open V2-RX question: yes, in at least these cases.
- Router ping at 10/s: 290/300 with visits (3.33 % loss, longest gap 2) versus 300/300 in the control. This is
  worse than the pass margin (control + 1 point), so the formal M0 verdict is **FAIL on ping loss**, not on
  reception. The cause is the stop in transmit to the router while away (TxAllowed false during each visit);
  a 100 ms visit every second is a heavier load than Apple-like slotting would use.
- The runner reported phone-side exit 1 although it printed RUN_COMPLETE and cleanup was safe (services active,
  Wi-Fi associated, gateway 3/3). The cause of the non-zero exit is not yet identified.
- Peer frames were also heard on the home channel from the Mac's changed AWDL address.

Not shown: that the frames heard on 44 are the Mac's availability windows, that a transfer works, or that
shorter or rarer visits remove the ping loss.
