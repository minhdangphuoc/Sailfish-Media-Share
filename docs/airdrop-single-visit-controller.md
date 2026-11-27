# Connected36: guarded boot and one visit44

2026-11-13. **V0 PASS. Both approved V1 attempts stopped before session enable; no visit ran. Further testing blocked pending diagnostic review.**
This implements the controls for [V0/V1](airdrop-connected-offchannel-test-plan.md),
not a scheduler or a stability claim. Router stays on36. No file sending or Mac
activity is needed. Do not use rmmod/insmod.

The PC controller is `addons/airdrop/tools/run-awdl-single-visit.py`; its phone
script is `awdl-single-visit.sh`. Ten host tests use temporary files and mocked
radio/services to exercise the actual shell branches/helpers. Candidate hashes,
shell syntax, strict STATUS framing, fresh natural-return evidence, one request,
cleanup failures, guard-arm failure and successful boot verification pass. Five
existing decoder tests also pass. These checks cannot verify firmware behavior.

Device preflight found no `timeout` command. The controller uses the existing
hash-checked vq binary's2s receive timeout and BusyBox ping's verified `-w10`
deadline instead; no utility is installed. The receive timeout applies per recv,
not a whole-process deadline. Kernel session expiry remains independent of it.

Every command below runs on the PC from this repository. USB SSH is bound to
`enx6a221463c26c` (current post-boot interface), root@192.168.2.16, with strict known-host checking. If that USB
interface changes, identify it read-only and replace `--usb`; do not fall back
to wireless SSH. `--approved` records prior owner approval, not permission itself.
No phase automatically advances to the next phase.

```bash
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-single-visit.py --check
```

## V0 — separate staging and guarded-boot approval

Finish transfers and close Media Share. Leave the phone connected to
CatchMelfYouCan on36. Approve staging plus one guarded boot, including the guard's
automatic recovery reboot if its five-minute timer expires. Then run:

```bash
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase stage --approved --usb enx6a221463c26c
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase boot --approved --usb enx6a221463c26c
```

Staging verifies the installed/loaded working identity, both working programs,
idle radio, inactive op2/op5, app closed, wlan0 as the only Wi-Fi interface,
same BSSID/channel36 and gateway3/3 without duplicates. Disconnected, unaddressed
P2P-client interfaces p2p0/p2p1 are allowed; active/addressed clients, AP types
and unknown interfaces are refused. It creates a new
`/opt/awdl-offchannel-0016`; an existing stage is refused, never overwritten.
It copies files under /opt only. Boot saves fresh working module/program/config/
guard files, enables the existing300s rollback guard, atomically replaces the
disk module and requests one reboot. It never uses `keep`. Failed preparation
attempts restoration immediately. Lost SSH is not evidence of a successful boot.

Unlock the phone and allow USB promptly. **Within five minutes of boot**, run
verification as part of that approved boot experiment:

```bash
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase verify --approved --usb enx6a221463c26c
```

Expected:0016 build ID8788487bc6fc0064ebdcc61af6cbf511d7cec598 loaded;
guard initially active. Verification stops the guard, whose ExecStop restores
working7ddcaaff… on disk, restores previous guard files/backup, and checks Wi-Fi3/3,
original services/programs and unchanged configuration. Candidate0016 remains
loaded; the next boot uses the working FIFO module. The candidate module SHA is
b107d306a69f359c04230df66ca39ac9e3bd2e8214aaa1d83423d9e3ca412c55.

Stop on wrong identity, firmware assert/reset, failed association or gateway.
Do not run V1. If the guard remains armed, allow its approved timed recovery;
if disarmed, collect evidence and obtain observed recovery approval. No automatic
Wi-Fi toggle or further reboot. Record `V0: identity__ disk fallback__ Wi-Fi3/3__ PASS/FAIL__`.

## V1 — separate approval after V0 PASS

Approve exactly one20ms visit44. Keep Wi-Fi connected on36 and Media Share closed.
No Mac is needed. The controller stops the two already-active AirDrop services,
verifies no other ICS reader, starts the5s collector, enables a nonrenewed3s
session and sends one op4 request. No injection, renewal or retry. The actions
and cleanup execute locally on the phone, independently of the USB connection.

```bash
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase visit --approved --usb enx6a221463c26c
# After local cleanup (normally a few seconds), retrieve read-only evidence:
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase collect --approved --usb enx6a221463c26c
```

A one-shot launch marker forbids repeats, including after refusal. Do not delete
it to retry. Cleanup attempts cancel then Stop, checks both roles inactive,
terminates/waits for the collector (ICS OFF), checks config and restores the
original active services. If ownership remains or config changed, services stay
stopped and `RECOVERY_REQUIRED` is recorded. Cleanup failures fail the stage.
SIGKILL bypasses shell cleanup; the nonrenewed kernel lease bounds session
ownership, but services then need explicit cleanup. No physical-return guarantee
is inferred from lease expiry alone.

All new WLAN WARN/ERROR messages, firmware asserts/resets or kernel failures fail
this phase. No new diagnostic exceptions are assumed. Collection requires one
fresh20ms44 arrival and natural-return pair within the recorded collector interval,
strict decoding and controller exit0. Review before/after diagnostics and actual
gateway3/3. Missing/stale/cancelled events and safe busy refusals cannot pass.
Events are host indications; RF return is inferred from them plus actual traffic,
not independently measured. Record `V1: arrival__ natural return__ gateway3/3__
services__ diagnostics__ PASS/FAIL/REFUSED__`.

