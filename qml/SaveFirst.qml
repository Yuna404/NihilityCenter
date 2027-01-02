import QtQuick
import QtQuick.Controls.Basic

// Asks for a name and a pin, then saves the configuration. With an action, it runs after the backup, or without it.
Sheet {
    id: root

    width: Math.min(600, parent.width - 60)
    property var action: null
    property var about: null // another title and text
    property bool waiting: false
    property bool failed: false

    function ask(next, words) {
        action = next ?? null;
        about = words ?? null;
        failed = false;
        name.clear();
        pinned.checked = false;
        never.checked = false;
        never.visible = false;
        open();
        name.forceActiveFocus();
    }
    // Before the list of applications changes. Not asked again when the person said so, except for a service or a desktop.
    function apply() {
        const light = store.pending.every(change => !change.key.startsWith("service:"));
        if (light && !theme.offerSave) {
            store.apply();
            return;
        }
        ask(() => {
            if (light && never.checked)
                theme.offerSave = false;
            store.apply();
        });
        never.visible = light;
    }
    function save() {
        failed = false;
        waiting = true;
        backups.save(name.text, pinned.checked);
        // It can refuse at once.
        waiting = backups.saving;
        failed = !waiting;
    }
    function go() {
        const next = action;
        close();
        if (next)
            next();
    }
    closePolicy: waiting ? Popup.NoAutoClose : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Connections {
        target: backups
        enabled: root.waiting
        function onSaved(path) {
            root.waiting = false;
            root.failed = path === "";
            if (path)
                root.go();
        }
    }

    contentItem: Column {
        spacing: 14
        Text { width: parent.width; text: root.about?.title ?? Tr.t(root.action ? "saveFirst" : "saveNew"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
        Text { width: parent.width; text: root.about ? root.about.text + "\n\n" + Tr.t("versionSave") : Tr.t(root.action ? "saveFirstText" : "saveNewText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
        TextField {
            id: name
            ContextMenu.menu: null
            ContextMenu.onRequested: place => EditMenu.show(name, place)
            width: parent.width
            height: 44
            leftPadding: 18
            rightPadding: 18
            maximumLength: 60
            enabled: !root.waiting
            placeholderText: Tr.t("saveName")
            Accessible.name: placeholderText
            placeholderTextColor: theme.colors.textMuted
            color: theme.colors.text
            selectionColor: theme.colors.accent
            selectedTextColor: theme.colors.onAccent
            font.pixelSize: 14
            onAccepted: root.save()
            background: Rectangle {
                radius: height / 2
                color: theme.card
                border.width: 1
                border.color: name.activeFocus ? theme.colors.accent : theme.colors.border
                Behavior on border.color { ColorAnimation { duration: Motion.quick } }
            }
        }
        Check { id: pinned; width: parent.width; enabled: !root.waiting; text: Tr.t("savePin") }
        Text { width: parent.width; text: Tr.t("savePinText"); color: theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
        Check { id: never; width: parent.width; enabled: !root.waiting; text: Tr.t("saveNever") }
        Text { visible: root.failed; width: parent.width; text: backups.reachable ? Tr.t(backups.full() ? "saveFull" : "saveFailed") : Tr.t("backupAway").arg(backups.shown(backups.folder)); color: theme.colors.danger; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
        Flow {
            width: parent.width
            layoutDirection: Qt.RightToLeft
            spacing: 10
            PushButton { enabled: !root.waiting; text: Tr.t(root.waiting ? "saving" : root.action ? "saveAndGo" : "save"); onClicked: root.save() }
            PushButton { visible: !!root.action; enabled: !root.waiting; kind: "soft"; text: Tr.t("saveWithout"); onClicked: root.go() }
            PushButton { enabled: !root.waiting; kind: "soft"; text: Tr.t("cancel"); onClicked: root.close() }
        }
    }
}
