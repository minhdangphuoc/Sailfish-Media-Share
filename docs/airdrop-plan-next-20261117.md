# Connected AirDrop receive loss — plan for the remaining work (17 November 2026, evening)

Plan only. Nothing here was run on the phone; no source, module or commit was changed.
The only things executed while writing it were the offline host test runners (they
build in a temporary folder and write nothing into the project).

Roles: **Conductor** (Fable) sequences steps and writes prompts only. **Opus** does
design, debugging and review. **Sonnet** writes code and scripts. Medium effort on every
stage. A running stage is never stopped to change settings.

Standing rules (apply to every step): USB-bound access only; no router channel change;
no `rmmod`/`insmod`; no automatic downgrade; aggregation stays on; no commits; no
stability claim without the evidence named in the step. Device steps run without asking,
**except** the three owner gates: **[REBOOT]** (owner unlocks and re-enables USB
networking), **[LOGIN]**, **[EXTERNAL]** (Mac, iPhone, another access point).

---

## 1. Verified state

| Item | State | Evidence |
|---|---|---|
| Cause of the loss | With the op6 RF monitor role on, firmware delivers the router's A-MSDUs for this phone untranslated (`hdrtran=0`). The host dropped them and the reorder buffer stalled ("Bub Timeout"). The handoff's "loss before decoded ingress" is wrong in the host sense. | `docs/airdrop-census-phase2-results-20261117.md`, runs E0/E1 |
| Capture r2 | SHA256 matches the handoff; 10 of 50 lost (probes 16, 17, 30, 31, 34, 35, 36, 37, 39, 40); 53 selected MPDUs all Block-Acked | `scratchpad/out/awdl-rxonly-aircapture-0027-20261117-r2/` |
| Loaded driver | 0029, Build ID `ad98067e…`, stripped SHA256 `b103ec50…`, patch SHA256 `6b8604f0…` | `scratchpad/out/awdl-fix-0029-20261117/`, `awdl-0029-install-verify-20261117T121310Z` |
| 0029 result | Monitor on: 50/50 in 5 of 6 runs, all aggregates converted, 0 rejects, 0 duplicates at the socket. Monitor off: 50/50. | `scratchpad/out/awdl-fix0029-*` |
| Sixth run | RF start refused with `-EBUSY` before any epoch; cleanup clean | `scratchpad/out/awdl-fix0029-soak1/` |
| Size sweep | 700–1400 byte payloads all 50/50. The router aggregated only at 512 and 700 bytes, always two sub-frames. `seg[own]` 0 everywhere. | `awdl-fix0029-sw*`, `big1`, `big2` |
| Rollback on phone | `/opt/awdl-fix-0029/prior-on-disk.ko` = 0028 | install log |

Correction to `docs/airdrop-fix-0029-20261117.md`: its "Build and checksums" table still
shows the build from before the size-bound fix (`0b3a2bb6…`, `ada32129…`, patch
`2e96b6f0…`). The files on disk and the installed module are the values in the table
above. Fix the table in step D1.

Sample size so far: six monitor-on runs of 50 packets, one router, one channel
(36 / 80 MHz), one phone. This is not evidence of stability.

Open items: segmented or oversized aggregates; packet-number (PN) replay check; other
channels and routers; standalone use; soak and real file transfer; the `-EBUSY` start;
the 0027 disconnected-fallback regression; 15 imports without a version entry.

---

## 2. Assessment of the 0030 tree

Tree `scratchpad/build/gen4m-awdl-fix-0030/` compared with `gen4m-awdl-fix-0029/`
(source diff: 9 files, about 750 changed lines).

**The inferred scope was partly wrong.** 0030 contains two things:

1. **PN replay check for converted sub-frames.** New `include/nic/awdl_pn.h` (no kernel
   dependencies), `u8AwdlPn` in `struct SW_RFB`, a check in release order after the
   reorder buffer (`nic/nic_rx.c`), rekey hooks in `nic/nic_cmd_event.c` and
   `common/wlan_oid.c`, 12 new counters appended to `0xa009`, new log lines
   (`AWDL pn begin|end`, `AWDL pn rel`, `AWDL amsdu pn`, `AWDL census pn`).
   Start byte 3: `00` = handler on and check enforced, `01` = legacy, `02` = handler on
   and check observe-only (counted, never dropped).
