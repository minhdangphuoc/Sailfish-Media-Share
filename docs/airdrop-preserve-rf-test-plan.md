# 0017: preserve the associated station RF geometry

**Current PC-only0018 diagnostic candidate:** built after0017; at most32 metadata
samples and begin/end counters observe the receive-warning branch only while
op6 owns the role. Packet disposition/reorder and the warning remain intact.
Host tests, exact replay, expected vermagic, both390-entry CRC tables0 mismatches,
imports404/404 stock with zero new imports all pass. No phone access/staging.
Next gate is an approved guarded boot only, then a separately approved diagnostic
radio test; connected stability remains unproven.
[Diagnostic contract and guarded-boot runbook](airdrop-rx-diagnostic-test-plan.md).

**Receive-path source review completed (PC only):** the warning branch and v2
NDATA classification match the build-kit source byte-for-byte. Existing ICS
counters show415 data-callback frames,412 raw, with zero AWDL matches/exports;
this supports monitor traffic reaching the non-data queue but does not identify
the407 dropped frames. No routing change or warning waiver is justified yet.
Next candidate should add bounded op6-only metadata at the warning branch while
leaving delivery/reorder behavior intact.
[Source evidence and proposed diagnostic gate](airdrop-rx-warning-source-audit-20261113.md).

Status: approved B0 guarded boot completed 2026-11-13. Candidate0017 is loaded
in memory; working FIFO0015 is restored on disk and the rollback guard is disarmed.
Connected reliability is still unproven. No op6 monitor session has been enabled.

B0 evidence: `scratchpad/out/awdl-visit-stage-20261113T114254Z`,
`awdl-visit-boot-20261113T114304Z` and
`awdl-visit-verify-20261113T114753Z` (all under `scratchpad/out/`).
The first verification attempt used the preboot USB name and could not connect;
USB re-enumerated as `enx667d9c3a5e22`. Verification then completed before rollback.
Normal router36 Wi-Fi passed3/3; initial replies124–285ms, subsequent read-only
health check3/3 at4.6–12.6ms. Original services/configuration passed controller
checks. Initial op6 query had current-valid0; a later query had current-valid1,
with role inactive and no pending disable. Valid negotiated tuple: band2,
primary36, SCO1, width1 (80MHz), centre1=42, centre2=0, HWband0.
Thus a valid supported context was observed, but its continuous availability
is not established. No monitor command was sent. Boot diagnostics include HAL
wake/timer and association-time warnings/errors; these are retained in the log,
not presented as a clean radio-test result. An extra read-only query first used
a nonexistent `/usr/bin/vq` path (exit127); the correct installed
`/opt/awdl-mvp/vq` produced the valid reply above.

## Purpose and limits

Paired channel-36 captures showed delayed router replies after both legacy
monitor-only and channel-visit sessions: 20/25 retries and 14.406/21.328 ms to the
first observed phone Block Ack, versus about 0.073 ms beforehand. This implicates
the monitor/session transition, but does not prove its precise cause. See
[the capture analysis](airdrop-return-capture-analysis-20261113.md).

0017 adds a separate, default-off diagnostic operation. It copies the negotiated
station RF geometry instead of the legacy forced narrow-channel configuration.
It changes no aggregation, hardware ACK, BA or channel scheduling logic. Legacy
operations are unchanged while the new role is off; conflicting legacy monitor
start/stop requests are refused while this role owns the monitor.

The initial admission gate permits one associated 5 GHz/80 MHz AIS station only,
with validated primary/SCO/centre geometry, legal subchannels, keys ready, stable
AIS state, no pending join/roam/CSA/channel request, no DBDC or other connected BSS.
Unsupported configurations refuse rather than inventing settings. The router
remains on channel 36. Actual negotiated geometry must be read from the query;
router beacon geometry alone is insufficient.

## Interface and recovery contract

Vendor subcommand 94 **op 6**, payloads including the operation byte:

