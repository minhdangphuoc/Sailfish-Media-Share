# Segmented RX: forensic correction and measurement repair

14 November2026. The investigation below began with PC-only source/build and
loopback work. A separately approved phone comparison was subsequently run;
its failed baseline and successful cleanup are recorded in the final section.

## The saved frame changes the diagnosis

The full0019 trace contains more than the two warning lines: it includes the
first RX descriptor and raw802.11 frame header. Offline extraction/assertions
are saved in `scratchpad/out/awdl-segment-audit-20261114/analyze-skipped-frame.py`.

The descriptor advertises2980 bytes, matching the2352+628 DMA segments. The
captured frame control is0xc988: QoS data, ToDS, protected and Retry set. Its
receiver is the router AP,28:d1:27:5a:70:a8; its transmitter is another station.
Neither receiver nor transmitter is the phone's50:56:a8:07:00:4e. Sequence3976.
No payload was decrypted or used to infer its IP destination.

Therefore this **overheard radio copy is not addressed to the phone**. The
warning proves that copy was skipped, not that the phone's UDP replies were
skipped. In station mode, withholding such a copy from the ordinary network
stack is expected. Its encrypted payload cannot identify our UDP probe. The
37 server echoes not observed before the interrupted trial remain unexplained;
they cannot be assigned to this pair of DMA segments.

The earlier source review correctly identified the skip branch, but treated it
as a possible ordinary-data blocker without this frame-level distinction. This
forensic result narrows that interpretation. It does not waive future segmented
warnings: their text alone has no receiver identity and another occurrence could
involve different traffic. The existing stop rule remains unchanged.

## Assembler research held, not proposed for deployment

A separate0020 PC candidate was implemented before examining the full packet
dump. It demonstrated bounded assembly of the recorded segment sizes while
keeping the Linux monitor flag off. Its actual receive-dispatch host test fails
on0019 and passes69 checks with the candidate; allocation/free counts59/59,
including role cancellation, malformed/truncated/oversized chains, cap and
segment-count bounds, OOM, DMA failure, ring wrap and legacy-buffer isolation.
The0019 drop tests and RX observer tests pass. It builds with the same recorded
CRCs/imports, including the existing15-entry coverage gap.

Those results show a possible capture implementation, **not a fix for measured
ordinary UDP loss**. Reassembling arbitrary overheard protected traffic expands
the receive path without established benefit. The candidate is held under
`scratchpad/out/awdl-rx-scatter-0020-20261114`, outside the active kernel patch
series. No active0020 boot tool remains. No boot/staging approval is requested.
The module/patch/test/source evidence is retained as research;0019 remains the
current tested kernel candidate.

## Demonstrated tool defect repaired

Both interrupted traffic trials killed the UDP probe before it printed its final
summary. Consequently neither had authoritative final loss/error totals. The
repair is confined to the measurement helper/controller:

- SIGTERM stops new sends and drains outstanding replies for at most2s, once.
  Repeated signals do not extend that deadline. Final counts use actual sends,
  not the300 planned requests. The result explicitly says interrupted and still
  exits failure even if every packet already sent arrives.
- SIGINT aborts immediately for a new firmware assert/reset/panic, unapproved driver ERROR or unreadable
  diagnostic state. It emits a summary with loss unknown and an outstanding count;
  it does not pretend to have completed a receive drain.
- The controller selects that immediate abort for a fresh hard fault/error, after filtering only the already-approved exact
  diagnostic records. For other
  stops it uses the bounded drain before completing normal session cleanup. Both
  modes stop new traffic. No warning or packet-failure gate was relaxed.
- Full ordinary runs keep their original planned schedule and receive deadline.
  The packet format,512-byte payload validation, rate and token-bound responder
  behavior remain unchanged.

Fourteen PC checks pass: the existing protocol/integrity/controller cases plus
interruption with a delayed reply, repeated-stop deadline, hard immediate abort,
and the real cleanup's hard-fault signal selection (including ignoring an old
pre-test fault). Static AArch64 helper build passes Wall/Wextra/Werror.

Prepared bundle: `scratchpad/out/awdl-data-drain-0019-20261114`.
Helper SHA256:9c493a7ff8d31db874b3dbe06bffbb64cc6198ccf554af6cebcaf68cea8153d4.
This helper is not installed or staged. No claim that the actual network fault
is fixed follows from the tool tests.

## Proposed next comparison — separate approval required

Use the already-loaded0019 and restored0018 disk image, the same temporary
scan-recovery add-on and unchanged strict gates. No Mac, kernel installation,
reboot, permanent program update or warning allowance is needed.

Finish transfers, close Media Share, keep phone and PC connected to the router,
and allow USB. The one-shot test first checks300 ordinary UDP echoes and60 ICMP
replies with monitoring off, then repeats with monitoring and one explicit scan.
If either case stops, capture a defensible final/abort summary rather than
losing the probe state. Duplicates, loss, invalid data, unexpected warnings,
partial-A-MSDU warnings and segmented RX warnings remain failures. No full
comparison PASS can result from an interrupted phase.

About two minutes plus setup/cleanup, with up to2s additional drain on a soft
stop. Hard faults skip the drain; any firmware assert/reset/panic or failed
recovery prevents further testing. Original services are restored only when
radio ownership/reader state is safe, then hashes, idle APIs, router and gateway
are checked. Return to0018 in memory would still require a separately approved
reboot;0018 remains on disk.

```sh
# Offline only:
python3 addons/airdrop/tools/run-awdl-data-comparison.py --check
# Only after explicit approval for staging and this new comparison:
python3 addons/airdrop/tools/run-awdl-data-comparison.py --phase stage --approved
python3 addons/airdrop/tools/run-awdl-data-comparison.py --phase run --approved
# After phone cleanup:
python3 addons/airdrop/tools/run-awdl-data-comparison.py --phase collect --approved
```

Fresh stage:`/opt/awdl-data-drain-0019-20261114-r1`; existing used stages are
preserved. USB-bound strict-host SSH uses phone192.168.2.16 via
enxca6f9409a98d (`--usb enxca6f9409a98d`). The PC responder
binds192.168.31.239 and expires within180s; a bind/preflight failure refuses the
radio launch. No firewall or Wi-Fi state is changed automatically.

| Gate | Result |
|---|---|
| Foreign frame/descriptor correlation |PASS, offline assertions|
| Assembler research |HELD, not an approved/proposed phone candidate|
| Updated measurement/controller checks |PASS14/14|
| New helper on phone / new comparison |NOT RUN|
| Remaining UDP loss cause |UNKNOWN|

## Approved comparison result — 14 November, 14:16–14:18 UTC

**FAIL in the normal-Wi-Fi control; monitoring and the planned scan never started.**
The measurement repair worked on the phone: TERM stopped sends and completed its
bounded drain, preserving an interrupted failure summary.

| Measurement | Observed |
|---|---|
| UDP planned / actually sent | 300 / 294 |
| PC unique requests echoed once | 294; zero duplicate requests |
| Phone unique replies / duplicate events | 278 / 1 (sequence 286) |
| Replies absent after drain | 16, sequences 0–15 |
| Invalid data / send errors / receive errors | 0 / 0 / 0 |
| Validated reply latency p50 / p95 / maximum | 14.945 / 198.291 / 341.225 ms |
| Concurrent PC ping | 59 sent, 55 received; no duplicate indication |
| Monitor phase / explicit scan | NOT RUN |
| Cleanup / router recovery | SAFE=1, RECOVERY=0; 3/3 replies |

The fresh partial-A-MSDU warning was `RX SN=1381, dropped=1, pull back WinStart
1382` at uptime 56810.294704. It remained a strict failure. The duplicate and
warning occurred in the same control window; the logs do not identify that
802.11 sequence as the duplicated UDP packet. Missing probe replies were the
first sixteen requests; the warning near the end cannot establish their cause.
No new firmware assert/reset/panic was recorded in the collected test interval.

The ordinary-data problem is therefore observable with the AWDL roles inactive
on loaded0019. This does not prove0019 introduced it, or establish whether the
router, PC path, driver or firmware caused each loss/duplicate. The prior clean
controls do not erase this failure. Neither0018 nor0019 has a stability PASS.
A matched ordinary-data control on0018 was originally proposed. The owner
subsequently requested forward-only fixes; that comparison reboot is no longer
planned. No repeat or reboot was performed automatically.

Final identity/idle checks passed:0019 is still loaded,0018 remains on disk,
original installed programs/configuration match their saved hashes, both
original services are active, APIs/roles are idle and no capture reader is held.
A fresh final gateway check passed3/3. No permanent program/kernel change was
made. Temporary test files are retained for evidence.

Evidence: `scratchpad/out/awdl-data-comparison-collect-20261114T141836Z/result.json`,
`phone/controller.log`, `phone/visit/baseline-udp.jsonl`,
`phone/visit/baseline-ping.txt`, `final-state.stdout`; host responder logs in
`scratchpad/out/awdl-data-comparison-run-20261114T141648Z`.

Both finite PC responders expired normally: baseline294 valid/echoed, zero
duplicate/invalid/foreign requests; monitor0 requests. Their ports are closed.

## Offline investigation of the failed baseline

Requested after the reboot proposal; **no further phone access, reboot or radio
experiment** was performed. Source below is the saved0019 tree
`/tmp/gen4m-awdl-rx-disposition`, with an independent0018 comparison against
`/tmp/gen4m-awdl-rx-diagnostic`.

### A source-level duplicate-admission risk is reproducible

`nic/que_mgt.c:5002–5031` (`qmDetectPartialAmsdu`) recognizes a previously
indicated SN, window start SN+1, and matching popped/dropped subframe counts.
It then decrements the receive window. It does **not** check the incoming payload
format or establish that the prior delivery was part of an aggregate.
`qmPartialAmsduSetPopOut` at4977 also counts an ordinary MSDU as a pop-out.

An ordinary frame N can therefore establish pop count1 and window N+1. A
behind-window copy establishes drop count1 (`qmInsertReorderPkt:5292`). A
subsequent same-N copy satisfies the partial-aggregate recovery predicate and
rewinds the window even with ordinary-MSDU format0, or first-subframe format3.
The caller at5088 then treats it as within-window; when its queue is empty,
`qmInsertFallWithinReorderPkt:5397` inserts it, and the pop path at5643 can
indicate it again. This is a source-level admission route, not proof that the
saved phone packet followed that route.

The earlier duplicate filter does not guarantee protection here:
`nic/nic_rx.c:1077–1120` explicitly returns FALSE for QoS data with a BA entry,
leaving duplicate handling to hardware/reordering. The actual four partial-
A-MSDU state/predicate functions are identical in saved0018 and0019;0019's three
disposal corrections do not change this path.

Offline reproduction extracts those functions unchanged and checks ordinary,
first/middle/last payload formats at SN1381 and wrap SN4095, with a negative
predicate check before the matching drop. **25 assertions pass with address and
undefined-behavior sanitizers**, reproducing the unjustified ordinary/first
rewind. This harness tests the predicate/state functions; it does not execute
the complete receive dispatcher, firmware, or a live frame replay.

Reproduce on the PC:

```sh
python3 scratchpad/out/awdl-partial-amsdu-audit-20261114/reproduce.py
```

