import QtQuick

// A shortcut, drawn as the keys of a keyboard.
Row {
    id: root
    property string keys
    property string last: "" // the end of a series
    property int size: 26
    spacing: Math.round(size * 0.16)
    Repeater {
        model: { const names = Tr.keys(root.keys); return root.last ? names.slice(0, -1).concat([names[names.length - 1] + " … " + Tr.keys(root.last).pop()]) : names; }
        Rectangle {
            required property string modelData
            anchors.verticalCenter: parent?.verticalCenter
            width: Math.max(root.size + 2, key.implicitWidth + root.size * 0.62)
            height: root.size
            radius: root.size * 0.27
            color: theme.colors.surfaceAlt
            border.width: 1
            border.color: theme.colors.border
            Text { id: key; anchors.centerIn: parent; text: parent.modelData; color: theme.colors.text; font.pixelSize: Math.round(root.size * 0.46); font.weight: Font.DemiBold; textFormat: Text.PlainText }
        }
    }
}
