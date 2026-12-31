import QtQuick
import QtQuick.Controls.Basic

// The shaders that are kept on the disk: how much room they take, and how to delete them, with what it costs.
TunePage {
    id: root
    title: Tr.t("shaders")
    text: Tr.t("shadersText")
    compositing: false
    ready: true
    property bool more: false
    readonly property bool known: shaders.state !== "" && (shaders.state !== "measuring" || shaders.driver > 0 || shaders.games.length > 0)
    readonly property bool free: shaders.state === "ready" && !shaders.playing
    readonly property double steam: shaders.games.reduce((sum, game) => sum + game.size, 0)
    function named(game) { return game.name || Tr.t("shGame").arg(game.id); }

    Component.onCompleted: shaders.measure()
    Connections { target: Qt.application; function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) shaders.measure(); } }
    Timer { interval: 4000; repeat: true; running: root.visible && Qt.application.state === Qt.ApplicationActive; onTriggered: shaders.look() }

    component Mini: PushButton { implicitHeight: 32; leftPadding: 14; rightPadding: 14; font.pixelSize: 13 }

    Note { visible: shaders.playing; title: Tr.t("shPlaying"); text: Tr.t("shPlayingText") }
    Note { visible: !shaders.playing; text: Tr.t("shWarning") }
    Note { visible: shaders.freed >= 0 && shaders.state === "ready"; good: true; text: Tr.t("shFreed").arg(Tr.size(shaders.freed)) }

    TuneCard {
        title: Tr.t("shCard")
        Column {
            width: parent.width
            topPadding: 4
            bottomPadding: 8
            Setting {
                name: root.known ? Tr.size(shaders.driver) : Tr.t("shMeasuring")
                note: Tr.t(root.known && shaders.driver === 0 ? "shCardEmpty" : "shCardText")
                PushButton { visible: shaders.driver > 0; enabled: root.free; kind: "danger"; text: Tr.t("shClear"); Accessible.name: text + " " + Tr.t("shCard"); onClicked: sheet.ask("driver", Tr.t("shCard"), shaders.driver) }
            }
        }
    }

    TuneCard {
        title: Tr.t("shSteam")
        Column {
            width: parent.width
            topPadding: 4
            bottomPadding: 8
            Setting {
                name: root.known ? Tr.size(root.steam) : Tr.t("shMeasuring")
                note: Tr.t(root.known && root.steam === 0 ? "shSteamEmpty" : "shSteamText")
                PushButton { visible: root.steam > 0; enabled: root.free; kind: "danger"; text: Tr.t("shClearAll"); Accessible.name: text + " " + Tr.t("shSteam"); onClicked: sheet.ask("steam", Tr.t("shSteam"), root.steam) }
            }
            Repeater {
                model: root.more ? shaders.games : shaders.games.slice(0, 8)
                Item {
                    id: line
                    required property var modelData
                    width: parent.width
                    height: 48
                    Rectangle { width: parent.width; height: 1; color: theme.colors.border; opacity: 0.6 }
                    Text { anchors { left: parent.left; right: size.left; rightMargin: 12; verticalCenter: parent.verticalCenter } text: root.named(line.modelData); color: line.modelData.name ? theme.colors.text : theme.colors.textMuted; font.pixelSize: 14; elide: Text.ElideRight; textFormat: Text.PlainText }
                    Text { id: size; anchors { right: drop.left; rightMargin: 14; verticalCenter: parent.verticalCenter } text: Tr.size(line.modelData.size); color: theme.quiet; font.pixelSize: 13 }
                    Mini { id: drop; anchors { right: parent.right; verticalCenter: parent.verticalCenter } enabled: root.free; kind: "soft"; text: Tr.t("shClear"); Accessible.name: text + " " + root.named(line.modelData); onClicked: sheet.ask(line.modelData.id, root.named(line.modelData), line.modelData.size) }
                }
            }
            Mini { visible: !root.more && shaders.games.length > 8; kind: "soft"; text: Tr.t("prMore").arg(shaders.games.length - 8); onClicked: root.more = true }
        }
    }

    Sheet {
        id: sheet
        property string what: ""
        property string name: ""
        property double size: 0
        function ask(id, title, bytes) { what = id; name = title; size = bytes; open(); }
        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("shSure"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: sheet.name + "  ·  " + Tr.size(sheet.size); color: theme.colors.text; font.pixelSize: 14; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
            Text { width: parent.width; text: Tr.t("shSureText"); color: theme.colors.warning; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: sheet.close() }
                PushButton { kind: "danger"; text: Tr.t("shClear"); onClicked: { shaders.clear(sheet.what); sheet.close(); } }
            }
        }
    }
}
