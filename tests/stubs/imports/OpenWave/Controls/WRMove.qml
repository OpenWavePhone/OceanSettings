import QtQuick

NumberAnimation {
    property bool reduceMotion: false
    property bool quick: false
    property bool slow: false
    property bool leaving: false
    property bool popping: false
    duration: reduceMotion ? 0 : quick ? 120 : slow ? 360 : leaving ? 160 : 220
}
