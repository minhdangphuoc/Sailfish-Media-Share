import QtQuick 2.0
import Sailfish.Silica 1.0

// Text to send to one device. The page that opens the dialog sets acceptDestination so
// that accepting returns to the Nearby page; the service then shows the progress.
Dialog {
    id: dialog

    property string peerId
    property string peerName
    // Protocol chosen in the "Via" box of the send page; empty lets the daemon choose
    property string transportId

    readonly property bool peerPresent: client.available && client.peerCount >= 0
                                        && client.peer(peerId).id !== undefined
    // Read by the application window: a page with typed text is never closed by a route
    // the user did not take in the app (a notification tap)
    readonly property bool hasUnsavedInput: textArea.text.length > 0

    canAccept: textArea.text.trim().length > 0 && peerPresent
    allowedOrientations: Orientation.All

    // The service has no protocol choice for text yet: the client accepts transportId and
    // lets the service choose
    onAccepted: client.sendText(peerId, textArea.text, transportId)

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height

        Column {
            id: column

            width: parent.width

            DialogHeader {
                //% "Send"
                acceptText: qsTrId("media_share-ac-send")
                //: Title of the dialog where text for another device is typed. %1 = device name
                //% "Text for %1"
                title: qsTrId("media_share-he-text_for_peer").arg(dialog.peerName)
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: implicitHeight + Theme.paddingMedium
                visible: !dialog.peerPresent
                wrapMode: Text.Wrap
                color: Theme.errorColor
                font.pixelSize: Theme.fontSizeSmall
                //% "%1 is no longer nearby"
                text: qsTrId("media_share-la-peer_gone").arg(dialog.peerName)
            }

            TextArea {
                id: textArea

                width: parent.width
                focus: true
                //% "Text to send"
                label: qsTrId("media_share-la-text_to_send")
                placeholderText: label
            }
        }

        VerticalScrollDecorator {}
    }
}
