# Media Share: UI polish and component request

Status: request for implementation, 2026-11-12. Scope: `ui/`, `share-plugin/`, `src/daemon/` (notification and transfer-map parts), `src/core/transfersession`. No source was changed for this document.

Conventions: **[V]** = verified by reading the code or an authoritative source; **[I]** = inferred, must be checked on the device. Line numbers refer to the tree as of 2026-11-12. All QML work follows the Sailfish QML review rules (object layout `id` / properties / bindings / handlers / children / functions, `//:` translator comment above `//%` for ambiguous words, no workaround without a device-proven cause).

## 1. Executive summary

Priority order. P0 must ship together; the rest can follow in the order given.

| # | Change | Why |
|---|---|---|
| P0 | **Incoming requests never take focus.** Remove the page push and `window.activate()` in `media-share.qml:18-24`. The daemon always publishes the request notification (Accept / Decline / tap to open), also when a UI client is connected. The app shows a non-modal banner only while it is the foreground application. | Today a request interrupts calls and typing, covers the current page, and "Close" later pops the whole stack. With the UI or the share sheet connected there is no notification and no sound at all, so a request can expire unseen. |
| P0 | **Accept works without the app** and is followed by an ongoing progress notification, then a result notification (received / failed / missed). | Today, after Accept from the notification nothing more is shown anywhere. |
| P0 | **A route into a transfer that keeps the stack.** `openTransfer(id)` pushes one page on top of whatever is open and returns to that page on close. Add a "Transfers" entry on the Nearby page. | Today a running transfer cannot be reopened after leaving its page, and "Close" calls `pageStack.pop(null)`. |
| P1 | **Honest progress**: percentage, bytes, smoothed speed, time remaining, "file x of y", distinct states for *waiting for the other device*, *finishing* (AirDrop) and *stalled*, unknown or estimated totals shown as such. The daemon supplies `phase`, `etaSec`, `totalExact`, `fileIndex`, `expiresAt`, `errorCode`, `stalled`. | Device tests 2026-11-12, items 1, 2, 3, 5. |
| P1 | **Fix the silent failures**: D-Bus errors are only logged (`media-share.qml:51-53`); share-sheet cancel race; per-file list rebuilt four times a second; failure banners replayed at app start; cover flips between transfers. | Section 2. |
| P1 | **Translatable everything**: daemon and C++ client strings are outside the id-based catalogue; plurals read "3 file(s)"; raw state words and English daemon errors reach the screen. | Section 2, i18n. |
| P2 | Cover redesign, peer row states, empty and degraded states, history actions (open file, missed requests, reason), settings clarity, first run. | Polish. |

Three owner decisions are needed before P0 is built (section 3.5): accepting from the lock screen, notification variant A or B, and whether "Received" should offer "Open".

## 2. Audit

Severity: **B** blocker (owner-reported or data/progress loss), **H** high (silent failure, wrong information), **M** medium, **L** low.

### 2.1 Incoming requests

| ID | Sev | Where | What the user sees | Fix direction |
|---|---|---|---|---|
| A1 | B | `ui/qml/media-share.qml:18-24` | UI running (even in background): the app jumps to the front, over a call or another app, with a Dialog over the current page. [V] | Remove. Components C1, C4, C5. |
| A2 | B | `src/daemon/service.cpp:674` | Notification only when `!hasClients()`. A "client" is any bus peer that called `GetPeers`/`GetTransfers`/`GetProtocols`/`RefreshPeers` (`adaptor.cpp:44-58`), so the share sheet (polls `GetPeers` every 2 s, `MediaShareShare.qml:42-47`) and `mediashare-ctl` also suppress it. With the share sheet open in any app, a request has no UI at all and expires after 60 s. [V] | Daemon always notifies (C1). |
| A3 | B | `IncomingDialog.qml:16-18`, `TransferPage.qml:208-210` | After Accept the dialog is replaced by the Transfer page; its "Close" runs `pageStack.pop(null)` and destroys every page the user had open (send page, typed text, settings). [V] | C5: remember the return page, pop to it. |
| A4 | H | `media-share.qml:19-21` | A second request while one dialog is open is dropped by the UI; with A2 it is never shown. [V] | Queue in the client (C6). |
| A5 | H | `media-share.qml:22` | `pageStack.push` during a running page transition fails [I: Silica refuses push while `pageStack.busy`]; the request is then lost, same as A4. | No push on arrival at all; C5 defers until `!pageStack.busy`. |
| A6 | H | `IncomingDialog.qml:28` | Swiping back equals Decline. There is no "answer later"; an accidental back swipe rejects the sender. [V] | C5 is a Page, not a Dialog: back = leave undecided, explicit buttons decide. |
| A7 | H | `mediashareclient.cpp:245-248`, `344-349` | Requests already waiting when the UI starts (or after a daemon restart) arrive through `GetTransfers` and never raise `incomingRequest`: the app shows nothing for them. [V] | C6 derives the pending list from transfer state, not from the signal. |
| A8 | H | `notifier.cpp:39-43` | No `default` remote action: tapping the notification body does nothing useful. [V] | C1 + C3 (`openTransfer`). |
| A9 | H | `service.cpp:470-471`, `685-694` | After Accept from the notification the notification closes and nothing replaces it: no progress, no "received", no failure. Same for every transfer started from the share sheet once the sheet is closed. [V] | C2. |
| A10 | M | `service.cpp:662-666`, `470-471` | An unanswered request disappears after 60 s with no trace except a red "failed" history row. [V] | C1: "Missed" notification; history result `missed`. |
| A11 | M | `notifier.cpp:38` | `Critical` urgency: lipstick turns the display on for it even in do-not-disturb, and shows it on the lock screen (source, section 7). No feedback hint is set, so sound/vibration depend on what the `x-nemo.transfer` category file defines [I]. | C1 variants A/B, device test. |
| A12 | M | `notifier.cpp:19-23` | The destructor does not close published notifications. After a daemon crash or idle exit a stale "Accept" stays in the events view; pressing it D-Bus-activates the daemon and fails with NotFound, with no feedback. [V for the code path] | Close on exit; on start remove leftovers (`Notification::notifications()`). |
| A13 | M | `IncomingDialog.qml:21-25` | Request withdrawn while the dialog is in a transition: not popped; stays with Accept disabled. Popping also emits `rejected` [I] and sends a `Reject` for a finished transfer (NotFound, logged). | C4/C5 state "withdrawn". |
| A14 | M | `service.cpp:424` | `code` is always empty although Quick Share emits `pairingCodeReady` (`quicksharetransport.h:61-62`): the "Check code" row never appears, so the user cannot compare codes. [V] | Wire the code into the transfer map (C7). |
| A15 | M | `service.cpp:678-680` | Notification text: "X wants to send you files" also for one text message; size as "(0.0 MB)" for small or unknown sizes; English only; "3 file(s)". [V] | C1 wording, C16. |
| A16 | M | `IncomingDialog.qml:74-75`, `85-92` | Unknown size shows "· 0 B"; file names sit in `DetailItem` labels (half width, fade); 500 files create 500 delegates. [V] | C5: list of up to 5 names, "and n more". |
| A17 | L | `service.cpp:656-683` | No dedupe: the same offer arriving twice (seen with AirDrop from a Mac) shows twice. [I for incoming] | C1 dedupe key. |
| A18 | L | `media-share.qml:38-48` | The user's own Decline produces a banner "Transfer rejected". [V] | C15: no banner for results the user caused. |

### 2.2 Transfer page, cover, progress

