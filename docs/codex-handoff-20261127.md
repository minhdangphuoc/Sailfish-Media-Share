# Handoff to Codex (2026-11-27)

## 1. Current State on Phone (`root@192.168.2.16`) & Repos

- **Phone (`192.168.2.16`, Jolla Sailfish OS `6.12.38-4k`)**:
  - **AirDrop off-channel hopping (Kernel patch `0033` + `owlyd` + `mediashare-airdropd`) is deployed and live-verified on `JollaGuest` (Channel 36, `5180 MHz`)**:
    - Loaded `wlan_drv_gen4m_6858.ko` BuildID: `a6433a4d73745b0afec7382e5bd8d679246e2e43` (SHA-256 `89822b3249c087630dab8755713fda37b53f3e2e4976ffbad550c90ea778cbc7`).
    - `/usr/bin/owlyd` (SHA-256 `1c86faeb547d0475a49d95d3f668b14233e38613e5344cc750836972460369b9`).
    - `/usr/bin/mediashare-airdropd` (SHA-256 `9e85e91f966a89b107ab5955683d7c81073d3416599da576ca6a1b58c9283fab`).
    - Rollback backup of `0032` + prior binaries is at `/opt/awdl-fix-0033/restore.sh`.
    - **Safety rule:** NEVER `rmmod`/`insmod` `wlan_drv_gen4m_6858.ko` live on a running phone; always replace atomically on disk and ask the user before rebooting.
  - **Live test results (`JollaGuest`, Ch 36):**
    - `org.mediashare.AirDrop1.Probe` returns `available: true`, `hintCode: ""` (no `weak-channel` warning).
    - `op6` runs with `[6, 1, 15, 2, 4]` (`rx_format=2`, `AWDL_RF_F_VISITS`), `34` `op4` visits executed across two sessions with `0` watchdog returns and `0` circuit-breaker trips (`st[15] == 0x01`).
    - Concurrent `ping -I wlan0 -c 10 1.1.1.1`: `10/10` received (`0%` loss, `9.652 ms` avg RTT).
  - **Quick Share:** All 10 earlier `/ponytail:ponytail-review` fixes + `jp2601-vendor_mediatek_kernel_modules` (`6005b57` on `origin/mediashare/awdl-quickshare`) are built and deployed.

- **Key Workspace Paths:**
  - Main project: `/home/minhdang/Work/jolla-media-share` (note: not a git repo; `.git` is absent)
  - `owly` Rust workspace: `/home/minhdang/Work/airdrop-work/owly` (uncommitted working tree with `0033` `Visit` hopping changes + prior MediaTek work)
  - Cross-toolchain for musl binaries: `/home/minhdang/Work/airdrop-work/toolchain/x/aarch64-linux-musl-cross/bin` (`aarch64-linux-musl-gcc`)
  - Kernel build output bundle: `/home/minhdang/Work/jolla-media-share/scratchpad/out/awdl-fix-0033-20261127/`

---

## 2. Pending Tasks (Ready for Codex)

### Task A: Remove False-Positive Quick Share "No Wi-Fi" Warning
- **Context:** User noted Quick Share still shows a warning when Wi-Fi is not connected (`degraded("no-network", "...; using Bluetooth and Wi-Fi Direct only")`), even though offline Quick Share via BLE discovery + RFCOMM / Wi-Fi Direct is a supported mode.
- **BLE Discovery Answer:** Yes, when there is no shared Wi-Fi network, BLE advertising/scanning (`BleScanner::nearbyAdvertSeen`) is the only discovery path (mDNS requires LAN; RFCOMM and Wi-Fi Direct only carry data after discovery).
- **What to change:**
  - `/home/minhdang/Work/jolla-media-share/src/transports/quickshare/quicksharetransport.cpp` (`QuickShareTransport::probe()`, lines 173–216): when `!lan.isEmpty()`, `bt.isEmpty()`, and `!addonMissing` (and BLE advertise/scan are supported), return `Availability::available()` instead of `Availability::degraded("no-network", ...)`. Keep `degraded` when `bt` or the Bluetooth add-on is missing.
  - Update corresponding unit tests in `/home/minhdang/Work/jolla-media-share/tests/test_quickshare_transport.cpp`.

