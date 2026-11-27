# AirDrop receive: why an iPad sends a small file twice

Written 2026-11-12. The analysis, the code and the tests were done on the PC. The
device facts quoted here were reported by the owner; nothing in this document was
run on the phone or against the iPad by its author. The experiments in section 5
are for the owner to run. Until they are, the cause is **not established**: section
2 ranks hypotheses, it does not name a cause.

## 1. Symptom and facts

Phone = receiver (owly receiver inside `mediashare-airdropd`, TXT flags `0x089`).
Sender = an iPad, Photos, Share, AirDrop, phone listed as Everyone.

| Fact | Source |
|---|---|
| A 232,986-byte PNG arrives complete, the iPad keeps blinking "Waiting", then sends the same file again by itself a few seconds later. The phone saves two copies. | device, twice |
| Second `/Ask` is byte-for-byte the same description as the first (same `SenderID`, same single file, `ConvertMediaFormats` false). | receiver trace |
| The iPad's `/Ask` is the legacy form: no `TransferID`, no `TransferType`, no `FileSize`, per-file `ConvertMediaFormats` as an integer. It carries a 134 KB `FileIcon` and `SenderRecordData`. | receiver trace |
| First transfer: accept at 14.251, `/Upload` at 14.281, `100 Continue`, final `200` at 14.339 (58 ms after the upload began, 88 ms after the accept), the iPad closes its side at 14.343. New connection with the second `/Ask` at 18.253. | receiver trace |
| In an earlier run the second `/Ask` came 19 s after the first. | receiver trace |
| The same iPad sending a 27.8 MiB video (6.8 s of upload, one `/Ask`) shows "Sent" and does not send again. | device |
| A MacBook sending to the same receiver shows "Sent" and does not send again. Its `/Ask` has the current form. | device |
| For iPad uploads the app shows byte counts but no total. | device (suggests a chunked body with no `Content-Length`; not yet confirmed, see the new `/Upload head` log line) |

What the video run rules out: everything that is the same in both iPad runs cannot
be a sufficient cause on its own. That covers the `/Discover` answer, the fields
and headers of the `/Ask` response, and the bytes of the `/Upload` response, as far
as the two runs really used the same request forms (the video's request heads were
not logged, so this is an inference). What differs is the size and therefore the
time: the PNG was answered about 60 ms after its upload began.

## 2. Hypotheses, ranked

"Test cost" is one iPad send with one quirk from section 4, unless stated.