| ID | Sev | Where | What the user sees | Fix direction |
|---|---|---|---|---|
| T1 | H | no route | A transfer accepted from the notification, started from the share sheet, or left with a back swipe cannot be opened (again) in the app. [V] | C3, C10. |
| T2 | H | `TransferPage.qml:123-146`, `30-34` | `page.transfer` is replaced on every update, so the `Repeater` model (a JS array) is rebuilt: all per-file rows are destroyed and recreated up to four times a second (flicker, CPU, bar animation restarts). [V by reading; visible effect I] | C8: stable model (ListModel updated in place) or current-file row only. |
| T3 | H | `service.cpp:437-449` | Speed is recomputed only when progress arrives. On a stall no signal is sent and the last speed stays on screen for ever. No stalled state. [V] | C7: 1 Hz tick while transferring. |
| T4 | H | `TransferPage.qml:154-166`, `141` | No percentage, no time remaining, no "x of y". Unknown total: bar maximum is 1, so it is full at once and the label reads "12 MB / 0 B". [V] | C8, section 4. |
| T5 | H | `TransferPage.qml:168-176` | "Done" only. Not where the files were saved, no way to open them; the transfer map and history carry no paths. [V] | C7 (`files[].path`, `saveDir`), C8, C14. |
| T6 | M | `TransferPage.qml:193-199` + `media-share.qml:26-36` | "Try again" pushes a second Transfer page on top of the failed one. Not offered for text. If the peer is gone the retry fails silently (A20). [V] | C9: replace in place, disabled with reason when the peer is missing. |
| T7 | M | `TransferPage.qml:201-215` | "Cancel transfer" acts at once, no remorse; it sits under the file list (off screen with many files). [V] | C9: pulley item + `RemorsePopup` (5 s). |
| T8 | M | `TransferPage.qml:185`, `221-228`; `media-share.qml:44-46` | Raw daemon text ("timed out", "declined", "no answer from the receiver before the request timed out") and "Transfer cancelled" built from the state word. [V] | C15 error mapping. |
| T9 | M | `TransferPage.qml:67-86` | Two `BusyLabel`s inside a `Column` with a spacer item to make room. `BusyLabel` positions itself in its parent [I]; expect anchor warnings and wrong placement in landscape. | C8 states use `ProgressBar { indeterminate: true }` / C9 ring. |
| T10 | M | `mediashareclient.cpp:186-200` | Daemon dies during a transfer: the client clears its transfers, the open Transfer page keeps the last values and "Sending" for ever. [V] | C9 state "service lost". |
| T11 | M | `media-share.qml:38-48` + `mediashareclient.cpp:245-248` | Finished transfers stay in the daemon for 10 minutes (`service.cpp:19`). Each app start or daemon reconnect replays them through `transferChanged`, so an old failure banner appears at launch. [V] | Banner only on a state *change* seen by this client (C6). |
| T12 | M | `mediashareclient.cpp:376-389` | "Active transfer" is the one that changed last: with two transfers the cover alternates up to 4 times a second. A request still waiting for Accept counts as active ("0 %, receiving"). [V] | C6 stable choice: oldest transferring; awaiting-user is not active. |
| T13 | M | `CoverPage.qml:72-86` | Cover action cancels without confirmation; the second action (`icon-cover-next`) only opens the app, which a tap on the cover already does. [V] | C11. |
| T14 | M | `CoverPage.qml:96-102` | Play/pause toggles receive between "off" and **"always"**: a user in "while the app is open" ends up permanently visible after two taps. [V] | C11: restore the previous mode; never escalate. |
| T15 | M | none | No keep-alive is taken during a transfer (no match for keepalive in `src/`). The device may suspend with the display off and stall long transfers. [I, device test] | C19. |
| T16 | L | `mediashareclient.cpp:561-571` | "Finishing" is a UI guess (AirDrop, send, done >= total). | C7 `phase` from the daemon. |
| T17 | L | `service.cpp:398` | A record whose session object was deleted reports state "cancelled" with no files. The share sheet polls `GetTransfers` and could read this instead of "done" [I: depends on when transports delete sessions]. | Keep the last map in the record. |

### 2.3 Send flow, Nearby, share sheet

| ID | Sev | Where | What the user sees | Fix direction |
|---|---|---|---|---|
| A20 | H | `media-share.qml:51-53`, `mediashareclient.cpp:218-221` | Every D-Bus error is only logged. Tap a device that just vanished, add an invalid address, retry to a missing peer: nothing happens. [V] | `failed(method, code, message)` + `Notice` with mapped text (C15). |
| S1 | H | `MediaShareShare.qml:244-247`, `254-260` | Cancel pressed before `Send` returned: the id is dropped and the transfer continues, with no UI anywhere. [V] | Remember "cancel requested"; cancel when the id arrives. |
| S2 | H | `MediaShareShare.qml` (whole) | Sheet closed while sending: no progress or result anywhere (A9). On success the sheet closes without confirmation (`:294-296`). No "finishing" state for AirDrop. [V] | C2 gives the result; C17. |
| S3 | M | `MediaShareShare.qml:203-204` | Shared *content* (`data`, for example text or a contact) is passed as a file path; the daemon rejects it and the sheet says "The device may no longer be reachable". [V] | Write content to a temp file or call `SendText`; correct message. |
| S4 | M | `MediaShareShare.qml:134`, `108` | Raw protocol ids ("localsend, quickshare"); phone icon where the app uses the device icon. | C12 shared delegate rules. |
| S5 | M | share sheet process | `qsTrId` needs the `media-share` catalogue; the plugin states it loads none (`mediasharepluginfo.cpp:27`). Texts may show as ids. [I, device test] | C16. |
| N1 | M | `NearbyPage.qml:14-16`, `178-197` | Receive off + empty list says "Turn receiving on to find nearby devices". But LocalSend and AirDrop discover and send with receive off (`service.cpp:184-197`). [V] | C13 wording per state. |
| N2 | M | `NearbyPage.qml:25-29`, `214-218` | "Searching…" for a fixed 10 s, then "No devices found", while the subnet scan may still run (4 s per address, `docs/known-issues.md`). | C13: keep a small busy indicator in the header while discovery is active (`discovering:b`). |
| N3 | M | `NearbyPage.qml:96-99` | Share-to mode: a tap sends at once; no sign of *what* is being sent; a second tap before the reply sends twice; title still "Nearby" with receive box and full menu. [V] | Header "Send n files", row busy state, disable list until `sendStarted` or error. |
| N4 | M | `media-share.qml:72-76` | `openSendTo` pops the whole stack (also a running Transfer page or typed text) and stacks a second Nearby page on the first. [V] | Push the send-to page on top of the current page; pop to it on finish. |
| N5 | M | `NearbyPage.qml:220-230` | "Turn on receiving" button is anchored below the page centre, outside the flickable: overlaps the hint text in landscape and does not move with the pulley. [V geometry, I visual] | Button inside the placeholder column (C13). |
| N6 | L | `NearbyPage.qml:144-168` | Pulley order: "Settings" is nearest the thumb, "Refresh" farthest. Convention is most used item at the bottom. | Order: About/Settings, History, Add by IP, Refresh (bottom). |
| N7 | L | `NearbyPage.qml:256-257` | "Visible for 10 minutes" never counts down. | Setting `receiveUntil:x`; show remaining minutes. |
| N8 | M | `SendPage.qml:10-13`, `181-183` | Peer data is a snapshot. Peer disappears while choosing files: send fails silently (A20), user is back on the send page. | Watch `client.peer(peerId)`; show "no longer nearby", disable rows. |
| N9 | L | `SendTextDialog.qml:13`, `service.cpp:634` | Text ignores the chosen "Via" protocol; no flickable, long text runs under the keyboard [I]. | Pass transport; wrap in `SilicaFlickable`. |
| N10 | L | `AddAddressDialog.qml:29`, `service.cpp:292` | Label says "IP address or host name"; only IPs are accepted; failure is silent. | Label "IP address", validate with `acceptableInput`, error via C15. |

### 2.4 History, settings, i18n, general

