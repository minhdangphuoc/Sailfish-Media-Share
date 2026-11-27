# Media Share UI: device test plan

For the build of 2026-11-12 (`build-uideploy/media-share-0.0.1-1.aarch64.rpm`). Run by the owner on the phone.
Nothing in this build was rendered on a screen or shown by lipstick before this plan: every row is a first look.

Marks: **[L]** needs a second device with LocalSend (phone or computer), **[Mac]** needs the Mac, **[iPad]** needs
the iPad (both need the AirDrop add-on running), **[-]** needs the phone only. "Events view" is the notification
list of the home screen. Write the result next to each row; for a failure note the time so the journal can be read
(`journalctl --user -u media-shared` and `journalctl -b | grep -i media-share`).

## 0. Install and first start

| # | Mark | Steps | Expected |
|---|---|---|---|
| 0-1 | [-] | Install the RPM (`pkcon install-local` or `rpm -U`). Stop the old daemon: `systemctl --user stop media-shared` or `pkill media-shared`. | Installs without file conflicts. |
| 0-2 | [-] | Open Media Share from the launcher. | Nearby page. No page is pushed, no dialog. No QML warnings in the journal. |
| 0-3 | [-] | First start on this version. | A text block at the top explains the app, with the button "Got it". After tapping it the block is gone, also after closing and opening the app (setting `firstRunDone`). |
| 0-4 | [-] | An old history exists (the database is migrated at daemon start). Open History. | Old rows are listed with their result; no reason line and no "0 B" for them; new rows can be added. |
| 0-5 | [-] | Set the phone language to one other than English, restart the daemon and the app. | No message ids (`media_share-...`) anywhere: pages, cover, notifications, share sheet. English text is shown where no translation exists. Notification texts in English means the daemon found the catalogue; ids would mean it did not. |

## 1. Incoming request (Addendum 2: outside the app only)

Receive mode "Everyone" unless the row says otherwise. Sender: any peer.

| # | Mark | Steps | Expected |
|---|---|---|---|
| 1-1 | [L] | App closed. Type a text in Messages. The peer sends one file. | Pop-up at the top: "X wants to send you a file", file name and size, Decline and Accept. Messages keeps the keyboard and the text. No app comes to the front. (N-1, D-1) |
| 1-2 | [L] | D-1 details: note how long the pop-up stays, the order and width of the two buttons, whether a long device name or file name is cut, whether an arrow or pull-down shows the actions. | Recorded. Decides whether the wording must be shorter. |
| 1-3 | [L] | App open in the background on Settings with the device name being edited. The peer sends. | Same pop-up. Back in the app: same page, same text, nothing pushed. (N-2) |
| 1-4 | [L] | App in front on each page type in turn: Nearby, the "Send to X" page, a file picker, the text dialog with text typed, Settings, History, Transfers. The peer sends each time. | The pop-up appears over the app each time. The page, the picker selection and the typed text stay. The app does not navigate. The Nearby page shows the entry "Transfers" with "Request from X"; the cover shows "1 request waiting". |
| 1-5 | [L] | Accept from the pop-up with the app closed. | Receiving starts without opening the app. The same notification turns into a progress entry in the events view (section 3). |
| 1-6 | [L] | Decline from the pop-up. | Notification disappears. No result notification. History: "You declined the request from X". Sender is told. |
| 1-7 | [L] | Do not answer for 60 s. | The request notification is replaced, without a new pop-up or sound, by "Missed request from X". History: "Missed request from X". Sender is told (LocalSend: rejected). (N-7) |
| 1-8 | [L] | Let the pop-up disappear, open the events view, press Accept there after about 30 s. | Works as 1-5. |
| 1-9 | [L] | Accept after the 60 s ran out (press Accept on a stale entry if one is still shown, or `mediashare-ctl accept <id>`). | Nothing is received, no crash; the entry is the "Missed" one. Note whether lipstick gives any feedback. |
| 1-10 | [L] | The peer cancels 5 s after sending, before any answer. | The request notification closes. No "missed", no result notification. History shows a cancelled receive. (N-8) |
| 1-11 | [L] x2 or [L]+[Mac] | Two peers send within 5 s. | Two pop-ups one after the other, two entries in the events view, each with its own Accept and Decline; accepting one leaves the other waiting. (N-8, D-10) |
| 1-12 | [Mac] | The same Mac offer arrives twice (seen before with AirDrop). | Announced once. Accept receives once; the twin is declined silently. |
| 1-13 | [L] | Tap the body of the request notification (not a button), app closed. | The app starts and opens the Transfers page with a card for the request and the buttons Decline and Accept. Back goes to Nearby; the request is still waiting. (D-8) |
| 1-14 | [L] | Same tap with the app open on another page (Settings). | The app comes to the front, Transfers page on top of Settings; back returns to Settings. |
| 1-15 | [L] | Same tap while the app shows "Add by IP address" with digits typed on top of a share-menu "Send n files" page that itself is above the Transfers page. | The dialog and its text stay; a notice says the transfer is on the Transfers page. |
| 1-16 | [iPad] | iPad sends a photo (no size offered). | Pop-up without a size (never "0 B"). |
| 1-17 | [L] | Receive mode "While the app is open", app closed, the peer looks for the phone. | Phone is not visible (unchanged behaviour); with the app open it is. |

