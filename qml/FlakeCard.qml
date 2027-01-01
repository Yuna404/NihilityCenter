import QtQuick
import QtQuick.Controls.Basic

// An installed flake: its picture, a big button to update it, and the rest behind the three dots.
Rectangle {
    id: root

    required property string key
    required property var flake // what Flakes.parts() says of the key
    property var picture: ({})
    property bool checking: false
    property Selection selection: null
    property bool fixed: false // nix-flatpak: its version comes with Nihility Center, and removing it needs a word
    readonly property string status: { store.revision; return store.status(key, ""); }
    readonly property bool installed: status === "installed"
    readonly property bool fresh: flakes.newer.includes(key)
    readonly property bool gone: flakes.gone.includes(key)
    readonly property bool idle: { store.revision; return store.services(key).length > 0 && !store.settings(key).some(setting => setting.path[0] === "start"); }
    // "nvidia" says nothing about the application: its own name does, and the label goes below.
    readonly property bool named: !!picture.name
    readonly property string title: named ? picture.name : flake.label === "default" ? flake.name : flake.label
    readonly property bool variant: named && flake.label !== "default" && !plain(title).includes(plain(flake.label)) && !plain(flake.label).includes(plain(title))
    readonly property bool openable: { store.revision; return installed && store.canOpen(key, ""); }
    function plain(text) { return text.toLowerCase().replace(/[^a-z0-9]/g, ""); }
    signal updateAsked()
    signal settingsAsked()
    signal versionsAsked()
    signal removeAsked()

    implicitHeight: 154
    radius: 14
    color: theme.card
    border.width: 1
    border.color: fresh && installed ? theme.colors.accent : theme.colors.border
    Behavior on border.color { ColorAnimation { duration: Motion.quick } }

    AppIcon { id: icon; x: 16; y: 16; width: 56; height: 56; source: root.picture.icon ?? ""; kind: root.picture.terminal ? "terminal" : "flake" }
    Column {
        anchors { left: icon.right; leftMargin: 14; right: more.left; rightMargin: 6; verticalCenter: icon.verticalCenter }
        spacing: 4
        Text { width: parent.width; text: root.title; color: theme.colors.text; font.pixelSize: 15; font.weight: Font.Medium; elide: Text.ElideRight; textFormat: Text.PlainText }
        Text { width: parent.width; text: root.flake.project + (root.variant ? "  ·  " + root.flake.label : ""); color: theme.colors.textMuted; font.pixelSize: 12; elide: Text.ElideRight; textFormat: Text.PlainText }
        Row {
            id: badges
            width: parent.width
            topPadding: 2
            spacing: 6
            Badge { visible: root.installed && root.fresh && !root.gone; text: Tr.t("flakeNewer"); tone: theme.colors.accent; fill: theme.colors.accentSoft }
            Badge {
                visible: !root.installed
                text: Tr.t(root.status)
                tone: root.status === "adding" ? theme.colors.warning : theme.colors.danger
                fill: root.status === "adding" ? theme.colors.warningSoft : theme.colors.dangerSoft
            }
            Badge {
                visible: root.flake.module || root.idle
                width: Math.min(implicitWidth, badges.width - x)
                text: Tr.t(root.idle ? "flakeIdle" : "flakeWith")
            }
            Badge {
                // The commit is the least useful: it goes away when there is no room for it.
                visible: text !== ""
                opacity: x + width <= badges.width ? 1 : 0
                text: [store.branches[root.key] ?? "", root.flake.version].filter(part => part).join("  ·  ")
            }
        }
    }

    AbstractButton {
        id: more
        anchors { right: parent.right; rightMargin: 8; top: parent.top; topMargin: 10 }
        width: 34
        height: 34
        visible: root.installed
        Accessible.name: Tr.t("flakeMore")
        onClicked: menu.opened ? menu.close() : menu.open()
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle {
            radius: height / 2
            color: more.hovered || menu.opened ? theme.colors.surfaceHover : "transparent"
            border.width: more.visualFocus ? 2 : 0
            border.color: theme.colors.accent
            Behavior on color { ColorAnimation { duration: Motion.quick } }
            Ripple { control: more; radius: parent.radius }
        }
        contentItem: Item { Icon { anchors.centerIn: parent; name: "more"; stroke: 2.6; color: more.hovered || menu.opened ? theme.colors.text : theme.quiet } }

        Panel {
            id: menu
            x: more.width - width
            y: more.height + 4
            width: 200
            margins: 8
            transformOrigin: Popup.TopRight
            contentItem: Column {
                spacing: 2
                Action { visible: store.modules; drawing: "settings"; text: Tr.t("setTitle"); onClicked: { menu.close(); root.settingsAsked(); } }
                Action { visible: !root.fixed; drawing: "flake"; text: Tr.t("flakeVersions"); onClicked: { menu.close(); root.versionsAsked(); } }
                Action { drawing: "close"; text: Tr.t("delete"); tone: theme.colors.danger; onClicked: { menu.close(); root.removeAsked(); } }
            }
        }
    }

    component Action: AbstractButton {
        id: action
        property string drawing
        property color tone: theme.colors.text
        width: menu.availableWidth
        height: 40
        Accessible.name: text
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle {
            radius: 10
            color: action.hovered ? theme.colors.surfaceHover : "transparent"
            border.width: action.visualFocus ? 2 : 0
            border.color: theme.colors.accent
            Behavior on color { ColorAnimation { duration: Motion.quick } }
            Ripple { control: action; radius: parent.radius }
        }
        contentItem: Item {
            Icon { x: 12; anchors.verticalCenter: parent.verticalCenter; width: 18; height: 18; name: action.drawing; color: action.tone }
            Text { x: 42; anchors.verticalCenter: parent.verticalCenter; text: action.text; color: action.tone; font.pixelSize: 13; font.weight: Font.Medium }
        }
    }

    // ---- The Big Button ---- //
    Text {
        visible: root.gone && root.installed
        anchors { left: start.visible ? start.right : parent.left; leftMargin: start.visible ? 10 : 16; right: parent.right; rightMargin: 16; bottom: parent.bottom; bottomMargin: 16 }
        height: 38
        verticalAlignment: Text.AlignVCenter
        text: Tr.t("flakeGone")
        color: theme.colors.warning
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }
    Text {
        visible: root.fixed && root.installed
        anchors { left: parent.left; right: parent.right; margins: 16; bottom: parent.bottom; bottomMargin: 16 }
        height: 38
        verticalAlignment: Text.AlignVCenter
        text: Tr.t("flatpakFixed")
        color: theme.colors.textMuted
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }
    PushButton {
        id: start
        visible: root.openable
        anchors { left: parent.left; leftMargin: 16; bottom: parent.bottom; bottomMargin: 16 }
        width: (parent.width - 42) / 2
        kind: "soft"
        text: Tr.t("openApp")
        Accessible.name: text + " " + root.title
        onClicked: store.open(root.key, "")
    }
    PushButton {
        visible: root.installed ? !root.gone && !root.fixed : true
        anchors { left: start.visible ? start.right : parent.left; leftMargin: start.visible ? 10 : 16; right: parent.right; rightMargin: 16; bottom: parent.bottom; bottomMargin: 16 }
        enabled: !root.installed || flakes.updatesLeft === 0
        kind: root.installed && root.fresh ? "primary" : "soft"
        text: Tr.t(!root.installed ? "cancel" : root.checking ? "flakeChecking" : "update")
        onClicked: root.installed ? root.updateAsked() : store.toggle(root.key)
    }

    SelectMark { selection: root.selection; key: root.key }
}