| ID | Sev | Where | What the user sees | Fix direction |
|---|---|---|---|---|
| H1 | M | `HistoryPage.qml:29-80` | Rows do nothing on tap; no open file or folder, no resend; result shown as the raw word "failed"/"cancelled"/"rejected"; no reason; size is the offered total even when nothing arrived. | C14; history gains `errorCode`, `bytesDone`, `paths`. |
| H2 | L | `HistoryPage.qml:9` | Not refreshed when a transfer finishes while the page is open. | Reload on final state. |
| G1 | M | `SettingsPage.qml:87-109` | Receive-mode box does not follow daemon changes after the user touched it (the 10-minute mode ending). The Nearby page works around the same thing (`NearbyPage.qml:22`, `66-69`). | One `ReceiveModeBox` component with the index re-applied in `onReceiveModeChanged`. |
| G2 | M | `mediashareclient.cpp:493-499` | Optimistic setting with no rollback: a PIN over 32 characters or a bad folder looks saved but is not. | Roll back on error + Notice. |
| G3 | M | `SettingsPage.qml:47`, `ProtocolPage.qml:54` | Switching a protocol off with a transfer running cancels it without the confirmation PLAN 3.7 requires. | Remorse or confirm when a transfer uses that protocol. |
| G4 | L | `SettingsPage.qml:111-126` | "PIN" has no explanation (LocalSend only) and no limit shown. | Description text; `maximumLength: 32`. |
| G5 | L | `ProtocolPage.qml:86`, `116-123` | Raw state word and raw self-test keys ("ok: true", "checks: …"). | Translated state; self-test as pass/fail rows. |
| I1 | H | `src/daemon/main.cpp` (no `QTranslator`), `service.cpp:488,665,677-678`, `notifier.cpp:40-42` | Daemon text is English only and plural-unaware: "3 file(s)" in notifications and history. [V] | C16. |
| I2 | H | `mediashareclient.cpp:142,265,301-319,457-459,577-582` | `tr()` strings (Ready, Limited, Today, Yesterday, units, channel hint, "experimental") are not in the id-based `.ts`: 121 ids in the file equal exactly the QML ids plus the app name. [V] | Convert to `qtTrId`. |
| I3 | M | `ui/translations/media-share.ts:142-186` | English plural forms are both "%n file(s)". [V] | Proper singular/plural. |
| I4 | L | `mediashareclient.cpp:312-320` | Channel hint is built by a regular expression over the add-on's English text. | Add-on sends `channel` as data; hint text by id. |
| X1 | L | all pages | Orientation: pages allow all, fine. Colours all come from `Theme` (good for ambiences; no hard-coded colour found). Touch targets: `IconButton` in `SettingsPage.qml:50-56` and list rows are `itemSizeMedium` or larger (fine). Long names: `TruncationMode.Fade` on paths hides the end, which is the informative part (`IncomingDialog.qml:102`, `SettingsPage.qml:136`). | Elide paths at the left (`Text.ElideLeft` or show the last two path parts). |
| X2 | L | first run | Default receive mode is "app" (`settings.cpp:34`); first start shows a list or "No devices found" with no word on what the app does or that the device is visible while the app is open. | C18. |

## 3. Incoming-request policy

Rule: **never steal focus, never lose progress.** The daemon is the only place that decides how a request is announced. The UI never calls `activate()` and never changes the page stack because of a request. Only the user's own tap opens anything.

### 3.1 What lipstick does (basis for the table)

From lipstick's source and documentation (section 7, authoritative): a preview banner is shown only if preview text is set, urgency is not Low, and the notification has no progress hint. On a locked screen only Critical urgency or `x-nemo-visibility=public` passes; with a device lock code, Critical also needs the user's "show notifications when locked" setting. Critical requests display-on even in do-not-disturb; the `x-nemo-display-on` hint respects do-not-disturb. Do-not-disturb removes sound and vibration for all urgencies and keeps the LED. A banner with a summary and body or a remote action is the clickable pop-up type. Not documented: how remote actions render on the banner and on the lock screen, call-state handling, and whether third-party notifications may use the feedback and display-on hints (the documentation says these "may be excluded from application notifications"). These are device tests.

### 3.2 State table

| App state | Device state | User sees / hears | Notes |
|---|---|---|---|
| Not running | Unlocked, any app in front | Heads-up banner: "Pixel 8 wants to send 3 files" / "IMG_1.jpg, IMG_2.jpg and 1 more · 12.4 MB", actions Accept, Decline. Notification tone and vibration. Entry in the events view. | Current app keeps focus. |
| Running in background | same | Same. The app does nothing visible; its cover shows "1 request". | Fixes A1. |
| Foreground, any page (list, dialog, picker, text entry, Transfer page) | Unlocked | In-app banner (C4) docked at the bottom edge, non-modal: summary, countdown, Accept, Decline. No system banner, no tone if variant allows (3.3). Events-view entry still exists. The page below stays usable; the keyboard and typed text are untouched. | Daemon learns "UI is active" through `SetUiActive` (C3). |
| any | Screen locked or display off | Display wakes, banner on the lock screen with the same text. Accept/Decline as far as lipstick offers them there [I]. | Owner decision D1. |
| any | Device lock, notifications hidden by the user | Nothing on the lock screen; events-view entry after unlock; "Missed" entry if it expired. | Respect the user's privacy setting. |
| any | In a call | Banner as above, no ringing sound over the call audio [I]; never a window change. | Device test. |
| any | Do-not-disturb | Banner, no sound, no vibration. Variant B also leaves the display off. | Lipstick behaviour. |
| Share sheet open (other app) | Unlocked | Same as "not running". | Fixes A2. |

### 3.3 Notification definition (C1)

- One notification per request, keyed by transfer id; replaced in place for later phases (same `replacesId`), so the events view never holds two entries for one transfer.
- Summary `%1 wants to send you a file` / `%n files` / `a message`; body: up to two file names, "and %n more", total size (omitted when unknown). `appName` "Media Share", icon `icon-lock-transfer` or the app icon [I: pick on device].
- Remote actions: `accept` -> `org.mediashare.MediaShare1.Accept(id)`, `decline` -> `Reject(id)`, **`default`** -> `org.mediashare.ui /org/mediashare/ui openTransfer(id)` (D-Bus activated; `ui/data/org.mediashare.ui.service` exists).
- Variant A (current): `urgency=Critical`. Wakes the display even in do-not-disturb. Variant B (preferred if it works for a third-party app): `urgency=Normal`, `x-nemo-visibility=public`, `x-nemo-display-on=true`, `x-nemo-priority=120`, sound through `soundName: "message-new-instant"`. Choose on the device (test N-3).
- When the UI reported itself active: publish without preview text and without sound (events-view entry only); the banner in the app is the presentation. If the app leaves the foreground while the request is still open, republish with preview so the user is told once.
- Expiry: the daemon's accept window, `AcceptWindowMs` = 60 s (`service.cpp:22`; LocalSend has the same 60 s in `receiveserver.h:40`). The transfer map carries `expiresAt`. No re-alert during the window (replacing a notification does not alert again, by API contract). At expiry the request notification is replaced by a quiet one: "Missed files from %1" (Normal urgency, no display wake, no actions; `default` opens History). History result `missed`.
- Withdrawal (sender cancels, link lost): notification closed at once; no "missed" entry if it was visible for under 3 s, else "%1 cancelled the request" as a transient preview.
- Dedupe: a second request from the same peer and protocol with the same file names and sizes while the first is still waiting is not announced again; answering one answers both (accept the newest, reject the other) [I: needs a check against the AirDrop duplicate seen with a Mac].
- Daemon start: remove notifications left by a previous run (A12).

### 3.4 What each action does

| Action | Result |
|---|---|
| Accept (notification or banner) | Daemon accepts. Receiving starts without opening the app. The notification becomes the ongoing progress notification (C2). In the app, the banner becomes a 2 s "Receiving from %1" confirmation and closes; the Nearby page lists the transfer. |
| Decline | Daemon rejects, notification closes, no banner text in the app (A18), history `declined`. |
| Tap on the notification body | `openTransfer(id)`: the app comes to the front (allowed: the user asked) and pushes the request page (C5) on top of the current page once the stack is idle. Back, Decline, Accept or expiry return to exactly the page that was open; nothing below is popped or replaced. If the request is no longer waiting, the same route shows the transfer or its result. |
| Tap on the in-app banner body | Same page, same rules. |
| Several requests | Client keeps a list ordered by arrival (C6). Banner shows the oldest with "1 of n"; answering shows the next. One notification per request. A request does not block a running transfer. |
| Accept from the notification, app opened later | The app starts on its normal first page and shows the transfer in the "Transfers" section (C10); no dialog. |

### 3.5 Owner decisions needed

- D1: may a request be accepted from the lock screen? (AirDrop allows it; Android Quick Share asks for an unlocked screen.) Default proposed: yes, files only go to the save folder.
- D2: notification variant A or B after test N-3.
- D3: result notification action "Open" for one file (through `xdg-open`/content handler) or always "Show in Media Share".

