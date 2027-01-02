import QtQuick

// A message in a page: something to know ("good"), or to be careful about. Its buttons are on the right.
Rectangle {
    id: note
    property string title: ""
    property string text
    property bool good: false
    default property alias buttons: side.data
    width: parent?.width ?? 0
    height: Math.max(words.implicitHeight, side.height) + 28
    radius: 14
    color: good ? theme.colors.accentSoft : theme.colors.warningSoft
    Column {
        id: words
        anchors { left: parent.left; right: side.left; leftMargin: 18; rightMargin: 14; verticalCenter: parent.verticalCenter }
        spacing: 3
        Text { Accessible.role: Accessible.StaticText; Accessible.name: text; visible: text !== ""; width: parent.width; text: note.title; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
        Text { Accessible.role: Accessible.StaticText; Accessible.name: text; visible: text !== ""; width: parent.width; text: note.text; color: note.good ? theme.colors.textMuted : theme.colors.warning; font.pixelSize: 13; lineHeight: 1.1; wrapMode: Text.WordWrap }
    }
    Row { id: side; anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter } spacing: 10 }
}