Each PC phase records timestamped output in `scratchpad/out/awdl-visit-*`, including
command start/end, exit code, stdout and stderr. Phone evidence remains at
`/opt/awdl-offchannel-0016/visit-controller.log`, `visit-exit` and `visit/` if the
PC disappears. If collection is premature, wait for cleanup and repeat only the
read-only collect phase. Never repeat visit automatically.

Recovery commands, only within the approved experiment's cleanup, on the phone
via the same USB SSH transport:

```sh
/opt/awdl-mvp/vq wlan0 ce7 5e 042c000000
/opt/awdl-mvp/vq wlan0 ce7 5e 0200000100
/opt/awdl-mvp/vq wlan0 ce7 5e 03
/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000
```

Do not start another radio owner until both roles are inactive. If normal Wi-Fi
does not return, stop; request/observe one owner Wi-Fi toggle. Failure after that
needs an explicitly approved rollback reboot into working7ddcaaff… already on
disk. A final return-to-working-driver reboot also needs approval after a PASS.
Later RX, TX, watchdog-death and discovery stages remain separately gated.

## Observed V0 progress — 2026-11-13

Owner approved staging/guarded boot, including timed automatic recovery. Initial
preflight attempts made no changes: the phone lacks timeout, retains the old
permanent-install keep marker, and has two idle P2P clients. The controller was
corrected and seven host tests pass. Native vq hash matches the saved binary;
its source sets SO_RCVTIMEO2s. BusyBox ping help confirms -w deadline support.
Read-only checks found both P2P clients disconnected with no addresses.

Stage at09:11:21UTC PASS: working loaded/disk identity and programs match, services
active, radio idle, both roles inactive, same router36 and gateway3/3. Bundle
hashes passed. Arm at09:11:33UTC PASS through ARMED: fresh working backup saved,
old keep marker saved/cleared, rollback hook enabled, candidate atomically copied;
reboot command issued, followed by USB SSH disconnect. This does **not** verify
loaded candidate or successful boot. Owner unlock/USB and post-boot checks pending.
No session enable, visit, monitor or injection command ran.
Evidence: scratchpad/out/awdl-visit-stage-20261113T091121Z and
scratchpad/out/awdl-visit-boot-20261113T091133Z.

Post-boot completion at09:14UTC: USB interface changed to enx6a221463c26c; strict
USB-bound SSH verified boot ID54250cac-cbf9-40df-9f8d-d71d952bb901. Expected0016
GNU note is loaded. The active guard was stopped, working7ddcaaff… restored on
disk and prior guard files restored; the guard is inactive/disabled with no keep
marker or boot hook. Original program hashes, configuration and active services
match saved copies. Router remains BSSID28:d1:27:5a:70:a8, channel36/5180MHz;
first post-boot gateway3/3 and independent health recheck3/3 pass. Both vendor
roles remain inactive; no visit directory exists.

The initial verify command exited1 after Wi-Fi passed because case-insensitive
BUG: also matched debug: labels. Saved full dmesg contains no match with the
correct token boundary. The matcher was corrected, its regression test passes
(eight controller tests total), and a read-only health recheck exited0 with
BOOT_HEALTH_PASS_NO_VISIT. Only the staged controller/manifest were refreshed;
the boot-time controller copy is preserved in backup/controller-at-boot.sh.
No kernel/program change or extra reboot was required. Evidence:
scratchpad/out/awdl-visit-verify-20261113T091321Z, especially health-recheck.stdout,
identity-and-dmesg.txt and controller-refresh.stdout. V0 PASS; V1 NOT RUN.

## First approved V1 attempt — stopped before session enable

Owner approved one20ms visit while connected36. Launch09:16:17UTC; before-state
same router36, both roles inactive and gateway3/3. The shell per-fd reader scan
spawned many processes and delayed preflight. Collector eventually started
(READY boottime_ns298848918133); a strict new-warning check found
cnmTimerStartTimerList:(CNM WARN) Invalid NextExpiredSysTime, so SESSION enable
was never reached. No op4 request, arrival or return event occurred. The PC
sent TERM to stop the slow attempt; exit143. That signal also interrupted
cleanup before service restoration. This is a controller failure, not a V1 PASS
or evidence that firmware visits fail.

Cleanup was completed explicitly within the approved experiment: both vendor
roles confirmed inactive, config unchanged, original services restored active,
same BSSID36 and gateway3/3. Read-only fuser reports no ICS reader. Final dmesg
contains no bounded BUG token, kernel panic or firmware assert/reset match.
Capture decodes strictly (0 errors/resync,7 unknown records, no channel events).
No module change, Wi-Fi toggle or additional reboot occurred. Candidate0016
remains loaded; working7ddcaaff… remains on disk.
Evidence: scratchpad/out/awdl-visit-visit-20261113T091617Z,
awdl-visit-collect-20261113T091628Z (manual-cleanup.stdout), and
awdl-visit-collect-20261113T091835Z (complete capture/logs).

## PC-corrected retry — subsequently approved and stopped below

The reader check now uses one native fuser scan instead of a shell process per
fd. Only exit1 with empty output and an existing character device means no users;
found users, error text, missing command or other statuses refuse admission.
Cleanup ignores further HUP/INT/TERM once entered. Ten controller host tests and
five decoder tests pass, including TERM during preflight restoring services and
reader-check error cases. These corrected paths are not yet device-verified.
No warning exception was added: the same timer warning still stops a new attempt.

