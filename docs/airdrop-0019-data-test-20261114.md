# Ordinary-data test with loaded0019

**Forensic update:** the captured skipped frame was encrypted ToDS traffic from
another station to the AP, not addressed to the phone. It does not establish the
cause of missing UDP replies. The speculative assembler is held; the probe's
interrupted-summary defect is repaired and passes14 PC checks. No new phone test
has run. [Evidence and next comparison](airdrop-segmented-rx-audit-20261114.md).

14 November2026. **One approved comparison ran.** Normal Wi-Fi control passed;
monitoring logged no duplicates in140 validated UDP replies but stopped early on
segmented RX skip warnings. The full comparison remains FAILED/incomplete.0019
is loaded only in memory;0018 is restored on disk, original services idle.

The next test repeats the [same ICMP/UDP comparison](airdrop-data-comparison-20261113.md)
that found15 duplicate UDP deliveries on0018. It uses a fresh stage/token and
requires the exact0019 loaded identity plus the restored0018 disk hash. No
userspace binary, traffic rate, recovery deadline or warning/packet gate changed.
All11 PC probe/controller checks pass for the prepared controller.

## Scope requiring fresh approval

Finish transfers, close Media Share and leave phone/PC connected to Wi-Fi; USB
must be allowed. No Mac or sniffer is needed.

1. Normal Wi-Fi control:300 numbered512-byte UDP echoes at5Hz and60 pings to
   PC192.168.31.239 over wlan0/router. No monitoring. Failures prevent progression.
2. Temporarily run the same scan-recovery add-on (SHA304a5458…) with existing
   owlyd and the loaded0019. Wait for safe station admission, repeat traffic and
   request one scan about10s in. Do not force an unsafe/pending snapshot.
3. Stop, remove this test's temporary override, restore original services, verify
   idle roles/no reader, original hashes, router36 and gateway3/3.

About two minutes plus setup/cleanup. Zero loss, duplicates, invalid payloads and
socket errors remain required; compare both final responder logs as well as the
phone. Stop on a duplicate, unapproved warning/error, unsafe RF state beyond its
grace, session/router failure or firmware fault. **The partial-A-MSDU warning
and ordinary UDP duplication that failed r2 remain failures.** The exact existing
RX/timer/wake, busy/pending and stock scan-fallback record policy is unchanged.
No aggregation tuning, new allowance or firmware ACK change is part of this test.

No module loading, reboot or permanent program/driver installation. If0019 is
not still loaded, refuse rather than reboot/load automatically. A future return
to0018 in memory also needs separate reboot approval;0018 is already on disk.

Prepared bundle: `scratchpad/out/awdl-data-comparison-0019-20261114`.
Fresh phone stage: `/opt/awdl-data-comparison-0019-20261114-r1` (one-shot).
The current USB interface is enxca6f9409a98d, PC192.168.2.6 → phone192.168.2.16;
the script uses the established USB-bound strict-host SSH helper.

```sh
# PC only:
python3 addons/airdrop/tools/run-awdl-data-comparison.py --check
# Only after explicit approval for staging/this radio comparison:
python3 addons/airdrop/tools/run-awdl-data-comparison.py --phase stage --approved
python3 addons/airdrop/tools/run-awdl-data-comparison.py --phase run --approved
# After local cleanup and the phone exit marker:
python3 addons/airdrop/tools/run-awdl-data-comparison.py --phase collect --approved
```

The controller remains local through USB interruption. Both token-bound PC UDP
responders expire within180s and do not echo repeated requests. Preserve the
stage and all logs; do not relaunch or remove a used marker. An assert/reset/panic
or failed recovery stops further testing; no unapproved reboot/reload.

| Gate | Status |
|---|---|
|0019 boot/original Wi-Fi|PASS|
|PC protocol/controller checks|PASS11/11|
|Ordinary-data control/comparison on0019|Control PASS; monitor stopped early, overall FAIL/incomplete|
|UDP duplication fixed on phone|No duplicates observed in140 replies; not a demonstrated general cure|

