# Non-Mac validation, 2026-11-13

**Scan recovery trial completed:** one5s monitor recovery observed; run stopped
early on a scan fallback warning, with one duplicate router reply. Original
services restored; no stability PASS. [Change and proposed observed test](airdrop-scan-recovery-20261113.md).

Owner authorized the four non-Mac test groups as an unattended batch. Tests use
installed0018 and the retained auto-mode programs, without installation, reboot,
live module reload, file transfer or an Apple observer. Router stays on36/80MHz.

## Warning classification

Source rechecked in `/tmp/gen4m-awdl-rx-diagnostic`:

| Message | Source and interpretation | Failure decision |
|---|---|---|
| `qmHandleRxPackets ... non-interesting type` | `nic/que_mgt.c:4177–4205`: raw non-data disposal path, with BAR handled separately. Earlier complete0018 histograms contain control/management, not data FCs. Own-address aggregate events exist beyond the sample cap. | Record the exact already-reviewed message; no blanket claim that all management traffic is irrelevant or that ordinary data RX is lossless. New RX messages fail. |
| `cnmTimerStartTimerList ... Invalid NextExpiredSysTime` | `mgmt/cnm_timer.c:616–635,655–658`: notices the root deadline is already past, sets TIMEOUT_BIT and arranges the earlier/new deadline. Not an assertion/reset by itself. | Historical strict gate still fails above16ms. Record lateness independently of observed connectivity; idle baseline also produces much larger values, so this does not by itself establish monitor-induced packet loss. |
| `wlanWakeLogCmd ... Wake cmd over flow 20-0xNN` | `common/debug.c:248–284`: the bounded wake-statistics table has no free slot for this command ID; function returns0. This text is not evidence that the command queue overflowed or firmware rejected the command. | Keep original strict-run failures; classify the exact statistics-table message separately from an operational failure. Do not generalize to other OID warnings. |
| `soc7_0ForceEnableHostCsrIrq ... 0xdeadfeed` | `chips/soc7_0/soc7_0.c:2522–2532`: hardware-ID polling did fail; function returns early. Previously observed in stock/baseline captures. | Only the exact previously approved text is recorded. It is not proof of harmless hardware behavior. Any new hardware error or connectivity failure stops its case. |
| `kalIoctlByBssIdx ... ret(10003)` | A request was refused; interpret together with operation/state. Busy scans/context changes may legitimately refuse RF admission/disable. | A refusal is not a successful Start/renewal. Unexpected refusal fails the operation. Cleanup must still prove owned0/pending0, reader closed and router recovery. |
| Firmware assert/reset, panic, unexpected warning/error | No broad waiver. | Stop the batch on assert/reset/panic or persistent recovery failure; stop the individual case on other unclassified diagnostics. |

These are engineering classifications, not a new stability claim. No warning
text is edited or suppressed in the driver. Raw logs are retained.

## Recovery limits

The RF-preserving role saves associated-BSS geometry. During scan/join or after
association loss it cannot safely guess replacement geometry; a failed disable
retains ownership and retries. Controlled network transitions stop AirDrop first,
reuse the saved ConnMan service and restore its original AutoConnect=true.
Unexpected router loss while RF-active remains a separate unsafe/unverified case;
this batch does not force it or forget credentials. Scan continuity and cleanup
are separate results.

SIGKILL bypasses the radio program's normal ICS_OFF destructor. The stock
`os/linux/gl_ics.c:281–291` release path only decrements open count; it does not
switch the ICS feed off. Driver role watchdog recovery therefore does not prove
ICS feed cleanup. The batch uses a temporary OFF-only helper after the radio
program crash, once roles are inactive and no reader remains. Successful ioctl
acknowledgement is not a readback of firmware feed state. This helper and the
controller are test artifacts, not installed program changes.

## Results

The final table below separates functional behavior from diagnostic gates. A
strict warning-gate failure is not a stability PASS even if packet and cleanup
checks pass.

## Execution and evidence interpretation

The initial idle control (`scratchpad/out/awdl-nonmac-20261113T141649Z`)
received30/30 router replies: median13.134ms, nearest-rank p95 14.921ms,
maximum22.393ms. Its strict warning gate failed even with AirDrop stopped.
The first controller incorrectly promoted that diagnostic failure to a recovery
failure although `CLEANUP=0`. That controller run ended; it was not silently
rewritten/relaunched. A fresh stage corrected the distinction.

The strict batch (`scratchpad/out/awdl-nonmac-20261113T141826Z`) executed all
requested case types. Every case reports strict exit1 because of diagnostics;
every case reports `CLEANUP=0`, and all recovery audits completed. Interpret the
case bodies separately: automatic RF release was directly observed after each
program crash and the two-second lease. A reader-loss attempt was refused busy,
so it did not test reader-loss behavior. The scan case directly reports owned0
following Scan, hence continuity FAIL with successful recovery. The transition
case entered standalone channel44 (op5 granted state2), stopped it and rejoined
the router; its Connect request returned `In progress`, prematurely ending that
case before its final connected Start. Cleanup still reconnected successfully.

A fresh follow-up (`scratchpad/out/awdl-nonmac-20261113T142141Z`) distinguishes
functional checks from the original strict diagnostic result. For this batch's
classification work, only the exact source-identified wake-statistics-table and
root-timer notices are retained as records rather than aborting functional
observations. Their historical strict failure remains recorded. No program or
driver warning suppression, kernel changes or persistent policy change was made.
Other OID/INIT warnings, invalid RF state, link failure and firmware faults still
fail; assert/reset/panic or failed recovery stop the whole batch. Six offline
classifier checks cover the exact records, lookalikes, appended error text,
unrelated OID refusal and firmware assertion. Five existing decoder tests pass.

