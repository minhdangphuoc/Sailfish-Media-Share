import QtQuick 2.0
import Sailfish.Silica 1.0

// Progress circle with a text in the middle. In indeterminate mode the circle fills again
// and again; ProgressCircle swaps its two colours on each round, so it reads as a busy state
// and not as a fraction.
Item {
    id: ring

    // 0..1, used when not indeterminate
    property real value
    property bool indeterminate
    // Set to false while the ring is not on screen to stop the animation
    property bool running: true
    property alias text: label.text

    width: Theme.itemSizeHuge
    height: width

    ProgressCircle {
        id: circle

        anchors.fill: parent
        visible: !ring.indeterminate
        // Fixed colours: ProgressCircle swaps its defaults whenever the value goes down,
        // which happens here when another transfer takes over the ring.
        progressColor: Theme.highlightColor
        backgroundColor: Theme.highlightDimmerColor
        value: ring.value
    }

    ProgressCircle {
        anchors.fill: parent
        visible: ring.indeterminate

        NumberAnimation on value {
            from: 0
            to: 1
            duration: 2500
            loops: Animation.Infinite
            running: ring.indeterminate && ring.running
        }
    }

    Label {
        id: label

        anchors.centerIn: parent
        width: parent.width - 2 * (circle.borderWidth + Theme.paddingMedium)
        horizontalAlignment: Text.AlignHCenter
        color: Theme.highlightColor
        font.pixelSize: Theme.fontSizeMedium
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: Theme.fontSizeTiny
    }
}
