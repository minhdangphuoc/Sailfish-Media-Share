# AirDrop send speed on the Jolla phone: findings for the next agent

Updated 2026-11-12. Phone `root@192.168.2.16`, patched gen4m module `1296c06…` loaded,
Fixed149 owlyd, add-on `mediashare-airdropd`. Peer: MacBook Pro (Everyone), iPad nearby.

## Measured

| Run | Payload | Transfer time | Throughput |
|---|---|---|---|
| 1 | 2 files, 25 MiB, phone → Mac | 101.6 s | ≈258 KB/s (≈2.1 Mbit/s) |
| 2 | same, after discovery throttle | 139.8 s | ≈187 KB/s (≈1.5 Mbit/s) |
| app | 5 MiB via media-shared | — | ≈157 KB/s reported mid-transfer |

- Checksums match on the Mac (small and 25 MiB sends); progress is in original-file bytes.
- **CPU is not the bottleneck**: `top` mid-transfer showed 89% idle, owlyd 1.1%, add-on ~0%.
- No userspace queue drops (not firmware/on-air counters): `radio full 0 gave up 0`, `dropped no_peer 0 queue 0 expired 0`.
- Rediscovery every 2 s caused 10 lingering FIN-WAIT-2 connections; throttled to 30 s
  and paused during sends (now 1). It did **not** improve throughput (run 2 was slower).

## Leading hypothesis: announced channel overlap

A diagnostic owlyd (patch `owly-peerdiag.patch` in the scratchpad: per-peer log of the
announced channel sequence, not upstream) showed, with the iPad present:

- AWDL **master = the iPad** (`ea:10:01:cd:4c:f1`, metric 533); the Mac syncs to it.
- **Mac's announced sequence** (16 slots × 64 TU ≈ 1.05 s):
  `[44, 44, 149, 0, 0, 0, 0, 0, 6, 44, 44, 0, 0, 0, 0, 0]` (0 = not available).
- **Phone**: Fixed mode, `[149 × 16]` — it can only use the channel its station is
  associated on, and owly-radio's `fixed_radio()` accepts only 5745 MHz.

So phone and Mac announce **1 matching slot in 16 (~6% of slots, not measured airtime)**. The cluster lives on channel 44
(likely the region default in Germany). Back-of-envelope (estimate, not measured): ~6%
of a ~25–35 Mbit/s injected link ≈ 1.5–2 Mbit/s, which matches the measurements. Run-to-run
variance follows who is master and its schedule; run 1's schedule was not captured.

This may also contribute to why the **iPad does not list the phone**. Correction
(2026-11-12 review): owlyd logs `add peer` only when a peer becomes valid, so the two
`add peer` events ~36 s apart mean the iPad did become valid twice, briefly. It was not
"never valid". Why it does not list the phone is open; see
[airdrop-ipad-diagnosis.md](airdrop-ipad-diagnosis.md).

## Secondary factors (architecture, not measured separately)

- TX: every 802.11 frame is a separate `INJECT_FRAME` nl80211 vendor command from
  userspace; no A-MSDU/A-MPDU (`tx_amsdu 0`); firmware picks the rate.
- RX: frames (incl. TCP ACKs from the Mac) arrive via the firmware ICS sniffer device and
  are parsed in userspace; TCP send queue was ~127 KB during a transfer.
- Monitor mode shares the radio with infrastructure Wi-Fi (gateway pings still 4/4).

## Options

1. **Cheap experiment**: allow Fixed mode on channel 44 (5220 MHz) in owly-radio
   `fixed_radio()` and associate the phone to a ch44 AP. Overlap would rise to 4/16 slots
   when the cluster is 44-based. Untested on this driver; needs the router on ch44.
2. **Proper fix**: follow the master's channel sequence (switch 44/149/6 per slot) —
   driver-level off-channel operation while associated; kernel patch + reboot tests.
3. Data-path work (aggregation, faster RX than the sniffer) — firmware/driver level.

**Rate finding (source reading, not measured on air):** the gen4m driver sends every injected
frame, DATA included, at the lowest basic rate of the AP's BSS (normally 6 Mbit/s on
5 GHz), a ceiling near 5 Mbit/s even with full airtime. Test the rate (kernel-next patch
0011) before channel work. Details: [airdrop-kernel-next.md](airdrop-kernel-next.md).

CPU and userspace queue counters show no bottleneck in these captures; compression,
the add-on and D-Bus were not independently isolated.

New offline candidate and corrected interpretation:
[airdrop-outgoing-candidate.md](airdrop-outgoing-candidate.md). The candidate adds
automatic associated-channel selection across driver/radio/add-on and preserves
per-frame ACK policy via vendor91. No runtime validation or speedup is claimed.
