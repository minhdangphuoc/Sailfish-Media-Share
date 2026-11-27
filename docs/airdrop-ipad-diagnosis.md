# AirDrop: why an iPad or iPhone does not list the phone

Written 2026-11-12 from code and existing log files only. Nothing here was run on
the phone and no Apple device was involved. "Verified offline" means unit tests or
a build on the PC. Everything about iOS behaviour is either taken from owly's
`docs/SPEC.md` and `docs/open-questions.md` (in `~/Work/airdrop-work/owly`) or from
third-party reports (marked *third-party*), and is not confirmed on this iPad. Apple-specific facts are not
invented; where iOS behaviour is only an assumption, the change is a log line or
an opt-in knob and the default behaviour is unchanged.

Direction matters, so the words are fixed here:

- **iPad lists the phone** (phone is the receiver, iPad is the sender): the iPad's
  AirDrop sheet is open, it browses `_airdrop._tcp` on AWDL, sends `/Discover` to
  the phone and shows it if the answer carries `ReceiverComputerName` (DISC-1).
  The iPad's own "Everyone for 10 minutes" setting governs only its receiver role
  (SPEC section 1 design; not separately verified on this iPad), so it is
  irrelevant to this direction.
- **Phone lists the iPad** (phone is the sender): the phone advertises BLE, the
  iPad must wake, bring up AWDL and accept TCP, and only an iPad in Everyone mode
  answers `/Discover` with a name.

The owner's reports ("iPad never sees Jolla even with Everyone enabled") are about
the first direction, with the Everyone setting probably set for the second. Test
both, separately.

## 1. What the existing files show

Source: the `fixed-*-evidence` directories under
`/home/minhdang/Work/airdrop-work/out` (text logs only), two earlier diagnostic
outputs from the peer-diagnostic owlyd (`owly-peerdiag`, not upstream), and
`docs/airdrop-throughput-notes.md`.

- **The `fixed-*` evidence directories contain only the Mac.** Their daemon logs
  have `add peer` for `02:79:bf:ac:89:ed` (receiver and ipv6 sessions) and
  `5a:2d:b0:01:fb:14` (sender sessions); the Mac's AWDL address differed between
  those sessions. No iPad address appears in any of them. All sessions report
  `rssi=?`: the MediaTek backend gives no RSSI, so owly-awdl's -65 dBm peer
  threshold never applies on this phone and is ruled out as a cause.
- **The iPad appears only in two grep outputs from the diagnostic build.**
  Address `ea:10:01:cd:4c:f1`. Its link-local address is therefore
  `fe80::e810:1ff:fecd:4cf1` (flip bit 1 of the first byte, insert `ff:fe`).
  - One session logged two `add peer` lines for it (name `b6c9ea68-...`). Another
    logged `add peer ea:10:01:cd:4c:f1 (21056c0d-...)` at 23:57:17Z and
    23:57:53Z, 36.7 s apart.
  - **`add peer` is only logged when a peer becomes valid** (a MIF plus a Version
    TLV with nonzero version and device class, AWDL-17; `Peer::absorb` returns
    true only on that transition). So the iPad did become a valid AWDL peer at
    least twice. The claim in `airdrop-throughput-notes.md` that it "never becomes
    a valid peer" is not supported by those lines. What the lines do support:
    it is audible only for short stretches.
  - A valid peer silent for 5 s is dropped (`PEER_TIMEOUT_US`), which also removes
    its neighbour entry. The files contain no `remove peer` lines, so the length
    of each stretch is unknown.
- **The iPad was the elected AWDL master**: the diagnostic election line shows
  master `ea:10:01:cd:4c:f1`, metric 533, counter 797. The phone itself had metric
  60, counter 0, height 2, and synced through the Mac (sync peer = the Mac).
- **The Mac's announced channel sequence** was
  `[44,44,149,0,0,0,0,0,6,44,44,0,0,0,0,0]`, and the Mac peer line read
  `valid=true mif=true v2=true devclass=1 sync_off=0us`. The phone announced
  `[149 x 16]`.
- **Not in any file**: the iPad's own channel sequence (the per-peer last-line
  print had no iPad row, so it had already timed out), any unicast frame to the
  iPad (counters are aggregate: `tx_unicast` has no per-peer split), any mDNS
  query from the iPad, any TCP connection from it, or whether the iPad ever heard
  the phone. The STATS lines of the Mac sessions show `syn held 0 released 0`
  and `dropped no_peer 0`: AWDL-18 (early SYN hold) has never fired on hardware.
