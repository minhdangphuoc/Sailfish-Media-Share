import QtQuick 2.0
import Sailfish.Silica 1.0
import Sailfish.Pickers 1.0
import "../components"

Page {
    id: page

    allowedOrientations: Orientation.All

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        Column {
            id: column

            width: parent.width

            PageHeader {
                //% "Settings"
                title: qsTrId("media_share-he-settings")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: implicitHeight + Theme.paddingLarge
                visible: !client.available
                wrapMode: Text.Wrap
                color: Theme.errorColor
                font.pixelSize: Theme.fontSizeSmall
                //% "Settings are unavailable while the Media Share service is stopped."
                text: qsTrId("media_share-la-settings_no_service")
            }

            SectionHeader {
                //% "Receiving"
                text: qsTrId("media_share-se-receiving")
            }

            ReceiveModeBox {
                enabled: client.available
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: implicitHeight + Theme.paddingMedium
                wrapMode: Text.Wrap
                color: Theme.secondaryColor
                font.pixelSize: Theme.fontSizeExtraSmall
                //% "Accept or decline incoming files in notifications. Nothing is saved until you accept."
                text: qsTrId("media_share-la-receive_notification_hint")
            }

            PasswordField {
                id: pinField

                width: parent.width
                enabled: client.available
                // The service refuses a longer PIN
                maximumLength: 32
                //% "LocalSend PIN"
                label: qsTrId("media_share-la-localsend_pin")
                //% "LocalSend PIN (not set)"
                placeholderText: qsTrId("media_share-ph-localsend_pin_not_set")
                //% "Senders must enter this PIN to offer files through LocalSend. Up to 32 characters. Leave empty for no PIN."
                description: qsTrId("media_share-la-localsend_pin_description")
                text: client.settings.pin || ""
                EnterKey.iconSource: "image://theme/icon-m-enter-close"

                EnterKey.onClicked: focus = false
                // Commit on Enter and when focus leaves the field
                onActiveFocusChanged: {
                    if (!activeFocus && text !== (client.settings.pin || "")) {
                        client.setSetting("pin", text)
                    }
                }
            }

            SectionHeader {
                //% "This device"
                text: qsTrId("media_share-se-this_device")
            }

            TextField {
                id: nameField

                width: parent.width
                enabled: client.available
                //% "Device name"
                label: qsTrId("media_share-la-device_name")
                placeholderText: label
                //% "Shown on nearby devices."
                description: qsTrId("media_share-la-device_name_description")
                text: client.settings.deviceName || ""
                EnterKey.iconSource: "image://theme/icon-m-enter-close"

                EnterKey.onClicked: focus = false
                // Commit on Enter and when focus leaves the field; an empty name is not sent
                onActiveFocusChanged: {
                    if (activeFocus) {
                        return
                    }
                    var name = text.trim()
                    if (name === "") {
                        text = client.settings.deviceName || ""
                    } else if (name !== client.settings.deviceName) {
                        client.setSetting("deviceName", name)
                    }
                }
            }

            SectionHeader {
                //% "Sharing methods"
                text: qsTrId("media_share-se-protocols")
            }

            Repeater {
                model: client.protocols

                Row {
                    width: column.width

                    ProtocolSwitch {
                        width: parent.width - detailsButton.width
                        protocolId: model.id
                        protocolName: model.name
                        protocolEnabled: model.enabled
                        protocolState: model.state
                        text: model.experimental
                              //: Name of a protocol whose support is experimental. %1 = protocol name, for example AirDrop
                              //% "%1 (experimental)"
                              ? qsTrId("media_share-la-protocol_experimental").arg(model.name)
                              : model.name
                        // State word and the reason the service gives, for example why the protocol cannot run
                        description: model.statusText
                    }

                    IconButton {
                        id: detailsButton

                        anchors.verticalCenter: parent.verticalCenter
                        icon.source: "image://theme/icon-m-right"

                        onClicked: pageStack.push(Qt.resolvedUrl("ProtocolPage.qml"), {"protocolId": model.id})
                    }
                }
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: implicitHeight + Theme.paddingMedium
                wrapMode: Text.Wrap
                color: Theme.secondaryColor
                font.pixelSize: Theme.fontSizeExtraSmall
                //% "Sharing runs while the app is open, receiving is on, or a transfer is active."
                text: qsTrId("media_share-la-protocols_hint")
            }

            SectionHeader {
                //% "Storage"
                text: qsTrId("media_share-se-storage")
            }

            ValueButton {
                enabled: client.available
                //% "Save folder"
                label: qsTrId("media_share-la-save_folder")
                // Only the last two parts of the path: they are the informative ones and they fit
                value: page.shortPath(client.settings.saveDir || "")

                onClicked: {
                    var dialog = pageStack.push(folderPicker)
                    dialog.accepted.connect(function() {
                        client.setSetting("saveDir", dialog.selectedPath)
                    })
                }
            }

            TextSwitch {
                enabled: client.available
                automaticCheck: false
                checked: !!client.settings.sortPictures
                //% "Sort pictures into Pictures"
                text: qsTrId("media_share-sw-sort_pictures")
                //% "Received pictures are moved to Pictures/MediaShare instead of the save folder."
                description: qsTrId("media_share-la-sort_pictures_description")

                onClicked: client.setSetting("sortPictures", !checked)
            }

            SectionHeader {
                //% "About"
                text: qsTrId("media_share-se-about")
            }

            ValueButton {
                //% "About Media Share"
                label: qsTrId("media_share-la-about")

                onClicked: pageStack.push(Qt.resolvedUrl("AboutPage.qml"))
            }
        }

        VerticalScrollDecorator {}
    }

    // The text fields keep what the user typed, so they do not follow a binding. When the
    // service reports a setting (also after it refused or changed a value), a field that is
    // not being edited shows the reported value again.
    Connections {
        target: client

        onSettingsChanged: {
            if (!nameField.activeFocus) {
                nameField.text = client.settings.deviceName || ""
            }
            if (!pinField.activeFocus) {
                pinField.text = client.settings.pin || ""
            }
        }
    }

    Component {
        id: folderPicker

        FolderPickerDialog {
            //% "Save folder"
            title: qsTrId("media_share-he-save_folder")
            path: client.settings.saveDir || StandardPaths.download
        }
    }

    function shortPath(path) {
        var parts = String(path).split("/").filter(function(part) { return part !== "" })
        if (parts.length <= 2) {
            return String(path)
        }
        return "…/" + parts.slice(-2).join("/")
    }
}
