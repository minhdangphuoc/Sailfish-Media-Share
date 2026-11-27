# Connected channel 36 →44 visits: review and gated plan

**0017 active R1 capture reviewed:** six post-Stop/post-services replies each
transmitted once with zero retries, observed phone BAs64–65us (baseline-like).
The prior legacy control was20 retries/14.406ms. This supports RF preservation
but does not establish stability:407 RX warnings still fail the diagnostic gate,
and their frames remain unclassified. Next PC work is receive-path tracing;
no further phone test authorized. [Evidence and limits](airdrop-rf-r2-capture-analysis-20261113.md).

**Latest corrected R1:** one approved0017 op6 monitor-only retry became active
with saved/current36/80MHz geometry matching. RX warnings failed the diagnostic
gate. Op6 Stop acknowledged, roles/readers inactive, services/configuration
restored, immediate/post-services Wi-Fi3/3. No fresh firmware assert/reset found.
Mac capture comparison pending; no stability claim or further test authorized.
[Observed evidence](airdrop-preserve-rf-test-plan.md).

**R1 capture reviewed:** six recovery replies had zero captured retries and
first observed phone BAs64–65us; the earlier14ms transient did not recur in this
aborted-start control. This is recovery evidence, not proof the new monitor works.
[Capture findings and limits](airdrop-rf-r1-capture-analysis-20261113.md).

**Latest R1:** owner-approved monitor-only attempt failed the start gate during
an ONLINE_SCAN; no active op6 session/enable snapshot was observed. Failed command
reply was lost by the old controller; scan admission refusal is supported, not
an independently recovered Start error. Cleanup restored services/configuration,
roles/readers inactive, Wi-Fi3/3 immediately and after services. No completed RF
comparison or stability claim. Two controller reporting/status bugs are PC-fixed
and eleven tests pass; no repeat ran. [Evidence and corrected procedure](airdrop-preserve-rf-test-plan.md).

**Current 0017 B0 result:** owner-approved staging/guarded boot verified0017
loaded, working FIFO0015 restored on disk, guard disarmed, original services and
configuration restored, router36 Wi-Fi3/3. Op6 remains inactive with no pending
disable. Its first snapshot was invalid; a later read-only query validated the
negotiated80MHz tuple (primary36/SCO1/centre42). No op6 monitor experiment ran.
The next gate is a separately approved matched monitor-only capture; connected
stability remains unproven. [Results and limits](airdrop-preserve-rf-test-plan.md).

**Latest control:** monitor-only (visit permission0, no op4) reproduced the RX
warnings with zero channel events/counter change and Wi-Fi3/3 before/after.
Original services/configuration restored. The earlier V1r4 first-recovery2/3
remains a failure; cause is unresolved. Next priority is return/monitor teardown
and first-packet loss. [Evidence and comparison](airdrop-single-visit-controller.md).
No further radio experiment is authorized.

**Latest V1r4:** one nominal20ms visit produced fresh driver arrival/return44
indications13.37ms apart, but the overall gate FAILED on RX warnings and initial
gateway2/3. Later Wi-Fi recovered3/3 without a toggle. Both roles inactive,
original services restored. Independent on-air switching/visited-channel RX
remain unproven. The [monitor-only control](airdrop-single-visit-controller.md)
is PC-tested and awaits separate approval; repeated visits/discovery remain blocked.

Latest: approved HAL-only V1r3 stopped before SESSION on an8ms stock timer
warning; no channel visit ran. Services and router36 Wi-Fi3/3 recovered.
[Consolidated baseline audit and opt-in V1r4](airdrop-single-visit-controller.md)
are PC-tested; fresh policy/experiment approval is pending. Transfers are deferred.

