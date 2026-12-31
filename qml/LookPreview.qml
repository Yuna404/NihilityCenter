import QtQuick
import QtQuick.Effects

// Two windows with the settings of the page, at their real size.
Rectangle {
    id: root
    readonly property var values: compositor.values
    readonly property real gap: Number(values.gap ?? 0)
    readonly property real corner: Number(values.corner ?? 0)
    readonly property bool ringed: values.ringOn === true // only in Niri
    readonly property real border: ringed ? Number(values.ringWidth ?? 0) : values.borderOn === false ? 0 : Number(values.borderWidth ?? 0)
    // The transparency comes last there, and first in Qt.
    function shade(text, other) { const color = String(text ?? ""); return /^#[0-9a-fA-F]{8}$/.test(color) ? "#" + color.slice(7) + color.slice(1, 7) : /^#([0-9a-fA-F]{3}|[0-9a-fA-F]{6})$/.test(color) ? color : other; }

    width: parent?.width ?? 0
    height: 220
    radius: 16
    clip: true
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0; color: Qt.tint(theme.colors.window, Qt.alpha(theme.colors.accent, 0.45)) }
        GradientStop { position: 1; color: Qt.tint(theme.colors.window, Qt.alpha(theme.colors.accent, 0.15)) }
    }
    Row {
        anchors { fill: parent; margins: root.gap + 10 }
        spacing: root.gap
        Repeater {
            model: 2
            Item {
                id: window
                required property int index
                width: (parent.width - root.gap) / 2
                height: parent.height
                Behavior on width { NumberAnimation { duration: Motion.normal } }
                RectangularShadow { visible: root.values.shadowOn === true; anchors.fill: parent; radius: root.corner; blur: Number(root.values.shadowSoft ?? 30); color: "#90000000" }
                Rectangle {
                    anchors.fill: parent
                    radius: root.corner + root.border
                    color: window.index === 0 ? root.shade(root.ringed ? root.values.ringColor : root.values.borderColor, theme.colors.accent) : root.ringed ? "transparent" : root.shade(root.values.borderIdle, theme.colors.border)
                    Rectangle {
                        anchors { fill: parent; margins: root.border }
                        radius: root.corner
                        color: theme.colors.surface
                        Text { anchors.centerIn: parent; text: Tr.t(window.index === 0 ? "lookActive" : "lookOther"); color: theme.quiet; font.pixelSize: 13 }
                        Rectangle { visible: window.index === 1; anchors.fill: parent; radius: parent.radius; color: "black"; opacity: Number(root.values.dimIdle ?? 0) }
                    }
                }
            }
        }
    }
}
