# F1: full add-on connected discovery with RF-preserving monitor

**F1 observed result:** one actual session ran about26.5seconds on associated
router36. Fresh bidirectional Mac discovery verified: three TLS/Discover HTTP200
exchanges and outbound listing as MacBook Pro von Minh.60s stability gate FAILED
on20ms CNM timer lateness (approved maximum16ms); AWDL peer removal/re-addition
also occurred twice (~0.10s/3.68s gaps). Owner missed the Mac observation; visual visibility/continuity is unknown, not a negative result. Cleanup restored
roles/readers/programs/config/services, Wi-Fi3/3 at10–11ms. No repeat authorized.
Evidence: `scratchpad/out/awdl-addon-rf-collect-20261113T134600Z/`.

An initial pre-session attempt failed because archive transport set paired
binaries0600. It never reached ADDON_SESSION_START. Original services/Wi-Fi were
restored before correction. Archive packaging now uses0755 for the two program
names; checks verify executable modes before service changes.4 controller and
16 archive/controller regression tests passed. Fresh executable-fixed stage
`/opt/awdl-addon-station-rf-execfix` preserves the failed setup folder. This
continued the approved F1 session; there was only one actual discovery session.
Earlier setup evidence: `awdl-addon-rf-collect-20261113T134344Z` with
`completed-controller.stdout`; corrected stage/run evidence
`awdl-addon-rf-stage-20261113T134505Z`, `awdl-addon-rf-run-20261113T134512Z`.
All evidence folders are under `scratchpad/out/`.

2026-11-13. Prioritized at the owner's request. Mac is available. **F1 executed; discovery verified, stability gate failed.**

The earlier D2 tested one router echo and AWDL reception in a short direct-driver
session. It did not exercise the add-on's discovery lifecycle. This test uses
org.mediashare.AirDrop1 Start/Probe/Stop, the owly radio lease, receiver/mDNS and
BLE discovery with the phone still associated to router36.

## Candidate and scope

New add-on source changes are in `addons/airdrop/airdropd/src/main.rs` and patch
`addons/airdrop/airdropd/0001-station-rf-monitor.patch`. The kernel and owlyd
backend are unchanged. Pair the existing auto/cleanup owlyd017b75af… with the
new add-on121d96cb…; both are static AArch64 binaries. Bundle:
`scratchpad/out/awdl-addon-station-rf-20261113/`.

An explicit runtime service environment setting
`MEDIASHARE_AWDL_STATION_RF=1` routes add-on monitor Probe/Start/Stop/recovery
through vendor94 op6. Default behavior remains legacy; no automatic fallback
when the opt-in operation is unavailable or refused. The test radio.toml chooses
Fixed on the connected station channel. The opt-in validates the tested RF
profile36/80MHz/SCO1/centre42/HWband0, not general router compatibility.

The add-on starts only after owly has opened its ICS reader. It requests a
finite15-second lease and legacy RX format1 for the existing owly parser, then
checks active/saved/current state. Every5-second link poll validates and refreshes
an already-active matching role; a lost/pending/changed role fails instead of
being silently restarted. Stop and renewal share a mutex and a running latch:
a late renewal cannot re-enable the role after Stop. The link watcher starts
after monitor startup. Failed enable confirmation attempts op6 cleanup; if
cleanup transport fails, errors remain visible and the kernel retains its
watchdog obligation. These paths are PC-tested, not device-verified yet.

Startup recovery uses op6 Stop when this setting is enabled. There is no legacy
Stop after an RF-role request. Existing kernel safety gates remain: a scan or
other unstable station context may refuse a snapshot/start/renewal and end the
session. F1 must record that as a failed continuity test; it must not loosen
kernel admission or repeatedly restart discovery to hide it.

No normal queue/BAR/reorder/aggregation/ACK work. No UI/root src/share-plugin
change. No permanent install, kernel change, reboot, channel visit or file
transfer in this experiment. Manual send/receive remains deferred to the owner.

## Verified on PC

-14 add-on unit tests pass, including exact op6 payload/status validation and
  refusal to restart a stopped/lost role on late renewal.
-3 controller tests cover implicit/unapproved action refusal, exact diagnostic
  message filtering, and actual cleanup with safe/unsafe ownership mocks.
-Phone release build succeeded offline. Both binaries have no ELF interpreter or
  dynamic NEEDED dependency. Exact binary hashes in verification.json.
-The generated phone script passes shell syntax and hash checks. The existing
  kernel0018 compatibility checks remain valid; no new kernel was built.

Unverified: full session on the device, renewal across scans, end-to-end discovery,
Mac visibility, sustained router connectivity, firmware behavior and cleanup of
this exact new add-on. One60-second pass would establish only this bounded gate,
not general stability or transfer readiness.

## Explicit policy decision required

F1 needs separate approval for temporary staging and one bounded radio session.
It also changes the agreed stop policy for **one exact previously classified
message**: `qmHandleRxPackets:(RX WARN) Mark NULL the Packet for non-interesting type`
is recorded rather than causing immediate abort. Its frequency/count remains
in dmesg and `recorded-monitor-rx.txt`; it is not suppressed in the driver.

