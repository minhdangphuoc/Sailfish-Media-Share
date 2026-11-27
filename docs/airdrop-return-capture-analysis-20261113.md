# Channel36 return capture: offline findings

2026-11-13. No phone experiment or configuration change occurred in this review.
Owner-supplied Mac capture spans10:22:08.733–10:26:35.969UTC on5180MHz/channel36,
142945 complete packets. Its final packet is truncated (10/64 bytes); the test
window is earlier and complete. SHA2566824b833dc00511fcd28207311b2c90f8c8fc4d843931a31fde8a1ae29bd0841.
The previous channel44 capture is unrelated to this comparison.

Matched MAC/TID/sequence numbers to observed-run2 phone logs. WPA payloads were
not decrypted; the sequence/time/length correlation identifies the exchanges.
All853 phone-related captured frames have valid computed FCS. Time deltas below
use the Mac radiotap TSFT clock only, not cross-device wall-clock subtraction.

| Phase | Phone SN → AP SN | AP transmissions | First observed Block Ack |
|---|---|---|---|
|before|384 → 1578|1|0.073 ms|
|before|385 → 1579|1|0.072 ms|
|before|386 → 1580|1|0.073 ms|
|after|387 → 1581|26|21.328 ms|
|after|388 → 1582|1|0.077 ms|
|after|389 → 1583|4|0.945 ms|

Uplink requests were each followed by an AP ACK:65us before,77us after. The first
post-test router reply is packet87693, SN1581. It appears26 times (25 retry-flagged
copies), through87746, over21.252ms. Phone Block Ack87747 includes SN1581 and is
first observed21.328ms after its first transmission. Baseline BA delays were
0.072–0.073ms. The next recovery response has0 retries/0.077ms BA delay; the third
has3 retries/0.945ms. Host recovery ping reports3/3, first RTT34.536ms.
This independently establishes on-air phone/AP exchanges after the test on36.
It does not establish on-air44 residence or the unconnected AWDL-BSS ACK gate.

