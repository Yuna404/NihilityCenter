import QtQuick
import QtQuick.Effects

// The background of everything that opens over the page: the page behind, blurred, under a see-through color.
// It only exists while its window is open: closed, it costs nothing.
Rectangle {
    id: root

    property color tint: theme.colors.window
    // The page of this window, see Main.qml.
    readonly property Item page: Window.window?.backdrop ?? null

    radius: 20
    // Opaque: the sharp page must not show through the blurred one.
    color: tint

    Loader {
        anchors.fill: parent
        active: root.visible && root.page !== null && root.width > 0 && root.height > 0
        sourceComponent: Item {
            ShaderEffectSource {
                id: behind
                anchors.fill: parent
                visible: false
                sourceItem: root.page
                // Popups and pages start at the same corner: the one of the window.
                sourceRect: Qt.rect(root.parent.x + root.x, root.parent.y + root.y, root.width, root.height)
                // Four times fewer pixels, the blur hides it.
                textureSize: Qt.size(Math.ceil(root.width / 2), Math.ceil(root.height / 2))
            }
            Rectangle { id: shape; anchors.fill: parent; radius: root.radius; visible: false; layer.enabled: true }
            MultiEffect {
                anchors.fill: parent
                source: behind
                autoPaddingEnabled: false
                blurEnabled: true
                blur: 1
                blurMax: 48
                maskEnabled: true
                maskSource: shape
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1
            }
        }
    }
    Rectangle { anchors.fill: parent; radius: root.radius; color: Qt.alpha(root.tint, 0.8); border.width: 1; border.color: theme.colors.border }
}
