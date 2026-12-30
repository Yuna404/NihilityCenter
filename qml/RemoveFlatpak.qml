import QtQuick

// Before Flatpak leaves: what becomes of its applications. The gear, the Services page and the flake card all come here.
Sheet {
    id: root
    width: Math.min(600, parent.width - 60)

    readonly property var apps: { store.revision; return store.managed.filter(key => key.startsWith("flathub:")); }
    readonly property var staying: { store.revision; return apps.filter(key => store.status(key, "") !== "removing"); }

    // Each application takes its own folders with it.
    function leave(keys) {
        const paths = data.chosen;
        store.toggleAll(keys);
        keys.forEach(key => leftovers.plan(key, key === "service:flatpak" ? paths : paths.filter(path => path.endsWith("/" + key.slice(8)) || path.endsWith("/" + key.slice(8) + ".desktop"))));
        close();
    }
    onAboutToShow: data.look("service:flatpak", "")

    contentItem: Column {
        spacing: 14
        Text { width: parent.width; text: Tr.t("flatpakLeave"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
        Text { width: parent.width; text: Tr.t(root.apps.length > 0 ? "flatpakLeaveApps" : "flatpakLeaveNone"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
        Text { visible: root.apps.length > 0; width: parent.width; text: { catalog.count; return root.apps.map(key => catalog.app(key).name).join(", "); } color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; wrapMode: Text.WordWrap; maximumLineCount: 4; elide: Text.ElideRight; textFormat: Text.PlainText }
        DataPicker { id: data; width: parent.width; room: root.parent.height - 520; later: true }
        Text { visible: data.found && !data.wanted; width: parent.width; text: Tr.t("flatpakLeaveData"); color: theme.colors.textMuted; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
        Flow {
            width: parent.width
            layoutDirection: Qt.RightToLeft
            spacing: 10
            PushButton { visible: root.staying.length > 0; text: Tr.t("flatpakAppsFirst"); onClicked: root.leave(root.staying) }
            PushButton { kind: "danger"; text: Tr.t(root.apps.length > 0 ? "flatpakAnyway" : "remove"); onClicked: root.leave(["service:flatpak"]) }
            PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: root.close() }
        }
    }
}
