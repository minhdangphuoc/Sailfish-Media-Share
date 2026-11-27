# mediashare-airdropd — the privileged AirDrop session add-on

The optional, privileged half of Media Share's AirDrop support. It implements the
system-bus API in `docs/airdrop-addon-api.md` (`org.mediashare.AirDrop`) and is the
**only** privileged component; the app (`media-share`) and its user daemon
(`media-shared`) stay unprivileged and talk to it through `AirDropTransport`.

## What it does

- **Owns the radio session.** On `Start` it takes an owlyd lease
  (`io.github.t4t5.Owly`, `Acquire`) and runs the AirDrop protocol on `awdl0`.
  With `presence = "auto"`, each session selects the associated router channel
  when connected, or standalone with channel preference 44, 149, 6 when
  disconnected. Association changes end the session; restart to select again.
- **Reuses the proven owly stack**, not a Qt rewrite: `owly-airdrop`'s
  `Receiver`/`Sender`/`Mdns` drivers for receive/send/discovery, and a BLE
  advertiser (ported from `owly-cli`, `src/ble.rs`) to wake Apple receivers.
- **Exposes a structured session API** with stable session IDs: discovery
  (`PeerFound`/`PeerLost`), `Send`, `IncomingOffer` + `Accept`/`Reject`,
  `Progress`, `Cancel`, and `SessionEnded`. It never auto-accepts.
- **Honest progress.** Send progress is scaled from the compressed upload back to
  original file bytes (the handoff's explicit requirement), never raw archive
  bytes. Receive progress scales upload bytes to the offered file size when
  known; completion reports the full total.

## Lifecycle and recovery

The lease is **process-bound** (a plain `Acquire`, not `AcquireDetached`): it is
tied to this service's own system-bus connection. owlyd's owner-gone handling
releases the radio if the add-on crashes. On `Stop`/SIGTERM the add-on stops
transfers and advertisements, drops the receiver and mDNS, disables its monitor,
then releases the lease. The lease watcher is cancelled before release so a
normal Stop does not become a spurious link-loss error.

In standalone mode owlyd owns monitor setup and renewal; the add-on respects
`managed_monitor` and does not enable another monitor. MediaTek `recover()` now
stops the live node and withdraws a leftover standalone hold. The kernel lease
watchdog is an additional safeguard if user programs die. Host tests cover parts
of this logic; they do not establish complete crash recovery on the phone.

The connected RF-preserving monitor remains explicitly enabled by
`MEDIASHARE_AWDL_STATION_RF=1` and currently requires the tested channel 36/80 MHz
geometry. Scan recovery has a ten-second deadline; the current source polls
every 500 ms during recovery and every five seconds otherwise. It does not automatically
retune a connected router or change receive aggregation.

**Known limitation:** connected monitoring has measured receive loss and
duplicates. Discovery has appeared stable in some observations, but this does
not establish reliable connected transfers. The sniffer-dependent investigation
is deferred by the owner. See [current results](../../../docs/airdrop-no-network-test-plan.md).

## Build and verify

The crate depends on the owly crates. For development these are **path deps** into
`~/Work/airdrop-work/owly`; `cargo check --offline` compiles the whole add-on
against them (this is CI-verifiable without hardware — it does not prove on-device
behaviour). For a release RPM, owly is instead a **pinned Source** vendored for an
offline cargo build (see `../packaging/mediashare-airdrop.spec`); do not ship a
live path dependency. owly is MIT; this crate is BSD-3-Clause.

```
cd addons/airdrop/airdropd
cargo check --offline        # type-checks against the owly workspace
```

## Security / access

- D-Bus policy (`org.mediashare.AirDrop.conf`): only root owns the name; local
  callers may drive their own sessions and `Probe`.
- Bringing the radio up is additionally gated at the owlyd layer by polkit
  (`io.github.t4t5.Owly.acquire`). A matching `org.mediashare.airdrop.use` polkit
  action is shipped for tightening method-level access to the add-on; enforcing it
  inside the daemon (a `CheckAuthorization` call per `Start`/`Send`) is a planned
  refinement — today access is gated by the D-Bus policy plus owlyd's polkit.
- Received file data, device identifiers and any captured keys are private; the
  add-on writes received files to the app's configured save directory only.

## Device evidence and remaining checks

Standalone and connected discovery have device observations recorded in the
[current runbook](../../../docs/airdrop-no-network-test-plan.md); the owner also
reported a working manual transfer. Large-file checksums, interruption recovery
and broader Apple-device interoperability remain unverified. Driver 0026 boot
and read-only policy checks passed; it is not a receive-loss fix.

The legacy `tools/install-permanent.sh` is pinned to an older module hash. It now
preserves an existing radio configuration, but is not a deployment path for
0026. No installer or service was run during the PC integration review.