- The phone's baseline ConnMan firewall (`firewall-before.rules`) accepts TCP
  1024-65535 and ICMPv6 other than echo request in. Echo requests from peers are
  dropped (a temporary rule was needed for the Mac ping test). The permanent
  install narrows AWDL to TCP 8771 and UDP 5353 (`airdrop-permanent-install.md`).

## 2. Desk analysis and ranking

For each candidate: could it make an iPad never list the phone, how likely, and
whether the phone alone (no kernel work) can test it.

| # | Candidate | Could cause "never listed"? | Likelihood | Phone-only test? |
|---|---|---|---|---|
| 1 | Sparse shared airtime and peer flapping. Phone is `[149 x 16]`, cluster is mostly 44 and 6 with one 149 slot, iPad is master. The phone hears the iPad only when it visits 149, drops it after 5 s of silence (neighbour entry gone), and the iPad hears the phone only in the same slots. | Yes: mDNS announcements, SYN and SYN-ACK all need a shared slot. | High. The only explanation consistent with the Mac working at the same overlap is that the iPad's visits to 149 are rarer, or its peers are less tolerant. Unproven. | Yes: add/remove cadence, CHANNELDIAG of the iPad, iPad alone without the Mac, router on channel 44. |
| 2 | iPad AWDL state: iOS brings AWDL up only around an open share sheet or BLE wake, a locked device is invisible, Everyone reverts to Contacts Only after 10 minutes (*third-party*). | Yes, for the phone-lists-iPad direction, and for the other when the sheet is closed. | High as a test mistake; evidence shows AWDL was up at least twice. | Yes: procedure below fixes the iPad state first. |
| 3 | mDNS announcements do not reach the iPad. The burst is 64 copies 16.4 ms apart, then 3 s pause, as multicast in AWDL data frames. iPad may use only the Service Response TLV (open question 11) or hear few copies. | Yes. | Medium. Mac accepts the same frames. | Yes, with 0012: `mDNS: first query from this node` shows whether the iPad's queries reach the phone, and the summary shows `announced` and `refused`. |
| 4 | TCP or `/Discover` never arrives, or TLS fails (SYN before the iPad is valid, SYN-ACK in no shared slot, neighbour entry dropped, certificate rejected). AWDL-18 holds an early SYN for 2 s. | Yes. | Medium. | Yes, with 0012: `first connection from this address`, `TLS handshake failed ... (hint)`, STATS `syn held`. |
| 5 | Phone-to-iPad probing is one-shot: the add-on probes each valid peer once on 8770, and a refusal (iPad not yet woken) is retried only after 6 s while the iPad may be valid for seconds (DISC-5 says to keep retrying). | Yes, for the phone-lists-iPad direction only. | Medium. | Partly: `owly_airdrop=debug` shows each probe result with 0012. Fix needs the add-on (handoff). |
| 6 | BLE advert: version 3, random tag, 100 ms, anonymous (zero hashes), registered for the whole session. SPEC BLE-3/BLE-5 say this wakes Everyone receivers; open question 2 says whether the version still wakes current iPhones is unconfirmed. | Yes, phone-lists-iPad only. | Low-medium. A Mac found and was found with it, but a Mac may already be awake. | Partly: `--no-ble` comparisons in the CLI; no BLE capture on the phone. |
| 7 | OWLY-2 ICMPv6 echo (`neighbour_echo`, every 3 s to valid peers, replies discarded). Open question 16: not known whether Apple peers need it. | Only if Apple needs it, then it is sent but mostly lost for the same reason as 1. Never harmful. | Low. | No: not exposed as an option (handoff). |
| 8 | TXT `flags=137` (0x089, URL, mixed types, discover-maybe). SPEC calls it tuned to iOS 26.7.1 behaviour; it satisfies MDNS-5. | Only if this iPad's iOS rejects it; the spec's sources report an iOS sender accepting a receiver with these flags. | Low. | Yes: `owly receive --flags 0x...` on a spare port compares values; the add-on hard-codes 0x089 (handoff). |
| 9 | `/Discover` answer: `StatusCode 100`, name, model "Sailfish", `{"Version":1}` capabilities, no record data. A sender decides on `ReceiverComputerName` alone (DISC-1). | Unlikely. | Low. | Yes: 0012 logs what the iPad sent and that we answered. |
| 10 | Instance name 12 hex digits, host `mediashare-<id>.local` (Apple: UUID-like host, previous LAN experiments with a UUID host changed nothing on macOS). | Unlikely: the host name is only an SRV target. | Low. | Yes, but needs an add-on change. |
| 11 | Port 8771 instead of Apple's 8770. SRV carries the port and the spec says a sender MUST use it; macOS honoured it (the Mac listed and received over 8771). iOS shares the sharingd code path (assumption). | Unlikely. | Low. | Yes: stop the add-on receiver and run `owly receive --port 8770`; check the firewall allows 8770 first (permanent install opens 8771 only). |
| 12 | Announce burst traffic itself (about 16 frames/s average) or the node following the master. | No evidence either way. | Low. | Partly. |

