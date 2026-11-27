# Quick Share without a shared router

Status: Phase A send direction verified on real devices (2026-11-20): the Wi-Fi Direct upgrade reached CLIENT_INTRODUCTION_ACK and LAST_WRITE. The closing handshake was reworked after that run (see Switching links); the receive direction (the Jolla hosts a group) is implemented but not yet verified on devices.

## Verified results (2026-11-20, Jolla phone to an Android phone on mobile data, no shared network)

- **Discovery works.** An Android receiver (Quick Share, Everyone) advertises on BLE UUID 0xFEF3 with a
  125 byte extended advertisement that carries its endpoint id, its name in clear text and its Bluetooth
  classic MAC. Layout in `bleadvert.h`; parser and builder tested against the captured bytes.
  Android only broadcasts the named record while its receive screen is in the foreground. It also sends
  short 27 byte fast advertisements with no name or MAC, which we ignore.
- **BlueZ UUID scan filters do not work for this.** The filter matches advertised service UUIDs, the
  record carries only service data. Scan without a UUID filter and match the service data key.
- **Sending works.** SDP lookup over L2CAP then a plain RFCOMM socket to the MAC from the advertisement,
  then the unchanged `Connection` (UKEY2, introduction, accept, payload): a file arrived on the Android.
  BlueZ's `Device1.ConnectProfile` cannot be used: BlueZ has no Device1 object for the classic address
  (only for the random BLE address) and `Adapter1.ConnectDevice` is not enabled on Sailfish 5.3.
- **Wi-Fi Direct upgrade, send direction.** Android (the receiver, so the upgrade initiator) offered WIFI_DIRECT
  (ssid `DIRECT-xxx`, password, port, frequency, gateway 192.168.49.1). The Jolla joined it through the
  add-on, connected, CLIENT_INTRODUCTION and its ACK worked and LAST_WRITE arrived from Android. Our
  SAFE_TO_CLOSE exchange then timed out and Android never closed the connection; the cause is addressed
  in "Switching links" and still needs a confirming device run.
- **Not working or not verified:**
  - Android does not list the Jolla phone as a receiver. BlueZ accepts both of our advertisements
    (`ActiveInstances` 2) but nothing showed on the Android, and a PC adapter could not observe them.
    Open questions: extended PDU actually on air, fields Android requires (the capture has trailing fields
    we leave out, `endpoint info` version bit), name visibility.
  - Throughput over RFCOMM and the Wi-Fi upgrade (phases B and C).
  - Incoming RFCOMM through the BlueZ profile (never exercised by a real Android sender).


## Problem

Quick Share works only when both phones are on the same Wi-Fi network. Two Android phones need no
router. They chain mediums: BLE to wake and discover, Bluetooth to connect and run the handshake, then a
bandwidth upgrade to a Wi-Fi link created on the spot. Our transport has only the LAN medium. In
addition, `QuickShareTransport::probe()` reports the whole transport unavailable ("no-network") when
there is no Wi-Fi, so without a router nothing is offered at all.

## How Android does it (Nearby Connections, service id `NearbySharing`)

1. **Discovery.** The receiver advertises on BLE (service UUID 0xFE2C). The sender scans.
2. **Control link.** The sender opens an insecure Bluetooth classic RFCOMM socket to the receiver. The
   service UUID is the type-3 (MD5) UUID of the service id: `a82efa21-ae5c-3dde-9bbc-f16da7b16c5a`
   (computed from "NearbySharing"). Framing is the same 4 byte length prefix used on TCP, so
   `Connection` (UKEY2, SecureMessage, payloads, sharing layer) runs unchanged on top.
3. **Upgrade.** Over the encrypted link the peers exchange `BANDWIDTH_UPGRADE_NEGOTIATION` frames. The
   sender offers one or more of: `WIFI_HOTSPOT` (SSID, password, port, gateway), `WIFI_DIRECT` (a group
   owner it created: SSID, password, port, frequency), `WIFI_LAN` (addresses on a shared network),
   `WEB_RTC`. The receiver joins that network, connects, both sides acknowledge, and the stream moves
   to the new socket. Bluetooth is then dropped.
4. **Fallback.** If every Wi-Fi option fails, the transfer continues over Bluetooth (about 1 to 2 Mbit/s). The data stays on Bluetooth only then, and the log says so with a line containing `FALLBACK to Bluetooth:` and the reason. The one exception is a transfer below 1,000,000 bytes: Nearby does not upgrade it either.