2. **Channel geometry table for the RF role.** New `include/nic/awdl_rf_geom.h` replaces
   `awdl_rf_profile` in `os/linux/gl_vendor.c`: 104 geometries (20 / 40 MHz on 2.4 GHz;
   20 / 40 / 80 MHz on 5 GHz) instead of 80 MHz only. Only 36 / 80 MHz is marked
   `validated`; the rest log `class=untested`. The S1 = 171 block that 0029 accepted is
   now refused.

**Not in 0030:**

- Segment reassembly. `os/linux/hif/common/kal_pdma.c` is identical to 0029; the "Skip
  Segmented Data" branch (line 3127) is unchanged. `test_awdl_amsdu_split.c` tests the
  splitting of one A-MSDU into sub-frames, not segments.
- Any change for the `-EBUSY` start. The tool edits (`run-awdl-rf-monitor.py`,
  `run-awdl-data-comparison.py`, `awdl-scan-recovery-body.sh`) only follow the geometry
  table (`--expect-geometry`, a geometry preflight).

**Done and checked now (offline, against the 0030 tree, all exit 0):**

| Runner | Result |
|---|---|
| `run-pn-tests.py <t> --events 200000` | pass, but see the note below |
| `run-amsdu-tests.py <t>` | pass |
| `run-amsdu-split-tests.py <t> --base <0029>` | pass, including "transcript identical to the 0029 handler apart from the PN field" |
| `run-census-tests.py <t>` | pass, including the old 39-counter record |
| `run-rf-tests.py <t>` | pass |
| `run-rx-diag-tests.py <t> --probe` | pass |
| `run-rf-geom-tests.py <t> --base <0029>` | pass, 134,873,088 calls |

Note: with the reduced event count the PN fuzz line read "500003 fuzz events in 0
streams … 0 accepted, 0 dropped". That part did no work at this setting. It must be
rerun with the default count before it counts as a gate (step A2).

**Missing or unknown:**

- The build stopped at 115 of 188 objects (last object 15:51:38). The four changed
  sources did compile (`nic_rx.o`, `gl_vendor.o`, `wlan_oid.o`, `nic_cmd_event.o`
  exist). No `.ko`, no link step, no import or compatibility check.
- `run-mutation-checks.py` (about 50 mutants) has no recorded result.
- The older unchanged runners were not rerun on this tree.
- No patch file, no `scratchpad/out/*0030*`, no document, no installer, no review.
- Design points nobody has reviewed yet:
  - In enforce mode a protected aggregate without a readable PN (RX status group 1
    missing, outside the buffer, key id above 3, or PN 0) is **not converted**
    (`GATE_PN`). If firmware does not supply group 1 for untranslated frames under
    monitor, enforce mode brings the original loss back. No device data exists on this.
  - The rekey hold is 250 ms and the source calls it a guess.
  - The check takes a spinlock with interrupts off for every converted sub-frame.
  - `struct SW_RFB` grows by 8 bytes.
  - `airdropd` rejects an op6 status whose byte 7 is not 0, so `02` (observe) can only
    be used with the daemon stopped, like `01`.

---

## 3. Phases

`<t30>` = `scratchpad/build/gen4m-awdl-fix-0030`, `<t29>` = `scratchpad/build/gen4m-awdl-fix-0029`,
`K` = `addons/airdrop/kernel/tests`, `T` = `addons/airdrop/tools`.
Run runners with `TMPDIR` set to a scratch folder and `PYTHONDONTWRITEBYTECODE=1`.

### Phase A — finish 0030 offline (no device, no gate)

