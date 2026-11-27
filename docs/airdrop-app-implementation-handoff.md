# AirDrop app implementation handoff

Updated 2026-11-12. Objective: finish the optional AirDrop add-on and integrate
send/receive into Media Share. Implement the integration; do not restart the
hardware feasibility investigation or repeat successful tiny transfers as the
main task.

## Verified starting point

- Real AWDL transfers passed in both directions with a Mac using Fixed149.
  Mac-to-phone: a 72,419-byte PNG, matching offered/saved size, valid PNG chunk
  CRCs and compressed stream. Phone-to-Mac: the same image, sender logged
  `accepted` and `delivered`, sender/controller exit status 0, owner received and
  viewed it. Owner confirmed checksum correct; raw Mac checksum output was not
  captured, so distinguish owner confirmation from an independent comparison.
- Source SHA-256:
  `f0dbca33780badfa10bd5c601d1e25b9ebd4cf2c9839e439ae74961f51c41720`.
  Sender progress 63,834 bytes was encoded upload size, not PNG file size.
- Mac Wi-Fi was on without joining the phone's router. Transfer used scoped
  link-local IPv6 on `awdl0`, not an infrastructure/LAN workaround.
- The phone must currently be associated on channel 149 / 5745 MHz. The backend
  refuses other channels. No channel hopping or AP-channel following is proven.
- Normal sending must include BLE wake-up and receiver discovery. The earlier
  `--no-ble` diagnostic got connection refused. Normal BLE/discovery succeeded;
  Mac `sharingd` was verified listening on TCP 8770. Find the phone's BlueZ
  adapter through ObjectManager; this device exposes advertising on `hci1`.
- Do not cache the Mac's AWDL address: it changed with the Mac's network state.
  The app needs live discovery and an explicit receiver choice by name.
- Both tests used a booted candidate and ended with a recovery reboot. Routine
  app start/stop, crash recovery and normal Wi-Fi coexistence are NOT yet proven.
- Mac receiving was in Everyone mode. iPhone interoperability and Contacts Only
  are untested; do not imply they passed or extract Apple credentials.

Evidence and full chronology: [current hardware handoff](airdrop-codex-handoff.md),
[findings](airdrop-findings.md). First read their current sections, not historical
claims that the hardware is impossible or that no Mac is available.

## Last verified phone state and artifacts

Phone USB SSH: `root@192.168.2.16`. Verify a direct USB route before device work.
Last verified: working baseline loaded, normal Wi-Fi/gateway traffic restored,
Bluetooth still powered, BLE advertisements 0. No `awdl0`, test processes,
configuration mounts, rollback timer or enabled test service. No permanent
AirDrop feature installed. Do not assume that test binaries mean the candidate
is loaded.

- Baseline loaded module size: 5,509,120. On-disk module:
  `/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko`.
  SHA-256 `a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda`.
- Tested candidate, NOT installed/loaded:
  `/home/minhdang/Work/airdrop-work/buildenv/out/wlan_monitor_probe_v2.stripped.ko`.
  SHA-256 `1296c06fdfd2ebfc059e522257fbc365870031711da60f0438aa058b3a55c2b0`.
- Current userspace:
  `/home/minhdang/Work/airdrop-work/out/owlyd-fixed149-rxwait`, SHA-256
  `b33797c1787b84e80ca130fc80cf546a12b0614b73f4c729b3306c0f6032b267`;
  `owly-fixed149-rxwait`, SHA-256
  `624243fb3a1f115b14a55b5de2abff853140dce10eee70cc5355739ad8ac874e`.
- Patched upstream source: `/home/minhdang/Work/airdrop-work/owly`, based on
  commit `6f2e8ea99aed0687558d78a1dd49154ab3a5fa76` (MIT).
  Kernel/build scratchpad: `/home/minhdang/Work/airdrop-work/`.
- Private evidence under that scratchpad's `out/`:
  `fixed-sender-success-evidence/`, `fixed-receiver-transfer-evidence/`,
  `fixed-ipv6-echo-evidence/`, and earlier diagnostic folders.
  Keep images, device identifiers, identities/keys and raw captures private.

Apply kernel patches 0001–0009 and userspace patches 0001–0006 in order, as
documented in `addons/airdrop/`. Do not reapply them to the already patched
scratchpad. Existing binaries suffice for implementation work; no kernel rebuild
is needed merely to connect the app. Forty radio-library tests passed before
these device tests.

