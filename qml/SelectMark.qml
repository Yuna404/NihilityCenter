import QtQuick
import QtQuick.Controls.Basic

// Over a card during a selection: a click ticks it instead of opening it.
AbstractButton {
    id: root

    property Selection selection
    property string key
    readonly property bool possible: selection?.keys.includes(key) ?? false

    anchors.fill: parent
    visible: selection?.active ?? false
    enabled: possible
    checkable: false
    checked: !!selection?.ticked[key]
    Accessible.role: Accessible.CheckBox
    Accessible.checked: checked
    onClicked: selection.toggle(key)
    HoverHandler { enabled: root.possible; cursorShape: Qt.PointingHandCursor }

    background: Rectangle {
        radius: 14
        // What cannot be selected fades behind.
        color: root.possible ? root.checked ? theme.colors.accentSoft : "transparent" : Qt.alpha(theme.colors.window, 0.6)
        border.width: root.possible ? 2 : 0
        border.color: root.checked || root.visualFocus ? theme.colors.accent : root.hovered ? theme.colors.textMuted : theme.colors.border
        Behavior on color { ColorAnimation { duration: Motion.quick } }
        Behavior on border.color { ColorAnimation { duration: Motion.quick } }
        Ripple { control: root; radius: parent.radius }
    }
    contentItem: Item {
        Rectangle {
            visible: root.possible
            anchors { right: parent.right; top: parent.top; margins: 10 }
            width: 24
            height: 24
            radius: 12
            color: root.checked ? theme.colors.accent : theme.colors.surface
            border.width: root.checked ? 0 : 2
            border.color: theme.colors.textMuted
            Text { visible: root.checked; anchors.centerIn: parent; text: "✓"; color: theme.colors.onAccent; font.pixelSize: 15; font.weight: Font.Bold }
        }
    }
}
