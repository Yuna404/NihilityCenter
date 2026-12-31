import QtQuick
import QtQuick.Controls.Basic

// From slow, on the left, to fast. The value is a time, so the smallest one is on the right.
Row {
    id: root
    property real value: 250
    property real slowest: 1200
    property real fastest: 80
    property string name
    property bool small: false // without the words
    property var label: value => String(value)
    signal picked(real value)
    readonly property real shown: slowest * Math.pow(fastest / slowest, slider.value) // the same step feels the same everywhere

    spacing: 10
    opacity: enabled ? 1 : 0.4
    Text { visible: !root.small; anchors.verticalCenter: parent.verticalCenter; text: Tr.t("paceSlow"); color: theme.quiet; font.pixelSize: 12 }
    Slider {
        id: slider
        readonly property real place: Math.max(0, Math.min(1, Math.log(root.value / root.slowest) / Math.log(root.fastest / root.slowest)))
        function send() { if (Math.abs(value - place) > 0.004) root.picked(root.shown); }
        width: root.small ? 130 : 190
        height: 38
        padding: 0
        stepSize: 0.02
        value: place
        Accessible.name: root.name
        // Written once, when it is released.
        onPressedChanged: if (!pressed) send()
        onMoved: if (!pressed) send()
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle {
            y: (slider.height - height) / 2
            width: slider.width
            height: 6
            radius: 3
            color: theme.colors.surfaceAlt
            Rectangle { width: slider.handle.x + slider.handle.width / 2; height: parent.height; radius: 3; color: theme.colors.accent }
        }
        handle: Rectangle {
            x: slider.visualPosition * (slider.width - width)
            y: (slider.height - height) / 2
            width: 18
            height: 18
            radius: 9
            color: theme.colors.accent
            border.width: slider.visualFocus ? 2 : 0
            border.color: theme.colors.text
            scale: slider.pressed ? 1.2 : 1
            Behavior on scale { NumberAnimation { duration: Motion.quick } }
        }
    }
    Text { visible: !root.small; anchors.verticalCenter: parent.verticalCenter; text: Tr.t("paceFast"); color: theme.quiet; font.pixelSize: 12 }
    Text { anchors.verticalCenter: parent.verticalCenter; width: 52; horizontalAlignment: Text.AlignRight; text: root.label(root.shown); color: theme.colors.text; font.pixelSize: 13; font.weight: Font.Medium }
}
