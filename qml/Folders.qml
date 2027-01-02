import QtQuick
import QtQuick.Controls.Basic

// The theme of the folders and of the icons, for every application, with what each one looks like.
TunePage {
    id: root
    title: Tr.t("iconset")
    text: Tr.t("iconsetText")
    compositing: false
    cards: true
    problem: iconThemes.problem ? Tr.t("iconsetProblem-" + iconThemes.problem) : ""
    ready: true
    Component.onCompleted: { iconThemes.refresh(); first = iconThemes.current; }

    signal installAsked(string id, string key, bool dark)
    readonly property bool dark: Qt.color(theme.colors.window).hslLightness < 0.5
    // The one in use when the page opens, even when it is not a theme like the others. Then the tiles do not move.
    property string first
    readonly property var here: {
        const names = iconThemes.themes.filter(one => one.installed);
        return [names.find(one => one.id === first) ?? { id: first, installed: true, own: true }].concat(names.filter(one => one.id !== first));
    }
    readonly property var more: store.configured ? iconThemes.themes.filter(one => !one.installed) : []
    property bool all: false

    component Tiles: Grid {
        id: grid
        property var list: []
        signal picked(var one)
        width: parent?.width ?? 0
        topPadding: 6
        bottomPadding: 10
        columns: Math.max(1, Math.floor((width + 10) / 230))
        spacing: 10
        Repeater {
            model: grid.list
            AbstractButton {
                id: tile
                required property var modelData
                readonly property bool active: modelData.id === iconThemes.current
                width: (grid.width - (grid.columns - 1) * 10) / grid.columns
                height: 104
                enabled: !iconThemes.busy && (modelData.installed || store.state === "idle")
                text: Tr.iconName(modelData.id)
                Accessible.role: Accessible.RadioButton
                Accessible.checked: active
                onClicked: if (!active) grid.picked(modelData)
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: 13
                    color: tile.active ? theme.colors.accentSoft : tile.hovered ? theme.colors.surfaceHover : theme.colors.surfaceAlt
                    border.width: tile.active || tile.visualFocus ? 2 : 0
                    border.color: tile.active ? theme.colors.accent : theme.colors.text
                    Behavior on color { ColorAnimation { duration: Motion.quick } }
                    Ripple { control: tile; radius: parent.radius }
                }
                contentItem: Item {
                    Row {
                        visible: !tile.modelData.own
                        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 14 }
                        spacing: 8
                        Repeater {
                            model: ["folder", "folder-download", "folder-pictures", "utilities-terminal"]
                            Image { required property string modelData; visible: status !== Image.Error; width: 42; height: 42; asynchronous: true; source: "image://folders/" + encodeURIComponent(tile.modelData.id) + "/" + modelData; sourceSize: Qt.size(84, 84); fillMode: Image.PreserveAspectFit }
                        }
                    }
                    Text { visible: !!tile.modelData.own; anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 26 } text: tile.modelData.id === "dux-icons" ? Tr.t("iconsetOwn") : Tr.t("pointerGone"); color: theme.quiet; font.pixelSize: 12 }
                    Text { anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 12 } horizontalAlignment: Text.AlignHCenter; text: tile.text; color: tile.active ? theme.colors.accent : theme.colors.text; font.pixelSize: 13; font.weight: tile.active ? Font.DemiBold : Font.Medium; elide: Text.ElideMiddle; textFormat: Text.PlainText }
                }
            }
        }
    }

    TuneCard {
        visible: iconThemes.canPaint
        Setting {
            name: Tr.t("iconsetPaint")
            note: Tr.t(iconThemes.painted && iconThemes.plain ? "iconsetPaintPlain" : "iconsetPaintText")
            Check { width: 24; height: 38; enabled: !iconThemes.busy; checked: iconThemes.painted; Accessible.name: Tr.t("iconsetPaint"); nextCheckState: () => checkState; onClicked: iconThemes.paint(!iconThemes.painted, root.dark) }
        }
    }
    TuneCard {
        title: Tr.t("iconsetHere")
        Tiles { list: root.all ? root.here : root.here.slice(0, columns * 3); onPicked: one => iconThemes.choose(one.id, root.dark) }
        PushButton { visible: !root.all && root.here.length > 9; kind: "soft"; text: Tr.t("iconsetAll").arg(root.here.length); onClicked: root.all = true }
    }
    TuneCard {
        visible: root.more.length > 0
        title: Tr.t("iconsetMore")
        Text { width: parent.width; text: Tr.t("iconsetMoreText"); color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap; bottomPadding: 6 }
        Tiles { list: root.more; onPicked: one => root.installAsked(one.id, "nix:" + one.package, root.dark) }
    }
}
