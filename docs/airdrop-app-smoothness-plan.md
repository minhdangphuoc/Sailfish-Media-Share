# AirDrop app smoothness plan

Created 2026-11-12. Scope: make the permanent app's send lifecycle predictable,
reduce avoidable activity during sends, and report the real transfer phase/error.
Keep receiving, permanent boot startup, saved identity and Fixed mode intact.

## Confirmed issues and implementation

1. [x] Stop background discovery for the duration of outgoing transfers. Abort its
   task so an in-flight /Discover and the child mDNS browser are cancelled too.
   Resume only after the final outgoing send completes, fails or is cancelled.
   Keep receiver announcements/listener active when the owner enabled receiving.
2. [x] Reuse the session's BLE wake advertisement for outgoing sends instead of
   creating a second one. Retry registration if it was unavailable at startup.
3. [x] Stop repeatedly probing firmware monitor support once our own running
   session already established support. Continue checking radio/association state.
4. [x] Propagate upload-write failures immediately. Do not call upload_sent() after
   a failed body write and then wait another60 seconds for a completion response.
   Keep the existing30-second per-write and60-second final-response limits.
   Bound TLS close so a finished/failed transfer cannot hang during cleanup.
5. [x] Log discovery, preparation/asking, acceptance, upload progress, final HTTP
   response and completion timing. Progress counts bytes written locally, not
   bytes independently verified by the receiver. Do not log file contents.
6. [x] Honour the receiver's actual TXT compression flags, matching the CLI; keep
   the existing fallback flags only when discovery has no TXT capabilities.
7. [x] Limit app progress updates to four per second plus the first/final update;
   preserve final totals. Ignore progress/outcomes from an already-cancelled send.
8. [x] Compile matching add-on and CLI; preserve before/after patches and artifacts.
   Add focused regression checks but leave execution and media-transfer tests to
   the owner, consistent with the earlier no-tests request.
9. [x] Make Stop idempotent: an already-idle add-on still emits the idle
   acknowledgement, preventing the app from getting stuck on stopping after a
   service restart. This was reproduced in post-update app-state verification.
10. [x] Update the permanent installation without changing the kernel or introducing
   a timer/reboot. Preserve previous binaries. Wait if a transfer is active;
   restarting the add-on otherwise briefly stops its current discovery session.
   Verify installed identities, service startup and availability afterward.

## Deliberately conditional work

Do not change ACK policy, add arbitrary monitor delays, turn on promiscuous mode,
randomize SenderID, disable successful receiving, or follow Apple's channel sequence
without a controlled comparison. No UI redesign, manual channel setting or Shared
mode. These changes cannot guarantee faster radio throughput or fix iPad discovery.

## Owner acceptance round

- Send the same72KB,5MiB and25MiB incompressible files to the same Mac. Record
  accept-to-finish time, Mac result and SHA-256; distinguish slow from stalled.
- Compare CLI/app on the same installed build, AP channel and recorded Apple slot
  sequence. Keep receive/background settings explicit; a CLI send while the app
  still advertises is not an isolated test of background activity.
- Check cancellation and a dropped connection produce one clear terminal result,
  discovery returns afterward, and Mac-to-phone receiving still works.
- Confirm normal Wi-Fi and permanent startup remain intact. iPad visibility remains
  a separate unresolved acceptance criterion; do not infer it from Mac success.

## Completion evidence

Implementation and permanent deployment completed 2026-11-12. Both aarch64-musl
release builds succeeded. Regression sources compiled with `cargo check --tests`;
unit tests were NOT executed and no device file-transfer test was started.

An actual lifecycle issue was reproduced during deployment: the app reported
AirDrop `stopping` while the replacement add-on was idle. After adding the idle
acknowledgement and issuing the normal Stop request, the app's GetProtocols now
reports AirDrop `running`. Both services remain active/enabled, Wi-Fi is connected,
and Probe reports available=true. No kernel change, reboot or timer was involved.

Installed add-on SHA256:
`ac8a0e5492fae6dd2f3ae3242b5d4f83bcf9cc9aaab04cb960f5df3d497da6f6`.
Matching CLI SHA256:
`5ce79e25dfbbcdaff19e6fd76118cd08a8f526eed66a546053a7e615cee18596`.
Backup: `/var/lib/mediashare-airdrop-install/smoothness-20261112T092420Z/`.
Artifacts/source/patch: `/home/minhdang/Work/airdrop-work/out/smoothness-20261112/`.
Shared source patch: `addons/airdrop/owly-mediatek/0010-owly-sender-failure-and-timing.patch`.
The add-on changes are in `addons/airdrop/airdropd/src/main.rs`.

The owner acceptance round above remains pending. Better throughput, elimination
of a Mac-side Receiving stall, cancellation/discovery recovery under real traffic,
and unchanged receiving have NOT been established by these checks.