2026-11-13. **V0 staging/guarded boot and post-boot health PASS. Both approved V1 attempts stopped before session; no visit ran. Further testing awaits diagnostic review.**
Candidate0016 is temporarily loaded; working FIFO7ddcaaff… is restored on disk,
original services/configuration are active, rollback disarmed, normal router36
Wi-Fi3/3. See the [controller runbook](airdrop-single-visit-controller.md) for
observed results and the corrected preflight matcher. The corrected retry restored services normally but stopped on an existing stock wake diagnostic; see the observed results before proposing further testing.

Goal: establish whether one bounded visit can leave router 36, reach 44 and return
without losing router traffic. This does not establish a usable AirDrop schedule.
A4 already showed intermittent peer continuity on Fixed on 36 despite successful
sampled gateway replies. Repeating unchanged Fixed on 36 is not the next experiment.

## PC target completed; device behavior unverified

Patch `0016-gen4m-awdl-offchannel-cancel-recovery.patch` applies after the
installed FIFO0015 source. It changes next-phase op4 recovery, not its wire
format or opt-in defaults. Failures remain owned and Stop returns failure;
after five fast retries it retries at1s intervals without forging idle.
The stock channel-release helper now allocates its abort before clearing
ownership flags. Expiry does not announce return while those flags remain
owned. AP TX is not restored while another channel request owns it.

Built module SHA256:
`b107d306a69f359c04230df66ca39ac9e3bd2e8214aaa1d83423d9e3ca412c55`;
build ID `8788487bc6fc0064ebdcc61af6cbf511d7cec598`. Expected vermagic,
both390-entry version tables0 mismatches/0 absent,404 imports versus stock404
and **zero new imports**. Existing kit modpost warnings remain; no touched-file
compiler warnings. Exact replay matches both changed source files.
The AIS release-order correction is shared with other ROC users, including0015;
normal success behavior is unchanged, but device memory-pressure behavior is untested.

The old source still reproduces the false-idle counterexample (exit2); fixed
source passes. Actual-source ASan/UBSan checks cover persistent/transient
cancel failures, abort allocation, natural expiry, late/foreign callbacks,
Stop, lease/reader loss, teardown, admission and failed withdrawal. Existing
0015 validators/FIFO regression checks still pass. Leak checking was disabled
under this host's tracing; no leak-sanitizer result is claimed.

`awdl-visit-capture` is a static AArch64 raw ICS collector, duration1–30s. It
checks setup/read/write failures, sends ICS OFF before close on ordinary exits
and SIGINT/SIGTERM, and refuses to overwrite output. Ten mocked syscall paths
and bounds pass ASan/UBSan. It issues **no vendor visit/monitor/injection command**;
opening/enabling ICS on the phone is still a separately approved radio action.
SIGKILL bypasses collector cleanup; use the short kernel session lease.

`decode-awdl-visit.py` is PC-only: strict framing, complete RX lengths, versions,
reserved fields and event bounds; bad/truncated/resynchronized evidence exits2.
Five parser tests include every split, bytewise input, max frame, optional
metadata and malformed cases. A saved capture decoded8 complete frames and
2 five-second channel events without parse errors.

**Important correction:** `0xa005` is also emitted by0015 standalone
(`awdlStIndicate`), not just0014. It has no cookie/role field. The decoder accepts
the valid20–5000ms union and marks `visit_dwell_eligible`; that flag does not
establish producer identity. V1 must verify op5 inactive, only one collector
and an explicitly flagged connected op2/op4 context, and match its exact
expected20ms dwell. Long standalone events must not pass the visit gate.
The production owly receiver is unchanged and still skips these records; no
live schedule or application integration is included.

Artifacts, source, test logs and manifest:
`scratchpad/out/awdl-offchannel-recovery-20261113`. This bundle is **PC-only**,
not staged/loaded/installed. Firmware physical return, RX/TX on44 and normal
Wi-Fi after a visit remain unverified. The one-shot controller is now host-checked;
fresh guarded-boot approval and successful device checks remain prerequisites to V1.
The working installed module remains7ddcaaff…; do not replace it without approval.

