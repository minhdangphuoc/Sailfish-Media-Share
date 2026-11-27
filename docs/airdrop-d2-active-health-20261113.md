# D2 no-Mac check: one router reply during the active monitor role

2026-11-13. Owner asked for work without a Mac and authorized this bounded check
with “ok go”. PC controller checks16 plus decoder5 passed before staging.
Same loaded0018 module, op6 three-second lease and diagnostic stop policy.
No Mac, Apple-device setup, install, reboot, channel visit, raw-frame injection,
lease renewal or second attempt.

Evidence under `scratchpad/out/`:
`awdl-rf-monitor-stage-20261113T132532Z`,
`awdl-rf-monitor-run-20261113T132540Z`,
`awdl-rf-monitor-collect-20261113T132558Z`.
Fresh device folder `/opt/awdl-rx-diagnostic-0018-monitor-active-health1`.

## Observed result

One ordinary IP echo to192.168.31.1 bound to wlan0 received one reply in
**4.184ms**, with no duplicate. The script queried active op6/valid matching
saved/current36/80MHz geometry immediately before and after the echo. Those
queries both succeeded. Start/Stop acknowledged0; no renewal. The independent
`visit-active-gateway.txt.stdout` preserves the echo output. Association to
CatchMelfYouCan on36 remained throughout the observed checks.

This establishes one successful host-observed router data exchange while the
monitor role remained active. The status reports driver ownership/negotiated
geometry; there was no independent Mac RF capture. It is not proof of continuous
firmware monitor state on every instant or a long-duration coexistence result.

The complete diagnostic epoch3 contains268 warning events,32 written samples,
236 capped,0 failed writes,0 unclassified. All268 were raw/NDATA/NAMP. Histogram:
1 control subtype2,7 control subtype5,17 beacons,92 Block Acks,33 RTS,95 CTS,
5 actions,17 ACKs,1 Action No Ack. No data-type FC in this warning branch.
Aggregate own-RA4, own-TA0, snapshot-BSSID-in-address3=4. The32 individual samples
have no address relation; the station-related events are outside the sample cap,
so their individual type/identity cannot be assigned from counts alone. In
particular, do not call all four own-RA frames ACKs or all four BSSID matches
beacons solely from this aggregate.

Five complete AWDL action RX exports occurred; raw validation confirms FCd000,
BSSID00:25:00:ff:94:73 and action prefix7f0017f208. Metadata is preserved in
`awdl-rx-verified.json`. This is connected receive-path evidence, not a file
transfer, successful application discovery or peer-identity proof.

## Policy gate and cleanup

**Overall diagnostic gate FAIL:**268 stock receive warnings remained, as agreed.
The exact reviewed CNM timer message was16ms late and separately recorded; no
broader waiver. No fresh firmware assert/reset/panic found. Diagnostic stream
and full-epoch accounting validation passed, despite the warning gate failure.

Cleanup verified op6/legacy roles inactive, no pending disable, reader closed,
original services active and configuration unchanged. Immediate gateway3/3 at
11.443/12.195/15.052ms; after services3/3 at8.183/19.203/12.781ms. No reboot or
Wi-Fi toggle was needed. Loaded0018 remains temporary and off; working0015 stays
on disk. No persistent connected-mode configuration was installed.

## Implication and next work

The no-Mac check achieved its narrow target: router data can pass in this short
RF-preserving session. Combined with the independent post-Stop captures, it
supports this direction without establishing a generally stable connected
AirDrop mode. Remaining work includes an explicit classification/logging decision
for monitor non-data frames and userspace lifecycle integration; neither should
change ordinary data/BAR/reorder handling or silently waive diagnostics.

PC-side review, implementation and host testing can continue without a Mac.
Any further phone radio experiment, changed policy, deployment or reboot requires
its own authorization. Manual file send/receive remains deferred to the owner.