Notes behind the ranking:

- **Candidates 3 and 4 split the path into three observable steps**: does the
  iPad's mDNS reach us, do we answer, does its TCP reach us. Until now none of
  that was logged at all: failed mDNS sends were discarded silently
  (`let _ = socket.send_to`), the connection and TLS handshake were visible only
  at debug level as "connection ended", and `/Discover` was not logged. That is
  the main gap 0012 closes.
- **Candidate 1 versus the Mac**: the Mac and iPad are both Apple, share the
  master's schedule, and the Mac lists the phone at an overlap of 1 slot in 16.
  So overlap alone does not explain an iPad-only failure unless the iPad's
  sequence has fewer or no slots on 149. The iPad's sequence has never been
  captured; step 2 below captures it.
- **Nothing in the code targets one device**: peers are a map, names are the
  sender's own, BLE and mDNS content are not model-specific.

## 3. What patch 0012 changes (owly-airdrop only)

`addons/airdrop/owly-mediatek/0012-owly-airdrop-apple-device-diagnostics.patch`,
against the tree as patched through 0010. Default protocol behaviour is unchanged.
It adds diagnostics and two opt-in APIs.

New log lines (the add-on already runs with `RUST_LOG=info`; the debug ones need
the drop-in in step 0):

| Level | Line | Meaning |
|---|---|---|
| info | `mDNS: publishing _airdrop._tcp` instance, host, port, addr, flags, burst | exactly what is announced |
| info | `mDNS: first query from this node` from=fe80::..., about_us | a node's mDNS reached us; first one per node |
| info (when changed, every 10 s) | `mDNS: announced N (refused R), queries heard Q from K node(s), about us A (answered X, suppressed Y)` | sent and heard counters |
| warn | `mDNS: announcement not sent: <error>` | first 3 refusals, then every 100th |
| info | `mDNS: withdrawn; ...` | final counters at goodbye |
| info | `AirDrop receiver: first connection from this address` | an Apple device reached TCP |
| info | `TLS handshake failed: <error> (<hint>)` | stalled, closed, or rejected us |
| info | `/Discover answered as Everyone: SenderRecordData N bytes, SenderID ...` | what the sender sent; strings escaped and cut to 64 characters |
| debug | `TLS established` version, client_certificate | whether the peer presented a certificate |
| debug | `/Discover: listed as ... / answered, but doesn't list us / failed: <error> (<hint>)` with elapsed_ms | each probe the phone makes as a sender |

New APIs, unused until a caller opts in:

- `Registration::announce_now()` restarts the announce schedule so a whole burst
  goes out at once (for example on a new valid peer), and
  `Registration::set_burst(Option<Burst>)` changes the burst live. The add-on
  today drops the registration to change the rate, which sends an mDNS goodbye
  that makes a Mac drop the entry.
- `Sender::discover_retrying(addr, window, pause)` repeats `/Discover` until the
  receiver answers or the window ends (DISC-5); `discover` is unchanged.

Not done (needs another package, see the handoff list): add-on use of these APIs,
configurable flags and port, per-peer TX counters, a peer timeout option.

## 4. Owner-run procedure

All commands are run by the owner over USB SSH as root. Nothing here was run by the
agent. Keep logs private (they contain device names and addresses).

### 0. Preparation

1. Install a build that contains 0012 (build the add-on against the patched owly
   source; the logging does not exist in the installed binary). Without it, steps
   1, 2 and the Mac comparison still work with the existing logs.
