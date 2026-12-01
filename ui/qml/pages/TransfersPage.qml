import QtQuick 2.0
import Sailfish.Silica 1.0
import "../components"

// The one transfers view of the app: every send and receive of this session as a card,
// newest first, including requests waiting for an answer and finished transfers until they
// are removed. Opened only through window.showTransfers(); leaving it is a plain back step.
Page {
    id: page

    // The transfer to scroll to, "" for none
    property string focusId
    // The focused transfer is not listed yet, or the page is not on screen yet
    property bool _focusPending

    readonly property int finishedCount: client.transferCount - client.activeTransferCount
                                         - client.pendingRequestCount

    objectName: "transfersPage"
    allowedOrientations: Orientation.All

    onFocusIdChanged: {
        _focusPending = focusId !== ""
        showFocused()
    }
    onStatusChanged: showFocused()
    Component.onCompleted: client.loadHistory()

    Connections {
        target: client.transfers

        onCountChanged: page.showFocused()
    }

    SilicaListView {
        id: listView

        anchors.fill: parent
        model: client.transfers

        header: Column {
            width: listView.width

            PageHeader {
                //% "Transfers"
                title: qsTrId("media_share-he-transfers")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: implicitHeight + Theme.paddingLarge
                visible: !client.available && listView.count > 0
                wrapMode: Text.Wrap
                color: Theme.secondaryHighlightColor
                font.pixelSize: Theme.fontSizeSmall
                //% "Media Share service is not running"
                text: qsTrId("media_share-ph-no_service")
            }
        }

        delegate: ListItem {
            id: item

            readonly property var transfer: model.transfer
            readonly property string transferId: model.id
            readonly property string phase: transfer.phase || ""
            readonly property bool finished: !!transfer.finished
            readonly property bool request: phase === "awaiting-user"
            readonly property bool running: !finished && !request
            // An unsuccessful send that can be repeated: the daemon says so (canRetry), or, with
            // a daemon that does not say, this app still knows the files or the text
            readonly property bool retryOffered: finished && phase !== "done" && transfer.direction === "send"
                                                 && (transfer.canRetry !== undefined
                                                     ? !!transfer.canRetry
                                                     : (transfer.text !== undefined
                                                        || (!!transfer.urls && transfer.urls.length > 0)))
            // peerCount is read so that the binding follows devices coming and going
            readonly property bool peerNearby: client.peerCount >= 0 && !!transfer.peerId
                                               && client.peer(transfer.peerId).id !== undefined
            // The saved file of a finished receive of exactly one file, "" otherwise
            readonly property string savedPath: phase === "done" && transfer.direction === "receive"
                                                && !!transfer.files && transfer.files.length === 1
                                                ? (transfer.files[0].path || "") : ""

            contentHeight: content.height + 2 * Theme.paddingMedium
            // A waiting request has its two buttons and nothing for a menu
            menu: request ? null : contextMenu

            onClicked: {
                if (card.expandable) {
                    card.expanded = !card.expanded
                }
            }

            Column {
                id: content

                y: Theme.paddingMedium
                width: parent.width
                spacing: Theme.paddingMedium

                TransferProgressCard {
                    id: card

                    width: parent.width
                    transfer: item.transfer
                    highlighted: item.highlighted
                }

                Label {
                    x: Theme.horizontalPageMargin
                    width: parent.width - 2 * Theme.horizontalPageMargin
                    visible: item.retryOffered && !item.peerNearby
                    wrapMode: Text.Wrap
                    color: Theme.secondaryColor
                    font.pixelSize: Theme.fontSizeExtraSmall
                    //% "%1 is no longer nearby"
                    text: qsTrId("media_share-la-peer_not_nearby").arg(item.transfer.peerName || "")
                }

                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: item.request || item.running || item.retryOffered || item.savedPath !== ""
                    spacing: Theme.paddingLarge

                    Button {
                        visible: item.request
                        enabled: client.available
                        preferredWidth: Theme.buttonWidthSmall
                        //% "Decline"
                        text: qsTrId("media_share-ac-decline")

                        onClicked: client.reject(item.transferId)
                    }

                    Button {
                        visible: item.request
                        enabled: client.available
                        preferredWidth: Theme.buttonWidthSmall
                        //% "Accept"
                        text: qsTrId("media_share-ac-accept")

                        onClicked: client.accept(item.transferId)
                    }

                    Button {
                        visible: item.running
                        //% "Cancel transfer"
                        text: qsTrId("media_share-bu-cancel_transfer")

                        onClicked: item.cancelTransfer()
                    }

                    Button {
                        visible: item.retryOffered
                        enabled: item.peerNearby && client.available
                        //% "Try again"
                        text: qsTrId("media_share-bu-try_again")

                        onClicked: client.retry(item.transferId)
                    }

                    Button {
                        visible: item.savedPath !== ""
                        //: Opens the received file in the application for its type
                        //% "Open"
                        text: qsTrId("media_share-bu-open_file")

                        onClicked: client.openFile(item.savedPath)
                    }
                }
            }

            Separator {
                anchors.bottom: parent.bottom
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                color: Theme.primaryColor
                horizontalAlignment: Qt.AlignHCenter
            }

            Component {
                id: contextMenu

                ContextMenu {
                    MenuItem {
                        visible: item.running
                        //% "Cancel transfer"
                        text: qsTrId("media_share-bu-cancel_transfer")

                        onClicked: item.cancelTransfer()
                    }

                    MenuItem {
                        visible: item.finished
                        //% "Remove from list"
                        text: qsTrId("media_share-me-remove_transfer")

                        onClicked: client.dismiss(item.transferId)
                    }
                }
            }

            function cancelTransfer() {
                // The delegate may be gone when the remorse timer ends: keep only the id
                var id = transferId
                //: Remorse text while a transfer is about to be cancelled
                //% "Cancelling transfer"
                remorseAction(qsTrId("media_share-re-cancelling_transfer"), function() {
                    // It may have finished by itself in the meantime
                    if (client.transfer(id).finished === false) {
                        client.cancel(id)
                    }
                })
            }
        }

        footer: Column {
            width: listView.width
            visible: client.available && client.history.count > 0

            SectionHeader {
                //% "History"
                text: qsTrId("media_share-he-history")
            }

            Repeater {
                model: Math.min(5, client.history.count)

                BackgroundItem {
                    id: historyRow

                    readonly property var entry: typeof client.history.get === "function"
                                                 ? client.history.get(index) : ({})
                    readonly property bool received: entry && entry.direction !== "send"
                    readonly property var paths: entry && entry.paths ? entry.paths : []

                    width: listView.width
                    height: Theme.itemSizeMedium

                    onClicked: {
                        if (received && paths.length === 1) {
                            client.openFile(paths[0])
                        } else {
                            pageStack.push(Qt.resolvedUrl("HistoryPage.qml"))
                        }
                    }

                    Icon {
                        id: historyIcon

                        x: Theme.horizontalPageMargin
                        anchors.verticalCenter: parent.verticalCenter
                        source: historyRow.received ? "image://theme/icon-m-download"
                                                    : "image://theme/icon-m-upload"
                        color: historyRow.highlighted ? Theme.highlightColor : Theme.primaryColor
                    }

                    Column {
                        anchors {
                            left: historyIcon.right
                            leftMargin: Theme.paddingLarge
                            right: parent.right
                            rightMargin: Theme.horizontalPageMargin
                            verticalCenter: parent.verticalCenter
                        }

                        Label {
                            width: parent.width
                            truncationMode: TruncationMode.Fade
                            color: historyRow.highlighted ? Theme.highlightColor : Theme.primaryColor
                            text: historyRow.entry ? (historyRow.entry.summary || "") : ""
                        }

                        Label {
                            width: parent.width
                            truncationMode: TruncationMode.Fade
                            font.pixelSize: Theme.fontSizeExtraSmall
                            color: historyRow.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                            text: historyRow.entry
                                  ? ((historyRow.entry.peerName || "") + " · "
                                     + (historyRow.entry.protocolName || "") + " · "
                                     + (historyRow.entry.timeText || ""))
                                  : ""
                        }
                    }
                }
            }

            BackgroundItem {
                width: listView.width
                height: Theme.itemSizeSmall
                visible: client.history.count > 5

                onClicked: pageStack.push(Qt.resolvedUrl("HistoryPage.qml"))

                Label {
                    x: Theme.horizontalPageMargin
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.highlightColor
                    font.pixelSize: Theme.fontSizeSmall
                    //% "History"
                    text: qsTrId("media_share-he-history")
                }
            }
        }

        PullDownMenu {
            visible: page.finishedCount > 0 || client.history.count > 0

            MenuItem {
                visible: client.history.count > 0
                //% "History"
                text: qsTrId("media_share-me-history")

                onClicked: pageStack.push(Qt.resolvedUrl("HistoryPage.qml"))
            }

            MenuItem {
                visible: page.finishedCount > 0
                //% "Clear finished transfers"
                text: qsTrId("media_share-me-clear_finished")

                onClicked: client.dismissFinished()
            }
        }

        ViewPlaceholder {
            enabled: listView.count === 0 && client.history.count === 0
            //% "No transfers"
            text: qsTrId("media_share-ph-no_transfers")
            hintText: client.available
                      //% "Incoming requests and transfer progress appear here and in notifications."
                      ? qsTrId("media_share-ph-no_transfers_hint")
                      //% "Media Share service is not running"
                      : qsTrId("media_share-ph-no_service")
        }

        VerticalScrollDecorator {}
    }

    // Called by window.showTransfers() when the page already exists; also scrolls again to a
    // transfer that is already the focused one.
    function showTransfer(id) {
        focusId = id
        _focusPending = id !== ""
        showFocused()
    }

    function showFocused() {
        if (!_focusPending || status === PageStatus.Inactive) {
            return
        }
        var row = client.transfers.indexOf(focusId)
        if (row < 0) {
            // Not loaded yet (the app was just started): tried again when the list changes
            return
        }
        _focusPending = false
        listView.positionViewAtIndex(row, ListView.Contain)
    }
}
