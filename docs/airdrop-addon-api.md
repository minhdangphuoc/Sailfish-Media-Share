# AirDrop add-on API contract (system bus)

The optional AirDrop add-on is a **privileged** service that owns the radio
session lifecycle and runs the proven owly AirDrop protocol stack. The Media
Share daemon (`media-shared`, **unprivileged**) and nothing else is its client,
through `AirDropTransport`. Both sides must follow this file exactly; if a change
is needed, edit this file first and update both sides.

Why a separate service: the app and its user daemon stay unprivileged. Bringing
the MediaTek radio into AWDL/monitor mode, owning the single ICS reader, and
holding the owlyd lease are root operations. The add-on reuses owlyd's lease
ownership (`io.github.t4t5.Owly`) and `owly-airdrop`'s `Sender`/`Receiver`/`Mdns`
drivers rather than re-implementing the protocol in Qt or scraping CLI output.

- Bus: **system**
- Service: `org.mediashare.AirDrop`
- Object: `/org/mediashare/AirDrop`
- Interface: `org.mediashare.AirDrop1`

Access is restricted by polkit action `org.mediashare.airdrop.use` (the local
active user may; others, e.g. over SSH, are asked for an administrator password),
mirroring owlyd's `io.github.t4t5.Owly.acquire`. `Probe` is unrestricted.

## Versioning

`ApiVersion` is incremented on any breaking change to this contract. The current
value is **1**. The transport refuses a mismatch with reason `addon-version` and
reports the add-on as unavailable rather than guessing.

## Properties

| Property | Type | Meaning |
|---|---|---|
| `ApiVersion` | `u` | contract version the add-on implements |
| `State` | `s` | `idle` \| `starting` \| `running` \| `stopping` \| `error` |

The authoritative peer feed is the `PeerFound`/`PeerLost` signals; the transport
tracks peers from those. (An add-on MAY also expose an optional `Peers` snapshot
property, but clients must not depend on it.)

*peer* = `a{sv}` `{id:s, name:s, model:s, addr:s /*scoped IPv6, e.g. fe80::...%awdl0*/, mac:s}`.
`id` is stable for the life of one session: the transport uses it as the member
`Peer.id`. A receiver that changes its AWDL address keeps its `id`; `addr`
changes and a `PeerFound` with the same `id` is emitted again (no duplicate peer).

## Methods

- `Probe() -> s` — a JSON capability report. **Cheap and non-disruptive: never
  touches the radio.** Unrestricted. Shape:

  ```json
  {
    "apiVersion": 1,
    "available": false,
    "reasonCode": "stock-driver",
    "reasonText": "the loaded Wi-Fi driver does not support AirDrop monitor mode",
    "hintCode": "",
    "hintText": "",
    "driver":  {"present": true, "loaded": true, "supportsMonitor": false, "module": "wlan_drv_gen4m_6858"},
    "station": {"associated": true, "channel": 149, "channelQuality": "limited"},
    "radio":   {"busy": false, "owner": ""},
    "capabilities": {"send": true, "receive": true}
  }
  ```

  `available` is true only when every prerequisite holds: add-on present and
  version matched, a loaded driver that *actually* supports monitor (not merely
  an ICS device node or an on-disk candidate hash), the station associated (any channel; see `hintCode`), and the radio not held by another owner. `reasonCode` is one of
  `missing-addon`, `addon-version`, `stock-driver`, `not-associated`,
  `wrong-channel`, `radio-busy`, `helper-failure`, or empty when `available`.

  `hintCode`/`hintText` (optional, additive; clients that ignore them stay correct)
  are set only while `available` is true, when AirDrop works but is unlikely to
  reach Apple devices: `weak-channel` means the AP channel is not 6, 44 or 149.
  The transport shows it as a Degraded (still running) state, never as a block.
  `station.channelQuality` is `good` (44), `limited` (6, 149), `unlikely` (other) or
  `unknown`. Rationale and the unmeasured same-router case: docs/airdrop-throughput-notes.md.

- `Start(a{sv} opts)` — bring the session up and begin discovery. Blocks until the
  radio is up (via owlyd `AcquireDetached`), the firmware monitor is enabled, the
  **single** ICS reader is open, the receiver is bound and mDNS/discovery are
  running. `opts`: `{name:s /*display name*/, receive:b /*accept incoming*/,
  saveDir:s /*where received files go*/}`. Idempotent while `running`/`starting`
  (applies new opts). On failure it fully rolls back (see *Teardown*) and returns
  a D-Bus error. Emits `StateChanged`.

- `Stop()` — full teardown and state restore (see *Teardown*). Always safe to call.

- `SetReceive(b enable, s saveDir)` — toggle incoming-offer visibility live,
  without dropping the session, so the app can discover and send while global
  Receive is off. When disabled the receiver does not surface offers.

- `Send(s name, as files, as urls) -> s sessionId` — send to the receiver named
  `name` (empty = first found). Does BLE wake-up and live discovery as the normal
  sender does. Exactly one of `files` (absolute paths) or `urls` is non-empty.
  Returns a stable `sessionId` immediately; progress and outcome arrive as
  signals. Errors: `NotFound` (no such receiver), `NotStarted`.

- `Accept(s sessionId, s saveDir)` / `Reject(s sessionId)` — answer an incoming
  offer previously announced by `IncomingOffer`. `saveDir` empty = the session's
  configured directory.

- `Cancel(s sessionId)` — cancel an in-flight send or receive. The session ends
  with `SessionEnded(..., "cancelled", ...)`.

## Signals

