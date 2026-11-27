import QtQuick 2.0
import Sailfish.Silica 1.0

// On/off switch of one protocol. The switch position is always the state the service
// reports; a tap only asks for the change and shows the busy state until the answer arrives.
TextSwitch {
    id: root

    property string protocolId
    property string protocolName
    property bool protocolEnabled
    property string protocolState

    automaticCheck: false
    checked: protocolEnabled
    // A protocol that cannot run cannot be switched on, but it can still be switched off
    enabled: client.available && (protocolEnabled || protocolState !== "unavailable")
    busy: answerTimer.running

    onClicked: {
        if (busy) {
            return
        }
        if (protocolEnabled && inUse()) {
            var id = protocolId
            //: Remorse popup: the protocol is switched off when the timer runs out. %1 = protocol name
            //% "Switching off %1 and cancelling its transfer"
            Remorse.popupAction(pageStack.currentPage,
                                qsTrId("media_share-re-protocol_off").arg(protocolName),
                                function() { client.setProtocolEnabled(id, false) })
        } else {
            answerTimer.restart()
            client.setProtocolEnabled(protocolId, !protocolEnabled)
        }
    }
    onProtocolEnabledChanged: answerTimer.stop()

    // Ends the busy state when the service does not answer; the switch then shows the
    // unchanged state again.
    Timer {
        id: answerTimer

        interval: 4000
    }

    // True while a transfer runs over this protocol
    function inUse() {
        var list = client.activeTransfers
        if (list !== undefined && list !== null && list.length !== undefined) {
            for (var i = 0; i < list.length; ++i) {
                if (list[i].protocol === protocolId) {
                    return true
                }
            }
            return false
        }
        var transfer = client.activeTransfer
        return transfer.id !== undefined && transfer.protocol === protocolId
    }
}
