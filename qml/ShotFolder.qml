import QtQuick

// The folder of the screenshots, chosen in the window of the system. The date in their name is kept, and not shown.
Item {
    id: root
    property string path
    readonly property string folder: path === "null" || path === "" ? "" : path.includes("/") ? path.slice(0, path.lastIndexOf("/")).replace(/%%/g, "%") || "/" : "~"
    width: parent?.width ?? 0
    height: line.height

    Setting {
        id: line
        name: Tr.t("cmp-shotPath")
        note: compositor.shortcuts.some(shortcut => /^noctalia .*screenshot/.test(shortcut.action)) ? Tr.t("shotNoctalia") : ""
        Row {
            spacing: 12
            Text { anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, 240); text: root.folder || Tr.t("shotNowhere"); color: theme.colors.textMuted; font.pixelSize: 14; elide: Text.ElideLeft; textFormat: Text.PlainText }
            PushButton { kind: "soft"; text: Tr.t("shotChoose"); onClicked: picker.active = true }
        }
    }
    Loader {
        id: picker
        active: false
        source: active ? "FolderPicker.qml" : ""
        onLoaded: item.open()
        Connections {
            target: picker.item
            function onPicked(folder) { picker.active = false; compositor.saveShotsIn(folder); }
            function onClosed() { picker.active = false; }
        }
    }
}
