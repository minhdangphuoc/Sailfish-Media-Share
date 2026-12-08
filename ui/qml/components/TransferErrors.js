.pragma library

// Wording for transfers that did not succeed and for failed service calls. The daemon's
// errorCode is the stable key; its free "error" text is only shown as a detail when the
// code is not known here.

var knownCodes = ["not-answered", "no-answer-from-peer", "declined-by-peer", "declined-by-user",
                  "cancelled-by-peer", "cancelled-by-user", "link-lost", "peer-unreachable",
                  "peer-busy", "pin-required", "no-space", "write-failed", "file-unreadable",
                  "checksum", "service-stopped"]

// The transfer's errorCode, or the best match for its final phase when the daemon sent none.
function code(transfer) {
    if (transfer.errorCode) {
        return transfer.errorCode
    }
    var receive = transfer.direction === "receive"
    switch (transfer.phase) {
    case "rejected":
        return receive ? "declined-by-user" : "declined-by-peer"
    case "cancelled":
        return "cancelled-by-user"
    case "missed":
        return "not-answered"
    }
    return "unknown"
}

function isKnown(transfer) {
    return knownCodes.indexOf(code(transfer)) >= 0
}

function peerName(transfer) {
    //: Stands in for the name of a device whose name is not known
    //% "The other device"
    return transfer.peerName || qsTrId("media_share-la-other_device")
}

// One line saying why the transfer ended without success.
function text(transfer) {
    var peer = peerName(transfer)
    switch (code(transfer)) {
    case "not-answered":
        //% "The request from %1 expired"
        return qsTrId("media_share-er-not_answered").arg(peer)
    case "no-answer-from-peer":
        //% "%1 did not answer"
        return qsTrId("media_share-er-no_answer_from_peer").arg(peer)
    case "declined-by-peer":
        //% "%1 declined"
        return qsTrId("media_share-er-declined_by_peer").arg(peer)
    case "declined-by-user":
        //: Result of an incoming request this user declined
        //% "Declined"
        return qsTrId("media_share-er-declined_by_user")
    case "cancelled-by-peer":
        //% "%1 cancelled the transfer"
        return qsTrId("media_share-er-cancelled_by_peer").arg(peer)
    case "cancelled-by-user":
        //: Result of a transfer this user cancelled
        //% "Cancelled"
        return qsTrId("media_share-er-cancelled_by_user")
    case "link-lost":
        //% "The connection to %1 was lost"
        return qsTrId("media_share-er-link_lost").arg(peer)
    case "peer-unreachable":
        //% "%1 could not be reached"
        return qsTrId("media_share-er-peer_unreachable").arg(peer)
    case "peer-busy":
        //% "%1 is busy with another transfer"
        return qsTrId("media_share-er-peer_busy").arg(peer)
    case "pin-required":
        //% "%1 asks for a PIN. Set it in Settings and try again."
        return qsTrId("media_share-er-pin_required").arg(peer)
    case "file-unreadable":
        //% "A file could not be read"
        return qsTrId("media_share-er-file_unreadable")
    case "no-space":
        //% "Not enough storage space"
        return qsTrId("media_share-er-no_space")
    case "write-failed":
        //% "The files could not be saved"
        return qsTrId("media_share-er-write_failed")
    case "checksum":
        //% "The data was damaged on the way"
        return qsTrId("media_share-er-checksum")
    case "service-stopped":
        //% "The Media Share service stopped"
        return qsTrId("media_share-er-service_stopped")
    }
    return transfer.direction === "receive"
            //% "Receiving failed"
            ? qsTrId("media_share-er-receive_failed")
            //% "Sending failed"
            : qsTrId("media_share-er-send_failed")
}

// The daemon's own text, only for codes without a wording above.
function details(transfer) {
    return isKnown(transfer) ? "" : (transfer.error || "")
}

// Text for a failed call to the service, "" when the call was not started by the user
// (background loading) and needs no message.
function callError(method, errorName) {
    var userMethods = ["Send", "SendText", "Retry", "Accept", "Reject", "Cancel", "AddPeerByAddress",
                       "SetSetting", "SetProtocolEnabled", "RunSelfTest", "ClearHistory",
                       "RemoveHistory", "OpenFile"]
    if (userMethods.indexOf(method) < 0) {
        return ""
    }
    var error = String(errorName)
    if (method === "OpenFile") {
        return error.indexOf("NotFound") >= 0
                //% "The file is no longer there"
                ? qsTrId("media_share-er-call_file_missing")
                //% "The file could not be opened"
                : qsTrId("media_share-er-call_open_failed")
    }
    if (error.indexOf("NoRoute") >= 0) {
        //% "The device is no longer reachable"
        return qsTrId("media_share-er-call_no_route")
    }
    if (error.indexOf("NotFound") >= 0) {
        if (method === "Send" || method === "SendText") {
            //% "The device is no longer nearby"
            return qsTrId("media_share-er-call_peer_gone")
        }
        if (method === "Accept" || method === "Reject" || method === "Cancel" || method === "Retry") {
            //% "This transfer is no longer available"
            return qsTrId("media_share-er-call_transfer_gone")
        }
    }
    if (error.indexOf("InvalidArgument") >= 0) {
        switch (method) {
        case "AddPeerByAddress":
            //% "Not a valid IP address"
            return qsTrId("media_share-er-call_bad_address")
        case "SetSetting":
            //% "The setting could not be saved"
            return qsTrId("media_share-er-call_bad_setting")
        case "Retry":
            //% "A file no longer exists"
            return qsTrId("media_share-er-call_file_gone")
        case "Send":
        case "SendText":
            //% "This cannot be sent"
            return qsTrId("media_share-er-call_bad_send")
        }
    }
    if (error.indexOf("org.freedesktop.DBus.Error") === 0) {
        //% "The Media Share service does not answer"
        return qsTrId("media_share-er-call_no_service")
    }
    //% "Something went wrong"
    return qsTrId("media_share-er-call_failed")
}
