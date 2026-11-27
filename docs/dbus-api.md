# D-Bus API contract (session bus)

Service `org.mediashare.MediaShare`, object `/org/mediashare/MediaShare`, interface `org.mediashare.MediaShare1`.
The daemon (`media-shared`) implements it; the Silica UI and the share plugin only call it. Both sides must follow this file exactly. If a change is needed, edit this file first and tell the other side.

Types: peer = a{sv} {id:s, name:s, deviceType:s, protocols:as, preferred:s, addresses:as, lastSeen:x}  /* lastSeen and history time: milliseconds since the epoch */
transfer = a{sv} {id:s, direction:s("send"|"receive"), peerId:s, peerName:s, protocol:s, state:s, files:aa{sv}[{name:s,size:x,done:x,state:s,path:s}], totalSize:x, totalDone:x, bytesPerSec:x, code:s, error:s,
    phase:s, stalled:b, totalExact:b, etaSec:x, fileIndex:i, fileCount:i, filesDone:i, createdAt:x, startedAt:x, finishedAt:x, expiresAt:x, errorCode:s, saveDir:s, kind:s("files"|"text"), canRetry:b}  /* second line: added 2026-11-12, see "Transfer map" below */
protocol = a{sv} {id:s, name:s, enabled:b, state:s("disabled"|"unavailable"|"starting"|"running"|"degraded"|"stopping"), reasonCode:s, reasonText:s, experimental:b, canSend:b, canReceive:b}

Methods
- GetPeers() -> aa{sv}
- Send(peerId:s, files:as /*file URLs or paths*/, transportId:s /*"" = preferred*/) -> s /*transferId*/
- SendText(peerId:s, text:s) -> s
- Accept(transferId:s)
- Reject(transferId:s)
- Cancel(transferId:s)
- Retry(transferId:s) -> s /*new transferId*/   /* added 2026-11-12 */
- SetUiActive(active:b)                          /* added 2026-11-12 */
- GetTransfers() -> aa{sv}
- GetHistory(limit:i) -> aa{sv}  /* {id,direction,peerName,protocol,summary,size:x,time:x,result:s, errorCode:s, bytesDone:x, fileCount:i, paths:as} */
- ClearHistory() / RemoveHistory(id:s)
- GetProtocols() -> aa{sv}
- SetProtocolEnabled(id:s, enabled:b)
- RefreshPeers()
- AddPeerByAddress(address:s)
- RunSelfTest(protocolId:s) -> a{sv}
- GetSettings() -> a{sv} {deviceName:s, receiveMode:s("off"|"app"|"10min"|"always"), saveDir:s, sortPictures:b, pin:s, receiveUntil:x /*read-only*/, firstRunDone:b}
- SetSetting(key:s, value:v)

Signals
- PeerAdded(peer), PeerChanged(peer), PeerRemoved(id:s)
- IncomingRequest(transfer)   /* a request started waiting for the user; the daemon always raises the notification itself, the UI must not open anything */
- TransferChanged(transfer)   /* progress and state changes, throttled to <= 4/s per transfer; also sent from a 1 Hz tick when a value changed without new bytes (speed falling, stalled, etaSec) */
- ProtocolChanged(protocol)
- SettingChanged(key:s, value:v)

Notes: Receive mode "app" = listeners run only while a UI client is connected. The daemon exits after 60 s idle when receive mode is "off" or "app" and no UI is connected. The daemon raises a system notification (Nemo notifications, with Accept/Decline actions) for every IncomingRequest, also while UI clients are connected (see "Notifications" below). It never exits while a transfer is unfinished.