| Step | Role | Action | Pass | Fail |
|---|---|---|---|---|
| A1 | Opus | Review the 0029→0030 diff (`diff -ruN <t29> <t30>` excluding build outputs). Answer in writing: the five design points above; whether the `-EBUSY` reason log of section 4 goes into 0030 (recommended, it saves one reboot); whether the first device run must be observe mode (recommended: yes). | Written decisions, no memory-safety or locking defect | Defects go to A1b |
| A1b | Sonnet | Apply only the changes A1 decided, in `<t30>`, with tests. | Diff matches the decisions | Back to A1 |
| A2 | Sonnet | Full host gates: the seven runners of section 2 with default arguments (PN with default `--events`), plus `run-partial-amsdu-tests.py`, `run-rx-agg-policy-tests.py`, `run-rx-disposition-tests.py`, `audit-offchannel-cancel.py`, `run-offchannel-tests.py`, `run-host-tests.sh`, `run-wake-result-tests.py`, `run-empty-timer-tests.py`; then `python3 -I K/run-mutation-checks.py <t30> --base <t29>`; then `T/tests/test_rf_monitor.py` and `test_data_comparison.py`. | All exit 0; PN fuzz reports non-zero streams, accepts and drops; every mutant KILLED (INVALID ones listed and explained) | Any failure or surviving mutant: Opus debugs, Sonnet fixes, rerun all |
| A3 | Sonnet | Clean full build in a **fresh copy** of `<t30>` (do not reuse the half-built objects), same recipe as the 0029 build (`buildenv/ext2.sh <tree> modules …`, as recorded for 0028/0029). Strip with `aarch64-linux-musl-strip --strip-debug`. Output to `scratchpad/out/awdl-fix-0030-20261117/`: patch against `<t29>`, stripped and unstripped module. | 188 objects; only the known `common/wlan_lib.c` warning; vermagic `6.12.38-4k SMP preempt mod_unload modversions aarch64`; 404 imports, none new; `check-module-compat.py` report identical to the 0029 one (15 unversioned, 0 CRC mismatches); `check-rx-policy-dispatch.py` passes; `patch -p1 --dry-run` clean on `<t29>` and the patched copy equals the build tree | Stop, Opus debugs |
| A4 | Opus | Independent review of the final patch and test evidence (given the patch, not the conclusions). | No blocking finding | Back to A1b |
| A5 | Sonnet | Installer: copy `T/awdl-0029-install.sh` and `T/run-awdl-0029-install.py` to 0030 versions with new pins (0030 SHA/Build ID as candidate, 0029 `b103ec50…`/`ad98067e…` as the expected current module, backup to `/opt/awdl-fix-0030/prior-on-disk.ko`, `/opt/awdl-fix-0029/prior-on-disk.ko` left untouched). Adapt `T/tests/test_0029_install.py`. Copy the patch to `addons/airdrop/kernel/0030-…patch`. | `--check` passes offline; installer tests pass | Fix and rerun |
| A6 | Sonnet | Write `docs/airdrop-fix-0030-20261117.md` (scope, checksums, tests, "not covered") and a "Candidate 0030" section in `addons/airdrop/kernel/TEST-PLAN.md` with the criteria of Phase C. | Reviewed by Opus in A4 or a short follow-up | — |

Rollback for Phase A: none needed; delete the new files.

### Phase B — install 0030

| Step | Role | Action | Gate |
|---|---|---|---|
| B1 | Sonnet | `run-awdl-0030-install.py --phase preflight`, `stage`, `install` (on-disk swap only) | automatic |
| B2 | Conductor | Ask the owner for the reboot; `--phase reboot` | **[REBOOT]** |
| B3 | Sonnet | `--phase verify` after the owner re-enabled USB networking (the USB interface name changes per boot; detect it, do not reuse the old one) | automatic |

Pass: loaded Build ID and on-disk SHA256 equal the 0030 pins; Wi-Fi associated at
5180 MHz; both services active; no BUG/WARN.
Fail or rollback: `--phase restore` puts 0029 back on disk, then one **[REBOOT]**.
If 0029 itself must go, restore 0028 from `/opt/awdl-fix-0029/prior-on-disk.ko` the same
way. Never unload or load a module at run time.

### Phase C — 0030 device verification (automatic after B3)

Same traffic as E1: 50 numbered UDP requests, 200 ms apart, burst 4, PC echo. Services
stopped during runs that use start byte `01` or `02`. One run folder per run under
`scratchpad/out/awdl-fix0030-*`.

