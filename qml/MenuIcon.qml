import QtQuick

// The picture of an application, or its first letter when the icon theme does not have it.
Item {
    id: root
    property string source // a name of the icon theme, or a file
    property string name
    implicitWidth: 32
    implicitHeight: 32
    Image {
        id: picture
        anchors.fill: parent
        source: root.source ? "image://app/" + encodeURIComponent(root.source) : ""
        sourceSize: Qt.size(Math.round(root.width * 2), Math.round(root.width * 2))
        fillMode: Image.PreserveAspectFit
        mipmap: true
    }
    Rectangle {
        visible: picture.status !== Image.Ready
        anchors.fill: parent
        radius: width * 0.28
        color: theme.colors.accentSoft
        Text { anchors.centerIn: parent; text: (root.name.match(/[A-Za-z0-9\u00c0-\uffff]/)?.[0] ?? "?").toUpperCase(); color: theme.colors.accent; font.pixelSize: Math.round(root.width * 0.48); font.weight: Font.Bold }
    }
}
