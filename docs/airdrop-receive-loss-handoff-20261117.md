# Connected AirDrop investigation — handoff, 17 November 2026

## Status and stop point

**Stopped at the owner's request. No root-cause fix is established.** Connected
AirDrop must not be described as stable. The latest capture strongly associates
ordinary receive loss with A-MSDU delivery while the RF monitor role is enabled.
It does not identify the exact failing firmware routine or driver statement.

No aggregation setting was changed. The proposed aggregation-off comparison was
prepared locally only, never staged or executed. The owner explicitly rejected
pursuing a workaround and requested this report. No further phone experiment,
installation, reboot or automatic downgrade is authorized by this report.

## Latest matched experiment

Artifacts: `scratchpad/out/awdl-rxonly-aircapture-0027-20261117-r2/`.
The approved experiment used installed driver0027, receive-only monitoring,
ordinary UDP echoes and ping. The full AirDrop add-on was stopped during the
receive phase. There was no AWDL transmission, requested scan, aggregation
change, driver installation or reboot.

| Measurement | Normal control | Monitoring |
|---|---:|---:|
| UDP requests sent | 10 | 50 |
| Unique replies received by phone | 10 | 40 |
| Missing replies | 0 | 10 |
| Duplicate replies | 0 | 0 |
| Packet-tap drops | 0 | 0 |

The PC received and echoed all50 monitored requests exactly once. Missing probe
numbers: **16,17,30,31,34,35,36,37,39,40**. The complete numbered kernel trace
(epoch263), phone packet tap and application socket agree on the same40 replies:
40recognized decoded ingress,40host candidates, zero reported sanity/null drops.
ICMP passed10/10. No AIS scan transition was logged in the interval. The run
completed its planned data; its failure was the UDP loss result, not the timer
warning which stopped the previous short attempt.

This narrows the loss to before the instrumentation recognizes decoded ingress.
That is not equivalent to proving the frames never entered any host path:
the recognizer depends on finding the expected decoded packet/test tag.

## Supplied Mac capture: verified observations

Original name: `MacBook Pro von Minh_ch36_2026-11-17_07.39.09.427.pcap`.
Local copy: `scratchpad/out/awdl-rxonly-aircapture-0027-20261117-r2/mac-capture.pcap`.
SHA256: `582557e39687d440a76ba534203e497180e6cd4663406d4fa9a17bf399fed1ef`.

The capture has32,806 complete packets, all on5180MHz/channel36, covering
07:39:09.472–07:41:27.948 EET. Its last record is partial (60/96 bytes), after
the experiment. The07:40:00–07:40:27 window contains6,523 packets; maximum
interpacket gap is45.182ms. All740 phone-addressed frames in the capture have
valid FCS. This is usable matching evidence, unlike the earlier gapped capture.

Selected router-to-phone UDP-sized traffic comprises46single594-byte MPDUs and
seven1172-byte MPDUs with the QoS A-MSDU bit set. All53 selected MPDUs have a
matching phone Block Ack for their sequence number and TID. The seven aggregates
split into two during normal calibration and five during monitoring. The latter
five also have matching60-byte MAC-header/encrypted-prefix snapshots in the
phone's firmware raw capture:

| Inferred missing probes | Mac packet | Time EET | 802.11 SN | CCMP PN | Phone Block Ack packet | Firmware raw offset |
|---|---:|---|---:|---:|---:|---:|
|16,17|16041|07:40:10.783371|150|4611|16042|228696|
|30,31|16902|07:40:13.583750|165|4626|16904|428260|
|34,35|17221|07:40:14.384015|169|4630|17222|509820|
|36,37|17361|07:40:14.784649|171|4632|17362|542060|
|39,40|17555|07:40:15.382134|173|4634|17556|592004|

Each listed aggregate has valid FCS and no retry flag. The two calibration
aggregates (packets13775/14015, acknowledged by13776/14016) occur in a control
where all10 replies arrived. All40 selected monitoring singles align with the
40delivered replies. Frame-to-probe mapping is **inferred from timing, size,
order and counts**: encrypted payloads were not decrypted. Block Ack inclusion,
A-MSDU bits and firmware-prefix matches are direct observations. The86µs TSFT
start-to-start separation must not be called frame-end ACK latency.

Evidence files in the r2 directory:

- `verification.json`, `probe-trace.json`, `phone/visit/`: measured loss, numbered traces and raw firmware data.
- `aggregate-ack-evidence.json`: aggregate metadata and matching Block Acks.
- `aggregate-firmware-prefix-matches.json`: independent firmware-prefix offsets.
- `all-test-sized-ack-evidence.json`: all53 selected MPDUs and matching Block Acks.
- `capture-metadata.json`, `capture-all-frames.json`, `analyze-capture.py`: parsing metadata and reproducible parser.
- `post-test-policy-and-identities.json`, `final-state.json`: settings, identity and recovery evidence.

Some earlier result files still say capture pending because they predate this
analysis; this report supplies the subsequent correlation, without rewriting
the original test record.

## Interpretation and remaining core question

The strongest lead is **monitor-dependent handling of received A-MSDUs**.
The router transmitted the suspected bundles; the phone acknowledged them; their
prefixes reached firmware capture; the corresponding normal replies never
appear at recognized decoded ingress. A scan or the full AirDrop protocol is
not required to reproduce the problem. Simply extending discovery timeouts,
hiding warnings, or retrying the UI would not explain or repair this data loss.

