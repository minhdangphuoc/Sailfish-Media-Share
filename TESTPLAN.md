# Media Share: test plan (M1 to M3)

Status: draft, 2026-11-10. Source of truth for requirements: PLAN.md sections 3, 4, 6 (M1 to M3), 7 and 8.
Audience: the engineer writing the tests. Every case below is meant to be implementable without further questions; where the code does not exist yet, the assumed API is stated in section 2 and the test author adapts names, not behaviour.

## 1. Test levels and tooling

| Level | Tool | Runs where | Scope |
|---|---|---|---|
| L1 Unit | Qt Test (`QTest`, `QSignalSpy`, `QTRY_*` macros), one executable per component, registered with CTest | CI (Linux x86_64, Qt 5.15 and the oldest Qt 5 shipped by the oldest supported Sailfish release, i.e. Qt 5.6 if still supported) | Pure logic: PeerRegistry, TransportManager, TransferSession, FileSink/FileSource, LocalSend JSON, HTTP parser, filename sanitiser, AirDrop stub |
| L2 Fake-transport | Qt Test + `FakeTransport` from `src/core` | CI | Multi-protocol paths (merge, tagging, independent failure) before a second real protocol exists |
| L3 Loopback integration | Qt Test, two in-process peers (two `LocalSendTransport` instances, each with its own alias, fingerprint, temp save dir and port) bound to 127.0.0.1 / a dummy interface | CI | Discovery, register, prepare-upload, upload, cancel, TLS, error codes end to end |
| L4 Fuzz | libFuzzer (clang `-fsanitize=fuzzer,address,undefined`), one target per parser | CI smoke (60 s per target per run), nightly 24 h before M3 exit | HTTP request/response parser, LocalSend JSON decoders, filename sanitiser, multicast datagram decoder |
| L5 Desktop interop | Official desktop LocalSend (GUI, Linux) and a LocalSend CLI implementation as a scripted peer, both in a CI container on the same Docker network | CI (container), plus manual on Windows/macOS per release | Wire compatibility with the reference implementation |
| L6 Device | Real Sailfish device (aarch64 current release, aarch64 oldest supported release), Pixel, Samsung, iPhone with LocalSend, desktop peers | Manual / semi-automated over ssh | PLAN section 8 matrix, adaptive checks, power-save multicast, firewall, Sailjail |

Common rules for every automated test:
- Sanitizers: L1 to L3 also build with ASan + UBSan in one CI job. Any sanitizer report is a failure.
- Every test uses a `QTemporaryDir` for save directory and config; never touches `~/Downloads`.
- No fixed sleeps. Wait with `QTRY_VERIFY_WITH_TIMEOUT` / `QSignalSpy::wait`. Time-dependent logic (timeouts, 2 s multicast fallback, idle timeouts) must accept an injectable clock or configurable intervals; tests set them to 50 to 200 ms. If the implementation hard-codes them, file a bug against the code, do not slow the test.
- Ports: L3 tests bind port 0 (ephemeral) where the code allows; multicast tests use a test-only group/port (e.g. 239.255.67.1, random port) on loopback with `IP_MULTICAST_LOOP` on. Tests must be runnable in parallel (`ctest -j`).
- Big-file tests create sparse files (`QFile::resize`) or generated streams, never commit fixtures over 1 MB.
- CI column legend: **CI** = runs in CI without a device; **CI-net** = CI but needs multicast on loopback or a container network (may be skipped with a clear `QSKIP` message if the runner lacks it); **Dev** = needs a real Sailfish device; **Man** = manual.

## 2. Assumed interfaces (adapt names to the code)

- `Availability { State state /*Available, Degraded, Unavailable*/; QString reasonCode; QString reasonText; }`
- `TransportManager`: owns transports; per-protocol state `Disabled, Unavailable, Starting, Running, Degraded, Stopping`; `setEnabled(id, bool)`, `state(id)`, `availability(id)`, signal `protocolChanged(id)`. Re-probes on `networkChanged()` (test hook or injected connectivity source).
- `PeerRegistry`: `peers()` returns merged entries `{ mergedId, displayName, deviceType, tags (QStringList of transport ids), preferredTransport, members (per-transport Peer) }`; signals `peerAdded/peerRemoved/peerChanged`.
- `FakeTransport`: controllable `id`, `probe()` result, `start()` success/failure (sync or async), emits `peerFound/peerLost/incomingRequest` on command, records calls.
- `TransferSession`: states `Pending, AwaitingAccept, Transferring, Done, Failed, Cancelled, Rejected`; `accept()`, `reject()`, `cancel()`; progress signals; `errorCode/errorText`.
- `FileSink`: `open(saveDir, peerName, size)`, `write(chunk)`, `finish(sha256?)`, `abort()`; `FileSource`: `read(maxChunk)`.

