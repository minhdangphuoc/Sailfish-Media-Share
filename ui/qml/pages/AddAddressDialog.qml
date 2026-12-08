import QtQuick 2.0
import Sailfish.Silica 1.0

// Adds a LocalSend device by its IP address when it is not found by itself.
Dialog {
    id: dialog

    // Devices are added through LocalSend, which must be running for the lookup.
    // channelHint is read only so that the binding follows protocol changes.
    readonly property bool localSendRunning: {
        var revision = client.channelHint
        var state = client.protocol("localsend").state
        return client.available && (state === "running" || state === "degraded")
    }
    // Read by the application window: a page with typed text is never closed by a route
    // the user did not take in the app (a notification tap)
    readonly property bool hasUnsavedInput: addressField.text.length > 0

    canAccept: addressField.text.length > 0 && addressField.acceptableInput && localSendRunning
    allowedOrientations: Orientation.All

    onAccepted: client.addPeerByAddress(addressField.text)

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height

        Column {
            id: column

            width: parent.width

            DialogHeader {
                //% "Add"
                acceptText: qsTrId("media_share-ac-add")
                //% "Add by IP address"
                title: qsTrId("media_share-he-add_by_ip")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: implicitHeight + Theme.paddingMedium
                visible: !dialog.localSendRunning
                wrapMode: Text.Wrap
                color: Theme.errorColor
                font.pixelSize: Theme.fontSizeSmall
                //% "LocalSend is not running, so a device cannot be added now. Check that LocalSend is switched on in Settings and that Wi-Fi is connected."
                text: qsTrId("media_share-la-address_needs_localsend")
            }

            TextField {
                id: addressField

                width: parent.width
                focus: true
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhPreferNumbers
                // IPv4 in dotted form, or an IPv6 address (hexadecimal groups with colons)
                validator: RegExpValidator {
                    regExp: /^((25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)(\.(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)){3}|[0-9a-fA-F]{0,4}(:[0-9a-fA-F]{0,4}){2,7})$/
                }
                //% "IP address"
                label: qsTrId("media_share-la-ip_address")
                placeholderText: label
                //% "For a device that runs LocalSend on the same network but is not listed. Example: 192.168.1.20"
                description: qsTrId("media_share-la-ip_address_description")
                EnterKey.enabled: dialog.canAccept
                EnterKey.iconSource: "image://theme/icon-m-enter-accept"

                EnterKey.onClicked: dialog.accept()
            }
        }

        VerticalScrollDecorator {}
    }
}
