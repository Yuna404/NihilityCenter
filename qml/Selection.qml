import QtQuick

// The button that starts a selection, then the buttons that end it. The cards show a SelectMark.
Row {
    id: root

    property var keys: [] // what can be selected
    property bool active: false
    property var ticked: ({})
    readonly property var picked: active ? keys.filter(key => ticked[key]) : []
    readonly property bool all: keys.length > 0 && picked.length === keys.length
    signal next(var keys)

    spacing: 8

    function toggle(key) { ticked = Object.assign({}, ticked, { [key]: !ticked[key] }); }
    function stop() {
        active = false;
        ticked = ({});
    }

    PushButton { visible: !root.active; enabled: store.state === "idle" && root.keys.length > 0; text: Tr.t("flakeSelect"); onClicked: root.active = true }
    PushButton { visible: root.active; kind: "soft"; text: Tr.t("cancel"); onClicked: root.stop() }
    PushButton {
        visible: root.active
        kind: "soft"
        text: Tr.t(root.all ? "selectNone" : "selectAll")
        onClicked: root.ticked = root.all ? ({}) : Object.assign({}, ...root.keys.map(key => ({ [key]: true })))
    }
    PushButton { visible: root.active; enabled: root.picked.length > 0; text: Tr.t("selectNext") + (root.picked.length > 0 ? "  " + root.picked.length : ""); onClicked: root.next(root.picked) }
}
