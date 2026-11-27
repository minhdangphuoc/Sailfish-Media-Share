# 0019: packets counted as dropped still delivered

14 November2026. **Approved guarded boot passed.**0019 is loaded in memory;
0018 was restored on disk and the guard is inactive. Original programs/config
are unchanged, both APIs idle and normal router Wi-Fi verified. One radio comparison has since run: no duplicate in140 monitored replies, but
segmented RX warnings stopped it early; no full stability PASS.

## Verified defect and scope

The shared `qmPopOutReorderPkt` puts an RFB on a return queue and updates its
statistics/cache bookkeeping. That return queue carries both packets for host
delivery and packets to free. It does **not** set `eDst` to NULL. Later,
`nicRxIndicatePackets` dispatches by `eDst`; a packet still marked HOST is delivered.

Three pending-ahead paths omit the required NULL assignment:

- `paDropDup` counts a duplicate drop but leaves its destination unchanged.
- `paDiscard` counts discarded pending packets but leaves their destinations unchanged.
- `paRollback` counts out-of-window rollback drops but leaves their destinations unchanged.

These are distinct from intentionally delivered fall-behind/no-drop packets.
Other actual drop sites already explicitly set NULL before calling the shared
helper. `CFG_RX_PENDING_AHEAD` is enabled in `include/nic/que_mgt.h:257`.

Patch `addons/airdrop/kernel/0019-gen4m-awdl-rx-drop-disposition.patch` adds exactly
those three assignments and one explanatory comment. It changes no receive-window
math, aggregation thresholds/formats, firmware commands, ACK behavior, vendor ops,
leases, watchdogs or userspace. These existing paths are shared with ordinary
Wi-Fi, so the correction applies there too; it is not limited to monitor sessions.

The saved ordinary-UDP duplication and partial-A-MSDU warnings make the receive
path relevant, but **the trace does not establish that these three paths caused
UDP seq26's15 duplicate deliveries**. This patch fixes a separately reproducible
code defect. A successful host test must not be described as a demonstrated cure
for the phone failure or as completed receive/aggregation tuning.

## PC verification

Bundle: `scratchpad/out/awdl-rx-disposition-0019-20261114`.
Isolated build tree: `/tmp/gen4m-awdl-rx-disposition`; original0018 tree preserved.

The host harness extracts actual `qmPopOutReorderPkt`, `paDropDup`, `paDiscard`
and `paRollback` definitions. Only surrounding kernel queue/statistics primitives
are modeled; it does not model firmware or the full reordering algorithm.

- Original0018 source:28 disposition/bookkeeping checks, six failures proving
  discard candidates remain HOST (duplicate, three pending frames and two rollback
  cases). This is an expected negative regression, not a passing test.
- Fixed source:28/28 pass under ASan/UBSan. Checks cover duplicate disposal,
  complete pending discard, ordinary/wrapped sequence windows, preserving an
  in-window packet, refusing inappropriate rollback, counters/cache bookkeeping,
  and ordinary valid delivery remaining HOST.
- Existing0018 RX observer tests pass, including bounds, cap, concurrency and
  unchanged RFB contents.
- Exact patch replay reproduces the changed source byte-for-byte.
- Module build with the BUILD.md kit completes. Existing modpost unresolved-symbol
  warnings remain; no new touched-file compiler warning was found.
- Three boot-controller checks pass: unapproved/radio phases refused, disk
  restoration ordered before health checks, actual rollback restore action tested.
- ELF comparator passes stock self-comparison and detects injected CRC mismatches
  in both version tables. It reports the coverage limitation below rather than
  masking it.

Built module `wlan_awdl_rx_disposition_0019.stripped.ko`:

| Check | Result |
|---|---|
| SHA256 |86e1516306e5ffcd290b1a6cf132748ca60ee9842c2e5fe3549ab0805d8dd225|
| Build ID |6f0b8adbfa43681a9741db19b89354d6b20a00b3|
| Vermagic |6.12.38-4k SMP preempt mod_unload modversions aarch64|
| Recorded CRCs |390 in each table;0 mismatch,0 candidate entries absent from stock|
| Imports |404 versus stock404, identical names,0 new imports|
| Versus already-tested0018 |Identical CRC tables and import names|
| Complete import CRC coverage |**INCOMPLETE:15 imports have no CRC entry**, same as0018|
| Phone boot / traffic |NOT RUN|

### Existing version-coverage gap, explicitly retained

Stock has405 CRC names; the kit-built0018 and0019 tables have390. Fifteen imported
symbols are missing their CRC entries in both kit-built modules. They are **not**
weak imports. `compatibility.json` deliberately reports strict full-coverage
`pass:false`; zero recorded mismatches does not imply complete import checking.
`verification.json` records the separate exact baseline equivalence. No CRCs were
copied/transplanted or overridden to hide this difference.

Missing symbols are listed in `verification.json`: aee_kernel_warning_api_func,
conn_dbg_add_log, conn_pwr_drv_post_off, conn_pwr_drv_pre_on,
conn_pwr_register_event_cb, conn_pwr_send_msg, connectivity_export_show_stack,
dvfsrc_get_required_opp_peak_bw, lbat_user_register, mddp_check_subfeature,
mddp_drv_attach, mddp_drv_detach, mtk_ccci_register_md_state_cb,
mtk_disp_notifier_register and mtk_disp_notifier_unregister.