A separately approved retry uses a fresh /opt/awdl-offchannel-0016-v1r2 stage;
it preserves all first-attempt markers/evidence. It cannot boot/install through
the retry option. Finish transfers, close Media Share and retain router36.
No Mac setup is needed. Only after fresh approval:

```bash
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-single-visit.py --check
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase stage --retry-stage --approved --usb enx6a221463c26c
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase visit --retry-stage --approved --usb enx6a221463c26c
# Wait for local cleanup, then read-only collection:
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase collect --retry-stage --approved --usb enx6a221463c26c
```

This remains one20ms request, no renewal/injection/retry, same kernel and stop
policy. The initial V1 commands above are historical; do not rerun or erase their
markers. PC checks/source snapshot: scratchpad/out/awdl-single-visit-v1r2-pc-20261113.

## Corrected V1 retry — strict diagnostic stop, no visit

Owner approved corrected-controller staging and one20ms retry. Fresh v1r2 stage
at09:21:44UTC PASS, request controller launched09:21:57UTC. Native reader check
completed, collector reached READY and the next diagnostic gate stopped on:

`soc7_0ForceEnableHostCsrIrq:(HAL ERROR) Polling conn_infra ID failed. (0xdeadfeed)`

SESSION enable and op4 request were never reached. Capture has48 unknown records,
0 parse/resync errors and no channel events. Controller exit1, SAFE1; the strict
post-cleanup diagnostic check also records the same error (CLEANUP1). Mechanical
restoration passed without manual intervention: original services active, config
unchanged, no ICS reader, op2/op5 inactive, same router36 and gateway3/3 before
and after. Final independent read-only idle check exited0. No firmware assert,
reset or bounded BUG/panic match was found. No reboot/module install/Wi-Fi toggle.
0016 remains loaded temporarily; working7ddcaaff… remains on disk.
Evidence: scratchpad/out/awdl-visit-stage-20261113T092144Z,
awdl-visit-visit-20261113T092157Z and awdl-visit-collect-20261113T092205Z
(result.json, final-idle-check.stdout, full capture and diagnostics).

### Source/evidence review after stop — no new radio test

* Saved original-driver run snapshot-001.txt identifies loaded GNU note19e25183…
  and disk SHA b2fc2ab0… in scratchpad/out/awdl-original-final-20261112T210909Z.
  That folder's kernel-after.txt:8685,9316,9636,11522 contains the exact same HAL
  message, predating0016. This verifies an existing diagnostic, not harmlessness.
* Current dmesg shows ICS_SET_LEVEL start at599.711333, firmware command0x93 at
 599.711789, the HAL error at599.723146, and SET_LEVEL end at599.731446; the
  ON_OFF ioctl starts afterward. It occurred during capture setup before SESSION.
* Built source /tmp/gen4m-awdl-offchan-recovery/chips/soc7_0/soc7_0.c:2511–2534
  polls the conn_infra ID during wake and logs/returns after retries fail.
  chips/common/cmm_asic_connac2x.c:1209–1229 invokes it from the normal low-power
  ownership-clear path. os/linux/gl_ics.c:362–375 dispatches the SET_LEVEL callback.
  These are stock paths outside0016's two changed files. Timing is consistent
  with capture-command wake; it does not establish the hardware cause or safety.

V1 remains **NOT EXERCISED**, not firmware FAIL or PASS. The reader/ordinary cleanup
corrections worked in this attempt. No diagnostic was ignored and the stop policy
was not changed. Do not repeat unchanged or remove stage markers. Next work is
reviewing this exact existing wake diagnostic and capture setup; a narrowly
baseline-aware diagnostic would require an explicit reviewed policy and fresh
approval. No further experiment or rollback reboot is currently authorized.

### Completed PC wake-path review

No phone access or policy change occurred during this follow-up. Saved audit:
`scratchpad/out/awdl-visit-collect-20261113T092205Z/pc-wake-review.json`.
Five relevant source files hash-identical between the pre0016 FIFO tree and
the built0016 tree: soc7_0.c, cmm_asic_connac2x.c, gl_ics.c, wlan_oid.c,
and kal_pdma.c. The original-driver capture has four exact error occurrences.

Verified control flow:

1. `gl_ics.c:42–83` SET_LEVEL1 also sets the cached ICS on flag. Thus the first
   ioctl already enables logging; ON_OFF1 is another configuration request.
2. `gl_ics.c:111–129` dispatches a sniffer command for each band; `wlan_oid.c:8304–8315`
   sends firmware command0x93. The saved error occurs inside the first SET_LEVEL,
   before ON_OFF1. Removing only the second ioctl cannot remove this trigger.
3. `soc7_0.c:2511–2534` polls a wake register and logs/returns on the failed ID
   read. Its void callback cannot propagate failure to `cmm_asic_connac2x.c:1227–1229`;
   that caller continues with the normal ownership-clear/status check at1269–1287.
   Later gateway success is compatible with this path; the physical ID-read
   failure's cause remains unknown.
4. `gl_ics.c:327–405` initializes ioctl ret0 and dispatches void callbacks.
   Firmware-command errors may be logged inside the callback without changing
   this ioctl result. Collector READY proves successful host calls and a reader,
   not firmware acknowledgement of capture configuration.
