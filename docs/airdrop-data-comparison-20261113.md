# Ordinary data versus ping: prepared comparison

**Latest approved repeat: FAIL with ordinary-data duplication.** The readiness
wait succeeded and monitoring started. UDP reply26 reached the phone16 times
although the PC echoed it once. The test stopped on partial-A-MSDU receive
warnings before its planned scan. Original services/router recovered. This is
no longer explainable as an ICMP-only anomaly; see the r2 results below.

13 November2026. **One approved comparison attempt completed. Normal Wi-Fi
control passed; monitor Start was refused during an online scan.** Original
services and normal Wi-Fi were restored. The subsequent readiness-checked repeat ran and failed on ordinary UDP
duplication; original services were restored again.
No Mac is required; an Apple device may remain visible in AirDrop, but this test
makes no claim about its discovery or file transfers.

## What it distinguishes

The saved trace confirms one duplicate ping reply but lacks the RX metadata
needed to prove the exact duplicate-delivery branch. Stock ICMP has a no-drop
exception. The new probe adds ordinary IPv4 UDP, using512-byte numbered packets
on ports41494/41495. `mgmt/stats.c:442–503` gives special UDP handling to DHCP/DNS;
these high UDP ports do not select those cases. That does not prove no other
special handling exists elsewhere in firmware/driver code.

Both UDP and ICMP target the same PC, currently192.168.31.239 on wlp0s20f3, over
the router LAN. USB192.168.2.16 is used only for control/log collection. The phone
UDP socket is explicitly bound to wlan0; ICMP also specifies wlan0. This avoids
accidentally measuring the USB control connection. The PC must stay connected
with this LAN address. A bind failure stops before the phone experiment launches;
no firewall rule is changed automatically.

The PC UDP responder echoes each sequence number once. It records duplicate
incoming requests but does not echo them again. Therefore a duplicate reply at
the phone cannot simply be a second responder echo of an uplink duplicate.
The token and full expected payload are checked in both directions. Each phase
has a separate responder/port so sequence counters can restart at0. Responders
accept one token-bound peer each, process at most10000 datagrams, and expire
within180s. They do not accept commands or transfer files.

A clean UDP result and duplicate ICMP result would support a protocol-specific
explanation, not prove the exact stock no-drop branch executed. Duplicated UDP
would establish that the issue also affects this ordinary-data test; it would
not identify router versus firmware versus host filtering by itself. The PC is
also on Wi-Fi, so the experiment measures the routed path, not phone-only delay.

## Concrete experiment

Preconditions: finish transfers, close Media Share, keep the phone associated to
router36/80MHz; leave both phone and PC Wi-Fi connected. USB must be allowed.
The controller checks the same0018 module/build ID and installed program/config
hashes as the prior trial, requires idle services/radio roles/no ICS reader, and
refuses a pre-existing temporary override. No root src/, ui/ or share-plugin/
changes, permanent installation, driver change, reboot or Wi-Fi toggle.

1. **Normal Wi-Fi control:** original services stay idle. Send300 numbered UDP
   requests at5Hz plus60 ordinary ICMP probes to the PC. Allow a two-second UDP
   receive drain. Record loss, duplicate requests/replies, invalid payloads,
   reordering, send/receive errors and p50/p95/max reply delay. A failed control
   stops the comparison before the candidate monitor is started.
2. **Monitor plus scan:** temporarily run the same scan-recovery add-on candidate
   SHA304a5458… with the installed owlyd/kernel. Repeat the identical traffic;
   request one ConnMan scan about10s in. Check session, router and RF recovery
   bounds throughout. No file transfer or raw frame injection.
3. **Recovery:** stop the temporary session, prove roles inactive/no reader, remove
   only this test's ExecStart override, restore original services and check idle
   state, original hashes, router association and gateway3/3. If ownership remains
   uncertain, do not restart services. Report failure and do not reboot/reload.

Each window lasts about62s plus setup/cleanup. This is low-rate integrity and
latency measurement, not throughput or long-term stability validation.

### Exact gates and warning policy

