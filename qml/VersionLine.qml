import QtQuick

// One version of the system: its date, what it is now, and the way back to it.
Item {
    id: root

    property var entry
    property bool free: true
    // A new kernel only comes with a restart, even when the rest already runs.
    readonly property bool waits: entry.chosen && (entry.state === "next" || computer.read().restart)
    signal asked()

    implicitHeight: 42

    Column {
        anchors { left: parent.left; right: back.visible ? back.left : parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
        spacing: 1
        Text { width: parent.width; text: root.entry.date.toLocaleString(Qt.locale(), Tr.french ? "d MMMM yyyy, HH:mm" : "MMMM d yyyy, HH:mm"); color: theme.colors.text; font.pixelSize: 13; font.weight: root.entry.chosen ? Font.DemiBold : Font.Normal; elide: Text.ElideRight }
        Text {
            width: parent.width
            text: Tr.t("versionNumber").arg(root.entry.number) + (root.waits ? "  ·  " + Tr.t("version-next") : root.entry.state ? "  ·  " + Tr.t("version-" + root.entry.state) : "")
            color: root.waits ? theme.colors.warning : root.entry.state === "now" ? theme.colors.accent : theme.quiet
            font.pixelSize: 12
            font.weight: root.waits || root.entry.state === "now" ? Font.DemiBold : Font.Normal
            elide: Text.ElideRight
        }
    }
    PushButton {
        id: back
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        visible: !root.entry.chosen && root.entry.state !== "same"
        enabled: root.free
        kind: "soft"
        implicitHeight: 30
        leftPadding: 12
        rightPadding: 12
        font.pixelSize: 12
        text: Tr.t(root.entry.newer ? "versionAgain" : "versionBack")
        Accessible.name: text + " " + root.entry.number
        onClicked: root.asked()
    }
}