5. `kal_pdma.c:137–161` distinguishes a deadfeed read from a declared dead chip;
   the CONNAC2X branch returns false while firmware owns the device. This is
   further reason not to equate this one log line with an assert, or to infer
   harmlessness from the line alone.

Decision: no change to stock wake/register logic, power saving, ioctl order or
kernel0016 is justified by this evidence. Do not repeat the strict V1 unchanged.
A possible next diagnostic would record only this exact pre-existing signature
while retaining fatal handling for assertions/resets, every other new diagnostic,
missing return events and failed router traffic. That would be an explicit
reviewed policy change and a separately approved one-shot experiment, not a
stability pass. No such candidate/policy is enabled or device-authorized here.

## V1r3: exact stock-wake diagnostic prepared — approval pending

PC-only preparation: twelve controller tests plus five decoder tests PASS.
The default controller remains strict. Explicit --stock-wake-diagnostic generates
fresh /opt/awdl-offchannel-0016-v1r3 staging with stock_wake_diagnostic=1;
boot/verify and combining it with --retry-stage are rejected. All prior evidence
and one-shot markers remain untouched. No phone access occurred in preparation.

Only the exact complete message from the reviewed original-driver trace is
recorded separately, after removing the normal timestamp/thread prefix:

`[wlan][PID]soc7_0ForceEnableHostCsrIrq:(HAL ERROR) Polling conn_infra ID failed. (0xdeadfeed)`

PID is numeric. Different register values, different function names, extra text,
assert/reset messages and other WLAN WARN/ERROR lines remain fatal. Raw dmesg is
retained unchanged; matching lines are also saved in visit/known-stock-wake.txt
and retrieved by collect. Tests cover those near misses, mixed known/fatal logs,
default strict behavior, cleanup and explicit diagnostic-stage boot refusal.
Recording this existing error is a changed diagnostic policy, not a firmware
fix or evidence that the error is harmless.

After explicit approval for controller staging and one20ms diagnostic visit:

```bash
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase stage --stock-wake-diagnostic --approved --usb enx6a221463c26c
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase visit --stock-wake-diagnostic --approved --usb enx6a221463c26c
# After local cleanup; read-only retrieval:
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase collect --stock-wake-diagnostic --approved --usb enx6a221463c26c
```

Keep Media Share closed, transfers finished, and the phone associated with router36.
No Mac setup is needed. Same loaded0016 and working disk fallback; no reboot or
module installation. Temporary service stop/restore, exclusive5s capture,
nonrenewed3s session, one20ms44 request and cleanup remain unchanged. A busy refusal,
missing/freshness-invalid arrival/return, failed cleanup, gateway loss or changed
association cannot pass. No injection, schedule or transfer tests. If an unknown
diagnostic appears, stop and inspect; no automatic repeat or added exception.
Results remain PENDING; V1 feasibility is unverified. No phone experiment is
authorized by these commands or the --approved flag alone.

## V1r3 result and consolidated baseline review — 2026-11-13

Owner approved the exact-HAL diagnostic. Stage09:47:27UTC PASS; launch09:47:38UTC.
It stopped before SESSION/op4 on the exact cnmTimerStartTimerList warning,
NextExpiredSysTime1840008/currentSysTime1840016 (8ms late). No known HAL message
occurred in this attempt. Collector started; strict decoding has23 unknown records,
0 errors/resync and no channel events. Controller exit1/CLEANUP1 due to the
retained diagnostic gate; SAFE1. Services restored automatically, configuration
unchanged, no reader, op2/op5 inactive, router36 retained and gateway3/3 before/
after. Independent final idle check PASS. No assert/reset match in saved dmesg.
0016 still loaded; working7ddcaaff… on disk, guard disarmed. V1 NOT EXERCISED.
Evidence: scratchpad/out/awdl-visit-collect-20261113T094746Z and baseline-review.json.

The PC audit inventories all WARN/ERROR function categories in two saved
original-driver boots, rather than assuming every old warning is harmless.
Only the two signatures blocking this short setup have a proposed exception.
Most original-driver startup warnings remain fatal if newly seen during the trial.
No broad WARN/ERROR suppression is proposed.

Stock mgmt/cnm_timer.c:617–627 detects an overdue root timer and sets
GLUE_FLAG_TIMEOUT_BIT to request processing; it logs the warning at655–659.
The complete timer source is identical to the pre0016 tree. gl_kal.h:1435 uses
milliseconds for this system-time domain. This trial and the first stopped
attempt were8ms late. The original-driver logs also contain4ms lateness and
larger delays; larger delays will remain fatal. These findings explain the
message; they do not prove scheduling/recovery reliability under visits.

### V1r4 prepared on PC — fresh approval required

Eighteen host tests PASS (13 controller,5 decoder). Default strict behavior and
v1r3's HAL-only policy remain available. Explicit --baseline-diagnostic selects
fresh /opt/awdl-offchannel-0016-v1r4, which cannot boot/install. The only recorded
exceptions are the exact reviewed HAL deadfeed message and the exact reviewed
CNM timer message when unsigned32-bit wrap-aware lateness is1..16ms inclusive.
The16ms bound is a conservative diagnostic choice, not a measured firmware limit.
Equal/reversed times, overflowed fields, greater lateness, different functions,
values or added text remain fatal. Assertions/resets, other errors/warnings,
missing return and lost Wi-Fi remain stop conditions. Matched lines stay in raw
dmesg and separate known-stock-wake.txt / known-timer-lateness.txt evidence files.
Tests include strict/HAL-only rejection, boundaries, wrap, overflow and extra asserts.

