import QtQuick
import QtQuick.Controls.Basic

// The desktops and the login screen. The computer always keeps one of each.
Flickable {
    id: root

    // The one to open at once, asked by another page.
    property string wanted: ""

    readonly property bool free: store.configured && !["building", "activating", "password", "cancelling"].includes(store.state)
    readonly property var desktops: services.items.filter(item => item.sessions)
    readonly property var groups: ["desktops", "compositors"].map(name => ({ name: name, items: desktops.filter(item => item.group === name) })).filter(group => group.items.length > 0)
    readonly property var screens: services.items.filter(item => item.group === "login")

    // What will be there after the changes that wait.
    readonly property var staying: desktops.filter(item => here(item)).map(item => item.id).concat(services.others)
    readonly property bool leaving: desktops.some(item => status(item) === "removing")
    // The login screen of the configuration: a second one would fight for the screen.
    readonly property string fixed: {
        const written = screens.find(item => status(item) === "system");
        return written ? Tr.t("sv-" + written.id) : screens.some(item => item.id === services.login) ? "" : services.login;
    }

    function status(item) {
        store.revision;
        return store.status(item.key, "");
    }
    function here(item) {
        return ["installed", "adding", "system"].includes(status(item));
    }
    function last(id) {
        return staying.length < 2 && staying.includes(id);
    }
    // One takes the place of the other, in one change.
    function choose(screen) {
        store.toggleAll(screens.filter(item => here(item) !== (item.id === screen.id)).map(item => item.key));
    }

    clip: true
    contentHeight: content.implicitHeight + 24
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { }

    Component.onCompleted: {
        services.refresh();
        const item = desktops.find(one => one.id === wanted);
        if (item && status(item) !== "system")
            sheet.show(item);
    }

    ServiceSheet { id: sheet; free: root.free; removable: false }

    // ---- Leaving the open one ---- //
    Sheet {
        id: goodbye
        property var item: ({ id: "", key: "" })
        contentItem: Column {
            spacing: 14
            Text { width: parent.width; text: Tr.t("dkLeave").arg(Tr.t("sv-" + goodbye.item.id)); color: theme.colors.text; font.pixelSize: 20; font.weight: Font.Bold; wrapMode: Text.WordWrap }
            Text { width: parent.width; text: Tr.t("dkLeaveText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.2; wrapMode: Text.WordWrap }
            Flow {
                width: parent.width
                layoutDirection: Qt.RightToLeft
                spacing: 10
                PushButton { enabled: root.free; kind: "danger"; text: Tr.t("remove"); onClicked: { goodbye.close(); store.toggle(goodbye.item.key); } }
                PushButton { kind: "soft"; text: Tr.t("cancel"); onClicked: goodbye.close() }
            }
        }
    }

    component Card: Rectangle {
        id: card
        required property var modelData
        readonly property string id: modelData.id
        readonly property string status: root.status(modelData)
        readonly property bool present: status === "installed" || status === "system"
        readonly property bool open: services.desktop === id
        readonly property bool kept: root.last(id)
        readonly property string note: status === "system" ? Tr.t("dkElsewhere") : status === "installed" && kept ? Tr.t("dkLast") : status === "adding" && kept && root.leaving ? Tr.t("dkReplaces") : ""

        radius: 16
        color: present ? Qt.tint(theme.card, Qt.alpha(theme.colors.accent, 0.05)) : theme.card
        border.width: 1
        border.color: present || status === "adding" ? Qt.alpha(theme.colors.accent, 0.45) : theme.colors.border
        implicitHeight: box.implicitHeight + 32
        Behavior on color { ColorAnimation { duration: Motion.normal } }
        Behavior on border.color { ColorAnimation { duration: Motion.normal } }

        Item {
            id: box
            anchors { fill: parent; margins: 16 }
            implicitHeight: words.implicitHeight + 14 + buttons.height

            AppIcon {
                id: logo
                width: 52
                height: 52
                source: "data/desktops/" + card.id + ".svg"
                kind: card.modelData.icon
            }
            Column {
                id: words
                anchors { left: logo.right; leftMargin: 14; right: parent.right }
                spacing: 4
                Row {
                    spacing: 8
                    Text { id: name; text: Tr.t("sv-" + card.id); color: theme.colors.text; font.pixelSize: 16; font.weight: Font.DemiBold }
                    Badge { visible: card.open; anchors.verticalCenter: name.verticalCenter; text: Tr.t("dkHere"); tone: theme.colors.accent; fill: theme.colors.accentSoft }
                }
                Text { width: parent.width; text: Tr.t("svText-" + card.id); color: theme.colors.textMuted; font.pixelSize: 13; lineHeight: 1.1; wrapMode: Text.WordWrap }
                Text { visible: text !== ""; topPadding: 2; width: parent.width; text: card.note; color: theme.quiet; font.pixelSize: 12; lineHeight: 1.1; wrapMode: Text.WordWrap }
            }
            Item {
                id: buttons
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 38
                Badge {
                    x: 66
                    visible: card.status !== ""
                    anchors.verticalCenter: parent.verticalCenter
                    text: Tr.t(card.status === "system" ? "inConfig" : card.status === "installed" ? "dkInstalled" : card.status)
                    tone: card.status === "adding" ? theme.colors.warning : card.status === "removing" ? theme.colors.danger : theme.colors.textMuted
                    fill: card.status === "adding" ? theme.colors.warningSoft : card.status === "removing" ? theme.colors.dangerSoft : theme.colors.surfaceAlt
                }
                Row {
                    anchors.right: parent.right
                    spacing: 8
                    PushButton { visible: card.status !== "" && card.status !== "removing"; kind: "soft"; text: Tr.t("dkInfo"); onClicked: sheet.show(card.modelData) }
                    PushButton { visible: card.status === ""; enabled: root.free; text: Tr.t("svAdd"); onClicked: sheet.show(card.modelData) }
                    PushButton { visible: card.status === "installed"; enabled: root.free && !card.kept; kind: "danger"; text: Tr.t("remove"); onClicked: { if (card.open) { goodbye.item = card.modelData; goodbye.open(); } else store.toggle(card.modelData.key); } }
                    PushButton { visible: card.status === "adding" || card.status === "removing"; enabled: root.free && !(card.status === "adding" && card.kept && root.leaving); kind: "soft"; text: Tr.t("undo"); onClicked: store.toggle(card.modelData.key) }
                }
            }
        }
    }

    component Choice: AbstractButton {
        id: choice
        required property var modelData
        required property int index
        readonly property bool chosen: root.here(modelData)

        width: parent?.width ?? 0
        height: Math.max(66, lines.implicitHeight + 24)
        enabled: root.free
        Accessible.role: Accessible.RadioButton
        Accessible.name: Tr.t("sv-" + modelData.id)
        Accessible.checked: chosen
        onClicked: if (!chosen) root.choose(modelData)
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle {
            radius: 14
            color: choice.chosen ? Qt.tint(theme.card, theme.colors.accentSoft) : choice.hovered ? theme.colors.surfaceHover : "transparent"
            border.width: choice.visualFocus ? 2 : 0
            border.color: theme.colors.accent
            Behavior on color { ColorAnimation { duration: Motion.normal } }
            Ripple { control: choice; radius: parent.radius }
        }
        contentItem: Item {
            Rectangle {
                id: ring
                x: 16
                anchors.verticalCenter: parent.verticalCenter
                width: 20
                height: 20
                radius: 10
                color: "transparent"
                border.width: 2
                border.color: choice.chosen ? theme.colors.accent : theme.colors.textMuted
                Behavior on border.color { ColorAnimation { duration: Motion.quick } }
                Rectangle {
                    anchors.centerIn: parent
                    width: 10
                    height: 10
                    radius: 5
                    color: theme.colors.accent
                    scale: choice.chosen ? 1 : 0
                    Behavior on scale { NumberAnimation { duration: Motion.normal; easing { type: Easing.BezierSpline; bezierCurve: Motion.arrive } } }
                }
            }
            Icon { id: mark; anchors { left: ring.right; leftMargin: 18; verticalCenter: parent.verticalCenter } width: 22; height: 22; name: choice.modelData.icon; color: choice.chosen ? theme.colors.accent : theme.quiet }
            Column {
                id: lines
                anchors { left: mark.right; leftMargin: 16; right: state.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                spacing: 3
                Text { text: Tr.t("sv-" + choice.modelData.id); color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                Text { width: parent.width; text: Tr.t("svText-" + choice.modelData.id) + (choice.chosen ? " " + Tr.t("svNote-" + choice.modelData.id) : ""); color: theme.colors.textMuted; font.pixelSize: 13; lineHeight: 1.1; wrapMode: Text.WordWrap }
            }
            Badge {
                id: state
                readonly property string status: root.status(choice.modelData)
                visible: status !== ""
                width: visible ? implicitWidth : 0
                anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                text: Tr.t(status === "installed" ? "dkInstalled" : status)
                tone: status === "adding" ? theme.colors.warning : status === "removing" ? theme.colors.danger : theme.colors.textMuted
                fill: status === "adding" ? theme.colors.warningSoft : status === "removing" ? theme.colors.dangerSoft : theme.colors.surfaceAlt
            }
        }
    }

    Column {
        id: content
        width: Math.min(root.width - 12, 1200) // a button stays near its name on a large screen
        x: (root.width - 12 - width) / 2
        spacing: 22

        Column {
            width: parent.width
            spacing: 6
            Text { text: Tr.t("desktops"); color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold }
            Text { width: parent.width; text: Tr.t("desktopsText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
            Text { visible: services.others.length > 0; topPadding: 4; width: parent.width; text: Tr.t("dkOthers").arg(services.others.join(", ")); color: theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
        }
        Repeater {
            model: root.groups
            Column {
                id: group
                required property var modelData
                readonly property int columns: width > 720 ? 2 : 1
                width: content.width
                spacing: 10
                Text { text: Tr.t("svGroup-" + group.modelData.name); color: theme.colors.text; font.pixelSize: 17; font.weight: Font.DemiBold }
                Text { width: parent.width; text: Tr.t("dkGroup-" + group.modelData.name); color: theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap }
                // The two cards of a line have the same height.
                Repeater {
                    model: Math.ceil(group.modelData.items.length / group.columns)
                    Row {
                        id: line
                        required property int index
                        width: group.width
                        spacing: 12
                        Repeater {
                            id: cards
                            model: group.modelData.items.slice(line.index * group.columns, (line.index + 1) * group.columns)
                            Card {
                                width: (line.width - line.spacing * (group.columns - 1)) / group.columns
                                height: { let most = 0; for (let i = 0; i < cards.count; ++i) most = Math.max(most, cards.itemAt(i)?.implicitHeight ?? 0); return most; }
                            }
                        }
                    }
                }
            }
        }

        // ---- Login screen ---- //
        Column {
            width: parent.width
            spacing: 10
            Text { text: Tr.t("svGroup-login"); color: theme.colors.text; font.pixelSize: 17; font.weight: Font.DemiBold }
            Text { width: parent.width; text: root.fixed ? Tr.t("dkFixed").arg(root.fixed) : Tr.t("dkGroup-login"); color: theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
            Rectangle {
                visible: root.fixed === ""
                width: parent.width
                height: choices.implicitHeight + 16
                radius: 18
                color: theme.card
                border.width: 1
                border.color: theme.colors.border
                Column {
                    id: choices
                    x: 8
                    y: 8
                    width: parent.width - 16
                    spacing: 4
                    Repeater { model: root.screens; Choice { } }
                }
            }
        }
    }
}
