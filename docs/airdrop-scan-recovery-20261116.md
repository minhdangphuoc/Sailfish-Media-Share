# Recovery polling misses a usable window — 16 November 2026

**Installed and running-version verified; discovery stability not yet tested.** The owner reported two discovered devices
vanishing together after 0027 activation. This investigation used only read-only
USB queries and saved logs. No radio test, install or service restart ran.

## Observed failure

Evidence: `scratchpad/out/awdl-0027-peers-vanished-20261116T161801Z`.

- Router association remained on channel 36 (5180 MHz).
- Add-on discovered “MacBook Pro von Minh” at 18:16:03 EET.
- Kernel AIS entered ONLINE_SCAN at monotonic 122.571 seconds, and returned to
  NORMAL_TR at 130.393: a 7.822-second scan.
- The kernel watchdog could not disable monitoring during the scan; it retained
  ownership and retried, then cleared the role at 131.234 seconds.
- Add-on recovery began at 18:16:12.605, approximately monotonic 123.710. Its next
  five-second check still landed in the scan at 128.717. At the following check,
  18:16:22.605, the ten-second recovery deadline fired before another query.
- Therefore the kernel had cleared about 2.5 seconds before the deadline, but
  the add-on missed the usable window and ended the whole session. Later status
  confirmed both services idle, RF inactive and disable-pending=0.

This explains the observed Mac/session loss. The owner's second device was not
identified independently in these logs. This is not proof of the disconnected
idle fallback added by 0027; that regression remains untested. It also does not
resolve the independent connected receive-loss/duplicate problem.

## Fix

[Add-on patch 0004](../addons/airdrop/airdropd/0004-recovery-poll-cadence.patch)
changes recovery scheduling only. Normal polling remains five seconds; while
recovery is pending the watcher polls every 500 ms, returning to five seconds
after confirmed recovery. Resetting the interval avoids an immediate extra tick.

The ten-second hard deadline and first-failure clock remain unchanged. Ownership
is checked before every monitor renewal; pending/invalid state is never renewed,
and the existing geometry and transport guards still apply. More frequent
recovery polls also check the local D-Bus lease more frequently; repeated bus
failures still fail closed. No new thread, dependency, kernel operation, retry
window extension or automatic session restart is added.

## PC verification and deployment

Bundle: `scratchpad/out/awdl-recovery-poll-20261116`.

- All 22 add-on tests pass, including a deterministic replay using actual renewal
  logic: readiness at 7.525 seconds fails with old five-second cadence and
  recovers at eight seconds with adaptive polling.
- Existing hard-deadline, busy/pending, changed-geometry and Stop tests pass.
- Static AArch64 release build succeeds; patch replay exactly matches source.
- SHA256: `f9909236ab9b496f583803b93082f84e77d0d4599f7351ed26529d5c9d9003ca`.
- Atomic installer prepared and shell syntax checked. It verifies installed
  0027, refuses transfer records requiring review, closes the app, passively
  backs up the prior add-on, and restarts only the add-on service. It verifies
  unchanged driver/UI/owlyd/config hashes. No automatic rollback or reboot.

Installation requires the owner's per-install approval. A later separately
approved connected discovery/scan observation is needed to establish benefit.
No hardware pass or reliable connected transfers are claimed by this build.

## Installation — 16 November, 18:23 EET: PASS

The owner approved replacing the add-on and restarting its service. Installation
completed with no active transfers. Running PID 8540 and installed-file hashes
both match the candidate. The driver remains 0027; UI, owlyd and radio settings
hashes are unchanged. Both services are active and idle, RF inactive with no
pending disable. Router Wi-Fi on channel 36 passed 3/3 replies, zero duplicates
or loss, 7.570–10.166 ms. No reboot or automatic rollback ran.

Evidence pointer: `scratchpad/out/awdl-recovery-poll-20261116/activation-current.txt`.
The app was closed for the update. No subsequent discovery/scan trial ran, and
the disappearing-device issue is not marked hardware-fixed yet.

## Post-update owner observation — still FAIL

Read-only evidence: `scratchpad/out/awdl-recovery-poll-finder-20261116T162500Z`.
The owner reports Finder visibility repeatedly appearing/disappearing, with only
Media Share open on the phone. The new running binary hash was verified.

