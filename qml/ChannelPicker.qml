import QtQuick
import QtQuick.Controls.Basic

// The stable NixOS of the moment, or unstable: for all the new applications, or for one.
Rectangle {
    id: root

    property string current
    signal picked(string channel)

    implicitWidth: options.implicitWidth + 4
    implicitHeight: 26
    radius: height / 2
    color: theme.colors.surface
    border.width: 1
    border.color: theme.colors.border

    Row {
        id: options
        anchors.centerIn: parent
        Repeater {
            model: ["stable", "unstable"]
            AbstractButton {
                id: option
                required property string modelData
                readonly property bool active: root.current === modelData
                text: modelData === "stable" && channels.number ? channels.number : modelData
                width: label.implicitWidth + 22
                height: root.height - 4
                enabled: channels.available.includes(modelData)
                opacity: enabled ? 1 : 0.45
                checkable: false
                Accessible.role: Accessible.RadioButton
                Accessible.name: "NixOS " + text
                Accessible.checked: active
                onClicked: root.picked(modelData)
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: height / 2
                    color: option.active ? theme.colors.accent : option.hovered ? theme.colors.surfaceHover : "transparent"
                    border.width: option.visualFocus ? 2 : 0
                    border.color: theme.colors.text
                    Behavior on color { ColorAnimation { duration: Motion.quick } }
                    Ripple { control: option; radius: parent.radius }
                }
                contentItem: Text {
                    id: label
                    text: option.text
                    color: option.active ? theme.colors.onAccent : theme.quiet
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