| Step | Start byte 3 | Runs | Pass |
|---|---|---|---|
| C1 control | role off | 2 | 50/50; every `AWDL amsdu` and `AWDL pn` counter 0 |
| C2 observe | `02` | 5 | 50/50; `seen` = `ok`; `unchecked` 0 and `gate_pn` 0 (the PN is readable); `would` 0 except for sub-frames that are proven retransmitted copies; `AWDL amsdu pn` values strictly rising per TID across new sequence numbers |
| C3 enforce | `00` | 10 | 50/50 unique replies; `gate_pn` 0; `drop[old]` only for retransmitted copies (same PN as an accepted MPDU); no "Bub Timeout" on an aggregate; no BUG/WARN |
| C4 legacy | `01` | 1 | Loss returns (about 4/50), `off` = `seen`: the A/B switch still works |
| C5 with the daemon | `00`, services running | 3 | `airdropd` accepts the status (byte 7 = 0); discovery still works on the phone side |

Decision after C2 (Opus): if `unchecked` or `gate_pn` is above 0, enforce mode would
drop real traffic. Do not run C3; the PN source needs a redesign (Phase A again). If
`would` counts frames that are not retransmissions, the same.

Rekey coverage: a pairwise rekey cannot be forced without touching the router. Read
`rekey=` and `reset=` in whatever runs happen to include one (the soak of Phase F is the
likely place). Until one is seen on the device, the rekey hold is untested there. State
this in the result document.

### Phase D — housekeeping (offline, any time after A)

| Step | Role | Action |
|---|---|---|
| D1 | Sonnet | Correct the checksum table in `docs/airdrop-fix-0029-20261117.md`; add a line on top of `docs/airdrop-receive-loss-handoff-20261117.md` saying it predates 0028/0029 and pointing here |
| D2 | Sonnet | Put patch 0028 under `addons/airdrop/kernel/` (it exists only in `scratchpad/out/awdl-census-p1-20261117/`) |
| D3 | Opus | 15 unversioned imports: list them from the `check-module-compat.py` report, compare with the stock module's own import list, and state for each whether the stock module imports the same symbol without a version. Outcome is a written risk statement, not a code change. |
| D4 | Conductor | Update the memory notes (0030 real scope; this plan) |

Phases E, F and G follow in sections 4 to 6.

### Phase H — remaining regressions (after F)

| Step | Role | Action | Gate | Pass |
|---|---|---|---|---|
| H1 | Opus then Sonnet | Standalone (no router) session on the 0030 module: existing `T/run-awdl-auto-standalone-test.py` | Phone must be disconnected from Wi-Fi and reconnected: ask the owner if this needs the screen | Session starts, runs and ends; Wi-Fi reconnects afterwards |
| H2 | Opus then Sonnet | 0027 disconnected-fallback: `T/run-awdl-auto-cleanup-test.py`, `run-awdl-auto-reconnected-test.py` per `docs/airdrop-idle-monitor-cleanup-0027.md` | same | Guarded disable runs with the saved geometry; ownership not force-cleared after a failed firmware operation; no stuck role |
| H3 | Opus | Other channels: needs a second access point on another channel or width | **[EXTERNAL]** | Per geometry: `class=untested` start accepted, E1 50/50, clean stop. Each tested geometry is listed by name; the others stay "untested". |

Rollback for all device phases: stop the role (`0600000000`), restart the two services,
check association and gateway ping. If the module is suspect: Phase B rollback.

---

## 4. Phase E — the `-EBUSY` on RF start

### What the evidence already shows

`scratchpad/out/awdl-fix0029-soak1/e1.log`: `06011e0100` → `ack: -16`. No `AWDL` line
in the kernel log, so the refusal came before the epoch.

Start path (`os/linux/gl_vendor.c`, `awdl_rf_start_locked`), every way to `-EBUSY`:

| # | Condition | Fits soak1? |
|---|---|---|
| 1 | Another role active (`awdl.active`, `awdl_st.active`, RF role of another interface) | No: the script checked "RF inactive" just before, and the services were stopped |
| 2 | `awdl_rf_snapshot`: `wlanoidAwdlRfSnapshot` returned anything but success. It returns "not accepted" when the station is not in `NORMAL_TR`, is roaming, has a pending request, or holds or requested a channel | **Yes, likely** |
| 3 | Renewal with other flags or geometry | No: first start |
| 4 | Enable command failed | Not excluded, but no firmware error line |