| Purpose | Hex payload | Meaning |
|---|---|---|
| Query | `0602000000` | Read-only snapshot, no monitor command |
| Start example (NOT authorized yet) | `0601030200` | Three-second lease, RX format 2 |
| Stop | `0600000000` | Disable using the current validated station geometry |

Following op 6, the four bytes are action, lease, RX format, reserved-zero.
Start leases are 1–60 seconds; formats 1/2 only. Stop/query require three zero
bytes. There is no off-channel permission or injection in this role.

Reply attribute 4 contains 40 bytes: version at 0 (1), ownership at 1, remaining
lease at 2, RX format at 3, BSS index at 4, current-geometry validity at 5,
disable-pending at 6, reserved at 7, saved monitor geometry at 8–23 and current
geometry at 24–39. Each geometry is the 16-byte CMD_MONITOR wire structure.
Its offsets 0–7 are enable, band, primary, SCO, width, centre1, centre2, HW band;
AID is 8–9, FCS-drop 10, remaining bytes reserved. Invalid current geometry is
zeroed and marked invalid. The boot controller checks ownership/pending are zero.

A one-second kernel watchdog handles expiry, reader loss, BSSID/geometry change
and failures. Failed enable/disable retains ownership and retries cleanup; an
unsupported or missing station context cannot safely be disabled with guessed
geometry. Recovery then requires a valid supported station context or actual
driver teardown. **A watchdog retry is not proof of normal Wi-Fi restoration.**
Queueing a firmware command is not proof of firmware acceptance. These are phone
gates, and unsupported context changes may require Wi-Fi recovery or rollback.

## PC verification

- Actual-source RF/session harness passes ASan/UBSan: geometry/admission matrix,
  payload validation, renewal, query, failure ownership, 300 disable failures,
  expiry, reader loss and changed/unsupported context.
- Existing off-channel and FIFO tests pass on the new tree; baseline 0016 still
  passes. Matching versus foreign adapter teardown is covered.
- Patch replay with fuzz 0 exactly reproduces the compiled vendor source.
- Vermagic: `6.12.38-4k SMP preempt mod_unload modversions aarch64`.
- Both 390-entry version tables: zero mismatches, zero missing stock entries.
- Imports: candidate 404, stock 404, zero new imports.
- Boot wrapper checks pass; radio trial phases are rejected and removed from its
  generated phone script. Firmware behavior and benefits remain unverified.

Bundle: `scratchpad/out/awdl-preserve-rf-0017-20261113/`.
Module SHA256 `7114034b9cec1ab18cc972719acc411345b85eb97ae1a0fa9f099b2162a67675`.
Build ID `b8daff2be6415ab8fbe5475190210d39792e5a90`.

## B0: separately approved guarded boot only — needs the phone

No Mac sniffer is needed. Finish transfers, close Media Share, leave the phone
connected to its normal router, unlock it and allow USB. Confirm the USB name
before using it. The current expected preboot loaded module is temporary 0016
(build ID 8788487b…); the on-disk rollback target is working FIFO 0015, SHA256
7ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c.
A mismatch stops preparation; do not bypass it.

Run on the PC from the repository, **only after explicit approval for staging,
one guarded reboot and its automatic recovery reboot if the guard expires**:

```sh
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-rf-boot.py --check
python3 addons/airdrop/tools/run-awdl-rf-boot.py --phase stage --approved --usb enx6a221463c26c
python3 addons/airdrop/tools/run-awdl-rf-boot.py --phase boot --approved --usb enx6a221463c26c
```

Stage records the connected baseline, verifies identities and copies files into
fresh `/opt/awdl-preserve-rf-0017`; it does not install the driver. Boot saves the
working disk driver, arms the existing 300-second rollback service, atomically
places the candidate and requests reboot. Never rmmod/insmod.

When it returns, promptly unlock and allow USB, then run:

```sh
python3 addons/airdrop/tools/run-awdl-rf-boot.py --phase verify --approved --usb enx6a221463c26c
```