The lease raw stream contains a stale prior epoch13 end record, so the whole
stream **fails** the single-epoch decoder check. Explicit selection of epoch14
passes the existing complete-epoch validator: begin/end span2.038s,391 raw
non-data events,32 ordered samples,359 counted beyond the cap, zero failed writes,
zero unclassified, four own-RA events. FC histogram has control/management only;
no data-type FCs. That does not prove absence of loss elsewhere, and capped
own-address events are not individually classified. Keep whole-stream failure
and selected-epoch proof separate (`lease-epoch14-validation.json`).

## Final recorded results

| Test | Functional result | Strict diagnostic result / limit |
|---|---|---|
| Warning classification | DONE: exact RX disposal, root-timer and wake-statistics paths rechecked; source excerpts/hashes saved | No blanket waiver; new connection diagnostics remain uncleared |
| Idle router control | PASS,30/30 replies | FAIL, baseline timer/statistics notices |
| Sustained monitoring/router target,120 probes | FAIL/incomplete: stopped after13/13 replies, no observed loss; median4.539ms, p95/max210.686ms | Current RF geometry became invalid, owned1/pending1; Stop returned busy, then cleanup completed. Background scanning is a plausible cause; context invalidation is directly verified, exact trigger is inferred |
| Five consecutive Start/Stop cycles | PASS, all five completed, router checks and cleanup succeeded | FAIL under historical warning gate; not a clean stability pass |
| Add-on SIGKILL | PASS, new process appeared, RF released automatically by20s observation, router recovery passed | Strict diagnostics FAIL; no transfer was active |
| Radio-program SIGKILL | PASS for service restart/RF release/router recovery | Strict diagnostics FAIL; ICS feed auto-cleanup not proved; explicit OFF-only cleanup used |
| Unrenewed two-second RF lease | PASS, automatic release, epoch duration2.038s, router recovered | Strict diagnostics FAIL; whole-stream decoder includes stale prior epoch; selected complete epoch validates |
| Reader disappearance | PASS on readiness-checked retry: format2/owned1 before reader close, then owned0/pending0 after3s | First attempt refused busy; retry strict diagnostics FAIL. Collector closes gracefully with ICS_OFF; abrupt radio-process death tested separately |
| Explicit ConnMan scan while connected RF role active | FAIL continuity: role owned0 after scan | Recovery PASS, no reboot needed; this is an actual stability blocker |
| Controlled connected → standalone44 → connected | PASS on async-aware retry, final connected Start/Stop completed | Strict diagnostics FAIL; reconnect emitted additional OID/AIS/INIT/REQ/QM warnings/errors. They are retained, not waived or declared harmless |
| Final recovery | PASS, gateway3/3, both programs idle/active services, all roles inactive/no reader | Installed hashes and loaded identity unchanged, AutoConnect restored true, rollback guard inactive/no hook |

The first traffic attempt was aborted immediately by strict baseline notices;
the follow-up's13-probe result is the useful active-traffic observation. These
are low-rate ICMP checks, not throughput, saturation or long-duration validation.
The120-probe completion target is blocked by the actual context failure, not
marked passed because the shorter sample had zero loss.

Final check14:26:02UTC: connected to28:d1:27:5a:70:a8 at5180MHz; add-on and
radio states both idle; installed hashes exactly match the preflight identities.
Final recovery audit at14:25:22UTC received3/3 gateway replies at
3.837/7.176/13.233ms min/mean/max. No firmware assert/reset/panic was observed.
No installed programs, driver or configuration were changed; no reboot/live
reload/transfer occurred. Tests did stop/start services, kill the two explicitly
targeted programs, scan, disconnect and reconnect under the owner's batch request.

Evidence folders (all under repository `scratchpad/out/`):

- `awdl-nonmac-20261113T141649Z`: initial idle control and corrected harness diagnosis.
- `awdl-nonmac-20261113T141826Z`: complete strict batch, phone logs/raw lease stream,
  original controller and selected-epoch validation.
- `awdl-nonmac-20261113T142141Z`: functional follow-up, exact deployed controller,
  six classifier checks, source excerpts/hashes, phone archive and final read-only snapshot.

Each phone archive includes timestamped batch/case logs, raw dmesg, journals,
queries, packet measurements and recovery audits. All strict batch exits are1;
read the result table and explicit functional-completion/automatic-release
markers rather than interpreting that as a failed Wi-Fi restoration.

## Next work

Prioritize preserving/recovering connected presence through transient station
scan/context changes, while retaining refusal on unsafe geometry and bounded
leases. Establish a tested RF-disable/reacquisition contract before forcing an
unexpected active association loss. That case was not run: stopping AirDrop
before the controlled network transition does not validate an active handoff.

Also audit ICS feed cleanup after abrupt radio-program exit, and classify the
new reconnect diagnostics against an ordinary reconnect control. Do not simply
broaden the warning allowlist. Then repeat the full120-probe target and extend
traffic duration only after it completes with clean operational state.

Mac visibility/peer continuity and manual send/receive tests remain separate.
The owner deferred manual transfer checks to personal use; none are claimed here.
