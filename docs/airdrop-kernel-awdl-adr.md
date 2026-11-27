# AWDL off-grid MVP: merged decision

**16 November, 18:23 EET — recovery-poll add-on installed and verified.** Running hash matches; driver 0027/UI/settings unchanged, services idle and normal Wi-Fi 3/3. No reboot. Discovery stability after this update is unverified. [Installation evidence](airdrop-scan-recovery-20261116.md).

**16 November, post-0027 discovery failure:** a 7.8s scan cleared before the add-on recovery deadline, but five-second polling missed the usable window and stopped the session. A PC-built add-on patch polls every 500ms during recovery without extending the ten-second limit. 22 tests pass; not installed. [Trace, fix and deployment gate](airdrop-scan-recovery-20261116.md).

**0027 activation PASS, 16 November 18:15 EET:** loaded/disk identity match, all AWDL roles off, original programs/config unchanged, normal router Wi-Fi 3/3. Disconnect-cleanup behavior remains untested and requires separate approval. [Activation evidence and next gate](airdrop-idle-monitor-cleanup-0027.md).

**16 November: 0027 cleanup candidate, PC-only.** Read-only inspection proved expired op6 ownership remained pending while disconnected. 0027 adds an idle-only disable path validated and enqueued on the main thread, preserving refusals during active radio work. Host regression and module compatibility checks pass; firmware effect is unverified. [Evidence, constraints and deployment gates](airdrop-idle-monitor-cleanup-0027.md).

**Owner deferred sniffer-dependent stability work (15 November).** The aggregation-off experiment was not approved and has not run.0026 remains installed; boot, normal Wi-Fi and live-query checks passed. Connected receive loss/duplicates remain unresolved. No further phone test or change is authorized by this deferral. [Deferred plan](airdrop-rx-amsdu-control.md).


