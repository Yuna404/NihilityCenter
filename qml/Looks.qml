import QtQuick
import QtCore
import QtQuick.Controls.Basic

// Whole looks under one name: keep the one of now, put another one on, give one to a friend.
TunePage {
    id: root
    title: Tr.t("looks")
    text: Tr.t("looksText")
    compositing: false
    cards: true
    problem: looks.problem ? Tr.t("looksProblem-" + looks.problem) : ""
    readonly property string news: looks.sent + looks.missed.join()
    onNewsChanged: if (news) view.contentY = 0 // it is told at the top
    ready: compositor.ready
    Component.onCompleted: { compositor.refresh(); iconThemes.refresh(); looks.refresh(); }

    signal installAsked(string id, string key, bool dark)
    readonly property bool idle: looks.busy === "" && compositor.ready
    function hex(color) { return Qt.color(color).toString().slice(-6).replace(/^/, "#"); }
    function save() {
        if (idle && name.text.trim() !== "") {
            looks.save(name.text.trim(), [theme.colors.accent, theme.colors.window, theme.colors.surfaceAlt, theme.colors.text].map(hex));
            name.clear();
        }
    }
    function shell(id) { return id === "dms" ? "DMS" : id === "noctalia" ? "Noctalia" : ""; }
    // What will be different here, before it is put on.
    function differences(look) {
        const list = [];
        if (!look.sameShell && !look.wallColors && shell(look.shell))
            list.push(Tr.t("looksShell").arg(shell(look.shell)));
        if (look.compositor && look.compositor !== compositor.name)
            list.push(Tr.t("looksCompositor").arg(look.compositor).arg(compositor.name));
        if (!look.iconsHere)
            list.push(Tr.t("looksIcons").arg(Tr.iconName(look.icons)));
        if (!look.pointerHere)
            list.push(Tr.t("looksPointer").arg(look.pointer));
        return list.join("\n");
    }

    Loader {
        id: picker
        property string giving: "" // the look to write in a file, or nothing to open one
        active: false
        source: active ? "FilePicker.qml" : ""
        onLoaded: {
            item.save = giving !== "";
            item.title = Tr.t(giving ? "looksGive" : "looksOpen");
            item.nameFilters = [Tr.t("looksFile") + " (*.nihility-look)"];
            item.defaultSuffix = "nihility-look";
            item.currentFolder = StandardPaths.writableLocation(StandardPaths.HomeLocation);
            if (giving)
                item.selectedFile = StandardPaths.writableLocation(StandardPaths.HomeLocation) + "/" + encodeURIComponent(looks.fileName(looks.looks.find(look => look.id === giving).name));
            item.open();
        }
        function ask(id) { giving = id; active = true; }
        Connections {
            target: picker.item
            function onPicked(file) { picker.giving ? looks.send(picker.giving, file) : looks.receive(file); picker.active = false; }
            function onClosed() { picker.active = false; }
        }
    }

    actions: PushButton { kind: "soft"; enabled: root.idle; text: Tr.t(looks.busy === "import" ? "looksOpening" : "looksOpen"); onClicked: picker.ask("") }

    Note { visible: compositor.problem !== ""; title: Tr.t("looksDesk"); text: compositor.problem ? Tr.t("cmpProblem-" + compositor.problem).arg(compositor.name) : "" }
    Note { visible: looks.sent !== ""; good: true; title: Tr.t("looksSent"); text: looks.sent }
    Note { visible: looks.missed.length > 0; title: Tr.t("looksMissed"); text: [...new Set(looks.missed.map(part => ["wallpaper", "colors", "icons"].includes(part) ? part : part === "cursorTheme" ? "pointer" : "settings"))].map(part => Tr.t("looksMissed-" + part)).join("\n") }
    Note {
        visible: looks.canReturn
        good: true
        title: Tr.t("looksBefore")
        text: Tr.t("looksBeforeText")
        PushButton { kind: "soft"; enabled: root.idle; text: Tr.t("looksReturn"); onClicked: looks.goBack() }
    }

    TuneCard {
        title: Tr.t("looksNow")
        Text { width: parent.width; text: Tr.t("looksNowText"); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap; bottomPadding: 10 }
        Item {
            width: parent.width
            height: 42
            Field { id: name; width: Math.min(380, parent.width - keep.width - 12); maximumLength: 40; placeholderText: Tr.t("looksName"); Accessible.name: Tr.t("looksName"); onAccepted: root.save() }
            PushButton { id: keep; x: name.width + 12; enabled: root.idle && name.text.trim() !== ""; text: Tr.t(looks.busy === "save" ? "saving" : "looksSave"); onClicked: root.save() }
        }
    }

    Text { visible: looks.looks.length === 0; width: parent.width; text: Tr.t("looksNone"); color: theme.quiet; font.pixelSize: 14; wrapMode: Text.WordWrap }

    Grid {
        id: grid
        width: parent.width
        columns: Math.max(1, Math.floor((width + 14) / 300))
        spacing: 14
        Repeater {
            model: looks.looks
            Rectangle {
                id: card
                required property var modelData
                readonly property bool active: modelData.id === looks.current
                readonly property string note: root.differences(modelData)
                readonly property var missing: modelData.iconsHere || !store.configured ? undefined : iconThemes.themes.find(one => one.id === modelData.icons && !one.installed)
                width: (grid.width - (grid.columns - 1) * 14) / grid.columns
                height: inside.height
                radius: 16
                color: theme.card
                border.width: active ? 2 : 1
                border.color: active ? theme.colors.accent : theme.colors.border
                Column {
                    id: inside
                    width: parent.width
                    padding: 10
                    bottomPadding: 14
                    spacing: 12
                    Rectangle {
                        id: scene
                        width: parent.width - 20
                        height: Math.round(width * 9 / 16)
                        radius: 10
                        color: card.modelData.dots[1] ?? theme.colors.surfaceAlt
                        clip: true
                        Image { anchors.fill: parent; asynchronous: true; source: card.modelData.picture; sourceSize.width: 700; fillMode: Image.PreserveAspectCrop }
                        // The folders and the colors of this look, over its picture.
                        Rectangle {
                            anchors { left: parent.left; bottom: parent.bottom; margins: 10 }
                            width: samples.width + 20
                            height: 40
                            radius: 12
                            color: card.modelData.dots[1] ?? theme.colors.window
                            visible: samples.width > 0
                            Row {
                                id: samples
                                anchors.centerIn: parent
                                spacing: 7
                                Image { visible: status === Image.Ready; anchors.verticalCenter: parent.verticalCenter; width: 26; height: 26; asynchronous: true; source: card.modelData.icons ? "image://folders/" + encodeURIComponent(card.modelData.icons) + "/folder" : ""; sourceSize: Qt.size(52, 52); fillMode: Image.PreserveAspectFit }
                                Repeater { model: card.modelData.dots.filter((dot, index) => index !== 1); Rectangle { required property string modelData; anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; radius: 7; color: modelData } }
                            }
                        }
                    }
                    Item {
                        x: 6
                        width: parent.width - 32
                        height: 22
                        Text { anchors { left: parent.left; right: tag.visible ? tag.left : parent.right; rightMargin: tag.visible ? 10 : 0; verticalCenter: parent.verticalCenter } text: card.modelData.name; color: theme.colors.text; font.pixelSize: 16; font.weight: Font.DemiBold; elide: Text.ElideRight; textFormat: Text.PlainText }
                        Badge { id: tag; visible: card.active || card.modelData.received; anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: Tr.t(card.active ? "looksLast" : "looksReceived"); tone: card.active ? theme.colors.accent : theme.colors.textMuted; fill: card.active ? theme.colors.accentSoft : theme.colors.surfaceAlt }
                    }
                    Text { visible: card.note !== ""; x: 6; width: parent.width - 32; text: card.note; color: theme.colors.textMuted; font.pixelSize: 12; lineHeight: 1.15; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                    Flow {
                        x: 6
                        width: parent.width - 32
                        spacing: 8
                        PushButton { enabled: root.idle; text: Tr.t("looksPut"); Accessible.name: text + " " + card.modelData.name; onClicked: looks.apply(card.modelData.id) }
                        PushButton { visible: !!card.missing; enabled: root.idle && store.state === "idle"; kind: "soft"; text: Tr.t("looksInstall"); onClicked: root.installAsked(card.missing.id, "nix:" + card.missing.package, Qt.color(theme.colors.window).hslLightness < 0.5) }
                        PushButton { enabled: root.idle; kind: "soft"; text: Tr.t("looksGive"); Accessible.name: text + " " + card.modelData.name; onClicked: picker.ask(card.modelData.id) }
                        PushButton { enabled: root.idle; kind: "soft"; text: Tr.t("delete"); Accessible.name: text + " " + card.modelData.name; onClicked: { gone.look = card.modelData; gone.open(); } }
                    }
                }
            }
        }
    }

    Sheet {
        id: gone
        property var look: ({})
        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("looksDelete").arg(gone.look.name ?? ""); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
            Text { width: parent.width; text: Tr.t("looksDeleteText"); color: theme.quiet; font.pixelSize: 14; wrapMode: Text.WordWrap }
            Flow {
                width: parent.width
                layoutDirection: Qt.RightToLeft
                spacing: 10
                PushButton { kind: "danger"; text: Tr.t("delete"); onClicked: { looks.remove(gone.look.id); gone.close(); } }
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: gone.close() }
            }
        }
    }
}
