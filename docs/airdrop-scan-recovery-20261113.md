# Connected scan recovery candidate

2026-11-13. **One approved temporary phone run completed and restored the original
services.** One monitor recovery was observed, but the two-minute stability test
stopped early on an unapproved scan warning. One duplicate router reply was also
observed. Candidate is not permanently installed. See recorded results below.

## Root cause and change

The non-Mac batch verified op6's current snapshot becoming invalid and disable
remaining pending during a connected session. An explicit ConnMan scan also
ended the RF role. The kernel intentionally refuses unsafe snapshots and retains
pending ownership; disabling that guard would be unsafe. The add-on previously
required a live role at every five-second poll and immediately ended the session
when the role withdrew.

`addons/airdrop/airdropd/0003-bounded-scan-recovery.patch` changes only the add-on.
While its existing owly lease remains owned, the add-on waits for kernel pending
cleanup, then can reacquire op6 after an inactive, valid36/80MHz snapshot returns.
It never refreshes an active expired/pending/invalid role; it waits for the kernel
to withdraw it. A valid changed channel/width or incompatible active format fails
closed. Busy/EAGAIN admission races are bounded, not treated as successful enables.
Every request is confirmed by a fresh live-state query. Ten seconds after the
first observed failure, unresolved recovery ends the session; normal five-second
polling means detection itself can lag the actual interruption by up to a poll.

Stop clears the desired-running flag and recovery clock under the same mutex as
renewal. A queued renewal after Stop cannot recreate the role. The owly lease is
now checked before any renewal/reacquisition. No new detached lease, background
retry task, dependency or kernel operation was added. Legacy and standalone
monitor paths are unchanged. The existing RF-preserving opt-in controls this path.

This is recovery from a gap, not uninterrupted reception. API State remains
running during the bounded wait; logs explicitly say monitoring is paused and
whether it recovers. A driver refusal remains a refusal, not successful traffic.
This does not prove safe active handoff across a router/channel change.

## PC verification

Evidence: `scratchpad/out/awdl-scan-recovery-20261113`.

- Saved original renewal function fails the transient-scan regression as expected.
- All20 add-on unit tests pass, including pending→inactive→live recovery, timeout,
  busy admission, Stop cancellation, transport failure, and changed geometry before
  and after enable.
- Static AArch64 release build succeeds; SHA256
  `304a5458f5bc2cb8c877d1996c2db071a57b42dfe2b7d770c01561d7dc921d51`.
- Patch replays exactly from saved pre-change source.
- Two controller checks pass, including refusing an unapproved invocation and
  withholding service restart while the driver still owns the RF role.

No hardware benefit or stability PASS is claimed by these checks.

## Proposed single observed experiment

Finish transfers; close Media Share; keep the phone connected to router36.
On the Mac stop the sniffer, open Finder → AirDrop, enable Everyone and watch
JollaPhone2026 throughout the two-minute run. No file transfer.

After explicit approval, stage only the candidate and controller in a new folder,
then temporarily override the add-on's ExecStart. Existing owlyd and kernel0018
remain in use; `/usr/bin/mediashare-airdropd` is not overwritten. There is no
reboot, module loading or Wi-Fi disconnect in this experiment.

From the PC repository root, over the already established USB root connection
(phone192.168.2.16, USB interface `enx3a3fafa6fbc0`, strict host verification and
USB binding handled by the collector helper):

```sh
python3 addons/airdrop/tools/run-awdl-scan-recovery.py --check
# Only after owner approval for staging and this experiment:
python3 addons/airdrop/tools/run-awdl-scan-recovery.py --phase stage --approved
python3 addons/airdrop/tools/run-awdl-scan-recovery.py --phase run --approved
# After the phone-local controller has finished cleanup:
python3 addons/airdrop/tools/run-awdl-scan-recovery.py --phase collect --approved
```

The launch is one-shot; do not relaunch a used stage or remove its marker.
The controller continues locally if USB drops, logs under
`/opt/awdl-scan-recovery-20261113-r1`, and restores original services through its
exit trap. A separate repeat needs a fresh stage and approval.

It sends120 low-rate normal IP echoes to the gateway, explicitly requests one
ConnMan scan about10s in, and samples op6 plus session/router state. Each observed
monitor gap has a15s external limit (allowing five-second detection plus the10s
recovery contract). It requires zero loss/duplicates and no gap remaining at the
end. Record median/p95/max delay; a completion does not establish throughput or
long-term stability. Mac visibility and gap/reappearance are independent results.