The session initially stayed running through several actual automatic monitor
recoveries, including 1.512-second and 0.512-second gaps. This is observed
recovery benefit, not a stability PASS. Later it ended at 18:25:36 EET after a
genuine ten-second recovery timeout. The kernel shows nearly continuous online
scanning: 673.053–680.798, 680.813–688.909, then another scan at 688.919 seconds.
The approximately 10–15 ms NORMAL_TR gaps cannot reliably fit watchdog cleanup,
snapshot validation and re-enabling monitoring. Extending the timeout would not
restore reception during those gaps.

Scan requests were emitted from wpa_supplicant PID3353. The source of requests
inside/above supplicant is not established: two passive 24-second D-Bus windows
(first ConnMan Scan only, then any Scan method) captured no Scan calls. This does
not prove the absence of all external triggers. Supplicant reports COMPLETED,
RSSI -42 dBm and configured bgscan `simple:30:-65:300`. Do not attribute the scan
storm to an open Settings page; the owner explicitly reports it closed.

No service restart, Wi-Fi/policy change, module installation or test transmission
was performed in this investigation. Kernel cleanup after a connected scan has
been observed; the deliberate disconnect/idle-fallback regression is still not
run. Remaining work is to isolate the repeated-scan trigger and packet reception
with a baseline/capture, rather than increasing deadlines or hiding peer loss.

## 17 November — passive baseline collected; capture pending

After the owner confirmed Mac sniffer 36/80 was recording, a 30-second read-only
phone window was collected at 07:04:58–07:05:28 EET (05:04:58–05:05:28 UTC;
monotonic 46249.44–46279.44). No radio setting, service, module or policy changed;
no scans or test traffic were requested. Both services remained idle, op6 inactive
with no pending disable, and the phone stayed associated with the same router on
channel 36 in all three samples. One background scan request and its two FSM
start transitions were logged; completed AIS scan duration: approximately 4.505 seconds.
This establishes that scanning can also occur with AirDrop idle; it does not
identify the scan trigger or explain the earlier near-continuous scan sequence.
No packet-loss verdict is possible from this quiet passive window alone.

Evidence: `scratchpad/out/awdl-passive-capture-20261117T050035Z/baseline-20261117T050457Z`. Mac capture file has not yet been supplied; over-the-air
correlation is pending. Initial USB attempts could not reach the phone; collection
started only after Jolla USB enumeration and USB-bound SSH succeeded. The ASIX
dock adapter was not used as a phone connection.

## Supplied 17 November capture — matching window missing

The supplied 07:00:13 capture was downloaded and analyzed offline. It contains
64,941 complete records on channel36. Its useful first4m20s contain 478
phone-addressed frames and 2,535 router beacons, with valid FCS for those frames.
This is quiet passive traffic, not a data-loss test.

Packets64925/64926 straddle an84.119s gap from07:04:33.616 to07:05:57.735 EET,
which contains the entire07:04:58–07:05:28 phone collection. Radiotap hardware
time also advances by84.119s, and recorded server/PC/phone clocks approximately
agree. No packets cover the matched window; scan correlation is INCONCLUSIVE,
not PASS. The final packet is also four bytes short, after the window. A newer
capture from the sniffer restart should be checked before repeating anything.
Analysis is saved beside `mac-baseline.pcap` as `analysis.md` and
`capture-analysis.json` in the baseline evidence folder above.

## 17 November — fresh passive retry collected

The owner requested a retry and confirmed a fresh Mac36/80 capture before the
window. USB/Wi-Fi were checked first. Read-only phone samples were collected at
07:17:56,07:18:11 and07:18:26 EET (05:17:56–05:18:26 UTC; monotonic
47027.28–47057.26). Router36 association, idle services and inactive/non-pending
RF status held in all three samples. No scan request or transition was logged
inside this window. No test traffic or phone state change was requested. This
is a quiet state/scan baseline, not a packet-loss PASS. The owner was told to
stop/save immediately after collection; the fresh capture is pending.
Evidence: `scratchpad/out/awdl-passive-retry-20261117T051715Z`.

## Fresh 17 November capture — usable quiet baseline

The second supplied file (`MacBook Pro von Minh_ch36_2026-11-17_07.17.39.263.pcap`)
fully covers07:17:56–07:18:26 EET. The matched window has7,727 packets on5180MHz,
37 phone-addressed frames with valid FCS, and290 router beacons with valid FCS.
All18 captured phone-to-router unicast frames are immediately followed by valid
ACKs to the phone, with no uplink retry flags. Seventeen are null/keepalive frames;
only one carries data. This validates a quiet baseline, not zero data loss under
load or transfer stability. The partial final packet is well after the window.
Phone association and idle RF state held; no scan requests occurred in this
window. No device state was changed. Detailed analysis: `scratchpad/out/awdl-passive-retry-20261117T051715Z/analysis.md`.

