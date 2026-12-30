import QtQuick
import QtQuick.Controls.Basic

// What to do with the selected applications, or flakes. The changes then wait for "Apply", like the others.
Sheet {
    id: root

    property bool flakesOnly: false
    property var entries: [] // { key, name, packageName }
    property string wanted: "" // the channel that is being asked
    property var refused: [] // { name, why }
    property int moved: 0
    property bool failed: false
    readonly property bool told: refused.length > 0
    signal updateAsked(var keys)
    signal removeAsked(var entries)
    signal done()

    function show(list) {
        entries = list;
        wanted = "";
        refused = [];
        moved = 0;
        failed = false;
        open();
    }
    function movable(entry) { return entry.key.startsWith("nix:") && !store.followsSystem(entry.key); }
    function moveTo(channel) {
        failed = false;
        wanted = channel;
        // The ones that are already there have nothing to ask.
        const keys = entries.filter(entry => movable(entry) && channels.shown(store.channel(entry.key)) !== channel).map(entry => entry.key);
        if (keys.length > 0)
            store.examine(keys, channel);
        else
            finish({});
    }
    function finish(details) {
        const channel = wanted;
        const left = [];
        const good = [];
        for (const entry of entries) {
            const found = details[entry.key];
            const problem = !movable(entry) ? (entry.key.startsWith("nix:") ? "selectSystem" : "selectFlathub") : found ? Tr.obstacle(found) : "";
            if (problem)
                left.push({ name: entry.name, why: Tr.t(problem === "missing" ? "selectMissing" : problem) });
            else if (found)
                good.push(entry.key);
        }
        wanted = "";
        store.useChannel(good, channel);
        moved = good.length;
        refused = left;
        done();
        if (left.length === 0)
            close();
    }
    onClosed: wanted = ""

    Connections {
        target: store
        enabled: root.wanted !== ""
        function onExamined(keys, channel, details) {
            if (channel !== root.wanted || !keys.every(key => root.entries.some(entry => entry.key === key)))
                return;
            if (Object.keys(details).length > 0) {
                root.finish(details);
            } else {
                root.wanted = "";
                root.failed = true;
            }
        }
    }

    component Choice: AbstractButton {
        id: choice
        property string drawing
        property string about
        property color tone: theme.colors.accent
        width: parent?.width ?? 0
        height: 64
        Accessible.name: text
        opacity: enabled ? 1 : 0.45
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle {
            radius: 14
            color: choice.hovered ? theme.colors.surfaceHover : theme.colors.surface
            border.width: choice.visualFocus ? 2 : 1
            border.color: choice.visualFocus || choice.hovered ? choice.tone : theme.colors.border
            Behavior on color { ColorAnimation { duration: Motion.quick } }
            Ripple { control: choice; radius: parent.radius }
        }
        contentItem: Item {
            Icon { id: picture; x: 18; anchors.verticalCenter: parent.verticalCenter; name: choice.drawing; color: choice.tone }
            Column {
                anchors { left: picture.right; leftMargin: 16; right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                spacing: 3
                Text { width: parent.width; text: choice.text; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.Medium; elide: Text.ElideRight }
                Text { width: parent.width; text: choice.about; color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight }
            }
        }
    }

    contentItem: Column {
        spacing: 14
        Text {
            width: parent.width
            text: root.told ? Tr.t("selectLeft") : root.entries.length === 1 ? root.entries[0].name : Tr.t(root.flakesOnly ? "selectTitleFlakes" : "selectTitle").arg(root.entries.length)
            color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap; textFormat: Text.PlainText
        }
        Text {
            visible: !root.told && root.entries.length > 1
            width: parent.width
            text: root.entries.map(entry => entry.name).join(", ")
            color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight; textFormat: Text.PlainText
        }
        Column {
            visible: !root.told
            width: parent.width
            spacing: 8
            enabled: root.wanted === ""
            Choice { visible: root.flakesOnly; drawing: "sync"; text: Tr.t("update"); about: Tr.t("selectUpdateText"); onClicked: { root.close(); root.updateAsked(root.entries.map(entry => entry.key)); } }
            Repeater {
                model: root.flakesOnly ? [] : channels.available
                Choice {
                    required property string modelData
                    readonly property string short_: modelData === "stable" ? channels.number : modelData
                    enabled: root.entries.some(root.movable)
                    drawing: modelData === "stable" ? "shield" : "sync"
                    text: Tr.t("channelMove").arg(short_)
                    about: root.wanted === modelData ? Tr.t("channelAsking") : Tr.t("selectChannel-" + modelData)
                    onClicked: root.moveTo(modelData)
                }
            }
            Choice { drawing: "close"; tone: theme.colors.danger; text: Tr.t("delete"); about: Tr.t("selectRemoveText"); onClicked: { root.close(); root.removeAsked(root.entries); } }
        }
        Text { visible: root.failed; width: parent.width; text: Tr.t("channelNoAnswer"); color: theme.colors.warning; font.pixelSize: 13; wrapMode: Text.WordWrap }
        Text { visible: root.told && root.moved > 0; width: parent.width; text: Tr.t("selectMoved").arg(root.moved); color: theme.quiet; font.pixelSize: 14; wrapMode: Text.WordWrap }
        ListView {
            visible: root.told
            width: parent.width
            height: Math.min(contentHeight, 260)
            clip: true
            spacing: 8
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            model: root.refused
            delegate: Column {
                required property var modelData
                width: ListView.view.width - 12
                spacing: 2
                Text { width: parent.width; text: parent.modelData.name; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                Text { width: parent.width; text: parent.modelData.why; color: theme.colors.warning; font.pixelSize: 12; wrapMode: Text.WordWrap }
            }
        }
        PushButton { anchors.right: parent.right; kind: root.told ? "primary" : "soft"; text: Tr.t(root.told ? "close" : "cancel"); onClicked: root.close() }
    }
}