The three drop-disposition fixes are demonstrated on PC. Their causal connection
to the recorded UDP duplicates is not yet established. Even a passing comparison
would be one bounded result, not proof of long-term/file-transfer stability.


## Observed comparison — 14 November, approximately00:40–00:42 EET

Owner explicitly approved one test. Fresh stage/token used once; no retry,
warning-policy change, installation or reboot followed. The normal control passed
300/300 UDP and60/60 ICMP replies, zero duplicates/loss/invalid payloads/socket
errors, no UDP reordering. UDP p50/p95/max35.386/206.040/304.838ms; ICMP
min/mean/max1.895/31.593/201.148ms. The PC control responder validated/echoed300
requests exactly once, with zero duplicate/invalid/foreign requests.

The same scan-recovery add-on started on0019. The explicit scan was requested;
recovery events logged gaps7s,3s and2s. All are within the existing external15s
bound. The application logs show corresponding recovery confirmations. This is
bounded recovery through reception gaps, not continuous monitoring or stable
Mac visibility. Mac observation was not required or collected.

After about36s of monitor traffic, the strict policy stopped on two new warnings:

```text
kalDevReadData:(HAL WARN) Skip Segmented Data, Port[0] SDL0[2352] LS0[0] Mo[0]
kalDevReadData:(HAL WARN) Skip Segmented Data, Port[0] SDL0[628] LS0[1] Mo[0]
```

The phone had logged140 validated UDP replies for140 unique sequences, zero
logged duplicate deliveries. The PC ultimately validated/echoed177 unique monitor
requests, with zero duplicate requests, invalid or foreign packets. Thus37 echoed
sequence numbers were not observed at the phone before abort. The client was
terminated without its two-second final drain/summary, so **final UDP loss,
invalid/socket-error totals are unavailable**, not zero. Do not claim a complete
140/140 test or equate those37 missing observations to these two segment events.
The interrupted ICMP sample was36/36 with no duplicate, max399.253ms.

This is an improvement over0018's observed15 duplicate deliveries, and0019 fixes
a real independently reproduced code defect. Different interrupted runs and
changing radio conditions do not prove that all duplication is cured. Neither
version is demonstrated stable for connected mode.0019 is the better next
candidate, not a completed permanent-upgrade recommendation.

### Source interpretation of the stop

`os/linux/hif/common/kal_pdma.c:3113–3186` sets fgRet=false for segmented DMA
reception. With the Linux monitor flag false (Mo0), it logs the warning, sets
fgDebugSegment and later goes to skip, bypassing the scatter assembly path.
`kalDevDebugSegment` is diagnostic only; it does not deliver the assembled packet.
Therefore this warning is not just benign logging. Packet type/flow is absent,
so it does not establish whether the skipped frame was ordinary router data or
extra monitor traffic. No warning was waived and no source behavior changed.
Do not simply set the Linux monitor flag: that also selects the radiotap receive
path and can disrupt normal station delivery. This needs a narrow receive-path
investigation before another candidate or experiment.

### Recovery and evidence

CASE_EXIT1/SAFE1/RECOVERY0. All roles inactive/no reader, original programs active
with both API states idle, temporary override removed, router36 retained,
gateway3/3 at2.578/2.789/3.023ms min/mean/max. Final read-only check22:43:05UTC
(00:43 EET) confirmed loaded0019, restored0018 disk hash and unchanged program/
config hashes. No firmware assert/reset was observed. Both PC responder summaries
were collected after their finite expiry, and both UDP listener ports were closed.

Evidence under repository `scratchpad/out/`:
`awdl-data-comparison-stage-20261113T223946Z`,
`awdl-data-comparison-run-20261113T223954Z`,
`awdl-data-comparison-collect-20261113T224217Z`.
The final folder contains the phone archive, `result.json`, segment-handling
source excerpt/hash and final state snapshot. UTC folder dates are13 November;
the observed local date is14 November.

The one-shot stage is preserved and must not be relaunched. No further test or
reboot is authorized by this result. Next priority is identifying which segmented
frames are skipped and how to preserve ordinary station delivery while safely
handling monitor traffic, then repeating the full comparison under new approval.