A fresh0027 receive-only numbered-traffic controller is PC-prepared in
`scratchpad/out/awdl-rxonly-aircapture-0027-20261117-r1`. Eight host controller
checks pass. It pins the current module/note and add-on hashes, reuses the prior
approved diagnostic policy and helpers, and adds no kernel/firmware policy
change. Not staged or run; separate approval and fresh36/80 capture required.

## 17 November — 0027 receive-only comparison stopped on20ms warning

Owner confirmed sniffer started after the proposed temporary stage/test request.
One run completed normal10/10 UDP calibration, then enabled the finite RX-only
role at07:27:28 EET. A stored-root-expiry warning reported20ms, above the
unchanged16ms allowance. The run aborted; no exception or repeat was introduced.
Kernel trace period was about0.705s, not the planned10s. Six requests/replies
were logged by abort end, but onlyseq0–3 are in the active kernel trace; the
last two must not be treated as confirmed active-monitor success.
Cleanup passed SAFE=1/RECOVERY=0: RF inactive, reader closed, services restored,
router Wi-Fi3/3 with6.153–12.215ms. Overall test FAIL/partial, not a stability PASS.
Capture analysis is pending. The timer warning does not identify a callback;
a stale removed-head deadline with future timers remains possible but unproven.
No timer policy/code change is justified by that warning alone. Host transfer-API
preflight was unavailable and its failure was masked by a later compound-shell
command; the actual controller enforced closed UI and idle roles. This limit is
recorded rather than claimed passed; future preflights must fail fast.
Details: `scratchpad/out/awdl-rxonly-aircapture-0027-20261117-r1/results.md`.

## Receive-only attempt capture analyzed — no full-run verdict

The supplied07:26:08 capture covers07:27:20–07:27:36 EET with3,035 packets on
channel36 and no long capture gap. All15 selected UDP-sized router-to-phone
MPDUs have valid FCS/no retry flag and phone Block Acks including their sequence
and TID. This includes the1172-byte aggregate at packet28435/SN111, acknowledged
by28436 and independently prefix-matched in firmware raw data at offset75596.
Associating encrypted packets with specific echo numbers is inferred from
size/order/timing, not decrypted payload identity.

Four replies are verified in the active kernel trace, six at the socket by
abort end. No demonstrated loss/retry burst occurred in the partial run, but
monitoring lasted only about0.705s before the unchanged20ms/16ms timer gate
stopped it. This does not clear prior receive-loss or discovery failures.
No timer scheduling or stop-policy change was made. Analysis is in
`scratchpad/out/awdl-rxonly-aircapture-0027-20261117-r1/capture-analysis.md`.

A fresh r2 repeat is PC-prepared with only a new stage path/token, the same
helpers/durations/policy and eight passing host checks. It is not staged or
approved. No module replacement or reboot is required. Stop on the same
conditions; do not automatically repeat or loosen timer limits.

## 17 November — full receive-only repeat reproduces loss

The owner approved r2 and confirmed fresh Mac recording. Normal control10/10
passed. All50 monitored requests reached the PC and were echoed once, but the
phone received40; missing16,17,30,31,34,35,36,37,39,40. ICMP10/10. The complete
kernel trace, packet tap and application agree on the same40 replies, with
zero tap drops, sanity drops or queue-null drops. No AIS scan transition was
logged. Loss therefore occurs before recognized decoded ingress and does not
require full AirDrop traffic or a scan; firmware versus early host remains open.
This is a completed-data failure, not the earlier timer-aborted partial result.

Cleanup passed SAFE=1/RECOVERY=0; original services/idle roles restored and normal
Wi-Fi3/3,10.004–11.598ms. Driver0027/add-on/owlyd/config hashes are unchanged.
Read-only RX policy still reports rx/ht/vht/he=1, mask15, eht255. No policy was
changed, no reboot, no new exemptions. Source and results:
`scratchpad/out/awdl-rxonly-aircapture-0027-20261117-r2/results.md`.
Mac capture covering calibration07:40:02–04, monitor07:40:07–17 and recovery
through07:40:24 EET is pending. No next radio experiment is approved here.
