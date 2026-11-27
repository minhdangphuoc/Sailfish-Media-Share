# R1 capture: clean recovery after a refused monitor start

2026-11-13; offline analysis only. No phone access or new experiment.

Owner supplied `MacBook Pro von Minh_ch36_2026-11-13_13.55.42.708.pcap`.
Local file: `scratchpad/out/mac-capture-review-20261113/MacBook-Pro-ch36-rf-r1-20261113.pcap`.
SHA256 `5bfb317e49155b2e3fbb19948d92655d9e0ae328aeb3f092be0b316e151e0763`.
15,470,592 bytes,62,537 complete packets, all radiotap frequency5180MHz.
Capture11:55:43.016–11:58:34.335UTC. The final packet has280/319 bytes and is
incomplete, well after the complete trial/recovery window11:55:53–11:56:04UTC.
All4,640 phone-related captured frames have valid computed FCS.

Matched phone50:56:a8:07:00:4e and router28:d1:27:5a:70:a8 by MAC/TID/sequence,
time and the phone ICMP traces. WPA payloads were not decrypted; attribution is
correlated, not decrypted ICMP verification. Inter-frame timing uses the Mac
radiotap TSFT clock; no cross-device wall-clock subtraction. The compressed BA
bitmap is32 bytes, SSC low nibble4, TID0; bit mapping uses modulo4096 sequence
numbers. Matched data and BA frames pass FCS verification.

| Phase | Phone SN → AP SN | AP transmissions/retries | First observed phone BA |
|---|---|---|---|
| Run baseline |825→1787,889→1858,890→1859|1/0 each|0.086,0.064,0.064ms|
| Services stopped, before collector |891→1860,892→1861,893→1862|1/0 each|0.064,0.065,0.064ms|
| Immediate recovery after aborted start |894→1863,895→1864,896→1865|1/0 each|0.064ms each|
| Services restored |897→1866,898→1867,899→1868|1/0 each|0.064,0.065,0.064ms|

Example first recovery: phone packet9639, router reply9643 (SN1863), phone
Block Ack9644. No captured retransmission of that reply. Replies1864/1865 are
9840/10108, followed by BAs9841/10109. Post-services replies1866–1868 are
10150/10361/10544, BAs10151/10362/10545. The data exchanges are within the
complete capture region. Captured uplink ACKs are generally64–65us; the first
observed ACK following phone896 is407us later, which does not alone prove that
a prompt earlier ACK was absent. No general zero-loss claim is made.

The phone collector started at boottime746.046471311s; AIS entered ONLINE_SCAN
at746.123790s. OID snapshots returned0x10003 (NOT_ACCEPTED), op6 ownership stayed0,
saved geometry stayed zero, and no RF snapshot/enable log appeared. This supports
scan admission refusal. The controller hid the failed Start reply; its exact
vendor error is unavailable. The visible ack0 cannot establish enable and is
consistent with cleanup Stop. Original services/configuration were restored,
roles/readers inactive, both immediate/post-services gateway checks3/3. New OID
warnings failed the unchanged diagnostic policy. No repeat ran.

**Conclusion:** this aborted-start/collector control did not reproduce the
legacy monitor-only first-reply problem (20 retries/14.406ms). It strengthens
the case for examining the legacy monitor transition, but does not isolate all
variables or prove the RF-width explanation. It does not demonstrate a successful
RF-preserving monitor session or establish connected stability. Preserve this as
a control, not an RF fix PASS. The next gate is one separately approved corrected
R1 attempt with failed-command logging and cleanup status fixed; kernel and stop
policy stay unchanged. A scan may still refuse it; no retry loop is authorized.

Reproduction/artifacts: `analyze-rf-r1.py`, `rf-r1-metadata.json`,
`rf-r1-phone-frames.json`, `rf-r1-phone-blockacks.json` and
`rf-r1-exchange-comparison.json` in the same evidence folder. Phone evidence:
`scratchpad/out/awdl-rf-monitor-collect-20261113T115614Z/`.