## Verified source findings

The historical findings below refer to the combined 0014+0015 FIFO source at
`/tmp/gen4m-awdl-scanqueue`. Its hashes and audit output are saved in
`scratchpad/out/awdl-offchannel-review-20261113`.

| Finding | Evidence and implication |
|---|---|
| Visit is opt-in | `gl_vendor.c:2348–2375`: vendor94 op2 flags bit0 must be set, repeated on renewals. Op4 remains inert otherwise. |
| Admission is conservative | `gl_vendor.c:1439–1488`: associated/keyed station in NORMAL_TR, no join/roam/channel/pending work; no second connected BSS/MLO; permitted different channel. Busy is a safe refusal, not a reason to bypass admission. |
| Limits | `gl_vendor.c:1339–1345,1653–1686`:6/44/149,20–250ms; home gap at least previous dwell and50ms. Watchdog deadline is request+dwell+150ms, not grant+dwell. |
|0015 callback compatibility | `gl_vendor.c:1398–1409` dispatches0015's distinct0x41575354 cookie first;0014 uses0x4157444c. Connected session start refuses active standalone (`1852`). These roles must remain mutually exclusive. |
| Return restores AP TX in host code | `gl_vendor.c:1384–1393,1537–1590`: expiry/cancel paths restore the matching AP station's TX permission. Firmware absence signalling, physical switch and return remain untested. |
| **Watchdog recovery blocker** | `gl_vendor.c:1602–1620`: after five failed cancel calls, helper marks idle and returns success without a successful cancel/confirmed return. The PC audit reproduced this with persistent allocation-failure responses while simulated AIS remained away. |
| STATUS alone is insufficient | `gl_vendor.c:2418–2445`: visit state reflects host bookkeeping, including the false-idle branch. SESSION stop can succeed while visit cancellation is still pending. Check return events, AIS/association and actual gateway traffic. |
| Reader gap | `owly-radio/src/ics.rs:IcsStream::feed` accepts 0xa001 and firmware snapshots, skipping 0xa004/0xa005. `icsdump.c:parse_stream` likewise lacks these decoders. Current app receiver must not be used for event-gated visit testing unchanged. |
| RX/TX on the visited channel is unknown | Monitor/session channel remains the home BSS channel (`gl_vendor.c:1859–1874`). Op4 does not reconfigure its monitor command for 44. Raw injection is not an event-gated visit scheduler (`2065–2070`). Only later captures can prove visited-channel RX/TX. |

Reproduce the audit **on the PC only**:

```bash
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/kernel/tests/audit-offchannel-cancel.py /tmp/gen4m-awdl-scanqueue
```

Current expected exit is2: `FAIL: actual cancel helper reports home after repeated
failed cancellations; simulated AIS still away`. Success/transient-failure cases
run first. The test extracts the actual helper and constants, compiles with
warnings-as-errors/UBSan and mocks kernel cancellation. It proves a control-flow
counterexample, not that the phone has encountered this failure. LeakSanitizer
could not run under this host's tracing; no leak-sanitizer result is claimed.

## Prerequisite status before any approval request

1. **PC FIX BUILT; DEVICE UNVERIFIED.** The original0014 false-home fix required: failed cancellation must retain ownership and
   report failure; an exhausted retry count must not claim normal Wi-Fi returned.
   Audit late grant/expiry, cancellation allocation failure, Stop, reader death,
   session expiry and teardown. Preserve matching AP-TX restoration and0015
   cookie/queue behavior. A fix changes existing op4 recovery, **outside the
   original immutable-op MVP scope**; do not silently fold it into0015.
2. **HOST TESTS PASS.** Actual-source tests cover those paths. The counterexample above must
   stop reproducing. Initial admission, regulatory/dwell/home-gap checks and
   failure returns must remain enforced. A model cannot certify firmware return.
