# 0017 receive warnings: source trace and missing evidence

2026-11-13. PC-only source/artifact review. No phone access, configuration
change, module build/install, reboot or radio experiment in this investigation.

## Verified source path

References below are file:line in `/tmp/gen4m-awdl-preserve-rf`, the built0017
tree. Its `nic/que_mgt.c`, `nic/nic_rxd_v2.c` and
`include/nic/nic_connac2x_rx.h` were compared byte-for-byte with the corresponding
build-kit source under
`/home/minhdang/Work/airdrop-work/buildenv/top/vendor/mediatek/kernel_modules/connectivity/wlan/core/gen4m`:
all three are identical. Their SHA256 values respectively are:

```
4f64fff00730b20829c33ca377613ca298233a478ae890ed08be4a0b0f0ef689
51cfbe1faa50c7aa838da3f8e29b8bbefdb9df40d1a32e15f469769f12ec6bba
b4d872bdc45353ecfc7b009cc7314412f03cea12d913f944b6da7b6ca1a80a52
```

1. soc7_0 chooses `asicConnac2xCapInit` (`chips/soc7_0/soc7_0.c:708`), which
   initializes RX descriptor operations (`chips/common/cmm_asic_connac2x.c:141`)
   including v2 fill/sanity hooks (`:2101–2102`).
2. `nic/nic_rx.c:2329–2337` starts a data-callback RFB with `fgDataFrame=TRUE`,
   then fills descriptor fields. Its sanity hook (`:2364–2368`) invokes the
   selected v2 check.
3. `nic/nic_rxd_v2.c:292–306`: when FCS/DAF/ICV and configured MIC checks pass,
   fragments take the fragment branch; non-NAMP frames take reorder; otherwise
   NDATA sets `fgDataFrame=FALSE`. NDATA/NAMP are descriptor DW2 bits29/30
   (`include/nic/nic_connac2x_rx.h:97–98,356–360`). This is descriptor-based
   classification; it does not prove the actual on-air subtype.
4. After sanity, the AWDL copy-only exporter runs (`nic/nic_rx.c:2380–2382`),
   then normal packets enter `qmHandleRxPackets` (`:2427–2429`). Patch0009 only
   changes what the exporter accepts by frame control; it does not assign
   `fgDataFrame`, change queue destination or choose the normal RX callback.
5. `nic/que_mgt.c:4130–4204`: the eligible translated reorder branch is first,
   then the data-frame branch. The final non-data branch initializes destination
   NULL and reads frame control. BAR goes to `qmProcessBarFrame`; other types
   emit `Mark NULL the Packet for non-interesting type`, increment
   RX_NO_INTEREST_DROP_COUNT and enqueue for disposal. The warning confirms this
   branch was reached, not what subtype/recipient/descriptor caused it.
6. Existing dump calls at `nic/que_mgt.c:4200–4203` are gated by RxIcvErrDbg
   (`include/nic/nic.h:39–69`), default disabled (`common/wlan_lib.c:8965`).
   The collected warning entries do not include corresponding RXD/header dumps.
   Enabling this setting would be a new device configuration experiment; none
   was run. It can dump full packet contents and generate substantial output.

There is a separate standard radiotap path (`nic/nic_rx.c:2310–2316`) gated by
CFG_SUPPORT_SNIFFER_RADIOTAP and `fgIsEnableMon`. The private op6 firmware monitor
command must not be assumed to enter it or to identify every extra RFB as a
monitor copy. Diverting all raw/non-data frames there, treating them as station
data or changing BAR/reorder handling is not justified by current evidence.

## Recovered evidence from the existing ICS capture

`visit-visit.raw.stdout` in
`scratchpad/out/awdl-rf-monitor-collect-20261113T120309Z/` contains778 records:
770 native firmware ICS records (kind0x000c:768 with304-byte payloads,2 with168),
four0xa002 counters and four0xa003 early-management counters. Inventory saved as
`ics-record-inventory.json` beside that raw capture.

