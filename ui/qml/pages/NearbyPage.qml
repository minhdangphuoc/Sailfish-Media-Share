import QtQuick 2.0
import Sailfish.Silica 1.0
import "../components"
import "../components/receivemode.js" as ReceiveMode
import "../components/navigation.js" as Navigation

// Home page: the devices found nearby. With `files` set (share route) it is the
// "send to" page: a tap on a device sends the files and the page closes at once;
// progress and result are shown by the service as notifications.
Page {
    id: page

    // Set by the share route: tapping a device sends these files at once
    property var files: []
    readonly property bool sendMode: files.length > 0
    // The device tapped in send mode. Not empty = the send was started, further taps are ignored.
    property string sentPeerId
    // The page must close but the page stack was in a transition when the device was tapped
    property bool closePending
    // A transfer was reported in this session; keeps the Transfers entry visible for clients
    // that do not list recent transfers
    property bool transferSeen
    // Milliseconds since the epoch, refreshed while the 10-minute countdown is shown
    property double now: Date.now()

    readonly property string receiveMode: client.settings.receiveMode || "off"
    readonly property bool receiving: client.available && receiveMode !== "off" && client.anyProtocolRunning
    readonly property bool starting: !client.available && startTimer.running
    readonly property bool scanning: client.available && client.anyProtocolRunning
                                     && (client.discovering === true || searchTimer.running)
    readonly property var activeTransfer: client.activeTransfer
    readonly property int activeCount: Navigation.countOf(client.activeTransfers,
                                                          activeTransfer.id !== undefined ? 1 : 0)
    readonly property int recentCount: Navigation.countOf(client.recentTransfers, transferSeen ? 1 : 0)
    readonly property bool transfersVisible: client.available && (activeCount > 0 || recentCount > 0)
    readonly property bool quickShareInUse: {
        var lists = [client.activeTransfers, client.pendingRequests]
        for (var i = 0; i < lists.length; ++i) {
            var transfers = lists[i] || []
            for (var j = 0; j < transfers.length; ++j) {
                if (transfers[j].protocol === "quickshare") {
                    return true
                }
            }
        }
        return false
    }
    readonly property string emptyState: {
        if (starting) {
            return "starting"
        }
        if (!client.available) {
            return "no-service"
        }
        if (client.protocols.count === 0) {
            // The protocol list has not arrived yet
            return "searching"
        }
        if (!client.anyProtocolEnabled) {
            return "no-protocol"
        }
        if (!client.anyProtocolRunning) {
            return "not-running"
        }
        return scanning ? "searching" : "none"
    }

    objectName: sendMode ? "sendToPage" : "nearbyPage"
    allowedOrientations: Orientation.All

    onReceivingChanged: if (receiving) searchTimer.restart()
    Component.onCompleted: {
        startTimer.restart()
        searchTimer.restart()
    }

    // How long "Looking for devices" is shown after a refresh when the service does not
    // report its own discovery state
    Timer {
        id: searchTimer

        interval: 10000
    }

    // The service is started over D-Bus when the app opens; until this time has passed its
    // absence is shown as "starting", not as an error
    Timer {
        id: startTimer

        interval: 5000
    }

    Connections {
        target: client
        ignoreUnknownSignals: true

        onTransferChanged: page.transferSeen = true
        onSendStarted: page.transferSeen = true
        onAvailableChanged: {
            if (client.available) {
                searchTimer.restart()
            } else {
                page.transferSeen = false
            }
        }
    }

    Connections {
        target: pageStack

        onBusyChanged: {
            if (!pageStack.busy && page.closePending) {
                page.closeSendMode()
            }
        }
    }

    SilicaListView {
        id: listView

        anchors.fill: parent
        model: client.peers

        header: Column {
            width: listView.width

            PageHeader {
                id: pageHeader

                title: page.sendMode
                       //: Page title when files were handed over by the share menu. %n = number of files
                       //% "Send %n file(s)"
                       ? qsTrId("media_share-he-send_files", page.files.length)
                       //% "Nearby"
                       : qsTrId("media_share-he-nearby")
                description: page.sendMode ? page.filesSummary() : page.receiveState()

                BusyIndicator {
                    parent: pageHeader.extraContent
                    anchors {
                        left: parent.left
                        verticalCenter: parent.verticalCenter
                    }
                    size: BusyIndicatorSize.ExtraSmall
                    // With an empty list the placeholder below shows the search instead
                    running: page.scanning && listView.count > 0
                             && page.status === PageStatus.Active && Qt.application.active
                }
            }

            Rectangle {
                id: incomingBand

                readonly property bool awaiting: !page.sendMode && client.available
                                                 && page.activeTransfer.id !== undefined
                                                 && String(page.activeTransfer.phase
                                                           || page.activeTransfer.state || "") === "awaiting-user"

                width: parent.width
                height: awaiting ? incomingColumn.height + 2 * Theme.paddingMedium : 0
                visible: awaiting
                color: Theme.rgba(Theme.highlightBackgroundColor, Theme.highlightBackgroundOpacity)

                Column {
                    id: incomingColumn

                    y: Theme.paddingMedium
                    x: Theme.horizontalPageMargin
                    width: parent.width - 2 * Theme.horizontalPageMargin
                    spacing: Theme.paddingSmall

                    Label {
                        width: parent.width
                        color: Theme.highlightColor
                        font.pixelSize: Theme.fontSizeSmall
                        truncationMode: TruncationMode.Fade
                        text: page.transfersText()
                    }

                    Label {
                        width: parent.width
                        visible: text !== ""
                        color: Theme.secondaryColor
                        font.pixelSize: Theme.fontSizeExtraSmall
                        truncationMode: TruncationMode.Fade
                        text: page.activeTransfer.summary || ""
                    }

                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: Theme.paddingLarge

                        Button {
                            preferredWidth: Theme.buttonWidthSmall
                            //% "Decline"
                            text: qsTrId("media_share-ac-decline")

                            onClicked: client.reject(page.activeTransfer.id)
                        }

                        Button {
                            preferredWidth: Theme.buttonWidthSmall
                            //% "Accept"
                            text: qsTrId("media_share-ac-accept")

                            onClicked: client.accept(page.activeTransfer.id)
                        }
                    }
                }
            }

            BackgroundItem {
                id: transfersItem

                readonly property bool showProgress: page.activeCount === 1
                                                     && page.activeTransfer.id !== undefined
                                                     && !incomingBand.awaiting
                                                     && (page.activeTransfer.totalBytes || 0) > 0

                width: parent.width
                height: transfersColumn.height + 2 * Theme.paddingMedium
                visible: page.transfersVisible && (!incomingBand.awaiting || page.activeCount > 1)

                onClicked: Navigation.openTransfers("")

                Rectangle {
                    anchors.fill: parent
                    visible: page.activeCount > 0
                    color: Theme.rgba(Theme.highlightBackgroundColor, Theme.highlightBackgroundOpacity * 0.6)
                }

                Column {
                    id: transfersColumn

                    y: Theme.paddingMedium
                    x: Theme.horizontalPageMargin
                    width: parent.width - 2 * Theme.horizontalPageMargin - transfersArrow.width - Theme.paddingMedium
                    spacing: Theme.paddingSmall / 2

                    Label {
                        width: parent.width
                        color: transfersItem.highlighted ? Theme.highlightColor : Theme.primaryColor
                        truncationMode: TruncationMode.Fade
                        text: page.transfersText()
                    }

                    Label {
                        width: parent.width
                        visible: text !== ""
                        color: transfersItem.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                        font.pixelSize: Theme.fontSizeExtraSmall
                        truncationMode: TruncationMode.Fade
                        text: page.activeCount === 1 && page.activeTransfer.id !== undefined
                              ? (page.activeTransfer.summary || "")
                              : qsTrId("media_share-la-transfers")
                    }

                    ProgressBar {
                        width: parent.width
                        visible: transfersItem.showProgress
                        leftMargin: 0
                        rightMargin: 0
                        minimumValue: 0
                        maximumValue: Math.max(1, page.activeTransfer.totalBytes || 1)
                        value: page.activeTransfer.bytesDone || 0
                    }
                }

                Icon {
                    id: transfersArrow

                    anchors {
                        right: parent.right
                        rightMargin: Theme.horizontalPageMargin
                        verticalCenter: parent.verticalCenter
                    }
                    source: "image://theme/icon-m-right"
                    color: transfersItem.highlighted ? Theme.highlightColor : Theme.secondaryColor
                }
            }

            ReceiveModeBox {
                visible: !page.sendMode && client.available
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                visible: client.available && page.quickShareInUse
                wrapMode: Text.Wrap
                color: Theme.secondaryColor
                font.pixelSize: Theme.fontSizeExtraSmall
                //% "AirDrop discovery may pause during Quick Share transfers. Other Quick Share devices may still be discoverable."
                text: qsTrId("media_share-la-quickshare-discovery-note")
            }

            // One row per protocol that is switched on but cannot run or runs with limits,
            // with the reason the service gives. Opens the protocol page.
            Repeater {
                model: client.available ? client.protocols : null

                BackgroundItem {
                    id: problemItem

                    width: listView.width
                    height: Math.max(Theme.itemSizeExtraSmall, problemLabel.height + 2 * Theme.paddingSmall)
                    visible: model.enabled && (model.state === "unavailable" || model.state === "degraded")

                    onClicked: pageStack.push(Qt.resolvedUrl("ProtocolPage.qml"), {"protocolId": model.id})

                    Label {
                        id: problemLabel

                        x: Theme.horizontalPageMargin
                        width: parent.width - 2 * Theme.horizontalPageMargin
                        anchors.verticalCenter: parent.verticalCenter
                        wrapMode: Text.Wrap
                        color: problemItem.highlighted ? Theme.highlightColor : Theme.secondaryHighlightColor
                        font.pixelSize: Theme.fontSizeExtraSmall
                        text: model.name + " · " + model.statusText
                    }
                }
            }

            EmptyState {
                width: parent.width
                visible: listView.count === 0
                busy: page.emptyState === "searching" || page.emptyState === "starting"
                text: page.emptyText()
                hints: page.emptyHints()
                buttonText: page.emptyButtonText()

                onButtonClicked: page.emptyAction()
            }

            SectionHeader {
                visible: listView.count > 0
                //% "Devices"
                text: qsTrId("media_share-se-devices")
            }
        }

        delegate: PeerDelegate {
            name: model.name
            deviceType: model.deviceType || ""
            badges: page.badgesFor(model.protocols)
            statusText: page.limitedHint(model.protocols)
            busy: page.sentPeerId !== "" && page.sentPeerId === model.id
            enabled: page.sentPeerId === ""

            onClicked: page.peerClicked(model.id, model.name, model.protocols, model.protocolsText, "")
            onViaSelected: page.peerClicked(model.id, model.name, model.protocols, model.protocolsText,
                                            protocolId)
        }

        PullDownMenu {
            MenuItem {
                visible: !page.sendMode
                //% "Settings"
                text: qsTrId("media_share-me-settings")

                onClicked: pageStack.push(Qt.resolvedUrl("SettingsPage.qml"))
            }

            MenuItem {
                visible: !page.sendMode
                //% "Transfers"
                text: qsTrId("media_share-la-transfers")

                onClicked: Navigation.openTransfers("")
            }

            MenuItem {
                //% "Add by IP address"
                text: qsTrId("media_share-me-add_by_ip")

                onClicked: pageStack.push(Qt.resolvedUrl("AddAddressDialog.qml"))
            }

            MenuItem {
                //% "Refresh"
                text: qsTrId("media_share-me-refresh")

                onClicked: page.refresh()
            }
        }

        VerticalScrollDecorator {}
    }

    function refresh() {
        client.refreshPeers()
        searchTimer.restart()
    }

    function peerClicked(peerId, name, protocols, protocolsText, transportId) {
        if (sendMode) {
            if (sentPeerId !== "") {
                return
            }
            sentPeerId = peerId
            client.send(peerId, files, transportId)
            closeSendMode()
        } else {
            pageStack.push(Qt.resolvedUrl("SendPage.qml"), {
                               "peerId": peerId,
                               "peerName": name,
                               "peerProtocols": protocols,
                               "protocolsText": protocolsText,
                               "initialTransportId": transportId
                           })
        }
    }

    // Leaves the "send to" page once the send was handed to the service: back to the page
    // below, or, when this is the only page, back to the normal Nearby list.
    function closeSendMode() {
        if (pageStack.busy) {
            closePending = true
            return
        }
        closePending = false
        if (pageStack.depth > 1 && pageStack.currentPage === page) {
            pageStack.pop()
        } else {
            files = []
            sentPeerId = ""
        }
    }

    function fileName(url) {
        var s = String(url)
        var name = s.substring(s.lastIndexOf("/") + 1)
        if (s.indexOf("file://") === 0) {
            try {
                name = decodeURIComponent(name)
            } catch (e) {
                // Not a valid escape sequence: show the name as it is
            }
        }
        return name
    }

    function filesSummary() {
        if (files.length === 0) {
            return ""
        }
        var first = fileName(files[0])
        if (files.length === 1) {
            return first
        }
        //: Files about to be sent. %1 = name of the first file, %n = number of further files
        //% "%1 and %n more"
        return qsTrId("media_share-la-files_and_more", files.length - 1).arg(first)
    }

    function badgesFor(ids) {
        var badges = []
        if (!ids) {
            return badges
        }
        for (var i = 0; i < ids.length; ++i) {
            var protocol = client.protocol(ids[i])
            badges.push({
                            "id": ids[i],
                            "name": protocol.name || ids[i],
                            "limited": protocol.state === "degraded"
                        })
        }
        return badges
    }

    // Why sending to a device with these protocols may not work well; "" when all is fine
    function limitedHint(ids) {
        if (!ids) {
            return ""
        }
        for (var i = 0; i < ids.length; ++i) {
            var protocol = client.protocol(ids[i])
            if (protocol.state === "degraded" && protocol.reasonText) {
                return protocol.reasonText
            }
        }
        return ""
    }

    function receiveState() {
        if (!client.available) {
            return ""
        }
        if (receiveMode === "off") {
            //% "Receiving is off"
            return qsTrId("media_share-la-state_receive_off")
        }
        if (!client.anyProtocolRunning) {
            //% "Not receiving: no protocol is running"
            return qsTrId("media_share-la-state_not_running")
        }
        return client.settings.deviceName || qsTrId("media_share-la-state_app")
    }

    function transfersText() {
        if (activeCount > 1) {
            //% "%n transfer(s) in progress"
            return qsTrId("media_share-la-transfers_active", activeCount)
        }
        var transfer = activeTransfer
        if (activeCount === 1 && transfer.id !== undefined) {
            var peer = transfer.peerName || ""
            var step = String(transfer.phase || transfer.state || "")
            var waiting = step.indexOf("awaiting") === 0 || client.isWaitingState(step)
            if (transfer.direction === "send") {
                return waiting
                        //% "Waiting for %1 to accept"
                        ? qsTrId("media_share-la-transfers_waiting_peer").arg(peer)
                        //% "Sending to %1"
                        : qsTrId("media_share-la-transfers_sending").arg(peer)
            }
            return waiting
                    //% "Request from %1"
                    ? qsTrId("media_share-la-transfers_request").arg(peer)
                    //% "Receiving from %1"
                    : qsTrId("media_share-la-transfers_receiving").arg(peer)
        }
        if (activeCount === 1) {
            return qsTrId("media_share-la-transfers_active", 1)
        }
        //% "Recent transfers"
        return qsTrId("media_share-la-transfers_recent")
    }

    function emptyText() {
        switch (emptyState) {
        case "starting":
            //% "Starting Media Share…"
            return qsTrId("media_share-ph-starting")
        case "no-service":
            //% "Media Share service is not running"
            return qsTrId("media_share-ph-no_service")
        case "no-protocol":
            //% "Sharing is switched off"
            return qsTrId("media_share-ph-no_protocol_enabled")
        case "not-running":
            //% "Sharing is not ready"
            return qsTrId("media_share-ph-no_protocol")
        case "searching":
            //% "Looking for devices…"
            return qsTrId("media_share-ph-looking")
        }
        if (activeCount > 0) {
            //% "No devices currently discoverable"
            return qsTrId("media_share-ph-no_devices_during_transfer")
        }
        //% "No devices found"
        return qsTrId("media_share-ph-no_devices")
    }

    function emptyHints() {
        var hints = []
        switch (emptyState) {
        case "starting":
        case "searching":
            break
        case "no-service":
            //% "The background service could not be started."
            hints.push(qsTrId("media_share-ph-no_service_start_hint"))
            break
        case "no-protocol":
            //% "Turn on a sharing method in Settings."
            hints.push(qsTrId("media_share-ph-no_protocol_enabled_hint"))
            break
        case "not-running":
            //% "Sharing is not ready. Check Wi-Fi."
            hints.push(qsTrId("media_share-ph-not_running_hint"))
            break
        default:
            if (activeCount > 0) {
                //% "A device in a transfer may no longer appear in this list."
                hints.push(qsTrId("media_share-ph-transfer_peer_not_discoverable"))
            }
            if (receiveMode === "off") {
                //% "Other devices cannot see this device while receiving is off. Sending still works."
                hints.push(qsTrId("media_share-ph-receive_off_hint"))
            }
        }
        return hints
    }

    function emptyButtonText() {
        switch (emptyState) {
        case "starting":
        case "searching":
            return ""
        case "no-service":
        case "not-running":
            //% "Try again"
            return qsTrId("media_share-bu-try_again")
        case "no-protocol":
            //% "Open settings"
            return qsTrId("media_share-bu-open_settings")
        }
        return receiveMode === "off"
                //% "Turn on receiving"
                ? qsTrId("media_share-bu-turn_on_receiving")
                //% "Search again"
                : qsTrId("media_share-bu-search_again")
    }

    function emptyAction() {
        switch (emptyState) {
        case "no-service":
            startTimer.restart()
            client.start()
            break
        case "no-protocol":
            pageStack.push(Qt.resolvedUrl("SettingsPage.qml"))
            break
        case "not-running":
            refresh()
            break
        case "none":
            if (receiveMode === "off") {
                client.setSetting("receiveMode", "app")
            }
            refresh()
            break
        }
    }
}