## 4. Progress UX specification

### 4.1 Phases and wording

The daemon reports one `phase`; every surface uses the same words.

| phase | Send | Receive | Indicator |
|---|---|---|---|
| `connecting` | "Connecting to %1…" | n/a | indeterminate |
| `awaiting-peer` | "Waiting for %1 to accept" + remaining time when the protocol has a known limit (AirDrop: about 2 minutes [I]) | n/a | indeterminate |
| `awaiting-user` | n/a | request UI (section 3) | countdown |
| `transferring` | "Sending to %1" | "Receiving from %1" | determinate if `totalSize > 0`, else indeterminate with bytes only |
| `stalled` (flag) | "Waiting for %1…" replaces speed and time | same | bar keeps its value, speed hidden |
| `finishing` | "Sent. Waiting for %1 to save the files" (AirDrop: up to a minute) | "Saving…" | indeterminate, percentage hidden |
| `done` | "Sent to %1" | "Received from %1" + folder | full, then actions |
| `failed`/`cancelled`/`rejected`/`missed` | mapped text (C15) + Try again | mapped text | error colour text, bar removed |

Rules for honesty:
- **100 % is never shown before `done`.** While `transferring` the percentage is capped at 99; in `finishing` the number is replaced by the phase text. This covers AirDrop, where written bytes are not delivered bytes.
- `totalExact=false` (estimate, for example compressed archive bytes): show "about 45 %" and "12.4 MB of about 27 MB"; no time remaining.
- `totalSize=0` (unknown): no percentage, no time remaining; "12.4 MB received · 2.1 MB/s"; indeterminate bar.
- Speed: daemon computes an exponential moving average over 1 s samples (alpha 0.3). Time remaining = remaining bytes / smoothed speed; sent as `etaSec` only when `totalExact`, at least 3 s of data and at least 1 MB or 2 % done; else -1. Shown in buckets ("less than 10 seconds", "about 30 seconds", "about 2 minutes", "about 1 hour 20 minutes"); the shown bucket changes at most once every 2 s and only moves up when the new value is over 20 % higher.
- Stalled: no byte for 5 s while `transferring`. The 1 Hz tick sends the change (T3).
- Files: "File 2 of 5 · IMG_0042.jpg" (name faded at the end, extension kept by middle elision when over one line [I: `Text.ElideMiddle` works with single-line `Label`]). A full per-file list is a collapsed section ("5 files"), opened by the user; rows show a tick, a failure mark, or the size; only the current file has a bar.

### 4.2 Where

| Surface | Content | Update rate |
|---|---|---|
| Transfer page (C9 with C8) | Ring or bar, percentage, bytes "done of total", speed, time remaining, current file line, phase text, peer and protocol in the header, check code when present. Pulley: Cancel transfer (remorse). On done: "Show in folder"/"Open" (receive), "Send more to %1" (send). On failure: reason, "Try again". | Bar animated; numbers at most 2 per second. |
| Nearby page "Transfers" section (C10) | One compact card per unfinished transfer and for finished ones until dismissed or 10 minutes: peer, phase word, thin bar. Tap opens the transfer route. | 1 per second. |
| Cover (C11) | Percentage (or phase word), peer, "n transfers" when several, "n requests" when waiting. Action: cancel with a second tap to confirm, only when exactly one transfer runs. | 1 per second, only while the cover is active. |
| Ongoing notification (C2) | Summary "Receiving from %1" / "Sending to %1", body "45 % · 2 of 5 files", `progress` 0..1 or indeterminate, action Cancel, `default` opens the transfer. Lipstick shows no banner for progress notifications, so this is silent by design. | At most 1 per second and only when the whole percentage, the file index or the phase changed. |
| Result notification (C2) | "Received 3 files from %1" (preview banner, `default` per D3), "Sent 3 files to %1" (only when the app is not in front), failure with mapped reason and `default` opening the transfer (Try again there). | Once. |
| Share sheet (C17) | Same phase words, bar, percentage, Cancel; "Sent" for 1 s before closing; on close while running the notification takes over. | 2 per second. |
| History (C14) | Result word, reason, bytes done of total for partial transfers, tap actions. | On final state. |

### 4.3 Cancel, completion, retry

- Cancel is always reachable without scrolling (pulley on the page, action on the notification, cover). Page and cover ask once (RemorsePopup 5 s on the page, "Tap again to cancel" on the cover); the notification action cancels directly [I: no confirmation possible there].
- Leaving the page (back) never cancels. Closing the app never cancels (the daemon owns the transfer); the ongoing notification remains.
- Retry re-sends the same files to the same peer in the same page (new transfer id replaces the old on that page). Disabled with "%1 is no longer nearby" when the peer is gone. Available for text too (the client keeps the text).

### 4.4 Data from the daemon

Transfer map, existing fields [V, `service.cpp:389-427`]: `id:s`, `direction:s`, `peerId:s`, `peerName:s`, `protocol:s`, `state:s`, `files:aa{sv}` {`name:s`, `size:x` bytes, `done:x` bytes, `state:s`}, `totalSize:x` bytes, `totalDone:x` bytes, `bytesPerSec:x`, `code:s` (always empty today), `error:s`.

New fields (C7), all additive so old clients keep working:

| Field | Type, unit | Meaning |
|---|---|---|
| `phase` | s | `connecting`, `awaiting-peer`, `awaiting-user`, `transferring`, `finishing`, `done`, `failed`, `cancelled`, `rejected`, `missed` |
| `stalled` | b | no bytes for 5 s while transferring |
| `totalExact` | b | false when `totalSize` is an estimate or in compressed bytes |
| `bytesPerSec` | x, bytes/s | now the smoothed value; 0 when stalled |
| `etaSec` | x, seconds | -1 when not shown |
| `fileIndex` | i | 0-based index of the file in transfer, -1 when unknown |
| `fileCount`, `filesDone` | i | counts |
| `startedAt`, `finishedAt` | x, ms since epoch | 0 when not reached |
| `expiresAt` | x, ms since epoch | end of the accept window while `awaiting-user`; end of the peer's known limit while `awaiting-peer`, else 0 |
| `errorCode` | s | `not-answered`, `no-answer-from-peer`, `declined-by-peer`, `cancelled-by-peer`, `cancelled-by-user`, `link-lost`, `peer-unreachable`, `no-space`, `write-failed`, `checksum`, `service-stopped`, `unknown`; `error` stays as free text for the details row |
| `saveDir` | s, absolute path | receive only |
| `files[].path` | s, absolute path | receive only, set when the file is complete (after picture sorting) |
| `code` | s | filled from `pairingCodeReady` |
| `kind` | s | `files` or `text` |

Other additions: method `SetUiActive(active:b)` (does not count as more than the existing client registration); setting `receiveUntil:x` (ms since epoch, 0 when not in the 10-minute mode); protocol map `discovering:b`; history rows gain `errorCode:s`, `bytesDone:x`, `fileCount:i`, `paths:as`. `docs/dbus-api.md` is updated first, as that file requires.

## 5. Component requests

Sizes: S up to 1 day, M 2-4 days, L about a week. i18n ids follow the existing pattern `media_share-<type>-<name>` with types `he` header, `la` label, `bu` button, `me` menu, `ph` placeholder, `no` notice/notification, `er` error.

### C1. NotificationPolicy (daemon) — Must, M
- Purpose: one class that decides how a request is announced (3.3). Replaces the `hasClients()` test in `service.cpp:674`.
- States per request: announced (with/without preview), answered, expired -> missed, withdrawn, duplicate.
- API: `requestArrived(map)`, `requestEnded(id, phase, errorCode)`, `setUiActive(bool)`, `purgeStale()`; signals `accepted(id)`, `declined(id)` (as today). Pure logic sits behind a small `NotificationSink` interface so tests use a fake sink.
- Data: transfer map, `expiresAt`, UI-active flag.
- Edge cases: UI becomes inactive during the window (republish with preview once); daemon restart; two requests from one peer; request ends within 3 s; name with 60+ characters (summary elided by lipstick; put the name first).
- i18n: `media_share-no-request_summary_file` (plural), `-request_summary_text`, `-request_body`, `-missed_summary`, `-withdrawn_summary`.
- Acceptance: unit tests with the fake sink for every row of 3.2 that the daemon controls, dedupe, expiry at 60 s with an injected clock, purge on start. Device: tests N-1 to N-8.