Extracted source hash,0018 equality check and explicit limits are recorded in
that folder's `source-check.json`; output is `reproduction.log`.

### The two observed symptoms have different timing

The missing UDP replies were exactly0–15, while ping lacked0–3: about the first
3.2 seconds of PC-to-phone responses. The PC received and echoed all requests;
that proves local send success, not over-the-air delivery. UDP16 was the first
validated reply. The probe reported zero malformed packets or socket errors,
and ICMP independently confirms a startup response gap.

The UDP286 pair arrived24.882 and25.061ms after its send, only0.179ms apart,
about57.2s after the first PC request. Its proximity to the partial-A-MSDU
warning makes the recovery path a credible suspect. The saved records lack
per-frame UDP identity, payload format, TID and retry/packet-number evidence,
so neither SN1381=UDP286 nor the exact admission path is established.

Decoded stock telemetry (`os/linux/gl_kal.c:12648–12679`) further separates the
symptoms. Between uptimes56753.708 and56758.827, behind-drop remains1,
ahead-drop0, duplicate-drop0 and total-drop7508. At56810.380, after the warning,
behind-drop is4 and total-drop7511; the other two remain0. Thus the sampled
host reorder/drop counters do not account for the initial sixteen missing
responses, while three behind-window drops accompany the later window.
These are coarse global samples, not packet-specific proof. Values are saved
in `awdl-partial-amsdu-audit-20261114/counter-evidence.json`.

### Decision

Do not reboot merely to change0019 to0018 as a proposed fix: the suspect
recovery functions are identical. A matched0018 control could still establish
behavior differences, but cannot isolate this shared path by itself.
Do not ship a broad aggregate-disable or payload-only workaround. Rejecting
ordinary/first-frame rewinds would address the demonstrated predicate error,
but does not by itself establish safe handling of a retried aggregate tail.
A complete correction needs replay tests covering valid late aggregate tails,
retried whole aggregates, duplicates after window advance, and wraparound.
Packet-specific bounded diagnostics would be needed to link the live duplicate
to that path; the startup gap also needs PC transmit/neighbor evidence versus
phone receive evidence. These remain separate unresolved questions. No new
kernel patch, deployment candidate or warning waiver was made in this audit.

## Forward candidate0021 — partial-aggregate recovery guard

Owner direction: advance fixes through newer versions; do not revert to0018 for
troubleshooting. Candidate0021 is based on0019 and does **not** include the held
0020 scatter experiment. No phone access or deployment took place in this work.

Patch: `addons/airdrop/kernel/0021-gen4m-partial-amsdu-recovery-guard.patch`.
Two source files change: one private byte in each host BA record remembers the
last indicated payload format; initialization resets it, and each recorded
pop-out updates it. Window recovery now requires that prior format to be FIRST
or MIDDLE, and the incoming format to be MIDDLE or LAST, before the existing
same-SN, adjacent-window and leading-drop-count checks. Ordinary packets,
new aggregate beginnings, completed aggregates and unknown formats cannot
trigger this recovery path. Valid late continuations keep the existing recovery.
No vendor operation, firmware command, BA scheduling policy or monitor ownership
behavior changes. This is a targeted recovery guard, not an aggregate-disable.

| PC gate | Result |
|---|---|
| Actual four state/predicate functions, ASan/UBSan |311 checks,0 failures|
| Same contract against0019 |192 failures; expected negative control|
| Existing actual drop-disposition functions |28 checks,0 failures|
| Existing receive observer tests |PASS|
| Two-file patch replay against0019 |Exact match to built source|
| Compiler/modpost warnings |Same records as0019; no new warning|
| Vendor-operation implementation |Byte-identical to0019|
| Vermagic |6.12.38-4k SMP preempt mod_unload modversions aarch64|
| Legacy and extended version tables |390 each;0 recorded CRC mismatches|
| Imports compared with stock |404/404;0 new|
| Full version coverage |INCOMPLETE: same15 missing strong-import entries|
| Source/binary compatibility with0019 tables/imports |Identical tables/import set|
| Phone boot, live duplicate behavior |NOT TESTED|

The recovery matrix covers prior/incoming formats0–4, sequence1381,0 and4095,
no leading drop, matching/mismatching subframe counts, a late LAST following a
partial FIRST/MIDDLE delivery, completed whole-aggregate replay, stale/different
SN, nonadjacent windows and null inputs. It calls extracted actual state and
predicate code; window advancement is explicitly modeled, not a full firmware
or receive-dispatch replay. Therefore the checks establish the targeted decision
contract, not end-to-end AirDrop correctness or that every retry pattern is safe.

Bundle: `scratchpad/out/awdl-partial-guard-0021-20261114`.
Module: `wlan_awdl_partial_guard_0021.stripped.ko`.
SHA256:`2be6a5510819f8d411a7dd40985626f0e5edfa6f4cfe0bc7290db949eac9c577`.
Build ID:`9e4cc77a0baa74bba26c41e50fbf76320ccbdd84`.
The bundle includes source snapshots, exact patch, build/check logs, compatibility
report and hashes. The15-entry ABI coverage gap is retained, not hidden by
copying CRC entries. No staging/boot controller was created or invoked.

PC commands:

```sh
python3 addons/airdrop/kernel/tests/run-partial-amsdu-tests.py /tmp/gen4m-awdl-partial-guard
python3 addons/airdrop/kernel/tests/run-rx-disposition-tests.py /tmp/gen4m-awdl-partial-guard
python3 addons/airdrop/kernel/tests/run-rx-diag-tests.py /tmp/gen4m-awdl-partial-guard
```

The new guard closes the demonstrated ordinary/completed-frame recovery hole.
Whether it removes the observed phone duplicate is **unverified**; the saved
frame metadata does not identify the triggering packet's format. Startup loss
of UDP0–15/ICMP0–3 is **unresolved** and is not claimed fixed by0021.
After a separately approved installation/reboot and normal-Wi-Fi verification,
the next independently approved experiment should be an ordinary-data control
on0021. Monitoring/scan comparison is gated on that control passing; discovery
and user file-transfer checks come later. Do not waive duplicates, partial-
aggregate warnings or initial losses to obtain a PASS. No additional phone
experiment or reboot is authorized by these PC results.

## Owner-approved0021 installation — activation pending

On14 November at14:38–14:40UTC, the owner requested installation. USB-bound
preflight passed loaded0019, on-disk0018, original programs/configuration,
idle roles/no reader, inactive guard and router36 with3/3 gateway replies.
The built0021 module was uploaded and hash-checked. The prior on-disk file was
preserved at `/opt/awdl-partial-guard-0021-install/prior-on-disk.ko` (0018 hash
`1c8a5e830043fff5894b698790700c3b6b2a5a015d99f41e87fc5d088ef53225`).
The target module was replaced by a same-directory atomic rename after hash
verification, preserving its original mode/ownership. Installed0021 SHA256 is
`2be6a5510819f8d411a7dd40985626f0e5edfa6f4cfe0bc7290db949eac9c577`.
No depmod was needed: module name/path and dependency/import set are unchanged.

Post-install checks passed original program/config hashes, active original
services with idle API/roles and no reader, and3/3 gateway replies
(4.378/8.677/9.452ms). Loaded identity is still0019, as expected.
No live module reload, reboot, service restart, monitoring/scan experiment or
automatic restore/rollback was performed. The prior module is only a saved
file; no future version downgrade is planned. Reboot activation still needs
separate explicit approval under the owner's device rule.

Evidence:`scratchpad/out/awdl-0021-install-20261114T143813Z` contains preflight,
exact install commands, installed hashes, post-install checks and a prepared
read-only postboot check. The build-time bundle verification remains a PC-build
snapshot; this section and the install evidence record later deployment state.

## Approved0021 activation — PASS boot/normal-Wi-Fi gate

The owner explicitly approved one reboot to activate0021, without a monitoring
or traffic trial or automatic restoration of an older version. The request was
sent at14:40UTC on14 November; after the owner unlocked/allowed USB, verification
completed at14:51UTC. Loaded build ID is
`9e4cc77a0baa74bba26c41e50fbf76320ccbdd84`; the installed module hash remains
`2be6a5510819f8d411a7dd40985626f0e5edfa6f4cfe0bc7290db949eac9c577`.
Both in-memory and on-disk versions are now0021.

Original program/config hashes match. Both original services are active; the
add-on API is idle, all queried AWDL roles inactive, and no ICS reader is held.
Router association is retained on36; gateway check passed3/3 at
5.033/1.435/13.409ms. Guard service is inactive with no armed restore hook.
Collected dmesg contains no matched firmware assert/reset, kernel panic/BUG,
unknown-symbol or symbol-version mismatch. This is a check of the captured log,
not a guarantee against future faults. Existing build-time15-import version-
coverage limitation remains; no missing-version message appeared in this log.

No live module reload, monitoring, scan or traffic trial ran. The approved
activation is complete; duplicate suppression in actual traffic and the startup
response gap remain unverified. The next separate experiment should be a bounded
ordinary-data baseline on0021 before enabling monitoring, with fresh explicit
approval. No downgrade is planned.

Evidence:`scratchpad/out/awdl-0021-activation-20261114T144011Z` contains preboot
checks, reboot request, postboot checks, identity, dmesg, service journal and
`result.json`. USB changed to `enx9ec91100c988` (host192.168.2.11;
phone192.168.2.16); future commands must re-check that interface instead of using
the pre-reboot USB name.

## Approved0021 ordinary-data baseline — clean counts, gate NOT PASS

The owner approved the next normal-Wi-Fi test. A fresh one-shot baseline was
staged at `/opt/awdl-baseline-0021-20261114-r1`, using the same hashed measurement
helper and a fresh responder token. Driver0021 remained loaded/on disk. No
monitor enable/stop, explicit scan, service restart, configuration edit, kernel
replacement or reboot occurred. Preflight and postflight identity/idle checks
passed. The finite PC responder expired and its UDP port is closed.

| Baseline measurement | Observed |
|---|---|
| UDP actual sends / unique replies |300 /300|
| UDP duplicates / invalid / send or receive errors |0 /0 /0|
| UDP absent after completed stop drain |0|
| UDP first reply |sequence0,1207.263ms|
| UDP latency p50 / p95 / maximum |43.629 /211.129 /1207.263ms|
| Ping sent / received / duplicates |60 /60 /0|
| Ping maximum latency |1205.668ms|
| PC requests / echoes / duplicate requests |300 /300 /0|
| Timer lateness |20ms, exceeds approved1–16ms allowance|
| Overall gate |NOT PASS; manually stopped, interrupted summary|
| Cleanup |CASE_EXIT=143 SAFE=1 RECOVERY=0|
| Gateway recovery / final recheck |3/3; final3/3 at7.552/4.802/8.293ms|

At uptime783.701547 the timer warning carried next483688/current483708. The
inherited `traffic_diagnostics` second-stage sed filter erased every warning
with that timer text, even if the first filter had rejected its lateness.
I found this during the live check and stopped the controller with TERM. The
bounded drain finished; all300 sends/replies and60 pings had completed by then,
but the run is interrupted and **cannot be promoted to PASS**. This was a
controller stop-policy defect; it is not evidence of firmware failure, nor a
reason to expand the approved warning allowance. The observed response delay
also remains material despite zero loss. No firmware assert/reset was matched
in the collected interval.

