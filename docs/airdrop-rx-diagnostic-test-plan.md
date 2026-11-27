# 0018 bounded receive-drop diagnostic

**D2 no-Mac result:** one normal router echo replied4.184ms with op6 active and
valid matching36/80MHz geometry before/after. Five validated AWDL actions also
exported. Complete268-event epoch; receive warnings still fail the overall gate.
Cleanup: roles/readers inactive, original services/configuration, Wi-Fi3/3 twice,
no toggle/reboot. No repeat or permanent upgrade.
[Observed result and limits](airdrop-d2-active-health-20261113.md).

**D1 repeat Mac capture reviewed:** six recovery replies each transmitted once,
zero retries, observed BAs64–65us. A Null/ACK exchange during the inferred active
window offers a plausible ACK candidate for the single own-RA warning, but does
not prove its identity. Warning gate remains FAIL; no general stability claim.
Next proposed gate is active-session router data health, not another recovery-only
repeat or a queue/ACK change. No new experiment authorized.
[Capture proof and limits](airdrop-d1-repeat-capture-analysis-20261113.md).

**D1 approved repeat completed:**426 raw non-data control/management warning
events,32 samples/394 capped/0 write failures/unclassified. One aggregate
own-RA match prevents assuming all frames are unrelated to the station. Warning
gate FAIL; roles/readers inactive, services/configuration restored, gateway3/3
before/after services. Mac capture pending; no new repeat authorized.
[Repeat evidence and limits](airdrop-d1-rx-classification-20261113.md).

**Requested D1 repeat, not staged:** owner reported missing the Mac capture and
then sniffer recording. Fresh `--repeat-d1` mode is PC-checked (13 controller,
5 decoder tests); it changes only the folder to
`/opt/awdl-rx-diagnostic-0018-monitor-repeat1`, preserving the one-shot gate and
radio/stop rules. Automatic approval review rejected staging because the latest
reply did not explicitly approve a separate repeat. No phone command ran and no
repeat started. Await explicit repeat approval; do not delete the first marker.
For approved repeat stage/run/collect commands, append `--repeat-d1` to the0018
selection; no boot/install or kernel/policy change is included.

**D1 observed:** one approved active diagnostic produced a complete94-event
epoch:32 samples,62 capped,0 failed writes/unclassified. All94 warnings were
non-data control/management frames, no snapshot station-address relation;32
samples had STA_REC_INDEX_NOT_FOUND. Four validated AWDL actions were exported
while connected on36. Warning gate remains FAIL; cleanup/services and both
Wi-Fi checks3/3 passed. No repeat. Mac capture pending.
[Classification evidence and limits](airdrop-d1-rx-classification-20261113.md).

2026-11-13. **D0 guarded boot verified; diagnostic radio test not run.**

Owner-approved staging/boot evidence: `scratchpad/out/awdl-visit-stage-20261113T125026Z`,
`awdl-visit-boot-20261113T125041Z`; verification
`awdl-visit-verify-20261113T125233Z` (all under `scratchpad/out/`). Loaded0018
identity verified, working FIFO0015 restored on disk, guard disarmed, original
services active/configuration unchanged. Gateway3/3 at5.243/10.032/9.709ms;
op6 owned0/pending0/current-valid1, primary36/SCO1/80MHz/centre42/HWband0.
USB re-enumerated as `enx3a3fafa6fbc0`. No monitor command or diagnostic radio
session ran during D0. Candidate0018 remains temporarily loaded in memory.
[Source investigation](airdrop-rx-warning-source-audit-20261113.md) explains the
missing evidence. [The0017 capture](airdrop-rf-r2-capture-analysis-20261113.md)
showed baseline-like post-Stop replies but407 receive warnings; stability remains
unverified. The0018 candidate is now last verified loaded; working FIFO0015
remains on disk. New radio experiments require a fresh preflight and approval.

## What changed

Patch `addons/airdrop/kernel/0018-gen4m-awdl-rx-drop-diagnostic.patch` applies after
0017 in an isolated source tree. One observer is called at the existing
non-data/non-BAR warning branch. Deleting that call reproduces the0017 queue
source byte-for-byte. Existing warning, counters, disposition and BAR/reorder
behavior remain. No firmware command or vendor operation was added. Ops90/91/93,
94ops1–5 and the op6 wire format/status stay unchanged.