Only after explicit staging/new-experiment and policy approval:

```bash
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase stage --baseline-diagnostic --approved --usb enx6a221463c26c
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase visit --baseline-diagnostic --approved --usb enx6a221463c26c
# After cleanup, read-only evidence:
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase collect --baseline-diagnostic --approved --usb enx6a221463c26c
```

Same0016, same one20ms44 visit and3s nonrenewed lease, no injection/reboot/module
installation. Keep Media Share closed and router36 connected. No Mac setup.
Previous stages/markers are retained. No test automatically repeats or enables
the new policy. This is a feasibility diagnostic; transfer tests are deferred
for the owner's hands-on use.

## V1r4 observed — visit executed, overall FAIL

Owner approved bounded baseline policy and one20ms visit. Stage09:55:25UTC PASS,
launch09:55:37UTC. SESSION enable and exactly one op4 request were accepted.
The capture has a fresh arrival44 event at2620305343580ns and natural-return44
at2620318711247ns:13.367667ms between host indications, nominal dwell20ms.
STATUS visit counter increased0→1, final visit state0; watchdog-return count0.
This is useful host evidence of a visit/return, not independent on-air proof or
proof of a full20ms RF residence. No injection, transmission/ACK or Mac test.
Four complete RX records all report home36; visited-channel RX is unproven.
Decoder reports0 errors/resync and376 unknown records.

The full gate **FAILS**: 235 exact RX non-interesting-type warnings in the
trial window and the first post-cleanup gateway check2/3 (first reply missing).
No exception was added for RX warnings or packet loss. Stop/cleanup left both
roles inactive, reader closed, original services active and config unchanged.
A later read-only recovery check passed3/3 on the same BSSID/channel36 without
Wi-Fi toggle/reboot. No firmware assert/reset match in saved dmesg.0016 remains
loaded temporarily; working7ddcaaff… remains on disk; guard disarmed.
Evidence: scratchpad/out/awdl-visit-collect-20261113T095606Z/result.json,
raw capture, decoded.jsonl and recovery-recheck.stdout. The premature first
collect at09:55:46UTC only observed that local cleanup had not finished; it
launched no additional experiment.

Source review: stock nic/que_mgt.c:4174–4201 marks non-data/non-BAR input NULL
and increments RX_NO_INTEREST_DROP_COUNT for this warning. The warning alone
does not identify which original packets are lost. The missed recovery ping
has host TX completion Status0 at2621.630468, but no matching echo reply in the
saved trace; later pings reply. It is not proved whether monitor setup/teardown,
the ROC visit, firmware handling or ordinary network loss caused that miss.
Do not waive RX warnings or packet loss, or advance to repeated visits/discovery.

### Next diagnostic prepared: monitor-only control — approval pending

Nineteen PC tests PASS (14 controller,5 decoder). Explicit --monitor-control
uses fresh /opt/awdl-offchannel-0016-monitor-control, same verified kernel and
same bounded two-message policy. It runs the same collector/session/cleanup
with SESSION payload0201030200: off-channel permission is **disabled**. It issues
no op4 command, including cancel. Tests execute the actual shell branch and
assert its only vendor mutations are SESSION enable and Stop. Boot/verify are
refused for this mode. Collection requires no channel events for a clean control.

The purpose is to see whether RX warnings and post-monitor ping loss recur
without a channel visit. A single control is diagnostic evidence, not causal
proof or a stability pass. RX warnings, packet loss and other new diagnostics
still stop the control and remain in evidence. No automatic retries.
Only after separate approval for staging/control:

```bash
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase stage --monitor-control --approved --usb enx6a221463c26c
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase visit --monitor-control --approved --usb enx6a221463c26c
# After local cleanup, read-only retrieval:
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase collect --monitor-control --approved --usb enx6a221463c26c
```

Close Media Share, finish transfers, retain router36. No Mac setup, injection,
file transfer, module install or reboot. All old stage markers/evidence remain.

## Monitor-only control observed — 2026-11-13

Owner approved controller staging and one control. Stage10:00:58UTC; launch
10:01:11UTC. SESSION enabled RX format2 with permission0, confirmed in STATUS.
No op4 command was sent. Visit counter stayed1→1, zero channel events; decoded
three complete1124-byte Mac AWDL frames on home36. Decoder0 errors/resync,
235 unknown records. The control reproduced 123 exact RX non-interesting-type
warnings without a channel visit. Controller exit1/CLEANUP1 follows the retained
warning-stop policy; SAFE1. Original services restored automatically, both roles
inactive, config unchanged, same BSSID36 and gateway3/3 both before and after.
No firmware assert/reset match. No module install, reboot, injection or file test.
Evidence: scratchpad/out/awdl-visit-collect-20261113T100130Z/result.json and raw logs.
A premature collect at10:01:18UTC only read a missing completion marker; it
neither started nor repeated the control.

| Diagnostic | Channel visit | RX warnings | Channel events | First recovery ping | Later recovery |
|---|---|---|---|---|---|
| V1r4 | One nominal20ms44 request |235| Arrival/return,13.37ms host interval |2/3|3/3 without toggle|
| Monitor control | Permission0; no op4 |123| None; counter unchanged |3/3| No additional recovery needed |

