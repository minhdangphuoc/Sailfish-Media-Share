# Media Share: implementation plan

Status: draft for owner review, 2026-11-10.
Basis: three research reports (LocalSend, Quick Share, AirDrop). Nothing has been tested on a device yet; items marked *unverified* are settled by the spikes in section 5.

## 1. Decisions in brief

| Topic | Decision |
|---|---|
| v1.0 scope | LocalSend send and receive, plus a browser "web share" page for peers without an app |
| Quick Share | v1.1 (receive) and v1.2 (send, BLE wake), only if spike S2 passes on Pixel and Samsung |
| AirDrop | Not viable on stock Sailfish phone Wi-Fi. Present as a transport that is off by default, marked experimental, and reports "unavailable" with the reason. A working path exists only if spike S5 (owly with a USB Wi-Fi dongle on a Sailfish device) or S4 (LAN without AWDL) passes |
| Seamlessness | One merged device list across all enabled protocols; each protocol switched on or off live in Settings; unsupported protocols show as unavailable with a reason instead of failing |
| iPhone interop | LocalSend app on the iPhone, or the web share page |
| Code base | New C++/Qt core. harbour-localsend (MIT) is a reference and a source of snippets, not a fork base |
| Distribution | Chum first, OpenRepos second. No Harbour build of the full app |
| Project licence | BSD-3-Clause (owner to confirm, see section 9) |
| Effort to v1.0 | 9.5 to 11 weeks, one developer |

## 2. Goals and non-goals

Goals
- Send files from the Sailfish share menu and from the app to nearby devices.
- Receive files in the background, with an accept prompt, without the app being open.
- One UI and one transfer model for every protocol; the user picks a device, not a protocol.
- Adding a protocol means adding one transport class, with no UI changes.
- Each protocol can be enabled or disabled in Settings at any time; the daemon starts or stops that protocol's listener, discovery and firewall use without a restart.
- Adaptive behaviour: a protocol that cannot work on this device or network is shown as unavailable with the reason, and never produces an error during normal use.

Non-goals
- A working AirDrop in v1; AWDL; Contacts Only modes of AirDrop or Quick Share (both need vendor-signed credentials).
- Quick Share upgrades to hotspot, Wi-Fi Direct or WebRTC. LAN TCP only.
- Transfers over the internet, cloud relay, accounts.
- Harbour compliance for the daemon.

## 3. Architecture

### 3.1 Processes

- `media-shared`: systemd user service. Owns all sockets, discovery, crypto, file I/O and the transfer queue. Runs only while "Receive" is on or a transfer is active, then exits.
- `media-share`: Silica UI. No protocol code. Talks to the daemon over the session D-Bus.
- Share plugin: Sailfish share-menu entry that hands file URLs to the daemon and opens the device picker.
- `libmediashare` (static): the shared core, linked into the daemon and the unit tests.

D-Bus API (`org.mediashare.MediaShare`): `Peers` model (added/removed/changed), `Send(peerId, files)`, `Accept(transferId)`, `Reject`, `Cancel`, `Transfers` with progress signals, `Settings`, and `Protocols` (per protocol: enabled, state, reason; `SetProtocolEnabled(id, bool)`; change signal). Incoming requests raise a system notification with Accept and Decline actions, so the UI does not have to be running.

### 3.2 Transport interface

Transports are compiled-in C++ classes, not runtime-loaded plugins. Runtime loading buys nothing with three protocols and one maintainer.

```cpp
class Transport : public QObject {
    virtual QString id() const = 0;                 // "localsend", "quickshare", "airdrop"
    virtual Capabilities capabilities() const = 0;  // send, receive, pin, text
    virtual Availability probe() = 0;               // cheap, re-run on network/Bluetooth change
    virtual void start() = 0;                       // open listener, start discovery
    virtual void stop() = 0;                        // close sockets, drop peers, cancel own sessions
    virtual QList<PortRule> ports() const = 0;      // what the firewall must allow while started
    virtual TransferSession *send(const Peer &, const QList<FileItem> &) = 0;
signals:
    void availabilityChanged(Availability);
    void peerFound(Peer); void peerLost(QString peerId);
    void incomingRequest(TransferSession *);        // core asks the user, then accept()/reject()
};
```

`Availability` is `{Available | Degraded | Unavailable, reasonCode, reasonText}`. Examples: LocalSend `Unavailable: no Wi-Fi connection`; Quick Share `Degraded: Bluetooth advertising not supported, open Quick Share on the other phone first`; AirDrop `Unavailable: this device's Wi-Fi does not support AWDL`.