3. **TOOLS BUILT; NOT DEVICE-TESTED.** Exclusive ICS collector and offline decoder are prepared with strict lengths,
   partial-record handling and explicit OFF-before-close. Record0xa005 events
   and0xa004 metadata/raw frames; never run an app ICS reader simultaneously.
   Keep monitor configured at home36 initially: changing it would be a separate
   experiment. No injection in the first visit.
4. If kernel source changes, build with
   [BUILD.md](../addons/airdrop/kernel/BUILD.md): expected vermagic, both version
   tables0 mismatches, zero imports absent from stock, exact patch replay and
   appropriate host checks. Record module/source/program hashes. **The fixed module and collector are built, but not staged or device-tested.** Existing installed0014 is not
   approved for the visit just because it is already present.
5. **PC CONTROLLER CHECKS PASS; DEVICE UNVERIFIED.** Publish an executable one-shot controller with unconditional cancel/Stop/
   reader cleanup, saved service/config state and timestamped evidence. Then
   request explicit staging/guarded-boot approval for the concrete candidate;
   only after normal Wi-Fi passes request approval for one visit.

The exact commands and approval boundaries are in the
[single-visit controller runbook](airdrop-single-visit-controller.md).
Ten host tests check the actual shell branches/helpers with mocked radio/services
and temporary files, including failed arm restoration, successful boot verification
restoring the working disk module, strict STATUS framing, one request/cleanup,
failed cancel/Stop, still-owned refusal to restart services and fresh natural-return
evidence. Five existing decoder tests also pass. No device result is claimed.

## Experiments, safest to riskiest — none authorized/run

Each stage needs separate approval and owner observation. Stop at a failed gate;
never advance automatically. Phone traffic/latency, BSSID/channel, loaded identity,
services and diagnostics are recorded before/after every stage. Keep router 36.

| Stage | Exact intended action | PASS and stop/recovery gate |
|---|---|---|
| V0 | Read-only USB inventory, current identity, STATUS and gateway baseline; check no hotspot/P2P/other radio owner. Then separately approved guarded boot if a fixed module is required. | Same expected installed/loaded candidate, normal association and gateway3/3 before any visit. Failed preflight means no radio session. |
| V1 | Exclusive collector; leased connected session, RX format 2/visit flag; **one 20 ms visit44**, no injection/daemon/application. No renewal loop or automatic retry. | Record arrival then natural return, visit idle, flag cleared after Stop, same router 36 and gateway3/3. A refusal is REFUSED, not firmware failure or PASS. Firmware assert/reset, missing return or failed normal traffic ends the stage. |
| V2-RX | Only after V1: one separately approved100ms visit, Mac native AirDrop enabled, collector active. | Fresh complete0xa004 frame with actual channel44 and identified Mac source, inside visit events. No frame means inconclusive RX, not permission to change monitor settings/repeat. |
| V2-TX | Separate approval: Mac sniffer44; one 100 ms visit and one small broadcast public action, sent locally only after arrival. | Exact frame from wlan0 on5220MHz in independent capture plus clean return/recovery. Host queue success is not an on-air pass. USB round trips are too variable for the injection timing; no host sleep-and-inject command. No unicast-ACK claim. |
| V3 | Only after normal-return/RX/TX gates: one visit with its local controller terminated after arrival to exercise independent watchdog. | Confirm physical/traffic return and stop reason; driver saying idle alone does not pass. A normal dwell expiry is recovery evidence but does not isolate watchdog execution. |
| V4 | Only after single-visit gates: separately planned repeated visits and AirDrop discovery; choose timing from measured grant/return latency and peer sequence. | No schedule is selected/implemented here. Track router loss, latency, refusals, peer continuity and cleanup before a later separately approved file transfer. |