## 3. Test cases

Columns: ID, component, setup, action, expected, priority, where (CI / CI-net / Dev / Man).
P0 = blocks M1/M2/M3 exit; P1 = must pass before v1.0; P2 = nice to have.

### 3.1 PeerRegistry: merge, unmerge, tagging (L1/L2)

| ID | Setup | Action | Expected | Pri | Where |
|---|---|---|---|---|---|
| PR-01 | Registry, FakeTransport A ("localsend") running | A emits peerFound(P1: fp=F1, addr 10.0.0.5, name "Desk") | Exactly 1 entry; tags == ["localsend"]; preferredTransport "localsend"; peerAdded emitted once | P0 | CI |
| PR-02 | Fake A ("localsend"), Fake B ("fake2") running | A: P(fp=F1, "Desk", 10.0.0.5); B: P(fp=F1, "Desk-Q", 10.0.0.5) | One merged entry; tags contain both ids (order: localsend first); preferredTransport "localsend"; second event emits peerChanged, not peerAdded | P0 | CI |
| PR-03 | As PR-02 | B reports P first, then A | Same result as PR-02; preferred becomes "localsend" once A appears (peerChanged) | P0 | CI |
| PR-04 | A, B | A: (no fp, 10.0.0.5, "Desk"); B: (no fp, 10.0.0.5, "Desk") | Merged by address plus name; two tags | P0 | CI |
| PR-05 | A, B | Same address, different names ("Desk" vs "Laptop"), no fp | Two separate entries | P0 | CI |
| PR-06 | A, B | Same name, different addresses, no fp | Two separate entries | P0 | CI |
| PR-07 | A, B | Different fingerprints, same address and name | Two entries (fingerprint conflict beats address+name; when unsure stay separate) | P0 | CI |
| PR-08 | A, B | One has fp, other lacks fp, same address+name | Document the chosen rule; expected per PLAN "fingerprint where available, otherwise address plus name": merged only if implementation treats missing fp as "unavailable"; test asserts whichever rule the code documents, and asserts it never merges when both have fps that differ | P1 | CI |
| PR-09 | Merged entry from PR-02 | B emits peerLost | Entry remains, tags == ["localsend"], peerChanged emitted, no peerRemoved | P0 | CI |
| PR-10 | Merged entry | A emits peerLost | Entry remains with tag "fake2"; preferredTransport switches to "fake2" | P0 | CI |
| PR-11 | Merged entry | Both lose | peerRemoved once; peers() empty | P0 | CI |
| PR-12 | 3 peers on A, 1 merged with B | TransportManager stops A | All A-only entries removed and merged entry loses its A tag in the same event-loop turn (synchronous or ≤ 1 s); no stale entries | P0 | CI |
| PR-13 | Peer on A | A re-announces same peer with new name / new address | Single entry updated (peerChanged), not duplicated; lastSeen refreshed | P0 | CI |
| PR-14 | Peer on A with address 10.0.0.5 | Address changes to 10.0.0.9 with same fp | Same entry, address updated; if merged with B by address+name only, entries unmerge into two (document) | P1 | CI |
| PR-15 | Peer on A | Same peer found twice in quick succession (multicast + scan) | One entry, one peerAdded | P0 | CI |
| PR-16 | Registry | peerLost for unknown id | No crash, no signal | P1 | CI |
| PR-17 | Registry | Self-announcement (own fingerprint) arrives | Ignored, never listed | P0 | CI |
| PR-18 | 500 peers on A | Add and remove all | peers() consistent, no O(n²) blow-up (< 200 ms total) | P2 | CI |
| PR-19 | Merged entry | Ask registry for transport to use for `send` with default and with explicit override | Default = preferred; override with the other tag returns that transport's Peer | P0 | CI |

### 3.2 TransportManager state machine (L1/L2)

Use FakeTransports with controllable `probe()` and `start()`. "Within 1 s" checks use `QTRY_*` with 1000 ms timeout.

