# AWDL / AirDrop handoff — current resume state

Updated 2026-11-12. Read the newest state before historical results below.

## RESUME HERE — owner requested permanent AirDrop

### Latest — app smoothness fixes installed

Read [airdrop-app-smoothness-plan.md](airdrop-app-smoothness-plan.md) for the written
plan, completed implementation, exact checks and pending owner media tests.
New permanent add-on SHA256 `ac8a0e5492fae6dd2f3ae3242b5d4f83bcf9cc9aaab04cb960f5df3d497da6f6`;
matching CLI `5ce79e25dfbbcdaff19e6fd76118cd08a8f526eed66a546053a7e615cee18596`.
Actual app GetProtocols reports AirDrop running after fixing a reproduced
stopping/idle acknowledgement bug. Both services active/enabled, Probe available,
normal Wi-Fi connected. Driver/radio service unchanged; no reboot or timer.

Fixes: cancel background browser/discovery while outgoing sends run, resume after
the last terminal/cancel outcome, share the session BLE advert, honour receiver
TXT compression capabilities, skip redundant monitor-support queries in our
running session, bound progress/close waits, propagate upload-write errors without
pretending upload completion, and log phase/progress/HTTP-result timing. Late
progress/completion from cancelled sends is ignored. Receiving remains enabled
when the owner requested it. Saved identity is unchanged. Shared owly source now
also needs userspace patch0010 (distinct from kernel0010).

Builds and regression-source compilation passed. Unit and media tests were not
run. Do not claim speedup, iPad visibility or a Mac-side hang fix until the owner
runs the acceptance round. Pre-update binaries are backed up at
`/var/lib/mediashare-airdrop-install/smoothness-20261112T092420Z/`.


The owner explicitly rejected further temporary operation and requested permanent
app integration. Permanent startup VERIFIED after owner unlock at 10:57 EET: both services are
active and enabled, started automatically at 10:52:06 EET. New boot ID
`c0126782-7856-4736-aefb-9e4767f1b68d`; loaded module build ID
`a68f6fc9d5b48e285d818c9e1af82b344dfa7cac` matches the installed candidate.
App Probe reports available=true, send/receive=true, channel149, associated=true.
Wi-Fi is connected. The owner/app started a session at 10:55:15; the agent did not
start a transfer test.
Running `/usr/bin` executable hashes match the installed radio and stable-ID add-on.
Identity uses the default `/var/lib/mediashare-airdropd`; systemd238 does not export
STATE_DIRECTORY here but the daemon's fallback resolves to that same directory.
No rollback units/timers are present in the running unit/timer inventories.
AWDL-only IPv6 TCP8771 and UDP5353 rules now verified active after correcting the
ConnMan required filename suffix and explicit protocol match; configuration reload
kept both services active and Probe available. No network restart was needed. Do not restart old test units.

Read [airdrop-permanent-install.md](airdrop-permanent-install.md) for installed
hashes, service/identity paths, source, manual backup recovery and current limits.
There is NO automatic rollback or expiration now. Old candidate units were disabled
and removed. Both persistent services use normal `/usr/bin` paths; media access
permissions and ConnMan configuration format were corrected. The saved AirDrop
identity is preserved and the outgoing SenderID correction is installed.

Permanent availability across reboot is verified; iPad discovery and throughput are still
unresolved. Earlier test-window observations below are history, not the current
lifecycle. Keep the main app layout and successful receive protocol unchanged.

Host USB verification note: two USB adapters advertise192.168.2.0/24. The
working phone adapter is currently `enxda577c56e70d`, source192.168.2.3; default
routing incorrectly chooses the other adapter. No host route was changed (sudo
required a password). Read-only USB SSH worked via a SO_BINDTODEVICE proxy at
`/tmp/airdrop-usb-proxy.py`; use it as SSH ProxyCommand while this inventory holds.
Do not interpret default-route SSH failure as phone/driver boot failure.

## Earlier — automatic-channel outgoing candidate


### Recovery verified — temporary AirDrop services stopped

At 10:45 EET, USB check confirms the scheduled restore ran at 10:42:25 EET and
phone rebooted. Previous driver restored on disk with SHA256
`1296c06fdfd2ebfc059e522257fbc365870031711da60f0438aa058b3a55c2b0`.
All three temporary candidate units are inactive and disabled; no AirDrop/owly
processes remain. Wi-Fi is associated on149. The add-on bus name is absent
(ServiceUnknown), explaining the owner's “AirDrop Unavailable” message. This is
scheduled recovery, not evidence of a new transfer failure. No services were
restarted. Candidate and previous binaries remain preserved. Restored on-disk
hash was checked; restored loaded build-ID has not been checked in this snapshot.

### Owner outgoing-transfer observation and follow-up identity fix

Owner saw a second Jolla entry with an incoming-photo prompt while sending to the
Mac; it disappeared when the transfer completed. Completion is owner-reported,
with no file size, timing or integrity result yet. This may be a temporary native
transfer card; it is not evidence of a second running add-on (only one was running).
Source review did find receiver mDNS using the persisted service-id while each send
used a random SenderID. Follow-up source now reuses stable_service_id() for sends.
The aarch64 release compilation passed; no tests run. Separate follow-up artifact
and source snapshot: `/tmp/airdrop-stable-sender-id/` (temporary local folder).
This does not prove that macOS will suppress its normal incoming-transfer card.
The running candidate is unchanged; this follow-up has not been installed or
runtime-tested and is separate from the original candidate bundle.

### First owner observation — iPad visibility still fails

Repeat owner check with iPad “Everyone for 10 Minutes” also fails. At 10:37 EET
the session is still running, Mac remains valid, and no persistent valid iPad peer
is logged. Mac overlap varies between 1, 2 and 5 announced slots out of16; do not
present the initial 1/16 snapshot as a constant. This rules out simply forgetting
to enable Everyone as the explanation for this run, not all protocol/settings causes.


Owner reports only the Mac sees the phone. Read-only logs at 10:35 EET confirm
Fixed149 startup, a stable valid/MIF-complete Mac peer, and the peer previously
identified as the iPad appearing briefly then being removed about five seconds
later. No valid iPad state was captured. The Mac still announces
`[44,44,149,0,0,0,0,0,6,44,44,0,0,0,0,0]`, matching the phone's constant149
schedule in one announced slot out of16. Automatic AP-channel selection works on
149; Apple-master channel following remains unimplemented. This is not proof that
channel mismatch is the only cause of iPad invisibility. Large-file timing remains
pending. Recovery deadline remains 10:42:25 EET; it has not been extended.

### Deployment in progress — owner-approved guarded reboot

