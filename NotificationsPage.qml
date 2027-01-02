import QtQuick
import OpenWave.Fonts 1.0

Flickable {
    id: page
    property var notifications: null
    property var permissions: null
    // For the icons
    property var installed: []
    property bool largeText: false
    readonly property bool available: notifications !== null && notifications.available
    // The ones that have sent something, and the ones that wanted to and weren't allowed
    readonly property var applications: {
        const decisions = (permissions ? permissions.records || [] : []).filter(entry => entry.permission === "notifications" && !entry.trusted)
        const known = (available ? notifications.applications : []).map(one => {
            const decision = decisions.find(entry => entry.application === one.id)
            return {id: one.id, name: one.name, on: one.on && !(decision && decision.state === "denied")}
        })
        for (const entry of decisions)
            if (entry.requestedAt > 0 && !known.some(one => one.id === entry.application))
                known.push({id: entry.application, name: entry.name || entry.application, on: entry.state === "granted"})
        return known.sort((one, other) => one.name.localeCompare(other.name))
    }
    signal backRequested()
    clip: true
    contentHeight: body.implicitHeight
    boundsBehavior: Flickable.StopAtBounds
    onVisibleChanged: if (!visible) contentY = 0

    function turn(id, on) {
        const known = notifications.applications.some(one => one.id === id)
        const decision = (permissions ? permissions.records || [] : [])
            .find(entry => entry.application === id && entry.permission === "notifications")
        // An application that was refused needs the permission again. Turning it off doesn't take the permission away, because that
        // could end the application.
        if (permissions && decision && (on ? decision.state !== "granted" : !known))
            permissions.setPermission(id, "notifications", on ? "granted" : "denied", "permanent")
        if (known)
            notifications.setApplication(id, on)
    }

    component Words: Text {
        width: parent.width
        wrapMode: Text.Wrap
        color: "#d4dadd"
        font.family: Fonts.family
        font.pixelSize: page.largeText ? 30 : 25
        leftPadding: 10
        rightPadding: 10
    }

    Column {
        id: body
        width: parent.width
        SettingsRow {
            objectName: "settingsNotificationsBack"
            heading: "‹ " + qsTr("Apps")
            onClicked: page.backRequested()
        }
        Text {
            text: qsTr("Notifications"); color: "white"; font.family: Fonts.family; font.weight: Font.ExtraLight
            font.pixelSize: page.largeText ? 44 : 40
            width: parent.width; wrapMode: Text.Wrap; topPadding: 12; bottomPadding: 12; leftPadding: 10; rightPadding: 10
        }
        Words {
            objectName: "settingsNotificationsUnavailable"
            visible: !page.available
            text: qsTr("The notification service is unavailable")
            bottomPadding: 12
        }
        SettingsRow {
            objectName: "settingsNotificationMessages"
            heading: qsTr("Show messages on the lock screen")
            detail: checked ? qsTr("Everybody who holds the phone can read them") : qsTr("A locked phone only shows who has written")
            largeText: page.largeText
            toggle: true
            enabled: page.available
            checked: page.available && page.notifications.messagesOnLockScreen
            onClicked: {
                page.notifications.messagesOnLockScreen = checked
                checked = Qt.binding(() => page.available && page.notifications.messagesOnLockScreen)
            }
        }
        SettingsRow {
            objectName: "settingsDoNotDisturb"
            heading: qsTr("Do not disturb")
            detail: qsTr("Notifications only go to the list, without a sound. Calls still ring.")
            largeText: page.largeText
            toggle: true
            enabled: page.available
            checked: page.available && page.notifications.doNotDisturb
            onClicked: {
                page.notifications.doNotDisturb = checked
                checked = Qt.binding(() => page.available && page.notifications.doNotDisturb)
            }
        }
        Words {
            visible: page.available
            text: qsTr("Who may send notifications")
            topPadding: 24
            bottomPadding: 4
        }
        Words {
            objectName: "settingsNotificationsNobody"
            visible: page.available && page.applications.length === 0
            text: qsTr("No app has sent one yet")
            topPadding: 12
        }
        Repeater {
            // Only the number: a row stays the same one while it is turned on or off.
            model: page.available ? page.applications.length : 0
            SettingsRow {
                id: row
                required property int index
                readonly property var entry: page.applications[index] || ({id: "", name: "", on: false})
                readonly property var app: page.installed.find(one => one.appId === entry.id) || ({})
                objectName: "settingsNotifications_" + entry.id
                heading: app.name || entry.name
                largeText: page.largeText
                leftPadding: 98
                toggle: true
                checked: entry.on
                onClicked: {
                    const on = checked
                    checked = Qt.binding(() => entry.on)
                    page.turn(entry.id, on)
                }
                Rectangle {
                    x: 10; anchors.verticalCenter: parent.verticalCenter
                    width: 72; height: 72; radius: 14; color: "#26ffffff"
                    visible: icon.status !== Image.Ready
                    Text { anchors.centerIn: parent; text: row.heading.slice(0, 1); color: "white"; font.pixelSize: 36 }
                }
                Image {
                    id: icon
                    x: 10; anchors.verticalCenter: parent.verticalCenter
                    width: 72; height: 72; source: row.app.icon || ""
                    fillMode: Image.PreserveAspectFit; asynchronous: true; visible: status === Image.Ready
                }
            }
        }
    }
}