| ID | Setup | Action | Expected | Pri | Where |
|---|---|---|---|---|---|
| TM-01 | Fake A, switch off | Construct manager | state Disabled; start() never called; probe() may be called (for status line) | P0 | CI |
| TM-02 | A disabled, probe Available | setEnabled(A,true) | Disabled → Starting → Running; start() called once; protocolChanged for each transition | P0 | CI |
| TM-03 | A disabled, probe Unavailable("no-wifi") | setEnabled(A,true) | → Unavailable with reason "no-wifi"; start() not called; switch reads on (enabled=true) | P0 | CI |
| TM-04 | A Unavailable while enabled | Probe flips to Available, network change signalled | → Starting → Running automatically, no user action | P0 | CI |
| TM-05 | A Running | Probe flips to Unavailable on network change | → Stopping → Unavailable; stop() called; A's peers removed from registry within 1 s; enabled stays true | P0 | CI |
| TM-06 | A Running with 3 peers | setEnabled(A,false) | → Stopping → Disabled; stop() called once; peers gone from registry within 1 s; ports() no longer reported as active | P0 | CI |
| TM-07 | A probe Degraded("reason") | setEnabled(A,true) | → Running state reported as Degraded with reason; start() called | P0 | CI |
| TM-08 | A, B enabled; A start() fails (sync error or emits failure) | Start both | A → Unavailable (or Failed→Unavailable) with reason; B reaches Running; B's peers listed | P0 | CI |
| TM-09 | A, B Running; transfer active on B | Disable A | B session continues to Done; B state unchanged; no signals for B except progress | P0 | CI |
| TM-10 | A start() throws C++ exception / crashes in slot | Start | Manager survives (if code catches) or test documents that transports must not throw; B unaffected | P1 | CI |
| TM-11 | A Running | Rapid toggle off/on/off/on 20× in one event-loop burst | Final state Running; start/stop calls balanced (starts − stops == 1); no duplicate peers; no crash | P0 | CI |
| TM-12 | A Starting (async start pending) | setEnabled(false) before start completes | Ends Disabled; late "started" from fake is ignored; sockets closed | P0 | CI |
| TM-13 | A Stopping (async) | setEnabled(true) during Stopping | Ends Running after stop completes | P1 | CI |
| TM-14 | Enabled state persisted | Restart manager with same config | Switch state restored; Unavailable protocols remain enabled | P1 | CI |
| TM-15 | Global Receive mode off | A enabled | Discovery/send available but listener not opened (verify via fake recording listen flag or LocalSend server not bound) | P1 | CI |
| TM-16 | A Running, transfer active on A | setEnabled(A,false) | Core-level: session goes Cancelled (UI confirmation is out of scope at this level) | P0 | CI |
| TM-17 | All transports disabled | Query | peers() empty; manager reports "no protocol running" reason for placeholder | P1 | CI |
| TM-18 | A Unavailable | Network change but probe still Unavailable with a different reason | Stays Unavailable, reason updated, protocolChanged emitted | P1 | CI |
| TM-19 | AirDrop stub registered, default config | Construct | AirDrop disabled by default; enabling it gives Unavailable with reason; never Running | P0 | CI |

### 3.3 TransferSession (L1, fake and LocalSend-backed)

| ID | Setup | Action | Expected | Pri | Where |
|---|---|---|---|---|---|
| TS-01 | Outgoing session | Run happy path | Pending → AwaitingAccept → Transferring → Done; each transition emitted once; total progress monotonic, ends at 100 % / exact byte count | P0 | CI |
| TS-02 | Incoming session | accept() | AwaitingAccept → Transferring → Done | P0 | CI |
| TS-03 | Incoming | reject() | → Rejected; no files created in save dir (not even .part) | P0 | CI |
| TS-04 | Outgoing, receiver rejects | — | → Rejected (not Failed); user-visible reason "declined" | P0 | CI |
| TS-05 | Transferring, 3 files | cancel() locally | → Cancelled; .part files removed; peer notified (LocalSend: `/cancel` sent) | P0 | CI |
| TS-06 | Transferring | Peer cancels | → Cancelled on our side within 1 s; partial files removed | P0 | CI |
| TS-07 | AwaitingAccept | Nobody answers for accept timeout (set to 200 ms in test) | → Failed/timeout reason (or Rejected if design says so; assert the documented one); sender side ends too | P0 | CI |
| TS-08 | Transferring | Peer stops sending (stall) beyond idle timeout | → Failed, reason timeout; .part removed | P0 | CI |
| TS-09 | Terminal state | Call accept/reject/cancel again | No-op, no signal, no crash | P0 | CI |
| TS-10 | Pending | cancel() | → Cancelled; nothing sent on the wire | P1 | CI |
| TS-11 | Transferring, one of 3 files fails (I/O error) | — | Session state per design (Failed overall, or Done with per-file error); assert per-file progress reports the failed file | P1 | CI |
| TS-12 | Session object | Owner deletes session mid-transfer | No dangling pointer use (ASan clean); sockets closed | P0 | CI |
| TS-13 | 20 files mixed sizes (0 B, 1 B, 64 KiB, 10 MiB) | Send loopback | All arrive byte-identical; 0-byte file created | P0 | CI |

