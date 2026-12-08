import QtQuick 2.0
import Sailfish.Silica 1.0
import "../components/HistoryFormat.js" as HistoryFormat

Page {
    id: page

    allowedOrientations: Orientation.All

    Component.onCompleted: client.loadHistory()

    // The service writes the history row when a transfer reaches its final state; the list
    // is loaded again shortly after so the new row appears while the page is open.
    Connections {
        target: client
        ignoreUnknownSignals: true

        onTransferChanged: {
            if (client.isFinalState(transfer.state)) {
                reloadTimer.restart()
            }
        }
    }

    Timer {
        id: reloadTimer

        interval: 500

        onTriggered: client.loadHistory()
    }

    SilicaListView {
        id: listView

        anchors.fill: parent
        model: client.history

        header: PageHeader {
            //% "History"
            title: qsTrId("media_share-he-history")
        }

        section {
            property: "dayLabel"
            delegate: SectionHeader {
                text: section
            }
        }

        delegate: ListItem {
            id: item

            // The whole history row, including fields that are not model roles
            // (errorCode, bytesDone, paths) when the service provides them
            readonly property var entry: typeof client.history.get === "function"
                                         ? client.history.get(index) : ({})
            readonly property var paths: entry && entry.paths ? entry.paths : []
            readonly property string kind: HistoryFormat.resultKind(model.result)
            readonly property bool received: model.direction !== "send"
            readonly property string resultText: HistoryFormat.resultText(model.direction, model.result,
                                                                          model.peerName)
            readonly property string reasonText: kind === "done" || !entry
                                                 ? "" : HistoryFormat.reasonText(entry.errorCode)
            readonly property string sizeLine: page.sizeLine(kind, model.size, model.sizeText,
                                                             entry ? entry.bytesDone : undefined)

            contentHeight: Math.max(Theme.itemSizeMedium, textColumn.height + 2 * Theme.paddingMedium)
            menu: Component {
                ContextMenu {
                    MenuItem {
                        visible: item.kind === "done" && item.received && item.paths.length === 1
                        //: Opens a received file in the application that handles its type
                        //% "Open"
                        text: qsTrId("media_share-me-open_file")

                        onClicked: page.openFile(item.paths[0])
                    }

                    MenuItem {
                        //: Opens the details of one finished transfer inside this app
                        //% "Show in Media Share"
                        text: qsTrId("media_share-me-show_in_app")

                        onClicked: pageStack.push(detailsPage, {
                                                      "summary": model.summary,
                                                      "received": item.received,
                                                      "kind": item.kind,
                                                      "resultText": item.resultText,
                                                      "reasonText": item.reasonText,
                                                      "sizeLine": item.sizeLine,
                                                      "protocolName": model.protocolName,
                                                      "whenText": model.dayLabel + ", " + model.timeText,
                                                      "paths": item.paths
                                                  })
                    }

                    MenuItem {
                        //% "Remove"
                        text: qsTrId("media_share-me-remove")

                        onClicked: {
                            var id = model.id
                            item.remorseDelete(function() { client.removeHistory(id) })
                        }
                    }
                }
            }

            onClicked: openMenu()

            Icon {
                id: directionIcon

                x: Theme.horizontalPageMargin
                anchors.verticalCenter: parent.verticalCenter
                source: item.received ? "image://theme/icon-m-download" : "image://theme/icon-m-upload"
                color: page.resultColor(item.kind, item.highlighted, true)
            }

            Column {
                id: textColumn

                anchors {
                    left: directionIcon.right
                    leftMargin: Theme.paddingLarge
                    right: parent.right
                    rightMargin: Theme.horizontalPageMargin
                    verticalCenter: parent.verticalCenter
                }

                Label {
                    width: parent.width
                    truncationMode: TruncationMode.Fade
                    color: item.highlighted ? Theme.highlightColor : Theme.primaryColor
                    text: model.summary
                }

                Label {
                    width: parent.width
                    truncationMode: TruncationMode.Fade
                    font.pixelSize: Theme.fontSizeExtraSmall
                    color: page.resultColor(item.kind, item.highlighted, false)
                    text: item.reasonText !== "" ? item.resultText + " · " + item.reasonText
                                                 : item.resultText
                }

                Label {
                    width: parent.width
                    truncationMode: TruncationMode.Fade
                    font.pixelSize: Theme.fontSizeExtraSmall
                    color: item.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                    text: (item.sizeLine !== "" ? item.sizeLine + " · " : "")
                          + model.protocolName + " · " + model.timeText
                }
            }
        }

        PullDownMenu {
            visible: listView.count > 0

            MenuItem {
                //% "Clear history"
                text: qsTrId("media_share-me-clear_history")

                //% "Clearing history"
                onClicked: remorse.execute(qsTrId("media_share-re-clearing"), function() { client.clearHistory() })
            }
        }

        ViewPlaceholder {
            enabled: listView.count === 0
            text: client.available
                  //% "No transfers yet"
                  ? qsTrId("media_share-ph-no_history")
                  //% "Media Share service is not running"
                  : qsTrId("media_share-ph-no_service")
            hintText: client.available
                      //% "Files you send and receive are listed here"
                      ? qsTrId("media_share-ph-no_history_hint")
                      : ""
        }

        VerticalScrollDecorator {}
    }

    RemorsePopup {
        id: remorse
    }

    Component {
        id: detailsPage

        Page {
            id: details

            property string summary
            property bool received
            property string kind
            property string resultText
            property string reasonText
            property string sizeLine
            property string protocolName
            property string whenText
            property var paths: []

            allowedOrientations: Orientation.All

            SilicaFlickable {
                anchors.fill: parent
                contentHeight: detailsColumn.height + Theme.paddingLarge

                Column {
                    id: detailsColumn

                    width: parent.width

                    PageHeader {
                        //% "Transfer details"
                        title: qsTrId("media_share-he-history_details")
                    }

                    Label {
                        x: Theme.horizontalPageMargin
                        width: parent.width - 2 * Theme.horizontalPageMargin
                        wrapMode: Text.Wrap
                        color: Theme.highlightColor
                        text: details.summary
                    }

                    Label {
                        x: Theme.horizontalPageMargin
                        width: parent.width - 2 * Theme.horizontalPageMargin
                        height: implicitHeight + Theme.paddingLarge
                        wrapMode: Text.Wrap
                        color: page.resultColor(details.kind, true, false)
                        font.pixelSize: Theme.fontSizeSmall
                        text: details.reasonText !== "" ? details.resultText + " · " + details.reasonText
                                                        : details.resultText
                    }

                    DetailItem {
                        visible: details.sizeLine !== ""
                        //% "Size"
                        label: qsTrId("media_share-la-history_size")
                        value: details.sizeLine
                    }

                    DetailItem {
                        //% "Protocol"
                        label: qsTrId("media_share-la-history_protocol")
                        value: details.protocolName
                    }

                    DetailItem {
                        //: Label of the date and time of a finished transfer
                        //% "Time"
                        label: qsTrId("media_share-la-history_time")
                        value: details.whenText
                    }

                    SectionHeader {
                        visible: details.paths.length > 0
                        //% "Files"
                        text: qsTrId("media_share-se-files")
                    }

                    Repeater {
                        model: details.paths

                        BackgroundItem {
                            id: fileItem

                            width: detailsColumn.width
                            height: Theme.itemSizeMedium

                            onClicked: page.openFile(modelData)

                            Column {
                                x: Theme.horizontalPageMargin
                                width: parent.width - 2 * Theme.horizontalPageMargin
                                anchors.verticalCenter: parent.verticalCenter

                                Label {
                                    width: parent.width
                                    truncationMode: TruncationMode.Fade
                                    color: fileItem.highlighted ? Theme.highlightColor : Theme.primaryColor
                                    text: HistoryFormat.fileName(modelData)
                                }

                                Label {
                                    width: parent.width
                                    // The end of a path is the informative part: cut it at the left
                                    elide: Text.ElideLeft
                                    color: fileItem.highlighted ? Theme.secondaryHighlightColor
                                                                : Theme.secondaryColor
                                    font.pixelSize: Theme.fontSizeExtraSmall
                                    text: HistoryFormat.folderOf(modelData)
                                }
                            }
                        }
                    }

                    Label {
                        x: Theme.horizontalPageMargin
                        width: parent.width - 2 * Theme.horizontalPageMargin
                        visible: details.received && details.kind === "done" && details.paths.length === 0
                                 && !!client.settings.saveDir
                        wrapMode: Text.Wrap
                        color: Theme.secondaryHighlightColor
                        font.pixelSize: Theme.fontSizeSmall
                        text: client.settings.sortPictures
                              //: %1 = folder path
                              //% "Received files are saved in %1. Pictures are sorted into Pictures/MediaShare."
                              ? qsTrId("media_share-la-history_saved_in_sorted").arg(client.settings.saveDir || "")
                              //: %1 = folder path
                              //% "Received files are saved in %1."
                              : qsTrId("media_share-la-history_saved_in").arg(client.settings.saveDir || "")
                    }
                }

                VerticalScrollDecorator {}
            }
        }
    }

    // Size of a history row. A finished transfer shows its size, or says that it is not
    // known; an unfinished one shows how much arrived when the service reports it, and
    // nothing otherwise (the offered size would read as if it had been transferred).
    function sizeLine(kind, size, sizeText, bytesDone) {
        if (kind === "done") {
            return size > 0 ? sizeText
                              //% "Size unknown"
                            : qsTrId("media_share-la-size_unknown")
        }
        if (bytesDone > 0 && size > 0 && bytesDone < size) {
            //: Part of an unfinished transfer that arrived. %1 = transferred size, %2 = total size
            //% "%1 of %2"
            return qsTrId("media_share-la-history_partial").arg(client.formatSize(bytesDone)).arg(sizeText)
        }
        return ""
    }

    function resultColor(kind, highlighted, icon) {
        if (kind === "failed") {
            return Theme.errorColor
        }
        if (kind === "done" && icon) {
            return highlighted ? Theme.highlightColor : Theme.primaryColor
        }
        return highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
    }

    function openFile(path) {
        if (typeof client.openFile === "function") {
            client.openFile(path)
        } else {
            Qt.openUrlExternally(HistoryFormat.fileUrl(path))
        }
    }
}
