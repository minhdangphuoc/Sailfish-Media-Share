import QtQuick 2.0
import Sailfish.Silica 1.0

// One nearby device: icon, name, a badge per protocol and an optional status line.
// The share sheet cannot import this file; keep its device rows in step by review.
ListItem {
    id: root

    property string name
    property string deviceType
    // One entry per protocol the device speaks: { "id": string, "name": string, "limited": bool }
    property var badges: []
    // Shown under the badges, for example why a protocol is limited
    property string statusText
    // A send to this device was just started from this row
    property bool busy

    // Chosen from the long-press menu, which exists when the device speaks several protocols
    signal viaSelected(string protocolId)

    contentHeight: Math.max(Theme.itemSizeMedium, textColumn.height + 2 * Theme.paddingMedium)
    menu: badges.length > 1 ? viaMenu : null

    Icon {
        id: deviceIcon

        x: Theme.horizontalPageMargin
        anchors.verticalCenter: parent.verticalCenter
        source: root.iconFor(root.deviceType)
        color: root.highlighted ? Theme.highlightColor : Theme.primaryColor
        opacity: root.enabled ? 1.0 : Theme.opacityHigh
    }

    Column {
        id: textColumn

        anchors {
            left: deviceIcon.right
            leftMargin: Theme.paddingLarge
            right: rightIndicator.left
            rightMargin: Theme.paddingMedium
            verticalCenter: parent.verticalCenter
        }
        spacing: Theme.paddingSmall / 2
        opacity: root.enabled ? 1.0 : Theme.opacityHigh

        Label {
            width: parent.width
            color: root.highlighted ? Theme.highlightColor : Theme.primaryColor
            truncationMode: TruncationMode.Fade
            text: root.name
        }

        Label {
            width: parent.width
            visible: text !== ""
            truncationMode: TruncationMode.Fade
            color: root.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
            font.pixelSize: Theme.fontSizeExtraSmall
            text: root.protocolsLine()
        }

        Label {
            width: parent.width
            visible: text !== ""
            wrapMode: Text.Wrap
            maximumLineCount: 2
            truncationMode: TruncationMode.Elide
            color: root.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
            font.pixelSize: Theme.fontSizeExtraSmall
            text: root.statusText
        }
    }

    Item {
        id: rightIndicator

        anchors {
            right: parent.right
            rightMargin: Theme.horizontalPageMargin
            verticalCenter: parent.verticalCenter
        }
        width: root.busy ? busyIndicator.width : chevronIcon.width
        height: root.busy ? busyIndicator.height : chevronIcon.height

        BusyIndicator {
            id: busyIndicator

            anchors.centerIn: parent
            size: BusyIndicatorSize.Small
            running: root.busy
        }

        Icon {
            id: chevronIcon

            anchors.centerIn: parent
            visible: !root.busy
            source: "image://theme/icon-m-right"
            color: root.highlighted ? Theme.highlightColor : Theme.secondaryColor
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
        id: viaMenu

        ContextMenu {
            Repeater {
                model: root.badges

                MenuItem {
                    //: Long-press menu of a nearby device. %1 = protocol name, for example LocalSend
                    //% "Send via %1"
                    text: qsTrId("media_share-me-send_via").arg(modelData.name)

                    onClicked: root.viaSelected(modelData.id)
                }
            }
        }
    }

    function protocolsLine() {
        if (!badges || badges.length === 0) {
            return ""
        }
        var parts = []
        for (var i = 0; i < badges.length; ++i) {
            var entry = badges[i]
            parts.push(entry.limited
                       //: Protocol badge of a nearby device: the protocol works with limits. %1 = protocol name
                       //% "%1 · limited"
                       ? qsTrId("media_share-la-badge_limited").arg(entry.name)
                       : entry.name)
        }
        return parts.join(" · ")
    }

    function iconFor(type) {
        switch (String(type).toLowerCase()) {
        case "desktop":
        case "laptop":
        case "computer":
        case "web":
        case "headless":
        case "server":
            return "image://theme/icon-m-computer"
        }
        return "image://theme/icon-m-device"
    }
}
