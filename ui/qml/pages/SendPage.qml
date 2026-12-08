import QtQuick 2.0
import Sailfish.Silica 1.0
import Sailfish.Pickers 1.0

// Chooses what to send to one device. Accepting a picker or the text dialog starts the
// send and returns straight to the page below this one (the Nearby page); progress and
// result are shown by the service as notifications.
Page {
    id: page

    property string peerId
    property string peerName
    property var peerProtocols: []
    property string protocolsText
    // Protocol chosen from the device's "Send via" menu; preselects the "Via" box
    property string initialTransportId
    // Transport id from the "Via" box; empty lets the daemon choose
    property string transportId

    // False once the device has left the list of nearby devices
    readonly property bool peerPresent: client.available && client.peerCount >= 0
                                        && client.peer(peerId).id !== undefined
    readonly property var types: [
        //% "Pictures"
        {"name": qsTrId("media_share-me-type_pictures"), "icon": "icon-m-image", "picker": imagePicker},
        //% "Videos"
        {"name": qsTrId("media_share-me-type_videos"), "icon": "icon-m-video", "picker": videoPicker},
        //% "Documents"
        {"name": qsTrId("media_share-me-type_documents"), "icon": "icon-m-document", "picker": documentPicker},
        //% "Music"
        {"name": qsTrId("media_share-me-type_music"), "icon": "icon-m-music", "picker": musicPicker},
        //% "Other files"
        {"name": qsTrId("media_share-me-type_other"), "icon": "icon-m-file-other", "picker": filePicker},
        //% "Text"
        {"name": qsTrId("media_share-me-type_text"), "icon": "icon-m-note", "picker": null}
    ]

    objectName: "sendPage"
    allowedOrientations: Orientation.All

    SilicaFlickable {
        id: flickable

        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        Column {
            id: column

            width: flickable.width

            PageHeader {
                //% "Send to %1"
                title: qsTrId("media_share-he-send_to_peer").arg(page.peerName)
                description: page.protocolsText
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: implicitHeight + Theme.paddingMedium
                visible: !page.peerPresent
                wrapMode: Text.Wrap
                color: Theme.errorColor
                font.pixelSize: Theme.fontSizeSmall
                text: page.goneText()
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: implicitHeight + Theme.paddingMedium
                visible: page.peerPresent && client.channelHint !== ""
                         && page.peerProtocols.indexOf("airdrop") >= 0
                wrapMode: Text.Wrap
                color: Theme.secondaryHighlightColor
                font.pixelSize: Theme.fontSizeExtraSmall
                // A hint only: AirDrop keeps working, it may just not reach Apple devices
                text: client.channelHint
            }

            ComboBox {
                visible: page.peerProtocols.length > 1
                enabled: page.peerPresent
                //% "Via"
                label: qsTrId("media_share-la-via")
                menu: ContextMenu {
                    MenuItem {
                        property string protocolId: ""

                        //% "Automatic"
                        text: qsTrId("media_share-me-via_automatic")
                    }

                    Repeater {
                        model: page.peerProtocols

                        MenuItem {
                            property string protocolId: modelData

                            text: client.protocol(modelData).name || modelData
                        }
                    }
                }

                onCurrentItemChanged: {
                    if (currentItem) {
                        page.transportId = currentItem.protocolId
                    }
                }
                // Item 0 is "Automatic", the protocols follow in the order of peerProtocols
                Component.onCompleted: {
                    var index = page.peerProtocols.indexOf(page.initialTransportId)
                    if (page.initialTransportId !== "" && index >= 0) {
                        currentIndex = index + 1
                    }
                }
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: implicitHeight + Theme.paddingMedium
                visible: page.peerPresent
                wrapMode: Text.Wrap
                color: Theme.secondaryHighlightColor
                font.pixelSize: Theme.fontSizeExtraSmall
                //% "Choose what to send. Follow progress in notifications."
                text: qsTrId("media_share-la-send_page_hint")
            }

            // Borderless 2-column Silica icon grid for one-handed picking
            Grid {
                id: typeGrid

                width: parent.width
                columns: 2

                Repeater {
                    model: page.types

                    BackgroundItem {
                        id: tile

                        width: typeGrid.width / 2
                        height: Theme.itemSizeHuge
                        enabled: page.peerPresent
                        opacity: enabled ? 1.0 : Theme.opacityLow

                        onClicked: {
                            if (modelData.picker) {
                                pageStack.push(modelData.picker, page.returnProperties())
                            } else {
                                var properties = page.returnProperties()
                                properties["peerId"] = page.peerId
                                properties["peerName"] = page.peerName
                                properties["transportId"] = page.transportId
                                pageStack.push(Qt.resolvedUrl("SendTextDialog.qml"), properties)
                            }
                        }

                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 2 * Theme.paddingMedium
                            spacing: Theme.paddingSmall

                            Icon {
                                anchors.horizontalCenter: parent.horizontalCenter
                                source: "image://theme/" + modelData.icon
                                color: tile.highlighted ? Theme.highlightColor : Theme.primaryColor
                            }

                            Label {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                color: tile.highlighted ? Theme.highlightColor : Theme.primaryColor
                                truncationMode: TruncationMode.Fade
                                text: modelData.name
                            }
                        }
                    }
                }
            }
        }

        VerticalScrollDecorator {}
    }

    Component {
        id: imagePicker

        MultiImagePickerDialog {
            onAccepted: page.picked(selectedContent)
        }
    }

    Component {
        id: videoPicker

        MultiVideoPickerDialog {
            onAccepted: page.picked(selectedContent)
        }
    }

    Component {
        id: documentPicker

        MultiDocumentPickerDialog {
            onAccepted: page.picked(selectedContent)
        }
    }

    Component {
        id: musicPicker

        MultiMusicPickerDialog {
            onAccepted: page.picked(selectedContent)
        }
    }

    Component {
        id: filePicker

        MultiFilePickerDialog {
            onAccepted: page.picked(selectedContent)
        }
    }

    function goneText() {
        //% "%1 is no longer nearby"
        return qsTrId("media_share-la-peer_gone").arg(peerName)
    }

    // Dialog properties that make accepting a picker or the text dialog leave this page too:
    // the stack unwinds to the page this one was opened from.
    function returnProperties() {
        var destination = pageStack.previousPage(page)
        if (!destination) {
            return {}
        }
        return {
            "acceptDestinationAction": PageStackAction.Pop,
            "acceptDestination": destination
        }
    }

    function urlsOf(content) {
        var urls = []
        for (var i = 0; i < content.count; ++i) {
            urls.push(String(content.get(i).url))
        }
        return urls
    }

    function picked(content) {
        var urls = urlsOf(content)
        if (urls.length === 0) {
            return
        }
        if (!peerPresent) {
            // The device left while the picker was open: nothing is sent, say so
            Notices.show(goneText(), Notice.Long, Notice.Center)
            return
        }
        client.send(peerId, urls, transportId)
    }
}
