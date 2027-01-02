import QtQuick
import QtQuick.Controls.Basic

// What a service or a desktop does, and its boxes.
Sheet {
    id: sheet

    property bool free: true
    property bool removable: true
    signal removeAsked(var item)

    property var item: ({ id: "", key: "", boxes: [] })
    property var ticked: ({})
    readonly property string status: { store.revision; return item.key ? store.status(item.key, "") : ""; }
    readonly property bool added: status === "installed" || status === "adding"
    // One of the configuration, or one that has no box, is only read.
    readonly property bool editable: status !== "system" && (!added || (item.boxes ?? []).length > 0)

    function show(one) {
        item = one;
        const saved = store.settings(one.key);
        const next = {};
        for (const box of one.boxes ?? []) {
            const found = saved.find(setting => setting.path.length === 1 && setting.path[0] === box.name);
            next[box.name] = found ? found.value === true : box.on;
        }
        ticked = next;
        open();
    }
    function tick(name, on) {
        const next = Object.assign({}, ticked);
        next[name] = on;
        ticked = next;
    }
    function accept() {
        // Only the boxes that are not in their usual state are written.
        const settings = (item.boxes ?? []).filter(box => ticked[box.name] !== box.on).map(box => ({ path: [box.name], value: ticked[box.name] }));
        // The configuration has its own nix-flatpak: it is turned on, not loaded a second time.
        if (item.id === "flatpak" && (store.flathubProblem === "no-flatpak" || (store.flathubProblem === "" && store.settings(item.key).some(setting => setting.path[0] === "own"))))
            settings.push({ path: ["own"], value: true });
        store.useSettings(item.key, settings);
        if (!added)
            store.toggle(item.key);
        close();
    }
    contentItem: Column {
        spacing: 14
        Text { width: parent.width; text: Tr.t("sv-" + sheet.item.id); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
        Text { width: parent.width; text: Tr.t("svText-" + sheet.item.id); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
        Flickable {
            width: parent.width
            height: Math.min(contentHeight, Math.max(120, (sheet.parent?.height ?? 0) - 340))
            contentHeight: Math.ceil(more.implicitHeight) + 1 // or the lower border is cut
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            Column {
                id: more
                width: parent.width - (parent.parent.contentHeight > parent.parent.height ? 12 : 0)
                spacing: 14
                Rectangle {
                    width: parent.width
                    height: note.implicitHeight + 24
                    radius: 14
                    color: theme.card
                    border.width: 1
                    border.color: theme.colors.border
                    Text { id: note; anchors { left: parent.left; right: parent.right; margins: 14; verticalCenter: parent.verticalCenter } text: Tr.t("svNote-" + sheet.item.id); color: theme.colors.text; font.pixelSize: 13; lineHeight: 1.2; wrapMode: Text.WordWrap }
                }
                Repeater {
                    model: sheet.status === "system" ? [] : sheet.item.boxes ?? []
                    Column {
                        id: line
                        required property var modelData
                        readonly property string text: modelData.name === "autostart" ? "svBox-autostart" : "svBox-" + sheet.item.id + "-" + modelData.name
                        width: more.width
                        spacing: 3
                        Check { width: parent.width; text: Tr.t(line.text); checked: sheet.ticked[line.modelData.name] ?? false; onToggled: sheet.tick(line.modelData.name, checked) }
                        Text { visible: !!Tr.words[line.text + "Text"]; leftPadding: 36; width: parent.width; text: Tr.t(line.text + "Text"); color: theme.colors.textMuted; font.pixelSize: 12; lineHeight: 1.15; wrapMode: Text.WordWrap }
                    }
                }
            }
        }
        Flow {
            width: parent.width
            layoutDirection: Qt.RightToLeft
            spacing: 10
            PushButton { visible: sheet.editable; enabled: sheet.free; text: Tr.t(sheet.added ? "svKeep" : "svAdd"); onClicked: sheet.accept() }
            PushButton { visible: sheet.removable && sheet.status === "installed"; enabled: sheet.free; kind: "danger"; text: Tr.t("remove"); onClicked: { sheet.close(); sheet.removeAsked(sheet.item); } }
            PushButton { kind: "soft"; text: Tr.t(sheet.editable ? "cancel" : "close"); onClicked: sheet.close() }
        }
        Text { visible: sheet.removable && sheet.status === "installed" && sheet.item.id !== "flatpak"; width: parent.width; text: Tr.t("svRemoveText"); color: theme.colors.textMuted; font.pixelSize: 12; lineHeight: 1.15; wrapMode: Text.WordWrap }
    }
}
