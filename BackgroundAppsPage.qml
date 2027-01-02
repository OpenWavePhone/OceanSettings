import QtQuick
import QtQuick.Controls
import OpenWave.Fonts 1.0

Flickable {
    id: page
    property var preferences: null
    property bool largeText: false
    signal backRequested()
    clip: true
    contentHeight: body.implicitHeight
    boundsBehavior: Flickable.StopAtBounds
    onVisibleChanged: if (!visible) contentY = 0
    Column {
        id: body
        width: parent.width
        SettingsRow {
            objectName: "settingsBackgroundAppsBack"
            heading: "‹ " + qsTr("Apps")
            onClicked: page.backRequested()
        }
        Text {
            text: qsTr("Background apps"); color: "white"; font.family: Fonts.family; font.weight: Font.ExtraLight
            font.pixelSize: page.largeText ? 44 : 40
            width: parent.width; wrapMode: Text.Wrap; topPadding: 12; bottomPadding: 12; leftPadding: 10; rightPadding: 10
        }
        Text {
            width: parent.width; wrapMode: Text.Wrap; color: "#d4dadd"; font.family: Fonts.family
            font.pixelSize: page.largeText ? 30 : 25; bottomPadding: 12; leftPadding: 10; rightPadding: 10
            text: qsTr("Apps sleep when you leave them. This saves battery and leaves more memory for the app you use.")
        }
        SettingsRow {
            objectName: "settingsAppWakeUps"
            heading: qsTr("App wake-ups")
            detail: checked ? qsTr("Sleeping apps may wake up for a moment to look for news")
                : qsTr("Sleeping apps look for news only when you open them")
            largeText: page.largeText
            toggle: true
            checked: page.preferences ? page.preferences.appWakeUps : false
            enabled: page.preferences !== null
            onClicked: {
                page.preferences.setAppWakeUps(checked)
                checked = Qt.binding(() => page.preferences ? page.preferences.appWakeUps : false)
            }
        }
    }
}