The build kit kernel's `kernel/module/version.c:66–68` warns once and permits a
missing symbol version. That explains why earlier boot success cannot establish
ABI validation for these entries.0019 adds no new coverage gap relative to the
already-tested0018, but full CRC coverage remains unverified. Do not label this
as a clean405-entry stock match. This limitation must be visible before any
boot approval; improving kit coverage is separate work.

## Proposed guarded boot only — approval required

Finish transfers, close Media Share and keep the phone on router Wi-Fi. The
controller expects retained0018 on disk and loaded, the installed17b75af…/509b3f…
programs, unchanged auto radio configuration, idle service APIs, inactive radio
roles/no reader, normal router36 and gateway3/3, and no active rollback guard.
A mismatch refuses before module staging/arming.

After explicit approval for staging, one guarded reboot and the guard's automatic
recovery reboot if needed, run from the PC repository root:

```sh
# Offline:
python3 addons/airdrop/tools/run-awdl-rx-disposition-boot.py --check
# Only after owner approval:
python3 addons/airdrop/tools/run-awdl-rx-disposition-boot.py --phase stage --approved
python3 addons/airdrop/tools/run-awdl-rx-disposition-boot.py --phase boot --approved
# After the phone returns, is unlocked and USB access is allowed:
python3 addons/airdrop/tools/run-awdl-rx-disposition-boot.py --phase verify --approved
```

The helper uses the established USB-bound strict-host SSH connection to
root@192.168.2.16 via enx3a3fafa6fbc0. It uses a fresh stage
`/opt/awdl-rx-disposition-0019` and backs up the exact current0018 module. It arms
the existing300-second guarded-boot service before replacing the disk module.
If verification cannot complete, the guard restores0018 and reboots automatically.
The owner must approve that possible recovery reboot too. Never rmmod/insmod.

Unlock and allow USB promptly after boot. Verification first checks the loaded0019
identity, then stops the guard so its ExecStop restores the saved0018 on disk,
restores prior guard files, and checks normal Wi-Fi, original programs/config,
idle roles/no reader and read-only op6 query. The candidate stays loaded only in
memory; returning to0018 in memory requires another separately approved reboot.
The fresh working module remains in the stage backup. No permanent retention is
requested or implied.

No monitor enable, scan, injection, transfer or throughput trial is part of this
boot operation. Stop on assert/reset/panic or failed recovery; do not proceed to
radio testing or reboot manually without approval. If boot passes, prepare a
fresh separately approved ordinary-data comparison with the same strict packet
and diagnostic gates. Do not waive the partial-A-MSDU warning or duplication.

| Gate | Status |
|---|---|
| Actual-source bug reproduction/fix |PASS on PC;28 checks|
| Build/imports/recorded CRC matching |PASS, with explicit existing coverage gap|
| Full import CRC coverage |INCOMPLETE,15 missing as in0018|
| Guarded boot / original-Wi-Fi health |PASS,0019 loaded;0018 restored on disk; gateway3/3|
| UDP duplication resolved on phone |No duplicates in140 observed replies; full cure UNKNOWN|


## Observed boot — 14 November, approximately00:30–00:32 EET

Owner approved staging, one guarded reboot and a possible automatic recovery
reboot if the five-minute guard expired. One requested reboot ran; the recovery
reboot was not needed. After unlock/USB authorization, the PC discovered a new
USB interface enxca6f9409a98d, host192.168.2.6, and verified over that USB-bound
strict-host connection.

Loaded note matches0019 build6f0b8adbfa43681a9741db19b89354d6b20a00b3. Verification
stopped the guard and restored fresh saved0018 to disk before health checks;
module and stage-backup hashes both1c8a5e83…. Original program and radio.toml
hashes matched. Guard inactive, hook/keep marker absent, services active with
both API states idle, roles inactive/no reader. Router retained36/5180MHz and
gateway3/3 passed at3.230/7.691/9.931ms min/mean/max. Read-only op6 query returned
owned0/pending0 and a valid36/80MHz current snapshot. No firmware assert/reset
was observed. The existing version-coverage gap remains; boot success does not
fill missing CRC entries.

Evidence under `scratchpad/out/`: `awdl-visit-stage-20261113T223022Z`,
`awdl-visit-boot-20261113T223031Z`, `awdl-visit-verify-20261113T223156Z`.
Folder names use UTC (13 November); the local observed boot date is14 November.
The verify folder includes final read-only state and `boot-result.json`.

No monitor enable, explicit scan, UDP comparison, file transfer or permanent
retention ran. A fresh ordinary-data test is now prepared for the loaded0019;
it needs separate approval. [Exact next test](airdrop-0019-data-test-20261114.md).

[First0019 ordinary-data result](airdrop-0019-data-test-20261114.md): control
passed; monitoring ran longer without observed duplicates but stopped on actual
segmented RX skip warnings. Original services restored; further work remains.