Owner approved installation and guarded reboot after offline preparation. Candidate
staged at `/opt/airdrop-candidate-20261112/`; new driver SHA256
`1895f7c15472d9fb525c923b47c1bc0bd399fd0be3a0fea37652f8b33b276a4f`.
Previous installed driver backed up there under `backup/`, SHA256
`1296c06fdfd2ebfc059e522257fbc365870031711da60f0438aa058b3a55c2b0`.
Candidate radio/add-on have separate temporary systemd units; the old test binaries
remain intact. Existing `/opt/airdrop-test/state` identity is reused. No transfer
test was started. Boot verification passed after owner unlock: new boot ID
`21209582-3bdc-4604-b9ce-da0ebc3b2af1`; loaded module GNU build ID
`a68f6fc9d5b48e285d818c9e1af82b344dfa7cac` matches the candidate ELF.
Running radio/add-on executable hashes match the candidate bundle. Both temporary
units are active; app Probe reports available=true, associated=true, channel149.
No transfer or radio session was started by the agent.

`airdrop-candidate-guard.service` is enabled before phone initialization. It waits
900 seconds after service startup, restores the previous driver on disk, disables
all three candidate units for the next boot, then reboots. Shutdown also restores
the previous on-disk driver. A boot hang before service startup is not covered.
Recovery guard started 2026-11-12 10:27:25 EET; scheduled restoration/reboot is
10:42:25 EET. The owner has about nine minutes remaining at verification. No
recovery cancellation or extension has been performed. Device systemd does not
support the append output setting used in the temporary unit: effective output
is the journal. Collect with `journalctl -b -u airdrop-candidate-radio.service
-u airdrop-candidate-addon.service`, not the absent radio.log/addon.log files.
Loaded module identity was verified from its build-ID note, not just a disk hash.


The app/add-on has since been implemented and large outgoing transfers are slow;
Mac discovery works, while the owner reports iPad invisibility. Earlier recovery
snapshots below describe those earlier test windows, not the phone's present state.
The latest phone inspection saw the existing add-on and patched driver running.
No phone action was taken during offline preparation; see deployment update above.

Read [airdrop-outgoing-candidate.md](airdrop-outgoing-candidate.md) for changes,
limits, paired build artifacts and the owner's combined test round. Fixed mode
now selects the associated AP channel automatically, including 6/44/149 and other
supported primary channels. No manual channel-number setting or Shared mode.
Per-frame ACK policy is preserved and peer channel diagnostics are available.
These are UNTESTED runtime changes; faster sends and iPad discovery are not proven.
The owner initially requested offline preparation and later approved this guarded
installation; the owner will perform the transfer tests.

Historical app blueprint: [airdrop-app-implementation-handoff.md](airdrop-app-implementation-handoff.md).
It predates the current implemented add-on; use current source and the new candidate
note for remaining work. Preserve the verified Fixed149 artifacts as rollback.

## CURRENT — AirDrop transfers pass in both directions (2026-11-12)

Corrected normal sender discovered the confirmed Mac, logged sending to its name
and AWDL link-local8770 endpoint, then accepted/progress/delivered. sender_rc=0,
controller_rc=0. Owner accepted, received airdrop-return-test.png and confirmed the
image looks good. Source image72419 bytes, SHA256
f0dbca33780badfa10bd5c601d1e25b9ebd4cf2c9839e439ae74961f51c41720.
Owner replied "Correct" to the explicit checksum-check request. Record checksum
correct as owner-confirmed; raw64-hex Mac output was not captured, so this is not
an independently performed byte-for-byte hash comparison.
Encoded upload progress63834/63834 bytes is archive/transport size, not image size.
Both transfer directions now proven for this image; no reliability/throughput or
large-media claim. Mac was not on the phone's router; AWDL direct path was used.

Same kernel0001–0009/Fixed-only userspace0001–0006, no rebuild. Corrected test
controller uses normal `send --to confirmed-Mac` (mDNS/peer discovery) and enables
BLE wake-up. --no-ble/diagnostic --mac bypass was the earlier test mistake.
Owner's actual lsof output confirmed sharingd IPv6 TCP *:8770 LISTEN after the
working-driver BLE check; the assumed port was correct. Actual BlueZ adapter hci1,
Powered=true,16 advertising instances supported. BLE check ActiveInstances1 during,
0 after; normal sender likewise released its advertisement. Cached target had
also changed with Mac network change: do not reuse a stale MAC or select arbitrary
nearby peer. Normal integration should present live discovered receiver choices.

Monitor window20s, stops early after delivered. Last periodic TX action482/unicast88/
multicast23; RX action158/DATA83/malformed0/delivered78. No new firewall rules in
sender mode. Controller SHA256
8279f77442996b96faebe87e4c9455b6463bcbd2f0ff0f038d51721a374fd772;
mocked sender success/failure and cleanup checks passed.

Recovery VERIFIED: working module loaded5509120/on-disk SHA256
 a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda;
Wi-Fi149/gateway ping passes. No awdl0/runtime config/test processes. BLE adverts0,
Bluetooth remains powered as before. Rollback inactive/disabled; temporary service,
script/controller removed. No pending boot/test/timer; candidate not installed or
loaded. Source PNG/private test evidence retained; main app not persistently enabled.

Private evidence: `~/Work/airdrop-work/out/fixed-sender-success-evidence/`
(summary.json, sender accepted/delivered, exit statuses, source hash, protocol logs,
peer/counters/dmesg/firewall recovery snapshot). Earlier held/refused attempts at
fixed-sender-stale-target-evidence and fixed-sender-no-listener-evidence are history.
Owner checksum confirmation recorded; raw Mac hash output remains uncaptured.
Next engineering work: controlled monitor/optional-addon lifecycle integration,
live receiver selection, larger/bidirectional reliability/coexistence tests. Keep
Fixed-only requirement and main transport experimental; no silent permanent install.

## CURRENT VERIFIED RESULT — real Mac-to-phone AirDrop image transfer PASS

Owner-approved repeat --receive test completed controller_rc=0. Finder displayed
"Jolla AirDrop Test"; owner reported successful send. Receiver logged /Discover,
/Ask with a72419-byte PNG offer, then completed received-file path. The owner sent
an image instead of the prepared text fixture; do not compare against fixture hash.
Saved file is72419 bytes, SHA256
f0dbca33780badfa10bd5c601d1e25b9ebd4cf2c9839e439ae74961f51c41720.
All13 PNG chunk CRCs validate; compressed image stream is complete. Original Mac
source hash was not provided, so no source-hash equality claim. No image displayed
or externally uploaded. Transfer is real AWDL, not infrastructure/LAN discovery:
receiver bound awdl0 link-local address/TCP8771 with expected Mac peer on149.

Same tested kernel patches0001–0009 and Fixed-only userspace patches0001–0006;
no rebuild for receiver tests. CLI/daemon artifacts owly{,d}-fixed149-rxwait.
Controller --receive uses private bus/runtime configuration and test identity,
flags0x089, Fixed announcement schedule, auto-accept limited to owner's Mac by
transient listener restriction. Monitor window93s. Last periodic stats: TX action
2173/unicast111/multicast1298; RX action791/DATA117/malformed0/delivered91.
This validates one72KB Mac-to-phone transfer; not throughput/reliability or reverse
file-transfer support. Normal Wi-Fi coexistence remains unresolved in monitor mode.

Recovery VERIFIED: baseline module loaded5509120, on-disk SHA256
 a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda;
