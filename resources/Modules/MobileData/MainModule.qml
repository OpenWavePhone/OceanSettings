import QtQuick
import QtQuick.Controls
import OpenWave.Fonts 1.0
import OpenWave.Controls 1.0
import OceanSettings 1.0

Item {
    id: root
    objectName: "mobileDataModule"
    readonly property var backend: typeof Connectivity !== "undefined" ? Connectivity : null
    readonly property var prompts: typeof Prompts !== "undefined" ? Prompts : null
    property int refreshIntervalMs: 1500
    property bool accessPointPending: false
    property string errorMessage: ""
    // What was just tapped, until the modem has caught up.
    property var wantedOn: null
    property var wantedRoaming: null
    readonly property var mobile: backend && backend.mobileData ? backend.mobileData : ({})
    readonly property var accessPoint: backend && backend.accessPoint ? backend.accessPoint : ({})
    readonly property bool ready: !!backend && backend.serviceAvailable && !!mobile.sim
                                  && !!mobile.state && mobile.state !== "Unavailable"
    readonly property bool dataOn: ready && (wantedOn !== null ? wantedOn : mobile.state !== "Off")
    readonly property bool roamingOn: ready && (wantedRoaming !== null ? wantedRoaming : !!mobile.roaming)

    function showError(message) {
        errorMessage = message
        errorTimer.restart()
    }

    function loadAccessPoint() {
        if (ready && visible)
            backend.loadAccessPoint()
    }

    function setData(on) {
        if (!ready)
            return
        wantedOn = on
        wantedTimer.restart()
        backend.setMobileDataEnabled(on)
    }

    function setRoaming(on) {
        if (!ready)
            return
        wantedRoaming = on
        wantedTimer.restart()
        backend.setMobileDataRoaming(on)
    }

    function forgetWanted() {
        wantedOn = null
        wantedRoaming = null
    }

    function editAccessPoint() {
        if (!ready || accessPointPending || (prompts && prompts.busy))
            return
        if (!prompts) {
            showError(qsTr("The prompt service is unavailable."))
            return
        }
        accessPointPending = true
        prompts.form(qsTr("Access point"),
            qsTr("Your operator has these. The saved password is not shown, so enter it again if there is one."), {
            fieldOrder: "name,user,password",
            timeoutMs: 300000,
            fields: {
                name: {label: qsTr("Name (APN)"), placeholder: qsTr("e.g. internet"),
                    initialText: accessPoint.name || "", minLength: 1, maxLength: 100, maxBytes: 100},
                user: {label: qsTr("User name (optional)"), initialText: accessPoint.user || "",
                    maxLength: 100, maxBytes: 100},
                password: {label: qsTr("Password (optional)"), secret: true, maxLength: 100, maxBytes: 100}
            }, acceptLabel: qsTr("Save"), cancelLabel: qsTr("Cancel")})
    }

    function cancelPrompt() {
        const waiting = accessPointPending
        accessPointPending = false
        if (waiting && prompts && prompts.busy)
            prompts.cancel()
    }

    function openEntry(key) {
        if (key === "access-point")
            editAccessPoint()
    }

    function back() {
        if (!accessPointPending || !prompts || !prompts.busy)
            return false
        cancelPrompt()
        return true
    }

    onVisibleChanged: {
        if (!visible) {
            cancelPrompt()
            forgetWanted()
        }
        Qt.callLater(root.loadAccessPoint)
    }
    // The state changes when another SIM card, or the modem itself, comes later, and when
    // something else sets the access point. Asking right away would change the state again
    // while it is being read.
    readonly property string dataState: ready ? mobile.state : ""
    onDataStateChanged: {
        if (!ready)
            forgetWanted()
        Qt.callLater(root.loadAccessPoint)
    }
    onMobileChanged: {
        if (wantedOn === (mobile.state !== "Off"))
            wantedOn = null
        if (wantedRoaming === !!mobile.roaming)
            wantedRoaming = null
    }
    Component.onCompleted: Qt.callLater(root.loadAccessPoint)
    Component.onDestruction: cancelPrompt()

    Timer {
        interval: root.refreshIntervalMs
        repeat: true
        running: root.visible && !!root.backend
        onTriggered: root.backend.refresh()
    }
    Timer {
        id: wantedTimer
        interval: 8000
        onTriggered: root.forgetWanted()
    }
    Timer {
        id: errorTimer
        interval: 3000
        onTriggered: root.errorMessage = ""
    }

    Connections {
        target: root.backend
        ignoreUnknownSignals: true
        function onErrorOccurred(message) {
            root.forgetWanted()
            root.showError(message)
        }
    }

    Connections {
        target: root.prompts
        ignoreUnknownSignals: true
        function onFieldsFinished(requestId, result, values) {
            if (!root.accessPointPending)
                return
            root.accessPointPending = false
            if (result !== "accepted" || !root.visible)
                return
            const name = (values.name || "").trim()
            if (!root.ready)
                root.showError(qsTr("The modem is not ready. Nothing was saved."))
            else if (name.length === 0)
                root.showError(qsTr("Enter the access point's name."))
            else
                root.backend.saveAccessPoint(name, values.user || "", values.password || "")
        }
    }

    Rectangle {
        visible: root.errorMessage.length > 0
        z: 100
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 22
        width: Math.min(parent.width - 32, toastText.implicitWidth + 40)
        height: toastText.implicitHeight + 32
        color: "#ed25313a"
        radius: 10
        Text {
            id: toastText
            objectName: "mobileDataError"
            width: parent.width - 40
            anchors.centerIn: parent
            text: root.errorMessage
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            font.family: Fonts.family
            font.pixelSize: 26
            color: "white"
        }
    }

    Flickable {
        id: scroller
        anchors.fill: parent
        contentHeight: column.implicitHeight + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            width: scroller.width

            Item {
                width: parent.width
                height: 70
                WRSwitch {
                    objectName: "mobileDataSwitch"
                    padding: 0
                    indicator: Item {}
                    checked: root.dataOn
                    Accessible.role: Accessible.CheckBox
                    Accessible.checked: checked
                    Accessible.name: root.dataOn ? qsTr("Turn off mobile data") : qsTr("Turn on mobile data")
                    x: 26
                    width: headingText.implicitWidth + 120
                    height: 56
                    enabled: root.ready
                    onToggled: {
                        root.setData(checked)
                        checked = Qt.binding(() => root.dataOn)
                    }
                    contentItem: Item {
                        Text {
                            id: headingText
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Mobile Data")
                            textFormat: Text.PlainText
                            font.family: Fonts.family
                            font.pixelSize: 36
                            font.weight: Font.DemiBold
                            color: "white"
                        }
                        Rectangle {
                            objectName: "mobileDataSwitchTrack"
                            x: headingText.width + 20
                            anchors.verticalCenter: parent.verticalCenter
                            width: 100; height: 50; radius: 25
                            color: root.dataOn ? "#00d9e7" : "#777e83"
                            Rectangle {
                                x: root.dataOn ? 50 : 0
                                width: 50; height: 50; radius: 25
                                color: "white"
                            }
                        }
                    }
                    background: Item {}
                }
            }

            Text {
                objectName: "mobileDataStatus"
                x: 26
                width: parent.width - 52
                bottomPadding: 24
                text: root.backend ? root.backend.mobileDataStatus : qsTr("Connectivity service unavailable.")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: "#d4dadd"
                font.family: Fonts.family
                font.pixelSize: 28
            }

            SettingsRow {
                objectName: "mobileDataNetwork"
                x: 16
                width: parent.width - 32
                visible: !!root.mobile.sim
                heading: qsTr("Network")
                detail: root.mobile.operator
                    ? qsTr("%1, signal %2%").arg(root.mobile.operator).arg(root.mobile.strength || 0)
                    : qsTr("No network")
                enabled: false
            }
            SettingsRow {
                objectName: "mobileDataRoaming"
                x: 16
                width: parent.width - 32
                heading: qsTr("Data while roaming")
                detail: qsTr("Using data abroad can cost a lot.")
                toggle: true
                enabled: root.ready
                opacity: enabled ? 1 : 0.45
                checked: root.roamingOn
                onToggled: {
                    root.setRoaming(checked)
                    checked = Qt.binding(() => root.roamingOn)
                }
            }
            SettingsRow {
                objectName: "mobileDataAccessPoint"
                x: 16
                width: parent.width - 32
                heading: qsTr("Access point")
                detail: root.accessPoint.name || qsTr("Not set")
                enabled: root.ready
                opacity: enabled ? 1 : 0.45
                onClicked: root.editAccessPoint()
            }
        }
    }
}
