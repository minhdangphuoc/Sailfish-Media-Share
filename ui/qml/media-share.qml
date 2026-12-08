import QtQuick 2.0
import Sailfish.Silica 1.0
import "pages"
import "cover"
import "components/TransferErrors.js" as TransferErrors

// Incoming requests, progress and results are announced by the daemon as notifications.
// This window never opens a page or comes to the front because of a request; it only
// navigates when the user asked for it (a notification tap, the cover, the share menu).
ApplicationWindow {
    id: window

    // Navigation that was asked for while the page stack was in a transition. The stack
    // ignores push and pop during a transition, so navigate() runs them once it is idle.
    property var _sendToFiles: null
    property bool _transfersWanted
    property string _transfersWantedId

    initialPage: Component { NearbyPage {} }
    cover: Component { CoverPage {} }
    allowedOrientations: defaultAllowedOrientations

    Component.onCompleted: {
        if (initialFiles.length > 0) {
            openSendTo(initialFiles)
        }
    }

    Connections {
        target: client

        onFailed: {
            console.log("Media Share:", method, errorName, message)
            var text = TransferErrors.callError(method, errorName)
            if (text !== "") {
                notice.text = text
                notice.show()
            }
        }
    }

    Connections {
        target: uiService

        onFilesReceived: window.openSendTo(files)
        onTransfersRequested: window.showTransfers(transferId)
    }

    Connections {
        target: pageStack

        onBusyChanged: navigateTimer.restart()
        onCurrentPageChanged: navigateTimer.restart()
    }

    Timer {
        id: navigateTimer

        // The stack must have finished its own change before the next push or pop
        interval: 0

        onTriggered: window.navigate()
    }

    Notice {
        id: notice

        duration: Notice.Long
    }

    // Share menu and command line: choose a device for these files, on top of the open page.
    function openSendTo(files) {
        if (files && files.length > 0) {
            _sendToFiles = files
        }
        navigate()
        activate()
    }

    // The only way to the transfers page: from a notification tap (UI service openTransfer),
    // the cover, the Nearby page and history. There is never a second transfers page.
    // id is the transfer to scroll to and may be empty.
    function showTransfers(id) {
        _transfersWanted = true
        _transfersWantedId = id || ""
        navigate()
        activate()
    }

    function navigate() {
        if (pageStack.busy || !pageStack.currentPage) {
            // Tried again from navigateTimer when the stack reports a change
            return
        }

        if (_sendToFiles) {
            var props = {"files": _sendToFiles}
            _sendToFiles = null
            if (pageStack.currentPage.objectName === "sendToPage") {
                // Already choosing a device for other files: the new files take their place
                pageStack.replace(Qt.resolvedUrl("pages/NearbyPage.qml"), props)
            } else {
                pageStack.push(Qt.resolvedUrl("pages/NearbyPage.qml"), props)
            }
            if (pageStack.busy) {
                return
            }
        }

        if (_transfersWanted) {
            _transfersWanted = false
            var page = pageStack.find(function(p) { return p.objectName === "transfersPage" })
            if (page) {
                page.showTransfer(_transfersWantedId)
                if (page === pageStack.currentPage) {
                    return
                }
                if (unsavedInputAbove(page)) {
                    // Going back to the transfers page would close a page with typed text.
                    // The stack stays; the user finds the transfer one step back.
                    //% "The transfer is on the Transfers page. Finish or leave this page to see it."
                    notice.text = qsTrId("media_share-no-transfers_behind_input")
                    notice.show()
                } else {
                    pageStack.pop(page)
                }
            } else {
                pageStack.push(Qt.resolvedUrl("pages/TransfersPage.qml"), {"focusId": _transfersWantedId})
            }
        }
    }

    // True when a page above the given one says it holds text the user typed
    function unsavedInputAbove(page) {
        for (var p = pageStack.currentPage; p && p !== page; p = pageStack.previousPage(p)) {
            if (p.hasUnsavedInput === true) {
                return true
            }
        }
        return false
    }
}
