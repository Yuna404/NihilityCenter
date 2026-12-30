import QtQuick
import QtQuick.Controls.Basic

// A window over the page.
Popup {
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(540, parent.width - 60)
    padding: 28
    modal: true
    focus: true
    Overlay.modal: Rectangle { color: theme.colors.scrim; Behavior on opacity { NumberAnimation { duration: Motion.quick } } }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Motion.normal; easing.type: Easing.OutQuad } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Motion.quick } }
    background: Rectangle { radius: 20; color: theme.colors.window; border.width: 1; border.color: theme.colors.border }
}
