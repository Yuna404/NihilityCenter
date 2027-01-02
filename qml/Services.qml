import QtQuick
import QtQuick.Controls.Basic

// What needs more than a package: one button turns on the service, its group, its ports and its window.
Flickable {
    id: root

    // The one to open at once, asked by another page.
    property string wanted: ""
    signal flatpakRemoveAsked()

    readonly property bool free: store.configured && !["building", "activating", "password", "cancelling"].includes(store.state)
    readonly property var groups: ["apps", "network", "machines", "hardware", "home"].map(name => ({ name: name, items: services.items.filter(item => item.group === name) })).filter(group => group.items.length > 0)

    clip: true
    contentHeight: content.implicitHeight + 24
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { }

    Component.onCompleted: {
        services.refresh();
        const item = services.items.find(one => one.id === wanted);
        // One of the configuration has nothing to ask.
        if (item && store.status(item.key, "") !== "system")
            sheet.show(item);
    }
    Timer { interval: 5000; repeat: true; running: root.visible && services.working === ""; onTriggered: services.refresh() }
    Connections { target: store; function onStateChanged() { if (store.state === "idle") services.refresh(); } }

    ServiceSheet {
        id: sheet
        free: root.free
        onRemoveAsked: item => item.id === "flatpak" ? root.flatpakRemoveAsked() : store.toggle(item.key)
    }

    component Card: Rectangle {
        id: card
        required property var modelData
        readonly property string id: modelData.id
        readonly property string status: { store.revision; return store.status(modelData.key, ""); }
        // Really there: added and built, or written in the configuration.
        readonly property bool here: status === "installed" || status === "system" || status === "removing"
        readonly property var now: services.states[id] ?? {}
        readonly property bool working: services.working === id
        readonly property bool toConnect: id === "tailscale" && now.active === true && now.connected === false
        readonly property string note: services.failed === id ? Tr.t(services.problem)
            : working && services.address ? Tr.t("svAddress").arg(services.address)
            : here && now.session === true ? Tr.t("svSession")
            : status === "system" ? Tr.t("svElsewhere") : ""

        width: content.width
        height: box.implicitHeight + 32
        radius: 14
        color: theme.card
        border.width: 1
        border.color: theme.colors.border

        Column {
            id: box
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
            spacing: 10

            Item {
                width: parent.width
                height: Math.max(48, words.implicitHeight)
                Rectangle {
                    id: tile
                    anchors.verticalCenter: parent.verticalCenter
                    width: 48
                    height: 48
                    radius: 13
                    color: card.here ? Qt.tint(theme.colors.surface, theme.colors.accentSoft) : theme.colors.surfaceAlt
                    Icon { anchors.centerIn: parent; width: 24; height: 24; name: card.modelData.icon; color: card.here ? theme.colors.accent : theme.quiet }
                }
                Column {
                    id: words
                    anchors { left: tile.right; leftMargin: 16; right: buttons.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    spacing: 4
                    Row {
                        spacing: 8
                        Text { id: name; text: Tr.t("sv-" + card.id); color: theme.colors.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                        Badge {
                            visible: card.here && card.modelData.runs && card.now.active !== undefined
                            anchors.verticalCenter: name.verticalCenter
                            text: Tr.t(card.toConnect ? "svToConnect" : card.now.active ? "svOn" : "svOff")
                            tone: card.toConnect ? theme.colors.warning : card.now.active ? theme.colors.accent : theme.colors.textMuted
                            fill: card.toConnect ? theme.colors.warningSoft : card.now.active ? theme.colors.accentSoft : theme.colors.surfaceAlt
                        }
                    }
                    Text { width: parent.width; text: Tr.t("svText-" + card.id); color: theme.colors.textMuted; font.pixelSize: 13; lineHeight: 1.1; wrapMode: Text.WordWrap }
                }
                Row {
                    id: buttons
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    spacing: 8
                    PushButton {
                        visible: card.status === "" || card.status === "installed" || card.status === "adding"
                        enabled: root.free
                        kind: card.status === "" ? "primary" : "soft"
                        text: Tr.t(card.status === "" ? "svAdd" : "svSettings")
                        onClicked: sheet.show(card.modelData)
                    }
                    PushButton { visible: card.status === "adding" || card.status === "removing"; enabled: root.free; kind: "soft"; text: Tr.t("undo"); onClicked: store.toggle(card.modelData.key) }
                    Badge { visible: card.status === "system"; anchors.verticalCenter: parent.verticalCenter; text: Tr.t("inConfig") }
                }
            }

            // ---- Now ---- //
            Text { visible: text !== ""; leftPadding: 64; width: parent.width; text: card.note; color: services.failed === card.id || card.now.session === true ? theme.colors.warning : theme.quiet; font.pixelSize: 13; lineHeight: 1.15; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
            Flow {
                x: 64
                width: parent.width - 64
                visible: card.here && (card.modelData.runs || card.now.openable === true)
                spacing: 8
                PushButton { visible: card.toConnect || (card.working && services.address !== ""); enabled: services.working === ""; text: Tr.t(card.working ? "svConnecting" : "svConnect"); onClicked: services.connectTailscale() }
                PushButton { visible: card.now.openable === true; text: Tr.t("svOpen"); onClicked: services.open(card.id) }
                PushButton { visible: !!card.modelData.link && card.now.active === true; text: Tr.t("svOpen"); onClicked: Qt.openUrlExternally(card.modelData.link) }
                PushButton {
                    visible: card.modelData.runs && card.now.active !== undefined && !(card.working && services.address !== "")
                    enabled: services.working === ""
                    kind: "soft"
                    text: Tr.t(card.working ? "svWait" : card.now.active ? "svStop" : "svStart")
                    onClicked: services.run(card.id, !card.now.active)
                }
                PushButton { visible: card.working && services.address !== ""; kind: "soft"; text: Tr.t("cancel"); onClicked: services.cancel() }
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
            Text { text: Tr.t("services"); color: theme.colors.text; font.pixelSize: 27; font.weight: Font.Bold }
            Text { width: parent.width; text: Tr.t("servicesText"); color: theme.quiet; font.pixelSize: 14; lineHeight: 1.15; wrapMode: Text.WordWrap }
        }
        Repeater {
            model: root.groups
            Column {
                id: group
                required property var modelData
                width: content.width
                spacing: 10
                Text { text: Tr.t("svGroup-" + group.modelData.name); color: theme.colors.text; font.pixelSize: 17; font.weight: Font.DemiBold }
                Repeater { model: group.modelData.items; Card { } }
            }
        }
    }
}
