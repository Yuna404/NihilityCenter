import QtQuick
import QtQuick.Controls.Basic

// A small menu that opens above its button.
Popup {
    y: -height - 6
    padding: 6
    transformOrigin: Popup.BottomLeft
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Motion.quick; easing.type: Easing.OutQuad }
        NumberAnimation { property: "scale"; from: 0.95; to: 1; duration: Motion.normal; easing { type: Easing.BezierSpline; bezierCurve: Motion.arrive } }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Motion.quick } }
    background: Rectangle { radius: 14; color: theme.colors.surface; border.width: 1; border.color: theme.colors.border }
}
