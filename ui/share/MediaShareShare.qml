import QtQuick 2.6
import QtQuick.Window 2.2
import Sailfish.Silica 1.0
import org.mediashare.share 1.0

// Share method UI shown inside the system Share sheet (same shape as BluetoothShare.qml: a Column
// root with a shareAction property). Lists the nearby devices known to the Media Share daemon,
// hands the shared items to the daemon for the tapped device and closes. Progress and the result
// are shown by the daemon's notifications, never here; the Media Share app is never opened.
// Announced by the C++ plugin in share-plugin/, which also provides DaemonLink and loads the
// translation catalogue.
Column {
    id: root

    property var shareAction

    // "list": choose a device. "starting": the send is on its way to the daemon. "started": the
    // daemon has the transfer and the sheet closes after a short confirmation. "cancelling": the
    // cancel is on its way. "failed": errorText and errorDetails are shown.
    property string mode: "list"
    property bool ready
    // What DaemonLink.inspect() made of the shared resources.
    property var selection: ({})
    // Paths of the shared content (not files) once written to files, so a retry does not write again.
    property var contentPaths
    property bool daemonReachable: true
    property string daemonError
    property bool peersLoaded
    property bool protocolsLoaded
    property var lastPeers: []
    property var protocolsById: ({})
    property bool anyProtocolEnabled
    property bool anyProtocolRunning
    property bool anyProtocolStarting
    property bool airDropEnabled
    property string channelHint
    property string protocolNotes
    property string peerName
    property string errorText
    property string errorDetails
    property string noticeText

    // The sheet's window can be hidden without this item being destroyed.
    readonly property bool sheetVisible: visible && Window.visibility !== Window.Hidden
    readonly property int itemCount: selection.count || 0
    readonly property bool textOnly: itemCount > 0 && selection.files.length === 0
                                     && selection.contents.length === 0
    readonly property bool canSend: itemCount > 0 && !selection.tooMany
    readonly property bool listEmpty: mode === "list" && canSend && peerModel.count === 0
    readonly property bool statusBusy: mode === "starting" || mode === "cancelling"
                                       || (listEmpty && daemonReachable
                                           && (!protocolsLoaded || anyProtocolRunning || anyProtocolStarting))

    readonly property string selectionTitle: {
        if (itemCount === 0) {
            return ""
        }
        if (textOnly) {
            //% "Send text"
            return qsTrId("media_share-la-share_send_text")
        }
        //% "Send %n file(s)"
        return qsTrId("media_share-la-share_send_files", itemCount)
    }
    readonly property string selectionDetail: {
        if (itemCount === 0) {
            return ""
        }
        if (textOnly) {
            return selection.text
        }
        var size = selection.sizeKnown
                ? Format.formatFileSize(selection.totalSize)
                : //% "Size unknown"
                  qsTrId("media_share-la-share_size_unknown")
        var names = namesText()
        return names !== "" ? names + " · " + size : size
    }
    readonly property string statusTitle: {
        switch (mode) {
        case "starting":
        case "started":
            //% "Sending to %1…"
            return qsTrId("media_share-la-share_sending").arg(peerName)
        case "cancelling":
            //% "Cancelling…"
            return qsTrId("media_share-la-share_cancelling")
        case "failed":
            return errorText
        }
        if (itemCount === 0) {
            //% "Nothing to send."
            return qsTrId("media_share-la-share_nothing")
        }
        if (!canSend) {
            //% "Too many files to send at once. Select fewer files or folders."
            return qsTrId("media_share-la-share_too_many")
        }
        if (!listEmpty) {
            return ""
        }
        if (!daemonReachable) {
            //% "Media Share service is not running"
            return qsTrId("media_share-la-share_daemon_unreachable")
        }
        if (protocolsLoaded && !anyProtocolEnabled) {
            //% "Sharing is switched off"
            return qsTrId("media_share-la-share_no_protocol_enabled")
        }
        if (protocolsLoaded && !anyProtocolRunning && !anyProtocolStarting) {
            //% "Sharing is not ready"
            return qsTrId("media_share-la-share_no_protocol_running")
        }
        if (!peersLoaded || !protocolsLoaded || searchTimer.running) {
            //% "Looking for devices…"
            return qsTrId("media_share-la-share_searching")
        }
        //% "No devices found yet"
        return qsTrId("media_share-la-share_no_devices")
    }
    readonly property string statusHint: {
        if (mode === "started") {
            //% "Follow progress in notifications. The other device may need to accept first."
            return qsTrId("media_share-la-share_started_hint")
        }
        if (!listEmpty) {
            return ""
        }
        if (!daemonReachable) {
            //% "The background service could not be started. Open Media Share once and try again."
            return qsTrId("media_share-la-share_daemon_unreachable_hint")
        }
        if (!protocolsLoaded) {
            return ""
        }
        if (!anyProtocolEnabled) {
            //% "Turn on a sharing method in Media Share settings."
            return qsTrId("media_share-la-share_no_protocol_enabled_hint")
        }
        if (!anyProtocolRunning && !anyProtocolStarting) {
            //% "Sharing is not ready. Check Wi-Fi."
            return qsTrId("media_share-la-share_no_protocol_running_hint")
        }
        if (!peersLoaded || searchTimer.running) {
            return ""
        }
        //% "For LocalSend and Quick Share, use the same Wi-Fi network and make the other device visible."
        var hint = qsTrId("media_share-la-share_no_devices_hint")
        if (airDropEnabled) {
            //% "On an Apple device, set AirDrop to Everyone for 10 minutes."
            hint += " " + qsTrId("media_share-la-share_no_devices_airdrop_hint")
        }
        return hint
    }
    // The daemon's own error text, shown under the translated explanation.
    readonly property string statusDetails: {
        if (mode === "failed") {
            return errorDetails
        }
        return listEmpty && !daemonReachable ? daemonError : ""
    }

    width: parent ? parent.width : Screen.width
    // Keep a stable height so the sheet does not jump while the list fills in.
    height: Math.max(implicitHeight, Theme.itemSizeHuge * 2)

    onShareActionChanged: if (ready) loadSelection()
    Component.onCompleted: {
        ready = true
        loadSelection()
    }

    DaemonLink {
        id: link

        // Off the bus whenever the sheet is not on screen: the daemon then stops counting the
        // sheet as a connected client and can stop discovery or exit.
        active: root.sheetVisible

        onPeersReceived: {
            root.daemonReachable = true
            root.daemonError = ""
            root.peersLoaded = true
            root.lastPeers = peers
            root.syncPeers()
        }
        onProtocolsReceived: root.applyProtocols(protocols)
        onRefreshFailed: {
            root.daemonReachable = false
            root.daemonError = message
            root.lastPeers = []
            peerModel.clear()
        }
        onSendStarted: {
            if (root.mode === "starting") {
                root.mode = "started"
                closeTimer.restart()
            }
        }
        onSendFailed: {
            if (root.mode === "starting") {
                root.fail(root.sendErrorText(errorName), message)
            }
        }
        onCancelFinished: {
            if (root.mode !== "cancelling") {
                return
            }
            if (ok) {
                root.mode = "list"
                //% "The transfer was cancelled."
                root.noticeText = qsTrId("media_share-la-share_cancelled")
            } else {
                //% "Could not cancel the transfer. If it is still running, cancel it from its notification."
                root.fail(qsTrId("media_share-la-share_cancel_failed"), message)
            }
        }
    }

    ListModel {
        id: peerModel
    }

    // Polls only while the device list is on screen. The first GetPeers also starts the daemon
    // (D-Bus activation) and makes it run discovery.
    Timer {
        // Slower while the service cannot be started, so it is not launched every two seconds.
        interval: root.daemonReachable ? 2000 : 10000
        repeat: true
        triggeredOnStart: true
        running: link.active && root.mode === "list" && root.canSend

        onRunningChanged: if (running && !root.peersLoaded) searchTimer.restart()
        onTriggered: link.refresh()
    }

    // While it runs an empty list reads "Looking for devices…" instead of "No devices found yet".
    Timer {
        id: searchTimer

        interval: 10000
    }

    // Leaves the confirmation on screen for a moment (with Cancel) before the sheet closes.
    Timer {
        id: closeTimer

        interval: 1500

        onTriggered: if (root.mode === "started" && root.shareAction) root.shareAction.done()
    }

    Label {
        x: Theme.horizontalPageMargin
        width: parent.width - Theme.horizontalPageMargin * 2
        visible: text !== ""
        truncationMode: TruncationMode.Fade
        color: Theme.highlightColor
        text: root.selectionTitle
    }

    Label {
        x: Theme.horizontalPageMargin
        width: parent.width - Theme.horizontalPageMargin * 2
        height: implicitHeight + Theme.paddingMedium
        visible: text !== ""
        wrapMode: Text.Wrap
        maximumLineCount: 2
        truncationMode: TruncationMode.Elide
        color: Theme.secondaryHighlightColor
        font.pixelSize: Theme.fontSizeSmall
        text: root.selectionDetail
    }

    Label {
        x: Theme.horizontalPageMargin
        width: parent.width - Theme.horizontalPageMargin * 2
        height: implicitHeight + Theme.paddingMedium
        visible: root.itemCount > 0 && root.selection.skipped > 0
        wrapMode: Text.Wrap
        color: Theme.secondaryHighlightColor
        font.pixelSize: Theme.fontSizeExtraSmall
        //% "%n item(s) cannot be sent and are left out."
        text: qsTrId("media_share-la-share_skipped", root.selection.skipped || 0)
    }

    Label {
        x: Theme.horizontalPageMargin
        width: parent.width - Theme.horizontalPageMargin * 2
        height: implicitHeight + Theme.paddingMedium
        visible: root.mode === "list" && text !== ""
        wrapMode: Text.Wrap
        color: Theme.highlightColor
        font.pixelSize: Theme.fontSizeSmall
        text: root.noticeText
    }

    // A hint only: AirDrop keeps working, it may just not find Apple devices.
    Label {
        x: Theme.horizontalPageMargin
        width: parent.width - Theme.horizontalPageMargin * 2
        height: implicitHeight + Theme.paddingMedium
        visible: root.mode === "list" && root.canSend && root.daemonReachable && text !== ""
        wrapMode: Text.Wrap
        color: Theme.secondaryHighlightColor
        font.pixelSize: Theme.fontSizeExtraSmall
        text: root.channelHint !== "" && root.protocolNotes !== ""
              ? root.channelHint + "\n" + root.protocolNotes
              : root.channelHint + root.protocolNotes
    }

    Column {
        width: parent.width
        visible: root.mode === "list" && root.canSend && root.daemonReachable

        Repeater {
            model: peerModel

            delegate: BackgroundItem {
                id: peerItem

                width: root.width
                height: Theme.itemSizeMedium
                // Shown but not tappable while none of the device's protocols can send.
                enabled: model.reachable
                opacity: enabled ? 1.0 : Theme.opacityLow

                onClicked: root.send(model.peerId, model.name)

                Icon {
                    id: deviceIcon

                    x: Theme.horizontalPageMargin
                    anchors.verticalCenter: parent.verticalCenter
                    source: root.iconFor(model.deviceType)
                    highlighted: peerItem.highlighted
                }

                Column {
                    anchors {
                        left: deviceIcon.right
                        leftMargin: Theme.paddingLarge
                        right: parent.right
                        rightMargin: Theme.horizontalPageMargin
                        verticalCenter: parent.verticalCenter
                    }

                    Label {
                        width: parent.width
                        truncationMode: TruncationMode.Fade
                        color: peerItem.highlighted ? Theme.highlightColor : Theme.primaryColor
                        text: model.name
                    }

                    Label {
                        width: parent.width
                        visible: text !== ""
                        truncationMode: TruncationMode.Fade
                        color: peerItem.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                        font.pixelSize: Theme.fontSizeExtraSmall
                        text: model.statusText
                    }
                }
            }
        }
    }

    // One status block for every state that is not a plain device list: searching and empty
    // states, the hand-over to the daemon, and errors.
    Row {
        x: Theme.horizontalPageMargin
        height: Math.max(statusIndicator.height, statusLabel.height) + Theme.paddingMedium
        visible: root.statusTitle !== ""
        spacing: Theme.paddingMedium

        BusyIndicator {
            id: statusIndicator

            anchors.verticalCenter: parent.verticalCenter
            visible: root.statusBusy
            running: visible
            size: BusyIndicatorSize.Small
        }

        Label {
            id: statusLabel

            anchors.verticalCenter: parent.verticalCenter
            width: root.width - Theme.horizontalPageMargin * 2
                   - (statusIndicator.visible ? statusIndicator.width + Theme.paddingMedium : 0)
            wrapMode: Text.Wrap
            color: Theme.highlightColor
            text: root.statusTitle
        }
    }

    Label {
        x: Theme.horizontalPageMargin
        width: parent.width - Theme.horizontalPageMargin * 2
        height: implicitHeight + Theme.paddingMedium
        visible: text !== ""
        wrapMode: Text.Wrap
        color: Theme.secondaryHighlightColor
        font.pixelSize: Theme.fontSizeSmall
        text: root.statusHint
    }

    Label {
        x: Theme.horizontalPageMargin
        width: parent.width - Theme.horizontalPageMargin * 2
        height: implicitHeight + Theme.paddingMedium
        visible: text !== ""
        wrapMode: Text.Wrap
        maximumLineCount: 4
        truncationMode: TruncationMode.Elide
        color: Theme.secondaryHighlightColor
        font.pixelSize: Theme.fontSizeExtraSmall
        text: root.statusDetails
    }

    Button {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: root.mode === "starting" || root.mode === "started"
        //: Button that stops the transfer that was just started from the share sheet
        //% "Cancel"
        text: qsTrId("media_share-bu-share_cancel")

        onClicked: root.cancel()
    }

    Button {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: root.mode === "failed"
        //: Button that returns from an error message to the list of nearby devices
        //% "Try again"
        text: qsTrId("media_share-bu-share_try_again")

        onClicked: root.mode = "list"
    }

    // The shared resources as given in the share configuration: paths, URLs or content maps.
    function loadSelection() {
        if (!shareAction) {
            return
        }
        var config = shareAction.toConfiguration()
        var resources = config && config["resources"] ? config["resources"] : (shareAction.resources || [])
        contentPaths = undefined
        selection = link.inspect(resources)
    }

    function namesText() {
        var names = selection.names || []
        if (names.length <= 2) {
            return names.join(", ")
        }
        //: %1 is the first two file names, %n the number of files not named
        //% "%1 and %n more"
        return qsTrId("media_share-la-share_names_more", names.length - 2).arg(names[0] + ", " + names[1])
    }

    // Same mapping as the app's Nearby page.
    function iconFor(deviceType) {
        switch (String(deviceType).toLowerCase()) {
        case "desktop":
        case "laptop":
        case "web":
        case "headless":
        case "server":
            return "image://theme/icon-m-computer"
        }
        return "image://theme/icon-m-device"
    }

    // The second line of a device row: the names of the protocols that can send to it now.
    function peerStatus(peer) {
        var ids = peer.protocols || []
        var usable = []
        var all = []
        for (var i = 0; i < ids.length; ++i) {
            var protocol = protocolsById[ids[i]]
            var name = protocol && protocol.name ? protocol.name : ids[i]
            all.push(name)
            if (!protocol) {
                // Not known (yet): let the daemon decide when the device is tapped.
                usable.push(name)
            } else if (protocol.canSend === false) {
                continue
            } else if (protocol.state === "running") {
                usable.push(name)
            } else if (protocol.state === "degraded") {
                //: %1 is a protocol name, for example AirDrop; it works with restrictions
                //% "%1 (limited)"
                usable.push(qsTrId("media_share-la-share_protocol_limited").arg(name))
            }
        }
        if (usable.length > 0 || all.length === 0) {
            return { "text": usable.join(" · "), "reachable": true }
        }
        //: %1 is one or more protocol names, for example LocalSend
        //% "%1 is not running"
        return { "text": qsTrId("media_share-la-share_protocol_not_running").arg(all.join(" · ")),
                 "reachable": false }
    }

    // Updates the rows in place, so a row is not rebuilt (and a press not lost) on every poll.
    function syncPeers() {
        var i
        var seen = {}
        for (i = 0; i < lastPeers.length; ++i) {
            var peer = lastPeers[i]
            var status = peerStatus(peer)
            var row = {
                "peerId": String(peer.id),
                "name": String(peer.name || ""),
                "deviceType": String(peer.deviceType || ""),
                "statusText": status.text,
                "reachable": status.reachable
            }
            seen[row.peerId] = true
            var found = -1
            for (var j = 0; j < peerModel.count; ++j) {
                if (peerModel.get(j).peerId === row.peerId) {
                    found = j
                    break
                }
            }
            if (found < 0) {
                peerModel.append(row)
            } else {
                peerModel.set(found, row)
            }
        }
        for (i = peerModel.count - 1; i >= 0; --i) {
            if (!seen[peerModel.get(i).peerId]) {
                peerModel.remove(i)
            }
        }
    }

    function applyProtocols(list) {
        var byId = {}
        var enabled = false
        var running = false
        var starting = false
        var airDrop = false
        var hint = ""
        var notes = []
        for (var i = 0; i < list.length; ++i) {
            var protocol = list[i]
            byId[protocol.id] = protocol
            enabled = enabled || protocol.enabled === true
            running = running || protocol.state === "running" || protocol.state === "degraded"
            starting = starting || protocol.state === "starting"
            airDrop = airDrop || (protocol.id === "airdrop" && protocol.enabled === true)
            if (protocol.state === "degraded" && protocol.reasonCode === "weak-channel") {
                hint = channelHintText(protocol.reasonText)
            } else if (protocol.state === "degraded" && protocol.reasonText) {
                //: %1 is a protocol name, %2 the reason given by the service
                //% "%1 is limited: %2"
                notes.push(qsTrId("media_share-la-share_protocol_limited_reason")
                           .arg(protocol.name).arg(protocol.reasonText))
            } else if (protocol.enabled === true && protocol.state === "unavailable" && protocol.reasonText) {
                //: %1 is a protocol name, %2 the reason given by the service
                //% "%1 is not available: %2"
                notes.push(qsTrId("media_share-la-share_protocol_unavailable_reason")
                           .arg(protocol.name).arg(protocol.reasonText))
            }
        }
        protocolsById = byId
        anyProtocolEnabled = enabled
        anyProtocolRunning = running
        anyProtocolStarting = starting
        airDropEnabled = airDrop
        channelHint = hint
        protocolNotes = notes.join("\n")
        protocolsLoaded = true
        syncPeers()
    }

    // The service names the Wi-Fi channel in English text; say what to do, translated, with the
    // same words as the app.
    function channelHintText(reasonText) {
        var match = /channel (\d+)/.exec(reasonText || "")
        if (match) {
            //% "AirDrop may be unreliable on Wi-Fi channel %1. If it fails, disconnect from the network and keep Wi-Fi on."
            return qsTrId("media_share-la-share_channel_hint").arg(match[1])
        }
        //% "AirDrop may be unreliable on this network. If it fails, disconnect from the network and keep Wi-Fi on."
        return qsTrId("media_share-la-share_channel_hint_generic")
    }

    function sendErrorText(errorName) {
        if (errorName === "org.mediashare.Error.NoRoute") {
            //% "Cannot reach %1. Check that it is nearby and ready to receive."
            return qsTrId("media_share-la-share_no_route").arg(peerName)
        }
        if (errorName === "org.mediashare.Error.InvalidArgument") {
            //% "Media Share cannot send the shared items."
            return qsTrId("media_share-la-share_invalid")
        }
        if (errorName.indexOf("org.freedesktop.DBus.Error.") === 0) {
            //% "Media Share service is not responding."
            return qsTrId("media_share-la-share_daemon_lost")
        }
        //% "Could not start the transfer."
        return qsTrId("media_share-la-share_send_failed")
    }

    function fail(text, details) {
        closeTimer.stop()
        errorText = text
        errorDetails = details || ""
        mode = "failed"
    }

    // Writes shared content that is not a file (a contact, or text shared together with files)
    // to files once. The files must stay until the daemon has sent them, which is after the
    // sheet has closed, so they are not removed here. Returns false when a write failed.
    function writeContents() {
        if (contentPaths !== undefined) {
            return true
        }
        var contents = selection.contents.slice()
        if (selection.text !== "") {
            contents.push({ "name": "message.txt", "type": "text/plain", "data": selection.text })
        }
        var paths = []
        for (var i = 0; i < contents.length; ++i) {
            var path = shareAction.writeContentToFile(contents[i])
            if (!path) {
                return false
            }
            paths.push(String(path))
        }
        contentPaths = paths
        return true
    }

    // The mode check makes a second tap a no-op; DaemonLink refuses a second send as well.
    function send(peerId, name) {
        if (mode !== "list" || !canSend) {
            return
        }
        noticeText = ""
        peerName = name
        var issued
        if (textOnly) {
            issued = link.sendText(peerId, selection.text)
        } else {
            if (!writeContents()) {
                //% "Could not prepare the shared content for sending."
                fail(qsTrId("media_share-la-share_content_failed"), "")
                return
            }
            var files = []
            var i
            for (i = 0; i < selection.files.length; ++i) {
                files.push(selection.files[i])
            }
            for (i = 0; i < contentPaths.length; ++i) {
                files.push(contentPaths[i])
            }
            issued = link.send(peerId, files)
        }
        if (issued) {
            mode = "starting"
        } else {
            fail(sendErrorText(""), "")
        }
    }

    // Reliable at any moment after the tap: DaemonLink cancels as soon as the daemon has
    // returned the transfer id, also when that happens after the sheet is gone.
    function cancel() {
        if (mode !== "starting" && mode !== "started") {
            return
        }
        closeTimer.stop()
        mode = "cancelling"
        link.cancel()
    }
}