### C2. ProgressNotification and result notifications (daemon) — Must, M
- Purpose: ongoing notification with `progress`, then result (4.2). Used for every receive, and for every send while no active UI shows that transfer.
- States: transferring (determinate/indeterminate), finishing, done, failed, cancelled (closed silently when cancelled by the user).
- Building blocks: `Notification::setProgress`, `setRemoteActions` (`cancel`, `default`), same `replacesId` as the request.
- Edge cases: throttle to 1 per second; several transfers = several notifications; daemon exit closes the ongoing ones; picture sorting moves files before the result is published.
- i18n: `media_share-no-receiving`, `-sending`, `-progress_body`, `-received` (plural), `-sent` (plural), `-receive_failed`, `-send_failed`.
- Acceptance: unit test counts sink updates (no more than 1 per second, final update always sent). Device: N-9 to N-12.

### C3. UI route service and activity report — Must, S
- `UiService` gains `openTransfer(id:s)` and `openTransfers()`; `main.cpp` reports `Qt.application.state === Qt.ApplicationActive` changes to the daemon with `SetUiActive`.
- QML: `window.showTransfer(id)` pushes the page for the transfer's phase on top of the current page when `!pageStack.busy` (else once `busyChanged` fires), stores `returnPage`, then `activate()`. If that page is already on the stack for this id, it only activates.
- Edge cases: app not running (D-Bus activation, id arrives before the first `GetTransfers` reply: wait for it); unknown or expired id (open History with a Notice); called twice.
- Acceptance: stack depth before and after open+close is equal and the same page object is current (QML test); device N-5.

### C4. IncomingRequestBanner — Must, M
- Purpose: non-modal request UI while the app is in front.
- Behaviour: slides in from the bottom edge; pages stay interactive; shows peer icon, "%1 wants to send 3 files · 12.4 MB", thin countdown bar from `expiresAt`, Decline and Accept buttons; tap elsewhere on the banner opens C5. Closes on answer, expiry ("Request from %1 expired", 3 s) or withdrawal ("%1 cancelled the request", 3 s).
- States: hidden, request (1 of n), confirming (2 s), withdrawn, expired.
- Building blocks: `DockedPanel` (`dock: Dock.Bottom`, `modal: false`) in `media-share.qml` with `ApplicationWindow.bottomMargin: banner.visibleSize` so page content is not covered [I: verify both with the keyboard open; fallback is docking at the top while `Qt.inputMethod.visible`]; `Button` (`preferredWidth: Theme.buttonWidthSmall`), `Label` with `truncationMode: TruncationMode.Fade`, `ProgressBar`-free 2 px `Rectangle` countdown in `Theme.highlightColor`.
- API: `property var request`, `property int position`, `property int count`, signals `accepted(id)`, `declined(id)`, `detailsRequested(id)`.
- Edge cases: landscape (buttons side by side with the text); a picker or system dialog on top; app goes to background while shown (banner hides; daemon republishes the preview, 3.3); request list changes while the banner animates.
- i18n: `media_share-la-request_banner_file` (plural), `-request_banner_text`, `-request_position`, reuse `media_share-ac-accept`/`-decline`.
- Acceptance: with a text field focused, a request leaves the keyboard open and the text intact; page stack depth unchanged; touch targets at least `Theme.itemSizeSmall` high.

### C5. IncomingRequestPage — Must, M
- Replaces `IncomingDialog.qml`. A `Page` (back = undecided), pushed only by the user's tap.
- Content: header "Incoming files" with "from %1 · Quick Share"; check code row with hint when `code` is set; first 5 file names with sizes, "and %n more" expanding the rest in a `SilicaListView`; total (or "size unknown"); save folder (last two path parts); countdown text; buttons Decline and Accept at the bottom (`ButtonLayout`).
- States: waiting, withdrawn/expired (buttons replaced by the reason and "Close"), accepted (page replaces itself with the Transfer page, same `returnPage`).
- API: `property string transferId`, `property Page returnPage`.
- Edge cases: 500 files; names of 200 characters; unknown sizes; request answered from the notification while the page is open (follows the phase); transition in progress.
- Acceptance: QML test: push on a 4-page stack, accept, close -> the same 4 pages remain, current page is the 4th.

### C6. Transfer and request models in the client — Must, S
- `MediaShareClient` exposes `pendingRequests` (list, arrival order), `activeTransfers` (stable order: oldest first; `awaiting-user` excluded), `recentTransfers` (finished, not dismissed), `activeTransfer` (first of `activeTransfers`).
- Emits `transferEnded(transfer)` only for a change this client observed from a non-final to a final state (fixes T11), with `causedByUser` when this client sent the cancel or reject.
- `failed(method, errorName, message)` instead of a bare string; `setSetting` rolls back on error.
- Acceptance: unit test of the client against a fake bus or, simpler, of an extracted `TransferBook` class: replay after reconnect emits no `transferEnded`; two alternating transfers keep `activeTransfer` stable.

### C7. Transfer data in the daemon — Must, M
- Section 4.4. `TransferSession` gains `phase`, `totalExact`, current file index; `Service` gains the 1 Hz tick, EMA speed, ETA, stalled flag, `expiresAt`, `errorCode` mapping from transports (AirDrop add-on error strings, LocalSend "timed out", accept window), `code`, paths. Transports set `finishing` (AirDrop send at 100 % written; receive while unpacking).
- Acceptance: unit tests with `FakeTransport` and an injected clock: speed smoothing, ETA gating, stalled after 5 s and recovery, estimate flag from `setTotalBytes`, error codes for decline/timeout/cancel on both sides, last map kept after the session object is deleted (T17).

### C8. TransferProgressCard — Must, M
- Purpose: the one visual for a transfer; used full-size on the Transfer page, compact in the Nearby "Transfers" section and in the share sheet.
- Properties: `property var transfer`, `property bool compact`; no signals (actions belong to the host).
- States: all rows of 4.1. Full size: C9 ring with percentage or phase glyph, two text lines (bytes · speed / time remaining), current-file line. Compact: one line "Pixel 8 · 45 %" + `ProgressBar` without label.
- Building blocks: `ProgressBar` (`indeterminate`, `valueText`, `label`), `Label`, `Icon`; text formatting in one JS library `components/TransferFormat.js` (percent cap, buckets, "about").
- Edge cases: total changes during transfer (estimate corrected: no backwards jump larger than 5 points; if it happens show "about"); 0-byte files; right-to-left locales (`%1` order only through the catalogue).
- i18n: `media_share-la-progress_bytes`, `-progress_bytes_about`, `-progress_unknown_total`, `-speed` (exists), `-eta_seconds`, `-eta_minutes` (plural), `-eta_hours_minutes`, `-file_position`, `-phase_*`.
- Acceptance: `TransferFormat.js` unit-tested (QtQuickTest or a small C++ test evaluating the JS): 99 % cap, unknown total, estimate wording, buckets and hysteresis.

### C9. ProgressRing and TransferPage rework — Must (page), Should (ring), M
- Ring: wraps Silica `ProgressCircle` with a centred percentage `Label` (`Theme.fontSizeHuge`) and an indeterminate mode (slow rotation of a 25 % arc, `running` bound to `Qt.application.active && page.status === PageStatus.Active`). Colours `Theme.highlightColor` on `Theme.rgba(Theme.highlightColor, Theme.opacityFaint)` [I: confirm constant names on the target]. If the ring costs too much, the page uses the bar; nothing else depends on it.
- Page: header = phase title, description "to/from %1 · protocol"; card C8; check code; collapsed file list; pulley "Cancel transfer" with `RemorsePopup`; end states with actions (4.3); "service lost" state when `!client.available`; `returnPage` honoured by Close; no `pageStack.pop(null)`.
- Acceptance: device checklist P-1 to P-9; no QML warnings in the journal while the page is open.

### C10. Transfers section on the Nearby page — Must, S
- Section header "Transfers" above the device list while `activeTransfers` or `recentTransfers` is not empty; rows are compact C8 cards in `ListItem`s; tap -> `showTransfer(id)`; context menu "Cancel" / "Remove from list".
- Acceptance: accept from the notification with the app closed, open the app: the transfer is listed and opens.

