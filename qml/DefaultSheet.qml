import QtQuick
import QtQuick.Controls.Basic

// A group of files: one application for all of it, then each extension.
Sheet {
    id: sheet

    property string wanted
    readonly property var kind: defaults.kinds.find(one => one.id === wanted) ?? ({ id: "", icon: "", app: {}, types: [] })
    readonly property var apps: { defaults.kinds; return opened || visible ? defaults.choices(wanted) : []; }

    function show(id) {
        wanted = id;
        page.contentY = 0;
        open();
    }
    width: Math.min(620, (parent?.width ?? 680) - 60)

    contentItem: Column {
        spacing: 18
        Item {
            width: parent.width
            height: 44
            Rectangle {
                id: badge
                width: 44
                height: 44
                radius: 13
                color: theme.colors.accentSoft
                Icon { anchors.centerIn: parent; width: 24; height: 24; name: sheet.kind.icon; color: theme.colors.accent }
            }
            Text { anchors { left: badge.right; leftMargin: 14; right: parent.right; verticalCenter: parent.verticalCenter } text: sheet.kind.id ? Tr.t("dfKind-" + sheet.kind.id) : ""; color: theme.colors.text; font.pixelSize: 21; font.weight: Font.Bold; elide: Text.ElideRight }
        }
        Note { visible: defaults.problem !== ""; text: defaults.problem ? Tr.t("dfProblem-" + defaults.problem) : "" }
        Flickable {
            id: page
            width: parent.width
            height: Math.min(contentHeight, Math.max(160, (sheet.parent?.height ?? 0) - (defaults.problem ? 350 : 270)))
            contentHeight: all.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }
            Column {
                id: all
                width: parent.width - 12
                spacing: 12

                Text { visible: sheet.apps.length > 0; text: Tr.t("dfAll"); color: theme.colors.accent; font.pixelSize: 13; font.weight: Font.DemiBold }
                Note { visible: sheet.apps.length === 0; good: true; text: Tr.t("dfMissing"); PushButton { text: Tr.t("dfStore"); onClicked: app.openOther("nihility-store") } }
                Grid {
                    id: tiles
                    width: parent.width
                    columns: Math.max(1, Math.floor(width / 170))
                    spacing: 10
                    Repeater {
                        model: sheet.apps.length
                        AbstractButton {
                            id: tile
                            required property int index
                            readonly property var one: sheet.apps[index] ?? ({ id: "", name: "", icon: "", count: 0 })
                            readonly property bool active: one.id === sheet.kind.app.id
                            width: (tiles.width + tiles.spacing) / tiles.columns - tiles.spacing
                            height: 118
                            text: one.name
                            Accessible.role: Accessible.RadioButton
                            Accessible.checked: active
                            onClicked: defaults.chooseKind(sheet.kind.id, one.id)
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            background: Rectangle {
                                radius: 16
                                color: tile.active ? theme.colors.accentSoft : tile.hovered ? theme.colors.surfaceHover : theme.colors.surface
                                border.width: tile.active || tile.visualFocus ? 2 : 1
                                border.color: tile.active || tile.visualFocus ? theme.colors.accent : theme.colors.border
                                Behavior on color { ColorAnimation { duration: Motion.quick } }
                                Behavior on border.color { ColorAnimation { duration: Motion.quick } }
                                Ripple { control: tile; radius: parent.radius }
                            }
                            contentItem: Item {
                                Column {
                                    anchors.centerIn: parent
                                    width: parent.width - 16
                                    spacing: 5
                                    MenuIcon { anchors.horizontalCenter: parent.horizontalCenter; width: 42; height: 42; source: tile.one.icon; name: tile.text }
                                    Text { width: parent.width; topPadding: 3; horizontalAlignment: Text.AlignHCenter; text: tile.text; color: theme.colors.text; font.pixelSize: 13; font.weight: Font.DemiBold; elide: Text.ElideRight; textFormat: Text.PlainText }
                                    Text { visible: sheet.kind.types.length > 1; width: parent.width; horizontalAlignment: Text.AlignHCenter; text: tile.one.count === sheet.kind.types.length ? Tr.t("dfEvery") : Tr.t("dfCount").arg(tile.one.count).arg(sheet.kind.types.length); color: theme.colors.textMuted; font.pixelSize: 11; elide: Text.ElideRight }
                                }
                                Rectangle {
                                    anchors { right: parent.right; top: parent.top; margins: 9 }
                                    width: 20
                                    height: 20
                                    radius: 10
                                    color: theme.colors.accent
                                    scale: tile.active ? 1 : 0
                                    Behavior on scale { NumberAnimation { duration: Motion.quick; easing.type: Easing.OutBack } }
                                    Text { anchors.centerIn: parent; text: "✓"; color: theme.colors.onAccent; font.pixelSize: 12; font.weight: Font.Bold }
                                }
                            }
                        }
                    }
                }

                TuneCard {
                    title: Tr.t("dfEach")
                    Repeater {
                        model: sheet.kind.types.length
                        DefaultLine { required property int index; type: sheet.kind.types[index] ?? ({ type: "", name: "", endings: [], app: {}, chosen: false }) }
                    }
                }
            }
        }
        Row {
            anchors.right: parent.right
            spacing: 10
            PushButton { visible: defaults.canUndo; kind: "soft"; text: Tr.t("cmpUndo"); onClicked: defaults.undo() }
            PushButton { text: Tr.t("close"); onClicked: sheet.close() }
        }
    }
}