Verified: this RX warning is reproducible with the monitor session alone, so it
cannot by itself establish a ROC failure. Source que_mgt.c:4174–4201 drops
non-data/non-BAR input after classification. We have not proved that each such
packet is an unnecessary duplicate; do not relabel all drops harmless. The
control did not reproduce ping loss. One comparison does not prove that the
visit caused the earlier missed reply or that monitor teardown is lossless.

Priority is now the first post-stop missed reply and return timing, not additional
warning exceptions, throughput, discovery duration or file-transfer tests. Keep
the strict loss result. Before changing the kernel, correlate the saved TX/RX
and monitor-off timing; a future separately approved comparison should capture
router-channel traffic/latency around monitor stop and ROC return so we can
separate AP buffering/power-state effects, monitor teardown, and ordinary loss.
No repeated visits, further control or stop-policy change is authorized here.
0016 remains temporarily loaded, working7ddcaaff… remains on disk.

## PC return-path review and observed repeat prepared

No phone access occurred in this follow-up. Source and saved trace establish:

| Driver dmesg seconds | Verified observation |
|---|---|
|2620.244937|AP station6 TxAllowed changes1→0 before ROC request|
|2620.274964|Firmware channel grant44, nominal interval20ms|
|2620.288454|Host submits channel-privilege abort|
|2620.288528|AP station6 TxAllowed changes0→1|
|2620.288708|AIS returns to NORMAL_TR|
|2621.112159|Monitor-disable request|
|2621.621620|First recovery echo request, ID6e84/sequence0|
|2621.630468|Its host transmit completion reports Status0, WLAN SN269|
|2622.643601|Block-Ack-related receive window advances1533→1534, last received1532|
|2622.669390|Next echo reply, sequence1 at WLAN SSN1534|
|2623.660708|Echo reply sequence2 at SSN1535|

The first echo reply is absent from the saved log. Its sequence0 request was
1.33s after host AIS return and0.51s after monitor-disable request; this is not
simply a ping sent during the13.37ms indicated visit. There is no evidence here
of a permanently closed host AP-TX gate. Host TX completion is not independent
proof of an on-air exchange. We do not know whether the suspected missing WLAN
SSN1533 was the echo reply, whether the AP transmitted it, whether the phone
received it, or whether ordinary network loss explains the gap.
`que_mgt.c:9303–9358` updates the receive reorder window; it is called from both
BAR processing and a firmware event path. The log is not an independent capture
of a BAR. Do not reset BA state, alter power saving or patch TX restoration on
this evidence. Full raw timeline with line references: pc-return-timeline.json
beside the V1r4 capture. Dmesg and ICS CLOCK_BOOTTIME timestamps are separate
clock domains; only within-domain intervals are used above.

### Next: one externally observed return comparison — approval pending

Twenty PC tests PASS (15 controller,5 decoder). --return-observation stages in
fresh /opt/awdl-offchannel-0016-return-observation. The generated phone script is
byte-identical to the V1r4 script except its evidence directory; a host test
checks that identity and unchanged module bytes. Boot/verify are forbidden.
The nominal20ms44 request,3s nonrenewed lease, cleanup, two exact bounded baseline
exceptions and all remaining stop conditions are unchanged. RX warnings and
packet loss remain failures. No file-transfer, injection or repeated schedule.

Mac preparation uses the previously observed Wireless Diagnostics procedure:
Option-click Wi-Fi → Open Wireless Diagnostics → Window → Sniffer. This time
choose **router channel36**, not44, and record the selected channel width. Match
the router width if supported by the available options. A capture that cannot
decode the router's data modulation/width cannot prove that a frame was absent.
Start before confirming readiness and keep capture running through cleanup and
recovery pings; stop/save when notified. Finder AirDrop is not needed. Encrypted
payloads may prevent identifying ICMP directly; MAC addresses, sequence numbers,
retry/power-management bits and control exchanges can still guide correlation.
Use Wireshark filter `wlan.addr == 50:56:a8:07:00:4e`. Record AP BSSID
28:d1:27:5a:70:a8. The old sequence numbers above are examples from the previous
run, not expected values for the new one. Do not change router settings.

Keep the phone associated on36, Media Share closed and transfers finished.
Only after explicit approval and owner confirmation that Mac capture is running:

```bash
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase stage --return-observation --approved --usb enx6a221463c26c
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase visit --return-observation --approved --usb enx6a221463c26c
# After local cleanup, retrieve read-only logs:
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase collect --return-observation --approved --usb enx6a221463c26c
```

No kernel installation or reboot. One request only; old markers stay intact.
Compare actual over-air phone/AP exchanges with new local TX completions and
RX-window events. AP-to-phone retries without acknowledgements would support
an RX/return problem; absent AP transmission is a different hypothesis, subject
to capture completeness. One successful repeat does not erase the original
missed reply. Stop on asserts/resets, other diagnostics or recovery failure;
perform only the approved cleanup and request observed recovery if needed.
Results and permission remain PENDING.

## Observed return comparison — phone portion complete, Mac capture pending

Owner approved staging and one observed visit; owner confirmed Mac sniffer36.
Stage10:17:45UTC PASS, launch10:18:00UTC. One nominal20ms44 request accepted.
Fresh arrival at3962725601982ns and natural return at3962738580362ns:
12.978380ms between host indications. Visit counter1→2, watchdog-return count0.
No retries or injection. Five complete RX records; channels recorded in result.json.
Decoder0 errors/resync,85 unknown records. No assert/reset match in full dmesg.