### C11. Cover redesign — Should, S
- Idle: peer count, "devices nearby" / "Receiving off" / "Service not running", protocols line. Requests waiting: "%n request(s)". Transfer: percentage or phase word, peer name, "+1 more".
- Actions: idle = refresh, and receive toggle that switches between "off" and the mode used before (never "always" unless that was the mode); transfer = cancel (first tap changes the label to "Tap again to cancel" for 3 s), only with one active transfer.
- Edge cases: unknown total (phase word, no "…"); finishing (no "100 %").
- Acceptance: T12-T14 no longer reproduce; cover text never truncates in the middle of the percentage.

### C12. PeerDelegate — Should, S
- One delegate for the Nearby page; same visual rules in the share sheet (which cannot import app components; keep the two in step by review).
- States: normal; sending to this peer (busy indicator at the right, row disabled); protocol limited (secondary line "AirDrop · limited"); not reachable any more (dimmed for 3 s, then removed by the model); pressed.
- Content: device icon by type (one mapping for phone/tablet/computer), name (fade), protocol names (never ids). Long-press menu "Send via…" when more than one protocol (PLAN 3.7).
- Acceptance: double tap sends once; names of 60 characters fade without overlapping the indicator.

### C13. EmptyState for the Nearby page — Should, S
- One component choosing text, hint and one action per state: service not running (Retry), searching (busy, "Looking for devices…"), still searching after 10 s ("No devices yet" + hints, indicator stays in the header while `discovering`), no protocol enabled (button "Open settings"), protocols not running (Wi-Fi hint), receive off with no peers ("You can send; turn on receiving to be found" + button inside the placeholder).
- Building blocks: `ViewPlaceholder` (text, hintText) plus a `Button` anchored under it inside the list's content item; `BusyIndicator` in the `PageHeader` extra content.
- Acceptance: each state reachable with `mediashare-ctl`; no overlap in landscape.

### C14. History rework — Should, M
- Row: summary, peer, result with icon (received, sent, missed, declined, failed + reason), size (bytes done of total when partial), time. Tap: received -> open file / show folder; sent -> detail page with "Send again" when the files still exist. Menu: Remove. Live refresh on final states.
- Acceptance: a missed request, a declined one, a failed partial and a success each show distinct, translated wording.

### C15. Error and result text mapping — Must, S
- `components/TransferErrors.js`: `errorCode` -> `qsTrId` text for page, Notice, share sheet (the sheet carries a copy). Unknown codes show a generic line plus the raw `error` in a secondary "Details" label.
- App-level `Notice` rules: show for failures of transfers not currently on screen and not caused by the user; `Notice.Long`; D-Bus call errors always shown.
- Wording examples: `no-answer-from-peer` "%1 did not answer", `not-answered` "Request from %1 expired", `declined-by-peer` "%1 declined", `link-lost` "Connection to %1 was lost", `no-space` "Not enough storage".
- Acceptance: every `errorCode` of 4.4 has an id; grep finds no `transfer.error` shown directly.

### C16. Translation plumbing — Must, S
- Daemon installs a `QTranslator` for the `media-share` catalogue and uses `qtTrId`; C++ client strings move to `qtTrId`; the `.ts` gets proper English plural forms; share sheet strings verified on the device and, if ids show, the catalogue is loaded by the plugin or the sheet (mechanism to be confirmed against transfer-engine sources) [I].
- Acceptance: build with a pseudo-locale `.qm` shows no English and no ids on any page, notification or sheet.

### C17. Share sheet polish — Must (S1, S3), Should (rest), M
- Fix the cancel race; content shares; phase words and percentage; "Sent" confirmation; names instead of ids; optional move from polling to `DBusInterface { signalsEnabled: true }` handlers for `TransferChanged`/`PeerAdded`.
- Acceptance: cancel within 100 ms of the tap leaves no transfer in `mediashare-ctl transfers`; closing the sheet mid-send leaves the ongoing notification.

### C18. First-run hint — Could, S
- One-time `InteractionHintLabel`-style note or a dismissible card on the Nearby page: what the app does, that the device is visible while the app is open, where to change it. Stored in settings (`firstRunDone:b`).

### C19. Keep-alive during transfers — Should, S
- Daemon holds a CPU keep-alive (libkeepalive `BackgroundActivity`) while any transfer is in `transferring` or `finishing` [I: confirm the need with test P-10 first; the rule is no workaround without a known cause].

### C20. Settings clarity — Could, S
- Shared `ReceiveModeBox`; remaining minutes for the 10-minute mode; PIN description and limit; confirmation when disabling a protocol in use; translated protocol state; readable self-test.

## 6. Implementation plan

### 6.1 Work packages and file ownership

No file appears in two packages. New ids are added as `//%` comments by each package; only WP-H edits `media-share.ts`.

| WP | Content | Owns (only this WP edits) | Depends on |
|---|---|---|---|
| WP-0 | Contract: update `docs/dbus-api.md` with 4.4 | `docs/dbus-api.md` | none; first |
| WP-A | C1, C2 | `src/daemon/notifier.{h,cpp}`, new `src/daemon/notificationpolicy.{h,cpp}`, `tests/test_notificationpolicy.cpp` | WP-0 |
| WP-B | C7, C19, wiring of WP-A into the service, history columns | `src/daemon/service.{h,cpp}`, `adaptor.{h,cpp}`, `history.{h,cpp}`, `settings.{h,cpp}`, `src/core/transfersession.{h,cpp}`, `src/transports/**` (phase and error codes), `tests/test_service_transfers.cpp` | WP-0; WP-A's header for the wiring step |
| WP-C | C3 (C++ part), C6 | `ui/src/**` | WP-0 |
| WP-D | C3 (QML part), C4, C5, C15 | `ui/qml/media-share.qml`, new `components/IncomingRequestBanner.qml`, `pages/IncomingRequestPage.qml` (removes `IncomingDialog.qml`), `components/TransferErrors.js` | WP-C |
| WP-E | C8, C9, C11 | `ui/qml/pages/TransferPage.qml`, `ui/qml/cover/CoverPage.qml`, new `components/TransferProgressCard.qml`, `ProgressRing.qml`, `TransferFormat.js` | WP-C (works against the old map with fallbacks until WP-B lands) |
| WP-F | C10, C12, C13, C14, C18, C20 | `NearbyPage.qml`, `SendPage.qml`, `SendTextDialog.qml`, `AddAddressDialog.qml`, `HistoryPage.qml`, `SettingsPage.qml`, `ProtocolPage.qml`, `AboutPage.qml`, new `components/PeerDelegate.qml`, `EmptyState.qml`, `ReceiveModeBox.qml`, `receivemode.js` | WP-C; uses WP-E's card for C10 |
| WP-G | C17 | `ui/share/MediaShareShare.qml`, `share-plugin/**` | WP-0 |
| WP-H | C16 | `ui/translations/**`, `ui/CMakeLists.txt`, `src/daemon/main.cpp`, `src/daemon/CMakeLists.txt` | last pass after each WP; daemon translator can start at once |

Order: WP-0, then A, B, C, G, H in parallel; D and E once C's properties exist; F after E's card. P0 is complete with A + B (wiring, `expiresAt`, `SetUiActive`) + C + D + C10 from F.

### 6.2 Tests

Unit tests (`tests/`, run under the SDK build shell):
- `test_notificationpolicy`: section 3.2 rows, UI-active switch, expiry, missed, withdrawal under 3 s, dedupe, purge.
- `test_service_transfers`: C7 list; additionally "request is announced with a client connected" (regression for A2) and "second request while the first waits is announced".
- `test_transferbook` (client models, C6).
- `TransferFormat.js` and `TransferErrors.js` tests.
- Existing `test_transportmanager`, `test_airdroptransport` stay green.

QML checks: load every page in the SDK target with a stub `client` context object and assert no warnings; stack-preservation tests for C3 and C5; grep gates in CI: no `activate()` outside `showTransfer`/`openSendTo`, no `pageStack.pop(null)`, no `transfer.error` bound to a visible `text`.