If a rebuild becomes necessary, follow `addons/airdrop/kernel/BUILD.md`:
Android clang r536225, `KBUILD_GENDWARFKSYMS_STABLE=1`,
`CONFIG_MODULE_SCMVERSION=y`, correct adaptor dependency, genuine matching classic
and extended modversions tables (390 imports, zero mismatches). Do not resurrect
Ubuntu-clang CRC transplants. MediaTek userspace builds stay in Fixed mode by
default. Owly patch 0011 (2026-11-12) adds `presence = "shared"` in `radio.toml` as
an untested opt-in for A/B only; it must not become the default or be enabled by the
app. Later patches: owly 0010 to 0012 and kernel 0010 to 0014 (the kernel-next
candidate, never loaded); see `docs/airdrop-codex-handoff.md` (2026-11-12 integration
section) and `docs/airdrop-addon-device-test-plan.md`.

## Actual implementation gap (historical, superseded)

Status update 2026-11-12: this section describes the state before the add-on work.
`AirDropTransport` is no longer a stub: it talks to the `mediashare-airdropd`
add-on over the system bus (`docs/airdrop-addon-api.md`), with an asynchronous
backend (Send returns a token, then `sendStarted` or `sendFailed`), a Probe-based
availability, and tests in `tests/`. It has not been exercised on the phone since
the latest changes. The paragraphs below stay for background.

`owlyd` currently exposes radio leases, not a complete app transfer API:
service `io.github.t4t5.Owly`, path `/io/github/t4t5/Owly`, interface
`io.github.t4t5.Owly.Radio1`. Read `crates/owlyd/src/api.rs` for Probe,
Acquire/Release, Link, State, Peers and lease ownership. An AWDL peer is not by
itself a named, accepting AirDrop receiver.

The MediaTek backend opens ICS and runs AWDL but does not own the firmware
monitor enable/disable lifecycle. Existing `recover()` is a no-op. Test scripts
perform monitor commands and reboot restoration externally. Their `--accept`,
private buses, temporary bind mounts and timed reboots are diagnostics, not app
architecture. Do not launch the whole boot-test controller from a UI toggle.

## Code entry points

Read `PLAN.md` architecture/owner decisions and `docs/dbus-api.md` alongside:

| Area | Files and responsibility |
| --- | --- |
| Transport | `src/core/transport.h`, `types.h`, `transfersession.h`, `transportmanager.*`: async start/stop, capabilities, availability, peer events, incoming sessions, progress/cancel |
| Adapter to implement | `src/transports/airdrop/airdroptransport.{h,cpp}` |
| App wiring | `src/daemon/main.cpp`, `service.cpp`, `settings.cpp`; AirDrop is registered and off by default, protocol maps already mark it experimental |
| Receive lifecycle | `Service::apply()` currently treats receive-capable non-LocalSend transports as receive-dependent; explicitly support AirDrop sending/discovery while receive mode is off |
| UI/session bus | `ui/src/mediashareclient.*`, `ui/qml/pages/{ProtocolPage,NearbyPage,IncomingDialog,TransferPage,SendPage}.qml`, `ui/share/MediaShareShare.qml` |
| Saving/history | `src/core/filetransfer.*`, daemon transfer/history/saveDir/sortPictures handling; preserve accept/reject and no-overwrite behaviour |
| Packaging/build | `src/CMakeLists.txt`, `src/daemon/CMakeLists.txt`, `rpm/media-share.spec`, `addons/airdrop/`; third-party/root components belong in a separate optional RPM |
| Current reusable protocol code | owly `crates/owly-radio/src/mediatek.rs`, `crates/owlyd/`, `crates/owly-cli/src/airdrop.rs`, `crates/owly-airdrop/src/driver/` |

The new owner request authorizes necessary app integration edits, including
related daemon/build/UI glue. Older investigation-only file restrictions in
`airdrop-session-prompt.md` are historical scope. Keep changes focused on AirDrop;
preserve LocalSend/Quick Share behaviour and their unrelated code.

## Implement in this order

1. **Own the privileged session lifecycle in the optional add-on.** Keep the app
   and its user daemon unprivileged. Authenticate local callers and expose a
   small structured interface, reusing owly's lease ownership. Integrate the
   existing Rust protocol code rather than rewriting AirDrop in Qt or scraping
   human CLI messages. Provide discovery, send, incoming offer, accept/reject,
   progress, cancellation and completion/error events with stable session IDs.

2. **Make startup/shutdown/recovery real before advertising availability.**
   Detect the actual loaded driver and required capabilities, add-on/API version,
   station association/channel and radio ownership. ICS device presence or the
   on-disk candidate hash alone does not prove the loaded driver supports this.
   Open ICS before enabling firmware monitor; keep it open until monitor disable.
   There must be one ICS reader. Stop transfers/advertisements, disable monitor,
   turn off the sniffer/ICS, release TAP/lease and restore state owned by this
   session on stop, failure, cancellation and service crash. Add recovery/watchdog
   ownership appropriate to the privileged service. Verify Wi-Fi recovery; all
   existing end-to-end tests recovered by reboot, so do not claim toggle-only
   recovery works already. Do not live reload the module: calibration breaks.