Original router36 association retained; gateway3/3 before and3/3 after cleanup.
All three new recovery requests (ICMP ID0x7517, sequences0–2) have logged TX
completion Status0 and echo replies. Phone WLAN sequences343/345/346 correspond
to AP reply SSNs1555/1556/1557. These are correlation hints for the new Mac capture,
not proof of its contents. The original missing reply did not recur; its cause
remains unresolved. This repeat does not erase the earlier2/3 failure.

Full strict gate still FAILS on 48 RX non-interesting-type warnings;
controller exit1/CLEANUP1/SAFE1. Cleanup restored original services/config,
both roles inactive and no ICS reader; independent final idle check PASS.
Working7ddcaaff… remains on disk, candidate0016 loaded, guard disarmed.
No Wi-Fi toggle, reboot, kernel installation or transfer test occurred.
Owner was told to stop/save Mac capture after cleanup. Independent on-air
analysis is pending receipt of the saved pcap/pcapng; do not infer RF return,
ACKs, packet timing or absence from the phone-only indications.
Evidence: scratchpad/out/awdl-visit-collect-20261113T101830Z/result.json,
final-idle-check.stdout, decoded.jsonl and full diagnostics.

| Diagnostic | Host visit events | First recovery | Main unresolved result |
|---|---|---|---|
|V1r4|One arrival/return,13.37ms|2/3; later3/3|First missing reply|
|Monitor-only|None, permission0|3/3|RX warnings reproduce without visit|
|Observed repeat|One arrival/return,12.98ms|3/3|Mac capture pending; RX warning gate fails|

Next action is offline analysis of the owner-saved Mac capture. No new phone
experiment or stop-policy change is authorized. Keep transfer tests deferred.

## Corrected Mac setup: observed run2 prepared, approval pending

Owner clarified the capture task after run1 and now reports sniffer ready.
This is readiness, not approval to repeat the already-consumed phone experiment.
The PC controller now supports --return-observation --observation-run2, using
fresh /opt/awdl-offchannel-0016-return-observation-2. Host checks pass: generated
phone script differs from run1 only in its evidence directory. Same kernel,
nominal20ms44 request, short lease, diagnostics and cleanup; no new policy.
No phone access occurred in this preparation. Prior data/markers are retained.

After fresh staging/experiment approval, with Mac capture already running on36
and the phone connected with Media Share closed:

```bash
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase stage --return-observation --observation-run 2 --approved --usb enx6a221463c26c
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase visit --return-observation --observation-run 2 --approved --usb enx6a221463c26c
# After local cleanup:
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase collect --return-observation --observation-run 2 --approved --usb enx6a221463c26c
```

Keep the Mac recording until notified after recovery checks, then stop/save and
provide that capture for offline analysis. Capture completeness and supported
channel width must be checked before inferring any missing on-air frame.

## Observed run2 — 2026-11-13, completed after capture clarification

Owner explicitly approved the repeat and confirmed both devices ready after
Mac channel/width guidance. Stage10:24:45UTC PASS; launch10:25:00UTC, one20ms44
request. Capture contains arrival4383381445133ns and natural return4383392464505ns:
11.019372ms between host indications. Counter2→3, watchdog-return count0.
No repeated request/injection. Raw decoder0 errors/resync;720 unknown records,
no exported AWDL RX frames. This does not mean normal Wi-Fi RX was absent:
gateway3/3 before and3/3 after, all echo replies logged. Recovery ICMP ID0x787d,
phone WLAN SN387/388/389 and AP reply SSN1581/1582/1583 support Mac correlation.

Full gate FAILS on 395 exact RX warnings; exit1/CLEANUP1/SAFE1. Both vendor
roles inactive, original services active and configuration unchanged; same
router36, no assert/reset match in full saved dmesg. No Wi-Fi toggle, reboot,
module installation or transfer test.0016 remains loaded and working7ddcaaff…
on disk. Owner was told to stop/save the Mac capture after cleanup.
Evidence: scratchpad/out/awdl-visit-collect-20261113T102519Z/result.json and logs.

The original2/3 recovery loss has not recurred in either observed repeat, but
remains unexplained. Mac capture has not yet been received; on-air analysis
and capture completeness are PENDING. Do not advance to scheduling or infer
physical channel residence from host callbacks alone. Next is offline analysis
of the saved capture, not another phone test. No further experiment authorized.

### Capture supplied after observed run2

Owner supplied a local HTTP capture link and directory. Offline identification
verified that the only top-level capture listed is the earlier Nov12 channel44
recording:13373 complete packets, all5220MHz, UTC19:29:30–19:31:47, with the
previous E2 public-action signature at packet10272. Its final packet is truncated.
This cannot validate the Nov13 router36 return comparison. New channel36 capture
remains pending; no phone action or repeat occurred. Identification evidence:
scratchpad/out/mac-capture-review-20261113/capture-identification.json.
Unrelated server files were not opened.

## Channel36 capture received and analysed