Wi-Fi connected149 and gateway ping passes. awdl0/configuration mount/test processes
gone; receiver source restriction absent; rollback inactive/disabled and temporary
service/script/controller removed. No pending timer/test. Candidate is NOT currently
installed or loaded. Main app stays experimental/unavailable; no persistent feature
enablement. The received image remains in private phone test output, not Gallery.

Private evidence: `~/Work/airdrop-work/out/fixed-receiver-transfer-evidence/`
(summary.json, receiver /Ask/completion, offered/saved size, received image/hash,
PNG validation, daemon/counters, firewall before/after/cleanup/recovery, dmesg).
Phone output `/home/defaultuser/fixed-receiver/received/`. First visibility-only
run archived at fixed-receiver-visibility; it had no send request, not a failure.
Controller SHA2560ecb60966ff60d6bcbb56ae2ea570b69d83dc5123cedc07532a882b8119e16ce.

Next engineering work is controlled monitor lifecycle/optional-addon integration
and longer/bidirectional transfer/coexistence testing. Do not silently install the
probe permanently, enable Shared mode, or mark the main transport production-ready.
All older status bodies below are history where they conflict with this result.

## Earlier gate — bidirectional IPv6 works; reverse ping needed a scoped firewall rule

Owner-approved --ipv6-echo test completed successfully (controller_rc=0), using
unchanged Fixed149 userspace and kernel candidate. Phone-to-Mac: 16-byte and
384-byte payloads both 2 sent/2 received, 0% loss. Owner explicitly observed actual
`392 bytes from ...` replies on the Mac. The temporary source-Mac/128,
destination-phone/128, interface-awdl0, ICMPv6-type128 ACCEPT rule counted
49 packets/21168 IPv6 bytes. Prior synchronized run without that rule had 60 sent,
0 replies on the Mac. ConnMan INPUT DROP/excluded echo-request policy is the
confirmed reverse-ping blocker, rather than another required WLAN rebuild.
Mac final loss statistics were not supplied; do not infer all 49 replies arrived.

Monitor window 53s. Last periodic node stats: TX action1205/unicast65/multicast16;
RX action441/DATA62/malformed0/delivered50. Final TAP RX53 packets/22902 bytes;
TX85 packets/28378 bytes,2 TX drops. This is working IPv6 connectivity, not a
throughput/reliability benchmark or AirDrop file-transfer proof.

Recovery VERIFIED: working baseline module loaded5509120/on-disk SHA256
 a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda;
Wi-Fi associated149 and gateway ping passes. Scoped echo rule absent before test,
removed in controller cleanup and verified absent after recovery. No persistent
firewall change. awdl0/configuration mount/test processes gone, rollback inactive/
disabled, temporary service/script/controller removed. No pending test or timer.

Private evidence: `~/Work/airdrop-work/out/fixed-ipv6-echo-evidence/` including
summary.json, phone pings, rule-counter snapshots before/after/cleanup/recovery,
peer/daemon logs and dmesg. Controller remains in repo with --ipv6-echo mode;
SHA256 b1725e9ad41ac5e393ac4a4caf72bad5cf797cf4418a2d10eb20aed3dda9773b.

Next gate: bounded AirDrop receiver advertisement/Finder visibility, then a small
real transfer. Prepare userspace receiver/config/cleanup before new owner-approved
guarded boot. ICMP exception is diagnostic; do not install it persistently or
assume transfer needs it. Normal Wi-Fi coexistence remains unresolved during
monitoring. Fixed-only requirement remains; no main-app enablement yet.
All older results below are history where they conflict with this current state.

## Latest completed gate — explicit IPv6 round trips PASS, with packet loss

Previous owner-approved test completed controller_rc0. Phone-to-Mac16-byte payload:
2 sent/1 reply (50% loss,198.905ms, ping_rc1). 384-byte payload:2 sent/2 replies,
0% loss,215.962–265.908ms,ping_rc0. This proves usable IPv6 DATA round trips beyond
the60-byte firmware snapshot limit; it is not an independent over-the-air capture,
throughput/reliability test or file transfer. Peer present in all6 samples.
Last periodic stats: TX action724/unicast12/multicast17; RX action244/DATA11/
malformed1/delivered3. TAP RX970 bytes/3 packets. Own neighbour-echo replies are
consumed internally, so historical delivered0 did not prove an IPv6 failure.
Monitor33s. No new build; same kernel0001–0009/userspace0001–0006.

Recovery of that test VERIFIED: loaded baseline5509120, working on-disk hash
 a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda,
Wi-Fi149 and gateway ping passed. No awdl0/configuration mount/test processes;
rollback inactive/disabled, temporary service/script/controller removed before
preparing the synchronized repeat. Private evidence:
`~/Work/airdrop-work/out/fixed-ipv6-evidence/`.
Next gates: Mac-initiated ping, receiver visibility, actual transfer. Small-packet
loss and normal-Wi-Fi coexistence remain limitations; do not enable main app yet.

## CURRENT VERIFIED RESULT — live Fixed149 AWDL peer discovery PASS

Owner-approved30-second test completed with controller_rc=0. Owly stayed alive
in Fixed mode on149, created awdl0, and discovered one nearby AWDL peer. All six
5-second samples listed the same peer. Last periodic stats (not stop-time totals):
TX action724/unicast8/multicast15; RX action236/DATA8/malformed1/delivered0;
radio-full0/gave-up0 and queue/expiry/no-peer drops0. No peer removal or link loss.

This proves live AWDL peer discovery and parsed DATA reception; it does NOT prove
Mac Finder receiver visibility, independent long-DATA fidelity, bidirectional IPv6
or a real AirDrop transfer. No IPv6 packets were delivered to awdl0 in these stats.
Next gate: verify directed DATA/IPv6 exchange, then receiver advertisement and
transfer. Do not claim full AirDrop support or enable the main app yet.

Recovery VERIFIED after owner unlock: working baseline loaded5509120; on-disk
SHA256a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda;
Wi-Fi associated149 and gateway ping passes. awdl0/configuration mount gone;
no test daemon/lease, rollback inactive/disabled, temporary service/script/controller
removed. Fixed userspace binaries and private evidence retained. Probe/sniffer/
promiscuity reset by recovery reboot. No pending timer or test.

Evidence: `~/Work/airdrop-work/out/fixed-discovery-rxwait-evidence/` (summary.json,
all six peer samples, daemon/radio/controller logs, probe, monitor times and dmesg).
Monitor window exactly30s. Owly was the sole ICS reader; no concurrent raw capture.
Current userspace patches0001–0006 and artifacts owly{,d}-fixed149-rxwait are below;
kernel candidate unchanged (0001–0009), not currently installed or loaded.
Previous startup failures below are resolved history; retain their diagnostics.

## Latest result — Fixed149 starts; empty ICS reads need userspace handling