Verification checks loaded identity and guard, restores the working FIFO driver
on disk by stopping the guard, restores prior guard files, checks original
services/configuration and three gateway replies, then queries op 6 without
starting it. Record the returned negotiated geometry. The candidate remains in
memory until a subsequent reboot; this is not a permanent installation.

Expected phone result: normal router connection and no user-visible AirDrop test.
PASS requires correct identity, restored disk hash, disarmed guard, original
services/configuration, gateway 3/3 and op 6 inactive with no pending disable.
Stop on firmware assert/reset, unexplained new diagnostics, failed identity or
Wi-Fi recovery. Preserve the evidence folder; do not repeat a failed phase.
If USB does not return before the deadline, allow the armed guard to restore the
working driver and perform its recovery reboot. Do not issue competing commands.
If verification has already restored/disarmed the guard but recovery fails,
stop and request approval for a reboot into that verified working disk driver.
The guard implementation and recovery procedure are in
[the kernel test plan](../addons/airdrop/kernel/TEST-PLAN.md).

| Gate | Evidence/result | PASS/FAIL |
|---|---|---|
| PC build, replay, host tests, compatibility | Bundled logs and verification.json | PASS |
| B0 staged baseline | Approved stage evidence, connected3/3 | PASS |
| B0 guarded boot, inactive RF query, geometry | Candidate identity verified; later valid80MHz tuple | PASS (boot only) |
| B0 working disk/services/Wi-Fi restored | Working disk hash/guard/services/config checked; Wi-Fi3/3 | PASS |
| R1 RF-preserving monitor-only capture | Needs separate approval, phone and Mac | Pending |

## R1 observed attempt — 2026-11-13, failed start gate

Owner approved staging and one run with Mac sniffer36/80MHz recording. Evidence:
`scratchpad/out/awdl-rf-monitor-stage-20261113T115542Z`,
`awdl-rf-monitor-run-20261113T115552Z`,
`awdl-rf-monitor-collect-20261113T115614Z` (same parent).
The collector became ready at boottime746.046471311s; AIS entered ONLINE_SCAN at
746.123790s. OID snapshot requests returned0x10003 (NOT_ACCEPTED), and RF queries
showed ownership0, saved geometry all zero, current-valid0. There was no new
AWDL RF snapshot/enable log. **A completed RF-preserving monitor session is not
established; the timing and status support scan admission refusal.** No channel
visit or injection occurred. The failed Start reply was hidden by the original
controller, so its exact vendor error is not recoverable. The visible ack0 is
consistent with cleanup Stop and must not be presented as successful enable.

Cleanup verified RF/legacy roles inactive, no pending disable, no reader,
unchanged configuration and both services active. Immediate gateway3/3 at
1.976/10.929/13.050ms; after services3/3 at10.301/10.746/22.542ms. New OID warnings
failed the unchanged diagnostic gate. One exact stock wake message was separately
recorded; no fresh firmware assert/reset was found in the trial log. Raw ICS
parsed45 unknown records and no decoded frame/channel-event records; this is
not an on-air result. Save the Mac capture, but do not classify it as the intended
RF-preserving monitor comparison.

Two controller problems were then corrected on the PC: failed command replies
are preserved/labeled, and cleanup keeps its original status separately from a
helper's global rc. The latter could falsely fail successful cleanup. Eleven
mocked-shell tests now exercise that real helper side effect and preserve signals.
No kernel or warning-policy change. Corrected controller uses fresh
`/opt/awdl-preserve-rf-0017-monitor-r2`; it has not been staged or run. Another
attempt requires explicit approval. The original frozen controller/evidence is
retained. No automatic retry was performed.

### Mac capture result for the initial attempt

[Offline capture review](airdrop-rf-r1-capture-analysis-20261113.md): complete
trial window on5180MHz, all4640 phone-frame FCS checks pass. Immediate/post-services
router replies1863–1868 each transmitted once with zero retries; first observed
phone Block Ack64–65us. Earlier baseline64–86us. The previous14.406ms/20-retry
transient did not recur in this aborted-start control. This verifies observed
recovery exchanges, **not op6 operation or an RF fix**. No new phone access.