The correct Nov13 capture is now received. [Offline report](airdrop-return-capture-analysis-20261113.md)
correlates all three recovery exchanges, valid FCS and captured ACK/Block Ack.
First AP reply after the test has26 transmissions and21.328ms to first observed
phone BA; baseline replies are one transmission and~0.073ms. Other recovery
replies recover quickly. Uplink AP ACKs are prompt. Original missing reply remains
unexplained; monitor-vs-visit causality is unproven. No phone action in this review.

### Matched monitor-only observation2 prepared, approval pending

The existing --monitor-control --observation-run2 uses fresh
/opt/awdl-offchannel-0016-monitor-control-2. Twenty PC tests pass. The generated
phone script is identical to prior monitor control except its evidence path;
permission stays0, only SESSION enable/Stop mutate the vendor state, and no op4
is sent. Same0016, original program/config restoration and bounded two-message
policy. No kernel installation, reboot or transfer. RX warnings remain fatal.

After new approval, with Mac Sniffer on36 using the same settings as the supplied
capture, phone connected and Media Share closed:

```bash
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase stage --monitor-control --observation-run 2 --approved --usb enx6a221463c26c
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase visit --monitor-control --observation-run 2 --approved --usb enx6a221463c26c
# After local cleanup:
python3 addons/airdrop/tools/run-awdl-single-visit.py --phase collect --monitor-control --observation-run 2 --approved --usb enx6a221463c26c
```

Keep Mac recording through recovery pings, stop/save when notified, supply the
capture for the same before/after BA comparison. No automatic repeats or marker
removal. A control comparison informs cause; it is not a stability pass.

## Matched Mac-observed monitor control2 — completed, capture pending

Owner explicitly approved and confirmed Mac/phone ready. Stage10:59:44UTC;
launch11:00:00UTC. Monitor session permission0 confirmed; no op4 command,
counter3→3 and no channel events. Raw capture has five complete RX records on36,
0 parse/resync errors and228 unknown records. Full gate FAILS on 132 exact
RX warnings, exit1/CLEANUP1/SAFE1. Services/configuration restored, both roles
inactive, same router36; gateway3/3 before/after, first recovery RTT19.338ms.
No assert/reset match in saved dmesg, no install/reboot/toggle or transfer test.
0016 remains loaded temporarily and working7ddcaaff… on disk.
Owner told to stop/save and provide the new Mac capture after cleanup.
Evidence: scratchpad/out/awdl-visit-collect-20261113T110022Z/result.json and logs.

The paired monitor-only on-air comparison is now pending the new capture.
Do not infer a Block Ack delay from ping RTT alone or change the kernel before
that comparison. The original missed reply remains unresolved. No further
radio experiment is authorized; next action is offline packet analysis.

## Owner-requested captured monitor retry — 2026-11-13

Owner reported missing the previous sniffer capture, explicitly requested retry
and guidance, then confirmed sniffer started. Mac was instructed to keep recording
until the exact Stop/save instruction. No extra approval was requested for the
already-authorized single monitor control.

Fresh setup3 at11:03:43UTC stopped before SESSION: old diagnostic regex matched
the word error in a wlanLinkQualityMonitor:(SW4 INFO) Rx error:1 counter line.
No monitor enable or op4 occurred. Services restored, gateway3/3. The logger
field is INFO, not ERROR. The matcher was fixed to inspect the parenthesized
WLAN log severity; raw lines/counters remain in evidence. Tests verify INFO/
DEBUG counter text is not a new severity error, true WARN/ERROR still fails,
and assert/panic handling is retained. No baseline warning exception was added.

After this setup fix, the same requested single monitor control continued in
fresh monitor-control-4 (11:05:49UTC), preserving setup3/older markers. Only
one actual monitor session ran for this retry. Twenty-one PC checks pass
(16 controller,5 decoder), including path-only control variants and the actual
no-op4 branch. Kernel, radio parameters and stop policy unchanged.

Control4 confirmed active session, RX format2, off-channel permission0,
visit counter3→3, zero channel events. Raw stream has343 unknown records and
0 parse/resync errors; no exported AWDL RX record. Full gate still FAILS RX
warnings; exit1/CLEANUP1/SAFE1. Original services/config restored, roles inactive,
same router36, gateway3/3 before/after, first recovery RTT27.386ms. No assert/
reset match. No module change, reboot, Wi-Fi toggle, injection or file test.
Owner was explicitly told Stop and save now after cleanup.

Artifacts: scratchpad/out/awdl-visit-collect-20261113T110405Z (aborted setup3),
scratchpad/out/awdl-visit-collect-20261113T110609Z (actual control4), result.json
and complete logs/captures in each. The Mac recording can include the preceding
capture-only setup and the actual monitor control; correlate the windows by
local packet sequences/timestamps, not assumed wall-clock identity. New Mac
capture is pending. No additional radio experiment is authorized.

## Matched capture conclusion — no further radio action

The new Mac capture is received. [Paired offline report](airdrop-return-capture-analysis-20261113.md)
shows monitor-only first-reply20 retries/14.406ms to observed BA, versus
baseline0 retries/~0.073ms. The prior visit had25 retries/21.328ms. Capture-only
setup had normal BAs. ROC is not required to reproduce the transient; the
monitor/session transition path is now the priority. No hardware-ACK/BA fix is
justified yet. Source also identifies a forced narrow monitor RF configuration
that differs from advertised AP80MHz operation; actual negotiated BSS geometry
must be preserved/validated in an opt-in candidate, not guessed from beacons.
No candidate is built, no phone access occurred, and no new experiment authorized.
