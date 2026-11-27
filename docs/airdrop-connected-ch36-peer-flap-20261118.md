# Connected AirDrop on router channel 36: why the Mac keeps dropping out (18 Nov 2026)

Status: **root cause identified from device logs and code; no code fix shipped.** No driver
patch 0032 was made, because the evidence does not point at the driver. Connected AirDrop on
channel 36 is **not stable** and cannot be made stable by a phone-side change in the current
design (Fixed presence). Nothing was installed, staged or restarted on the phone.

## Setup that showed the symptom

Driver 0031 (Build ID 5a4446a2), add-on session started over D-Bus with receive=true,
`MEDIASHARE_AWDL_STATION_RF=1`, owlyd `/usr/bin/owlyd` sha256 017b75af…, `radio.toml`
`presence = "auto"` → `fixed mode up on wlan0, channel 36` (router CatchMelfYouCan, 36/80 MHz).
Peer: Mac `ae:9e:84:5b:46:7d`. Evidence: `scratchpad/out/awdl-apple-18/journal.txt`,
`scratchpad/out/awdl-apple-18/dmesg.txt` (kernel 13006.522 s = 13:56:50.738 UTC, from the
`wdk-k` line).

## Root cause

The phone sits on channel 36 the whole time (Fixed presence, own sequence `[36 x 16]`). The
Mac runs AWDL on Apple's channels (6/44/149), so it is on channel 36 only now and then. The
phone hears about 0.75 Mac action frames per second on 36, compared with about 9 per second
on 149. Gaps of more than 5 s are normal. owly drops a valid peer after 5 s without any
action or data frame from it, and the next MIF adds it again. The Mac's mDNS queries go out
as multicast in AWDL's multicast slots on its own channels, so the phone never hears them.

## Answers to the four questions

### 1. What decides `remove peer`

`crates/owly-awdl/src/node.rs` (`~/Work/airdrop-work/owly`): `tick()` runs every
`TICK_US = 1 s` and removes every peer with `now - last_seen > PEER_TIMEOUT_US = 5 s`. It
emits `PeerDown` (the `remove peer` log line, plus `netif.peer_down`, which deletes the
neighbour entry) when the peer was valid. `last_seen` is updated only by `rx_action` (any
parsed PSF/MIF from that source) and `rx_data` (any data frame from it). `add peer` needs a
**MIF** plus a Version TLV (`Peer::absorb`). It does not depend on sync loss or a schedule
mismatch check. In Fixed presence the overlap check (`no_overlap`) is never computed, so the
lack of a "NO OVERLAP" warning tells us nothing.

Counter deltas per 10 s from the session (STATS lines):

```
15:57:25 tx_action 240 rx_action 18 rx_data 49   (Discover traffic)
15:57:35 tx_action 241 rx_action  6 rx_data  0
15:58:05 tx_action 240 rx_action  1 rx_data  0
15:59:35 tx_action 241 rx_action  0 rx_data  0
... average over 3 min: ~7.5 rx_action per 10 s, tx_action steady 24/s
```

Every removal falls on a tick (`xx.944–.946`) 5–6 s after the last frame heard. Removals
match the low-count windows, for example 15:58:02.9 and 15:58:14.9 against `rx_action 1`
and `3` in those windows.

### 2. Is the phone transmitting, and is the host losing frames?

- TX: `tx_action` rises at a constant 24 per second, and `tx_multicast` with the 64-copy
  mDNS bursts. `radio full 0 gave up 0`. The Mac does hear the phone on 36: it opens TCP
  and sends `/Discover`, which is answered within about 10 ms.
- Host RX loss: **not indicated, but not directly measured on 36 for action frames.**
  - The same phone, the same Mac and the same owly peer logic on router channel **149**
    (11 Nov, `~/Work/airdrop-work/out/fixed-receiver-*-evidence`,
    `fixed-ipv6-*-evidence`, `fixed-sender-*-evidence`) logged 1 `add peer`,
    **0 `remove peer`**, and about 790 rx_action in 90 s (about 8.8/s). On 36 the rate is
    about 12 times lower, with constant flapping.
  - The same flapping on 36 with older drivers before the RF role (16 Nov,
    `scratchpad/out/awdl-recovery-poll-finder-20261116T162500Z/journal.json`, Mac
    `f6:9a:f3:7d:43:4b`): 1–2 rx_action/s, add/remove every 8–12 s. **So this is not a
    0031 regression.**
  - The kernel export (`nicRxExportAwdl`, `nic/nic_rx.c`) runs **before** the stock
    `qmHandleRxPackets` "Mark NULL ... non-interesting type" drop (`nic/que_mgt.c:4199`),
    so those drops (about 300/s from the moment the session starts) do not remove AWDL
    frames from the owly feed. Earlier monitor probes on 149 exported 66/66 and 74/74 MIFs
    with dropped=0. E1 on 36 under the 0031 role delivered 50/50 data frames.
  - Not proven: the kernel's own AWDL counters (0xa002 records: matched/exported/ring
    dropped) for this session. owlyd reads the ICS ring and ignores those records. They
    are the only direct proof that would close this.