### 3.4 FileSink / FileSource (L1)

| ID | Setup | Action | Expected | Pri | Where |
|---|---|---|---|---|---|
| FS-01 | Sink, temp dir | Stream 3 GiB generated data in 64 KiB chunks | Peak RSS growth < 32 MiB (read `/proc/self/status` VmHWM before/after) ; result size exact; sha256 matches | P0 | CI (nightly if slow) |
| FS-02 | Source on 3 GiB sparse file | Read all | Never returns chunk > configured max; RSS bounded as above | P0 | CI |
| FS-03 | Sink | Write half, inspect dir | Only `name.part` exists; final name absent | P0 | CI |
| FS-04 | Sink | finish() | `.part` renamed to final name atomically; no `.part` remains | P0 | CI |
| FS-05 | Sink | abort() | `.part` deleted | P0 | CI |
| FS-06 | `a.jpg` exists | Receive `a.jpg` | Saved as `a (1).jpg` (or documented suffix scheme); existing file untouched | P0 | CI |
| FS-07 | `a.jpg`, `a (1).jpg` exist | Receive `a.jpg` twice concurrently | `a (2).jpg`, `a (3).jpg`; no overwrite race (both sinks open concurrently) | P0 | CI |
| FS-08 | `a.jpg.part` from crashed earlier run exists | Receive `a.jpg` | Not confused; final `a.jpg` written; stale part either reused-not or ignored, never renamed as if complete | P1 | CI |
| FS-09 | Collision on name without extension `README` and on `archive.tar.gz` | Receive | `README (1)`; `archive (1).tar.gz` or `archive.tar (1).gz` per documented rule — assert consistently | P2 | CI |
| FS-10 | Sanitiser | Names: `../../etc/passwd`, `..\\..\\x`, `/abs/path`, `a/b/c.txt`, `C:\\x.txt` | Result contains no `/` or `\\`, not `..`, stays inside save dir (verify canonical path starts with save dir) | P0 | CI |
| FS-11 | Sanitiser | `.bashrc`, `...`, `.` , `..` , `` (empty) | No leading dot; empty/dot-only names become a fallback like `file` | P0 | CI |
| FS-12 | Sanitiser | Control chars `\0`, `\n`, `\r`, `\x7f`, and NUL mid-name | Removed/replaced; NUL never truncates silently into a different extension | P0 | CI |
| FS-13 | Sanitiser | Unicode: `Ảnh đẹp.jpg`, `日本語.txt`, emoji, NFD vs NFC forms, RTL override U+202E (`gpj.exe` trick) | Valid UTF-8 preserved; U+202E and other bidi controls stripped; result is valid UTF-8 | P0 | CI |
| FS-14 | Sanitiser | 1000-char name with extension `.jpeg`, and 300 × 3-byte UTF-8 chars | Byte length ≤ 255 (filesystem limit, including room for ` (n)` and `.part`); extension kept; never splits a UTF-8 sequence | P0 | CI |
| FS-15 | Sanitiser | Reserved-looking names `CON`, `nul.txt`, trailing spaces/dots | Accepted or adjusted per doc; no crash; trailing spaces/dots trimmed | P2 | CI |
| FS-16 | Disk full: tmpfs of 1 MiB (or `RLIMIT_FSIZE`/ fault-injected `QFileDevice` write failure if mounting not allowed in CI) | Receive 4 MiB | Session → Failed with reason "disk full"; `.part` removed; daemon keeps running; other concurrent session unaffected | P0 | CI (fault injection) / Dev (real) |
| FS-17 | Save dir not writable / missing | Receive | Missing dir created; unwritable → Failed with clear reason before Transferring (preferably reject at prepare-upload with 500/403) | P1 | CI |
| FS-18 | Sender declares size N, sends N+1 or N−1 | Receive | Failed, `.part` removed (no truncated "complete" file) | P0 | CI |
| FS-19 | Symlink attack: save dir contains symlink `a.jpg.part → /tmp/victim` | Receive `a.jpg` | Victim not written (open with O_EXCL/ O_NOFOLLOW semantics or unique temp name) | P1 | CI |

