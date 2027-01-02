import QtQuick
import QtQuick.Controls.Basic

Button {
    id: root

    property string kind: "primary" // primary, soft, danger
    readonly property color ink: kind === "primary" ? theme.colors.onAccent
                               : kind === "danger" ? theme.colors.danger : theme.colors.text

    leftPadding: 18
    rightPadding: 18
    implicitHeight: 38
    opacity: enabled ? 1 : 0.45
    Behavior on opacity { NumberAnimation { duration: Motion.quick } }
    font.pixelSize: 14
    font.weight: Font.DemiBold
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    contentItem: Text {
        text: root.text
        font: root.font
        color: root.ink
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: height / 2
        color: root.kind === "primary" ? (root.hovered ? theme.colors.accentHover : theme.colors.accent)
             : root.kind === "danger" ? theme.colors.dangerSoft
             : (root.hovered ? theme.colors.surfaceHover : theme.colors.surfaceAlt)
        // The thin line keeps it a button on a card of nearly the same color.
        border.width: root.visualFocus ? 2 : root.kind === "primary" ? 0 : 1
        border.color: Qt.alpha(theme.colors.text, root.visualFocus ? 1 : 0.15)
        Behavior on color { ColorAnimation { duration: Motion.quick } }
        Ripple { control: root; radius: parent.radius; tone: root.ink }
    }
}