| Rank | Hypothesis | For | Against | Test |
|---|---|---|---|---|
| 1 | **Completion arrives too soon.** A legacy iOS sender mishandles a final `200` that comes almost at once after the accept (its "Waiting" to "Sending" step has not finished), does not count the transfer as done, and retries. (task item g, timing) | Only the small transfer fails; the large one from the same iPad and the Mac's succeed; exactly one automatic retry, a few seconds later. | Not seen described anywhere else (section 3). A Mac sending a small file to the phone was not reported as failing, but a Mac is a different sender. | `min_transfer_ms=1500` |
| 2 | **The receiver never closes its side after a chunked upload.** See section 2.1: a real defect, confirmed by a test. The iPad gets `Connection: close`, closes its own side after 4 ms, and our side stays open for 60 s. (task item h, closing) | Certain to happen for every chunked upload. The trace shows no close from us. | If the video was chunked too (likely, no total shown), it met the same defect and still showed "Sent", so this alone does not explain the PNG. It may add to 1. | `close_after_drain` |
| 3 | **Answer before the request has ended** (UP-11): we answer at the archive trailer, before the gzip trailer and the last zero-length chunk have been read. (task item b) | Stock OpenDrop, the receiver built against legacy-form senders, reads the whole body before it answers. | A third-party report says iOS 26 holds its last chunk back until it is answered, which is why owly answers early. The video was answered early as well. | `upload_wait_body_end` |
| 4 | **The receiver drops out of the iPad's list during the transfer** (AWDL peer loss or an mDNS goodbye and re-announce), and the share sheet starts the pending transfer again when it returns. (added) | The iPad was hard to keep as an AWDL peer on this phone before the router change (`airdrop-ipad-diagnosis.md`). "Blinking" could be the entry going and coming. | The video ran 6.8 s without it. Nothing in the trace shows a goodbye. | Free: look for `mDNS: withdrawn`, `remove peer` and new `/Discover` lines between the two `/Ask`. |
| 5 | `/Upload` response framing: keep-alive wanted, or a body. (a) | Cheap to try. | The spec (from a capture inside `sharingd`) and OpenDrop both answer `200`, `Content-Length: 0`, `Connection: close`. Same bytes in the video run. | `keepalive_upload_response`, `upload_response_plist` |
| 6 | `/Ask` response lacks fields. (c) | A third-party note saw `IDSSessionID` and `SupportsContactExchange` in an iPhone's answer. | OpenDrop answers with the same two keys and legacy senders upload to it. The iPad did upload, twice. Same response in the video run. There is nothing to echo as a `TransferID`: a legacy `/Ask` has none. | `ask_response_extra_fields`, `ask_response_connection_keepalive` |
| 7 | The sender expects a further exchange after the upload: `/Error`, `/SharedIdentity`, a second request on the connection, or a push. (d, e) | Open question 8 of the owly spec: nobody knows what `/Error` and `/SharedIdentity` do. | The iPad closes the connection itself 4 ms after the `200`. The video needs none. | `keepalive_upload_response` and look for `<- "POST ..."` after the upload's `200`. |
| 8 | TLS close or half-close. (h) | Related to 2. | We already send close_notify whenever we do close (`tls.shutdown()`), and in the trace the iPad closed first. | `wait_for_peer_fin`, and 2. |
| 9 | Media conversion: the iPad sends a converted variant. (f) | none | The second `/Ask` is identical, `ConvertMediaFormats` is false, the file is a PNG. | Ruled out by the trace. |
| 10 | Everyone-mode `StatusCode` or missing `ReceiverRecordData`. (i) | none | The iPad listed the phone and the video completed with the same `/Discover` answer. A sender decides on `ReceiverComputerName` alone (DISC-1). | Ruled out by the video run. |
| 11 | The 134 KB `FileIcon`, `Expect: 100-continue` or pipelining. (g) | none | The `/Ask` was parsed and answered, `100 Continue` was sent, the upload followed. Flags `0x089` do not advertise pipelining. | Ruled out by the trace. |

### 2.1 A defect found while reading the code (hypothesis 2)

`proto/receiver.rs`, state `Draining`: when the upload is complete at the archive
trailer but the HTTP body has not ended, the machine sends the `200` with
`Connection: close` and reads the rest of the body. When that rest has arrived it
calls `close()`, but `step()` has already set the state to `Closed`, and `close()`
emits `Event::Close` only when the state is not `Closed`. So no `Event::Close`
reaches the driver, it never calls `tls.shutdown()`, and the socket stays open
until the 60 s idle timeout, when it is dropped without close_notify.

A chunked body always takes this path, because its last chunk is read only after
the archive has ended. A `Content-Length` body whose last bytes arrive with the
trailer does not, and is closed properly. The error paths inside `step()` (a `400`
for a bad request, for example) have the same flaw.

This is in upstream owly as it stands at 0016 and was left as the default so the
A/B runs compare against the behaviour the owner has seen. Two tests pin it:
`without_quirks_a_legacy_upload_is_answered_as_ever` (state machine) and
`a_resend_is_saved_twice_by_default` (driver, real TLS on `::1`: a chunked legacy
upload is answered `200` and the receiver has not closed one second later).
Whatever the experiments show, it should be fixed for good afterwards.

## 3. Sources