### 3.5 LocalSend messages (L1)

Fixtures: hand-written JSON from the spec text (do not copy files from the spec repo, PLAN section 12).

| ID | Action | Expected | Pri | Where |
|---|---|---|---|---|
| LS-J01 | Round-trip announce/register DTO (alias, version "2.0", deviceModel, deviceType, fingerprint, port, protocol "https"/"http", download, announce) | encode→decode equals original; unknown fields ignored | P0 | CI |
| LS-J02 | Decode with missing optional fields (deviceModel null, deviceType missing, download missing) | Defaults applied, no failure | P0 | CI |
| LS-J03 | Decode with missing required fields (alias, fingerprint) / wrong types (port as string) | Rejected cleanly (error value), no crash | P0 | CI |
| LS-J04 | Peer with version "1.0" | Handled per compatibility decision (ignored or v1 path); never crashes | P1 | CI |
| LS-J05 | prepare-upload request round-trip with 3 files (id, fileName, size, fileType, sha256, preview, metadata modified/accessed) | Lossless; size as 64-bit (test 5 GiB value 5368709120) | P0 | CI |
| LS-J06 | prepare-upload response {sessionId, files:{fileId:token}} | Decoded; tokens mapped to the right files | P0 | CI |
| LS-J07 | Unicode alias and fileName, and JSON escapes (`\u0000`, `\"`) | Preserved, then FileSink sanitises (FS-12) | P0 | CI |
| LS-J08 | Deeply nested / 10 MB JSON body | Rejected by size limit before parsing | P0 | CI |
| LS-J09 | 10 000 files in prepare-upload | Rejected or accepted under a documented cap; no quadratic slowdown | P1 | CI |
| LS-J10 | Duplicate file ids in prepare-upload | Request rejected with 400 | P1 | CI |

### 3.6 LocalSend HTTP edge cases and error codes (L3 loopback, two in-process peers)

Setup for all: peers S (sender) and R (receiver) in-process, HTTPS on ephemeral ports, R auto-accept configurable, R uses temp save dir. Where a test needs a misbehaving peer, use a raw `QSslSocket` test client that speaks hand-crafted HTTP.

| ID | Action | Expected | Pri | Where |
|---|---|---|---|---|
| LS-H01 | Full send of 1 file S→R | 200 on prepare-upload, 200 on upload; file identical | P0 | CI |
| LS-H02 | R has nothing to accept? Sender sends prepare-upload; R finds all files already identical / text-only message | 204 → S treats as Done without upload | P1 | CI |
| LS-H03 | Malformed JSON / missing fields to `/prepare-upload`; upload missing `sessionId`/`fileId`/`token` query | 400; S maps to Failed with reason | P0 | CI |
| LS-H04 | R has PIN "1234"; S sends no pin, then wrong pin, then right pin | 401, 401, 200; S surfaces "PIN required/wrong" and prompts (core returns needs-pin state) | P0 | CI |
| LS-H05 | R rejects the request | 403 → S session Rejected | P0 | CI |
| LS-H06 | R busy with another session; second sender prepare-upload | 409 → second S Failed "receiver busy"; first transfer unaffected | P0 | CI |
| LS-H07 | `/upload` with wrong token or unknown fileId or wrong sessionId | 403 (wrong token) / 400 per spec; no file written | P0 | CI |
| LS-H08 | R's pin brute force: 10 wrong pins quickly | 429 after the documented threshold; S surfaces "too many attempts" | P1 | CI |
| LS-H09 | R hits internal error (save dir unwritable, fault injected) | 500; S Failed with reason; R keeps serving | P0 | CI |
| LS-H10 | Unknown status codes from peer (418, 502) | S Failed with generic reason, no crash | P1 | CI |
| LS-H11 | sha256 provided and correct | Done | P0 | CI |
| LS-H12 | sha256 provided, body corrupted by test proxy | R: file Failed, `.part` deleted, no final file; S informed via HTTP error per spec (R returns 500 or 400 — assert documented code) | P0 | CI |
| LS-H13 | sha256 absent | Accepted without check | P0 | CI |
| LS-H14 | sha256 malformed (not hex, wrong length) | prepare-upload 400 or check skipped — assert documented choice; never crash | P1 | CI |
| LS-H15 | `/cancel?sessionId=` from S mid-upload | R session Cancelled, partials removed | P0 | CI |
| LS-H16 | Upload without Content-Length / chunked encoding | Rejected (411 or 400); no unbounded buffering | P0 | CI |
| LS-H17 | Oversized header (> limit, e.g. 64 KiB) / overlong request line | Connection closed or 431/414; memory bounded | P0 | CI |
| LS-H18 | Slowloris: open connection, send 1 byte/s | Closed after idle timeout (set to 300 ms in test) | P0 | CI |
| LS-H19 | 20 files uploaded in parallel (spec allows parallel uploads) | All complete; no cross-talk between file streams | P0 | CI |
| LS-H20 | Upload body longer than declared size | Rejected, `.part` removed (FS-18) | P0 | CI |
| LS-H21 | `/register` POST from S | R replies with own info; S adds R to registry with fingerprint | P0 | CI |
| LS-H22 | `/info` (legacy GET) if implemented | Returns info; else 404 without crash | P2 | CI |
| LS-H23 | Plain HTTP peer announcing protocol "http" | S talks HTTP to it; a peer announcing "https" is never contacted over HTTP (no downgrade) | P0 | CI |
| LS-H24 | Path traversal in URL: `/api/localsend/v2/../../etc/passwd`, encoded `%2e%2e` | 404/400; no file served or written | P0 | CI |
| LS-H25 | Receive mode off | Connect to port | Connection refused (no listener) | P0 | CI |

