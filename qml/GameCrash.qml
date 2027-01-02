import QtQuick
import QtQuick.Controls.Basic

// A game that crashes or does not start: what the computer already knows about it, and a trial with the log of Proton when that is not enough.
Sheet {
    id: root
    width: Math.min(680, parent.width - 60)
    property var game: ({ id: "", name: "", variables: {}, wineland: true })
    signal protonsAsked()
    readonly property bool looking: crash.state === "looking"
    // The log is asked with the variable of the game: a trial goes on after this window is closed.
    readonly property bool trying: game.variables.PROTON_LOG === "1" && gaming.everywhere.PROTON_LOG !== "1"
    readonly property var found: crash.game === game.id && !looking ? crash.found : []
    // An anti-cheat is only a hint, nothing says that it is to blame.
    readonly property bool sure: found.some(one => one.key !== "cheat")

    function ask(one) { game = one; open(); look(); }
    function look() {
        if (trying && crash.over(game.id)) gaming.setGame(game.id, { PROTON_LOG: "" });
        crash.look(game.id);
    }
    function time(when) {
        const date = new Date(when), now = new Date();
        const hour = Qt.formatTime(date, "HH:mm");
        return date.toDateString() === now.toDateString() ? Tr.t("crToday").arg(hour) : Tr.t("crBefore").arg(Qt.formatDate(date, "dd/MM")).arg(hour);
    }
    function title(one) { return Tr.t("cr-" + one.key).replace("%1", one.subject); }
    function steam(page) { Qt.openUrlExternally("steam://" + page + "/" + game.id); }
    function shown() {
        return found.map(one => title(one) + (one.when > 0 ? " (" + time(one.when) + ")" : "")).join("\n") || Tr.t("crNothing");
    }

    // While the person plays, then crashes: the answer is there when they come back.
    Timer { interval: 3000; repeat: true; running: root.opened && root.trying; onTriggered: if (crash.over(root.game.id)) root.look() }

    contentItem: Column {
        spacing: 14
        Column {
            width: parent.width
            spacing: 4
            Text { width: parent.width; text: Tr.t("crTitle").arg(root.game.name); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; textFormat: Text.PlainText }
            Text { width: parent.width; text: root.looking ? Tr.t("crLooking") : crash.log > 0 ? Tr.t("crWithLog").arg(root.time(crash.log)) : Tr.t("crWithout"); color: theme.colors.textMuted; font.pixelSize: 13; wrapMode: Text.WordWrap }
        }
        ListView {
            id: causes
            width: parent.width
            height: Math.min(contentHeight, Math.max(160, (root.parent?.height ?? 800) - 430))
            visible: count > 0
            spacing: 10
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.found
            delegate: Note {
                required property var modelData
                width: causes.width
                good: modelData.key === "cheat"
                title: root.title(modelData) + (modelData.when > 0 ? "  ·  " + root.time(modelData.when) : "")
                text: Tr.t("crText-" + modelData.key)
                PushButton {
                    visible: text !== ""
                    kind: "soft"
                    text: ({ file: Tr.t("crVerify"), itself: Tr.t("crVerify"), option: Tr.t("crSettings"), windows: Tr.t("crSettings"), cheat: Tr.t("crCheatPage") })[modelData.key] ?? ""
                    onClicked: modelData.key === "cheat" ? Qt.openUrlExternally("https://areweanticheatyet.com/?search=" + encodeURIComponent(root.game.name)) : root.steam(["file", "itself"].includes(modelData.key) ? "validate" : "gameproperties")
                }
            }
        }
        Note { visible: crash.state === "done" && !root.sure; good: true; title: Tr.t("crNothing"); text: Tr.t(crash.log > 0 ? "crNothingLog" : "crNothingText"); PushButton { visible: crash.log > 0; kind: "soft"; text: Tr.t("crVerify"); onClicked: root.steam("validate") } }

        // ---- The trial ---- //
        Rectangle {
            width: parent.width
            height: trial.height + 32
            radius: 14
            color: theme.card
            border.width: 1
            border.color: theme.colors.border
            Column {
                id: trial
                x: 18; y: 16
                width: parent.width - 36
                spacing: 10
                Text { width: parent.width; text: Tr.t(root.trying ? "crTrying" : "crTry"); color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
                Text { width: parent.width; text: Tr.t(!root.game.wineland ? "crTryByHand" : root.trying ? "crTryingText" : "crTryText"); color: theme.colors.textMuted; font.pixelSize: 13; lineHeight: 1.1; wrapMode: Text.WordWrap }
                Flow {
                    width: parent.width
                    spacing: 10
                    PushButton {
                        id: copyOption
                        property bool copied: false
                        visible: !root.game.wineland
                        kind: "soft"
                        text: copied ? Tr.t("gmCopied") : "PROTON_LOG=1 %command%"
                        Accessible.name: Tr.t("gmCopy") + " PROTON_LOG=1 %command%"
                        onClicked: { gaming.copy("PROTON_LOG=1 %command%"); copied = true; calm.restart(); }
                        Timer { id: calm; interval: 2500; onTriggered: copyOption.copied = false }
                    }
                    PushButton { visible: !root.game.wineland; kind: "soft"; text: Tr.t("crSettings"); onClicked: root.steam("gameproperties") }
                    PushButton {
                        visible: root.game.wineland
                        enabled: gaming.writable
                        kind: root.sure ? "soft" : "primary"
                        text: Tr.t(root.trying ? "crPlayAgain" : "crPlay")
                        onClicked: { if (!root.trying) { crash.forget(root.game.id); gaming.setGame(root.game.id, { PROTON_LOG: "1" }); } root.steam("rungameid"); }
                    }
                    PushButton { visible: root.trying; kind: "soft"; text: Tr.t("crStop"); onClicked: gaming.setGame(root.game.id, { PROTON_LOG: "" }) }
                }
            }
        }
        Item {
            width: parent.width
            height: others.height
            Flow {
                id: others
                width: parent.width - done.width - 10
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("crOthers"); onClicked: Qt.openUrlExternally("https://www.protondb.com/app/" + root.game.id); ToolTip.visible: hovered; ToolTip.text: Tr.t("crOthersText"); ToolTip.delay: 600 }
                PushButton {
                    id: copyReport
                    property bool copied: false
                    kind: "soft"
                    enabled: !root.looking
                    text: Tr.t(copied ? "reportCopied" : "reportCopy")
                    Accessible.description: Tr.t("reportSafe")
                    onClicked: { crash.copy(root.game.name, root.shown()); copied = true; soon.restart(); }
                    Timer { id: soon; interval: 2500; onTriggered: copyReport.copied = false }
                }
            }
            PushButton { id: done; anchors { right: parent.right; bottom: parent.bottom } text: Tr.t("gaDone"); onClicked: root.close() }
        }
    }
}