Implementation notes (clarifications, added by the daemon author; no change to the contract above)
- transfer.state values: "pending", "awaiting" (incoming, waiting for Accept/Reject), "transferring", "done", "failed", "cancelled", "rejected". File state: "pending", "transferring", "done", "failed". Transfer ids look like "t12" and are only valid while the daemon runs; finished transfers stay in GetTransfers for 10 minutes and are then in GetHistory only. `code` is "" until a transport has a pairing code to show.
- A bus client counts as "UI connected" from its first call to GetPeers, GetTransfers, GetProtocols or RefreshPeers until it leaves the bus. Accept and Reject do not count, so the notification actions do not keep the daemon alive.
- The daemon runs protocols only while a UI client is connected, receiving is wanted, or a transfer is active. `protocol.enabled` is the user's switch; `state` is "disabled" while the switch is on but nothing needs the protocol to run.
- Receive mode "10min" ends 10 minutes after it is set: the daemon sets receiveMode to "off" and emits SettingChanged. It does not survive a daemon restart (becomes "off").
- Errors: org.mediashare.Error.InvalidArgument, .NotFound, .NoRoute (Send to an unknown or unreachable peer).
- SendText sends a small message.txt file. It has no protocol argument: the daemon chooses the protocol (the UI client's sendText() accepts a third argument and ignores it). History `result` is the transfer's final state ("done", "failed", "cancelled", "rejected"). History ids are strings of integers.
- RunSelfTest returns {protocol:s, ok:b, state:s, reasonCode:s, reasonText:s, checks:as}.
- SetSetting accepts strings for deviceName, receiveMode, saveDir (absolute path), pin (max 32 chars), boolean for sortPictures; anything else fails with InvalidArgument. sortPictures moves received images to ~/Pictures/MediaShare.

## Additions of 2026-11-12 (transfer data, notifications)

All additions are additive: no existing field, method or signal changed its name or type. A client that ignores the new fields keeps working.

### Transfer map

`state` keeps its seven values. `phase` is the value to show; it is derived by the daemon and is the same for every surface.

| phase | state | direction | meaning |
|---|---|---|---|
| `connecting` | `pending` | send | started, the peer has not been asked yet |
| `awaiting-peer` | `awaiting` | send | waiting for the other device to accept |
| `awaiting-user` | `awaiting` | receive | waiting for Accept / Reject on this device, until `expiresAt` |
| `transferring` | `transferring` | both | bytes are moving (or `stalled`) |
| `finishing` | `transferring` | both | all bytes are written, the receiver has not confirmed yet (AirDrop: up to about a minute). Never shown as done; no percentage |
| `done` | `done` | both | finished and confirmed |
| `failed` | `failed` | both | see `errorCode` |
| `cancelled` | `cancelled` | both | `errorCode` is `cancelled-by-user` or `cancelled-by-peer` |
| `rejected` | `rejected` | both | send: `declined-by-peer`; receive: `declined-by-user` |
| `missed` | `failed` | receive | nobody answered the request before `expiresAt`; `errorCode` is `not-answered` |

| Field | Type, unit | Meaning |
|---|---|---|
| `phase` | s | table above |
| `stalled` | b | true when `phase` is `transferring` and no byte moved for 5 s; back to false with the next byte |
| `totalExact` | b | false when `totalSize` is 0 (unknown) or an estimate (AirDrop receive without offered sizes: compressed archive bytes). True again in `done`, where `totalSize` is the real size |
| `totalSize` | x, bytes | 0 = unknown. For an unknown total the final map (`done`) carries the real number of bytes received |
| `bytesPerSec` | x, bytes/s | smoothed (moving average over 1 s samples, alpha 0.3); 0 when stalled or not `transferring` |
| `etaSec` | x, seconds | time remaining; -1 when it must not be shown (not `transferring`, stalled, total unknown or not exact, less than 3 s of data, or less than 1 MiB and less than 2 % done) |
| `fileIndex` | i | 0-based index of the file in transfer; -1 before the first byte and after the end |
| `fileCount` | i | number of files |
| `filesDone` | i | number of complete files |
| `createdAt` | x, ms since epoch | when the daemon first saw the transfer |
| `startedAt` | x, ms since epoch | when `transferring` began; 0 before |
| `finishedAt` | x, ms since epoch | when a final state was reached; 0 before |
| `expiresAt` | x, ms since epoch | end of the accept window (60 s) while `awaiting-user`; 0 in every other phase |
| `errorCode` | s | "" unless `phase` is `failed`, `cancelled`, `rejected` or `missed`. Values: `not-answered`, `no-answer-from-peer`, `declined-by-peer`, `declined-by-user`, `cancelled-by-peer`, `cancelled-by-user`, `link-lost`, `peer-unreachable`, `peer-busy`, `pin-required`, `no-space`, `write-failed`, `file-unreadable`, `checksum`, `service-stopped`, `unknown`. A client must treat a code it does not know like `unknown` |
| `error` | s | as before: English detail text from the transport, for a "Details" row only |
| `saveDir` | s, absolute path | receive: the folder the files are saved to; send: "" |
| `files[].path` | s, absolute path | receive: set when that file is complete and still exists (after picture sorting it is the moved file); otherwise "". send: "" |
| `code` | s | pairing code to compare with the other device (Quick Share), "" when there is none |
| `kind` | s | `text` for a transfer started with SendText, else `files` |
| `canRetry` | b | true for a send that ended `failed`, `rejected` or `cancelled` by the peer and whose input is still known to the daemon: Retry(id) is expected to work |

- A finished transfer keeps its last map in GetTransfers for 10 minutes, also after the transport dropped the session (it no longer turns into "cancelled" with no files).
- Percentage for display: `totalDone * 100 / totalSize`, capped at 99 while `phase` is `transferring`; none in `finishing` and none when `totalSize` is 0.

### Methods

- `Retry(transferId:s) -> s`: sends the files (or the text) of a finished, unsuccessful send again to the same peer over the same protocol and returns the new transfer id. The old transfer stays in GetTransfers with `canRetry` false; its result notification is closed. Errors: NotFound (unknown id, a receive, an unfinished or successful transfer, or already retried), NoRoute (the peer is no longer reachable), InvalidArgument (a file no longer exists).
- `SetUiActive(active:b)`: the UI reports that its window is the foreground application (true) or not (false). Optional. The only effect: while a UI is active the "Sent" result notification is published without the pop-up and sound (the entry in the events view is still created). Requests, progress, "Received", failures and "Missed" are published the same way whether a UI is active or not. The flag is per bus client and is cleared when the client leaves the bus. It does not count as "UI connected".

### History rows

- `result`: the final state as before, plus `missed` for a request nobody answered (state `failed`, `errorCode` `not-answered`).
- `errorCode:s` as in the transfer map ("" for `done` and for rows written by older versions), `bytesDone:x` bytes moved, `fileCount:i` (0 for rows written by older versions), `paths:as` absolute paths of the received files that were complete (empty for sends).

### Settings

- `receiveUntil:x` (read-only, ms since epoch): end of the 10-minute receive mode, 0 in every other mode. SettingChanged("receiveUntil", x) is emitted when it changes. SetSetting rejects the key.
- `firstRunDone:b` (default false): the UI sets it to true when the user closed its first-use explanation. The daemon only stores it. SetSetting accepts a boolean only.

### Notifications (daemon side, for information)

One system notification per transfer id for its whole life, replaced in place:

1. Request (`awaiting-user`): always published. Actions `decline` -> Reject(id), `accept` -> Accept(id) on this interface; `default` (tap) -> service `org.mediashare.ui`, path `/org/mediashare/ui`, interface `org.mediashare.ui`, method `openTransfer(id:s)`.
2. Progress (send from its start; receive after Accept): same notification with a progress value (indeterminate while waiting for the peer, for an unknown total and in `finishing`), no pop-up, at most one update per second. Actions `cancel` -> Cancel(id), `default` -> `openTransfer(id)`.
3. Result, once: Received / Sent / Failed / Declined (by the peer) / Missed. `default`: one received file -> `org.sailfishos.fileservice` `/` `org.sailfishos.fileservice` `openUrl(file URL)`; otherwise `openTransfer(id)`. A failed send has the action `retry` -> Retry(id).
4. No result notification (the notification is closed) when the user declined, when the user cancelled, and when the sender withdrew a request before it was answered.

The UI service must therefore implement `openTransfer(id:s)`; the id may belong to a transfer in any phase, or to one the daemon no longer knows.

### Texts

The daemon's notification texts (and the "%n files" history summary) use ids of the app's id-based catalogue (`media_share-no-*`, `ui/translations/media-share.ts`). The daemon loads `/usr/share/media-share/translations/media-share[-<locale>].qm` at start; when the catalogue or an id is missing, the English text in the code is used, never the id. `tests/check_translation_ids.py` (run by ctest) fails when one id has two English texts in the sources or is missing from the catalogue.

### UI client (for information)

- `client.openFile(path)` opens a received file through `org.sailfishos.fileservice` `openUrl` (session bus; the sandbox profile `MediaShare.permission` allows the call) and falls back to the desktop URL handler; a failure is reported as `failed("OpenFile", ...)`.
- Starting a send never opens a page: the send pages close themselves and the daemon's progress notification (published from the start of the send, without a pop-up) is the feedback.
- `openTransfer(id)` / `openTransfers()` go to the one transfers page. If that page is below a page that holds typed text (`hasUnsavedInput`), the stack is kept and a notice says where the transfer is.
