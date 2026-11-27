# AirDrop kernel next: feasibility and patches 0011–0015

Prepared 2026-11-12. **Everything here is UNTESTED ON DEVICE.** The work was done offline:
source reading, patches, two module builds and a host test. Nothing was loaded, installed or
copied to the phone. Line numbers refer to gen4m at commit 4f82616 (m5810_bsp) before any patch.

## Summary

| Option | Verdict | Patch | Risk | What decides it |
|---|---|---|---|---|
| B. TX batch + per-frame rate | Feasible in the host driver | 0011 | Low for batch and OFDM rates; HT rates unknown | One transfer with a higher rate, compared with the same build at the default rate |
| D. Driver-owned monitor lifecycle | Feasible | 0012 | Low to medium (changes when the monitor is switched off) | Kill the daemon and watch the monitor go off |
| C. RX metadata, ring lock, fewer drops | Feasible | 0013 | Low to medium (touches the RX export path) | Counters and record parsing during a transfer |
| A. Off-channel visit while associated | Host side feasible; firmware behaviour unknown | 0014 | High | Guarded device test; see "Open questions" |
| A-MPDU / hardware A-MSDU for injected frames | Not feasible without firmware support | none | n/a | n/a |

Most important finding: **every injected frame, DATA included, is sent at the lowest basic rate of
the AP's BSS**, normally 6 Mbit/s on 5 GHz. That is a hard cap of roughly 5 Mbit/s even with the
whole airtime, and it is cheaper and safer to lift than the channel problem. Test the rate first.

## The rate finding (affects how the measured speed is read)

- The inject path builds an MMPDU with `MSDU_RATE_MODE_AUTO` (patch 0002, `wlanoidInjectRawFrame`).
- `nicTxProcessMngPacket()` (nic/nic_tx.c:3804) turns AUTO into `nicTxSetPktLowestFixedRate()`
  unless `fgMgmtForceAutoRate` is set, which the inject path never does.
- `nicTxSetPktLowestFixedRate()` (nic/nic_tx.c:4856) takes the rate code from the station record
  or, when there is none, from `prBssInfo->u2HwDefaultFixedRateCode`. Injected frames use
  `STA_REC_INDEX_NOT_FOUND` or `STA_REC_INDEX_BMCAST`, so they get the BSS value.
- `nicTxUpdateBssDefaultRate()` (nic/nic_tx.c:5026) sets that value to the lowest basic rate of the
  BSS, falling back to 6 Mbit/s OFDM (or 1 Mbit/s CCK on a non-OFDM 2.4 GHz BSS).
- The TXD then carries "fixed rate from descriptor" (nic/nic_txd_v2.c:686).

Consequence, as arithmetic and not as a measurement: a 1500-byte frame at 6 Mbit/s occupies about
2.1 ms, so about 5 Mbit/s is the ceiling with 100% of the airtime. The measured 1.5–2.1 Mbit/s
(docs/airdrop-throughput-notes.md) would then mean the phone was on air roughly a third of the
time. That does not fit "one usable slot in sixteen" (about 6%). Either the Mac listens on the
phone's channel far more than its announced sequence says (plausible if the Mac is associated to
the same AP, where its "0" slots are spent on that channel), or the on-air rate is not what the
source says. **The on-air rate was never captured.** A monitor capture of one transfer settles it.

On a 2.4 GHz AP whose lowest basic rate is 1 Mbit/s the cap would be about six times lower still.

## A. Off-channel operation while associated

**Verdict: the host driver already has the mechanism; whether the firmware does something useful
with it during a monitor session is unknown. Implemented as patch 0014, inert unless used.**

Evidence that the mechanism exists and works for a connected station:

- `NL80211_CMD_REMAIN_ON_CHANNEL` on wlan0 is implemented: `mtk_cfg80211_remain_on_channel()`
  (os/linux/gl_cfg80211.c:2823) posts `MID_MNY_AIS_REMAIN_ON_CHANNEL`; the wiphy advertises a
  maximum of 5000 ms (os/linux/gl_init.c:5577).
- `aisFsmRunEventRemainOnChannel()` (mgmt/ais_fsm.c:8264) accepts the request in `NORMAL_TR`
  (connected) and steps to `REQ_REMAIN_ON_CHANNEL`, which asks the channel manager for the channel
  (mgmt/ais_fsm.c:3954); `cnmChMngrRequestPrivilege()` sends `CMD_ID_CH_PRIVILEGE` to the firmware
  (mgmt/cnm.c:699). The grant comes back as an event (`aisFsmRunEventChGrant`, mgmt/ais_fsm.c:6934).