### 3.7 TLS (L3)

| ID | Action | Expected | Pri | Where |
|---|---|---|---|---|
| TLS-01 | First start, empty data dir | Self-signed cert + key generated; key file mode 0600; reused on second start (same fingerprint) | P0 | CI |
| TLS-02 | S connects to R with self-signed cert | Handshake succeeds (verification mode accepts self-signed); S records R's cert SHA-256 | P0 | CI |
| TLS-03 | Announced fingerprint == SHA-256 of presented cert | Accepted; mismatch case: connection proceeds per spec but a warning is logged (or rejected — assert documented choice) | P1 | CI |
| TLS-04 | Corrupt key file on disk | Regenerated (new fingerprint) with log; daemon still starts | P1 | CI |
| TLS-05 | Peer offers only TLS 1.0 | Refused (min TLS 1.2) | P1 | CI |
| TLS-06 | TLS handshake garbage on port | Connection dropped; server keeps serving others | P0 | CI |

### 3.8 Discovery: multicast and subnet scan (L3, CI-net)

Multicast tests run on loopback with a test group and port and `IP_MULTICAST_LOOP`. Each peer filters its own fingerprint.

| ID | Action | Expected | Pri | Where |
|---|---|---|---|---|
| MC-01 | S starts and announces (announce=true) | R receives, adds S to its registry; R replies (HTTP `/register` to S, or multicast with announce=false if HTTP fails) | P0 | CI-net |
| MC-02 | R receives announce=false datagram | R adds peer but does not reply (no reply storm) | P0 | CI-net |
| MC-03 | Peer receives its own announce | Ignored | P0 | CI-net |
| MC-04 | Garbage / truncated / 64 KiB datagram | Ignored, no crash (also fuzz target F-03) | P0 | CI-net |
| MC-05 | 50 announces per second from one peer | One registry entry; replies rate-limited | P1 | CI-net |
| MC-06 | Connectivity change signalled | Group re-joined and an announce re-sent (assert announce count increments) | P0 | CI-net |
| SC-01 | Multicast disabled (test flag drops all datagrams); R listening on 127.0.0.x within a /29 test range | After fallback delay (2 s in prod, 100 ms in test) S scans the range with POST `/register` and finds R | P0 | CI-net |
| SC-02 | Multicast finds a peer within delay | Scan still runs (PLAN: "always run" when multicast finds nothing; assert it does not run when a peer was found — or runs anyway if code documents "always"); no duplicates either way | P1 | CI-net |
| SC-03 | Scan of /24 with no hosts | Completes within bounded time (connect timeout ≤ 500 ms, bounded concurrency ≤ 64); no fd leak (count `/proc/self/fd` before/after) | P0 | CI-net |
| SC-04 | Interface with /16 netmask | Scan limited to /24 around own address (or documented cap); no 65k-host scan | P1 | CI |
| SC-05 | Scan target is self | Skipped | P1 | CI-net |
| SC-06 | Transport stopped during scan | All pending connects aborted within 1 s; no peers added afterwards | P0 | CI-net |

### 3.9 AirDrop stub (L1)

