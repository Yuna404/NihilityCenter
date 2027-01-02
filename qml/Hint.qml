import QtQuick
import QtQuick.Controls.Basic

// A few words next to the pointer, in our colors.
ToolTip {
    id: hint
    property bool shown
    visible: shown
    delay: 600
    width: Math.min(implicitWidth, 420)
    x: parent ? (parent.width - width) / 2 : 0
    y: -height - 3
    padding: 8
    contentItem: Text { text: hint.text; color: theme.colors.text; font.pixelSize: 12; wrapMode: Text.Wrap; textFormat: Text.PlainText }
    background: Glass { radius: 8; tint: theme.colors.surfaceAlt }
}
