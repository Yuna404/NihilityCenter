import QtQuick

// The name of a setting, what it does, and its control: on the right, or under them when there is no room.
Item {
    id: setting
    property string name
    property string note: ""
    default property alias control: place.data
    readonly property bool narrow: width - place.width < Math.max(note ? 200 : 0, Math.min(200, title.implicitWidth + 16))
    width: parent.width
    height: narrow ? words.implicitHeight + place.height + 24 : Math.max(54, words.implicitHeight + 16)
    Column {
        id: words
        y: setting.narrow ? 8 : (parent.height - height) / 2
        width: setting.narrow ? parent.width : parent.width - place.width - 16
        spacing: 3
        Text { id: title; width: parent.width; text: setting.name; color: theme.colors.text; font.pixelSize: 14; font.weight: Font.Medium; wrapMode: Text.Wrap }
        Text { visible: text !== ""; width: parent.width; text: setting.note; color: theme.colors.textMuted; font.pixelSize: 12; wrapMode: Text.WordWrap }
    }
    Item {
        id: place
        x: setting.narrow ? 0 : parent.width - width
        y: setting.narrow ? parent.height - height - 8 : (parent.height - height) / 2
        width: childrenRect.width
        height: childrenRect.height
    }
}
