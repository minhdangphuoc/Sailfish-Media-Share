# Outgoing AirDrop candidate — prepared 2026-11-12

This is an offline candidate, not a measured speed or iPad-discovery fix. The owner
will run one combined device test later. No phone changes, runtime tests or unit
tests were performed for this candidate. Compilation and module metadata inspection
are separate from device validation. Existing successful Fixed149 transfers remain
evidence for the previous build only.

## Changes

- The radio chooses the connected station's primary channel automatically when a
  session starts. There is no channel-number setting for the user. Fixed presence
  and a constant announcement schedule remain mandatory; Shared mode is unchanged
  and unavailable in this backend.
- Userspace, add-on availability checks and the monitor driver now accept conventional
  2.4/5 GHz primary channels: 1–13, 36–64 in steps of 4, 100–144 in steps of 4, and
  149–177 in steps of 4. This includes AWDL social channels 6, 44 and 149. The
  station must actually be associated; its association/regulatory checks and the
  existing hardware-band guards still apply. These channels have NOT all been
  tested on this firmware. Channel 14 and 6 GHz are excluded.
- If the associated frequency changes during a session, the radio reports link loss
  and requires a new session rather than continuing to advertise the old channel.
  This is not per-slot channel hopping or Apple-master following.
- The backend previously sent vendor command 90, losing `Frame.no_ack`. It now sends
  command 91 with the existing driver's flags byte, preserving each frame's ACK
  policy. Fixed-mode DATA requests no hardware ACK/retry; action frames keep their
  own policy. Reduced firmware queuing is a hypothesis; packet loss or TCP retries
  could instead increase, so compare actual transfers before retaining this change.
- Debug logs include each peer's announced slots, valid/MIF state and the count of
  matching nonzero announced slots. That count is not measured usable airtime.
- Add-on Probe now reads missing-component `id`/`say` fields consistently.

The outgoing app path already uses the same native Sender as the successful CLI,
normal BLE wake-up and live discovery. No payload rate limiter was found there.
No QML layout, receiver acceptance or AirDrop TXT flags were changed.

## Evidence and limits

The reported 25 MiB sends took 101.6 and 139.8 seconds. CPU and userspace queue
counters do not explain that speed. Queue counters showing zero drops do not rule
out firmware retries or on-air loss. The captured Apple sequence had one explicit
149 slot and four 44 slots out of 16; poor overlap is a strong lead, not an isolated
measurement of the cause or a guaranteed 4x improvement on 44. Other captures had
different sequences. iPad invisibility may be related, but that is not yet proven.

The injection path requests the BSS's lowest basic rate. The backend does not apply
`Frame.rate`. Actual on-air PHY rate and firmware retries were not measured; do not
assume a particular link capacity when converting the slot count into throughput.
Per-frame vendor injection and ICS reception remain architectural limits.

Automatic selection follows the phone's AP, not the Apple cluster. If the AP is on
149 and the iPad/Mac use 44, that mismatch remains. Testing 44 means associating to
an AP already on 44; the app then chooses it without a manual channel value. Using
Apple devices without a common router still uses direct AWDL, but this driver
currently needs its own station association. Off-channel/master-following and
aggregation are separate work, not implemented by this candidate.

## Sources and paired artifacts

Apply userspace patches 0001–0009 in `addons/airdrop/owly-mediatek/`, kernel patches
0001–0010 in `addons/airdrop/kernel/`, and use the updated add-on source together.
Do not mix the automatic-channel add-on/radio with an older 149-only driver and
expect other channels to work. Preserved external source is under
`/home/minhdang/Work/airdrop-work/owly` and the existing Android-clang kernel kit.

Candidate bundle: `/home/minhdang/Work/airdrop-work/out/fixed-performance-20261112/`.
See its SHA256SUMS and build-metadata.txt for actual artifacts and static checks.
No installer is run automatically. Keep the previous known-working artifacts.

## Owner's combined test round

1. Back up the current working driver and service binaries. Use the existing USB,
   guarded boot and automatic restoration procedure; do not live-reload the driver.
   Install the matching candidate components only when physically ready to recover.
2. Leave Mac/iPad Wi-Fi and Bluetooth on and AirDrop discoverable. Start the app
   normally; confirm the log says Fixed mode on the actual connected AP channel.
   No channel configuration should be requested by the app.
3. Use `RUST_LOG=info,owly_awdl=debug` for the radio daemon when collecting diagnostics.
   Record `CHANNELDIAG`, peer validity, receiver discovery and send start/accept/
   completion timestamps. Keep logs private.
4. Send the same 21–25 MiB incompressible media to Mac, then iPad if it appears.
   Record time after acceptance, size, result and receiver SHA-256. Verify Mac/iPad
   can still see and send media to the phone; preserve a received copy and hash.
5. If testing an AP on 44 or 6, reconnect before starting a fresh session. The app
   must detect that channel automatically. Compare the actual announced peer
   sequences each time; do not assume Apple stayed on the same schedule.
6. Stop the session and verify ordinary Wi-Fi/Bluetooth and cleanup. If throughput,
   reliability or recovery regresses, restore the previous paired binaries/driver.

Success means automatic channel selection, measured faster/reliable outgoing
transfers, valid iPad discovery and unchanged receiving/recovery. Compilation alone
establishes none of those runtime outcomes. Full channel following remains pending.

See also [airdrop-kernel-next.md](airdrop-kernel-next.md): injected frames leave at the BSS lowest basic rate (source reading, unmeasured), which should be read together with the channel-overlap explanation above.