A `TransportManager` in the core owns every transport and runs one small state machine per protocol: `Disabled → Unavailable | Starting → Running (or Degraded) → Stopping`. It reacts to three inputs: the user's switch, the global Receive mode, and `probe()` results after connectivity or Bluetooth changes. A protocol moves between Running and Unavailable by itself as the network changes; the user's switch is remembered. Failure to start one transport never affects the others.

Shared model, owned by the core:
- `Peer`: id, display name, device type, transport id, addresses, fingerprint, last seen. The `PeerRegistry` merges peers from all running transports into the single list the UI shows. Every entry carries its protocol tag. A device reachable over two protocols appears once with both tags and a preferred transport (LocalSend first, as the most reliable); merging is by fingerprint where available, otherwise by address plus name, and when unsure the entries stay separate. Stopping a transport removes its peers from the list at once.
- `TransferSession`: direction, peer, file list, state machine (`Pending → AwaitingAccept → Transferring → Done | Failed | Cancelled | Rejected`), per-file and total progress.
- `FileSink` / `FileSource`: streaming to and from disk in bounded chunks. No transport ever holds a whole file in memory.

### 3.3 Network building blocks

- HTTP: hand-written HTTP/1.1 server and client on `QTcpServer` + `QSslSocket` (no QtHttpServer on Qt5). The surface is about six endpoints. Strict limits: header size, request line, Content-Length required for upload, idle timeouts. Fuzz-tested.
- TLS: self-signed certificate generated with OpenSSL on first start; key stored mode 0600 in the daemon data directory.
- mDNS (for Quick Share): embedded responder and browser. Do not depend on Avahi being installed.
- Crypto: OpenSSL from the device (P-256, HKDF, AES-256-CBC, HMAC-SHA256, SHA-256).
- Protobuf (Quick Share): nanopb, statically linked, so there is no dependency on a device protobuf package.

### 3.4 Storage

- Incoming files: `~/Downloads/` by default, configurable. Written as `name.part`, renamed on completion, name collisions get a numeric suffix. File names from peers are sanitised (no path separators, no leading dot, length cap).
- History: SQLite in the daemon data directory. Settings (device alias, receive mode, save directory, PIN): one config file owned by the daemon.
- Auto-accept and trusted devices were removed by owner decision: every incoming transfer is confirmed by the user and nothing is remembered.

### 3.5 Sailjail

- UI: sandboxed. Permissions: `Internet`, `Documents`, `Downloads`, `Pictures`, `Videos`, `Music`.
- Daemon: sandboxed with its own profile and the same permissions plus `Bluetooth` (from v1.2), provided spike S1 shows multicast and the listening port work inside the sandbox. If not, the daemon runs unsandboxed, which Chum and OpenRepos allow. *Unverified.*

### 3.6 Firewall

Baseline: the package installs a firewall drop-in allowing each protocol's ports on Wi-Fi only (LocalSend TCP and UDP 53317; Quick Share is pinned to one fixed TCP port instead of its usual dynamic port, so the rule can be static; mDNS UDP 5353). Preferred mechanism: a connman `firewall.d` configuration file, which needs no root helper at run time. *Unverified; confirmed in S1.* Fallback: an RPM `%post` script adding iptables rules. Never open a port on cellular.

Live behaviour: when a protocol is disabled or unavailable its sockets are closed, so an allowed port has nothing behind it. S1 also checks whether rules can be added and removed at run time by the user daemon (connman D-Bus, or a minimal root helper started over the system bus that accepts only the fixed port set from `ports()`). If that works, rules follow the protocol switch exactly; if not, the static drop-in plus closed sockets is the shipped behaviour and Settings says so honestly.

### 3.7 Settings and UX

Main page: one list, "Nearby devices", fed by the merged `PeerRegistry`. Each row shows device name, device type icon and a protocol tag (text label such as "LocalSend", "Quick Share"; two tags if reachable both ways). Tapping a device sends with the preferred transport; long-press offers the other one. The user is never asked to choose a protocol first. If no protocol is running, the placeholder explains why and links to Settings. The share-menu picker is the same list.

Settings page:
- Receive mode: off, while the app is open, visible for 10 minutes, always on.
- Protocols: one row per protocol with a switch and a status line taken from `Availability`:
  - LocalSend: on by default.
  - Quick Share: on by default from v1.1; shows the degraded note when BLE advertising is missing.
  - AirDrop: off by default, labelled "Experimental". Until S4 or S5 passes, the switch is disabled and the status line reads "Not available: requires AWDL, which this device's Wi-Fi does not support". With the dongle add-on, the reason names what is missing (add-on, adapter, or `awdl0`).
