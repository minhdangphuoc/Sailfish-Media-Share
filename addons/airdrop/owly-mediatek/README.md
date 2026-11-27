# owly MediaTek backend — experimental optional root add-on

## Fixed mode by default; Shared is an untested opt-in (patch 0011)

Owner requirement: future MediaTek builds use **Fixed**, not Shared. Patch 0011
adds `presence = "shared"` to `/etc/owly/radio.toml` as an opt-in experiment
for A/B testing only. Nothing changes unless that line is present. See
"Shared presence (0011, UNTESTED on the device)" below.
The new offline candidate selects the connected station's primary channel
at startup, uses Presence::Fixed and Announce::FIXED, and reports `fixed`.
It supports conventional 2.4/5 GHz primary channels, including 6, 44 and 149.
There is no manual channel-number setting. A detected AP frequency change ends
the link; it does not hop or follow Apple's master. Shared is unavailable unless 0011 and the setting are used.
New channels and ACK-policy changes are not device-tested; only the older Fixed149
build has the successful transfer evidence below. See
`docs/airdrop-outgoing-candidate.md` for the paired candidate and owner test plan.

This is an AWDL scheduling choice. It does not prove continuous firmware RX or
reserve exclusive hardware airtime while the station remains associated.
Full action reception is verified with the guarded firmware monitor probe, including
simultaneous short action/DATA TX. Normal Wi-Fi traffic may stall during monitoring.
Live Fixed149 peer discovery and parsed DATA reception are now verified.
IPv6 round trips and initiation from both devices now work in guarded tests.
Mac-initiated ping required a temporary source/interface-scoped echo-request rule
because ConnMan excludes new IPv6 ping requests. Rule was removed after testing.
Finder receiver visibility and one real Mac-to-phone AirDrop transfer now pass:
a72419-byte PNG saved with valid PNG checksums/compressed stream. A return transfer to the Mac also passes with normal BLE wake-up/discovery; owner
received/viewed the image, sender logged delivered. Owner confirmed checksum correct; raw hash output not captured. No
throughput or long-term reliability claim. Phone recovered to baseline;
these binaries are still an experimental optional root test setup.

## Source and patch order

Preserved source: `~/Work/airdrop-work/owly`, upstream commit
`6f2e8ea99aed0687558d78a1dd49154ab3a5fa76`, MIT. Apply to a pristine checkout:

1. `0001-owly-radio-mediatek-backend.patch`
2. `0002-owly-ics-stream-parser.patch`
3. `0003-owly-host-awdl-rx.patch`
4. `0004-owly-mediatek-fixed-channel.patch` — required for all future builds.
5. `0005-owly-mediatek-associated-frequency.patch` — gen4m omits interface frequency;
   fall back to the connected BSS query, retaining the Fixed149 guard.
6. `0006-owly-mediatek-empty-read.patch` — empty ICS ring returns0; wait for
   readiness rather than ending the AWDL lease. Real errors still propagate.

7. `0007-owly-mediatek-honour-no-ack.patch` — preserve each frame's ACK policy via
   the driver's existing vendor command 91; throughput effect unmeasured.
8. `0008-owly-mediatek-auto-fixed-channel.patch` — automatic associated channel;
   requires kernel patch0010 and the updated add-on for consistent availability.
9. `0009-owly-peer-channel-diagnostics.patch` — debug-only announced-slot/peer logs.

10. `0010-owly-sender-failure-and-timing.patch` — shared CLI/add-on upload errors
    propagate immediately, TLS close is bounded, and phase/HTTP-response timing is
    logged. No firmware/ACK policy change. Paired with add-on smoothness changes;
    see `docs/airdrop-app-smoothness-plan.md` for deployment and pending tests.

11. `0011-owly-mediatek-shared-presence-option.patch` — opt-in `presence = "shared"`
    (Presence::Share, Announce::SHARED, Mode::Shared); default stays fixed. Adds
    per-peer slot-overlap fields to `PeerInfo`, and a `presence` field in the
    probe JSON. No change to vendor command 90/91 or the ICS/monitor lifecycle.
    Apply on top of 0010. Offline unit tests only; not run on the phone.

