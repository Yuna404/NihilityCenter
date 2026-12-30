import QtQuick

// Asks before an application leaves, and offers to delete its data.
Sheet {
    id: root

    property string name
    property int count: 1
    property bool later: false // the application only leaves at the next rebuild
    property var action: null // gets the folders to delete

    width: Math.min(600, parent.width - 60)

    function ask(key, name, packageName, action) {
        root.name = name;
        count = 1;
        root.action = action;
        later = !key.startsWith("appimage:");
        data.look(key, packageName);
        open();
    }
    // Several at once: { key, name, packageName }. They leave at the next rebuild, each one with its own data.
    function askAll(entries) {
        name = entries.map(entry => entry.name).join(", ");
        count = entries.length;
        later = true;
        action = () => {
            const chosen = data.picked;
            store.toggleAll(entries.map(entry => entry.key));
            entries.forEach(entry => leftovers.plan(entry.key, chosen.filter(item => item.key === entry.key).map(item => item.path)));
        };
        data.lookAll(entries);
        open();
    }

    contentItem: Column {
        spacing: 14
        Text { width: parent.width; text: root.count > 1 ? Tr.t("removeTitleAll").arg(root.count) : Tr.t("removeTitle").arg(root.name); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
        Text { visible: root.count > 1; width: parent.width; text: root.name; color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight; textFormat: Text.PlainText }
        DataPicker { id: data; width: parent.width; room: root.parent.height - 380; later: root.later; several: root.count > 1 }
        Row {
            anchors.right: parent.right
            spacing: 10
            PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: root.close() }
            PushButton {
                kind: "danger"
                text: Tr.t(data.chosen.length > 0 ? root.count > 1 ? "removeWithDataAll" : "removeWithData" : "remove")
                onClicked: {
                    root.action(data.chosen);
                    root.close();
                }
            }
        }
    }
}