Corrected channel-query build booted; probe mode=fixed/channel149/missing=[].
Owly brought up awdl0 with IPv6 link-local address and Fixed announce schedule,
then ended the lease after109ms: `AWDL stopped: unexpected end of file`.
Controller rc1 and immediate recovery reboot; no firmware monitor enable happened.
Baseline5509120/hash a883237a…9727fda, Wi-Fi149, configuration cleanup and removal
of inactive recovery controls VERIFIED. Evidence:
`~/Work/airdrop-work/out/fixed-discovery-bss-evidence/`.

Confirmed second root cause: gl_ics.c's ics_ring_read returns0 on empty ring;
icsdump already tolerates it. Backend treated0 as EOF. New userspace patch0006
maps only zero-byte reads to WouldBlock INSIDE AsyncFd::try_io, clearing cached
readiness and waiting for more data. Real read errors remain errors; no busy retry.
40 library tests pass, including real-descriptor empty-read/error regression.
Fixed-only static aarch64 rebuild succeeded; no kernel rebuild.

Current artifacts: `~/Work/airdrop-work/out/owly{,d}-fixed149-rxwait` (patches0001–0006).
CLI SHA256624243fb3a1f115b14a55b5de2abff853140dce10eee70cc5355739ad8ac874e;
daemon SHA256b33797c1787b84e80ca130fc80cf546a12b0614b73f4c729b3306c0f6032b267.
Controller `run-fixed-discovery-test.sh` now targets these binaries and fresh
`/home/defaultuser/fixed-discovery-rxwait/` evidence; mocked lifecycle passed.
Owner-approved receive-loop test completed successfully; see current result above.
Controller SHA256505fd7d5b598a38003d1acd167eb2886cddd247eb6a063f4609f24b5ee92554e. Peer discovery and parsed DATA RX passed in the later test above. IPv6 peer
connectivity and transfers remain unproven.

## Latest investigation — Fixed149 discovery startup blocked by channel query

First owner-approved live owly test stopped at `doctor`, before radio-up, ICS,
monitor enable or AWDL injection. Private-bus daemon started and stopped cleanly;
probe reported mode=fixed but missing channel. Controller rc1; automatic baseline
restore/reboot succeeded. Working module5509120/hash a883237a…9727fda and Wi-Fi149
verified; temporary rollback removed, configuration mount/directory gone.

Root cause: `System::link_freq()` reads NL80211 GET_INTERFACE WIPHY_FREQ; gen4m
omits it (`iw dev wlan0 info` has no channel). Associated-BSS query `iw dev wlan0
link` correctly reports freq5745.0. New userspace patch0005 adds a MediaTek-only
fallback to that connected-BSS query, accepting integer/zero-decimal MHz while
rejecting disconnected/malformed output. Fixed149 guard remains unchanged.
39 radio-library tests pass; Fixed-mode aarch64 rebuild succeeded. No kernel
rebuild. Next verify probe on baseline without radio-up before another guarded
live test; a new driver boot still needs owner approval.

Controller: `addons/airdrop/tools/run-fixed-discovery-test.sh`; private bus,
temporary configuration bind mount, sole ICS reader, six peer queries over30s,
then disable, cleanup, restore/reboot. Controller mock lifecycle check passed.
Evidence: `~/Work/airdrop-work/out/fixed-discovery-first-evidence/`.

## Latest verified test — simultaneous monitor RX and unencrypted TX PASS

2026-11-11, owner-approved guarded boot of the same 0001–0009 candidate,
no rebuild. `run-monitor-probe-test.sh --tx` sent one 50-byte broadcast action
and one 48-byte broadcast DATA frame during firmware monitor reception on149.
Both vendor requests ACKed0. Phone TX records contain each exactly once, correct
true/captured lengths and payloads, no Protected or Retry bits. Duration and
sequence control are allowed firmware rewrites. This is phone-record evidence;
independent over-the-air TX and longer payload integrity remain unverified.

During the approximately11-second monitor window,74 complete1124-byte action
MIFs were exported, zero drops; owly validated all74 (19 TLVs, sync and channel
sequence). No AWDL DATA RX was seen. Gateway ping passed before/after and failed
during monitoring, so infrastructure coexistence remains unresolved.

Recovery VERIFIED: loaded baseline size5509120, on-disk working hash a883237a…9727fda,
Wi-Fi connected149, rollback inactive/disabled and temporary service/script removed.
Evidence: `~/Work/airdrop-work/out/monitor-tx-evidence/`, including summary.json,
raw/pcap, submitted fixtures, logs and owly-validation.log. Controller rc0.
The phone clears `/tmp` on boot: stage the controller AFTER the test reboot or in
a persistent directory. An initial launch failed because of this, without radio
changes; it was corrected while the existing rollback stayed active.

Next: prepare bounded live discovery using only the Fixed149 owly binaries, with
explicit approval for the next guarded boot. Owly must own the ICS reader; do not
run icsdump concurrently. Firmware monitor enable/disable and cleanup still need
an external controller. Peer discovery, AWDL DATA RX, IPv6 and transfers remain
unproven. No main-app enablement is justified yet.

## Owner requirement — Fixed mode only for future MediaTek userspace builds

Do not select Shared presence or deploy the older Shared-mode userspace binaries.
Backend patch `0004-owly-mediatek-fixed-channel.patch` selects Presence::Fixed,
Announce::FIXED and reports Mode::Fixed. It requires the station already on149 /
5745 MHz and refuses other channels; it never follows an AP channel change.
This does not disconnect the station or establish continuous firmware reception.
38 radio library unit tests passed; aarch64 static userspace build succeeded.
Current binaries: `~/Work/airdrop-work/out/{owlyd-fixed149,owly-fixed149}`.
Older Shared backend/parser builds are historical artifacts, not deployment choices.

## CURRENT VERIFIED RESULT — monitor command delivers complete AWDL MIFs without scans

Corrected kernel probe (patches0001–0009) booted successfully. Ten-second monitor
command test on149 exported66 complete1124-byte MIFs through the raw-data callback,
zero drops, no requested scans. Owly validates all66 (19 TLVs each, including sync
and channel sequence); full RX spans9.679s. This is a positive action-RX result,
not just a command ACK. Normal promiscuity/action subscription had yielded only
short snapshots, even with submitted filter0x4000002c.

Key corrections:
- 0007's initial guard rejected legacy HwBand=AUTO before firmware enable.
- 0008 maps AUTO to hardware band0 only when DBDC is explicitly disabled; retains
  connected AIS/channel149 checks. Runtime logged state0/RF2/ch149/Hw4/DBDC0.
- 0009 classifies actual MAC frame-control type: monitor MIFs use DATA callbacks.
  No sanity/security checks bypassed.

Candidate (tested, NOT currently loaded/installed):
`~/Work/airdrop-work/buildenv/out/wlan_monitor_probe_v2.stripped.ko`
SHA-256 `1296c06fdfd2ebfc059e522257fbc365870031711da60f0438aa058b3a55c2b0`.
Expected vermagic; both390-entry version tables match. Vendor93/hex5d: one byte
01 enable /00 disable; ICS must already be active for enable. This remains a
capability probe, not production monitor/coexistence integration.

