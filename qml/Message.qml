import QtQuick

// A short text in the middle of an empty page.
Column {
    id: root
    property string icon: "package"
    property string title
    property string text

    anchors.centerIn: parent
    width: Math.min(420, parent.width - 40)
    spacing: 10

    Icon { anchors.horizontalCenter: parent.horizontalCenter; width: 46; height: 46; name: root.icon; color: theme.quiet; stroke: 1.3 }
    Text { Accessible.role: Accessible.StaticText; Accessible.name: text; width: parent.width; text: root.title; visible: text !== ""; color: theme.colors.text; font.pixelSize: 17; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap }
    Text { Accessible.role: Accessible.StaticText; Accessible.name: text; width: parent.width; text: root.text; visible: text !== ""; color: theme.quiet; font.pixelSize: 14; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap }
}
