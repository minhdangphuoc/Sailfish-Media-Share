import QtQuick 2.0
import Sailfish.Silica 1.0
import "../components"
import "../components/TransferFormat.js" as TransferFormat

CoverBackground {
    id: cover

    // The oldest running transfer: the cover stays on it while others come and go
    readonly property var transfer: client.activeTransfer
    readonly property bool active: transfer.id !== undefined
    readonly property int otherTransfers: Math.max(0, client.activeTransferCount - 1)
    readonly property string receiveMode: client.settings.receiveMode || "off"
    // The mode to go back to when receiving is switched on again from the cover
    property string lastReceiveMode: "app"
    // The transfer the cancel action asked about; a second tap cancels only that one
    property string cancelId
    readonly property bool confirmingCancel: cancelConfirmTimer.running && active && cancelId === transfer.id

    onReceiveModeChanged: {
        if (receiveMode !== "off") {
            lastReceiveMode = receiveMode
        }
    }
    Component.onCompleted: {
        if (receiveMode !== "off") {
            lastReceiveMode = receiveMode
        }
    }

    Timer {
        id: cancelConfirmTimer

        // The cancel action asks once: a second tap within this time cancels
        interval: 3000
    }

    Column {
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: Theme.paddingLarge
            rightMargin: Theme.paddingLarge
            top: parent.top
            topMargin: Theme.paddingLarge
        }
        visible: cover.active
        spacing: Theme.paddingSmall

        ProgressRing {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width, Theme.itemSizeExtraLarge)
            indeterminate: !cover.active || TransferFormat.indeterminate(cover.transfer)
            running: cover.active && cover.status === Cover.Active
            value: indeterminate ? 0 : cover.transfer.percent / 100
            text: cover.active ? TransferFormat.shortStatus(cover.transfer) : ""
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 2
            truncationMode: TruncationMode.Fade
            font.pixelSize: Theme.fontSizeExtraSmall
            color: cover.confirmingCancel ? Theme.highlightColor : Theme.primaryColor
            text: cover.confirmingCancel
                  //% "Tap again to cancel"
                  ? qsTrId("media_share-la-cover_confirm_cancel")
                  : cover.active ? TransferFormat.title(cover.transfer) : ""
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            visible: cover.otherTransfers > 0 || client.pendingRequestCount > 0
            truncationMode: TruncationMode.Fade
            color: Theme.secondaryColor
            font.pixelSize: Theme.fontSizeExtraSmall
            text: cover.otherTransfers > 0
                  //: Cover: number of transfers running besides the one shown
                  //% "+%n more"
                  ? qsTrId("media_share-la-cover_more_transfers", cover.otherTransfers)
                  //% "%n request(s) waiting"
                  : qsTrId("media_share-la-cover_requests", client.pendingRequestCount)
        }
    }

    Column {
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: Theme.paddingLarge
            rightMargin: Theme.paddingLarge
            verticalCenter: parent.verticalCenter
            verticalCenterOffset: -Theme.paddingLarge
        }
        visible: !cover.active

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            visible: client.available
            color: Theme.highlightColor
            font.pixelSize: Theme.fontSizeHuge
            text: client.peerCount
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 3
            truncationMode: TruncationMode.Fade
            font.pixelSize: Theme.fontSizeSmall
            text: {
                if (!client.available) {
                    //% "Service not running"
                    return qsTrId("media_share-la-cover_no_service")
                }
                if (client.pendingRequestCount > 0) {
                    //% "%n request(s) waiting"
                    return qsTrId("media_share-la-cover_requests", client.pendingRequestCount)
                }
                //% "devices nearby"
                return qsTrId("media_share-la-cover_devices_nearby")
            }
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            visible: client.available
            color: Theme.secondaryColor
            font.pixelSize: Theme.fontSizeExtraSmall
            truncationMode: TruncationMode.Fade
            text: cover.receiveMode === "off"
                  //% "Receiving off"
                  ? qsTrId("media_share-la-cover_receiving_off")
                  : client.runningProtocols
        }
    }

    // One running transfer: cancel (asks once) and open the transfers page
    CoverActionList {
        enabled: cover.active && client.activeTransferCount === 1

        CoverAction {
            iconSource: "image://theme/icon-cover-cancel"

            onTriggered: {
                if (cover.confirmingCancel) {
                    cancelConfirmTimer.stop()
                    client.cancel(cover.cancelId)
                } else {
                    cover.cancelId = cover.transfer.id
                    cancelConfirmTimer.restart()
                }
            }
        }

        CoverAction {
            iconSource: "image://theme/icon-cover-next"

            onTriggered: window.showTransfers(cover.transfer.id)
        }
    }

    // Several running transfers: the cover does not choose one to cancel
    CoverActionList {
        enabled: cover.active && client.activeTransferCount !== 1

        CoverAction {
            iconSource: "image://theme/icon-cover-next"

            onTriggered: window.showTransfers(cover.transfer.id)
        }
    }

    CoverActionList {
        enabled: !cover.active

        CoverAction {
            iconSource: "image://theme/icon-cover-refresh"

            onTriggered: client.refreshPeers()
        }

        CoverAction {
            // Receive on or off. Switching on returns to the mode used before, never to a
            // wider one.
            iconSource: cover.receiveMode === "off"
                        ? "image://theme/icon-cover-play"
                        : "image://theme/icon-cover-pause"

            onTriggered: client.setSetting("receiveMode",
                                           cover.receiveMode === "off" ? cover.lastReceiveMode : "off")
        }
    }
}