Still unresolved:

1. Does monitor configuration cause firmware to stop producing the ordinary
   deaggregated receive descriptors for those MPDUs?
2. Or does an early host path reject, misinterpret or divert descriptors before
   the numbered packet recognizer can identify them?
3. Are monitor/raw records and ordinary receive records sharing an ownership,
   descriptor-format, buffer or delivery path incorrectly?

These are investigation questions, not established causes. Prefix presence in
ICS proves a raw observation, not successful production of normal Ethernet
subframes. The exact firmware/host boundary therefore remains unproven.

Relevant current source tree: `scratchpad/build/gen4m-awdl-rx-policy/`.
Start with the monitor configuration and raw receive path in `nic/nic_rx.c`
(including diagnostics near line2190), then the normal receive/deaggregation
and queue-management paths. Existing receive settings are updated for station
firmware commands in `mgmt/cnm_mem.c:1397–1431`. The stock aggregation setter is
`os/linux/gl_wext_priv.c:15959`; its presence does not make it a root-cause fix.
The read-only policy command is registered in `os/linux/gl_cmd_validate.c:969`.

## Changes already made during the wider investigation

- Driver diagnostics and numbered receive tracing were added to localize loss.
  They exposed a delivery gap; their presence is not a repair.
- Driver0027 fixes a separate idle/disconnected monitor-disable ownership bug:
  guarded main-thread disable can use saved geometry only in tightly checked
  inactive/idle conditions. It does not force-clear ownership after a failed
  firmware operation. Deliberate disconnected fallback still needs its own
  hardware regression; boot verification alone does not cover it.
- The add-on now polls every500ms during scan recovery instead of every5s,
  retaining its10s recovery deadline and normal5s polling.22host tests passed.
  Several short recoveries were observed, but sustained scans/discovery
  flicker and this receive loss remain unresolved.
- Earlier UI wording/integration updates were installed. They do not establish
  correctness of the connected radio data path.

Supporting records: `docs/airdrop-idle-monitor-cleanup-0027.md`,
`docs/airdrop-scan-recovery-20261116.md`,
`docs/airdrop-segmented-rx-audit-20261114.md`,
`docs/airdrop-ui-review-20261115.md`.

### Changes in the latest capture-analysis pass only

Downloaded/parsed the supplied capture and wrote the three ACK/prefix evidence
JSON files listed above. Read-only USB queries confirmed the existing ConnMan
service object and unchanged live receive settings; no phone setting changed.

A local-only draft was copied from the deferred0026 experiment into
`scratchpad/out/awdl-noamsdu-control-0027-20261117-r1/`:

- Updated module/program identity pins, USB interface, paths and experiment token.
- Removed unused historical module-restoration functions from the draft.
- Corrected its policy parser: the actual valid query has four trailing NUL
  bytes; the old parser stripped one and would reject it. The new parser accepts
  only exact supported policy strings with bounded0–4 trailing NUL bytes.
- Added armed-recovery/live-policy checks before the receive-only phase.
- 20 local host tests passed, including old-parser-fails/new-parser-passes on the
  saved real reply and recovery failure ordering.

**This draft is stopped, unapproved, unstaged and incomplete as a deployment
bundle.** Final deployment manifests and end-to-end execution were not produced.
Its recovery timer and temporary aggregation-off behavior were never tested on
the phone. It is not an installed solution and must not be run implicitly.
The older0026 draft is also historical/unrun. No application/driver source
was changed in this latest analysis pass.

## Current device state and limits

Last completed experiment cleanup: `CASE_EXIT=1 SAFE=1 RECOVERY=0`.
Both original services restored active/idle, RF role off, reader closed,
router Wi-Fi3/3 (10.004–11.598ms). Later read-only policy query at08:15:44 EET:
`v=1 mask=15 rx=1 ht=1 vht=1 he=1 eht=255`.
These are timestamped observations, not a promise of the device's future state.

Installed/loaded0027 BuildID: `9ff1c64c7ad2ad78fc6db3117efa217431450de5`.
Module SHA256: `6ab1df6e8283a40709e88193d3104f649347471481f214bbed889e4f465754b0`.
Add-on SHA256: `f9909236ab9b496f583803b93082f84e77d0d4599f7351ed26529d5c9d9003ca`.
Owly SHA256: `017b75afaccc9ab6041cc1fe1e6730aca18033ade83c27848261396c61afa8ce`.
Driver checks found no new imports or recorded CRC mismatches, but retain the
same15 unversioned imports: full modversion coverage is not established.

Hindrances: encrypted packets prevent direct UDP-number identification; raw
capture and decoded tracing observe different stages; no proven descriptor-level
mapping exists across that gap; background scans and timer-gated aborts shortened
some earlier experiments; quiet/short discovery success is not sustained
reliability. Earlier passive capture gaps and an unavailable transfer-query
preflight were recorded rather than treated as passes. No sustained connected
file-transfer reliability claim follows from these tests.

Future work should identify the failing descriptor/delivery transition while
preserving normal aggregation, rather than deploy the proposed bypass. That work
has not been performed here. Device rules remain: explicit approval per new
experiment/install/reboot, USB-bound access, no router channel change, no
rmmod/insmod, no automatic downgrade, no commits.