12. `0012-owly-airdrop-apple-device-diagnostics.patch` - extra logging for iPad/iPhone
    discovery (mDNS counters, first TCP connection, TLS failures, /Discover contents,
    probe results) and opt-in `Registration::announce_now`/`set_burst` and
    `Sender::discover_retrying`. Default behaviour unchanged. The add-on uses
    `set_burst` for the send-time announce slowdown. Apply on top of 0011. Offline
    tests only; see `docs/airdrop-ipad-diagnosis.md`.
13. `0013-owly-sender-total-bytes-option-and-utis.patch` - opt-in `report_total_bytes`
    (sends the uncompressed total as `/Upload` `TotalBytes` instead of 0; default off, for the
    receiver-progress A/B) and more file-type UTIs for `/Ask`.
14. `0014-owly-mediatek-per-frame-rate-via-tx-batch.patch` - unicast data sent at the
    scheduler's per-frame rate through the driver's TX_BATCH command (driver patch 0011).
15. `0015-owly-awdl-throughput-rate-adaptation.patch` - automatic TX rate adaptation
    (`owly-awdl` `rate_control`). Apply on top of 0014. **UNTESTED on the device**: unit
    tests and a musl build only; nothing has run on hardware.
    - On by default for the MediaTek backend (`tx_rate` unset, or `tx_rate = "auto"`).
      It replaces 0014's fixed 24 Mbit/s default. Per peer it starts at OFDM 24 Mbit/s and
      hill-climbs on TCP goodput (the bytes the peer's ACKs advance), over 1.5 s windows
      and only while a bulk transfer runs: ladder OFDM 24, HT MCS4, MCS7 for a peer that
      announces HT (OFDM 12, 24, 36 for one that does not; MCS the peer's mask lacks are
      dropped). Every higher rung is probed in turn, a probe is adopted only after two
      windows at 1.1x the current rate (or one at 1.4x), and the window after a switch
      is skipped. It steps down after two collapsed windows. Action frames and multicast stay at the basic rate; no_ack is
      unchanged. Rate changes are logged by owlyd at info level as `rate <peer>: A -> B`.
    - To pin a rate, set `tx_rate` in `/etc/owly/radio.toml` (restart the AirDrop session):
      `tx_rate = "24"` (Mbit/s) or `tx_rate = "mcs7"`. That disables adaptation. Removing
      the line, or `tx_rate = "auto"`, turns it back on. The injection backend reads
      `"auto"` as unset and is otherwise unchanged.
    - Why: measured on the phone sending 5 MiB of random data to a MacBook (unicast): the
      driver default (6 Mbit/s) took 23-25 s; OFDM 24 Mbit/s 8-14 s; 36 Mbit/s 14 s;
      54 Mbit/s 18 s; 18 Mbit/s 31 s (noisy); HT MCS2 11 s; MCS4 12 s; MCS7 6 s (about
      870 KB/s, fastest). 25 MiB at 24 Mbit/s took 67 s. The best rate varies and the run
      to run variance is large, so no fixed rate is a good choice.
    - First device run (25 MiB, adaptive, first version with a MCS3-7 ladder): 40 s
      (about 650 KB/s) against 67 s fixed at 24 Mbit/s, but it stayed on a plateau: it
      probed only MCS3, which runs at about OFDM 24's goodput, and reverted every time
      against the 1.1x rule, so MCS7 was never tried. This revision (coarse ladder,
      probing every higher rung, two-window confirmation) addresses that; it is untested
      on the device.
    - Limits: see "Rate adaptation" in `docs/airdrop-kernel-next.md`.

16. `0016-owly-airdrop-receive-progress.patch` - `ReceiverEvent::Progress { id, received, total }`,
    emitted at most ~4/s while an `/Upload` body arrives (compressed bytes read; `total` is the
    request's Content-Length, `None` if chunked) plus a final one. `try_send`, never blocks the
    upload. Independent of 0001-0015. Unit-tested only.

17. `0017-owly-airdrop-ios-receive-quirks.patch` - opt-in receiver experiments for the
    iPad re-send (`docs/airdrop-ios-receive-diagnosis.md`). Applies on top of 0016 and
    changes `proto/receiver.rs` and `driver/receiver.rs` only. Adds
    `proto::receiver::RxQuirks` (field `Config::rx_quirks`, parser `RxQuirks::parse`,
    all off by default; by default they touch only connections whose `/Ask` had the
    legacy form): `min_transfer_ms=N`, `delay_upload_response_ms=N`,
    `close_after_drain`, `upload_wait_body_end[=N]`, `keepalive_upload_response`,
    `upload_response_plist`, `ask_response_extra_fields`,
    `ask_response_connection_keepalive`, `wait_for_peer_fin[=N]`, `dedupe_resend`,
    `all_forms`. Adds `Connection::finish_upload_at`, `upload_head`,
    `upload_body_ended`, `quirks_active`. New log lines, always on: info
    `repeated /Ask for ... after a completed upload`, `upload complete` (body bytes,
    Content-Length, whether the body had ended, time since the accept),
    `/Upload answered`, `upload connection closed`; debug `/Upload head: ...`
    (Content-Length, Transfer-Encoding, Content-Type, Expect, TransferID values, other
    header names). With no quirk set the bytes sent and the closing behaviour are the
    same as with 0016. The add-on reads the list from `AIRDROPD_RX_QUIRKS`.
    Unit-tested, plus driver tests over TLS on `::1`; not tested on the device.

Do not reapply patches already present in the preserved checkout. They also
retain the existing musl-compatible no-replace rename implementation.
Driver patches are separate under `addons/airdrop/kernel/`; the main app package
must not contain these root components.

## Build and validation

```sh
cd ~/Work/airdrop-work/owly
T=$HOME/Work/airdrop-work/toolchain/x/aarch64-linux-musl-cross/bin
export CC_aarch64_unknown_linux_musl=$T/aarch64-linux-musl-gcc
export AR_aarch64_unknown_linux_musl=$T/aarch64-linux-musl-ar
export CARGO_TARGET_AARCH64_UNKNOWN_LINUX_MUSL_LINKER=$T/aarch64-linux-musl-gcc
cargo +stable test -p owly-radio --lib --offline
cargo +stable build --release --offline --target aarch64-unknown-linux-musl -p owlyd -p owly-cli
```

Historical 0001–0006 validation: 40 radio library tests pass, including Fixed149 selection, rejecting
other channels, and connected-BSS integer/decimal frequency parsing, empty-ring wait semantics and real read errors. Static
aarch64 build succeeds. Current artifacts: `~/Work/airdrop-work/out/owlyd-fixed149-rxwait`
and `owly-fixed149-rxwait`. Read-only device probe reports mode=fixed, channel149,
missing=[]. Live30-second test passed: same peer in all6 samples, last periodic
RX action236/DATA8/malformed1/delivered0; normal Wi-Fi restored after recovery.
Previous startup failures (missing interface frequency and empty ICS read) are fixed.
Logs: `out/fixed-empty-{tests,build}.log` and `out/fixed-discovery-rxwait-evidence/`.

Example `/etc/owly/radio.toml` (requires approval before device installation):

```toml
backend = "mediatek"
station = "wlan0"
```

Fixed presence is the default. Shared is selected only by `presence = "shared"`
(see below). The station must already be associated on a supported primary channel. Do not start the daemon until the full RX
capability gate and recovery prerequisites in the current handoff are met.

## Receive path

Canonical parser: `src/ics.rs`. It reassembles split/multiple stream records,
rejects invalid versions/flags, FCS-error snapshots and truncated snapshots, and
supports complete host records from driver patch0004. Host records are opt-in
while ICS capture is enabled, AWDL-only and bounded to2048 bytes. RSSI may be
unknown. Parser cannot reconstruct missing bytes in firmware snapshots.

Counters and experimental driver modes are described in the current handoff and
`kernel/RX-sniffer.md`. Read the latest findings rather than old snapshot-only
status reports before another device test.

## Shared presence (0011, UNTESTED on the device)

Setting in `/etc/owly/radio.toml` (read when a session starts; default `fixed`):

```toml
backend = "mediatek"
station = "wlan0"
presence = "shared"   # or "fixed" (default). Anything else is rejected.
```

`presence` is rejected on the injection backend, which picks its own mode.

| | Fixed (default) | Shared (opt-in) |
|---|---|---|
| Announced slots | channel in all 16 | only the master's slots naming our channel |
| Master ranking | metric first, tries to impose its schedule | counter first, joins the master's |
| Unicast ACK policy | no-ACK flag set (vendor 91 flag bit 0) | ACKs on (flag 0) |
| Unicast sent | any slot the peer is on our channel | only slots both announce our channel |
| Multicast sent | any slot | slots 0/10 we announce, else any slot we announce |
| Announce burst | `Announce::FIXED` | `Announce::SHARED` |
| Channels | any supported 2.4/5 GHz primary | 6, 44 or 149 only; others fail to start with an actionable message |
| Probe `mode` / `presence` | `fixed` / `fixed` | `shared` / `shared` |

Unchanged in both: the station's own channel is used (no retuning), a Wi-Fi
channel change during a session ends the link ("Wi-Fi channel changed during
shared mode; restart the AirDrop session."), PSF/MIF action frames go out in
every slot, vendor command 91 and the ICS sniffer lifecycle.

Honest limits: the phone still sits on one channel, so Shared does not add
airtime; it makes the announcement truthful, joins the master's schedule and
keeps ACKs on. Whether that improves, or hurts, throughput or discovery on this
phone is unknown. Because Shared changes both presence and ACK policy, an A/B
cannot separate the two effects.

### NO OVERLAP and the new diagnostics

If the sync master has no slot on our channel (for example Wi-Fi on 44 while the
Mac is on 6 and 149), Shared keeps what it announced before (it does not announce
"never available") and logs a warning containing `NO OVERLAP with <mac> on ch N -
peer wants ch M`, with the action: put Wi-Fi on M (6, 44 or 149) or use fixed.

`owly_awdl::PeerInfo` (what `Link.peers` carries, valid peers only) now has:

- `overlap_slots: Option<u8>`: of the peer's 16 announced slots, how many name our
  radio channel. Announced scheduling, not measured airtime. `None` until it has
  announced a sequence.
- `dominant_channel: Option<u8>`: the channel most of its slots name.
- `sync_master: bool`: it is the master we follow.

`sync_master && overlap_slots == Some(0)` is the NO OVERLAP condition. Fixed
reports the same fields, so the add-on can read the overlap in both modes (the
unit-test fixture gives 5 slots on 149, 1 on 6 and none on 44; real values need
the device).

Probe/`Capabilities` JSON gains `presence` (`"fixed"` | `"shared"`), with `mode`
following it, and an `issues` entry when Shared is on. Overlap is runtime state and
cannot be known at probe time, so it is only in the per-peer fields.

Owlyd (not in this patch) must expose the fields: add `overlap_slots` (y),
`dominant_channel` (y) and `sync_master` (b) next to `mac` and `rssi` in
`service.rs::peers()` and the `Peers` row of `api.rs`; the capability JSON picks up
`presence` on its own. The add-on then reads them from the `Peers` property.

### How the owner A/B-tests Shared vs Fixed (needs the phone; not done)

Same router and channel (record it; 44 or 149), same Mac, same file, same
Wi-Fi/BLE state, discovery paused as in the app, Fixed and Shared alternating at
least three runs each. Switch by editing `presence` and restarting the AirDrop
session (owlyd re-reads radio.toml at session start). Roll back by removing the line.
Enable debug logging in owlyd so the CHANNELDIAG lines (patch 0009) appear.

Record for every run:

1. Phone Wi-Fi channel and AP/router; the Mac's announced sequence (peer_slots
   from CHANNELDIAG) and the `overlap_slots` / `dominant_channel` per peer.
2. Whether `NO OVERLAP` was logged, and how often (STATS `no_overlap` counter).
3. Time to discover the Mac (BLE wake to first valid peer) and whether the phone
   was seen as a receiver in Finder / iPad share sheet.
4. Transfer outcome and wall time for 72 KB, 5 MiB, 25 MiB; progress curve; stalls.
5. STATS lines: tx_action, tx_unicast, tx_multicast, radio full / gave up,
   rx_action, rx_data, rx_malformed, delivered, dropped no_peer/queue/expired,
   syn held/released, timer lateness (avg and max).
6. Retransmission evidence (TCP retransmits, send errors, sender phase timings from
   patch 0010), and whether any frame was dropped as ENOBUFS.
7. Whether Wi-Fi stayed connected and normal traffic (ping the router) kept working.
8. Any `Wi-Fi channel changed during ...` link loss, crash, or driver messages.
9. Mac-to-phone as well as phone-to-Mac; receive with discoverable on and off.

A Shared run counts as a win only if it discovers at least as reliably and
transfers faster or with fewer stalls than Fixed under identical conditions.
Otherwise leave the default.
18. `0018-owly-airdrop-always-close-after-upload.patch` - the receiver now always closes its side after a
    chunked `/Upload` has been answered and drained (it used to do so only with the `close_after_drain` quirk).
    Without it a legacy iPad sender kept waiting and re-sent small files, which were then saved twice
    (device A/B 2026-11-12). Also logs the upload's `TotalBytes` header and, for a chunked upload without Content-Length, uses it as the progress total (an iPad announces its file size there). Apply on top of 0017.

## 0019 standalone MVP (UNTESTED ON DEVICE)

Apply after 0018; requires kernel 0015 vendor 94 op 5. Example:

```toml
backend = "mediatek"
station = "wlan0"
presence = "standalone"
channels = [44, 149, 6]
```

Fixed remains default. Standalone requires Wi-Fi on and disconnected; it never
disconnects a router or changes ConnMan/autoconnect settings. Scans/connects can
preempt it. Six-second lease renewed every two seconds; five-second grants may
have gaps. down/recover stop and query without a live node. Existing TX_BATCH
uses explicit rates in standalone, retaining its no-ACK policy. No AP, new ACK
handling or tuning. Optional capabilities `associated` reports real association,
not hardware presence. See `docs/airdrop-no-network-test-plan.md` for the runbook.

## 0020–0021 auto presence and capture cleanup

Apply `0020-owly-mediatek-auto-presence.patch` after0019, then
`0021-owly-mediatek-ics-cleanup.patch`. Use the matching add-on from the auto bundle.
0020 chooses Fixed while associated, Standalone otherwise, once per session.
A short connected channel36 test logged fresh Discover without leaving the router,
but the first gateway batch2/3 stopped the strict gate. A diagnostic retry stopped
on driver warnings before its sharing ping; baseline already had23 duplicates.
Both runs restored the working permanent standalone setup with gateway3/3.
No full connected coexistence PASS or permanent auto deployment is claimed.

0021 explicitly disables the stock ICS feed before closing its descriptor,
including partial setup and registration errors; it omits the unsupported private
SNIFFER command. Host mocks verify three cleanup paths; a short phone test logged
explicit OFF commands and ioctl return0. Independent firmware OFF readback and
full60s coexistence remain unverified. Abrupt process death bypassing destructors is not
covered. Never run concurrent ICS readers. See
[the observed test plan](../../../docs/airdrop-no-network-test-plan.md#a2c--capture-cleanup-candidate-phone-attempted-incomplete).

## 0022 initial busy admission retry (experimental)

Apply after0021. A3's09:14 EET trace shows all three startup attempts inside the
same scan while the kernel guard requires idle AIS.0022 waits on initial EBUSY
on the current channel using one shared five-second deadline,100ms intervals;
other errors retain existing fallback behavior. Channel order44/149/6, kernel
guards, Fixed startup and the separate3s grant readiness bound stay unchanged.

56 radio unit tests plus radio/daemon integrations and11 add-on tests pass.
Static AArch64 pair and exact patch replay are in
`scratchpad/out/awdl-auto-start-retry-20261113`. Pair staged temporarily; A3
passed60s radio/discovery/recovery. Initial busy retry had no busy reply to
exercise on that successful run, so that branch remains host-checked only.
The wait budget does not bound kernel I/O. Persistent busy fails cleanly.
A4 on router36 completed60s/network recovery, but visibility differed between
two runs and peer expirations persisted. Connected file transfer is unverified.
The working permanent standalone pair was restored; auto was not installed.
Router must remain36. Further experiments/install need explicit approval.