Both windows require zero UDP loss, duplicate replies, invalid payloads and
socket errors, and60/60 ICMP replies without duplicates. PC duplicate-request
counts are a separate failure indicator even if the phone receives one reply;
review both server logs, not just the controller exit code. Reordering is recorded
separately. Missing replies have unavailable latency, never zero latency. No new
arbitrary latency threshold is introduced; compare the recorded distributions.

A socket duplicate detected in a running window stops that window. Loss and other
client counters are finalized by the bounded probe; a failed client prevents
progression. Link/session/query failures and changed RF geometry stop the case;
a monitor gap must recover within the existing15s external bound, accounting for
five-second detection plus the candidate's10s recovery limit. The candidate itself
still refuses unsafe snapshots, pending ownership and prolonged recovery.

Record exactly the previously reviewed RX disposal, timer and wake-statistics
messages and the exact RF disable-pending -16/OID10003 messages used in the prior
trial. **New policy requiring approval:** also record exactly
`scanSetRequestChannel:(SCN WARN) No channel to scan, set to full scan`.
The source chooses SCAN_CHANNEL_FULL when the derived channel list is empty
(`mgmt/scan.c:629–634,692–698`); it is not an assert. Similar text, appended text
or another warning remains a failure. Raw logs and the original strict-warning
failure record are retained. Neither these records nor a successful recovery
waive packet duplication/loss. Any other new warning/error or firmware fault
fails the test. Assert/reset/panic or failed recovery ends further testing.

## PC verification and artifacts

Sources:
`addons/airdrop/tools/awdl-data-probe.c`, `awdl-data-echo.py`,
`run-awdl-data-comparison.py` and their two `tests/test_data_*.py` files.

Initial trial artifacts: `scratchpad/out/awdl-data-comparison-20261113` contains the
static AArch64 probe, verified existing add-on candidate, frozen controller,
per-file hashes and token/config. The first PC-only build was preserved in
`awdl-data-comparison-initial-20261113` before improving missing-latency reporting;
it was never staged. The readiness-checked repeat bundle is
`scratchpad/out/awdl-data-comparison-ready-20261113`; it uses the same phone helper,
add-on and kernel with a fresh token/stage.

Eleven PC checks now pass, including real loopback traffic with deliberately missing,
duplicated, corrupt and reordered responses; repeated-request suppression;
invalid bounds; missing latency; failed-control admission; exact warning matching;
cleanup refusing service restart with radio ownership still retained, and the
bounded readiness wait (including timeout, existing ownership and wrong geometry).
The probe compiles with Wall/Wextra/Werror for both PC and static AArch64.
Shell syntax and bundle hashes pass. The new readiness wait itself is not
hardware-verified; first-trial observations are recorded below. Larger TCP/file transfers and exact RX branch identification remain
unverified.

## Commands after approval

From the repository root, using the established USB-bound strict-host SSH helper
(phone192.168.2.16, interface enx3a3fafa6fbc0):

```sh
# Offline; does not access the phone:
python3 addons/airdrop/tools/run-awdl-data-comparison.py --check
# Only with explicit approval for staging and this comparison:
python3 addons/airdrop/tools/run-awdl-data-comparison.py --phase stage --approved
python3 addons/airdrop/tools/run-awdl-data-comparison.py --phase run --approved
# After phone cleanup/exit is recorded:
python3 addons/airdrop/tools/run-awdl-data-comparison.py --phase collect --approved
```

The proposed repeat stage is `/opt/awdl-data-comparison-20261113-r2`, one-shot.
The used r1 stage is preserved and must not be relaunched. Do not remove its launch
marker or repeat a used experiment. The controller runs locally through a lost
USB connection and retains `/opt/.../controller.log`, `exit`, per-window ping/
UDP output, RF samples, scan result, diagnostics and journals. PC run evidence
retains both responder logs. Wait for their finite expiry/summary before final
interpretation; no responder is installed as a persistent service.