- A switch that is on while the protocol is unavailable stays on and greyed, with the reason; the protocol starts by itself when the condition clears (for example Wi-Fi reconnects).
- Device name, save folder, PIN, history.

Switching a protocol takes effect within a second and does not interrupt transfers on other protocols. Disabling a protocol with a transfer in progress asks for confirmation, then cancels it.

### 3.8 Distribution

- Chum is the primary channel (built on the public OBS, aarch64/armv7hl/i486). OpenRepos carries the same RPMs.
- Harbour is ruled out for the full app: a background daemon, a firewall drop-in and BlueZ advertising all fall outside its rules. A send-only Harbour build is possible later but is not planned; harbour-localsend already covers that niche.

## 4. Per-protocol approach

### LocalSend: ship in v1.0

- Implement protocol v2.2 (payload version "2.0") independently from the spec: multicast announce on 224.0.0.167:53317, `register`, `prepare-upload` (with PIN), `upload` (parallel files), `cancel`, and `prepare-download`/`download` for the web share page.
- Join the multicast group per interface on `wlan0`, and re-join on every connectivity change. Always run the HTTP `/register` subnet-scan fallback when multicast finds nothing within 2 s, because Wi-Fi power-save may filter multicast.
- Verify sha256 when the sender provides it. HTTPS by default; accept plain HTTP peers only if the peer announces it.
- harbour-localsend: read its source for two days during S1. Reuse MIT-licensed pieces that are good (with attribution); do not inherit its structure, because its receive path and daemon are unverified.

### Quick Share: v1.1 receive, v1.2 send, gated by S2

- LAN only: mDNS `_FC9F5ED42C8A._tcp`, TCP, UKEY2 handshake, SecureMessage framing, Introduction and PayloadTransfer frames. "Everyone" visibility only.
- Receive first: it is the smaller half and exercises the whole crypto stack.
- BLE wake through BlueZ `LEAdvertisingManager1` is required for Android phones to show us reliably; it lands with send in v1.2. Until then the UI tells the user to open Quick Share on the Android side first. *BlueZ advertising on device is unverified (S3).*
- Protos come from google/nearby (Apache-2.0). NearDrop (Unlicense) is the behavioural reference. rquickshare is GPL-3.0: read for understanding only, copy nothing.
- User-facing wording: "Quick Share compatible". No Google or Samsung logos.

### AirDrop: experimental transport, off by default, no function until S4 or S5 passes

Verdict: still not viable on the built-in Wi-Fi of a Sailfish phone. The only credible route to real iPhone transfers is AWDL on an external USB Wi-Fi dongle, driven by owly; that is an enthusiast feature, decided by spike S5.