Coexistence NOT proven: station stayed associated, but gateway ping failed during
monitoring and passed before/after. Treat normal Wi-Fi as potentially disrupted.
AWDL DATA RX, Fixed-mode live discovery, IPv6 and transfers remain untested.
TX while monitoring has now passed the phone-record test above. Next useful test is bounded Fixed149 discovery/TX with explicit
owner approval, not another snapshot-only RX test.

Device is recovered to the WORKING module (5509120), on-disk hash
`a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda`, connected149.
Probe/sniffer/promiscuity OFF; rollback/controller removed; no timer. User reconnected
USB and recovery was verified. Do not infer live mode from candidate artifacts.

Userspace requirement: **Fixed only**. Current tested-build artifacts are
`~/Work/airdrop-work/out/{owlyd-fixed149,owly-fixed149}`;38 library tests pass;
aarch64 build succeeds. Not run live. Apply backend patches0001–0004 in order.
Kernel patches0001–0009 in order. See build notes/readme before modifying anything.

Evidence: `~/Work/airdrop-work/out/monitor-v2-evidence/` (summary, parser validation,
raw/pcap, all66 frames, link/ping and controller logs), plus latest findings.
All sections below are earlier experiment history; this current result supersedes
their pending/failed RX status. Keep the safety requirements for new device tests.

## CURRENT — full AWDL action RX proven during scans, continuous delivery unresolved

0005 boot/capture was owner-approved and completed. Ordinary promiscuous capture:
37 AWDL snapshots (64/1124), zero full host frames; 39 management entries with
zero null/length/ICV drops and zero category127 frames. Then owner-approved passive
scans on channel149 produced TWO full 1124-byte host AWDL frames, matched/exported
with zero drops. owly's frame/TLV parsers validate both as MIFs with 19 TLVs,
including synchronization and channel sequence. Full export and parsing work.

Remaining blocker: delivery outside scans. Full action RX is now conditionally
proven; continuous RX, AWDL DATA RX, live owly discovery and transfers are not.
Do not claim full radio support or hardware impossibility. See the latest findings.

Important correction: this build and stock use the legacy command path and v2 RX
descriptors. 0005's unified filter trace was not linked; its absence says nothing
about filter submission. Early counter results are valid. 0006 now traces the
active legacy wlanoidSetPacketFilter path and its log string is present in the
linked module. New candidate BUILT, NOT staged/loaded/tested:

```text
~/Work/airdrop-work/buildenv/out/wlan_filter_trace.stripped.ko
SHA-256 ddec5a38b0096f29a17d671bd3241b33988fa9139201d0b9250c49411e374f6d
Both version tables: 390 imports, 0 mismatches/unknowns
```

Driver patch order is now 0001 through 0006. 0005 adds record 0xa003: seven LE32
management counters (entry, null, length, ICV, category127, Apple-AWDL, AWDL-BSSID).
Updated decoder: `~/Work/airdrop-work/out/icsdump-early-rx`, also on phone at
`/home/defaultuser/icsdump-early-rx`. No new owly parser change needed for counters.

Next: establish active firmware filter submission and whether explicit vendor-action
registration or a supported monitor command enables non-scan host delivery. Do not
run perpetual scans or change radio modes silently. New device tests need approval.
The passive scan experiment is a diagnostic, not a production receive scheduler.

Last verified device state: 0005 loaded, Wi-Fi connected on149, sniffer/promiscuity
OFF, temporary rollback removed, no timer. Working on-disk module restored for next
reboot (hash a883237a…9727fda). Evidence under `~/Work/airdrop-work/out/`:
`early-rx-test*`, `scan-rx-test*`, `scan-host-frame-{0,1}.bin`.
All older status/procedure sections below are history; use the safeguards and
artifact hashes appropriate to the next owner-approved test.

## Latest result — 0004 tested, full-host RX gate NOT PASSED

VERIFIED guarded boot: 0004 loads and Wi-Fi connects on channel 149. During a
30-second promiscuous capture with Mac AirDrop open:

```text
host_frames=0 ingress_mgmt=26 ingress_data=9 raw_data=0 awdl=0 exported=0 dropped=0
```

Raw stream has 3366 status records, normal counters increasing, zero 0xa001 full
host records. Firmware ICS still sees 34 AWDL frames, each 64 captured / 1124 true
bytes. The telemetry/export code runs but no matching validated AWDL frame reaches
it. The blocker is firmware delivery/filtering OR earlier host validation; this
does not establish which, nor prove hardware impossibility. No owly run.

Next: investigate earlier receive-stage drops and firmware filter acceptance,
not another identical capture or a larger snapshot parser. No register writes.
Evidence: `~/Work/airdrop-work/out/host-rx-test*`; full results in findings.

Device cleanup: sniffer and promiscuous mode OFF, Wi-Fi connected, temporary
rollback service/script removed and no timer. 0004 remains loaded; previous
working module restored on disk (hash a883237a…9727fda) for the next reboot.
Recheck live state before any new operation. Further tests need owner approval.

The candidate description and completed test recipe below remain for reference;
do not interpret their old staging-only status as the latest result.

## 0004 candidate implementation and artifact reference

The remaining blocker is full-frame reception. Firmware ICS records supply only
64-byte RX snapshots; owly cannot reconstruct missing AWDL TLVs from them.
Patch 0003 admitting promiscuous filtering did not change this snapshot interface.
Do not conclude that hardware RX is impossible from that result alone.

Patch `addons/airdrop/kernel/0004-gen4m-export-host-awdl-rx.patch` now adds a
separate, opt-in host RX path, on top of 0001 + 0002 + 0003:

- Copies bounded (24–2048-byte), unencrypted AWDL frames from validated normal
  management/raw DATA RX, before later station forwarding. It does not bypass
  descriptor/management length checks or modify normal packet handling.
- Requires ICS capture ON; no export by default. Filters AWDL BSSID and, for
  actions, Apple vendor category/OUI/type. Translated Ethernet is not exported.
- Adds versioned full-frame records and six counters on `/dev/fw_log_ics`.
  This is a host copy, not an enlarged firmware snapshot. Whether firmware
  delivers complete foreign AWDL frames to these hooks is UNVERIFIED.

**VERIFIED build output**:

```text
~/Work/airdrop-work/buildenv/out/wlan_host_rx.stripped.ko
SHA-256 2e8cd0b86fa33496ea2dd7e5bdd23b2df3fff05bfc6ce15a0e764bb69d8e1a45
vermagic 6.12.38-4k SMP preempt mod_unload modversions aarch64
__versions: 390 imports, 0 mismatches, 0 unknown
__version_ext_crcs: 390 imports, 0 mismatches, 0 unknown
```

Undefined imports were also compared against the preserved stock reference:
none absent. No CRC transplant/override used. Existing modpost warnings come
from the partial dependency build metadata; successful compilation alone is not
proof the new candidate loads or operates correctly.

**Pre-test staging record (subsequently boot-tested as above)**:
- Phone: `/tmp/wlan_host_rx.ko`, matching SHA-256 above.
- Updated decoder: `/home/defaultuser/icsdump-host-rx`.
- Last USB read-only check: phone unlocked, wlan0 connected on channel 149.
  Recheck state before doing anything; it may have changed.