Leading hypothesis (not proven): the start hit a background scan. In
`soak1/e1-dmesg-new.txt` the station leaves `ONLINE_SCAN` at 604.668 s, inside the
1.5 s after the log window opens (603.18 s), and a further scan request follows at
604.679 s. Other runs show a scan about every 15 s lasting about 1.1 s
(619.678 → 620.809 in soak2). The start time itself is not in the log, so the overlap is
inferred.

### Steps

| Step | Role | Action | Pass / outcome |
|---|---|---|---|
| E1 | Opus | Offline: confirm the table above against the source; decide the reason log. Proposed: one rate-limited line `AWDL RF start reject v=1 reason=<n>` at each refusal in the snapshot OID and in `awdl_rf_start_locked` (log only, no behaviour change), added to 0030 in step A1b. Decide separately whether "not accepted" should become `-EAGAIN`; check first how `airdropd` and `owlyd` treat `-EBUSY` and `-EAGAIN` from op6 start. | Written decision |
| E2 | Sonnet | Implement the log (and tests in `K/run-rf-tests.py`: each refusal gives its reason once). Add `date +%s.%N` and `/proc/uptime` stamps around the start command in the run scripts. | Host tests pass |
| E3 | Sonnet | Device (0030 loaded): 40 start/stop cycles, 3 s apart, no traffic, services stopped; record for each the ack, the uptime stamp and the station state lines. Then 10 starts fired deliberately within 300 ms after a `NORMAL_TR -> ONLINE_SCAN` line appears in `dmesg -w`. | Hypothesis **confirmed** if every refusal has reason "station busy" and lies inside a scan interval, and the deliberate starts are refused. **Rejected** if a refusal occurs with the station in `NORMAL_TR`. |
| E4 | Opus | If confirmed: the fix belongs in the caller. Specify a bounded retry (for example up to 5 tries, 400 ms apart, then report failure) for `T` scripts and for the add-on's start path; no driver change that starts the role during a scan. If rejected: debug from the reason code. | Design note |
| E5 | Sonnet | Implement E4; rerun the 40 cycles. | 40 of 40 starts succeed within the retry bound, or each failure is explained by its reason code |

Rollback: tool and add-on changes only; restore the previous add-on binary from its
backup folder. No reboot needed unless the module changed.

---

## 5. Phase F — large and segmented aggregates

### Limits

- One untranslated MPDU fits a single RX buffer up to 2218 bytes. Anything larger arrives
  as several segments (first 2352 bytes) and is dropped in `kalDevReadData`
  ("Skip Segmented Data"), because `fgIsEnableMon` is never set in this build.
- This router has only ever sent two-sub-frame aggregates of packets up to about 700
  bytes (1152–1420 bytes on air). So the gap is real in code and unreached on the device.
- `seg[own]` (first segment addressed to us) is the counter that shows a reached gap.

### How to provoke larger aggregates

| # | Method | Needs | Notes |
|---|---|---|---|
| P1 | Larger bursts of small UDP: burst 8 (tool maximum), sizes 256–700, interval 100 ms | Probe `SIZE` lower bound is 512 and burst cap 8: Sonnet extends `awdl-data-probe.c` / `awdl-data-echo.py` (size 64–1472, burst up to 32) | Tests whether the router packs three or more sub-frames |
| P2 | Echo fan-out: PC answers each request with N packets (N = 4, 8, 16) sent back to back | New `--fanout` in `awdl-data-echo.py`; probe counts N replies per request | Fills the router queue from the wired side, the most direct way to get many small frames queued together |
| P3 | TCP download with a small segment size: PC sender sets `TCP_MAXSEG` 536 (a socket option on the PC, no router or route change), phone receives 5–20 MiB | Small Python sender and receiver, SHA256 at both ends | A fast stream of small segments; the most likely trigger with this router |
| P4 | TCP download with the normal segment size | same tools | The realistic bulk case. The sweep suggests no A-MSDU above 900 bytes, so this mainly proves the common case is unaffected |
| P5 | Another access point that builds large A-MSDUs (a second router, or a PC with a Wi-Fi adapter running as access point on channel 36 / 80 MHz, which also gives a sender-side capture) | **[EXTERNAL]**, and the phone joins another network **[LOGIN]** | Only if P1–P4 never produce `seg[own]` and the owner wants coverage beyond this router |
| P6 | Host test with synthetic multi-segment descriptors | offline | The only way to test a reassembly design before a router provokes it; part of a later patch, not of 0030 |

