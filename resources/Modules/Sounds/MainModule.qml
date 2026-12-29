import QtQuick
import QtQuick.Controls
import OpenWave.Fonts 1.0
import OpenWave.Controls 1.0
import OpenWave.Theme 1.0
import OceanSettings 1.0

Item {
    id: root
    objectName: "soundsModule"
    readonly property var library: typeof Ringtones !== "undefined" ? Ringtones : null
    readonly property var prompts: typeof Prompts !== "undefined" ? Prompts : null
    readonly property bool ready: !!library && library.available
    readonly property var ringtones: ready ? library.ringtones : []
    readonly property bool adding: !!library && library.adding
    property string pendingRemoval: ""
    property string message: ""

    function show(text) {
        message = text
        messageTimer.restart()
    }

    function choose(name) {
        if (name !== library.chosen)
            library.choose(name)
        library.preview(name)
    }

    function askToRemove(name) {
        if (pendingRemoval.length > 0 || !prompts || prompts.busy)
            return
        pendingRemoval = name
        prompts.confirmation(qsTr("Remove ringtone?"), qsTr("%1 will be deleted from this phone.").arg(name),
            {acceptLabel: qsTr("Remove"), cancelLabel: qsTr("Cancel")})
    }

    function cancelPrompt() {
        const waiting = pendingRemoval.length > 0
        pendingRemoval = ""
        if (waiting && prompts && prompts.busy)
            prompts.cancel()
    }

    function openEntry(key) {
        if (key === "add-ringtone" && ready)
            library.add()
    }

    function back() {
        if (pendingRemoval.length === 0 || !prompts || !prompts.busy)
            return false
        cancelPrompt()
        return true
    }

    onVisibleChanged: {
        if (visible) {
            if (library)
                library.refresh()
            return
        }
        cancelPrompt()
        if (library)
            library.stopPreview()
    }
    Component.onCompleted: if (library) library.refresh()
    Component.onDestruction: {
        cancelPrompt()
        if (library)
            library.stopPreview()
    }

    Timer {
        id: messageTimer
        interval: 4000
        onTriggered: root.message = ""
    }

    Connections {
        target: root.library
        ignoreUnknownSignals: true
        function onErrorOccurred(text) { root.show(text) }
        function onAdded(name, shortened) {
            root.show(shortened ? qsTr("%1 is your ringtone now. Only its first minute is used.").arg(name)
                                : qsTr("%1 is your ringtone now.").arg(name))
        }
    }

    Connections {
        target: root.prompts
        ignoreUnknownSignals: true
        function onFinished(requestId, result, text) {
            const name = root.pendingRemoval
            root.pendingRemoval = ""
            if (name.length > 0 && result === "accepted" && root.library)
                root.library.remove(name)
        }
    }

    Rectangle {
        visible: root.message.length > 0
        z: 100
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 22
        width: Math.min(parent.width - 32, messageText.implicitWidth + 40)
        height: messageText.implicitHeight + 32
        color: "#ed25313a"
        radius: 10
        Text {
            id: messageText
            objectName: "soundsMessage"
            width: parent.width - 40
            anchors.centerIn: parent
            text: root.message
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

            Text {
                x: 26
                height: 58
                verticalAlignment: Text.AlignVCenter
                text: qsTr("Ringtone")
                textFormat: Text.PlainText
                font.family: Fonts.family
                font.pixelSize: 36
                font.weight: Font.DemiBold
                color: "white"
            }
            Text {
                objectName: "soundsStatus"
                x: 26
                width: parent.width - 52
                bottomPadding: 16
                text: !root.ready ? qsTr("The sound service is unavailable.")
                    : root.ringtones.length === 0 ? qsTr("There are no ringtones yet. Calls do not ring.")
                    : qsTr("Tap one to hear it and to use it for calls.")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: "#d4dadd"
                font.family: Fonts.family
                font.pixelSize: 28
            }

            Repeater {
                model: root.ringtones

                AbstractButton {
                    id: row
                    required property var modelData
                    readonly property bool chosen: modelData.name === root.library.chosen
                    objectName: "ringtone-" + modelData.name
                    x: 16
                    width: column.width - 32
                    height: 100
                    Accessible.name: modelData.name
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: chosen
                    onClicked: root.choose(modelData.name)
                    background: Rectangle {
                        color: row.down ? "#18ffffff" : "transparent"
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 1
                            color: "#80ffffff"
                        }
                    }
                    contentItem: Item {
                        Rectangle {
                            id: mark
                            x: 10
                            anchors.verticalCenter: parent.verticalCenter
                            width: 38; height: 38; radius: 19
                            color: "transparent"
                            border.width: 3
                            border.color: row.chosen ? Theme.accentColor : "#a0a8ad"
                            Rectangle {
                                anchors.centerIn: parent
                                width: 20; height: 20; radius: 10
                                visible: row.chosen
                                color: Theme.accentColor
                            }
                        }
                        Text {
                            anchors.left: mark.right
                            anchors.leftMargin: 22
                            anchors.right: removeButton.visible ? removeButton.left : parent.right
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: row.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font.family: Fonts.family
                            font.pixelSize: 32
                            color: "white"
                        }
                        AbstractButton {
                            id: removeButton
                            objectName: "remove-" + row.modelData.name
                            visible: row.modelData.added
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            width: removeText.implicitWidth + 32
                            height: parent.height
                            Accessible.name: qsTr("Remove %1").arg(row.modelData.name)
                            onClicked: root.askToRemove(row.modelData.name)
                            contentItem: Text {
                                id: removeText
                                text: qsTr("Remove")
                                textFormat: Text.PlainText
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                font.family: Fonts.family
                                font.pixelSize: 26
                                color: removeButton.down ? "white" : "#d4dadd"
                            }
                        }
                    }
                }
            }

            Item { width: 1; height: 28 }
            WRButton {
                objectName: "addRingtone"
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(420, parent.width - 52)
                height: 84
                text: root.adding ? qsTr("Adding…") : qsTr("Add ringtone")
                enabled: root.ready && !root.adding
                fontPixelSize: 30
                textColor: "white"
                surfaceColor: "#40ffffff"
                pressedSurfaceColor: "#60ffffff"
                onClicked: root.library.add()
            }
            Text {
                x: 26
                width: parent.width - 52
                topPadding: 14
                text: qsTr("MP3, Ogg or M4A. From a longer song, the first minute is used.")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                color: "#d4dadd"
                font.family: Fonts.family
                font.pixelSize: 24
            }
        }
    }
}
