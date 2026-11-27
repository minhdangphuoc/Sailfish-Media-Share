# Duplicate reply: offline analysis

**0019 candidate prepared on14 November:** three paths counted packets as dropped
while leaving them marked HOST. The actual-source fix passes28 PC checks; guarded boot
passed with0019 loaded and0018 restored on disk. No radio test has run. Its role in the observed UDP duplication still needs hardware
proof. Existing15-symbol version-coverage gap is documented explicitly.
[Fix and guarded-boot proposal](airdrop-rx-disposition-0019-20261114.md).

**Updated by the ordinary-data repeat:** UDP reply26 was delivered16 times at the
phone while the PC responder echoed it once. The normal-Wi-Fi control was clean.
The ICMP-only explanation below cannot explain this broader fault. Partial-A-MSDU
window rollback warnings are a concrete runtime lead; exact packet/branch linkage
remains unproven. [Recorded r2 results](airdrop-data-comparison-20261113.md).

13 November2026. Saved logs/source only; no phone access, staging, radio command,
installation or reboot. The earlier temporary scan-recovery test remains stopped
and its original services restored.

## Verified

Reproducible correlation in
`scratchpad/out/awdl-duplicate-analysis-20261113/analyze.py` checks the saved
scan-recovery capture. It finds23 ICMP requests,24 RX log events and23 unique
reply sequences for identifier0x69ac. Only seq22 repeats. Both RX entries have
IPID0xfc33 and Wi-Fi SSN160, separated by0.534ms in the same kernel log clock.
Ping independently reports that reply twice, at89.826ms and91.286ms:1.460ms apart.
These intervals belong to different observation points; do not subtract them to
estimate host processing time. No second request for seq22 is present in these
TX statistics; missing logs cannot prove nothing else happened over the air.

The ping `(DUP!)` is evidence of duplicate delivery to the socket. Repeated driver
log lines by themselves would not establish that: `nic/que_mgt.c:4039` calls
`StatsRxPktInfoDisplay` before host reorder/duplicate handling at4131–4165, and
`nic/nic_rx.c:2080–2095` can also log a packet on a drop path. Stats logging is not
an indication-to-host trace. Neither RFB identity nor retry/TID/descriptor/reorder
state accompanies the matching ICMP entries in this capture.

## Source explanation worth testing

The stock source has an intentional ICMP exception:

1. `mgmt/stats.c:399–409` marks RX ICMP packets INDEPENDENT before printing them.
2. `nic/que_mgt.c:6535–6552` tests that marker.
3. `nic/que_mgt.c:9159–9165` makes an independent packet a no-drop packet.
4. `nic/que_mgt.c:5262–5279` can deliver a packet that falls behind the reorder
   window when that no-drop predicate is true.

The corresponding source defaults enable LOWLATENCY_MODE and OSHARE
(`include/config.h:290–297`); the recorded object build command has no override
for those defaults. This predicate's independent-packet case does not itself
require the runtime low-latency setting to be enabled. The object and source
excerpts are preserved; disassembly is supporting build evidence, not proof of
which branch ran for seq22. The separate hardware-RRO path at
`que_mgt.c:3470–3500` has a similar exception, but the candidate object's recorded
build explicitly sets CFG_SUPPORT_HOST_OFFLOAD=0, so it must not be cited as the
executed cause here.

A plausible sequence is that an already-delivered reply is received again, falls
behind the software reorder window, and is delivered by the ICMP no-drop exception.
**That sequence is inferred, not demonstrated by these logs.** Another path,
including descriptor/firmware duplication or an on-air retransmission, remains
possible. Same SSN is not enough without retry, TID, payload format, station and
reorder-window state. Queue duplicate logic also contains A-MSDU exceptions, so
an unconditional SSN filter would be unsafe.

Ordinary router traffic is not a general AWDL userspace relay candidate:
`nic/nic_rx.c:2384–2401` rejects translated frames, protected/DS frames and frames
without the fixed AWDL BSSID before exporting them to ICS. This argues against
an ordinary router reply being exported and echoed through the AWDL userspace
path; it does not eliminate every firmware/RX-path fault. No driver patch in the
current patch set changes the above stock no-drop predicate or stats marker.

## Decision

Do not add an IPID/ICMP/SSN deduplicator, change the BA/reorder algorithm, suppress
the duplicate result, or conclude that normal file data is corrupted. The current
zero-duplicate test gate remains failed. The ICMP-specific exception also means
ping alone cannot establish whether ordinary UDP/TCP data is duplicated.

The next useful comparison is an ordinary-Wi-Fi control and a monitor/scan run
with sequence-numbered ordinary data alongside ICMP, keeping loss, duplicates,
latency and recovery as independent results. To identify the exact branch, add
bounded receive metadata covering retry, TID, translated/raw flag, RFB identity,
station, sequence, reorder window and indication/drop decision. First establish
whether existing diagnostics can supply those fields; avoid a kernel change
until needed. A Mac is unnecessary for a host-to-phone data comparison.

Any phone experiment, new diagnostic module/boot or warning-policy change needs
fresh explicit approval under the owner's device rule. No further experiment
was run in this analysis. The five-second scan recovery remains a partial
observation, not a stability PASS.

Evidence: `scratchpad/out/awdl-duplicate-analysis-20261113` contains the offline
correlation/assertions, output JSON, source excerpts with hashes, and read-only
object disassembly. Older cross-objdump could not read the object's compressed
debug sections; LLVM18 successfully disassembled it. No object/source was changed.

[Prepared ordinary-data comparison](airdrop-data-comparison-20261113.md): ten PC
checks pass; matched ICMP/UDP control and monitor/scan windows await approval.
No further phone experiment was run during preparation.

**First comparison attempt:** normal Wi-Fi control passed300 UDP and60 ICMP
replies with zero loss/duplicates. Monitor Start was refused during an observed
4.5s online scan; no monitored comparison ran. Original services restored. A
controller readiness fix passes11 PC tests and awaits approval for a fresh repeat.