Only a newly admitted op6 role begins an observation epoch. Renewals cannot reset
its budget. Stop success or actual driver teardown ends it; a pending failed
Stop retains observation with role ownership. The observer records at most32
metadata samples plus begin/end summaries. All warning events are counted, even
past the sample cap. Inactive/foreign-adapter calls emit nothing. No frame payload
or raw MAC address is exported; address comparisons are flags against the station
MAC and BSSID snapshotted in the driver's main thread.

An independent spinlock serializes observer state and writes, ordered before the
existing ICS writer lock. No sleeping allocation or extra firmware work occurs
in the observer. Every header/descriptor read is checked against the advertised
RFB extent and driver's packet-size maximum. Missing/invalid headers are counted
as unclassified. Raw FC/type, DW2 flags, packet dimensions and other metadata are
observations, not proof of packet delivery or firmware ACK.

Transport-failed sample attempts consume the budget and appear in the end
summary. A missing begin/end or any missing/failed samples fails the strict
analysis gate; it is never treated as a zero-event result. No gate is waived.

## PC evidence

Bundle: `scratchpad/out/awdl-rx-diagnostic-0018-20261113/`.
Built tree `/tmp/gen4m-awdl-rx-diagnostic`, baseline0017
`/tmp/gen4m-awdl-preserve-rf`, same BUILD.md kit/settings.

- Module `wlan_awdl_rx_diagnostic_0018.stripped.ko`, SHA256
  `1c8a5e830043fff5894b698790700c3b6b2a5a015d99f41e87fc5d088ef53225`.
- Build ID `bae9b11cac07f6097b3c090155b50cfa43e5a76e`.
- Vermagic `6.12.38-4k SMP preempt mod_unload modversions aarch64`.
- Both390-entry version tables:0 mismatches,0 absent stock symbols.
  Imports404 versus stock404, zero new imports.
- Fuzz0 replay matches all four compiled sources. No touched-file compiler
  warnings in the final rebuild; inherited dependency modpost warnings remain.
- Actual observer ASan/UBSan harness passes extent/header-position matrix,
  short control frames, cap/accounting, adapter/role isolation, no reset on
  duplicate Begin, write failures, unchanged RFB and concurrent Stop.
- Actual RF, off-channel, FIFO/fuzz tests pass; revised RF harness also passes on
  baseline0017. Five new decoder/session-accounting tests and five existing
  decoder tests pass. ASan leak checking is disabled under host tracing.
- Boot-only wrapper checks hashes, shell syntax, exact prior/new identities,
  working disk fallback and restore-before-query order. Unapproved/default/radio
  phases refuse. No device phase was invoked in preparation.

These are simulated host checks and binary compatibility checks. They do not
verify NAPI/firmware timing, runtime lock behavior, actual dropped-frame classes,
AWDL RX, connected transfers or stability on the phone.

## D0 guarded boot only — needs explicit approval and the phone

Approval must cover staging, one guarded reboot and the automatic recovery reboot
if the300-second guard expires. This phase does not start the monitor or collect
diagnostic frames; that requires separate experiment approval. No Mac needed.

Finish transfers, close Media Share, leave the phone connected to router36,
unlock and allow USB. Controller preflight requires loaded0017 build IDb8daff2b…,
working0015 disk SHA2567ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c,
original programs/services, idle roles and normal Wi-Fi. Mismatches refuse.
Use the current USB interface; the last observed name was `enx667d9c3a5e22` and
may change on reboot. Transport is strictly bound to USB SSH root@192.168.2.16,
with existing known-host checking; it does not fall back to router Wi-Fi.

After approval, on the PC:

```sh
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-rx-diag-boot.py --check
python3 addons/airdrop/tools/run-awdl-rx-diag-boot.py --phase stage --approved --usb enx667d9c3a5e22
python3 addons/airdrop/tools/run-awdl-rx-diag-boot.py --phase boot --approved --usb enx667d9c3a5e22
```