## What we have

| Piece | State |
|---|---|
| UKEY2, framing, payloads, sharing layer | Done, transport independent (`connection.cpp`) |
| BLE advertise 0xFE2C | Exists (`blez.cpp`), not verified against a real Android phone |
| BLE scan | Exists, only used to trigger an mDNS refresh |
| Bluetooth RFCOMM medium | Done (`BluezRfcommMedium`) |
| Upgrade handler | Done in `connection.cpp`, both roles (initiator offers, responder joins), Nearby switch semantics |
| Joining a Wi-Fi network | Done: `ConnmanJoiner` through the add-on (`JoinWifi`) |
| Hosting a Wi-Fi network | Written, not verified on a device: `WifiGroupProvider` through the add-on (`OfferWifi`) |
| Probe without LAN | Reports unavailable |

## Constraints found

- The Sailfish 5.1 SDK target has **no Qt5Bluetooth** and no `bluetooth/rfcomm.h`. It does have Qt5DBus
  and BlueZ 5 (the transport already talks to `org.bluez`).
- Raw `AF_BLUETOOTH` sockets would need our own SDP lookup. BlueZ's **Profile1** API does both: after
  `RegisterProfile(uuid)` BlueZ publishes the SDP record for a server role, and for a client role
  `Device1.ConnectProfile(uuid)` does the SDP lookup and RFCOMM connect, handing us the connected file
  descriptor in `Profile1.NewConnection`. QtDBus passes the fd as `QDBusUnixFileDescriptor`.
- `Connection` uses `QAbstractSocket` state and signals to detect connect, disconnect and errors, so the
  RFCOMM link is a `QAbstractSocket` subclass (the same trick `QSslSocket` uses). `Connection` is not
  changed.
- MediaTek scan behaviour: a full scan while associated becomes partial (full2partial) for about 60 s,
  and a scan of 10 or more channels is answered from the scan cache for about 7 s. The helper therefore
  scans the offered channel alone and at most 9 channels per request (docs/quickshare-bluetooth-addon-api.md).

## Design

### Phase A: Bluetooth RFCOMM link (this change)

- `FdLink`: `QAbstractSocket` subclass over a connected stream file descriptor (RFCOMM in
  production, `socketpair` in tests). Read and write through `QSocketNotifier`, own buffers, proper
  `disconnected` and `error` signals.
- `BluezRfcommMedium` (`Medium`): registers one BlueZ profile (server role, UUID above, `RequireAuthentication=false`,
  `RequireAuthorization=false`). Incoming `NewConnection` becomes `incomingLink`. `openLink()` returns an
  `FdLink` in connecting state and completes it from `ConnectProfile` and `NewConnection` for the target device.
  `unavailableReason()` says why when BlueZ, an adapter or the profile manager is missing.
- `QuickShareTransport`: owns the medium, accepts incoming Bluetooth links like LAN ones, routes `send()`
  by `Endpoint.medium`. `probe()` becomes available when **either** LAN or Bluetooth is usable, and
  `features()` reports each medium separately. The pairing code, accept and cancel flow is shared.
- **Discovery over Bluetooth:** see Verified results. Outgoing links do not use BlueZ at all (SDP plus raw RFCOMM); incoming links use the BlueZ Profile1 registration.

### Spike S-A1: capture what Android really does (needs an Android phone)

`mediashare-cli bt-spike` (added in this change):
- `listen`: register the profile and the BLE advertisement, log every incoming RFCOMM connection and hex
  dump the first 4 KiB the Android phone sends.
- `scan`: BLE scan, log address, RSSI and the raw 0xFE2C service data of every device, so we can
  decode how Android encodes the endpoint id, name hash and Bluetooth MAC.
Questions it answers: does Android connect to our UUID after we advertise, is the first frame an ordinary
`ConnectionRequest`, what does a receiving Android advertise, and does `ConnectProfile` to an unpaired
Android device succeed.

### Phase B: upgrade handler, receiving (Android sends)

Parse `WIFI_HOTSPOT` / `WIFI_DIRECT` offers, join the SSID with the password through connman
(`net.connman.Manager` `ConnectService` with an agent that supplies the passphrase, or a provisioned service), connect to
gateway and port, send the upgrade-ready frames, switch the stream. A Wi-Fi Direct group owner created by Android
is an ordinary AP to a legacy client, so no P2P stack is needed. Restore the previous Wi-Fi network
afterwards. Single radio: the previous network is dropped during the transfer, as on Android.