| Source | What it says | Trust |
|---|---|---|
| owly `docs/SPEC.md` 6.4, 6.5, UP-5, UP-11, ASK-7 (`~/Work/airdrop-work/owly`) | `/Ask` response is `ReceiverComputerName` and `ReceiverModelName`. `/Upload` success is `200`, `Content-Length: 0`, `Connection: close`. Complete at the trailer. Receivers must accept the legacy form. | Good for what was captured: its sources list a Finder to iPhone transfer captured inside `sharingd`. It was not made from an iPad sending the legacy form, and the spec itself says senders "MUST send the current form". |
| owly `docs/open-questions.md` 8, 14 | `/Error`, `/SharedIdentity`, `IDSSessionID`, `SenderPushToken` are undefined. | Honest list of unknowns. |
| OpenDrop `opendrop/server.py`, https://github.com/seemoo-lab/opendrop | `/Ask` answer has the same two keys. `/Upload` requires a chunked body, extracts it, then answers `200`, `Content-Length: 0`, `Connection: close`. `/Discover` answer has no `StatusCode`. | Research implementation by the group that reverse-engineered AirDrop, built when senders used the legacy form. Read through a fetched copy of the file, not run. It is the best reference for "what a legacy sender accepts". |
| Stute et al., *A Billion Open Interfaces for Eve and Mallory*, USENIX Security 2019; Heinrich et al., *PrivateDrop*, USENIX Security 2021 | The Discover, Ask, Upload sequence over HTTPS on AWDL. | Authoritative for the protocol's outline. Neither describes retry or completion behaviour. Not re-read for this note beyond what the spec cites. |
| https://github.com/jedbillyb/airdrop-mt7921 (`patches/README.md`, `docs/FINDINGS.md`) | iOS 26 sends every upload chunk but holds the last zero-length chunk until it is answered. An iPhone's own answer carried `IDSSessionID` and `SupportsContactExchange`. A real iOS 26 sender puts a `TransferID` in `/Ask`. | Anecdotal: one person's lab notes, iOS 26 with DVZip, not a legacy sender. Read through summaries of the pages, and the summary did not say for certain which response held the extra keys. |
| Issue trackers of seemoo-lab/opendrop and t4t5/owly, and web search | No report found of an iPhone or iPad sending twice or staying on "Waiting" after a complete upload to a non-Apple receiver. | Absence of evidence only. The search was short. |

No source describes the automatic retry. That iOS retries once is known only from
this phone's trace.

## 4. The switches

Patch `addons/airdrop/owly-mediatek/0017-owly-airdrop-ios-receive-quirks.patch`
adds `proto::receiver::RxQuirks` (`Config::rx_quirks`). The add-on reads the
environment variable `AIRDROPD_RX_QUIRKS` once, when receiving first starts: a
comma-separated list of the names below. Unset or empty: nothing changes, the bytes
sent and the closing behaviour are those of the build before this patch. An unknown
name or a bad value is ignored with a warning in the journal.

**Scope.** Every quirk except `dedupe_resend` applies only to a connection whose
accepted `/Ask` had the legacy form (no `TransferID`). The Mac and other
current-form senders are answered as before even with quirks set. `all_forms`
widens them to every sender.

| Name | What it changes | Tests hypothesis |
|---|---|---|
| `min_transfer_ms=N` | Holds the final `/Upload` `200` until N ms after the `/Ask` was accepted. A transfer that took longer is not held. The file is saved and reported to the app at once; only the answer waits. | 1 |
| `delay_upload_response_ms=N` | Holds the `200` for a fixed N ms after the file is saved, whatever the transfer took. Saving is immediate here too. | 1 |
| `close_after_drain` | After the rest of an answered upload's body has been read, really close (close_notify, then FIN). Nothing else changes. | 2 |
| `upload_wait_body_end` or `upload_wait_body_end=N` | Holds the `200` until the request body has ended, last chunk included, or N ms (default 1500), whichever comes first. | 3 |
| `keepalive_upload_response` | The `200` has no `Connection: close`. The receiver then waits up to 10 s for the sender to close and ignores anything it sends meanwhile. | 5, 7 |
| `upload_response_plist` | The `200` carries an empty binary plist dictionary and `Content-Type: application/octet-stream`. | 5 |
| `ask_response_extra_fields` | Adds `ReceiverMediaCapabilities` (the same JSON as in `/Discover`) and `SupportsContactExchange: false` to the `/Ask` response. Both are guesses. | 6 |
| `ask_response_connection_keepalive` | Adds `Connection: keep-alive` to the `/Ask` response. | 6 |
| `wait_for_peer_fin` or `wait_for_peer_fin=N` | After our close, keeps reading for up to N ms (default 2000) until the sender has closed too, then drops the socket. | 8 |
| `dedupe_resend` (also `dedupe_resend=true`) | A workaround, not a test. An `/Ask` from the same address and `SenderID` with the identical file list, within 60 s of a completed upload, is accepted without a prompt, its upload is answered `200` and thrown away. No second copy, no second transfer in the app. Applies to both forms. Each discarded re-send renews the 60 s. | none |
| `all_forms` | Applies the quirks above to current-form senders too. | |

