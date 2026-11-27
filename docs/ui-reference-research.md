# Media Share: how Sailfish OS shows requests and progress outside the app

Status: research, 2026-11-12. No source was changed. Companion to `docs/ui-polish-request.md` (its two addenda are the requirement this document answers).

Rule applied (owner): use the **standard** Sailfish mechanisms (Nemo notifications with their normal hints and remote actions, the platform preview pop-up, the events view, the transfer engine, Silica components, lipstick's own lock-screen and do-not-disturb behaviour). A custom window is a last resort and is described only as such (section 7).

Evidence marks:

- **[S]** read in a local source tree under `/home/minhdang/Work` (path:line given).
- **[T]** read in the SDK target `~/SailfishOS/mersdk/targets/SailfishOS-5.1.0.11-aarch64.default` (the files that are installed on a 5.1 device).
- **[U]** read in the public upstream source (github.com/sailfishos, `master`, fetched 2026-11-12). The lipstick core and the transfer engine daemon are not in the local trees. The device runs a release build, so line numbers and small details may differ.
- **[I]** inferred. **[D]** can only be confirmed on the device.

Short names: `L/` = `ui-lipstick-jolla-home/`, `V/` = `ui-voicecall-ui-jolla/`, `SI/` = `ui-sailfish-silica/`, `SET/` = `ui-jolla-settings/`, `CAL/` = `ui-jolla-calendar/`, `TGT/` = the SDK target root, `lipstick:` and `transfer-engine:` = upstream repositories.

## 1. Summary

**Can the request be a pop-up over other apps, and the progress be outside the app? Yes, with the standard notification system, but not exactly as drawn.**

1. **Request.** A Nemo notification with remote actions is shown by lipstick as its "pop-up" preview on top of any app, without opening Media Share and without taking focus. This is what the daemon already publishes (`src/daemon/notifier.cpp:31-44`), except that today it is skipped whenever a client is connected (`service.cpp:674`).
2. **What the pop-up really looks like.** It is one line at the top of the screen (bold summary, then the body) with a small arrow. **Accept and Decline are not visible until the user taps the arrow**; the expanded pop-up then shows the full text and the buttons and stays as long as it is expanded. Unexpanded, it leaves after about 5 seconds and the request stays in the events view, where the same buttons are again behind an expand arrow. [S]
3. **Progress.** Lipstick never shows a pop-up for a notification that carries a progress value. Progress appears as a progress bar inside the notification's entry in the events view (determinate, or indeterminate when the value is negative). The "same pop-up turns into a progress view" step therefore becomes "the same notification entry turns into a progress entry" (same notification id). [S][U]
4. **Cancel and Hide.** Cancel is a remote action button on that entry (behind the expand arrow). Hide needs nothing: the progress is never on screen unless the user opens the events view.
5. **Result.** One notification with a preview pop-up: tap = default action (open the file or the app), extra buttons (Retry, Show) behind the arrow. [S][U]
6. **Tap to expand back.** There is no pop-up to return to. The standard equivalent is the notification's `default` remote action: a D-Bus call that starts or raises Media Share on its single transfers page. [S]
7. **Lock screen and do-not-disturb** follow lipstick: on the lock screen only Critical (or display-on, or public) notifications are previewed; an action pressed while the device is locked runs after unlock; do-not-disturb removes sound and vibration, not the pop-up. [S][U]
8. **Transfer engine.** A daemon can register received files with `org.nemo.transferengine` (`createDownload`, `startTransfer`, `updateTransferProgress`, `finishTransfer`) exactly as the Bluetooth receiver does. That gives entries in Settings > Transfers and the engine's own progress and result notifications. It is per file, has fixed wording, and has no D-Bus call for sends. It cannot be combined with the daemon's own progress notification without showing everything twice. [S][T][U]
9. **A third-party daemon cannot** publish a notification the user cannot swipe away (needs the `privileged` group) and cannot add anything to the status bar or the lock screen. [U]
10. **The wireframe's exact pop-up** (buttons always visible, stays until answered, turns into a progress card) exists on Sailfish only as a system dialog window (`Sailfish.Lipstick` `SystemDialog`), which the platform uses for the Bluetooth "Receive the following file from X?" question. It is modal, takes focus, is a private module, and needs a separate helper process. It is not recommended; see section 7.

Recommended: notifications for all four steps (section 5), with the deviations from the wireframe listed in section 4.

## 2. Wireframe step to Sailfish mechanism

| Step (wireframe) | Standard mechanism | What the user sees on a device | Differences from the wireframe |
|---|---|---|---|
| 1. Request pop-up, Decline / Accept, file summary, "+1 more request" | Nemo notification, `urgency` Critical, preview summary and body, remote actions `accept`, `decline`, `default` | One-line pop-up at the top over the current app for about 5 s: "**Pixel 8 wants to send 3 files** IMG_1.jpg, IMG_2.jpg and 1 more · 12.4 MB" with an arrow. Arrow: pop-up grows, shows app name, summary, body (several lines) and the two buttons; stays until used or tapped outside. Tap on the pop-up: `default`. Afterwards an entry in the events view under "Media Share" with the same buttons behind its arrow. | Buttons need one tap on the arrow first. Pop-up leaves after about 5 s. No "+1 more": each request is its own notification; pop-ups are shown one after another; the events view groups them under the app name. |
| 2. Same pop-up becomes progress (bytes/percent, or bytes + speed), Cancel, Hide | The same notification id republished with `x-nemo-progress` (0..1, or negative for unknown total), body text with numbers, remote action `cancel` | No pop-up. Events view entry "Receiving from Pixel 8" with a progress bar (moving stripes when the total is unknown) and body "45 % · 5.6 of 12.4 MB" or "5.6 MB · 2.1 MB/s". Cancel behind the arrow. | No on-screen progress card. Nothing to hide. Percent and bytes are body text; the bar has no label. |
| 3. Hidden or new request: progress moves into an ongoing notification with Cancel; tap expands back | Already the state of step 2. Tap on the entry = `default` remote action = `org.mediashare.ui` `openTransfer(id)` | Tap opens Media Share on its one transfers page, scrolled to that transfer. | "Expands back" opens the app page, not a pop-up. The entry can be swiped away only when updates stop for 60 s; while updates arrive lipstick keeps it. |
| 4. One result notification (Open / Retry) | Same id republished without the progress hint, Normal urgency (failure: Critical), preview text set | Pop-up "**Received 3 files from Pixel 8**"; tap opens the file (one file) or the app. Buttons behind the arrow: "Show in Media Share", or "Try again" for a failed send. Entry stays in the events view. | Only one action is reachable with a single tap (the default); the others need the arrow. |

## 3. Evidence

### 3.1 The notification pop-up (step 1)

| Finding | Evidence | Mark |
|---|---|---|
| The preview is a lipstick-internal window (category `notification`), created by lipstick itself from `NotificationPreview.qml` | `lipstick:src/notifications/notificationpreviewpresenter.cpp:174-190`; `L/qml/notifications/NotificationPreview.qml:18` (`SystemWindow`); `L/qml/compositor.qml:1690,1744-1748` | U, S |
| The window never takes touch focus from the app | `L/qml/compositor.qml:1779` (`focusOnTouch = ... && !isNotificationWindow`) | S |
| Two looks: "pop-up" when the notification has any remote action or both a preview summary and a preview body, otherwise a thin status-bar "banner" | `NotificationPreview.qml:613-620` | S |
| The pop-up starts collapsed to one line (`Theme.itemSizeExtraSmall` high): summary in bold, first line of the body, an arrow icon | `NotificationPreview.qml:214-216, 313-373, 280-311`; `expanded` reset to false on every show `:739-743` | S |
| Buttons exist only in the expanded state; they are `SecondaryButton`s made from every remote action whose name is not `default` or `app`, labelled with `displayName` | `NotificationPreview.qml:214-216, 446-463`; `L/qml/notifications/NotificationActionRow.qml:19-31, 125-153` | S |
| More than two buttons use the tiny width on a phone; if they do not fit in a row they stack in one column | `NotificationActionRow.qml:119, 128-131` | S |
| Tap on the pop-up runs `default` if present, else just closes it | `NotificationPreview.qml:233-241` | S |
| Display time: 5 s by default; `expireTimeout` > 0 is clamped to 1..5 s; long text scrolls first (2 s pause, 120 px/s, 7 s cap, then 2-3 s); the timer is paused while the pop-up is expanded or being swiped | `NotificationPreview.qml:622-647, 560-582, 857-919` | S |
| Staying for 24 h exists only behind a developer dconf key (`/desktop/lipstick-jolla-home/allow_permanent_notification_preview`), default off. Not a product option | `NotificationPreview.qml:624-626`; `L/components/Notifications.qml:30-35` | S |
| Swipe sideways removes the pop-up; tap outside an expanded pop-up closes it; display off closes it | `NotificationPreview.qml:227-231, 130-142, 168-171` | S |
| One preview at a time; others wait in a queue | `lipstick:...notificationpreviewpresenter.cpp:89-155`; `NotificationPreview.qml:552-557, 662-668` | U, S |
| When a preview is shown: not for restored notifications, not for Low urgency (unless transient), not without preview text, **never with a progress hint** | `lipstick:...notificationpreviewpresenter.cpp:192-202` | U |
| Lock screen: only Critical or `x-nemo-display-on`, or `x-nemo-visibility=public`; with a device lock code also the user's "show notifications" setting | same file `:204-229` | U |
| The app in front can switch previews off with the window property `NOTIFICATION_PREVIEWS_DISABLED` | same file `:230-238` | U |
| Display wake: Critical always (also in do-not-disturb); `x-nemo-display-on` only outside do-not-disturb; 6 s | same file `:44-45, 254-266` | U |
| Do-not-disturb (`/lipstick/do_not_disturb`): no sound, no vibration, LED allowed. The preview itself is not suppressed | `lipstick:src/notifications/notificationfeedbackplayer.cpp` about `:54-92`; `L/qml/statusarea/DoNotDisturbIndicator.qml:15-20` | U, S |
| An action pressed while the device is locked is stored, lipstick asks for unlock, and the action runs after unlock; it is dropped if the lock code entry is closed | `NotificationPreview.qml:108-123, 150-166` | S |
| No preview at all in lock-out states | `NotificationPreview.qml:584-593` | S |
| Republishing an existing notification (same id) queues its preview and feedback again, unless it has a progress hint | `lipstick:...notificationpreviewpresenter.cpp:66-69, 140-155`; `lipstick:src/notifications/notificationmanager.cpp:950-954` | U |
| Preview summary and body default to summary and body; set them to empty strings to publish silently | `lipstick:...notificationmanager.cpp:553-560`; used by `sailfish-dev-extension/device-agent/core/indicator.cpp:154-169` | U, S |
| `expireTimeout` > 0 also **closes the notification** that long after its preview was shown | `lipstick:...notificationmanager.cpp:662-688` | U |
| Hint names: `x-nemo-preview-summary`, `x-nemo-preview-body`, `x-nemo-priority`, `x-nemo-feedback`, `x-nemo-display-on`, `x-nemo-visibility`, `x-nemo-progress`, `x-nemo-user-removable`, `x-nemo-remote-action-<name>`, `suppress-sound`, `sound-name` | `lipstick:src/notifications/lipsticknotification.cpp:32-57` | U |
| Privilege: the only thing refused to a non-privileged sender is a non-removable notification (`x-nemo-user-removable=false`). "Privileged" = process group `privileged` or owner root | `lipstick:...notificationmanager.cpp:72-84, 500-516` | U |
| Remote actions are plain D-Bus calls made by lipstick; if the service belongs to a launcher entry the call goes through the permission/launch queue, else it is sent directly (D-Bus activation applies) | `L/components/launchmanager.cpp:164-213`; `L/qml/compositor.qml:650-656` | S |
| Events view entry: body up to 5 lines (25 expanded), buttons only when expanded, no expansion in the lock-screen events list, tap = `default` | `L/qml/notifications/NotificationStandardGroupMember.qml:25-27, 34, 119-153, 214-221`; `NotificationStandardGroupItem.qml:122` | S |

### 3.2 Windows above other apps (voice call, Bluetooth, alarms)

| Finding | Evidence | Mark |
|---|---|---|
| The incoming-call screen is a second window of the phone app, not a lipstick-internal item. It is a `SystemDialogWindow` with `category: SystemDialogWindow.Call`, shown with `showFullScreen()` and `raise()` | `V/qml/calling/CallDialog.qml:7-11, 33-38` | S |
| `SystemDialogWindow` is a `QQuickWindow` that sets the Wayland window properties `CATEGORY` = `dialog`, `alarm` or `call` and `USE_DIALOG_BACKGROUND` | `L/components/systemdialogwindow.cpp:76-92`; registered in `Sailfish.Lipstick 1.0`, `L/components/plugin.cpp:123`, `L/components/qmldir` | S |
| The compositor sorts windows by that category: `dialog` goes to the dialog layer, `alarm` and `call` to the alarm layer (above the lock screen), everything else to the app layer. The QML checks no privilege for these categories | `L/qml/compositor.qml:1689-1693, 1741-1757, 1823-1836` | S |
| Upstream lipstick reads the category from the surface's window properties, no privilege test there either | `lipstick:src/compositor/lipstickcompositor.cpp:478-480` | U |
| The dialog layer is held back while the device is locked with a lock code; the window is queued and shown after unlock. The alarm layer is not | `L/qml/compositor.qml:1277-1296, 42-47, 530-551`; `L/qml/layers/StackLayer.qml:72-83, 114-123, 292-296` | S |
| A system dialog is modal: dimmed background over the whole screen, a tap outside dismisses it, it becomes the focused window | `L/components/SystemDialogLayout.qml:23-36`; `L/qml/layers/DialogLayer.qml:21-37`; `compositor.qml:1779, 1824` | S |
| **Platform precedent for an incoming file:** Bluetooth asks "Receive the following file from %1?" with No / Yes in a `SystemDialog`, from a small separate program (`lipstick-obex-ui`, D-Bus activated) | `L/bluetooth/obex/IncomingFileConfirmationWindow.qml:14-104`; `L/bluetooth/obex/main.qml:19-33, 62-70`; `L/bluetooth/obex/com.jolla.obex.service` | S |
| Bluetooth accepts without asking when the device is trusted or sent another file a moment ago | `L/components/bluetoothobexsystemagent.cpp:71-76` | S |
| Every platform program that shows such dialogs is installed set-group-id `privileged`; the phone app has the `Privileged` permission | `L/rpm/lipstick-jolla-home-qt5.spec:187-191`; `V/data/voicecall-ui.desktop:12-13` | S |
| `Sailfish.Lipstick` is installed on every device (package `lipstick-jolla-home-qt5-components`) and in the SDK target, but it is not a documented public API | spec `:121, 227-228`; `TGT/usr/lib64/qt5/qml/Sailfish/Lipstick/` | S, T |
| The generic prompt service `com.jolla.windowprompt` only offers fixed prompts (info window, permissions, terms, storage). No general "question with two buttons" call | `L/windowprompt/com.jolla.windowprompt.xml` | S |
| Silica `Notice` and `DockedPanel` are drawn inside the app's own window; they cannot appear over another app | `SI/components/src/notice.cpp:92-100, 201`; `SI/components/DockedPanel.qml:43-48` | S |

Whether a program **without** the `privileged` group gets its `dialog` window placed in the dialog layer is not shown by any source read here: nothing forbids it, and every existing user is privileged. [I][D]

### 3.3 Progress outside the app (step 2 and 3)

**Notification with a progress value**

| Finding | Evidence | Mark |
|---|---|---|
| `Notification::progress` (API) = hint `x-nemo-progress`, 0..1, negative = indeterminate (`Notification.ProgressIndeterminate` = -1) | `TGT/usr/include/nemonotifications-qt5/notification.h:73, 89`; `lipstick:...lipsticknotification.h:134-135` | T, U |
| The events view draws a Silica `ProgressBar` in the entry: `value` = progress, `indeterminate` when progress < 0; fades out when the hint is removed | `L/qml/notifications/NotificationStandardGroupMember.qml:35-36, 156-188` | S |
| No preview and no sound or vibration on a notification with progress | `lipstick:...notificationpreviewpresenter.cpp:200-202`; `...notificationfeedbackplayer.cpp` about `:59-60` | U |
| A progress notification cannot be swiped away for 60 s after each update, even from a non-privileged sender | `lipstick:...lipsticknotification.cpp:365-372, 469-483` | U |
| Lipstick collects changes and reports them to its models once per second | `lipstick:...notificationmanager.cpp:70, 307-309, 947-949` | U |
| The transfer engine itself republishes only when the whole percent changes | `transfer-engine:src/transferengine.cpp:1134-1143` | U |

**Transfer engine**

| Finding | Evidence | Mark |
|---|---|---|
| D-Bus API `org.nemo.transferengine` at `/org/nemo/transferengine`: `createDownload(displayName, applicationIcon, serviceIcon, filePath, mimeType, expectedFileSize, callback[service, path, interface], cancelMethod, restartMethod) -> id`, `createSync(...)`, `startTransfer(id)`, `updateTransferProgress(id, double)`, `finishTransfer(id, status, reason)`, `cancelTransfer`, `restartTransfer`, `clearTransfer(s)`, `transfers()`, `activeTransfers()`, `enableNotifications(bool)` | `TGT/usr/include/TransferEngine-qt5/transferengineinterface.h:40-134`; C++ wrapper `transferengineclient.h` (`createDownloadEvent`, `createSyncEvent`, `CallbackInterface`) | T |
| Status and type values: NotStarted, TransferStarted, TransferCanceled, TransferFinished, TransferInterrupted; Upload, Download, Sync | `TGT/usr/include/TransferEngine-qt5/transfertypes.h` | T |
| A session program can use it: the Bluetooth receiver does, with its own D-Bus object for the cancel callback | `L/bluetooth/obex/obextransfermanager.cpp:24-26, 78-86, 293-303, 374-384`; `transferenginetransferadaptor.h` | S |
| Its sequence: `createDownload` before asking the user, `startTransfer` + progress -1 when data starts, fraction `transferred / size` only when the size is known, `finishTransfer(Finished or Interrupted)` | `obextransfermanager.cpp:82-86, 107-113, 117-140, 148-153` | S |
| One entry per **file** (path, MIME type, expected size). No peer name field is displayed; `displayName` is stored but the list shows the file name, status, size, date, service icon | `transfer-engine:src/transferengine.cpp:857-890`; `TGT/usr/lib64/qt5/qml/Sailfish/TransferEngine/TransfersPage.qml:222-270` | U, T |
| The list (Settings > Transfers): progress bar while started, indeterminate when progress is outside 0..1; tap on a finished entry opens the file; otherwise the context menu: Stop (calls the cancel callback), Restart, Remove from history | `TransfersPage.qml:238-254, 290-322, 336-369`; reached by `SET/src/settings.qml:72-74` | T, S |
| The engine publishes its own notifications for uploads and downloads: while running, Low urgency (no pop-up), summary = file name, body "File downloading", progress hint, action "Cancel"; finished: pop-up "File downloaded", tap opens the file through `org.sailfishos.fileservice` `openUrl`, action "Show transfers"; failed: Critical "Download failed"; cancelled: notification removed. App name "Transfers", icon `icon-lock-transfer`, categories `transfer`, `transfer.complete`, `transfer.error` | `transfer-engine:src/transferengine.cpp:51-55, 242-430` | U |
| These notifications cannot be switched off for one transfer (only globally with `enableNotifications`) | same file `:250-252, 1238-1247` | U |
| `updateTransferProgress` does nothing for Sync entries, so a Sync entry never shows progress | same file `:1118-1126` | U |
| There is no D-Bus call that creates an Upload entry. Uploads come only from a transfer plugin (`MediaTransferInterface` with `start()`, `cancel()`, `setProgress()`, `setStatus()`) loaded into the engine | `transferengineinterface.h:127-134`; `TGT/usr/include/TransferEngine-qt5/mediatransferinterface.h:48-67`, `transferplugininterface.h:35-37` | T |
| Entries with no activity for 3 minutes are treated as expired | `transfer-engine:src/transferengine.cpp:48-49, 125-141` | U |

**Other surfaces.** The app cover (only while the app runs; `ui/qml/cover/CoverPage.qml`). No public way for a third party to add a status-bar or lock-screen item: those are lipstick-internal QML (`L/qml/statusarea/`, `L/qml/lockscreen/`). [S]

### 3.4 Opening the app from a notification (step 3)

| Finding | Evidence | Mark |
|---|---|---|
| Convention: remote action `default` (tap) and optionally `app` (group header), each a D-Bus method on the app's own service | `V/qml/main.qml:494-511` | S |
| The app exposes a `DBusAdaptor` with one method per target page; a D-Bus `.service` file starts the app when it is not running; the desktop file names the same service (`X-Maemo-Service`, `X-Maemo-Method`) | `SET/src/settings.qml:63-74, 148-172`; `SET/src/com.jolla.settings.service`; `SET/src/jolla-settings.desktop`; `CAL/application/DbusInvoker.qml:6-9`; `CAL/application/data/jolla-calendar.desktop:10-12` | S |
| Media Share already has the service file and a `UiService` object | `ui/data/org.mediashare.ui.service`; `ui/src/uiservice.cpp:14-15` | S |
| Its service file starts the app with `invoker` directly, while the desktop file starts it inside the sandbox (`sailjail -p media-share.desktop`). A start from a notification may therefore run outside the sandbox or not start | `ui/data/org.mediashare.ui.service`; `ui/data/media-share.desktop` | S, D |
| Keeping the user's pages: Calendar pushes on top of whatever is open, or only updates the page when the wanted page is already current. It never pops to the root for this | `CAL/application/DbusInvoker.qml:15-31, 52-60` | S |
| Opposite convention: Settings, Clock and Notes pop to the first page and push the target, explicitly to avoid the same page twice | `SET/src/settings.qml:22-35`; `ui-jolla-clock/clock.qml:50-54`; `ui-jolla-notes/notes.qml:38-41` | S |
| Settings refuses to change pages while the current page blocks back navigation and tells the user with a transient notification | `SET/src/settings.qml:25-29, 48-59` | S |
| Activation after a D-Bus call: call `activate()`; Calendar retries for up to a second until the app is active | `CAL/application/calendar.qml:35-50` | S |

### 3.5 One view, no duplicates (step "single view")

| Finding | Evidence | Mark |
|---|---|---|
| `pageStack.find(function(page) { return page.objectName === "..." })`, then `pageStack.pop(page, PageStackAction.Immediate)` | `CAL/application/DbusInvoker.qml:40-48`; API in `SI/components/PageStack.qml:228, 1590` | S |
| "If the current page is already that page, set its properties instead of pushing" | `CAL/application/DbusInvoker.qml:22-29, 53-58` | S |
| `replace` and `replaceAbove(existingPage, page)` replace instead of stacking | `SI/components/PageStack.qml:1616-1630`; `ui-jolla-notes/pages/NotePage.qml:250` | S |
| Return to where the user came from: `pageStack.pop(pageStack.previousPage(thisPage))`, or pass `acceptDestination: pageStack.previousPage(page)` | `ui-jolla-settings-system/developermode/DisclaimerDialog.qml:123-133`; `ui-sailfish-components-pickers/src/FolderPickerDialog.qml:44`, `MultiContentPickerDialog.qml:74` | S |
| Do not push while a transition runs: check `pageStack.busy`, act when it clears | `ui-jolla-settings-system/plugin/DeviceLockQuery.qml:74, 157`; `SI/components/PageStack.qml:325` (`completeAnimation()`) | S |

## 4. What a third-party daemon (media-shared, user `defaultuser`) can and cannot do

| Wanted | Possible? | How / why not |
|---|---|---|
| Pop-up over any app without opening Media Share | Yes | Notification with preview text; lipstick shows it. [S][U] |
| Accept / Decline on that pop-up | Yes, one tap away | Remote actions; shown after the arrow is tapped. Not changeable from outside lipstick. [S] |
| Pop-up that stays until answered | No | 5 s maximum unless expanded. [S] |
| Buttons visible at once | No | The pop-up always opens collapsed. [S] |
| Wake the display, show on the lock screen | Yes | `urgency` Critical (works also in do-not-disturb), or Normal + `x-nemo-display-on` + `x-nemo-visibility=public` (respects do-not-disturb). No privilege test on these hints in upstream source. [U][D] |
| Sound and vibration | Yes, as lipstick allows | `x-nemo-feedback` hint or the category file's value; `soundName: "message-new-instant"`; silent in do-not-disturb. [U][D] |
| Progress bar outside the app | Yes | `x-nemo-progress` on the notification; events view only. [S][U] |
| Progress pop-up, or pop-up that changes into progress | No | Progress notifications are never previewed. [U] |
| Notification the user cannot swipe away | No (not needed) | Needs `privileged`; a progress notification is protected for 60 s after each update anyway. [U] |
| Cancel from outside the app | Yes | Remote action `cancel` -> `org.mediashare.MediaShare1.Cancel(id)` (`src/daemon/adaptor.h:28`). [S] |
| Entries in Settings > Transfers for received files | Yes | `createDownload` etc., like Bluetooth. Per file, engine wording, engine notifications. [S][U] |
| Entries in Settings > Transfers for sent files | Not over D-Bus | Needs a transfer plugin inside the engine. [T] |
| Tap opens the app on a page | Yes | `default` remote action -> `org.mediashare.ui` method. [S] |
| Status-bar indicator, lock-screen widget | No | Lipstick-internal. [S] |
| Own always-visible pop-up window | Only with the private `SystemDialog` module, modal | Section 7. [S][I][D] |

## 5. Recommended implementation (standard path)

One notification per transfer, kept for the whole life of the transfer (request -> progress -> result) by republishing the same `Notification` object (same id). App name "Media Share" so the events view groups all of them. No in-app page is pushed and `window.activate()` is never called by a request.

### 5.1 Step 1: request

`Notification` properties (C++ `Notification`, already linked: `rpm/media-share.spec:28`):

| Property / hint | Value | Reason |
|---|---|---|
| `appName` | "Media Share" (translated) | Events view group. |
| `appIcon` | `icon-lock-transfer` or the app icon | Engine uses `icon-lock-transfer`. [U] Choose on the device. |
| `category` | `x-nemo.transfer` (as today) | Keeps whatever the device's category file defines (feedback, priority). [D] |
| `summary` = `previewSummary` | "%1 wants to send %n files" / "a file" / "a message" | The bold part of the one-line pop-up; put the sender first, it is the part that is not cut. |
| `body` = `previewBody` | "IMG_1.jpg, IMG_2.jpg and 1 more · 12.4 MB" (size left out when unknown) | Scrolls in the collapsed line; shown in full when expanded. Having both summary and body, or any action, selects the pop-up look. |
| `urgency` | `Notification::Critical` (variant A), or Normal with hints `x-nemo-display-on=true`, `x-nemo-visibility=public`, `x-nemo-priority=120` (variant B) | A: previewed on the lock screen and wakes the display also in do-not-disturb. B: respects do-not-disturb for the display. Decide on the device (test N-3 of the polish request). |
| `expireTimeout` | leave at the default (-1) | The preview is 5 s either way; a positive value would also make lipstick close the notification by itself. The daemon closes or replaces it at the 60 s accept window (`service.cpp:22`). |
| `remoteActions` | `accept` "Accept" -> `org.mediashare.MediaShare` `/org/mediashare/MediaShare` `org.mediashare.MediaShare1` `Accept(id)`; `decline` "Decline" -> `Reject(id)`; `default` -> `org.mediashare.ui` `/org/mediashare/ui` `openTransfer(id)` | Two visible buttons, so they stay at normal width in one row. Order in the list = order on screen; put Decline first, Accept second (the wireframe order; Bluetooth uses No / Yes). |
| progress | not set | A progress hint would suppress the pop-up. |

Rules:

- Publish always, also when a client is connected (remove the `!hasClients()` test, `service.cpp:674`).
- Several requests: one notification each. Lipstick shows the pop-ups in turn and groups the entries. No combined "+1 more" text; the count is visible in the events view.
- Republishing the request (same id) shows the pop-up and plays the sound again. Do not republish while waiting, except deliberately (for example once, when a second device-wake is wanted). Note: this corrects section 3.3 of the polish request, which assumed a replace never alerts.
- Expiry: replace by a quiet "Missed files from %1" (Normal urgency, preview text empty, no accept/decline, `default` opens the app's history). Withdrawal by the sender: `close()`.
- Daemon start: close leftovers with `Notification::notifications()` (`notification.h:190`). Daemon exit: close request and progress notifications, keep result notifications.
- Lock screen: with variant A the pop-up appears on the lock screen; pressing Accept there asks for unlock first and then runs. With a lock code and the user's setting "hide notifications when locked", nothing is shown until unlock.

### 5.2 Step 2 and 3: progress

On accept (from the button, or from any client), update the same object and `publish()` again:

| Property / hint | Value |
|---|---|
| `summary` | "Receiving from %1" / "Sending to %1" |
| `body` | total known: "45 % · 5.6 of 12.4 MB"; total unknown: "5.6 MB · 2.1 MB/s"; AirDrop end phase: "Finishing…" |
| `progress` | `totalDone / totalSize` capped at 0.99 while running; `Notification::ProgressIndeterminate` (-1) when the total is unknown, estimated to be wrong, or in the finishing phase |
| `urgency` | `Notification::Low` (as the transfer engine does for running transfers) |
| `previewSummary`, `previewBody` | empty strings |
| `remoteActions` | `cancel` "Cancel" -> `Cancel(id)`; `default` -> `openTransfer(id)` |

- Update at most once per second and only when the whole percent, the phase, or (unknown total) the shown megabyte value changed. Lipstick batches at one second anyway.
- Sends started from the app or the share sheet get the same progress notification, so closing the sheet or the app loses nothing.
- Cancelled by the user: `close()`, no result (the engine does the same).
- There is no "Hide" control; the entry is only seen when the user opens the events view.

### 5.3 Step 4: result

Republish the same object once, with `resetProgress()`:

| Case | Summary / body | Urgency | Actions |
|---|---|---|---|
| Received | "Received %n files from %1" / file name for one file; body: folder | Normal, preview text = summary/body | `default`: one file -> `org.sailfishos.fileservice` `/` `org.sailfishos.fileservice` `openUrl(file URL)` (what the engine uses); several files -> `openTransfer(id)`. Extra button "Show in Media Share" -> `openTransfer(id)` |
| Sent | "Sent %n files to %1" | Normal; preview empty when the app is in front | `default` -> `openTransfer(id)` |
| Failed | "Could not receive from %1" + mapped reason | Critical (engine convention), or Normal if the owner prefers no display wake | `default` -> `openTransfer(id)`; for a failed send a button "Try again" -> a new daemon method `Retry(id)` |
| Missed | section 5.1 | Normal, no preview | `default` -> history |

### 5.4 Opening the app (expand back) and the single view

- `UiService` gains `openTransfer(id)` and `openTransfers()`. QML side, following Calendar (`CAL/application/DbusInvoker.qml:15-31, 40-48`):
  1. `var page = pageStack.find(function(p) { return p.objectName === "transfersPage" })`
  2. found and current: set `page.focusId = id`;
  3. found below other pages: leave the stack as it is and push nothing; set `focusId`, then `pageStack.pop(page)` only if the owner wants the view raised (this drops the pages above it; the alternative is to keep them and show the transfer when the user goes back). Default proposed: when the current page blocks back navigation or is a dialog with input, only `activate()` and show a `Notice`; otherwise `pop(page)`;
  4. not found: `pageStack.push(transfersPage, { focusId: id })` on top of the current page, after `pageStack.busy` clears;
  5. `activate()`.
- The page lists all running and recent transfers as cards; closing it is a normal back step (`pageStack.pop()`), never `pop(null)`.
- Accept from the notification opens nothing.

### 5.5 Transfer engine: decision needed

| Option | What the user gets | Cost |
|---|---|---|
| N (recommended): daemon's own notifications only, as in 5.1-5.3 | One entry per transfer with sender name, bytes, speed; same for sends, receives and text; own wording and translations | Nothing in Settings > Transfers. |
| T: register received files with the engine (`createDownload` per file, `startTransfer`, `updateTransferProgress(fraction or -1)`, `finishTransfer`; cancel callback on the daemon's bus name) and publish **no** own progress/result notification for receives | Entries in Settings > Transfers, engine notifications "File downloading" / "File downloaded" with Cancel and tap-to-open, exactly like Bluetooth | One entry and one pop-up per file (20 files = 20); no sender name, no bytes or speed; group "Transfers" instead of "Media Share"; sends not covered (they would still use option N, so two styles); must report at least every 3 minutes. |
| N + T together | | Every receive is shown twice. Not acceptable. |

Sends in Settings > Transfers would need a transfer plugin that forwards to the daemon; separate, larger piece of work.

## 6. Differences from the wireframe, in one list

1. Accept / Decline are behind the pop-up's arrow (one extra tap), or in the events view entry (also behind its arrow).
2. The pop-up leaves after about 5 s if untouched; the request then lives in the events view for the rest of the 60 s.
3. No "+1 more request" label; requests queue as separate pop-ups and separate entries.
4. No progress pop-up and no Hide button. Progress is the events view entry with a bar; numbers are text in its body.
5. "Tap to expand back" opens the Media Share transfers page.
6. The result notification has one tap action; Retry and Show are behind the arrow.
7. On a device locked with a code, an action runs only after unlock; with "hide notifications" set, nothing shows while locked.
8. In do-not-disturb the pop-up still appears but silently; with variant B the display stays off.

## 7. Last resort: system dialog window (not recommended)

What it is: a `SystemDialog` from `Sailfish.Lipstick 1.0` (the Bluetooth file question, `L/bluetooth/obex/IncomingFileConfirmationWindow.qml`). It would show the sender, the file summary and Decline / Accept at once, stay until answered, and could be turned into a progress card by changing its content.

Why it is not the recommendation:

- It is modal: the screen is dimmed, the dialog takes focus, a tap outside dismisses it. That contradicts "no focus stealing"; the keyboard of the app below is expected to close. [S][I]
- With a lock code set it is not shown until unlock (dialog layer), so a notification is needed anyway. [S]
- `Sailfish.Lipstick` is a private module without a stability promise; not accepted in the store.
- The daemon is a `QCoreApplication` (`src/daemon/main.cpp:37`); a dialog needs a separate small GUI program (as `lipstick-obex-ui` is), started over D-Bus, with its own translations.
- Whether a non-privileged program's `dialog` window is accepted is unproven. [D]
- A progress dialog would block the whole screen for the length of the transfer; no platform program does that.

It becomes relevant only if the owner decides, after seeing the notification behaviour on the device, that a one-tap, stays-until-answered question is a hard requirement. Then: copy the Bluetooth structure (`L/bluetooth/obex/main.qml`, `IncomingFileConfirmationWindow.qml`), use it for the request only, never for progress, and keep the notification as the record.

## 8. To verify on the device

| # | Check | Why |
|---|---|---|
| D-1 | Publish the 5.1 notification from the daemon while another app has the keyboard open | Pop-up look, 5 s, arrow, button order and width, keyboard stays, text length that fits. |
| D-2 | Variants A and B with display off, on the lock screen, with and without lock code, with do-not-disturb | Display wake, lock-screen preview, action after unlock, sound. Decides the variant. |
| D-3 | `ls /usr/share/lipstick/notificationcategories/` and read `x-nemo.transfer*.conf`, `transfer*.conf` | Which category names exist on 5.1 and what feedback, icon and priority they set. The engine uses `transfer`, the daemon `x-nemo.transfer`. |
| D-4 | Republish with `progress` at 1 Hz for a 200 MB receive | Bar and body update smoothly, no pop-up, no sound, entry cannot be swiped during updates, CPU cost of lipstick. |
| D-5 | `progress = -1` | Indeterminate bar shown. |
| D-6 | Result republish after progress (`resetProgress()`) | Pop-up appears once, bar disappears. |
| D-7 | Press `cancel` and `accept` with the daemon idle-exited | D-Bus activation of `org.mediashare.MediaShare` from lipstick; behaviour for a stale id. |
| D-8 | Tap the entry with the app closed and with the app open on another page | `org.mediashare.ui` activation, sandbox (service file uses `invoker`, desktop file uses `sailjail`), page handling of 5.4. |
| D-9 | `org.sailfishos.fileservice` `openUrl` for a received file | Opens the right viewer from a notification of a third-party sender. |
| D-10 | Two requests within 5 s | Pop-ups queue in order; both entries present. |
| D-11 | In a call, and with the camera or a video in front | Call UI unaffected; apps that disable previews hide the pop-up (then only the sound and the events view remain). |
| D-12 | Only if option T is tried: `createDownload` from the daemon | Entry and engine notifications appear; double-notification check. |
| D-13 | Only if section 7 is pursued: a 20-line `SystemDialog` run as `defaultuser` without the `privileged` group | Whether the compositor shows it, focus and keyboard effect. |

## 9. Reusable pieces and idioms

Copy or mimic:

- `sailfish-dev-extension/device-agent/core/indicator.cpp:140-200`: a daemon keeping one notification id alive, silent updates through empty preview hints and low urgency, re-notify guard while a call is pending.
- `transfer-engine:src/transferengine.cpp:242-430`: the platform's own notification rules for transfers (Low while running, preview on finish, Critical on failure, removal on user cancel, constant action name for Cancel so the entry does not rebuild, file open through `org.sailfishos.fileservice`).
- `L/bluetooth/obex/obextransfermanager.cpp`: call order for the transfer engine and the cancel callback object, if option T is chosen.
- `L/components/bluetoothobexsystemagent.cpp:71-76`: accept follow-up files from the same sender without asking again for a short time (a possible answer to the duplicate AirDrop request).
- `V/qml/main.qml:494-511`: `remoteActions` with `default` and `app` pointing at a D-Bus page-opening method.
- `CAL/application/DbusInvoker.qml`: D-Bus adaptor per target page, "already current? update it", `pageStack.find` + `pop(page)`, activation retry (`calendar.qml:35-50`).
- `SET/src/settings.qml:25-29, 48-59`: refuse navigation while the current page blocks back, tell the user with a transient notification.
- `TGT/usr/lib64/qt5/qml/Sailfish/TransferEngine/TransfersPage.qml:128-372`: layout of a transfer row (status line, `ProgressBar` with `indeterminate`, file name, tap opens a finished file, context menu Stop / Restart / Remove with remorse) for the app's own transfers page.
- `SI/components/ProgressBar.qml:41-49` (`indeterminate`, `valueText`, `label`), `SI/components/RemorsePopup.qml`, `Remorse.popupAction` (`TransfersPage.qml:403-411`) for in-app cancel.

Avoid:

- `window.activate()` or `pageStack.push` on an incoming request (`ui/qml/media-share.qml:18-24`).
- `pageStack.pop(null)` to leave a transfer (`ui/qml/pages/TransferPage.qml:208-210`, `media-share.qml:73`); Settings, Clock and Notes do pop to the root on a D-Bus open, which is right for them and wrong here.
- A progress hint on the request notification (kills the pop-up), or preview text on progress updates (ignored, but the result must set it again).
- Republishing the request repeatedly (each republish alerts again).
- `x-nemo-user-removable=false` from the daemon (refused: the publish returns id 0).
- A positive `expireTimeout` on notifications that must stay.
- Registering a transfer with the engine and also publishing an own notification for it.
- The developer dconf key for permanent previews, and patching lipstick QML.

## 10. Implementation sketch (no code)

| File | Change |
|---|---|
| `src/daemon/notifier.{h,cpp}` | One `Notification` per transfer id for its whole life. New entry points: request, progress (fraction or unknown, body text), result (kind, paths), missed, close, purge leftovers at start, close running ones at exit. Remote actions per section 5. Freedesktop fallback keeps request and result only. |
| new `src/daemon/notificationpolicy.{h,cpp}` (as planned in the polish request, C1/C2) | Decides what to publish from the transfer map: always publish; 1 per second throttle; whole-percent rule; quiet when the app reports itself in front (result of sends only). Unit-tested with a fake sink. |
| `src/daemon/service.cpp` | `:674` remove the `!hasClients()` condition; `:437-449` feed progress to the policy; `:470-471` and `:691` replace "close" by "switch to progress / result"; accept window expiry -> "missed"; optional `Retry(id)`. |
| `src/daemon/adaptor.{h,cpp}`, `docs/dbus-api.md` | `Retry(id)` if the Try again button is wanted. Accept, Reject, Cancel exist. |
| `src/daemon/main.cpp` | Translator for notification texts (C16 of the polish request). |
| `ui/src/uiservice.{h,cpp}` | `openTransfer(id)`, `openTransfers()`. |
| `ui/data/org.mediashare.ui.service` | Start through the sandbox the same way as the desktop file, after test D-8. |
| `ui/qml/media-share.qml` | Remove the request handler (`:18-24`) and the Transfer page pushes (`:26-36`); add `showTransfers(id)` with the find / update / push logic of 5.4. |
| `ui/qml/pages/TransferPage.qml` -> one transfers page (`objectName: "transfersPage"`) | All transfers as cards, `focusId`, back = plain pop. |
| `ui/qml/pages/IncomingDialog.qml` | Removed; a waiting request appears as a card with Accept / Decline on the transfers page for users who open the app. |
| `ui/share/MediaShareShare.qml` | No change needed for this topic; the daemon's notification takes over when the sheet closes. |
| Option T only | Daemon: `TransferEngineClient` calls per received file and a cancel-callback slot; build already finds `nemotransferengine-qt5` (`CMakeLists.txt:25`). |
| Section 7 only | New helper program with a `SystemDialog`, D-Bus service file, translations. |

## 11. Sources read

Local: `ui-lipstick-jolla-home` (`qml/notifications/`, `qml/compositor.qml`, `qml/layers/`, `components/`, `bluetooth/`, `windowprompt/`, `rpm/`), `ui-voicecall-ui-jolla` (`qml/calling/`, `qml/main.qml`, `data/`), `ui-sailfish-silica/components`, `ui-jolla-settings/src`, `ui-jolla-calendar/application`, `ui-jolla-clock`, `ui-jolla-notes`, `ui-jolla-settings-system`, `ui-sailfish-components-pickers`, `sailfish-dev-extension/device-agent/core`, and the SDK target headers and QML for the transfer engine and Nemo notifications. `ui-sailfish-components-media`, `session-apps`, `RAWfish`, `nothing-ear-control`, `ui-jolla-settings-networking` were searched and hold nothing beyond ordinary in-app notifications for this topic.

Upstream (public, `master`): `sailfishos/lipstick` `src/notifications/notificationpreviewpresenter.cpp`, `notificationmanager.cpp`, `lipsticknotification.{h,cpp}`, `notificationfeedbackplayer.cpp`, `src/compositor/lipstickcompositor.cpp`; `sailfishos/transfer-engine` `src/transferengine.cpp`.