| Result | Status |
|---|---|
| PC protocol/controller checks | PASS11/11 for readiness-checked repeat |
| Static phone helper build | PASS |
| Normal Wi-Fi ICMP/UDP control | PASS:60/60 ICMP,300/300 UDP, no loss or duplicates |
| Monitor/scan ICMP/UDP comparison | r1 Start refused; r2 started, then FAILED on UDP duplication/RX warnings before scan |
| Server duplicate-request counts | r2 control300 and monitor28 requests, zero duplicate requests; responder echoed reply26 only once |
| Original services/radio/router restored | PASS:SAFE1/RECOVERY0, original hashes, both idle, router36, gateway3/3 |

No full comparison/stability PASS or permanent upgrade is claimed. The original
working setup is restored; the readiness-checked repeat has not run.


## Recorded attempt — 13 November, approximately22:20–22:21 EET

The owner explicitly approved one temporary staging and comparison with the
reviewed scan-fallback warning policy. The normal-control window completed:

| Metric | UDP to PC | ICMP to PC |
|---|---:|---:|
| Sent / unique replies |300/300|60/60|
| Loss / duplicates / invalid payloads |0/0/0|0/0/not applicable|
| p50 reply delay |41.222ms|27.242ms|
| p95 reply delay |215.673ms|207.978ms|
| Maximum reply delay |235.079ms|263.026ms|

No socket errors or UDP reordering occurred. The PC responder received/validated/
echoed exactly300 requests with zero duplicate requests, invalid or foreign
packets. Both finite responders later exited normally; the monitor responder
received0 requests. The high idle-path delays demonstrate that the earlier245ms
peak cannot alone be attributed to monitoring. Different endpoints/run conditions
prevent a stronger causal comparison.

After `NORMAL_WIFI_CONTROL_COMPLETE`, the controller temporarily started the
candidate. Its Start failed safely with `RF monitor busy or not on tested36/80MHz
geometry`; monitoring traffic never started. The driver trace shows NORMAL_TR →
ONLINE_SCAN at27000.168539 and back to NORMAL_TR at27004.668609, a4.500s scan.
The attempted Start at20:21:13UTC falls in that observed interval; its read-only
status snapshot was invalid. No unsafe RF enable was forced or retried.

The controller returned CASE_EXIT1/SAFE1/RECOVERY0 and restored the original
programs/services without reboot. Final gateway3/3 at13.352/13.958/14.512ms and
read-only verification20:22:26UTC confirmed both service API states idle, no
temporary override, unchanged installed hashes and router36 association. No
firmware assert/reset was observed. The first progress report incorrectly called
the control a failure before full collection; this was corrected when the
NORMAL_WIFI_CONTROL_COMPLETE marker and Start error were inspected.

Evidence under `scratchpad/out/`:
`awdl-data-comparison-stage-20261113T202000Z`,
`awdl-data-comparison-run-20261113T202007Z` (both final server summaries),
`awdl-data-comparison-collect-20261113T202128Z` (phone archive, original runner,
result.json and final read-only snapshot).

### Controller-only readiness fix for a proposed repeat

The next controller waits at most8s for an inactive, non-pending, tested36/80MHz
snapshot before calling Start once. It only queries during the wait; it neither
renews a retained role nor bypasses station/firmware validation. Existing ownership,
pending cleanup, query failure or a valid incompatible geometry stops immediately.
Persistent invalid context times out. A scan can still begin between readiness
and Start; the add-on must continue to refuse that race. No automatic second Start
or extended recovery deadline was introduced.

This fixes the demonstrated controller admission timing, not the underlying scan
schedule. Same helper/add-on/kernel, same two traffic windows, same warning and
packet gates. The source and frozen controller are in the readiness bundle. Five
readiness scenarios (success after transient busy, timeout, owned, pending,
wrong-channel) are covered by the new test; total11 host tests pass. No new radio
experiment, staging, permanent update or reboot has run since this preparation.
A fresh approval is required for the repeat.


## Readiness-checked repeat — 13 November, approximately23:35–23:36 EET