| ID | Action | Expected | Pri | Where |
|---|---|---|---|---|
| AD-01 | probe() on a machine without `awdl0` | Unavailable, reasonCode non-empty (e.g. `no-awdl` or `addon-missing`), reasonText human-readable, matches PLAN wording | P0 | CI |
| AD-02 | Enable via manager | Stays Unavailable; start() never opens sockets; ports() empty | P0 | CI |
| AD-03 | send() called anyway | Returns null or a session immediately Failed; no crash | P0 | CI |
| AD-04 | Interface lookup injected with fake `awdl0` but add-on missing | Unavailable with "AirDrop add-on not installed" reason (section 11) | P2 | CI |
| AD-05 | Default config | AirDrop disabled, labelled experimental in Protocols D-Bus property | P1 | CI |

### 3.10 D-Bus API (L3, CI with private session bus via `dbus-run-session`)

| ID | Action | Expected | Pri | Where |
|---|---|---|---|---|
| DB-01 | Read `Protocols` | One entry per transport with enabled, state, reason | P0 | CI |
| DB-02 | `SetProtocolEnabled("localsend", false)` | Change signal within 1 s; Peers model drops LocalSend peers | P0 | CI |
| DB-03 | `Send(peerId, files)` with unknown peer / nonexistent file | D-Bus error, no crash | P0 | CI |
| DB-04 | `Accept`/`Reject`/`Cancel` unknown transferId | D-Bus error | P1 | CI |
| DB-05 | Peers added/removed/changed signals mirror PeerRegistry | Same counts as registry spy | P0 | CI |

### 3.11 Fuzz targets (L4)

