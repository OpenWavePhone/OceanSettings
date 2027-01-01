pragma Singleton
import QtQuick

QtObject {
    readonly property int fast: 120
    readonly property int leave: 160
    readonly property int base: 220
    readonly property int slow: 360
    function settleDuration(remaining, velocity) { return 180 + 180 * Math.max(0, Math.min(1, remaining)) }
}