Owner approved one repeat with the same programs, kernel and stop rules. The
fresh r2 controller/stage was used once; no automatic repeat or policy change
followed. The normal Wi-Fi control again passed300/300 UDP and60/60 ping replies
with zero loss/duplicates/invalid payloads, socket errors or UDP reordering. UDP
p50/p95/max was44.108/216.545/255.588ms; ICMP min/mean/max was
3.121/68.154/215.138ms. PC control responder:300 valid requests,300 echoes,
zero duplicate requests, invalid or foreign packets.

The online scan ended at kernel timestamp31518.139813; op6 enabled at31518.770145
with the tested36/80MHz snapshot. The readiness marker and initial/periodic live
queries confirm that the start-readiness fix worked in this run. The monitor
measurement then failed after roughly six seconds, before its explicit scan
trigger; `visit/scan.txt` was never created. No new AIS scan transition appears
between the observed monitor enable and the duplicate episode in the saved log.
This rules out the *planned* scan as the event's cause; it does not establish
complete firmware behavior between sampled observations.

### Verified ordinary-data duplication

The phone logged37 validated UDP reply events for22 distinct sequence numbers.
Seq26 appears16 times: one first reply followed by15 duplicates. Each passed the
probe's full512-byte expected token/payload comparison. The PC responder logged
seq26 once and echoed it once; its complete monitor summary is28 valid requests,
28 echoes, zero duplicate requests, invalid or foreign packets. Therefore the
application responder did not create these repeated echoes, and the fault is
not limited to ping's special packet handling. The network/firmware/host RX
mechanism causing repeat delivery remains unproven.

The monitor UDP client was terminated during cleanup before its final summary.
Do not call its unobserved replies permanently lost or infer a final loss rate
from the partial trace. The six captured monitor ICMP requests all got replies,
without a logged ICMP duplicate, maximum403.804ms; this shorter interrupted sample
is not a completed comparison or a latency/stability pass.

### Receive-window evidence, not a warning waiver

The final raw trace has ten `qmDetectPartialAmsdu` warning events for Wi-Fi
SN2782, reporting `dropped=1` through10 and `pull back WinStart 2783`. The first
periodic policy check saw the first six; subsequent events remain in the final
raw capture. These are counter values, not ten independently proven lost UDP
packets; do not sum them as loss.

Source `nic/que_mgt.c:5002–5027` checks same-SN/drop/pop-out counts and moves the
receive window back one position. Its caller at5087–5092 then recalculates the
window before insertion. The warnings directly establish that this stock
partial-A-MSDU handling executed. They do not contain a flow identifier/TID/RFB
identity tying SN2782 to UDP seq26, so exact causality remains an inference. This
is a stronger receive/reassembly lead than the ICMP-only hypothesis, but not
justification to change aggregation or deduplication blindly. The actual UDP
duplicates independently fail the test even if the warning were reclassified.

### Recovery and evidence

Cleanup returned CASE_EXIT1/SAFE1/RECOVERY0, gateway3/3 at
4.583/9.473/13.005ms min/mean/max. A final read-only check21:38:23UTC confirmed
both API states idle, the override absent, original installed program/config/
driver hashes and router36 association retained. All roles inactive/no reader
were checked by cleanup. No firmware assert/reset was observed. Both bounded PC
responders expired, their final summaries were collected, and neither UDP port
remained listening. No permanent installation, driver change, reboot or transfer.

Evidence under `scratchpad/out/`:
`awdl-data-comparison-stage-20261113T213507Z`,
`awdl-data-comparison-run-20261113T213515Z`,
`awdl-data-comparison-collect-20261113T213650Z`.
The latter contains `analyze-repeat.py` with reproducible correlation/assertions,
`result.json`, source excerpt/hash, complete phone archive and final read-only
snapshot. Both original stage markers are preserved; neither may be relaunched.

Next priority is identifying why ordinary frames are delivered repeatedly under
monitoring, using the partial-A-MSDU/reorder branch as a lead. Do not broaden the
warning allowlist or label connected mode stable. Existing metadata is missing
TID, retry/format, RFB identity and final indication/drop linkage for these data
packets; decide the smallest bounded diagnostic before proposing another phone
experiment. No further test, installation or reboot is approved by this result.