## R1 corrected retry observed — 2026-11-13

Owner approved corrected staging and exactly one retry with Mac sniffer36/80MHz
recording. Evidence under `scratchpad/out/`:
`awdl-rf-monitor-stage-20261113T120237Z`,
`awdl-rf-monitor-run-20261113T120248Z`,
`awdl-rf-monitor-collect-20261113T120309Z`.
Start0601030200 and Stop0600000000 each explicitly logged and acknowledged0.
Two op6 queries showed ownership1, RXformat2, current-valid1, disable-pending0,
with matching saved/current band2/primary36/SCO1/width1/centre42/S2zero/HWband0.
Driver enable snapshot at boottime1162.341544s confirms the new path was exercised.
It does not independently prove firmware configuration or RF reception correctness.

The diagnostic gate FAILED on RX WARN `Mark NULL the Packet for non-interesting
type`. Stop used op6; post-Stop queries showed ownership0/pending0 and valid
current geometry. Reader closed, original services active, configuration
unchanged, router36 retained. Immediate gateway3/3 at10.290/10.380/10.255ms;
after services3/3 at12.769/11.869/10.575ms. No fresh firmware assert/reset/panic
was found in the collected trial log. Decoder parsed the raw stream without
errors (778 unknown records, no decoded frames/channel events); monitor RX is
not established from this stream. The [Mac capture review](airdrop-rf-r2-capture-analysis-20261113.md) now shows
all six recovery replies transmitted once, no retries, BAs64–65us—baseline-like
and improved versus the old14.406ms/20-retry control. This supports the RF
preservation direction but does not prove causality or stability. The407 unique
RX warnings remain unclassified; the gate stays FAILED. Do not waive the warnings or call this stable.
No repeat or further experiment has run or is authorized.

## R1 corrected retry procedure — historical commands, already executed once

The controller is prepared and PC-tested. It has only stage/run/collect phases,
no boot/install/channel-visit branch. One fresh stage permits one local run.
No services, Wi-Fi state or device files were changed while preparing it.

1. Finish transfers and close Media Share. Leave the phone connected to
   CatchMelfYouCan on channel36. Keep USB allowed. Do not open Wi-Fi Settings
   or Finder AirDrop during this capture test; no discovery/file transfer runs.
2. On the Mac, Option-click the Wi-Fi icon → Open Wireless Diagnostics. Ignore
   the wizard; choose **Window → Sniffer**, **channel36, width80MHz** to match the
   negotiated station. Record the exact selection. If80MHz is unavailable, stop
   and report the offered choices; a narrower capture can miss data frames.
   The Mac sniffer may disconnect its own Wi-Fi during recording; this is expected.
3. **Click Start on the Mac before confirming readiness here.** Keep recording
   through the phone test and cleanup. Explicitly approve R1 staging and one run
   and confirm the Mac is recording. No reboot or module installation is needed.
4. After approval, run these on the PC (confirm the current USB interface first):

   ```sh
   cd /home/minhdang/Work/jolla-media-share
   python3 addons/airdrop/tools/run-awdl-rf-monitor.py --check
   python3 addons/airdrop/tools/run-awdl-rf-monitor.py --phase stage --approved --usb enx667d9c3a5e22
   python3 addons/airdrop/tools/run-awdl-rf-monitor.py --phase run --approved --usb enx667d9c3a5e22
   ```

   Stage checks the loaded0017 identity, working0015 disk hash, original programs,
   services/configuration baseline, idle roles/readers and router3/3, then copies
   only the controller/collector to `/opt/awdl-preserve-rf-0017-monitor-r2`. Run checks
   staged hashes and launches one phone-local controller with a one-shot marker.
   Do not repeat a failed launch or delete its marker.