Stage creates fresh `/opt/awdl-rx-diagnostic-0018`, verifies hashes and records
baseline; no module installation yet. Boot takes a fresh backup of the working
FIFO disk driver, arms the same rollback service, atomically installs0018 and
requests one reboot. Never live rmmod/insmod.

When the phone returns, promptly unlock and allow USB. On the PC, identify the
USB interface if it re-enumerated, then verify before the guard expires:

```sh
ip -brief address
# Replace the interface argument if its name changed:
python3 addons/airdrop/tools/run-awdl-rx-diag-boot.py --phase verify --approved --usb enx667d9c3a5e22
```

Verification requires loaded0018 and active guard, then restores the working0015
driver on disk/disarms the guard, restores earlier guard files, checks original
services/configuration and gateway3/3, and queries inactive op6. No monitor command
is sent. The candidate stays loaded until the next reboot, but is not retained
on disk as a permanent installation. Save the returned geometry validity/tuple;
a busy query is not proof of a supported monitor configuration.

Expected phone result: normal router Wi-Fi and services; no AirDrop test UI.
PASS requires loaded identity, working disk hash, guard disarmed, original
services/configuration,3/3 gateway and role ownership0/pending-disable0.
Stop on firmware assert/reset/panic, wrong identity or failed Wi-Fi recovery.
Do not repeat a failed phase or bypass a guard. If USB does not return in time,
allow the armed service to restore the working driver and perform its recovery
reboot. Do not issue competing commands. If the guard was already disarmed after
verified restoration but recovery fails, preserve logs and seek approval for a
reboot into that working disk driver. Details:
[kernel guarded-boot plan](../addons/airdrop/kernel/TEST-PLAN.md).

| Gate | Evidence | PASS/FAIL |
|---|---|---|
| PC source tests, build, replay, CRC/import checks | Bundled logs/verification.json | PASS |
| D0 preboot baseline/staging | Approved stage evidence and baseline3/3 | PASS |
| D0 loaded0018, disk0015, guard/services/Wi-Fi | Verify evidence, gateway3/3 | PASS |
| D0 read-only op6 inactive query | Owned0/pending0/current geometry valid | PASS |
| D1 one bounded monitor diagnostic | One approved run; complete metadata, receive warnings remain | Evidence PASS; warning gate FAIL |

## D1 observation experiment — not included in D0 approval

D0 passed. The0018 selection in the existing one-shot RF controller is now
PC-checked:12 controller tests plus5 diagnostic decoder/accounting tests pass.
It uses fresh `/opt/awdl-rx-diagnostic-0018-monitor`, requires the loaded0018 note,
and retains the exact Start/Stop payloads, finite lease and reviewed stop policy.
No device staging or radio run occurred during controller preparation.

Before approving D1, finish transfers, close Media Share, keep the phone connected
to CatchMelfYouCan on36 and allow USB. On the Mac, Option-click Wi-Fi → Open
Wireless Diagnostics → Window → Sniffer: channel36, width80MHz. **Click Start
before confirming readiness** and keep recording until cleanup is confirmed.
If80MHz is unavailable, report the choices rather than guessing. Sniffing may
disconnect the Mac's own Wi-Fi; the phone must stay connected.

After explicit approval for staging and exactly one D1 radio run, on the PC:

```sh
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-rf-monitor.py --rx-diagnostic-0018 --check
python3 addons/airdrop/tools/run-awdl-rf-monitor.py --rx-diagnostic-0018 --phase stage --approved --usb enx3a3fafa6fbc0
python3 addons/airdrop/tools/run-awdl-rf-monitor.py --rx-diagnostic-0018 --phase run --approved --usb enx3a3fafa6fbc0
# After the phone-local cleanup completes (normally within15 seconds):
python3 addons/airdrop/tools/run-awdl-rf-monitor.py --rx-diagnostic-0018 --phase collect --approved --usb enx3a3fafa6fbc0
```

Stage checks identity, original programs/services, working disk hash, idle roles,
reader absence and router3/3; then copies controller/collector only. No install
or reboot. Run repeats the baseline and creates a one-shot marker, stops the two
AirDrop services, validates current36/80MHz geometry, records another gateway3/3,
starts a maximum5s collector and sends op6 Start once with3s lease/format2. It
checks active/saved/current geometry, waits0.5s, then applies the same diagnostic
gate and cleans up using op6 Stop. No visits, injection, renewal or retry loop.

