# Off-grid AWDL MVP: observed test runbook

**Latest:0027 receive-only repeat FAIL —10/50 replies missing.** Normal control10/10; complete kernel trace/tap/socket agree on40 received, no scan transition logged. Cleanup/services/Wi-Fi3/3 passed; all installed files/settings unchanged. Capture pending. [Results](airdrop-scan-recovery-20261116.md#17-november--full-receive-only-repeat-reproduces-loss).

**Latest capture analyzed:** the brief0027 receive-only attempt shows no demonstrated loss before its timer-gated abort; four replies traced during monitoring, six received overall. Full10s verdict remains open. A same-policy r2 repeat is PC-ready, not approved/staged. [Evidence](airdrop-scan-recovery-20261116.md#receive-only-attempt-capture-analyzed--no-full-run-verdict).

**17 November receive-only comparison stopped early:** normal10/10 calibration, then20ms root-timer warning exceeded unchanged16ms limit after monitor enable. Partial results do not establish stability. Cleanup/services/Wi-Fi3/3 passed; capture pending. [Results and limits](airdrop-scan-recovery-20261116.md#17-november--0027-receive-only-comparison-stopped-on20ms-warning).

**17 November fresh passive baseline usable:** full07:17:56–07:18:26 capture, quiet Wi-Fi association stable, no scans, 18/18 captured phone unicast frames followed by ACKs (17 are keepalives). No controlled data-loss PASS claimed. Receive-only comparison for0027 is PC-prepared, not staged. [Analysis](airdrop-scan-recovery-20261116.md#fresh-17-november-capture--usable-quiet-baseline).

**17 November passive baseline: correlation INCONCLUSIVE.** Phone logs were collected without changing state. The supplied Mac capture has an84s gap covering the full30s phone window; check for a newer restart capture before repeating. [Analysis](airdrop-scan-recovery-20261116.md#supplied-17-november-capture--matching-window-missing).

**Latest owner observation: connected discovery still FAIL.** New add-on recovered from several short scan gaps, but nearly continuous subsequent scans exceeded the ten-second deadline. Scan initiator remains unproven; only read-only diagnostics ran. [Post-update evidence](airdrop-scan-recovery-20261116.md#post-update-owner-observation--still-fail).

**16 November, 18:23 EET — recovery-poll add-on installed and verified.** Running hash matches; driver 0027/UI/settings unchanged, services idle and normal Wi-Fi 3/3. No reboot. Discovery stability after this update is unverified. [Installation evidence](airdrop-scan-recovery-20261116.md).

**16 November, post-0027 discovery failure:** a 7.8s scan cleared before the add-on recovery deadline, but five-second polling missed the usable window and stopped the session. A PC-built add-on patch polls every 500ms during recovery without extending the ten-second limit. 22 tests pass; not installed. [Trace, fix and deployment gate](airdrop-scan-recovery-20261116.md).

**0027 activation PASS, 16 November 18:15 EET:** loaded/disk identity match, all AWDL roles off, original programs/config unchanged, normal router Wi-Fi 3/3. Disconnect-cleanup behavior remains untested and requires separate approval. [Activation evidence and next gate](airdrop-idle-monitor-cleanup-0027.md).

**0027 PC candidate ready:** the disconnected cleanup regression fails on 0026 and passes on 0027. Module built, zero new imports/recorded CRC mismatches; inherited 15 unversioned imports remain. Not installed; boot and disconnect-cleanup test need separate approval. [Fix and gates](airdrop-idle-monitor-cleanup-0027.md).

**16 November — capture investigation requested again.** Read-only inspection found an expired op6 role still active with disable pending while disconnected; standalone attempts are busy. Resolve cleanup before new capture trials. [Tonight’s order, gates and results](airdrop-sniffer-session-20261116.md). No new radio experiment has run.

**15 November, 14:10 EET — UI and add-on update installed with owner approval.** The running scan-recovery add-on and all 15 UI/program files match the bundle. Driver 0026, owlyd and radio settings are unchanged; Wi-Fi remains connected. Finder flicker after this update is unverified. [UI review, observed failure and installation result](airdrop-ui-review-20261115.md).

**PC integration review, 15 November:** 91 host tests passed, including fake-backend crash/restart and lease-expiry checks. The legacy installer now preserves radio configuration. No phone changes or tests ran. [Review and remaining non-sniffer checks](airdrop-app-integration-review-20261115.md).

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

**0019 candidate prepared on14 November:** three paths counted packets as dropped
while leaving them marked HOST. The actual-source fix passes28 PC checks; guarded boot
passed with0019 loaded and0018 restored on disk. No radio test has run. Its role in the observed UDP duplication still needs hardware
proof. Existing15-symbol version-coverage gap is documented explicitly.
[Fix and guarded-boot proposal](airdrop-rx-disposition-0019-20261114.md).

**Latest stability blocker: ordinary UDP duplication under connected monitoring.**
The readiness-checked comparison passed its normal-Wi-Fi control, then failed:
one UDP reply reached the phone16 times although the PC echoed it once. Stock
partial-A-MSDU/reorder warnings accompanied the event; the planned scan had not
started. Original services and Wi-Fi restored; connected mode remains experimental.
[Evidence and limits](airdrop-data-comparison-20261113.md).

**Scan recovery trial completed:** one5s monitor recovery observed; run stopped
early on a scan fallback warning, with one duplicate router reply. Original
services restored; no stability PASS. [Change and proposed observed test](airdrop-scan-recovery-20261113.md).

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

**Latest D1 diagnostic:**0018 observed94 raw non-data control/management warning
frames,0 snapshot station-address relations,32 complete samples/62 capped/0
transport failures. Four validated AWDL actions were received while connected
on36. No data FCs in this warning branch; no general loss/stability claim.
Warning gate remains FAIL; cleanup/services and Wi-Fi3/3 twice PASS. Mac capture
pending; no new experiment authorized.
[Full classification](airdrop-d1-rx-classification-20261113.md).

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

**Latest control:** monitor-only (visit permission0, no op4) reproduced the RX
warnings with zero channel events/counter change and Wi-Fi3/3 before/after.
Original services/configuration restored. The earlier V1r4 first-recovery2/3
remains a failure; cause is unresolved. Next priority is return/monitor teardown
and first-packet loss. [Evidence and comparison](airdrop-single-visit-controller.md).
No further radio experiment is authorized.

**Latest V1r4:** one nominal20ms visit produced fresh driver arrival/return44
indications13.37ms apart, but the overall gate FAILED on RX warnings and initial
gateway2/3. Later Wi-Fi recovered3/3 without a toggle. Both roles inactive,
original services restored. Independent on-air switching/visited-channel RX
remain unproven. The [monitor-only control](airdrop-single-visit-controller.md)
is PC-tested and awaits separate approval; repeated visits/discovery remain blocked.

Latest: approved HAL-only V1r3 stopped before SESSION on an8ms stock timer
warning; no channel visit ran. Services and router36 Wi-Fi3/3 recovered.
[Consolidated baseline audit and opt-in V1r4](airdrop-single-visit-controller.md)
are PC-tested; fresh policy/experiment approval is pending. Transfers are deferred.

**Current connected-channel gate:** approved0016 staging/guarded boot and
post-boot health passed. Candidate0016 is loaded; working FIFO7ddcaaff… is restored
on disk, guard disabled, original services/configuration active, router36 Wi-Fi3/3.
See [observed V0 results and exact V1 commands](airdrop-single-visit-controller.md).
Both approved V1 attempts stopped before session enable; no visit ran. The
corrected retry restored original services automatically and Wi-Fi passed3/3.
An existing stock HAL wake diagnostic blocks further testing; no retry is authorized. Historical installed-driver
statements below describe earlier results, not the current temporarily loaded0016.

**Later owner-approved permanent install:** FIFO driver now loaded and retained
on disk, tested programs installed, services enabled/active, standalone selected.
Normal router Wi-Fi passed 3/3; original backups retained. See
[install/rollback record](airdrop-permanent-install.md). Temporary experiments
below document earlier results; reconcile the permanent installation/backups
before reusing any staging/restore block. They are not instructions to undo the
owner's chosen installation automatically.

**Earlier FIFO observations (before permanent installation):** host checks,
approved staging and guarded boot passed.
Candidate loaded identity and normal Wi-Fi 3/3 verified; original driver now
restored and loaded after final reboot, original services/configuration active. Two S1 60 s radio sessions
pass, with 10/9 grants and 3/3 normal Wi-Fi recovery after each. Repeat visual
observation confirmed JollaPhone2026 stayed visible, with fresh TLS/Discover in
logs; the requested Jolla MVP label was not verified. First candidate
passed E2 TX/RX. The previous scan-gap revision passed E3 and Mac discovery, but
ended E4 at T16 after consecutive scans. Current code queues one reacquisition
behind the active scan in the stock FIFO, retaining the 4000 ms bound and TX guard.
No further radio experiment is authorized by those results. Approved final
original-driver boot verification after FIFO testing passed, with Wi-Fi 3/3.
The owner later reported a file transfer seemed to work; details/integrity were
not collected. No hardware ACK test was performed, and this plan adds no new
transfer or ACK experiment.

Candidate folder on the PC:
`/home/minhdang/Work/jolla-media-share/scratchpad/out/awdl-0015-fifo-regrant-20261112/`.
Module: `wlan_awdl_standalone_0015.stripped.ko`, SHA256
`7ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c`.
Previous scan-gap bundle remains intact in `scratchpad/out/awdl-0015-scan-gap-20261112`.
The first tested bundle remains intact at
`/home/minhdang/Work/airdrop-work/out/kernel-next-standalone-mvp/`
(module SHA256 `8bb88edc…`). Revised staging refreshes files under
`/opt/awdl-mvp` after approval; it must retain the existing original-module and
configuration backups. The original module remains the recovery target.
The bundle includes candidate owlyd/add-on, existing diagnostic tools, hashes,
build/import/version/test logs and rollback files. Do not mix the preliminary
AP-role candidate with this MVP; the final ABI has **only new vendor 94 op 5**.

## Safety and the recovery ladder

Owner present, phone unlocked, charged, USB cable and known physical USB recovery
available. Never use a live module unload/reload. Do not run a later step after a
new firmware assert/reset, driver warning/panic, missing wlan0 or failed recovery.
Never change regulatory country, TX power or DFS flags to make a test pass.
No transfers or throughput/ACK tuning in this round.

Every radio step requires a normal Wi-Fi baseline before and after. Reconnect in
Settings after testing; allow 30 s. If necessary, toggle Wi-Fi off/on **once** and
allow another 30 s. No return after that toggle is FAIL and a stop condition; do
not run another radio experiment. Capture logs before any recovery reboot.

Recovery R1, in a USB root shell, once the candidate module is loaded:

```sh
/opt/awdl-mvp/vq wlan0 ce7 5e 05000000000000
/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000
```

The first stops standalone; the second queries it. Attr 3 payload starts `01 00`
when inactive. If USB disappears, wait at least 7 s: the client's lease is 6 s and
the kernel checks every 100 ms. Reconnect USB; do not assume firmware obeyed the
watchdog solely because that time elapsed.

R2: reconnect in Settings; if necessary the single Wi-Fi toggle above. R3: stop
candidate userspace and restore its settings using E3 cleanup; restore the
known-good on-disk module and reboot **with the owner watching**:

```sh
/usr/local/sbin/airdrop-boot-test-rollback.sh restore-force
sha256sum /lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
sync
reboot
```

This last command is an observed recovery action, never part of unattended work.
The rollback timer cannot repair a hang before its unit starts. If the phone
cannot boot far enough for USB SSH, use the owner's existing physical USB recovery
procedure to restore the saved module. Do not experiment further.

## PC preparation and reusable USB connection

**Verified on PC:** module build, compatibility checks, helper tests, Rust tests
and read-only collector self-check. **Needs phone:** all commands through `phone`.
The USB `enx...` name changes on reboot. Do not rely on a default route: two USB
adapters can claim 192.168.2.0/24. These commands bind SSH to the responding adapter.
Run this host block in Bash, and rerun `refresh_usb` after every reboot:

```bash
PROJECT=/home/minhdang/Work/jolla-media-share
CAND="$PROJECT/scratchpad/out/awdl-0015-fifo-regrant-20261112"
OBS="$PROJECT/scratchpad/out/awdl-observed-$(date -u +%Y%m%dT%H%M%SZ)"
mkdir -p "$OBS"
refresh_usb() {
    local log="$OBS/e0-$(date -u +%Y%m%dT%H%M%SZ)"
    python3 "$PROJECT/addons/airdrop/tools/collect-awdl-readonly.py" --output "$log" --label current || return
    USB=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["interface"])' "$log/manifest.json")
    PROXY="python3 $PROJECT/addons/airdrop/tools/collect-awdl-readonly.py --proxy-transport $USB %h %p"
    printf 'USB=%s; log=%s\n' "$USB" "$log"
}
phone() {
    ssh -o BatchMode=yes -o StrictHostKeyChecking=yes -o ConnectTimeout=7 \
        -o "ProxyCommand=$PROXY" root@192.168.2.16 "$@"
}
refresh_usb
(cd "$CAND" && sha256sum -c SHA256SUMS)
```

Known-host verification stays on. An SSH/authentication failure is a setup stop,
not permission to reset networking or change the phone. `refresh_usb` runs only
the read-only collection; it never changes Wi-Fi state.

Baseline command, save under a different filename around **every** step:

```bash
phone 'date -u; uname -r; iw dev wlan0 link; ip -4 route show dev wlan0; sha256sum /lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko' \
    | tee "$OBS/baseline-before.txt"
phone 'sh -s' <<'PHONE' | tee "$OBS/gateway-before.txt"
gateway=$(ip -4 route show default dev wlan0 | awk 'NR==1 {print $3}')
if test -n "$gateway"; then
    ping -I wlan0 -c 3 -W 2 "$gateway"
else
    printf 'No Wi-Fi default route; restore the baseline first.\n'
fi
PHONE
```

Expected on the phone: saved Wi-Fi network connected, ordinary browsing works.
Mac: no action yet. If no Wi-Fi default route exists, record that and reconnect
before using this as a normal-Wi-Fi baseline. After a step rerun both commands
with `after` filenames; success means association, gateway replies and ordinary
browsing return. Keep the phone's screen visible.

## Next: automatic connected/disconnected mode (userspace only)

**Current installed state:** tested FIFO kernel `7ddcaaff…` and standalone-only
programs/config are permanent. Router Wi-Fi works, but AirDrop intentionally
reports busy while associated. The owner later reported a file transfer seemed
to work; no direction, size, completion/hash or transfer logs were collected, so
that is an owner observation rather than an instrumented transfer PASS.

**New PC work:** opt-in `presence = "auto"`. At session start, associated means
existing Fixed mode on the router's channel; disconnected means the tested
standalone mode, channel order 44/149/6. Explicit Fixed/Shared/Standalone and the
Fixed default stay unchanged. The chosen role is pinned to the session; a link
loss/channel change ends it, and the next Start selects again. This is not live
migration, router disconnection, a new AP or simultaneous off-channel service.
The add-on uses the acquired link's optional `managed_monitor` flag so it never
sends the connected-monitor command for an auto-selected standalone session.

The radio/daemon unit and integration tests pass (including 50 radio unit tests);
all 11 add-on tests pass. Both paired phone binaries are verified static AArch64;
patch replay matches all changed owly files exactly. Bundle: `scratchpad/out/awdl-auto-presence-20261112`.
**A1 and the first A2 attempt have now run with owner approval.** Auto selected
Fixed on channel 36 and started correctly; fresh Mac TLS/Discover HTTP200 was
recorded without leaving the router. The first in-session gateway batch received
2/3 replies, so the strict A2 gate aborted after one sample, not 60 s. Cleanup
restored the permanent standalone setup; recovery gateway was 3/3 and no kernel
assert/panic/symbol error was captured. Evidence:
`scratchpad/out/awdl-auto-a1a2-20261112T215246Z`. Auto is not installed permanently. The approved A2b retry also stopped early
on stock driver warnings before a sharing ping sample; baseline duplicate replies
were already present before candidate activation. Recovery was3/3; see A2b below.
Every mutating stage below requires owner approval. Do not run the historical
E1 kernel installation/rollback steps for this update: kernel stays `7ddcaaff…`,
and no reboot, live reload, radio toggle or router change is needed.

### A0 — read-only current state and normal-Wi-Fi baseline

**Needs phone; Mac not needed.** Use the USB `phone`/`refresh_usb` functions in
PC preparation above. These read-only commands do not connect/disconnect Wi-Fi:

```bash
AUTOCAND="$PROJECT/scratchpad/out/awdl-auto-presence-20261112"
(cd "$AUTOCAND" && sha256sum -c SHA256SUMS)
phone 'date -u; iw dev wlan0 link; iw reg get; ip -4 route show dev wlan0; sha256sum /lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko; cat /etc/owly/radio.toml' | tee "$OBS/A0-current.txt"
phone 'busctl --system call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Probe' | tee "$OBS/A0-addon-probe.txt"
phone 'busctl --system get-property io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 State' | tee "$OBS/A0-state.txt"
phone '/opt/awdl-mvp/vq wlan0 ce7 5e 03; /opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000' | tee "$OBS/A0-driver.txt"
phone 'od -An -v -tx1 /sys/module/wlan_drv_gen4m_6858/notes/.note.gnu.build-id | tr -d " \n"' | tee "$OBS/A0-loaded-note.hex"
```

Before mutation, owner finishes any transfer, stops AirDrop and closes Media
Share. Require radio State idle, connected normal Wi-Fi and the normal gateway
baseline above (3/3). Current standalone configuration should report radio-busy
while associated; that is the selection restriction being fixed. Record actual
SSID, BSSID and frequency; last observed router was CatchMelfYouCan/channel 36.
Do not move it to 44 to force this test. Channel 36 may show a weak-channel hint;
actual Apple discovery there remains a phone/Mac gate. The iw #channels<=4
advertisement still does not prove concurrent-channel behavior.
Stop on wrong kernel hash, firmware assert/reset or failed baseline. No recovery
needed for these reads. Record `A0 connected __ gateway 3/3 __ State idle __ PASS/FAIL __`.

### A1 — stage paired userspace and temporary auto configuration

**Needs phone; explicit owner approval.** Stage in a new folder, keeping the
permanent /usr/bin programs, kernel, identity and working configuration available.
Both candidate programs must be from this bundle; the new link metadata requires
matching daemon/add-on support. No APK/RPM, unit, firewall or kernel replacement.

```bash
set -o pipefail
phone 'test ! -e /opt/awdl-auto; mkdir -p /opt/awdl-auto'
tar -C "$AUTOCAND" -cf - . | phone 'tar -C /opt/awdl-auto -xf -'
phone 'cd /opt/awdl-auto && sha256sum -c SHA256SUMS'
```

Run the following setup before each separately approved A2/A3/A4 session;
staging above happens once. It saves the pre-auto configuration once and starts
only the staged programs through temporary overrides:

```bash
phone 'sh -s' <<'PHONE'
set -eu
p=/opt/awdl-auto
m=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
test "$(sha256sum "$m" | awk 'NR==1 {print $1}')" = 7ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c
note=$(od -An -v -tx1 /sys/module/wlan_drv_gen4m_6858/notes/.note.gnu.build-id | tr -d ' \n')
test "$note" = 040000001400000003000000474e5500c5cd31a688004719420b44f8d9b416d9eff8c208
test ! -e /run/systemd/system/owlyd.service.d/awdl-mvp.conf
test ! -e /run/systemd/system/mediashare-airdropd.service.d/awdl-mvp.conf
mkdir -p "$p/backup" /run/systemd/system/owlyd.service.d /run/systemd/system/mediashare-airdropd.service.d
if test ! -e "$p/backup/config-saved"; then
    cp -p /etc/owly/radio.toml "$p/backup/radio.toml"
    touch "$p/backup/config-saved"
fi
systemctl stop mediashare-airdropd.service owlyd.service
printf '[Service]\nExecStart=\nExecStart=/opt/awdl-auto/owlyd\n' > /run/systemd/system/owlyd.service.d/awdl-auto.conf
printf '[Service]\nExecStart=\nExecStart=/opt/awdl-auto/mediashare-airdropd\n' > /run/systemd/system/mediashare-airdropd.service.d/awdl-auto.conf
printf 'backend = "mediatek"\nstation = "wlan0"\npresence = "auto"\nchannels = [44, 149, 6]\n' > /etc/owly/radio.toml
systemctl daemon-reload
systemctl start owlyd.service mediashare-airdropd.service
systemctl is-active owlyd.service mediashare-airdropd.service
busctl --system call io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 Probe
busctl --system call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Probe
PHONE
```

Expected: both services active; associated Probe selects presence fixed, actual
router channel, associated true and available true on a supported channel. An
unsupported channel must fail safely instead of disconnecting or retuning Wi-Fi.
Mac: no action required until A2. On any start/Probe failure run A-R below, then
normal baseline; do not install permanently. Record `A1 stage hashes __ services __ resolved role __ PASS/FAIL __`.

### A2 — connected Wi-Fi and AirDrop coexistence, 60 s

**Needs phone and Mac; explicit approval after A1.** Owner keeps the Jolla
connected to its current router. Mac normal Wi-Fi on, sniffer stopped, Finder →
AirDrop open with Everyone allowed, awake/nearby. Record the Mac AWDL address with `ifconfig awdl0`
in its Terminal. No file transfer. Watch the
configured phone name (previously JollaPhone2026), not just a requested test label.
Keep another USB terminal on `dmesg -w`; Ctrl-C/Stop on new firmware diagnostics.

```bash
phone 'dmesg' > "$OBS/A2-kernel-before.txt"
phone 'sh -s' <<'PHONE' | tee "$OBS/A2-session.txt"
set -eu
cleanup() { busctl --system --timeout=15 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop || true; }
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP
link=$(iw dev wlan0 link); printf '%s\n' "$link"
ap=$(printf '%s\n' "$link" | awk '/Connected to / {print $3; exit}')
freq=$(printf '%s\n' "$link" | awk '/freq:/ {print $2; exit}')
gw=$(ip -4 route show default dev wlan0 | awk 'NR==1 {print $3}')
test -n "$ap"; test -n "$freq"; test -n "$gw"
check_gateway() {
    result=$(ping -I wlan0 -c 3 -W 2 "$gw"); printf '%s\n' "$result"
    printf '%s\n' "$result" | grep -Eq '3 packets transmitted, 3 (packets )?received'
}
check_gateway
date -u
busctl --system --timeout=20 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Start 'a{sv}' 3 name s 'JollaPhone2026' receive b true saveDir s '/home/defaultuser/Downloads'
busctl --system get-property io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 Link
end=$(( $(date +%s) + 60 )); n=0
while test "$(date +%s)" -lt "$end"; do
    current=$(iw dev wlan0 link); printf '%s\n' "$current"
    printf '%s\n' "$current" | grep -Fq "Connected to $ap "
    test "$(printf '%s\n' "$current" | awk '/freq:/ {print $2; exit}')" = "$freq"
    state=$(busctl --system get-property io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 State)
    printf '%s\n' "$state"; test "$state" = 's "up"'
    hold=$(/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000)
    printf '%s\n' "$hold"; printf '%s\n' "$hold" | grep -q '1c 00 03 00 01 00' 
    if dmesg | grep -Eiq '(^|[^[:alnum:]_])BUG:|Kernel panic|FW.{0,60}assert|firmware.{0,60}assert|disagrees about version|Unknown symbol'; then exit 71; fi
    if test $((n % 5)) -eq 0; then check_gateway; fi
    n=$((n + 1)); sleep 2
 done
busctl --system --timeout=15 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop
/opt/awdl-mvp/vq wlan0 ce7 5e 03
/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000
ip -o link show
check_gateway
date -u
PHONE
phone 'dmesg' > "$OBS/A2-kernel-after.txt"
phone 'journalctl -b -u owlyd.service -u mediashare-airdropd.service --since "3 minutes ago" --no-pager -o short-iso' > "$OBS/A2-journal.txt"
```

The observation window is 60 s; API/ping/cleanup adds time. Require radio State up
during sharing, the same BSSID/frequency throughout sampled checks, successful
in-session/after gateway checks, fresh valid Mac peer and Discover logs, and Mac
visibility. Op 5 must remain **inactive**; Link managed_monitor is absent/false.
Legacy monitor STATUS should show the router channel during sharing, then off
at Stop; awdl0 removed. No standalone hold, op-4 visit, second channel, Wi-Fi
toggle or router disconnect is part of this test. UI visibility alone may be cached.

A live loss of association/channel ends an auto session; do not automatically
reclassify it mid-session. Stop on that loss, inactive radio, unexpected active
op 5, gateway loss or new firmware diagnostics. A-R restores the permanent
standalone setup; then owner verifies the normal baseline. No recovery reboot
without new approval. Record `A2 SSID/BSSID/freq kept __ gateway before/during/after __
Fixed role __ op5 inactive __ fresh Mac Discover __ Stop __ PASS/FAIL __`.

### A2b — startup-versus-steady-state diagnostic (attempted; stopped)

**Owner approved one retry; it has completed and does not authorize another.**
The procedure used the same staged pair and router channel;
no program/kernel change, router change or reboot. Repeat the A0 baseline and A1
setup, then the A2 60 s observation with a deliberately diagnostic gateway policy:
keep the initial pre-start baseline at 3/3; after Start, retain every ping batch
and timestamp, record partial loss without declaring PASS or aborting at its first
occurrence. Stop immediately on zero gateway replies, loss/change of BSSID/frequency,
radio down, active standalone op5, or any firmware assert/reset/new driver warning.
All cleanup and restoration requirements stay in force.

For a manual reproduction, retain the A2 script's state/association/op5 checks,
but replace its gateway helper with this diagnostic helper. Set
`diagnostic_phase=sharing` immediately after successful Start, and set
`diagnostic_phase=recovery` before the final post-Stop check and inside cleanup.
Use A2b output filenames. A ping command with zero replies must still return
failure and stop the run; baseline/recovery retain the strict 3/3 requirement.

```sh
diagnostic_phase=baseline
check_gateway() {
    printf 'GATEWAY_PHASE %s\n' "$diagnostic_phase"
    result=$(ping -I wlan0 -c 3 -W 2 "$gw")
    printf '%s\n' "$result"
    if test "$diagnostic_phase" != sharing; then
        printf '%s\n' "$result" | grep -Eq '3 packets transmitted, 3 (packets )?received'
    fi
}
```

The prepared controller is `/tmp/run-awdl-auto-a2b.py`; it revalidates the staged
pair without restaging, restores the saved configuration and checks cleanup.
Six host cases verify its gateway policy, and four verify its diagnostic filter:
firmware asserts and unexpected new wlan WARN/ERROR stop; the already-observed
unsupported SNIFFER private-command message is recorded as an existing compatibility
message (the ICS ioctl path follows), not silently counted as a new failure.
These controller checks were PC-only. The approved phone run at 2026-11-12
22:00:57 UTC (Nov 13 00:00:57 EET) stopped at its first state sample, before
the first sharing ping batch. The filter caught the rest of the unsupported
command's warning chain and stock `qmHandleRxPackets` non-interesting-frame
warnings (`nic/que_mgt.c:4197–4204`); no firmware assert was found in the capture.
The filter therefore stopped safely but did not isolate a firmware failure.

Baseline before candidate activation had 3/3 replies **and 23 duplicate replies**;
retain that anomaly. It cannot be attributed to this candidate's activation.
Cleanup restored the permanent programs/configuration, same BSSID/channel36 and
gateway3/3 with no duplicates in that batch. Kernel identity remained unchanged.
Evidence: `scratchpad/out/awdl-auto-a2b-20261112T220056Z`.
No 60 s coexistence, startup-loss comparison or new Mac observation was completed.

Report startup and later batches separately and retain packet-loss counts; do
not relabel the original strict A2 attempt as PASS. The aim is to distinguish
one initialization loss from repeated coexistence loss. Full 60 s router/peer
and discovery observations remain required. Another retry requires fresh approval; this result does not approve packet loss
for permanent use or establish hardware ACK behavior.
Record `A2b startup replies __ later replies/loss __ router unchanged __ Mac
Discover/visibility __ clean Stop __ recovery 3/3 __ diagnostic result __`.

### A2c — capture-cleanup candidate (phone attempted; incomplete)

**One staging/test was approved and completed on Nov 13 at 00:15 EET; no retry
is authorized.** Evidence: `scratchpad/out/awdl-auto-a2c-20261112T221506Z`.

- All 17 staged hashes passed. Baseline gateway 3/3, no duplicate replies. Auto
  selected Fixed on router channel 36, op5 stayed inactive, and fresh Mac
  TLS/Discover returned HTTP 200; the sender also listed the Mac by name. Owner
  missed the visual observation, so Finder visibility is not recorded as PASS.
- First sharing gateway batch 2/3 (first reply missing), no duplicates. About 11 s
  after Start the controller saw radio idle and stopped; no 60 s PASS. Logs show
  mDNS withdrawal and an explicitly released lease, contemporaneous with the
  Media Share app closing. No LinkLost warning was logged; actual Stop caller
  was not traced. App interference is a hypothesis, not a proven root cause.
- Cleanup ordering is observed in kernel logs: monitor OFF, ICS ioctl
  `invoke:0`, both hardware-band disable commands, ioctl return0. This verifies
  the explicit control path ran, not independent firmware-state readback.
- Test-window logs contain 2983 exact stock non-interesting-frame warnings and
  one other error after Stop: `soc7_0ForceEnableHostCsrIrq: Polling conn_infra ID
  failed (0xdeadfeed)`. That signature was already in the pre-test capture. Source
  `chips/soc7_0/soc7_0.c:2511–2534` identifies it as a register-ID polling
  timeout during host-interrupt wake-up; the function logs and returns.
  Keep this diagnostic recorded; do not infer harmlessness or candidate causality.
  No firmware assert/panic was captured. Further radio tests are paused.
- Permanent programs/config restored, services active, FIFO identity unchanged,
  same router BSSID/channel 36, recovery gateway 3/3 without duplicate replies.

Local source follow-up supports the app-close hypothesis: the session-bus
unregistration watcher calls `clientGone` (`src/daemon/adaptor.cpp:29–32`);
`Service::clientGone` calls `apply` (`service.cpp:240–245`). When no client,
receive request or active transfer remains, `apply` disables protocols
(`service.cpp:193–229`). The manager stops the transport
(`src/core/transportmanager.cpp:115–120`), which sends add-on Stop
(`src/transports/airdrop/airdropdbusbackend.cpp:148–158`). The actual receive/
client state and D-Bus caller at the historical stop were not captured, so this
is a matching causal path, not proof of the specific caller. These sources
were read only.

For a separately approved repeat, the repository controller now checks that the
exact `media-share` process is absent before setup, again after a settling delay,
and during the observation. Missing/failed process inspection also stops. It
checks driver diagnostics during cleanup, not only during observation. This
controller revision passes PC syntax checks plus8 gateway,5 warning-filter and3
app-presence cases. Candidate binaries and kernel are unchanged. The staged
bundle remains the original immutable17-file build; the repository controller
revision is saved beside the exact remote script in each future evidence folder.
No phone access occurred for this local follow-up.

A repeat can revalidate the existing stage without replacing it:

```bash
# Needs fresh approval; phone connected, Media Share already closed and left closed.
# Mac Finder → AirDrop open, Everyone enabled; sniffer stopped; no file transfer.
python3 addons/airdrop/tools/run-awdl-auto-cleanup-test.py --check
refresh_usb
python3 addons/airdrop/tools/run-awdl-auto-cleanup-test.py --approved --reuse-stage --usb "$USB"
```

The recurring HAL error remains a stop condition even though it predates this
candidate. Record first-start loss separately from later loss; no gateway replies
or changed router association stops. A completed diagnostic run with partial
loss still does not pass the original strict3/3 coexistence gate. Automatic
restoration must finish with normal Wi-Fi3/3, unchanged identities and no
duplicates. A new HAL error in cleanup fails the diagnostic gate; do not rerun
without review.

**App-closed repeat, Nov 13 00:21 EET:** separately approved and run using
the same staged binaries. Evidence: `scratchpad/out/awdl-auto-a2c-20261112T222117Z`.
App checks passed, radio stayed up and the same router/channel36 was retained.
Baseline3/3, two sharing batches totaling6/6 and recovery3/3, no duplicates.
Fresh Mac TLS/Discover HTTP200 was recorded again. Owner missed visual observation
and asked to repeat; that further repeat has **not run** after the safety stop.

At~19s the strict warning gate stopped on
`cnmTimerStartTimerList: Invalid NextExpiredSysTime` (20 system ticks past the
recorded deadline). This stock warning also existed before the run. Source
`mgmt/cnm_timer.c:614–629,655–659` detects an expired root timer with no timeout
flag and sets that flag before logging; this branch is not a firmware assert.
This does not prove the delay harmless or authorize ignoring it. Cleanup restored
the working pair/config/kernel and router connection, but the recurring HAL
polling-ID error triggered the cleanup diagnostic gate as well (exit90).
The controller therefore reports failure despite successful normal-Wi-Fi recovery.
No60s pass and no independent Finder-visibility pass.

Before another observation, review the warning policy explicitly with the owner.
A possible diagnostic change is to count/log this exact stock timer-recovery
message alongside the already-classified RX message, keeping **all HAL errors,
other warnings, firmware asserts/resets and connectivity losses as stops**.
This exact-message filter change is now prepared in the repository controller
and checked on PC (8 gateway,9 filter and3 app-presence cases); it has **not run
on the phone and is not yet authorized**. Its full warning output is still saved
in kernel-before/after logs; do not interpret counted warnings as absent. Malformed
or extended timer messages still stop; the HAL polling-ID error still stops,
including in cleanup. Reuse the same explicit-repeat command above only after
approval of this changed warning policy. The executable pair is unchanged.

The procedure below records what was prepared; another execution needs separate
approval and a fresh/revalidated stage. Ensure the app is fully closed **before**
starting, and leave it closed throughout; do not close it mid-observation.

No kernel change, reboot or permanent install. A local source check found a cleanup gap: owly
closed its ICS receiver without sending OFF, while stock
`os/linux/gl_ics.c:281–290` only decrements an open count on release. The supported
OFF ioctl invokes the firmware control callback at `gl_ics.c:378–396`.
Patch `0021-owly-mediatek-ics-cleanup.patch` adds OFF before close on normal Drop,
partial startup failure and receiver registration failure, and removes the
unsupported private SNIFFER command. Three host tests exercise those cleanup
paths with a mock control function while the descriptor remains open. This is a
verified source defect; its role in packet loss/duplicates remains **unproven**.
Forced process death bypassing destructors remains outside this fix.

Before a new trial, stage the new paired bundle in a fresh folder, verify hashes
and idle state, and retain A-R restoration of the working standalone programs.
Do not reuse old staged binaries or overwrite the permanent /usr/bin pair.
Use the same connected router/Mac readiness as A2. Keep a strict pre/post baseline;
**duplicates in the preflight baseline stop the trial** pending diagnosis.
Record every sharing ping batch and its duplicates/loss, not just successful
batches. Zero gateway replies, association change, active op5, firmware
assert/reset or any unclassified new driver warning stops immediately.
Do not weaken the old controller's warning filter silently: a proposed change
may separately count only the exact stock
`qmHandleRxPackets:(RX WARN) Mark NULL the Packet for non-interesting type`
line, with that exception included in the next approval. All other warnings
remain stop conditions. The old A2b script has not been changed or rerun.

After Stop check legacy monitor/op5 off, no acquired link/awdl0, no
`ICS capture stop failed` warning, restored program/config hashes and gateway 3/3
with no duplicates. Absence of a userspace warning is not independent proof of
firmware OFF; log the ioctl result and kernel deltas. Mac: record current device
label and whether it stays visible; retain fresh Discover evidence. No file send.
The new bundle is `scratchpad/out/awdl-auto-cleanup-20261113`. The prepared
controller stages only that bundle in fresh `/opt/awdl-auto-cleanup`, verifies
its manifest plus the exact new executable hashes, uses temporary service
overrides and traps cleanup. It was used for the attempt recorded above. PC syntax plus
eight gateway-policy and five diagnostic-filter cases pass. The old A1/A2
commands identify the previous bundle; use this controller only after approval:

```bash
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-auto-cleanup-test.py --check
# Only after approval for A2c; refresh_usb/phone helpers are defined above.
refresh_usb
python3 addons/airdrop/tools/run-awdl-auto-cleanup-test.py --approved --usb "$USB"
```

The exact stock RX-warning exception above is active in this controller and must
be included in that approval. Full kernel output remains saved. Mac: Finder →
AirDrop with Everyone on, sniffer stopped; watch for JollaPhone2026. The phone
must remain connected with Media Share closed and no transfer in progress.
If the controller stops, preserve its evidence folder and use A-R with
`p=/opt/awdl-auto-cleanup` if automatic restoration did not complete. Do not retry
an existing stage automatically. No radio state change or reboot is authorized
by `--check` or by this document.
Record any approved repeat separately; preserve the incomplete attempt.
Record `A2c bundle __ baseline replies/duplicates __ sharing loss/duplicates __
new warnings __ Mac __ Stop/cleanup __ recovery __ PASS/FAIL/INCONCLUSIVE __`.

### A2d — revised baseline-aware diagnostic (attempted; discovery observed)

**Owner approved the revised policy and the test ran Nov13 00:27–00:28 EET.**
Evidence: `scratchpad/out/awdl-auto-a2c-20261112T222703Z`. Same staged binaries
and kernel; app-closed guard passed. The original broad warning failures remain
recorded and are not relabelled as passes by this diagnostic.

- Owner confirmed JollaPhone2026 appeared and stayed visible. Repeated fresh
  Mac TLS/Discover HTTP200 and successful outbound Discover were logged.
- Same router BSSID/channel36 and radio-up state across20 samples; standalone
  op5 inactive. Baseline3/3, four sharing batches totaling12/12, recovery3/3;
  no duplicates recorded. Sampling does not establish zero loss between probes.
- The controller stopped at~56s on `scanSetRequestChannel:(SCN WARN) No channel
  to scan, set to full scan`, which was not an approved exception. It was still
  associated and up at that sample. Stock `mgmt/scan.c:629–634,692–695` logs
  this fallback when the selected channel list is empty and chooses full scan.
  No firmware assert/panic was captured. Full60s gate remains **incomplete**.
- The capture-enabled-to-final-kernel-snapshot window contained13316 exact RX
  messages, 2 classified timer messages, 0 classified original-driver HAL messages
  and 1 scan-fallback warning. Counts and full output are saved, not suppressed.
- One outbound Discover timed out (10s) and subsequently succeeded; this is not
  uninterrupted protocol success. Recovery ping RTTs were62–239ms (average124ms)
  despite3/3 replies; the effect of the coincident full scan was not isolated.
- Monitor OFF then ICS OFF/both band disable commands were logged. Working
  permanent programs/config restored, services active, FIFO identities unchanged,
  same router connection. Normal recovery passed; the diagnostic exit90 reflects
  the retained scan-warning stop. No new permanent auto deployment.

Another radio experiment requires fresh approval. At that run no scan-warning exception had
been implemented or authorized; the next proposed policy is in A2e. Next acceptance work remains a completed connected
observation under an agreed policy, auto-selected standalone regression and
reconnected Fixed selection before a separately approved permanent auto install.

The earlier preflight attempt and policy evidence follow:

The timer-policy retry approved for Nov13 00:24 EET stopped **before setup** on
two HAL polling-ID messages during baseline. No candidate service/session was
started; no programs/configuration changed. Baseline gateway3/3 and unchanged
permanent services/config/hashes plus idle radio were verified. Evidence:
`scratchpad/out/awdl-auto-a2c-20261112T222424Z`. No Finder observation was possible.

Local review found this exact HAL message in the saved **original-driver** boot
`scratchpad/out/awdl-original-final-20261112T210909Z/kernel-after.txt:8685,9316,9636,11522`.
That boot's `state.json` and `snapshot-001.txt` verify loaded original note
`19e25183…`, module hash `b2fc2ab0…`, original services and gateway3/3.
The entire `soc7_0.c` source is byte-identical in the baseline and FIFO build
(SHA256 `7695dc0456424bea858b3f476c1eaf73b28d3a54b3d20b0ec48235affa0d0a56`).
The error signature therefore predates this candidate; its cause, rate and
practical impact remain unresolved. It is not established harmless.

**Policy approved for this single A2d attempt:**
record/count these three exact signatures, keeping full kernel output:

- Stock `qmHandleRxPackets` non-interesting-frame warning.
- Stock `cnmTimerStartTimerList` invalid-next-expiry warning, with numeric fields.
- `soc7_0ForceEnableHostCsrIrq:(HAL ERROR) Polling conn_infra ID failed. (0xdeadfeed)`
  exactly; a different hex value or extra text still stops.

All other new driver warnings/errors, firmware asserts/resets, radio-down,
association/channel change, active standalone op5 or zero gateway replies still
stop immediately. Baseline/recovery remain3/3 without duplicates. Partial sharing
loss is recorded, not silently passed as strict coexistence. This is a bounded
60s diagnostic, not permanent deployment or a relaxation of firmware-assert rules.

The controller used for the attempt passes syntax plus8 gateway,11 filter
and3 app-presence cases. Same binaries/kernel; existing stage must revalidate
all17 hashes. `--check` stays PC-only. After fresh explicit approval for any repeat, use the A2c repeat command with `--approved --reuse-stage`, phone connected,
Media Share already closed/left closed and Mac AirDrop watched throughout.
No reboot/toggle/install. Retain A-R restoration and read-only verification.
Record `A2d duration __ classified-warning counts __ other diagnostics __
gateway before/during/after __ duplicates __ association __ Mac visibility __
fresh Discover __ cleanup __ PASS/FAIL/INCONCLUSIVE __`.

### A2e — complete connected observation (PASS with recorded limits)

**Approved and completed Nov13 00:31–00:33 EET.** Evidence:
`scratchpad/out/awdl-auto-a2c-20261112T223147Z`. Exit0, full60s observation complete,
21 radio-up samples, same router BSSID/channel36 throughout sampled checks and
standalone op5 inactive. Owner confirmed JollaPhone2026 visible and staying
visible. Fresh Mac TLS/Discover HTTP200 was logged during the session.

Baseline3/3, all five sharing batches3/3 (15/15 total), post-Stop3/3 and
after-restoration3/3, no duplicate replies. Legacy monitor/op5 stopped; awdl0
removed. Kernel, permanent program hashes and standalone config restored unchanged;
services active; no firmware assert/panic or unclassified new driver diagnostic
was captured. Full output and classified warning counts are retained.
Capture-enable through final kernel snapshot counts: stock_rx=12969, stock_timer=4.

**Limits:** two outgoing Discover requests timed out (10s each), while incoming
Mac discovery continued to succeed. This is a bounded visibility/sampled network
check, not uninterrupted protocol performance, a connected file-transfer test,
or proof of zero loss between probes. Earlier failed/incomplete attempts remain
recorded. Exact diagnostic exceptions do not establish their harmlessness.

**Next gates:** A3 auto-selected standalone on a disconnected phone, then A4
a fresh connected Fixed session and normal recovery. Each requires its own
explicit experiment approval. Permanent auto installation remains unapproved;
the working permanent setup is still standalone.

The executed policy and procedure follow (not permission to rerun):

The60s connected observation above precedes the auto standalone and
reconnected regression checks. The candidate binaries/kernel are unchanged.
Source `mgmt/scan.c:629–634,692–695` confirms that the exact scan warning which
stopped A2d selects full scan when no selected channels remain. The controller
now records that exact warning alongside the three A2d classified signatures;
full output is retained and counted in the evidence review. This is not proof
that scanning never interrupts AWDL or increases gateway latency.

PC checks pass: shell syntax,8 gateway cases,13 filter cases and3 app-presence
cases. An extended/malformed scan message still stops. All other new driver
warnings/errors, firmware asserts/resets, association/channel change, radio loss,
active op5 or zero gateway replies remain stops. Baseline/recovery still require
3/3 with no duplicates. Partial sharing loss is recorded and prevents a strict
network PASS even if the diagnostic completes.

**Approval was for one run only; a new run needs fresh approval.** Same command as A2c repeat
(`--approved --reuse-stage`), same verification of17 staged hashes, no install,
reboot or Wi-Fi toggle. Phone connected with Media Share already closed; Mac
Finder → AirDrop open with Everyone on and sniffer stopped; no file send.
Observe the full minute, then automatic Stop/restoration and normal Wi-Fi check.
Retain the exact controller/script and all outputs. Record duration, visibility,
fresh Discover, every gateway batch/loss/duplicates, classified-warning counts,
other diagnostics and recovery. No permanent auto deployment is authorized.

### A3/A4 — auto regression between stopped sessions

**Current candidate:0022 initial-busy retry, PC ONLY; new temporary stage needs
approval.** The Nov13 09:14 EET attempt failed all44/149/6 starts while AIS was
in the **same SCAN** (`kernel-after.txt`: SCAN35634.898047→IDLE35637.947292;
refusals35637.293334/351799/397058). No standalone lease was established.
Admission requires AIS IDLE (`gl_vendor.c:943–953`); existing userspace cycled
through all channels before the scan ended. Cleanup restored the working setup,
owner reconnected and gateway3/3, services active/radio idle. Evidence:
`scratchpad/out/awdl-auto-a3-20261113T071417Z`.

New userspace patch0022 shares a five-second initial-admission deadline across
the configured order. Only EBUSY is retried on the current channel at100ms
intervals, bounded by remaining time; other errors retain immediate fallback.
The existing three-second grant-readiness wait and kernel admission guards are
unchanged. Fixed startup uses no retry. Waiting does not disconnect, cancel scans
or force channel changes. The budget bounds added waiting, not kernel I/O time.
Persistent busy still fails and cleanup runs. Hardware success remains unverified.

Host checks:56 radio unit tests plus integrations/daemon suite,11 add-on tests;
three new cases exercise temporary busy→success, shared exhausted deadline and
non-busy error propagation. New static AArch64 pair and exact0022 patch replay
are bundled in `scratchpad/out/awdl-auto-start-retry-20261113`. Same installed
FIFO kernel; no kernel rebuild or new imports/version change.

The repository controllers now target **fresh** `/opt/awdl-auto-start-retry`
with explicit new executable hashes. The older `/opt/awdl-auto-cleanup` stage
and immutable0021 bundle remain preserved. Current command after approval and
disconnected readiness (first staging omits `--reuse-stage`):

```bash
python3 addons/airdrop/tools/run-awdl-auto-standalone-test.py --check
refresh_usb
python3 addons/airdrop/tools/run-awdl-auto-standalone-test.py --approved --usb "$USB"
```

One staging/A3 run only; no permanent install/reboot. Same reviewed diagnostic
policy, allowed selected channel pinned throughout, managed monitor true, no
association and clean Stop/restoration. Owner reconnect plus gateway3/3 still
required. Previous partial attempts below remain historical; they are not PASS
results for this new candidate. A4 will need the new pair after A3 passes.


**Needs phone and Mac; separate approval for each named stage.** After A2, run
A-R and baseline. For A3 the owner stops AirDrop, disconnects Wi-Fi while leaving
it on and closes Settings. Repeat A1 setup. Probe must resolve standalone,
associated false, available true; use the block below. Do not reuse S1's old cleanup: it restores a different
configuration backup.
Link must have managed_monitor true; op 5 grants/renewals must recover across scans.
No connected-monitor enable should be sent. Stop reason1, awdl0 removed, A-R,
owner reconnect and baseline are required. Mac watches its actual phone label.


**First A3 attempt approved and run Nov13 00:38 EET:** Probe correctly reported
standalone, associated false and available true. The acquired link carried
managed_monitor true and the legacy connected monitor stayed inactive. Kernel
refused channels44/149 as EBUSY; backend tried the configured order and started
on channel6. The test incorrectly required44 and stopped at the first sample.
That is a test limitation, not evidence the permitted fallback is wrong.
No60s standalone discovery result is claimed. User Stop reason1 was observed.
Working pair/config/kernel restored; owner reconnected and recovery passed3/3,
same router ch36, services active, radio idle. Evidence:
`scratchpad/out/awdl-auto-a3-20261112T223831Z`.

Two `kalIoctlByBssIdx:(OID WARN) ret(10003)` lines accompanied the refused starts.
`include/typedef.h:39` defines this as WLAN_STATUS_NOT_ACCEPTED, and
`os/linux/gl_vendor.c:2495–2499` maps it to EBUSY. Admission/ownership/cooldown
guards at `gl_vendor.c:1195,1209–1213` can return it; the exact guard in this run
was not instrumented. No firmware assert was captured. The earlier strict
warning gate also retained these lines as a diagnostic failure during cleanup.

**Corrected repeat prepared on PC; fresh approval required.** It accepts whichever
allowed channel44/149/6 startup selects and then requires that same channel in
every active/pending sample. Different/invalid channels, inactive lease or an
unexpected association stop. A3 alone now records the exact numeric-time
`OID WARN ret(10003)` refusal signature; other OID statuses/messages and firmware
asserts still stop. Connected A2e's filter is unchanged. Candidate programs/kernel
are unchanged. PC checks pass: shared24 cases, A3 shell syntax,10 association/
lease cases,4 selected-channel pinning cases and3 refusal-filter cases.
No phone commands ran while correcting this test.

**Corrected-channel A3 retry (approved, Nov13 00:43 EET):** started standalone
on44 with correct probes/managed monitor, legacy connected monitor inactive,
four up samples through~8s, including a pending scan gap. Fresh Mac and another
Apple-peer Discover HTTP200 plus outgoing Mac-name listing were logged.
The controller stopped on `mtk_cfg80211_sched_scan_start:(SCN ERROR) No match sets.
No need to do sched scan`. User Stop reason1, two grants and max gap2992ms
were reported after Stop. No60s result claimed. Working setup restored; owner
reconnected with gateway3/3 and idle radio. Evidence:
`scratchpad/out/awdl-auto-a3-20261112T224312Z`.

Source `os/linux/gl_cfg80211.c:4092–4096` rejects an empty scheduled-scan match
list with EINVAL. This exact message occurred seven times in each previously
successful standalone60s FIFO delta (`awdl-fifo-s1-20261112T210038Z/kernel-delta.txt`
and `awdl-fifo-s1-20261112T210345Z/kernel-delta.txt`). It is not a firmware assert;
no claim is made about the cause of the caller's empty request.

A3's next controller revision now records this exact empty-match diagnostic in
addition to its expected NOT_ACCEPTED refusals and A2e classified signatures.
Other scheduled-scan errors (including null request), different OID statuses,
unknown diagnostics and firmware asserts still stop. PC checks pass: shared24
cases plus19 A3 association/lease/pinning/refusal/scan cases and shell syntax.
Same candidate binaries/kernel. **This revised repeat is prepared, not run;
changing the diagnostic exception requires fresh approval.**

**A3 next approved run (Nov13 00:46–00:47 EET):** after a connected preflight
refusal (no session), owner confirmed disconnected again and the same approved
experiment started44. Correct probes/managed monitor, five up samples, pending
scan interval then second grant on44, max gap2880ms. Fresh Mac and a second
AirDrop-peer Discover200 and outgoing Mac-name listing were logged. At~10s the
strict gate stopped on two `qmProcessBarFrame` BAR/NULL-STA_REC warnings with
index254. Clean user Stop reason1 and original setup restoration; owner
reconnected and recovery gateway3/3, same router ch36, services active/radio idle.
Evidence: `scratchpad/out/awdl-auto-a3-20261112T224645Z`. No60s result claimed.

Whole-policy review: `nic/que_mgt.c:4619–4630` queues the BAR for discard, looks
up its sender, then logs/returns if no station record exists.
`include/mgmt/cnm_mem.h:62` defines NOT_FOUND as0xFE (254). The assertion at
this branch is commented out; no firmware assert was captured. Sender identity
and why the frame was heard were not traced. Do not implement hardware ACK or
aggregation work to silence this receive-path rejection.

The next A3 controller records **only this exact BAR message/index254** along
with the previously reviewed signatures. Index255, other BAR messages, other
unknown diagnostics and firmware asserts still stop. It also checks commands,
radio/active lease, selected allowed channel, no association and no app process;
Stop requires inactive lease and removed awdl0, followed by restoration and
owner-reconnected gateway3/3. PC checks:24 shared plus21 A3 cases and shell
syntax. This corrected test has not been rerun; fresh approval is required.
Same programs/kernel, no installation/reboot or automatic Wi-Fi toggle.

**0022 new-pair A3, approved Nov13 09:36–09:37 EET:** full60s observation
completed (exit0),24 radio-up/disconnected samples, selected44 unchanged,
managed_monitor true and legacy connected monitor inactive. Eight grants,
max gap3032ms, clean user Stop reason1 and awdl0 removed. Fresh Mac TLS/Discover
HTTP200 and two successful outgoing Mac-name listings were logged. No captured
firmware assert; reviewed diagnostics remain in full kernel output.
Working permanent pair/config/kernel restored. Owner missed visual observation, so Finder visibility is unconfirmed.
After owner reconnection the10:00 EET recovery check passed3/3 without duplicates
on the same router/ch36; services active, radio idle, original permanent
program/module hashes verified. A3 radio/protocol-discovery/Stop/recovery PASS;
no independent visual-visibility pass is claimed. Evidence:
`scratchpad/out/awdl-auto-a3-20261113T073628Z`.

No initial busy reply was observed before admission on this run. This validates
the new pair's sustained standalone behavior, not hardware exercise of the new
busy-retry branch; that branch currently has host-test coverage and the previous
failed scan trace as motivation. Do not claim the admission race is hardware-
regression-tested merely because this run started successfully.

A4 is prepared using the same shared connected checks, labelled separately:

```bash
# Only after owner reconnection/recovery3/3 and separate A4 approval:
python3 addons/airdrop/tools/run-awdl-auto-reconnected-test.py --check
refresh_usb
python3 addons/airdrop/tools/run-awdl-auto-reconnected-test.py --approved --reuse-stage --usb "$USB"
```

This selects Fixed on a fresh connected session of0022, keeps router BSSID/channel
and op5 inactive, observes60s discovery/gateway probes, then stops/restores and
checks3/3 recovery. Same connected diagnostic policy as A2e (A3-only scan/BAR
exceptions are not inherited). No live handover, file transfer, permanent install
or reboot is authorized. A4 has not run.

For the current0021 pair, use the prepared controller below instead of manually
applying A1's older stage/config block. It reuses the verified
`/opt/awdl-auto-cleanup` stage, same binaries/kernel as A2e and the approved
A2e exact-signature classification. All other new diagnostics, firmware asserts,
app opening, unexpected association, radio-down or lost/wrong-channel lease stop.
It checks Probe standalone/associated false, acquired managed_monitor true,
legacy monitor inactive, op5 pending/ready on the selected allowed channel, Stop inactive and no awdl0.
No gateway probe is attempted while deliberately disconnected. Recent A2e
connected baseline was3/3; after restoration the owner must reconnect and a
fresh connected link/gateway3/3 check is still required before A3 is PASS.
This is not approval for automatic disconnection or live handover.

PC-only checks passed: shared24 policy cases, A3 shell syntax,17 association/
lease/pinning/refusal cases and structural checks for monitor ownership/no disconnected pings.
The script adapts exact known blocks from the connected controller and refuses
to run if that source changes incompatibly. Exact remote actions are saved in
the new `awdl-auto-a3-*` evidence folder. **A3 sustained observation remains incomplete; the corrected repeat needs approval.**

```bash
cd /home/minhdang/Work/jolla-media-share
python3 addons/airdrop/tools/run-awdl-auto-standalone-test.py --check
# After A3 approval and owner disconnects, leaving Wi-Fi on and Settings closed:
refresh_usb
python3 addons/airdrop/tools/run-awdl-auto-standalone-test.py --approved --reuse-stage --usb "$USB"
# Owner reconnects only after Stop/restoration; then record baseline as below.
phone 'sh -s' <<'PHONE'
set -eu
iw dev wlan0 link
gw=$(ip -4 route show default dev wlan0 | awk 'NR==1 {print $3}')
test -n "$gw"
ping -I wlan0 -c 3 -W 2 "$gw"
PHONE
```

The older manual block below is historical/reference; do not run both methods
for one approval or substitute the older staged binaries.

```bash
phone 'dmesg' > "$OBS/A3-kernel-before.txt"
phone 'sh -s' <<'PHONE' | tee "$OBS/A3-session.txt"
set -eu
cleanup() { busctl --system --timeout=15 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop || true; }
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP
iw dev wlan0 link | grep -q 'Not connected'
busctl --system --timeout=20 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Start 'a{sv}' 3 name s 'JollaPhone2026' receive b true saveDir s '/home/defaultuser/Downloads'
busctl --system get-property io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 Link
end=$(( $(date +%s) + 60 ))
while test "$(date +%s)" -lt "$end"; do
    iw dev wlan0 link | grep -q 'Not connected'
    status=$(/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000)
    printf '%s\n' "$status"
    printf '%s\n' "$status" | grep -Eq '1c 00 03 00 01 0[12] (2c|95|06)'
    if dmesg | grep -Eiq '(^|[^[:alnum:]_])BUG:|Kernel panic|FW.{0,60}assert|firmware.{0,60}assert|disagrees about version|Unknown symbol'; then exit 71; fi
    sleep 2
done
busctl --system --timeout=15 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop
/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000
ip -o link show
PHONE
phone 'dmesg' > "$OBS/A3-kernel-after.txt"
phone 'journalctl -b -u owlyd.service -u mediashare-airdropd.service --since "3 minutes ago" --no-pager -o short-iso' > "$OBS/A3-journal.txt"
```

**A4 first approved attempt, Nov13 10:04 EET:** auto resolved Fixed on router36
after standalone. Correct acquired un-managed link, legacy monitor active on36,
standalone op5 inactive, same BSSID/channel, fresh Mac TLS/Discover200 and outgoing
Mac-name listing. Baseline/sharing/recovery each3/3 without duplicates; first
sharing RTTs were3–203ms. The controller stopped at~13s on two
`kalDevReadData` segmented-data skips (2352-byte first/1524-byte last DMA segment,
Port0/Mo0). Original working programs/config/kernel restored; services active
and radio idle. No firmware assert captured. Full60s A4 remains incomplete.
Evidence: `scratchpad/out/awdl-auto-a4-20261113T080406Z`.

Source `os/linux/hif/common/kal_pdma.c:3113–3127,3174–3177` shows this is a real
segmented receive-data discard when normal monitor/scatter handling is off, not
just a cosmetic log. The debug header in this event decodes as protected QoS
data, ToDS1/FromDS0, receiver=router BSSID, transmitter different from wlan0.
Review is saved in `segmented-frame-header-review.json`; encrypted contents were
not decoded. This supports attribution to captured uplink traffic from another
station in this event; it does not prove all drops are foreign, or establish
zero effect on normal Wi-Fi/AWDL large frames. No packet reassembly, aggregation,
hardware ACK or throughput change is included in this round.

A4's revised bounded discovery check is PC-prepared, not yet approved/run. It
records/counts only exact `kalDevReadData` skips on Port0 with positive numeric
SDL0, LS0=0/1 and Mo0. Other ports/monitor states, unknown diagnostics, firmware
asserts and loss/change of router or radio remain stops. Same31 PC policy cases
(24 shared+7 A4) pass, plus shell syntax. Same programs/kernel; no new staging
needed. Command below requires fresh approval of this changed stop policy:

```bash
python3 addons/airdrop/tools/run-awdl-auto-reconnected-test.py --check
refresh_usb
python3 addons/airdrop/tools/run-awdl-auto-reconnected-test.py --approved --reuse-stage --usb "$USB"
```

A full diagnostic PASS would establish connected selection/visibility and sampled
gateway reachability on this pair, **not connected file-transfer reliability**.
Retain segmented-drop counts/headers and latency, along with every gateway batch.
The capture limitation must remain documented before any permanent auto decision.

**A4 segmented-capture-policy retry, approved Nov13 10:08–10:09 EET:** full60s
completed, exit0,21 up samples with same router BSSID/ch36 and inactive op5.
Baseline3/3, sharing15/15, post-Stop/restoration3/3, no duplicates. Fresh Mac
Discover200 and outgoing Mac-name listing were logged; working setup restored.
However owner reported **“Appears then disappears”**, so stable visibility is
**FAIL**, regardless of controller exit0. Four peer removals/re-additions were
logged (10:08:54/59,10:09:17/18,10:09:26/27,10:09:35 before Stop).
`owly-awdl/src/node.rs:181,690–702` ages peers after5s without refresh. Do not
lengthen that timeout to hide this failure. Evidence:
`scratchpad/out/awdl-auto-a4-20261113T080827Z`.

The research already flags Fixed on a non-social router channel as weak
(`airdrop-no-network-mode.md`, associated-router options table). Channel overlap
is a plausible explanation, not isolated causality. Owner says router **must stay
on36**; no router retuning is authorized. No permanent auto upgrade is justified
by the unstable visibility. A further same-policy/same-channel repeat was
explicitly authorized as the “last test”; no off-channel command or new firmware
experiment is included in that authorization.

**Owner-authorized final same-policy repeat, Nov13 10:12–10:13 EET:**
full60s, exit0,21 up samples on unchanged router36, inactive op5; baseline3/3,
sharing15/15, post-Stop/restoration3/3 without duplicates. Owner said **“Stayed
visible”**. Fresh Mac Discover was logged; clean Stop/awdl0 removal and verified
working program/config/kernel restoration. Evidence:
`scratchpad/out/awdl-auto-a4-20261113T081225Z`.

The capture-enabled diagnostic counts were16288 RX non-interesting-frame
messages,3 timer warnings,2 scan-fallback warnings and2 segmented-data warnings.
Full output and `driver-warning-summary.json` are retained.

Retain the limitations: four Mac peer expirations, four peer-add events
including initial add, and two10s outgoing Discover timeouts occurred despite
Finder visibility. Finder caching could mask link gaps, but was not traced.
The earlier disappearance remains a real failed observation; a successful
repeat without code changes does not resolve intermittent reliability.
No connected file transfer, size/integrity or throughput PASS is claimed.
No firmware assert captured. This was the **last authorized experiment**; no
additional device changes, visits, router changes or installation followed.

**Decision after A4:** auto selection and bounded radio/network operation are
demonstrated in both roles. Stable connected service on mandatory router36 is
not established. Preserve the tested permanent standalone setup; no permanent
auto install is authorized. A future PC-only review of existing0014 off-channel
visits could inform a separately scoped connected-mode phase. Single-radio
coexistence and firmware behavior during visits remain unproven; do not treat
the last-test authorization as approval for an off-channel experiment.

For A4, owner is connected again and no session is running. Repeat A1/A2 with A4
filenames: expect Fixed on the router channel, op5 inactive, ongoing router
connectivity and successful discovery/Stop. This verifies selection on a fresh
Start, not seamless handover while a transfer is running. A disconnect-during-
sharing or roam test requires its own later approval; do not add one implicitly.
Record `A3 standalone __ clean Stop __ recovered __ PASS/FAIL __` and
`A4 reconnected Fixed __ coexistence __ Stop __ PASS/FAIL __`.

### A-R — restore the working permanent setup (after every auto experiment)

**Needs phone; recovery is part of each approved experiment.** This restores
only this experiment's programs/config selection; it retains the installed FIFO
kernel and existing identity. Run after success or failure, before baseline:

```bash
phone 'sh -s' <<'PHONE'
set -eu
p=/opt/awdl-auto
test -e "$p/backup/config-saved"
busctl --system --timeout=15 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop || true
systemctl stop mediashare-airdropd.service owlyd.service
cleanup_failed=0
/opt/awdl-mvp/vq wlan0 ce7 5e 05000000000000 || cleanup_failed=1
/opt/awdl-mvp/vq wlan0 ce7 5d 00 || cleanup_failed=1
cp -p "$p/backup/radio.toml" /etc/owly/radio.toml
rm -f /run/systemd/system/owlyd.service.d/awdl-auto.conf /run/systemd/system/mediashare-airdropd.service.d/awdl-auto.conf
systemctl daemon-reload
systemctl start owlyd.service mediashare-airdropd.service
systemctl is-active owlyd.service mediashare-airdropd.service
systemctl show -p ExecStart owlyd.service mediashare-airdropd.service
sha256sum /lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
exit "$cleanup_failed"
PHONE
```

Expected: original installed /usr/bin programs active, saved standalone config
restored, FIFO hash unchanged, normal Wi-Fi baseline passes without reboot. If
cleanup cannot stop the monitor/session or Wi-Fi does not return, stop, capture
logs and use the recovery ladder with owner approval. Do not silently restore
kernel b2fc2ab0… over the chosen permanent FIFO installation.
Record `A-R config restored __ /usr/bin services __ FIFO unchanged __ gateway 3/3 __ PASS/FAIL __`.

### A5 — optional permanent auto upgrade, only after observed gates pass

**Needs new owner approval; not part of staging/tests.** Back up the currently
installed /usr/bin pair and radio.toml, deploy the tested pair together and select
presence auto. Verify installed hashes/services and normal router connectivity;
retain the current FIFO kernel and permanent rollback backups. No reboot should
be required for a userspace/config-only upgrade. If A2 fails on the current router
channel, report it; separately investigate channel overlap/0014 visits rather
than claiming auto selection proves general router coexistence. Owner-reported
file transfer is not a substitute for these mode/coexistence gates. No transfer,
throughput tuning or ACK experiment is added by this plan.

Current outcomes and pending auto-mode gates are consolidated in
[Recorded results and pending checks](#recorded-results-and-pending-checks).

The E0–S1 sections below preserve earlier experiment commands/results. Use them
for evidence and explicitly referenced substeps; do not replay their kernel
installation or original-driver rollback as part of the userspace auto update.

## E0 — read-only inventory (safest)

**Verified on phone, current connected state only:**
[17:50 EET raw log manifest](../scratchpad/out/awdl-mvp-e0-current/manifest.json).
Wi-Fi was on channel 36; `iw` 6.17 has `offchannel`; advertised combination has
`#channels <=4`; wlan0 MAC was `50:56:a8:07:00:4e`. Existing op-3 STATUS succeeded
and showed the existing monitor active on 36. Installed module hash starts
`b2fc2ab0`. Global FI lists limits 23/13 dBm for 44/149, but phy entries report
0.0 dBm, country 99; do not confuse regulatory limits with measured TX power.
No disconnected/off-state evidence was collected unattended.

After returning, the owner may choose each Settings state separately. The logger
itself remains read-only. In each state run on the PC:

```bash
python3 "$PROJECT/addons/airdrop/tools/collect-awdl-readonly.py" \
    --label connected --output "$OBS/E0-connected"
# Owner chooses Wi-Fi on, disconnected; do not forget/delete saved networks.
python3 "$PROJECT/addons/airdrop/tools/collect-awdl-readonly.py" \
    --label disconnected --output "$OBS/E0-disconnected"
# Owner chooses Wi-Fi off, only after recording the preceding state.
python3 "$PROJECT/addons/airdrop/tools/collect-awdl-readonly.py" \
    --label wifi-off --output "$OBS/E0-wifi-off"
# Owner turns Wi-Fi on and reconnects; repeat the normal baseline.
```

Commands logged: `iw list`, `iw reg get`, `iw dev`, `iw dev wlan0 link`, `iw help`,
`iw --version`, addresses/routes, dmesg/journal, installed module hash and the
existing read-only vendor 94 op-3 STATUS using an already-installed `vq`.
Exit 127 for STATUS means that tool was not found; the logger does not upload one.
A missing/down interface with Wi-Fi off is recorded, not treated as a firmware
failure. Check whether 2437/5220/5745 MHz gain disabled/NO_IR/radar flags.
Mac: nothing required. Stop on a new firmware assert or failed Wi-Fi return.
Recovery: Settings reconnect/toggle only if the owner changed the state.

Record: `E0 connected __ disconnected __ off __ baseline restored __ PASS/FAIL __`

## E1 — stage only; do not boot yet

**First-candidate staging verified on the phone at 20:58 EET; revised bundle not staged.** All 32 original bundle hashes passed;
installed module and fresh phone/PC backups match `b2fc2ab0…`. Wi-Fi stayed
connected on channel 36, rollback service inactive, and no installed module was
replaced. [Staging evidence](../scratchpad/out/awdl-mvp-stage-20261112T185828Z/summary.json).
The following preserves the exact staging procedure. No Mac action. Stage the verified
bundle in a separate folder; this does not replace the installed module or binaries:

```bash
phone 'mkdir -p /opt/awdl-mvp'
tar -C "$CAND" -cf - . | phone 'tar -C /opt/awdl-mvp -xf -'
phone 'cd /opt/awdl-mvp && sha256sum -c SHA256SUMS'
phone 'sh -s' <<'PHONE'
set -eu
p=/opt/awdl-mvp
m=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
mkdir -p "$p/backup"
installed=$(sha256sum "$m" | awk '{print $1}')
candidate=$(sha256sum "$p/wlan_awdl_standalone_0015.stripped.ko" | awk '{print $1}')
test "$installed" != "$candidate"
if test -e "$p/backup/module.ko"; then
    test "$installed" = "$(sha256sum "$p/backup/module.ko" | awk '{print $1}')"
else
    cp -p "$m" "$p/backup/module.ko"
    cp -p "$m" /home/defaultuser/wlan-before-awdl-mvp.ko
    od -An -v -tx1 /sys/module/wlan_drv_gen4m_6858/notes/.note.gnu.build-id | tr -d ' \n' > "$p/backup/loaded-note.hex"
    systemctl is-active owlyd.service > "$p/backup/owlyd-was-active" || true
    systemctl is-active mediashare-airdropd.service > "$p/backup/addon-was-active" || true
fi
sha256sum "$m" "$p/backup/module.ko" /home/defaultuser/wlan-before-awdl-mvp.ko
PHONE
phone 'cat /opt/awdl-mvp/backup/module.ko' > "$OBS/module-before-mvp.ko"
sha256sum "$OBS/module-before-mvp.ko"
```

Expected: all candidate hashes pass; all three phone backups and the off-device
backup agree with the original installed module. Ordinary Wi-Fi remains usable.
If the backup check fails, stop and inspect; do not overwrite another recovery
backup. Baseline after E1 must match before. Recovery: none should be needed;
no installed component changed. Record `E1 stage/hash/backup PASS/FAIL __`.

### E1-R — guarded-boot rollback rehearsal, before any new radio mode

**PASS, owner-observed, 21:06–21:12 EET.** Candidate loaded build ID
`62e41056f8457288de0b049a9300855b441a4fb0` matched; normal Wi-Fi on channel 36
passed 3/3 gateway pings. The rollback unit started at 21:06:03 and restored/rebooted
at 21:11:14. Original module file hash and loaded note matched after the second
boot; Wi-Fi passed 3/3 pings again; guard inactive/disabled. No standalone, injection
or monitor experiment was requested. [Evidence](../scratchpad/out/awdl-mvp-rehearsal-20261112T190525Z/state.json).
The commands below retain the exact rehearsal procedure. This is the guarded procedure in
[kernel TEST-PLAN](../addons/airdrop/kernel/TEST-PLAN.md). No Mac needed. Review the
backup hashes first. The following changes boot files and reboots; execute only
while watching, not as a continuation of the unattended pass:

```bash
phone 'sh -s' <<'PHONE'
set -eu
p=/opt/awdl-mvp
m=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
test "$(sha256sum "$m" | awk '{print $1}')" = "$(sha256sum "$p/backup/module.ko" | awk '{print $1}')"
if systemctl is-active --quiet airdrop-boot-test-rollback.service; then
    printf 'An existing rollback guard is active; stop and reconcile it.\n'
    exit 1
fi
cp -p "$p/backup/module.ko" "$m.before-airdrop-test"
cp "$p/boot-test-rollback.sh" /usr/local/sbin/airdrop-boot-test-rollback.sh
chmod 755 /usr/local/sbin/airdrop-boot-test-rollback.sh
cp "$p/airdrop-boot-test-rollback.service" /etc/systemd/system/airdrop-boot-test-rollback.service
rm -f /run/airdrop-test-keep
systemctl daemon-reload
systemctl enable airdrop-boot-test-rollback.service
cp -p "$p/wlan_awdl_standalone_0015.stripped.ko" "$m.next"
mv -f "$m.next" "$m"
sha256sum "$m" "$m.before-airdrop-test"
sync
PHONE
# Separate observed decision: candidate and backups reviewed, owner ready.
phone 'reboot'
```

Owner unlocks after boot. Run `refresh_usb`, baseline, and:

```bash
phone 'systemctl is-active airdrop-boot-test-rollback.service'
phone 'od -An -v -tx1 /sys/module/wlan_drv_gen4m_6858/notes/.note.gnu.build-id | tr -d " \n"' \
    | tee "$OBS/candidate-loaded-note.hex"
cat "$CAND/build-id-note.hex"
```

The loaded note must match `build-id-note.hex`, not just the on-disk hash. The
rollback service must be active. **For this rehearsal do not keep the candidate
or stop the timer:** allow the default 300 s to restore the saved file and reboot.
No new monitor/hold command. Owner unlocks again; `refresh_usb`; verify:

```bash
phone 'sha256sum /lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko /opt/awdl-mvp/backup/module.ko'
phone 'od -An -v -tx1 /sys/module/wlan_drv_gen4m_6858/notes/.note.gnu.build-id | tr -d " \n"'
phone 'cat /opt/awdl-mvp/backup/loaded-note.hex'
phone 'journalctl -b -1 --no-pager -u airdrop-boot-test-rollback.service'
```

Expected: automatic recovery reboot, original hash and original loaded note,
normal Wi-Fi restored. FAIL if timer absent, hash/note differs, panic/assert or
Wi-Fi cannot return. Use R3/physical recovery and stop. Record
`E1-R automatic rollback PASS/FAIL __ elapsed __ Wi-Fi __`.

### E1-B — boot candidate for E2–E4, with known-good file restored immediately

**PASS, owner-observed test boot at 21:16–21:17 EET.** Candidate loaded note
matched and Wi-Fi passed 3/3 gateway pings. Stopping the rollback service restored
`b2fc2ab0…` on disk while the `62e41056…` candidate stayed loaded. Guard inactive/
disabled, next-boot hook removed. No hold/injection/monitor experiment has run.
[Evidence](../scratchpad/out/awdl-mvp-testboot-20261112T191622Z/state.json).
The procedure below is retained for reproduction. Only after E1-R passes, repeat its guarded
installation/reboot block. After unlock, `refresh_usb`, verify candidate loaded
note, rollback service active and normal baseline. Then:

```bash
phone 'systemctl stop airdrop-boot-test-rollback.service'
phone 'sha256sum /lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko /opt/awdl-mvp/backup/module.ko'
```

ExecStop restores the original **on disk**, removes the boot hook, and leaves the
candidate **loaded** for testing. Both file hashes must now be original; loaded
note must still be candidate. Never use `keep` in this MVP. Any unexpected reboot
will load the original file. Record `E1-B loaded candidate / disk original PASS/FAIL __`.

## E2 — two bounded five-second radio observations

**Needs phone and Mac; first TX attempt refused during scanning; RX not run.**
Any repeat requires separate owner approval. Baseline first. Keep a second USB terminal on
`dmesg -w` and save its new lines; never clear dmesg. Stop at any new firmware
assert/reset/driver warning. Stop the existing AirDrop consumers so ICS has one
reader, then the owner disconnects the phone in Settings while keeping Wi-Fi on:

```bash
phone 'systemctl stop mediashare-airdropd.service owlyd.service'
phone 'iw dev wlan0 link'
phone '/opt/awdl-mvp/vq wlan0 ce7 5e 03'
```

Expected `Not connected`; old monitor STATUS inactive. If it remains active,
stop and recover; do not stack sessions. Do not stop ConnMan, disable regulatory
rules or script autoconnect changes. Background scanning may make the MVP refuse
with EBUSY or preempt it: record that result instead of forcing admission.

### E2-TX — Mac listens on 44; one public action from wlan0

Mac: Option-click Wi-Fi → Open Wireless Diagnostics; leave its assistant alone,
Window → Sniffer, channel **44**, width **20 MHz**, Start. This takes the Mac's
radio away from normal networking; do not expect Finder/AWDL operation at the
same time. Save the capture when stopping. Use Wireshark or
`tcpdump -r <saved-capture> -e -XX` to inspect it afterwards.

Phone commands, one USB shell block; capture is at most 9 s and the lease is 5 s:

```bash
phone 'sh -s' <<'PHONE'
set -eu
p=/opt/awdl-mvp
cleanup() {
    "$p/vq" wlan0 ce7 5e 05000000000000 || true
    test -z "${reader:-}" || kill "$reader" 2>/dev/null || true
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
"$p/icsdump" -i wlan0 -t 9 -w "$p/E2-TX.pcap" -W "$p/E2-TX.raw" > "$p/E2-TX-rx.log" 2>&1 &
reader=$!
sleep 1
"$p/vq" wlan0 ce7 5e 05012c05008813
sleep 1
ready=$("$p/vq" wlan0 ce7 5e 05020000000000)
printf '%s\n' "$ready"
# Require the exact attr-3 ready/channel prefix; EXIT releases a failed hold.
printf '%s\n' "$ready" | grep -q '1c 00 03 00 01 02 2c' 
mac=$(tr -d ':' < /sys/class/net/wlan0/address)
frame="d0000000ffffffffffff${mac}ffffffffffff000004090017f20800"
"$p/nlframe" tx wlan0 "$frame"
sleep 5
"$p/vq" wlan0 ce7 5e 05020000000000
wait "$reader"
reader=
PHONE
```

The block checks the ready/channel prefix before sending. If it fails, cleanup
releases the hold and no public action is sent. Keep the kernel log visible;
Ctrl-C exits through cleanup too. Status wire bytes include an NLA header
`1c 00 03 00` before the 24-byte payload. Ready is payload `01 02 2c ...`, not
merely netlink `ack: 0`. If not ready, do not send the frame.

Expected Mac capture: one 31-byte public vendor action (plus capture headers/FCS
if present), body `04 09 00 17 f2 08 00`, source equal to **wlan0's** current MAC,
receiver and BSSID broadcast, on 5220 MHz. Broadcast has no ACK; no ACK claim is
part of this MVP. Example display filter: `wlan.sa == 50:56:a8:07:00:4e` (replace
with current MAC). The phone's frame tool success alone is not proof of TX.
After ~5 s query must show inactive, normally reason 2 (lease). Disconnect is
intentional; the Wi-Fi switch should stay on. Stop Mac capture and return its
Wi-Fi to normal. Reconnect the phone and repeat normal baseline without reboot.
Stop/recover: R1, then the single toggle if required, then R3 if necessary.
Record `E2-TX grant __ exact Mac capture __ source MAC __ Wi-Fi returned __ PASS/FAIL __`.

### E2-RX — Mac native AWDL sends; phone receives at least one frame

Only after E2-TX and Wi-Fi recovery pass. Mac Sniffer must be **stopped**. Open
Finder → AirDrop, allow discovery by Everyone for the available timed period, and
keep the Mac awake. `ifconfig awdl0` shows its AWDL MAC; record it. The Mac's
native AirDrop action frames are the receive source; no Mac packet injection is
needed. Owner disconnects the phone again while Wi-Fi stays on, then:

```bash
phone 'sh -s' <<'PHONE'
set -eu
p=/opt/awdl-mvp
cleanup() {
    "$p/vq" wlan0 ce7 5e 05000000000000 || true
    test -z "${reader:-}" || kill "$reader" 2>/dev/null || true
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
"$p/icsdump" -i wlan0 -t 9 -w "$p/E2-RX.pcap" -W "$p/E2-RX.raw" > "$p/E2-RX.log" 2>&1 &
reader=$!
sleep 1
"$p/vq" wlan0 ce7 5e 05012c05008813
sleep 1
"$p/vq" wlan0 ce7 5e 05020000000000
sleep 6
wait "$reader"
reader=
cat "$p/E2-RX.log"
"$p/vq" wlan0 ce7 5e 05020000000000
PHONE
phone 'cat /opt/awdl-mvp/E2-RX.pcap' > "$OBS/E2-RX.pcap"
phone 'cat /opt/awdl-mvp/E2-RX.raw' > "$OBS/E2-RX.raw"
```

Expected: at least one **HOST** full AWDL action frame from the recorded Mac AWDL
MAC, BSSID `00:25:00:ff:94:73`, complete payload beyond 64 bytes. `host_frames>0`
is useful; confirm source and contents in the pcap. Firmware's truncated ICS
snapshots alone do not pass. No receiving frames is an unknown-(a) failure; do
not claim the firmware cannot do it without checking whether a grant occurred.
Phone: Wi-Fi remains on; after capture the lease is inactive. Reconnect and
repeat baseline. Stop condition/recovery: same as E2-TX.
Record `E2-RX granted __ Mac HOST frames __ longest gap __ Wi-Fi return __ PASS/FAIL __`.

## E3 — candidate Probe and standalone start/stop

**First attempt partial; revised candidate needs guarded boot and an approved retry.** Only after E2 passes and normal
Wi-Fi is recovered. Save settings once; use temporary `/run` unit overrides,
never replace `/usr/bin` binaries. Close the Media Share app so it does not
race the observed calls. These steps do restart services, only while watched.

```bash
phone 'sh -s' <<'PHONE'
set -eu
p=/opt/awdl-mvp
systemctl stop mediashare-airdropd.service owlyd.service
mkdir -p "$p/backup" /etc/owly /run/systemd/system/owlyd.service.d /run/systemd/system/mediashare-airdropd.service.d
if test ! -e "$p/backup/radio-saved"; then
    if test -e /etc/owly/radio.toml; then
        cp -p /etc/owly/radio.toml "$p/backup/radio.toml"
    else
        touch "$p/backup/radio-was-absent"
    fi
    touch "$p/backup/radio-saved"
fi
printf '[Service]\nExecStart=\nExecStart=/opt/awdl-mvp/owlyd\n' > /run/systemd/system/owlyd.service.d/awdl-mvp.conf
printf '[Service]\nExecStart=\nExecStart=/opt/awdl-mvp/mediashare-airdropd\n' > /run/systemd/system/mediashare-airdropd.service.d/awdl-mvp.conf
printf 'backend = "mediatek"\nstation = "wlan0"\npresence = "fixed"\n' > /etc/owly/radio.toml
systemctl daemon-reload
systemctl start owlyd.service mediashare-airdropd.service
PHONE
```

Owner disconnects Wi-Fi, leaving it on. Query:

```bash
phone 'busctl --system call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Probe'
```

Expected with Fixed: `associated:false`, `available:false`,
`reasonCode:"not-associated"`, not `wrong-channel`. Then select standalone:

```bash
phone 'systemctl stop mediashare-airdropd.service owlyd.service'
phone 'printf '\''backend = "mediatek"\nstation = "wlan0"\npresence = "standalone"\nchannels = [44, 149, 6]\n'\'' > /etc/owly/radio.toml'
phone 'systemctl start owlyd.service mediashare-airdropd.service'
phone 'busctl --system call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Probe'
phone 'busctl --system call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Start "a{sv}" 2 name s "Jolla MVP" receive b false'
phone '/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000'
phone 'sleep 12; /opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000'
# Inspect before Stop: state must still be 1/2 and grants >=2. Inactive means FAIL,
# even if every shell command returned success. Save this status and kernel log.
phone 'busctl --system call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop'
phone '/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000'
```

Expected Probe available when driver/setup permit; active session survives beyond
6 s because owlyd renews it; returned channel is 44, or permitted fallback 149/6.
Stop while still active must return inactive with reason 1 (user) and remove
awdl0. Revised 0015 allows a disconnected queued SCAN gap below 4000 ms, monitor
off and new injections refused, then reacquires only from fully idle AIS. The
100 ms watchdog checks the independent gap deadline; grant acquisition is bounded
separately to 500 ms. Record state 1 gaps, >=2 grants and return to state 2, not
just a renewed lease counter. A longer scan, join/association, other BSS or
foreign ROC still preempts: record reason 4, not a successful session. An inactive
status at 12 s does not pass renewal or active-session Stop. EBUSY is a safe refusal, not a reason to
force Wi-Fi management changes. Mac need not see the phone in this receive=false
step. Run E3 cleanup below, reconnect phone and repeat baseline. No reboot needed.
Record `E3 Fixed reason __ standalone Probe __ lease renewal __ stop __ PASS/FAIL __`.

### E3 cleanup (also use after E4 or any userspace failure)

```bash
phone 'sh -s' <<'PHONE'
p=/opt/awdl-mvp
busctl --system call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop || true
systemctl stop mediashare-airdropd.service owlyd.service
"$p/vq" wlan0 ce7 5e 05000000000000 || true
"$p/vq" wlan0 ce7 5e 05020000000000 || true
if test -e "$p/backup/radio.toml"; then
    cp -p "$p/backup/radio.toml" /etc/owly/radio.toml
elif test -e "$p/backup/radio-was-absent"; then
    rm -f /etc/owly/radio.toml
fi
rm -f /run/systemd/system/owlyd.service.d/awdl-mvp.conf
rm -f /run/systemd/system/mediashare-airdropd.service.d/awdl-mvp.conf
systemctl daemon-reload
if grep -qx active "$p/backup/owlyd-was-active"; then systemctl start owlyd.service; fi
if grep -qx active "$p/backup/addon-was-active"; then systemctl start mediashare-airdropd.service; fi
PHONE
```

Owner reconnects Wi-Fi; baseline must pass. The app's existing services/config and
identity remain the recovery target. Do not delete identity or saved files.

## E4 — one AirDrop discovery with the Mac (last radio gate)

**Needs phone and Mac; not run.** Take baseline, repeat E3's temporary candidate
setup, select standalone, disconnect the phone, start the candidate services.
Mac normal Wi-Fi on, Sniffer off, Finder AirDrop open, Everyone timed discovery,
awake and nearby. No file transfer or acceptance.

```bash
phone 'busctl --system call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Start "a{sv}" 3 name s "Jolla MVP" receive b true saveDir s "/home/defaultuser/Downloads"'
phone 'busctl --system call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Probe'
phone 'journalctl -b --no-pager -n 150 -u owlyd.service -u mediashare-airdropd.service'
phone '/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000'
```

Allow up to 30 s. Expected on Mac: one Jolla MVP entry. Phone/service logs should
show a valid Mac AWDL peer and discovery, not only an unvalidated action frame.
This is a discovery result, not transfer, ACK or speed validation. Stop if peers
churn, the hold is preempted, or new firmware diagnostics appear; do not send a
file to see whether that repairs discovery. Run E3 cleanup, reconnect and baseline.
Record `E4 Mac sees Jolla __ valid Mac peer __ discovery time __ baseline __ PASS/FAIL __`.

## S1 — FIFO revision, 60 s presence (two observed runs)

First run: radio/renewal PASS, 10 grants, max gap 3028 ms; visual observation
unconfirmed after owner correction. Requested repeat: radio PASS, 9 grants,
max gap 3016 ms; owner observed JollaPhone2026 stay visible, TLS/Discover recorded.
Each ended with user Stop reason1, restored services/config and Wi-Fi 3/3.
Evidence folders: `awdl-fifo-s1-20261112T210038Z` and
`awdl-fifo-s1-20261112T210345Z`. Label attribution is unconfirmed; observe the
phone's configured name as well as the requested test name. Instructions below
are retained for separately approved reproduction, not another automatic run.

**PC model/build verified; needs phone and Mac.** Requires separate approval
after FIFO staging and guarded boot verify build ID
`c5cd31a688004719420b44f8d9b416d9eff8c208`, original on disk and normal baseline.
Use E3's temporary candidate service setup, Fixed Probe and standalone selection
through standalone Probe. In place of E3's Start/12 s/Stop block, use the block
below. Phone: app closed, disconnected, Wi-Fi on, Settings closed. Mac: awake,
Finder AirDrop open, Everyone allowed, sniffer stopped. No file transfers. iPad
is optional; do not count its discovery without a separate observation.

```bash
set -o pipefail
phone 'dmesg' > "$OBS/S1-kernel-before.txt"
phone 'sh -s' <<'PHONE' | tee "$OBS/S1-session.txt"
set -eu
p=/opt/awdl-mvp
cleanup() {
    set +e
    busctl --system --timeout=15 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop
    systemctl stop mediashare-airdropd.service owlyd.service
    "$p/vq" wlan0 ce7 5e 05000000000000
    "$p/vq" wlan0 ce7 5e 05020000000000
    if test -e "$p/backup/radio.toml"; then cp -p "$p/backup/radio.toml" /etc/owly/radio.toml
    elif test -e "$p/backup/radio-was-absent"; then rm -f /etc/owly/radio.toml; fi
    rm -f /run/systemd/system/owlyd.service.d/awdl-mvp.conf /run/systemd/system/mediashare-airdropd.service.d/awdl-mvp.conf
    systemctl daemon-reload
    if grep -qx active "$p/backup/owlyd-was-active"; then systemctl start owlyd.service; fi
    if grep -qx active "$p/backup/addon-was-active"; then systemctl start mediashare-airdropd.service; fi
    systemctl is-active owlyd.service mediashare-airdropd.service
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP
iw dev wlan0 link | grep -q 'Not connected'
fatal() { dmesg | grep -Eiq '(^|[^[:alnum:]_])BUG:|Kernel panic|FW.{0,60}assert|firmware.{0,60}assert|disagrees about version|Unknown symbol'; }
if fatal; then exit 70; fi
date -u
busctl --system --timeout=20 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Start 'a{sv}' 2 name s 'Jolla MVP' receive b false
elapsed=0
while test "$elapsed" -lt 60; do
    sleep 2
    elapsed=$((elapsed + 2))
    if fatal; then exit 71; fi
    printf 'STATUS_T%s\n' "$elapsed"
    status=$("$p/vq" wlan0 ce7 5e 05020000000000)
    printf '%s\n' "$status"
    printf '%s\n' "$status" | grep -Eq '1c 00 03 00 01 0[12] 2c'
done
busctl --system --timeout=15 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop
"$p/vq" wlan0 ce7 5e 05020000000000
ip -o link show
date -u
PHONE
phone 'dmesg' > "$OBS/S1-kernel-after.txt"
phone 'journalctl -b -u owlyd.service -u mediashare-airdropd.service --since "3 minutes ago" --no-pager -o short-iso' > "$OBS/S1-journal.txt"
```

Expected: AIS serves each current scan, then the queued private ROC ahead of
later scans. State may be pending (1) during gaps but returns ready (2); the same
MAC/channel and renewed lease remain active across all samples. Require multiple
reacquisitions (expect at least six grants), fresh valid Mac peer/discovery logs,
and final user Stop reason 1 with awdl0 removed. Mac: record when Jolla MVP appears
and whether it remains visible, while treating UI caching as insufficient alone.
No hardware ACK, transfer or throughput conclusion follows.

Stop on any inactive sample, foreign ownership/association, new firmware assert/
reset/driver warning, or failed normal Wi-Fi return. The unchanged gap/lease
watchdogs still apply; several scans already ahead can exhaust the bound. Do not
increase the bound, change regulatory settings or suppress scans to force PASS.
Cleanup above restores original config/services; owner reconnects in Settings,
then repeats the normal baseline. Use R1–R3 if needed; a recovery reboot requires
owner approval. Record `S1 60 s active __ grants __ max gap __ Mac visible __
Stop reason1 __ Wi-Fi restored __ PASS/FAIL __`. Then separately approve final
original-driver boot verification again; do not leave a candidate installed.

## Final recovery and rollback verification

**PASS, owner-approved final original-driver reboot.** Original loaded note/hash,
original services and 3/3 gateway replies verified; evidence:
`scratchpad/out/awdl-original-final-20261112T203512Z`. Procedure retained below.
After E3 cleanup, verify the installed module
file still equals `/opt/awdl-mvp/backup/module.ko`, boot hook is disabled/removed,
and settings/services are original. With the owner ready, reboot once. Rerun
`refresh_usb`, compare loaded note with `backup/loaded-note.hex`, and run baseline.
Expected: original module loaded, ordinary Wi-Fi works, original app services
restored if originally active. This plus E1-R tests actual automatic and final
rollback; comparing a file hash alone is insufficient.
Record `FINAL original loaded __ config restored __ Wi-Fi __ PASS/FAIL __`.

## Next-phase0014 visits: PC review only

See [the connected off-channel plan](airdrop-connected-offchannel-test-plan.md).
The source audit reproduced a false-home cancellation path after repeated
failures. PC remediation0016 and collector/decoder targets are now built and
host-checked in `scratchpad/out/awdl-offchannel-recovery-20261113`; no phone
access or deployment occurred. An executable one-shot controller and explicit
staging/guarded-boot approval still gate a visit; physical return/RX/TX remain
unverified. Current standalone setup is unchanged. No existing approval carries over.

## Recorded results and pending checks

**Current phone:** permanently installed FIFO kernel `7ddcaaff…`, tested
standalone programs/configuration, services enabled/active, normal Wi-Fi verified.
The new auto-mode pair is built and host-checked, **not deployed or tested on the
phone**. After reviewing the plan, the owner approved A1+A2. Their first attempt and
restoration are recorded below; no second attempt has been authorized.
Earlier original-driver rollback results below are historical, not current state.

| Gate / revision | Result | What was established | Evidence |
|---|---|---|---|
| FIFO build/version/import checks | PASS on PC | Correct vermagic; both 390-entry version tables have 0 mismatches; 404 imports vs 404 stock, 0 new | scratchpad/out/awdl-0015-fifo-regrant-20261112/verification.log |
| Kernel validators and FIFO recovery model | PASS on PC | ASan/UBSan, 300000 validator payloads, repeated scan/regrant simulation and failure/deadline checks; model does not replace firmware tests | same bundle: host-tests.log, patch-replay.log; regression-before.log is the expected old-source failure |
| Original standalone Rust/add-on builds | PASS on PC | Tests and static AArch64 builds; later device observations are listed separately | scratchpad/out/awdl-0015-fifo-regrant-20261112 build/test logs |
| E0 connected inventory | RECORDED | Phone connected on channel 36; read-only iw/reg/interface/status evidence | scratchpad/out/awdl-mvp-e0-current |
| Full E0 disconnected / Wi-Fi-off inventory | NOT RUN in this observed sequence | Disconnected link/status was recorded during E2–S1, but the complete state-by-state inventory was not collected | No complete inventory result; do not substitute the connected E0 output |
| E1 initial staging/backups | PASS | Bundle/backups verified; installed driver unchanged at staging | scratchpad/out/awdl-mvp-stage-20261112T185828Z |
| E1-R automatic rollback rehearsal | PASS | Candidate booted; automatic original restore/reboot; original loaded identity and normal Wi-Fi 3/3 | scratchpad/out/awdl-mvp-rehearsal-20261112T190525Z |
| E1-B first candidate boot | PASS | Candidate loaded, original restored on disk; normal Wi-Fi 3/3 | scratchpad/out/awdl-mvp-testboot-20261112T191622Z |
| E2-TX first attempt | SAFE REFUSAL | EBUSY during an AIS scan; no frame submitted; cleanup and recovery verified | scratchpad/out/awdl-mvp-e2-20261112T192010Z |
| E2-TX approved retry | PASS | Exact broadcast public action from wlan0 MAC captured on channel 44; lease expired; recovery 3/3 | scratchpad/out/awdl-mvp-e2-retry-20261112T193104Z; owner-supplied Mac packet 10272 details/bytes |
| E2-RX complete Mac frame | PASS | Fresh full 1124-byte Mac AWDL frames received during disconnected hold; two pre-hold records excluded; recovery 3/3 | scratchpad/out/awdl-mvp-e2-rx-20261112T194628Z |
| E3 first candidate | PARTIAL | Probes/start worked; first grant preempted by scan; sustained renewal/active Stop not passed; recovery repeat 5/5 after initial 1/3 | scratchpad/out/awdl-mvp-e3-20261112T194940Z |
| Scan-gap revision staging/boot | PASS | Loaded identity, backups and normal Wi-Fi 3/3 verified | scratchpad/out/awdl-scan-gap-stage-20261112T202441Z; awdl-scan-gap-testboot-20261112T202512Z |
| Scan-gap revision E3 | PASS | Recovered one 3032 ms scan gap; second grant; ready at T12; user Stop reason1; awdl0 removed; recovery 3/3 | scratchpad/out/awdl-scan-gap-e3-20261112T203009Z |
| Scan-gap revision E4 | DISCOVERY PASS; STABILITY FAIL | Mac visibility and TLS/Discover HTTP200; 30 s target failed at T16 after consecutive scans; recovery 3/3 | scratchpad/out/awdl-scan-gap-e4-20261112T203158Z |
| Original-driver rollback after scan-gap tests | PASS, historical | Original loaded identity/hash, original services, normal Wi-Fi 3/3 | scratchpad/out/awdl-original-final-20261112T203512Z |
| FIFO staging/guarded boot | PASS | 34 hashes, loaded identity, normal Wi-Fi 3/3; original temporarily restored on disk during testing | scratchpad/out/awdl-fifo-stage-20261112T205515Z; awdl-fifo-testboot-20261112T205541Z |
| S1 first FIFO 60 s run | RADIO PASS; VISUAL UNCONFIRMED | 30 active samples, 10 grants, max gap 3028 ms; clean Stop; recovery 3/3; Mac observation was corrected/missed | scratchpad/out/awdl-fifo-s1-20261112T210038Z |
| S1 owner-requested repeat | PASS for observed 60 s | 30 active samples, 9 grants, max gap 3016 ms; final scan gap still active; user Stop reason1; recovery 3/3; JollaPhone2026 stayed visible and fresh TLS/Discover recorded | scratchpad/out/awdl-fifo-s1-20261112T210345Z |
| Original-driver rollback after FIFO tests | PASS, historical | Original loaded identity/hash, original services, normal Wi-Fi 3/3 | scratchpad/out/awdl-original-final-20261112T210909Z |
| Later owner-approved permanent FIFO install | PASS; CURRENT INSTALL | FIFO loaded and retained on disk; matching programs installed; standalone configured; services enabled/active; normal Wi-Fi 3/3; original backups retained | scratchpad/out/awdl-fifo-permanent-20261112T211959Z; airdrop-permanent-install.md |
| Owner's subsequent file-transfer check | REPORTED WORKING | Owner said transfer seemed to work; no direction/size/integrity/completion evidence collected, and no independent transfer PASS claimed | Conversation observation; owner declined additional detail collection |
| New auto-mode selection/API tests and builds | PASS on PC ONLY | 50 radio unit tests, daemon/API/integration tests, 11 add-on tests; static AArch64 pair and exact patch replay | scratchpad/out/awdl-auto-presence-20261112/verification.log and build/test logs |
| A0/A1 first auto follow-up | CHECKED / STAGING PASS | Router channel36, idle radio, unchanged FIFO identity, original program hashes and pre-test gateway3/3; 14 candidate hashes passed; paired auto programs staged/started through temporary overrides | scratchpad/out/awdl-auto-a0-20261112T214958Z; awdl-auto-a1a2-20261112T215246Z |
| A2 first connected attempt | MODE/DISCOVERY PASS; STRICT NETWORK GATE FAIL | Auto selected Fixed ch36; legacy monitor active there; same router association; op5 inactive; fresh TLS/Discover HTTP200; first sharing gateway batch 2/3, abort after one sample instead of 60s | scratchpad/out/awdl-auto-a1a2-20261112T215246Z |
| A2c cleanup candidate build/checks | PASS on PC ONLY | 53 radio unit tests plus integrations; daemon/API and11 add-on tests; 3 cleanup paths; exact patch replay; static AArch64 pair; controller8 gateway/5 filter cases;17 manifest entries | scratchpad/out/awdl-auto-cleanup-20261113 |
| A2b approved diagnostic retry | INCONCLUSIVE; SAFETY STOP | First state sample caught stock command/RX warnings; no sharing ping batch or 60s observation; baseline3/3 plus23 duplicates before candidate start; no captured firmware assert | scratchpad/out/awdl-auto-a2b-20261112T220056Z |
| A2c approved cleanup trial | DISCOVERY / CLEANUP PATH VERIFIED; 60s INCOMPLETE | Fixed ch36, fresh Mac TLS/Discover200; baseline3/3, sharing2/3; idle at~11s with explicit lease release; app-close correlation untraced; ICS OFF commands/ret0 logged; post-Stop preexisting-signature HAL error recurred | scratchpad/out/awdl-auto-a2c-20261112T221506Z |
| A2c app-closed approved repeat | SAFETY STOP ~19s; NORMAL WI-FI RECOVERED | App guard passed, same router ch36, fresh Mac Discover200, sharing6/6, timer warning stopped trial; HAL error recurred in cleanup; original pair/config/kernel restored and recovery3/3 | scratchpad/out/awdl-auto-a2c-20261112T222117Z |
| A2c timer-policy approved retry | PREFLIGHT STOP; NO RADIO SESSION | Baseline3/3 but HAL signature recurred twice; permanent setup unchanged; subsequent archived-original-driver comparison confirms same signature predates candidate | scratchpad/out/awdl-auto-a2c-20261112T222424Z |
| A2d baseline-aware approved diagnostic | DISCOVERY / SAMPLED CONNECTIVITY PASS; 60s INCOMPLETE | Owner saw persistent visibility, repeated Mac Discover, radio up20 samples with same router; sharing12/12; scan-fallback warning stopped at~56s; one outbound Discover timeout/recovery; working setup restored and gateway3/3 | scratchpad/out/awdl-auto-a2c-20261112T222703Z |
| A2e full connected60s check | PASS, BOUNDED VISIBILITY / SAMPLED NETWORK | Owner saw persistent visibility;21 up samples same router ch36; sharing15/15, before/after3/3; monitor/op5 off, awdl0 removed, original working pair/config restored; two outgoing Discover timeouts retained as limitation | scratchpad/out/awdl-auto-a2c-20261112T223147Z |
| A3 first auto-standalone attempt | STARTUP / OWNERSHIP PASS; SUSTAINED CHECK INCOMPLETE | Correct probes/managed monitor;44/149 EBUSY then allowed6 ready;44-only test stopped immediately; original pair/config restored, owner reconnected and gateway3/3 | scratchpad/out/awdl-auto-a3-20261112T223831Z |
| A3 corrected-channel approved retry | PARTIAL DISCOVERY / RADIO; STOP ~8s | Channel44/managed monitor, four up samples and fresh Mac/second-peer Discover; empty-match scheduled-scan request stopped strict gate; original setup restored, user reconnected and gateway3/3 | scratchpad/out/awdl-auto-a3-20261112T224312Z |
| A3 empty-match-policy attempt | PREFLIGHT REFUSAL; NO SESSION | Phone was associated on router ch36 despite readiness reply; controller stopped before setup, working configuration unchanged; same approved trial pending disconnected readiness | scratchpad/out/awdl-auto-a3-20261112T224545Z |
| A3 approved empty-match-policy run | PARTIAL DISCOVERY / SCAN RECOVERY; STOP ~10s | Channel44, five up samples, second grant and max gap2880ms; fresh peer Discover; BAR/no-peer warning stopped gate; working setup restored and owner recovery3/3 | scratchpad/out/awdl-auto-a3-20261112T224645Z |
| A3 reviewed-warning run, morning | STARTUP FAIL; SAME-SCAN EBUSY | No lease; all channel attempts inside same AIS scan; working setup restored and owner recovery3/3; bounded initial-busy retry prepared on PC, not yet tested on phone | scratchpad/out/awdl-auto-a3-20261113T071417Z |
| 0022 initial-busy retry | PASS ON PC ONLY; PHONE NOT RUN | 56 radio units, integrations/daemon and11 add-on tests; three retry/error/budget cases; static pair, exact patch replay,19 bundle hashes; same kernel, new temporary stage requires approval | scratchpad/out/awdl-auto-start-retry-20261113 |
| 0022 A3 full60s radio/Stop | PASS RADIO / PROTOCOL / RECOVERY; VISUAL UNCONFIRMED | 24 up samples on44,8 grants, max gap3032ms, managed monitor, fresh Mac Discover, Stop reason1/awdl0 removed; original setup restored, owner reconnect3/3; owner missed visual observation; initial busy branch not exercised | scratchpad/out/awdl-auto-a3-20261113T073628Z |
| 0022 A4 first reconnected attempt | ROLE / DISCOVERY PASS;60s INCOMPLETE | Fixed36 after standalone, same router and op5 inactive; fresh Mac Discover; baseline/sharing/recovery3/3; segmented-capture skips stopped at~13s; header router-bound from other station; working setup restored | scratchpad/out/awdl-auto-a4-20261113T080406Z |
| 0022 A4 full60s retry | NETWORK / RECOVERY PASS; VISIBILITY FAIL | Same router36,21 up samples,15/15 probes and clean restoration; owner saw disappearance, four Mac peer removals/re-additions; no permanent auto pass | scratchpad/out/awdl-auto-a4-20261113T080827Z |
| 0022 A4 final authorized repeat | OBSERVED VISIBILITY / NETWORK / RECOVERY PASS; RELIABILITY UNRESOLVED | Full60s on36, owner stayed-visible,15/15 probes and clean restoration; four peer expirations/two Discover timeouts remain, earlier failed visibility retained; testing stopped | scratchpad/out/awdl-auto-a4-20261113T081225Z |
| A-R after A2c | PASS | Permanent pair/config restored, services active, unchanged FIFO identity, same router ch36 and gateway3/3 without duplicates; no reboot | same folder: session.txt/state.json |
| A-R after A2b | PASS | Permanent programs/config restored, same router ch36, gateway3/3 with no duplicates in that batch, FIFO identity unchanged | same folder: session.txt/kernel-after.txt |
| A-R after first A2 | PASS | Candidate services stopped, own overrides removed, permanent /usr/bin pair and standalone config restored, FIFO hash unchanged, gateway3/3 | same folder: session.txt and state.json |


### Auto-mode checks awaiting review/approval

Completed A1/A2 subchecks are recorded above. Remaining stages below are **not
completed results**. A2e completed a bounded60s connected visibility/sampled-network check.
Earlier strict/incomplete attempts remain recorded; wider reliability is unproven.

| Gate | Status | Evidence still required |
|---|---|---|
| A0 fresh auto-follow-up baseline | PREREQUISITES CHECKED; INVENTORY PARTIAL | Loaded/installed FIFO identity, connected link/route, idle radio and gateway3/3 recorded; full fresh regulatory inventory was not included in this controller |
| A1 temporary paired staging/auto config | PASS, temporary | 14 hashes; staged pair active; Fixed ch36/associated true/available true; working permanent config subsequently restored |
| A2 connected-router coexistence | ATTEMPTED; 60 s GATE NOT PASSED | First sharing ping batch2/3 caused early abort; association unchanged and fresh discovery succeeded; do not infer 60s reliability |
| A2b diagnostic retry | ATTEMPTED; INCONCLUSIVE | Early warning stop before sharing ping; baseline duplicate replies recorded; requires new approval to repeat |
| A2c capture-cleanup candidate | TWO ATTEMPTS; 60s INCOMPLETE | App-closed repeat stayed up until timer-warning safety stop; sharing6/6; recurring HAL error remains unresolved; no repeat under changed policy authorized |
| A2d baseline-aware diagnostic | ATTEMPTED; ~56s OBSERVED | Visibility and12/12 sampled gateway replies passed; scan-warning stop kept full60s gate incomplete; another trial needs approval |
| A2e connected observation | PASS, BOUNDED | Full60s, visibility, sampled15/15, same router and clean restoration; two outgoing Discover timeouts, no file-transfer/performance claim |
| A3 auto-selected standalone | PASS ON0022; VISUAL UNCONFIRMED | Full60s44/scan recovery, managed ownership, fresh protocol discovery, clean Stop and reconnected3/3; owner missed Finder observation; busy-retry branch host-only |
| A4 reconnected Fixed selection | MIXED VISIBILITY; NETWORK/RECOVERY PASS | Earlier disappeared, final stayed visible; both15/15 on36, but four peer expirations persist and last run had two Discover timeouts; no reliable-connected-mode pass |
| A-R auto-test restoration | PASS after A2, A2b and A2c | Permanent setup restored, services active, expected hashes and gateway3/3; required again after each future test |
| A5 permanent auto upgrade | NOT RUN; NOT AUTHORIZED | Preserve working standalone; connected36 intermittent. Any experimental deployment requires explicit informed approval and retained rollback |
| Hardware unicast ACK | UNTESTED | Independent ACK/retry evidence; discovery or a reported transfer does not isolate this mechanism |
| Longer-session / broader-router reliability | UNTESTED | Separately approved longer runs and additional router/channel observations; two 60 s runs are not universal coverage |

For each new radio result retain UTC timestamps, loaded/installed identity,
Wi-Fi state/BSSID/channel before/during/after, peer MAC, driver status/stop reason,
grants/gaps, fresh protocol/capture evidence and the recovery outcome. Fill only
what was observed; pending checks stay NOT RUN rather than being inferred PASS.