- `StateChanged(s state, s reasonCode, s reasonText)` — mirrors `State`; on `error`
  the reason explains why the session fell over (so the transport can settle
  sessions and drop peers).

  **Link loss.** While a session runs, the add-on watches owlyd's `StateChanged`
  signal for its own lease (and, as a backstop for a missed signal, checks the
  lease every 5 s; two unanswered checks mean owlyd is gone). If the lease ends
  (link lost, lease expired, another session took the radio, owlyd stopped) it
  emits `StateChanged("error", "link-lost", <why>)`, then tears the session down
  (`stopping`, `idle`). A `Start` within 5 s of a link loss fails with a
  `HelperFailure` ("the radio link was just lost; try again in a few seconds") so a
  flapping link does not cycle the radio. A loss of the firmware monitor alone
  (for example a future driver auto-disable) is not detected by this watcher.
- `PeerFound(s peerJson)` / `PeerLost(s id)` — discovery results while `running`.
  `peerJson` is a *peer* object (see above) as JSON, matching `Probe`'s encoding:
  `{"id":...,"name":...,"model":...,"addr":...,"mac":...}`.
- `IncomingOffer(s sessionId, s fromJson, s filesJson)` — a remote wants to send.
  `fromJson` = `{"name":...,"model":...}`; `filesJson` = an array of
  `{"name":...,"size":...,"type":...}`. Structured payloads are JSON strings (as
  `Probe` is) rather than nested D-Bus containers, to keep marshalling trivial on
  both sides. The transport raises the app's Accept/Reject UI; nothing is written
  until `Accept`. **The add-on never auto-accepts.**
- `Progress(s sessionId, x done, x total)` — honest byte counts for the original
  files. The sender MUST report original file bytes, never compressed-archive
  upload bytes. Throttled by the add-on to <= ~10/s per session.
- `SessionEnded(s sessionId, s result, s code, s error)` — terminal.
  `result` ∈ `delivered` (send accepted+complete), `declined` (remote rejected a
  send), `received` (incoming complete), `failed`, `cancelled`. `code`/`error`
  carry detail for `failed`.

### Receive behaviour notes (additive)

- `Progress` for an incoming session follows the upload body as it arrives (owly
  `ReceiverEvent::Progress`, patch 0016), at most ~4/s from owly and then gated to
  250 ms by the add-on, plus a final one.
  - Offered size known (`IncomingOffer` sizes sum to > 0): `done` is the archive
    bytes read scaled to original bytes (`received * offered / Content-Length`,
    clamped to `offered`); `total` = `offered`. A chunked upload has no length to
    scale by, so the archive bytes (clamped to `offered`) stand in.
  - Offered size unknown (sizes sum to 0, as an iPad's `/Ask` can leave it): `done`
    and `total` are **compressed archive bytes** against the upload's
    `Content-Length`, a few percent off the file sizes. With no `Content-Length`
    either, `total` is 0 and only `done` is meaningful.
  - On completion the final `Progress(done == total)` is emitted before
    `SessionEnded(..., "received")`: `total` = `offered`, or, when the offer was
    unknown, the summed size of the saved files (so the app's history shows the
    real size). If nothing is known and nothing was written, no final Progress.
- A client MUST treat `total == 0` as unknown and, for an offer with unknown
  sizes, may take the first `total > 0` as the session total. The app does: it
  sets the first file's size to it, and sets the total to the final progress when
  the session ends.
- Ownership: the add-on runs as root. After a receive it chowns each saved item
  (and everything under a saved folder; symlinks are skipped) to the uid/gid that
  owns the save directory, so the user's apps can rename or delete it. Best
  effort: a failure is logged as a warning and never fails the transfer.

### Send behaviour notes (additive)

- `Send` returns as soon as the session id exists; BlueZ advert registration runs
  in the background and never delays the reply.
- While an outgoing send runs, the add-on pauses discovery and slows the
  receiver's mDNS announce burst in place (it is restored when the send ends).
  The service stays published and no mDNS goodbye is sent. Receiving stays
  available. Not yet measured on a Mac.
- A send whose accepted upload moves no bytes for 45 s ends with
  `SessionEnded(sid, "failed", "send-failed", "the upload stalled: ...")` and the
  connection is aborted.
- `Probe` never reports `radio-busy` because of the add-on's own `starting`,
  `running` or `stopping` session.

## Errors

Prefix `org.mediashare.AirDrop.Error`: `NotStarted`, `Busy`, `NoRadio`,
`Unsupported`, `WrongChannel`, `NotAssociated`, `HelperFailure`, `NotFound`,
`NotAuthorized`. These map to the transport's `Availability.reasonCode` and to
session failures; they are honest, actionable states, never a generic
"hardware impossible".

## Teardown and recovery (owned by the add-on)

On `Stop`, on any `Start` failure, on session failure that loses the link, and on
its own crash (via a recover-on-startup pass, as owlyd does), the add-on, in
order: stops transfers and advertisements, disables the firmware monitor, closes
the sniffer/ICS reader, releases the TAP device, releases the owlyd lease, and
restores prior Wi-Fi/station state. There is exactly one ICS reader, opened
before the monitor is enabled and closed after it is disabled. The module is
never live-reloaded (calibration breaks) and never silently copied over the
working driver. Wi-Fi coexistence while the monitor is enabled is unresolved and
must be confirmed on device before background/always-visible operation is
offered.

## Firewall

The add-on's receiver listens on **TCP 8771** and mDNS on **UDP 5353**, both on
`awdl0` only. Rules are scoped to that interface and owned by the add-on package,
never opened globally and never on `wlan0`/cellular. The transient scoped-IPv6
echo exception used in diagnostics is **not** installed persistently.
