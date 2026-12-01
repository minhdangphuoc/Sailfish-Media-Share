import QtQuick 2.0
import Sailfish.Silica 1.0
import "../components"

Page {
    id: page

    property string protocolId
    property var protocol: client.protocol(protocolId)
    property var testResult: ({})
    property bool testing

    readonly property bool tested: testResult.ok !== undefined
    readonly property bool isAirDrop: protocolId === "airdrop"
    readonly property string protocolState: protocol.state || ""

    allowedOrientations: Orientation.All

    Connections {
        target: client.protocols

        onDataChanged: page.protocol = client.protocol(page.protocolId)
        onModelReset: page.protocol = client.protocol(page.protocolId)
        onRowsInserted: page.protocol = client.protocol(page.protocolId)
    }

    Connections {
        target: client

        onSelfTestFinished: {
            if (protocolId === page.protocolId) {
                page.testResult = result
                page.testing = false
                testTimer.stop()
            }
        }
        onAvailableChanged: {
            page.protocol = client.protocol(page.protocolId)
            if (!client.available) {
                page.testing = false
                testTimer.stop()
            }
        }
    }

    // Ends the "Testing" state when the service never answers (for example a D-Bus error)
    Timer {
        id: testTimer

        interval: 30000

        onTriggered: page.testing = false
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        Column {
            id: column

            width: parent.width

            PageHeader {
                title: page.protocol.name || page.protocolId
                description: page.stateText()
            }

            ProtocolSwitch {
                protocolId: page.protocolId
                protocolName: page.protocol.name || page.protocolId
                protocolEnabled: !!page.protocol.enabled
                protocolState: page.protocolState
                //: Switch that turns one protocol on or off
                //% "Use for sharing"
                text: qsTrId("media_share-sw-protocol_use")
                description: page.protocol.reasonText || (page.isAirDrop ? qsTrId("media_share-la-receive_app_desc") : "")
            }

            SectionHeader {
                //% "Setup check"
                text: qsTrId("media_share-se-self_test")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: implicitHeight + Theme.paddingLarge
                wrapMode: Text.Wrap
                color: Theme.secondaryColor
                font.pixelSize: Theme.fontSizeSmall
                //% "Checks this device’s setup. Does not test discovery or transfers with other devices."
                text: qsTrId("media_share-la-self_test_description")
            }

            Button {
                x: (parent.width - width) / 2
                enabled: !page.testing && client.available
                //% "Check setup"
                text: qsTrId("media_share-bu-self_test")

                onClicked: {
                    page.testing = true
                    page.testResult = ({})
                    testTimer.restart()
                    client.runSelfTest(page.protocolId)
                }
            }

            Item {
                width: parent.width
                height: Theme.itemSizeSmall
                visible: page.testing

                BusyIndicator {
                    id: testIndicator

                    x: Theme.horizontalPageMargin
                    anchors.verticalCenter: parent.verticalCenter
                    size: BusyIndicatorSize.Small
                    running: page.testing
                }

                Label {
                    anchors {
                        left: testIndicator.right
                        leftMargin: Theme.paddingMedium
                        right: parent.right
                        rightMargin: Theme.horizontalPageMargin
                        verticalCenter: parent.verticalCenter
                    }
                    color: Theme.secondaryHighlightColor
                    truncationMode: TruncationMode.Fade
                    //% "Testing…"
                    text: qsTrId("media_share-la-self_test_running")
                }
            }

            Item {
                width: parent.width
                height: Theme.itemSizeSmall
                visible: page.tested && !page.testing

                Icon {
                    id: resultIcon

                    x: Theme.horizontalPageMargin
                    anchors.verticalCenter: parent.verticalCenter
                    source: page.testResult.ok ? "image://theme/icon-m-accept" : "image://theme/icon-m-cancel"
                    color: page.testResult.ok ? Theme.highlightColor : Theme.errorColor
                }

                Label {
                    anchors {
                        left: resultIcon.right
                        leftMargin: Theme.paddingMedium
                        right: parent.right
                        rightMargin: Theme.horizontalPageMargin
                        verticalCenter: parent.verticalCenter
                    }
                    color: page.testResult.ok ? Theme.highlightColor : Theme.errorColor
                    truncationMode: TruncationMode.Fade
                    text: page.testResult.ok
                          //% "Setup check passed"
                          ? qsTrId("media_share-la-self_test_passed")
                          //% "Setup check failed"
                          : qsTrId("media_share-la-self_test_failed")
                }
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: implicitHeight + Theme.paddingMedium
                visible: page.tested && !page.testing && !page.testResult.ok && !!page.testResult.reasonText
                wrapMode: Text.Wrap
                color: Theme.secondaryHighlightColor
                font.pixelSize: Theme.fontSizeSmall
                text: page.testResult.reasonText || ""
            }

            // The single checks as the service reports them ("name: result")
            Repeater {
                model: page.tested && !page.testing && page.testResult.checks ? page.testResult.checks : []

                DetailItem {
                    label: page.checkName(modelData)
                    value: page.checkValue(modelData)
                }
            }
        }

        VerticalScrollDecorator {}
    }

    function stateText() {
        if (!client.available) {
            //% "Media Share service is not running"
            return qsTrId("media_share-ph-no_service")
        }
        switch (protocolState) {
        case "running":
            //: State of a protocol: it runs and can be used
            //% "Ready"
            return qsTrId("media_share-la-protocol_ready")
        case "degraded":
            //: State of a protocol: it runs, but not everything works
            //% "Limited"
            return qsTrId("media_share-la-protocol_limited")
        case "starting":
            //% "Starting…"
            return qsTrId("media_share-la-protocol_starting")
        case "stopping":
            //% "Stopping…"
            return qsTrId("media_share-la-protocol_stopping")
        case "unavailable":
            //: State of a protocol: it cannot run on this device now
            //% "Not available"
            return qsTrId("media_share-la-protocol_unavailable")
        }
        return protocol.enabled
                //: State of a protocol that is switched on but not needed at the moment
                //% "Switched on. It starts when it is needed."
                ? qsTrId("media_share-la-protocol_idle")
                //% "Switched off"
                : qsTrId("media_share-la-protocol_off")
    }

    function checkName(check) {
        var text = String(check)
        var i = text.lastIndexOf(": ")
        return i > 0 ? text.substring(0, i) : text
    }

    function checkValue(check) {
        var text = String(check)
        var i = text.lastIndexOf(": ")
        return i > 0 ? text.substring(i + 2) : ""
    }
}