Prior0018 metadata classified these events as raw non-data control/management
traffic, but one own-receiver event was not individually sampled. Its likely
ACK identity remains inferred. The full add-on owns the single ICS reader, so
this controller cannot independently read a complete diagnostic epoch alongside
it. F1 does not claim per-event reclassification of every new warning. This is
a bounded diagnostic policy exception requiring owner approval, not a stability
waiver. Only exact stock HAL wake and exact CNM timer lateness1–16ms are the
other recorded diagnostics, as already reviewed. All other fresh WLAN WARN/ERROR,
assert/reset/panic, app reopening, role/geometry loss or failed3/3 gateway checks
stop the experiment. No new scan/segmented-capture exception is included.

## Owner preparation — needs phone and Mac

Finish any transfer. Close Media Share on the Jolla, keep it connected to
CatchMelfYouCan on36, and leave USB allowed. On the Mac, stop the sniffer,
open Finder → AirDrop, enable Everyone and keep that window visible. Do not send
a file. Start watching before confirming approval. Expected name: JollaPhone2026;
record whether it appears and stays visible or disappears, plus approximate time.

## One approved F1 run

The controller requires last verified loaded0018, working0015 disk hash, original
program hashes, idle roles/services and router baseline3/3. It preserves original
config and rejects existing test drop-ins. A mismatch refuses; do not bypass it.
USB last observed `enx3a3fafa6fbc0`, bound SSH root@192.168.2.16; verify interface
if needed. Commands from the PC repository, only after explicit F1/policy approval:

```sh
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-addon-rf-test.py --check
python3 addons/airdrop/tools/run-awdl-addon-rf-test.py --phase stage --approved --usb enx3a3fafa6fbc0
python3 addons/airdrop/tools/run-awdl-addon-rf-test.py --phase run --approved --usb enx3a3fafa6fbc0
```

Stage creates fresh `/opt/awdl-addon-station-rf` and uploads the paired programs,
configuration and one-shot controller; no services are changed yet. Run uses a
one-shot marker and phone-local cleanup independent of the PC connection. It
stops the original services, adds runtime-only program/environment overrides,
selects Fixed configuration, starts the pair, checks add-on Probe available,
and requests normal Start with receive enabled and name JollaPhone2026.

Watch the Mac immediately when the session starts. For **up to60seconds**, the
controller checks router association/channel, op6 active state/format/profile,
add-on running state and diagnostics every loop; gateway3/3 roughly every fifth
loop. Any failed check ends observation. No repeated startup, refresh after
lost role, or extra trial is authorized. Expect normal phone router Wi-Fi, no UI
interaction; Mac discovery presence is the owner's visual observation.

After local cleanup (normally within90seconds, earlier on failure):

```sh
python3 addons/airdrop/tools/run-awdl-addon-rf-test.py --phase collect --approved --usb enx3a3fafa6fbc0
```

Collection saves exit status, controller/dmesg/configuration evidence and both
service journals even when the test fails. Host completion and Mac observation
are separate gates. Do not label cached Finder presence as fresh protocol success;
look for fresh discovery/TLS logs too. No transfer was requested.

## Cleanup and recovery

The controller requests add-on Stop, stops the test services, issues op6 Stop
and polls inactive ownership. It checks all roles inactive/no pending disable
and no ICS reader, restores original config/removes only its runtime drop-ins,
reloads unit definitions, then starts original services only when safe. It verifies
config, original on-disk program/module hashes, router link and gateway3/3.

If roles/readers/configuration cannot be verified safe, original services stay
stopped and the log says RECOVERY_REQUIRED. Preserve logs; no automatic Wi-Fi
toggle/reboot is included. Request separate recovery approval if the kernel
cannot finish Stop in valid station context. Do not issue legacy monitor Stop.
If safe ownership is already confirmed and only original-service startup failed,
original restoration is:

```sh
systemctl start owlyd.service mediashare-airdropd.service
systemctl is-active owlyd.service mediashare-airdropd.service
iw dev wlan0 link
ping -I wlan0 -c 3 -W 2 -w 10 192.168.31.1
```

No module loading, install or reboot commands belong to F1. Working0015 remains
on disk and0018 temporary in memory. The test programs remain only in the stage
folder; /usr/bin program hashes are unchanged.

| F1 gate | Record/evidence | PASS/FAIL |
|---|---|---|
| PC build/unit/controller/static/hash checks | Bundled logs | PASS |
| Fresh baseline and stage | Corrected executable stage after clean pre-session recovery | PASS |
| Probe available, normal add-on Start, op6 active | Actual add-on session with renewed15s role | PASS |
|60s continuous running/renewal and gateway3/3 checks | ~26.5s,20ms timer stop; peer churn | FAIL / incomplete |
| Mac JollaPhone2026 appears/stays; fresh discovery logs | Fresh bidirectional TLS/Discover verified; owner missed visual observation | Protocol PASS; visual unverified |
| All other diagnostics clean; exact recorded-message counts |20ms timer warning above approved16ms bound | FAIL |
| Stop, inactive roles/readers, original services/config/hashes, Wi-Fi3/3 | Cleanup SAFE1 RESTORED1, gateway3/3 | PASS |
