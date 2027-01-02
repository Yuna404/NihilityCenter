import QtQuick
import QtQuick.Controls.Basic

// The games of Steam with their banner: a preset and a limit of FPS for one of them. Steam itself is not touched.
TunePage {
    id: root
    title: Tr.t("myGames")
    text: Tr.t("gamesText")
    compositing: false
    cards: true
    problem: !gaming.writable || gaming.failed ? Tr.t("gmLocked") : ""
    ready: true
    signal protonsAsked()
    property string query: ""
    readonly property string card: PresetList.cards[gaming.card] ? gaming.card : "rtx"
    readonly property var shown: gaming.games.filter(game => Tr.has(game.name, query))
    function limitName(limit) { return limit === "-1" ? Tr.t("gaNoLimit") : limit + " FPS"; }
    // What this game has of its own, or nothing.
    function summary(variables) {
        const style = PresetList.styleOf(variables);
        const own = Object.keys(variables).filter(name => name !== "PROTON_FRAME_RATE" && !PresetList.names.includes(name)).length;
        return (style === "all" ? [] : [Tr.t("gaStyle-" + style)]).concat(variables.PROTON_FRAME_RATE ? [limitName(variables.PROTON_FRAME_RATE)] : [], own > 0 ? [Tr.t(own > 1 ? "gaOthers" : "gaOther").arg(own)] : []).join("  ·  ");
    }

    Component.onCompleted: { gaming.refresh(); gaming.findGames(); }
    Connections { target: Qt.application; function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) { gaming.refresh(); gaming.findGames(); } } }

    // The banner that Steam keeps on the disk, or the name of the game.
    component Banner: Rectangle {
        id: banner
        property var game: ({})
        radius: 12
        color: theme.colors.surfaceAlt
        clip: true
        Image { id: picture; anchors.fill: parent; source: banner.game.banner ?? ""; asynchronous: true; fillMode: Image.PreserveAspectCrop; sourceSize.width: 640; visible: status === Image.Ready }
        Text { visible: !picture.visible; anchors { fill: parent; margins: 14 } text: banner.game.name ?? ""; color: theme.colors.textMuted; font.pixelSize: 17; font.weight: Font.Bold; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; wrapMode: Text.WordWrap; elide: Text.ElideRight; textFormat: Text.PlainText }
    }

    Note { visible: gaming.games.some(game => !game.wineland); title: Tr.t("gmOnlyWineland"); text: Tr.t("gaOnlyWinelandText"); PushButton { kind: "soft"; text: Tr.t("gmSeeProtons"); onClicked: root.protonsAsked() } }
    Note { visible: gaming.searched && gaming.games.length === 0; good: true; title: Tr.t("gaNone"); text: Tr.t("gaNoneText") }
    Field { finder: true; visible: gaming.games.length > 8; width: parent.width; placeholderText: Tr.t("gaSearch"); Accessible.name: placeholderText; onTextChanged: root.query = text }

    Grid {
        id: grid
        width: parent.width
        columns: Math.max(2, Math.floor((width + 14) / 254))
        spacing: 14
        readonly property real place: { root.view.contentHeight; return mapToItem(root.view.contentItem, 0, 0).y; }
        Repeater {
            model: root.shown
            Loader {
                id: spot
                required property var modelData
                required property int index
                width: (grid.width - (grid.columns - 1) * grid.spacing) / grid.columns
                height: Math.round((width - 12) * 215 / 460) + 58
                // With hundreds of games, only the ones near the screen exist.
                readonly property real far: grid.place + Math.floor(index / grid.columns) * (height + grid.spacing) - root.view.contentY
                sourceComponent: far < root.view.height * 2 && far + height > -root.view.height ? whole : null
                readonly property Component whole: AbstractButton {
                    id: tile
                    width: spot.width
                    height: spot.height
                    readonly property string own: root.summary(spot.modelData.variables)
                    text: spot.modelData.name
                    Accessible.description: own
                    onClicked: sheet.ask(spot.modelData.id)
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    background: Rectangle { radius: 14; color: tile.hovered ? theme.cardHover : theme.card; border.width: tile.visualFocus ? 2 : 1; border.color: tile.visualFocus || tile.hovered || tile.own !== "" ? theme.colors.accent : theme.colors.border; Behavior on color { ColorAnimation { duration: Motion.quick } } }
                    contentItem: Item {
                        Banner { id: image; x: 6; y: 6; width: parent.width - 12; height: Math.round(width * 215 / 460); game: spot.modelData }
                        Column {
                            anchors { left: parent.left; right: parent.right; leftMargin: 12; rightMargin: 12; top: image.bottom; topMargin: 7 }
                            spacing: 2
                            Text { width: parent.width; text: spot.modelData.name; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold; elide: Text.ElideRight; textFormat: Text.PlainText }
                            Text { width: parent.width; text: tile.own || Tr.t(spot.modelData.wineland ? "gaSame" : "gaOtherProton"); color: tile.own ? theme.colors.accent : theme.quiet; font.pixelSize: 12; elide: Text.ElideRight }
                        }
                    }
                }
            }
        }
    }
    Text { visible: gaming.games.length > 0 && root.shown.length === 0; text: Tr.t("gaNotFound"); color: theme.quiet; font.pixelSize: 14 }

    Sheet {
        id: sheet
        width: Math.min(640, parent.width - 60)
        property string game: ""
        readonly property var found: gaming.games.find(one => one.id === game) ?? ({ name: "", variables: {}, wineland: true })
        readonly property string style: PresetList.styleOf(found.variables)
        readonly property string limit: found.variables.PROTON_FRAME_RATE ?? ""
        readonly property bool empty: Object.keys(PresetList.cards[root.card]).length === 0
        property string started: ""
        function ask(id) { game = id; started = ""; open(); }
        Timer { id: again; interval: 8000; onTriggered: sheet.started = "" }
        contentItem: Column {
            spacing: 14
            Row {
                width: parent.width
                spacing: 18
                Banner { id: small; width: 200; height: 94; game: sheet.found }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - small.width - play.width - 36
                    spacing: 5
                    Text { width: parent.width; text: sheet.found.name; color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; textFormat: Text.PlainText }
                    Text { width: parent.width; text: Tr.t(sheet.started || "gaNext"); color: theme.colors.textMuted; font.pixelSize: 13; wrapMode: Text.WordWrap }
                }
                // Two clicks would start it twice.
                PushButton { id: play; anchors.verticalCenter: parent.verticalCenter; enabled: !again.running; text: Tr.t("gaPlay"); onClicked: { const good = gaming.play(sheet.game); sheet.started = good ? "gaPlaying" : "gaPlayFailed"; if (good) again.restart(); } }
            }
            Note { visible: !sheet.found.wineland; title: Tr.t("gaOtherProton"); text: Tr.t("gaOtherProtonText"); PushButton { kind: "soft"; text: Tr.t("gmSeeProtons"); onClicked: { sheet.close(); root.protonsAsked(); } } }
            Column {
                width: parent.width
                spacing: 8
                Text { text: Tr.t("gaPreset"); color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                Segments { name: Tr.t("gaPreset"); values: ["all"].concat(sheet.empty ? [] : ["normal"], ["fast", "none"]); current: sheet.style; label: value => Tr.t("gaStyle-" + value); plain: "all"; enabled: gaming.writable; onPicked: value => gaming.setGame(sheet.game, PresetList.forGame(root.card, value, gaming.everywhere)) }
                Text { width: parent.width; text: Tr.t(sheet.style === "normal" ? "gmWhy-" + root.card : sheet.style === "fast" ? "gmStyleText-fast" : "gaStyleText-" + sheet.style); color: theme.colors.textMuted; font.pixelSize: 12; lineHeight: 1.1; wrapMode: Text.WordWrap }
            }
            Column {
                width: parent.width
                spacing: 8
                Text { text: Tr.t("gmLimitName"); color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                Flow {
                    width: parent.width
                    spacing: 10
                    Segments { name: Tr.t("gmLimitName"); values: ["", "-1"].concat(PresetList.limits); current: sheet.limit; label: value => value === "" ? Tr.t("gaStyle-all") : value === "-1" ? Tr.t("gmNoLimit") : value; plain: ""; enabled: gaming.writable; onPicked: value => gaming.setGame(sheet.game, { PROTON_FRAME_RATE: value }) }
                    Field {
                        width: 84
                        enabled: gaming.writable
                        horizontalAlignment: Text.AlignHCenter
                        placeholderText: Tr.t("gmOther")
                        Accessible.name: Tr.t("gmLimitName")
                        validator: RegularExpressionValidator { regularExpression: /([1-9][0-9]{1,3})?/ }
                        text: ["", "-1"].concat(PresetList.limits).includes(sheet.limit) ? "" : sheet.limit
                        // Emptied, a number of its own goes away. An empty box beside a chosen button says nothing.
                        onEditingFinished: if (text !== sheet.limit && (text !== "" || !["", "-1"].concat(PresetList.limits).includes(sheet.limit))) gaming.setGame(sheet.game, { PROTON_FRAME_RATE: text })
                    }
                }
                Text { visible: sheet.limit === "" && !!gaming.everywhere.PROTON_FRAME_RATE; text: Tr.t("gaLimitAll").arg(root.limitName(gaming.everywhere.PROTON_FRAME_RATE)); color: theme.colors.textMuted; font.pixelSize: 12 }
            }
            Item {
                width: parent.width
                height: 38
                PushButton { kind: "soft"; text: Tr.t("crAsk"); onClicked: { sheet.close(); doctor.ask(sheet.found); } }
                PushButton { anchors.right: parent.right; text: Tr.t("gaDone"); onClicked: { forceActiveFocus(); sheet.close(); } }
            }
        }
    }
    GameCrash {
        id: doctor
        Connections { target: gaming; function onChanged() { doctor.game = gaming.games.find(one => one.id === doctor.game.id) ?? doctor.game; } }
    }
}