The PC generator now removes that unconditional timer waiver. Its first filter
retains the exact existing1–16ms/wraparound allowance; rejected timer records
survive to the strict gate. New end-to-end filter regression covers1,16,17,20,
100ms, zero lateness and wraparound. All15 measurement/controller tests pass;
the same regression fails against the frozen used controller, confirming the
counterexample. No fixed controller was staged and no retry ran. Any future
controller must be regenerated from the corrected generator, not copied from
the frozen used baseline bundle.

This one baseline had no duplicate or missing replies, unlike the failed0019
baseline, but does not establish causality or stability. The startup packet
loss did not recur; an approximately1.2s startup delay remained. Next is a fresh
separately approved ordinary-data baseline with the corrected gate, before any
monitoring comparison. Driver0021 stays installed and loaded; no downgrade is
planned.

Evidence:`scratchpad/out/awdl-baseline-0021-20261114`, including `result.json`,
original controller and phone archive, PC echo summary, manual stop record,
final-state checks, fixed-filter test output and negative-control failure.

## Approved corrected-gate baseline repeat — stopped on wake retry error

The owner approved one repeat. Fresh stage:
`/opt/awdl-baseline-0021-20261114-r2`; artifact/evidence folder:
`scratchpad/out/awdl-baseline-0021-20261114-r2`. The frozen prior controller was
copied with only its unconditional timer-deletion rule removed, a new stage and
a fresh token. The corrected end-to-end bounded-timer regression was run on the
**actual new controller** and passed before staging. No timer allowance changed.

The test stopped automatically around20s, before completing its minute, on:

```text
[3647.576049] asicConnac2xLowPowerOwnClear:(HAL ERROR) EINT trigger failed [0x14014401]
```

101 UDP requests had been sent and101 unique replies validated, zero duplicates,
invalid data or socket errors. Per the immediate-error policy SIGINT skipped the
receive drain: the summary reports `lost:null`, `outstanding_at_abort:0`, not a
completed loss result. Ping was20/20 with no duplicates. First UDP reply was
sequence0 at1210.092ms; p50/p95 UDP44.422/211.663ms, maximum1210.092ms. Ping
maximum1209.148ms. Startup loss was not observed, but the roughly1.2s delay
remains and the minute-long gate did not pass. No partial-A-MSDU warning or
matched firmware assert/reset/panic was found in the collected test interval.

Cleanup:`CASE_EXIT=1 SAFE=1 RECOVERY=0`; gateway3/3, final independent identity/
idle/service/Wi-Fi recheck PASS with gateway4.528/9.866/9.328ms.0021 remains
loaded and installed. No monitor/scan command, service/config change, kernel
replacement, reboot or downgrade ran. No retry or policy relaxation followed.

### Meaning of this error, verified source versus inference

`chips/common/cmm_asic_connac2x.c:1210–1291` implements the low-power ownership
clear. Under `CFG_CHECK_DRVOWN_EINT`, it requests driver ownership and checks
wake/debug registers. At1272 it logs this message when debug bits0 and10 are
both set, then may retry (`LP_OWN_EINT_CHECK_RETRY_CNT=2`, delay156us; constants
in `include/pwr_mgt.h:52–53`). The final ownership result comes from a later
register read at1286–1290. Therefore this log is a **wake retry diagnostic**, not
alone proof that the final ownership result was failure. The whole source file
is byte-identical to the saved0018 tree;0021 did not alter this code.

The exact message/value is also present in older saved evidence, for example
`awdl-auto-a2c-20261112T222424Z/kernel-before.txt:2416`. That establishes it predates
0021, not that it is harmless or approved for filtering. In this trial a nearby
ICMP request is logged before it, followed by successful TX DONE and its reply
at3647.609366 (sequence0x0011). Continued radio operation is observed; recovery
of this specific ownership call is an inference because its returned boolean
was not logged. No additional wake/debug logging was enabled on the phone.

The exact error remains a test failure. Before more live repeats, inspect the
wake retry path and the persistent startup delay offline; do not keep expanding
waivers to manufacture a clean run. The duplicate guard remains a forward fix
with encouraging but incomplete live packet evidence.

The finite PC responder expired normally:101 valid requests echoed once, zero
duplicate/invalid/foreign requests; its UDP port is closed.

## Continued investigation: ARP startup timing and candidate0022

Owner asked to continue investigation and prepare solutions after test failures.
This follow-up used saved logs/source, PC builds and simulations only. No new
phone command, installation, reboot, radio experiment or warning waiver ran.

### Startup burst: address resolution is the proximal bottleneck

The first0021 baseline sends an ARP request at751.548201, retries at752.570767,
and receives the PC's ARP reply at752.749692:1201.491ms from the first request.
ICMP sequence0 is handed to the TX path at752.750124, just0.432ms after that
reply, and answered at752.754740. The PC receives UDP0–6 in a2.891ms burst.
The phone's UDP RTTs fall1207,1007,808,609,408,208,8ms. This ties that startup
queue release directly to completed phone-to-PC address resolution, rather than
a1.2s receive-reorder operation.

In the repeat, the PC receives requests0–6 over1132.715ms, but their replies are
again delivered in a burst. At3631.739783 the phone receives the PC's broadcast
ARP request and replies0.387ms later; ICMP0 reaches the phone3.139ms after its
ARP response. This supports resolution/queuing on the return path. Why the
initial ARP exchange is delayed/lost still needs PC neighbor/wire evidence;
firmware power saving, AP buffering and host behavior have not been isolated.
The earlier0019 lost-prefix trial likewise contains a PC ARP request shortly
before responses resume, but lacks PC neighbor/packet logs. That is a lead, not
proof that all earlier lost replies were solely ARP failures.

Computed timelines and exact saved records:
`scratchpad/out/awdl-startup-wake-audit-20261114/startup-timeline.json`.
The PC route confirms the phone is a directly attached LAN neighbor. No neighbor
cache, static ARP entry, power-save policy, router channel or connection was
changed. The PC has no `iw` command on PATH, so its power-save state was not
verified. A future approved traffic experiment should capture bounded PC
ARP/UDP/ICMP plus before/after neighbor state, retain cold-start loss/latency,
and distinguish that phase from steady traffic. Do not silently prime caches,
exclude initial losses, or change power policy as a supposed kernel fix.

### Wake diagnostic: confirm outcome before assigning error severity

The actual caller in `os/linux/hif/common/hal_pdma.c:665–709` calls ownership
clear, then resets its local result and polls ownership separately. The old
helper's EINT ERROR precedes even its own final ownership read; the message can
therefore occur on a successful ownership acquisition. Conversely, an error
must remain when that final read does not confirm ownership.

Forward candidate0022, applied after0021, changes only
`chips/common/cmm_asic_connac2x.c`. It remembers the number/status of EINT retry
checks, performs the existing final ownership read, and reports:

- INFO `EINT trigger recovered ... owner=...` only when that read confirms
  ownership acquired (the existing returned boolean is TRUE).
- ERROR `EINT trigger failed ... attempts=... owner=...` when it does not.

The sampled state is included in either outcome. The helper's returned result,
register-read/write order, retries and waits remain unchanged. This is an
outcome-reporting correction, not a cure for hardware wake failures or the ARP
delay. The later caller can still fail; its failures remain errors. No test
filter was changed to ignore this message, and the strict timer fix remains.

### PC validation and artifact

`run-wake-result-tests.py` extracts the actual old/new helper bodies and simulates
register results. Across EINT enabled/disabled and force-IRQ enabled/disabled,
**2640 checks pass**, including successful retries, repeated/exhausted checks,
confirmed ownership failure, absent retry bits, already-awake MCU and no-LP
hardware. Hardware I/O traces, delays and returned booleans are compared against
0021 and match exactly in these cases; logs distinguish the verified outcome.
The regression fails on unmodified0021 as expected. This simulation does not
establish the actual phone register values or physical wake-up timing.

The311 partial-aggregate and28 disposition checks and existing RX observer tests
also pass. Exact one-file patch replay matches built source. The kit build and
module vermagic pass;404 imports match stock, zero new imports and zero recorded
CRC mismatches. Both390-entry version tables equal0021; the same15 strong-import
version entries remain missing, so strict full ABI coverage is still false.
Compiler/modpost warning records match0021 after directory normalization.

Patch:`addons/airdrop/kernel/0022-gen4m-wake-retry-outcome.patch`.
Bundle:`scratchpad/out/awdl-wake-result-0022-20261114`.
Module:`wlan_awdl_wake_result_0022.stripped.ko`.
SHA256:`43f183ed1922dc182c4e0fe420fc128860c0337397af0dfcff7e3f7a797d3e31`.
Build ID:`2992b9c1a19fe33283ed70ad4922c90ca9ee6345`.

The bundle contains source, checksummed patch/module, build/test reports and
syntax-checked preinstall/install/postinstall/postboot checks. Nothing has been
staged. The installation plan preserves0021 as a passive backup, atomically
installs0022, and verifies it before any explicitly approved reboot. No automatic
version restore is armed. No radio/scan/monitor/traffic trial is part of this
installation/activation gate. Current phone remains0021; the next phone action
requires explicit approval under the owner's standing rule.

## Approved0022 installation/reboot — postboot verification pending

The owner explicitly approved installation and one reboot without a traffic
trial or automatic rollback. On14 November at18:56EET, preinstall identity/idle
and Wi-Fi checks passed.0022 was atomically installed and hash-verified;0021
was preserved only as `/opt/awdl-wake-result-0022-install/prior-on-disk.ko`.
Postinstall checks confirmed0022 on disk,0021 still in memory, original services
idle and gateway3/3 (7.488/11.930/11.629ms). The approved reboot request succeeded.
No live reload, monitoring/scan experiment, automatic restore or extra reboot
ran. Awaiting owner unlock/USB for loaded identity and normal-Wi-Fi verification.
Evidence:`scratchpad/out/awdl-0022-activation-20261114T165620Z`.

## 0022 activation verified; next baseline prepared

After the owner selected Developer mode/USB networking, the phone enumerated
RNDIS with interface `enx22d9a29da843`, PC192.168.2.3. The earlier USB storage
mode had prevented SSH verification; no additional reboot or driver change was
needed to restore USB networking.

At19:03EET on14 November, loaded build ID
`2992b9c1a19fe33283ed70ad4922c90ca9ee6345` and on-disk hash
`43f183ed1922dc182c4e0fe420fc128860c0337397af0dfcff7e3f7a797d3e31` matched0022.
Original program/config hashes matched, original services were active and idle,
all queried AWDL roles inactive with no reader, and router36 gateway3/3 passed
(5.015/9.464/2.975ms). Guard remained inactive with no armed restore hook.
Collected dmesg matched no firmware assert/reset, panic/BUG, unknown-symbol or
symbol-version mismatch. No EINT outcome appeared in that captured log; boot
verification does not yet verify the new message under a live retry.
No traffic, monitor or scan trial ran.0022 remains active and installed.
Evidence:`scratchpad/out/awdl-0022-activation-20261114T165620Z/result.json`.