- The working on-disk module and root-filesystem backup both have SHA-256
  `a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda`.
  The candidate has NOT replaced them. Last confirmed running test driver was
  0003; do not infer the current loaded version from the on-disk file alone.

## Completed device-test procedure — approval required before any repeat

1. Verify physical owner presence, recovery access, USB SSH to `192.168.2.16`
   (`usb0`, not a Wi-Fi route), kernel version, candidate hash and backups.
   If locked, STOP and ask the owner to unlock; never unlock it yourself.
2. Use a **guarded boot-time test**, not live reload. Live reload resets WLAN
   calibration state while conninfra retains "done", causing a timeout. Normal
   boot with 0002/0003 initialized Wi-Fi successfully.
3. Recreate the tested temporary rollback service/script from:
   - `addons/airdrop/kernel/airdrop-boot-test-rollback.service`
   - `addons/airdrop/tools/boot-test-rollback.sh`
   Review the fixed kernel/backup paths before installing them. It runs before
   droid-hal-init, waits 180 s, restores the working on-disk module and reboots.
   ExecStop also restores the file and disables its boot link. The timer cannot
   recover a boot hang that prevents service startup: owner recovery is mandatory.
4. Preserve the current working module off-device AND on a second filesystem.
   Root rollback backup:
   `/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko.before-airdrop-test`.
   Also retain `/home/defaultuser/wlan-working-before-raw.ko` and
   `~/Work/airdrop-work/buildenv/out/wlan_working_before_raw.ko`.
   Verify hashes before replacing the on-disk module with the candidate.
5. Enable rollback service, install candidate atomically, sync, then reboot only
   after the owner's explicit approval. Owner unlocks the phone after boot.
6. Verify candidate loaded and Wi-Fi associated on channel 149. If unhealthy,
   let recovery restore the working module; do not retry blindly. If healthy,
   stop rollback service: this restores the working file on disk while keeping
   the candidate loaded for the test. Verify restoration hash.
7. With Mac Finder AirDrop open nearby, enable promiscuous mode and capture:
   `icsdump-host-rx -t 30 -w host-rx-test.pcap -W host-rx-test.raw`.
   Use a cleanup trap to turn promiscuous mode OFF even if capture fails.
   Record the decoder's final counters and HOST frame lengths. No injection is
   needed for this RX test. The owner must approve enabling capture/promiscuity.
8. Interpret:
   - `HOST` AWDL records >64 bytes, caplen=true length, valid complete AWDL TLVs:
     full host path works. Verify actual bytes/format, then progress to owly.
   - ICS sees AWDL but AWDL/export counters remain zero: whole frames do not
     reach these validated hooks. Check firmware filtering, raw-vs-translated
     DATA and scan correlation; do not declare the radio impossible yet.
   - AWDL matched > exported with drops: investigate export buffering/allocation.
   - Exported full frames but no usable AWDL: inspect framing/decoder and subtype.
   Counters cover validated management/data ingress, not every DMA packet or
   frames discarded by earlier sanity checks. Compare deltas during capture.
9. Disable promiscuity, stop sniffer, preserve logs/pcaps locally, remove the
   temporary rollback service/script after it is inactive. Keep backups.
   No live owly/discovery run until usable full-frame RX is demonstrated.

## What has actually passed

- Genuine Android-clang 0001 build/load and reboot Wi-Fi operation.
- 0002/0003 boot initialization on channel 149; live reload remains unsuitable.
- 0002 phone-side TX records: one broadcast action (`d000`, 50 bytes) and one
  DATA (`0800`, 72 bytes), no Protected/Retry flags, no CCMP length increase or
  retry storm. This is not independent proof of long-payload integrity.
- Pattern tests established only 60 valid TX snapshot bytes. `icsdump` corrected
  from 96 to 60; old TX pcaps overreport captured bytes. Short 48-byte DATA payload
  matched fully. Longer frames need an independent Mac capture.
- 0003 promiscuous RX capture: 32 AWDL frames across 27.35 s, each 64 captured /
  1124 true bytes; zero complete. ICS whole-frame gate FAIL, not hardware FAIL.
- Previous tests left Wi-Fi working, sniffer/promiscuity OFF, rollback removed and
  working on-disk module restored. Latest 0004 work only built/staged files.

## Userspace and record ABI

owly source: `~/Work/airdrop-work/owly`; optional add-on only, MIT upstream.
Backend patches under `addons/airdrop/owly-mediatek/` apply in order:
0001 backend, 0002 stream reassembly, 0003 full-host record decoding.
Canonical parser source: `addons/airdrop/owly-mediatek/src/ics.rs`.

VERIFIED: four targeted backend tests passed; C decoder offline regression passed
(`python3 addons/airdrop/tools/test-icsdump.py /path/to/icsdump-host-rx`). Static
musl aarch64 owlyd/owly rebuilt successfully; latest binaries remain under
`~/Work/airdrop-work/owly/target/aarch64-unknown-linux-musl/release/`.
Not run live with the new parser. No peer discovery, IPv6 or file transfer proven.

All integers little-endian. Same 16-byte ICS binary header as existing records:
- ID 12: firmware snapshots (RX 64 bytes, TX 60 valid bytes).
- ID 0xa001: payload `[version=1, flags=0, RSSI, reserved=0] + full host MPDU`.
  Raw host frame without FCS; RSSI -128 means unknown (owly maps to None).
  Runtime validation of complete AWDL framing is still required.
- ID 0xa002: six u32 counters: validated management, validated data, raw data,
  matching AWDL, exported, dropped. Only updated/exported with capture enabled.
Parser rejects unknown versions/flags, oversize records, FCS-error snapshots and
truncated snapshots; it handles multiple records per read and split records.

Build/test logs in `~/Work/airdrop-work/`:
- `buildenv/out/host-rx-build.log`
- `out/host-rx-parser-tests.log`
- `out/host-rx-userspace-build.log`
Prior evidence: `out/raw-tx-test*`, `out/snapshot-check*`,
`out/promiscuous-rx-test*`, `out/post-promiscuous-dmesg.log`.

## Build baseline — genuine CRCs, no forced versions

Preserved environment: `~/Work/airdrop-work/{buildenv,src}`.
Use Android clang r536225, `KBUILD_GENDWARFKSYMS_STABLE=1`,
`CONFIG_MODULE_SCMVERSION=y`, and the rebuilt WLAN adaptor dependency
(`wmt_cdev_wifi.c`, `register_set_p2p_mode_handler`). Both classic AND extended
modversions tables must match. See `addons/airdrop/kernel/BUILD.md`.
Ubuntu clang-18 and CRC-transplant attempts are superseded; do not resume them.
Generated Kbuild.6858 include paths were corrected to the preserved checkout.
Run the existing `buildenv/gen4m2.sh`; verify artifacts rather than rebuilding
unrelated kernels or substituting CRCs. No git commits unless asked.

## Safeguards and scope