Not allowed as a method: changing the router's channel or aggregation settings, or
turning aggregation off on the phone.

### Matrix

Each row is run with the role off (control) and with the role on (start byte `00`), at
least 3 runs each. Record: replies or bytes received, duplicates, `seen`, `ok`, largest
sub-frame count, `seg[own]`, `seg[other]`, "Skip Segmented Data" count, "Bub Timeout"
count, PN counters.

| Row | Traffic | Target on air |
|---|---|---|
| F1 | P1: 512 bytes, burst 8 | 3–4 sub-frames, 1.7–2.3 KB (still one buffer; edge of 2218) |
| F2 | P1: 256 bytes, burst 16 and 32 | many sub-frames, 2–4 KB |
| F3 | P2: 512 bytes, fan-out 4, 8, 16 | two segments (2.3–4.7 KB) |
| F4 | P2: 700 bytes, fan-out 4, 8 | two segments |
| F5 | P3: TCP, segment 536, 5 MiB and 20 MiB | whatever the router builds under load |
| F6 | P4: TCP, normal segment, 20 MiB | A-MPDU of single frames expected |
| F7 | P3 upstream (phone sends) | control for the transmit side |

Roles: Opus fixes the exact parameters and the reading rules; Sonnet extends the tools
(with loopback tests, as for the `SIZE` argument) and runs the matrix. No owner gate
for F1–F7.

### Reading the result

| Observation | Meaning | Next |
|---|---|---|
| Role on equals role off in every row; `seg[own]` 0 | The gap is not reachable with this router. Record: "not reached, not fixed". | Go to Phase G. Reassembly stays an open item for other routers (P5 optional). |
| `seg[own]` > 0, with loss or TCP stalls only when the role is on | Gap reproduced | Opus designs reassembly as a separate patch (0031): where segments are joined (at the DMA read or in a handler-owned buffer), size bound, PN and all-or-nothing rules as in 0029, P6 host tests first. Sonnet implements. Then Phases A–C again for that patch, with one **[REBOOT]**. |
| Role-on throughput clearly lower with `seg[own]` 0 | Different cause (airtime, duplicates, reorder) | Opus debugs before any new patch |
| Duplicates at the socket with the handler idle (as at 1100 bytes) | Translated-path retransmits under monitor, not the handler | Record the count; TCP hides it; no fix planned unless it grows |

Pass for "large aggregates covered" needs a row in which aggregates above 2218 bytes
were actually seen and delivered. Without such a row the result is "not exercised".

---

## 6. Phase G — end-to-end transfer and soak

Preconditions: Phase C passed (enforce mode), Phase E either fixed or its failure rate
measured, Phase F read.

| Step | Role | Action | Gate |
|---|---|---|---|
| G1 | Sonnet | Role-on idle soak without Apple devices: role on with services running, 60 minutes, UDP probe 512 bytes every 200 ms, burst 4, in 50-packet blocks; background ping to the gateway | automatic |
| G2 | Sonnet | PC-side TCP soak with the role on: 10 × 25 MiB download and 10 × 25 MiB upload, SHA256 each | automatic |
| G3 | Conductor asks; Sonnet runs the phone side | Real AirDrop, phone connected to the router: Mac → phone and phone → Mac, sizes 1 MiB, 25 MiB, 200 MiB, 5 transfers each direction and size; then the same with an iPhone or iPad if available | **[EXTERNAL]** for every Apple-side action |
| G4 | Opus | Read all counters and logs; write the result document with sample sizes | — |

