.pragma library

var modes = ["off", "app", "10min", "always"]

function label(mode) {
    switch (mode) {
    case "off":
        //% "Off"
        return qsTrId("media_share-la-mode_off")
    case "app":
        //% "While the app is open"
        return qsTrId("media_share-la-mode_app")
    case "10min":
        //% "Visible for 10 minutes"
        return qsTrId("media_share-la-mode_10min")
    case "always":
        //% "Always"
        return qsTrId("media_share-la-mode_always")
    }
    return ""
}

// One sentence that says who can see this device in the given mode
function description(mode) {
    switch (mode) {
    case "off":
        //% "Other devices cannot see this device. Sending still works."
        return qsTrId("media_share-la-mode_off_description")
    case "app":
        //% "Visible to nearby devices while Media Share is open."
        return qsTrId("media_share-la-mode_app_description")
    case "10min":
        //% "Visible for 10 minutes, even with the app closed. Then receiving turns off."
        return qsTrId("media_share-la-mode_10min_description")
    case "always":
        //% "Visible to nearby devices even when the app is closed."
        return qsTrId("media_share-la-mode_always_description")
    }
    return ""
}

// Whole minutes left until the time `until` (milliseconds since the epoch), at least 1.
// Returns 0 when the end time is not known or has passed.
function minutesLeft(until, now) {
    var end = Number(until)
    if (!(end > 0) || end <= now) {
        return 0
    }
    return Math.max(1, Math.ceil((end - now) / 60000))
}
