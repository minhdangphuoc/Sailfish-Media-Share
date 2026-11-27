# 0017 active-monitor capture: reply timing improved, warning gate failed

2026-11-13. Offline analysis of the owner-supplied Mac capture only; no phone
commands, new radio experiment or installation in this review.

Capture `MacBook Pro von Minh_ch36_2026-11-13_14.02.31.051.pcap`, local
`scratchpad/out/mac-capture-review-20261113/MacBook-Pro-ch36-rf-r2-20261113.pcap`.
SHA256 `ede530d41fdcb96e8bd2bafc89bd6a720d123839229cad4c34a887ac567123a4`.
13,758,464 bytes,40,948 complete packets, all5180MHz/channel36. Complete packets
span12:02:31.358–12:04:22.659UTC. Final packet340/341 bytes is incomplete, well
after the complete12:02:49–12:03:01UTC trial/recovery window. All335 phone-related
captured frames have valid computed FCS.

Phone50:56:a8:07:00:4e and router28:d1:27:5a:70:a8 exchanges were matched by
MAC/TID/sequence/time to the collected phone ICMP trace. WPA payloads were not
decrypted. Inter-frame times use the Mac radiotap TSFT clock, not cross-device
wall-clock subtraction. Matched compressed BAs use32-byte bitmaps, SSC low4,
TID0; data/BA FCS checks pass. Sequence attribution is correlated, not decrypted
ICMP validation.

| Phase | Phone SN → AP SN | AP transmissions/retries | First observed phone Block Ack |
|---|---|---|---|
| Run baseline |929→1880,930→1881,931→1882|1/0 each|0.064,0.065,0.064ms|
| Services stopped, before collector |932→1883,933→1884,935→1885|1/0 each|0.064,0.064,0.065ms|
| Immediate recovery after op6 Stop |936→1886,937→1887,938→1888|1/0 each|0.064ms each|
| Services restored |939→1889,940→1890,941→1891|1/0 each|0.064,0.064,0.065ms|

First recovery exchange: phone packet7268, router reply7274 (SN1886), phone BA7275.
Further post-Stop replies7578/8099 have BAs7579/8100; after services replies
8204/8441/8599 have BAs8205/8442/8600. No captured retries for any of these six
replies. All12 matched phone requests received observed router ACKs64–65us later.
All matched phone requests have PM bit1; no new stuck-power-save conclusion.

This differs from the earlier legacy monitor-only control: first router reply
had21 transmissions/20 retries and14.406ms to first observed phone BA. The earlier
visit had26 transmissions/25 retries and21.328ms. The aborted0017 start/collector
control also had zero recovery retries and64–65us BAs. Here, unlike that aborted
control, the RF-preserving role was observed active in two status queries, with
matching saved/current negotiated36/80MHz geometry.

Phone log confirms snapshot at boottime1162.341544s, monitor enable send at
1162.341605s, Stop send at1163.401958s; enable/Stop each acknowledged0. These are
host driver/queue indications, not independent firmware-config acknowledgements.
First recovery request is at1163.918712s, about517ms after the Stop-send log;
there is no deliberate gateway probe during the active interval. Recovery checks
were3/3 immediately and3/3 after original services resumed. Roles inactive,
reader closed, configuration unchanged; no fresh firmware assert/reset found.

**The diagnostic gate still FAILED:**407 unique collected RX warnings between
1162.348071 and1163.374861s, `Mark NULL the Packet for non-interesting type`.
Controller log repeats some during its two diagnostic checks; count unique dmesg
entries, not810 displayed lines. Source `nic/que_mgt.c:4177–4204` emits this in
qmHandleRxPackets when fgDataFrame is false and the frame type is not BAR, marks
it RX_PKT_DESTINATION_NULL and increments RX_NO_INTEREST_DROP_COUNT. The current
log does not show the affected frame headers/descriptors, so it does not prove
these are harmless monitor copies or normal-station data loss. Do not suppress
the warning or waive the gate. Raw ICS decoder reported778 unknown records, no
decoded AWDL frame/channel events; AWDL RX is not demonstrated by this run.

**Decision:** retain0017 as an experimental candidate. The first active-monitor
run has baseline-like post-Stop acknowledgement timing, supporting preservation
of station RF settings as a useful direction. One run, differing controller
sequence and unclassified RX warnings do not prove causality or stable connected
AirDrop. Next PC work is to trace monitor receive classification and identify
what descriptor/header evidence is needed to separate monitor copies from
station traffic, while preserving the normal delivery/reorder path. Any new
kernel, reboot or radio experiment needs its own review and owner approval.
No repeated visits, discovery/transfer or permanent upgrade is justified yet.

Evidence: `rf-r2-metadata.json`, `rf-r2-phone-frames.json`,
`rf-r2-phone-blockacks.json`, `rf-r2-exchange-comparison.json` and reproducible
`analyze-rf-r2.py` in the capture folder. Phone/controller evidence:
`scratchpad/out/awdl-rf-monitor-collect-20261113T120309Z/`.