2. Optional debug levels (edits `/etc` on the phone, owner's decision):
   ```sh
   mkdir -p /etc/systemd/system/owlyd.service.d /etc/systemd/system/mediashare-airdropd.service.d
   printf '[Service]\nEnvironment=RUST_LOG=info,owly_awdl=debug,owly_radio=debug\n' \
     > /etc/systemd/system/owlyd.service.d/zz-debug.conf
   printf '[Service]\nEnvironment=RUST_LOG=info,owly_airdrop=debug\n' \
     > /etc/systemd/system/mediashare-airdropd.service.d/zz-debug.conf
   systemctl daemon-reload && systemctl restart owlyd mediashare-airdropd
   ```
   Remove the two files, `daemon-reload` and restart afterwards.
3. Start AirDrop in the Media Share app with Receive on. Confirm the app reports
   running on channel 149 (or the associated channel).
4. Start a live log with a time marker:
   ```sh
   date -u; journalctl -b -f -u owlyd.service -u mediashare-airdropd.service | tee /home/defaultuser/ipad-diag.log
   ```
5. iPad: unlocked, screen on, Wi-Fi and Bluetooth on, Low Power Mode off. For the
   phone-lists-iPad direction also set AirDrop to Everyone for 10 Minutes (it
   reverts after 10 minutes, so restart the clock for each run). **Turn the Mac's
   Wi-Fi off** for the first run so the iPad is the only Apple peer and the
   cluster does not depend on the Mac. Repeat later with the Mac on.

### A. iPad lists the phone

On the iPad open Photos, pick a photo, Share, AirDrop, and **keep the sheet open
for at least 60 s**. Then, in this order:

1. **Is the iPad heard?** `journalctl` lines `add peer ea:...` and `remove peer`;
   or `owly radio peers` (the iPad address, `rssi=?`). Note the address and
   compute its link-local (`fe80::` plus the address with bit 1 of the first byte
   flipped and `ff:fe` in the middle). Count add/remove pairs per minute.
2. **What is the iPad's channel plan?** With `owly_awdl=debug`, find the 10-second
   `CHANNELDIAG peer=<iPad>` lines: `valid`, `mif`, `v2`, `peer_slots`,
   `announced_overlap_slots`, `election`. Also note the STATS line (`syn held`,
   `dropped no_peer`, `no_overlap`).
3. **Does its mDNS reach us?** Line `mDNS: first query from this node from=<iPad
   link-local>`. Then the 10-second summary: `queries heard`, `about us`,
   `answered`, `suppressed`, `announced`, `refused`.
4. **Does its TCP reach us?** `AirDrop receiver: first connection from this
   address` with the iPad link-local; then `TLS handshake failed ...` or
   `/Discover answered as Everyone: SenderRecordData ...`.
5. **Does it list us?** Look at the iPad sheet for the phone's name while the
   lines above appear. Record the sheet result with the time.
6. If the phone appears, tap it, accept on the phone, and record the transfer.

### B. Phone lists the iPad

With the iPad as above (Everyone for 10 minutes, unlocked, sheet closed, then
once with the Photos share sheet open), open the AirDrop device list in the app and
watch for 60 s:

1. `add peer` for the iPad; its timing against the app opening the list.
2. With `owly_airdrop=debug`: `/Discover: ...` lines for `<iPad link-local>]:8770`.
   `failed: ... Connection refused` means the iPad has not been woken;
   `timed out` means the SYN or reply was lost on the air; `answered, but doesn't
   list us` means the iPad is in Contacts Only or declined; `listed as` means
   success.
3. Repeat once with the screen locked, to see whether a locked iPad is invisible.

### C. Cheap A/B runs (one change each, repeat A or B)

- iPad alone versus iPad plus Mac (Mac Wi-Fi on).
- Router on channel 44 (the phone follows the AP; the candidate allows other
  channels, 44 shares the most slots with Apple's 6/44/149), then on 149 as now.
- With the Mac idle in AirDrop versus the Mac's Finder AirDrop window closed.
- Flags and port comparisons (candidates 8 and 11), run only if steps A3 and A4
  show the iPad's traffic arriving but no listing: stop receive in the app, then
  `RUST_LOG=info owly receive --name Jolla --dir /home/defaultuser/rx --flags 0x08b`
  (try `0x08b`, which adds DVZip, and `0x3fb` copied from the spec's example), and
  `--port 8770` after allowing it in ConnMan. The CLI needs the radio lease and
  firmware monitor the add-on normally provides, so use it only with the add-on
  stopped and by following the existing test-script sequence.

## 5. Decision rules

| Observation (step) | Meaning | Next action |
|---|---|---|
| A1: the iPad is never added | iPad AWDL not up, or no shared channel at all | Check iPad state (sheet open, unlocked, Everyone clock, Low Power). If still none with the sheet open for 60 s: channel work (candidate 1). |
| A1: add/remove every few seconds, `remove peer` within about 5 s | peer flapping (candidate 1) | Handoff: raise the peer timeout for Fixed presence in owly-awdl; then channel following in the kernel/driver plan. Try router channel 44 first. |
| A2: `peer_slots` has no 149, or `announced_overlap_slots` is 0/16 | iPad and phone share no slot | Not a protocol bug: needs router on a channel the iPad sequence has (44 or 6 if it lists it), then channel following work. |
| A2: overlap is 1/16 like the Mac | channel alone does not explain it | Go on to A3/A4. |
| A3: no `first query` from the iPad address at all | iPad's mDNS does not reach us, or it queries through the Service Response TLV (open question 11) | Test iPad alone; compare with the Mac, whose first query should appear. Next: Service Response TLV support, a packet capture of AWDL frames. |
| A3: `first query` seen, `about us` stays 0 | iPad asks other services only | iPad is not browsing AirDrop: sheet state or Contacts-only receiver path. Repeat with the sheet open. |
| A3: `about us` rises, `answered` rises, `refused` 0, no TCP | answer sent but not heard or ignored | Check `announce_now` plus slower, truer announcements; compare TXT flags and host name (C). |
| A3: `refused` rises or warn `announcement not sent` | local send failure | Capture the exact error; fix interface/socket (not a protocol issue). |
| A4: no `first connection` | SYN never arrives, or arrives before valid and is lost | Check STATS `syn held`/`released`; if `syn held` rises but `released` does not, the iPad never becomes valid for long enough (candidate 1). |
| A4: `TLS handshake failed ... never finished` | frames lost mid-handshake (candidate 1) | Channel overlap work. |
| A4: `TLS handshake failed ... closed during the handshake` | iPad does not accept our certificate | Compare certificate parameters with the spec's TLS section; this is a protocol fix. |
| A4: `/Discover answered as Everyone` but the iPad does not list | the answer is rejected | Compare flags/response content with the 8/9 candidates; use `SenderRecordData` size to see whether the iPad is signed in. Only then change flags or response, one field at a time. |
| A5: the phone is listed | success on this direction | Run A6 and record a transfer; then B. |
| B2: all probes `Connection refused` | iPad not woken by BLE | Candidate 6: test with the iPad's share sheet open (it wakes itself), and later alternate advert variants; add-on retry loop (candidate 5) next. |
| B2: `timed out` | SYN or reply lost | Channel overlap (candidate 1). |
| B2: `answered, but doesn't list us` | iPad in Contacts Only | Set Everyone again; the 10-minute window may have ended. |
| B2: lines show `listed as`, but the app list stays empty | add-on or app bug, not discovery | Check add-on `Peers`/signals; out of this package. |

## 6. Verified offline versus needing the phone

Verified offline (PC, 2026-11-12): `cargo test --offline -p owly-airdrop` gives
86 passed, 0 failed in the library (the 74 earlier library tests still pass;
12 new) plus 5 passed in `tests/vectors.rs`; with `--features mdns` the library
gives 86 passed, 0 failed. `cargo clippy --all-features --all-targets` is clean.
`cargo check` of `owly-cli` and of `mediashare-airdropd` against the patched crate
succeeds. The `tests/loopback.rs` suite needs unprivileged user namespaces and
fails to start in the PC sandbox used here (`unshare: write failed
/proc/self/uid_map`), so the live mDNS socket path (`Registration::announce_now`,
`set_burst`, the new log lines on a real socket) is covered only by tests of the
underlying announcer, stats and formatting logic, not by a socket test.

Needs the owner's device: every log line above appearing as described, whether the
iPad ever lists the phone, all rankings in section 2 beyond what the files show,
and the phone-to-iPad direction. None of it is device-verified.

## 7. Handoffs to other packages

- `addons/airdrop/airdropd/src/main.rs`: use `Registration::set_burst` instead of
  dropping and re-registering mDNS (no goodbye); call `announce_now` on a new valid
  peer; move the per-peer 8770 probe to `discover_retrying` in a per-peer task so
  one slow peer does not block the loop; log each probe result at info with the
  address; make flags and receive port configurable (default 0x089 and 8771).
- `owly-awdl` (`node.rs`): expose `PEER_TIMEOUT_US` and `neighbour_echo` as
  configuration, with defaults unchanged. A per-peer TX counter would show whether
  the phone ever sent the iPad a unicast frame.
- `addons/airdrop/owly-mediatek/README.md`: add `0012` to the patch list.
- Correct the "never becomes a valid peer" sentence in
  `docs/airdrop-throughput-notes.md` (section 1 above).