### Receiving: the Jolla hosts a Wi-Fi Direct group

When Android sends, the Jolla is the upgrade initiator (as Nearby: the receiver upgrades after it wrote
ACCEPT, and only when the total size is at least 1,000,000 bytes). It needs a network to offer. The root
add-on (`OfferWifi`, API version 3, `docs/quickshare-bluetooth-addon-api.md`) creates an access point on
the virtual interface `p2p-ms0` through the system wpa_supplicant, sets 192.168.49.1 and runs a second
udhcpd. `WifiGroupProvider` then listens on that address and `Connection` offers it:

1. WIFI_DIRECT {ssid, password, port, frequency, gateway 192.168.49.1} (Android must list medium 8 in its
   ConnectionRequest).
2. If the sender reports UPGRADE_FAILURE for WIFI_DIRECT and lists WIFI_HOTSPOT: the same access point is
   offered once more as WIFI_HOTSPOT (the next best medium, as in `bwu_manager.cc`).
3. Otherwise the data stays on Bluetooth, with `FALLBACK to Bluetooth: <reason>` in the log.

The group stays up until the connection closes. Open risk: starting an access point on a `__p2pgo`
interface of the MediaTek driver has never run; if wpa_supplicant never reaches `completed` the offer fails
with "access point did not start (state ...)" and the app falls back as above.

## Switching links (Nearby BwuManager semantics)

Reference: `bwu_manager.cc` of google/nearby. Both roles run the same code:

1. `switchWrite`: write LAST_WRITE on the old link (encrypted, next sequence number), then new writes go to
   the new link but are held. The old link is read until the peer's LAST_WRITE.
2. Peer LAST_WRITE: write SAFE_TO_CLOSE on the old link and release the held frames onto the new link. The
   secure channel and its sequence numbers continue across the two links.
3. Peer SAFE_TO_CLOSE (both exchanged): the switch is done. Write an unencrypted DISCONNECTION on the old
   link, read it until the peer's DISCONNECTION or its close, and only then close it (at the latest after
   10 s; bytes still unsent then are dropped and logged as `dropping N unsent bytes`). Nothing is closed at
   a fixed time. Closing a Bluetooth socket loses queued data on the remote side, so the peer must have
   proved it read our last frame first.
4. If the peer closes the old link during the switch, that counts as done (a Nearby peer closes only after
   it read our SAFE_TO_CLOSE).
5. There is no watchdog on the exchange except 30 s without any byte read from or written to the old link;
   it is restarted on every such byte. A forced switch goes through the same non-destructive close.
6. An unencrypted KEEP_ALIVE or DISCONNECTION on the secure channel is accepted, as Nearby does; any other
   undecryptable frame fails the connection.
7. End of transfer: the receiver disconnects once it has everything. The sender waits 60 s for that (as
   Nearby), with its idle timer stopped, then disconnects itself.

Log lines, all `quickshare: upgrade [+<ms> ms] ...`: offered, joined, connecting, introduction sent and
received, `switching: LAST_WRITE queued ... old backlog N bytes`, `old link: backlog drained`, `peer
LAST_WRITE received`, `SAFE_TO_CLOSE queued`, `peer SAFE_TO_CLOSE received`, `upgrade done (...)`
(`FORCED` after the 30 s timeout), the old link close lines. At the end `link bytes: <medium> tx N rx N,
wifi tx N rx N` shows whether the file data really went over Wi-Fi. A large backlog at `switching` and a
late `peer SAFE_TO_CLOSE received` mean the Bluetooth backlog was the delay. An early `backlog drained`
but no `peer SAFE_TO_CLOSE received` until the `FORCED` line means Android ignored our LAST_WRITE: look at
its logcat.

### Encryption on the upgraded link (Nearby P2P_POINT_TO_POINT)

- The initiator's UPGRADE_PATH_AVAILABLE carries `supports_disabling_encryption` (field 7) = true; the
  CLIENT_INTRODUCTION of the responder carries `supports_disabling_encryption` (field 2 of message
  field 3) = local support and offer flag. The responder writes plain frames on the new link iff that
  flag is true; the initiator decides from the flag it reads. A peer that omits the flag means encrypted.
- The old link stays encrypted for LAST_WRITE and SAFE_TO_CLOSE and ends with a plain DISCONNECTION. The
  held frames, payload chunks, keep-alives and the final DISCONNECTION go plain on the new link. The
  SecureChannel sequence numbers are simply not used there.