The next baseline is PC-prepared at
`scratchpad/out/awdl-baseline-0022-20261114-r1`, target
`/opt/awdl-baseline-0022-20261114-r1`, fresh token, same validated helper and
strict corrected gate. The actual new controller's timer regression passes.
It requires0022 identities, original idle services and router36. Nothing has
been staged or launched. One minute of ordinary UDP/ICMP only; no monitor,
explicit scan, service/config change, install, reboot or downgrade is included.

To locate ARP delays, the prepared PC-only `start-pc-capture.sh` uses tcpdump on
wlp0s20f3 with endpoint/ARP/UDP41494/ICMP filtering,128-byte snapshots,3000-packet
cap and100-second limit, plus before/after read-only neighbor snapshots. The
filter and script syntax were checked offline. `sudo -n` refused because local
authentication is required, so capture has not started. The owner must run that
script in a PC terminal and enter any password locally; none is requested in
chat. Capture should report listening before explicit approval to launch the
phone baseline. No neighbor cache or power policy is altered. Preserve the
cold-start counts/delay and any stopped-run result, regardless of outcome.

## 0022 one-minute normal-data baseline — PASS under existing gates

The owner approved the baseline and started the bounded PC capture; launch
checked that tcpdump was active and the capture header existed. Fresh target
`/opt/awdl-baseline-0022-20261114-r1` ran once. No monitoring, scan, service
restart/config edit, module replacement or reboot occurred. Existing exact
stock-message policy and strict bounded-timer rule were unchanged.

| Baseline gate/measurement | Observed |
|---|---|
| Controller / cleanup |CASE_EXIT=0 SAFE=1 RECOVERY=0|
| UDP sent / unique replies |300 /300|
| UDP loss / duplicates / invalid / socket errors |0 /0 /0 /0|
| UDP p50 / p95 / maximum |39.814 /210.618 /268.137ms|
| First UDP reply |sequence0 at92.097ms|
| Ping sent / received / duplicates |60 /60 /0|
| Ping min / mean / maximum |1.976 /49.274 /316.509ms|
| Finite PC responder |300 valid requests echoed once; no duplicate/invalid/foreign|
| Recovery / final independent check |PASS, gateway3/3 both times|
| Installed and loaded driver |0022 retained|
| Partial-A-MSDU / segmented / EINT retry diagnostics |None in collected interval|

The existing exact `Polling conn_infra ID failed. (0xdeadfeed)` records were
retained under the previously approved policy. A timer record late12ms was
recorded within the unchanged1–16ms allowance. This is not a claim of zero log
warnings/errors. No matched firmware assert/reset/panic occurred. No EINT retry
occurred, so the newly classified recovery message was **not exercised** by this
run. No claim that every hardware wake scenario is stable follows.

The PC pcap captures the startup and request/echo sequences0–204 once each:
410 matching UDP packets, independently confirmed by tcpdump and the offline
pcap decoder. Its100s timer began before the phone launch and expired about19s
before the traffic ended; sequences205–299 are **outside capture coverage**,
not evidence of loss. Phone and responder logs cover all300 exchanges. Thus the
ordinary-data gate passes, but full-run packet capture is incomplete. Future
full-duration captures should check sufficient timer time remains before
launch, or use a ready/launch handshake; do not infer packet loss from this tail.

At startup, the PC received the phone's ARP request and emitted its ARP response
19 microseconds later. The first PC UDP echo follows its request in0.148ms.
Phone-side ARP TX/RX records are88.202ms apart, consistent with the first UDP
RTT92.097ms. The earlier1.2s startup burst did not recur. These observations
rule out slow PC userspace response in this startup exchange, but do not locate
all link/AP/power-save delay. No ARP cache was primed or changed for the trial.

Evidence:`scratchpad/out/awdl-baseline-0022-20261114-r1` contains original
controller, used archive, final state checks, responder summary, neighbor
snapshots, pcap, `analyze-capture.py`, `capture-analysis.json` and `result.json`.
The PC responder expired and its port is closed. This is one clean ordinary-data
baseline, not overall connected-AWDL stability or file-transfer proof.

### Next bounded experiment prepared, not run

`scratchpad/out/awdl-monitor-data-0022-20261114-r1` holds a fresh frozen controller,
token, the existing scan-recovery add-on binary and validated UDP helper. It
references this recorded baseline PASS, then proposes one minute of monitoring
plus ordinary data and one explicit scan. No Mac or PC capture is required.
The existing temporary service override/cleanup restores the installed programs
and original services;0022 stays installed/loaded. No permanent update/reboot,
channel visit, version downgrade or file transfer is included. The actual new
controller passes5 relevant policy/readiness/cleanup PC tests. It has not been
staged or run; explicit approval is still required for this separate experiment.

## 0022 monitoring plus requested scan — FAIL, investigation continued

The owner approved one minute with the temporary scan-recovery add-on, ordinary
UDP/ICMP traffic and one explicit scan. Fresh target:
`/opt/awdl-monitor-data-0022-20261114-r1`. The one-shot run stopped around30s;
0022 was retained and original installed programs/configuration/services were
restored. No kernel install, reboot, live reload or automatic version restore.

| Measurement | Observed |
|---|---|
| UDP sent / PC requests echoed once |150 /150|
| Phone unique replies / absent after2s drain |116 /34|
| Duplicates / malformed data / socket errors |0 /0 /0|
| UDP p50 / p95 / maximum RTT |56.812 /322.085 /506.680ms|
| Ping |30/30, no duplicates; maximum602.353ms|
| Requested scan RPC |Executed, exit success/empty stdout|
| Overall gate |FAIL, not a full minute|
| Cleanup |CASE_EXIT=1 SAFE=1 RECOVERY=0|
| Gateway recovery / final independent recheck |3/3; final4.321/9.931/8.156ms|

The first missing replies include0,1,19,20,23,24,35,36,41,42—before the requested
scan. Every one reached the PC and was echoed exactly once, so the planned scan
alone cannot explain the loss. This establishes local PC send success, not
physical delivery over the AP. The final150-send summary is interrupted but has
a completed bounded drain;34 is a measured absence at that cutoff. No matched
firmware assert/reset/panic occurred. The finite responder expired normally
and no listener remains.

### Corrected interpretation of the recovery abort

The controller samples RF state about every2s and accumulates a gap until it
samples a fully live role. Its samples missed the brief reacquisitions. The
add-on journal records pause/recovery pairs at17:14:21.919/26.930UTC and
17:14:31.919/36.925UTC, about5.010s and5.005s. Its source confirms that the recovery
message follows a successful live-state confirmation. Therefore the controller's
approximately15s unbroken *sample gap* is not proof of a continuous15s firmware
stall. Its conservative guard nevertheless stopped this run. Do not increase
its allowance or convert this failed run to PASS: the packet loss independently
fails the ordinary-data gate.

### Additional read-only investigation after cleanup

A post-test read of `/proc/net/snmp` reported cumulative IPv4 UDP InErrors0,
RcvbufErrors0 and InCsumErrors0; this is not explained by recorded UDP checksum
or receive-buffer errors. Interface and IPv6 counters were saved too.
Driver telemetry changed by12 behind-window drops and664 class-error drops,
plus8946 non-interesting monitored frames, while34 probe replies were missing.
These are global counters and cannot identify the lost probe packets. The
partial-A-MSDU/monitor warning text provides no such per-packet correlation.
No unrelated-frame drop was assumed to be our UDP loss.

Evidence:`scratchpad/out/awdl-monitor-data-0022-20261114-r1`, including full used
controller/archive, journal/RF samples, endpoint summaries, complete missing-
sequence list in `result.json`, final state checks and network counters.

### Prepared solution for the evidence gap: bounded interface packet tap

A new temporary native tool, `addons/airdrop/tools/awdl-stack-probe.c`, receives
IPv4 packets from an AF_PACKET/SOCK_DGRAM socket bound only to wlan0. It does
not enable promiscuity, use ICS, transmit, change radio settings or alter packet
disposition. It accepts only the test peer/local IPv4 addresses, reply source
port, fresh token and complete512-byte deterministic payload. It records only
sequence, IP ID, packet type, duplicate flag and receive time; no payload dump.
Socket receive/drop/error statistics are reported. It is bounded by35s in the
prepared controller, at most100000 examined packets, sequence0–599 and a90s
maximum CLI duration. This helper has not been staged or run on the phone.

Prepared diagnostic: ten-echo normal-Wi-Fi control to calibrate that this tap
sees the replies the UDP socket sees, then100 requests/20 pings during20s of
monitoring, with **no requested scan**. Natural scans/context loss remain
possible and are recorded; the existing role/diagnostic guards remain unchanged.
Capture readiness and error/drop results are mandatory. Any failed calibration
prevents the monitoring phase. Cleanup waits for the UDP stop/drain, closes the
tap, safely releases RF ownership and restores original services.0022 stays.
No kernel installation/reboot, Mac or PC sudo capture is needed.

Interpretation is conditional:

- Matching replies at the interface tap but absent at UDP focus the search after
  that tap: packet type/addressing, IP/filter/socket handling.
- Replies absent at the tap still leave PC transmit/AP/radio/driver delivery as
  candidates; this does not by itself identify a driver drop.
- Capture overrun/error, fragmentation or failed calibration makes negative
  capture evidence inconclusive. It must not be called network loss proof.

The real parser passes6196 ASan/UBSan checks (including every truncation,
IP options, wrong endpoints/token, fragment rejection, payload corruption and
sequence bounds). Seven invalid CLI cases are rejected before capture. A static
AArch64 build passes Wall/Wextra/Werror. Three actual-controller tests cover
capture readiness failure, capture errors preventing PASS, control ordering and
no explicit scan. Four existing diagnostic/cleanup policy tests pass against
this new controller. Runtime packet-socket support on the phone remains an
unverified calibration gate.

Bundle:`scratchpad/out/awdl-stack-diagnostic-0022-20261114-r1`.
Helper SHA256:`e4b9d2bed1c71373bf975bae6ced6556e45bfeef00af407ff5da8db664a1d164`.
It contains the frozen scripts, binaries, checksums, test outputs and deployment
plan. No next experiment was automatically run and no warning/loss allowance
was relaxed. This is a loss-localization diagnostic, not a stability test or a
claimed receive-path fix. Fresh explicit staging/experiment approval is needed.

## Packet-tap diagnostic: loss precedes the interface tap

The owner approved temporary helper staging, ten control echoes and20s of
monitored traffic, without a requested scan or kernel/reboot change. Fresh
stage:`/opt/awdl-stack-diagnostic-0022-20261114-r1`. Calibration passed on the
phone: both the UDP socket and tap saw all10 control replies, no duplicates,
errors or capture drops. The monitoring phase then completed100 requests and
the probe's full receive deadline, but failed for32 missing replies.

