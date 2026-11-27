# 0027: connected-monitor cleanup after disconnect

16 November 2026. **0027 installed and boot-verified; disconnect-cleanup regression not yet run.**
This addresses monitor ownership stuck after disconnecting. It does not claim
to fix connected receive loss, Finder flicker or throughput.

## Verified defect

Read-only USB evidence in
`scratchpad/out/awdl-connected-report-20261116T160251Z` showed no association,
op6 active with zero lease and disable pending, and repeated standalone EBUSY.
The kernel stop path required `awdl_rf_snapshot()`, which rejects disconnected
stations. Consequently it could not send disable, and the watchdog retained
ownership. Standalone correctly refused while that ownership remained.

## Change and safety boundary

[Patch 0027](../addons/airdrop/kernel/0027-gen4m-idle-rf-monitor-cleanup.patch)
changes only `os/linux/gl_vendor.c` on top of 0026.

Disable validation and firmware-command enqueue now happen in one main-thread
OID. With a valid connected snapshot, it uses fresh negotiated geometry as
before. Otherwise saved monitor geometry is permitted **only** when:

- The AIS BSS is inactive and disconnected, and AIS is IDLE.
- No scan/join/roam/channel ownership, pending request or channel switch exists.
- No BSS is active, DBDC is disabled and there is at most one link.
- The saved band/index/80 MHz geometry and its four regulatory channels validate.

The fallback sends only enable=0 through the existing firmware monitor command.
It cannot enable a role or retune an active associated BSS to the saved channel.
Failed validation/transport retains ownership and watchdog retries. A transient
scan remains a refusal until the radio is safely idle. Hardware-not-ready remains
a refusal. Valid changed connected geometry uses the fresh snapshot; an
unsupported changed connected geometry still refuses cleanup rather than using
saved geometry.

Stock `wlanoidSetMonitor()` already carries configured geometry with its disable
command (`common/wlan_oid.c`); this adds no firmware command format. Nevertheless
firmware handling of this newly reachable disconnected case is **unverified**.
Command submission success remains host-side success, not independent firmware
acknowledgement. No bookkeeping-only force-clear or guard bypass is introduced.
No ABI/default/aggregation/schedule changes and no new imports.

## PC evidence

Bundle: `scratchpad/out/awdl-idle-cleanup-0027-20261116`.

- Actual-source sanitizer harness: 0026 fails the disconnected-expiry regression;
  0027 passes. Includes 15 unsafe-state refusals, failed-disable ownership/retry,
  invalid requests, connected fresh geometry and existing monitor lifecycle tests.
- Standalone/helper harnesses pass, including 300,000 payload fuzz cases and FIFO
  regrant checks. Exact patch replay matches built source.
- AArch64 module builds with the preserved BUILD.md kit; compiled production
  RX-policy command-table check remains passing.
- SHA256: `6ab1df6e8283a40709e88193d3104f649347471481f214bbed889e4f465754b0`.
- Build ID: `9ff1c64c7ad2ad78fc6db3117efa217431450de5`.
- Vermagic: `6.12.38-4k SMP preempt mod_unload modversions aarch64`.
- All 404 imports and both 390-entry version tables exactly match 0026; zero new
  imports or recorded CRC differences versus stock. The inherited 15 unversioned
  strong imports remain. Full CRC coverage is not established.

## Deployment and gates

A concrete atomic installer and deployment plan are bundled, but have not been
staged. Fresh approval is required for installation and one reboot. Preserve
0026 passively; no automatic downgrade, recovery reboot or live module reload.
Programs, UI, owlyd, radio settings and aggregation policy are unchanged.

After boot, verify loaded/disk identity, services, inactive roles and normal
Wi-Fi. An unassociated phone is not a Wi-Fi recovery PASS. The subsequent
separately approved regression should run connected monitoring, disconnect,
observe ownership clear, and check normal Wi-Fi return. Stop on firmware faults,
uncleared ownership or recovery failure. Only after this gate should the planned
sniffer baseline and receive-loss comparison proceed.

## Activation — 16 November, 18:13 EET

The owner approved installation and one reboot. Atomic installation passed:
0027 on disk while 0026 remained loaded; program/config hashes unchanged, no
active transfers, and the original module saved passively. One normal reboot
was requested. No automatic rollback/recovery reboot or live module reload.
Boot verification awaits the owner unlocking the phone and allowing USB
networking. Evidence pointer: `scratchpad/out/awdl-0027-activation-current.txt`.
The disconnect-cleanup regression has not run.

## Boot verification — 16 November, 18:15 EET: PASS

USB interface is now `enxcaf1be83349e`. New boot ID
`a6708a84-b3e6-427e-8b47-486f23059b75`; loaded build ID and installed module
hash match 0027. UI, add-on, owlyd and radio configuration hashes remain unchanged.
Both services are active and idle. Legacy, standalone and RF role queries report
inactive; RF disable pending is zero. Wi-Fi auto-associated to CatchMelfYouCan
on channel 36. Gateway replies: 3/3, zero duplicates/loss, 1.999–9.312 ms.
Saved boot logs contain no matched firmware assert, panic, Oops or module symbol/
version failures. Early add-on startup logged ENODEV for its monitor-off recovery
before wlan0 appeared; later explicit role queries and Wi-Fi checks passed.

This verifies activation and normal Wi-Fi only. Reboot itself resets prior role
state, so an inactive role after boot does not prove the cleanup fix works.
The controlled disconnect-cleanup regression still needs separate approval.