### Device locked, display off, do-not-disturb (D-2, N-3)

| # | Mark | Steps | Expected / to record |
|---|---|---|---|
| 1-20 | [L] | Display off, no lock code. Peer sends. | Display wakes; pop-up on the lock screen. Record: sound, vibration, whether Accept/Decline can be pressed there. |
| 1-21 | [L] | Display off, lock code set, "show notifications when locked" on, then off. | On: as 1-20, record whether an action asks for the code. Off: nothing on the lock screen; entry in the events view after unlock; "Missed" if it expired. |
| 1-22 | [L] | Do-not-disturb on, display on, then display off. | Pop-up without sound or vibration. Record whether the display wakes (the request uses Critical urgency, which wakes it even in do-not-disturb). This decides variant A or B (owner decision D2). |
| 1-23 | [L] | During a phone call; then with the camera or a video in front. | Call unaffected, no app switch. Record whether the pop-up is shown over camera/video (apps that turn previews off hide it; then only the sound and the events view remain). (N-6, D-11) |
| 1-24 | [-] | `ls /usr/share/lipstick/notificationcategories/`; read `x-nemo.transfer*.conf`. | Record which of `x-nemo.transfer`, `x-nemo.transfer.complete`, `x-nemo.transfer.error` exist and what feedback, icon and priority they set (D-3). |

## 2. Sending and "return to home" (Addendum 4)