- Physical access and independent USB/recovery for each module test; never swap
  the Wi-Fi driver over its own remote link. Preserve known-good backups and
  exact rollback paths before any replacement; retain recovery ability.
- Ask before each device-changing step (load/reboot, inject, sniffer/mode enable).
  Prior approval for earlier tests is not permission to silently install 0004.
- Stop on lock/security-code screen, unrecovered Wi-Fi, panic, boot loop, or a
  decisive tested gate failure. Never unlock the device; owner handles it.
- No unreviewed downloaded root code. Pin external sources; run builds/extracted
  tools outside the app project. Keep device IDs, captures and owner data private;
  never send them to external services. No register-write experiments.
- Edit only `src/transports/airdrop/`, `addons/airdrop/`, and `docs/airdrop-*.md`
  without asking. Keep the radio components a separate optional root add-on.
  Main-app AirDrop remains experimental, off by default, unavailable with a
  specific reason until real capability is demonstrated.
- Mark claims VERIFIED/UNVERIFIED and preserve command output. No attribution
  lines in code/docs/metadata/commits. No commits unless requested.

## 2026-11-12 integration session (offline only, nothing run on the phone)

Scope: add-on, app, radio (Shared option), iPad diagnostics and a kernel-next
candidate were worked on in parallel, reviewed twice each, then integrated. No ssh,
adb, scp, deploy, module load or reboot happened. Nothing below is device-verified.

### Verified offline (commands were run; totals as printed)

- Owly patches 0001 to 0012 apply in order with `patch -p1` to a pristine
  `git archive` of upstream commit 6f2e8ea: no fuzz, offset or reject, and the result is
  identical to `~/Work/airdrop-work/owly`.
- Kernel patches 0001, 0002 (the `.draft` file), 0003 to 0014 and
  `buildkit/gen4m-buildfix-pkt-cookie.patch` apply to the pristine gen4m copy with no
  fuzz or reject, identical to `buildenv/kernel-next/gen4m`. `SHA256SUMS` in
  `out/kernel-next-awdl` verifies; the patch copies there match the repo patches.
  Both candidate modules were built and checked by their authors (vermagic, 390 of 390
  version entries in both tables, no import missing from the stock module); I
  re-verified the hashes, not the builds.
- `cargo test --offline` in `addons/airdrop/airdropd`: 6 passed, 0 failed.
  Release musl aarch64 build finished; debug build has no warnings.
- Owly crates (`-p owly-airdrop -p owly-awdl -p owly-radio`): owly-airdrop lib 86 and
  vectors 5 passed; owly-awdl lib 35, driver 5, node 20, simulation 5 passed;
  owly-radio lib 42, hwsim 1, injection 19, replay 6 passed. `tests/native` and
  `tests/rtnl` fail here with `unshare: write failed /proc/self/uid_map: Operation not
  permitted` (unprivileged user namespaces disabled on this PC), so socket-level
  loopback and namespace tests did not run.
- sfdk full build of all targets (library, daemon, CLI, UI, share plugin, tests)
  succeeds; both test executables run under qemu: `test_airdroptransport` 23 passed,
  0 failed; `test_transportmanager` 8 passed, 0 failed; ctest 2 of 2. The new
  `ui/translations/media-share.ts` parses as XML.
- Host test for the kernel TX batch validator, rate map and channel whitelist with
  ASan and UBSan passes (author and reviewer ran it).

### Not verified (compiled or read only)

- QML changes (hint label, "Finishing" state, cover text): no linter or renderer here.
- Every kernel behaviour: session watchdog, RX record writer and ring lock, TX batch
  rate, off-channel state machine. The finding that injected frames leave at the BSS
  lowest basic rate is from source reading, not an on-air capture.
- Shared presence, mDNS `set_burst`, `announce_now`, `discover_retrying` on a real
  socket; the iPad hypotheses; anything about iOS behaviour.
- Add-on behaviour: send-time announce slowdown, stall watchdog, quick Send return,
  Probe state handling, peer refresh after long sends, temp directory change.

### What changed

- Add-on: BLE registration off the Send path; send sizing off the actor; 45 s stall
  watchdog; Probe no longer sees its own session as busy; start failure resets state;
  peers refreshed after a long send; announce burst slowed during a send. Integration
  change: the slowdown now uses owly's `Registration::set_burst` (patch 0012) instead of
  dropping the registration, so no mDNS goodbye is sent. The unit file now sets
  `TMPDIR` to the state directory (`ExecStartPre` creates it) so the upload spool is
  not in a possibly RAM-backed `/tmp`.
- App: probe blips no longer stop a transfer (Degraded hold until sessions end);
  asynchronous D-Bus backend with timeouts and orphan cancel; bounded wait for Stop at
  daemon shutdown; channel hint and "Finishing" state in the UI.
- Radio: opt-in `presence = "shared"` (owly 0011); default Fixed.
- Diagnostics: owly 0012 and `docs/airdrop-ipad-diagnosis.md`; correction: the iPad did
  become a valid peer twice, 36 s apart, so "never valid" was wrong.
- Kernel: patches 0011 to 0014 (`docs/airdrop-kernel-next.md`). One review reverted the
  real RSSI in record 0xa001 so unchanged user space keeps its current discovery range.

### Needs the owner

Run `docs/airdrop-addon-device-test-plan.md` in order. Decisions are listed in the
final summary of this session: Shared option, kernel-next stages, TMPDIR change,
how far to take the iPad work, and the missing user-space support for subcommand 94.

### Known residual risks

- Kernel 0012 switches the monitor off if no process has `/dev/fw_log_ics` open for
  15 s or the association changes; the current daemon is not told. Stage 0 of the
  kernel test plan checks this with unchanged user space.
- Subcommands 90/91 report success when the driver drops a frame for lack of command
  descriptors, so the "radio full 0" counter cannot see such drops.
- A Probe is still a synchronous 3 s D-Bus call from the daemon's event loop (cached
  2 s, last good answer kept on timeout).
- The `build-0011-0013.log` and `build-0011-0014.log` files in `out/kernel-next-awdl`
  have the same size; check them if you rely on the logs rather than the hashes.

## 2026-11-12 independent verification pass (offline only, nothing run on the phone)

A second pass re-ran the checks above from scratch and read the riskiest code. No ssh,
deploy, module load or reboot. Nothing below is device-verified.

Re-run, with results:

- Owly 0001 to 0012 on a fresh `git archive` of 6f2e8ea: no fuzz, offset or reject;
  `diff -r` against `~/Work/airdrop-work/owly` is empty.
- Kernel 0001 to 0014 plus the build fix on a fresh `git archive` of 4f82616: no fuzz,
  offset or reject; identical to `buildenv/kernel-next/gen4m` (only the generated
  `Kbuild.6858` differs). `sha256sum -c SHA256SUMS` OK; the patch copies there equal
  the repo files; `wlan_awdl_next_0011-0014.ko` is byte-identical to the module in
  the build tree. All four `.ko` files: expected vermagic, 390 entries and 0 mismatches
  in both version tables, 404 undefined symbols, none missing from `stock.ko`.
  The 0011-0013 module's source state cannot be re-derived (the tree now has 0014).