| ID | Target | Seed corpus | Pass | Pri | Where |
|---|---|---|---|---|---|
| F-01 | HTTP request parser (request line, headers, body framing) | Valid requests for each endpoint + LS-H16/17 cases | No crash/leak/UB; 24 h nightly before M3 | P0 | CI |
| F-02 | LocalSend JSON decoders (register, prepare-upload) | LS-J fixtures | Same | P0 | CI |
| F-03 | Multicast datagram decoder | Valid announce | Same | P0 | CI |
| F-04 | Filename sanitiser; property: output never contains `/`, `\`, NUL, leading `.`, ≤ 255 bytes, valid UTF-8 | FS-10..14 names | Property assertions hold | P0 | CI |
| F-05 | HTTP response parser (client side) | Spec responses | Same | P1 | CI |

### 3.12 Desktop LocalSend interop (L5)

| ID | Action | Expected | Pri | Where |
|---|---|---|---|---|
| IO-01 | Container with desktop LocalSend CLI peer on same network; our daemon in another container | Each discovers the other (multicast) within 5 s | P0 | CI-net |
| IO-02 | Send 1 small file, 20 mixed files, both directions | Byte-identical | P0 | CI-net |
| IO-03 | Send 2.1 GiB file both directions | Byte-identical; our RSS bounded (FS-01 limit) | P0 | CI-net (nightly) |
| IO-04 | Cancel from each side mid-transfer | Both sides end Cancelled, no partials | P0 | CI-net |
| IO-05 | PIN set on desktop; we send | PIN prompt path works | P1 | Man |
| IO-06 | Desktop GUI LocalSend on Linux, Windows, macOS | Matrix row of PLAN section 8 | P0 | Man |
| IO-07 | Pixel, Samsung, iPhone LocalSend apps | Matrix rows of PLAN section 8 (discovery both ways, small, 20 mixed, > 2 GB, cancel each side, reject, Wi-Fi drop mid-transfer) | P0 | Dev |

### 3.13 Adaptive checks (PLAN section 8), every release

Expected for every row: correct Settings status line and reason, unified list updated within 2 s, no error dialog or notification, no daemon restart.

| ID | Setup | Action | Expected (in addition) | Pri | Where |
|---|---|---|---|---|---|
| AC-01 | LocalSend on, peers visible | Toggle LocalSend off | Port 53317 closed within 1 s (`ss -ltnu` on device; `QTcpSocket` connect refused in CI); peers gone | P0 | CI (fake/loopback) + Dev |
| AC-02 | As AC-01 | Toggle on | Port reopens, peers return within 2 s | P0 | CI + Dev |
| AC-03 | Transfer running on Fake B (CI) / Quick Share later (Dev) | Toggle LocalSend off and on | Transfer on other protocol unaffected (TM-09) | P0 | CI |
| AC-04 | LocalSend on, transfer running on LocalSend | Toggle LocalSend off | Confirmation in UI (Dev), then transfer Cancelled on both ends | P1 | Dev |
| AC-05 | Wi-Fi on | Wi-Fi off | LocalSend row "Unavailable: no Wi-Fi connection", switch stays on (greyed); peers cleared | P0 | Dev (CI via fake connectivity source: TM-05) |
| AC-06 | After AC-05 | Wi-Fi on | Auto-starts, re-joins multicast, peers return without user action | P0 | Dev (CI: TM-04, MC-06) |
| AC-07 | — | Bluetooth off and on | No change to LocalSend; no error; (Quick Share row later) | P1 | Dev |
| AC-08 | Peer reachable over two protocols (CI: two fakes; Dev from M4) | Observe list | One row, two tags (PR-02) | P0 | CI |
| AC-09 | — | All protocols off | Placeholder explains why and links to Settings; D-Bus Peers empty | P1 | Dev |
| AC-10 | Screen off 10 min (Qualcomm devices) | Desktop peer looks for phone; phone sends after screen on | Phone discovered via scan fallback or re-announce on screen-on; send works | P0 | Dev |
| AC-11 | Wi-Fi drop mid-transfer (both directions) | Disable Wi-Fi at 50 % | Session Failed within idle timeout, partial removed, no hang; next transfer after reconnect works | P0 | Dev |
| AC-12 | Receive with app closed and screen off | Desktop sends | System notification with Accept/Decline; accept works without UI | P0 | Dev |
| AC-13 | Cellular data on, Wi-Fi off | Scan ports from cellular side / check firewall rules | Port 53317 not reachable on cellular interface | P0 | Dev |
| AC-14 | Daemon in Sailjail | Repeat AC-01, AC-06, IO-07 | Same results as unsandboxed | P0 | Dev |
| AC-15 | Oldest supported Sailfish release | Repeat IO-07 subset (small file, 2 GB file) | Pass (TLS on old Qt) | P0 | Dev |

## 4. Risky areas to probe first (for the debugger)

1. **Re-entrancy in TransportManager and PeerRegistry**: transports emitting `peerFound`/`peerLost` synchronously from inside `start()`/`stop()`, or a slot calling `setEnabled` while a state transition is running. Run TM-11, TM-12 under ASan first.
2. **Peer removal on stop**: stop() must drop peers even when the transport forgets to emit `peerLost` for each; the registry should purge by transport id. Merged entries must lose only one tag (PR-12).
3. **Session lifetime**: `TransferSession *` handed out via signals and owned by whom? Deleted-while-transferring (TS-12), cancel racing with completion, and the `/cancel` arriving after Done.
4. **FileSink correctness**: `.part` rename atomicity, collision suffix race between two concurrent receivers (FS-07), size mismatch leaving a "complete" file (FS-18), sanitiser byte-vs-character length cap splitting UTF-8 (FS-14).
5. **HTTP parser limits**: missing Content-Length, chunked bodies, header-size limit, idle timeout, body larger than declared. These are on an open port (LS-H16..H18, F-01).
6. **Memory on large files**: `QSslSocket` read buffer unbounded by default (`setReadBufferSize` must be set), and `QNetworkReply`/`QByteArray` accumulation on the client side. Watch RSS in FS-01, IO-03.
7. **Multicast**: per-interface join, re-join after connectivity change, own-announce filtering, reply storms between two instances (MC-02, MC-05), and Qualcomm suspend dropping multicast (AC-10).
8. **Subnet scan**: fd exhaustion, unbounded concurrency, scanning huge netmasks, not aborting on stop (SC-03, SC-04, SC-06).
9. **TLS on old Qt**: cert generation via OpenSSL, peer verification mode accepting self-signed without disabling all checks, minimum protocol version (TLS-01..05, AC-15).
10. **Unavailable vs failed**: a transport that cannot start must end Unavailable with a reason, never surface an error dialog, and must auto-recover (TM-04, TM-08, AC-05/06).

## 5. Exit criteria per milestone

- M1: all P0 in 3.1, 3.2, 3.3, 3.5, 3.6 (send side), 3.7, 3.8, plus IO-01..IO-04 green in CI; IO-06/IO-07 send rows pass manually.
- M2: plus receive side of 3.6, 3.4, 3.10, AC-01, AC-02, AC-05, AC-06, AC-10..AC-14 on device.
- M3: all P0 and P1 green; 3.9 green; F-01..F-05 24 h with no findings; full LocalSend rows of the PLAN section 8 matrix pass.
