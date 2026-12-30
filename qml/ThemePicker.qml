import QtQuick
import QtQuick.Controls.Basic

// The choice between the two themes of the store and the colors of matugen.
Column {
    id: root

    signal picked(string id)

    spacing: 2
    Repeater {
        model: theme.choices
        AbstractButton {
            id: option
            required property var modelData
            readonly property bool active: theme.choice === modelData.id
            width: root.width
            height: modelData.available ? 34 : 46
            enabled: modelData.available
            Accessible.name: Tr.t("theme-" + modelData.id)
            onClicked: if (!active) root.picked(modelData.id)
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            background: Rectangle {
                radius: 10
                color: option.active ? theme.colors.accentSoft : option.hovered ? theme.colors.surfaceHover : "transparent"
                border.width: option.visualFocus ? 2 : 0
                Behavior on color { ColorAnimation { duration: Motion.quick } }
                Ripple { control: option; radius: parent.radius }
                border.color: theme.colors.accent
            }
            contentItem: Item {
                Row {
                    x: 8
                    visible: option.modelData.available
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: -5
                    Repeater {
                        model: option.modelData.colors
                        Rectangle { required property var modelData; width: 16; height: 16; radius: 8; color: modelData ?? "transparent"; border.width: 1; border.color: theme.colors.border }
                    }
                }
                Column {
                    x: option.modelData.available ? 60 : 12
                    width: parent.width - x - 8
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text { text: Tr.t("theme-" + option.modelData.id); color: option.modelData.available ? theme.colors.text : theme.colors.textMuted; font.pixelSize: 13; font.weight: Font.Medium }
                    Text { visible: !option.modelData.available; width: parent.width; text: Tr.t("themeMissing"); color: theme.colors.textMuted; font.pixelSize: 11; elide: Text.ElideRight }
                }
            }
        }
    }
}
