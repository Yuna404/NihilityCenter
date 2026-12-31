import QtQuick

// How many versions of the system stay.
Item {
    id: root

    property int count: -1 // nothing chosen yet
    signal picked(int count)

    implicitHeight: 38
    function read() { count = storage.limit(); }
    Component.onCompleted: read()
    Connections { target: store; function onStateChanged() { root.read(); } }

    Text { anchors { left: parent.left; right: choice.left; rightMargin: 8; verticalCenter: parent.verticalCenter } text: Tr.t("keepMost"); color: theme.colors.text; font.pixelSize: 13; elide: Text.ElideRight }
    Segments {
        id: choice
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        name: Tr.t("keepMost")
        // One set by hand shows too.
        values: [3, 5, 10].concat(root.count > 0 && ![3, 5, 10].includes(root.count) ? [root.count] : []).sort((a, b) => a - b).concat(0)
        current: root.count
        label: value => value > 0 ? String(value) : Tr.t("keepAll")
        onPicked: value => root.picked(value)
    }
}
