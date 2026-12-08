import QtQuick 2.0
import Sailfish.Silica 1.0
import "TransferFormat.js" as TransferFormat
import "TransferErrors.js" as TransferErrors

// The one visual for a transfer: a waiting request, a running send or receive, or its result.
// It only shows; Accept, Cancel, Try again and the like belong to the item that hosts the card.
Column {
    id: card

    // A row of client.transfers (see TransferFormat.js for the fields)
    property var transfer: ({})
    // One title line and a thin bar only
    property bool compact
    // Follows the pressed state of the hosting list item
    property bool highlighted
    // Shows the per-file list
    property bool expanded

    readonly property string phase: transfer.phase || "connecting"
    readonly property bool finished: !!transfer.finished
    readonly property bool succeeded: phase === "done"
    readonly property bool request: phase === "awaiting-user"
    readonly property bool running: !finished && !request
    readonly property bool sending: transfer.direction !== "receive"
    readonly property var files: transfer.files || []
    readonly property int fileCount: transfer.fileCount || files.length
    readonly property bool expandable: !compact && !request && files.length > 1
    readonly property bool listVisible: !compact && files.length > 1 && (request || expanded)
    // Long lists are cut; the rest is summed up in one line
    readonly property int listedFiles: Math.min(files.length, request ? 3 : 20)
    readonly property string protocolName: transfer.protocol
                                           ? (client.protocol(transfer.protocol).name || transfer.protocol)
                                           : ""
    readonly property string fileLine: TransferFormat.fileLine(transfer)
    readonly property real textWidth: width - 2 * Theme.horizontalPageMargin
    readonly property color primaryColor: highlighted ? Theme.highlightColor : Theme.primaryColor
    readonly property color secondaryColor: highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor

    spacing: Theme.paddingSmall

    Item {
        width: parent.width
        height: Math.max(directionIcon.height, titleColumn.height)

        Icon {
            id: directionIcon

            x: Theme.horizontalPageMargin
            anchors.verticalCenter: parent.verticalCenter
            source: card.sending ? "image://theme/icon-m-upload" : "image://theme/icon-m-download"
            color: card.primaryColor
        }

        Column {
            id: titleColumn

            anchors {
                left: directionIcon.right
                leftMargin: Theme.paddingLarge
                right: parent.right
                rightMargin: Theme.horizontalPageMargin
                verticalCenter: parent.verticalCenter
            }

            Label {
                width: parent.width
                wrapMode: Text.Wrap
                maximumLineCount: card.compact ? 1 : 3
                truncationMode: TruncationMode.Fade
                color: card.primaryColor
                text: TransferFormat.title(card.transfer)
            }

            Label {
                width: parent.width
                visible: !card.compact
                truncationMode: TruncationMode.Fade
                color: card.secondaryColor
                font.pixelSize: Theme.fontSizeExtraSmall
                text: TransferFormat.summary(card.transfer, card.protocolName)
            }
        }
    }

    ProgressBar {
        width: parent.width
        visible: card.running
        leftMargin: Theme.horizontalPageMargin
        rightMargin: Theme.horizontalPageMargin
        indeterminate: TransferFormat.indeterminate(card.transfer)
        minimumValue: 0
        maximumValue: 100
        value: indeterminate ? 0 : card.transfer.percent
        valueText: card.compact ? "" : TransferFormat.percentText(card.transfer)
        label: card.compact ? "" : TransferFormat.progressText(card.transfer)
    }

    Label {
        x: Theme.horizontalPageMargin
        width: card.textWidth
        visible: !card.compact && card.running && text !== ""
        // The middle is cut so that the position and the file extension stay readable
        elide: Text.ElideMiddle
        color: card.secondaryColor
        font.pixelSize: Theme.fontSizeExtraSmall
        text: card.fileLine
    }

    Label {
        x: Theme.horizontalPageMargin
        width: card.textWidth
        visible: !card.compact && card.phase === "finishing" && card.sending
        wrapMode: Text.Wrap
        color: card.secondaryColor
        font.pixelSize: Theme.fontSizeExtraSmall
        //% "Sent. Waiting for the other device to finish saving. Large files may take a minute."
        text: qsTrId("media_share-la-receiver_finish_hint")
    }

    Label {
        x: Theme.horizontalPageMargin
        width: card.textWidth
        visible: !card.compact && !card.finished && !!card.transfer.code
        wrapMode: Text.Wrap
        color: card.secondaryColor
        font.pixelSize: Theme.fontSizeExtraSmall
        //: %1 is a short code shown on both devices
        //% "Check code %1. Make sure the other device shows the same code."
        text: qsTrId("media_share-la-check_code_line").arg(card.transfer.code || "")
    }

    Label {
        x: Theme.horizontalPageMargin
        width: card.textWidth
        visible: !card.compact && card.finished && !card.succeeded
        wrapMode: Text.Wrap
        color: Theme.errorColor
        font.pixelSize: Theme.fontSizeSmall
        text: visible ? TransferErrors.text(card.transfer) : ""
    }

    Label {
        x: Theme.horizontalPageMargin
        width: card.textWidth
        visible: !card.compact && card.finished && !card.succeeded && text !== ""
        wrapMode: Text.Wrap
        color: card.secondaryColor
        font.pixelSize: Theme.fontSizeExtraSmall
        text: TransferErrors.details(card.transfer)
    }

    Label {
        x: Theme.horizontalPageMargin
        width: card.textWidth
        visible: !card.compact && card.succeeded && !card.sending && !!card.transfer.saveDir
        wrapMode: Text.WrapAnywhere
        color: card.secondaryColor
        font.pixelSize: Theme.fontSizeExtraSmall
        //: %1 is a folder path
        //% "Saved to %1"
        text: qsTrId("media_share-la-saved_to").arg(card.transfer.saveDir || "")
    }

    Repeater {
        // A number, not the file array: the rows stay when the transfer map is updated
        model: card.listVisible ? card.listedFiles : 0

        Item {
            readonly property var file: card.files[index] || ({})

            x: Theme.horizontalPageMargin
            width: card.textWidth
            height: nameLabel.height

            Label {
                id: nameLabel

                anchors {
                    left: parent.left
                    right: stateLabel.left
                    rightMargin: Theme.paddingMedium
                }
                truncationMode: TruncationMode.Fade
                color: card.primaryColor
                font.pixelSize: Theme.fontSizeExtraSmall
                text: file.name || ""
            }

            Label {
                id: stateLabel

                anchors.right: parent.right
                color: file.state === "failed" ? Theme.errorColor : card.secondaryColor
                font.pixelSize: Theme.fontSizeExtraSmall
                text: card.fileStateText(file)
            }
        }
    }

    Label {
        x: Theme.horizontalPageMargin
        width: card.textWidth
        visible: card.listVisible && card.fileCount > card.listedFiles
        color: card.secondaryColor
        font.pixelSize: Theme.fontSizeExtraSmall
        //% "and %n more"
        text: qsTrId("media_share-la-files_more", Math.max(0, card.fileCount - card.listedFiles))
    }

    function fileStateText(file) {
        if (file.state === "failed") {
            //: State of one file in a transfer
            //% "Failed"
            return qsTrId("media_share-la-file_failed")
        }
        if (file.state === "done") {
            //: State of one file in a transfer
            //% "Done"
            return qsTrId("media_share-la-file_done")
        }
        return file.size > 0 ? client.formatSize(file.size) : ""
    }
}