- owly (github.com/t4t5/owly, Rust, MIT, about 3.3k stars, 114 commits) is the strongest reference and the only reported implementation doing real AirDrop with iPhones from Linux under a compatible licence. As reported: a root system service `owlyd` takes over a Wi-Fi card, runs AWDL and exposes `awdl0`; the AirDrop logic runs as a normal user over that interface. Three crates (owly-awdl, owly-airdrop, owly-radio) and three radio modes: shared (access point must be on channel 6, 44 or 149), exclusive (normal Wi-Fi off), active monitor. The iPhone must be in "Everyone for 10 minutes". It needs root, NetworkManager, systemd and TCP 8771 open on `awdl0`. Supported hardware is desktop and laptop cards (Intel, Realtek, MediaTek, Atheros) with mixed results; no phone chipsets are listed and Sailfish is not mentioned. It is slow on channel 6 and some iPhones stop responding. *Not reviewed or run by us yet.*
- Obstacles on Sailfish, all to be settled by S5: the phone kernel may lack mac80211 and the dongle's driver, and loading modules may be impossible on a vendor kernel; Sailfish uses connman, not NetworkManager, so `owlyd`'s network-manager coupling must be bypassed or patched; USB host mode must power the dongle; the dongle should be used in exclusive or monitor mode so the phone's own Wi-Fi keeps its normal connection.
- Integration if S5 passes: do not link owly into the daemon and do not reimplement AWDL. Ship `owlyd` as a separate optional package (`media-share-airdrop`, root system service, Chum/OpenRepos only), keeping the main package free of root code. `AirDropTransport` talks to it over its interface, and `probe()` reports `Available` only when the add-on is installed, a supported dongle is plugged in and `awdl0` is up; otherwise `Unavailable` with the specific reason ("AirDrop add-on not installed", "no supported Wi-Fi adapter connected"). The firewall rule for TCP 8771 is scoped to `awdl0` and shipped by the add-on.
- AWDL is not available on Sailfish phone Wi-Fi hardware, and Contacts Only needs Apple-signed records.
- v1.0 ships an `AirDropTransport` stub: it implements `probe()` only (checks for an AWDL-capable interface, finds none, returns `Unavailable` with the reason). This costs about a day, exercises the adaptive path end to end, and makes the Settings row truthful.
- Spike S4 (half a day) checks whether an iPhone in "Everyone for 10 minutes" is reachable over ordinary LAN mDNS. If it is, build an experimental send-only transport after v1.2 (M6); it stays off by default and labelled experimental. If not, the stub and its "unavailable" row remain and the topic is closed.
- OpenDrop (github.com/seemoo-lab/opendrop) and OWL are GPL-3.0 and unmaintained: protocol reference only, no code copied.
- Secondary reference, for the LAN-only path: github.com/benitbuhner/airdrop-for-everything (Rust, MIT, so compatible with this project's licence). As reported, its core covers mDNS `_airdrop._tcp`, TLS, the HTTP endpoints, binary plists and DVZip/cpio framing, with the link layer kept separate. Its LAN mode works without AWDL only against other instances of itself or Macs with `BrowseAllInterfaces` set; it cannot discover iPhones without an AWDL driver (on Linux: OWL or brcmfmac-awdl, plus root). It is very early (5 commits, no releases, BLE stubbed). *Not reviewed by us yet.*
- For the LAN-only path (no AWDL): link the Rust core through a C ABI, or reimplement in C++? Decision: reimplement in C++, using it as the reference. (The AWDL path is different: there owly runs as separate processes, as described above.) Reasons: by M6 the daemon already has mDNS, TLS and HTTP, so the AirDrop-specific remainder is small (binary plist, cpio/gzip framing, three endpoints); a Rust toolchain across three architectures on OBS, a second TLS and mDNS stack in the same process, and a dependency on a 5-commit project without releases cost more than they save. Exception: during S4 and early M6, run the Rust project unmodified on a Linux laptop as a known-good peer and test tool. Revisit linking only if the project matures and gains a stable C API.
- Discovering iPhones needs AWDL. The realistic ceiling without AWDL is Macs with `BrowseAllInterfaces` and other instances of that project; with AWDL it is a dongle-equipped device and an iPhone in Everyone mode. Either way the transport stays experimental and off by default.

## 5. Spikes to run first (M0, 1.5 weeks)

| # | Question | Method | Pass means |
|---|---|---|---|
| S1 | Does LocalSend networking work on a real Sailfish device? | Throwaway Qt program: multicast join on `wlan0`, announce, TLS server on 53317 with `QSslSocket` on the device's Qt, firewall drop-in, run inside and outside Sailjail, screen off for 10 min. Test against desktop LocalSend. Review harbour-localsend source. | Desktop sees the phone and completes a TLS `register`. Decides firewall mechanism, daemon sandboxing, and how much MIT code to reuse |
| S2 | Do Pixel and Samsung phones talk to a third-party LAN receiver? | Run NearDrop (Mac) and rquickshare (Linux desktop) unmodified against a Pixel and a Samsung on the same Wi-Fi. Record what makes each phone list the receiver. | Both phones can send a file to at least one of them. If Samsung fails, v1.1 ships as Pixel/stock Android only, or is dropped |
| S3 | Can the device advertise BLE through BlueZ? | `LEAdvertisingManager1.RegisterAdvertisement` over D-Bus with the Quick Share service data; watch whether a Pixel then lists an mDNS receiver. | Advertisement visible in a scanner app and the Pixel reacts |
| S4 | AirDrop without AWDL? | iPhone in Everyone mode on the same Wi-Fi: `avahi-browse _airdrop._tcp`, `curl` `/Discover`, with and without a BLE trigger from a Linux laptop. Also run airdrop-for-everything in LAN mode on the laptop against the iPhone and against a Mac with `BrowseAllInterfaces` set. | An `_airdrop._tcp` record from the iPhone appears on the LAN and `/Discover` answers. Expected result is a fail for iPhone; a Mac-only pass makes M6 a low-priority, Mac-only experiment |

| S5 | Does owly give real AirDrop on a Sailfish device with a USB Wi-Fi dongle? | Time-box: 3 days, off the critical path. Stage A (laptop): run owly unmodified on a Linux laptop with a dongle from its supported list, send to and receive from an iPhone in Everyone mode; note speed and radio mode. Stage B (phone), only if A passes: plug the same dongle into a Sailfish device through USB OTG; check that the kernel has mac80211 and the driver (or can load them), that the interface supports monitor mode and injection, that `owlyd` builds for aarch64 and starts without NetworkManager, that `awdl0` comes up and the phone's own Wi-Fi stays connected; then transfer a file. | A passes: owly is confirmed as the reference and test peer. B passes on at least one device: M6 becomes the dongle add-on. B fails (expected on most vendor kernels): AirDrop stays a stub, and the result is documented per device |

S1 blocks everything. S2 to S4 are independent and only affect v1.1 and later; run them in the same fortnight so the roadmap is settled once. S5 needs a purchased dongle and does not block any release.

## 6. Milestones

| Phase | Content | Effort | Exit criteria |
|---|---|---|---|
| M0 | Spikes S1 to S4 (S5 in parallel when the dongle arrives), repo skeleton, OBS build, CI | 1.5 wk | Spike results written down; go/no-go for Quick Share and AirDrop |
| M1 | Core model, `TransportManager` with per-protocol state machine and `probe()`, `PeerRegistry`, D-Bus API, HTTP/TLS client, LocalSend discovery and send, minimal UI with the unified list. A fake in-process test transport proves the multi-protocol paths before a second real protocol exists | 3 wk | Send 1 file and 20 mixed files (one of 2 GB) to desktop and Android LocalSend; cancel works; unit tests show peers from two transports merged and tagged in one list |
| M2 | HTTP server, LocalSend receive, daemon lifecycle, notifications, firewall and Sailjail packaging, live start/stop of a protocol | 2.5 wk | Receive with the app closed and the screen off; toggling LocalSend off closes port 53317 within 1 s and clears its peers, on restores both, no daemon restart; Wi-Fi off shows "unavailable" and recovery is automatic; 0.1 beta on Chum testing |
| M3 | Share-menu plugin, web share page, Settings page with protocol rows and reasons, AirDrop stub, history, PIN, translations, fuzzing of the HTTP parser | 2.5 wk | Full LocalSend rows of the test matrix pass; AirDrop row shows experimental and unavailable with its reason; no crash in 24 h fuzz run; v1.0 released |
| M4 | mDNS, UKEY2, SecureMessage, Quick Share receive as a second live transport | 3 to 5 wk | Pixel and (if S2 allowed) Samsung send files to the Sailfish phone; a device running both LocalSend and Quick Share appears once with two tags; each protocol toggles independently during a transfer on the other; v1.1 |
| M5 | Quick Share send, BLE wake, degraded state when advertising is missing | 3 to 4 wk | Sailfish sends to Pixel; phone appears in Android's list without manual steps; on a device without LE advertising the row reads "degraded" with the reason; v1.2 |
| M6 | AirDrop experimental. If S5 passed: optional add-on package with `owlyd`, connman adaptation, transport glue, dongle detection in `probe()` (3 to 5 wk, high uncertainty). If only S4 passed: LAN-only send, C++ port guided by airdrop-for-everything (2 to 3 wk) | unscheduled | Only if S4 or S5 passed; off by default; a file goes each way between the Sailfish device and the Apple device class the spike showed reachable; unplugging the dongle turns the row to "unavailable" without errors |

v1.0 is reached after M3: 9.5 to 11 weeks including contingency (the adaptive layer adds about one week over a LocalSend-only build). M4 and M5 add 6 to 9 weeks.

## 7. Risks and mitigations

| Risk | Mitigation |
|---|---|
| Multicast dropped by Wi-Fi power-save or the sandbox | Subnet-scan fallback is mandatory in M1; re-announce on screen-on and on connectivity change |
| TLS interop problems with the device's old Qt | Tested in S1; fallback is to drive OpenSSL directly behind the same socket interface |
| Firewall drop-in mechanism not available on all OS versions | S1 on the oldest supported release; `%post` iptables fallback |
| Hand-written HTTP server is an attack surface on an open port | Tiny endpoint set, hard limits, fuzzing, no directory listing, port closed when Receive is off, Wi-Fi only |
| Unprompted file drops from strangers on public Wi-Fi | Always prompt; receive mode has a timeout option; optional PIN |
| Samsung Quick Share ignores third-party receivers | Decided by S2 before any Quick Share code is written |
| BlueZ LE advertising missing on some devices | Quick Share receive still works with manual wake; documented per device |
| Battery drain from an always-on daemon | Daemon exits when Receive is off and idle; default receive mode is "while the app is open" plus a timed "visible for 10 minutes" |
| Wrong merge shows two devices as one, or sends over the wrong protocol | Merge only on strong evidence (fingerprint, or address plus name); otherwise keep separate rows; long-press always exposes the transport choice |
| Live firewall changes impossible without root | Static Wi-Fi-only drop-in plus closed sockets is the baseline; run-time rules only if S1 finds a safe mechanism |
| An "AirDrop" row that never works disappoints users | Labelled experimental, off by default, with a plain reason; store description states that AirDrop is not supported |
| Sailfish vendor kernel cannot drive a USB Wi-Fi dongle, or owly depends on NetworkManager | S5 is time-boxed to 3 days with a laptop stage first; failure costs nothing in v1.0 to v1.2 |
| Root system service for AWDL widens the attack surface | Separate optional package, never installed by default; main package stays root-free |
| LocalSend spec licence is unstated | Implement from the spec text only; copy no spec-repo files into the tree |
| Protocols change under us | Transport isolation; version negotiation is already part of LocalSend; pin tested peer versions in the release notes |

## 8. Testing matrix

Each cell covers: discovery both ways, one small file, 20 mixed files, one file over 2 GB, cancel from each side, reject, and Wi-Fi drop mid-transfer.

| Peer | LocalSend send | LocalSend receive | Web share | Quick Share receive | Quick Share send |
|---|---|---|---|---|---|
| Desktop LocalSend (Linux, Windows, macOS) | v1.0 | v1.0 | v1.0 (browser) | n/a | n/a |
| Pixel (stock Android) | v1.0 | v1.0 | v1.0 | v1.1 | v1.2 |
| Samsung (One UI) | v1.0 | v1.0 | v1.0 | v1.1 if S2 passes | v1.2 if S2 passes |
| iPhone | v1.0 | v1.0 | v1.0 (Safari) | n/a | n/a |
| Second Sailfish device | v1.0 | v1.0 | v1.0 | v1.1 | v1.2 |

Adaptive checks, run on every release: toggle each protocol on and off with peers visible and with a transfer running on another protocol; Wi-Fi off and on; Bluetooth off and on; a peer reachable over two protocols; all protocols off. Expected each time: correct status line and reason in Settings, the unified list updates within 2 s, no error dialog.

Sailfish side: one aarch64 device on the current release, one on the oldest supported release, plus the emulator (i486) for UI only. Automated: unit tests for parsers, state machines and crypto vectors (UKEY2 vectors from google/nearby); a loopback integration test running two daemons against each other in CI; a desktop LocalSend CLI implementation as an interop peer in CI.

## 9. Licensing

- Project: BSD-3-Clause, matching Sailfish convention and compatible with MIT, Apache-2.0 and Unlicense inputs.
- Consequence: no GPL code may be copied. OpenDrop (github.com/seemoo-lab/opendrop, GPL-3.0), OWL and rquickshare are protocol references only. If the owner prefers GPL-3.0-or-later, this restriction goes away, at the cost of a copyleft app.
- Third-party inputs: harbour-localsend (MIT, attribution kept), google/nearby protos (Apache-2.0, NOTICE file), NearDrop (Unlicense), nanopb (zlib), owly (MIT, primary AirDrop reference; redistributed unmodified or patched in the optional add-on with its licence text), airdrop-for-everything (MIT, reference for the LAN-only path; attribution if any code is ported). The licence of the embedded mDNS library and of the LocalSend app (reported Apache-2.0, unverified) are checked in M0.
- Trademarks: "LocalSend", "Quick Share" and "AirDrop" appear only descriptively ("compatible with"). The working name is "Media Share" (no "Jolla" in the name). Final name to be decided later.

## 10. Open questions for the owner

1. Final app name and D-Bus prefix. The working name is "Media Share" with the placeholder prefix `org.mediashare`; revisit if it becomes an official Jolla product.
2. BSD-3-Clause or GPL-3.0-or-later?
3. Oldest Sailfish OS release to support, and is armv7hl still required?
4. Which test devices are on hand: Pixel model, Samsung model, iPhone, and which Sailfish devices?
5. Default receive mode: off, while the app is open, or always on?
6. Is Quick Share worth 6 to 9 further weeks if S2 shows Samsung does not cooperate, leaving Pixel only?
7. Should the maintainer of harbour-localsend be approached about collaboration before v1.0 is published?
8. Is a later send-only Harbour build wanted?
9. Is a small root helper acceptable if it is the only way to change firewall rules live, or is the static Wi-Fi-only rule with closed sockets enough?
10. Should the AirDrop row be visible (disabled, with its reason) in v1.0, or hidden until S4 passes? The plan assumes visible.
11. Is a dongle-only AirDrop add-on (root service, enthusiast audience) worth 3 to 5 weeks if S5 passes? Which Sailfish device and which USB Wi-Fi dongle should S5 use?

## 11. Owner decisions and chipset findings (added 2026-11-10)

### Licensing of third-party AirDrop components
The owner has decided that licensing is not a blocker for third-party AirDrop components (owly, OWL, OpenDrop and similar, including GPL ones). They are not built into Media Share. The user installs them separately, and the app only talks to them through their interfaces. Consequences:
- The main package contains no code from these projects, so section 9's "reference only" restriction applies to the main app's source tree, not to the separate add-on.
- The AirDrop add-on stays a separate package that the user installs on purpose. The app detects it at run time (`probe()`), and the AirDrop row reads "Unavailable: AirDrop add-on not installed" until it is there.
- Each add-on ships its own licence text. Keep the add-on's source and licence terms separate from the main app.

### Distribution: Jolla Store
The owner wants the app, and the add-on, available in the Jolla Store. Section 3.8 currently says Harbour is ruled out for the full app. That assumption came from the plan author and was never checked against the current Harbour rules. Open items:
- Check the current Harbour rules for background daemons, firewall rules, Bluetooth advertising and root services.
- A root system service (AWDL / owlyd) very likely cannot ship through Harbour. If so, the main app goes to the Jolla Store and the root add-on goes to Chum / OpenRepos, with the app showing a link and the reason.
- If the Harbour rules forbid the daemon or firewall change for the main app too, decide between a reduced Harbour build (send, and receive only while the app is open) and a full build outside the Store.

### Chipset research (from the device survey)
Only the device list and status, plus Jolla C and C2 specs, were verified. Chip and driver names are unverified and must be confirmed on a device with `iw list`, `lsmod`, `dmesg` and `bluetoothctl`.
- AWDL is not feasible on any current Sailfish device. Qualcomm, MediaTek and Unisoc phone Wi-Fi are vendor-driver stacks without usable monitor-mode injection. Only Broadcom-based older or community devices are even candidates, and all of those are EOL or community.
- Wi-Fi Direct and Wi-Fi Aware: unlikely to be exposed on Sailfish. Do not plan around them.
- Multicast may be dropped in suspend on Qualcomm drivers (qcacld, Prima). Keep the subnet-scan fallback and a manual add-by-IP entry. This raises the priority of spike S1's screen-off test.
- BLE advertising: Bluetooth 5 class devices (Xperia 10 II and later, Jolla C2) are the likely candidates. Jolla 1, Jolla C and Jolla Tablet are Bluetooth 4.0 class and unlikely. Whether Sailfish's BlueZ exposes it is spike S3.
- USB OTG Wi-Fi dongle for spike S5 depends on the vendor kernel having the dongle driver. Best candidates to try: Xperia 10 II to V. The Jolla Tablet, Jolla 1 and Jolla C are not plausible.
- Test first on an Xperia 10 III or newer and on the Jolla C2 (current release).

## 12. Licence concerns (to settle later)

Decision of 2026-11-10: the working name is "Media Share", and the project licence is left open. This section only marks where licensing could matter, so it can be reviewed later. Nothing here is legal advice.

| Where | Concern | Status |
|---|---|---|
| Project licence (section 9) | BSD-3-Clause is only an assumption. If GPL-3.0 is chosen instead, the "no GPL code in the main tree" restriction goes away | Open |
| LocalSend spec repo (github.com/localsend/protocol) | No licence stated on the page, so copying files from it is unsafe. Plan: implement from the spec text, copy nothing | Open, check the repo |
| LocalSend app repo (github.com/localsend/localsend) | Reported Apache-2.0, not verified | Check before reusing anything |
| harbour-localsend (MIT) | Safe to reuse with attribution, but check the LICENSE file and the code's own third-party parts | Check in S1 |
| google/nearby protos (Apache-2.0) | NOTICE file and attribution required | Fine, keep a NOTICE file |
| NearDrop (Unlicense) | Public domain, behavioural reference | Fine |
| rquickshare (GPL-3.0) | Copying code into a non-GPL main tree would force GPL on it | Reference only, copy nothing |
| OpenDrop and OWL (GPL-3.0) | Same. Never copied into the main tree. Used only as external add-ons the user installs (section 11) | Settled by section 11 |
| owly (MIT), airdrop-for-everything (MIT) | Compatible. Keep licence text and attribution if any code or binary is redistributed in the add-on | Fine |
| nanopb (zlib), embedded mDNS library | zlib is fine. The mDNS library is not chosen yet, so its licence is unknown | Check when chosen |
| Trademarks: LocalSend, Quick Share, AirDrop | Use only descriptively ("compatible with"). No Google, Samsung or Apple logos, names or icons in the app or store listing | Review before publishing |
| Reverse-engineered protocols (AirDrop, Quick Share) | No public licence grant from Apple or Google, and they can change or block third-party clients. Legal and terms-of-service risk is unassessed | Review before publishing |
| AirDrop Contacts Only | Needs Apple-signed credentials taken from Apple devices. Not shipped, and a legal grey area | Out of scope |
| Jolla Store (Harbour) | Store rules and licence requirements for apps and for third-party add-ons are not checked | Check current rules |

## 13. Priority update (2026-11-10)

Owner direction: focus on LocalSend and Quick Share first. AirDrop is experimental and comes last.

- Order of work: LocalSend (M1-M3, v1.0), then Quick Share (M4-M5, v1.1-v1.2), then AirDrop (M6, experimental, off by default).
- Quick Share is a committed target, not an optional extra. Spike S2 (Pixel and Samsung against a third-party receiver) still runs early, but it only decides how much Samsung support to promise, not whether Quick Share is built. If Samsung does not cooperate, ship Pixel and stock Android first and document it.
- Quick Share spikes S2 and S3 (BLE advertising through BlueZ) move to the front of M0, next to S1.
- AirDrop work is paused: the owly patch set and the add-on package (section 11, spike S5) are not started. The AirDrop row stays an "unavailable" stub with a reason. Revisit after v1.2.
- The adaptive settings and unified device list are unchanged. Quick Share must plug into the same transport interface, so the core is built for two real protocols from M4, with the fake transport covering the multi-protocol paths until then.

## 14. Quick Share scope: Android only (2026-11-10)

Owner decision: support Android Quick Share only. Samsung-specific handling is out of scope.

- Target: Google Quick Share on Android (tested on a Nothing Phone). Samsung phones are not a supported target. They may work, since the merged Quick Share client uses the same protocol, but nothing is promised and no Samsung-specific code is written.
- Spike S2 runs on Android only. The Samsung part of S2, and the plan's "Samsung compatibility is the biggest unknown" risk, are dropped from the release criteria. The store text says "Android Quick Share".
- Still out of scope: contacts and "your devices" visibility (needs Google servers), hotspot, Wi-Fi Direct and WebRTC upgrades. Quick Share stays LAN-only with Everyone visibility.
- Testing matrix (section 8): remove the Samsung row for Quick Share. Keep Pixel or other stock Android as the target; the Nothing Phone is the available device.

## 15. Quick Share scope expanded: behave like a normal Android phone (2026-11-10)

Owner direction: Quick Share should be fully supported, covering receive, discover and send/advertise, like a normal Android phone. This replaces the LAN-only limit in section 14 (the Android-only rule stays).

Target feature set, in build order:
1. LAN receive and send (mDNS plus TCP), Everyone visibility. First, because it needs no extra hardware.
2. BLE advertising (so Android lists this phone) and BLE scanning (so this phone finds Android devices), via BlueZ. Depends on spike S3.
3. Bluetooth classic (RFCOMM) as a transport and as a discovery medium, when Wi-Fi is unavailable.
4. Bandwidth upgrade after connecting: Wi-Fi hotspot or Wi-Fi Direct where Sailfish and the chip allow it. Falls back to LAN or Bluetooth when not.
5. Visibility modes the phone can honour without Google: Everyone (10 minutes or always) and hidden.
6. Text, links and multiple-file payloads both ways; accept/decline prompts and the pairing code.

Limits that cannot be solved by code alone (shown in Settings as Unavailable with the reason, per the adaptive rules):
- Contacts and "Your devices" visibility need Google account certificates and Google servers. Not supported without a Google account on the device. Unverified whether any Android-app-support route could provide it; treat as out of scope.
- Wi-Fi Direct, hotspot upgrade and BLE advertising depend on the device's Wi-Fi driver, kernel and BlueZ build. Per device, found by spikes S2 and S3, and the adaptive layer reports what each device can do.
- The protocol is reverse-engineered and Google can change it.

Schedule impact: sections 1 to 2 stay in v1.1 and v1.2 as planned. Sections 3 to 4 add roughly 4 to 8 weeks with high uncertainty, and ship as v1.3 only for devices that pass the spikes. Adjust the effort estimate in section 6 accordingly.