### Task B: Project-Wide Code Review Fixes (Security, Null-Safety, No-Unwrap, Clean Code)
Full review was completed (except kernel C outside patch `0033` and C tools in `addons/airdrop/tools/`). Prioritized action list:

#### Priority 1 — Must Fix (Security, Crashes, Resource Leaks)
1. **Local root file read/write via `org.mediashare.AirDrop` D-Bus service:**
   - `/home/minhdang/Work/jolla-media-share/addons/airdrop/packaging/dbus-1/org.mediashare.AirDrop.conf` (L13–24): tighten `context="default"` to `user="defaultuser"` (matching `org.mediashare.Bluetooth.conf`).
   - `/home/minhdang/Work/jolla-media-share/addons/airdrop/airdropd/src/main.rs`: check caller UID (`GetConnectionUnixUser`) + Polkit `org.mediashare.airdrop.use` on `Start`; bind session to caller UID; canonicalize and restrict `saveDir` and `Send` source paths (rejecting symlinks / root-owned files) to the caller's home/media directory; `lchown` received files to caller `uid:gid` (never `0:0`).
2. **Symlink / directory-swap TOCTOU in `Staging` & `chown_tree`:**
   - `/home/minhdang/Work/airdrop-work/owly/crates/owly-airdrop/src/driver/staging.rs`: use `openat(..., O_NOFOLLOW | O_DIRECTORY)` and `mkdirat` / `openat(..., O_CREAT | O_EXCL | O_NOFOLLOW)` / `renameat2`.
   - `/home/minhdang/Work/jolla-media-share/addons/airdrop/airdropd/src/main.rs` (`finish_saved` / `chown_tree`): open `save_dir` with `O_NOFOLLOW | O_DIRECTORY`, check `fstat` owner, and walk/chown via `openat(..., O_NOFOLLOW)` + `fchownat(..., AT_SYMLINK_NOFOLLOW)`.
3. **Unsanitized AirDrop peer file names:**
   - `/home/minhdang/Work/jolla-media-share/src/transports/airdrop/airdroptransport.cpp` (L212–219): apply `sanitizeFileName(of.name)`.
   - `/home/minhdang/Work/jolla-media-share/src/daemon/service.cpp` (`finish()` L713–720, `sortReceived()` L803–824): sanitize fallback name, reject symlinks (`!isSymLink()`).
4. **Dangling symlink creation/overwrite in `FileSink`:**
   - `/home/minhdang/Work/jolla-media-share/src/core/filetransfer.cpp` (L35–40, L96–106): check `QFileInfo::isSymLink()` in `taken()`/`finish()` and open `.part` with `O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC`.
5. **Pre-auth remote OOM & PIN brute-force bypass:**
   - `/home/minhdang/Work/jolla-media-share/src/transports/quickshare/connection.cpp` (L645–656, L237–306): cap `m_bytesBuf` at 8 IDs; cap `m_in` / `m_upIn` at `2 * MaxFrame`; set `setReadBufferSize(2 * MaxFrame)` on TCP sockets.
   - `/home/minhdang/Work/jolla-media-share/src/transports/quickshare/fdlink.cpp` (L129–160): pause `m_readNotifier` when `m_in` >= `2 * MaxFrame`.
   - `/home/minhdang/Work/jolla-media-share/src/transports/quickshare/mdns.cpp` (L435–509, L551–563): cap & prune `m_hostAddrs` / `m_entries`; rate-limit `respondTo()` to >= 1 Hz.
   - `/home/minhdang/Work/airdrop-work/owly/crates/owly-airdrop/src/proto/receiver.rs` (`State::Holding`, L369, L533–636): clear `self.input` when `body.is_none()`.
   - `/home/minhdang/Work/jolla-media-share/src/transports/localsend/pinguard.h` (L23–41): check empty PIN before inserting into `m_fails`; normalize IPv4-mapped IPv6 and mask IPv6 to `/64`; never evict current key; add global backoff.
6. **Remote OTA panic in `owly-radio/src/capture.rs` (L137, L186):**
   - Zero-length `DATA_PATH_STATE` TLV `[0x0c, 0x00, 0x00]` at end of frame causes OOB slice panic `f[here + 3]` / `f[v]`. Bounds-check with `.get(...)` and add a unit test.
