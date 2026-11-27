# Receive-loss census, Phase 2 plan — DRAFT for owner review (17 November 2026)

**Nothing here is approved, staged or run.** No device contact, no install, no reboot,
no commit. This plan only becomes actionable step by step, each step after an explicit
owner "yes". Rules carried over: USB-bound access, no router channel change, no
rmmod/insmod on the running phone, no automatic downgrade, normal aggregation kept
(aggregation-off is a diagnostic control only, separately approved).

## Question Phase 2 answers

The five lost A-MSDUs never reach host reorder (Phase 0). Is the cause
(a) the firmware does not deliver them while monitor is on, or
(b) the host drops them between descriptor parse and reorder insertion?

The census sees every data-typed RFB after descriptor parse, with SN/TID, so:

| Block-Acked SN in census? | Reading |
|---|---|
| absent under monitor-on, present under monitor-off | firmware does not deliver (a) |
| present in census but no probe accept / no reorder | host drop after parse (b); reject counters and notes name the exit |
| present in both, no loss | loss not reproduced; see "Stop rules" |

## Gates (each needs its own approval)

| Gate | Action | Rollback |
|---|---|---|
| G1 | **DONE (PC only).** Static AArch64 builds of `awdl-census-ctl` (`af19c05c…`) and `awdl-data-probe` (`3028d9cb…`) in `scratchpad/out/awdl-census-p1-20261117/bin/` | none needed |
| G2 | Script written, not run: `addons/airdrop/tools/run-awdl-census-install.py` phases `preflight`, `stage`, `install`. Fresh root-only backup of the installed module, then replace `/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko` with 0028 (stripped with `--strip-debug`, which reproduces the installed 0027 hash exactly; SHA256 `589ee55b…40df`, Build ID `26b97bb5…`) using the same copy-then-`mv` pattern as the permanent-install rollback | restore the 0027 module (SHA256 `6ab1df6e…54b0`) the same way |
| G3 | One guarded reboot; verify loaded Build ID is `26b97bb5…`, services active, router Wi-Fi 3/3 | owner-approved restore of 0027 plus reboot; never automatic |
| G4 | Experiment E0 (monitor off) | stop census, confirm RF role off |
| G5 | Experiment E1 (monitor on, same traffic) | RF role off, cleanup as in earlier runs |
| G6 | Optional E2 repeat / E3 aggregation-off diagnostic | restore normal aggregation; verify |

Only the module file changes. Services, config and add-on stay as installed. The
module check before G2: vermagic matches, 404 imports identical to 0027 (already done).

## Experiments

Common setup: same router, same channel (no change), same USB-bound shell, same
`awdl-data-probe` with `BURST` 4 so the router tends to aggregate echoes, same slot
count. Record Build ID, kernel log mark and timestamps before each run.

- **E0 control (monitor off).** `awdl-census-ctl start 60`, run the probe, `awdl-census-ctl stop`.
  Expect no loss (earlier control was 10/10). Collect: dmesg census lines, `0xa008`
  begin/end records, capture of Block Acks.
- **E1 monitor on.** Same probe and burst, with the RF role receive-only monitor epoch
  as in the prior approved experiment (0027 behaviour unchanged). Expect loss around
  40/50 replies. Collect the same artefacts.
- **E2 repeat** of E0 and E1 in A-B-B-A order if E0/E1 disagree with history, to
  exclude order or channel-load effects.
- **E3 diagnostic only: aggregation off.** Only if E1 reproduces loss and the owner
  approves separately. It would show whether A-MSDUs are the trigger; it is not a fix
  and must be undone and verified afterwards. (Earlier draft recovery timer for this
  was never tested; do not reuse it unreviewed.)

Analysis (PC): `decode-awdl-census.py --raw ... --dmesg ... --acks aggregate-ack-evidence.json`.
Exit 2 means the evidence is incomplete and counts as no result.

## Stop rules

- Any lost Wi-Fi association, unexpected service state, or unexpected kernel log
  warning: stop, run cleanup, report. No retry without approval.
- Census line cap is 256; if a run exceeds it the decoder flags truncation and the run
  is repeated shorter rather than interpreted.
- If census-only (E0) shows loss, monitor is not the trigger; report and re-plan.
- A negative or inconclusive result is reported as such; no stability claim for
  connected AirDrop follows from Phase 2.

## Known gaps before approval

- `awdl-census-ctl` and the new `awdl-data-probe` build are not cross-built or run on
  the phone (G1).
- Census runs only after descriptor parse; exits earlier in the path show only via the
  notes and packet-type counts.
- Whether burst traffic actually produces A-MSDUs on this router is unverified; the
  decoder's `amsdu` field in the Block-Ack evidence confirms it per run.
- No installer script is written yet; it would reuse the reviewed permanent-install
  module-copy pattern, with hash checks before and after.

## Install script (written, not run)

`addons/airdrop/tools/run-awdl-census-install.py --check` is offline; every device phase
needs `--phase NAME --approved`, one phase per run, nothing chains. Device side is
`awdl-census-install.sh`, modelled on the 0027 install flow:

| Phase | Does |
|---|---|
| `preflight` | read-only: 0027 on disk and loaded, services active, UI closed, no ICS reader, roles off |
| `stage` | create `/opt/awdl-census-0028`, upload candidate and tools, hash check; installs nothing |
| `install` | save `prior-on-disk.ko`, atomic `mv` of the candidate, program hashes unchanged; loaded module untouched |
| `reboot` | one normal reboot request after hash check |
| `verify` | read-only: new Build ID loaded and on disk, services active, roles off, Wi-Fi recorded |
| `restore` | put the saved 0027 back on disk; no reboot, no unload |

No insmod/rmmod, no service or radio change, no automatic rollback. Tools stay in the
stage directory, not `/usr/bin`. Offline tests (6) cover the gates, bundle hashes, the
swap on fake files, refusal on an unexpected on-disk module, and restore. The USB interface
default is a recorded earlier name; pass `--usb` if it differs.

## Decision requested

Install, reboot and each experiment remain separate approvals; none has been given.
