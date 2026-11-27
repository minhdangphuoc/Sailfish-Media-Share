# Receive-loss census, device results E0/E1 — 17 November 2026

Driver 0028 (observation only) installed, rebooted and verified; then E0 and E1 were run
back to back on the same router, channel 36, same traffic (50 numbered UDP requests,
200 ms apart, burst 4, PC echo at 192.168.31.239). No Mac capture was available
(external device), so Block-Ack joins were not done. No channel, aggregation, service
config or module change. E1 stopped the two services during the run, as the earlier
approved receive-only runs did, and restored them.

Evidence: `scratchpad/out/awdl-census-e0-20261117T100727Z/` and `scratchpad/out/awdl-census-e1-20261117T100922Z/`.

| | E0 monitor off | E1 RF receive-only monitor on |
|---|---:|---:|
| Requests echoed by PC | 50 | 50 |
| Unique replies at phone | **50** | **4** (seq 4, 7, 36, 39) |
| Census: translated single MPDUs (HdrTran=1, 554 B) | 14 | 9 |
| Census: A-MSDU sub-frames (fmt 1 first / fmt 3 last, HdrTran=1) | 36 (18 aggregates) | **0** |
| Census: untranslated data frames (HdrTran=0) of 554-1600 B | 0 | **35** (33 × 1152 B, 2 × 1310 B), SN 71..97 contiguous, TID 0 |
| Census: untranslated frames below 200 B | 0 | 5529 (monitor-visible traffic) |
| "Skip Segmented Data" (DMA read, first 2352 B + last 390 B) | 0 | **64** |
| Reorder "Bub Timeout" lines | 0 | 3 |
| `fgIsEnableMon` | 0 | 0 |

## What this shows

1. The census sees the data. Under monitor, the router's A-MSDUs reach the host
   descriptor parser, but **as untranslated frames** (HdrTran=0, 1152 B), not as the
   translated first/last sub-frames seen in E0. Only the single MPDUs stay translated.
2. The untranslated aggregates are not delivered to the socket: only 4 of 50 replies
   arrived. In the contiguous run 71..97 the untranslated frames are the aggregates; the
   mapping of those SNs to specific probe numbers needs the Mac capture and was not done.
   Singles stuck behind a missing head sequence number are held by the
   reorder buffer and flushed late (bubble timeouts), which is why even some singles
   miss the probe window.
3. 64 multi-segment RX descriptors were skipped at the DMA read (`kal_pdma.c`, the
   segmented-data branch). That branch drops segments when `fgIsEnableMon` is 0,
   which is always the case in this build. They are first/last pairs of 2742 B;
   their content is not yet identified.

This corrects the earlier handoff reading: the frames are not missing from the host. They
arrive in a different form (untranslated) that the normal receive path does not
deaggregate. The earlier "never entered host reorder" statement holds, but the cause is
a delivery-format change under monitor, not lost frames.

## Not established

- Why the firmware delivers aggregates untranslated while monitor is on (a firmware
  behaviour; the monitor command has no translation field in this driver's struct).
- What the host does with an untranslated QoS A-MSDU after `nicRxProcessDataPacket` (the
  census stops before that point). The reject counters show 5679 untranslated frames
  taking the stage-0 "no HdrTran" exit.
- What the 64 skipped segmented frames are, and whether any carries our traffic.
- One run each; E0/E1 order effects not excluded. A-B-B-A repeat not done.
- No Mac capture, so no Block-Ack-by-SN confirmation for E1.

## Cleanup state after E1

Roles off, both services active, Wi-Fi associated at 5180 MHz, gateway ping 3/3, no new
kernel BUG/assert; the only error line is the known stock wake message
(`soc7_0ForceEnableHostCsrIrq ... 0xdeadfeed`).
