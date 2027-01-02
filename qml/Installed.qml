import QtQuick
import QtCore
import QtQuick.Controls.Basic

// The applications of the list, which can be shared with another computer or another person.
Item {
    id: root

    property string result: ""
    signal opened(string key)
    signal browse()

    readonly property bool personal: { store.revision; return store.flakes.some(key => store.settings(key).length > 0); }

    function pick(save) {
        picker.saving = save;
        picker.active = true;
    }
    function read(file) {
        const answer = store.readShared(file);
        if (answer.problem) {
            result = Tr.t(answer.problem);
            return;
        }
        // One that is already here, whatever installed it, has nothing to ask.
        const mine = appimages.items.map(item => item.id);
        const entries = answer.entries.filter(entry => entry.kind === "appimage" ? !mine.includes(entry.key)
            : entry.kind === "service" ? store.status(entry.key, "") === "" : entry.kind !== "app" || store.status(entry.key, catalog.app(entry.key).packageName ?? "") === "")
            .map(entry => entry.kind === "appimage" && !appimages.available ? Object.assign({ problem: "ai-no-support" }, entry) : entry);
        result = entries.length === 0 ? Tr.t("shareNothing") : "";
        // The applications first, then what needs more care.
        if (entries.length > 0)
            incoming.show(entries.sort((a, b) => (b.kind === "app") - (a.kind === "app")));
    }

    Loader {
        id: picker
        property bool saving: false
        active: false
        source: active ? "FilePicker.qml" : ""
        onLoaded: {
            item.title = Tr.t(saving ? "shareExport" : "shareImport");
            item.nameFilters = ["JSON (*.json)"];
            item.defaultSuffix = "json";
            item.save = saving;
            if (saving)
                item.selectedFile = StandardPaths.writableLocation(StandardPaths.DocumentsLocation) + "/nihility-center-list.json";
            item.open();
        }
        Connections {
            target: picker.item
            function onPicked(file) {
                if (picker.saving)
                    root.result = Tr.t(store.exportList(file, personalBox.checked) ? "shareSaved" : "shareFailed");
                else
                    root.read(file);
                picker.active = false;
            }
            function onClosed() { picker.active = false; }
        }
    }

    // ---- Export ---- //
    Sheet {
        id: outgoing
        onAboutToShow: personalBox.checked = false
        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("shareExport"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: Tr.t("shareExportText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Check { id: personalBox; visible: root.personal; width: parent.width; text: Tr.t("shareSettings") }
            Text { visible: root.personal; width: parent.width; text: Tr.t("shareSettingsText"); color: theme.colors.warning; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: outgoing.close() }
                PushButton { text: Tr.t("shareSave"); onClicked: { outgoing.close(); root.pick(true); } }
            }
        }
    }

    // ---- Import ---- //
    Sheet {
        id: incoming
        property var entries: []
        property var ticked: []
        // Settings and caches only make sense with their flake.
        function usable(index) {
            const entry = entries[index];
            if (entry.problem)
                return false;
            return !["settings", "cache"].includes(entry.kind)
                || entries.some((other, place) => ["flake", "module", "service"].includes(other.kind) && other.key === entry.key && ticked[place]);
        }
        function show(list) {
            entries = list;
            // The stores are checked. Everything else waits for a yes.
            ticked = list.map(entry => entry.kind === "app" && !entry.problem);
            open();
        }
        function tick(index, on) {
            const copy = ticked.slice();
            copy[index] = on;
            ticked = copy;
        }
        readonly property var chosen: entries.filter((entry, index) => ticked[index] && usable(index))

        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("shareImport"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: Tr.t("shareImportText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            ListView {
                width: parent.width
                height: Math.min(contentHeight, root.Window.height - 280)
                spacing: 8
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { }
                model: incoming.entries
                delegate: Rectangle {
                    id: line
                    required property var modelData
                    required property int index
                    readonly property string called: line.modelData.key.startsWith("service:") && !line.modelData.problem ? Tr.t("sv-" + line.modelData.key.slice(8)) : line.modelData.name
                    readonly property string risk: modelData.problem ? Tr.t(modelData.problem) : modelData.kind === "app" ? "" : Tr.t("share-" + modelData.kind)
                    width: ListView.view.width - 12
                    height: about.implicitHeight + 24
                    radius: 14
                    color: theme.card
                    border.width: 1
                    border.color: theme.colors.border
                    Column {
                        id: about
                        anchors { left: parent.left; right: parent.right; margins: 14; verticalCenter: parent.verticalCenter }
                        spacing: 6
                        Check {
                            width: parent.width
                            enabled: { incoming.ticked; return incoming.usable(line.index); }
                            opacity: enabled ? 1 : 0.45
                            checked: incoming.ticked[line.index] && enabled
                            text: (["settings", "cache"].includes(line.modelData.kind) ? Tr.t("shareName-" + line.modelData.kind).arg(line.called)
                                : line.modelData.kind === "app" ? catalog.app(line.modelData.key).name + (line.modelData.key.startsWith("flathub:") ? "  ·  Flathub" : "")
                                : line.called)
                            onToggled: incoming.tick(line.index, checked)
                        }
                        Text { visible: text !== ""; width: parent.width; text: line.modelData.text ?? ""; color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.Wrap; textFormat: Text.PlainText }
                        Text { visible: text !== ""; width: parent.width; text: line.risk; color: theme.colors.warning; font.pixelSize: 12; lineHeight: 1.15; wrapMode: Text.WordWrap }
                    }
                }
            }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: incoming.close() }
                PushButton {
                    enabled: incoming.chosen.length > 0
                    text: Tr.t("shareAdd")
                    onClicked: {
                        const chosen = incoming.chosen;
                        incoming.close();
                        // The AppImages first: the list must not move once a rebuild runs.
                        appimages.add(chosen.filter(entry => entry.kind === "appimage").map(entry => entry.entry));
                        store.addShared(chosen.filter(entry => entry.kind !== "appimage"));
                    }
                }
            }
        }
    }

    // ---- Selection ---- //
    SelectionSheet {
        id: bulk
        onDone: choosing.stop()
        onRemoveAsked: entries => { choosing.stop(); removal.askAll(entries); }
    }
    RemoveApp { id: removal }

    // ---- Page ---- //
    Item {
        id: header
        width: parent.width - 12
        height: Math.max(title.height, buttons.height)
        // In a small window, the buttons of the selection take its place.
        Text { id: title; visible: width + choosing.width + 16 <= header.width; anchors.verticalCenter: parent.verticalCenter; text: Tr.t("installed"); color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold }
        Flow {
            id: buttons
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            width: parent.width - title.width - 16
            layoutDirection: Qt.RightToLeft
            spacing: 8
            visible: store.configured
            Selection {
                id: choosing
                keys: { store.revision; return store.managed.filter(key => store.status(key, "") === "installed"); }
                onNext: keys => bulk.show(keys.map(key => { const app = catalog.app(key); return { key: key, name: app.name, packageName: app.packageName ?? "" }; }))
            }
            PushButton { visible: !choosing.active; kind: "soft"; text: Tr.t("shareImport"); enabled: store.state === "idle"; onClicked: root.pick(false) }
            PushButton { visible: !choosing.active; kind: "soft"; text: Tr.t("shareExport"); enabled: { store.revision; return store.managed.length + store.flakes.length > 0 || services.items.some(item => store.status(item.key, "") === "installed"); } onClicked: outgoing.open() }
        }
    }
    Text {
        id: message
        anchors { top: header.bottom; topMargin: visible ? 10 : 0 }
        visible: text !== ""
        width: parent.width - 12
        height: visible ? implicitHeight : 0
        text: root.result
        color: theme.quiet
        font.pixelSize: 13
        wrapMode: Text.WordWrap
    }
    Rectangle {
        id: newer
        readonly property var old: { store.revision; return store.pending.some(change => change.key.startsWith("channel:")) ? [] : store.oldChannels; }
        anchors { top: message.bottom; topMargin: visible ? 14 : 0; left: parent.left; right: parent.right; rightMargin: 12 }
        visible: old.length > 0
        height: visible ? 58 : 0
        radius: 14
        color: theme.card
        border.width: 1
        border.color: theme.colors.border
        Text {
            anchors { left: parent.left; leftMargin: 18; right: newerButton.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
            text: Tr.t("channelOld").arg(newer.old.map(channel => channel === "stable" ? channels.number : channel).join(", "))
            color: theme.colors.text
            font.pixelSize: 14
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        PushButton { id: newerButton; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: Tr.t("update"); enabled: store.state === "idle"; onClicked: store.updateChannels() }
    }
    AppGrid {
        id: mine
        selection: choosing
        anchors { top: newer.bottom; topMargin: 18; left: parent.left; right: parent.right; bottom: parent.bottom }
        apps: { catalog.count; return store.managed.map(key => Object.assign(catalog.app(key), { entry: key })); } // the catalog puts Nix and Flathub under one key
        onOpened: key => root.opened(key)
    }
    Message {
        visible: mine.count === 0
        icon: "check"
        text: Tr.t("nothingInstalled")
        PushButton { anchors.horizontalCenter: parent.horizontalCenter; text: Tr.t("heroButton"); onClicked: root.browse() }
    }
}
