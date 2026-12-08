import QtQuick 2.0
import Sailfish.Silica 1.0
import "receivemode.js" as ReceiveMode

// Receive mode selector that always shows the mode the service reports.
ComboBox {
    id: root

    readonly property string mode: client.settings.receiveMode || "off"

    //% "Receive"
    label: qsTrId("media_share-la-receive")
    description: mode === "app"
                 //: Explanation under the Receive selector when receiving is enabled while the app is open
                 //% "Hides when the app is closed or the screen is locked. Active transfers finish in the background."
                 ? qsTrId("media_share-la-receive_app_desc")
                 : ""
    currentIndex: Math.max(0, ReceiveMode.modes.indexOf(mode))
    menu: ContextMenu {
        MenuItem {
            text: ReceiveMode.label("off")

            onClicked: root.select("off")
        }

        MenuItem {
            text: ReceiveMode.label("app")

            onClicked: root.select("app")
        }
    }

    // A combo box sets currentIndex itself when an item is tapped, which removes the binding
    // above. The index is therefore applied again on every settings change (for example when
    // the 10-minute mode ends), and once more a moment after a tap in case the service
    // refused the change and sent nothing.
    onModeChanged: sync()

    Connections {
        target: client

        onSettingsChanged: root.sync()
    }

    Timer {
        id: confirmTimer

        interval: 2000

        onTriggered: root.sync()
    }

    function select(newMode) {
        client.setSetting("receiveMode", newMode)
        confirmTimer.restart()
    }

    function sync() {
        var index = Math.max(0, ReceiveMode.modes.indexOf(mode))
        if (currentIndex !== index) {
            currentIndex = index
        }
    }
}
