import QtQuick
import QtQuick.Controls.Basic

// A few choices side by side: all of them can be read.
Rectangle {
    id: root
    property var values: []
    property var current
    property string name
    property var label: value => String(value)
    property bool wide: false // they share the whole width
    property var plain // the choice that changes nothing: it does not stand out
    signal picked(var value)

    implicitWidth: row.implicitWidth + 6
    implicitHeight: 38
    radius: 12
    color: theme.colors.surfaceAlt
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 2
        Repeater {
            model: root.values
            AbstractButton {
                id: one
                required property var modelData
                readonly property bool active: root.current === modelData
                width: root.wide ? (root.width - 6 - row.spacing * (root.values.length - 1)) / root.values.length : implicitWidth
                height: 32
                leftPadding: 13
                rightPadding: 13
                text: root.label(modelData)
                Accessible.role: Accessible.RadioButton
                Accessible.name: root.name + ", " + text
                Accessible.checked: active
                onClicked: if (!active) root.picked(modelData)
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: 9
                    color: one.active ? (one.modelData === root.plain ? theme.colors.border : theme.colors.accent) : one.hovered ? theme.colors.surfaceHover : "transparent"
                    border.width: one.visualFocus ? 2 : one.active && one.modelData === root.plain ? 1 : 0
                    border.color: one.visualFocus ? theme.colors.text : theme.quiet
                    Behavior on color { ColorAnimation { duration: Motion.quick } }
                }
                contentItem: Text { text: one.text; color: one.active ? (one.modelData === root.plain ? theme.colors.text : theme.colors.onAccent) : theme.quiet; font.pixelSize: 13; font.weight: one.active ? Font.DemiBold : Font.Medium; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
            }
        }
    }
}