This experiment records the exact previously classified RX/timer/wake texts and,
for the recovery investigation, the exact op6 disable-pending `error=-16` and OID
`ret(10003)` text. The latter has no command identity in the stock message, so it
is not proof every refusal belongs to monitoring. Keep the raw messages and strict
warning failure separate; do not call this a clean diagnostics PASS. An invalid
RF state beyond its grace, failed query, changed geometry, lost session/router,
packet loss, any other new warning/error or firmware assert/reset fails the test.
An assert/reset/panic or failed recovery stops further testing. Never reboot or
reload automatically.

Cleanup stops the candidate, requests op6 Stop, checks all roles inactive/no reader,
removes only this test's temporary override, starts original installed services
only if safe, and checks idle state, hashes, router link and gateway3/3. If radio
ownership remains uncertain, services stay stopped and the log reports failure.
No kernel/op93 legacy disable is substituted.

| Observation | Result |
|---|---|
| PC checks/build | PASS |
| Temporary stage / live run | Completed once; early stop, overall FAIL |
| Scan caused an observed monitor gap | YES; role became invalid/pending |
| Session stayed running and RF returned within bound | One recovery confirmed in5.006s by add-on logs; a second pending episode followed |
| Router120/120, loss/duplicates, latency | INCOMPLETE:23/23 unique, one duplicate, max245.348ms |
| Mac visibility through run | Owner reported appears/stays visible in the observed window; not a full two-minute observation |
| Original services/idle roles/router restored | PASS, SAFE=1/RECOVERY=0, both idle, original hashes and override removal checked |

Next if it passes: repeat the sustained connected target and Start/Stop race
checks. ICS feed cleanup on abrupt radio-program death and the unclassified
reconnect messages from the non-Mac batch remain separate work.


## Observed run — 13 November, approximately21:58 EET

Owner approved temporary staging and one two-minute test with the stated warning
policy. Phone stage `/opt/awdl-scan-recovery-20261113-r1` is preserved and must
not be relaunched. No reboot, module/program installation or Wi-Fi disconnection
occurred. The temporary add-on override was removed, original services restored.

PC evidence folders under `scratchpad/out/`:
`awdl-scan-recovery-stage-20261113T195748Z`,
`awdl-scan-recovery-run-20261113T195755Z`,
`awdl-scan-recovery-collect-20261113T195900Z`.
The collection contains the exact deployed controller/candidate, phone archive,
raw logs, queries, scan result, packet output, source excerpt and `result.json`.

The candidate logged pause at19:58:14.539997UTC and recovery at19:58:19.545907UTC,
5.006s later. Query samples cover live→invalid/pending→valid/pending→inactive;
while the controller sampled inactive at19:58:19, the candidate's subsequent
live confirmation logged its recovery. A later sample at19:58:21 is pending
again, so do not describe this as uninterrupted or sustained restored monitoring.
There was no kernel patch or bypass of its pending-disable guard.

The strict policy stopped on:
`scanSetRequestChannel:(SCN WARN) No channel to scan, set to full scan`.
Rechecked `mgmt/scan.c:629–634,692–698`: when its derived channel list is empty,
the stock code chooses SCAN_CHANNEL_FULL. It is not an assertion, nor proof the
scan failed. It was outside this run's allowlist, so stopping complied with the
approved policy. Recording it in a future experiment changes stop conditions and
requires new approval; no repeat was run.

Independent operational failure: echo seq22 arrived at89.826ms and again at
91.286ms `(DUP!)`. Both RX log entries have the same ICMP IPID/sequence. The cause
(router retransmission/firmware duplicate/host RX path) is not established by
these records. Do not waive duplicates or infer they are harmless. All23 unique
replies arrived; maximum delay245.348ms occurred at seq14. The120-probe objective
was not completed. Owner's positive Mac visibility report is useful but is not
proof of continuous frame delivery or a completed transfer.

Cleanup returned `CASE_EXIT=1 SAFE=1 RECOVERY=0`: all radio roles inactive,
ICS reader absent, original services active/idle, original hashes retained,
router association36 retained and gateway3/3 at10.981/15.496/24.348ms min/mean/max.
A final read-only check at19:59:58UTC reconfirmed both idle states, override absence
and the four original program/config/driver hashes. No firmware assert/reset was
observed. No new experiment or permanent update is authorized by this result.

Next: investigate duplicate delivery from the saved records and distinguish
repeated scan pauses from successful sustained reacquisition before claiming
stability. Any future retry must keep duplicates/packet loss as failures, retain
the finite recovery/geometry guards, and obtain approval for its exact policy.

[Offline duplicate analysis](airdrop-duplicate-analysis-20261113.md): socket duplicate
confirmed; stock ICMP no-drop exception is a plausible explanation, not a proven
executed cause. No RX/reorder change or further phone experiment was made.