7. **UAF & null-deref crashes in Quick Share:**
   - `/home/minhdang/Work/jolla-media-share/src/transports/quickshare/fdlink.cpp` (L151–197): guard `this` with `QPointer<FdLink>` across `emit readyRead()` and `emit error(...)`.
   - `/home/minhdang/Work/jolla-media-share/src/transports/quickshare/connection.cpp`: null-check `m_session` in `pumpSend()` (L996–1040); re-check `m_up` / `m_upState` after `writeFrame(m_up, ...)` in `onUpConnected()` (L1423) and `handleUpFrame()` (L1472) and guard `if (!m_up) return;` in `switchWrite()`.
8. **Bluetooth lease leaks & unsafe signal handler in `mediashare-btd`:**
   - `/home/minhdang/Work/jolla-media-share/addons/bluetooth/btd.cpp`:
     - After `m_watcher.addWatchedService(who)` (L1465, L1494, L1568), verify `isServiceRegistered(who)` and release if already gone.
     - In `restoreFromDisk()` (L1740), only remove `stateFilePath()` when `adapter.isEmpty()` or `restore()` succeeded.
     - Replace `QCoreApplication::quit()` inside `onSignal()` (L1811–1825) with a `SOCK_NONBLOCK | SOCK_CLOEXEC` `socketpair` + `QSocketNotifier`.
9. **Shutdown busy-spin & FD leak in `media-shared`:**
   - `/home/minhdang/Work/jolla-media-share/src/daemon/main.cpp` (L130–165): check `socketpair` return, use `SOCK_NONBLOCK | SOCK_CLOEXEC`, drain `sigFd[1]` & disable `QSocketNotifier` on activation, and close both FDs on exit.

#### Priority 2 — Should Fix (No-Unwrap Rust, Null Safety, Overflow, Tests)
10. **Remove all ~74 non-test `.unwrap()` / `.expect()` / `unreachable!` calls in Rust** (`airdropd`: 7, `owlyd`: 16, `owly-radio`: 12, `owly-awdl`: 2, `owly-airdrop`: 32, `owly-cli`: 5), especially:
    - Mutex locks (`unwrap_or_else(|e| e.into_inner())` or `AtomicU8` for `airdropd` state), notably `owly-airdrop/src/driver/receiver.rs:323` inside `Drop`.
    - `staging.as_mut().unwrap()` in `driver/receiver.rs:662-716`.
    - Untrusted parsers (`http.rs`, `plist.rs`, `cpio.rs`, `compress.rs`).
    - `quirks.rs:150` (`&self.drivers[FALLBACK]`) and `mediatek.rs:823` (`last_error.unwrap()`).
11. **Integer overflow / wrap on untrusted sizes:**
    - `airdropd/src/main.rs:1156` (`total += size` from peer `AskFile.size`) -> `saturating_add`.
    - `owly-radio/src/pcap.rs:88` (`at + 16 + len`) -> `checked_add`.
    - `owly-awdl/src/rate_control.rs` -> `saturating_mul`.
12. **Unbounded growth & lost `Withdrawn` events:**
    - `airdropd/src/main.rs`: cap `tried` (256) and `Session::peers` (64); disallow concurrent `Send` spools (`!self.send_tasks.is_empty()` -> `Busy`).
    - `owly-airdrop/src/driver/receiver.rs:642, 818, 831`: change `try_send(Withdrawn)` to `send(Withdrawn).await`.
    - `owly-awdl/src/driver.rs:350-366, 424-426`: cap `Driver::multicast` at 16.
13. **`SetReceive` live `saveDir` change ignored:**
    - `airdropd/src/main.rs:790-796`: restart receiver when `self.receiving && save_dir_changed`.
