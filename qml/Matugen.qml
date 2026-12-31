import QtQuick
import QtQuick.Controls.Basic

// The applications that can take the colors of the wallpaper.
TunePage {
    id: root
    title: Tr.t("matugen")
    text: Tr.t("matugenText")
    compositing: false
    ready: true
    Component.onCompleted: templates.load()
    // It can have changed in the settings of the shell meanwhile.
    Connections { target: Qt.application; enabled: templates.native; function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive && templates.state === "ready") templates.load(); } }

    property string show: "here"
    readonly property string wanted: search.text.trim().toLowerCase()
    readonly property var found: templates.apps.filter(app => (app.name + " " + app.key).toLowerCase().includes(wanted))
    readonly property var ones: found.filter(app => app.on)
    // Without a search, only the ones of this computer: the whole list is long.
    readonly property var groups: {
        const rest = found.filter(app => !app.on);
        if (wanted === "" && show === "here")
            return [["", rest.filter(app => app.here)]];
        const names = [...new Set(rest.map(app => app.category ?? ""))].map(name => Tr.words["tplCat-" + name] ? name : "misc");
        return [...new Set(names)].sort((one, other) => (one === "misc") - (other === "misc") || Tr.t("tplCat-" + one).localeCompare(Tr.t("tplCat-" + other)))
            .map(name => [name, rest.filter(app => (Tr.words["tplCat-" + app.category] ? app.category : "misc") === name)]);
    }
    // Searched online only for the ones that come on screen without an icon.
    function picture(app) { pictures.revision; return app.key ? pictures.product(app.key, app.names ?? [], app.site ?? "") : ""; }
    function look(key) { sheet.key = key; sheet.reading = false; sheet.open(); }

    component Note: Rectangle {
        id: note
        property string title: ""
        property string text
        property bool good: false
        default property alias buttons: side.data
        width: parent.width
        height: Math.max(words.implicitHeight, side.height) + 28
        radius: 14
        color: good ? theme.colors.accentSoft : theme.colors.warningSoft
        Column {
            id: words
            anchors { left: parent.left; right: side.left; leftMargin: 18; rightMargin: 14; verticalCenter: parent.verticalCenter }
            spacing: 3
            Text { visible: text !== ""; width: parent.width; text: note.title; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: note.text; color: note.good ? theme.colors.textMuted : theme.colors.warning; font.pixelSize: 13; wrapMode: Text.WordWrap }
        }
        Row { id: side; anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter } spacing: 10 }
    }

    component Line: AbstractButton {
        id: line
        required property var modelData
        readonly property bool possible: !["shell", "mine", "cannot"].includes(modelData.status)
        readonly property bool busy: templates.busy === modelData.key
        readonly property bool near: { root.view.contentHeight; const y = mapToItem(root.view.contentItem, 0, 0).y - root.view.contentY; return y > -height && y < root.view.height + 200; }
        property bool seen: false
        onNearChanged: seen = seen || near
        Component.onCompleted: seen = near
        width: parent.width
        height: 58
        text: modelData.name
        onClicked: root.look(modelData.key)
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle { x: -10; width: parent.width + 20; radius: 11; color: line.hovered ? theme.colors.surfaceHover : "transparent"; border.width: line.visualFocus ? 2 : 0; border.color: theme.colors.accent; Behavior on color { ColorAnimation { duration: Motion.quick } } }
        contentItem: Item {
            MenuIcon { id: picture; anchors.verticalCenter: parent.verticalCenter; width: 34; height: 34; source: line.modelData.icon ?? ""; name: line.text; other: line.seen && lacking ? root.picture(line.modelData) : ""; opacity: line.possible ? 1 : 0.5 }
            Column {
                anchors { left: picture.right; leftMargin: 14; right: side.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                spacing: 3
                Text { width: parent.width; text: line.text; color: line.possible ? theme.colors.text : theme.quiet; font.pixelSize: 14; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
                Text { visible: text !== ""; width: parent.width; text: line.modelData.status ? Tr.t("tplStatus-" + line.modelData.status) : ""; color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight }
            }
            Row {
                id: side
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: 12
                Badge { visible: line.modelData.stale === true; anchors.verticalCenter: parent.verticalCenter; text: Tr.t("tplStale"); tone: theme.colors.accent; fill: theme.colors.accentSoft }
                Badge { visible: line.modelData.scripts === true && line.possible; anchors.verticalCenter: parent.verticalCenter; text: Tr.t("tplScript") }
                PushButton {
                    visible: line.possible
                    enabled: templates.busy === "" && templates.state !== "loading"
                    kind: "soft"
                    text: line.busy ? "..." : Tr.t(line.modelData.on ? "tplTurnOff" : "tplTurnOn")
                    Accessible.name: text + " " + line.text
                    // Turning on goes through the window: it says what will happen, and what is left to do.
                    onClicked: line.modelData.on ? templates.turnOff(line.modelData.key) : root.look(line.modelData.key)
                }
            }
        }
    }

    Note { visible: templates.problem !== ""; text: templates.problem ? Tr.t("tplProblem-" + templates.problem) : "" }
    Note { visible: templates.waits; good: true; text: Tr.t("tplWaits") }
    Note { visible: templates.state === "offline"; text: Tr.t("tplOffline"); PushButton { kind: "soft"; text: Tr.t("tplAgain"); onClicked: templates.load() } }

    Row {
        visible: templates.apps.length > 0
        width: parent.width
        spacing: 12
        Field { id: search; width: parent.width - where.width - 12; placeholderText: Tr.t("tplSearch"); Accessible.name: Tr.t("tplSearch") }
        Segments { id: where; name: Tr.t("matugen"); values: ["here", "all"]; current: root.wanted !== "" ? "all" : root.show; label: value => Tr.t("tplShow-" + value); onPicked: value => { if (value === "here") search.clear(); root.show = value; } }
    }
    Text { visible: templates.state === "loading" && templates.apps.length === 0; width: parent.width; text: Tr.t("tplLoading") + " " + Tr.t("tplLoadingText"); color: theme.quiet; font.pixelSize: 14; wrapMode: Text.WordWrap }

    TuneCard { visible: root.ones.length > 0; title: Tr.t("tplOn"); aside: String(root.ones.length); Repeater { model: root.ones; Line { } } }
    Repeater {
        model: root.groups
        TuneCard {
            id: group
            required property var modelData
            visible: modelData[1].length > 0
            title: Tr.t(modelData[0] ? "tplCat-" + modelData[0] : "tplHere")
            aside: String(modelData[1].length)
            Repeater { model: group.modelData[1]; Line { } }
        }
    }
    Text { visible: templates.apps.length > 0 && root.ones.length === 0 && root.groups.every(group => group[1].length === 0); text: Tr.t(root.wanted ? "tplNothing" : "tplNone"); color: theme.quiet; font.pixelSize: 14 }
    Note { visible: templates.native && templates.apps.length > 0; good: true; title: Tr.t("tplNative"); text: Tr.t("tplNativeText"); PushButton { kind: "soft"; text: Tr.t("tplNativeOpen"); onClicked: templates.openShellSettings() } }

    // One template: what it does before it is turned on, then what is left to do.
    Sheet {
        id: sheet
        property string key: ""
        property bool reading: false
        readonly property var one: templates.apps.find(app => app.key === key) ?? ({})
        readonly property bool possible: !["shell", "mine", "cannot"].includes(one.status)
        readonly property bool changing: templates.busy !== ""
        width: Math.min(620, parent.width - 60)
        height: Math.min(inside.implicitHeight + 2 * padding + end.height + 18, parent.height - 60)
        contentItem: Item {
            Flickable {
                id: view
                anchors { left: parent.left; right: parent.right; top: parent.top; bottom: end.top; bottomMargin: 18 }
                clip: true
                contentHeight: inside.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { }
                Column {
                    id: inside
                    width: view.width - 10
                    spacing: 14
                    Row {
                        width: parent.width
                        spacing: 14
                        MenuIcon { width: 44; height: 44; source: sheet.one.icon ?? ""; name: sheet.one.name ?? ""; other: lacking ? root.picture(sheet.one) : "" }
                        Column {
                            width: parent.width - 58
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 3
                            Text { width: parent.width; text: sheet.one.name ?? ""; color: theme.colors.text; font.pixelSize: 21; font.weight: Font.Bold; elide: Text.ElideRight; textFormat: Text.PlainText }
                            Text { visible: text !== ""; width: parent.width; text: sheet.one.status ? Tr.t("tplStatus-" + sheet.one.status) : sheet.one.here ? "" : Tr.t("tplAbsent"); color: theme.colors.textMuted; font.pixelSize: 13; wrapMode: Text.WordWrap }
                        }
                    }
                    Note { visible: templates.problem !== ""; text: templates.problem ? Tr.t("tplProblem-" + templates.problem) : "" }
                    Note { visible: sheet.one.on === true; good: true; title: Tr.t("tplLast"); text: Tr.t("tplLastText") }
                    Note {
                        visible: sheet.possible && sheet.one.scripts === true && (!sheet.one.on || sheet.one.stale === true)
                        title: Tr.t("tplRuns")
                        text: Tr.t("tplRunsText") + (sheet.one.undo ? "" : " " + Tr.t("tplNoUndo"))
                    }
                    Text { visible: sheet.possible && !sheet.one.on; width: parent.width; text: (sheet.one.scripts ? "" : Tr.t("tplSafe") + " ") + Tr.t(sheet.one.native ? "tplReplaced" : "tplKept"); color: theme.colors.textMuted; font.pixelSize: 13; wrapMode: Text.WordWrap }
                    Text { visible: sheet.possible && !!sheet.one.missing; width: parent.width; text: Tr.t("tplMissing").arg(sheet.one.missing ?? ""); color: theme.colors.warning; font.pixelSize: 13; wrapMode: Text.WordWrap }
                    PushButton { visible: sheet.one.scripts === true; kind: "soft"; text: Tr.t(sheet.reading ? "tplHideScript" : "tplReadScript"); onClicked: sheet.reading = !sheet.reading }
                    Rectangle {
                        visible: sheet.reading
                        width: parent.width
                        height: code.implicitHeight + 24
                        radius: 12
                        color: theme.colors.surfaceAlt
                        Text { id: code; x: 14; y: 12; width: parent.width - 28; text: sheet.reading ? templates.scripts(sheet.key) : ""; color: theme.colors.text; font.family: "monospace"; font.pixelSize: 11; textFormat: Text.PlainText; wrapMode: Text.WrapAnywhere }
                    }
                    Text { visible: help.text !== ""; text: Tr.t("tplHelp"); color: theme.colors.accent; font.pixelSize: 13; font.weight: Font.DemiBold }
                    Text { id: help; visible: text !== ""; width: parent.width; text: sheet.key ? templates.help(sheet.key) : ""; color: theme.colors.textMuted; font.pixelSize: 13; textFormat: Text.MarkdownText; wrapMode: Text.Wrap; }
                }
            }
            Flow {
                id: end
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                layoutDirection: Qt.RightToLeft
                spacing: 10
                PushButton {
                    visible: sheet.possible && (!sheet.one.on || sheet.one.stale === true)
                    enabled: !sheet.changing && templates.state !== "loading"
                    text: sheet.changing ? "..." : Tr.t(sheet.one.on ? "tplUpdate" : sheet.one.scripts ? "tplAgree" : "tplTurnOn")
                    onClicked: { view.contentY = 0; sheet.reading = false; templates.turnOn(sheet.key); }
                }
                PushButton { visible: sheet.one.on === true; enabled: !sheet.changing; kind: "danger"; text: Tr.t("tplTurnOff"); onClicked: { templates.turnOff(sheet.key); sheet.close(); } }
                PushButton { kind: "soft"; text: Tr.t("close"); onClicked: sheet.close() }
                PushButton { visible: templates.page(sheet.key) !== ""; kind: "soft"; text: Tr.t("tplPage"); onClicked: Qt.openUrlExternally(templates.page(sheet.key)) }
            }
        }
    }
}
