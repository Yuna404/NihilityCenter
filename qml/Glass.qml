import QtQuick
import QtQuick.Effects

// The background of everything that opens over the page: the page behind, blurred, under a see-through color.
// It only exists while its window is open: closed, it costs nothing.
Rectangle {
    id: root

    property color tint: theme.colors.window
    // The page of this window, see Main.qml.
    readonly property Item page: Window.window?.backdrop ?? null
    readonly property bool blurred: page !== null && GraphicsInfo.api !== GraphicsInfo.Software

    radius: 20
    color: blurred ? "transparent" : tint

    Loader {
        anchors.fill: parent
        active: root.visible && root.blurred && root.width > 0 && root.height > 0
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
            MultiEffect {
                id: soft
                anchors.fill: parent
                visible: false
                layer.enabled: true
                source: behind
                autoPaddingEnabled: false
                blurEnabled: true
                blur: 1
                blurMax: 48
            }
            // Without blending, it takes the place of the sharp page: the wallpaper, which the compositor blurs, shows here too.
            ShaderEffect {
                anchors.fill: parent
                blending: false
                fragmentShader: "glass.frag.qsb"
                property var source: soft
                property color tint: Qt.alpha(root.tint, theme.glass)
                property real radius: root.radius
                property size size: Qt.size(width, height)
            }
        }
    }
    Rectangle { anchors.fill: parent; radius: root.radius; color: "transparent"; border.width: 1; border.color: theme.colors.border }
}
