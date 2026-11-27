# Focused capture session — 16 November 2026

Purpose: diagnose unreliable connected discovery and receive loss. This is
correctness and recovery work, not throughput tuning. Sniffer work was previously
deferred; the owner now wants to resume it tonight. No radio experiment,
installation or reboot was performed in preparing this plan. Each experiment
still needs its concrete controller reviewed and separate owner approval.

## Current blocker, verified read-only

USB evidence: `scratchpad/out/awdl-connected-report-20261116T160251Z`.

- Installed add-on is the updated scan-recovery version, SHA256
  `304a5458f5bc2cb8c877d1996c2db071a57b42dfe2b7d770c01561d7dc921d51`.
  Driver 0026 and owlyd hashes match the previous installation record.
- `iw dev wlan0 link` reported **Not connected** at 18:02–18:03 EET. Therefore
  the owner's connected/channel-33 observation cannot be verified from this
  snapshot; do not silently change that report to channel 36.
- The op6 read-only status payload reports active=1, remaining lease=0,
  RX format=1, current snapshot invalid, disable pending=1. Legacy and standalone
  roles report inactive. This is not a healthy live session.
- Recent owlyd logs repeatedly refuse standalone startup on 44, 149 and 6 with
  EBUSY. The pending op6 ownership explains a refusal path; it does not exclude
  additional scan-related busy conditions.
- In `gl_vendor.c`, `awdl_rf_stop_locked()` first requires a successful
  `awdl_rf_snapshot()`. That snapshot rejects a disconnected station. The stop
  therefore retains ownership and the watchdog repeats it. Standalone startup
  refuses while op6 retains ownership. This is a concrete cleanup dependency
  defect, separate from whether the Mac catches advertisements on channel 36.

Do not clear host ownership without disabling firmware monitoring, bypass the
kernel guards, or send the saved router geometry after a connection change.
A forward candidate is now PC-built: [0027 idle cleanup](airdrop-idle-monitor-cleanup-0027.md). It permits the saved geometry only with an entirely inactive, idle radio, and validates/enqueues disable in one main-thread OID. Firmware effect still requires the guarded deployment and regression gates before captures.

## Order and gates

| Order | Check | Mac setup | Advance only when |
| --- | --- | --- | --- |
| 0 | Resolve pending monitor cleanup; confirm actual association/channel, all radio roles off and no capture reader | None | Clean idle state is verified; stop if ownership remains pending |
| 1 | Short normal-Wi-Fi UDP/ICMP baseline with capture | Sniffer on router primary channel; 80 MHz only if the negotiated geometry confirms it | Baseline has no unexplained loss/duplicates or firmware faults |
| 2 | Matched receive-only monitor comparison | Same capture settings, start recording before the phone controller | Loss can be compared with firmware/host trace and packet acknowledgements |
| 3 | Previously prepared aggregation-off comparison, if still needed after 2 | Same router-channel capture, running through recovery | Actual policy verified before/after; bounded independent cleanup is armed; Wi-Fi and policy return |
| 4 | Full add-on discovery, Start/Stop and scan recovery | Stop sniffer; Finder → AirDrop → Everyone | Both devices remain visible through the agreed observation and session/monitor recovery is logged |

The same Mac cannot serve as a useful AirDrop observer while its radio is in
Sniffer mode. Capture tests and Finder observations are separate stages.
Do not change the router channel. Earlier observed router geometry was 36/80;
verify current geometry rather than using the reported “33” as a sniffer setting.

Each run needs one matching phone log and capture, a timestamped start marker,
and cleanup completion before stopping/saving the Mac capture. Inspect each
result before proceeding; skip redundant runs. Do not loosen warning policies
mid-run. Firmware asserts/resets, failed normal-Wi-Fi recovery, unexplained
loss/duplicates and cleanup failure remain failures. Manual transfer tests are
still the owner's deferred hands-on work unless requested again.

## Results

| Check | Phone evidence | Mac capture/observation | Result |
| --- | --- | --- | --- |
| 0: cleanup | Pending op6 ownership observed, disconnected | Not needed | 0027 PC candidate ready; deployment/cleanup test pending |
| 1: normal baseline | Not run | Not captured | NOT RUN |
| 2: receive-only | Not run | Not captured | NOT RUN |
| 3: aggregation control | Not run; settings unchanged | Not captured | NOT RUN |
| 4: full add-on | Not run in this session | Not observed in this session | NOT RUN |