**Latest0023 retry stopped before monitoring:** calibration10/10,
then another root-expiry warning beyond16ms. Reply latency reached2.45s;
no monitoring trace ran. Services and independent Wi-Fi recovery passed;
0023 retained.0024 is PC-built only: reports a stale expiry as INFO only when
the list was proven empty under lock; pending-timer WARN remains unchanged.
No scheduling/data-path change or packet-loss fix is claimed. Installation,
reboot and any later radio trial remain separately gated.
[Evidence and candidate](airdrop-segmented-rx-audit-20261114.md#0023-receive-only-retry--baseline-warning-repeated0024-pc-candidate).


**Latest0023 trial stopped before monitoring:** calibration10/10 passed,
then a4288ms root-expiry warning exceeded the unchanged16ms gate. No monitor
phase or packet trace ran; a stale empty-list expiry remains possible, not
proven. Services and independent Wi-Fi recovery passed;0023 retained. A fresh
PC-checked retry is prepared with execute permissions checked, unchanged stop
rules and separate approval required.
[Evidence](airdrop-segmented-rx-audit-20261114.md#0023-receive-only-attempt--stopped-before-monitoring).


**Current0023 activation PASS:** installed and loaded identities match;
original services idle, AWDL roles off, router36 gateway3/3 (5–10ms). No new
radio trial ran.0023 is diagnostic only; the earlier17/50 receive-only UDP loss
remains unresolved. A PC-checked10s receive-only trace test is prepared and
requires separate approval. [Evidence](airdrop-segmented-rx-audit-20261114.md#0023-activation--pass-receive-trace-still-untested).


**Latest result,14 November:** receive-only monitoring lost17/50 UDP replies;
control10/10 and ping10/10 passed. The interface tap and UDP socket agree on33
replies, with zero tap drops. Full add-on stayed stopped and no AIS scan
transition was logged. Normal Wi-Fi recovery passed;0022 remains installed and
loaded.0023 is PC-built observation only, not a loss fix; installation/reboot
and its later radio trial require separate approval. Same15-entry ABI coverage
gap remains. [Evidence and next gate](airdrop-segmented-rx-audit-20261114.md#receive-only-control-on0022--fail-normal-wi-fi-recovered).

The notices below record earlier checkpoints; the latest result above supersedes
their pending-test status.

**Packet-tap diagnostic completed:**control10/10; monitored100 sends,
PC echoed100, interface tap and UDP socket received the same68 with zero capture
drops/errors.32 replies are missing before the tap. No new reorder drops were
counted; background scan and full add-on activity remain confounders. Original
services/Wi-Fi recovered,0022 retained. A10s receive-only control is prepared,
not run. [Evidence and next control](airdrop-segmented-rx-audit-20261114.md#packet-tap-diagnostic-loss-precedes-the-interface-tap).

**0022 monitored-data test FAIL; investigation continued.**PC echoed150
requests once; phone received116, with34 absent after drain and no duplicates.
Loss began before the requested scan. Original services and Wi-Fi recovery
passed;0022 retained. The sampled recovery gap missed two brief confirmed
recoveries, but packet loss independently fails the test. A PC-tested temporary
packet tap/control plus20s monitor diagnostic is prepared, not staged/run.
[Evidence and proposed diagnostic](airdrop-segmented-rx-audit-20261114.md#0022-monitoring-plus-requested-scan--fail-investigation-continued).

**0022 normal-data baseline PASS:**300/300 UDP and60/60 ping, zero loss or
duplicates under the unchanged corrected gates; original services and final
Wi-Fi recovery passed. Startup ARP was captured; its1.2s delay did not recur.
PC capture covers sequences0–204 only; full endpoint logs cover all300. No EINT
retry occurred, so that new outcome branch is still unverified on hardware.
One-minute monitoring+scan/data test is prepared, not run.0022 retained.
[Result and limits](airdrop-segmented-rx-audit-20261114.md#0022-one-minute-normal-data-baseline--pass-under-existing-gates).

**0022 activation verified:** loaded build ID/on-disk hash match, original
services idle, AWDL roles inactive and Wi-Fi3/3. No matched firmware or version
fault in the collected log. No traffic trial ran. A fresh strict one-minute
baseline with bounded PC ARP capture is prepared; capture needs local PC sudo
authentication and the phone trial needs separate approval.0022 is retained.
[Current verification and next step](airdrop-segmented-rx-audit-20261114.md#0022-activation-verified-next-baseline-prepared).

**0022 prepared after continued investigation:** confirm wake ownership
before classifying a retry as recovered INFO or failed ERROR.2640 actual-source
simulation checks preserve register traces, delays and return values; existing
receive checks pass. Zero new imports/recorded CRC mismatches, same15 missing
version entries.0021 remains installed/loaded. Startup bursts coincide with ARP
completion; the reason for delayed ARP remains unproven. No new phone action.
[Evidence, solution and limits](airdrop-segmented-rx-audit-20261114.md#continued-investigation-arp-startup-timing-and-candidate0022).

**Corrected-gate0021 repeat stopped on a wake retry error.**101 unique UDP
replies and20/20 pings, no duplicates observed before immediate abort; final
loss remains unknown without a drain. Existing wake-path error triggered the
agreed stop; cleanup and final Wi-Fi3/3 passed.0021 retained, no monitoring or
scan, no waiver/retry. [Result/source interpretation](airdrop-segmented-rx-audit-20261114.md#approved-corrected-gate-baseline-repeat--stopped-on-wake-retry-error).

**0021 baseline: clean packet counts, overall gate NOT PASS.**300/300 UDP
and60/60 ping, no duplicates/loss; startup delay about1.2s. A20ms timer warning
exceeded the approved allowance; an inherited filter hid it until manual stop.
Cleanup/Wi-Fi passed,0021 retained. Filter corrected on the PC;15 tests pass;
no retry ran. [Result and limits](airdrop-segmented-rx-audit-20261114.md#approved0021-ordinary-data-baseline--clean-counts-gate-not-pass).

**0021 activated and retained:** approved reboot followed by loaded build-ID,
installed hash, original-service/API idle, inactive-role/no-reader and Wi-Fi3/3
checks passed. No firmware assert/reset or symbol-version error was found in
the collected log. No monitoring/scan/traffic trial ran; live duplicate behavior
and startup-loss correction remain unverified. No automatic restore was armed.
Evidence:`scratchpad/out/awdl-0021-activation-20261114T144011Z`.

**0021 installed, activation pending:** owner-approved on-disk installation
passed hash/identity, original-service idle and Wi-Fi3/3 checks.0019 remains
loaded until a separately approved reboot. No radio trial, live reload,
automatic rollback or reboot ran. Prior on-disk file is preserved as a backup.
Evidence:`scratchpad/out/awdl-0021-install-20261114T143813Z`.

**Newer candidate0021 built on the PC:** guard partial-aggregate recovery
against ordinary packets, new beginnings and completed aggregates;311 recovery
checks and existing disposition/observer checks pass. Zero new imports or
recorded CRC mismatches; the existing15-entry coverage gap remains. No phone
installation or reboot. Forward-only fixes requested; the proposed0018 control
reboot is superseded. Startup response loss remains unresolved.
[Candidate and limits](airdrop-segmented-rx-audit-20261114.md#forward-candidate0021--partial-aggregate-recovery-guard).

**Offline follow-up:** the partial-A-MSDU recovery predicate can rewind for
ordinary/first frames;25 actual-source assertions reproduce it. This logic is
identical in0018/0019. Its link to the observed duplicate is still unproven,
and the separate startup response gap remains unexplained. No reboot or new
phone test was performed. [Investigation](airdrop-segmented-rx-audit-20261114.md#offline-investigation-of-the-failed-baseline).

**Latest observed comparison, 14 November:** FAIL during normal Wi-Fi with
monitoring off:294 UDP sends,278 unique replies, one duplicate and16 missing
after the bounded drain. A partial-A-MSDU warning also occurred. Monitoring and
the scan were not started. Original services/idle state and Wi-Fi recovery
passed;0019 remains in memory,0018 on disk. No stability PASS.
[Results and limits](airdrop-segmented-rx-audit-20261114.md#approved-comparison-result--14-november-14161418-utc).

**Segment forensics:** the saved skipped frame is foreign protected traffic to
the AP, not proof of phone UDP loss.0019 remains the tested candidate; the0020
assembler research is held. A measurement-only interruption fix passes14 PC
checks; its approved comparison failed in the normal-Wi-Fi control. [Evidence](airdrop-segmented-rx-audit-20261114.md).

**Latest0019 comparison:** control passed;140 monitored UDP replies had no
observed duplicates, with bounded scan recovery. Segmented RX skip warnings
stopped the run early, so stability remains unproven. Original services restored;
0019 loaded only in memory,0018 on disk. [Recorded result and next blocker](airdrop-0019-data-test-20261114.md).

**14 November:0019 guarded boot passed.** Three drop-disposition corrections are
loaded;0018 restored on disk, original services idle and Wi-Fi3/3. The prior
ordinary-data failure is not yet resolved by hardware evidence. A fresh traffic
comparison is prepared and requires separate approval.
[Boot result and limits](airdrop-rx-disposition-0019-20261114.md).

**Latest stability blocker: ordinary UDP duplication under connected monitoring.**
The readiness-checked comparison passed its normal-Wi-Fi control, then failed:
one UDP reply reached the phone16 times although the PC echoed it once. Stock
partial-A-MSDU/reorder warnings accompanied the event; the planned scan had not
started. Original services and Wi-Fi restored; connected mode remains experimental.
[Evidence and limits](airdrop-data-comparison-20261113.md).

**Current non-Mac validation:** crash and lease recovery worked, but connected
scan continuity failed. The sustained traffic target is blocked by a changing
station context and pending RF disable; do not call connected mode stable.
[Batch evidence, warning classification and remaining gates](airdrop-nonmac-validation-20261113.md).

**Current retained driver:** owner-approved0018 disk update completed; target
SHA1c8a5e83… matches the already loaded/guarded-boot-verified candidate. Working0015
backup preserved. No reboot/reload/services/config change; Wi-Fi3/3. Newest
AirDrop programs remain installed with auto mode. The earlier persistence
limitation is resolved; stability/transfer remain experimental.
[Driver state and rollback](airdrop-driver-retained-20261113.md).

**Owner-approved hands-on program update installed:** new RF-preserving add-on
and auto-mode owlyd installed, original backup retained. Services idle, Probe
available while associated36, Wi-Fi3/3. Driver0018 is now retained on disk as
well as loaded; the earlier temporary-driver restriction is superseded.
[Current program state and limits](airdrop-hands-on-update-20261113.md).

**F1 owner visual report:** observation missed; Mac visibility and continuity
are unverified, not reported absent. Fresh protocol discovery remains confirmed
by logs. The prior timer/peer-continuity failures remain; no repeat ran.

**F1 full add-on discovery verified; stability gate FAILED:** one approved
~26.5s associated36 session yielded three fresh Mac TLS/Discover HTTP200 exchanges
and outbound discovery. Stopped on20ms timer lateness beyond approved16ms;
peer removed/re-added twice. Clean Stop/restoration and Wi-Fi3/3, no transfer,
no permanent upgrade/repeat. [Evidence](airdrop-addon-station-rf-test-plan.md).

**Owner priority: full add-on connected discovery.** F1 candidate adds a
default-off add-on setting to own op6 Probe/Start/renew/Stop (15s lease,5s poll),
with existing owlyd and kernel0018.14 add-on and3 controller checks pass; static
AArch64 pair built, exact patch replay verified. No phone staging/test. F1 needs
separate approval for staging/one60s run and recording the exact classified RX
warning instead of aborting; other diagnostics/connectivity failures still stop.
[Concrete F1 candidate and runbook](airdrop-addon-station-rf-test-plan.md).

**Latest D2 no-Mac check:** one router echo1/1 at4.184ms with active/geometry
queries before/after. Five validated AWDL actions received while connected.
Receive-warning gate still FAIL (268 non-data events); complete metadata and
clean recovery/services/configuration, Wi-Fi3/3 twice. No permanent connected
upgrade or stability claim. [Evidence](airdrop-d2-active-health-20261113.md).

**D1 repeat Mac capture reviewed:** six recovery replies each transmitted once,
zero retries, observed BAs64–65us. A Null/ACK exchange during the inferred active
window offers a plausible ACK candidate for the single own-RA warning, but does
not prove its identity. Warning gate remains FAIL; no general stability claim.
Next proposed gate is active-session router data health, not another recovery-only
repeat or a queue/ACK change. No new experiment authorized.
[Capture proof and limits](airdrop-d1-repeat-capture-analysis-20261113.md).

**D1 approved repeat completed:**426 raw non-data control/management warning
events,32 samples/394 capped/0 write failures/unclassified. One aggregate
own-RA match prevents assuming all frames are unrelated to the station. Warning
gate FAIL; roles/readers inactive, services/configuration restored, gateway3/3
before/after services. Mac capture pending; no new repeat authorized.
[Repeat evidence and limits](airdrop-d1-rx-classification-20261113.md).

**Latest D1 diagnostic:**0018 observed94 raw non-data control/management warning
frames,0 snapshot station-address relations,32 complete samples/62 capped/0
transport failures. Four validated AWDL actions were received while connected
on36. No data FCs in this warning branch; no general loss/stability claim.
Warning gate remains FAIL; cleanup/services and Wi-Fi3/3 twice PASS. Mac capture
pending; no new experiment authorized.
[Full classification](airdrop-d1-rx-classification-20261113.md).

**D0 approved boot PASS:**0018 loaded, working0015 restored on disk, guard
disarmed, original services/configuration, router36 Wi-Fi3/3 (5–10ms). Op6 remains
inactive; current36/80MHz geometry valid. No diagnostic radio run authorized or
performed yet. [Current results](airdrop-rx-diagnostic-test-plan.md).

**Current PC-only0018 diagnostic candidate:** built after0017; at most32 metadata
samples and begin/end counters observe the receive-warning branch only while
op6 owns the role. Packet disposition/reorder and the warning remain intact.
Host tests, exact replay, expected vermagic, both390-entry CRC tables0 mismatches,
imports404/404 stock with zero new imports all pass. No phone access/staging.
Next gate is an approved guarded boot only, then a separately approved diagnostic
radio test; connected stability remains unproven.
[Diagnostic contract and guarded-boot runbook](airdrop-rx-diagnostic-test-plan.md).

**Receive-path source review completed (PC only):** the warning branch and v2
NDATA classification match the build-kit source byte-for-byte. Existing ICS
counters show415 data-callback frames,412 raw, with zero AWDL matches/exports;
this supports monitor traffic reaching the non-data queue but does not identify
the407 dropped frames. No routing change or warning waiver is justified yet.
Next candidate should add bounded op6-only metadata at the warning branch while
leaving delivery/reorder behavior intact.
[Source evidence and proposed diagnostic gate](airdrop-rx-warning-source-audit-20261113.md).

**0017 active R1 capture reviewed:** six post-Stop/post-services replies each
transmitted once with zero retries, observed phone BAs64–65us (baseline-like).
The prior legacy control was20 retries/14.406ms. This supports RF preservation
but does not establish stability:407 RX warnings still fail the diagnostic gate,
and their frames remain unclassified. Next PC work is receive-path tracing;
no further phone test authorized. [Evidence and limits](airdrop-rf-r2-capture-analysis-20261113.md).

**Latest corrected R1:** one approved0017 op6 monitor-only retry became active
with saved/current36/80MHz geometry matching. RX warnings failed the diagnostic
gate. Op6 Stop acknowledged, roles/readers inactive, services/configuration
restored, immediate/post-services Wi-Fi3/3. No fresh firmware assert/reset found.
Mac capture comparison pending; no stability claim or further test authorized.
[Observed evidence](airdrop-preserve-rf-test-plan.md).

**R1 capture reviewed:** six recovery replies had zero captured retries and
first observed phone BAs64–65us; the earlier14ms transient did not recur in this
aborted-start control. This is recovery evidence, not proof the new monitor works.
[Capture findings and limits](airdrop-rf-r1-capture-analysis-20261113.md).

**Latest R1:** owner-approved monitor-only attempt failed the start gate during
an ONLINE_SCAN; no active op6 session/enable snapshot was observed. Failed command
reply was lost by the old controller; scan admission refusal is supported, not
an independently recovered Start error. Cleanup restored services/configuration,
roles/readers inactive, Wi-Fi3/3 immediately and after services. No completed RF
comparison or stability claim. Two controller reporting/status bugs are PC-fixed
and eleven tests pass; no repeat ran. [Evidence and corrected procedure](airdrop-preserve-rf-test-plan.md).

**Current 0017 B0 result:** owner-approved staging/guarded boot verified0017
loaded, working FIFO0015 restored on disk, guard disarmed, original services and
configuration restored, router36 Wi-Fi3/3. Op6 remains inactive with no pending
disable. Its first snapshot was invalid; a later read-only query validated the
negotiated80MHz tuple (primary36/SCO1/centre42). No op6 monitor experiment ran.
The next gate is a separately approved matched monitor-only capture; connected
stability remains unproven. [Results and limits](airdrop-preserve-rf-test-plan.md).

**Latest V1r4:** one nominal20ms visit produced fresh driver arrival/return44
indications13.37ms apart, but the overall gate FAILED on RX warnings and initial
gateway2/3. Later Wi-Fi recovered3/3 without a toggle. Both roles inactive,
original services restored. Independent on-air switching/visited-channel RX
remain unproven. The [monitor-only control](airdrop-single-visit-controller.md)
is PC-tested and awaits separate approval; repeated visits/discovery remain blocked.

Current V0 update: owner-approved0016 guarded boot and post-boot health passed;
0016 temporarily loaded, working FIFO7ddcaaff… restored on disk, guard disarmed,
original services/configuration active, router36 Wi-Fi3/3. Both approved V1 attempts stopped before session enable; no channel visit ran.
The corrected retry restored services/Wi-Fi3/3, but an existing stock HAL wake
diagnostic stopped the strict gate. No further test is authorized.
[Observed gate and next approval](airdrop-single-visit-controller.md).

Updated 2026-11-13 after the final owner-authorized test. Off-grid radio and
protocol discovery work. Auto selects standalone when disconnected and Fixed
when connected, but reliable connected operation on the required router channel 36
is **not established**. Keep the working permanent standalone installation.
No permanent auto upgrade or further radio experiment is authorized.

[Research and E0 appendix](airdrop-no-network-mode.md) holds the source investigation.
[Runbook and results](airdrop-no-network-test-plan.md) retains every attempt,
warning-policy revision, raw evidence folder and recovery outcome.

## One ranked plan

1. Hold the primary idle station BSS using stock remain-on-channel; prefer
   **44,149,6**. This is the only implemented 0015 role, default OFF.
2. Keep own hidden AP BSS as a future fallback if a decisive firmware gate fails.
   It is not implemented. IBSS is not advertised; NAN is not an AWDL carrier.
3. While associated, Fixed uses the router's channel without retuning it.
   On mandatory channel 36 this is experimental: discovery can work, but peer
   continuity is intermittent. Existing0014 visits are a possible next-phase
   investigation, not a tested solution or an authorized next experiment.

Do not add an AP role, aggregation, hardware-ACK changes, a slot scheduler or
throughput tuning in this round. Do not hide peer gaps by extending timeouts.

## Rechecked source evidence

References below are to the preserved0001–0014 tree at
`/home/minhdang/Work/airdrop-work/buildenv/kernel-next/gen4m` unless qualified.

- `mgmt/ais_fsm.c:8285–8291` accepts idle remain-on-channel; other states queue.
  Initial0015 admission deliberately requires idle AIS. That is our guard.
- `mgmt/cnm.c:600–612` activates an inactive BSS;
  `nic/nic.c:2306–2311` supplies its own MAC to firmware.
- `mgmt/ais_fsm.c:8543–8571` reuses a held channel for management TX.
  This supports the experiment; on-air behavior needed independent evidence.
- Association requirements are our code: `gl_vendor.c:1290–1325`
  (`awdl_monitor_fill`), `1249–1265` (link check), `1423–1451` (watchdog).
  The monitor command carries band/channel, not an associated peer;
  `nic/nic_rx.c:2155–2235` exports AWDL without an association check.
- `os/linux/gl_init.c:5557,5726–5732` advertises station/AP/P2P, not ADHOC.
  An ADHOC branch in `gl_cfg80211.c:7383` does not establish IBSS support.
  NAN discovery/scheduling (`nanDiscovery.c:1916–1942`,
  `nanScheduler.c:997–1035`) does not provide AWDL.

Qualification to the research: `dbdc=0` does not rule out firmware time sharing.
E0 advertises **#channels<=4**. Concurrent channels remain **unproven**, not ruled
out. Likewise, a Mac ACKing phone TX would not prove phone ACKs incoming unicast.

| Decisive firmware gate | Verified result | No-go / remaining evidence |
|---|---|---|
| (a) Monitor delivers without connected BSS | PASS: fresh complete1124-byte Mac HOST AWDL frames inside a granted disconnected hold | Truncated firmware snapshots alone do not pass; absent complete RX would require admission review then AP fallback |
| (b) Injected frame uses activated unconnected BSS/channel | PASS: exact public action in Mac packet10272,5220MHz/channel 44, source50:56:a8:07:00:4e | Failed on-air capture would require grant/TXD review then AP fallback; queue success alone is insufficient |
| (c) Firmware ACKs incoming unicast to BSS MAC | UNTESTED independently | Discovery/TCP or owner-reported transfer does not isolate ACK; no dependable-transfer claim or ACK changes this round |

## Implemented controls and PC checks

One kernel patch 0015 adds only vendor94 op5 start/renew/query/stop. Whitelist
6/44/149, dwell100–5000ms, lease2–60s, initial idle/disconnected/no-conflict
admission. The100ms watchdog stops on expiry, reader/ownership loss or invalid
state; failed cleanup retains ownership and retries. An established hold may
yield to scans for less than4000ms, with one private ROC queued at the stock FIFO
tail. Its500ms grant deadline begins when AIS enters the grant-request state.
A queued connection retains priority. Injection requires the owned ready grant;
already-queued firmware frames cannot be recalled. Legacy90/91/93 and94 ops1–4
keep their formats/defaults. No live module reload is allowed.

Installed FIFO module SHA256:
`7ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c`;
build ID `c5cd31a688004719420b44f8d9b416d9eff8c208`.
Vermagic `6.12.38-4k SMP preempt mod_unload modversions aarch64`;
both 390-entry version tables: **0 mismatches**; 404 imports vs stock 404:
**0 new imports**. Kit build, exact replay and ASan/UBSan request/FIFO/watchdog
models passed. Host models do not validate firmware timing. Original scan-gap
failure and the old-source FIFO regression remain recorded in the runbook.

Owly0019 provides standalone and real stop/query recovery.0020 adds opt-in auto
and acquired-link monitor ownership; default Fixed remains unchanged.0021 sends
ICS OFF before close, including setup/registration failures; stock
`gl_ics.c:281–290` release only decrements open count. OFF was logged on the phone.
Abrupt process death skips userspace destructors; stale ICS recovery is unproven.
0022 shares a five-second initial EBUSY retry deadline across channel order with
100ms waits; other errors retain fallback. This follows a captured failure where
all starts occurred in the same scan, shortly before IDLE. Kernel guards and the
separate3s grant-readiness wait stay unchanged. The budget bounds added waiting,
not kernel I/O.56 radio unit tests, integrations/daemon and11 add-on tests pass;
static AArch64 pair and exact0022 replay are bundled in
`scratchpad/out/awdl-auto-start-retry-20261113`. Busy retry has host coverage;
no initial busy reply occurred in the successful new-pair A3 run.

## Device results and limits

| Observation | Result and evidence under scratchpad/out/ |
|---|---|
| E0 | iw6.17 has offchannel; station/AP/P2P, no advertised IBSS/monitor/NAN; #channels<=4; router 36. FI power caps and phy country99 are not measured TX power. Full disconnected/Wi-Fi-off inventory remains incomplete. `awdl-mvp-e0-current` |
| Original FIFO standalone | Two60s radio/scan-recovery runs, clean Stop and gateway3/3. Owner later reported a working transfer, without independently collected integrity evidence. `awdl-fifo-s1-20261112T210038Z`, `awdl-fifo-s1-20261112T210345Z` |
| New-pair A3 | Full60s/24 up samples on44,8 grants/max gap3032ms, managed monitor, fresh Mac Discover, Stop reason1/awdl0 removed, owner reconnect3/3. Visual observation missed. `awdl-auto-a3-20261113T073628Z` |
| A4 connected36 | Both full60s runs had21 up samples, sharing15/15 and recovery3/3. First visibly disappeared; last stayed visible. Both logged four peer expirations; last had two10s outbound Discover timeouts. `awdl-auto-a4-20261113T080827Z`, `awdl-auto-a4-20261113T081225Z` |

Owly removes peers after5s without refresh (`owly-awdl/src/node.rs:181,690–702`);
recorded removals support intermittent peer continuity. Fixed on 36 channel overlap
is a hypothesis consistent with research, not isolated causality. The router must
stay36; no router retuning is authorized. Successful final Finder visibility does
not erase the earlier failure or prove uninterrupted communication.

Segmented raw-capture data can be discarded outside normal monitor/scatter
handling (`kal_pdma.c:3113–3127,3174–3177`). One stopped A4 event was a protected
router-bound uplink from another station; other large-frame effects are unknown.
Exact reviewed diagnostics were retained under owner-approved test policies,
not declared harmless. No captured firmware assert; connected file transfer,
throughput, long-duration reliability and simultaneous-channel service are unproven.

## Current state and go/no-go

The original working standalone programs/config are restored and services active;
router 36 recovery passed3/3 after the final test. The latest auto pair is only
staged under `/opt/awdl-auto-start-retry`, not installed in `/usr/bin`.
Permanent owlyd SHA starts `f0c28be5…`, add-on `85dcfac7…`; kernel hash above.
Original module/program/config backups remain at
`/opt/awdl-mvp/permanent-backup-20261112T211811Z`; rollback details are in
[permanent install record](airdrop-permanent-install.md).

GO: demonstrated bounded standalone radio/discovery, auto role selection and
normal-Wi-Fi recovery. NO-GO: claiming dependable connected service on36 or
promoting auto as a proven permanent replacement. An explicitly accepted
experimental deployment would be a separate owner decision. Any next investigation of 0014 visits needs a concrete plan and separate experiment
approval. The last-test authorization is exhausted. No further radio changes,
module installation, reboot or router changes have been made. No commits;
root src/, ui/ and share-plugin/ were not edited.

## Next-phase0014 review (PC only,2026-11-13)

[Visit review and gated plan](airdrop-connected-offchannel-test-plan.md): the
actual cancel helper reports success/idle after five failed cancellations; a
UBSan host audit reproduced this while simulated AIS remained away. This blocks
a phone visit until recovery is corrected and tested. Cookie demultiplexing
with0015 exists, but physical return/RX/TX remain unknown; current ICS decoders
skip0xa004/0xa005. No kernel fix, collector, build, device access or experiment
was performed in this review. Fixing op4 recovery is outside the original
immutable-op MVP scope and must be handled explicitly as next-phase work.

## PC remediation candidate0016

The [visit plan](airdrop-connected-offchannel-test-plan.md) now records a built
PC-only fix: failed cancellation stays owned, Stop propagates failure, abort
allocation precedes flag clearing, and expiry/TX restoration respect ownership.
Old audit fails/new passes; actual-source recovery/admission and0015 regressions
pass. Module SHA `b107d306…412c55`, build ID `8788487bc6fc0064ebdcc61af6cbf511d7cec598`;
expected vermagic, both390-entry tables0 mismatches,404 stock imports/zero new.
A bounded ICS collector and strict offline0xa004/0xa005 decoder are built/tested.
0xa005 is shared by standalone/visits: no cookie/role field, so event attribution
requires isolated op4 context and inactive op5. No live scheduler/app integration,
phone access, staging, loading or reboot occurred. Hardware return/RX/TX remain
unverified; a one-shot controller and explicit guarded-boot/experiment approval
still gate the first visit. Existing installed standalone setup is unchanged.