| # | Mark | Steps | Expected |
|---|---|---|---|
| 2-1 | [L] | App: tap a device, choose Pictures, select two, accept the picker. | The picker and the "Send to X" page close in one step; the Nearby page is shown. A progress entry "Sending to X" / "Waiting for X to accept" is in the events view at once, without a pop-up or sound. No Transfers page is opened. |
| 2-2 | [L] | Same with Text: type, accept. | Back on Nearby at once; progress entry; receiver gets the message. |
| 2-3 | [L] | Double-tap the accept button of the picker / tap a device twice quickly in the share route. | One transfer only. |
| 2-4 | [L] | Share from Gallery: Media Share in the share menu, tap a device. | The sheet closes at once and Gallery is in front again. Progress and result come as notifications. The Media Share app is not opened. (N-12) |
| 2-5 | [L] | Share sheet: tap a device and close the sheet immediately; also cancel in the sheet before it closes. | Close: the send goes on (notification). Cancel: no transfer left in `mediashare-ctl transfers`. (S-1) |
| 2-6 | [L] | Share a contact, a link and plain text from other apps. | Sent (text as a message, contact as a .vcf), or a clear "cannot be sent" text. (S-2) |
| 2-7 | [L] | Share sheet texts in a non-English language. | No ids; the sheet loads the catalogue itself. (S5, I-1) |
| 2-8 | [L] | `mediashare-ctl send <peer> <file>` with the app closed. | Same progress and result notifications as from the app. |
| 2-9 | [L] | Launch `media-share /path/file.jpg` (or share to the app while it is open on Settings). | "Send 1 file" page on top of the open page; after tapping a device it closes and the page below is shown again. |
| 2-10 | [L] | Send to a device that just left (switch its Wi-Fi off, tap it within a few seconds). | A notice in the app: "The device is no longer reachable" (never silence). With the picker open when the device leaves: notice "X is no longer nearby", nothing is sent. |
| 2-11 | [L] | Peer does not answer the request. | Progress entry stays "Waiting for X to accept" (indeterminate). At the peer's limit: result "Could not send to X" / "X did not answer", with the action "Try again". (P-2) |
| 2-12 | [L] | Peer declines. | Result notification "X declined" with "Try again". Transfers page card says "X declined". |
| 2-13 | [iPad] | Photo to the iPad; accept on the iPad after about 30 s. | Phone is back on Nearby right after the tap; "Waiting for … to accept"; then progress, then "Sent a file to …". |
| 2-14 | [Mac] | 25 MiB to the Mac over AirDrop. | Never "100 %" before delivery; "Sent. Waiting for X to save the files" with an indeterminate bar; then "Sent a file to X". (P-3) |

## 3. Progress and result notifications (D-4 to D-7, D-9)

