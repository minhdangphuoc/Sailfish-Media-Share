# D1 repeat capture: baseline-like recovery, likely ACK warning candidate

2026-11-13. Offline analysis of the owner-supplied capture only. No phone access,
new radio run, install or reboot in this review.

Capture `MacBook Pro von Minh_ch36_2026-11-13_15.09.32.915.pcap`, local
`scratchpad/out/mac-capture-review-20261113/MacBook-Pro-ch36-d1-repeat-20261113.pcap`.
SHA256 `69526a19045f39f343d6d1390244d21bbbabb796dcb7eb15d17db8c3eeb04d6e`.
63,291,392 bytes,321,789 complete packets, all5180MHz/channel36. Complete packet
range13:09:33.195–13:16:55.740UTC. Final packet28/92 bytes is truncated, after
the complete13:12:34–13:12:46UTC test/recovery window. All872 phone-related
captured frames have valid computed FCS.

## Router recovery exchanges

Matched MAC/TID/sequence/time to the repeat phone ICMP trace. WPA payloads were
not decrypted; these are correlated exchanges, not decrypted ICMP verification.
Inter-frame timing uses the Mac radiotap TSFT clock. All matched compressed BAs
have32-byte bitmaps, SSC low4 and TID0, with data/BA FCS checks passing.

| Phase | Phone SN → AP SN | AP transmissions/retries | First observed phone BA |
|---|---|---|---|
| Run baseline |874→1205,875→1206,876→1207|1/0 each|0.065,0.065,0.064ms|
| Services stopped, before collector |877→1208,878→1209,880→1210|1/0 each|0.064ms each|
| Immediate recovery after op6 Stop |881→1211,882→1212,884→1213|1/0 each|0.065,0.064,0.064ms|
| Services restored |885→1214,886→1215,887→1216|1/0 each|0.064ms each|

First recovery request packet146909, router reply146916 (SN1211), phone BA146917.
Further immediate replies147608/148105 have BAs147609/148106; post-services
replies148212/148717/149085 have BAs148213/148718/149086. No captured retries
for any of the six recovery replies. Each of the12 matched phone requests has
an observed router ACK64–65us later.

This reproduces baseline-like recovery after an active RF-preserving monitor
session, as the earlier0017 active capture did. The legacy monitor-only control
had20 retries/14.406ms on its first reply. It supports the RF-preserving direction,
but short sessions and different contexts do not establish causality, long-run
stability, application coexistence or file-transfer reliability. The repeat's
host recovery checks were3/3 immediately and3/3 after original services resumed.

## Single own-receiver warning: candidate, not proven identity

The complete0018 epoch2 counted426 raw non-data control/management warning events;
own-RA aggregate1, own-TA0, snapshot BSSID in address3=0. The own-RA event occurred
after the first32 samples, so its individual FC/timestamp is unavailable. It
cannot be identified directly from the diagnostic summary.

Sample5 is a beacon with sequence345,335 bytes without FCS, boottime
1290.556731603s. In the local pre-/post-test capture interval, one beacon matches
sequence/length: packet145965 from d8:07:b6:81:73:c1,339 bytes including FCS,
Mac TSFT1015956382us, PC13:12:39.659288UTC. This gives an **inferred** bridge from
host boottime to the Mac TSFT clock; latency and the sample's absent MAC/hardware
timestamp prevent exact synchronization proof.

Under that bridge, the active epoch maps approximately to Mac TSFT
1015939053–1016946268us. The only captured phone-related exchange in that window,
also unchanged with a20ms margin, is:

- Packet146154: phone→router Null frame, SN1237, PM1,28 bytes including FCS.
- Packet146155: ACK addressed to50:56:a8:07:00:4e,14 bytes including FCS,
 81us after the Null frame. Both computed FCS values are valid.

This ACK is a plausible candidate for the single own-RA warning. An ACK carries
no station data payload, and this capture shows the router acknowledged that
Null frame on air. But the warning's capped-away individual metadata, one
sequence/length anchor and possible sniffer omissions mean the association is
not proven. Do not state that this definitively identifies the warning or that
all associated-station control handling is safe to ignore. The captured control
subtype5 frames elsewhere also need layout-aware interpretation; our generic
parser's second address field must not automatically be treated as a transmitter
address for every control subtype.

## Decision

Diagnostic evidence is complete and recovery is independently observed; the
agreed warning gate still FAILS. Nothing was suppressed, re-routed or waived.
No active-session ICMP workload ran; the Null/ACK is useful on-air control-path
evidence, not a test of associated data delivery while monitor is enabled.

Next PC preparation should target one bounded **active-session router-health
measurement**, with existing metadata and a reviewed policy for these observed
non-data monitor warnings. That is a proposed new experiment, not authorized or
run. Its commands, finite timing, classification checks and stop rules must be
made reviewable before requesting approval. Do not change the normal queue,
BAR/reorder, aggregation or hardware ACK handling based on these observations.
No new kernel/reboot is justified merely to repeat the same recovery measurement.
Manual file send/receive remains deferred to the owner.

Artifacts in the capture folder: `analyze-d1-repeat.py`, `d1-repeat-metadata.json`,
`d1-repeat-phone-frames.json`, `d1-repeat-phone-blockacks.json`,
`d1-repeat-exchange-comparison.json`, `match-d1-warning-window.py` and
`d1-repeat-warning-window-candidates.json`. Phone evidence:
`scratchpad/out/awdl-rf-monitor-collect-20261113T131300Z/`.
