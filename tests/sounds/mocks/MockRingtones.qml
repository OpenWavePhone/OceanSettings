import QtQuick

QtObject {
    property bool available: true
    property bool adding: false
    property string chosen: "Waves"
    property var ringtones: [{name: "Waves", added: false}, {name: "My song", added: true}]
    property var calls: []
    signal added(string name, bool shortened)
    signal errorOccurred(string message)
    function log(text) { calls = calls.concat([text]) }
    function refresh() { log("refresh") }
    function add() { log("add"); adding = true }
    function choose(name) { log("choose " + name); chosen = name }
    function remove(name) { log("remove " + name) }
    function preview(name) { log("preview " + name) }
    function stopPreview() { log("stop") }
}