Times are capped at 30000 ms. `=0` switches a timed quirk off.

Three things to know when reading results:

- Any quirk that holds the answer (`min_transfer_ms`, `delay_upload_response_ms`,
  `upload_wait_body_end`) reads the rest of the body during the hold, so in
  practice it also closes properly afterwards, like `close_after_drain`. That is
  why `close_after_drain` is tested alone first.
- `min_transfer_ms` and `delay_upload_response_ms` also make the answer come after
  the body's end. `upload_wait_body_end` alone separates that from the delay.
- `dedupe_resend` also drops a file the owner sends twice on purpose within a
  minute (the iPad shows "Sent"). It accepts without asking, which is acceptable
  only because the same files from the same sender were accepted seconds before.

New log lines, present with or without quirks:

| Level | Line | Use |
|---|---|---|
| info | `repeated /Ask for "IMG_0237.PNG" 3.9 s after a completed upload from this sender: it is sending again` with `legacy`, `identical`, `discarding` | A re-send, visible without debug logging. |
| info | `upload complete` with `legacy`, `body_bytes`, `content_length`, `body_ended`, `since_accept_ms` | `content_length=None` means chunked. `body_ended=Some(false)` means we answer before the request has ended. |
| info | `/Upload answered: "HTTP/1.1 200 OK"` with `since_accept_ms` | When the answer really went out. |
| info | `upload connection closed` with `peer_closed_first`, `peer_closed`, `after_response_ms`, `bytes_after_response` | Printed only when our side closes. Its absence after a `200` is hypothesis 2 happening. |
| debug | `/Upload head: Content-Length ..., Transfer-Encoding ..., Content-Type ..., Expect ..., TransferID ..., other headers [...]` with `since_accept_ms` | Whether an iPad upload announces a total. Values of the five headers, names only of the others. |
| debug | `<- end of stream` now with `after_response_ms` | When the sender closed, relative to our answer. |

## 5. Owner procedure

Nothing below has been run. All commands as root on the phone.

Preparation, once:

1. Install the add-on build that contains 0017 as `/usr/bin/mediashare-airdropd`
   (aarch64 musl release build; its sha256 is in the hand-over note for this
   change, and in `sha256sum` output on the PC). Keep the old binary to roll back.
2. Debug logging for the add-on, if not already there:
   ```sh
   mkdir -p /etc/systemd/system/mediashare-airdropd.service.d
   printf '[Service]\nEnvironment=RUST_LOG=info,owly_airdrop=debug\n' \
     > /etc/systemd/system/mediashare-airdropd.service.d/zz-debug.conf
   ```

For each variant:

1. Set the variant (for the baseline, remove the file instead):
   ```sh
   printf '[Service]\nEnvironment=AIRDROPD_RX_QUIRKS=close_after_drain\n' \
     > /etc/systemd/system/mediashare-airdropd.service.d/zz-rxquirks.conf
   systemctl daemon-reload && systemctl restart mediashare-airdropd
   ```
2. In the Media Share app start AirDrop with Receive on. When receiving starts the
   journal must show `AIRDROPD_RX_QUIRKS: receiver experiments on: RxQuirks { ... }`
   with the variant set (no such line for the baseline). A line
   `AIRDROPD_RX_QUIRKS: ignoring ...` means a typo.
3. Start the log: `date -u; journalctl -f -u mediashare-airdropd | tee /home/defaultuser/rx-<variant>.log`
4. On the iPad send **one** small image (the 233 KB PNG, or a screenshot) from
   Photos. Tap once. Accept on the phone. Then do not touch the iPad for 60 s.
   Use a different image for each run, or wait 70 s between runs, so a new send is
   not logged as a re-send of the previous one.
5. Write down:
   - iPad: the words under the phone's icon in order ("Waiting", "Sending",
     "Sent", "Failed"), whether "Waiting" blinks, and the final word.
   - Journal: is there a `repeated /Ask ...` line (yes = it sent again)? How many
     `upload complete` lines? The `/Upload head` line. `body_ended` and
     `since_accept_ms` of `upload complete`. `since_accept_ms` of
     `/Upload answered`. Whether `upload connection closed` appears, and its
     `peer_closed_first`. Any `<- "POST ..."` after the upload's `200`.
   - Phone: how many copies were saved.

