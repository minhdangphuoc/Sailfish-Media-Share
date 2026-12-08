.pragma library

var modes = ["off", "app"]

function label(mode) {
    switch (mode) {
    case "off":
        //% "Off"
        return qsTrId("media_share-la-mode_off")
    case "app":
        //% "While the app is open"
        return qsTrId("media_share-la-mode_app")
    }
    return ""
}
