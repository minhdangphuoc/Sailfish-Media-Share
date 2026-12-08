// Wording for one transfer. "transfer" is a row of client.transfers: the daemon's map plus
// phase, finished, percent (-1 = total unknown, never 100 before done), etaShown (seconds in
// coarse steps, -1 = hidden) and fileCount.
// Not a library: it uses the "client" context property for sizes.

function peerName(transfer) {
    //: Stands in for the name of a device whose name is not known
    //% "The other device"
    return transfer.peerName || qsTrId("media_share-la-other_device")
}

// Main line of a card: what is happening with whom.
function title(transfer) {
    var peer = peerName(transfer)
    var send = transfer.direction !== "receive"
    switch (transfer.phase) {
    case "connecting":
        //% "Connecting to %1"
        return qsTrId("media_share-la-phase_connecting").arg(peer)
    case "awaiting-peer":
        //% "Waiting for %1 to accept"
        return qsTrId("media_share-la-phase_awaiting_peer").arg(peer)
    case "awaiting-user":
        if (transfer.kind === "text") {
            //% "%1 wants to send you a message"
            return qsTrId("media_share-la-request_text").arg(peer)
        }
        //% "%1 wants to send you %n file(s)"
        return qsTrId("media_share-la-request_files", Math.max(1, transfer.fileCount || 0)).arg(peer)
    case "transferring":
        if (transfer.stalled) {
            //: No data has arrived for a few seconds
            //% "Waiting for %1"
            return qsTrId("media_share-la-phase_stalled").arg(peer)
        }
        return send
                //% "Sending to %1"
                ? qsTrId("media_share-la-phase_sending").arg(peer)
                //% "Receiving from %1"
                : qsTrId("media_share-la-phase_receiving").arg(peer)
    case "finishing":
        return send
                //: Everything was sent; the other device is still saving it
                //% "Waiting for %1 to finish"
                ? qsTrId("media_share-la-phase_finishing_send").arg(peer)
                //% "Saving what %1 sent"
                : qsTrId("media_share-la-phase_finishing_receive").arg(peer)
    case "done":
        return send
                //% "Sent to %1"
                ? qsTrId("media_share-la-phase_sent").arg(peer)
                //% "Received from %1"
                : qsTrId("media_share-la-phase_received").arg(peer)
    }
    return send
            //% "Not sent to %1"
            ? qsTrId("media_share-la-phase_not_sent").arg(peer)
            //% "Not received from %1"
            : qsTrId("media_share-la-phase_not_received").arg(peer)
}

// Second line: what is transferred, how large, over which protocol.
function summary(transfer, protocolName) {
    var parts = []
    var files = transfer.files || []
    var count = transfer.fileCount || files.length
    if (transfer.kind === "text") {
        //: What is transferred: a text message, not files
        //% "Message"
        parts.push(qsTrId("media_share-la-kind_text"))
    } else if (count === 1 && files.length > 0 && files[0].name) {
        parts.push(files[0].name)
    } else if (count > 0) {
        //% "%n file(s)"
        parts.push(qsTrId("media_share-la-files_count", count))
    }
    if (transfer.totalSize > 0) {
        parts.push(transfer.totalExact === false
                   //: Size that is only an estimate, e.g. "about 27 MB"
                   //% "about %1"
                   ? qsTrId("media_share-la-size_about").arg(client.formatSize(transfer.totalSize))
                   : client.formatSize(transfer.totalSize))
    } else if (transfer.kind !== "text" && transfer.phase !== "done") {
        //% "Size unknown"
        parts.push(qsTrId("media_share-la-size_unknown"))
    }
    if (protocolName) {
        parts.push(protocolName)
    }
    return parts.join(" · ")
}

// True while no honest fraction can be shown: before data moves, in the finishing phase,
// and when the total is unknown.
function indeterminate(transfer) {
    return transfer.phase !== "transferring" || !(transfer.percent >= 0)
}

