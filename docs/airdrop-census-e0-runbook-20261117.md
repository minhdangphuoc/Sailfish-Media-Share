# Experiment E0 (monitor-off control) — runbook DRAFT, 17 November 2026

**Not approved, not run.** 0028 is installed and loaded (verify passed); no experiment has
run. This is the exact command sequence for E0 so it can be reviewed. Running it needs an
explicit "approve E0". E1 (monitor on) is a separate approval and is not described here.

## What E0 does and does not do

- Starts the census-only epoch (op6 mode 3, 60 s lease), runs the numbered UDP burst probe
  through the router, stops the epoch. **No monitor, no RF role, no channel change, no
  aggregation change, no service restart, no module load/unload.**
- Expected: all replies received (earlier control: 10/10), and every echo frame visible in
  the census, including any A-MSDUs. If E0 itself loses replies, monitor is not the trigger.

## Fixed inputs (same as the earlier data comparison)

- Phone is router-associated on 5180 MHz. PC echo peer: `192.168.31.239` (PC address on the
  router LAN; the probe only accepts 192.168.31.0/24 or loopback).
- Staged tools: `/opt/awdl-census-0028/bin/{awdl-census-ctl,awdl-data-probe}` on the phone.
- Token: 16 lowercase hex, fresh per run (`python3 -c 'import secrets;print(secrets.token_hex(8))'`).
- Port: 41496 (not used by earlier runs). Probe: `COUNT=50`, `INTERVAL_MS=200`, `BURST=4`.

## Sequence (one phase each, no chaining)

1. **PC, before anything else:** start the echo server for 90 s.
   `python3 addons/airdrop/tools/awdl-data-echo.py --bind 192.168.31.239 --port 41496 --token $TOKEN --seconds 90 > e0-server.jsonl`
   Confirm the first line is `{"event":"ready"...}`.
2. **Owner (optional, recommended):** start the Mac capture on channel 36 before step 3 and
   keep it running 20 s past the end. Without it the Block-Ack join in the decoder is not
   possible and E0 shows only host-side counts.
3. **Phone, one USB session, in this order:**
   ```sh
   dmesg > before.txt
   /opt/awdl-census-0028/bin/awdl-census-ctl start 40
   /opt/awdl-census-0028/bin/awdl-data-probe 192.168.31.239 41496 $TOKEN 50 200 wlan0 4 > e0-probe.jsonl
   /opt/awdl-census-0028/bin/awdl-census-ctl stop
   dmesg > after.txt
   ```
   The 40 s lease covers the roughly 10 s of traffic plus the drain; `stop` ends the epoch
   and writes its end record. If the session dies, the lease ends the epoch on the next data
   frame. Nothing needs undoing afterwards: no radio, service or config state was changed.
4. **PC:** copy `before.txt`, `after.txt`, `e0-probe.jsonl`, `e0-server.jsonl` and the Mac
   pcap into a fresh `scratchpad/out/awdl-census-e0-<stamp>/`.
5. **Decode:** `python3 addons/airdrop/tools/decode-awdl-census.py --dmesg <new dmesg lines> [--acks aggregate-ack-evidence.json]`.
   Exit 2 means incomplete evidence and counts as no result.

## Stop rules

- Any lost association, service change or new kernel warning/error: stop, report, no retry.
- Any non-zero `ack` from `awdl-census-ctl` (for example `-EBUSY` if another epoch is
  active): stop and report; do not retry blindly.
- A census line cap of 256 reached: the run is cut short and repeated, not interpreted.

## Known gaps before approving

- The 0xa008 ICS records need an open ICS reader. This runbook does not open one, so the
  evidence is the kernel-log census lines and summary lines (the decoder accepts `--dmesg`
  alone). Opening the ICS reader changes service-visible state and would need its own review.
- The probe's `COUNT` is the number of slots; with `BURST 4` it can send more requests
  than 50. Read `attempted`, `sent` and `unique` in the probe summary rather than assuming.
- Whether the router actually aggregates these echoes is unverified; the Mac capture shows it.
- The probe and census-ctl binaries have never run on the phone.
- The PC must stay on 192.168.31.239 and the router channel must not change during the run.

## Decision requested

"Approve E0" with: (a) the Mac capture on or off, (b) whether to skip the ICS reader as above,
(c) the PC interface still at 192.168.31.239. I would then run the sequence as one reviewed
script with the cleanup above, and report; I would not start E1.