| Evidence | Observed |
|---|---|
| PC control requests echoed once |10|
| Control tap / UDP socket |10 /10|
| PC monitored requests echoed once |100|
| Monitored interface tap / UDP socket |68 /68, exact same sequence set|
| Missing at both locations |32|
| Tap statistics |88 IPv4 packets:68 matching UDP plus20 ICMP;0 socket drops/errors|
| Tap matching invalid packets / duplicates |0 /0|
| Delivered packet types |All PACKET_HOST (0)|
| UDP received counter delta, control / monitor |10 /68|
| UDP checksum/buffer/error counter deltas |0|
| Ping |20/20, no duplicates, maximum764.695ms|
| UDP p50 / p95 / maximum |44.750 /312.869 /405.270ms|
| Driver new reorder-behind / ahead / duplicate drops |0 /0 /0|
| Driver new class-error / non-interesting drops |319 /3454; global/unattributed|
| Cleanup / independent final check |SAFE=1 RECOVERY=0, original services idle, Wi-Fi3/3|

Missing sequences:
`2,3,5,6,7,8,9,10,17,18,19,20,21,22,23,24,53,54,59,60,65,66,67,68,73,74,79,80,83,84,86,87`.
All100 requests reached the PC and were echoed once, with zero invalid/foreign
requests. The finite responders expired and both ports are closed.0022 remains
installed and loaded. No firmware assert/reset/panic matched the collected
interval. No kernel replacement, reboot or version restore occurred.

### What this establishes

The calibrated, error-free interface tap and UDP socket agree exactly, and the
IPv4 UDP counters independently agree. Thus loss after that interface tap is
not supported as the explanation for these32 replies. The missing replies have
not reached the observed interface receive path. PC send success still does
not prove radio transmission/AP delivery; PC TX/AP/radio/driver remain possible
locations. The zero new reorder-drop counters do not support attributing this
trial's missing replies to the0021 guard. Global class-error counts cannot
identify particular probe packets. No firewall/checksum/reorder bypass was
implemented on inference alone.

### Background scan and full-add-on confounders

Despite no test-requested scan, the kernel records NORMAL_TR→ONLINE_SCAN at
1879.694037 and back at1884.240817. Probe start is approximately1879.572789
(estimated from tap times and matching socket RTTs), so the scan begins about
0.12s into traffic and covers much of the first loss burst. The watchdog's
pending-disable warning follows at1880.457112; it is not the scan start time.
Later missing sequences occur after the recorded scan return as well. Do not
interpret “no requested scan” as “no scan happened.”

The full add-on also creates its virtual interface and sends AWDL announcements
throughout the experiment. A receive-only control is therefore the next useful
separation before changing radio/reorder logic again. If it is clean, that
implicates full-add-on activity as a group, not raw TX alone: interface setup,
reader/lease timing and transmission differ. If it still loses packets, focus
on monitor/ordinary-radio coexistence and packet-specific receive evidence.

Source review confirms raw injection directly queues MMPDUs in
`awdlQueueRawFrame`; it does not itself call the AIS management ROC FSM. The
snapshot guard separately requires AIS NORMAL_TR and rejects pending scans/
requests (`gl_vendor.c:1854–1880`), which explains conservative withdrawal during
a real ONLINE_SCAN. The evidence does not justify removing those guards.

Evidence:`scratchpad/out/awdl-stack-diagnostic-0022-20261114-r1/result.json`,
phone archive, tap/socket summaries, per-phase SNMP snapshots, kernel/journal,
PC responders and final-state check. This remains a failed connected-data trial,
not a stability PASS. Investigation continued into the receive-only control.

### Receive-only control preparation (subsequently run below)

Bundle:`scratchpad/out/awdl-rxonly-data-0022-20261114-r1`.
It retains the calibrated tap/control but replaces the full add-on with the
existing bounded `awdl-visit-capture` as sole ICS reader. After READY, op6 starts
once with RX format1 and a finite30s lease (`06011e0100`). It sends no AWDL frame,
creates no virtual link, requests no scan and does not renew/reacquire the role.
Normal UDP/ICMP traffic remains:50 echoes and10 pings over10s. Natural context
changes/scans still stop the control. The native collector is bounded30s.

Cleanup disables RF before closing the ICS collector, checks no reader/owner,
then restores original services and verifies Wi-Fi.0022 stays in place; no new
kernel, reboot, permanent program update, Mac or PC sudo capture is needed.
Four existing actual-controller policy/cleanup tests and three receive-only
controller tests pass (including no add-on activation/injection/scan, readiness
ordering, stop on context loss and RF-off→reader-close→service-restore ordering).
Scripts and artifact hashes are prepared; nothing has been staged or run.
Fresh explicit approval is required for this separate experiment. No loss or
warning rule has been waived.


## Receive-only control on0022 — FAIL; normal Wi-Fi recovered

Owner separately approved this10s experiment. Control calibration passed10/10
at both the UDP socket and interface tap. During receive-only monitoring the
PC received and echoed all50 requests once, but the tap and UDP socket received
exactly the same33 replies:17/50 missing after the full two-second drain.
The tap reported zero socket drops, parser errors or duplicate replies.
ICMP passed10/10. Missing sequences:
`7,8,11,12,13,14,16,17,21,22,34,35,38,39,43,44,49`.

The full add-on remained stopped: no AWDL injection, virtual-link creation,
requested scan or lease reacquisition. All sampled RF contexts remained valid
and owned on36/80MHz. No AIS scan transition appears in the collected kernel
log; this does not establish absence of every firmware-internal activity.
No new reorder-behind/ahead/duplicate drops were counted. The global class-error
and non-interest counts cannot identify individual missing UDP replies.

The bounded raw diagnostic stream decoded without framing errors and included
its end summary. Its non-interest histogram contained no data-frame buckets;
those counts therefore do not establish that the missing UDP replies were
filtered there. Other opaque firmware records were not interpreted as UDP.
This control removes full-add-on activity and a logged AIS scan as necessary
conditions for the observed loss. It still cannot distinguish PC/AP/radio loss
from loss inside the driver before the interface tap.

Cleanup disabled RF before closing the reader, restored original services and
confirmed idle APIs/no reader/no active role. Independent gateway recovery
passed3/3 (5.695–15.450ms). No firmware assert/reset matched the collected
interval.0022 remains installed and loaded; no module replacement or reboot.
Evidence: `scratchpad/out/awdl-rxonly-data-0022-20261114-r1/result.json`,
`phone/`, decoded stream and `final-state.stdout`. Outcome is FAIL for data
integrity, not a failed Wi-Fi recovery.

## Candidate0023 — bounded packet-specific observation, PC verified only

Rather than change packet disposition without locating the loss,0023 adds a
read-only trace at decoded ingress, descriptor sanity rejection, host-candidate
processing and null-queue discard. It recognizes only the already-translated,
unfragmented IPv4512-byte numbered UDP test protocol on41494/41495, validating
the full marker, random test identifier and payload pattern. It logs sequence,
IP ID and bounded metadata, not application payload. Existing default-off op6
ownership gates it; detailed records are capped at256 per role epoch.
No vendor operation, firmware command, watchdog, packet flag, queue decision or
receive return value is changed. Held0020 is excluded.

Explicit begin/end counters and ordinal records allow the decoder to reject
missing, malformed or capped evidence. The random identifier keeps different
runs separate. A host-candidate record is not proof of network-stack delivery;
an absent ingress record alone is not proof of over-the-air absence. Raw,
encrypted, fragmented or malformed frames are outside this recognizer. Bounded
logging can affect timing; its live overhead and diagnostic utility remain
unverified. This is a diagnostic candidate, **not a packet-loss fix**.

PC verification:2282 actual-source observer/parser checks with ASan/UBSan;
actual producer-to-decoder check;5 decoder tests; existing311 partial-recovery,
28 disposition and2640 wake checks pass. Exact two-file patch replay matches
built source. Expected vermagic;404 imports matching stock, zero new imports;
both390-entry version tables have zero recorded CRC mismatches. The existing
15 unversioned strong imports remain: strict complete ABI coverage is false.
Compiler/modpost warning set matches0022. All package manifest hashes pass.

Patch: `addons/airdrop/kernel/0023-gen4m-numbered-rx-probe-trace.patch`.
Bundle: `scratchpad/out/awdl-probe-trace-0023-20261114`.
Module SHA256: `9a112b5a88d40af4fa043c4f8adbe0c3bc61f1d2c4c43a251efc5e98543ecd56`.
Build ID: `cc6e11b670aaa891d6b74bf6a18c45b93debecdc`.

Next gate: explicit approval for installation and one reboot, then identity,
services and ordinary Wi-Fi checks only. Prepared checks require0022 currently
loaded/on disk, preserve a passive backup, verify atomic replacement, and refuse
to advance on failed checks. No automatic rollback or recovery reboot is armed.
After unlock select Developer mode/USB networking. A short receive-only trace
trial requires separate approval after the boot gate passes. No0023 staging,
installation, reboot or radio experiment has occurred.


### 0023 approved installation and reboot — verification pending

Owner approved installation and one reboot. USB-bound preflight passed with
0022 loaded/on disk, original services idle and gateway3/3. Candidate0023
was hash-verified and atomically installed;0022 saved as a passive backup.
Postinstall check passed (0023 disk/0022 memory, idle services, gateway3/3).
One reboot was requested. Loaded0023 identity and post-boot Wi-Fi remain
unverified until USB networking is available. No radio trial, automatic
rollback or recovery reboot was run or armed. Evidence: `scratchpad/out/awdl-0023-activation-20261114T180529Z`.


### 0023 activation — PASS, receive trace still untested

After owner unlocked and selected Developer USB networking, a new boot ID
confirmed the reboot. Loaded build ID and on-disk SHA match0023. Original
program/config hashes, idle services, all inactive AWDL roles and no ICS reader
passed. Router channel36 remained connected; gateway3/3,5.055–9.660ms. Saved
boot log contains no matched firmware assert/reset, panic or module compatibility
error. No monitor/scan/injection/traffic trial or automatic rollback ran.
Activation evidence: `scratchpad/out/awdl-0023-activation-20261114T180529Z`.0023 remains installed/loaded.

A fresh short RX-only bundle is PC-prepared, not staged:
`scratchpad/out/awdl-rxonly-data-0023-20261114-r1`. Same10-echo calibration,
10s/50UDP/10ICMP receive-only phase and prior stop/cleanup rules; only driver
identity, fresh test identifier/stage and offline trace correlation change.
Three RX-only controller and four policy/readiness checks pass. One copied
full-add-on-specific test initially expected a service override and100 probes;
its assertions were corrected to this existing RX-only flow before rerunning.
New radio experiment requires separate explicit approval. No Mac is needed.


## 0023 receive-only attempt — stopped before monitoring

Owner approved one calibrated10s RX-only trace trial. Initial staging omitted
helper execute bits: first launch failed before any UDP or monitor command.
This staging error was corrected locally/on-device, verified with `test -x`
and unchanged hashes, and original idle/Wi-Fi preflight repeated. The still-unrun
approved experiment then began; no extra radio trial was run.

Normal calibration passed10/10 at both UDP socket and interface tap, zero tap
drops/errors or duplicates. The subsequent unchanged safety gate caught
`cnmTimerStartTimerList: Invalid NextExpiredSysTime:7426280,currentSysTime:7430568`.
Difference4288ms exceeds the reviewed1–16ms allowance. It stopped before
STACK_CONTROL_PASS, service withdrawal, collector start or op6 activation.
No monitor UDP or numbered trace exists; this is neither a monitor-data PASS
nor evidence that0023 fixed/worsened the earlier loss. The command-log overflow
warning was already recorded by existing policy and was not the blocking line.