All receive warnings still fail the experiment. Only the exact previously
reviewed stock HAL wake message and exact CNM timer lateness1–16ms are recorded
separately; no new waiver. New errors/assert/reset, app reopening, reader loss,
changed geometry or failed gateway checks stop it. The purpose is to classify
the warning while honoring that stop policy, not to obtain a warning-free PASS
by changing the rules. A refused Start produces no valid diagnostic epoch and
must not be treated as a zero-warning result or automatically retried.

Cleanup sends Stop even after a failed start, verifies inactive ownership and
no pending disable, closes/verifies no reader, checks unchanged configuration,
records gateway3/3 before and after original services resume, and saves logs.
Unsafe ownership/reader/configuration leaves services stopped and reports
RECOVERY_REQUIRED. Do not issue legacy monitor Stop. Preserve evidence and seek
approval for recovery reboot if needed; no reboot/toggle is included in D1.
If cleanup ownership/configuration is safe but service startup fails, restoration
uses the same approved commands from the phone root shell over USB:

```sh
systemctl start owlyd.service mediashare-airdropd.service
systemctl is-active owlyd.service mediashare-airdropd.service
iw dev wlan0 link
ping -I wlan0 -c 3 -W 2 -w 10 192.168.31.1
```

Only after cleanup confirmation stop/save the Mac capture. Collect preserves the
raw capture and all diagnostics even on failure; strict decoding requires a
complete begin/end epoch, all written samples and no ordinal gaps. Review
header/descriptor consistency, address-relation flags, type histogram and capped/
failed/unclassified counts before proposing a routing fix or policy change.
Match the Mac post-Stop router exchanges against earlier captures independently.
Metadata classification is not proof of active-session data delivery or firmware
ACK. No send/receive test is requested; manual transfers remain deferred.

| D1 record | Result/evidence | PASS/FAIL |
|---|---|---|
| Mac recording36/80MHz before run | Needs Mac | Pending |
| Loaded0018, working0015 disk and baseline3/3 | Needs phone | Pending |
| Exactly one Start/Stop, same current/saved RF tuple | Explicit command logs and active/inactive queries | PASS |
| Complete bounded epoch, samples, counters; no transport loss |94 total,32 samples,62 capped,0 failed | PASS |
| Receive-warning classification; no new assert/reset | Non-data control/management;94 warnings, no fresh assert/reset | Classified; warning gate FAIL |
| Roles/readers inactive, original services/configuration, gateway3/3 twice | Cleanup evidence | PASS |
| Independent Mac reply/retry/BA comparison | Repeat: six recovery replies, zero retries, BAs64–65us; own-RA ACK candidate inferred | Recovery timing observed; overall warning gate FAIL |

## D2: one active-session router-health check — no Mac

Owner requested a no-Mac test and authorized proceeding with “ok go”. PC checks:
16 controller tests plus5 decoder tests pass. Same loaded0018, same3s op6 lease,
same warning policy. No install, reboot, visit, raw-frame injection or renewal.
This checks the required home router36 configuration; it does not automatically
adapt to another Wi-Fi network or an unsupported RF width.

Fresh stage `/opt/awdl-rx-diagnostic-0018-monitor-active-health1` preserves all D1
evidence. Baseline still requires Media Share closed, phone connected to
CatchMelfYouCan on36/80MHz, original services idle, working0015 disk hash and
loaded0018 identity. Mac/sniffer/Apple devices are not required.

The phone-local script performs the same baselines and reader preparation, then
starts op6 once, validates active/saved/current RF state, sends **one ordinary
IP echo** to192.168.31.1 bound to wlan0 (`-c1 -W1 -w1`), and verifies active state
and geometry again. One-second timeout is below the unchanged3s lease; no retries.
The ping output is saved separately as `visit/active-gateway.txt`. A reply must
be1/1 without duplicates, and the role must still be active after it. Driver
queue/state observations alone cannot prove exact on-air monitor timing.

