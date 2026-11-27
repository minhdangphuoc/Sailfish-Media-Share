# Receive A-MSDU comparison after the matched Mac capture

**Deferred by owner,15 November:** postpone the sniffer-dependent aggregation/stability comparison. This experiment was not approved and has not been staged or run. No further phone tests or changes are authorized by the deferral.0026 remains installed; its normal Wi-Fi and read-only runtime-query checks passed. Connected receive loss/duplicates remain unresolved; no stability PASS is claimed. Resume only on owner request, with the existing per-experiment approval rule.


Prepared15 November2026 (Helsinki). **Not run; new experiment approval required.**
Phone is now installed/loaded on0026 with original services and normal Wi-Fi.
The0024 control prototype is HELD and refuses execution: firmware can override
configured defaults. Use only the revised0025 control after separately approved
activation and a valid live runtime-policy snapshot.

## What the capture establishes

The supplied channel36/5180MHz capture covers the experiment. All673 phone
frames have valid FCS. It ends with a partial packet after the experiment;
positive packet evidence below is intact, but missing capture frames are not
proof that the AP never sent/retried. Source/hash and parsed evidence are in
`scratchpad/out/awdl-rxonly-aircapture-0024-20261114-r1`.

|Phase|AP frame / SN / CCMP PN|A-MSDU bit / bytes|Phone block ACK|Normal replies|
|---|---|---|---|---|
|Calibration|5756 /248 /286|set /1172|5757 acknowledges248|both inferred corresponding probes received|
|Monitoring|8679 /272 /312|set /1172|8680 acknowledges272|likely probes14/15 missing|
|Monitoring|10288 /282 /322|set /1172|10289 acknowledges282|likely probes23/24 missing|

All three ACKs appear86µs later by radiotap TSFT, so this case does not resemble
a missing phone ACK. Each missing-pair aggregate also has a matching60-byte
header/encrypted-prefix snapshot in a host-received firmware ICS record, at raw
MPDU offsets319692 and925168. These are receive observations, not decrypted UDP
contents. The exact probe pairing is inferred from timing, frame size and counts;
no encryption key was collected and payload contents were not verified.

The missing four replies are absent from the normal recognized-ingress trace.
This strongly points to monitor/receive aggregate delivery after radio reception,
but does not yet distinguish firmware deaggregation from an early host path.
The first pair precedes the logged background scan; the scan alone cannot
explain the whole loss. A separate duplicate problem remains: UDP20 was seen
three times and correctly delivered once, whereas ICMP4/IPID0xb55e/SSN279 reached
ping three times. Independent-packet fall-behind handling is a source lead,
not yet a proven call path or a reason to suppress all ICMP.

## Proposed control and its limits

Stock `priv_driver_set_amsdu_rx` in `os/linux/gl_wext_priv.c:15930` sets the
receive A-MSDU flags. `mgmt/cnm_mem.c:1397–1431` includes them in the station
firmware update. Existing vendor command0x2456 dispatches it. The stock setter needs no new
implementation, but0026 activation is required first for verified runtime
readback; no aggregation change is included in that activation. Setting the flag alone does not renegotiate
an existing peer/BA session. The test therefore reconnects the same router
before observation, then restores enabled defaults and reconnects afterward.
The Mac must verify whether A-MSDU negotiation/traffic actually changed.

Read-only GET_CFG returned0x1 for global/HT/VHT/HE settings. Those are configured
boot records, **not live mutable-RAM readback**; SET_AMSDU_RX does not rewrite
them. There has been no prior known setter use in this investigation. The revised
control also requires the live0026 query to verify every present runtime flag
is1 before mutation, and verifies exact1 after restoring. Configured records
alone never authorize the setting change. No persistent config
file is changed. A successful workaround could reduce Wi-Fi efficiency and
would still need loss/duplicate/scan/crash tests before permanent integration.

## Execution after separate approval

Finish transfers and close Media Share; phone stays initially connected to
CatchMelfYouCan, USB Developer networking allowed. Do not manually toggle Wi-Fi.
On Mac: Option-click Wi-Fi → Wireless Diagnostics → Window → Sniffer;
**channel36, width80MHz, Start before approval**, keep recording through both
reconnections and confirmed cleanup. Finder AirDrop is not needed.

Prepared revised bundle: `scratchpad/out/awdl-noamsdu-control-0026-20261115-r1`.
It requires0026's read-only GET_RX_AGG_POLICY. All present live fields must be
exactly1 before any mutation; unknown/mixed/overridden settings abort. Runtime0
is checked after disabling and reassociation, runtime1 after restoration and
reassociation. The earlier0024 prototype must not be staged.
USB uses the existing bound transport in `collect-awdl-readonly.py`, selecting
only the current enx interface; no Wi-Fi SSH fallback. The operator stages it
at `/opt/awdl-noamsdu-control-0026-20261115-r1`, verifies all manifests and helper
execute bits, and checks0024 identity, idle original services, router36 and3/3
baseline. The following are the exact phone-side commands the operator will run;
they must not be run before approval:

```sh
p=/opt/awdl-noamsdu-control-0026-20261115-r1
sh "$p/prepare.sh" prepare --approved
```

Preparation refuses existing recovery units, requires the four configured0x1
records, arms an independent90s systemd timer before any flag write, then sends
`SET_AMSDU_RX 0` through the existing vq vendor transport and reconnects the same
ConnMan service. An arming failure prevents mutation; a later preparation failure
starts recovery. After preparation passes, the PC starts finite ordinary echo
responders on41494/41495 with the fresh token in config, without TX timestamping.
Then:

```sh
p=/opt/awdl-noamsdu-control-0026-20261115-r1
rc=0
sh "$p/controller.sh" run --approved || rc=$?
systemctl start awdl-noamsdu-0026-r1-restore.service
# Proceed only after the recovery service succeeds.
test -e "$p/restored"
sh "$p/controller.sh" baseline --approved
# Release only the successfully completed recovery units.
systemctl stop awdl-noamsdu-0026-r1-restore.timer awdl-noamsdu-0026-r1-restore.service
exit "$rc"
```

Inner controller is the existing10-echo calibration then up-to10s/50UDP/10ICMP
RX-only trial. No full add-on, AWDL injection, requested scan or warning-policy
change; duplicate/loss, pending timer>16ms, context loss and firmware faults
still fail/stop. It always disables RF before closing the collector and restores
services. The existing kernel lease and native collector are bounded.

The independent recovery service restores SET_AMSDU_RX1, confirms all RF roles
off/no reader, refuses reassociation after new firmware faults, reconnects the
same router, and restores/checks original services and Wi-Fi. RemainAfterExit
prevents a completed restoration repeating when its timer fires. No module
rollback or automatic reboot. Live timer/reconnect behaviour is unverified;
seven lifecycle/fault tests, two runtime-gate tests, three RX-only and five policy
checks pass on PC.

If preparation or testing fails, retain evidence and verify recovery. If USB is
lost, recovery remains systemd-owned; reconnect USB to inspect it. Do not mark
cleanup complete without the restored marker and independent normal-Wi-Fi gate.
The explicit recovery command (covered only by this experiment's approval) is:

```sh
sh /opt/awdl-noamsdu-control-0026-20261115-r1/recover.sh recover --approved
```

A firmware assert/reset is a stop: the recovery script will not automatically
reassociate in that case. Save evidence and request owner-directed recovery;
no reboot without new approval. The90s service may restore/reconnect Wi-Fi if
user programs or the PC connection die; this behaviour is part of the approval.

After confirmed cleanup, stop/save the Mac capture. Verify actual A-MSDU
suppression and return-to-normal negotiation/traffic, rather than interpreting
GET_CFG or an ioctl ACK as proof. If the AP keeps sending aggregates, the control
is inconclusive. PASS requires effective negotiation control, zero packet
loss/duplicates, unchanged fault gates and full Wi-Fi/service recovery.

|Item|Result|
|---|---|
|PC lifecycle/runtime-gate/RX-only/policy checks|17 tests PASS|
|Driver/settings control source references|Verified on PC|
|Four configured RX A-MSDU boot records|Read-only phone0x1|
|New aggregation setting/reassociation|NOT RUN|
|Actual peer A-MSDU suppression|NEEDS PHONE + MAC|
|Data/duplicate comparison and restoration|NEEDS PHONE + MAC|


## Runtime query prerequisite and next boot gate

Final source review found `nicCfgChipPseRxQuota` can set the live global flag0
after configuration initialization (`nic/nic_cmd_event.c:3020–3023`). Consequently
configured0x1 is insufficient for restoration. The0024 prototype is held behind
an immediate refusal guard. Revised0025 control requires actual live fields all1;
any0, mixed, unknown or unsupported response aborts before mutation.

Candidate0026 moves GET_RX_AGG_POLICY and the existing SET_AMSDU_RX0/1
command into the compiled production table for stock vendor0x2456.0025 booted
with normal Wi-Fi but its getter registration was mistakenly debug-only and
returned unsupported. Compiled customer-table validation now fails0025 and
passes0026, including exact arity and0/1 setter bounds.
It returns version1, a compiled-field-presence mask, and the five actual runtime
flag values; absent HE/EHT fields return255. No settings change at boot and no firmware-command, radio-path or timer
implementation change. The existing setter becomes callable only by an explicit
command for the later approved control.4368 actual-source checks pass across feature variants,
bounds/null handling and read-only driver state. Existing RX/timer/wake checks
pass. Built candidate has expected vermagic, zero new imports/recorded CRC
mismatches and the same15 unversioned-import coverage gap. It is not a loss fix.

Separate approval is required for0026 installation and one reboot, followed by
normal driver/services/Wi-Fi verification and the read-only query twice. No Mac,
aggregation setting, monitor test or automatic rollback is part of that boot.
Only after a valid uniform1 runtime baseline and another explicit experiment
approval may the reconnecting aggregation comparison above run.

Query (read-only, after verified0026 activation):

```sh
/opt/awdl-mvp/vq wlan0 ce7 2456 4745545f52585f4147475f504f4c49435900
```

Bundle: `scratchpad/out/awdl-rx-policy-dispatch-0026-20261115`.
Prepared comparison: `scratchpad/out/awdl-noamsdu-control-0026-20261115-r1`.


Current activation status:0026 loaded/installed, original services idle and
router36 Wi-Fi3/3 (4.996–9.285ms). Two read-only queries agree:
`v=1 mask=15 rx=1 ht=1 vht=1 he=1 eht=255`. All present runtime flags are1.
No aggregation write/reassociation/experiment has run; fresh experiment approval
is required for the separately gated control.


0026 boot gate is complete. The next approval covers only the temporary control,
including its two reconnects and90s independent recovery start; no module change
or reboot. Recovery creates a marker which blocks late role starts, waits for
bounded reader exit, then rechecks every role inactive before reconnecting.
The17 PC checks pass after this hardening; live behavior remains unverified.