Offline source review: `os/linux/include/gl_kal.h:1379,1435` confirms millisecond
ticks. `mgmt/cnm_timer.c:620–629` compares the root's previous expiry with now;
its empty-list handling is later at631–636. The stop path at460–461 cancels an
empty timer list without resetting that expiry. Thus a stale root expiry is a
source-supported alternative to an actually delayed pending timer. The saved
warning lacks list occupancy/callback identity, so an active timer being4.288s
late is **not established**. No timer code or warning policy was changed.

Cleanup passed SAFE=1/RECOVERY=0, idle roles/no reader, original services and
router3/3; independent final check also passed.0023 retained. Responders were
stopped. Evidence: `scratchpad/out/awdl-rxonly-data-0023-20261114-r1/result.json`,
phone archive/logs and responder records, including the prelaunch failure.

Prepared follow-up: `scratchpad/out/awdl-rxonly-data-0023-20261114-r2`, not staged.
Same short experiment and failure rules; fresh identifier/folder, explicit helper
execute checks before trial state, archive permissions verified. Three RX-only
and five policy/readiness checks pass. A fresh experiment approval is required;
large timer differences still stop the retry. No new kernel is warranted from
this baseline-only warning alone, and no packet-disposition fix is claimed.


## 0023 receive-only retry — baseline warning repeated;0024 PC candidate

Owner approved the retry in fresh folder
`scratchpad/out/awdl-rxonly-data-0023-20261114-r2`. Executable permissions and
hashes were verified before launch. Ten normal calibration requests reached the
PC and were echoed once; tap/socket both received10, zero duplicates/drops.
Replies arrived in a burst, with max RTT2445.816ms. This baseline latency remains
unexplained; there was no monitor role or new packet-trace activity to blame.
The unchanged safety gate then stopped on root expiry9729144 versus now9733408
(difference4264ms). No op6 start, collector, monitor traffic or trace was run.
It is a baseline-gated STOP, not a monitor loss result. Cleanup and independent
final idle/service/router Wi-Fi checks passed;0023 retained. PC responders stopped.
No policy was relaxed and no further phone experiment was run.

The warning occurs while a normal station-info query sends command0x81. The
saved logs do not reveal timer-list occupancy. Source confirms that stopping
the last timer cancels the native timer without resetting the root expiry,
while starting a timer checks that expiry before handling an empty list.
This establishes a possible false warning path, not proof that either observed
warning took that path. An active pending timer being overdue must still WARN.
The2.45s baseline reply burst is not explained by the root-expiry value alone;
no new PC packet capture was made, so do not attribute it to ARP without evidence.

### Candidate0024: classify only a proven empty-list expiry

Patch `addons/airdrop/kernel/0024-gen4m-empty-timer-root-diagnostic.patch`
changes only `mgmt/cnm_timer.c` after0023. It snapshots emptiness under the
existing timer lock, before insertion, only when the existing invalid-expiry
condition is met. Empty-list case becomes INFO:
`Stale empty timer root: next=… current=…`; nonempty-list case retains the exact
existing WARN. All timeout flags, scheduling, callbacks and packet handling
remain unchanged. This corrects diagnostic severity for a proven empty-list
case; it is not a timer scheduling, baseline latency or UDP-loss fix.
Previous warnings retain their unknown occupancy classification.

Actual old/new production function tests cover1440 cases per version with
ASan/UBSan. Complete state/scheduling/flag traces match. Old empty-list WARN120
become new INFO120; pending-list WARN240 remain240. Cases include timer/list
membership, pending timeout flag, missing callbacks, wraparound and minute-split
timeouts. Existing2282 probe checks plus actual producer/decoder and observer,
311 partial-recovery,28 disposition and2640 wake checks pass. Exact single-file
patch replay matches built source; RX/vendor sources are byte-identical0023.

0024 built with expected vermagic,404 stock-matching imports, zero new imports
and zero recorded mismatches in both390-entry CRC tables. Same15 unversioned
strong imports remain; strict full ABI coverage remains false. Compiler/modpost
warning set matches0023. No device staging or installation has occurred.
Bundle: `scratchpad/out/awdl-empty-timer-0024-20261114`, with hashes, build/test
logs, passive-backup atomic install and pre/postboot checks. Module SHA256:
`0b1eab9a4ddb1129a045fa5c7a6b46eaa3120b0d2d1ca14d651880617f1b8331`;
build ID `dc3c6dcb7af1892c5825d56f961f8267a719f1b6`.

Next gate is explicit installation and one reboot approval, normal Wi-Fi checks
only, without automatic rollback. A later short receive-only trace trial is
separately gated; pending-timer warnings above16ms still stop it. Empty-list
classification must be observed on hardware before claiming it explains the
baseline warnings. Packet-loss localization and latency diagnosis remain open.


### 0024 approved installation and reboot — verification pending

Owner approved0024 installation and one reboot. USB preflight passed with
0023 loaded/on disk, original idle services and gateway3/3.0024 hash verified
and atomically installed;0023 saved as passive backup. Postinstall checks
passed (0024 disk/0023 memory, idle roles/services, Wi-Fi3/3). One reboot
requested. Loaded identity and postboot Wi-Fi remain unverified pending USB
networking. No radio test, automatic rollback or recovery reboot. Evidence:
`scratchpad/out/awdl-0024-activation-20261114T210044Z`.


### 0024 activation — PASS; empty-root classification observed

Owner unlocked and selected Developer USB networking after the approved reboot.
New boot ID confirmed; loaded build ID and on-disk SHA match0024. Original
program/config hashes, idle services, all roles off/no reader and router36
passed. Gateway3/3,4.550–10.003ms. Saved boot log has no matched firmware
assert/reset, panic, unknown symbol, version disagreement or vermagic failure.
No monitoring, requested scan, injection or traffic trial was run.0024 remains
installed/loaded; no downgrade or automatic recovery reboot.

Read-only station-info checks produced two new empty-list INFO records:
next4294689260/current4294965460 (276200ms modular difference), and
next272/current4748 (4476ms). The new branch snapshots emptiness under the timer
lock before insertion, so empty occupancy for these occurrences is directly
established by the built source/log. These are32-bit millisecond tick values; the first difference is not a
measured276s active timer stall. Neither
record identifies which path earlier0023 warnings took. Pending-timer severity
preservation is host-verified, not newly exercised by this boot. This verifies
the classification mechanism only; UDP loss and baseline reply bursts remain
unresolved.

Evidence: `scratchpad/out/awdl-0024-activation-20261114T210044Z` (identity, services, dmesg,
postboot gate, fault-candidates.json and empty-timer-records.json).
Prepared next experiment: `scratchpad/out/awdl-rxonly-data-0024-20261114-r1`,
not staged/run. Same10-echo calibration then10s/50UDP/10ICMP RX-only role;
no full add-on, AWDL injection or requested scan. Hashes/archive execute modes,
three RX-only and five policy/readiness checks pass. Pending-timer differences
above16ms and all existing data/fault gates remain unchanged. A separate radio
experiment approval is required before staging/running it.


## 0024 receive-only trace — loss absent from decoded ingress

Owner approved one fresh calibrated RX-only trial, recorded in
`scratchpad/out/awdl-rxonly-data-0024-20261114-r1/result.json` and phone archive.
Calibration10/10 at socket/tap, no duplicates, tap drops/errors0. Calibration
max RTT1480.966ms; the log records ONLINE_SCAN→NORMAL_TR during calibration,
before monitor enable. No further AIS scan transition appears during the monitor
phase; this is not proof of absence of firmware-internal activity.

The op6 RX-only role started once on associated36/80MHz; no AWDL injection,
full add-on, virtual-link creation, requested scan or lease reacquisition.
Sampled geometry stayed valid/owned. A pending-list timer WARN at1006.986452
reported next706984/current707004,20ms late.0024 preserves WARN for a nonempty
list; unchanged16ms policy stopped the trial. Thus this was an interrupted
prefix, not a completed50-packet/10s stability run.28 UDP requests were sent,
all28 received/echoed once by the PC; phone received22, six absent after full
ordinary two-second drain, no duplicate/invalid/socket errors. Missing:
`4,5,12,13,18,19`. Ping6/6 before interruption. Cleanup and independent final
idle/services/router Wi-Fi checks passed3/3 (4.284–9.050ms);0024 retained.
No matched firmware assert/reset/panic; responders stopped and ports closed.

### Packet-specific evidence and limits

The new decoder accepted a complete epoch1 with44 ordered records, begin/end,
correct fresh tag and no cap: decoded_ingress22, sanity_drop0, host_candidate22,
queue_null0. The22 sequences are exactly equal at ingress, host candidate,
interface tap and UDP socket. Tap socket drops/errors0. Consequently none of
the six missing replies was recognized at decoded ingress; this supports
looking earlier, not another guessed reorder/socket bypass. It does not prove
firmware loss: the observer requires an already-translated, valid test packet.
PC sendto success does not prove transmission; PC queues/driver, AP/radio,
firmware/HIF and raw or otherwise unrecognized receive paths remain possible.
Host-candidate alone would not prove delivery, but matching tap/socket evidence
independently confirms delivery of these22.

Raw diagnostic decoder also accepted its session without framing/write errors.
Its non-interest summary3065 was entirely raw/NAMP/NDATA;32 metadata samples
written,3033 capped as designed, no data-frame histogram buckets. Those global
counts do not identify the missing UDP replies. Opaque firmware records were
not reinterpreted as decoded network data. Do not conflate the32-sample raw
observer cap with the complete44-record numbered test trace.

### Next comparison prepared: PC software TX timestamps, no new kernel

`addons/airdrop/tools/awdl-data-echo.py` gains optional `--tx-software` only;
default echo behavior/protocol remain unchanged. It requires Linux64-bit
SO_TIMESTAMPING_NEW with TX_SOFTWARE/SOFTWARE/OPT_ID/OPT_TSONLY, correlates kernel
TX IDs to numbered echoes, and validates error-queue origin/type/bounds,
truncation and duplicates. Unsupported setup fails before READY. Missing
software timestamps invalidate that evidence; they are not proof of packet
loss. Socket timeout is restored after each nonblocking error-queue drain.
No raw socket, promiscuous mode, capture privileges, dependency or device update.
A software TX timestamp narrows beyond socket/neighbor queuing but is not a
wire-level transmission or ACK. Compare only PC-local realtime timestamp deltas;
negative deltas/clock steps invalidate delay inference.

Four new parser/runtime tests pass, including actual unprivileged Linux loopback,
ID-to-sequence correlation, duplicate suppression, malformed metadata and
unsupported setup. Existing eight data-probe tests pass. Three RX-only and five
policy/readiness checks plus archive permissions/hashes pass. Live PC Wi-Fi
TX timestamp support/behavior remains unverified. An initial runtime test
exposed Python's timeout handling of MSG_DONTWAIT; error-queue draining now
explicitly sets/restores nonblocking mode and the actual loopback test passes.