Order of runs:

| Run | `AIRDROPD_RX_QUIRKS` | Why |
|---|---|---|
| 0 | (unset) | Baseline with the new log lines. Expect the re-send. Read the `/Upload head`: chunked or `Content-Length`? Expect no `upload connection closed` line if chunked. Also send the 27.8 MiB video once and keep its `/Upload head` and `upload complete` lines for comparison. |
| 1 | `close_after_drain` | The defect of 2.1 alone, no delay. |
| 2 | `min_transfer_ms=1500` | The leading hypothesis. |
| 3 | `min_transfer_ms=1000`, then `2000` or `500` | Only if run 2 helped: find the smallest value that works. |
| 4 | `delay_upload_response_ms=1500` | Only if run 2 was unclear: a fixed delay instead of a minimum. |
| 5 | `upload_wait_body_end` | Answer at the body's end, a few ms later, no real delay. |
| 6 | `keepalive_upload_response` | Let the iPad close. Watch for a further `POST`. |
| 7 | `upload_response_plist`, then `ask_response_extra_fields`, then `ask_response_connection_keepalive`, then `wait_for_peer_fin` | Unlikely ones, one at a time, only if nothing above helped. |
| last | `dedupe_resend` | If nothing helped: confirm one copy is saved and the app shows one transfer while the iPad still sends twice. |

After the runs remove `zz-rxquirks.conf` (or leave the chosen value), `daemon-reload`,
restart.

## 6. Decision rule

"Fixed" means: one `upload complete`, no `repeated /Ask`, the iPad ends on "Sent"
without blinking, one copy saved. Repeat a fixing variant three times before
believing it, and repeat the baseline once in between to see the fault is still
there without it.

| Observation | Conclusion | Fix |
|---|---|---|
| Run 1 fixed | The missing close was the cause. | Make the close unconditional in owly (`close()` reached from `step()` must emit `Event::Close`), for both forms. No delay needed. |
| Run 1 not fixed, run 5 fixed | The iPad needs its request finished before the answer (hypothesis 3), or the close and the order together. | Answer at the body's end with a short timeout for senders that hold the last chunk back, and fix the close. |
| Runs 1 and 5 not fixed, run 2 fixed | Timing (hypothesis 1). | Keep a minimum transfer time for legacy-form senders at the smallest value from run 3 plus a margin, and fix the close anyway. Decide separately whether to apply it to all forms. |
| Run 2 fixed but run 4 with the same number not, or the reverse | The measure that matters is time since the accept (run 2) or time since the save (run 4). | Use the one that worked. |
| Run 6 fixed, or a `POST` appears after the `200` | The sender wants the connection kept (hypothesis 5 or 7). | Keep-alive for legacy senders. If a `POST` to another path appears, that request is the next thing to study. |
| A run in 7 fixed | That field or header matters to this iPadOS. | Make it the default for legacy-form senders after checking the Mac still works with `all_forms`. |
| Nothing fixed, and between the two `/Ask` the journal shows `mDNS: withdrawn`, a peer removal or a new `/Discover` | Hypothesis 4: the iPad lost and found the phone. | Not a receiver HTTP problem: look at announce and AWDL presence during a receive. |
| Nothing fixed, nothing else seen | Unknown. | Run with `dedupe_resend` so only one copy is kept, and record the iPad model and iPadOS version: a current iPadOS sending the legacy form is itself unexplained. |
| Baseline no longer shows the re-send | The fault is intermittent. | More baseline runs before any conclusion. |

In every case the defect in 2.1 should be fixed, and the video's `/Upload head`
from run 0 says whether iPad uploads have a `Content-Length` (the app's missing
total).

## 7. Verified on the PC, not verified anywhere

Verified: the state machine and driver tests of `owly-airdrop` pass, including one
test per quirk, the default-behaviour tests and three driver tests over TLS on
`::1`; the add-on's tests pass; the aarch64 musl release build links. The veth
tests in `tests/loopback.rs` need user namespaces and could not run on this PC.

Not verified: every statement about what the iPad does with any variant. No quirk
has met an Apple device.