Block Ack parsing checks control0x0004, starting-sequence field and32-byte
bitmap (fragment indicator4); the acknowledged sequence is mapped modulo4096.
This matches the [Wireshark primary dissector](https://raw.githubusercontent.com/wireshark/wireshark/master/epan/dissectors/packet-ieee80211.c)
compressed-BA size/bitmap logic at36080–36097 and35977–36034. Packet87747 starts
at1326, with bit255 acknowledging1581. The three baseline BAs map identically
for1578–1580. Exact packet records/bitmap bytes are saved beside the capture.

What is verified: AP received/acknowledged all three outgoing recovery requests;
AP transmitted all three correlated replies; the first reply experienced many
retries before the first captured phone BA. Later exchanges were much quicker.
Phone power-management bit is set both before and after; this alone does not
show a newly stuck power state. No earlier phone BA for1581 is present in this
capture; a sniffer can miss frames, so this does not prove none was transmitted.
AP retransmissions are directly observed regardless of that uncertainty.

What remains inferred: a transient receive/acknowledgement problem explains the
slow first recovery exchange. The capture does not prove whether radio return,
monitor teardown, power-management interactions, AP behaviour or other receive
conditions caused it. It does not contain the original earlier2/3 failure.
Do not call that failure fixed or change aggregation/BA state, power policy or
hardware-ACK handling from this one recording.

Next diagnostic prepared: repeat only the monitor control with an independent
Mac capture on the same36 settings. The earlier monitor-only control also had
a33.409ms first recovery RTT, but no corresponding Mac capture was supplied.
The observed-visit first recovery RTT was34.536ms. A matched no-visit capture can
separate monitor teardown from ROC involvement before a kernel change.
No policy change is proposed: RX warnings still fail the strict gate, and all
loss/assert/reset conditions remain. No further radio experiment is authorized.

Artifacts: scratchpad/out/mac-capture-review-20261113/ch36-analysis-summary.json,
ch36-correlated-frames.json, ch36-phone-blockacks.json, ch36-first-recovery-context.json,
phone-frames-tcpdump.txt and the unchanged source capture. tcpdump also reports
the truncated last record; no whole-file completeness claim is made.

## Matched monitor-only capture: received and analysed

Owner supplied MacBook Pro von Minh_ch36_2026-11-13_13.02.51.662.pcap.
SHA256876189b1f73ac78c0a529dbc56f0b728e3d5e927e3fe8d7ee044516509d5ba5e.
It spans11:02:51.935–11:11:47.540UTC, all5180MHz,145893 complete packets.
The final packet is truncated184/454 bytes, after the complete comparison windows.
All1079 captured phone-related frames have valid FCS. No phone access occurred
in this offline review. Host records confirm actual monitor control4 had
permission0, no op4 and no visit counter change.

| Phase | AP reply SN | AP transmissions / retries | First captured matching BA |
|---|---|---|---|
|setup-only-after|1601|1 / 0|0.076 ms|
|setup-only-after|1602|1 / 0|0.076 ms|
|setup-only-after|1603|1 / 0|0.076 ms|
|before-monitor|1607|1 / 0|0.072 ms|
|before-monitor|1608|1 / 0|0.073 ms|
|before-monitor|1609|1 / 0|0.073 ms|
|after-monitor|1610|21 / 20|14.406 ms|
|after-monitor|1611|1 / 0|0.077 ms|
|after-monitor|1612|4 / 3|1.216 ms|

The capture-only setup3 recovery has no retries and~0.076ms BAs. Immediately
before the actual monitor session, all three replies have no retries and
0.072–0.073ms BAs. After the monitor-only session, the first AP reply SN1610
has21 transmissions/20 retries and a first captured matching BA14.406ms later.
It starts at packet66924, ends66964, and phone BA66965 acknowledges1610.
Uplink request SN514 is packet66916, with prompt AP acknowledgement77us later.
Subsequent replies recover to0.077ms (no retry) and1.216ms (3 retries).

| Compared first reply | ROC visit | AP retries | First captured BA |
|---|---|---|---|
|Observed visit run2, SN1581|Yes|25|21.328ms|
|Matched monitor control4, SN1610|No|20|14.406ms|

**Verified conclusion:** ROC is not necessary to reproduce this transient.
The monitor/session-transition path reproduces the same kind of initial
receive/acknowledgement disruption. Capture logging alone did not reproduce it
in the setup-only comparison. These small samples do not prove it never does.
They do not isolate enable versus disable, exclude every AP/power-management
interaction, explain the original missing echo, or prove that earlier BAs were
never sent. ACK timing is first-observed capture timing, with AP retries directly
visible. Association and all three recovery echo replies succeeded in control4.
No kernel, BA/aggregation, hardware-ACK or power-policy change has been made.

### Concrete RF-configuration hypothesis from source

The same recording contains5198 router beacons with primary36, secondary offset1,
VHT width1, centre42/0: HT IE240506… and VHT IE012a00fcff. This advertises80MHz;
mac.h:1909 and wlan_def.h:940 define the corresponding width values.
Beacon sample packet12 and profile counts are saved in
monitor-router-beacon-profile.json. This verifies AP advertisement, not the
station's currently negotiated BSS geometry.

Our connected `gl_vendor.c:1798–1810` builds the monitor command with
ucChannelWidth=CW_20_40MHZ, zero secondary offset and channelS1=primary36.
`awdl_monitor_send:1760–1770` reuses those fields for disable. The unified
conversion in `nic_uni_cmd_event.c:5573–5617` copies ENABLE and CONFIG tags,
including width/secondary/centres, even on disable. Thus commands contain an
explicit narrow configuration that differs from the AP's advertised operation.
Firmware interpretation and causality are not established by host source.

The driver also logs bw2/0 before and bw0/0 afterward. **Do not interpret these
numbers directly as negotiated MHz:** `gl_cfg80211.c:915–924` prints rate_info.bw
populated from driver caches, and kernel rate-info enums differ from VHT channel
width enums. This cache observation is not independent RF-state confirmation.

Next candidate target: preserve the associated BSS's actual RF geometry through
connected monitor enable/disable, validate it and make any experimental change
opt-in so existing command defaults/standalone behaviour stay intact. Do not
blindly use AP beacon width or invent firmware semantics. Capture negotiated
BSS geometry in the candidate diagnostics first. A new kernel patch requires
host tests, a kit build, unchanged import/modversion checks and separate guarded-
boot approval before testing a monitor-only comparison. No such candidate has
yet been built or installed. Revisit20ms ROC only after monitor transition is
clean; transfer tests remain deferred to owner use. No new experiment authorized.

Artifacts: monitor-capture-metadata.json, monitor-phone-frames.json,
monitor-phone-blockacks.json, monitor-exchange-comparison.json,
monitor-router-beacon-profile.json and paired-capture-conclusion.json under
scratchpad/out/mac-capture-review-20261113.
