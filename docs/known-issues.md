# Known issues

## 1. LocalSend ReceiveServer misbehaves for a QNetworkAccessManager client on prepare-upload

Status: RESOLVED (2026-11-10). Root cause: not the prepare-upload path but file descriptor
exhaustion. The LocalSend subnet scan sent one QNetworkAccessManager register request (https, then
the http fallback) to every address of each local /24. QNAM keeps a connection object with its
socket in its per-host cache for 120 s, so the daemon held over 1000 sockets within ~40 s of
LocalSend starting and hit its fd limit (1024); accept() then failed with EMFILE, and QTcpServer
pauses accepting after such an error. The prepare-upload only kept the daemon running long enough.
Measured on the phone: fds 168 -> 1023 in 40 s with no client at all; after the fix 17-41.
Fix: `Discovery::pumpScan` pre-checks each address with a plain QTcpSocket connect (released at
once) and sends the register only to hosts that accept on 53317; `HttpServer` resumes accepting
1 s after an accept error. The original analysis is kept below.


Reported by builder A: a QNetworkAccessManager POST to the TLS ReceiveServer segfaults while curl and
python do not. I could not reproduce a segfault in the daemon, but I did reproduce a failure that is
specific to the QNAM client and a prepare-upload request, and the daemon is left in a bad state.

Setup (aarch64 build, run inside the SDK engine, private TCP session bus, no UI client):
- `media-shared` with `MEDIASHARE_DATA_DIR` set to a scratch dir, `mediashare-ctl set receiveMode always`
  (LocalSend then reports state `running`, tcp 53317 listening).
- Client: `tests/manual/nam-repro/main.cpp` (QNetworkAccessManager::post, ignores SSL errors). Usage:
  `namtest <url> <body>`.

Observations, each on a fresh daemon:
- POST /api/localsend/v2/register with a valid body: 200, correct JSON (QNAM and curl).
- POST /api/localsend/v2/register with `not json` or an empty body: 400 `{"message":"invalid body"}`
  (the respondError-after-failed-parse path works, no crash).
- POST /nope with body `x`: 404 JSON (body not read: connection closed after the response, QNAM copes).
- POST /api/localsend/v2/prepare-upload with a valid body (`info` + one file, fingerprint `abc`) from
  QNAM: the request does not get an answer. Nobody accepts (no UI), so it waits for the accept
  timeout. After roughly 2.5 minutes in total QNAM reports `ConnectionRefusedError` (error 1) with
  status 0, the transfer `t1` is listed as `cancelled` by `mediashare-ctl transfers`, and every
  later TLS connection to port 53317 fails: QNAM gets RemoteHostClosedError (2), `curl -m 5` gets
  http 000, while the daemon process is alive and `mediashare-ctl protocols` still says `running`.
  (With `timeout 10` around namtest the server stays healthy afterwards.)

Where to look:
- ReceiveServer prepare-upload path (`receiveserver.cpp` around lines 250-360): `Recv::pending`
  connection after the accept timeout fires (`acceptTimer` -> Rejected/Cancelled -> `respondError(r->pending, 403)`
  then `endSession`), together with the `HttpConnection::closed` lambda that dereferences `r`.
- `HttpConnection` state while Handling with the request body already buffered (`pumpBody`/`bufferBody`
  with a prefix in `m_buf`) and `Writing` after `respond`.
- The 2.5 minute duration is longer than `acceptTimeoutMs` would suggest; check what holds the
  connection and why the listener stops completing TLS handshakes afterwards (QSslSocket of the
  leaked connection, `HttpServer::m_open` against `maxConnections`).

## 2. LocalSend interoperability with the official apps (resolved 2026-11-10)

Found against the official Android app (protocol 2.2) on a Nothing Phone; these are constraints
for any future change to the LocalSend client or server:

- **Client certificate required.** The official server asks for a TLS client certificate and
  aborts the handshake ("certificate required") without one. `Client` presents our identity
  certificate (the receive server's cert.pem/key.pem) in every mode, including send-only and
  `mediashare-cli` (`LocalSendTransport::setIdentitySource`).
- **Client requests are capped at TLS 1.2.** Qt 5.6 holds a process-wide mutex
  (`_q_sslErrorList`) across `SSL_connect`/`SSL_accept`. With OpenSSL 1.1.1, every TLS 1.3
  ClientHello calls Qt's PSK client callback, which in QNAM's HTTP thread emits a blocking queued
  signal to the main thread. A TLS handshake started in the main thread at that moment (the
  receive server accepting a peer) waits for the mutex: the daemon hangs for good (seen on the
  device: main thread in a futex in QtNetwork .bss, HTTP thread in `QSemaphore::acquire`). TLS 1.2
  avoids the callback. `tests/manual/ls-diag deadlock <dir> [tls12]` reproduces it (3/3 without the
  cap, 0/3 with it). Do not remove the cap while Qt 5.6 + OpenSSL 1.1.1 are in use.
- **Chunked uploads.** The official app uploads files with `Transfer-Encoding: chunked` and no
  Content-Length. `HttpConnection` decodes chunked bodies; the announced file size is the limit
  (413) and is checked exactly at the end (400), as is sha256 (422). Any failed upload ends the
  session at once with a reason.
- **Fingerprints** are upper-case hex in the official apps; we send upper case and compare
  case-insensitively.
- **Discovery.** The official app's multicast did not reach us in tests; peers are found by the
  subnet scan (TCP pre-check, 4 s per address because of Wi-Fi power save) and by the peer
  registering with us. The scan runs after start, network changes and refresh, even when
  multicast already found someone.

## 3. Build engine and tooling notes

- The SDK target has no openssl-devel by default. The spec uses `BuildRequires: openssl1.1-devel`
  (the same libcrypto.so.1.1 that Qt 5.6 links). Linking Quick Share against OpenSSL 3 puts two
  libcrypto versions in the process (the linker warns "may conflict"); do not use openssl-devel.
  If a build snapshot already has openssl-devel installed, remove it first:
  `sfdk tools target package-remove SailfishOS-5.1.0.11-aarch64.default openssl-devel`.
- `dbus-run-session` does not work inside the engine target (uid without passwd entry, fd limit).
  A private bus that works: dbus-daemon with a config that listens on `tcp:host=127.0.0.1,port=55777`,
  `<auth>ANONYMOUS</auth><allow_anonymous/>`, and small `max_completed_connections` /
  `max_incomplete_connections` / `max_connections_per_user` limits, started through
  `sfdk tools exec SailfishOS-5.1.0.11-aarch64.default sh ...`.