3. **Implement `AirDropTransport`.** Map the structured add-on API into the
   existing Transport/TransferSession model. Keep probe cheap and non-disruptive.
   Report actionable missing-add-on, unsupported/stock-driver, wrong-channel,
   radio-busy and helper-failure reasons; no unconditional availability and no
   stale "hardware impossible" reason. Async failures must settle sessions and
   remove stale peers. Advertise only implemented capabilities.

4. **Connect normal app behaviour.** Use live named receiver discovery; do not
   auto-pick an arbitrary nearby device or persist ephemeral MAC addresses. Keep
   BLE wake-up active for the send as the normal sender does. Route incoming
   offers through existing UI/notifications and Accept/Reject; test auto-accept
   must not become the default. Respect receive visibility modes, save directory,
   media sorting, transfer history, cancellation and Share-menu sending.
   Preserve the session D-Bus contract, updating its document first if necessary.

5. **Package and gate installation.** Separate optional root/backend RPM and
   runtime detection in the main package; pin sources and preserve licences.
   Default off and Experimental remain. The current patched module needs a
   reviewed install/boot/recovery strategy; never copy it over the working module
   silently or load it on each toggle. Confirm firmware-monitor effects on normal
   Wi-Fi before offering background/always-visible operation. If prerequisites
   are absent, the app should clearly remain unavailable.

The tested receiver used TCP 8771 and mDNS UDP 5353 on `awdl0`. Existing main-app
firewall fragments are wlan0-focused, and `PortRule` currently has only protocol/
port: account for interface and ownership rather than opening ports globally.
The earlier scoped IPv6 echo-request exception was only a ping diagnostic; real
transfers worked without it. Do not install that exception persistently.

## Next tests and acceptance criteria

Owner-requested priority checklist (all pending):

- [ ] Safe app enable/disable, restart and crash recovery, with full cleanup.
- [ ] Automatic Mac discovery by name after address/network changes.
- [ ] Receive Accept/Reject/Cancel, notifications and correct save location.
- [ ] Larger photos/videos and multiple files both ways, comparing checksums.
- [ ] Mid-transfer disconnect/out-of-range failures and clean recovery.
- [ ] Normal Wi-Fi/internet during AirDrop and after stopping it.

Start with safe start/stop and crash recovery before offering persistent app use.
These are required follow-up tests, not claims covered by the successful image
transfer. Record each result and its evidence against the detailed criteria below.

Use mocks/fakes for service/transport state tests, then owner-approved hardware:

1. Missing add-on, wrong API/kernel, stock driver, no association, wrong channel,
   busy radio and helper failure give honest app states/reasons without touching
   the radio during probe. No regressions in existing protocols.
2. Enable/disable, repeated sessions, app close/reopen, daemon restart/crash,
   lease expiry and cancellation leave no monitor/sniffer/BLE/TAP/service leaks.
   Verify normal Wi-Fi/gateway and previous Bluetooth state afterward.
3. Discover/select the Mac by name, change its AWDL address/network, remove it
   and rediscover. Refresh targets; do not require matching routers. Phone still
   requires channel 149 with this Fixed backend.
4. App send and Share-menu send: remote accept, remote reject, cancellation,
   progress, error and history. Receive: app dialog/notification accept/reject,
   visibility modes, configured save directory, media sorting and duplicate names.
   Do not report compressed archive upload bytes as original file bytes; preserve
   honest per-file/overall progress and the existing throttled UI event contract.
5. Larger image/video, multiple files, repeated transfers and both directions.
   Record source/destination hashes, actual throughput and loss/retry behaviour.
   Visual confirmation alone is not an independently captured checksum comparison.
6. Disconnect/out-of-range/network changes during discovery and transfer; clean
   recovery, no false success, no stale peers or partial-file surprises.
7. Test infrastructure Wi-Fi while monitoring and after stop. Earlier gateway
   pings failed during monitor, passed afterward. Coexistence is unresolved.

Build/check the affected Qt core/daemon tests, optional Rust service tests and
Sailfish package/UI where relevant. Use the repo's build/SDK instructions and
Qt 5.6 compatibility; do not indiscriminately rebuild every historical build dir.

## Device-work boundaries

Prepare and review changes before requesting device deployment approval. Keep
USB/recovery access and the owner present for a new driver/boot/radio test.
Request approval for those tests and system/firewall changes; prior successful
diagnostics do not authorize a permanent driver installation. Never unlock the
phone remotely. Preserve known-good on/off-device backups. `/tmp` is cleared at
phone reboot, so stage controllers persistently or copy them after boot.

Do not execute a disruptive self-test from the UI's generic Run self-test button
without making its effect clear and obtaining the user's action. Stop on panic,
boot loop or unrecovered Wi-Fi. No register writes. Keep private evidence local.
No commits unless requested and no attribution trailers or generated-authorship
statements. Report verified behaviour separately from implementation still to do.
