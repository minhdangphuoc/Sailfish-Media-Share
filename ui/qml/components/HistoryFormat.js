.pragma library

function isDone(result) {
    return result === undefined || result === "" || result === "ok" || result === "done"
}

// One line that says what happened, with the other device's name
function resultText(direction, result, peerName) {
    var send = direction === "send"
    var peer = peerName || ""
    if (isDone(result)) {
        return send
                //% "Sent to %1"
                ? qsTrId("media_share-la-history_sent").arg(peer)
                //% "Received from %1"
                : qsTrId("media_share-la-history_received").arg(peer)
    }
    switch (result) {
    case "cancelled":
        return send
                //% "Sending to %1 was cancelled"
                ? qsTrId("media_share-la-history_send_cancelled").arg(peer)
                //% "Receiving from %1 was cancelled"
                : qsTrId("media_share-la-history_receive_cancelled").arg(peer)
    case "rejected":
    case "declined":
        return send
                //% "Declined by %1"
                ? qsTrId("media_share-la-history_declined_by_peer").arg(peer)
                //% "You declined the request from %1"
                : qsTrId("media_share-la-history_declined_by_user").arg(peer)
    case "missed":
        //% "Missed request from %1"
        return qsTrId("media_share-la-history_missed").arg(peer)
    }
    return send
            //% "Not sent to %1"
            ? qsTrId("media_share-la-history_send_failed").arg(peer)
            //% "Not received from %1"
            : qsTrId("media_share-la-history_receive_failed").arg(peer)
}

// Short reason for a transfer that did not complete; "" when there is nothing to add
function reasonText(errorCode) {
    switch (errorCode) {
    case "not-answered":
        //% "The request expired"
        return qsTrId("media_share-er-history_not_answered")
    case "no-answer-from-peer":
        //% "The other device did not answer"
        return qsTrId("media_share-er-history_no_answer_from_peer")
    case "declined-by-peer":
        //% "The other device declined"
        return qsTrId("media_share-er-history_declined_by_peer")
    case "cancelled-by-peer":
        //% "The other device cancelled"
        return qsTrId("media_share-er-history_cancelled_by_peer")
    case "link-lost":
        //% "The connection was lost"
        return qsTrId("media_share-er-history_link_lost")
    case "peer-unreachable":
        //% "The other device could not be reached"
        return qsTrId("media_share-er-history_peer_unreachable")
    case "no-space":
        //% "Not enough storage"
        return qsTrId("media_share-er-history_no_space")
    case "write-failed":
        //% "The file could not be saved"
        return qsTrId("media_share-er-history_write_failed")
    case "checksum":
        //% "The file arrived damaged"
        return qsTrId("media_share-er-history_checksum")
    case "service-stopped":
        //% "Media Share was stopped"
        return qsTrId("media_share-er-history_service_stopped")
    }
    return ""
}

// "failed" for results shown in the error colour, "neutral" for the user's or the peer's
// own decision, "done" otherwise
function resultKind(result) {
    if (isDone(result)) {
        return "done"
    }
    switch (result) {
    case "cancelled":
    case "rejected":
    case "declined":
    case "missed":
        return "neutral"
    }
    return "failed"
}

function fileName(path) {
    var s = String(path)
    var i = s.lastIndexOf("/")
    return i >= 0 ? s.substring(i + 1) : s
}

function folderOf(path) {
    var s = String(path)
    var i = s.lastIndexOf("/")
    return i > 0 ? s.substring(0, i) : "/"
}

// file:// URL for an absolute path; every path part is escaped so that "#" and "%" survive
function fileUrl(path) {
    var parts = String(path).split("/")
    for (var i = 0; i < parts.length; ++i) {
        parts[i] = encodeURIComponent(parts[i])
    }
    return "file://" + parts.join("/")
}
