import QtQuick

QtObject {
    property bool serviceAvailable: true
    property var mobileData: ({modem: true, sim: true, operator: "OpenTel", strength: 80,
                               state: "Off", roaming: false, inUse: false})
    property string mobileDataStatus: "Mobile data is off."
    property var accessPoint: ({name: "internet", user: "me"})
    property var calls: []
    signal changed()
    signal errorOccurred(string message)

    function report(what) { mobileData = Object.assign({}, mobileData, what) }
    function refresh() { }
    // The real one also says at once that it has changed, because it is busy now.
    function loadAccessPoint() { calls = calls.concat(["load"]); report({}) }
    function setMobileDataEnabled(on) { calls = calls.concat(["data " + on]) }
    function setMobileDataRoaming(on) { calls = calls.concat(["roaming " + on]) }
    function saveAccessPoint(name, user, password) {
        calls = calls.concat(["save " + [name, user, password].join("|")])
    }
}
