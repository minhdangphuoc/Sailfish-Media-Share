# Post-rebuild test checklist — the 0002 driver

**0026 activation/query PASS:** installed/loaded identity, original idle
services and router36 Wi-Fi3/3 verified (5–9ms). Two live queries agree:
global/HT/VHT/HE aggregation flags1; EHT absent. This verifies the baseline for
the prepared temporary aggregation control. No setting changed and no new radio
trial ran. The comparison's17 PC checks pass; separate approval is required for
its flag change, two reconnects and90s independent recovery.
[Plan and evidence](../../../docs/airdrop-rx-amsdu-control.md).

Earlier notices below are historical checkpoints.


**Latest Mac-recorded0024 test interrupted FAIL:** background scan
invalidated RF context; ping also had two duplicates.27 PC echoes/23 unique
phone replies, four missing before recognized ingress. Repeated UDP20 was
seen three times and two copies discarded; ICMP sequence4 reached ping three
times. Cleanup and independent Wi-Fi checks passed;0024 retained. Current
trace is complete; Mac capture file is pending. No new kernel proposed yet.
[Evidence](../../../docs/airdrop-segmented-rx-audit-20261114.md#0024-mac-recorded-comparison--interrupted-fail-capture-pending).


**Latest0024 activation PASS:** installed/loaded identities and original idle
services verified; router36 gateway3/3. Two empty-list INFO records observed;
no radio trial.0024 retained. Pending-timer WARN unchanged; packet loss/latency
still unresolved. A fresh short RX-only trace experiment requires approval.
[Evidence](../../../docs/airdrop-segmented-rx-audit-20261114.md#0024-activation--pass-empty-root-classification-observed).
Earlier status notices below are historical checkpoints.


**Current0024 PC candidate:** classify a stale empty-list root expiry as INFO;
retain pending-timer WARN and all scheduling/flags.1440 old/new state cases
match; existing RX/wake checks pass. Same ABI gap:15 missing entries, zero
recorded CRC mismatches or new imports.0023 remains installed/loaded; the retry
stopped on a baseline warning before monitoring.0024 installation/reboot and
later radio trial require separate approval; no automatic rollback.
Bundle: `scratchpad/out/awdl-empty-timer-0024-20261114`.
[Evidence](../../../docs/airdrop-segmented-rx-audit-20261114.md#0023-receive-only-retry--baseline-warning-repeated0024-pc-candidate).
Earlier status notices below are historical checkpoints.


**Latest0023 activation PASS:** installed/loaded identity and original idle
services verified; router36 Wi-Fi3/3.0023 stays installed; diagnostic radio trial
remains unrun and separately gated. Earlier status notices below are historical.
[Evidence](../../../docs/airdrop-segmented-rx-audit-20261114.md#0023-activation--pass-receive-trace-still-untested).


**Current owner direction,14 November:**0022 is installed and loaded;0023
is PC-built only. Receive-only monitoring failed UDP integrity (33/50), while
cleanup and normal Wi-Fi recovery passed. Owner requests forward fixes without
version rollback. Historical automatic-rollback recipes below are superseded:
no old-driver restore or automatic recovery reboot is armed. Backups are passive.
0023 adds bounded diagnostic records, not a loss fix. Its installation and one
activation reboot require explicit approval; no live module reload. Prepared
identity/services/Wi-Fi gates are in
`scratchpad/out/awdl-probe-trace-0023-20261114/deployment-plan.txt`.
A later receive-only trace experiment requires separate approval after boot
verification. No0023 phone action has run.
[Current evidence](../../../docs/airdrop-segmented-rx-audit-20261114.md#receive-only-control-on0022--fail-normal-wi-fi-recovered).

**D0 approved boot PASS:**0018 loaded, working0015 restored on disk, guard
disarmed, original services/configuration, router36 Wi-Fi3/3 (5–10ms). Op6 remains
inactive; current36/80MHz geometry valid. No diagnostic radio run authorized or
performed yet. [Current results](../../../docs/airdrop-rx-diagnostic-test-plan.md).

**Current PC-only0018 diagnostic candidate:** built after0017; at most32 metadata
samples and begin/end counters observe the receive-warning branch only while
op6 owns the role. Packet disposition/reorder and the warning remain intact.
Host tests, exact replay, expected vermagic, both390-entry CRC tables0 mismatches,
imports404/404 stock with zero new imports all pass. No phone access/staging.
Next gate is an approved guarded boot only, then a separately approved diagnostic
radio test; connected stability remains unproven.
[Diagnostic contract and guarded-boot runbook](../../../docs/airdrop-rx-diagnostic-test-plan.md).

## Candidate 0029 — raw A-MSDU receive under the RF monitor role (NOT INSTALLED)

Built and host-tested only. Needs the owner's go-ahead for install and reboot, with the
same staged procedure and rollback as 0028. Details, checksums and limits:
`docs/airdrop-fix-0029-20261117.md`.

What it does: while the op6 RF role is on, firmware hands the router's A-MSDUs for this
phone to the host untranslated. 0029 converts such an MPDU into the translated
sub-frames the driver receives with the role off, and the normal path reorders and
delivers them. `06 01 LEASE RX 00` starts the role with the handler on; byte 3 = `01`
starts it with the legacy handling, for an A/B run in one boot. No aggregation, channel
or service-config change. Do not run `airdropd` against a role started with `01`: its
op6 query rejects a non-zero status byte 7.

Host gates (all must pass; `<tree>` has 0001–0029 applied, `<base>` 0001–0028):

```
python3 -I addons/airdrop/kernel/tests/run-amsdu-tests.py        <tree>
python3 -I addons/airdrop/kernel/tests/run-amsdu-split-tests.py  <tree> --base <base>
python3 -I addons/airdrop/kernel/tests/run-census-tests.py       <tree>
python3 -I addons/airdrop/kernel/tests/run-rx-diag-tests.py      <tree> --probe
python3 -I addons/airdrop/kernel/tests/run-rf-tests.py           <tree>
```

Device run (not done): same router, channel 36 and traffic as E0/E1 (50 numbered UDP
requests, 200 ms apart, burst 4). Order within one boot: E0 (role off), E1-on
(`06011e0100`), E1-off (`06011e0101`), E0 again; E1-on at least three times. Log the
phone MAC and BSSID, and `ip -s link`, `nstat` and the driver RX counters around each run.

PASS
- E0, both runs: 50/50 replies; census as in 0028 E0; every `AWDL amsdu` counter 0.
- E1-on: 50/50 unique replies. In the `AWDL amsdu end` line: `seen` equals `ok`, all
  `sanity`, `gate`, `parse` and `norfb` values 0, `msdu` = 2 × `ok`,
  `dst[host] + dst[null]` = `msdu` with `null` equal to the retransmitted copies.
- E1-on: no "Bub Timeout" on an aggregate SN; no new drops in `RX_DROP_TOTAL`,
  `RX_CLASS_ERR_DROP`, `RX_CIPHER_MISMATCH_DROP` beyond duplicates; `nstat`
  `UdpInErrors`, `UdpInCsumErrors`, `IpInHdrErrors` deltas 0; no BUG/WARN, no deauth.
- E1-off: the loss is back (about 4/50), `off` equals `seen`, `ok` 0.
- Raw AWDL export still works: `0xa002`/`0xa007`/`0xa008` records present as in E1.

FAIL, and what the counters say
- `sanity[cipher]` > 0 with `prot=0` in the `AWDL amsdu v=1` lines: hardware clears the
  Protected bit after decryption. Stop; the acceptance rule needs another proof of
  decryption. Do not weaken it.
- `sanity[other]` > 0: the descriptor flags the aggregates (the `dw2=` value shows
  which bit). Stop and analyse.
- `parse` > 0: the `AWDL amsdu reject` lines show the 16 bytes behind the 802.11
  header; the layout assumption is wrong.
- `norfb` > 0: the RFB reserve is too strict for this traffic.
- `seg[own]` > 0: aggregates larger than one RX buffer arrive segmented and are still
  skipped. Not handled by 0029.

## Current candidate gate: 0017, not installed

Use [the 0017 guarded-boot runbook](../../../docs/airdrop-preserve-rf-test-plan.md)
for the current PC-verified candidate. Staging/reboot needs explicit approval;
it only verifies normal Wi-Fi and queries inactive op6. A monitor experiment
requires separate approval. The working FIFO0015 disk driver is the rollback
target; temporary0016 is the last verified loaded module. No live reload.
The entries below retain earlier candidate procedures and historical results.


## Current revision after E3

The current 0015 has bounded scan-gap recovery and a raw TX admission guard.
It is host-checked only. Current hashes and artifacts are in BUILD.md; use
`docs/airdrop-no-network-test-plan.md` for revised staging/guarded boot/E3.
The first-module results do not verify this revision. The historical build-time
snapshot below describes the original bundle.

## First Round 1 standalone MVP — historical snapshot

Artifacts and logs: `/home/minhdang/Work/airdrop-work/out/kernel-next-standalone-mvp/`.
Module `wlan_awdl_standalone_0015.stripped.ko`, SHA256
`8bb88edc532e4e8aa2118e86e7be55e091c71858abf2536cb75b823d5827fa7e`.
Apply 0001–0014, the packet-cookie build fix, then
`0015-gen4m-awdl-standalone-session.patch`. Pristine dry-run/apply with fuzz=0
reproduces the built sources exactly. New vendor 94 op 5 only: idle-station
channel hold/monitor/lease/query/stop. No AP, ACK, aggregation or slot scheduler.

The observed runbook is `docs/airdrop-no-network-test-plan.md`; it supersedes the
historical test instructions below for this candidate. No installation, radio
experiment, service restart or reboot was performed. Only connected-state E0 was
read from the phone. Firmware RX/TX, gaps and recovery remain device gates.

Never live-reload the module. The new lease releases monitor/channel after
userspace loss; only the observed tests can establish firmware obedience and
successful Wi-Fi restoration.

## Next candidate — patches 0011–0014 (UNTESTED ON DEVICE, owner approval needed per stage)

Nothing below has been run. Each stage needs the owner's explicit go-ahead, the owner at the
phone, USB recovery available, and the guarded boot with automatic rollback used for every
earlier candidate (never a live module swap, never a permanent install during these tests). Keep
the current working module and the paired user space as the rollback target. Stop at the first
failed stage; do not continue to a later one.
The guarded boot is the procedure in `docs/airdrop-codex-handoff.md` ("Completed device-test
procedure", steps 1 to 6) with `addons/airdrop/tools/boot-test-rollback.sh` and
`airdrop-boot-test-rollback.service`; refresh the rollback copy from the module that is installed
now before each stage. `docs/airdrop-addon-device-test-plan.md` section 6 has the gate list.

Artifacts: `~/Work/airdrop-work/out/kernel-next-awdl/`. Check the SHA-256 on the phone before
loading. Stages 0–3 use `wlan_awdl_next_0011-0013.stripped.ko`; stage 4 uses
`wlan_awdl_next_0011-0014.stripped.ko`.

One behaviour change affects the *existing* user space, to keep in mind in every stage: a monitor
enabled with subcommand 93 is switched off by the driver after 15 s if nobody has
`/dev/fw_log_ics` open (or ICS is off), and when the association or its channel changes.

The 0xa001 record is deliberately byte-for-byte unchanged (RSSI byte 0x80 = unavailable). The
current reader drops AWDL peers heard below -65 dBm as soon as it is given a real RSSI
(`rssi_threshold` in owly-awdl), so a filled byte would have shortened discovery range with
unchanged user space. The measured RSSI is only in the opt-in 0xa004 record; whoever adopts
format 2 has to decide about that threshold.

Record for every stage: module hash, `dmesg` lines containing `AWDL`, the Wi-Fi state before and
after (association, channel, gateway ping), and the result of the rollback. The automatic stops
are logged at warning level; the `enable=` lines are info level and may be filtered, so also read
STATUS (op 3: active flag, last stop reason, stop counter) where a tool for it exists.

### Stage 0 — regression with unchanged user space (module 0011–0013)
Goal: the new module behaves like the current one for the current binaries.
1. Guarded boot. PASS needs: `insmod` without symbol or CRC errors, Wi-Fi associates, gateway
   ping works. FAIL → let the rollback restore the working driver; report the `dmesg` error.
2. Run the usual discovery and one small transfer in each direction with the existing binaries.
   PASS = same result as with the current module.
3. Leave AirDrop running for five minutes. FAIL if `dmesg` shows
   `AWDL monitor auto-disabled reason=3` while the daemon is alive and reading: that would mean
   the reader check is wrong for this user space. The monitor is enabled (subcommand 93) by
   `mediashare-airdropd`, not by `owlyd`, so run this step through the app or the add-on.

### Stage 1 — the driver ends an abandoned session (patch 0012)
1. Start a session, confirm RX frames arrive, then `kill -9` the radio daemon.
   PASS = within about 20 s `dmesg` shows `AWDL monitor probe enable=0` followed by
   `AWDL monitor auto-disabled reason=3`, and normal Wi-Fi keeps working.
2. Start a session, then disconnect Wi-Fi from the settings. PASS = `reason=4` within a few
   seconds. Reconnect; Wi-Fi must behave normally.
3. With a tool that sends subcommand 94: SESSION `[1][5][1][0]` once, do not renew.
   PASS = `reason=2` about 5–6 s later. STATUS afterwards reports inactive and last stop 2.
4. After one of the automatic stops, send subcommand 93 with 0 (what the daemon's start-up
   recovery sends). The driver passes it to the firmware although it tracks no session.
   PASS = return code 0 and Wi-Fi unaffected.
FAIL in any step = the monitor stays on, or Wi-Fi does not recover → reboot to the working driver.

### Stage 2 — RX records (patch 0013)
1. With format 1 (default): a transfer in each direction; compare the exported/dropped counters
   (record 0xa002) with a run of the current module. PASS = no more drops than before.
2. With SESSION rx_format 2 and a reader that understands 0xa004: check that the channel equals
   the associated channel, the RSSI is plausible, the host timestamps increase, and note whether
   the MAC-timestamp flag is set and how that value advances against the host clock.

### Stage 3 — TX batch and rate (patch 0011), the cheapest possible speed gain
Needs a user-space build that sends op 1. Do this before any off-channel work.
1. Batch with rate 0 (default): same transfer as today. PASS = same result and speed as
   subcommand 91. The reply must equal the number of frames sent in each call.
2. Same file with DATA frames at rate 0x05 (24 Mbit/s), action frames left at 0. Record the
   transfer time, the receiver's SHA-256 and whether discovery stays stable. Then try 0x08
   (54 Mbit/s). Capture the phone's frames with a second monitor device if one is available: the
   on-air rate of the current build has never been measured.
3. Only if OFDM rates work: 0x14 (HT MCS4). The firmware may reject or ignore HT rates for a
   peer it has no station record for; a FAIL here is information, not a blocker.
A reply smaller than the batch means the driver ran out of TX resources; note how often.

### Stage 4 — off-channel visit (patch 0014, module 0011–0014): highest risk
**PC candidate0016 built2026-11-13; visits still BLOCKED pending controller/approved guarded boot.**
The installed0014 helper can mark idle after failed cancellations;0016 fixes
that host path and adds test tooling, but has not run on the phone. Do not run the
historical steps below on that basis; use the current
[review and gated plan](../../../docs/airdrop-connected-offchannel-test-plan.md).
No live module swap; a changed module needs an approved guarded boot.

Only after stages 0–3 pass and with the owner watching the phone. Expect that this may crash the
Wi-Fi firmware; the rollback boot is the recovery. Hotspot and Wi-Fi Direct off (a hotspot
without clients is not detected by the admission check). After every cancelled or
watchdog-ended visit, check that the gateway ping continues: a ping that stops while Wi-Fi still
shows connected means TX to the AP was not restored; toggle Wi-Fi and stop the stage.
1. Session with the flag: SESSION `[1][10][2][1]`, renewed every few seconds. One visit:
   OFFCHANNEL `[44][0][100, 0]` (100 ms) while pinging the gateway. Record from the RX stream the
   0xa005 events (1 = arrived, 2 = dwell over, 3 = cancelled) and their timestamps: request →
   arrival is the switch latency. PASS = the radio returns, the ping continues afterwards, no
   firmware reset in `dmesg`.
2. Record which frames arrive during the visit (0xa004 channel field = 44?) and whether an
   injected frame is seen on channel 44 by a Mac or a monitor device.
3. Kill the daemon during a visit. PASS = `AWDL off-channel watchdog return` or a normal return,
   then `reason=3` later, Wi-Fi still associated.
4. Only then: repeated visits (for example 130 ms every 500 ms) for one minute. Watch for
   disconnects, `-EBUSY`/`-EAGAIN` rates and gateway ping loss.
If visits are always refused with `-EBUSY`, read STATUS and report it: the admission check may be
too strict for this firmware build, which is a safe failure.

### What success would and would not show
A pass of stages 0–2 shows the module is safe to keep using. Stage 3 answers whether the transmit
rate was the bottleneck. Stage 4 answers whether this firmware can serve AWDL off the AP's
channel at all. None of them is a throughput promise; compare real transfers, same file, same
Mac, same router.

## Latest result — phone-to-Mac send PASS (2026-11-12)

Same Fixed149 kernel/userspace. Normal sender needs BLE wake-up/discovery: removing
--no-ble and using --to confirmed peer produced accepted/delivered, both exit statuses0.
Owner received/viewed returned PNG; source72419 bytes. Owner confirmed checksum correct; raw Mac output not captured.
Monitor20s; full baseline/Wi-Fi/Bluetooth and temporary-controls cleanup verified.
Evidence: scratchpad/out/fixed-sender-success-evidence. No new build or permanent
install. Earlier held stale-target/refused-listener attempts are resolved history.
Next: integration/reliability/coexistence gates, not another
identical guarded transfer. See current handoff for hashes/counters and limitations.


## Latest result — Finder and real AirDrop transfer PASS

Guarded Fixed149 --receive run: Mac Finder saw Jolla AirDrop Test and sent a72419-byte
PNG. Receiver logged /Ask/completion; saved size matches, all PNG CRCs and compressed
stream validate. Controller_rc0; baseline/Wi-Fi/gateway and rule cleanup verified.
Candidate not currently loaded/installed. Evidence: scratchpad/out/fixed-receiver-transfer-evidence.
No new build. Next work is controlled lifecycle/integration and broader reliability,
reverse-file/coexistence tests; not another identical tiny transfer or permanent
probe install. Current handoff has exact hashes/counters. Older checklists are history.


## Current gate — IPv6 passed; receiver/transfer next

Guarded Fixed149 userspace now discovers the Mac and passes explicit IPv6 pings
(16/384-byte phone payloads2/2 each). Mac also received real384-byte replies after
a temporary Mac/128→phone/128 awdl0 echo-request rule;49 requests hit that rule.
Default ConnMan firewall blocks new echo requests; no additional WLAN rebuild was
needed. Rule removed; baseline module, normal Wi-Fi and gateway ping recovered.
No pending timer. Evidence: scratchpad/out/fixed-ipv6-echo-evidence; current handoff
has exact hashes/counters. Next prepare bounded receiver advertisement/Finder and
small transfer test, with approval. Do not persist the diagnostic ICMP rule.


## Latest result — 2026-11-11

Simultaneous monitor RX + short unencrypted TX passed with the 0001–0009 candidate.
`run-monitor-probe-test.sh --tx`: one50-byte action + one48-byte DATA, each seen once
in phone TX records, full short payload match, Protected/Retry clear. Received74
complete1124-byte MIFs, all owly-validated, zero export drops. Normal Wi-Fi ping
failed during monitoring, passed before/after. Baseline restored and boot verified.
Independent over-the-air TX, longer DATA integrity, AWDL DATA RX and live Fixed149
owly discovery remain pending. Next test needs owner approval and must avoid two
simultaneous ICS readers. Stage controllers persistently or copy AFTER test boot;
phone `/tmp` is cleared by reboot. Older checklist sections below are historical.


Latest result: kernel patches 0001–0009 deliver full action frames with the
firmware monitor probe: 66 complete 1124-byte MIFs in a ten-second test without
requested scans. Owly validates synchronization and channel-sequence TLVs.
The phone was recovered to its working driver. Monitor coexistence is unproven:
one gateway ping failed during the probe and passed before/after.

Future userspace tests must use the Fixed149 binaries and backend patch 0004.
Live discovery, TX while monitoring, AWDL DATA RX and actual transfer remain
pending. The monitor probe is experimental and needs owner approval, independent
USB/recovery, automatic rollback, bounded enable/disable and recovery reboot.
Use the latest handoff; earlier capture recipes below are historical stages.


Current RX candidate: 0004, on top of 0001–0003. See the current handoff for
hashes, owner-approved guarded boot and rollback. Use `icsdump-host-rx`, which
recognizes HOST records (0xa001) and validated ingress/export counters (0xa002).
Test 2 must distinguish those complete host records from ID-12 firmware snapshots.
0004 is built/staged but not yet device-tested. A host copy is limited to 2048 bytes;
no unknown firmware capability is assumed.


Run on the device (owner-operated). These three tests verify the rebuilt driver (0001 + the
0002 raw/unencrypted changes) before owly is run. Each test says what to look at and what a
PASS vs FAIL looks like. Tools already on the phone: `vq` (inject), `icsdump` (capture/decode;
`-T` includes the phone's own transmit records). Command details: `README.md` (invoke),
`RX-sniffer.md` (capture + record format).

Preconditions
- The rebuilt `wlan_drv_gen4m_6858.ko` is loaded and `wlan0` is associated on channel 149.
- The Mac's Finder ▸ AirDrop window is open (so its AWDL is active) within radio range.
- Stock-module backup exists for recovery: `~/Work/airdrop-work/buildenv/stock.ko`.

---

## Test 1 — sending goes out UNENCRYPTED (the Blocker-1 fix)

Goal: an injected AWDL action frame leaves the radio in the clear, sent once.

How: inject one frame, and read back the phone's own transmit record (`icsdump -T`).

PASS
- The transmit record's Frame Control has **no Protected bit** (second wire byte without 0x40 —
  e.g. an action frame shows `d0 00`, not `d0 50`).
- Frame length is **unchanged** (no +16 from a CCMP header/MIC).
- Sent **once** — no retry storm (last time: ~30 transmissions, retry bit set).

FAIL (= fix didn't take)
- Protected bit set, length grew by 16, or many retries — i.e. same as before 0002. The frame
  is still going through the AP station record; the management-path change didn't apply.

Also check (was UNVERIFIED): repeat with a **data-type** frame (fc `08`/`88`). The 0002 path
routes data through the firmware management queue; confirm a data frame also shows no Protected
bit. If data frames fail here but action frames pass, note it — AWDL discovery uses action
frames, so Test 3 can still proceed, but data transport will need the fallback path.

---

## Test 2 — receiving gives WHOLE frames (RX gate)

Goal: with promiscuous mode on, captured frames are full length, not cut at 64 bytes.

Current implementation: patch 0003 admits the promiscuous filter bit, but changes
neither the firmware ICS snapshot format nor delivery of whole host RX frames to
userspace. A 64-byte ICS capture is a FAIL for the usable whole-frame receive
path; by itself it does not prove firmware ignored promiscuous mode. Whole frames
may require a separate host RX hook/export path. Do not infer hardware impossibility
from a snapshot-length check alone.

How: capture on channel 149 for ~30 s and inspect frame lengths (the decoder keeps each
record's true on-air length; a complete frame has its captured bytes equal to that length).

PASS
- AWDL and beacon frames arrive at their **true length** (well over 64 bytes — AWDL MIF/PSF are
  typically 100–400+ bytes), so the AWDL TLVs after byte 64 (sync, channel sequence, service
  params) are present.

FAIL (= no usable whole-frame path through this capture interface)
- Frames are still truncated to **64 bytes** (true length larger, captured bytes = 64). The
  snapshot limit is unchanged; firmware filter behavior is not established by that alone.
- This is the make-or-break uncertainty. If it FAILs, owly cannot see a peer's full AWDL
  parameters on this hardware, and Test 3 will not discover the Mac even if Test 1 passed. Stop
  here and reconsider (the register-write path was ruled out as too risky; see the debugger
  notes in `docs/airdrop-findings.md`).

Secondary check: are **foreign** AWDL frames now delivered continuously (not only during
scans)? Before 0002 they reached the host only mid-scan. PASS = a steady stream across the
30 s, not bursts aligned to scans.

---

## Test 3 — the Mac discovers the phone (only if Tests 1 and 2 both PASS)

Goal: owly, using the two working primitives, makes the phone appear as an AWDL peer.

How: with `backend = "mediatek"` in owly's `radio.toml`, run `owlyd` on the phone; keep the
Mac's AirDrop window open.

PASS
- The phone appears in the Mac's AirDrop window (or the Mac's AWDL peer state shows it). Full
  AirDrop transfer is a later step; **discovery** is the gate here.

FAIL
- Nothing appears. Likely causes, in order: owly's RX decoder returns nothing (records not
  parsed), timing/sync too far off for the Mac to accept the phone, or TX not actually landing
  on the Mac. Capture on 149 while owlyd runs and confirm the phone's own AWDL frames go out
  unencrypted (Test 1) and that owly is parsing the Mac's frames (Test 2).

The owly RX stream parser is implemented in patch 0002 of the backend add-on and
passes local tests. It rejects truncated snapshots, so Test 3 still requires a
whole-frame RX path. Rebuilt binaries have not been run live.

---

## Recovery
If the rebuilt module misbehaves or Wi-Fi doesn't come back: reload the stock module
(`~/Work/airdrop-work/buildenv/stock.ko`), or reboot — the phone boots with the stock driver
unless the rebuilt one was installed into `/lib/modules`.
