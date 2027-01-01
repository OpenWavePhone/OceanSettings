import QtQuick

ColorAnimation {
    property bool reduceMotion: false
    property bool quick: false
    property bool slow: false
    duration: reduceMotion ? 0 : quick ? 120 : slow ? 360 : 220
}
