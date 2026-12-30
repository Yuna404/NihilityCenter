import QtQuick

// The picture of an application, or the generic icon of its kind.
Item {
    id: root

    property string source
    property string kind: "package"

    Rectangle {
        anchors.fill: parent
        opacity: 1 - image.opacity
        visible: opacity > 0
        radius: width * 0.24
        color: theme.colors.accentSoft

        Icon {
            anchors.centerIn: parent
            width: root.width * 0.56
            height: width
            name: root.kind
            color: theme.colors.accent
            stroke: 1.5
        }
    }

    Image {
        id: image
        anchors.fill: parent
        source: root.source
        sourceSize: Qt.size(128, 128)
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        smooth: true
        mipmap: true
        opacity: status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Motion.normal } }
    }
}