// "45 %", "about 45 %" for an estimated total, "" when there is nothing honest to show.
function percentText(transfer) {
    if (indeterminate(transfer)) {
        return ""
    }
    return transfer.totalExact === false
            //: Progress against an estimated total size
            //% "about %1 %"
            ? qsTrId("media_share-la-percent_about").arg(transfer.percent)
            //% "%1 %"
            : qsTrId("media_share-la-percent").arg(transfer.percent)
}

// Bytes, speed and time remaining while data moves.
function progressText(transfer) {
    if (transfer.phase !== "transferring") {
        return ""
    }
    var done = client.formatSize(transfer.totalDone || 0)
    var parts = []
    if (transfer.totalSize > 0) {
        var total = client.formatSize(transfer.totalSize)
        parts.push(transfer.totalExact === false
                   //: Bytes done of an estimated total, e.g. "12 MB of about 27 MB"
                   //% "%1 of about %2"
                   ? qsTrId("media_share-la-progress_bytes_about").arg(done).arg(total)
                   //: Bytes done of the total, e.g. "12 MB of 27 MB"
                   //% "%1 of %2"
                   : qsTrId("media_share-la-progress_bytes").arg(done).arg(total))
    } else {
        parts.push(transfer.direction === "receive"
                   //: Bytes received so far when the total size is not known
                   //% "%1 received"
                   ? qsTrId("media_share-la-progress_received").arg(done)
                   //: Bytes sent so far when the total size is not known
                   //% "%1 sent"
                   : qsTrId("media_share-la-progress_sent").arg(done))
    }
    if (!transfer.stalled && transfer.bytesPerSec > 0) {
        //% "%1/s"
        parts.push(qsTrId("media_share-la-speed").arg(client.formatSize(transfer.bytesPerSec)))
    }
    var eta = etaText(transfer.etaShown)
    if (!transfer.stalled && eta) {
        parts.push(eta)
    }
    return parts.join(" · ")
}

// Time remaining from the client's coarse value (see TransferLogic::etaBucket).
function etaText(seconds) {
    if (!(seconds >= 0)) {
        return ""
    }
    if (seconds < 10) {
        //% "less than 10 seconds left"
        return qsTrId("media_share-la-eta_soon")
    }
    if (seconds < 60) {
        //% "about %n second(s) left"
        return qsTrId("media_share-la-eta_seconds", seconds)
    }
    var minutes = Math.round(seconds / 60)
    if (minutes < 60) {
        //% "about %n minute(s) left"
        return qsTrId("media_share-la-eta_minutes", minutes)
    }
    //: Time remaining in hours (%1) and minutes (%2)
    //% "about %1 h %2 min left"
    return qsTrId("media_share-la-eta_hours_minutes").arg(Math.floor(minutes / 60)).arg(minutes % 60)
}

// "File 2 of 5 · IMG_0042.jpg" for the file in transfer, "" when it is not known.
function fileLine(transfer) {
    if (transfer.phase !== "transferring") {
        return ""
    }
    var files = transfer.files || []
    var index = transfer.fileIndex >= 0 ? transfer.fileIndex : -1
    if (index < 0) {
        for (var i = 0; i < files.length; ++i) {
            if (files[i].state === "transferring") {
                index = i
                break
            }
        }
    }
    var count = transfer.fileCount || files.length
    if (index < 0 || count < 2) {
        return ""
    }
    //% "File %1 of %2"
    var position = qsTrId("media_share-la-file_position").arg(index + 1).arg(count)
    var name = index < files.length ? files[index].name : ""
    return name ? position + " · " + name : position
}

// Short text for the cover: a percentage or one word for the phase.
function shortStatus(transfer) {
    var percent = percentText(transfer)
    if (percent) {
        return percent
    }
    switch (transfer.phase) {
    case "transferring":
        return client.formatSize(transfer.totalDone || 0)
    case "finishing":
        //: Cover, one word: all data is transferred, the other device is still saving it
        //% "Finishing"
        return qsTrId("media_share-la-short_finishing")
    }
    //: Cover, one word: the transfer has not started moving data yet
    //% "Waiting"
    return qsTrId("media_share-la-short_waiting")
}
