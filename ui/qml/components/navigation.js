// Not a library: these functions run in the scope of the page that imports the file,
// so they can reach pageStack, client and the application window.

// Opens the single transfers page. The application window owns that route (showTransfers);
// the other branches only keep the entry working with an older window or client.
function openTransfers(transferId) {
    var id = transferId || ""
    var appWindow = typeof __silica_applicationwindow_instance !== "undefined"
            ? __silica_applicationwindow_instance : null
    if (appWindow && typeof appWindow.showTransfers === "function") {
        appWindow.showTransfers(id)
    } else if (typeof client.openTransfers === "function") {
        client.openTransfers()
    } else {
        var existing = pageStack.find(function(p) { return p.objectName === "transfersPage" })
        if (existing) {
            pageStack.pop(existing)
        } else {
            pageStack.push(Qt.resolvedUrl("../pages/TransfersPage.qml"))
        }
    }
}

// Number of entries of a list property that may be a JS array, a model or missing
function countOf(list, fallback) {
    if (list === undefined || list === null) {
        return fallback
    }
    if (list.length !== undefined) {
        return list.length
    }
    if (list.count !== undefined) {
        return list.count
    }
    return fallback
}