Pass criteria (all must hold; anything else is reported as measured, not as "stable"):

- G1: at least 99.5 % of replies over the hour and no block below 48/50; no "Bub
  Timeout" on an aggregate sequence number; `parse`, `sanity`, `norfb`, `gate_pn` all 0;
  `drop[old]` explained by retransmitted copies; gateway ping loss at most 1 %; Wi-Fi
  stays associated; role still active at the end, clean stop.
- G2: 20 of 20 transfers complete with matching SHA256; role-on median throughput at
  least 80 % of a role-off control of 3 transfers each way measured in the same session;
  no stall longer than 5 s.
- G3: 30 of 30 transfers per Apple device complete with matching SHA256 and without a
  manual retry; no stall longer than 10 s; phone → Mac 25 MiB within the earlier
  33–43 s range or better; the phone remains discoverable between transfers.
- Throughout: no kernel BUG, WARN or assert; no deauthentication; every RF start
  succeeds within the Phase E retry bound; services active and role off after cleanup.
- If a rekey happened during the soak: `rekey` and `reset` counted, no loss burst longer
  than the hold, no `drop[hold]` after the hold ended.

Rollback: as Phase B. A failed criterion stops the phase; Opus debugs before any rerun.

The claim allowed after a full pass: "connected receive worked in these N runs on this
router, channel 36 / 80 MHz, this phone, these Apple devices". Nothing wider.

---

## 7. Risks and non-goals

### Risks

| Risk | Effect | Handling |
|---|---|---|
| Enforce mode cannot read the PN on the device | 0030 brings the loss back | Observe mode first (C2); C3 only if `unchecked` and `gate_pn` are 0 |
| PN check drops legitimate frames (order assumptions, rekey hold too long or too short) | New loss or stalls | C2 `would` counter; rekey seen only by chance, stated as untested until then |
| 0030 mixes two features (PN check and 104 geometries) in one install | A geometry fault could be mistaken for a PN fault | Only 36 / 80 MHz is used until H3; other rows log `class=untested`; Opus may split the patch in A1 |
| Half-built tree reused | Stale objects in the module | A3 builds in a fresh copy |
| The `-EBUSY` hypothesis is wrong | Retry hides a real ownership fault | E3 has an explicit rejection condition; the reason log decides |
| Large aggregates never appear | Reassembly stays untested | Reported as "not exercised"; optional P5 |
| Each install costs a reboot and owner time | Slow loop | Fold the reason log into 0030; batch device runs after one reboot |
| 15 unversioned imports | A kernel update could load a mismatched module silently | D3 risk statement; no kernel update during this work |
| Duplicated RX vector per sub-frame, descriptor still says "not translated" | Skewed statistics; a future re-parse would misread | Known from 0029; watch link-quality readings in G1 |
| Small samples | Overclaiming | Every result states run counts; wording rule in section 6 |

### Non-goals

- No firmware change and no attempt to make firmware keep translation on under monitor.
- No aggregation-off workaround; the `awdl-noamsdu-control-0027` draft stays unrun.
- No router configuration change of any kind.
- No enabling of `CFG_SUPPORT_PDMA_SCATTER` or of the stock monitor path (`fgIsEnableMon`).
- No reassembly code before Phase F shows it is reached (or the owner asks for P5).
- No geometry beyond the table; no 160 MHz, 80+80, 6 GHz or channel 14.
- No conversion for TKIP/WEP, four-address, AP, P2P or NAN frames.
- No UI or add-on feature work, apart from the start retry of step E4.
- No fix for duplicate replies from the translated path unless they grow.
- No commits, and no stability statement beyond the measured runs.

---

## Order and owner gates at a glance

1. A1–A6 offline (with E1–E2 folded in), D1–D4 in parallel.
2. B1 → **[REBOOT]** → B3.
3. C1–C5, E3–E5, F1–F7, G1–G2: automatic.
4. G3: **[EXTERNAL]** Mac / iPhone.
5. H1–H2: possible owner action on the phone; H3 and P5: **[EXTERNAL]**.
6. A reassembly patch, only if Phase F reproduces the gap: one more **[REBOOT]**.
