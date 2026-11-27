import QtQuick 2.0
import Sailfish.Silica 1.0

// Placeholder for an empty list that sits in the normal flow of a Column (for example a list
// header), so it never overlaps other header content in landscape. Shows a title, optional
// advice lines, an optional busy indicator and one optional action button.
Column {
    id: root

    property alias text: titleLabel.text
    // Advice lines, one paragraph each
    property var hints: []
    property bool busy
    property string buttonText

    signal buttonClicked()

    spacing: Theme.paddingLarge

    Item {
        width: 1
        height: Theme.paddingLarge
    }

    BusyIndicator {
        x: (parent.width - width) / 2
        visible: root.busy
        size: BusyIndicatorSize.Large
        running: root.busy && root.visible && Qt.application.active
    }

    InfoLabel {
        id: titleLabel
    }

    Repeater {
        model: root.hints

        Label {
            x: Theme.horizontalPageMargin
            width: root.width - 2 * Theme.horizontalPageMargin
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Theme.secondaryHighlightColor
            font.pixelSize: Theme.fontSizeSmall
            text: modelData
        }
    }

    Button {
        x: (parent.width - width) / 2
        visible: root.buttonText !== ""
        text: root.buttonText

        onClicked: root.buttonClicked()
    }

    Item {
        width: 1
        height: Theme.paddingLarge
    }
}
