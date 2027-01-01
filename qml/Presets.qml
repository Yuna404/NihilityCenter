import QtQuick
import QtQuick.Controls.Basic

// What NihilityOS recommends for each graphics card, to paste in one game or to give to all of them, then the limit of FPS.
TunePage {
    id: root
    title: Tr.t("presets")
    text: Tr.t("presetsText")
    compositing: false
    ready: true
    signal protonsAsked()
    signal gamesAsked()
    Component.onCompleted: gaming.refresh()
    Connections { target: Qt.application; function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) gaming.refresh(); } }

    readonly property var presets: PresetList.cards
    readonly property var names: PresetList.names
    property string card: presets[gaming.card] ? gaming.card : "rtx"
    property string style: gaming.everywhere.PROTON_DXVK_LOWLATENCY === "1" ? "fast" : "normal"
    readonly property var preset: PresetList.preset(card, style)
    readonly property bool empty: Object.keys(preset).length === 0
    readonly property bool on: names.some(name => gaming.everywhere[name] === "1")
    readonly property bool same: on && names.every(name => (gaming.everywhere[name] ?? "") === (preset[name] ?? ""))
    readonly property string limit: gaming.everywhere.PROTON_FRAME_RATE ?? ""
    function turn(on) { const all = {}; names.forEach(name => all[name] = on ? preset[name] ?? "" : ""); gaming.set(all); }

    Note { title: Tr.t("gmOnlyWineland"); text: Tr.t("gmOnlyWinelandText"); PushButton { kind: "soft"; text: Tr.t("gmSeeProtons"); onClicked: root.protonsAsked() } }
    Note { visible: !gaming.writable || gaming.failed; text: Tr.t("gmLocked") }

    TuneCard {
        title: Tr.t("gmCard")
        Column {
            width: parent.width
            topPadding: 8
            bottomPadding: 8
            spacing: 16
            Grid {
                id: grid
                width: parent.width
                columns: Math.max(2, Math.floor((width + 10) / 200))
                spacing: 10
                Repeater {
                    model: ["rtx", "gtx", "rx9000", "rx7000", "rx6000", "amd", "arc", "intel"]
                    AbstractButton {
                        id: choice
                        required property string modelData
                        readonly property bool active: root.card === modelData
                        width: (grid.width - (grid.columns - 1) * 10) / grid.columns
                        height: 66
                        text: Tr.t("gc-" + modelData)
                        Accessible.role: Accessible.RadioButton
                        Accessible.checked: active
                        onClicked: root.card = modelData
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle { radius: 12; color: choice.active ? Qt.tint(theme.colors.surface, theme.colors.accentSoft) : choice.hovered ? theme.colors.surfaceHover : theme.colors.surfaceAlt; border.width: choice.active || choice.visualFocus ? 2 : 0; border.color: choice.visualFocus ? theme.colors.text : theme.colors.accent; Behavior on color { ColorAnimation { duration: Motion.quick } } }
                        contentItem: Item {
                            Column {
                                anchors { left: parent.left; right: parent.right; leftMargin: 14; rightMargin: 10; verticalCenter: parent.verticalCenter }
                                spacing: 3
                                Text { width: parent.width; text: choice.text; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold; elide: Text.ElideRight }
                                Text { width: parent.width; text: choice.modelData === gaming.card ? Tr.t("gmYours") : Tr.t("gcText-" + choice.modelData); color: choice.modelData === gaming.card ? theme.colors.accent : theme.quiet; font.pixelSize: 12; elide: Text.ElideRight }
                            }
                        }
                    }
                }
            }
            Setting { name: Tr.t("gmStyle"); note: Tr.t("gmStyleText-" + root.style); Segments { name: Tr.t("gmStyle"); values: ["normal", "fast"]; current: root.style; label: value => Tr.t("gmStyle-" + value); onPicked: value => root.style = value } }
        }
    }

    TuneCard {
        title: Tr.t("gmOneGame")
        Column {
            width: parent.width
            topPadding: 6
            bottomPadding: 8
            spacing: 12
            Text { width: parent.width; text: Tr.t("gmWhy-" + root.card); color: theme.colors.textMuted; font.pixelSize: 13; lineHeight: 1.12; wrapMode: Text.WordWrap }
            Note { visible: !root.empty; good: true; title: Tr.t("gmSteamGame"); text: Tr.t("gmSteamGameText"); PushButton { text: Tr.t("gmSeeGames"); onClicked: root.gamesAsked() } }
            Text { visible: !root.empty; width: parent.width; topPadding: 4; text: Tr.t("gmByHand"); color: theme.colors.textMuted; font.pixelSize: 13; wrapMode: Text.WordWrap }
            CommandBox { visible: !root.empty; variables: Object.entries(root.preset) }
        }
    }

    TuneCard {
        title: Tr.t("gmAllGames")
        Column {
            width: parent.width
            topPadding: 4
            bottomPadding: 8
            spacing: 10
            Setting {
                name: Tr.t("gmEverywhere")
                note: Tr.t(root.on && !root.same ? "gmEverywhereOther" : root.on ? "gmEverywhereOn" : "gmEverywhereText")
                Row {
                    spacing: 10
                    PushButton { visible: !root.same && !root.empty; enabled: gaming.writable; text: Tr.t(root.on ? "gmReplace" : "gmTurnOn"); onClicked: root.on ? root.turn(true) : sure.open() }
                    PushButton { visible: root.on; enabled: gaming.writable; kind: "soft"; text: Tr.t("gmTurnOff"); onClicked: root.turn(false) }
                }
            }
            Note { text: Tr.t("gmEverywhereWarning") }
        }
    }

    TuneCard {
        title: Tr.t("gmSettings")
        Column {
            width: parent.width
            topPadding: 4
            bottomPadding: 8
            Setting {
                name: Tr.t("gmLimitName")
                note: Tr.t("gmLimitText")
                Row {
                    spacing: 10
                    Segments { name: Tr.t("gmLimitName"); values: ["", "60", "90", "120", "144"]; current: root.limit; label: value => value || Tr.t("gmNoLimit"); plain: ""; enabled: gaming.writable; onPicked: value => gaming.set({ PROTON_FRAME_RATE: value }) }
                    Field {
                        id: exact
                        width: 92
                        enabled: gaming.writable
                        horizontalAlignment: Text.AlignHCenter
                        placeholderText: Tr.t("gmOther")
                        Accessible.name: Tr.t("gmLimitName")
                        validator: RegularExpressionValidator { regularExpression: /([1-9][0-9]{1,3})?/ }
                        text: ["", "60", "90", "120", "144"].includes(root.limit) ? "" : root.limit
                        // Emptied, a number of its own goes away. An empty box beside a chosen button says nothing.
                        onEditingFinished: if (text !== root.limit && (text !== "" || !["", "60", "90", "120", "144"].includes(root.limit))) gaming.set({ PROTON_FRAME_RATE: text })
                    }
                }
            }
            Setting {
                name: Tr.t("gmScreen")
                note: Tr.t("gmScreenText")
                ScreenChoice { enabled: gaming.writable; name: Tr.t("gmScreen"); value: gaming.everywhere.WAYLANDDRV_PRIMARY_MONITOR ?? ""; onPicked: value => gaming.set({ WAYLANDDRV_PRIMARY_MONITOR: value }) }
            }
        }
    }
    TuneCard {
        visible: gaming.performance !== ""
        title: Tr.t("gmPower")
        Column {
            width: parent.width
            topPadding: 4
            bottomPadding: 8
            spacing: 10
            Setting {
                name: Tr.t("gmPowerName")
                note: Tr.t(gaming.performance === "game" ? "gmPowerGame" : "gmPowerAlways")
                Segments { name: Tr.t("gmPowerName"); values: ["always", "game"]; current: gaming.performance; label: value => Tr.t(value === "game" ? "gmPowerOnlyGame" : "gmPowerOn"); plain: "always"; onPicked: value => gaming.setPerformance(value) }
            }
        }
    }

    Sheet {
        id: sure
        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("gmSure"); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: Tr.t("gmSureText"); color: theme.colors.textMuted; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Row {
                anchors.right: parent.right
                spacing: 10
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: sure.close() }
                PushButton { text: Tr.t("gmTurnOn"); onClicked: { root.turn(true); sure.close(); } }
            }
        }
    }
}