The Mac setup depends on the gate. V1 needs no sniffer or sending. For V2-RX,
Finder→AirDrop with Everyone; record the current `ifconfig awdl0` address.
For V2-TX use the already-used [Mac sniffer procedure](airdrop-no-network-test-plan.md#e2-tx--mac-listens-on-44-one-public-action-from-wlan0):44/20MHz;
stop Finder/AWDL observation while its radio is sniffing. Do not send a file.

## Protocol reference for the future controller — not permission to execute

Using existing `/opt/awdl-mvp/vq wlan0 ce7 5e HEX`, complete vendor94 payloads are:

| Action | HEX | Meaning |
|---|---|---|
| STATUS | `03` |24-byte layout2 inside netlink attribute2 |
| Session | `0201030201` |op2, enable1,3 s lease, RX format 2, visit flag1 |
| First visit | `042c001400` |op4,44,reserved0,20ms little-endian |
| Explicit return | `042c000000` |op4,44,reserved0,dwell0 |
| Session Stop | `0200000100` |op2,disable,lease0,format1,flags0 |

No session renewal is necessary for V1; a stalled controller must not extend it.
The session watchdog runs every1s and the no-reader grace is 15 s, so reader loss
alone is **not** a short monitor-cleanup guarantee. Keep the short nonrenewed lease.
STATUS byte 5 remains home36 during a visit; use visit-state byte 12/channel 13 and
flag 14.0xa005 body is version 1/event/channel/band/dwell/reserved/boottime;
events1/2/3 mean arrival/normal return/cancel. Events are host indications, not
independent on-air proof.0xa004 has version 2, actual RX channel at byte3 and
boottime at8–15. Do not mistake netlink headers for these payload offsets.

## Cleanup and recovery contract

The future controller must request return, Stop the leased session, confirm
visit/session inactive, switch ICS OFF and close its only reader, remove only
its temporary overrides, and restore the exact saved working services/config.
If return/cancel fails, report failure and preserve outstanding ownership; do
not overwrite it with “home”. Send no further visit or injection command.

After return, require router association on 36 and real gateway replies. If
association remains but replies stop, AP TX restoration has not been established:
stop, capture logs, and have the owner toggle Wi-Fi once as the observed recovery
step. If normal Wi-Fi does not return, stop and use the guarded rollback procedure
with its approved recovery action. No unapproved reboot, automated Wi-Fi toggle,
live rmmod/insmod, forced association or service restart outside test cleanup.

Guarded boot is mandatory for a changed module: follow
[kernel TEST-PLAN.md](../addons/airdrop/kernel/TEST-PLAN.md) and the
[guarded boot runbook](airdrop-no-network-test-plan.md#e1-r--guarded-boot-rollback-rehearsal-before-any-new-radio-mode).
Use a **fresh backup of the currently working FIFO module/programs/config** as
the rollback target; do not accidentally target the old original-driver backup.
Installation/reboot and each radio stage need explicit approval. No artifact is
ready for that approval until the PC blockers above are resolved.

| Stage | PC verified | Phone/Mac result to fill |
|---|---|---|
| Source/compatibility audit | DONE; false-home counterexample reproduced | Not a device test |
| Fixed cleanup + event collector/build checks | PC PASS,0016 bundle | Never device-tested |
| One-shot device controller | PC PASS,10 host tests | Guarded boot still needs approval |
| V0 current baseline/guarded boot | Stage/arm observed | PASS:0016 loaded,7dd disk fallback,guard disarmed,Wi-Fi3/3 |
| V1 one 20 ms visit | Corrected controller PC PASS | Both attempts stopped before SESSION. Corrected retry restored services automatically; Wi-Fi3/3. Existing HAL wake diagnostic blocks V1; no further test authorized |
| V2-RX / V2-TX | BLOCKED | channel/source/frame__ return__ recovery__ |
| V3 death/watchdog | BLOCKED | controller death__ watchdog vs natural expiry__ recovery__ |
| V4 discovery / later transfer | OUTSIDE THIS REVIEW | scope/approval and results pending |