14. **C++ / QML Null Safety:**
    - `src/daemon/service.cpp:987-988, 1060-1061` (`find()` unchecked), `onIncoming(nullptr)`, out-params `*errName`/`*errMsg`.
    - `src/daemon/adaptor.cpp:60-64` (`QDBusConnection::sessionBus().interface()` null check).
    - `src/transports/localsend/receiveserver.cpp:264, 350` (`QPointer` null checks).
    - `src/transports/localsend/certificate.cpp:109-119` (OpenSSL `X509_get_*` NULL checks, armv7 negative serial mask, `0600` `open` on `key.pem`).
    - `src/transports/quickshare/connection.cpp:158-165`, `quicksharetransport.cpp:19-27`, `ukey2.cpp:334,441`, `addons/bluetooth/btd.cpp:805-814` (fail closed when `randomBytes()` returns empty; remove `0x5a` hardcoded WPA2 fallback).
    - `ui/share/MediaShareShare.qml:250` (`root.shareAction` null check).
    - `ui/src/main.cpp:33-35` (`client` & `uiService` declared before `view`), `src/cli/main.cpp:275-365, 647`.
15. **Smaller Security & Alignment Fixes:**
    - Reject incoming AirDrop offers when `!m_receiveEnabled` (`airdroptransport.cpp:206`, `service.cpp:955`).
    - Reject duplicate `Transfer-Encoding` in `httpserver.cpp:240-259`.
    - Validate announce `port` (`>= 1024`) and local subnet source in `localsend/discovery.cpp` + `lanmedium.cpp`.
    - Restrict `Settings::set("saveDir", ...)` to user home / `/run/media/`.
    - Align `ifreq` buffer (`#[repr(C, align(8))]`) in `owly-radio/src/native.rs:335`.
    - Guard `Process::signal` (`pid > 1`) in `owly-radio/src/rundir.rs:113` and `O_NOFOLLOW` on `hostapd` files in `setup.rs:522-538`.

#### Priority 3 — Clean Code / Lean (~1,000 lines removable)
- Delete dead `WebShare` + `ReceiveServer` download API (`~335` lines).
- Delete unused `/home/minhdang/Work/jolla-media-share/addons/airdrop/owly-mediatek/src/ics.rs` (`152` lines).
- Deduplicate `airdropd/src/ble.rs` vs `owly-cli/src/bluez.rs` (`~200` lines).
- Move `FakeTransport` out of `libmediashare` into `tests/CMakeLists.txt` (`~142` lines) and consider excluding `mediashare-cli` from user RPM.
- Unify `usableInterfaces()`, `wrapV1`/`sharingFrame`, `org.mediashare.Bluetooth` constants, `normalized()`, and QML `iconFor()`.
- Split `connection.cpp` (extract `BandwidthUpgrader`), `btd.cpp`, and `airdropd/src/main.rs` (`monitor.rs`).

#### Not Yet Audited
- Remaining kernel C outside patch `0033` (e.g. `0001..0032` in `gl_vendor.c`, `nic_rx.c`, `mgmt/wlan_ring.c`) and C tools in `addons/airdrop/tools/` (`icsdump.c`, `vq.c`, etc.).

---

## 3. Useful Build & Test Commands

```bash
# Rust tests (offline)
cargo test --manifest-path /home/minhdang/Work/airdrop-work/owly/Cargo.toml --offline -p owly-awdl -p owly-radio -p owly-airdrop
cargo test --manifest-path /home/minhdang/Work/jolla-media-share/addons/airdrop/airdropd/Cargo.toml --offline

# Cross-compile static aarch64 musl binaries
T=$HOME/Work/airdrop-work/toolchain/x/aarch64-linux-musl-cross/bin
PATH=$T:$PATH CC_aarch64_unknown_linux_musl=aarch64-linux-musl-gcc \
  AR_aarch64_unknown_linux_musl=aarch64-linux-musl-ar \
  CARGO_TARGET_AARCH64_UNKNOWN_LINUX_MUSL_LINKER=aarch64-linux-musl-gcc \
  RUSTFLAGS="-C target-feature=+crt-static" \
  cargo build --manifest-path /home/minhdang/Work/airdrop-work/owly/Cargo.toml --offline --release --target aarch64-unknown-linux-musl -p owlyd

# C++ Sailfish SDK tests
sfdk -c target=SailfishOS-5.0.0.62-aarch64 build-shell bash -lc \
  "ctest --test-dir /home/minhdang/Work/jolla-media-share/build-sdkcheck --output-on-failure"
```
