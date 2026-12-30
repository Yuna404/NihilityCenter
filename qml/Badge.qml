import QtQuick

Rectangle {
    id: root

    property string text
    property color tone: theme.colors.textMuted
    property color fill: theme.colors.surfaceAlt

    implicitWidth: label.implicitWidth + 16
    implicitHeight: 21
    radius: height / 2
    color: Qt.tint(theme.colors.surface, fill)
    Behavior on color { ColorAnimation { duration: Motion.quick } }

    Text {
        id: label
        anchors.centerIn: parent
        width: Math.min(implicitWidth, root.width - 16)
        elide: Text.ElideRight
        textFormat: Text.PlainText
        text: root.text
        color: root.tone
        font.pixelSize: 11
        font.weight: Font.Medium
    }
}