The last0xa002 snapshot is:

| Counter | First captured snapshot | Last captured snapshot |
|---|---:|---:|
| Management callback exports attempted |8|8|
| Data callback exports attempted |0|415|
| Data callback, raw/non-translated |0|412|
| AWDL matches |0|0|
| AWDL exports |0|0|
| AWDL export ring-write failures |0|0|

Counter definitions/increments are `nic/nic_rx.c:2133–2136,2197–2204,2221` and
`:2254–2257`. These are cumulative, independently read atomics and sampled at
most twice a second (`:2259–2274`), not per-warning records. Their last sample is
not guaranteed to include every packet before Stop. A zero AWDL-export-drop
counter is **not** proof of zero normal-station packet loss.

There were407 unique warning lines between boottime1162.348071–1163.374861s.
Monitor enable was queued at1162.341605s and Stop at1163.401958s. The rise in raw
callback traffic and warning timing support the hypothesis of monitor-provided
non-data frames reaching the normal queue. They do not establish one-to-one
identity between the412 raw frames and407 warnings. No AWDL match/export occurred
in the sampled counters; the Mac was sniffing, not participating in discovery.

Native kind0x000c is copied from firmware ICS_AGG_HEADER records
(`nic/nic_rx.c:2891–2951`, `include/nic/nic_rx.h:787–794`). It is not the same
record as the host RFB hitting the queue warning. No documented payload mapping
in this source identifies the warning's frame header/descriptor. Do not guess
that its first words are a normal RXD or correlate every native ICS entry to a
warning by count.

[The matched Mac capture](airdrop-rf-r2-capture-analysis-20261113.md) independently
shows baseline-like acknowledgements for the six post-Stop/post-services router
replies, but no deliberate probe was sent during the active interval. This
leaves active-session station delivery and the warning frames unresolved.

## Decision and next gate

Keep the diagnostic gate failed. Keep0017 default off; retain the working0015
driver on disk. Do not suppress the warning, alter frame classification/reorder,
or conclude that monitor traffic is harmless from post-Stop ping alone.

The smallest useful next candidate is **observation only**, bounded to the
explicit op6 role, at this exact warning branch. Record descriptor classification
and validated header metadata before the existing disposition; leave the
original warning, counters, queue destination, BAR and delivery behavior intact.
A proposed diagnostic contract (not implemented or device-authorized yet):

- Per-session aggregate counts of translated/raw, descriptor NDATA/NAMP, actual
  validated frame type/subtype, header availability and relation to the station
  MAC/BSSID; separate inconsistent/short/unreadable cases. Counts must not claim
  queue delivery or firmware ACK.
- At most32 small samples per session, with length/group-valid flags, WLAN/STA/BSS
  indices, descriptor flags, FC/sequence/TID where safely present, MAC relation
  flags, channel and host boottime. No payload dump. Guard all reads by actual
  validated buffer/header bounds, including10/16-byte control-frame cases.
- Counters/sample budget reset only for a genuinely new op6 session, never on
  renewals. Observe only while the role is owned, with race-safe snapshotting
  across NAPI and Stop. No hot-path sleeping, allocation, tuning or new firmware
  commands. Emit versioned records through the existing locked ICS mechanism;
  retain transport/drop counts so missing samples cannot appear to be zero events.
- Host tests for exact bounds, invalid descriptor/header cases, role-off behavior,
  sample cap/reset, concurrent stop and unchanged original queue disposition.
  Build/replay/CRC/import checks before any staging request.

Those observations can distinguish (a) expected extra non-station control or
management frames, (b) normal-station traffic incorrectly classified/dropped,
and (c) malformed/inconsistent descriptors. Only after classification can a
routing fix or narrowly justified policy change be proposed. The diagnostic
build itself will need a new guarded-boot approval and a separately approved
radio experiment. No additional test or warning waiver is currently authorized.