- Kernel helper host test: `fuzz: 300000 payloads, 143335 accepted`, all checks pass.
- Owly crate tests: same totals as above; `tests/native` and `tests/rtnl` fail only
  with the `unshare ... uid_map: Operation not permitted` message.
- Clean sfdk build in a new build directory (50 objects compiled), then tests.

Defects found and fixed in this pass (each with a test where one was possible):

- App: AirDrop switched off while it was still starting stayed running, because
  nothing re-evaluated the protocol when the start was confirmed
  (`TransportManager`, two new tests). Daemon shutdown now also waits (same 8 s
  bound) for a start in progress so the Stop can follow it.
- App: after the add-on died mid-session and was restarted by systemd/D-Bus
  activation, the fresh Probe said "available" and the protocol stayed "running"
  on a dead session. The transport now reports the loss to the manager once, so it
  is stopped and started again (`addonLossIsTakenDownEvenIfProbeRecovers`).
- Add-on: `SetReceive(false)` dropped the receiver without ending pending or
  running incoming sessions; they now end `cancelled`. A rejected offer can no
  longer get a second terminal event.
- Add-on: stopping while the BLE advert was being registered aborted the task
  between "adapter powered on" and the reply, which could leave Bluetooth on. The
  registration now always finishes and an unwanted advert is dropped (unregistered,
  power restored).
- Add-on: a Probe that overlapped the add-on's own Start could report `radio-busy`.
  The session state is now read again after owlyd's answer.

- Kernel 0014: a cancelled off-channel visit could leave TX to the AP stopped when a
  scan had been queued during the visit (Wi-Fi connected but no data until the next
  reassociation). Patch and tree fixed, `wlan_awdl_next_0011-0014` rebuilt (clean-room
  apply still identical, vermagic and 390/390 version entries unchanged, no new
  import), `SHA256SUMS`, `build-metadata.txt` and the hashes in `BUILD.md` and the
  device test plan updated. The fix was read by one reviewer only and never run.
  Kernel 0012 and the rest of 0014 were read against the patched tree: locking,
  teardown order and input validation look right; smaller findings are in
  `docs/airdrop-kernel-next.md` and the stage notes of `TEST-PLAN.md`.

Totals after the fixes: add-on `cargo test --offline` 6 passed; musl release build
without warnings (binary SHA-256 changes with every rebuild; record it before a
deploy); `test_airdroptransport` 24 passed, `test_transportmanager` 10 passed, ctest
2 of 2. The add-on fixes have no unit test (they need D-Bus, BlueZ and owlyd).

Still open, found by reading (not fixed, owner decision or device needed):

- The add-on does not notice a lost radio link (owlyd ending the lease on a channel
  change, or kernel 0012 switching the monitor off). It stays `running` with no RX
  until AirDrop is toggled.
- The add-on does not watch its client. If `media-shared` is killed, or exits while
  a Start is slower than the 8 s shutdown wait, the radio session stays up until
  the app is started again with AirDrop enabled and then disabled, or the service
  is stopped.
- D-Bus calls from the add-on to owlyd have no timeout; a hung (not dead) owlyd
  blocks the add-on's actor, including Stop.
- Cancel of an already accepted incoming transfer is ignored by the add-on.
- A send task that panics would leave its session unsettled (no panic path was
  found in the add-on's own code).

## 2026-11-12 (afternoon) - transmit rate, rate adaptation, progress ring (device-verified on the phone)

Verified on the phone with the owner at the Mac (Mac in Everyone mode, one Mac only; no iPad/iPhone result):
- **Mac progress ring:** the `/Upload` header `TotalBytes: 0` left the Mac without a total, so its ring jumped (about
  20% then 100%). Sending the uncompressed total fixes it (owly 0013; the add-on sends it by default,
  `AIRDROPD_NO_TOTAL_BYTES=1` restores 0). gzip with `TotalBytes` 0 did not fix it; DVZip with the total did.
- **Baseline before the rate work** (random data, DVZip): 72 KB in about 1-2 s; 5 MiB in 23-25 s; 25 MiB in 110-120 s
  (about 220 KB/s). The phone-side progress counter was smooth; the ring problem was the missing total.
- **Transmit rate** (kernel patch 0011 TX_BATCH plus owly 0014; needs the candidate driver 0011-0013 loaded):
  5 MiB at fixed rates: OFDM 24 Mbit/s 8-14 s; 36 14 s; 54 18 s; 18 31 s; HT MCS2 11 s; MCS4 12 s; MCS7 6 s. Single runs,
  noisy. 25 MiB at fixed 24 Mbit/s: 67 s.
- **Rate adaptation** (owly 0015, default on for the MediaTek backend, `tx_rate` pins a rate): 25 MiB in 43 s, then 33 s
  (about 790 KB/s). It moved 24 Mbit/s -> MCS4 and rejected MCS7 (no gain on this link). First version got stuck on a
  plateau (only probed MCS3); the ladder is now [OFDM 24, MCS4, MCS7].
- Everything above was measured on one Mac, one AP channel (149), a few runs per setting.

Phone state at the end of this session: candidate driver 0011-0013 (`b2fc2ab0...`) LOADED IN MEMORY ONLY; the on-disk
driver and the rollback target are the previous permanent one (`1895f7c1...`), so a reboot returns to the old driver and
the backend falls back to vendor 91 (old rate). Installed: owlyd with adaptation (`2c603515...`), add-on `a515a269...`,
app RPM from the Gate A deployment. Backups: `/var/lib/mediashare-airdrop-install/stage3-*`. After a reboot the USB network
interface name on the host changes; reach the phone with a SO_BINDTODEVICE proxy on the new `enx...` interface.

Backlog (low priority, owner decision 2026-11-12): sending to the Mac shows two requests, the first cancelled
immediately. The phone logs show one `/Ask` (one transfer ID, one long-lived connection) preceded by one or two short
`/Discover` connections that the Mac leaves in FIN-WAIT-2; the cause is not found. Not investigated further.
Next: install the candidate driver permanently (guarded boot), router channel 44 test, iPad/iPhone diagnosis.

2026-11-12, AirDrop receive progress and sizes (unit-tested only, not run on the phone): an iPad sent a 1.89 MB PNG and
the app showed no progress and a history size of 0, because the iPad's `/Ask` carried no usable FileSize and owly emitted
no progress while `/Upload` arrived. Changes: owly 0016 adds `ReceiverEvent::Progress` (archive bytes read, Content-Length
as total); the add-on forwards it as `Progress`, scales it when the offer size is known, reports archive bytes against
Content-Length when it is not, reports the saved files' real size at the end, and chowns saved files to the save dir's
owner (they were root:root). The app uses the first `total > 0` as the session total when the offered sizes were unknown.
Not verified on hardware: the real iPad behaviour (whether Content-Length is present), the chown on the device, and the
look of the UI with a total taken from archive bytes. Needs the new add-on binary and a rebuilt app RPM.