On-device checklist (peer: a second phone or computer with LocalSend; AirDrop rows need the add-on and a Mac). Expected results are the pass criteria.

| # | Steps | Expected |
|---|---|---|
| N-1 | App closed, receive "always". Type in Messages. Peer sends 1 file. | Banner with Accept/Decline; Messages keeps focus and keyboard; text intact. |
| N-2 | App in background on the Settings page with the device name being edited. Peer sends. | Same as N-1. Returning to the app: same page, same text, no dialog. |
| N-3 | Display off, screen locked; variants A and B; then with do-not-disturb on. | Per 3.2; note for each variant: display wake, sound, actions on the lock screen. Decides D2. |
| N-4 | App in front on the send page with a picker open; peer sends. | In-app banner; picker still usable; no system banner; Accept starts receiving, banner confirms and closes; picker state kept. |
| N-5 | App in front on a pushed text dialog with text typed; tap the banner body, read, go back. | Request page on top; back returns to the dialog with the text; request still waiting. |
| N-6 | During a phone call, peer sends. | Banner over the call UI, call unaffected; no app switch. |
| N-7 | Do not answer for 60 s. | Request UI closes; "Missed files from X" in the events view; history "Missed"; sender is told (LocalSend: rejected). |
| N-8 | Peer cancels 5 s after sending; and two peers send within 5 s; and the same Mac offer arrives twice. | "X cancelled the request"; two requests "1 of 2"; duplicate shown once. |
| N-9 | Accept from the banner with the app closed, 200 MB. | Ongoing notification with progress, no banners; "Received … from X" at the end; tap per D3. |
| N-10 | As N-9, open the app during the transfer. | Nearby page lists the transfer; tap opens the Transfer page; back returns to Nearby. |
| N-11 | Kill the daemon while a request notification is shown; start it again. | Stale notification removed. |
| N-12 | Share from Gallery, pick a device, close the sheet at 20 %. | Ongoing notification continues; result notification at the end. |
| P-1 | Send 5 files of mixed size over LocalSend. | Percentage, bytes, speed, time remaining after about 3 s, "File 2 of 5"; no flicker in the file list; values change at most twice a second. |
| P-2 | Send to a peer that does not answer. | "Waiting for X to accept", indeterminate; at the peer's limit: "X did not answer", Try again. |
| P-3 | AirDrop send, 25 MiB, to a Mac. | Never "100 %" before delivery; "Sent. Waiting for X to save the files"; then "Sent to X". |
| P-4 | Receive over AirDrop with unknown or estimated size. | "about" wording or bytes only; no time remaining; no full bar before the end. |
| P-5 | Switch the peer's Wi-Fi off mid-transfer. | Within 5 s "Waiting for X…", speed hidden; then "Connection to X was lost"; Try again disabled once the peer left the list. |
| P-6 | Cancel from the pulley; let the remorse run; and undo it once. | Cancel after 5 s; undo keeps the transfer. |
| P-7 | Two transfers at once (send + receive). | Cover and Transfers section stable; each page shows its own transfer. |
| P-8 | Finish a receive of one picture with picture sorting on. | "Received", folder shown, Open works on the moved file. |
| P-9 | Rotate every page during a transfer; largest font size setting. | No overlap or truncated numbers. |
| P-10 | Send 1 GB with the display off for the whole transfer. | Completes; if it stalls, C19 is needed (record the journal). |
| S-1 | Share sheet: tap a device and Cancel at once. | No transfer left in `mediashare-ctl transfers`. |
| S-2 | Share a contact or text from another app. | Sent, or a correct "cannot be sent" message. |
| I-1 | Device language other than English with a pseudo-catalogue. | No English, no ids, correct plurals in app, sheet and notifications. |

### 6.3 Cannot be verified without the device

Lipstick rendering of remote actions (banner, events view, lock screen); display wake and sound for variants A/B and whether the display-on, visibility and feedback hints are honoured for a third-party notification; behaviour during a call; content of `/usr/share/lipstick/notificationcategories/x-nemo.transfer.conf`; D-Bus activation of the sandboxed UI from a notification action; `DockedPanel` with the keyboard open; `ProgressCircle` look and cost; catalogue loading in the share sheet process; suspend behaviour during transfers (P-10); every AirDrop timing; the real frequency of the `pageStack.busy` collision (A5).

### 6.4 Risks

| Risk | Effect | Mitigation |
|---|---|---|
| Lipstick ignores hints of variant B for apps | No lock-screen banner | Keep variant A as fallback; decide by N-3. |
| Remote actions not offered on the lock screen | Accept needs unlock + events view | Acceptable; document; matches Android. |
| UI-active report is wrong (app crashed in front) | Request announced without banner or sound | Daemon clears the flag when the client leaves the bus; policy treats "active" as valid only for a connected client. |
| Sandbox blocks D-Bus activation of `org.mediashare.ui` from lipstick | Body tap does nothing when the app is closed | Test early (N-9 tap); fallback: desktop-file launch with an argument. |
| Notification update load | Battery, events-view jank | 1 per second, whole-percent changes only. |
| ETA jitter on bursty links (AirDrop airtime) | Distrust | Buckets + hysteresis; hide when stalled or estimate. |
| Dedupe hides a real second transfer | Lost request | Key includes names and sizes; only while the first is waiting. |
| Parallel work on `service.cpp` and the AirDrop add-on by others | Merge conflicts | WP-B is the only owner; check file times before starting. |
| Catalogue growth with one `.ts` owner | Bottleneck | Ids defined in code comments; WP-H runs extraction after each merge. |

## 7. Sources

| Source | Used for | Trust |
|---|---|---|
| https://raw.githubusercontent.com/sailfishos/lipstick/master/src/notifications/notificationpreviewpresenter.cpp | When a banner is shown: lock, urgency, progress, `x-nemo-visibility`, display-on and do-not-disturb, foreground-window preview policy | Authoritative (platform source, master; the device's release may differ slightly) |
| https://raw.githubusercontent.com/sailfishos/lipstick/master/src/notifications/notificationfeedbackplayer.cpp | Do-not-disturb (`/lipstick/do_not_disturb`) removes sound and vibration for all urgencies, keeps LED; feedback needs a hint or a sound | Authoritative (source) |
| https://raw.githubusercontent.com/sailfishos/lipstick/master/doc/src/notifications.dox | Hint list, categories directory, priority >= 100 on the lock screen, clickable banner rule, remote action encoding | Authoritative (platform documentation; some items marked "not yet implemented" there) |
| https://raw.githubusercontent.com/sailfishos/lipstick/master/src/notifications/lipsticknotification.h | `x-nemo-progress` (0..1, negative = indeterminate) and other hint names | Authoritative (source) |
| https://raw.githubusercontent.com/sailfishos/nemo-qml-plugin-notifications/master/src/notification.cpp and https://sailfishos.org/develop/docs/nemo-qml-plugin-notifications/qml-nemo-notifications-notification.html | `Notification` API: `progress`, `remoteActions` with `default`, `replacesId` replaces without alerting, urgency, preview fields, `isTransient` | Authoritative (API source and reference) |
| https://sailfishos.org/develop/docs/silica/qml-sailfishsilica-sailfish-silica-notice.html | `Notice` (in-app, `duration`, `anchor`) | Authoritative (Silica reference) |
| https://sailfishos.org/develop/docs/silica/qml-sailfishsilica-sailfish-silica-progressbar.html | `ProgressBar` `indeterminate`, `label`, `valueText` | Authoritative (Silica reference) |
| https://sailfishos.org/develop/docs/silica/ (DockedPanel, ProgressCircle, Dialog, RemorsePopup, ViewPlaceholder, Cover pages) | Building blocks named in section 5 | Authoritative site, but these pages were **not re-read** for this document (the ProgressCircle page failed to load); statements about them are from working knowledge and marked [I] |
| https://docs.sailfishos.org/Develop/Apps/UI/Definition_of_Done/ | "No empty views", recover-from-error actions, translation hooks, theme values only | Authoritative (Sailfish developer documentation) |
| https://forum.sailfishos.org/t/notification-categories-are-gone-in-4-4-0-requesting-full-documentation-for-notification-hints/11304 | Categories changed across releases; feedback and lock-screen priority must be set as hints; documentation is incomplete | Anecdotal (forum; one poster appears to be platform staff) |
| https://forum.sailfishos.org/t/whats-the-difference-between-dnd-and-muted/11436 , https://docs.sailfishos.org/Support/Help_Articles/Ringtones_and_Notifications/ | User-level do-not-disturb description | Forum: anecdotal; help article: authoritative but brief |
| https://sailfishos.org/develop/docs/declarative-transferengine/ and the transfer-engine repository (github.com/sailfishos/transfer-engine) | Share plugin model (method info + share UI QML loaded by the share sheet) | Authoritative; only search summaries were read, details [I] |
| https://support.google.com/android/answer/9286773 | Quick Share: pop-up naming sender and content, Accept/Decline, receiver's screen must be unlocked | Authoritative for Android behaviour (vendor help); no detail on progress visuals |
| https://support.apple.com/102538 and https://support.apple.com/guide/mac-help/mh35868/mac | AirDrop: alert with preview and Accept/Decline; on a Mac in Notification Centre or the AirDrop window | Authoritative for Apple behaviour; sender-side progress wording not documented there (the progress ring is from the 2026-11-12 device tests) |
| https://www.linuxuprising.com/2023/03/send-files-securely-over-local-network.html , https://wiki.archlinux.org/title/LocalSend | LocalSend: accept/reject prompt, per-file options, Quick Save auto-accept | Anecdotal (third-party articles) |
| Repository files cited by path and line; `docs/known-issues.md`, `PLAN.md`, `docs/airdrop-app-smoothness-plan.md`; device test notes of 2026-11-12 | Audit and constraints | Primary |