Fresh prepared bundle:
`scratchpad/out/awdl-rxonly-txstamp-0024-20261114-r1`, not staged/run. Both finite
PC responders will require `--tx-software`; same phone controller phases,
strict packet/timer/fault limits and safe cleanup. No new kernel, reboot, Mac
or PC terminal/sudo setup. A separate radio-experiment approval is required.
This comparison will check whether replies missing before phone decoded ingress
have a corresponding PC software TX event. It cannot alone distinguish PC
hardware, AP/radio and phone early RX. No0025 packet-handling patch is proposed
without more specific evidence.


## 0024 full RX-only run —35/50; PC software TX unavailable

Owner approved one timestamp comparison. Original USB preflight/hash/execute
checks passed; same0024 and unchanged phone controller/stop policy. Calibration
10/10 at tap/socket, max213.898ms. The full50-request RX-only phase completed
its traffic and drain: PC received/echoed50 once, phone tap/socket35, no duplicates,
invalid packets or tap errors/drops.15 missing:
`7,8,9,10,16,17,29,30,34,35,37,38,42,43,49`.
Ping10/10. Current-tag epoch2 has70 complete ordered records: ingress35,
host_candidate35, sanity_drop0, queue_null0. All35 sequences match at ingress,
host, tap and UDP socket. Historical epoch1 in the saved boot log was kept
separate by its different tag. No pending-timer gate failed, no AIS transition
was logged during this trial, no matched firmware assert/reset/panic. This is
a completed failed data-integrity run, not a stability PASS.