### 3. Where does the ~8 s cadence come from?

It is 5 s `PEER_TIMEOUT_US` + up to 1 s tick + the 0–4 s during which frames were still
heard after the re-add. Measured add→remove intervals were 8.7, 7.8, 11.2, 7.6, 5.2, 7.8,
7.9, 16.6, 10.6 s, and so on, so it is not a fixed period. Things ruled out:
- Station scans: only one ONLINE_SCAN in the window (13219.9–13224.6 s = 14:00:25–30 UTC,
  the 300 s supplicant/ConnMan scan). It matches the single `RF-preserving monitor paused /
  recovered` pair, not the flapping.
- BSS absence/presence events: only during that scan.
- Add-on lease/link poll (5 s/15 s): removals land on owlyd ticks, not on add-on events.

### 4. Why the Mac never sends us mDNS queries

Apple sends AWDL multicast only in the multicast slots (0 and 10) of its sequence. This is
the same reason `Announce::FIXED` floods 64 copies in owly. The Mac's announced sequence
captured earlier was `[44,44,149,0,0,0,0,0,6,44,44,0,0,0,0,0]` (`docs/airdrop-ipad-diagnosis.md`):
slots 0 and 10 are on channel 44, and there is no channel 36 at all. On 36 the phone
therefore hears no query: `queries heard 0` across all 468 summaries on file. The two
summaries with queries heard come from a different 16 Nov session. The Mac still finds the
phone because some copies of the phone's 64-copy announcement bursts land while the Mac is
on 36. It sends `/Discover`, lists the phone, and then loses it again when it stops hearing
the phone's PSF/MIF.

## Secondary finding (not the cause)

At 15:59:37 the Mac sent a second `POST /Discover` on a kept-alive connection (49933,
opened 22 s earlier). The receiver answered `400` (owly `proto/receiver.rs`, rule HTTP-7:
`/Discover` only once per connection), and the Mac reset that connection and reconnected
within 50 ms. This happened once in about 3 min. It may make a Finder entry blink. It is a
candidate for a small userspace change (accept a repeated `/Discover` on the same
connection), but the change is not made or tested here.

The `connection ended: timed out` lines are idle keep-alive connections closing after 60 s
(for example opened 15:59:37, ended 16:00:37), not transfer failures.

## Operational note

The kernel prints the stock RX warning about 300 times a second while the RF role is
active. With `SystemMaxUse=50M` this rotates the journal within minutes. That is why
`journal.txt` was nearly empty and why the live journal only went back to 16:00:30. Collect
the journal right after the run.

## What fixes it

1. **Router on 149 (or 44), Fixed presence.** This is the configuration proven earlier:
   stable peer, transfers both ways (11 Nov, older stack). It is not yet re-proven with
   driver 0031 and the RF role. This is validation matrix item A, and it needs the owner to
   change the router channel.
2. **Keep the router on 36:** the phone would have to visit 44/149 in the Mac's slots
   (Shared presence plus connected off-channel visits,
   `docs/airdrop-connected-offchannel-test-plan.md`). That kernel work has failed its gates
   so far and is a project, not a patch.
3. Not a fix: a longer `PEER_TIMEOUT_US`. It would keep the neighbour entry alive between
   visits, but the Mac's view of the phone, the lost mDNS queries and the about 1/12 airtime
   would not change.

## Proven vs not proven

- Proven on the phone (logs): the removal mechanism and its timing, TX activity, the
  rx_action rate on 36, `queries heard 0`, the same flapping on 36 with older drivers, a
  stable peer on 149 with the older stack.
- Proven from source only: the removal and validity rules, export before the qm drop, and
  that no-overlap detection is off in Fixed.
- Not proven: the Mac's actual 18 Nov sequence on 36 (the CHANNELDIAG debug log was off:
  owlyd runs `RUST_LOG=info`), and the kernel's AWDL matched/exported/ring-drop counters
  for this session.

## Next steps that need the owner

1. Preferred: set the router to 149 (or 44), 80 MHz, then reconnect the phone. Start the
   same add-on session with the Mac's Finder AirDrop window open. Pass: one `add peer`, no
   `remove peer` over several minutes, rx_action ≥ 5/s, a Mac→phone transfer.
2. Optional proof on 36 (Mac's Finder AirDrop window open): a runtime-only drop-in
   `/run/systemd/system/owlyd.service.d/debug.conf` with
   `Environment=RUST_LOG=info,owly_awdl=debug`, then restart owlyd and the add-on session.
   Read the `CHANNELDIAG peer=<Mac> peer_slots=…` lines. Expected: no slot with 36. Remove
   the drop-in afterwards.
