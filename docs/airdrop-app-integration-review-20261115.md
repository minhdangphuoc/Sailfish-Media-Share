# App integration and recovery review — 15 November 2026

Status: PC review complete. No phone access, staging, installation, service
restart, radio operation or reboot was performed during this review. Sniffer
and aggregation experiments remain deferred. Last verified phone driver: 0026;
this review does not reverify the current device state.

## Fix

The legacy permanent installer overwrote `/etc/owly/radio.toml` with only backend
and station, removing `presence = "auto"` and the selected channels. It now
creates defaults only if the configuration is absent. Existing contents and
permissions are preserved, including an empty file rather than silently
replacing an administrator's configuration. This installer remains pinned to
its historical module hash; it must not be used to deploy 0026.

Three tests execute the actual configuration-writing block against temporary
files. The upgrade regression also fails against the previous overwrite block.
No replacement driver or program binary is needed for this installer-only fix.
The add-on README and source introduction now describe the implemented recovery
and measured connected-mode limitation rather than the obsolete no-op recovery.

## Reviewed behavior

- Probe distinguishes association from hardware presence. Auto resolves once
  per session to connected fixed mode or disconnected standalone mode.
- Standalone reports `managed_monitor`; the add-on leaves its monitor to owlyd.
  Standalone channel preference remains 44, 149, 6.
- The add-on cancels its lease watcher before normal Stop, stops transfer and
  discovery tasks, disables its owned monitor, and releases the radio last.
- Connected RF monitor recovery is bounded to ten seconds and fails on changed
  geometry. A pending withdrawal is not renewed. An inactive controller makes
  no renewal query or start request.
- MediaTek recovery stops the node and withdraws a leftover standalone hold.
  The backend supervisor finishes before node teardown.

These findings verify source behavior and host coverage, not hardware timing.
No additional functional defect was established in those reviewed paths.

## PC verification

| Check | Result |
| --- | --- |
| Add-on `cargo test --offline` | 20 passed |
| owly-radio library tests | 56 passed |
| owlyd tests | 1 API + 11 service tests passed |
| Installer configuration tests | 3 passed |
| Installer `sh -n` | PASS |
| Old overwrite rejected by regression | PASS |

Total: 91 tests. owlyd service tests use a fake backend and private test bus;
they cover owner disappearance, forced service death/restart, lease expiry,
SIGTERM, link loss and lease ownership without using the phone radio.

Reproduce from the project root:

```sh
cargo test --offline --manifest-path addons/airdrop/airdropd/Cargo.toml
cargo test --offline --manifest-path /home/minhdang/Work/airdrop-work/owly/Cargo.toml -p owly-radio --lib
cargo test --offline --manifest-path /home/minhdang/Work/airdrop-work/owly/Cargo.toml -p owlyd
python3 -m unittest discover -s addons/airdrop/tools/tests -p test_install_config.py -v
sh -n addons/airdrop/tools/install-permanent.sh
```

## Remaining non-sniffer work, in order

Each live phone experiment still requires separate approval and a concrete
controller with cleanup. No new phone experiment is approved by this document.

| Next check | PC evidence | Phone result |
| --- | --- | --- |
| Repeated add-on Start/Stop, ending with roles off and normal Wi-Fi | Lease and monitor unit tests pass | Not run in this review |
| Add-on crash, owlyd crash/restart, kernel lease expiry | Fake-backend service tests pass; hardware watchdog not exercised | Not run in this review |
| Disconnect/reconnect and scan while a session is active; clean stop and explicit restart after mode change | Auto-mode and bounded recovery logic tests pass | Not run in this review |
| Manual send/receive in normal use | Owner previously reported a working transfer | Extended/checksummed and interruption coverage deferred to owner |

The first phone check should use the installed setup, no driver replacement,
reboot, aggregation change or Mac requirement. It should record normal Wi-Fi
before/after, each session's lease and roles, and stop on firmware faults or
failure to return to normal Wi-Fi. Connected receive loss/duplicates remain an
open reliability defect; passing lifecycle checks would not clear it.
