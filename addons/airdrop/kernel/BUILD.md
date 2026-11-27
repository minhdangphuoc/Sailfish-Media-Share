# Building the patched gen4m module — build kit assembled (Phase 0 resolved)

**0027 activation PASS, 16 November 18:15 EET:** loaded/disk identity match, all AWDL roles off, original programs/config unchanged, normal router Wi-Fi 3/3. Disconnect-cleanup behavior remains untested and requires separate approval. [Activation evidence and next gate](../../../docs/airdrop-idle-monitor-cleanup-0027.md).

**0027 PC candidate built:** idle/disconnected op6 cleanup regression passes; zero new imports or recorded CRC differences, inherited 15-entry coverage gap unchanged. Not installed. [Details and gates](../../../docs/airdrop-idle-monitor-cleanup-0027.md).

**0026 activation/query PASS:** installed/loaded identity, original idle
services and router36 Wi-Fi3/3 verified (5–9ms). Two live queries agree:
global/HT/VHT/HE aggregation flags1; EHT absent. This verifies the baseline for
the prepared temporary aggregation control. No setting changed and no new radio
trial ran. The comparison's17 PC checks pass; separate approval is required for
its flag change, two reconnects and90s independent recovery.
[Plan and evidence](../../../docs/airdrop-rx-amsdu-control.md).

Earlier notices below are historical checkpoints.