| # | Mark | Steps | Expected |
|---|---|---|---|
| 3-1 | [L] | Receive 200 MB after Accept, watch the events view. | One entry with a bar; text "45 % · 90.0 MB of 200.0 MB · about 2 min left"; updates about once a second; no pop-up, no sound during the transfer. Record whether the entry can be swiped away while it updates and the CPU use of lipstick (`top`). (N-9, D-4) |
| 3-2 | [iPad] | Receive from the iPad (total unknown). | Indeterminate bar; text with received bytes and speed only, no percentage, no time. At the end "Received a file from X". (P-4, D-5) |
| 3-3 | [Mac] | Receive from the Mac when sizes are estimates. | "about 45 %", no time remaining; the bar is never full before the end. |
| 3-4 | [L] | Let a receive finish. | The same entry becomes "Received a file from X" (or "Received n files"); one pop-up; the bar is gone. (D-6) |
| 3-5 | [L] | Tap the "Received a file" notification (one file). | The file opens in its viewer (Gallery, Documents…). Record what happens for a type without a viewer. The button "Show in Media Share" opens the app on the Transfers page. (D-9, owner decision D3) |
| 3-6 | [L] | Receive three files; tap the result. | App opens on the Transfers page with the card; the card names the save folder. |
| 3-7 | [L] | Send with the app in front on Nearby; let it finish. | "Sent …" entry appears in the events view without a pop-up or sound. With the app closed or in the background: with a pop-up. |
| 3-8 | [L] | Press Cancel on the progress entry. | Transfer stops on both sides; the entry disappears; no result notification; history "cancelled". |
| 3-9 | [L] | Switch the peer's Wi-Fi off mid-transfer. | Within about 5 s the text says "waiting for X…" and the speed is gone; later "Could not receive from X" / "The connection to X was lost". (P-5) |
| 3-10 | [L] | After a failed send press "Try again" on the result notification, peer reachable; then with the peer gone. | Reachable: a new progress entry; the old result is removed. Gone: record what lipstick shows; expected is no new transfer and the old entry gone or unchanged (known gap: no feedback from a notification button). |
| 3-11 | [L] | Request notification shown; `systemctl --user stop media-shared` (or kill it); start it again. | The request entry is removed (at stop, or at the next start after a kill). Result entries of earlier transfers stay. (N-11) |
| 3-12 | [L] | Daemon idle-exited (receive off, app closed, wait over 60 s after a failed send's 10 minutes). Press an old "Try again" or tap an old result. | The daemon or the app is started by D-Bus; a stale id gives no transfer and no crash. Record what is shown. (D-7) |
| 3-13 | [L] | Receive one picture with "Sort pictures" on. | "Received…"; tap opens the moved file in ~/Pictures/MediaShare. (P-8) |
| 3-14 | [L] | Send 1 GB with the display off for the whole transfer. | Completes. If it stalls with the display off, record the journal: a CPU keep-alive is then needed (not built in yet). (P-10) |

## 4. Transfers page (the one optional detail view, Addendum 1)

| # | Mark | Steps | Expected |
|---|---|---|---|
| 4-1 | [L] | Nearby page while a transfer runs or after one finished. | Entry "Transfers" with one line ("Sending to X", "2 transfers in progress", "Recent transfers"). Tap opens the Transfers page; back returns to Nearby. |
| 4-2 | [L] | Accept two requests in a row, start a send meanwhile. | Still one Transfers page with three cards, newest on top. The page stack never has two Transfers pages (tap notifications, the cover and the Nearby entry in any order). |
| 4-3 | [L] | Tap a progress notification while the Transfers page is already open. | The app comes to the front on the same page, scrolled to that card; no second page. |
| 4-4 | [L] | Card while running: 5 files of mixed size. | Percentage (never 100 before the end), "x of y", speed, time remaining after a few seconds, "File 2 of 5 · name". Values change at most about twice a second; the list of files (tap the card) does not flicker. (P-1) |
| 4-5 | [L] | Cancel from the card (button or long-press menu); let the remorse run; undo it once. | Cancelled after 5 s; undo keeps the transfer. Leaving the page does not cancel. (P-6) |
| 4-6 | [L] | Cancel during "finishing" of an AirDrop send [Mac]. | Either it is cancelled or it completes; the card and the notification agree; no "Try again" after the user's own cancel. |
| 4-7 | [L] | Failed send card: "Try again" with the peer nearby, and with the peer gone. | Nearby: the card is replaced by the new transfer in the same list, no new page. Gone: button disabled, line "X is no longer nearby". |
| 4-8 | [L] | Restart the daemon while the app shows a failed card; press "Try again" on an old card if one is still listed. | The list is emptied when the daemon restarts (ids are per run); nothing stale can be retried. If a press gets through: notice "This transfer is no longer available". |
| 4-9 | [L] | Kill the daemon during a transfer with the Transfers page open. | The card turns into a failure ("The Media Share service stopped"); header line "Media Share service is not running"; no endless "Sending". |
| 4-10 | [L] | Finished receive of one file: button "Open". | Opens the file from inside the sandboxed app (file service). If nothing opens, a notice "The file could not be opened" is shown: record it, this is the sandbox check. |
| 4-11 | [L] | "Remove from list" on a finished card; pull-down "Clear finished transfers". | Cards go; running ones stay. |
| 4-12 | [L] | Close and open the app within 10 minutes of a transfer. | Finished transfers of the last 10 minutes are listed again; no failure notice is replayed. |
| 4-13 | [L] | Rotate every page during a transfer; largest font size. | No overlap, no cut numbers. (P-9) |
| 4-14 | [L] | Quick Share receive with a pairing code. | The card shows "Check code …". |

## 5. Cover

| # | Mark | Steps | Expected |
|---|---|---|---|
| 5-1 | [-] | Idle cover. | Number of devices, "devices nearby", protocols or "Receiving off". Actions: refresh; receive on/off. |
| 5-2 | [-] | Receive mode "While the app is open": cover off, then on. Repeat with "Everyone". | Returns to the mode used before; never switches to a wider mode. |
| 5-3 | [L] | One transfer running. | Ring with percentage (or "Waiting"/"Finishing"/received bytes for an unknown total), title line. Cancel action: first tap shows "Tap again to cancel" for 3 s, second tap cancels. The other action opens the Transfers page. |
| 5-4 | [L] | Two transfers (send + receive). | The cover stays on the oldest, "+1 more"; no cancel action. (P-7) |
| 5-5 | [L] | A request waiting. | "1 request waiting". |

## 6. Nearby, send pages, history, settings

| # | Mark | Steps | Expected |
|---|---|---|---|
| 6-1 | [-] | Each empty state: daemon stopped (`mediashare-ctl` / kill), all protocols off, Wi-Fi off, receive off with no devices. | Text, hint and one button per state (Try again, Open settings, Turn on receiving / Search again); the button is under the text, also in landscape. |
| 6-2 | [L] | Device row. | Icon by type, name fades, one badge per protocol (names, not ids), "· limited" for a degraded protocol; long press offers "Send via …" when the device has several protocols. |
| 6-3 | [-] | Receive box: choose "10 minutes". | Header says "Visible for n more minutes" and counts down; after 10 minutes the box shows Off on both the Nearby and the Settings page. |
| 6-4 | [-] | Pull-down order. | Settings, History, Add by IP address, Refresh (Refresh nearest the thumb). |
| 6-5 | [-] | Add by IP: letters, an incomplete address, a valid one with LocalSend off. | Cannot be accepted; with LocalSend off a red line says why. A refused address gives a notice. |
| 6-6 | [L] | "Send to X" page while X disappears. | Red line "X is no longer nearby", rows disabled. |
| 6-7 | [L] | History after a success, a decline, a missed request, a partial failure, a cancel. | Distinct wording for each, a reason line for failures ("The connection was lost"), "a of b" for a partial transfer, "Size unknown" instead of "0 B". Updates by itself when a transfer ends while the page is open. |
| 6-8 | [L] | History: tap a received file row; a row whose file was deleted. | Opens the file; for a deleted file a notice "The file is no longer there". |
| 6-9 | [-] | Settings: PIN longer than 32 characters (paste), save folder that is not valid. | The value jumps back and a notice says it could not be saved. |
| 6-10 | [L] | Switch a protocol off while a transfer uses it. | Remorse "Switching off … and cancelling its transfer". |
| 6-11 | [-] | Protocol page: state text and self-test. | Translated state; pass/fail rows instead of raw keys. |

## 7. Sandbox and activation (D-8)

| # | Mark | Steps | Expected |
|---|---|---|---|
| 7-1 | [-] | App closed: `dbus-send --session --print-reply --dest=org.mediashare.ui /org/mediashare/ui org.mediashare.ui.openTransfers`. | The app starts inside its sandbox (check with `ps`: `sailjail`/`firejail` in the command line) and shows the Transfers page. |
| 7-2 | [-] | Same with the app already open. | No second instance; the open one comes to the front. |
| 7-3 | [-] | Start from the launcher, then tap a notification. | Same instance. If the tap starts a second, broken instance, the service file's `invoker` line differs from what the launcher does: record `ps` output. |
| 7-4 | [-] | `gdbus introspect --session --dest org.sailfishos.fileservice --object-path /`. | The file service exists with `openUrl` (used by 3-5, 4-10 and 6-8). |

## 8. Only if pursued

| # | Mark | Steps | Expected |
|---|---|---|---|
| 8-1 | [-] | D-12: transfer-engine entry (`createDownload`) from the daemon. | Not built. Only if the owner wants transfers listed in Settings > Transfers; check for double notifications. |
| 8-2 | [-] | D-13: a `SystemDialog` window run as `defaultuser` without the `privileged` group. | Not built. Last resort if 1-22 shows that notifications are not enough in do-not-disturb. |

## Owner decisions these tests feed

- D1: may a request be accepted from the lock screen (1-20, 1-21)?
- D2: request urgency: Critical as built (wakes the display in do-not-disturb) or Normal with display-on hint (1-22).
- D3: tap on "Received a file" opens the file as built, or always the app (3-5).
- Whether a CPU keep-alive is needed (3-14).
- Whether "Try again" on a notification needs a follow-up notification when the peer is gone (3-10).