5. The phone-local test stops the two AirDrop services, checks the exact current
   tuple (band2/primary36/SCO1/width1/centre42/HWband0), and records a second3/3
   baseline before enabling the ICS collector (maximum5s). Invalid/busy geometry
   **refuses without retries**. It enables op6 once with a3s lease/format2, checks
   ownership/saved/current geometry, waits0.5s, checks reader/app/link/diagnostics,
   then stops using **op6 only**. No op2/op4, renewal, channel visit or injection.
   Cleanup queries inactive ownership before closing the reader and resuming
   services. It records3 gateway replies immediately after stop and3 after service
   restoration; configuration must be unchanged. Expected phone result: normal
   router connection, no UI interaction. The Mac just keeps recording packets.
6. Collect after local cleanup has completed (normally within15s; do not relaunch):

   ```sh
   python3 addons/airdrop/tools/run-awdl-rf-monitor.py --phase collect --approved --usb enx667d9c3a5e22
   ```

   If completion evidence is missing, retain all logs and investigate without
   repeating. Capture decoding rejects unexpected channel events. It is not an
   RF PASS by itself. Stop the Mac capture only after phone cleanup is confirmed,
   save the pcap and supply it for comparison. Record its path/hash and selection.
7. Compare the first three router replies after monitor stop with the three
   pre-monitor replies: AP sequence/retry count, first observed phone Block Ack,
   timing, uplink ACK and host gateway recovery. Check fresh op6 snapshot logs;
   compare against the earlier legacy20-retry/14.406ms control. Encryption limits
   payload attribution, and a sniffer can miss frames. One improved run establishes
   a result for this setup, not general stability or transfer reliability.

**Stop policy:** exact existing stock HAL wake message and exact reviewed CNM
wrap-aware timer lateness1–16ms are recorded separately. All other fresh WLAN
WARN/ERROR, asserts/panics/firmware reset, missing reader, role/geometry change,
app reopening and failed gateway checks fail the test. No broader warning waiver
is introduced. The diagnostic start time is the local trial, not all old boot logs.
Firmware asserts stop further experiments even if subsequent Wi-Fi recovers.

**Recovery:** cleanup always attempts op6 Stop after a start attempt, even a
refused/failed one, and polls inactive status for a bounded interval. Kernel
watchdog keeps ownership/retries if disable cannot safely complete. If ownership,
reader or configuration is uncertain, services stay stopped and the controller
prints RECOVERY_REQUIRED. Do not issue legacy monitor Stop. Preserve evidence;
request approval for a reboot into the verified working disk driver if needed.
No recovery reboot or Wi-Fi toggle is included in R1 approval. If cleanup is safe
but services fail to resume, the authorized restoration commands are:

```sh
# Phone root shell over the established USB SSH connection, only after inactive
# ownership, no reader and unchanged configuration have been confirmed:
systemctl start owlyd.service mediashare-airdropd.service
systemctl is-active owlyd.service mediashare-airdropd.service
iw dev wlan0 link
ping -I wlan0 -c 3 -W 2 -w 10 192.168.31.1
```

| R1 record | Result / evidence | PASS/FAIL |
|---|---|---|
| Mac recording before launch;36/80MHz | Needs Mac | Pending |
| Loaded0017/disk0015/services/baseline3/3 | Needs phone | Pending |
| Current/saved RF tuple; one enable/Stop; no visits | Corrected retry: active role observed twice, matching tuple, Stop acknowledged | PASS (host state) |
| Post-stop and post-services gateway3/3; inactive/no reader | Initial attempt clean recovery, both3/3 | PASS |
| New diagnostics and allowed stock messages | Corrected retry: receive warnings remain | FAIL |
| Matched Mac retries/Block Ack comparison | Corrected run: six recovery replies, zero retries, BAs64–65us; warning gate still fails | Timing observed; overall FAIL |

Manual send/receive remains deferred to the owner. Repeated visits and automatic
coexistence remain blocked until monitor recovery is understood.