**Latest0024 activation PASS:** installed/loaded identities and original idle
services verified; router36 gateway3/3. Two empty-list INFO records observed;
no radio trial.0024 retained. Pending-timer WARN unchanged; packet loss/latency
still unresolved. A fresh short RX-only trace experiment requires approval.
[Evidence](../../../docs/airdrop-segmented-rx-audit-20261114.md#0024-activation--pass-empty-root-classification-observed).
Earlier status notices below are historical checkpoints.


**Current0024 PC candidate:** classify a stale empty-list root expiry as INFO;
retain pending-timer WARN and all scheduling/flags.1440 old/new state cases
match; existing RX/wake checks pass. Same ABI gap:15 missing entries, zero
recorded CRC mismatches or new imports.0023 remains installed/loaded; the retry
stopped on a baseline warning before monitoring.0024 installation/reboot and
later radio trial require separate approval; no automatic rollback.
Bundle: `scratchpad/out/awdl-empty-timer-0024-20261114`.
[Evidence](../../../docs/airdrop-segmented-rx-audit-20261114.md#0023-receive-only-retry--baseline-warning-repeated0024-pc-candidate).
Earlier status notices below are historical checkpoints.


**Latest0023 activation PASS:** installed/loaded identity and original idle
services verified; router36 Wi-Fi3/3.0023 stays installed; diagnostic radio trial
remains unrun and separately gated. Earlier status notices below are historical.
[Evidence](../../../docs/airdrop-segmented-rx-audit-20261114.md#0023-activation--pass-receive-trace-still-untested).


**Current0023 PC build:** bounded numbered-test-packet RX trace, gated by the
existing default-off op6 lease. Observation only; no loss fix or packet-path
policy change.2282 observer/parser checks,5 decoder tests and existing regression
checks pass. Expected vermagic,404 stock-matching imports, zero new imports or
recorded CRC mismatches; the same15 unversioned imports remain.0022 is installed
and loaded;0023 has not been staged or installed. Bundle and deployment checks:
`scratchpad/out/awdl-probe-trace-0023-20261114`.
[Current evidence and limits](../../../docs/airdrop-segmented-rx-audit-20261114.md#candidate0023--bounded-packet-specific-observation-pc-verified-only).
Earlier build notices below are historical checkpoints.


**0022 prepared after continued investigation:** confirm wake ownership
before classifying a retry as recovered INFO or failed ERROR.2640 actual-source
simulation checks preserve register traces, delays and return values; existing
receive checks pass. Zero new imports/recorded CRC mismatches, same15 missing
version entries.0021 remains installed/loaded. Startup bursts coincide with ARP
completion; the reason for delayed ARP remains unproven. No new phone action.
[Evidence, solution and limits](../../../docs/airdrop-segmented-rx-audit-20261114.md#continued-investigation-arp-startup-timing-and-candidate0022).

**Newer candidate0021 built on the PC:** guard partial-aggregate recovery
against ordinary packets, new beginnings and completed aggregates;311 recovery
checks and existing disposition/observer checks pass. Zero new imports or
recorded CRC mismatches; the existing15-entry coverage gap remains. No phone
installation or reboot. Forward-only fixes requested; the proposed0018 control
reboot is superseded. Startup response loss remains unresolved.
[Candidate and limits](../../../docs/airdrop-segmented-rx-audit-20261114.md#forward-candidate0021--partial-aggregate-recovery-guard).

**0019 PC-built drop-disposition correction:** actual-source regression fails on
0018 and passes28/28 after three NULL-destination assignments. Module built with
zero recorded CRC mismatches and zero new imports; the15 already-unversioned
imports in0018 remain an explicitly incomplete coverage check. Guarded boot
passed;0019 loaded,0018 restored on disk, normal Wi-Fi3/3. Radio fix unverified. [Candidate, evidence and guarded-boot proposal](../../../docs/airdrop-rx-disposition-0019-20261114.md).

**Current PC-only0018 diagnostic candidate:** built after0017; at most32 metadata
samples and begin/end counters observe the receive-warning branch only while
op6 owns the role. Packet disposition/reorder and the warning remain intact.
Host tests, exact replay, expected vermagic, both390-entry CRC tables0 mismatches,
imports404/404 stock with zero new imports all pass. No phone access/staging.
Next gate is an approved guarded boot only, then a separately approved diagnostic
radio test; connected stability remains unproven.
[Diagnostic contract and guarded-boot runbook](../../../docs/airdrop-rx-diagnostic-test-plan.md).

## 0017 associated RF preservation — PC-verified candidate

Apply `0017-gen4m-awdl-preserve-station-rf.patch` after the FIFO0015/0016
baseline in an isolated tree. Built tree `/tmp/gen4m-awdl-preserve-rf` uses the
same kit/settings below; exact patch replay reproduces the built vendor source.
Bundle `scratchpad/out/awdl-preserve-rf-0017-20261113/` contains verification,
build/test logs and a manifest. Expected vermagic, both390-entry CRC tables
zero mismatches/absent,404 imports vs404 stock/zero new. Module SHA256
`7114034b9cec1ab18cc972719acc411345b85eb97ae1a0fa9f099b2162a67675`,
build ID `b8daff2be6415ab8fbe5475190210d39792e5a90`.
ASan/UBSan RF/session, existing off-channel/FIFO and baseline tests pass.
No device access or deployment. Default-off op6 supports stable connected
5GHz/80MHz only; firmware behavior and RF benefit remain unverified.
See [the current gated runbook](../../../docs/airdrop-preserve-rf-test-plan.md).


## PC-only0016 off-channel recovery candidate (2026-11-13)

Bundle: `scratchpad/out/awdl-offchannel-recovery-20261113/`. Apply FIFO0015 then
`0016-gen4m-awdl-offchannel-cancel-recovery.patch` in an isolated tree; keep the
installed source/artifacts untouched. Built at `/tmp/gen4m-awdl-offchan-recovery`
using the same kit and stable gendwarfksyms/module SCM settings.
Module SHA256 `b107d306a69f359c04230df66ca39ac9e3bd2e8214aaa1d83423d9e3ca412c55`,
build ID `8788487bc6fc0064ebdcc61af6cbf511d7cec598`; expected vermagic, both390-entry
CRC tables0 mismatches/0 absent,404 imports versus stock404/zero new. Exact
replay matches both changed source files; existing modpost dependency warnings
retained, no touched-file compiler warnings. Old cancel counterexample fails,
new passes; actual-source recovery and existing0015 host tests pass ASan/UBSan
with leak checking disabled under host tracing. No device access or deployment.

New tools: static AArch64 `awdl-visit-capture`, bounded1–30s/exclusive-use raw
collector with OFF-before-close; PC `decode-awdl-visit.py` for0xa004/0xa005.
`0xa005` has no producer identity and is shared with standalone. Source/tests,
verification and manifest are bundled. See
[the gated visit plan](../../../docs/airdrop-connected-offchannel-test-plan.md).
No one-shot controller, firmware-return result or application scheduler exists
yet. Device staging/guarded boot and each experiment require separate approval.


## Current post-E4 FIFO revision — two 60 s radio sessions observed

Owner subsequently requested persistent installation. Approved guarded reboot
verified this FIFO module loaded and retained on disk, matching bundled programs
installed in /usr/bin, services enabled/active and normal Wi-Fi 3/3. Standalone
configuration persists; original backups retained. See
`docs/airdrop-permanent-install.md` for current state and rollback. Temporary
restore results below predate that explicit permanent-install request.

Subsequent approved guarded boot and two S1 runs passed: 10/9 grants across
60 s, max gaps 3028/3016 ms, clean Stop and Wi-Fi recovery 3/3 each. Mac visual
observation on repeat was JollaPhone2026, with fresh TLS/Discover in logs; requested
Jolla MVP name attribution remains unverified. Approved final reboot verified
the original driver loaded, original services active and Wi-Fi 3/3; FIFO candidate
is no longer loaded. Current results are in the ADR; bundles retain build-time
status headers and hashes.

0015 queues one private ROC behind the active scan using the stock AIS FIFO;
it preserves earlier requests, avoids the transient-IDLE watchdog race and
does not extend the 4000 ms gap limit. A state-entry hook starts the separate
500 ms grant timeout when the request is serviced. Default-off behavior, TX
guard and recovery safeguards remain. No userspace changes were needed.

Bundle: `/home/minhdang/Work/jolla-media-share/scratchpad/out/awdl-0015-fifo-regrant-20261112/`.
Module SHA256 `7ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c`;
build ID `c5cd31a688004719420b44f8d9b416d9eff8c208`.
Built in `/tmp/gen4m-awdl-scanqueue`, same kit/settings. Expected vermagic,
both version tables 390 entries/zero mismatches, imports 404 vs 404 stock/zero new;
no changed-file compiler warnings. Fuzz=0 replay reproduces all three sources.
ASan/UBSan includes a harness of extracted driver functions with simulated AIS/CNM:
the E4 race fails on old source, passes on FIFO source; repeated cycles, deadlines,
ownership loss, allocation/cleanup failure and clock wrap pass. On-device
presence evidence is limited to the observed runs above; longer sessions, unicast ACK
and transfer remain unverified. Prior bundles below are unchanged.

## Post-E3 revision: bounded scan gaps, observed results

The build below subsequently passed guarded boot, Probe/start, one scan-gap
recovery and active Stop. Mac AirDrop discovery was confirmed with TLS/Discover
HTTP200; the 30 s presence target failed at 16 s after consecutive scans. Final
rollback verified the original driver loaded and Wi-Fi 3/3. Full evidence is in
`docs/airdrop-kernel-awdl-adr.md`; immutable bundle docs/logs describe build time.

Current 0015 includes a disconnected SCAN wait bounded independently to 4000 ms
and refuses new raw injections during scan/re-grant gaps. Other owners and
association still preempt; no ConnMan or regulatory changes. Default-off legacy
behavior is preserved. Firmware commands already queued are not recalled by the
submission guard. Original E2-tested bundle below is preserved unchanged.

New bundle:
`/home/minhdang/Work/jolla-media-share/scratchpad/out/awdl-0015-scan-gap-20261112/`.
Module SHA256 `82975e48da9d821b1ab00a62902d152706683400748a22d6787377a7486c4aec`;
loaded build ID `0b2a21d33a4904fc075c281809ae3e040d25f487`.
Built in `/tmp/gen4m-awdl-scanresume` with the same kit/settings. Expected
vermagic, both 390-entry CRC tables have zero mismatches, 404 imports versus
404 stock and zero new imports; no changed-file compiler warnings. Helper
ASan/UBSan passes, including 64 scan ownership cases, 4000 ms boundary and 16 TX
states. Reversal of the previously replayed 0015 followed by fuzz=0 dry-run/apply
reproduces all three built sources exactly. New userspace build is unnecessary;
unchanged first-bundle userspace and its test logs are included. Follow the
current observed runbook for separately approved future experiments; do not infer
long-session stability or ACK behavior from host tests or discovery.

## First Round 1 standalone MVP — historical build snapshot

Artifacts and logs: `/home/minhdang/Work/airdrop-work/out/kernel-next-standalone-mvp/`.
Module `wlan_awdl_standalone_0015.stripped.ko`, SHA256
`8bb88edc532e4e8aa2118e86e7be55e091c71858abf2536cb75b823d5827fa7e`.
Apply 0001–0014, the packet-cookie build fix, then
`0015-gen4m-awdl-standalone-session.patch`. Pristine dry-run/apply with fuzz=0
reproduces the built sources exactly. New vendor 94 op 5 only: idle-station
channel hold/monitor/lease/query/stop. No AP, ACK, aggregation or slot scheduler.

The observed runbook is `docs/airdrop-no-network-test-plan.md`; it supersedes the
historical test instructions below for this candidate. No installation, radio
experiment, service restart or reboot was performed. Only connected-state E0 was
read from the phone. Firmware RX/TX, gaps and recovery remain device gates.

Built in `/tmp/gen4m-awdl-carrier`, keeping `buildenv/kernel-next/gen4m` unchanged.
Use the same preserved kit: Android clang r536225,
KBUILD_GENDWARFKSYMS_STABLE=1, CONFIG_MODULE_SCMVERSION=y explicit; no CRC transplant.
The bundle contains `build-mvp-module.sh <recreated-source-directory>`; copy the
kit's generated Kbuild.6858 into that directory and replace its source include
prefix with the recreated directory before running. Existing dependency paths
and the ext2.sh build environment are retained.

Verified: expected vermagic; both version tables 390 entries/0 mismatch; undefined
imports candidate 404, stock 404, zero new names. No compiler warnings in touched
files; the preserved kit still emits existing modpost dependency warnings. The
actual stock-import and CRC comparisons pass. Helper ASan/UBSan passes: 65536 dwells,
128 admission states, grant bounds and existing 300000 TX payloads. Rust/add-on
tests and aarch64-musl builds are bundled. Earlier candidate history follows.

## Next candidate (2026-11-12): patches 0011–0014, UNTESTED ON DEVICE

Offline work only: nothing was loaded, installed or copied to the phone. Findings and limits are
in `docs/airdrop-kernel-next.md`; the test steps are in `TEST-PLAN.md`.

| Patch | Adds |
|---|---|
| `0011-gen4m-awdl-tx-batch-rate.patch` | subcommand 94 op 1: up to 16 frames per call, rate per frame |
| `0012-gen4m-awdl-monitor-session-watchdog.patch` | driver-owned monitor session, ops 2 and 3 |
| `0013-gen4m-awdl-rx-metadata-ring-lock.patch` | ICS ring writer lock, RX record with channel/RSSI/timestamps |
| `0014-gen4m-awdl-bounded-offchannel-visit.patch` | op 4: bounded visit to channel 6/44/149 while associated (highest risk) |
| `buildkit/gen4m-buildfix-pkt-cookie.patch` | build fix the preserved tree always carried; not a feature |

Apply order from the gen4m directory, `patch -p1`: 0001, 0002 (the `.draft` file), 0003–0014,
then the build fix. Verified: the series applies to the pristine tree (commit 4f82616) without
fuzz or offset and reproduces the built sources exactly.

Built in an isolated copy so the preserved tree stays at the 0001–0010 state:
`~/Work/airdrop-work/buildenv/kernel-next/gen4m`, with `kernel-next/build.sh` (the `gen4m2.sh`
command line with `M=` pointed at the copy, and `Kbuild.6858` include paths rewritten to it).
A full module rebuild takes 50–63 s on this host. Same kit as before: Android clang r536225,
`KBUILD_GENDWARFKSYMS_STABLE=1`, `CONFIG_MODULE_SCMVERSION=y`, no CRC transplant.

Artifacts in `~/Work/airdrop-work/out/kernel-next-awdl/` (see `SHA256SUMS`, `build-metadata.txt`):

| File | Patches | SHA-256 |
|---|---|---|
| `wlan_awdl_next_0011-0013.stripped.ko` | 0001–0013 | `b2fc2ab0f03b11ef66605222461529c87aa6fedee5887036674c949cb9f406f1` |
| `wlan_awdl_next_0011-0014.stripped.ko` | 0001–0014 | `1a7052492cd1faa0db84c336da8157f2e5e472376bf3eef90599193476570936` |

The 0011–0014 module was rebuilt after a review fix in patch 0014 (TX to the AP restored after a
cancelled visit even when the AIS went on to a queued scan); an earlier file with hash
`c5a67532…154d` is superseded and must not be used.

Both, checked with `buildenv/gen/dumpv.py` against `stock.vers`: vermagic
`6.12.38-4k SMP preempt mod_unload modversions aarch64`; `__versions` 390 entries, 0 mismatch;
`__version_ext_crcs` 390 entries, 0 mismatch; every undefined symbol is also imported by the stock
module. Keep it that way when changing the patches: a first build imported `ktime_get` and
`mod_delayed_work_on`, which the stock module does not import, so their CRCs could not be
compared with the phone's kernel; the code now uses `ktime_get_boottime_ns()` and
`schedule_delayed_work()` instead. Re-run the check after every change:

```
python3 buildenv/gen/dumpv.py <module.ko> buildenv/stock.vers
llvm-nm -u <module.ko>   # every name must appear in stock.vers
```

Host test of the helpers the patches add (no device, no module load):
`addons/airdrop/kernel/tests/run-host-tests.sh ~/Work/airdrop-work/buildenv/kernel-next/gen4m`.
Last run: `fuzz: 300000 payloads, 143335 accepted` / `all AWDL helper checks passed`.

The pairing rule changes: these modules still serve the current user space (subcommands 90, 91,
93 and record 0xa001 keep their formats), but note the behaviour change listed in
`TEST-PLAN.md`. Nothing in user space uses subcommand 94 yet.

New offline candidate (2026-11-12): apply patches0001–0010 for automatic selection
of the associated station channel, including 6/44/149 and other supported primary
channels. Pair with userspace0001–0009 and the updated add-on. This candidate is
not device-tested. See `docs/airdrop-outgoing-candidate.md`; the owner will run a
combined test later. No phone installation or test was performed for this build.

Current status (2026-11-12): the existing 0001–0009 candidate has passed real
Mac-to-phone and phone-to-Mac image transfers in guarded Fixed149 tests. No new
kernel build is needed just to implement app integration. Start with
`docs/airdrop-app-implementation-handoff.md` and the current hardware handoff for
artifacts, recovery state and remaining work. Older pending/failed status below
is experiment history; it does not supersede the verified transfers.

## Latest tested probe — full action RX via firmware monitor

Apply kernel patches0001–0009 in order. `wlan_monitor_probe_v2.stripped.ko` under
`~/Work/airdrop-work/buildenv/out/` has SHA-256
`1296c06fdfd2ebfc059e522257fbc365870031711da60f0438aa058b3a55c2b0`.
Both390-entry version tables match; expected vermagic. Corrected legacy band
mapping and actual-frame classification were necessary. Guarded test exported66
complete1124-byte MIFs over9.679s without scans; all pass owly frame/TLV validation.
Normal Wi-Fi coexistence unproven (ping failed during monitor). Device recovered
to working driver; no live owly/discovery/transfer yet. See current handoff.

Future MediaTek userspace builds must retain Fixed backend patch0004, never the
old Shared binaries; patch0008 generalizes its associated-channel selection. This scheduling choice is separate from the kernel build.
Older build/test status below is historical.


## Latest investigation builds — 0005 tested, 0006 prepared

0005 early-RX counters boot/test successfully. Normal mode lacks category127
management ingress; passive scans on149 produced two full 1124-byte AWDL MIFs,
validated by owly frame/TLV parsers. Continuous delivery and DATA RX unresolved.
Stock and this build use legacy command handling and RXD v2; the unified trace
added in 0005 is not linked. 0006 adds tracing to the active wlanoidSetPacketFilter.

0006 candidate built, NOT device-tested:
`~/Work/airdrop-work/buildenv/out/wlan_filter_trace.stripped.ko`;
SHA-256 `ddec5a38b0096f29a17d671bd3241b33988fa9139201d0b9250c49411e374f6d`.
Both version tables 390/390 match; active trace string verified in module.
Patch order 0001–0006. See latest handoff/findings before further device work.


## Current candidate — 0004 host RX (device-tested; RX gate not passed)

Apply driver patches 0001, 0002, 0003, 0004 in order in the preserved gen4m
checkout. Build with `~/Work/airdrop-work/buildenv/gen4m2.sh`.
Candidate: `~/Work/airdrop-work/buildenv/out/wlan_host_rx.stripped.ko`;
SHA-256 `2e8cd0b86fa33496ea2dd7e5bdd23b2df3fff05bfc6ce15a0e764bb69d8e1a45`.
VERIFIED: expected vermagic, both 390-entry version tables match stock, no unknown
undefined imports. Guarded boot loads successfully with Wi-Fi working on channel 149. Host-RX decoder
and parser tests pass, static aarch64 userspace rebuild succeeds. Normal host RX
test: 26 validated management and 9 data packets, zero full AWDL matches/exports;
ICS saw 34 truncated AWDL frames. Earlier host validation or firmware delivery
remains unresolved. Working on-disk module restored; 0004 stays loaded until reboot.
Resume only from the
current handoff; sections below describe earlier candidates.


## Latest test result (2026-11-11)

0002 and 0003 initialize Wi-Fi when loaded at boot with normal calibration.
Live reload remains unsupported. 0002 phone TX records pass the unencrypted
flags/length/single-send checks. Long payload integrity needs independent capture.

0003 (`0003-gen4m-allow-promiscuous-filter.patch`) permits the existing IFF_PROMISC
path to send its filter bit to firmware. Built successfully, zero mismatches in
both 390-entry version tables. Candidate:
`~/Work/airdrop-work/buildenv/out/wlan_promiscuous.stripped.ko`.
SHA-256: `66418d024700e6045e2393bcd85f73238d3b1fd2f8d3f91217cb500cc076eb6c`.

Verified guarded-boot test: working Wi-Fi on channel 149. Promiscuous RX capture
still delivered only 64 of 1124 bytes for all 32 observed Mac AWDL frames.
Whole-frame ICS receive gate FAIL; no owly discovery attempted. A separate host
RX path needs investigation. The phone's working on-disk driver was restored;
the test candidate remains loaded until reboot. Full evidence in findings.

## Required settings for genuine matching CRCs

The working 0001 module used Android clang r536225 (19.0.1), with
`KBUILD_GENDWARFKSYMS_STABLE=1` and `CONFIG_MODULE_SCMVERSION=y`.
After these were aligned, rebuilding the WLAN adaptor dependency containing
`wmt_cdev_wifi.c` resolved the remaining `register_set_p2p_mode_handler` mismatch.
Both `__versions` and `__version_ext_crcs` must be checked: the working build
had 390 imports and zero mismatches in each, without CRC transplantation.
Ubuntu clang-18 and the early CRC-transplant artifacts are superseded history.

## Latest rebuild (2026-11-11, evening)

VERIFIED: patch 0002 (unencrypted MMPDU injection) compiles in the preserved
`/home/minhdang/Work/airdrop-work/buildenv` environment, using `gen4m2.sh`.
This uses the existing incremental build, not a fresh official Kleaf build.
Generated `Kbuild.6858` contained stale absolute include paths to the former
source tree; these were corrected to the preserved gen4m checkout before rebuilding.

Candidate: `/home/minhdang/Work/airdrop-work/buildenv/out/wlan_raw_unencrypted.stripped.ko`.
Build log: `buildenv/out/raw-unencrypted-build.log` in that workspace.
Vermagic: `6.12.38-4k SMP preempt mod_unload modversions aarch64`.
Both classic and extended version tables: 390 entries, zero mismatches or unknown
imports against the preserved stock reference. No new CRC overrides performed.
SHA-256: `4ba847ecb5be14b1910452c2b8e0180107cb739c812da6def84bc689b688bba6`.

VERIFIED after the rebuild: the 0002 candidate loaded (`insmod rc=0`), but
Wi-Fi initialization after a live swap timed out waiting for calibration.
Recovery reboot restored the prior working driver. UNVERIFIED: Wi-Fi operation
with 0002 and unencrypted DATA-frame receipt over the air. See the latest
`docs/airdrop-findings.md` entry. No CRC mismatch was reported at load.
The older build instructions and status below are historical context.


All sources for the Jolla Phone 2026 (jp2601, kernel 6.12.38-4k) are now located. This resolves the
Phase 0 blocker in docs/airdrop-plan.md. What remains is a standard (heavy) Android GKI + MediaTek
vendor-module build, then an on-device load (physical access) and the Phase 3 firmware test.

## Complete source set (all located on Jolla Bitbucket, org `jolla`)
The official build is Jolla's `./build.sh` (kleaf/Bazel). Three repos + the device .config:
1. **Device-modules / MTK kernel tree + build system**: `jp2601-kernel_device_modules-6.12.git`
   (HEAD 2be728ec). Contains `build.sh`, `Makefile.include`, `build.config.mtk.aarch64`, the kleaf
   setup (`kernel/kleaf/_setup_env.sh`), and `fake_manifest.xml`. THIS is the build root.
2. **GKI kernel source**: `jp2601-kernel-6.12.git` (HEAD 94efaf88, GKI 6.12.38). Per
   `fake_manifest.xml` it nests at `kernel-6.12/` inside repo (1).
3. **Vendor modules (the driver)**: `jp2601-vendor_mediatek_kernel_modules.git` (branch m5810_bsp,
   commit 4f82616); gen4m at `connectivity/wlan/core/gen4m`. Placed per the DEVICE_MODULES layout.
- **Device .config**: `addons/airdrop/kernel/buildkit/config-6.12.38-4k` (from /proc/config.gz).

`Module.symvers` is produced by the build (DDK/kleaf), not fetched. `build.sh` runs kleaf, which
downloads the AOSP Clang toolchain — so the build host needs Bazel and network access.

## Build (official method, on a Linux build host — not the phone)
1. Lay out the repos: clone (1), then place (2) at `kernel-6.12/` and (3) under the device-modules
   tree as the manifest expects.
2. Apply the patch to the driver:
   `cd <...>/connectivity/wlan/core/gen4m && git apply -p1 .../0001-gen4m-add-INJECT_FRAME-vendor-command.patch`
3. Run `./build.sh` (kleaf) for the jp2601 project; it builds the GKI kernel, the connectivity
   dependency modules (conninfra/connfem/adaptor), and gen4m, producing the patched
   `wlan_drv_gen4m_6858.ko`. Use the device `.config` so CONFIG flags/CRCs match 6.12.38-4k.
4. Verify vermagic == `6.12.38-4k SMP preempt mod_unload modversions aarch64` before loading.

## (Superseded) earlier three-piece note

## (detail) The three pieces of the build kit
1. **Kernel source**: Bitbucket `git@ssh.bitbucket.org:jolla/jp2601-kernel-6.12.git`
   (Android GKI, 6.12.38; HEAD 94efaf88 at time of writing). Built with Bazel/kleaf
   (`BUILD.bazel`, `build.config.gki.aarch64`) — pulls its own prebuilt Clang/LLVM toolchain.
2. **Vendor modules source** (the driver): `git@ssh.bitbucket.org:jolla/jp2601-vendor_mediatek_kernel_modules.git`
   branch `m5810_bsp`, commit 4f82616. gen4m is at `connectivity/wlan/core/gen4m`.
3. **Device .config**: `addons/airdrop/kernel/buildkit/config-6.12.38-4k`, pulled from the device
   `/proc/config.gz` (10180 lines, `CONFIG_LOCALVERSION="-4k"` → matches vermagic `6.12.38-4k`).

`Module.symvers` is **not committed** — it is produced by building the kernel and the vendor modules.

## Why it is not a lone `make M=...` build
`connectivity/wlan/core/gen4m/Makefile` pulls `EXTRA_SYMBOLS` from sibling connectivity modules:
`conninfra`, `connfem`, and the wlan adaptor (`connac3x`/`connac2x`). So gen4m must be built **after**
those, inside the kernel's GKI module-build infra (`include $(KERNEL_SRC)/$(DEVICE_MODULES_REL_DIR)/
Makefile.include`). Build it the way Jolla's kernel CI builds vendor DLKMs, not standalone.

## Build sequence (on a proper Linux build host, not the phone)
1. Clone both repos (done; they are in the session scratchpad — re-clone on the build host).
2. Build the GKI kernel with Bazel, e.g. `tools/bazel build //common:kernel_aarch64` (or the kleaf
   target Jolla uses). This yields the kernel `Module.symvers`, headers, and the toolchain.
3. Apply the patch to the driver tree:
   `cd connectivity/wlan/core/gen4m && git apply -p1 .../0001-gen4m-add-INJECT_FRAME-vendor-command.patch`
4. Build the connectivity modules in order (conninfra → connfem → wlan adaptor → gen4m) against the
   kernel from step 2, so each produces its `Module.symvers` and gen4m picks them up via EXTRA_SYMBOLS.
   Use the device `.config` from the buildkit dir so the module's CONFIG flags and CRCs match 6.12.38-4k.
5. Result: `wlan_drv_gen4m_6858.ko` (patched). Verify vermagic matches `6.12.38-4k SMP preempt
   mod_unload modversions aarch64` before loading.

## Loading (PHYSICAL ACCESS — never over Wi-Fi/ssh)
See addons/airdrop/kernel/README.md. Back up the stock module first; module signing is not enforced
(permissive SELinux, no lockdown) so the rebuilt module loads. Confirm Wi-Fi returns, then run the
Phase 2 (action frame) and Phase 3 (data frame — decisive) injection tests.

## Honest status
- Phase 0 (locate/assemble the kit): DONE. All sources + .config in hand; build method known.
- The build itself: standard but heavy (full GKI kernel + MediaTek connectivity DLKMs); belongs on a
  build server with the AOSP/kleaf toolchain, not this environment.
- Phase 1–3: unchanged — need the build output loaded on the device with physical access, and the
  firmware data-frame test (Phase 3) remains the decisive, untested gate.