## Addendum (owner requirement, 2026-11-12): ONE progress view, never stacked pages

Owner: "It should not stack the progress view; it will create multiple pages that look kind of the same."

Verified cause: `ui/qml/pages/IncomingDialog.qml:16` (`acceptDestination: TransferPage.qml`) pushes a new Transfer page on every
Accept, and `ui/qml/media-share.qml:32-34` pushes another on every send start (it only *replaces* when a send page is on the
stack). Nothing checks whether a Transfer page already exists, so two transfers (or a retry) leave two near-identical pages.

Requirements (Must; supersede any conflicting part of C8/C9):
1. There is exactly ONE progress view in the page stack at any time. Starting or accepting a transfer when it already exists
   updates/focuses it (or just adds a card to it); it never pushes a second `TransferPage`.
2. That view lists ALL active transfers as cards (one `TransferProgressCard` each, newest on top), sending and receiving,
   plus finished ones from this session until dismissed. A single transfer is simply a view with one card.
3. Opening a transfer from anywhere (accept, send start, notification tap, cover tap, history entry of a running transfer)
   navigates to that one view and scrolls to the card; use `pageStack.find()` by `objectName` and `pop(existingPage)` /
   `replace` instead of `push` when it is already in the stack.
4. Accepting an incoming request never leaves the Incoming dialog behind and never adds a page: the dialog is replaced by the
   one progress view (or, when accepted from the notification, no page is opened at all).
5. Closing the view returns to the page the user came from (no `pageStack.pop(null)`), and a retry stays inside the same card.
6. Acceptance tests: (a) accept 2 requests in a row -> stack depth increases by at most 1 in total; (b) start a send while a
   receive is in progress -> still one progress view with two cards; (c) retry a failed send -> no new page; (d) after Close the
   stack equals the stack before the first transfer; (e) tapping a progress notification with the view already open raises it
   without a duplicate.

## Addendum 2 (owner requirement, 2026-11-12): requests and progress outside the app

Owner: "use notification or popup view for request notification and progress view; don't show it in the app."

Rule (Must; overrides section 3's in-app banner/page and the Transfer-page parts of section 4 wherever they conflict):
1. An incoming request is shown ONLY as a system notification (heads-up banner with Accept / Decline / file summary) or a
   system-level popup/dialog window of the Media Share daemon; it never pushes a page into the app's navigation and never
   calls `window.activate()`.
2. Progress for a running send or receive is shown ONLY outside the app: an ongoing notification with a progress bar
   (percentage or received-bytes + speed, 'Finishing' state), then a result notification (received / sent / failed / missed),
   and/or a small popup. The in-app Transfer page may remain as an optional detail view the user opens deliberately, but
   nothing is forced into the app.
3. Accepting from the notification starts the transfer without opening the app. Tapping the notification body is the only
   action that may open the app, and it opens the single progress/detail view (see Addendum 1).
4. Needs from the daemon: a notification policy that always publishes (also when a UI client is connected, e.g. the share
   sheet), progress updates throttled to the notification service's limits, and expiry/dedupe handling. Unknown totals are
   shown as received bytes + speed with no percentage.
Open points to settle on the device: how lipstick renders remote actions on the banner and lock screen, and whether a custom
popup window is needed for cases where notifications are suppressed (do-not-disturb).

## Addendum 3 (owner requirement, 2026-11-12): follow Sailfish standards

Owner: "Should follow Sailfish standard for on screen/display popup or notification."
The request pop-up, the progress view and the result notifications must use the standard Sailfish OS mechanisms (Nemo
notifications with the platform's normal categories, hints and remote actions; the platform banner/preview; the transfer
engine's Transfers entries; standard Silica components; lipstick's lock-screen and do-not-disturb behaviour). The wireframe
is the intent; where it differs from what the standard mechanisms render, the standard behaviour wins and the mapping is
documented in docs/ui-reference-research.md. Non-standard windows or lipstick hacks are a last resort and need a written reason.

## Addendum 4 (owner observation, 2026-11-12): sending from the phone

Owner, after sending a photo from the phone to an iPad: "No progress view for Phone -> Device. After that it should go back to
home, not stay on 'Send to Criss's iPad'."
Requirements (Must, for the UI phase):
1. Starting a send (from the app, the share sheet, or the 'Send to' page) hands the transfer to the same progress mechanism as a
   receive (ongoing notification with progress, then a result notification; see Addenda 1-3) and returns the user to where they
   were: the home/Nearby page for the app, the originating app for the share sheet. The 'Send to <device>' page never stays
   on screen after the send has started.
2. A send started by any route (including from outside the UI process) still produces progress and result notifications;
   nothing depends on the UI having started it.
3. Acceptance: pick a device -> the page closes at once to home; a progress notification appears when the receiver accepts
   and updates; on completion one result notification; a failure offers Retry.
Device evidence for the data side: phone -> iPad 74,892 B delivered (accept after 29 s, upload 4 ms, reply 200 within 1 s).

## Integration status (2026-11-12, after the work packages were merged)

Built and unit-tested; nothing was rendered on a screen yet. The owner-run checks are in `docs/ui-device-test-plan.md`.

Done as specified by the addenda (these replace C4, C5 and the page parts of C9/C10):
- No in-app banner and no request page: requests, progress and results are Nemo notifications of the daemon, one per
  transfer, replaced in place. The app never activates or navigates for a request.
- One `TransfersPage` (objectName `transfersPage`), reached only through `window.showTransfers(id)`: notification tap
  (`openTransfer`), cover, the "Transfers" entry on the Nearby page.
- A send returns to the page below the send pages at once; the daemon shows the progress notification from the start
  of the send ("Waiting for X to accept", no pop-up).

Decisions taken at integration:
- A notification tap never closes a page that holds typed text (`hasUnsavedInput` on the text and address dialogs):
  the stack is kept and a notice points to the Transfers page.
- The window no longer pops on `sendStarted`; the send pages close themselves. (The extra pop could close an
  unrelated "Send to" page that was below a share-menu page.)
- Received files are opened through `org.sailfishos.fileservice` (`client.openFile`), allowed in `MediaShare.permission`.
- `firstRunDone:b` is a daemon setting (C18).
- Daemon texts use catalogue ids with an English fallback in the code (C16); one id has one English text, checked by
  `tests/check_translation_ids.py`.

Not done: `protocol.discovering` (the Nearby page falls back to its 10 s search timer); CPU keep-alive C19 (waits for
test 3-14); AirDrop received-file paths are assumed to be `<saveDir>/<name>`; transfer-engine entries; request
variant B (D2 open); `SendText` has no protocol choice.
