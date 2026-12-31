import QtQuick
import QtQuick.Controls.Basic

// The ways to place the windows, as small screens.
Flow {
    id: root
    property var choices: []
    property var current
    signal picked(var value)
    // Each window: x, y, width, height, in hundredths of the screen.
    readonly property var drawings: ({
        scrolling: [[4, 8, 42, 84], [50, 8, 42, 84], [96, 8, 42, 84]],
        dwindle: [[4, 8, 45, 84], [51, 8, 45, 41], [51, 51, 21, 41], [75, 51, 21, 41]],
        master: [[4, 8, 56, 84], [62, 8, 34, 26], [62, 37, 34, 26], [62, 66, 34, 26]],
        stacking: [[6, 12, 48, 52], [26, 26, 48, 52], [46, 40, 48, 52]]
    })
    width: parent?.width ?? 0
    topPadding: 6
    bottomPadding: 12
    spacing: 12
    Repeater {
        model: root.choices
        AbstractButton {
            id: tile
            required property var modelData
            readonly property bool active: modelData === root.current
            width: 176
            height: 136
            text: Tr.words["cmpValue-" + modelData] ? Tr.t("cmpValue-" + modelData) : modelData
            Accessible.role: Accessible.RadioButton
            Accessible.checked: active
            onClicked: if (!active) root.picked(modelData)
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            background: Rectangle {
                radius: 13
                color: tile.active ? theme.colors.accentSoft : tile.hovered ? theme.colors.surfaceHover : theme.colors.surfaceAlt
                border.width: tile.active || tile.visualFocus ? 2 : 0
                border.color: tile.active ? theme.colors.accent : theme.colors.text
                Ripple { control: tile; radius: parent.radius }
            }
            contentItem: Item {
                Rectangle {
                    id: screen
                    x: 14
                    y: 14
                    width: parent.width - 28
                    height: 76
                    radius: 7
                    color: theme.colors.window
                    clip: true
                    Repeater {
                        model: root.drawings[tile.modelData] ?? []
                        Rectangle {
                            required property var modelData
                            required property int index
                            x: modelData[0] * screen.width / 100
                            y: modelData[1] * screen.height / 100
                            width: modelData[2] * screen.width / 100
                            height: modelData[3] * screen.height / 100
                            radius: 4
                            color: index === 0 || tile.modelData === "stacking" && index === 2 ? theme.colors.accent : Qt.tint(theme.colors.window, Qt.alpha(theme.colors.accent, 0.4))
                            border.width: tile.modelData === "stacking" ? 1 : 0
                            border.color: theme.colors.window
                        }
                    }
                }
                Text { anchors { left: parent.left; right: parent.right; top: screen.bottom; bottom: parent.bottom; leftMargin: 8; rightMargin: 8 } horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; text: tile.text; color: tile.active ? theme.colors.accent : theme.colors.text; font.pixelSize: 12; font.weight: tile.active ? Font.DemiBold : Font.Medium; wrapMode: Text.WordWrap; lineHeight: 0.95 }
            }
        }
    }
}
