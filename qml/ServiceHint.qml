import QtQuick

// Points to the Services page, for an application that does nothing alone.
Rectangle {
    id: root

    property string service
    readonly property var item: services.items.find(item => item.id === service) ?? null
    // A desktop and a login screen have their own page.
    readonly property bool whole: ["desktops", "compositors", "login"].includes(item?.group)
    readonly property bool done: { store.revision; return ["installed", "system"].includes(store.status("service:" + service, "")); }
    signal asked(string service)

    height: Math.max(56, words.implicitHeight + 24)
    radius: 14
    color: Qt.tint(theme.colors.surface, theme.colors.accentSoft)
    border.width: 1
    border.color: theme.colors.border

    Icon { id: mark; x: 18; anchors.verticalCenter: parent.verticalCenter; width: 22; height: 22; name: root.item?.icon ?? "power"; color: theme.colors.accent }
    Text {
        id: words
        anchors { left: mark.right; leftMargin: 16; right: go.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
        text: Tr.t(root.whole ? (root.done ? "dkHintDone" : "dkHint") : root.done ? "svHintDone" : "svHint").arg(Tr.t("sv-" + root.service))
        color: theme.colors.text
        font.pixelSize: 13
        lineHeight: 1.15
        wrapMode: Text.WordWrap
    }
    PushButton { id: go; anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } text: Tr.t(root.whole ? "dkSee" : "svSee"); onClicked: root.asked(root.service) }
}
