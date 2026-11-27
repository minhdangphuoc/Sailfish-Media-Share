# Receive-loss census, Phase 1 — 17 November 2026

PC-verified only. **Nothing installed, no device contacted, no reboot, no commit.**
This is observation-only instrumentation for the A-MSDU receive loss in
`airdrop-receive-loss-handoff-20261117.md`. It is not a fix.

## What changed (driver patch 0028, on top of 0027)

Patch: `scratchpad/out/awdl-census-p1-20261117/0028-gen4m-awdl-census-p1.patch`
(applies cleanly to the 0027 tree). Built module and checksums below. Source tree
used for the build: `scratchpad/build/gen4m-awdl-census-p1`.

| Item | Where |
|---|---|
| Probe silent-return reasons counted (stage 0 only): no HdrTran, length, span, ethertype, IP fields, UDP/port/magic, tag hex, seq, pattern | `nic/nic_rx.c` `nicRxAwdlProbe` |
| Payload-independent census of every data-typed RFB: `[HdrTran][payload fmt][length bucket]` | `nicRxAwdlCensus`, called after `nicRxFillRFB` |
| Numbered census lines (SN, TID, fmt, HdrTran, length) for frames of 500–1600 bytes, capped at 256 | same |
| Uncounted exits: DMA read not ready, segmented skip, out-of-definition type, SW-defined frame sent to management vs data path | `nicRxAwdlNote` from `kal_pdma.c` and `nicRxProcessPacketType` |
| New ICS record `0xa008` at epoch begin and end (counters, packet-type counts, sniffer flag, RX format, descriptor size) plus kernel-log lines naming the descriptor op | `awdl_phase1_record` |
| Census-only **control epoch**: same counters and probe with no monitor and no RF role | op6 modes 3/4, `nicRxAwdlCensusStart/Stop` |
| Pure helpers shared with host tests | `include/nic/awdl_census.h` |

Control epoch rules: lease 1–60 s; ends itself at the deadline (checked on the next
data frame) or on an explicit stop; refused with `-EBUSY` while any epoch is
active; an RF-role start ends it (with its end record) and takes over. The probe
accept set is identical to 0027 — a differential test confirms it.

Build identity: vermagic `6.12.38-4k SMP preempt mod_unload modversions aarch64`;
all 404 imports identical to 0027, so no new imports; same 15 unversioned imports.

- Build ID: `26b97bb5b622dac6e06d4485a5dce4834d0413c9`
- Module SHA256: `ea112a32bf8708b89f70239acf1d0d1df732a26c29fd68c817551450734a0822`

## Host tools

- `addons/airdrop/tools/decode-awdl-census.py` — reads `0xa008` records (`--raw`) and
  census lines (`--dmesg`), pairs begin/end, and with `--acks aggregate-ack-evidence.json`
  reports for every Block-Acked sequence number whether the host saw it and in what
  shape. Missing, truncated or inconsistent evidence exits 2.
- `addons/airdrop/tools/awdl-census-ctl.c` — `start LEASE_S` / `stop` for the control
  epoch over raw nl80211 (`--dry-run` prints the payload). Cross-build it like the
  other phone tools; not built or deployed.
- `addons/airdrop/tools/awdl-data-probe.c` — optional 7th argument `BURST` (1–8):
  that many consecutive numbered requests per slot, so the router can aggregate the
  echoes. Default 1 is unchanged; the summary now includes `"burst"`.

## Tests run (all pass)

```
python3 -I addons/airdrop/kernel/tests/run-census-tests.py  <tree>
python3 -I addons/airdrop/kernel/tests/run-rx-diag-tests.py <tree> --probe
python3 -I addons/airdrop/kernel/tests/run-rf-tests.py      <tree>
```

`<tree>` = `scratchpad/build/gen4m-awdl-census-p1`. The last two also still pass on the
0027 tree. Coverage: every probe reject reason and boundary, 200,000 fuzzed frames,
a 300,000-case differential against the 0027 probe condition, census index mapping,
record layout round trip through the decoder, census-only epoch lease/expiry/
exclusion/supersede, counters and end record, op6 mode validation and dispatch, and
the control client payloads. The burst probe was checked on loopback only.

## Not covered

- No device run of any of this. The kernel-side census has only been exercised in
  host stand-ins and a clean module build.
- The control epoch ends on the next data frame after its deadline; with no traffic it
  stays open until a stop or an RF-role start.
- The census sees frames only after descriptor parsing, so exits before
  `nicRxProcessDataPacket` are visible only through the new notes and the packet-type
  counts.

## Next gate

Phase 2 needs explicit approval for each of: installing 0028, one reboot, and each
device experiment. No automatic downgrade; the 0027 module stays the rollback.
