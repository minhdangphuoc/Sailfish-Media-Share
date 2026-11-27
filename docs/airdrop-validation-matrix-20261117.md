# Connected AirDrop: validation matrix — 17 November 2026

Status of the receive-loss work as of driver 0030 (0031 in progress). "Proven" means seen
on the phone in this work; "host" means tested on the PC only; nothing here is a stability
claim for connected AirDrop.

## Proven on the phone (one router, channel 36 / 80 MHz, one phone)

| Item | Result |
|---|---|
| Cause of the loss | Under the RF monitor role the firmware delivers the router's A-MSDUs untranslated; the old receive path could not use them (4 of 50 replies). |
| 0029 fix (convert untranslated own-station A-MSDUs) | 50/50 replies in all monitor-on runs that got a role; monitor-off control unchanged. |
| 0030 PN check (observe and enforce) | Real advancing 48-bit PN seen on raw frames; enforce mode dropped nothing legitimate in 4 runs plus a soak. |
| Short soak | 4/5 rounds 50/50; 1 RF start refused (`-EBUSY`) before any epoch, clean state. Clients must retry a refused start. |
| Long session | 250/250 replies over about 50 s; role ran 30 s (test reader limit), no PN drops. |
| Install path | Stage, atomic swap, one reboot, verify, with the previous module saved for rollback. |

## Not proven

| Gap | Why | What closes it |
|---|---|---|
| Router channels other than 36 / 80 MHz | The device has only been tested there; the RF geometry table is host-tested only | Items A and B below (needs you) |
| Aggregates larger than one RX buffer | This router never sent one (aggregates only up to about 700 B payload); segmented reads are still dropped | A router that sends them, or a reassembly patch |
| Replay rejection | A replay cannot be injected on the device; the PN check is host-tested only | Stays host-only; 0031 closes the known gaps |
| Standalone (no router) | Not re-tested in this work; earlier notes say transfer and long sessions were unverified | Item C |
| Real AirDrop file transfer with an Apple device | No Apple device available to the automation | Item D |
| Long-term stability | Largest run is one 50 s session and a few rounds | Item E |

## Remaining tests

All device actions that do not need you are run automatically. These need you:

- **A. Second router channel, 5 GHz, 80 MHz or 40 MHz (for example channel 149 or 44).**
  Set the router channel by hand, reconnect the phone, tell me. I check the logged geometry
  line (`AWDL RF geometry ... class=`), then run the same E1 round (50/50 expected). Expected
  log class for anything but 36/80 is `untested`; a failure to start must fail closed, not
  guess.
- **B. A 2.4 GHz channel (for example 6, 20 MHz).** Same steps. Channel 14 and 160 MHz are
  refused by design.
- **C. No router.** Phone Wi-Fi on but disconnected. I run the standalone session path and
  the E0/E1-style checks that apply. I will ask before disconnecting the phone from your router.
- **D. Apple device transfer.** You operate the Apple device; I watch kernel and daemon logs
  and report. Needs the add-on in its normal configuration (`MEDIASHARE_AWDL_STATION_RF=1` for
  the connected mode).
- **E. Soak.** Repeated sessions over time once A-D are known; automatic.

## Soak on 36 / 80 MHz, driver 0031 — 18 November 2026

5 consecutive monitor-on rounds (`soak18-1` to `soak18-5`, evidence in `scratchpad/out/`): 50/50
replies each, no duplicates or reordering, no reorder timeouts, no skipped segmented frames, no
BUG/assert, geometry `class=validated` every time, clean exit. Still one router channel only.

## Router channel 165 / 20 MHz, driver 0032 — 19 November 2026

The router came up on channel 165 (5825 MHz, 20 MHz) by itself after a restart; not changed by the
automation. Control (monitor off): 50/50. Monitor on (`ch165-e1`): 50/50, 14 untranslated
aggregates converted (28 sub-frames, 0 parse/gate drops), PN check enforce with no drops, no
reorder timeouts, no BUG/assert. Driver logged `AWDL RF geometry ... pri=165 sco=0 width=0
class=untested` and still started the role. Evidence: `scratchpad/out/awdl-e1-ch165-e0`,
`awdl-e1-ch165-e1`. This is the first channel other than 36 / 80 MHz with receive proven on the phone;
it is not an AirDrop transfer or discovery result, and 165 is not an Apple AirDrop channel.

## Rules that stay in force

USB-bound access only; no router channel change by the automation; no rmmod/insmod;
normal aggregation stays on (aggregation-off is a diagnostic, never the fix); each install
keeps the previous module as the rollback; reboot and login are the only stops.

## Running tests A and B (other channels) — setup done 18 November 2026

Tooling is ready: `addons/airdrop/tools/awdl-e1-run.py IFACE e1 TAG PORT --any-geometry`
(checked on channel 36: prints the link frequency, the geometry the phone reported, and the
driver's `AWDL RF geometry ... class=` line). It does not require the validated 36/80 bytes, so
it will run on other channels; the phone-side script still restores the services and stops the
role itself.

What the owner does, per channel:
1. Set the router's channel (and width) by hand. Prefer non-DFS channels (5 GHz: 36-48,
   149-161; 2.4 GHz: 1-13). The driver accepts DFS channels but marks them untested.
2. Let the phone reconnect; keep it on the same router. Keep the PC on the same router LAN too:
   the probe only accepts 192.168.31.x and the echo server binds the PC's address
   (currently 192.168.31.239; tell me if it changes).
3. Tell me the channel and width. I confirm the phone's link (`iw dev wlan0 link`), run one or
   more E1 rounds and a monitor-off control, and report the geometry class, replies, PN counters
   and cleanup state.

Expected: `class=validated` only for 36 / 80 MHz; everything else logs `class=untested`. A
geometry the table does not know must fail closed (start refused, nothing guessed). A
2.4 GHz channel 14 and 160 MHz are refused by design. Any lost association, unexpected
service state or kernel BUG/assert stops the series; I restore the phone and report.