The PC socket accepted TX_SOFTWARE setup but produced zero timestamp records:
control0/10, monitor0/50. `ethtool -T wlp0s20f3` advertises software-receive and
software-system-clock only, no software-transmit. Consequently the PC TX
component is **inconclusive/unavailable**, not evidence that packets reached the
NIC or that missing timestamp events equal lost packets. Loopback passed but
did not establish Wi-Fi-driver support. Interface capability should have been
checked before this comparison; that is now required before any future use of
this optional mode. Do not repeat it on this interface. Linux's primary
[timestamping documentation](https://docs.kernel.org/6.14/networking/timestamping.html)
confirms TX_SOFTWARE requires driver support and describes its observation
point. No scheduler/ACK/hardware timestamp was substituted or claimed.

Cleanup SAFE=1/RECOVERY=0 and independent final idle/services/router Wi-Fi check
passed3/3 (5.012–20.209ms).0024 retained, roles off/no reader, original services
restored. Finite responders stopped; both ports closed. No further phone
experiment, install or reboot. Evidence:
`scratchpad/out/awdl-rxonly-txstamp-0024-20261114-r1/result.json`, complete logs,
raw/decoded streams, PC capability read and server summaries. The saved source
for that run remains in its bundle; later PC logger additions do not alter it.

### Next decisive gate: matched over-the-air capture

Current evidence puts the missing replies before *recognized translated*
ingress. PC/AP/radio, firmware/HIF and raw/unrecognized RX paths still remain.
Without knowing AP transmissions and ACK/retry behaviour, a new packet-handling
patch would be speculative. No0025 is proposed. PC managed-interface capture
alone would still lack over-the-air ACKs; this host has no active Ethernet,
no dumpcap and no tcpdump capabilities, so no privileged workaround was run.

Prepared bundle: `scratchpad/out/awdl-rxonly-aircapture-0024-20261114-r1`, not
staged/run. Same phone controller and strict16ms pending-timer limit. New fresh
folder/tag; ordinary PC echo helper without --tx-software. PC logger now adds
userspace echo-send realtime for capture alignment, null on suppressed duplicate;
this is not a kernel/wire TX timestamp. Eight existing data-probe tests cover
that field and duplicate suppression; three RX-only and five policy checks,
hashes and archive execute modes pass. No kernel or phone-program change.

Before separate radio-experiment approval, Mac must already be recording:
Option-click Wi-Fi → Open Wireless Diagnostics; ignore the assistant, then
Window → Sniffer; **channel36, width80MHz**, Start. Keep it recording through
confirmed phone cleanup. The Mac may lose its router connection while sniffing;
the phone stays connected to router36 with Media Share closed and USB allowed.
Finder AirDrop discovery is not needed for this RX-only experiment. After cleanup,
Stop, save and provide the new .pcap/.wcap. Channel44 capture cannot substitute.
The bundle's deployment-plan.txt has the complete sequence and decision gates.

Verify capture radiotap5180MHz/channel36. Inspect AP28:d1:27:5a:70:a8 ↔ phone
50:56:a8:07:00:4e data, sequence/retry and ACK/blockACK timing during calibration
and role interval. A useful Wireshark view is
`wlan.addr == 50:56:a8:07:00:4e`; ACK frames may expose only receiver AP, so infer
sender only with timing/context. Encrypted/aggregated payload may prevent exact
UDP-number mapping; label timing/length correlation as inference. Capture loss
is not radio-absence proof. Prompt phone ACK with absent ingress versus AP
retries/no ACK guides early-host versus radio/firmware investigation; require
comparable capture coverage before choosing a fix. If no Mac is available,
router-side capture or a separate Linux monitor adapter would be needed for
this observation; neither is configured or assumed here.


## 0024 Mac-recorded comparison — interrupted FAIL; capture pending

Owner explicitly confirmed Mac sniffer already recording36/80 and approved one
short receive-only comparison. Phone kernel/programs and failure rules unchanged.
USB preflight and calibration10/10 at tap/socket passed.27 UDP requests were sent
before interruption, PC received/echoed27 once; phone tap/socket23, zero UDP
duplicates/tap drops/errors. Missing14,15,23,24 after the ordinary two-second drain.
Ping5/5 but two duplicate replies for sequence4, independently failing the
unchanged duplicate gate. This is an interrupted prefix, not a complete50-packet
run. No AWDL injection, full add-on or requested scan.

Detailed stop evidence: background NORMAL_TR→ONLINE_SCAN at1959.840191;
last sampled RF reply still owned but current-valid=0 and current geometry
zero. Controller stops at rf_active before reaching later diagnostic/duplicate
checks in that iteration. Thus the immediate stop was context loss; duplicates
are an independent failure. Scan returns NORMAL_TR1964.315605 during cleanup.
The early commentary attributed the stop to duplicates before this ordering was
checked; this paragraph records the corrected trigger. RF disabled before reader
close, original services restored; SAFE=1/RECOVERY=0 and independent idle/router
check3/3 (4.409–11.442ms).0024 retained, no matched firmware assert/reset/panic.
PC responders stopped. Owner was told to stop/save the Mac capture after cleanup;
the file has not yet been supplied or analyzed.

### Current trace is complete; historical ring truncation is separate

The whole-boot strict decoder correctly rejects a tail of historical epoch1
whose begin has aged out of the kernel ring. That failure is preserved in
probe-trace-full-boot.json; no decoder rule was loosened. The existing bounded
final-recent.txt experiment window contains epoch3 begin, ordinals1–50 and end,
passes the same strict decoder, and has exactly the fresh test tag. Current
counts:25 ingress,23 host candidates,2 null discards,0 sanity drops. There are
23 unique ingress sequences, exactly equal to host/tap/socket sequences.
UDP20/IPID57009 appears three times at ingress: one HOST and two NULL. PC echoed
that numbered request only once; socket received it once. The four missing UDP
sequences never appear at recognized ingress. These are distinct observations:
correctly discarding repeated UDP20 does not explain missing14/15/23/24.

The ordinary RX stats logger also records three ICMP echo replies at
1959.133555,1959.134126 and1959.134717 with identical IPID0xb55e, ICMP ID0x269c,
sequence4 and driver SSN279. Ping independently receives three copies. This
supports investigating duplicate admission, but does not locate where copies
originated or establish Retry/TID/BA metadata. Await over-the-air correlation.

### Offline source lead; no speculative0025 applied

`mgmt/stats.c:401–414` logs the ICMP identity/SSN and marks ICMP independent.
`nic/que_mgt.c:4034–4040` runs that stats classification before reorder.
`qmIsNoDropPacket` at9123–9177 accepts independent packets; the fall-behind branch
at5273–5291 can pass those rather than discard. Config LOWLATENCY_MODE/OSHARE
are enabled (`include/config.h:292,296`). This is a source-supported candidate
for repeated old ICMP passing while ordinary UDP is discarded, **not proof**
that these specific three ICMP frames took it. Another no-reorder path calls
nicRxIsDuplicateFrame (`que_mgt.c:3707–3720`), whose BA-agreement branch in
`nic_rx.c:1080–1120` relies on the hardware scoreboard. Retry/TID/BA/live routing
must be established before changing either path. The source review did not
remove independent-packet exceptions or add blanket ICMP suppression.

Evidence: `scratchpad/out/awdl-rxonly-aircapture-0024-20261114-r1/result.json`,
phone archive, complete current-window trace, preserved strict historical failure,
PC numbered echo times and final recovery check. Await the new Mac .pcap/.wcap
(or owner-hosted link) for channel verification and AP/phone retry/ACK analysis.
No additional experiment, installation, reboot or new kernel was run/prepared
on inference alone after this failure.


## Matched Mac capture reviewed — acknowledged A-MSDUs are the loss lead

15 November local review of the supplied14 November23:34 Mac capture. Downloaded
file9474048 bytes, SHA256
`b967b36d48a9efa0f82245e9daa0aae876cc99e2563abaa411f0e81ed906d65f`.
41263 complete packets on5180MHz,21:34:08.497090–21:35:21.662262UTC. A partial
last packet lies after the experiment; HTTP HEAD confirms the saved size still
matches. All673 phone-related frames have valid FCS. No phone state was changed
for this analysis; only read-only tool/config discovery was subsequently done.

AP1172-byte frames8679/SN272/PN312 and10288/SN282/PN322 have the QoS A-MSDU bit
set. Phone BAs8680 and10289 acknowledge those exact SNs86µs later by TSFT, equal
to the calibration aggregate5756/SN248→BA5757 timing. Both monitor aggregates'
first60 MPDU bytes also match captured firmware ICS0x0c records in the phone
raw stream at319692 and925168. This is positive receipt/ACK evidence for these
aggregate frames, not a reason to blame PC socket queuing or AP nontransmission
of those observed frames. The likely probe pairs14/15 and23/24 match timing,
size and loss count, but their encrypted contents are not decoded; exact pairing
remains inference. The first aggregate loss precedes the background scan.
Normal post-radio aggregate delivery under monitor is now the strongest lead;
firmware versus early host handling is not yet isolated.

Mac captures retry copies of AP SN278/279; phone ICS contains three snapshot
copies of the UDP20 frame while the Mac missed earlier copies. Negative capture
absence is therefore not reliable. The current duplicate findings remain real
but should not be assigned to an absent retry bit or fixed without metadata.
No blanket independent-packet/ICMP bypass was removed. Numeric correlations,
byte offsets and parser: `capture-correlation.json`, `capture-metadata.json`,
`capture-phone-frames.json`, `analyze-capture.py`; independent tcpdump output is
saved alongside them in the existing aircapture bundle.

A lower-impact control uses the stock SET_AMSDU_RX knob followed by reassociation;
the setter only changes runtime fields, with station update use in cnm_mem.c,
so claiming an immediate effect without reconnect would be wrong. Existing vq
can reach stock vendor0x2456; no new kernel/helper is needed. Read-only GET_CFG
for global/HT/VHT/HE returns0x1, which records configured defaults, not live RAM.
There is no iwpriv/connmanctl or writable driver proc node at the checked paths;
existing vendor dispatch and ConnMan D-Bus are used in the prepared plan.

Prepared, not staged/run: `scratchpad/out/awdl-noamsdu-control-0024-20261114-r1`.
Same0024 and stop policy.15 PC lifecycle/fault/readiness/controller tests pass;
an independent90s recovery is armed before mutation and restores enabled
boot defaults/reassociates even if user programs die. Live control/timer and
peer response are unverified. Firmware faults prevent automatic reassociation.
[Concrete experiment and recovery commands](airdrop-rx-amsdu-control.md).
New approval must include temporary aggregation change, both Wi-Fi reconnects,
timed recovery and Mac recording. No SET_AMSDU_RX write, reconnect, service
change, new experiment, install or reboot was performed during capture review.


## 0025 read-only runtime policy query — PC verified, not installed

Owner requested continuing to the stability target. Final source check found
nicCfgChipPseRxQuota can override ucAmsduInAmpduRx after boot configuration
(`nic/nic_cmd_event.c:3020–3023`). Restoring configured1 without reading live
state would not prove exact restoration. The0024 aggregation-control prototype
is now held behind an immediate refusal; it was never staged/run or allowed to
write a parameter. A revised0025 comparison explicitly requires uniform live1
before mutation, live0 after disabling/reassociation, and live1 after recovery.

Kernel patch `0025-gen4m-runtime-rx-aggregation-query.patch` adds a read-only
GET_RX_AGG_POLICY command to existing stock vendor0x2456. Four files change:
command name, prototype, exact-arity dispatcher entry and bounded getter.
The versioned response exposes actual global/HT/VHT/HE/EHT flags and compiled
presence mask; absent fields are255. It reads no application data and changes
only the reply buffer. No policy write, firmware command, adapter layout,
vendor94 op, RX/reorder/timer/watchdog or normal Wi-Fi path changes.

4368 actual-source query checks pass under ASan/UBSan, across AX/EHT variants,
all representative flag states, output bounds/null guards and unchanged driver
memory. Existing2282 probe observer plus producer/decoder,1440 old/new timer,
311 partial-recovery,28 disposition and2640 wake checks pass. Exact four-file
reverse/replay matches the built source. Expected vermagic,404 imports matching
stock, zero new imports; both390-entry CRC tables have zero recorded mismatches
and the same15 missing strong-import version entries. Strict full coverage
remains false. Compiler/modpost warning set matches0024.

Temporary build trees disappeared before packaging the initial completed build;
its binary could not be archived. Reconstructed from the preserved0014 kit
baseline plus0015–0019,0021–0025 with zero fuzz into persistent
`scratchpad/build/gen4m-awdl-rx-policy`. Frozen0023 RX/header and0024 timer files
match; regression checks reran. The preserved baseline also had obsolete external
include prefixes; required headers were repointed to preserved kit copies and
the successful full rebuild is saved. Initial completed and failed-reconstruction
logs are retained separately. No unrecovered temporary binary is proposed for
installation.

Final persistent module SHA256: `b03e76cb65c4d0d9c52e83d5d4c4ea0529f640eb7e1592506541de9bfab4481f`.
Build ID: `4a5dee581faa9dc0d03a50ee4b5d527b27c25f79`.
Bundle: `scratchpad/out/awdl-rx-policy-0025-20261114` (43 checked manifest files).
No0025 phone staging/install/reboot/query has occurred; last verified active
phone driver remains0024. This is a diagnostic prerequisite, not a loss fix.

Revised aggregation experiment bundle:
`scratchpad/out/awdl-noamsdu-control-0025-20261114-r1`, not staged/run.
17 lifecycle/fault/runtime-gate/readiness/controller tests pass; scripts parse,
hashes and archive execute modes pass. Unknown/mixed/non1 runtime responses
refuse changes. Independent90s recovery, exact live1 readback, strict fault gate
and both reassociations remain separately approved radio actions, not part of
the proposed boot. [Complete staged gates](airdrop-rx-amsdu-control.md).

Next required approval: install0025 and one reboot, verify driver/original idle
services/router Wi-Fi and query live flags read-only. No aggregation/monitoring
trial, file transfer, automatic downgrade or recovery reboot in that gate.
The stability target remains unmet: receive aggregate delivery, duplicate ICMP,
and subsequent sustained traffic/lifecycle/scan gates still require evidence.


### 0025 approved installation and reboot — verification pending

15 November: owner approved installation and one reboot. USB preflight passed
with0024 loaded/on disk, original idle services and router Wi-Fi3/3.0025 was
hash-verified and atomically installed;0024 is a passive backup only.
Postinstall passed0025 disk/0024 memory, idle roles/services and Wi-Fi3/3.
One reboot requested; postboot identity, Wi-Fi and runtime query remain
unverified pending USB networking. No aggregation change, monitor trial,
automatic downgrade or recovery reboot. Evidence: `scratchpad/out/awdl-0025-activation-20261115T111200Z`.


## 0025 activation: baseline PASS, runtime API FAIL;0026 correction prepared

15 November approved0025 reboot verified a new boot ID and matching loaded/disk
identity. Original program/config hashes, idle services, all AWDL roles off/no
reader and router36 Wi-Fi3/3 passed (4.641–22.047ms). Read-only GET_RX_AGG_POLICY
returned EOPNOTSUPP(-95), so no live policy was obtained. No setter, aggregation
change or radio experiment ran. Saved logs have no matched firmware assert/reset,
panic or module compatibility failure.0025 remains installed/loaded; no rollback.
Evidence: `scratchpad/out/awdl-0025-activation-20261115T111200Z`.

The implementation error was command registration: the getter entry was inserted
next to SET_AMSDU_RX in priv_cmd_handlers_debug, guarded by BUILD_QA_DBG. This
build uses BUILD_QA_DBG=0, so both command entries were absent, though the getter
function itself was linked. The4368 extracted-handler tests proved formatting,
bounds and read-only state but did not prove dispatch reachability. The earlier
source-text arity assertion was insufficient. This is corrected in testing and
not attributed to firmware. The stock SET_AMSDU_RX control was also unreachable
in this production configuration; the proposed control could not have succeeded.

Patch `0026-gen4m-production-rx-policy-dispatch.patch` changes only
os/linux/gl_cmd_validate.c: moves GET_RX_AGG_POLICY and the existing SET_AMSDU_RX
entries into priv_cmd_handlers_customer. BUILD_QA_DBG remains0; no other debug
command is enabled. Getter is exact one argument; setter exact two with the
existing NLA_U8 range0–1 policy. Neither entry runs at boot. No receive/reorder,
firmware command, getter, setting default, timer or adapter-layout code changes.
The setter is exposed for a later separately approved controlled experiment;
activation itself does not change aggregation.

New compiled-ELF integration checker verifies actual customer-table string and
handler relocations, argument counts, exact-argument policy and setter0/1 range.
Saved0025 has57 production entries and lacks both commands: regression FAIL.
0026 has59 entries, getter index50/setter51: PASS. This catches the exact live
failure before another boot.4368 getter checks pass; all changed-code source
replay matches. Existing tested receive/timer/wake logic remains byte-identical.
Expected vermagic,404 stock-matching imports/zero new, both390-entry version
tables zero recorded CRC mismatches and same15 unversioned strong imports.
Strict full ABI coverage remains false.

0026 module SHA256: `bbb974113de727c364bec785905ad567849e3a7511d27158a94bfc67567916da`.
Build ID: `2b1951797c9f59fd3874e87e8143f1ab9e6239ed`.
Bundle: `scratchpad/out/awdl-rx-policy-dispatch-0026-20261115`, hashes and
pre/postinstall/boot checks prepared, not staged/run. New upgrade approval must
cover installation and one reboot; boot gate includes identity/services/normal
Wi-Fi and only the read-only live policy query. No aggregation experiment,
automatic downgrade or recovery reboot in that gate.

Revised comparison bundle `scratchpad/out/awdl-noamsdu-control-0026-20261115-r1`
passes17 PC lifecycle/runtime-gate/controller checks, syntax, hashes and archive
permissions. It requires0026 identity and uniform live1 before any setter, and
readback after change/restoration. Earlier0024/0025 comparison prototypes are
held. Separate experiment approval still required after valid runtime readback.


### 0026 approved installation and reboot — verification pending

15 November: owner approved0026 installation and one reboot. USB preflight
passed with0025 loaded/on disk, original idle services and Wi-Fi3/3.0026
hash verified and atomically installed;0025 saved as passive backup only.
Postinstall0026 disk/0025 memory, idle roles/services and Wi-Fi3/3 passed.
One reboot requested. Postboot identity, normal Wi-Fi and query remain
unverified pending USB networking. No aggregation change, monitor trial,
automatic downgrade or recovery reboot. Evidence: `scratchpad/out/awdl-0026-activation-20261115T112227Z`.


### 0026 activation and runtime query — PASS

15 November: new boot ID and loaded/on-disk0026 identities verified after owner
unlocked/selected Developer USB networking. Original programs/config hashes,
idle services, all AWDL roles off/no reader and router36 passed. Gateway3/3,
4.996–9.285ms. No matched firmware assert/reset/panic or module compatibility
fault in saved boot log. No aggregation write, monitor trial or reconnect test.

GET_RX_AGG_POLICY now succeeds in the production build; two reads agree:
`v=1 mask=15 rx=1 ht=1 vht=1 he=1 eht=255`. Every present runtime field is1;
EHT is absent, not a disabled present field. This directly verifies the safe
uniform baseline required by the prepared control, without relying on GET_CFG.
0026 retained installed/loaded. Evidence: `scratchpad/out/awdl-0026-activation-20261115T112227Z`.

Prepared comparison remains unrun:
`scratchpad/out/awdl-noamsdu-control-0026-20261115-r1`.17 PC lifecycle/runtime-gate/
controller checks reran after recovery hardening: a restoring marker refuses
late starts/enable commands and ends observation; recovery waits for the bounded
reader and rechecks all inactive roles before reassociation. This handles the
independent deadline firing while a delayed collector remains alive. Source
scripts/hash/archive checks pass. PC Wi-Fi address239 still matches the bundle.
Actual knob effect, timer execution, both reassociations and zero-loss delivery
remain unverified. A separate experiment approval must explicitly include the
temporary flag change, two reconnects and90s independent recovery, with Mac
sniffer already recording36/80. No further radio action authorized or run yet.


### Owner deferred sniffer-dependent stability work

15 November: owner asked to postpone the sniffer and stability/performance investigation. The proposed receive-aggregation-off experiment is NOT approved, not staged and not run. No aggregation flags changed, no reassociation, monitor trial or further phone action was performed in response.0026 remains installed with its successful boot/Wi-Fi/live-query checks; connected packet loss and duplicates remain unresolved. The repeated captures were intended to correlate individual changed test/driver states, not a normal-use requirement. No further experiment or upgrade should be proposed/run automatically under the earlier general continuation instruction while this work is deferred; wait for owner direction.