- Auto-return is in the driver, not in user space: on the grant the AIS starts
  `rChannelTimeoutTimer` for the granted interval minus 10 ms (mgmt/ais_fsm.c:7065);
  `aisFsmRunEventChannelTimeout()` (mgmt/ais_fsm.c:8654) releases the channel and returns to
  `NORMAL_TR`.
- The firmware reports a BSS as absent/present (`qmHandleEventBssAbsencePresence`,
  nic/que_mgt.c:8184), which is how the host learns that the station left its channel. The
  power-save frame towards the AP is the firmware's job; the host source does not show it.
- The same state machine sends management frames off channel for the AIS BSS (`AIS_STATE_OFF_CHNL_TX`),
  so MMPDUs of that BSS are transmitted on the granted channel. The inject path queues exactly
  such MMPDUs.

Why plain nl80211 ROC from user space is not good enough (all from the source):

1. **TX to the AP is not restored.** `REQ_REMAIN_ON_CHANNEL` sets `qmSetStaRecTxAllowed(AP, FALSE)`
   (mgmt/ais_fsm.c:3977). Only the off-channel-TX path sets it back (mgmt/ais_fsm.c:4031, 9838).
   The ROC timeout and the ROC cancel go back to `NORMAL_TR` without it, so infrastructure TX
   would stay parked in the pending queues until something else updates the station record.
2. **Requests are queued, not refused.** If the AIS is not in `NORMAL_TR` the request waits in the
   pending list and fires at an arbitrary later time. Useless for a schedule and unsafe.
3. **Short durations underflow.** The timer is "granted interval − 10 ms", unsigned. A grant of
   10 ms or less would arm a very long timer.
4. A request that the firmware never grants has no timeout of its own.
5. cfg80211 broadcasts ROC events, which wpa_supplicant also receives.

Patch 0014 wraps the mechanism: social channels only (6, 44, 149), dwell 20–250 ms, only inside
a monitor session that asked for it, refused (not queued) unless the station is in normal traffic
state with keys installed and no join, roam, channel switch, pending AIS request, second
connection or MLO; minimum home time equal to the last dwell (at least 50 ms); TX to the AP
restored on every way home; a kernel watchdog cancels the visit dwell + 150 ms after the request
whether or not user space is alive; the session watchdog, session end and driver teardown cancel
it too; nothing is reported to cfg80211; `0xa005` records in the RX stream carry the arrival and
return times.

Open questions that only the device answers:

- **RX during the visit.** The monitor was configured with the home channel (`CMD_ID_SET_MONITOR`
  carries band, channel and hardware band). Whether frames received on the visited channel reach
  the host while that configuration is active is firmware behaviour. Earlier tests saw full AWDL
  action frames during scans without the monitor, so action frames may arrive; DATA frames are
  less certain.
- **TX during the visit.** Expected to go out on the visited channel (see off-channel TX above),
  not verified.
- **Latency.** Request → grant and release → home are firmware round trips. An AWDL slot is about
  65 ms. If the switch costs tens of milliseconds, only multi-slot dwells are worth it. The
  `0xa005` timestamps measure this.
- **Effect on the AP link**: missed beacons, buffered traffic, disconnects at high duty cycle.
- **Firmware stability** with monitor and channel privilege combined. A firmware assert would
  trigger the driver's chip reset; the session code treats that as "driver down".
- Channel 6 from a 5 GHz AP may be served by the other radio (DBDC) or by the same one; unknown.
- The admission check refuses while `fgIsChannelRequested/Granted` are set. If the AIS keeps one
  of them set during normal traffic on this build, every visit is refused with `-EBUSY`. Safe,
  but then the feature does nothing; `STATUS` and the return code show it.
- Known gap (from the source, review 2026-11-12): if something else sends a remain-on-channel
  request for wlan0 through nl80211 while a visit is running (wpa_supplicant does that for GAS or
  DPP, not in normal use), the AIS overwrites its single request record, cookie included. The
  wrapper's cancel then no longer matches, so the visit ends only when the AIS channel timer
  fires (granted interval − 10 ms), and the return is reported to cfg80211 under the other
  cookie. The wrapper's watchdog still restores TX to the AP once the AIS is back in normal state.
- Found and fixed in review (2026-11-12, rebuilt): a cancelled visit restored TX to the AP only
  if the AIS was back in its normal state. The AIS leaves that state at once for queued work (a
  scan requested during the visit), and TX would then have stayed stopped until the next
  reassociation. The cancel path now restores TX unless the AIS holds another channel request.