- Reading stays decrypt-first: a plain OfflineFrame fails `SecureChannel::decrypt` while parsing, before
  the HMAC, and an encrypted frame cannot pass for a plain one. On a link negotiated plain every plain
  frame is handled (a KEEP_ALIVE without ack is answered plain); a frame that decrypts makes us log it
  and encrypt from then on (we mirror a peer that evidently encrypts); a frame that is neither fails
  the connection.
- `MEDIASHARE_QS_KEEP_ENCRYPTION=1` turns the plain upgrade off (A/B control, and the fallback if the
  closed-source Android rejects plain frames).

### Bluetooth backlog, idle timer, join timer

- While the payload still goes over Bluetooth (before an offer, or after a failed join) the sender uses
  4 KB chunks and a user-space queue of at most 8 KB. LAST_WRITE therefore never waits behind more than
  about 12 KB (queue plus the kernel buffer). Before this, a 512 KB queue behind a slow RFCOMM link
  delayed LAST_WRITE by 43 s (run C, handover stall). After the switch the Wi-Fi socket gets 64 KB chunks
  and a 512 KB backlog again.
- Any byte read on any device resets the idle timer, and so does progress on the old link during the
  switch, so a long switch is not mistaken for an idle connection.
- The app's join timer is 42 s: longer than the joiner's 40 s D-Bus timeout, which is longer than the
  helper's 37 s, so the app always waits for the helper's answer.
- A newer UPGRADE_PATH_AVAILABLE while the sender is still joining replaces the running join (LeaveWifi,
  then JoinWifi for the new offer) without sending UPGRADE_FAILURE. Offers that arrive later in the
  sequence are still ignored.
- Diagnostics (sender): progress lines on a TCP link end with `kernel queue N KB` (SIOCOUTQ), one line
  `kernel queue drained +X s after the last chunk was queued` says when the peer's TCP took everything,
  and the throughput line adds `delivered to the peer's TCP at X MB/s`. If the receiver finishes long
  after the drain line, the delay is inside the peer, not in our send path.

### Phase D: discovery polish

Fast advertisement format and device name visibility, BLE scan driven discovery for senders, auto
re-advertise while the app is in the foreground.

## Risks

- Wire details (BLE advertisement layout, Bluetooth discovery of an Android receiver, upgrade frame
  fields) come from reverse engineered sources. Phase A starts with the spike for that reason.
- `ConnectProfile` may require pairing on some BlueZ builds. If so, fall back to a one-time pairing prompt
  or an `org.bluez.Device1.Connect` first.
- Bluetooth classic throughput and the BlueZ audio stack can interfere; keep the link idle-timeout
  and keep-alive behaviour as for LAN.
- All on-device checks need an Android phone and are run only with the user's go-ahead.
- The closed-source Android may handle encryption on the upgraded link differently from the open-source
  code (the slow end-to-end rate of the first runs fits a per-frame cost after the TCP socket). The
  negotiated plain link is the Android-to-Android behaviour; `MEDIASHARE_QS_KEEP_ENCRYPTION=1` gives a
  one-build A/B run, and the kernel queue lines tell which side holds the data.

## Tests

Offline (no radio): `FdLink` and a full `Connection` sender to receiver transfer over a `socketpair`
(proves the protocol stack runs on a non-TCP stream), UUID derivation, transport `probe()` with no LAN
but a usable Bluetooth medium. On device: S-A1 spike, then an Android to Jolla and Jolla to Android
transfer with Wi-Fi off on both.

New offline cases in `tests/test_quickshare_upgrade.cpp`: `plainLinkAfterUpgrade`,
`encryptedLinkWhenOfferDisallows`, `encryptedLinkWhenSenderDisallows` (a TCP tap records the new link),
`backlogAfterFailedJoinDoesNotStallSwitch` (rate-limited Bluetooth stand-in),
`slowJoinWithinHelperBudget`; `tests/test_wifiscanplan.cpp` covers the helper's channel plan.
Measurement tooling: `mediashare-cli bt-spike bench loop|send|sink|gen` (see the header of
`src/cli/main.cpp`).

## Verified results, throughput and handover run

Date of the owner's live run: (not yet run). Jolla to Android, 20 MB, no shared network: end-to-end MB/s,
`kernel queue drained` offset, time from join to `upgrade done`, JoinWifi time. To be filled in by the owner.