Fresh receive warnings still fail the original diagnostic gate; they are neither
suppressed nor broadly allowed. This may produce a useful active-ping result
while the overall test remains FAIL. Missing/unclassified diagnostic data or
transport loss is not a clean result. All other error/assert/reset/link/reader/
geometry/app gates and bounded cleanup remain unchanged. The one-shot marker
prevents another launch; preserve failed evidence rather than deleting markers.

Commands from the PC, with the current USB interface (last observed
`enx3a3fafa6fbc0`), under the owner's authorization for this one experiment:

```sh
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-rf-monitor.py --rx-diagnostic-0018 --active-health --check
python3 addons/airdrop/tools/run-awdl-rf-monitor.py --rx-diagnostic-0018 --active-health --phase stage --approved --usb enx3a3fafa6fbc0
python3 addons/airdrop/tools/run-awdl-rf-monitor.py --rx-diagnostic-0018 --active-health --phase run --approved --usb enx3a3fafa6fbc0
# After local cleanup (normally within15 seconds):
python3 addons/airdrop/tools/run-awdl-rf-monitor.py --rx-diagnostic-0018 --active-health --phase collect --approved --usb enx3a3fafa6fbc0
```

Expected phone behavior: remains connected, services briefly stopped then
restored; no UI interaction or transfer. Cleanup checks inactive roles, no pending
disable, no reader, unchanged configuration, then gateway3/3 before and after
services resume. Unsafe ownership/configuration/reader state leaves services
stopped; stop further work and request separately approved recovery if needed.
No reboot/toggle is included. The D1 recovery commands above apply only after
inactive ownership and safe configuration are confirmed.

| D2 record | Evidence | PASS/FAIL |
|---|---|---|
| PC checks / single ping / failure cleanup |16 controller +5 decoder tests | PASS |
| Baselines / loaded0018 / working disk0015 | Approved D2 stage/run evidence | PASS |
| Active state before and after1/1 normal echo |1/1,4.184ms, active geometry checks | PASS (host observed) |
| Complete classification epoch; warning policy |268 events,32 samples,0 failures/unclassified; RX warnings persist | Evidence PASS; policy gate FAIL |
| Roles/readers/services/config and gateway3/3 twice | D2 cleanup logs; no toggle/reboot | PASS |

## Versioned observation records

All multibyte integers are little-endian. The existing16-byte ICS header precedes
each body. These are distinct from AWDL RX records0xa001/0xa004.

**0xa006,64-byte sample:** version1 at0; reserved0 at1; validity bits at2;
FC bucket at3 (FC>>2&63, or255 when unavailable); epoch32 at4; boottime64 at8;
ordinal32 at16; descriptor DW2 at20; FC16 at24; sequence16 at26; packet length16
at28; received extent16 at30; WLAN index32, STA index33, group-valid34, TID35
(255 if unavailable), translated36, data flag37, reorder flag38, address-relation
flags39, channel40, band41;42–63 zero. Validity bits:0 raw FC,1 DW2,2 sequence,
3 TID,4 RA,5 TA,6 address3. Relation bits:0 RA=own MAC,1 TA=own MAC,2 address3=BSSID.
Address3 comparison is not a general BSSID test for all ToDS/FromDS layouts.

**0xa007,336-byte summary:** version1 at0, phase0 begin/1 end at1,2–3 zero;
epoch32 at4, boottime64 at8; six32-bit counters at16: total, attempts, written,
failed, capped, unclassified.64 FC-type buckets at40, each32 bits. Seven32-bit
flag counts at296: raw, translated, NDATA, NAMP, own RA, own TA, BSSID in address3.
324–335 zero. A valid end has attempts<=32, written+failed=attempts,
attempts+capped=total, raw+translated=total. Begin counters must all be zero.
Unsupported/invalid header interpretation contributes to unclassified; that label
does not prove an on-air malformed packet.

Offline strict decode, once an approved D1 capture exists:

```sh
python3 addons/airdrop/tools/decode-awdl-visit.py --rx-diagnostic PATH_TO_RAW_CAPTURE
```

It requires exactly one epoch with begin/end, monotonic host times, no sample
ordinal gaps and no failed/missing sample writes. Missing summaries fail even
when there are no decoded samples. The original decoder mode remains compatible.