- Not fixed: the "second connection" check looks for a connected BSS. A hotspot without clients
  is not connected, so a visit is not refused and the hotspot loses the radio for the dwell.
  Keep the hotspot and Wi-Fi Direct off for stage 4.
- The watchdog also restores TX to the AP on a return it did not see start to finish. It checks
  "connected, same station record index, AIS in normal state", like the stock off-channel TX
  path; it does not check that keys are installed after a reconnect that happened inside the
  visit window (at most 400 ms).

Not chosen: pointing the monitor command itself at another channel. The stock monitor path
(`wlanoidSetMonitor`, common/wlan_oid.c:16128) is an exclusive sniffer mode; there is no sign that
the firmware signals absence to the AP for it, so it would drop frames from the AP silently.

Expected gain, if it works: with the Mac sequence recorded on 2026-11-12
(`[44,44,149,0,0,0,0,0,6,44,44,0,…]`) two 2-slot visits to channel 44 per period would add four
slots to the one on 149. Whether that multiplies throughput depends on the first section: if the
rate is the limit, it does not.

## B. TX efficiency

**Batch and per-frame rate: feasible, patch 0011.** A-MPDU and hardware A-MSDU: not feasible.

- One vendor command per frame costs one `kalIoctl` round trip to the driver's main thread per
  frame. The batch op takes up to 16 frames per round trip.
- The per-frame rate uses the same TXD field as the default (see the rate finding). OFDM rates
  change only the rate code. HT MCS0–7 at 20 MHz are offered as well; whether the firmware accepts
  an HT fixed rate for a frame without a station record is not known.
- Silent drops: `nicTxEnqueueMsdu()` (nic/nic_tx.c:4129) frees MMPDUs and returns failure when
  fewer than four of the 144 command descriptors are free, and subcommands 90/91 ignore that
  return value, so user space counted such frames as sent. The batch op checks first, keeps 32
  descriptors free for firmware commands and reports how many frames it took. 90/91 are unchanged.
- **Why not A-MPDU**: aggregation and block-ack sessions belong to the firmware and hang off a
  station record on a BSS. Frames sent through a station record of the infrastructure BSS get the
  AP's WLAN index and key (the reason patch 0002 exists: Protected bit, CCMP, about 30 retries),
  and the header is built for the AP's BSSID, not `00:25:00:ff:94:73`. Injected MMPDUs travel the
  command path instead (`COMMAND_TYPE_MANAGEMENT_FRAME`, nic/nic_tx.c:4334), one MPDU each. A peer
  station record on an AWDL BSS would need firmware support that this source does not show.
- A-MSDU built in user space (several small MSDUs in one QoS frame) is possible today within the
  2048-byte frame cap, since the frame body is opaque to the driver. The cap was not raised: the
  command path's upper size was not established.

Expected gain: the batch saves CPU and wake-ups; it matters once the air stops being the limit.
The rate is the lever: 24 Mbit/s is four times the PHY rate, 54 Mbit/s nine times, at the price
of range, and frames sent without ACK are not retried. Real gain unknown until measured.

### Stage 3: measured rates and automatic adaptation (patch 0015)


Measured on the phone with driver patch 0011 (TX_BATCH) loaded: a Jolla phone sending a 5 MiB
random file to a MacBook over AWDL, unicast data. Single runs or a few, and the variance between
runs is large because the Mac's AWDL channel schedule shifts, so read these as a rough order.

| TX rate | 5 MiB transfer time |
|---|---|
| driver default (6 Mbit/s) | 23-25 s |
| OFDM 18 Mbit/s | 31 s (noisy) |
| OFDM 24 Mbit/s | 8-14 s |
| OFDM 36 Mbit/s | 14 s |
| OFDM 54 Mbit/s | 18 s |
| HT MCS2 | 11 s |
| HT MCS4 | 12 s |
| HT MCS7 | 6 s (about 870 KB/s, fastest) |

25 MiB at OFDM 24 Mbit/s took 67 s. So HT does work for injected frames on this firmware, and the
best rate is not simply the highest one: no fixed rate is a safe default.

Patch 0015 adds `rate_control` to `owly-awdl` and uses it on the MediaTek backend unless
`tx_rate` pins a rate. The driver reports no per-frame delivery status and data goes out with
no_ack, so the only signal is end-to-end TCP goodput: the node watches the TCP ACK numbers the
peer sends (per flow, with wraparound, ignoring duplicates, SYNs and ACK-less segments) and
counts how far they advance. Per peer, over 1.5 s windows that acknowledged at least 64 KiB:

- start at OFDM 24 Mbit/s; ladder OFDM 24, HT MCS4, HT MCS7 (OFDM 12, 24, 36 for a peer that
  announces no HT; an MCS the peer's mask lacks is dropped from the ladder);
- after 3 good windows at a rate, probe a higher rung. A rejected rung is followed by the next
  one up, then wraps, not by the same one again; each rung doubles its own wait after a
  rejection (cap 30 s). The first window after any switch is discarded (in-flight frames of the
  old rate). A probe is adopted if two probe windows in a row reach 1.1 times the current rate's
  EWMA, or one reaches 1.4 times; it is rejected at the first window that reaches neither;
- two windows under half of the rate's own EWMA step down one rate and keep that rate from being
  probed for 10 s; the bottom rate is never left; idle windows change nothing.

First device run of the earlier version (a one-step ladder OFDM 24, MCS3 to 7, adoption at 1.1x in
one window): 25 MiB took 40 s (about 650 KB/s) against 67 s at fixed OFDM 24, but it sat on a
plateau. It probed only MCS3 (26 Mbit/s, nearly OFDM 24's goodput: probe window 766 kB/s against
a 725 kB/s EWMA), reverted each time, and never tried anything above, though pinned MCS7 was the
fastest rate measured. Hence the coarse ladder, probing every rung in turn and the two-window
confirmation described above. The revised controller has been run only against simulated links
(MCS7 at 1.5 times OFDM 24 with MCS4 equal to it is reached; a collapsing MCS7 steps down and is
retried only a few times; alike rungs stay put), not on the phone.

Limits, none of them tested on hardware:

- It is a one-window hill climb on noisy goodput. A probe can be adopted or rejected by luck, and
  a Mac schedule shift mid-probe looks like a bad rate. Expect it to settle on a good rate rather
  than the best one, and to spend some windows on worse rates while exploring.
- Goodput below 64 KiB per 1.5 s (about 44 KB/s) is read as idle. A rate that fails so badly that
  TCP almost stops (retransmission back-off) is not seen as a collapse, so the controller will
  not step down from a dead rate; it only reacts to a collapse that still moves data.
- The ladder stops at MCS7, 20 MHz, long guard interval, one stream. Rates the per-peer HT
  announcement does not cover are not tried.
- Only unicast data follows it; action frames and multicast stay at the basic rate.
- The signal is TCP: a transfer in the other direction, or another protocol, gives it nothing to
  work with, and the rate then stays at its start value.
- Check on the device: the `rate <peer>: A -> B` lines in owlyd's log, how often it probes, and
  whether a 5 MiB and a 25 MiB transfer beat OFDM 24 Mbit/s fixed (`tx_rate = "24"`) over several
  runs. If it does not, pin a rate; removing the line or `tx_rate = "auto"` re-enables it.

## C. RX robustness and metadata

**Feasible, patch 0013.** Findings in the existing RX export (patch 0004):

- **Unlocked ring with two possible writers.** With RX-direct and NAPI active,
  `halRxInsertRecvRfbList()` (os/linux/hif/common/hal_pdma.c:2985) hands packets of type RX_DATA
  to the NAPI poll (os/linux/gl_kal.c:16848, `CFG_SUPPORT_RX_NAPI_THREADED=1`), while everything
  else, firmware ICS records included, is processed by `nicRxProcessRFBs()` in the driver thread.
  Both end in `wifi_ics_fwlog_write()` → `ics_ring_write()` (os/linux/gl_ics.c:452, 195), which
  has no lock. Concurrent writers can interleave or lose records; the reader resynchronises on
  the magic number, so it would show up as lost frames. Whether RX-direct is on at runtime on this
  phone, and whether this happened in the measured runs, is not known.
- **Allocation per frame**, `GFP_KERNEL`, also from the NAPI thread.
- **Counter records after every firmware ICS record**, competing with frames for the 128 KiB ring.
- **No metadata**: RSSI fixed at "unavailable", no channel, no timestamp.

The patch serialises ring writers, writes header and frame without allocating, throttles the
counter records to two per second, grows the ring to 512 KiB,
and adds an opt-in record `0xa004` with RX channel, band, RSSI, a host `CLOCK_BOOTTIME` timestamp
and the MAC RX timestamp from the RX descriptor when present. The MAC timestamp's unit and epoch
are not documented in the source; treat it as a relative, per-frame hardware counter until
compared with the host clock on the device.

Not addressed: the firmware's own ICS snapshot records still share the ring, and delivery latency
still depends on the reader being scheduled.

## D. Safety: driver-owned monitor lifecycle

**Feasible, patch 0012.** The driver records that it enabled the monitor and disables it on
lease expiry (opt-in), when no reader has `/dev/fw_log_ics` open or ICS is off for 15 s, when the
station is no longer associated on the monitored channel, and it drops the state on driver removal
or reset. A failing disable is retried five times. An explicit disable from user space
(subcommand 93 with 0, or SESSION enable 0) is sent to the firmware even when the driver tracks no
session, as before the patch, so a monitor the driver lost track of (an enable that failed on the
host side, a disable that was given up) can still be switched off. `STATUS` reports the state and
the reason of the last stop, which gives user space what it needs for a real `recover()`.

Limits: the lease is opt-in, so a stuck (not dead) daemon that keeps the ICS device open is only
caught when it uses the lease. Detection takes up to a second plus the grace period. If the
firmware ignores the disable command there is nothing more the host does short of a reset.
TX (subcommands 90, 91 and TX_BATCH) is not tied to the session or to the association: as with
90/91 today it needs only a valid BSS index. The check costs one main-thread round trip per second
while a session is active.

Behaviour change for existing user space (subcommand 93): a monitor enabled without any ICS
reader is switched off after 15 s, and an association or channel change switches it off.

## User-space interface added (vendor OUI 0x000CE7, subcommand 94)

Vendor data = `[u8 op][payload]`. Details are in the patch headers.

| op | Payload | Reply |
|---|---|---|
| 1 TX_BATCH | 1–16 × `[flags][rate][le16 len][frame]` | attr 1: u32 frames queued |
| 2 SESSION | `[enable][lease_s 0–60][rx_format 1–2][flags]`, flag bit 0 = allow visits | none |
| 3 STATUS | none | attr 2: 24 bytes (12 without patch 0014) |
| 4 OFFCHANNEL | `[channel][0][le16 dwell_ms]`, dwell 0 = return now | none |

RX stream records: `0xa001` unchanged; `0xa004` frame with metadata (format 2 only); `0xa005`
visit events. Subcommands 90, 91 and 93 keep their interfaces.

The RSSI byte of `0xa001` stays 0x80 (unavailable) on purpose. The current reader passes that
byte on as the signal, and owly-awdl ignores peers below -65 dBm (`rssi_threshold`, -70 dBm for
known peers) once it has a real value; until now it never had one. A filled byte would therefore
have cut discovery range for unchanged user space. The measured RSSI is in `0xa004` only, and
the code that starts parsing format 2 must choose what to do with the threshold.

Nothing uses these yet. The owly backend and the add-on need changes to benefit (batching, a rate
per frame, lease renewal, format 2 parsing, and a scheduler for visits).

## What was verified offline

- Patches 0001–0014 plus the build fix apply in order to the pristine tree with `patch -p1`, no
  fuzz or offset, and reproduce the built sources exactly.
- Two modules built with the preserved kit (Android clang r536225, `KBUILD_GENDWARFKSYMS_STABLE=1`,
  `CONFIG_MODULE_SCMVERSION=y`): 0011–0013 and 0011–0014. Each: expected vermagic, 390/390 entries
  in `__versions` and in `__version_ext_crcs`, zero mismatches, no import that the stock module
  lacks, no CRC transplant. Artifacts and SHA-256: `~/Work/airdrop-work/out/kernel-next-awdl/`.
- Host test of the batch validator, rate map and channel whitelist (the driver's own function
  text, built with ASan/UBSan): all checks pass, 300000 fuzz payloads.

Not verified: any runtime behaviour, including whether the module initialises Wi-Fi.

## Round 1 idle-station standalone MVP (0015)

Merged decision: `airdrop-kernel-awdl-adr.md`; observed runbook:
`airdrop-no-network-test-plan.md`. New op 5 holds the primary idle AIS with
100–5000 ms grants, mandatory 2–60 s lease, private cookies and a 100 ms main-thread
watchdog. Re-request waits until the AIS returns to IDLE. Legacy ops are unchanged
when standalone is off. Owly standalone is explicit; Fixed remains default;
44/149/6 are tried, with real stop/query recovery. No router disconnect or Wi-Fi
management configuration is performed. Scans/connects may preempt the MVP.

PC checks pass; only connected-state read-only E0 was collected. Firmware RX/TX,
incoming ACK, re-grant gaps and restoration remain unknown. No AP/ACK/aggregation/
slot-schedule/throughput work is included. #channels <=4 leaves concurrency
unproven, not ruled out.
